// Software renderer for the PSP GE: vertex decode, transform/lighting, clipping, rasterisation,
// texturing (incl. swizzle, CLUT, DXT), alpha/depth test, blending, clear mode.
#include <stddef.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "ge.h"
#include "hle.h"
#include "log.h"
#include "settings.h"

#define R(x) (g_ge.regs[x])

static float f24(uint32_t d) { union { uint32_t u; float f; } x; x.u = d << 8; return x.f; }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ---------------------------------------------------------------- state helpers

typedef struct { float x, y, z, w; float u, v; float r, g, b, a; float fog; float wp[3], wn[3], base[3], lit; } Vtx;  // clip space + attrs (ps2char.c: PVtx)
// from wp on only for the remastered look: place and normal in the world, colour before the game's light, lit: the game lights it
static int g_rm_on;  // the remastered look collects its data (remaster.inc)

static uint32_t g_clut[256 * 4];  // up to 1KB of CLUT data (as raw bytes in u32)
static uint32_t g_clut_gen;       // bumped on every CLUT load
static uint64_t g_stat_prims;

static void render_flush_queue(void);
static void render_start_workers(void);
// Vulkan backend (render_vk.inc, included at the end of this file)
extern int g_gpu;
extern int g_debug;
static void vk_flush(void);
static void vk_download_all(void);
static int vk_block_transfer(uint32_t src, uint32_t dst, uint32_t sw, uint32_t dw, uint32_t sx, uint32_t sy,
                             uint32_t dx, uint32_t dy, uint32_t w, uint32_t h, uint32_t bpp);
static int g_gpu_res_req;
void render_init(void) { render_start_workers(); }
int render_bbox_visible(void) { return 1; }
void render_flush(void) { render_flush_queue(); }
static int g_readback;  // hook_portrait

// ---------------------------------------------------------------- vertex decoding

typedef struct {
    float pos[3], uv[2], nrm[3], col[4], w[8];
    int hascol;
} RawVtx;

static int vt_size_of(int fmt, int n1, int n2, int n4) { return fmt == 1 ? n1 : fmt == 2 ? n2 : fmt == 3 ? n4 : 0; }

typedef struct {
    int tc, col, nrm, pos, wt, idx, nweights, nmorph, through;
    int off_w, off_tc, off_col, off_nrm, off_pos, size;
} VtxFmt;

static void vfmt_decode(uint32_t vt, VtxFmt *f) {
    memset(f, 0, sizeof(*f));
    f->tc = vt & 3; f->col = (vt >> 2) & 7; f->nrm = (vt >> 5) & 3; f->pos = (vt >> 7) & 3;
    f->wt = (vt >> 9) & 3; f->idx = (vt >> 11) & 3; f->nweights = ((vt >> 14) & 7) + 1;
    f->nmorph = ((vt >> 18) & 7) + 1; f->through = (vt >> 23) & 1;
    int off = 0, maxal = 1;
#define ALIGN(a) do { off = (off + (a) - 1) & ~((a) - 1); if ((a) > maxal) maxal = (a); } while (0)
    if (f->wt) { int s = vt_size_of(f->wt, 1, 2, 4); ALIGN(s); f->off_w = off; off += s * f->nweights; }
    if (f->tc) { int s = vt_size_of(f->tc, 1, 2, 4); ALIGN(s); f->off_tc = off; off += s * 2; }
    if (f->col) { int s = f->col == 7 ? 4 : 2; ALIGN(s); f->off_col = off; off += s; }
    if (f->nrm) { int s = vt_size_of(f->nrm, 1, 2, 4); ALIGN(s); f->off_nrm = off; off += s * 3; }
    if (f->pos) { int s = vt_size_of(f->pos, 1, 2, 4); ALIGN(s); f->off_pos = off; off += s * 3; }
    off = (off + maxal - 1) & ~(maxal - 1);
    f->size = off;
#undef ALIGN
}

static float rd_comp(uint32_t a, int fmt, int sgn, float norm) {
    switch (fmt) {
    case 1: return sgn ? (int8_t)RD8(a) / norm : RD8(a) / norm;
    case 2: return sgn ? (int16_t)RD16(a) / norm : RD16(a) / norm;
    default: { uint32_t u = RD32(a); float f; memcpy(&f, &u, 4); return f; }
    }
}

static void decode_color(uint32_t a, int fmt, float *c) {
    uint32_t p;
    switch (fmt) {
    case 4: p = RD16(a); c[0] = (p & 31) / 31.f; c[1] = ((p >> 5) & 63) / 63.f; c[2] = ((p >> 11) & 31) / 31.f; c[3] = 1; break;
    case 5: p = RD16(a); c[0] = (p & 31) / 31.f; c[1] = ((p >> 5) & 31) / 31.f; c[2] = ((p >> 10) & 31) / 31.f; c[3] = (p >> 15) ? 1.f : 0.f; break;
    case 6: p = RD16(a); c[0] = (p & 15) / 15.f; c[1] = ((p >> 4) & 15) / 15.f; c[2] = ((p >> 8) & 15) / 15.f; c[3] = ((p >> 12) & 15) / 15.f; break;
    default: p = RD32(a); c[0] = (p & 255) / 255.f; c[1] = ((p >> 8) & 255) / 255.f; c[2] = ((p >> 16) & 255) / 255.f; c[3] = (p >> 24) / 255.f; break;
    }
}

static void read_vertex(uint32_t base, const VtxFmt *f, RawVtx *o) {
    memset(o, 0, sizeof(*o));
    int thr = f->through;
    for (int m = 0; m < f->nmorph; m++) {
        uint32_t a = base + m * f->size;
        float mw = f->nmorph > 1 ? f24(R(GE_MORPHWEIGHT0 + m)) : 1.0f;
        if (f->wt && m == 0) {
            int s = vt_size_of(f->wt, 1, 2, 4);
            for (int i = 0; i < f->nweights; i++)
                o->w[i] = rd_comp(a + f->off_w + i * s, f->wt, 0, f->wt == 1 ? 128.f : 32768.f);
        }
        if (f->tc) {
            int s = vt_size_of(f->tc, 1, 2, 4);
            float n = thr ? 1.f : (f->tc == 1 ? 128.f : 32768.f);
            for (int i = 0; i < 2; i++) o->uv[i] += mw * rd_comp(a + f->off_tc + i * s, f->tc, 0, n);
        }
        if (f->col) {
            float c[4];
            decode_color(a + f->off_col, f->col, c);
            for (int i = 0; i < 4; i++) o->col[i] += mw * c[i];
            o->hascol = 1;
        }
        if (f->nrm) {
            int s = vt_size_of(f->nrm, 1, 2, 4);
            float n = f->nrm == 1 ? 127.f : 32767.f;
            for (int i = 0; i < 3; i++) o->nrm[i] += mw * rd_comp(a + f->off_nrm + i * s, f->nrm, 1, n);
        }
        if (f->pos) {
            int s = vt_size_of(f->pos, 1, 2, 4);
            for (int i = 0; i < 3; i++) {
                float v;
                if (thr) {
                    if (f->pos == 3) v = rd_comp(a + f->off_pos + i * s, 3, 1, 1);
                    else if (i == 2) v = (float)(f->pos == 1 ? RD8(a + f->off_pos + i * s) : RD16(a + f->off_pos + i * s));
                    else v = (float)(f->pos == 1 ? (int8_t)RD8(a + f->off_pos + i * s) : (int16_t)RD16(a + f->off_pos + i * s));
                } else v = rd_comp(a + f->off_pos + i * s, f->pos, 1, f->pos == 1 ? 128.f : 32768.f);
                o->pos[i] += mw * v;
            }
        }
    }
}

// ---------------------------------------------------------------- transform + lighting

static void mul43(const float *m, const float *in, float *out, int point) {
    float w = point ? 1.f : 0.f;
    out[0] = in[0] * m[0] + in[1] * m[3] + in[2] * m[6] + w * m[9];
    out[1] = in[0] * m[1] + in[1] * m[4] + in[2] * m[7] + w * m[10];
    out[2] = in[0] * m[2] + in[1] * m[5] + in[2] * m[8] + w * m[11];
}

static void unpack_rgb(uint32_t c, float *o) { o[0] = (c & 255) / 255.f; o[1] = ((c >> 8) & 255) / 255.f; o[2] = ((c >> 16) & 255) / 255.f; }

static void light_vertex(const float *wpos, const float *wn, float *col /* in: vertex color, out: lit */) {
    uint32_t upd = R(GE_MATERIALUPDATE);
    float matamb[4], matdif[3], matspe[3], emis[3], gamb[3];
    unpack_rgb(R(GE_MATERIALAMBIENT), matamb);
    matamb[3] = (R(GE_MATERIALALPHA) & 255) / 255.f;
    unpack_rgb(R(GE_MATERIALDIFFUSE), matdif);
    unpack_rgb(R(GE_MATERIALSPECULAR), matspe);
    unpack_rgb(R(GE_MATERIALEMISSIVE), emis);
    unpack_rgb(R(GE_AMBIENTCOLOR), gamb);
    float gamba = (R(GE_AMBIENTALPHA) & 255) / 255.f;
    if (upd & 1) { memcpy(matamb, col, sizeof(float) * 4); }
    if (upd & 2) memcpy(matdif, col, sizeof(float) * 3);
    if (upd & 4) memcpy(matspe, col, sizeof(float) * 3);
    float out[4] = { emis[0] + gamb[0] * matamb[0], emis[1] + gamb[1] * matamb[1], emis[2] + gamb[2] * matamb[2],
                     gamba * matamb[3] };
    float n[3] = { wn[0], wn[1], wn[2] };
    float nl = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    if (nl > 0) { n[0] /= nl; n[1] /= nl; n[2] /= nl; }
    if (R(GE_REVERSENORMAL) & 1) { n[0] = -n[0]; n[1] = -n[1]; n[2] = -n[2]; }
    for (int l = 0; l < 4; l++) {
        if (!(R(0x18 + l) & 1)) continue;
        uint32_t lt = R(0x5F + l);
        int type = (lt >> 8) & 3, comp = lt & 3;
        float lp[3] = { f24(R(0x63 + l * 3)), f24(R(0x64 + l * 3)), f24(R(0x65 + l * 3)) };
        float L[3];
        float att = 1.f;
        if (type == 0) { L[0] = lp[0]; L[1] = lp[1]; L[2] = lp[2]; }
        else {
            L[0] = lp[0] - wpos[0]; L[1] = lp[1] - wpos[1]; L[2] = lp[2] - wpos[2];
            float d = sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
            float ka = f24(R(0x7B + l * 3)), kb = f24(R(0x7C + l * 3)), kc = f24(R(0x7D + l * 3));
            float den = ka + kb * d + kc * d * d;
            att = den > 0 ? 1.f / den : 1.f;
            if (att > 1.f) att = 1.f;
        }
        float ll = sqrtf(L[0] * L[0] + L[1] * L[1] + L[2] * L[2]);
        if (ll > 0) { L[0] /= ll; L[1] /= ll; L[2] /= ll; }
        float ndl = n[0] * L[0] + n[1] * L[1] + n[2] * L[2];
        if (ndl < 0) ndl = 0;
        if (comp == 2) ndl = powf(ndl, f24(R(0x5B)));
        if (type == 2) {
            float sd[3] = { f24(R(0x6F + l * 3)), f24(R(0x70 + l * 3)), f24(R(0x71 + l * 3)) };
            float sl = sqrtf(sd[0] * sd[0] + sd[1] * sd[1] + sd[2] * sd[2]);
            if (sl > 0) { sd[0] /= sl; sd[1] /= sl; sd[2] /= sl; }
            float sp = -(L[0] * sd[0] + L[1] * sd[1] + L[2] * sd[2]);
            float cut = f24(R(0x8B + l));
            att *= sp >= cut ? powf(sp > 0 ? sp : 0, f24(R(0x87 + l))) : 0.f;
        }
        float lac[3], ldc[3], lsc[3];
        unpack_rgb(R(0x8F + l * 3), lac);
        unpack_rgb(R(0x90 + l * 3), ldc);
        unpack_rgb(R(0x91 + l * 3), lsc);
        for (int i = 0; i < 3; i++) out[i] += att * (lac[i] * matamb[i] + ldc[i] * matdif[i] * ndl);
        if (comp == 1 && ndl > 0) {
            float H[3] = { L[0], L[1], L[2] + 1.f };
            float hl = sqrtf(H[0] * H[0] + H[1] * H[1] + H[2] * H[2]);
            float ndh = hl > 0 ? (n[0] * H[0] + n[1] * H[1] + n[2] * H[2]) / hl : 0;
            if (ndh > 0) {
                float s = powf(ndh, f24(R(0x5B)));
                for (int i = 0; i < 3; i++) out[i] += att * lsc[i] * matspe[i] * s;
            }
        }
    }
    for (int i = 0; i < 4; i++) col[i] = out[i] > 1.f ? 1.f : (out[i] < 0 ? 0 : out[i]);
}

