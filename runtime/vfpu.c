// VFPU (vector unit) interpreter. The generated code calls vfpu_exec() with the raw instruction.
#include <float.h>
#include <stdio.h>
#include <stdlib.h>
#include "cpu.h"
#include "log.h"

#define VD(op) ((op) & 0x7F)
#define VS(op) (((op) >> 8) & 0x7F)
#define VT(op) (((op) >> 16) & 0x7F)
#define PFX_S 0
#define PFX_T 1
#define PFX_D 2
#define CC 3

static int vsize(uint32_t op) { return ((op >> 7) & 1) | ((op >> 14) & 2); }  // 0..3 => 1..4 lanes
static int nlanes(int sz) { return sz + 1; }

static void vregs_of(int out[4], int sz, int reg) {
    int mtx = (reg >> 2) & 7, col = reg & 3, row = 0, len = 0, tr = (reg >> 5) & 1;
    switch (sz) {
    case 0: tr = 0; row = (reg >> 5) & 3; len = 1; break;
    case 1: row = (reg >> 5) & 2; len = 2; break;
    case 2: row = (reg >> 6) & 1; len = 3; break;
    default: row = (reg >> 5) & 2; len = 4; break;
    }
    for (int i = 0; i < len; i++) {
        int idx = mtx * 4;
        if (tr) idx += ((row + i) & 3) + col * 32;
        else idx += col + ((row + i) & 3) * 32;
        out[i] = idx;
    }
}

static void mregs_of(int out[16], int sz, int reg) {
    int mtx = (reg >> 2) & 7, col = reg & 3, row = 0, side = 0, tr = (reg >> 5) & 1;
    switch (sz) {
    case 1: row = (reg >> 5) & 2; side = 2; break;
    case 2: row = (reg >> 6) & 1; side = 3; break;
    default: row = (reg >> 5) & 2; side = 4; break;
    }
    for (int i = 0; i < side; i++)
        for (int j = 0; j < side; j++) {
            int idx = mtx * 4;
            if (tr) idx += ((row + i) & 3) + ((col + j) & 3) * 32;
            else idx += ((col + j) & 3) + ((row + i) & 3) * 32;
            out[j * 4 + i] = idx;
        }
}

// which registers an operand names, worked out once
static uint8_t g_vr[4][128][4], g_mr[4][128][16];
__attribute__((constructor)) static void reg_tables(void) {
    for (int sz = 0; sz < 4; sz++) for (int reg = 0; reg < 128; reg++) {
        int v[4] = { 0 }, m[16] = { 0 };
        vregs_of(v, sz, reg);
        mregs_of(m, sz, reg);
        for (int i = 0; i < 4; i++) g_vr[sz][reg][i] = (uint8_t)v[i];
        for (int i = 0; i < 16; i++) g_mr[sz][reg][i] = (uint8_t)m[i];
    }
}

static void rd_vec(Ctx *c, float *d, int sz, int reg) {
    const uint8_t *r = g_vr[sz][reg];
    for (int i = 0; i < nlanes(sz); i++) d[i] = c->v[r[i]].f;
}
static void wr_vec_raw(Ctx *c, const float *d, int sz, int reg) {
    const uint8_t *r = g_vr[sz][reg];
    for (int i = 0; i < nlanes(sz); i++) c->v[r[i]].f = d[i];
}
static void rd_mtx(Ctx *c, float *d, int sz, int reg) {
    const uint8_t *r = g_mr[sz][reg];
    int n = sz + 1;
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) d[j * 4 + i] = c->v[r[j * 4 + i]].f;
}
static void wr_mtx(Ctx *c, const float *d, int sz, int reg) {
    const uint8_t *r = g_mr[sz][reg];
    int n = sz + 1;
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) c->v[r[j * 4 + i]].f = d[j * 4 + i];
}

static const float k_pfx_const[8] = { 0.0f, 1.0f, 2.0f, 0.5f, 3.0f, 1.0f / 3.0f, 0.25f, 1.0f / 6.0f };

