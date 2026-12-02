// scePsmfPlayer: PSMF movies (MPEG program stream with H.264 video and ATRAC3plus audio).
// The file is demuxed in memory by our own parser; decoding is done by FFmpeg (loaded at runtime).
// The movie clock follows the audio the game pulls (falls back to wall time without audio).
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/pixfmt.h>
#include "hle.h"
#include "log.h"

enum { ST_NONE = 0, ST_INIT = 1, ST_STANDBY = 2, ST_PLAYING = 4, ST_ERROR = 0x100, ST_FINISHED = 0x200 };
#define ERR_NO_DATA 0x8061600C
#define AUDIO_SAMPLES 2048

// ---------------------------------------------------------------- FFmpeg (only what we need)
static const AVCodec *(*f_find_decoder)(enum AVCodecID);
static AVCodecContext *(*f_alloc_context3)(const AVCodec *);
static int (*f_open2)(AVCodecContext *, const AVCodec *, AVDictionary **);
static void (*f_free_context)(AVCodecContext **);
static int (*f_send_packet)(AVCodecContext *, const AVPacket *);
static int (*f_receive_frame)(AVCodecContext *, AVFrame *);
static AVPacket *(*f_packet_alloc)(void);
static void (*f_packet_free)(AVPacket **);
static AVFrame *(*f_frame_alloc)(void);
static void (*f_frame_free)(AVFrame **);
static void (*f_frame_unref)(AVFrame *);
static void (*f_ch_layout_default)(AVChannelLayout *, int);
static AVCodecParserContext *(*f_parser_init)(int);
static int (*f_parser_parse2)(AVCodecParserContext *, AVCodecContext *, uint8_t **, int *, const uint8_t *, int,
                              int64_t, int64_t, int64_t);
static void (*f_parser_close)(AVCodecParserContext *);
static int g_ff = -1;

static int ff_init(void) {
    if (g_ff >= 0) return g_ff;
    g_ff = 0;
    HMODULE avc = LoadLibraryA("avcodec-62.dll"), avu = LoadLibraryA("avutil-60.dll");
    if (!avc || !avu) { log_msg("psmf: FFmpeg DLLs missing - movies are skipped"); return 0; }
#define L(m, v, n) do { *(FARPROC *)&v = GetProcAddress(m, n); if (!v) { log_msg("psmf: missing %s", n); return 0; } } while (0)
    L(avc, f_find_decoder, "avcodec_find_decoder");
    L(avc, f_alloc_context3, "avcodec_alloc_context3");
    L(avc, f_open2, "avcodec_open2");
    L(avc, f_free_context, "avcodec_free_context");
    L(avc, f_send_packet, "avcodec_send_packet");
    L(avc, f_receive_frame, "avcodec_receive_frame");
    L(avc, f_packet_alloc, "av_packet_alloc");
    L(avc, f_packet_free, "av_packet_free");
    L(avc, f_parser_init, "av_parser_init");
    L(avc, f_parser_parse2, "av_parser_parse2");
    L(avc, f_parser_close, "av_parser_close");
    L(avu, f_frame_alloc, "av_frame_alloc");
    L(avu, f_frame_free, "av_frame_free");
    L(avu, f_frame_unref, "av_frame_unref");
    L(avu, f_ch_layout_default, "av_channel_layout_default");
#undef L
    g_ff = 1;
    return 1;
}

// ---------------------------------------------------------------- player state

typedef struct {
    uint32_t addr;            // guest handle address
    int status;
    int loop, pixfmt;
    char path[256];
    // demuxed streams
    uint8_t *video; size_t vlen, vcap;
    uint8_t *audio; size_t alen, acap;   // concatenated ATRAC3plus frames (with 8-byte headers)
    // decoding
    AVCodecContext *vctx, *actx;
    AVCodecParserContext *parser;
    AVPacket *pkt;
    AVFrame *frm;
    size_t vpos, apos;
    int vframes_out;          // decoded video frames so far
    int have_frame;
    uint32_t *rgba;           // last decoded frame, 480x272
    int w, h;
    int video_done;
    int16_t *pcm; int pcm_n, pcm_cap;
    int audio_done;
    // clock
    uint64_t start_us;
    uint64_t audio_samples;   // delivered to the game
    int audio_used;
    double fps;
} Player;

