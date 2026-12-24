// sceSasCore: the PSP's software voice mixer. VAG (ADPCM) and noise voices with pitch, volume and
// ADSR envelopes, mixed into grain-sized stereo blocks. Reverb is accepted but not applied.
#include <stdlib.h>
#include <string.h>
#include "hle.h"
#include "log.h"
#include "settings.h"

#define MAXV 32

enum { ENV_OFF, ENV_ATTACK, ENV_DECAY, ENV_SUSTAIN, ENV_RELEASE };
enum { CURVE_LIN_INC, CURVE_LIN_DEC, CURVE_LIN_BENT, CURVE_EXP_DEC, CURVE_EXP_INC, CURVE_DIRECT };

typedef struct {
    int on, paused, ended, noise;
    uint32_t vag, vagsize;
    int loop;
    int pitch;           // 0x1000 = 1.0
    const uint8_t *host; // ps2char_sas: a sound of Jun's in place of the game's (host memory), played hscale (16.16) faster
    uint32_t hscale;
    int lvol, rvol;      // 0..0x1000
    // decoder
    int blk, nblocks, loopblk, vag_end;
    int16_t dec[28];
    int decpos;
    int s1, s2;
    int cur, next;
    uint32_t frac;
    uint32_t noise_lfsr, noise_freq;
    // envelope
    int env_state, level, env_counter;
    int ar, atype, dr, sr, stype, rr, rtype, sl;
} Voice;

typedef struct {
    uint32_t addr;
    int grain, maxv, outmode;
    Voice v[MAXV];
} SasCore;

static SasCore g_sas;
static Limiter g_lim;
uint32_t g_sas_clip, g_sas_peak, g_sas_cut;  // for the log (audio.c): samples too loud for 16 bits, highest sum, voices restarted while sounding

static const int k_f0[5] = { 0, 60, 115, 98, 122 };
static const int k_f1[5] = { 0, 0, -52, -55, -60 };

static void vag_decode_block(Voice *v) {
    if (v->vag_end || v->blk >= v->nblocks) { v->vag_end = 1; memset(v->dec, 0, sizeof(v->dec)); return; }
    uint32_t b = v->vag + (uint32_t)v->blk * 16;
    const uint8_t *hp = v->host ? v->host + v->blk * 16 : NULL;
#define VB(o) (hp ? (int)hp[o] : (int)RD8(b + (o)))
    int ps = VB(0), flags = VB(1);
    if (flags == 7) { v->vag_end = 1; memset(v->dec, 0, sizeof(v->dec)); return; }
    if (flags & 4) v->loopblk = v->blk;
    int shift = ps & 15, pred = (ps >> 4) & 15;
    if (pred > 4) pred = 0;
    if (shift > 12) shift = 9;
    for (int i = 0; i < 28; i++) {
        int byte = VB(2 + i / 2);
        int nib = (i & 1) ? (byte >> 4) : (byte & 15);
        int s = (int16_t)(nib << 12) >> shift;
        s += (v->s1 * k_f0[pred] + v->s2 * k_f1[pred]) >> 6;
        if (s > 32767) s = 32767;
        if (s < -32768) s = -32768;
        v->s2 = v->s1;
        v->s1 = s;
        v->dec[i] = (int16_t)s;
    }
    v->blk++;
    // end mark (bit 0): only with the repeat bit (bit 1, flags 3) does it jump back to the loop start.
    // Flags 1 means "end, mute" even when a loop start was marked: the game starts every voice with
    // looping allowed, so treating 1 as a loop kept one-shot sounds such as the crowd's applause running
    // forever (and the crowd kept clapping while the game saw the sound still playing).
    if (flags & 1) {
        if ((flags & 2) && v->loop && v->loopblk >= 0) v->blk = v->loopblk;
        else v->nblocks = v->blk;  // play this block, then end
    }
}

static int next_sample(Voice *v) {
    if (v->noise) {
        v->noise_lfsr = v->noise_lfsr * 1103515245u + 12345u;
        return (int16_t)(v->noise_lfsr >> 16);
    }
    if (v->decpos >= 28) {
        if (v->vag_end || v->blk >= v->nblocks) { v->ended = 1; return 0; }
        vag_decode_block(v);
        v->decpos = 0;
    }
    return v->dec[v->decpos++];
}

// PSX/PSP style envelope stepping
static void env_tick(Voice *v, int rate, int curve) {
    if (curve == CURVE_DIRECT) return;
    int inc = curve == CURVE_LIN_INC || curve == CURVE_LIN_BENT || curve == CURVE_EXP_INC;
    int expo = curve == CURVE_LIN_BENT || curve == CURVE_EXP_DEC || curve == CURVE_EXP_INC;
    int shift = rate >> 2;
    int step = inc ? 7 - (rate & 3) : -8 + (rate & 3);
    if (shift < 11) step <<= (11 - shift);
    int cycles = shift > 11 ? 1 << (shift - 11 > 20 ? 20 : shift - 11) : 1;
    if (expo && inc && v->level > 0x6000) cycles <<= 2;
    if (expo && !inc) step = step * v->level >> 15;
    if (++v->env_counter < cycles) return;
    v->env_counter = 0;
    v->level += step;
    if (v->level > 0x7FFF) v->level = 0x7FFF;
    if (v->level < 0) v->level = 0;
}