static void transform(const RawVtx *in, const VtxFmt *f, Vtx *o) {
    if (f->through) {
        o->x = in->pos[0]; o->y = in->pos[1]; o->z = in->pos[2]; o->w = 1.f;
        o->u = in->uv[0]; o->v = in->uv[1];
    } else {
        float p[3] = { in->pos[0], in->pos[1], in->pos[2] }, nrm[3] = { in->nrm[0], in->nrm[1], in->nrm[2] };
        if (f->wt) {  // skinning
            float sp[3] = { 0 }, sn[3] = { 0 };
            for (int i = 0; i < f->nweights; i++) {
                float t[3], tn[3];
                mul43(&g_ge.bone[i * 12], p, t, 1);
                mul43(&g_ge.bone[i * 12], nrm, tn, 0);
                for (int k = 0; k < 3; k++) { sp[k] += t[k] * in->w[i]; sn[k] += tn[k] * in->w[i]; }
            }
            memcpy(p, sp, sizeof(p));
            memcpy(nrm, sn, sizeof(nrm));
        }
        float wp[3], wn[3], vp[3];
        mul43(g_ge.world, p, wp, 1);
        mul43(g_ge.world, nrm, wn, 0);
        mul43(g_ge.view, wp, vp, 1);
        if (g_rm_on) {
            float l = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
            if (R(GE_REVERSENORMAL) & 1) l = -l;
            for (int k = 0; k < 3; k++) { o->wp[k] = wp[k]; o->wn[k] = f->nrm && l != 0 ? wn[k] / l : 0; }
            if (in->hascol) memcpy(o->base, in->col, sizeof(o->base));
            else unpack_rgb(R(GE_MATERIALAMBIENT), o->base);
            o->lit = R(GE_LIGHTINGENABLE) & 1;
        }
        const float *m = g_ge.proj;
        o->x = vp[0] * m[0] + vp[1] * m[4] + vp[2] * m[8] + m[12];
        o->y = vp[0] * m[1] + vp[1] * m[5] + vp[2] * m[9] + m[13];
        o->z = vp[0] * m[2] + vp[1] * m[6] + vp[2] * m[10] + m[14];
        o->w = vp[0] * m[3] + vp[1] * m[7] + vp[2] * m[11] + m[15];
        // texture coordinates
        int mapmode = R(GE_TEXMAPMODE) & 3;
        if (mapmode == 0) {
            o->u = in->uv[0] * f24(R(GE_TEXSCALEU)) + f24(R(GE_TEXOFFSETU));
            o->v = in->uv[1] * f24(R(GE_TEXSCALEV)) + f24(R(GE_TEXOFFSETV));
        } else if (mapmode == 1) {
            int src = (R(GE_TEXMAPMODE) >> 8) & 3;
            float s[3] = { 0, 0, 0 };
            if (src == 0) { s[0] = p[0]; s[1] = p[1]; s[2] = p[2]; }
            else if (src == 1) { s[0] = in->uv[0]; s[1] = in->uv[1]; }
            else { s[0] = nrm[0]; s[1] = nrm[1]; s[2] = nrm[2]; }
            float t[3];
            mul43(g_ge.tgen, s, t, src == 0 || src == 1);
            o->u = t[2] != 0 ? t[0] / t[2] : t[0];
            o->v = t[2] != 0 ? t[1] / t[2] : t[1];
        } else {  // environment map from light directions
            float nl = sqrtf(wn[0] * wn[0] + wn[1] * wn[1] + wn[2] * wn[2]);
            float n[3] = { nl ? wn[0] / nl : 0, nl ? wn[1] / nl : 0, nl ? wn[2] / nl : 1 };
            int l0 = (R(GE_TEXSHADELS)) & 3, l1 = (R(GE_TEXSHADELS) >> 8) & 3;
            float a[3] = { f24(R(0x63 + l0 * 3)), f24(R(0x64 + l0 * 3)), f24(R(0x65 + l0 * 3)) };
            float b[3] = { f24(R(0x63 + l1 * 3)), f24(R(0x64 + l1 * 3)), f24(R(0x65 + l1 * 3)) };
            o->u = (1.f + (n[0] * a[0] + n[1] * a[1] + n[2] * a[2])) * 0.5f;
            o->v = (1.f + (n[0] * b[0] + n[1] * b[1] + n[2] * b[2])) * 0.5f;
        }
        if (R(GE_LIGHTINGENABLE) & 1) {
            float col[4];
            if (in->hascol) memcpy(col, in->col, sizeof(col));
            else { unpack_rgb(R(GE_MATERIALAMBIENT), col); col[3] = (R(GE_MATERIALALPHA) & 255) / 255.f; }
            light_vertex(wp, wn, col);
            o->r = col[0]; o->g = col[1]; o->b = col[2]; o->a = col[3];
            return;
        }
    }
    if (in->hascol) { o->r = in->col[0]; o->g = in->col[1]; o->b = in->col[2]; o->a = in->col[3]; }
    else {
        float c[3];
        unpack_rgb(R(GE_MATERIALAMBIENT), c);
        o->r = c[0]; o->g = c[1]; o->b = c[2]; o->a = (R(GE_MATERIALALPHA) & 255) / 255.f;
    }
}

// ---------------------------------------------------------------- textures

#include "xxhash.inc"

// The compiler calls the C library for these; the round figures of the new look need them a million times per second.
static inline float fast_minf(float a, float b) { return a < b || b != b ? a : b; }
static inline float fast_maxf(float a, float b) { return a > b || b != b ? a : b; }
#undef fminf
#undef fmaxf
#define fminf fast_minf
#define fmaxf fast_maxf

typedef struct {
    uint32_t addr, bufw;
    int w, h, fmt, swz;
} TexLevel;

typedef struct {
    uint32_t fb, fbw, zb, zbw;
    int fbfmt;
    int sx1, sy1, sx2, sy2;
    int clear, clear_flags;
    int tex, texfunc, texalpha, dbl;
    int atest, afunc, aref, amask;
    int ztest, zfunc, zwrite;
    int blend, bsrc, bdst, beq;
    uint32_t fixa, fixb;
    uint32_t mask_rgb, mask_a;
    uint32_t envc;
    int fog;
    float fogend, fogslope;
    uint32_t fogcol;
} Pipe;

// Complete pixel-pipeline state of one primitive. The GE thread builds it in g_ds; queued primitives
// keep a copy, and the rasteriser threads read it through the thread-local pointer S.
typedef struct {
    Pipe P;
    TexLevel tex;
    uint32_t rowbytes, bpr;      // texture bytes per row, swizzle blocks per row
    int wrap_u, wrap_v, linear;
    uint32_t clut_shift, clut_mask, clut_start;
    const uint32_t *clut32;      // CLUT converted to RGBA8888 (snapshot in the pool)
    uint32_t clut_id;            // its checksum in the names of texture packs (texpack.inc)
} DS;
static DS g_ds;
// What every thread has of its own, in one place: each separate variable would cost a call of the system per use (Android).
static _Thread_local struct {
    const DS *s;                 // S: the state being drawn with
    struct Rec *rec;             // t_rec: where commands go instead of the queue
    int nrm;                     // g_rm_nrm: the primitive being drawn has normals of its own; above 1: and 1 + a material of remaster_figure.inc
    int ylo, yhi;                // t_ylo, t_yhi: rows this thread fills
} g_own = { &g_ds, NULL, 0, 0, 1 << 20 };
#define S g_own.s
#define t_rec g_own.rec
#define g_rm_nrm g_own.nrm
#define t_ylo g_own.ylo
#define t_yhi g_own.yhi

// CLUT snapshots for queued primitives; reset after every flush
#define CLUT_POOL 1024
static uint32_t g_clut_pool[CLUT_POOL][512];
static int g_clut_pool_n;
static uint32_t g_clut_epoch;  // counts how often the pool was recycled
static uint32_t g_clut_last_gen = 0xFFFFFFFFu, g_clut_last_fmt = 0xFFFFFFFFu;
static uint32_t g_clut_bytes, g_clut_id_gen = 0xFFFFFFFFu, g_clut_id_cf;  // loaded last; what clut_id was made for
static void render_flush_queue(void);
static int g_ncmds;  // queued primitives (see the deferred drawing section)
static uint32_t g_pending_lo = 0xFFFFFFFFu, g_pending_hi;  // VRAM range written by queued primitives
static uint32_t *clut_pool_alloc(void) {
    if (g_clut_pool_n >= CLUT_POOL) render_flush_queue();
    return g_clut_pool[g_clut_pool_n++];
}

static uint32_t clut_lookup(uint32_t idx) {
    uint32_t cf = R(GE_CLUTFORMAT);
    int fmt = cf & 3, shift = (cf >> 2) & 31, mask = (cf >> 8) & 255, start = (cf >> 16) & 31;
    idx = ((idx >> shift) & mask) | (start << 4);
    const uint8_t *cl = (const uint8_t *)g_clut;
    if (fmt == 3) { uint32_t v; memcpy(&v, cl + (idx & 255) * 4, 4); return v; }
    uint16_t p;
    memcpy(&p, cl + (idx & 511) * 2, 2);
    uint32_t r, g, b, a;
    switch (fmt) {
    case 0: r = (p & 31) << 3; g = ((p >> 5) & 63) << 2; b = ((p >> 11) & 31) << 3; a = 255; break;
    case 1: r = (p & 31) << 3; g = ((p >> 5) & 31) << 3; b = ((p >> 10) & 31) << 3; a = (p >> 15) ? 255 : 0; break;
    default: r = (p & 15) * 17; g = ((p >> 4) & 15) * 17; b = ((p >> 8) & 15) * 17; a = ((p >> 12) & 15) * 17; break;
    }
    return r | (g << 8) | (b << 16) | (a << 24);
}

// CLUT entry i (already indexed) converted to RGBA8888
static uint32_t clut_lookup_raw(uint32_t i, int fmt) {
    const uint8_t *cl = (const uint8_t *)g_clut;
    if (fmt == 3) { uint32_t v; memcpy(&v, cl + (i & 255) * 4, 4); return v; }
    uint16_t p;
    memcpy(&p, cl + (i & 511) * 2, 2);
    uint32_t r, g, b, a;
    switch (fmt) {
    case 0: r = (p & 31) << 3; g = ((p >> 5) & 63) << 2; b = ((p >> 11) & 31) << 3; a = 255; break;
    case 1: r = (p & 31) << 3; g = ((p >> 5) & 31) << 3; b = ((p >> 10) & 31) << 3; a = (p >> 15) ? 255 : 0; break;
    default: r = (p & 15) * 17; g = ((p >> 4) & 15) * 17; b = ((p >> 8) & 15) * 17; a = ((p >> 12) & 15) * 17; break;
    }
    return r | (g << 8) | (b << 16) | (a << 24);
}