#define MAXP 2
static Player g_pl[MAXP];

static Player *get_player(uint32_t addr, int create) {
    for (int i = 0; i < MAXP; i++) if (g_pl[i].addr == addr && g_pl[i].status) return &g_pl[i];
    if (!create) return NULL;
    for (int i = 0; i < MAXP; i++) if (!g_pl[i].status) { memset(&g_pl[i], 0, sizeof(Player)); g_pl[i].addr = addr; return &g_pl[i]; }
    return NULL;
}

static void append(uint8_t **buf, size_t *len, size_t *cap, const uint8_t *src, size_t n) {
    if (*len + n > *cap) { *cap = (*len + n) * 2 + 65536; *buf = realloc(*buf, *cap); }
    memcpy(*buf + *len, src, n);
    *len += n;
}

// MPEG-2 program stream demux: video PES 0xE0 and private stream 1 (0xBD) substream 0 (ATRAC3plus)
static void demux(Player *p, const uint8_t *d, size_t n) {
    size_t i = 0;
    while (i + 6 <= n) {
        if (d[i] != 0 || d[i + 1] != 0 || d[i + 2] != 1) { i++; continue; }
        uint8_t id = d[i + 3];
        if (id == 0xBA) {  // pack header (MPEG-2)
            if (i + 14 > n) break;
            i += 14 + (d[i + 13] & 7);
            continue;
        }
        if (id == 0xB9) { i += 4; continue; }  // program end
        size_t len = ((size_t)d[i + 4] << 8) | d[i + 5];
        size_t body = i + 6, end = body + len;
        if (end > n) break;
        if (id == 0xE0 || id == 0xBD) {
            size_t hl = d[body + 2];
            size_t pay = body + 3 + hl;
            if (id == 0xE0) append(&p->video, &p->vlen, &p->vcap, d + pay, end - pay);
            else if (pay < end && d[pay] == 0x00 && pay + 4 <= end)
                append(&p->audio, &p->alen, &p->acap, d + pay + 4, end - pay - 4);
        }
        i = end;
    }
}

static void close_codecs(Player *p) {
    if (p->vctx) f_free_context(&p->vctx);
    if (p->actx) f_free_context(&p->actx);
    if (p->parser) { f_parser_close(p->parser); p->parser = NULL; }
    if (p->pkt) f_packet_free(&p->pkt);
    if (p->frm) f_frame_free(&p->frm);
}

static void release(Player *p) {
    if (g_ff == 1) close_codecs(p);
    free(p->video); free(p->audio); free(p->rgba); free(p->pcm);
    p->video = p->audio = NULL; p->rgba = NULL; p->pcm = NULL;
    p->vlen = p->vcap = p->alen = p->acap = 0;
}

static int open_codecs(Player *p) {
    if (!ff_init()) return 0;
    const AVCodec *vc = f_find_decoder(AV_CODEC_ID_H264), *ac = f_find_decoder(AV_CODEC_ID_ATRAC3P);
    if (!vc) return 0;
    p->vctx = f_alloc_context3(vc);
    if (f_open2(p->vctx, vc, NULL) < 0) return 0;
    p->parser = f_parser_init(AV_CODEC_ID_H264);
    if (ac && p->alen) {
        p->actx = f_alloc_context3(ac);
        p->actx->sample_rate = 44100;
        f_ch_layout_default(&p->actx->ch_layout, 2);
        p->actx->block_align = 744;
        if (f_open2(p->actx, ac, NULL) < 0) f_free_context(&p->actx);
    }
    p->pkt = f_packet_alloc();
    p->frm = f_frame_alloc();
    return 1;
}

static void restart(Player *p) {
    close_codecs(p);
    p->vpos = p->apos = 0;
    p->vframes_out = 0;
    p->video_done = p->audio_done = 0;
    p->pcm_n = 0;
    p->audio_samples = 0;
    p->start_us = kernel_time_us();
    open_codecs(p);
}

