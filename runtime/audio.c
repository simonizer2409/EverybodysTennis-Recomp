// sceAudio: PSP output channels mixed into one 44.1 kHz stereo stream played with waveOut.
// Blocking output calls wait (cooperatively) until the real device has consumed enough audio,
// so the device clock paces the game's audio threads.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <mmsystem.h>
#include "hle.h"
#include "log.h"
#include "settings.h"

#define NCH 9                 // 8 normal channels + the Output2 (SRC) channel
#define RING 32768            // stereo frames per channel ring
// Windows: 8 x 512 frames queued at waveOut, about 93 ms (like the ~100 ms on Android). With 4 (46 ms)
// a short stall of the audio thread could empty the queue: crackling even at a steady frame rate.
#define DEV_BUFS 8
#define DEV_FRAMES 512

typedef struct {
    int reserved;
    uint32_t samples;
    int mono;
    int16_t ring[RING * 2];
    volatile LONG64 wr, rd;   // frame counters
} ACh;

static ACh g_ch[NCH];
#ifdef __ANDROID__
#include <aaudio/AAudio.h>
#include <sys/resource.h>
static int16_t g_devbuf[1][DEV_FRAMES * 2];
#else
static HWAVEOUT g_wo;
static HANDLE g_evt;
static int16_t g_devbuf[DEV_BUFS][DEV_FRAMES * 2];
static WAVEHDR g_hdr[DEV_BUFS];
#endif

volatile uint32_t g_loud_tick;  // last time something audible was queued

static LONG64 fill(ACh *c) { return c->wr - c->rd; }

// sound that came too late, written every 5 seconds: "late from the game" means the game did not deliver in time
// (for example while it waited for the memory card), "gaps on the phone" means the phone ran out of sound to play
static volatile uint32_t g_late_all, g_spare;  // since the start; samples kept ready on top
static uint32_t g_late, g_late_frames, g_dry, g_loud;   // g_dry: the device had played everything (Windows), g_loud: samples the limiter had to turn down
extern uint32_t g_sas_clip, g_sas_peak, g_sas_cut;
#ifdef __ANDROID__
static AAudioStream *g_wo;
#endif
static void late_log(void) {
    static DWORD last;
    static int32_t xr0;
    DWORD now = GetTickCount();
    if (now - last < 5000) return;
    int32_t xr = 0, size = 0, cap = 0, burst = 0;
#ifdef __ANDROID__
    if (g_wo) { xr = AAudioStream_getXRunCount(g_wo); size = AAudioStream_getBufferSizeInFrames(g_wo); cap = AAudioStream_getBufferCapacityInFrames(g_wo); burst = AAudioStream_getFramesPerBurst(g_wo); }
#endif
    if (last) log_msg("sound: %u times late from the game (%.0f ms missing), %d gaps on the phone; buffer %d of %d, burst %d; %u kept ready",
                      g_late, g_late_frames / 44.1, xr - xr0, size, cap, burst, (unsigned)g_spare);
    if (last) log_msg("sound: device ran dry %u times; effects: peak %u, %u samples too loud, %u voices cut short; mix: %u samples too loud",
                      g_dry, g_sas_peak, g_sas_clip, g_sas_cut, g_loud);
    g_dry = g_sas_peak = g_sas_clip = g_sas_cut = g_loud = 0;
    xr0 = xr; g_late = g_late_frames = 0; last = now;
}