static void apply_src_pfx(Ctx *c, float *v, int n, int which) {
    uint32_t p = c->vctrl[which];
    if (p == 0xE4) return;
    float o[4] = { v[0], n > 1 ? v[1] : 0, n > 2 ? v[2] : 0, n > 3 ? v[3] : 0 };
    for (int i = 0; i < n; i++) {
        int sw = (p >> (i * 2)) & 3, ab = (p >> (8 + i)) & 1, cs = (p >> (12 + i)) & 1, ng = (p >> (16 + i)) & 1;
        float x;
        if (!cs) { x = o[sw]; if (ab) x = fabsf(x); }
        else x = k_pfx_const[sw + ab * 4];
        if (ng) x = -x;
        v[i] = x;
    }
}

static void rd_s(Ctx *c, float *d, int sz, int reg) { rd_vec(c, d, sz, reg); apply_src_pfx(c, d, nlanes(sz), PFX_S); }
static void rd_t(Ctx *c, float *d, int sz, int reg) { rd_vec(c, d, sz, reg); apply_src_pfx(c, d, nlanes(sz), PFX_T); }

static void wr_d(Ctx *c, float *d, int sz, int reg) {
    uint32_t p = c->vctrl[PFX_D];
    const uint8_t *r = g_vr[sz][reg];
    if (!p) { for (int i = 0; i < nlanes(sz); i++) c->v[r[i]].f = d[i]; return; }
    for (int i = 0; i < nlanes(sz); i++) {
        float x = d[i];
        int sat = (p >> (i * 2)) & 3;
        if (sat == 1) x = x != x ? x : (x < 0 ? 0 : (x > 1 ? 1 : x));
        else if (sat == 3) x = x != x ? x : (x < -1 ? -1 : (x > 1 ? 1 : x));
        if (!((p >> (8 + i)) & 1)) c->v[r[i]].f = x;
    }
}

static void eat_pfx(Ctx *c) { c->vctrl[PFX_S] = 0xE4; c->vctrl[PFX_T] = 0xE4; c->vctrl[PFX_D] = 0; }

static void wr_d_u32(Ctx *c, uint32_t *d, int sz, int reg) {
    uint32_t p = c->vctrl[PFX_D];
    const uint8_t *r = g_vr[sz][reg];
    for (int i = 0; i < nlanes(sz); i++)
        if (!((p >> (8 + i)) & 1)) c->v[r[i]].u = d[i];
}

static float vsin(float a) { return (float)sin((double)a * (M_PI / 2.0)); }
static float vcos(float a) { return (float)cos((double)a * (M_PI / 2.0)); }

static uint32_t f2i_round(double d, int mode) {
    if (d != d) return 0x7FFFFFFFu;
    double r;
    switch (mode) {
    case 0: r = nearbyint(d); break;
    case 1: r = trunc(d); break;
    case 2: r = ceil(d); break;
    default: r = floor(d); break;
    }
    if (r >= 2147483647.0) return 0x7FFFFFFFu;
    if (r <= -2147483648.0) return 0x80000000u;
    return (uint32_t)(int32_t)r;
}

static float half_to_float(uint16_t h) {
    uint32_t s = (h >> 15) & 1, e = (h >> 10) & 31, m = h & 0x3FF;
    float f;
    if (e == 0) f = ldexpf((float)m, -24);
    else if (e == 31) f = m ? NAN : INFINITY;
    else f = ldexpf((float)(m | 0x400), (int)e - 25);
    return s ? -f : f;
}

static int vcmp_cond(float s, float t, int cond) {
    switch (cond) {
    case 0: return 0;
    case 1: return s == t;
    case 2: return s < t;
    case 3: return s <= t;
    case 4: return 1;
    case 5: return s != t;
    case 6: return s >= t;
    case 7: return s > t;
    case 8: return s == 0.0f;
    case 9: return s != s;
    case 10: return isinf(s);
    case 11: return s != s || isinf(s);
    case 12: return s != 0.0f;
    case 13: return s == s;
    case 14: return !isinf(s);
    default: return !(s != s || isinf(s));
    }
}

