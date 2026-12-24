// sceAtrac3plus: ATRAC3 / ATRAC3plus decoding through FFmpeg (avcodec/avutil DLLs loaded at runtime).
//
// Streamed music is fed by the game in pieces into a ring buffer. We identify the file from its RIFF
// header on the disc and decode it from there, while keeping the streaming API (GetStreamDataInfo /
// AddStreamData / remain frames) consistent, so the game's reader behaves normally. Fully loaded
// buffers are decoded straight from guest memory.
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include "hle.h"
#include "log.h"
#include "settings.h"

#define MAX_IDS 6
#define FRAME 2048   // samples in a frame of ATRAC3plus, the most there are; see flen
#define ERR_NO_ID 0x80630016
#define ERR_BAD_ID 0x80630005
#define ERR_NO_DATA 0x80630010
#define ERR_ALL_DECODED 0x80630024

// ---------------------------------------------------------------- FFmpeg entry points
static const AVCodec *(*p_find_decoder)(enum AVCodecID);
static AVCodecContext *(*p_alloc_context3)(const AVCodec *);
static int (*p_open2)(AVCodecContext *, const AVCodec *, AVDictionary **);
static void (*p_free_context)(AVCodecContext **);
static int (*p_send_packet)(AVCodecContext *, const AVPacket *);
static int (*p_receive_frame)(AVCodecContext *, AVFrame *);
static void (*p_flush)(AVCodecContext *);
static AVPacket *(*p_packet_alloc)(void);
static AVFrame *(*p_frame_alloc)(void);
static void (*p_frame_unref)(AVFrame *);
static void (*p_ch_layout_default)(AVChannelLayout *, int);
static void *(*p_mallocz)(size_t);
static int g_ff_ok = -1;

static int ff_load(void) {
    if (g_ff_ok >= 0) return g_ff_ok;
    g_ff_ok = 0;
    HMODULE avu = LoadLibraryA("avutil-60.dll"), avc = LoadLibraryA("avcodec-62.dll");
    if (!avu || !avc) { log_msg("atrac: FFmpeg DLLs not found next to the exe - music stays silent"); return 0; }
#define LOADP(m, var, name) do { *(FARPROC *)&var = GetProcAddress(m, name); if (!var) { log_msg("atrac: missing %s", name); return 0; } } while (0)
    LOADP(avc, p_find_decoder, "avcodec_find_decoder");
    LOADP(avc, p_alloc_context3, "avcodec_alloc_context3");
    LOADP(avc, p_open2, "avcodec_open2");
    LOADP(avc, p_free_context, "avcodec_free_context");
    LOADP(avc, p_send_packet, "avcodec_send_packet");
    LOADP(avc, p_receive_frame, "avcodec_receive_frame");
    LOADP(avc, p_flush, "avcodec_flush_buffers");
    LOADP(avc, p_packet_alloc, "av_packet_alloc");
    LOADP(avu, p_frame_alloc, "av_frame_alloc");
    LOADP(avu, p_frame_unref, "av_frame_unref");
    LOADP(avu, p_ch_layout_default, "av_channel_layout_default");
    LOADP(avu, p_mallocz, "av_mallocz");
#undef LOADP
    g_ff_ok = 1;
    log_msg("atrac: FFmpeg loaded");
    return 1;
}

// ---------------------------------------------------------------- state

typedef struct {
    int used, codec;
    uint32_t buf, bufsize;
    uint8_t *file;            // whole file (host copy)
    uint32_t filesize;
    int from_disc;
    uint32_t dataoff, datasize;
    int channels, blockalign;
    int64_t total, skip;      // samples; skip = encoder delay at the start
    int64_t loopstart, loopend;  // raw sample positions, -1 = none
    int loopnum;
    int64_t pos;              // raw sample position of the next sample to output
    int64_t decpos;           // raw sample position of the next sample the decoder produces
    int frame;                // next frame index to feed
    int16_t *fifo;
    int fifo_n, fifo_cap;
    AVCodecContext *ctx;
    AVPacket *pkt;
    AVFrame *frm;
    // streaming bookkeeping (stream byte counters)
    int streaming;
    uint64_t written, consumed;
    uint32_t readoff;         // next file offset the game should read
    int ended;
    // ring mode: source unknown on disc, frames are read from the game's ring buffer.
    // Stream byte s lives at buf[s % bufsize]; segments map stream positions to file offsets
    // (a new segment starts whenever the reader jumps back to the loop start).
    int ring;
    struct { uint64_t s; uint32_t f; } seg[16];
    int nseg;
    int starved;              // last decode stopped because data had not arrived yet
} Atrac;