// Limiter instead of clipping: when music, crowd, voices and hits add up to more than 16 bits, the whole sound is turned
// down smoothly around the peak and comes back within about 100 ms. Cutting the peaks off (or bending them) sounds scratchy.
// Looks LIM_AHEAD frames (1.5 ms) ahead, so the sound is that much later. `x`: stereo sums, changed in place to <= `top`.
void audio_limit(Limiter *l, int32_t *x, int frames, int top) {
    for (int k = 0; k < frames; k++) {
        int p = l->pos;
        int32_t a = abs(x[k * 2]), b = abs(x[k * 2 + 1]);
        if (b > a) a = b;
        float need = a > top ? (float)top / (float)a : 1.f;
        int32_t dl = l->delay[p * 2], dr = l->delay[p * 2 + 1];
        l->delay[p * 2] = x[k * 2]; l->delay[p * 2 + 1] = x[k * 2 + 1];
        l->need[p] = need;
        l->pos = (p + 1) % LIM_AHEAD;
        if (need < 1.f) l->busy = LIM_AHEAD * 2 + 44100;
        if (l->busy) {
            l->busy--;
            float m = need;
            for (int i = 0; i < LIM_AHEAD; i++) if (l->need[i] < m) m = l->need[i];
            // l->down: how far it is turned down now; at once further, back with a time constant of 35 ms
            float want = 1.f - m;
            l->down = want > l->down ? want : l->down + (want - l->down) * (1.f / (44100 * .035f));
            l->ramp[p] = l->down;
            float s = 0;   // the mean over the look-ahead makes the way down a ramp that is complete when the peak comes out
            for (int i = 0; i < LIM_AHEAD; i++) s += l->ramp[i];
            float g = 1.f - s / LIM_AHEAD;
            if (!l->busy) { l->down = 0; memset(l->ramp, 0, sizeof(l->ramp)); }
            dl = (int32_t)((float)dl * g); dr = (int32_t)((float)dr * g);
        }
        x[k * 2] = dl > top ? top : (dl < -top ? -top : dl);
        x[k * 2 + 1] = dr > top ? top : (dr < -top ? -top : dr);
    }
}

// `rec`: the same at full volume for --record-audio, or NULL
static void mix_into(int16_t *out, int frames, int16_t *rec) {
    int32_t acc[DEV_FRAMES * 2];
    memset(acc, 0, sizeof(int32_t) * frames * 2);
    for (int i = 0; i < NCH; i++) {
        ACh *c = &g_ch[i];
        LONG64 avail = fill(c);
        int n = avail < frames ? (int)avail : frames;
        // a gap only counts when the sound goes on shortly after it (not when a sound simply ends)
        static uint8_t playing[NCH];
        static uint32_t gap[NCH];
        if (gap[i] && n > 0 && gap[i] < 44100 / 5) { g_late++; g_late_all++; g_late_frames += gap[i]; gap[i] = 0; }
        if (playing[i] && c->reserved && n < frames) gap[i] += frames - n;
        if (gap[i] >= 44100 / 5 || !c->reserved) gap[i] = 0;
        playing[i] = c->reserved && (n == frames || (playing[i] && gap[i]));
        LONG64 rd = c->rd;
        for (int k = 0; k < n; k++) {
            int idx = (int)((rd + k) % RING);
            acc[k * 2] += c->ring[idx * 2];
            acc[k * 2 + 1] += c->ring[idx * 2 + 1];
        }
        InterlockedExchange64(&c->rd, rd + n);
    }
    late_log();
    static Limiter lim;
    int up = g_cfg.vol_master > 100 ? g_cfg.vol_master : 100, down = g_cfg.vol_master < 100 ? g_cfg.vol_master : 100;
    for (int k = 0; k < frames * 2; k++) {
        if (up > 100) acc[k] = acc[k] * up / 100;
        if (abs(acc[k]) > 32000) g_loud++;
    }
    audio_limit(&lim, acc, frames, 32000);
    for (int k = 0; k < frames * 2; k++) {
        if (rec) rec[k] = (int16_t)acc[k];
        out[k] = (int16_t)(acc[k] * down / 100);
    }
}

// --record-audio: also write the final mix to bin\audio_capture.raw (s16 stereo 44.1 kHz, whatever the volume in the menu) for checks
int g_record_audio;
static FILE *g_rec;
static int16_t g_recbuf[DEV_FRAMES * 2];
static void record(const int16_t *s, int frames) {
    if (!g_record_audio) return;
    if (!g_rec) {
        char path[MAX_PATH];
        snprintf(path, sizeof(path), "%s\\audio_capture.raw", io_root());
        g_rec = fopen(path, "wb");
        if (!g_rec) { g_record_audio = 0; return; }
    }
    fwrite(s, 4, frames, g_rec);
    fflush(g_rec);
}