static void yuv_to_rgba(Player *p, AVFrame *f) {
    int w = f->width < 480 ? f->width : 480, h = f->height < 272 ? f->height : 272;
    if (!p->rgba) p->rgba = calloc(480 * 272, 4);
    p->w = w; p->h = h;
    for (int y = 0; y < h; y++) {
        const uint8_t *Y = f->data[0] + y * f->linesize[0];
        const uint8_t *U = f->data[1] + (y / 2) * f->linesize[1];
        const uint8_t *V = f->data[2] + (y / 2) * f->linesize[2];
        uint32_t *o = p->rgba + y * 480;
        for (int x = 0; x < w; x++) {
            int c = Y[x] - 16, d = U[x / 2] - 128, e = V[x / 2] - 128;
            int r = (298 * c + 409 * e + 128) >> 8, g = (298 * c - 100 * d - 208 * e + 128) >> 8,
                b = (298 * c + 516 * d + 128) >> 8;
            r = r < 0 ? 0 : (r > 255 ? 255 : r);
            g = g < 0 ? 0 : (g > 255 ? 255 : g);
            b = b < 0 ? 0 : (b > 255 ? 255 : b);
            o[x] = (uint32_t)r | ((uint32_t)g << 8) | ((uint32_t)b << 16) | 0xFF000000u;
        }
    }
}