static void env_update(Voice *v) {
    switch (v->env_state) {
    case ENV_ATTACK:
        env_tick(v, v->ar, v->atype);
        if (v->level >= 0x7FFF) { v->level = 0x7FFF; v->env_state = ENV_DECAY; }
        break;
    case ENV_DECAY: {
        int target = (v->sl + 1) << 11;
        env_tick(v, v->dr << 2, CURVE_EXP_DEC);
        if (v->level <= target) { v->level = target > 0x7FFF ? 0x7FFF : target; v->env_state = ENV_SUSTAIN; }
        break;
    }
    case ENV_SUSTAIN: env_tick(v, v->sr, v->stype); break;
    case ENV_RELEASE:
        env_tick(v, v->rr << 2, v->rtype);
        if (v->level <= 0) { v->level = 0; v->env_state = ENV_OFF; v->on = 0; v->ended = 1; }
        break;
    default: break;
    }
}

static void set_default_env(Voice *v) {
    v->ar = 0; v->atype = CURVE_LIN_INC; v->dr = 0; v->sl = 15; v->sr = 0x7F; v->stype = CURVE_LIN_INC;
    v->rr = 0; v->rtype = CURVE_LIN_DEC;
}

static void mix(int16_t *outbuf, uint32_t inaddr, int lmix, int rmix, int grain) {
    int32_t acc[2048 * 2];
    if (grain > 2048) grain = 2048;
    memset(acc, 0, sizeof(int32_t) * grain * 2);
    for (int i = 0; i < g_sas.maxv; i++) {
        Voice *v = &g_sas.v[i];
        if (!v->on || v->paused) continue;
        uint32_t inc = (uint32_t)v->pitch << 4;  // 0x1000 -> 0x10000
        if (v->hscale) inc = (uint32_t)((uint64_t)inc * v->hscale >> 16);        for (int k = 0; k < grain; k++) {
            int s = v->cur + (int)(((int64_t)(v->next - v->cur) * (int64_t)v->frac) >> 16);
            v->frac += inc;
            while (v->frac >= 0x10000) { v->frac -= 0x10000; v->cur = v->next; v->next = next_sample(v); }
            env_update(v);
            int e = s * v->level >> 15;
            acc[k * 2] += e * v->lvol >> 12;
            acc[k * 2 + 1] += e * v->rvol >> 12;
            if (!v->on) break;
        }
        if (v->ended && v->env_state != ENV_RELEASE) { v->on = 0; v->env_state = ENV_OFF; v->level = 0; }
    }
    int vol = g_cfg.vol_sfx;  // menu: effects volume
    for (int k = 0; k < grain * 2; k++) {
        int32_t s = vol == 100 ? acc[k] : acc[k] * vol / 100;
        if (inaddr) s += ((int16_t)RD16(inaddr + k * 2)) * ((k & 1) ? rmix : lmix) >> 12;
        acc[k] = s;
        uint32_t a = (uint32_t)abs(s);
        if (a > g_sas_peak) g_sas_peak = a;
        if (a > 32767) g_sas_clip++;
    }
    audio_limit(&g_lim, acc, grain, 31000);
    for (int k = 0; k < grain * 2; k++) outbuf[k] = (int16_t)acc[k];
}

static Voice *voice(Ctx *c, uint32_t idx) {
    if (idx >= MAXV) { RET(0x80420010); return NULL; }  // INVALID_VOICE
    return &g_sas.v[idx];
}