static Atrac g_at[MAX_IDS];

static uint32_t rd32le(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16le(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

static int parse_riff(Atrac *a, const uint8_t *d, uint32_t n) {
    if (n < 12 || memcmp(d, "RIFF", 4) || memcmp(d + 8, "WAVE", 4)) return 0;
    uint32_t o = 12;
    a->loopstart = a->loopend = -1;
    a->total = 0; a->skip = 0;
    while (o + 8 <= n) {
        uint32_t sz = rd32le(d + o + 4);
        const uint8_t *c = d + o + 8;
        if (!memcmp(d + o, "fmt ", 4)) {
            uint16_t tag = rd16le(c);
            a->channels = rd16le(c + 2);
            a->blockalign = rd16le(c + 12);
            a->codec = tag == 0x270 ? 0x1001 : 0x1000;
        } else if (!memcmp(d + o, "fact", 4)) {
            a->total = rd32le(c);
            if (sz >= 8) a->skip = rd32le(c + 4);
        } else if (!memcmp(d + o, "smpl", 4)) {
            if (sz >= 36 + 24 && rd32le(c + 28) > 0) {
                a->loopstart = rd32le(c + 36 + 8);
                a->loopend = rd32le(c + 36 + 12);
            }
        } else if (!memcmp(d + o, "data", 4)) {
            a->dataoff = o + 8;
            a->datasize = sz;
            return 1;
        }
        o += 8 + ((sz + 1) & ~1u);
    }
    return 0;
}

static void codec_close(Atrac *a) {
    if (a->ctx) p_free_context(&a->ctx);
}

static int codec_open(Atrac *a) {
    if (!ff_load()) return 0;
    const AVCodec *codec = p_find_decoder(a->codec == 0x1001 ? AV_CODEC_ID_ATRAC3 : AV_CODEC_ID_ATRAC3P);
    if (!codec) return 0;
    a->ctx = p_alloc_context3(codec);
    a->ctx->sample_rate = 44100;
    p_ch_layout_default(&a->ctx->ch_layout, a->channels);
    a->ctx->block_align = a->blockalign;
    if (a->codec == 0x1001) {
        // ATRAC3 needs the 14-byte fmt extension as extradata
        uint32_t o = 12;
        while (o + 8 <= a->filesize) {
            uint32_t sz = rd32le(a->file + o + 4);
            if (!memcmp(a->file + o, "fmt ", 4) && sz >= 32) {
                a->ctx->extradata = p_mallocz(14 + AV_INPUT_BUFFER_PADDING_SIZE);
                memcpy(a->ctx->extradata, a->file + o + 8 + 18, 14);
                a->ctx->extradata_size = 14;
                break;
            }
            o += 8 + ((sz + 1) & ~1u);
        }
    }
    if (p_open2(a->ctx, codec, NULL) < 0) { log_msg("atrac: avcodec_open2 failed"); p_free_context(&a->ctx); return 0; }
    if (!a->pkt) a->pkt = p_packet_alloc();
    if (!a->frm) a->frm = p_frame_alloc();
    return 1;
}

// samples in one frame, also what one decode call gives the game: 2048 with ATRAC3plus, but 1024 with ATRAC3 (music and
// crowd of a match). With 2048 for both the game got its sound too late: 6 ms of silence every 52 ms, a scratching sound
static int flen(const Atrac *a) { return a->codec == 0x1001 ? 1024 : FRAME; }

static int nframes(Atrac *a) { return a->blockalign ? (int)(a->datasize / (uint32_t)a->blockalign) : 0; }

static void fifo_push(Atrac *a, const int16_t *s, int n) {
    if (a->fifo_n + n > a->fifo_cap) {
        a->fifo_cap = (a->fifo_n + n) * 2;
        a->fifo = realloc(a->fifo, sizeof(int16_t) * a->channels * a->fifo_cap);
    }
    memcpy(a->fifo + a->fifo_n * a->channels, s, sizeof(int16_t) * a->channels * n);
    a->fifo_n += n;
}

// decode frame `a->frame` and return the number of samples produced into `out`
// ring mode: copy the frame at file offset `fo` out of the guest ring buffer; 0 = not there (yet)
static int ring_fetch(Atrac *a, uint32_t fo, uint8_t *dst) {
    for (int i = a->nseg - 1; i >= 0; i--) {
        if (fo < a->seg[i].f) continue;
        uint64_t s = a->seg[i].s + (fo - a->seg[i].f);
        if (i + 1 < a->nseg && s >= a->seg[i + 1].s) continue;      // belongs to a later pass
        if (s + (uint64_t)a->blockalign > a->written) return 0;      // not delivered yet
        if (s + a->bufsize < a->written) continue;                    // already overwritten
        for (int k = 0; k < a->blockalign; k++) dst[k] = (uint8_t)RD8(a->buf + (uint32_t)((s + k) % a->bufsize));
        a->consumed = s + a->blockalign;
        return 1;
    }
    return 0;
}

static int decode_frame(Atrac *a, int16_t *out) {
    if (!a->ctx || a->frame >= nframes(a)) return -1;
    static uint8_t ringpkt[4096 + AV_INPUT_BUFFER_PADDING_SIZE];
    if (a->ring) {
        if (a->blockalign > 4096 || !ring_fetch(a, a->dataoff + (uint32_t)a->frame * a->blockalign, ringpkt)) {
            a->starved = 1;
            return -2;
        }
        a->starved = 0;
        a->pkt->data = ringpkt;
    } else a->pkt->data = a->file + a->dataoff + (size_t)a->frame * a->blockalign;
    a->pkt->size = a->blockalign;
    a->frame++;
    if (p_send_packet(a->ctx, a->pkt) < 0) return 0;
    int got = 0;
    while (p_receive_frame(a->ctx, a->frm) == 0) {
        int n = a->frm->nb_samples, ch = a->channels;
        for (int i = 0; i < n && got + i < FRAME * 2; i++)
            for (int c = 0; c < ch; c++) {
                float v;
                if (a->frm->format == AV_SAMPLE_FMT_FLTP) v = ((float *)a->frm->extended_data[c])[i];
                else if (a->frm->format == AV_SAMPLE_FMT_FLT) v = ((float *)a->frm->extended_data[0])[i * ch + c];
                else v = ((int16_t *)a->frm->extended_data[0])[i * ch + c] / 32768.f;
                int s = (int)(v * 32767.f * (float)g_cfg.vol_music / 100.f);  // menu: music volume
                out[(got + i) * ch + c] = (int16_t)(s > 32767 ? 32767 : (s < -32768 ? -32768 : s));
            }
        got += n;
        p_frame_unref(a->frm);
    }
    return got;
}

static void seek_raw(Atrac *a, int64_t raw) {
    int f = (int)(raw / flen(a));
    int start = f > 0 ? f - 1 : 0;  // decode one frame ahead to prime the overlap
    if (a->ctx) p_flush(a->ctx);
    a->frame = start;
    a->decpos = (int64_t)start * flen(a);
    a->fifo_n = 0;
    a->pos = raw;
}

static int64_t end_pos(Atrac *a) {
    int64_t e = a->total ? a->skip + a->total : (int64_t)nframes(a) * flen(a);
    if (a->loopend >= 0 && a->loopnum != 0 && a->loopend + 1 < e) e = a->loopend + 1;
    return e;
}

// fill the fifo with up to `want` samples starting at a->pos, handling loops
static void fill(Atrac *a, int want) {
    int16_t tmp[FRAME * 2 * 2];
    while (a->fifo_n < want && !a->ended) {
        int64_t endp = end_pos(a);
        if (a->pos >= endp) {
            if (a->loopend >= 0 && a->loopnum != 0) {
                if (a->loopnum > 0) a->loopnum--;
                seek_raw(a, a->loopstart);
                continue;
            }
            a->ended = 1;
            if (a->ring) log_msg("atrac %d: ring stream complete (%lld samples)", (int)(a - g_at), (long long)(a->pos - a->skip));
            break;
        }
        int n = decode_frame(a, tmp);
        if (n == -2) break;  // ring mode: wait for the game to stream more data
        if (n < 0) { a->ended = 1; break; }
        int64_t s0 = a->decpos;
        a->decpos += n;
        if (a->streaming && !a->ring) a->consumed += a->blockalign;
        // keep the part in [pos, endp)
        int64_t from = a->pos > s0 ? a->pos : s0;
        int64_t to = a->decpos < endp ? a->decpos : endp;
        if (to > from) {
            fifo_push(a, tmp + (from - s0) * a->channels, (int)(to - from));
            a->pos = to;
        }
    }
}

// ---------------------------------------------------------------- HLE

static Atrac *get(uint32_t id) { return id < MAX_IDS && g_at[id].used ? &g_at[id] : NULL; }

static void release(Atrac *a) {
    codec_close(a);
    free(a->file);
    free(a->fifo);
    AVPacket *pk = a->pkt;
    AVFrame *fr = a->frm;
    memset(a, 0, sizeof(*a));
    a->pkt = pk;
    a->frm = fr;
}

static void sceAtracGetAtracID(Ctx *c) {
    for (int i = 0; i < MAX_IDS; i++)
        if (!g_at[i].used) { release(&g_at[i]); g_at[i].used = 1; g_at[i].codec = (int)A0; RET(i); return; }
    RET(ERR_NO_ID);
}
static void sceAtracReleaseAtracID(Ctx *c) {
    Atrac *a = get(A0);
    if (!a) { RET(ERR_BAD_ID); return; }
    release(a);
    RET(0);
}

static int setup_data(Atrac *a, uint32_t buf, uint32_t size) {
    codec_close(a);
    free(a->file); a->file = NULL;
    a->buf = buf; a->bufsize = size;
    uint32_t hn = size < 512 ? size : 512;
    const uint8_t *hdr = ADDR(buf);
    if (!parse_riff(a, hdr, hn)) { log_msg("atrac: SetData without RIFF header"); return 0; }
    uint32_t riffsize = rd32le(hdr + 4) + 8;
    if (size >= riffsize) {  // whole file in memory
        a->file = malloc(riffsize);
        memcpy(a->file, ADDR(buf), riffsize);
        a->filesize = riffsize;
        a->streaming = 0;
    } else {
        a->file = io_load_disc_file_by_header(hdr, hn, &a->filesize);
        a->from_disc = a->file != NULL;
        if (!a->file) {  // unknown source: use what we have
            // unknown source (e.g. inside a data bundle): decode straight from the game's ring buffer
            a->file = calloc(1, riffsize);  // only the header part is used (codec setup)
            memcpy(a->file, ADDR(buf), size);
            a->filesize = riffsize;
            a->ring = 1;
            a->seg[0].s = 0;
            a->seg[0].f = 0;
            a->nseg = 1;
        }
        a->streaming = 1;
        a->written = size;
        a->consumed = a->dataoff;
        a->readoff = size;
    }
    if (a->dataoff + a->datasize > a->filesize) a->datasize = a->filesize > a->dataoff ? a->filesize - a->dataoff : 0;
    a->loopnum = 0;
    a->ended = 0;
    a->fifo_n = 0;
    codec_open(a);
    seek_raw(a, a->skip);
    log_msg("atrac %d: %s %d ch, block %d, %lld samples, loop %lld-%lld, %s", (int)(a - g_at),
            a->codec == 0x1001 ? "AT3" : "AT3+", a->channels, a->blockalign, (long long)a->total,
            (long long)a->loopstart, (long long)a->loopend,
            a->streaming ? (a->from_disc ? "streamed (disc)" : "streamed (ring buffer)") : "in memory");
    return 1;
}

static void sceAtracSetData(Ctx *c) {
    Atrac *a = get(A0);
    if (!a) { RET(ERR_BAD_ID); return; }
    RET(setup_data(a, A1, A2) ? 0 : 0x80630002);
}
static void sceAtracSetDataAndGetID(Ctx *c) {
    for (int i = 0; i < MAX_IDS; i++)
        if (!g_at[i].used) {
            release(&g_at[i]);
            g_at[i].used = 1;
            if (!setup_data(&g_at[i], A0, A1)) { g_at[i].used = 0; RET(0x80630002); return; }
            RET(i);
            return;
        }
    RET(ERR_NO_ID);
}

static int remain_frames(Atrac *a) {
    if (!a->streaming) return -1;                       // all data on memory
    if (a->ended || (a->readoff >= a->filesize && a->loopnum == 0)) return -2;  // all stream data loaded
    int64_t buffered = (int64_t)(a->written - a->consumed);
    return buffered > 0 ? (int)(buffered / a->blockalign) : 0;
}

static void sceAtracDecodeData(Ctx *c) {
    Atrac *a = get(A0);
    if (!a) { RET(ERR_BAD_ID); return; }
    int fl = flen(a);
    fill(a, fl);
    int n = a->fifo_n < fl ? a->fifo_n : fl;
    if (A1 && n) memcpy(ADDR(A1), a->fifo, sizeof(int16_t) * a->channels * n);
    memmove(a->fifo, a->fifo + n * a->channels, sizeof(int16_t) * a->channels * (a->fifo_n - n));
    a->fifo_n -= n;
    int finished = a->ended && a->fifo_n == 0;
    if (A2) WR32(A2, (uint32_t)n);
    if (A3) WR32(A3, finished ? 1 : 0);
    if (T0) WR32(T0, (uint32_t)remain_frames(a));
    RET(n == 0 && !a->starved ? ERR_ALL_DECODED : 0);
}

static void sceAtracGetRemainFrame(Ctx *c) {
    Atrac *a = get(A0);
    if (!a) { RET(ERR_BAD_ID); return; }
    if (A1) WR32(A1, (uint32_t)remain_frames(a));
    RET(0);
}
static void sceAtracGetNextSample(Ctx *c) {
    Atrac *a = get(A0);
    if (!a) { RET(ERR_BAD_ID); return; }
    int64_t left = end_pos(a) - a->pos + a->fifo_n;
    if (a->loopnum != 0 && a->loopend >= 0) left = flen(a);
    if (A1) WR32(A1, (uint32_t)(left > flen(a) ? flen(a) : (left < 0 ? 0 : left)));
    RET(0);
}
static void sceAtracSetLoopNum(Ctx *c) {
    Atrac *a = get(A0);
    if (!a) { RET(ERR_BAD_ID); return; }
    a->loopnum = (int)A1;
    RET(0);
}
static void sceAtracGetStreamDataInfo(Ctx *c) {
    Atrac *a = get(A0);
    if (!a) { RET(ERR_BAD_ID); return; }
    uint32_t wptr = a->buf, writable = 0, roff = a->readoff;
    if (a->streaming) {
        if (a->readoff >= a->filesize && a->loopnum != 0 && a->loopend >= 0) {
            a->readoff = a->dataoff + (uint32_t)(a->loopstart / flen(a)) * a->blockalign;  // reader restarts at the loop
            roff = a->readoff;
            if (a->ring) {  // the next bytes in the ring belong to the loop start
                if (a->nseg == 16) { memmove(&a->seg[0], &a->seg[1], sizeof(a->seg[0]) * 15); a->nseg--; }
                a->seg[a->nseg].s = a->written;
                a->seg[a->nseg].f = a->readoff;
                a->nseg++;
            }
        }
        uint64_t used = a->written - a->consumed;
        uint32_t freeb = used >= a->bufsize ? 0 : (uint32_t)(a->bufsize - used);
        uint32_t wofs = (uint32_t)(a->written % a->bufsize);
        uint32_t contig = a->bufsize - wofs;
        writable = freeb < contig ? freeb : contig;
        uint32_t fileleft = a->filesize > a->readoff ? a->filesize - a->readoff : 0;
        if (writable >= fileleft) writable = fileleft;                   // last piece of the file
        else if (writable > 2048) writable -= writable % 2048;            // otherwise whole sectors
        wptr = a->buf + wofs;
    }
    if (A1) WR32(A1, wptr);
    if (A2) WR32(A2, writable);
    if (A3) WR32(A3, roff);
    RET(0);
}
static void sceAtracAddStreamData(Ctx *c) {
    Atrac *a = get(A0);
    if (!a) { RET(ERR_BAD_ID); return; }
    a->written += A1;
    a->readoff += A1;
    RET(0);
}
static void sceAtracReinit(Ctx *c) { RET(0); }

void atrac_register(void) {
    static const HleReg regs[] = {
        { 0x780F88D1, sceAtracGetAtracID }, { 0x61EB33F5, sceAtracReleaseAtracID },
        { 0x0E2A73AB, sceAtracSetData }, { 0x7A20E7AF, sceAtracSetDataAndGetID },
        { 0x6A8C3CD5, sceAtracDecodeData }, { 0x9AE849A7, sceAtracGetRemainFrame },
        { 0x36FAABFB, sceAtracGetNextSample }, { 0x868120B5, sceAtracSetLoopNum },
        { 0x5D268707, sceAtracGetStreamDataInfo }, { 0x7DB31251, sceAtracAddStreamData },
        { 0x132F1ECA, sceAtracReinit },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