static uint32_t c16(uint16_t p, int fmt) {
    uint32_t r, g, b, a;
    switch (fmt) {
    case 0: r = (p & 31) << 3; g = ((p >> 5) & 63) << 2; b = ((p >> 11) & 31) << 3; a = 255; break;
    case 1: r = (p & 31) << 3; g = ((p >> 5) & 31) << 3; b = ((p >> 10) & 31) << 3; a = (p >> 15) ? 255 : 0; break;
    default: r = (p & 15) * 17; g = ((p >> 4) & 15) * 17; b = ((p >> 8) & 15) * 17; a = ((p >> 12) & 15) * 17; break;
    }
    return r | (g << 8) | (b << 16) | (a << 24);
}


// byte address of texel (x,y); bits per texel is given by the format
static inline uint32_t texel_addr(const TexLevel *t, int x, int y, int bits) {
    uint32_t bx = (uint32_t)x * bits >> 3;
    if (!t->swz) return t->addr + y * S->rowbytes + bx;
    uint32_t blk = (y >> 3) * S->bpr + (bx >> 4);
    return t->addr + blk * 128 + (y & 7) * 16 + (bx & 15);
}

static inline uint32_t clut_fast(uint32_t idx) {
    return S->clut32[(((idx >> S->clut_shift) & S->clut_mask) | S->clut_start) & 511];
}

static uint32_t dxt_color(uint32_t blk, int x, int y, int fmt, uint32_t *alpha_out) {
    // DXT block layout on PSP: 8 bytes color data first (lines u32, c1 u16, c2 u16) then alpha
    uint32_t lines = RD32(blk), c1 = RD16(blk + 4), c2 = RD16(blk + 6);
    int sel = (lines >> ((y * 4 + x) * 2)) & 3;
    int r1 = (c1 >> 11) & 31, g1 = (c1 >> 5) & 63, b1 = c1 & 31, r2 = (c2 >> 11) & 31, g2 = (c2 >> 5) & 63, b2 = c2 & 31;
    int R1 = r1 << 3, G1 = g1 << 2, B1 = b1 << 3, R2 = r2 << 3, G2 = g2 << 2, B2 = b2 << 3;
    int r, g, b, a = 255;
    if (sel == 0) { r = R1; g = G1; b = B1; }
    else if (sel == 1) { r = R2; g = G2; b = B2; }
    else if (c1 > c2 || fmt != 8) {
        if (sel == 2) { r = (2 * R1 + R2) / 3; g = (2 * G1 + G2) / 3; b = (2 * B1 + B2) / 3; }
        else { r = (R1 + 2 * R2) / 3; g = (G1 + 2 * G2) / 3; b = (B1 + 2 * B2) / 3; }
    } else {
        if (sel == 2) { r = (R1 + R2) / 2; g = (G1 + G2) / 2; b = (B1 + B2) / 2; }
        else { r = g = b = 0; a = 0; }
    }
    *alpha_out = (uint32_t)a;
    return (uint32_t)(b | (g << 8) | (r << 16));  // note: DXT colors are stored BGR on PSP
}

static uint32_t fetch_texel(const TexLevel *t, int x, int y) {
    switch (t->fmt) {
    case 0: case 1: case 2: return c16((uint16_t)RD16(texel_addr(t, x, y, 16)), t->fmt);
    case 3: return RD32(texel_addr(t, x, y, 32));
    case 4: { uint8_t b = (uint8_t)RD8(texel_addr(t, x, y, 4)); return clut_fast((x & 1) ? (b >> 4) : (b & 15)); }
    case 5: return clut_fast(RD8(texel_addr(t, x, y, 8)));
    case 6: return clut_fast(RD16(texel_addr(t, x, y, 16)));
    case 7: return clut_fast(RD32(texel_addr(t, x, y, 32)));
    case 8: case 9: case 10: {
        int bw = (t->bufw + 3) / 4;
        int bsz = t->fmt == 8 ? 8 : 16;
        uint32_t blk = t->addr + ((y / 4) * bw + (x / 4)) * bsz;
        uint32_t a;
        uint32_t c = dxt_color(blk, x & 3, y & 3, t->fmt, &a);
        uint32_t rgb = ((c >> 16) & 255) | (c & 0xFF00) | ((c & 255) << 16);
        if (t->fmt == 9) {
            uint64_t al = (uint64_t)RD32(blk + 8) | ((uint64_t)RD32(blk + 12) << 32);
            a = ((al >> ((y & 3) * 16 + (x & 3) * 4)) & 15) * 17;
        } else if (t->fmt == 10) {
            uint64_t al = (uint64_t)RD16(blk + 8) | ((uint64_t)RD32(blk + 10) << 16);
            int a1 = RD8(blk + 14), a2 = RD8(blk + 15);
            int s = (int)((al >> ((y & 3) * 12 + (x & 3) * 3)) & 7);
            int av;
            if (s == 0) av = a1; else if (s == 1) av = a2;
            else if (a1 > a2) av = ((8 - s) * a1 + (s - 1) * a2) / 7;
            else av = s == 6 ? 0 : s == 7 ? 255 : ((6 - s) * a1 + (s - 1) * a2) / 5;
            a = (uint32_t)av;
        }
        return rgb | (a << 24);
    }
    }
    return 0xFFFF00FFu;
}


static void setup_texture(void) {
    g_ds.tex.addr = (R(GE_TEXADDR0) & 0xFFFFF0) | ((R(GE_TEXBUFWIDTH0) << 8) & 0x0F000000);
    g_ds.tex.bufw = R(GE_TEXBUFWIDTH0) & 0x7FF;
    g_ds.tex.w = 1 << (R(GE_TEXSIZE0) & 0xF);
    g_ds.tex.h = 1 << ((R(GE_TEXSIZE0) >> 8) & 0xF);
    g_ds.tex.fmt = R(GE_TEXFORMAT) & 0xF;
    g_ds.tex.swz = R(GE_TEXMODE) & 1;
    if (!g_ds.tex.bufw) g_ds.tex.bufw = g_ds.tex.w;
    g_ds.wrap_u = !(R(GE_TEXWRAP) & 1);
    g_ds.wrap_v = !((R(GE_TEXWRAP) >> 8) & 1);
    g_ds.linear = (R(GE_TEXFILTER) & 1);
    static const int bits[16] = { 16, 16, 16, 32, 4, 8, 16, 32, 4, 8, 8, 16, 16, 16, 16, 16 };
    g_ds.rowbytes = g_ds.tex.bufw * bits[g_ds.tex.fmt] / 8;
    g_ds.bpr = g_ds.rowbytes / 16 ? g_ds.rowbytes / 16 : 1;
    if (g_ds.tex.fmt >= 4 && g_ds.tex.fmt <= 7) {
        uint32_t cf = R(GE_CLUTFORMAT);
        g_ds.clut_shift = (cf >> 2) & 31;
        g_ds.clut_mask = (cf >> 8) & 255;
        g_ds.clut_start = ((cf >> 16) & 31) << 4;
        // convert the CLUT only when it was reloaded or its format changed
        if (g_clut_last_gen != g_clut_gen || g_clut_last_fmt != (cf & 3) || !g_ds.clut32) {
            int n = (cf & 3) == 3 ? 256 : 512;
            uint32_t *t = clut_pool_alloc();
            for (int i = 0; i < n; i++) t[i] = clut_lookup_raw((uint32_t)i, cf & 3);
            g_ds.clut32 = t;
            g_clut_last_gen = g_clut_gen;
            g_clut_last_fmt = cf & 3;
        }
        if (g_clut_id_gen != g_clut_gen || g_clut_id_cf != cf) {  // as PPSSPP: what was loaded, and the command CLUTFORMAT
            uint32_t n = g_clut_bytes + g_ds.clut_start * ((cf & 3) == 3 ? 4 : 2);
            if (n > sizeof(g_clut)) n = sizeof(g_clut);
            g_ds.clut_id = xxh32((const uint8_t *)g_clut, n, 0xC0108888u) ^ (0xC5000000u | (cf & 0xFFFFFF));
            g_clut_id_gen = g_clut_gen;
            g_clut_id_cf = cf;
        }
    }
}

static inline int wrapc(int v, int size, int wrap) {
    if (wrap) return v & (size - 1);
    return v < 0 ? 0 : (v >= size ? size - 1 : v);
}

static inline int ifloor(float f) { int i = (int)f; return f < (float)i ? i - 1 : i; }

// a + (b - a) * f / 256 on all four 8-bit channels at once (two channels per 32-bit lane pair)
static inline uint32_t lerp4(uint32_t a, uint32_t b, uint32_t f) {
    uint32_t g = 256 - f;
    uint32_t rb = (((a & 0x00FF00FFu) * g + (b & 0x00FF00FFu) * f) >> 8) & 0x00FF00FFu;
    uint32_t ag = ((((a >> 8) & 0x00FF00FFu) * g + ((b >> 8) & 0x00FF00FFu) * f) >> 8) & 0x00FF00FFu;
    return rb | (ag << 8);
}

static uint32_t sample(float u, float v) {
    // u,v in texels
    if (!S->linear) {
        int x = wrapc(ifloor(u), S->tex.w, S->wrap_u), y = wrapc(ifloor(v), S->tex.h, S->wrap_v);
        return fetch_texel(&S->tex, x, y);
    }
    u -= 0.5f; v -= 0.5f;
    int x0 = ifloor(u), y0 = ifloor(v);
    uint32_t fx = (uint32_t)((u - x0) * 256.f), fy = (uint32_t)((v - y0) * 256.f);
    int xa = wrapc(x0, S->tex.w, S->wrap_u), xb = wrapc(x0 + 1, S->tex.w, S->wrap_u);
    int ya = wrapc(y0, S->tex.h, S->wrap_v), yb = wrapc(y0 + 1, S->tex.h, S->wrap_v);
    uint32_t top = lerp4(fetch_texel(&S->tex, xa, ya), fetch_texel(&S->tex, xb, ya), fx);
    uint32_t bot = lerp4(fetch_texel(&S->tex, xa, yb), fetch_texel(&S->tex, xb, yb), fx);
    return lerp4(top, bot, fy);
}

// ---------------------------------------------------------------- pixel pipeline


static void setup_pipe(void) {
    g_ds.P.fb = 0x04000000 | (R(GE_FRAMEBUFPTR) & 0x1FFFF0);
    g_ds.P.fbw = R(GE_FRAMEBUFWIDTH) & 0x7FC;
    g_ds.P.zb = 0x04000000 | (R(GE_ZBUFPTR) & 0x1FFFF0);
    g_ds.P.zbw = R(GE_ZBUFWIDTH) & 0x7FC;
    g_ds.P.fbfmt = R(GE_FRAMEBUFPIXFORMAT) & 3;
    g_ds.P.sx1 = R(GE_SCISSOR1) & 0x3FF; g_ds.P.sy1 = (R(GE_SCISSOR1) >> 10) & 0x3FF;
    g_ds.P.sx2 = R(GE_SCISSOR2) & 0x3FF; g_ds.P.sy2 = (R(GE_SCISSOR2) >> 10) & 0x3FF;
    if (g_ds.P.sx2 >= (int)g_ds.P.fbw && g_ds.P.fbw) g_ds.P.sx2 = g_ds.P.fbw - 1;
    if (g_ds.P.sx2 > 511) g_ds.P.sx2 = 511;
    if (g_ds.P.sy2 > 511) g_ds.P.sy2 = 511;
    g_ds.P.clear = R(GE_CLEARMODE) & 1;
    g_ds.P.clear_flags = (R(GE_CLEARMODE) >> 8) & 7;
    g_ds.P.tex = R(GE_TEXTUREMAPENABLE) & 1;
    g_ds.P.texfunc = R(GE_TEXFUNC) & 7;
    g_ds.P.texalpha = (R(GE_TEXFUNC) >> 8) & 1;
    g_ds.P.dbl = (R(GE_TEXFUNC) >> 16) & 1;
    g_ds.P.atest = R(GE_ALPHATESTENABLE) & 1;
    g_ds.P.afunc = R(GE_ALPHATEST) & 7; g_ds.P.aref = (R(GE_ALPHATEST) >> 8) & 255; g_ds.P.amask = (R(GE_ALPHATEST) >> 16) & 255;
    g_ds.P.ztest = R(GE_ZTESTENABLE) & 1;
    g_ds.P.zfunc = R(GE_ZTEST) & 7;
    g_ds.P.zwrite = !(R(GE_ZWRITEDISABLE) & 1);
    g_ds.P.blend = R(GE_ALPHABLENDENABLE) & 1;
    g_ds.P.bsrc = R(GE_BLENDMODE) & 15; g_ds.P.bdst = (R(GE_BLENDMODE) >> 4) & 15; g_ds.P.beq = (R(GE_BLENDMODE) >> 8) & 15;
    g_ds.P.fixa = R(GE_BLENDFIXEDA); g_ds.P.fixb = R(GE_BLENDFIXEDB);
    g_ds.P.mask_rgb = R(GE_MASKRGB) & 0xFFFFFF; g_ds.P.mask_a = R(GE_MASKALPHA) & 255;
    g_ds.P.envc = R(GE_TEXENVCOLOR);
    g_ds.P.fog = R(GE_FOGENABLE) & 1;
    g_ds.P.fogend = f24(R(GE_FOG1)); g_ds.P.fogslope = f24(R(GE_FOG2)); g_ds.P.fogcol = R(GE_FOGCOLOR);
    if (g_ds.P.tex && !g_ds.P.clear) {
        setup_texture();
        // render-to-texture: sampling a buffer that queued primitives still draw into needs a flush
        uint32_t ta = g_ds.tex.addr & 0x1FFFFFFF;
        uint32_t te = ta + g_ds.rowbytes * (uint32_t)g_ds.tex.h;
        if (g_ncmds && ta < g_pending_hi && te > g_pending_lo) render_flush_queue();
    }
}