static const float k_vcst[32] = {
    0.0f, FLT_MAX, 1.41421356f, 0.70710678f, 1.12837917f, 0.63661977f, 0.31830989f, 0.78539816f,
    1.57079633f, 3.14159265f, 2.71828183f, 1.44269504f, 0.43429448f, 0.69314718f, 2.30258509f, 6.28318531f,
    0.52359878f, 0.30103000f, 3.32192809f, 0.86602540f, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
};

static void vfpu_unknown(Ctx *c, uint32_t op) {
    static int reported = 0;
    if (reported++ < 32) log_msg("VFPU: unimplemented op %08X", op);
    eat_pfx(c);
}

void vfpu_exec(Ctx *c, uint32_t op) {
    int o = op >> 26;
    int sz = vsize(op);
    int n = nlanes(sz);
    float s[16], t[16], d[16];
    switch (o) {
    case 0x12: {  // mfv/mtv
        int rsf = (op >> 21) & 31, rt = (op >> 16) & 31, vr = op & 0xFF;
        if (rsf == 3) {
            uint32_t v = vr < 128 ? c->v[vr].u : c->vctrl[vr & 15];
            if (vr >= 128 && (vr & 15) == CC) v = c->vctrl[CC];
            if (rt) c->r[rt] = v;
        } else if (rsf == 7) {
            if (vr < 128) c->v[vr].u = c->r[rt];
            else {
                int cr = vr & 15;
                if (cr <= 2) c->vctrl[cr] = c->r[rt] & (cr == 2 ? 0xFFF : 0xFFFFF);
                else if (cr == 3) c->vctrl[cr] = c->r[rt] & 0x3F;
                else c->vctrl[cr] = c->r[rt];
            }
        } else vfpu_unknown(c, op);
        return;
    }
    case 0x32: case 0x3A: {  // lv.s / sv.s
        int vt = ((op >> 16) & 0x1F) | ((op & 3) << 5);
        uint32_t addr = c->r[(op >> 21) & 31] + (int16_t)(op & 0xFFFC);
        if (o == 0x32) c->v[vt].u = RD32(addr);
        else WR32(addr, c->v[vt].u);
        return;
    }
    case 0x36: case 0x3E: {  // lv.q / sv.q
        int vt = ((op >> 16) & 0x1F) | ((op & 1) << 5);
        uint32_t addr = c->r[(op >> 21) & 31] + (int16_t)(op & 0xFFFC);
        const uint8_t *r = g_vr[3][vt];
        for (int i = 0; i < 4; i++) {
            if (o == 0x36) c->v[r[i]].u = RD32(addr + 4 * i);
            else WR32(addr + 4 * i, c->v[r[i]].u);
        }
        return;
    }
    case 0x18: {
        int sub = (op >> 23) & 7;
        rd_s(c, s, sz, VS(op)); rd_t(c, t, sz, VT(op));
        for (int i = 0; i < n; i++) {
            switch (sub) {
            case 0: d[i] = s[i] + t[i]; break;
            case 1: d[i] = s[i] - t[i]; break;
            case 2: d[i] = ldexpf(s[i], (int)t[i]); break;
            case 7: d[i] = s[i] / t[i]; break;
            default: vfpu_unknown(c, op); return;
            }
        }
        wr_d(c, d, sz, VD(op)); eat_pfx(c);
        return;
    }
    case 0x19: {
        int sub = (op >> 23) & 7;
        rd_s(c, s, sz, VS(op)); rd_t(c, t, sz, VT(op));
        switch (sub) {
        case 0: for (int i = 0; i < n; i++) d[i] = s[i] * t[i]; wr_d(c, d, sz, VD(op)); break;
        case 1: { float a = 0; for (int i = 0; i < n; i++) a += s[i] * t[i]; d[0] = a; wr_d(c, d, 0, VD(op)); break; }
        case 2: { float k = t[0]; rd_t(c, t, 0, VT(op)); k = t[0]; for (int i = 0; i < n; i++) d[i] = s[i] * k; wr_d(c, d, sz, VD(op)); break; }
        case 4: { float a = 0; for (int i = 0; i < n; i++) a += (i == n - 1 ? 1.0f : s[i]) * t[i]; d[0] = a; wr_d(c, d, 0, VD(op)); break; }
        case 5: d[0] = s[1] * t[2]; d[1] = s[2] * t[0]; d[2] = s[0] * t[1]; wr_d(c, d, sz, VD(op)); break;
        case 6: d[0] = s[0] * t[1] - s[1] * t[0]; wr_d(c, d, 0, VD(op)); break;
        default: vfpu_unknown(c, op); return;
        }
        eat_pfx(c);
        return;
    }
    case 0x1B: {
        int sub = (op >> 23) & 7;
        rd_s(c, s, sz, VS(op)); rd_t(c, t, sz, VT(op));
        if (sub == 0) {
            int cond = op & 15, cc = 0, any = 0, all = 1;
            for (int i = 0; i < n; i++) {
                int b = vcmp_cond(s[i], t[i], cond);
                cc |= b << i; any |= b; all &= b;
            }
            c->vctrl[CC] = (c->vctrl[CC] & ~0x3Fu) | cc | (any << 4) | (all << 5);
            eat_pfx(c);
            return;
        }
        for (int i = 0; i < n; i++) {
            switch (sub) {
            case 2: d[i] = s[i] < t[i] ? s[i] : t[i]; break;
            case 3: d[i] = s[i] > t[i] ? s[i] : t[i]; break;
            case 5: d[i] = s[i] < t[i] ? -1.0f : (s[i] > t[i] ? 1.0f : 0.0f); break;
            case 6: d[i] = s[i] >= t[i] ? 1.0f : 0.0f; break;
            case 7: d[i] = s[i] < t[i] ? 1.0f : 0.0f; break;
            default: vfpu_unknown(c, op); return;
            }
        }
        wr_d(c, d, sz, VD(op)); eat_pfx(c);
        return;
    }
    case 0x34: {
        int grp = (op >> 21) & 31, sub = (op >> 16) & 31;
        if (grp == 0) {
            rd_s(c, s, sz, VS(op));
            for (int i = 0; i < n; i++) {
                float x = s[i];
                switch (sub) {
                case 0: d[i] = x; break;
                case 1: d[i] = fabsf(x); break;
                case 2: d[i] = -x; break;
                case 3: d[i] = (i == (VD(op) & (n == 2 ? 1 : 3))) ? 1.0f : 0.0f; break;
                case 4: d[i] = x != x ? x : (x < 0 ? 0 : (x > 1 ? 1 : x)); break;
                case 5: d[i] = x != x ? x : (x < -1 ? -1 : (x > 1 ? 1 : x)); break;
                case 6: d[i] = 0.0f; break;
                case 7: d[i] = 1.0f; break;
                case 16: d[i] = 1.0f / x; break;
                case 17: d[i] = 1.0f / sqrtf(x); break;
                case 18: d[i] = vsin(x); break;
                case 19: d[i] = vcos(x); break;
                case 20: d[i] = exp2f(x); break;
                case 21: d[i] = log2f(x); break;
                case 22: d[i] = sqrtf(x); break;
                case 23: d[i] = (float)(asin((double)x) * 2.0 / M_PI); break;
                case 24: d[i] = -1.0f / x; break;
                case 26: d[i] = -vsin(x); break;
                case 28: d[i] = exp2f(-x); break;
                default: vfpu_unknown(c, op); return;
                }
            }
            wr_d(c, d, sz, VD(op)); eat_pfx(c);
            return;
        }
        if (grp == 1) {
            uint32_t u[4] = { 0 }, src[4];
            const uint8_t *r = g_vr[sz][VS(op)];
            for (int i = 0; i < n; i++) src[i] = c->v[r[i]].u;
            switch (sub) {
            case 0: case 1: case 2: case 3:  // vrnd*: deterministic pseudo random
                for (int i = 0; i < n; i++) { u[i] = (uint32_t)rand(); d[i] = (sub == 2) ? 1.0f + (u[i] & 0xFFFF) / 65536.0f : (sub == 3 ? 2.0f + (u[i] & 0xFFFF) / 32768.0f : 0); }
                if (sub >= 2) wr_d(c, d, sz, VD(op)); else if (sub == 1) wr_d_u32(c, u, sz, VD(op));
                eat_pfx(c); return;
            case 19: {  // vh2f: n halves pairs -> 2n floats
                int on = n * 2 > 4 ? 4 : n * 2;
                for (int i = 0; i < on; i++) d[i] = half_to_float((uint16_t)(src[i / 2] >> ((i & 1) * 16)));
                wr_d(c, d, on - 1, VD(op)); eat_pfx(c); return;
            }
            case 24: {  // vuc2i: 4 u8 -> 4 ints
                for (int i = 0; i < 4; i++) { uint32_t b = (src[0] >> (i * 8)) & 0xFF; u[i] = (b << 24) | (b << 16) | (b << 8) | b; u[i] >>= 1; }
                wr_d_u32(c, u, 3, VD(op)); eat_pfx(c); return;
            }
            case 25: {  // vc2i: 4 s8 -> 4 ints
                for (int i = 0; i < 4; i++) u[i] = ((src[0] >> (i * 8)) & 0xFF) << 24;
                wr_d_u32(c, u, 3, VD(op)); eat_pfx(c); return;
            }
            case 26: case 27: {  // vus2i / vs2i: halves -> ints
                int on = n * 2 > 4 ? 4 : n * 2;
                for (int i = 0; i < on; i++) {
                    uint32_t h = (src[i / 2] >> ((i & 1) * 16)) & 0xFFFF;
                    u[i] = sub == 26 ? (h << 15) : (h << 16);
                }
                wr_d_u32(c, u, on - 1, VD(op)); eat_pfx(c); return;
            }
            case 28: case 29: {  // vi2uc / vi2c
                uint32_t r0 = 0;
                for (int i = 0; i < 4; i++) {
                    int32_t v = (int32_t)src[i];
                    uint32_t b = sub == 28 ? (v < 0 ? 0 : (uint32_t)v >> 23) : ((uint32_t)v >> 24);
                    r0 |= (b & 0xFF) << (i * 8);
                }
                u[0] = r0; wr_d_u32(c, u, 0, VD(op)); eat_pfx(c); return;
            }
            case 30: case 31: {  // vi2us / vi2s
                int on = n / 2;
                for (int i = 0; i < on; i++) {
                    uint32_t lo, hi;
                    if (sub == 30) {
                        int32_t a = (int32_t)src[i * 2], b = (int32_t)src[i * 2 + 1];
                        lo = a < 0 ? 0 : (uint32_t)a >> 15; hi = b < 0 ? 0 : (uint32_t)b >> 15;
                    } else { lo = src[i * 2] >> 16; hi = src[i * 2 + 1] >> 16; }
                    u[i] = (lo & 0xFFFF) | (hi << 16);
                }
                wr_d_u32(c, u, on - 1, VD(op)); eat_pfx(c); return;
            }
            default: vfpu_unknown(c, op); return;
            }
        }
        if (grp == 2) {
            rd_s(c, s, sz, VS(op));
            switch (sub) {
            case 0: d[0] = fminf(s[0], s[1]); d[1] = fmaxf(s[0], s[1]); d[2] = fminf(s[2], s[3]); d[3] = fmaxf(s[2], s[3]); break;
            case 1: d[0] = fmaxf(s[0], s[3]); d[1] = fmaxf(s[1], s[2]); d[2] = fminf(s[1], s[2]); d[3] = fminf(s[0], s[3]); break;
            case 2: d[0] = s[0] + s[1]; d[1] = s[0] - s[1]; d[2] = s[2] + s[3]; d[3] = s[2] - s[3]; break;
            case 3: d[0] = s[0] + s[2]; d[1] = s[1] + s[3]; d[2] = s[0] - s[2]; d[3] = s[1] - s[3]; break;
            case 4: for (int i = 0; i < n; i++) d[i] = 1.0f - s[i]; break;
            case 6: { float a = 0; for (int i = 0; i < n; i++) a += s[i]; d[0] = a; wr_d(c, d, 0, VD(op)); eat_pfx(c); return; }
            case 7: { float a = 0; for (int i = 0; i < n; i++) a += s[i]; d[0] = a / n; wr_d(c, d, 0, VD(op)); eat_pfx(c); return; }
            case 8: d[0] = fmaxf(s[0], s[1]); d[1] = fminf(s[0], s[1]); d[2] = fmaxf(s[2], s[3]); d[3] = fminf(s[2], s[3]); break;
            case 9: d[0] = fminf(s[0], s[3]); d[1] = fminf(s[1], s[2]); d[2] = fmaxf(s[1], s[2]); d[3] = fmaxf(s[0], s[3]); break;
            case 10: for (int i = 0; i < n; i++) d[i] = s[i] > 0 ? 1.0f : (s[i] < 0 ? -1.0f : 0.0f); break;
            default: vfpu_unknown(c, op); return;
            }
            wr_d(c, d, sz, VD(op)); eat_pfx(c);
            return;
        }
        if (grp == 3) {
            for (int i = 0; i < n; i++) d[i] = k_vcst[sub];
            wr_d(c, d, sz, VD(op)); eat_pfx(c);
            return;
        }
        if (grp >= 16 && grp <= 19) {
            rd_s(c, s, sz, VS(op));
            uint32_t u[4];
            for (int i = 0; i < n; i++) u[i] = f2i_round(ldexp((double)s[i], sub), grp - 16);
            wr_d_u32(c, u, sz, VD(op)); eat_pfx(c);
            return;
        }
        if (grp == 20) {
            const uint8_t *r = g_vr[sz][VS(op)];
            for (int i = 0; i < n; i++) d[i] = ldexpf((float)c->v[r[i]].i, -sub);
            wr_d(c, d, sz, VD(op)); eat_pfx(c);
            return;
        }
        if (grp == 21) {  // vcmovt / vcmovf
            int tf = (op >> 19) & 1, imm3 = (op >> 16) & 7;
            rd_s(c, s, sz, VS(op));
            const uint8_t *r = g_vr[sz][VD(op)];
            uint32_t cc = c->vctrl[CC];
            for (int i = 0; i < n; i++) {
                int bit = imm3 < 6 ? ((cc >> imm3) & 1) : (imm3 == 6 ? ((cc >> i) & 1) : 1);
                int take = tf ? !bit : bit;
                d[i] = take ? s[i] : c->v[r[i]].f;
            }
            wr_d(c, d, sz, VD(op)); eat_pfx(c);
            return;
        }
        vfpu_unknown(c, op);
        return;
    }
    case 0x37: {
        int sub = (op >> 23) & 7;
        switch (sub) {
        case 0: case 1: c->vctrl[PFX_S] = op & 0xFFFFF; return;
        case 2: case 3: c->vctrl[PFX_T] = op & 0xFFFFF; return;
        case 4: case 5: c->vctrl[PFX_D] = op & 0xFFF; return;
        case 6: c->v[(op >> 16) & 0x7F].f = (float)(int16_t)(op & 0xFFFF); eat_pfx(c); return;
        case 7: c->v[(op >> 16) & 0x7F].f = half_to_float((uint16_t)op); eat_pfx(c); return;
        }
        return;
    }
    case 0x3C: {
        int sub = (op >> 23) & 7;
        if (sub == 7) {
            if (((op >> 21) & 3) == 0) {
                int m = (op >> 16) & 7;
                memset(d, 0, sizeof(d));
                if (m == 0) rd_mtx(c, d, sz, VS(op));
                else if (m == 3) { for (int i = 0; i < 4; i++) d[i * 4 + i] = 1.0f; }
                else if (m == 7) { for (int i = 0; i < 16; i++) d[i] = 1.0f; }
                wr_mtx(c, d, sz, VD(op)); eat_pfx(c);
                return;
            }
            if (((op >> 21) & 3) == 1) {  // vrot
                int imm = (op >> 16) & 31;
                float a; { const uint8_t *r = g_vr[0][VS(op)]; a = c->v[r[0]].f; }
                float sn = vsin(a), cs = vcos(a);
                if (imm & 16) sn = -sn;
                int sl = (imm >> 2) & 3, cl = imm & 3;
                for (int i = 0; i < 4; i++) d[i] = 0;
                if (sl == cl) { for (int i = 0; i < 4; i++) d[i] = sn; }
                else d[sl] = sn;
                d[cl] = cs;
                wr_d(c, d, sz, VD(op)); eat_pfx(c);
                return;
            }
            vfpu_unknown(c, op);
            return;
        }
        if (sub == 0) {  // vmmul
            rd_mtx(c, s, sz, VS(op)); rd_mtx(c, t, sz, VT(op));
            for (int a = 0; a < n; a++)
                for (int b = 0; b < n; b++) {
                    float sum = 0;
                    for (int k = 0; k < n; k++) sum += s[b * 4 + k] * t[a * 4 + k];
                    d[a * 4 + b] = sum;
                }
            wr_mtx(c, d, sz, VD(op)); eat_pfx(c);
            return;
        }
        if (sub >= 1 && sub <= 3) {  // vtfm / vhtfm
            int ins = sub;
            int msz = ins;  // matrix side = ins+1 ... see below
            rd_mtx(c, s, ins, VS(op));
            int homog = (n == ins);
            int tsz = homog ? ins - 1 : ins;
            rd_vec(c, t, tsz, VT(op));
            int side = ins + 1;
            for (int i = 0; i < side; i++) {
                float sum = 0;
                for (int k = 0; k < side; k++) {
                    float tv = (homog && k == side - 1) ? 1.0f : t[k];
                    sum += s[i * 4 + k] * tv;
                }
                d[i] = sum;
            }
            (void)msz;
            wr_d(c, d, ins, VD(op)); eat_pfx(c);
            return;
        }
        if (sub == 4) {  // vmscl
            rd_mtx(c, s, sz, VS(op));
            const uint8_t *r = g_vr[0][VT(op)];
            float k = c->v[r[0]].f;
            for (int i = 0; i < 16; i++) d[i] = s[i] * k;
            wr_mtx(c, d, sz, VD(op)); eat_pfx(c);
            return;
        }
        if (sub == 5) {  // vcrsp.t / vqmul.q
            rd_vec(c, s, sz, VS(op)); rd_vec(c, t, sz, VT(op));
            if (n == 3) {
                d[0] = s[1] * t[2] - s[2] * t[1];
                d[1] = s[2] * t[0] - s[0] * t[2];
                d[2] = s[0] * t[1] - s[1] * t[0];
            } else {
                d[0] = s[0] * t[3] + s[1] * t[2] - s[2] * t[1] + s[3] * t[0];
                d[1] = -s[0] * t[2] + s[1] * t[3] + s[2] * t[0] + s[3] * t[1];
                d[2] = s[0] * t[1] - s[1] * t[0] + s[2] * t[3] + s[3] * t[2];
                d[3] = -s[0] * t[0] - s[1] * t[1] - s[2] * t[2] + s[3] * t[3];
            }
            wr_d(c, d, sz, VD(op)); eat_pfx(c);
            return;
        }
        vfpu_unknown(c, op);
        return;
    }
    case 0x3F:
        return;  // vnop / vsync / vflush
    }
    vfpu_unknown(c, op);
}