#ifdef __ANDROID__
extern volatile int g_audio_hold;  // platform_android.c: the app is in the background
// the device reports when it was disconnected (headphones); the writing thread opens it again
static AAudioStream *open_stream2(int big) {
    AAudioStreamBuilder *b = NULL;
    AAudioStream *st = NULL;
    if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return NULL;
    AAudioStreamBuilder_setSampleRate(b, 44100);
    AAudioStreamBuilder_setChannelCount(b, 2);
    AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
    AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);   // small pieces; the room is asked for below
    if (big) AAudioStreamBuilder_setBufferCapacityInFrames(b, 8192);
    AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_GAME);
    if (AAudioStreamBuilder_openStream(b, &st) != AAUDIO_OK) st = NULL;
    AAudioStreamBuilder_delete(b);
    if (st) {
        // with a large buffer some devices take the sound in very large pieces (the game's buffers then run dry): not then
        if (big && AAudioStream_getFramesPerBurst(st) > 1024) { AAudioStream_close(st); return NULL; }
        AAudioStream_setBufferSizeInFrames(st, big ? 4410 : DEV_FRAMES * 4);   // about 100 ms (or what the phone allows)
        if (AAudioStream_requestStart(st) != AAUDIO_OK) { AAudioStream_close(st); st = NULL; }
    }
    return st;
}
static AAudioStream *open_stream(void) {
    AAudioStream *s = open_stream2(1);
    return s ? s : open_stream2(0);
}
static void close_stream(void) {
    if (!g_wo) return;
    AAudioStream_requestStop(g_wo);
    AAudioStream_close(g_wo);
    g_wo = NULL;
}
// In the background the stream is closed and opened fresh on return. A stream left open while nothing is written
// can be stopped or taken over by Android after a few minutes; writes then return 0 frames without an error and the
// game stays silent until the app is restarted.
static DWORD WINAPI audio_thread(LPVOID p) {
    (void)p;
    if (setpriority(PRIO_PROCESS, 0, -19)) log_msg("audio: normal priority only");  // the urgent priority of sound threads
    int stuck = 0;
    for (;;) {
        if (g_audio_hold) {
            if (g_wo) { close_stream(); log_msg("audio: closed (app in the background)"); }
            Sleep(20);
            continue;
        }
        if (!g_wo) {
            if (!(g_wo = open_stream())) {
                // keep taking the queued sound so no game thread waits for room forever
                for (int i = 0; i < 17; i++) { mix_into(g_devbuf[0], DEV_FRAMES, NULL); Sleep(11); }
                continue;
            }
            stuck = 0;
            log_msg("audio: device opened again");
        }
        mix_into(g_devbuf[0], DEV_FRAMES, g_recbuf);
        record(g_recbuf, DEV_FRAMES);
        aaudio_result_t r = AAudioStream_write(g_wo, g_devbuf[0], DEV_FRAMES, 200000000);
        aaudio_stream_state_t st = AAudioStream_getState(g_wo);
        // an error, or the stream no longer plays (stopped, paused or disconnected by the system): open a new one
        if (r < 0 || (r == 0 && ++stuck >= 3) ||
            (st != AAUDIO_STREAM_STATE_STARTED && st != AAUDIO_STREAM_STATE_STARTING)) {
            log_msg("audio: device lost (result %d, state %d)", (int)r, (int)st);
            close_stream();
            Sleep(50);
        } else if (r > 0) stuck = 0;
    }
    return 0;
}
void audio_init(void) {
    g_wo = open_stream();
    if (!g_wo) log_msg("audio: no device yet, trying again");   // the thread keeps trying
    CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
}
#else
static DWORD WINAPI audio_thread(LPVOID p) {
    (void)p;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
    for (int i = 0; i < DEV_BUFS; i++) {
        mix_into(g_devbuf[i], DEV_FRAMES, NULL);
        waveOutWrite(g_wo, &g_hdr[i], sizeof(WAVEHDR));
    }
    for (;;) {
        WaitForSingleObject(g_evt, 50);
        int done = 0;
        for (int i = 0; i < DEV_BUFS; i++) done += (g_hdr[i].dwFlags & WHDR_DONE) != 0;
        if (done == DEV_BUFS) g_dry++;
        for (int i = 0; i < DEV_BUFS; i++) {
            if (g_hdr[i].dwFlags & WHDR_DONE) {
                mix_into(g_devbuf[i], DEV_FRAMES, g_recbuf);
                record(g_recbuf, DEV_FRAMES);
                g_hdr[i].dwFlags &= ~WHDR_DONE;
                waveOutWrite(g_wo, &g_hdr[i], sizeof(WAVEHDR));
            }
        }
    }
    return 0;
}