static inline uint32_t fb_read(uint32_t a) {
    uint32_t p;
    switch (S->P.fbfmt) {
    case 3: return RD32(a);
    default: p = RD16(a); return c16((uint16_t)p, S->P.fbfmt);
    }
}
static inline void fb_write(uint32_t a, uint32_t c) {
    if (S->P.fbfmt == 3) { WR32(a, c); return; }
    uint32_t r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255, al = c >> 24, p;
    switch (S->P.fbfmt) {
    case 0: p = (r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11); break;
    case 1: p = (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | ((al >> 7) << 15); break;
    default: p = (r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | ((al >> 4) << 12); break;
    }
    WR16(a, p);
}

static inline int cmp_test(int f, int a, int b) {
    switch (f) {
    case 0: return 0; case 1: return 1; case 2: return a == b; case 3: return a != b;
    case 4: return a < b; case 5: return a <= b; case 6: return a > b; default: return a >= b;
    }
}

static inline int bfactor(int sel, int isdst, const int *s, const int *d, int ch, uint32_t fix) {
    switch (sel) {
    case 0: return isdst ? s[ch] : d[ch];
    case 1: return 255 - (isdst ? s[ch] : d[ch]);
    case 2: return s[3];
    case 3: return 255 - s[3];
    case 4: return d[3];
    case 5: return 255 - d[3];
    case 6: return clampi(2 * s[3], 0, 255);
    case 7: return clampi(255 - 2 * s[3], 0, 255);
    case 8: return clampi(2 * d[3], 0, 255);
    case 9: return clampi(255 - 2 * d[3], 0, 255);
    default: return (fix >> (ch * 8)) & 255;
    }
}

static void shade_pixel(int x, int y, float z, float r, float g, float b, float a, float u, float v, float fog) {
    uint32_t fa = S->P.fb + (uint32_t)(y * S->P.fbw + x) * (S->P.fbfmt == 3 ? 4 : 2);
    uint32_t za = S->P.zb + (uint32_t)(y * S->P.zbw + x) * 2;
    int zi = clampi((int)z, 0, 65535);
    int ci[4] = { clampi((int)(r * 255.f + .5f), 0, 255), clampi((int)(g * 255.f + .5f), 0, 255),
                  clampi((int)(b * 255.f + .5f), 0, 255), clampi((int)(a * 255.f + .5f), 0, 255) };
    if (S->P.clear) {
        uint32_t old = fb_read(fa), c = old;
        if (S->P.clear_flags & 1) c = (c & 0xFF000000u) | ci[0] | (ci[1] << 8) | (ci[2] << 16);
        if (S->P.clear_flags & 2) c = (c & 0x00FFFFFFu) | ((uint32_t)ci[3] << 24);
        fb_write(fa, c);
        if (S->P.clear_flags & 4) WR16(za, zi);
        return;
    }
    if (S->P.ztest) {
        int old = (int)RD16(za);
        if (!cmp_test(S->P.zfunc, zi, old)) return;
    }
    if (S->P.tex) {
        uint32_t t = sample(u, v);
        int tc[4] = { t & 255, (t >> 8) & 255, (t >> 16) & 255, t >> 24 };
        if (!S->P.texalpha) tc[3] = 255;
        switch (S->P.texfunc) {
        case 0:  // modulate
            for (int i = 0; i < 3; i++) ci[i] = ci[i] * tc[i] / 255;
            ci[3] = S->P.texalpha ? ci[3] * tc[3] / 255 : ci[3];
            break;
        case 1:  // decal
            if (S->P.texalpha) for (int i = 0; i < 3; i++) ci[i] = (ci[i] * (255 - tc[3]) + tc[i] * tc[3]) / 255;
            else for (int i = 0; i < 3; i++) ci[i] = tc[i];
            break;
        case 2: {  // blend
            int e[3] = { (int)(S->P.envc & 255), (int)((S->P.envc >> 8) & 255), (int)((S->P.envc >> 16) & 255) };
            for (int i = 0; i < 3; i++) ci[i] = (ci[i] * (255 - tc[i]) + e[i] * tc[i]) / 255;
            ci[3] = S->P.texalpha ? ci[3] * tc[3] / 255 : ci[3];
            break;
        }
        case 3:  // replace
            for (int i = 0; i < 3; i++) ci[i] = tc[i];
            if (S->P.texalpha) ci[3] = tc[3];
            break;
        default:  // add
            for (int i = 0; i < 3; i++) ci[i] = clampi(ci[i] + tc[i], 0, 255);
            ci[3] = S->P.texalpha ? ci[3] * tc[3] / 255 : ci[3];
            break;
        }
        if (S->P.dbl) for (int i = 0; i < 3; i++) ci[i] = clampi(ci[i] * 2, 0, 255);
    }
    if (S->P.fog) {
        float f = fog < 0 ? 0 : (fog > 1 ? 1 : fog);
        int fc[3] = { (int)(S->P.fogcol & 255), (int)((S->P.fogcol >> 8) & 255), (int)((S->P.fogcol >> 16) & 255) };
        for (int i = 0; i < 3; i++) ci[i] = (int)(ci[i] * f + fc[i] * (1 - f));
    }
    if (S->P.atest && !cmp_test(S->P.afunc, ci[3] & S->P.amask, S->P.aref & S->P.amask)) return;
    uint32_t old = fb_read(fa);
    int d[4] = { (int)(old & 255), (int)((old >> 8) & 255), (int)((old >> 16) & 255), (int)(old >> 24) };
    if (S->P.blend) {
        int out[3];
        for (int i = 0; i < 3; i++) {
            int sf = bfactor(S->P.bsrc, 0, ci, d, i, S->P.fixa), df = bfactor(S->P.bdst, 1, ci, d, i, S->P.fixb);
            int sv = ci[i] * sf / 255, dv = d[i] * df / 255;
            switch (S->P.beq) {
            case 0: out[i] = sv + dv; break;
            case 1: out[i] = sv - dv; break;
            case 2: out[i] = dv - sv; break;
            case 3: out[i] = ci[i] < d[i] ? ci[i] : d[i]; break;
            case 4: out[i] = ci[i] > d[i] ? ci[i] : d[i]; break;
            default: out[i] = abs(ci[i] - d[i]); break;
            }
            ci[i] = clampi(out[i], 0, 255);
        }
    }
    uint32_t c = (uint32_t)ci[0] | ((uint32_t)ci[1] << 8) | ((uint32_t)ci[2] << 16) | ((uint32_t)ci[3] << 24);
    uint32_t keep = S->P.mask_rgb | ((uint32_t)S->P.mask_a << 24);
    if (S->P.fbfmt == 0) keep |= 0xFF000000u;
    c = (c & ~keep) | (old & keep);
    fb_write(fa, c);
    if (S->P.ztest && S->P.zwrite) WR16(za, zi);
}

// ---------------------------------------------------------------- rasterisation

typedef struct { float x, y, z, iw, uw, vw, r, g, b, a, fog; } SV;  // screen vertex

static void to_screen(const Vtx *v, SV *s, int through) {
    if (through) {
        s->x = v->x; s->y = v->y; s->z = v->z; s->iw = 1;
        s->uw = v->u; s->vw = v->v;
    } else {
        float iw = 1.f / v->w;
        float nx = v->x * iw, ny = v->y * iw, nz = v->z * iw;
        float ox = (R(GE_OFFSETX) & 0xFFFF) / 16.f, oy = (R(GE_OFFSETY) & 0xFFFF) / 16.f;
        s->x = nx * f24(R(GE_VIEWPORTXSCALE)) + f24(R(GE_VIEWPORTXCENTER)) - ox;
        s->y = ny * f24(R(GE_VIEWPORTYSCALE)) + f24(R(GE_VIEWPORTYCENTER)) - oy;
        s->z = nz * f24(R(GE_VIEWPORTZSCALE)) + f24(R(GE_VIEWPORTZCENTER));
        s->iw = iw;
        s->uw = v->u * S->tex.w * iw;
        s->vw = v->v * S->tex.h * iw;
    }
    s->r = v->r; s->g = v->g; s->b = v->b; s->a = v->a;
    s->fog = 1.f;
    if (!through && S->P.fog) s->fog = (S->P.fogend - v->w) * S->P.fogslope;
}

// The picture is cut into stripes of 8 PSP rows (8*g_res rendered rows). The threads take stripes
// one by one, and a thread draws every queued primitive clipped to its stripe, so the per-pixel
// order is kept. t_ylo..t_yhi is the rendered row range of the current stripe.
static inline int own_row(int y) { return y >= t_ylo && y <= t_yhi; }

static void raster_tri(const SV *a, const SV *b, const SV *c, int flat, const SV *flatv) {
    float area = (b->x - a->x) * (c->y - a->y) - (b->y - a->y) * (c->x - a->x);
    if (area == 0 || area != area) return;
    int minx = (int)floorf(fminf(a->x, fminf(b->x, c->x))), maxx = (int)ceilf(fmaxf(a->x, fmaxf(b->x, c->x)));
    int miny = (int)floorf(fminf(a->y, fminf(b->y, c->y))), maxy = (int)ceilf(fmaxf(a->y, fmaxf(b->y, c->y)));
    if (minx < S->P.sx1) minx = S->P.sx1;
    if (miny < S->P.sy1) miny = S->P.sy1;
    if (maxx > S->P.sx2) maxx = S->P.sx2;
    if (maxy > S->P.sy2) maxy = S->P.sy2;
    if (miny < t_ylo) miny = t_ylo;
    if (maxy > t_yhi) maxy = t_yhi;
    if (minx > maxx || miny > maxy) return;
    float inv = 1.f / area;
    // barycentric weights are affine in x: w = base(y) + x * step
    float w0dx = -(c->y - b->y) * inv, w1dx = -(a->y - c->y) * inv, w2dx = -(w0dx + w1dx);
    for (int y = miny; y <= maxy; y++) {
        float py = y + 0.5f;
        float px0 = minx + 0.5f;
        float w0 = ((b->x - px0) * (c->y - py) - (b->y - py) * (c->x - px0)) * inv;
        float w1 = ((c->x - px0) * (a->y - py) - (c->y - py) * (a->x - px0)) * inv;
        // covered span of this row, solved per edge (w + k*dx >= 0) instead of walking the bounding
        // box; one pixel of slack on both sides, the exact test below decides
        float k0 = 0.f, k1 = (float)(maxx - minx);
        {
            const float ws[3] = { w0, w1, 1.f - w0 - w1 }, ds[3] = { w0dx, w1dx, w2dx };
            for (int e = 0; e < 3; e++) {
                if (ds[e] > 1e-12f) { float k = -ws[e] / ds[e]; if (k > k0) k0 = k; }
                else if (ds[e] < -1e-12f) { float k = ws[e] / -ds[e]; if (k < k1) k1 = k; }
                else if (ws[e] < -1e-6f) { k0 = 1.f; k1 = 0.f; }
            }
        }
        if (k0 > k1 + 1.f) continue;
        int xs = minx + (int)k0 - 1, xe = minx + (int)k1 + 1;
        if (xs < minx) xs = minx;
        if (xe > maxx) xe = maxx;
        w0 += (xs - minx) * w0dx;
        w1 += (xs - minx) * w1dx;
        int inside = 0;
        for (int x = xs; x <= xe; x++, w0 += w0dx, w1 += w1dx) {
            float w2 = 1.f - w0 - w1;
            if (w0 < 0 || w1 < 0 || w2 < 0) {
                if (inside) break;  // convex: once we leave the span the row is done
                continue;
            }
            inside = 1;
            float z = a->z * w0 + b->z * w1 + c->z * w2;
            float iw = a->iw * w0 + b->iw * w1 + c->iw * w2;
            float riw = 1.f / iw;
            float u = (a->uw * w0 + b->uw * w1 + c->uw * w2) * riw;
            float v = (a->vw * w0 + b->vw * w1 + c->vw * w2) * riw;
            float fog = a->fog * w0 + b->fog * w1 + c->fog * w2;
            if (flat) shade_pixel(x, y, z, flatv->r, flatv->g, flatv->b, flatv->a, u, v, fog);
            else shade_pixel(x, y, z, a->r * w0 + b->r * w1 + c->r * w2, a->g * w0 + b->g * w1 + c->g * w2,
                             a->b * w0 + b->b * w1 + c->b * w2, a->a * w0 + b->a * w1 + c->a * w2, u, v, fog);
        }
    }
}

static void sprite_exec(const SV *s0p, const SV *s1p) {
    SV s0 = *s0p, s1 = *s1p;
    float u0 = s0.uw / s0.iw, v0 = s0.vw / s0.iw, u1 = s1.uw / s1.iw, v1 = s1.vw / s1.iw;
    float x0 = s0.x, y0 = s0.y, x1 = s1.x, y1 = s1.y;
    if (x1 < x0) { float t = x0; x0 = x1; x1 = t; t = u0; u0 = u1; u1 = t; }
    if (y1 < y0) { float t = y0; y0 = y1; y1 = t; t = v0; v0 = v1; v1 = t; }
    int ix0 = (int)ceilf(x0 - 0.5f), ix1 = (int)ceilf(x1 - 0.5f) - 1;
    int iy0 = (int)ceilf(y0 - 0.5f), iy1 = (int)ceilf(y1 - 0.5f) - 1;
    float du = (x1 - x0) > 0 ? (u1 - u0) / (x1 - x0) : 0, dv = (y1 - y0) > 0 ? (v1 - v0) / (y1 - y0) : 0;
    int cx0 = ix0 < S->P.sx1 ? S->P.sx1 : ix0, cx1 = ix1 > S->P.sx2 ? S->P.sx2 : ix1;
    int cy0 = iy0 < S->P.sy1 ? S->P.sy1 : iy0, cy1 = iy1 > S->P.sy2 ? S->P.sy2 : iy1;
    if (cy0 < t_ylo) cy0 = t_ylo;
    if (cy1 > t_yhi) cy1 = t_yhi;
    for (int y = cy0; y <= cy1; y++) {
        float v = v0 + (y + 0.5f - y0) * dv;
        for (int x = cx0; x <= cx1; x++) {
            float u = u0 + (x + 0.5f - x0) * du;
            shade_pixel(x, y, s1.z, s1.r, s1.g, s1.b, s1.a, u, v, s1.fog);
        }
    }
}

static void line_exec(const SV *s0p, const SV *s1p) {
    SV s0 = *s0p, s1 = *s1p;
    int steps = (int)fmaxf(fabsf(s1.x - s0.x), fabsf(s1.y - s0.y)) + 1;
    if (steps > 4096) steps = 4096;
    for (int i = 0; i < steps; i++) {
        float t = steps > 1 ? (float)i / (steps - 1) : 0;
        int x = (int)(s0.x + (s1.x - s0.x) * t), y = (int)(s0.y + (s1.y - s0.y) * t);
        if (x < S->P.sx1 || x > S->P.sx2 || y < S->P.sy1 || y > S->P.sy2 || !own_row(y)) continue;
        float iw = s0.iw + (s1.iw - s0.iw) * t;
        shade_pixel(x, y, s0.z + (s1.z - s0.z) * t, s0.r + (s1.r - s0.r) * t, s0.g + (s1.g - s0.g) * t,
                    s0.b + (s1.b - s0.b) * t, s0.a + (s1.a - s0.a) * t,
                    (s0.uw + (s1.uw - s0.uw) * t) / iw, (s0.vw + (s1.vw - s0.vw) * t) / iw, 1);
    }
}

// ---------------------------------------------------------------- higher internal resolution
//
// At factor N > 1 every colour/depth buffer in VRAM has a shadow copy N times wider and higher in
// otherwise unused guest address space (byte offset o in VRAM -> SHADOW + o*N*N, so shadows never
// overlap). Primitives are drawn into the shadows. Around every flush each worker synchronises the
// PSP rows it owns:
//   before drawing: rows whose VRAM bytes differ from g_mirror (written by the CPU, a block transfer,
//                   video decoding ...) are scaled up into the shadow;
//   after drawing:  the shadow is scaled down (box filter, i.e. anti-aliased) into VRAM and g_mirror.
// So VRAM always holds a correct PSP-resolution picture (render-to-texture, copies and screenshots
// keep working) while the display shows the shadow wherever VRAM still matches g_mirror.

int g_res = 1;                 // active factor
static int g_res_req = 1;      // requested factor, switched at the next flush
#define SHADOW 0x10000000u
#define VRAM_SPAN 0x400000u    // 4 MB: buffers starting in the 2 MB VRAM may run past its end
static uint8_t *g_mirror;      // VRAM bytes as last synchronised with the shadows

// internal resolution factor: up to 8x (3840x2176, "4K") on the GPU, up to 4x in software (the
// shadow buffers at SHADOW take VRAM_SPAN * n * n bytes of the guest window, and the CPU is the limit)
int render_max_resolution(void) { return g_gpu ? 8 : 4; }
void render_set_resolution(int n) {
    int max = render_max_resolution();
    n = n < 1 ? 1 : (n > max ? max : n);
    if (g_gpu) g_gpu_res_req = n;
    else g_res_req = n;
}

typedef struct { uint32_t base, w; int fmt; int y0, y1, x1, force; } Tgt;  // fmt 0..3 colour, 4 depth
#define MAX_TGT 32
static Tgt g_tg[MAX_TGT];
static int g_ntg;
typedef struct { uint32_t base, w; int fmt; uint64_t used; } Known;  // buffer layouts with a valid shadow
static Known g_known[MAX_TGT];
static uint64_t g_known_clock;

static inline int tbpp(int fmt) { return fmt == 3 ? 4 : 2; }
static inline uint32_t shadow_of(uint32_t base) { return SHADOW + (base & (VRAM_SPAN - 1)) * (uint32_t)(g_res * g_res); }

// 1 when the shadow of this buffer is valid for exactly this layout
static int known_check(uint32_t base, uint32_t w, int fmt, int update) {
    int lru = 0;
    for (int i = 0; i < MAX_TGT; i++) {
        if (g_known[i].used && g_known[i].base == base) {
            if (g_known[i].w == w && g_known[i].fmt == fmt) { if (update) g_known[i].used = ++g_known_clock; return 1; }
            if (update) { g_known[i].w = w; g_known[i].fmt = fmt; g_known[i].used = ++g_known_clock; }
            return 0;
        }
        if (g_known[i].used < g_known[lru].used) lru = i;
    }
    if (update) { g_known[lru].base = base; g_known[lru].w = w; g_known[lru].fmt = fmt; g_known[lru].used = ++g_known_clock; }
    return 0;
}

static void target_add(uint32_t base, uint32_t w, int fmt, int y0, int y1, int x1) {
    if (!w) return;
    if (x1 > (int)w - 1) x1 = (int)w - 1;
    for (int i = 0; i < g_ntg; i++) {
        Tgt *t = &g_tg[i];
        if (t->base == base && t->w == w && t->fmt == fmt) {
            if (y0 < t->y0) t->y0 = y0;
            if (y1 > t->y1) t->y1 = y1;
            if (x1 > t->x1) t->x1 = x1;
            return;
        }
    }
    Tgt *t = &g_tg[g_ntg++];
    t->base = base; t->w = w; t->fmt = fmt; t->y0 = y0; t->y1 = y1; t->x1 = x1;
    t->force = !known_check(base, w, fmt, 1);
}

static inline uint32_t px_decode(const uint8_t *p, int fmt) {
    if (fmt == 3) { uint32_t v; memcpy(&v, p, 4); return v; }
    uint16_t v; memcpy(&v, p, 2);
    return c16(v, fmt);
}
static inline void px_encode(uint8_t *p, uint32_t c, int fmt) {
    if (fmt == 3) { memcpy(p, &c, 4); return; }
    uint32_t r = c & 255, g = (c >> 8) & 255, b = (c >> 16) & 255, al = c >> 24;
    uint16_t v;
    switch (fmt) {
    case 0: v = (uint16_t)((r >> 3) | ((g >> 2) << 5) | ((b >> 3) << 11)); break;
    case 1: v = (uint16_t)((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10) | ((al >> 7) << 15)); break;
    default: v = (uint16_t)((r >> 4) | ((g >> 4) << 4) | ((b >> 4) << 8) | ((al >> 4) << 12)); break;
    }
    memcpy(p, &v, 2);
}

// VRAM -> shadow for PSP row y when the CPU changed it since the last synchronisation
static void sync_in_row(const Tgt *t, int y) {
    int N = g_res, bpp = tbpp(t->fmt);
    uint32_t off = (t->base & (VRAM_SPAN - 1)) + (uint32_t)y * t->w * bpp, len = (uint32_t)(t->x1 + 1) * bpp;
    if (off + len > VRAM_SPAN) return;
    const uint8_t *v = ADDR(t->base + (uint32_t)y * t->w * bpp);
    uint8_t *m = g_mirror + off;
    if (!t->force && memcmp(v, m, len) == 0) return;
    memcpy(m, v, len);
    uint32_t sb = shadow_of(t->base);
    for (int j = 0; j < N; j++) {
        uint8_t *s = ADDR(sb + ((uint32_t)(y * N + j) * t->w * N) * bpp);
        for (int x = 0; x <= t->x1; x++)
            for (int i = 0; i < N; i++) memcpy(s + (x * N + i) * bpp, v + x * bpp, bpp);
    }
}

// shadow -> VRAM for PSP row y: colour averaged over the N*N samples, depth from the first sample
static void sync_out_row(const Tgt *t, int y) {
    int N = g_res, bpp = tbpp(t->fmt);
    uint32_t off = (t->base & (VRAM_SPAN - 1)) + (uint32_t)y * t->w * bpp, len = (uint32_t)(t->x1 + 1) * bpp;
    if (off + len > VRAM_SPAN) return;
    uint8_t *v = ADDR(t->base + (uint32_t)y * t->w * bpp);
    uint32_t sb = shadow_of(t->base);
    const uint8_t *s0 = ADDR(sb + ((uint32_t)(y * N) * t->w * N) * bpp);
    uint32_t sstride = t->w * N * bpp;
    if (t->fmt == 4) {
        for (int x = 0; x <= t->x1; x++) memcpy(v + x * 2, s0 + x * N * 2, 2);
    } else {
        int n2 = N * N;
        for (int x = 0; x <= t->x1; x++) {
            uint32_t acc[4] = { 0, 0, 0, 0 };
            for (int j = 0; j < N; j++)
                for (int i = 0; i < N; i++) {
                    uint32_t c = px_decode(s0 + j * sstride + (x * N + i) * bpp, t->fmt);
                    acc[0] += c & 255; acc[1] += (c >> 8) & 255; acc[2] += (c >> 16) & 255; acc[3] += c >> 24;
                }
            uint32_t c = (acc[0] / n2) | ((acc[1] / n2) << 8) | ((acc[2] / n2) << 16) | ((acc[3] / n2) << 24);
            px_encode(v + x * bpp, c, t->fmt);
        }
    }
    memcpy(g_mirror + off, v, len);
}

// PSP rows of the current stripe
static void sync_targets(int out, int ylo, int yhi) {
    for (int i = 0; i < g_ntg; i++) {
        const Tgt *t = &g_tg[i];
        int a = t->y0 > ylo ? t->y0 : ylo, b = t->y1 < yhi ? t->y1 : yhi;
        for (int y = a; y <= b; y++) {
            if (out) sync_out_row(t, y); else sync_in_row(t, y);
        }
    }
}

static inline uint32_t to_bgrx(uint32_t c) { return ((c & 255) << 16) | (c & 0xFF00) | ((c >> 16) & 255); }

// Display image (0x00RRGGBB) at the current factor; returns the factor (image is 480N x 272N).
// Rows the renderer drew come from the shadow, rows changed by the CPU are scaled up from VRAM.
int render_compose(uint32_t fb, int stride, int fmt, uint32_t *dst) {
    int N = g_res, bpp = tbpp(fmt), W = 480 * N;
    fb &= 0x1FFFFFFF;  // uncached mirror 0x44000000 -> 0x04000000
    int hires = N > 1 && g_mirror && known_check(fb, (uint32_t)stride, fmt, 0);
    uint32_t sb = hires ? shadow_of(fb) : 0;
    for (int y = 0; y < 272; y++) {
        const uint8_t *v = ADDR(fb + (uint32_t)(y * stride * bpp));
        uint32_t off = (fb & (VRAM_SPAN - 1)) + (uint32_t)(y * stride * bpp);
        int use = hires && off + 480u * bpp <= VRAM_SPAN && memcmp(v, g_mirror + off, 480u * bpp) == 0;
        for (int j = 0; j < N; j++) {
            uint32_t *d = dst + (size_t)(y * N + j) * W;
            if (use) {
                const uint8_t *s = ADDR(sb + ((uint32_t)(y * N + j) * stride * N) * bpp);
                if (fmt == 3) for (int x = 0; x < W; x++) { uint32_t c; memcpy(&c, s + x * 4, 4); d[x] = to_bgrx(c); }
                else for (int x = 0; x < W; x++) d[x] = to_bgrx(px_decode(s + x * 2, fmt));
            } else if (j == 0) {
                for (int x = 0; x < 480; x++) {
                    uint32_t c = to_bgrx(px_decode(v + x * bpp, fmt));
                    for (int i = 0; i < N; i++) d[x * N + i] = c;
                }
            } else memcpy(d, d - W, (size_t)W * 4);
        }
    }
    return N;
}

// ---------------------------------------------------------------- deferred drawing on worker threads
//
// Screen-space primitives are queued together with a snapshot of the pixel state. On a flush every
// worker (plus the GE thread itself) draws all queued primitives, each restricted to its own rows,
// so the per-pixel order is preserved while the work is spread over all cores.

enum { CMD_TRI, CMD_SPRITE, CMD_LINE };
typedef struct { uint8_t kind, flat; uint16_t state; int16_t y0, y1; SV v[3]; SV fv; } Cmd;  // y0..y1: rows touched

#define MAX_CMDS 65536
#define MAX_STATES 2048
static Cmd *g_cmds;
// for the remastered look, beside every triangle of the queue: its corners in the world
typedef struct { float w[3]; int16_t n[4]; uint32_t base; } RV;  // n[3]: normals of the game (else derived)
typedef struct { uint8_t kind; RV v[3]; } CmdR;                  // kind: 0 nothing, 1 3D, 2 and lit by the game
static CmdR *g_cmdr;
static DS *g_states;
static int g_nstates;
// what throws shadows: all triangles, also those the camera does not see
typedef struct { float w[3], uv[2]; uint32_t col; } CastV;  // col: colour, alpha 0: far away, only for the mirror of the water
typedef struct { DS st; int first, count; } CastG;
#define MAX_CAST 240000
#define MAX_CASTG 1024
static CastV *g_cast;
static CastG *g_castg;
static int g_ncast, g_ncastg;
static int g_nworkers;               // extra threads besides the GE thread
static HANDLE g_work_evt[16], g_done_evt[16];
static volatile LONG g_quit;
static volatile LONG g_next_stripe;  // next stripe to take
static int g_nstripes;
static int g_queue_ymax;             // lowest rendered row any queued primitive touches

// Work for a few of these threads that is not rasterising (the remastered look): job(k) runs on all of them at once,
// k: which one, 0: the caller. They share it out through g_next_part.
#define JOB_MAX 8
static int g_njob = 5;  // threads, with the caller
static void (*g_job)(int k);
static volatile LONG g_next_part;
static uint64_t g_job_wait_us;         // the caller waited for the others, for the log
static void run_job(void (*job)(int k)) {
    int n = g_nworkers < g_njob - 1 ? g_nworkers : g_njob - 1;
    g_next_part = 0;
    g_job = job;
    for (int k = 0; k < n; k++) SetEvent(g_work_evt[k]);
    job(0);
    uint64_t t0 = kernel_time_us();
    if (n > 0) WaitForMultipleObjects((DWORD)n, g_done_evt, TRUE, INFINITE);
    g_job_wait_us += kernel_time_us() - t0;
    g_job = NULL;
}
static int next_part(void) { return (int)InterlockedIncrement(&g_next_part) - 1; }
// Triangles made by such a job wait here until they get their place in the queue.
typedef struct Rec { Cmd *c; CmdR *r; int n, room, ymax; } Rec;

static void cmd_rows(Cmd *c, int nv) {
    float lo = c->v[0].y, hi = c->v[0].y;
    for (int i = 1; i < nv; i++) { if (c->v[i].y < lo) lo = c->v[i].y; if (c->v[i].y > hi) hi = c->v[i].y; }
    int a = (int)floorf(lo) - 1, b = (int)ceilf(hi) + 1;
    if (!(lo == lo) || !(hi == hi)) { a = 0; b = 4095; }  // NaN: let the rasteriser reject it
    if (a < 0) a = 0;
    if (b > 4095) b = 4095;
    if (a > 4095) a = 4095;
    c->y0 = (int16_t)a;
    c->y1 = (int16_t)b;
    int *most = t_rec ? &t_rec->ymax : &g_queue_ymax;
    if (b > *most) *most = b;
}

static void run_stripes(void) {
    int N = g_res, h = 8 * N;
    for (;;) {
        LONG s = InterlockedIncrement(&g_next_stripe) - 1;
        if (s >= g_nstripes) break;
        t_ylo = (int)s * h;
        t_yhi = t_ylo + h - 1;
        if (N > 1) sync_targets(0, (int)s * 8, (int)s * 8 + 7);
        for (int i = 0; i < g_ncmds; i++) {
            const Cmd *c = &g_cmds[i];
            if (c->y1 < t_ylo || c->y0 > t_yhi) continue;
            S = &g_states[c->state];
            if (c->kind == CMD_TRI) raster_tri(&c->v[0], &c->v[1], &c->v[2], c->flat, &c->fv);
            else if (c->kind == CMD_SPRITE) sprite_exec(&c->v[0], &c->v[1]);
            else line_exec(&c->v[0], &c->v[1]);
        }
        if (N > 1) sync_targets(1, (int)s * 8, (int)s * 8 + 7);
    }
    S = &g_ds;
    t_ylo = 0;
    t_yhi = 1 << 20;
}

#ifdef __ANDROID__
int32_t g_helper_tid[JOB_MAX];  // for platform_android.c: these work on every picture too, so they need a fast core
#endif
static DWORD WINAPI raster_worker(LPVOID p) {
    int k = (int)(intptr_t)p;
#ifdef __ANDROID__
    if (k < g_njob - 1) { nice(-4); __atomic_store_n(&g_helper_tid[k], (int32_t)gettid(), __ATOMIC_RELEASE); }
#endif
    for (;;) {
        WaitForSingleObject(g_work_evt[k], INFINITE);
        if (g_quit) return 0;
        if (g_job) g_job(k + 1); else run_stripes();
        SetEvent(g_done_evt[k]);
    }
}

uint64_t g_stat_flushes, g_stat_cmds, g_stat_flush_us;
uint64_t g_stat_flush_reason[4];  // 0 list end/stall, 1 queue full, 2 render-to-texture, 3 other
static int rb_n, rb_busy;
static void rb_flush(void);
static void render_flush_queue(void) {
    if (rb_n && !rb_busy) rb_flush();
    if (g_ncmds) {
        g_stat_flushes++;
        g_stat_cmds += (uint64_t)g_ncmds;
        uint64_t t0 = kernel_time_us();
        if (g_gpu && !g_readback) vk_flush();
        else {
            int rows = g_queue_ymax / g_res + 1;  // PSP rows
            for (int i = 0; i < g_ntg; i++) if (g_tg[i].y1 + 1 > rows) rows = g_tg[i].y1 + 1;
            g_nstripes = (rows + 7) / 8;
            g_next_stripe = 0;
            for (int k = 0; k < g_nworkers; k++) SetEvent(g_work_evt[k]);
            run_stripes();
            if (g_nworkers) WaitForMultipleObjects((DWORD)g_nworkers, g_done_evt, TRUE, INFINITE);
        }
        g_stat_flush_us += kernel_time_us() - t0;
    }
    g_queue_ymax = 0;
    g_ncmds = 0;
    g_ncast = g_ncastg = 0;
    g_nstates = 0;
    g_ntg = 0;
    if (g_res_req != g_res) {  // new internal resolution: all shadows have to be rebuilt from VRAM
        g_res = g_res_req;
        memset(g_known, 0, sizeof(g_known));
        memset(g_mirror, 0, VRAM_SPAN);
        if (g_res > 1) memset(ADDR(SHADOW), 0, (size_t)VRAM_SPAN * g_res * g_res);
        log_msg("renderer: internal resolution %dx (%dx%d)", g_res, 480 * g_res, 272 * g_res);
    }
    g_pending_lo = 0xFFFFFFFFu;
    g_pending_hi = 0;
    // recycle the CLUT pool but keep the table the current state uses
    g_clut_pool_n = 0;
    g_clut_epoch++;
    if (g_ds.clut32) {
        memmove(g_clut_pool[0], g_ds.clut32, sizeof(g_clut_pool[0]));
        g_ds.clut32 = g_clut_pool[0];
        g_clut_pool_n = 1;
    }
}

void *g_render_worker0;  // for the host profiler
static void render_start_workers(void) {
    g_cmds = malloc(sizeof(Cmd) * MAX_CMDS);
    g_states = malloc(sizeof(DS) * MAX_STATES);
    g_cmdr = calloc(MAX_CMDS, sizeof(CmdR));
    g_mirror = calloc(1, VRAM_SPAN);
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    int n = (int)si.dwNumberOfProcessors - 2;  // keep a core for the game logic and audio
    if (n > 7) n = 7;
    if (n < 0) n = 0;
    const char *env = getenv("TENNIS_RENDER_THREADS");
    if (env) { n = atoi(env) - 1; if (n < 0) n = 0; if (n > 15) n = 15; }
    g_nworkers = n;
    env = getenv("TENNIS_JOBS");  // tests
    if (env) { g_njob = atoi(env); if (g_njob < 1) g_njob = 1; if (g_njob > JOB_MAX) g_njob = JOB_MAX; }
    for (int k = 0; k < n; k++) {
        g_work_evt[k] = CreateEventA(NULL, FALSE, FALSE, NULL);
        g_done_evt[k] = CreateEventA(NULL, FALSE, FALSE, NULL);
        HANDLE h = CreateThread(NULL, 0, raster_worker, (LPVOID)(intptr_t)k, 0, NULL);
        SetThreadPriority(h, THREAD_PRIORITY_ABOVE_NORMAL);
        if (k == 0) g_render_worker0 = h;
    }
    log_msg("renderer: %d rasteriser threads", n + 1);
}

static int rb_n, rb_busy;       // triangles that wait to be rounded (remaster_round.inc)
static void rb_flush(void);
static Cmd *rec_cmd(int kind) {
    Rec *t = t_rec;
    if (t->n == t->room) {
        t->room = t->room ? t->room * 2 : 4096;
        t->c = realloc(t->c, sizeof(Cmd) * (size_t)t->room);
        t->r = realloc(t->r, sizeof(CmdR) * (size_t)t->room);
    }
    t->r[t->n].kind = 0;
    Cmd *c = &t->c[t->n++];
    c->kind = (uint8_t)kind;
    c->state = 0;
    return c;
}
static CmdR *last_cmdr(void) { return t_rec ? &t_rec->r[t_rec->n - 1] : &g_cmdr[g_ncmds - 1]; }
static void queue_state(void) {  // g_ds becomes the newest state of the queue
    static DS last_raw;  // g_ds as it was when the newest queued state was made (before scaling)
    if (g_nstates == 0 || memcmp(&last_raw, &g_ds, sizeof(DS)) != 0) {
        if (g_nstates >= MAX_STATES || g_ntg + 2 > MAX_TGT) render_flush_queue();
        last_raw = g_ds;
        DS *st = &g_states[g_nstates++];
        *st = g_ds;
        // remember which colour/depth buffer memory the queue will write
        const Pipe *p = &g_ds.P;
        uint32_t rows = (uint32_t)p->sy2 + 1;  // nothing is drawn below the scissor
        uint32_t fb = p->fb & 0x1FFFFFFF, fbend = fb + p->fbw * rows * (p->fbfmt == 3 ? 4u : 2u);
        uint32_t zb = p->zb & 0x1FFFFFFF, zbend = zb + p->zbw * rows * 2u;
        if (fb < g_pending_lo) g_pending_lo = fb;
        if (fbend > g_pending_hi) g_pending_hi = fbend;
        if (p->ztest || p->clear) {
            if (zb < g_pending_lo) g_pending_lo = zb;
            if (zbend > g_pending_hi) g_pending_hi = zbend;
        }
        if (g_res > 1) {
            int N = g_res;
            target_add(fb, p->fbw, p->fbfmt, p->sy1, p->sy2, p->sx2);
            if (p->ztest || p->clear) target_add(zb, p->zbw, 4, p->sy1, p->sy2, p->sx2);
            st->P.fb = shadow_of(fb); st->P.fbw = p->fbw * N;
            st->P.zb = shadow_of(zb); st->P.zbw = p->zbw * N;
            st->P.sx1 = p->sx1 * N; st->P.sy1 = p->sy1 * N;
            st->P.sx2 = p->sx2 * N + N - 1; st->P.sy2 = p->sy2 * N + N - 1;
        }
    }
}
static Cmd *new_cmd(int kind) {
    if (t_rec) return rec_cmd(kind);
    if (rb_n && !rb_busy) rb_flush();
    if (g_ncmds >= MAX_CMDS) render_flush_queue();
    queue_state();
    Cmd *c = &g_cmds[g_ncmds++];
    c->kind = (uint8_t)kind;
    c->state = (uint16_t)(g_nstates - 1);
    if (g_rm_on) g_cmdr[g_ncmds - 1].kind = 0;
    return c;
}

static uint32_t rm_colour(const Vtx *v) {
    uint32_t c = 0xFF000000u;
    for (int k = 0; k < 3; k++) { float b = v->base[k]; c |= (uint32_t)((b < 0 ? 0 : b > 1 ? 1 : b) * 255.f + 0.5f) << 8 * k; }
    return c;
}
static void rm_corner(RV *o, const Vtx *v, const Vtx *col) {
    uint32_t c = 0xFF000000u;
    for (int k = 0; k < 3; k++) {
        float n = v->wn[k], b = col->base[k];
        o->w[k] = v->wp[k];
        o->n[k] = (int16_t)((n < -1 ? -1 : n > 1 ? 1 : n) * 32767.f);
        c |= (uint32_t)((b < 0 ? 0 : b > 1 ? 1 : b) * 255.f + 0.5f) << 8 * k;
    }
    o->n[3] = 0;
    o->base = c;
}
static void emit_tri(const SV *a, const SV *b, const SV *c, int flat, const SV *fv) {
    Cmd *q = new_cmd(CMD_TRI);
    q->v[0] = *a; q->v[1] = *b; q->v[2] = *c; q->fv = *fv; q->flat = (uint8_t)flat;
    if (g_res > 1) for (int i = 0; i < 3; i++) { q->v[i].x *= g_res; q->v[i].y *= g_res; }
    cmd_rows(q, 3);
}

#define RM_NRMW(x) (int16_t)((x) > 1 ? 32767 * (0.52f + 0.04f * ((x) - 1)) : (x) ? 32767 : 0)
static Vtx lerpv(const Vtx *a, const Vtx *b, float t) {
    Vtx o;
    const float *pa = &a->x, *pb = &b->x;
    float *po = &o.x;
    for (int i = 0; i < (int)(sizeof(Vtx) / sizeof(float)); i++) po[i] = pa[i] + (pb[i] - pa[i]) * t;
    return o;
}

// clip against the near plane (z > -w) and draw
static void draw_tri_clip(const Vtx *v0, const Vtx *v1, const Vtx *v2, int through, int flat, const Vtx *fv) {
    SV s[9], sf;
    if (through) {
        to_screen(v0, &s[0], 1); to_screen(v1, &s[1], 1); to_screen(v2, &s[2], 1);
        to_screen(fv, &sf, 1);
        emit_tri(&s[0], &s[1], &s[2], flat, &sf);
        return;
    }
    // almost always nothing is to be cut off: no copies then
    const Vtx *e[3] = { v0, v1, v2 };
    if (v0->z + v0->w >= 0 && v1->z + v1->w >= 0 && v2->z + v2->w >= 0 && v0->w - 1e-4f >= 0 && v1->w - 1e-4f >= 0 && v2->w - 1e-4f >= 0) {
        for (int k = 0; k < 3; k++) to_screen(e[k], &s[k], 0);
        if (flat) to_screen(fv, &sf, 0);
        emit_tri(&s[0], &s[1], &s[2], flat, flat ? &sf : &s[2]);
        if (!g_rm_on) return;
        CmdR *q = last_cmdr();
        int nw = RM_NRMW(g_rm_nrm);
        q->kind = v0->lit > 0.5f ? 2 : 1;
        for (int k = 0; k < 3; k++) { rm_corner(&q->v[k], e[k], flat ? fv : e[k]); q->v[k].n[3] = nw; }
        return;
    }
    // culling (in screen space, after projection) is handled by the caller via winding
    Vtx in[9], out[9];
    int n = 3, m;
    in[0] = *v0; in[1] = *v1; in[2] = *v2;
    // planes: z >= -w  and w > eps
    for (int plane = 0; plane < 2; plane++) {
        m = 0;
        for (int i = 0; i < n; i++) {
            const Vtx *a = &in[i], *b = &in[(i + 1) % n];
            float da = plane == 0 ? a->z + a->w : a->w - 1e-4f;
            float db = plane == 0 ? b->z + b->w : b->w - 1e-4f;
            if (da >= 0) out[m++] = *a;
            if ((da >= 0) != (db >= 0)) out[m++] = lerpv(a, b, da / (da - db));
        }
        n = m;
        if (n < 3) return;
        memcpy(in, out, sizeof(Vtx) * n);
    }
    for (int i = 0; i < n; i++) to_screen(&in[i], &s[i], 0);
    to_screen(fv, &sf, 0);
    for (int i = 1; i + 1 < n; i++) {
        emit_tri(&s[0], &s[i], &s[i + 1], flat, &sf);
        if (!g_rm_on) continue;
        CmdR *q = last_cmdr();
        const Vtx *p[3] = { &in[0], &in[i], &in[i + 1] };
        q->kind = v0->lit > 0.5f ? 2 : 1;
        for (int k = 0; k < 3; k++) { rm_corner(&q->v[k], p[k], flat ? fv : p[k]); q->v[k].n[3] = RM_NRMW(g_rm_nrm); }
    }
}

static int cull_tri(const Vtx *a, const Vtx *b, const Vtx *c, int through, int flip) {
    if (through || !(R(GE_CULLFACEENABLE) & 1) || S->P.clear) return 0;
    if (a->w <= 0 || b->w <= 0 || c->w <= 0) return 0;  // let clipping deal with it
    float ax = a->x / a->w, ay = a->y / a->w, bx = b->x / b->w, by = b->y / b->w, cx = c->x / c->w, cy = c->y / c->w;
    float area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax);
    int ccw = area > 0;
    if (flip) ccw = !ccw;
    int cullmode = R(GE_CULL) & 1;
    return cullmode ? !ccw : ccw;
}

static void draw_sprite(const Vtx *a, const Vtx *b, int through) {
    Cmd *q = new_cmd(CMD_SPRITE);
    to_screen(a, &q->v[0], through);
    to_screen(b, &q->v[1], through);
    if (g_res > 1) for (int i = 0; i < 2; i++) { q->v[i].x *= g_res; q->v[i].y *= g_res; }
    cmd_rows(q, 2);
}

static void draw_line(const Vtx *a, const Vtx *b, int through) {
    Cmd *q = new_cmd(CMD_LINE);
    to_screen(a, &q->v[0], through);
    to_screen(b, &q->v[1], through);
    if (g_res > 1) for (int i = 0; i < 2; i++) { q->v[i].x *= g_res; q->v[i].y *= g_res; }
    cmd_rows(q, 2);
}

// ---------------------------------------------------------------- primitive command

#define MAXV 65536
static Vtx g_vtx[MAXV];
// ps2char.c (character select): moves or re-maps the vertices of one primitive after the transform
void (*g_vtx_hook)(void *v, int n);

int g_ge_dump;  // >0: log the next N primitives (debugging, --ge-dump-at)

static void dump_prim(int type, int count, const VtxFmt *f, const Vtx *v0) {
    extern uint32_t g_ge_call;
    log_msg("PRIMX call %08X vaddr %08X world %.2f %.2f %.2f bones %d", g_ge_call,
            (R(GE_BASE) << 8 & 0x0F000000) | (R(GE_VADDR) & 0xFFFFFF), g_ge.world[9], g_ge.world[10], g_ge.world[11], g_ge.bonen);
    log_msg("PRIML lit %d lights %d%d%d%d nrm %d wt %d col %d upd %X amb %06X mamb %06X mdif %06X l0 %X dir %.2f %.2f %.2f dif %06X amb %06X fog %d %.4f %.6f %06X view %.3f %.3f %.3f | %.3f %.3f %.3f | %.3f %.3f %.3f | %.1f %.1f %.1f proj %.3f %.3f %.3f %.3f",
            R(GE_LIGHTINGENABLE) & 1, R(0x18) & 1, R(0x19) & 1, R(0x1A) & 1, R(0x1B) & 1, f->nrm, f->wt, f->col, R(GE_MATERIALUPDATE), R(GE_AMBIENTCOLOR),
            R(GE_MATERIALAMBIENT), R(GE_MATERIALDIFFUSE), R(0x5F), f24(R(0x63)), f24(R(0x64)), f24(R(0x65)), R(0x90), R(0x8F), g_ds.P.fog, g_ds.P.fogend, g_ds.P.fogslope, g_ds.P.fogcol,
            g_ge.view[0], g_ge.view[1], g_ge.view[2], g_ge.view[3], g_ge.view[4], g_ge.view[5], g_ge.view[6], g_ge.view[7], g_ge.view[8], g_ge.view[9], g_ge.view[10], g_ge.view[11],
            g_ge.proj[0], g_ge.proj[5], g_ge.proj[10], g_ge.proj[14]);
    log_msg("PRIM t%d n%d vt%06X thr%d tex%d fmt%d %dx%d @%08X func%d clut%X | blend%d %X ztest%d/%d atest%d %X clear%d | fb %08X w%d fmt%d sc %d,%d-%d,%d | v0 %.1f %.1f %.2f w%.2f uv %.2f %.2f c %.2f %.2f %.2f %.2f",
            type, count, R(GE_VTYPE), f->through, R(GE_TEXTUREMAPENABLE) & 1, R(GE_TEXFORMAT) & 15,
            1 << (R(GE_TEXSIZE0) & 15), 1 << ((R(GE_TEXSIZE0) >> 8) & 15),
            (R(GE_TEXADDR0) & 0xFFFFF0) | ((R(GE_TEXBUFWIDTH0) << 8) & 0x0F000000), R(GE_TEXFUNC), R(GE_CLUTFORMAT),
            R(GE_ALPHABLENDENABLE) & 1, R(GE_BLENDMODE), R(GE_ZTESTENABLE) & 1, R(GE_ZTEST) & 7,
            R(GE_ALPHATESTENABLE) & 1, R(GE_ALPHATEST), R(GE_CLEARMODE),
            g_ds.P.fb, g_ds.P.fbw, g_ds.P.fbfmt, g_ds.P.sx1, g_ds.P.sy1, g_ds.P.sx2, g_ds.P.sy2,
            v0->x, v0->y, v0->z, v0->w, v0->u, v0->v, v0->r, v0->g, v0->b, v0->a);
}

#include "remaster_geo.inc"

static void do_prim(uint32_t data) {
    int count = data & 0xFFFF, type = (data >> 16) & 7;
    if (!count) return;
    VtxFmt f;
    vfmt_decode(R(GE_VTYPE), &f);
    uint32_t base = R(GE_BASE) << 8 & 0x0F000000;
    uint32_t vaddr = (base | (R(GE_VADDR) & 0xFFFFFF)) + 0;
    uint32_t iaddr = base | (R(GE_IADDR) & 0xFFFFFF);
    if (count > MAXV) count = MAXV;
    setup_pipe();
    int maxidx = -1;
    for (int i = 0; i < count; i++) {
        int idx = i;
        if (f.idx == 1) idx = RD8(iaddr + i);
        else if (f.idx == 2) idx = RD16(iaddr + i * 2);
        else if (f.idx == 3) idx = (int)RD32(iaddr + i * 4);
        if (idx > maxidx) maxidx = idx;
        RawVtx rv;
        read_vertex(vaddr + idx * f.size * f.nmorph, &f, &rv);
        transform(&rv, &f, &g_vtx[i]);
    }
    // advance pointers like the hardware
    if (f.idx) g_ge.regs[GE_IADDR] = (iaddr + count * (f.idx == 1 ? 1 : f.idx == 2 ? 2 : 4)) & 0xFFFFFF;
    else g_ge.regs[GE_VADDR] = (vaddr + count * f.size * f.nmorph) & 0xFFFFFF;
    if (g_vtx_hook) g_vtx_hook(g_vtx, count);
    int th = f.through;
    int flat = (R(GE_SHADEMODE) & 1) == 0;
    g_stat_prims++;
    if (g_ge_dump > 0) { g_ge_dump--; dump_prim(type, count, &f, &g_vtx[0]); }
    if (g_rm_on && !th && !S->P.clear && rm_geo(type, count, &f, flat)) return;
    switch (type) {
    case 0:
        for (int i = 0; i < count; i++) draw_line(&g_vtx[i], &g_vtx[i], th);
        break;
    case 1:
        for (int i = 0; i + 1 < count; i += 2) draw_line(&g_vtx[i], &g_vtx[i + 1], th);
        break;
    case 2:
        for (int i = 0; i + 1 < count; i++) draw_line(&g_vtx[i], &g_vtx[i + 1], th);
        break;
    case 3:
        for (int i = 0; i + 2 < count; i += 3)
            if (!cull_tri(&g_vtx[i], &g_vtx[i + 1], &g_vtx[i + 2], th, 0))
                draw_tri_clip(&g_vtx[i], &g_vtx[i + 1], &g_vtx[i + 2], th, flat, &g_vtx[i + 2]);
        break;
    case 4:
        for (int i = 0; i + 2 < count; i++)
            if (!cull_tri(&g_vtx[i], &g_vtx[i + 1], &g_vtx[i + 2], th, i & 1))
                draw_tri_clip(&g_vtx[i], &g_vtx[i + 1], &g_vtx[i + 2], th, flat, &g_vtx[i + 2]);
        break;
    case 5:
        for (int i = 1; i + 1 < count; i++)
            if (!cull_tri(&g_vtx[0], &g_vtx[i], &g_vtx[i + 1], th, 0))
                draw_tri_clip(&g_vtx[0], &g_vtx[i], &g_vtx[i + 1], th, flat, &g_vtx[i + 1]);
        break;
    case 6:
        for (int i = 0; i + 1 < count; i += 2) draw_sprite(&g_vtx[i], &g_vtx[i + 1], th);
        break;
    default: break;
    }
}

// ---------------------------------------------------------------- misc commands

static void block_transfer(void) {
    render_flush_queue();  // the copy may read pixels that queued primitives still have to draw
    uint32_t src = (R(GE_TRANSFERSRC) & 0xFFFFF0) | ((R(GE_TRANSFERSRCW) & 0xFF0000) << 8);
    uint32_t dst = (R(GE_TRANSFERDST) & 0xFFFFF0) | ((R(GE_TRANSFERDSTW) & 0xFF0000) << 8);
    uint32_t sw = R(GE_TRANSFERSRCW) & 0x7F8, dw = R(GE_TRANSFERDSTW) & 0x7F8;
    uint32_t sx = R(GE_TRANSFERSRCPOS) & 0x3FF, sy = (R(GE_TRANSFERSRCPOS) >> 10) & 0x3FF;
    uint32_t dx = R(GE_TRANSFERDSTPOS) & 0x3FF, dy = (R(GE_TRANSFERDSTPOS) >> 10) & 0x3FF;
    uint32_t w = (R(GE_TRANSFERSIZE) & 0x3FF) + 1, h = ((R(GE_TRANSFERSIZE) >> 10) & 0x3FF) + 1;
    uint32_t bpp = (R(GE_TRANSFERSTART) & 1) ? 4 : 2;
    if (g_gpu && vk_block_transfer(src, dst, sw, dw, sx, sy, dx, dy, w, h, bpp)) return;
    for (uint32_t y = 0; y < h; y++)
        memmove(ADDR(dst + ((dy + y) * dw + dx) * bpp), ADDR(src + ((sy + y) * sw + sx) * bpp), w * bpp);
}

static void load_clut(uint32_t data) {
    uint32_t addr = (R(GE_CLUTADDR) & 0xFFFFF0) | ((R(GE_CLUTADDRUPPER) << 8) & 0x0F000000);
    uint32_t bytes = (data & 0x3F) * 32;
    if (bytes > sizeof(g_clut)) bytes = sizeof(g_clut);
    if (addr) { memcpy(g_clut, ADDR(addr), bytes); g_clut_bytes = bytes; }
    g_clut_gen++;
}

void render_prim(uint32_t data) { do_prim(data); }

// The portraits of the score display (tools/recomp.py HOOKS): the game draws a head and reads the colours and
// the depths of it back from VRAM at once. In between the software renderer draws, it works right in VRAM; the
// graphics card takes the changed rows over with its next flush (vk_sync_up).
void hook_portrait(int on) {
    if (on == g_readback) return;
    render_flush_queue();
    if (on && g_gpu) vk_download_all();
    g_readback = on;
    if (on) return;
    // the PSP shows VRAM again 2 MB higher with the depth buffer in plain order; the game reads the depths there
    uint32_t zb = 0x04000000u | (R(GE_ZBUFPTR) & 0x1FFFF0);
    memcpy(ADDR(zb + 0x200000), ADDR(zb), 512 * 272 * 2);
}

// test runs only: TENNIS_CAM="seconds:x,y,z,tx,ty,tz;..." puts the eye of the 3D pictures somewhere else, to look at things close up
static void test_eye(void) {
    static struct { float t, e[6]; } cam[64];
    static int n = -1;
    if (n < 0) {
        n = 0;
        for (const char *s = getenv("TENNIS_CAM"); s && *s && n < 64; n++) {
            float *e = cam[n].e;
            if (sscanf(s, "%f:%f,%f,%f,%f,%f,%f", &cam[n].t, e, e + 1, e + 2, e + 3, e + 4, e + 5) != 7) break;
            s = strchr(s, ';');
            if (s) s++;
        }
    }
    if (!n) return;
    float now = (float)(kernel_time_us() / 1e6);
    int i = n - 1;
    while (i >= 0 && now < cam[i].t) i--;
    if (i < 0) return;
    const float *e = cam[i].e;
    float b[3] = { e[0] - e[3], e[1] - e[4], e[2] - e[5] }, l = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    for (int k = 0; k < 3; k++) b[k] /= l;
    float r[3] = { -b[2], 0, b[0] }, rl = sqrtf(r[0] * r[0] + r[2] * r[2]);  // up is -y
    r[0] /= rl; r[2] /= rl;
    float u[3] = { b[1] * r[2] - b[2] * r[1], b[2] * r[0] - b[0] * r[2], b[0] * r[1] - b[1] * r[0] };
    for (int k = 0; k < 3; k++) { g_ge.view[k * 3] = r[k]; g_ge.view[k * 3 + 1] = u[k]; g_ge.view[k * 3 + 2] = b[k]; }
    for (int k = 0; k < 3; k++) { const float *a = k == 0 ? r : k == 1 ? u : b; g_ge.view[9 + k] = -(a[0] * e[0] + a[1] * e[1] + a[2] * e[2]); }
}

void ge_cmd(uint32_t cmd, uint32_t data, uint32_t raw) {
    (void)raw;
    switch (cmd) {
    case GE_WORLDMATRIXNUMBER: g_ge.worldn = data & 0xF; break;
    case GE_WORLDMATRIXDATA: if (g_ge.worldn < 12) g_ge.world[g_ge.worldn++] = f24(data); break;
    case GE_VIEWMATRIXNUMBER: g_ge.viewn = data & 0xF; break;
    case GE_VIEWMATRIXDATA: if (g_ge.viewn < 12) { g_ge.view[g_ge.viewn++] = f24(data); if (g_ge.viewn == 12) test_eye(); } break;
    case GE_PROJMATRIXNUMBER: g_ge.projn = data & 0xF; break;
    case GE_PROJMATRIXDATA: if (g_ge.projn < 16) g_ge.proj[g_ge.projn++] = f24(data); break;
    case GE_TGENMATRIXNUMBER: g_ge.tgenn = data & 0xF; break;
    case GE_TGENMATRIXDATA: if (g_ge.tgenn < 12) g_ge.tgen[g_ge.tgenn++] = f24(data); break;
    case GE_BONEMATRIXNUMBER: g_ge.bonen = data & 0x7F; break;
    case GE_BONEMATRIXDATA: if (g_ge.bonen < 96) g_ge.bone[g_ge.bonen++] = f24(data); break;
    case GE_TRANSFERSTART: g_ge.regs[cmd] = data; block_transfer(); return;
    case GE_LOADCLUT: g_ge.regs[cmd] = data; load_clut(data); return;
    case GE_PRIM: {
        int ps2char_prim(uint32_t data);  // ps2char.c: PS2 character in place of a PSP player
        g_ge.regs[cmd] = data;
        if (!ps2char_prim(data)) do_prim(data);
        return;
    }
    case GE_BEZIER: case GE_SPLINE: {
        static int warned;
        if (!warned++) log_msg("GE: bezier/spline patches not implemented");
        break;
    }
    default: break;
    }
    g_ge.regs[cmd] = data;
}

#include "render_common.inc"
#include "render_vk.inc"