static void __sceSasInit(Ctx *c) {
    memset(&g_sas, 0, sizeof(g_sas));
    g_sas.addr = A0;
    g_sas.grain = (int)A1;
    g_sas.maxv = (int)A2 > MAXV ? MAXV : (int)A2;
    g_sas.outmode = (int)A3;
    for (int i = 0; i < MAXV; i++) { set_default_env(&g_sas.v[i]); g_sas.v[i].pitch = 0x1000; g_sas.v[i].ended = 1; }
    log_msg("SAS init: grain %d voices %d mode %d rate %u", g_sas.grain, g_sas.maxv, g_sas.outmode, T0);
    RET(0);
}
static void __sceSasCore(Ctx *c) {
    int16_t tmp[2048 * 2];
    int g = g_sas.grain > 2048 ? 2048 : g_sas.grain;
    mix(tmp, 0, 0, 0, g);
    memcpy(ADDR(A1), tmp, (size_t)g * 4);
    RET(0);
}
static void __sceSasCoreWithMix(Ctx *c) {
    int16_t tmp[2048 * 2];
    int g = g_sas.grain > 2048 ? 2048 : g_sas.grain;
    mix(tmp, A1, (int)A2, (int)A3, g);
    memcpy(ADDR(A1), tmp, (size_t)g * 4);
    RET(0);
}
static void __sceSasSetVoice(Ctx *c) {
    Voice *v = voice(c, A1);
    if (!v) return;
    v->vag = A2; v->vagsize = A3; v->loop = (int)T0; v->noise = 0;
    RET(0);
}
static void __sceSasSetNoise(Ctx *c) {
    Voice *v = voice(c, A1);
    if (!v) return;
    v->noise = 1; v->noise_freq = A2; v->noise_lfsr = 0x1234567;
    RET(0);
}
static void __sceSasSetPitch(Ctx *c) {
    Voice *v = voice(c, A1);
    if (!v) return;
    v->pitch = (int)A2 > 0x4000 ? 0x4000 : (int)A2;
    RET(0);
}
static void __sceSasSetVolume(Ctx *c) {
    Voice *v = voice(c, A1);
    if (!v) return;
    v->lvol = (int)A2; v->rvol = (int)A3;
    RET(0);
}
static void __sceSasSetKeyOn(Ctx *c) {
    Voice *v = voice(c, A1);
    if (!v) return;
    if (v->on && abs(v->cur) * (v->level >> 7) >> 8 > 1000) g_sas_cut++;
    v->on = 1; v->paused = 0; v->ended = 0;
    v->blk = 0; v->nblocks = (int)(v->vagsize / 16); v->loopblk = -1; v->vag_end = 0;
    {
        int ps2char_sas(uint32_t vag, uint32_t size, const uint8_t **host, uint32_t *n, uint32_t *scale);
        uint32_t n;
        v->host = NULL; v->hscale = 0;
        if (ps2char_sas(v->vag, v->vagsize, &v->host, &n, &v->hscale)) {
            v->nblocks = (int)(n / 16);
        }
    }
    v->decpos = 28; v->s1 = v->s2 = 0; v->frac = 0;
    v->cur = 0; v->next = next_sample(v);
    v->env_state = ENV_ATTACK; v->level = 0; v->env_counter = 0;
    RET(0);
}
static void __sceSasSetKeyOff(Ctx *c) {
    Voice *v = voice(c, A1);
    if (!v) return;
    if (v->on) { v->env_state = ENV_RELEASE; v->env_counter = 0; }
    RET(0);
}
static void __sceSasSetPause(Ctx *c) {
    for (int i = 0; i < MAXV; i++) if (A1 & (1u << i)) g_sas.v[i].paused = A2 != 0;
    RET(0);
}
static void __sceSasSetSimpleADSR(Ctx *c) {
    Voice *v = voice(c, A1);
    if (!v) return;
    uint32_t e1 = A2, e2 = A3;
    v->ar = (e1 >> 8) & 0x7F;
    v->atype = (e1 & 0x8000) ? CURVE_LIN_BENT : CURVE_LIN_INC;
    v->dr = (e1 >> 4) & 15;
    v->sl = e1 & 15;
    v->sr = (e2 >> 6) & 0x7F;
    switch ((e2 >> 14) & 3) {
    case 0: v->stype = CURVE_LIN_INC; break;
    case 1: v->stype = CURVE_LIN_BENT; break;
    case 2: v->stype = CURVE_LIN_DEC; break;
    default: v->stype = CURVE_EXP_DEC; break;
    }
    v->rr = e2 & 0x1F;
    v->rtype = (e2 & 0x20) ? CURVE_EXP_DEC : CURVE_LIN_DEC;
    RET(0);
}
static void __sceSasGetEndFlag(Ctx *c) {
    uint32_t f = 0;
    for (int i = 0; i < MAXV; i++) if (!g_sas.v[i].on) f |= 1u << i;
    RET(f);
}
static void __sceSasGetEnvelopeHeight(Ctx *c) {
    Voice *v = voice(c, A1);
    if (!v) return;
    RET((uint32_t)v->level << 15);
}
static void __sceSasGetOutputmode(Ctx *c) { RET(g_sas.outmode); }
static void ret0(Ctx *c) { RET(0); }

void sas_register(void) {
    static const HleReg regs[] = {
        { 0x42778A9F, __sceSasInit }, { 0xA3589D81, __sceSasCore }, { 0x50A14DFC, __sceSasCoreWithMix },
        { 0x99944089, __sceSasSetVoice }, { 0xB7660A23, __sceSasSetNoise }, { 0xAD84D37F, __sceSasSetPitch },
        { 0x440CA7D8, __sceSasSetVolume }, { 0x76F01ACA, __sceSasSetKeyOn }, { 0xA0CF2FA4, __sceSasSetKeyOff },
        { 0x787D04D5, __sceSasSetPause }, { 0xCBCD4F79, __sceSasSetSimpleADSR }, { 0x68A46B95, __sceSasGetEndFlag },
        { 0x74AE582A, __sceSasGetEnvelopeHeight }, { 0xE175EF66, __sceSasGetOutputmode },
        // reverb: accepted, not applied
        { 0x33D4AB37, ret0 }, { 0x267A6DD2, ret0 }, { 0xD5A229C9, ret0 }, { 0xF983B186, ret0 },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