void audio_init(void) {
    WAVEFORMATEX wf = { 0 };
    wf.wFormatTag = WAVE_FORMAT_PCM;
    wf.nChannels = 2;
    wf.nSamplesPerSec = 44100;
    wf.wBitsPerSample = 16;
    wf.nBlockAlign = 4;
    wf.nAvgBytesPerSec = 44100 * 4;
    g_evt = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (waveOutOpen(&g_wo, WAVE_MAPPER, &wf, (DWORD_PTR)g_evt, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
        log_msg("audio: waveOutOpen failed, running silent");
        g_wo = NULL;
        return;
    }
    for (int i = 0; i < DEV_BUFS; i++) {
        g_hdr[i].lpData = (LPSTR)g_devbuf[i];
        g_hdr[i].dwBufferLength = sizeof(g_devbuf[i]);
        waveOutPrepareHeader(g_wo, &g_hdr[i], sizeof(WAVEHDR));
    }
    CreateThread(NULL, 0, audio_thread, NULL, 0, NULL);
}
#endif

// queue `n` frames from guest memory into channel `ch` with volumes 0..0x8000
static void push(ACh *c, uint32_t src, uint32_t n, int lvol, int rvol) {
    LONG64 wr = c->wr;
    int peak = 0;
    for (uint32_t k = 0; k < n; k++) {
        int l, r;
        if (c->mono) { l = r = (int16_t)RD16(src + k * 2); }
        else { l = (int16_t)RD16(src + k * 4); r = (int16_t)RD16(src + k * 4 + 2); }
        int idx = (int)((wr + k) % RING);
        c->ring[idx * 2] = (int16_t)(l * lvol / 0x8000);
        c->ring[idx * 2 + 1] = (int16_t)(r * rvol / 0x8000);
        int p1 = abs(c->ring[idx * 2]), p2 = abs(c->ring[idx * 2 + 1]);
        if (p1 > peak) peak = p1;
        if (p2 > peak) peak = p2;
    }
    if (peak > 48) g_loud_tick = GetTickCount();
    InterlockedExchange64(&c->wr, wr + n);
}

// While the game delivers its sound late, more of it is kept ready: 9 ms more each time, up to 44 ms. After 10 seconds
// without a gap it goes back step by step, so that effects are as quick as before.
static int spare(void) {
    static uint32_t seen;
    static DWORD at;
    static int more;
    DWORD now = GetTickCount();
    uint32_t late = g_late_all;
    if (late != seen) { seen = late; at = now; more = more + 384 > 1920 ? 1920 : more + 384; }
    else if (more && now - at > 10000) { more -= 384; at = now; }
    g_spare = more;
    return more;
}

typedef struct { ACh *c; LONG64 limit; } FillArg;
static int pred_room(void *a) { FillArg *f = (FillArg *)a; return fill(f->c) <= f->limit; }

static void output_blocking(Ctx *c, ACh *ch, uint32_t buf, int lvol, int rvol) {
    static int logged[NCH];
    int ci = (int)(ch - g_ch);
    if (logged[ci]++ == 200) {
        int peak = 0;
        for (uint32_t k = 0; k < ch->samples * (ch->mono ? 1 : 2); k++) { int s = abs((int16_t)RD16(buf + k * 2)); if (s > peak) peak = s; }
        log_msg("audio ch %d: %u samples %s vol %X/%X, buffer peak %d", ci, ch->samples, ch->mono ? "mono" : "stereo", lvol, rvol, peak);
    }
    // without a device we still pace by time
    if (!g_wo) { kernel_delay(c, ch->samples * 1000000u / 44100u, 0); RET(ch->samples); return; }
    FillArg fa = { ch, (LONG64)ch->samples + spare() };  // at most one more buffer queued, like the hardware
    if (fill(ch) > fa.limit) kernel_block_until(c, pred_room, &fa, 0, NULL);
    if (buf) push(ch, buf, ch->samples, lvol, rvol);
    RET(ch->samples);
}

static void sceAudioChReserve(Ctx *c) {
    int ch = (int)A0;
    if (ch < 0) { for (ch = 0; ch < 8 && g_ch[ch].reserved; ch++); }
    if (ch >= 8 || g_ch[ch].reserved) { RET(0x80260002); return; }
    g_ch[ch].reserved = 1;
    g_ch[ch].samples = A1;
    g_ch[ch].mono = A2 == 0x10;
    RET(ch);
}
static void sceAudioChRelease(Ctx *c) { if (A0 < 8) g_ch[A0].reserved = 0; RET(0); }
static void sceAudioOutputPannedBlocking(Ctx *c) {
    if (A0 >= 8 || !g_ch[A0].reserved) { RET(0x80260003); return; }
    output_blocking(c, &g_ch[A0], A3, (int)A1, (int)A2);
}
static void sceAudioOutputBlocking(Ctx *c) {
    if (A0 >= 8 || !g_ch[A0].reserved) { RET(0x80260003); return; }
    output_blocking(c, &g_ch[A0], A2, (int)A1, (int)A1);
}
static void sceAudioChangeChannelConfig(Ctx *c) { if (A0 < 8) g_ch[A0].mono = A1 == 0x10; RET(0); }
static void sceAudioChangeChannelVolume(Ctx *c) { RET(0); }
static void sceAudioSetChannelDataLen(Ctx *c) { if (A0 < 8) g_ch[A0].samples = A1; RET(0); }
static void sceAudioGetChannelRestLength(Ctx *c) { RET(A0 < NCH ? (uint32_t)fill(&g_ch[A0]) : 0); }
static void sceAudioOutput2Reserve(Ctx *c) { g_ch[8].reserved = 1; g_ch[8].samples = A0; g_ch[8].mono = 0; RET(0); }
static void sceAudioOutput2Release(Ctx *c) { g_ch[8].reserved = 0; RET(0); }
static void sceAudioOutput2OutputBlocking(Ctx *c) { output_blocking(c, &g_ch[8], A1, (int)A0, (int)A0); }
static void sceAudioOutput2ChangeLength(Ctx *c) { g_ch[8].samples = A0; RET(0); }
static void sceAudioOutput2GetRestSample(Ctx *c) { RET((uint32_t)fill(&g_ch[8])); }

void sas_register(void);
void atrac_register(void);

void audio_register(void) {
    static const HleReg regs[] = {
        { 0x5EC81C55, sceAudioChReserve }, { 0x6FC46853, sceAudioChRelease },
        { 0x13F592BC, sceAudioOutputPannedBlocking }, { 0x136CAF51, sceAudioOutputBlocking },
        { 0x95FD0C2D, sceAudioChangeChannelConfig }, { 0xB7E1D8E7, sceAudioChangeChannelVolume },
        { 0xCB2E439E, sceAudioSetChannelDataLen }, { 0xB011922F, sceAudioGetChannelRestLength },
        { 0x01562BA3, sceAudioOutput2Reserve }, { 0x43196845, sceAudioOutput2Release },
        { 0x2D53F36E, sceAudioOutput2OutputBlocking }, { 0x63F2889C, sceAudioOutput2ChangeLength },
        { 0x647CEF33, sceAudioOutput2GetRestSample },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
    sas_register();
    atrac_register();
}