// decode the next video frame; returns 1 if a new picture is available
static int decode_video_frame(Player *p) {
    if (!p->vctx) { p->video_done = 1; return 0; }
    for (;;) {
        if (f_receive_frame(p->vctx, p->frm) == 0) {
            yuv_to_rgba(p, p->frm);
            f_frame_unref(p->frm);
            p->vframes_out++;
            p->have_frame = 1;
            return 1;
        }
        if (p->vpos >= p->vlen) {
            if (p->video_done) return 0;
            f_send_packet(p->vctx, NULL);  // flush the decoder
            p->video_done = 1;
            continue;
        }
        uint8_t *out;
        int outsz;
        int used = f_parser_parse2(p->parser, p->vctx, &out, &outsz, p->video + p->vpos, (int)(p->vlen - p->vpos),
                                   AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
        p->vpos += used;
        if (outsz) {
            p->pkt->data = out;
            p->pkt->size = outsz;
            f_send_packet(p->vctx, p->pkt);
        } else if (used == 0 && p->vpos >= p->vlen) {
            // push the parser's last buffered frame
            f_parser_parse2(p->parser, p->vctx, &out, &outsz, NULL, 0, AV_NOPTS_VALUE, AV_NOPTS_VALUE, 0);
            if (outsz) { p->pkt->data = out; p->pkt->size = outsz; f_send_packet(p->vctx, p->pkt); }
        }
    }
}

static void fill_audio(Player *p, int want) {
    while (p->pcm_n < want && !p->audio_done) {
        if (!p->actx || p->apos + 8 > p->alen) { p->audio_done = 1; break; }
        const uint8_t *h = p->audio + p->apos;
        if (h[0] != 0x0F || h[1] != 0xD0) {  // resync
            p->apos++;
            continue;
        }
        int fsize = (((h[2] & 3) << 8) | h[3]) * 8 + 8;
        if (p->apos + 8 + fsize > p->alen) { p->audio_done = 1; break; }
        p->pkt->data = (uint8_t *)h + 8;
        p->pkt->size = fsize;
        p->apos += 8 + fsize;
        if (f_send_packet(p->actx, p->pkt) < 0) continue;
        while (f_receive_frame(p->actx, p->frm) == 0) {
            int n = p->frm->nb_samples;
            if (p->pcm_n + n > p->pcm_cap) { p->pcm_cap = (p->pcm_n + n) * 2; p->pcm = realloc(p->pcm, p->pcm_cap * 4); }
            for (int i = 0; i < n; i++)
                for (int c = 0; c < 2; c++) {
                    int ch = c < p->frm->ch_layout.nb_channels ? c : 0;
                    float v = ((float *)p->frm->extended_data[ch])[i];
                    int s = (int)(v * 32767.f);
                    p->pcm[(p->pcm_n + i) * 2 + c] = (int16_t)(s > 32767 ? 32767 : (s < -32768 ? -32768 : s));
                }
            p->pcm_n += n;
            f_frame_unref(p->frm);
        }
    }
}

static double movie_time(Player *p) {
    g_movie_us = kernel_time_us();
    if (p->audio_used && p->actx) return (double)p->audio_samples / 44100.0;
    return (kernel_time_us() - p->start_us) / 1e6;
}

// ---------------------------------------------------------------- HLE

static void scePsmfPlayerCreate(Ctx *c) {
    Player *p = get_player(A0, 1);
    if (!p) { RET(0x80616001); return; }
    p->status = ST_INIT;
    p->pixfmt = 3;
    p->fps = 29.97;
    RET(0);
}
static void scePsmfPlayerDelete(Ctx *c) {
    Player *p = get_player(A0, 0);
    if (p) { release(p); p->status = ST_NONE; p->addr = 0; }
    RET(0);
}
static void scePsmfPlayerSetPsmf(Ctx *c) {
    Player *p = get_player(A0, 0);
    if (!p) { RET(0x80616001); return; }
    strncpy(p->path, (const char *)ADDR(A1), sizeof(p->path) - 1);
    release(p);
    uint32_t size = 0;
    uint8_t *file = io_load_disc_path(p->path, &size);
    if (!file || size < 0x800 || memcmp(file, "PSMF", 4)) {
        log_msg("psmf: cannot open '%s'", p->path);
        free(file);
        RET(0x80616002);
        return;
    }
    uint32_t off = (file[8] << 24) | (file[9] << 16) | (file[10] << 8) | file[11];
    if (off >= size) off = 0x800;
    demux(p, file + off, size - off);
    free(file);
    log_msg("psmf: '%s' video %zu bytes, audio %zu bytes", p->path, p->vlen, p->alen);
    p->status = ST_STANDBY;
    RET(0);
}
static void scePsmfPlayerStart(Ctx *c) {
    Player *p = get_player(A0, 0);
    if (!p || p->status < ST_STANDBY) { RET(0x80616001); return; }
    restart(p);
    p->have_frame = 0;
    p->status = ST_PLAYING;
    log_msg("psmf: start '%s'%s", p->path, g_ff == 1 ? "" : " (no FFmpeg: finishing immediately)");
    if (g_ff != 1) p->status = ST_FINISHED;
    RET(0);
}
static void scePsmfPlayerStop(Ctx *c) {
    Player *p = get_player(A0, 0);
    if (p && p->status >= ST_STANDBY) p->status = ST_STANDBY;
    RET(0);
}
static void scePsmfPlayerBreak(Ctx *c) { RET(0); }
static void scePsmfPlayerReleasePsmf(Ctx *c) {
    Player *p = get_player(A0, 0);
    if (p) { release(p); p->status = ST_INIT; }
    RET(0);
}
static void scePsmfPlayerConfigPlayer(Ctx *c) {
    Player *p = get_player(A0, 0);
    if (!p) { RET(0x80616001); return; }
    if (A1 == 0) p->loop = A2 == 0;       // PSMF_PLAYER_CONFIG_MODE_LOOP: 0 = loop, 1 = no loop
    else if (A1 == 1) p->pixfmt = (int)A2; // PSMF_PLAYER_CONFIG_MODE_PIXEL_TYPE
    RET(0);
}
static void scePsmfPlayerSetTempBuf(Ctx *c) { RET(0); }
static void scePsmfPlayerGetAudioOutSize(Ctx *c) { RET(AUDIO_SAMPLES * 4); }

static void update_finish(Player *p) {
    if (p->status != ST_PLAYING) return;
    int audio_over = !p->actx || !p->audio_used || (p->audio_done && p->pcm_n == 0);
    if (p->video_done && audio_over) {
        if (p->loop) restart(p);
        else { p->status = ST_FINISHED; log_msg("psmf: finished '%s'", p->path); }
    }
}

static void scePsmfPlayerUpdate(Ctx *c) {
    Player *p = get_player(A0, 0);
    if (!p) { RET(0x80616001); return; }
    update_finish(p);
    RET(0);
}

static void write_frame(Player *p, uint32_t buf, int stride) {
    if (!p->rgba || !buf) return;
    for (int y = 0; y < 272; y++)
        for (int x = 0; x < 480; x++) {
            uint32_t c = p->rgba[y * 480 + x];
            uint32_t r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255;
            uint32_t a = buf + (uint32_t)(y * stride + x) * (p->pixfmt == 3 ? 4 : 2);
            switch (p->pixfmt) {
            case 0: WR16(a, (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11)); break;
            case 1: WR16(a, (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | 0x8000); break;
            case 2: WR16(a, (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | 0xF000); break;
            default: WR32(a, c); break;
            }
        }
}

static void scePsmfPlayerGetVideoData(Ctx *c) {
    Player *p = get_player(A0, 0);
    if (!p || p->status != ST_PLAYING) { RET(0x80616001); return; }
    // decode until the picture for the current movie time is reached
    int target = (int)(movie_time(p) * p->fps) + 1;
    int guard = 0;
    while (p->vframes_out < target && !p->video_done && guard++ < 8) decode_video_frame(p);
    if (!p->have_frame) { RET(ERR_NO_DATA); return; }
    uint32_t vd = A1;
    int stride = (int)RD32(vd);
    if (stride <= 0) stride = 512;
    write_frame(p, RD32(vd + 4), stride);
    WR32(vd + 8, (uint32_t)(p->vframes_out * 3003));  // 90 kHz pts
    update_finish(p);
    RET(0);
}

static void scePsmfPlayerGetAudioData(Ctx *c) {
    Player *p = get_player(A0, 0);
    if (!p || p->status != ST_PLAYING) { RET(0x80616001); return; }
    p->audio_used = 1;
    fill_audio(p, AUDIO_SAMPLES);
    int n = p->pcm_n < AUDIO_SAMPLES ? p->pcm_n : AUDIO_SAMPLES;
    if (A1) {
        if (n) memcpy(ADDR(A1), p->pcm, (size_t)n * 4);
        if (n < AUDIO_SAMPLES) memset(ADDR(A1 + n * 4), 0, (size_t)(AUDIO_SAMPLES - n) * 4);
    }
    memmove(p->pcm, p->pcm + n * 2, (size_t)(p->pcm_n - n) * 4);
    p->pcm_n -= n;
    p->audio_samples += AUDIO_SAMPLES;
    update_finish(p);
    RET(0);
}

static void scePsmfPlayerGetCurrentStatus(Ctx *c) {
    Player *p = get_player(A0, 0);
    RET(p ? (uint32_t)p->status : (uint32_t)ST_NONE);
}

void psmf_register(void) {
    static const HleReg regs[] = {
        { 0x235D8787, scePsmfPlayerCreate }, { 0x9B71A274, scePsmfPlayerDelete },
        { 0x3D6D25A9, scePsmfPlayerSetPsmf }, { 0x58B83577, scePsmfPlayerSetPsmf },  // SetPsmf / SetPsmfCB
        { 0x95A84EE5, scePsmfPlayerStart }, { 0x3EA82A4B, scePsmfPlayerGetAudioOutSize },
        { 0x1078C008, scePsmfPlayerStop }, { 0xA0B8CA55, scePsmfPlayerUpdate },
        { 0x46F61F8B, scePsmfPlayerGetVideoData }, { 0xB9848A74, scePsmfPlayerGetAudioData },
        { 0xF8EF08A6, scePsmfPlayerGetCurrentStatus }, { 0x1E57A8E7, scePsmfPlayerConfigPlayer },
        { 0x2BEB1569, scePsmfPlayerBreak }, { 0xE792CD94, scePsmfPlayerReleasePsmf },
        { 0x2D0E4E0A, scePsmfPlayerSetTempBuf },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
