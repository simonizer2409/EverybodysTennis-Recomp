// The remastered look, plants and small things on Laguna Beach (included by remaster.inc).
//
// Everything here is grown by this file from a few rules; nothing comes from the game. The shapes are made once in
// world places (metres, y points DOWN), stay on the graphics card and move in the wind there (rm_plant.vert).
// The court and the ground the players run on stay free.

typedef struct { float p[3]; int8_t n[4]; uint8_t c[4]; float uv[2], sway[2]; } PlV;  // c.a: light shining through; uv: across -1..1, along 0..1, below 0: no leaf; sway: metres, phase
typedef struct { int first, count, far_; float at[3], r; } PlG;
#define PL_MAX 1300000
#define PL_GROUPS 256
static PlV *pl_v;
static int pl_n, pl_ng;
static PlG pl_g[PL_GROUPS];
static VkBuffer pl_vb;
static uint32_t pl_seed = 1;

static float pl_rnd(void) { pl_seed = pl_seed * 1664525u + 1013904223u; return (float)(pl_seed >> 8) / 16777216.f; }
static float pl_in(float a, float b) { return a + (b - a) * pl_rnd(); }
static void pl_cross(const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static void pl_put(const float *p, const float *n, const float *c, float through, float u, float v, float sway, float phase) {
    if (pl_n >= PL_MAX) return;
    PlV *o = &pl_v[pl_n++];
    memcpy(o->p, p, 12);
    for (int k = 0; k < 3; k++) {
        o->n[k] = (int8_t)(n[k] * 127.f);
        float x = c[k] < 0 ? 0 : c[k] > 1 ? 1 : c[k];
        o->c[k] = (uint8_t)(x * 255.f + 0.5f);
    }
    o->n[3] = 127;
    o->c[3] = (uint8_t)(through * 255.f);
    o->uv[0] = u; o->uv[1] = v; o->sway[0] = sway; o->sway[1] = phase;
}
static void pl_begin(float x, float y, float z, float r, int far_) {
    PlG *g = &pl_g[pl_ng < PL_GROUPS ? pl_ng++ : PL_GROUPS - 1];
    g->first = pl_n; g->at[0] = x; g->at[1] = y; g->at[2] = z; g->r = r; g->far_ = far_;
}
static void pl_end(void) { pl_g[pl_ng - 1].count = pl_n - pl_g[pl_ng - 1].first; }

typedef struct { float len, wid, bend, fold, peak, sway, phase, through, dark; int seg; } PlLeaf;  // peak: where it is widest; dark: brightness at its foot
// a leaf from p along d (unit), its upper side towards up; bends down on its way
static void pl_leaf(const float *p, const float *d, const float *up, const float *col, const PlLeaf *l) {
    float side[3], q[3] = { p[0], p[1], p[2] }, t[3] = { d[0], d[1], d[2] };
    pl_cross(t, up, side);
    if (unit3(side) < 1e-4f) { side[0] = 1; side[1] = side[2] = 0; }
    struct { float m[3], a[3], b[3], n[3], na[3], nb[3], v; } r[9];
    int seg = l->seg > 8 ? 8 : l->seg;
    for (int i = 0; i <= seg; i++) {
        float v = (float)i / (float)seg, n[3], e = powf(v, l->peak);
        float w = l->wid * 0.5f * sinf(3.14159f * (0.04f + 0.96f * e));
        if (i == seg) w = 0;
        pl_cross(side, t, n);
        unit3(n);
        r[i].v = v;
        for (int k = 0; k < 3; k++) {
            r[i].m[k] = q[k]; r[i].n[k] = n[k];
            r[i].a[k] = q[k] - side[k] * w + n[k] * w * l->fold; r[i].b[k] = q[k] + side[k] * w + n[k] * w * l->fold;
            r[i].na[k] = n[k] + side[k] * l->fold; r[i].nb[k] = n[k] - side[k] * l->fold;
        }
        unit3(r[i].na); unit3(r[i].nb);
        for (int k = 0; k < 3; k++) q[k] += t[k] * l->len / (float)seg;
        t[1] += l->bend / (float)seg;
        unit3(t);
    }
#define PL_C(i, what, nn, u) { float c[3], s = l->dark + (1 - l->dark) * r[i].v; for (int k = 0; k < 3; k++) c[k] = col[k] * s; pl_put(r[i].what, r[i].nn, c, l->through, u, r[i].v, l->sway * (0.4f + 0.6f * r[i].v), l->phase); }
    for (int i = 0; i < seg; i++) {
        PL_C(i, m, n, 0) PL_C(i, a, na, -1) PL_C(i + 1, m, n, 0)
        PL_C(i, m, n, 0) PL_C(i + 1, m, n, 0) PL_C(i, b, nb, 1)
        if (i == seg - 1) break;
        PL_C(i, a, na, -1) PL_C(i + 1, a, na, -1) PL_C(i + 1, m, n, 0)
        PL_C(i, b, nb, 1) PL_C(i + 1, m, n, 0) PL_C(i + 1, b, nb, 1)
    }
#undef PL_C
}
static const float pl_up[3] = { 0, -1, 0 };
static void pl_mix(const float *a, const float *b, float t, float s, float *o) { for (int k = 0; k < 3; k++) o[k] = (a[k] + (b[k] - a[k]) * t) * s; }

// a round body: rings of a profile (radius, height) turned around the upright axis through c
static void pl_lathe(const float *c, const float (*prof)[2], int np, int seg, const float *col, float rough, float ribs, float uvk) {
    for (int i = 0; i + 1 < np; i++) for (int j = 0; j < seg; j++) {
        float p[4][3], n[4][3], cc[4][3];
        for (int q = 0; q < 4; q++) {
            int a = i + (q >> 1), b = (j + (q & 1)) % seg, a0 = a > 0 ? a - 1 : a, a1 = a + 1 < np ? a + 1 : a;
            float w = 6.2831853f * (float)b / (float)seg, rr = prof[a][0] * (1 + rough * (sinf(w * 3 + c[0] * 7) * 0.5f + sinf(w * 5 + (float)a) * 0.4f) + ribs * ((b & 1) ? 0.5f : -0.5f));
            p[q][0] = c[0] + cosf(w) * rr; p[q][1] = c[1] - prof[a][1]; p[q][2] = c[2] + sinf(w) * rr;
            float dr = prof[a1][0] - prof[a0][0], dh = prof[a1][1] - prof[a0][1];
            n[q][0] = cosf(w) * dh; n[q][1] = dr; n[q][2] = sinf(w) * dh;
            if (unit3(n[q]) < 1e-6f) { n[q][0] = n[q][2] = 0; n[q][1] = -1; }
            float s = 1 + ribs * ((b & 1) ? 1.f : -1.5f) + 0.08f * sinf(w * 2 + (float)a * 1.7f);
            for (int k = 0; k < 3; k++) cc[q][k] = col[k] * s;
        }
        static const int o[6] = { 0, 1, 2, 1, 3, 2 };
        for (int q = 0; q < 6; q++) pl_put(p[o[q]], n[o[q]], cc[o[q]], 0, 0, uvk, 0, 0);
    }
}

// ---------------------------------------------------------------- plants

static void pl_dir(float turn, float rise, float *d) { d[0] = cosf(turn) * cosf(rise); d[1] = -sinf(rise); d[2] = sinf(turn) * cosf(rise); }

static void pl_grass(float x, float y, float z, int blades, float h, float spread, const float *c0, const float *c1) {
    float ph = pl_in(0, 6.28f);
    for (int i = 0; i < blades; i++) {
        float a = pl_in(0, 6.2832f), r = sqrtf(pl_rnd()) * spread, d[3], up[3], col[3], len = h * pl_in(0.55f, 1.15f);
        float p[3] = { x + cosf(a) * r, y, z + sinf(a) * r };
        a += pl_in(-0.9f, 0.9f);
        pl_dir(a, pl_in(0.95f, 1.45f), d);
        up[0] = -cosf(a); up[1] = -0.3f; up[2] = -sinf(a);
        pl_mix(c0, c1, pl_rnd(), pl_in(0.8f, 1.15f), col);
        PlLeaf l = { len, len * 0.055f + 0.008f, pl_in(0.4f, 1.6f), 0.35f, 0.45f, len * 0.10f, ph + r * 3, 0.75f, 0.35f, 4 };
        pl_leaf(p, d, up, col, &l);
    }
}
// a feathered leaf: a stem with small leaves on both sides
static void pl_frond(const float *p0, float turn, float rise, float len, float wid, float droop, int pairs, const float *col, float sway, float phase) {
    float p[3] = { p0[0], p0[1], p0[2] }, d[3], side[3] = { -sinf(turn), 0, cosf(turn) };
    pl_dir(turn, rise, d);
    float stem[3];
    pl_mix(col, col, 0, 0.75f, stem);
    float step = len / (float)pairs, prev[3];
    for (int i = 0; i < pairs; i++) {
        float v = ((float)i + 0.5f) / (float)pairs, w = wid * sinf(3.14159f * powf(0.10f + 0.88f * v, 0.75f)), n[3], sw = sway * v * v;
        memcpy(prev, p, 12);
        for (int k = 0; k < 3; k++) p[k] += d[k] * step;
        pl_cross(side, d, n);
        unit3(n);
        if (n[1] > 0) for (int k = 0; k < 3; k++) n[k] = -n[k];
        // the stem: a thin band
        float t = 0.010f * len * (1.1f - v), q[4][3];
        for (int k = 0; k < 3; k++) { q[0][k] = prev[k] - side[k] * t; q[1][k] = prev[k] + side[k] * t; q[2][k] = p[k] - side[k] * t; q[3][k] = p[k] + side[k] * t; }
        static const int o[6] = { 0, 1, 2, 1, 3, 2 };
        for (int k = 0; k < 6; k++) pl_put(q[o[k]], n, stem, 0.3f, 0, -1, sw, phase);
        for (int s = -1; s <= 1; s += 2) {
            float e[3], c[3];
            for (int k = 0; k < 3; k++) e[k] = side[k] * (float)s * 0.86f + d[k] * 0.50f + n[k] * 0.12f;
            unit3(e);
            pl_mix(col, col, 0, 0.82f + 0.3f * v + pl_in(-0.07f, 0.07f), c);
            PlLeaf l = { w * pl_in(0.92f, 1.08f), step * 0.95f, 0.45f, 0.2f, 0.7f, sw + 0.004f, phase, 0.8f, 0.8f, 2 };
            pl_leaf(p, e, n, c, &l);
        }
        d[1] += droop / (float)pairs * (0.4f + 1.2f * v);
        unit3(d);
    }
}
static void pl_fern(float x, float y, float z, float size, int fronds, int pairs) {
    static const float a[3] = { 0.20f, 0.40f, 0.09f }, b[3] = { 0.36f, 0.56f, 0.13f };
    float t0 = pl_in(0, 6.28f), p[3] = { x, y, z }, col[3];
    for (int i = 0; i < fronds; i++) {
        int in = i >= fronds * 2 / 3;
        pl_mix(a, b, pl_rnd() * 0.7f + (in ? 0.3f : 0), 1, col);
        float len = size * pl_in(0.8f, 1.1f) * (in ? 0.7f : 1.f);
        pl_frond(p, t0 + (float)i * 2.39996f + pl_in(-0.2f, 0.2f), in ? pl_in(1.05f, 1.3f) : pl_in(0.65f, 0.95f), len, len * 0.24f, pl_in(1.5f, 2.2f), pairs, col, len * 0.05f, t0 + (float)i);
    }
}
static void pl_flower(const float *p, const float *n, float size, const float *col, float phase, float sway) {
    float s[3], t[3], a0 = pl_in(0, 6.28f);
    pl_cross(n, fabsf(n[1]) > 0.8f ? (const float[3]){ 1, 0, 0 } : pl_up, s);
    unit3(s);
    pl_cross(n, s, t);
    for (int i = 0; i < 5; i++) {
        float w = a0 + (float)i * 1.25664f, d[3], c[3];
        for (int k = 0; k < 3; k++) d[k] = (s[k] * cosf(w) + t[k] * sinf(w)) + n[k] * 0.30f;
        unit3(d);
        pl_mix(col, col, 0, pl_in(0.90f, 1.10f), c);
        PlLeaf l = { size * 0.56f, size * 0.47f, 0, 0.10f, 1.35f, sway, phase, 0.55f, 0.42f, size > 0.12f ? 5 : 3 };
        pl_leaf(p, d, n, c, &l);
    }
    static const float y[3] = { 0.98f, 0.80f, 0.22f };
    PlLeaf l = { size * 0.42f, size * 0.09f, 0, 0.5f, 1.4f, sway, phase, 0.2f, 0.9f, 2 };
    pl_leaf(p, n, s, y, &l);
}
static const float pl_red[3] = { 0.86f, 0.10f, 0.10f }, pl_yel[3] = { 0.98f, 0.74f, 0.12f }, pl_whi[3] = { 0.97f, 0.93f, 0.86f }, pl_pin[3] = { 0.94f, 0.32f, 0.52f };

// a leafy crown over c: half a ball with radius r and height h; its leaves look outwards
static void pl_bush(float x, float y, float z, float r, float h, int leaves, float size, int flowers, const float *fcol, int seg) {
    static const float a[3] = { 0.25f, 0.49f, 0.11f }, b[3] = { 0.58f, 0.79f, 0.21f };
    float ph = pl_in(0, 6.28f);
    for (int i = 0; i < leaves + flowers; i++) {
        int fl = i >= leaves;
        float v = fl ? pl_in(0.12f, 0.95f) : ((float)i + 0.5f) / (float)leaves, w = (float)i * 2.399963f + pl_in(-0.25f, 0.25f);
        float up = 1.f - 1.22f * v, ring = sqrtf(fmaxf(1.f - up * up, 0));  // a little below the middle too
        // several rounded heads instead of one ball
        float lump = 1.f + 0.13f * sinf(w * 3 + ph) * ring + 0.09f * sinf(w * 5 + up * 6 + ph * 2);
        float deep = fl ? 1.03f : i % 3 == 0 ? pl_in(0.62f, 0.80f) : pl_in(0.84f, 1.02f), R = lump * deep;
        float n[3] = { cosf(w) * ring, -up, sinf(w) * ring }, p[3] = { x + n[0] * r * R, y - up * h * R, z + n[2] * r * R }, col[3], d[3], phase = ph + w * 0.3f;
        if (fl) { pl_flower(p, n, (size > 0.15f && size < 0.2f ? 0.20f : size) * pl_in(0.8f, 1.05f), fcol, phase, 0.02f); continue; }
        float tw = pl_in(-0.8f, 0.8f), s[3] = { -sinf(w), 0, cosf(w) };
        for (int k = 0; k < 3; k++) d[k] = n[k] * 0.55f + s[k] * tw;
        d[1] -= pl_in(0.15f, 0.75f);
        unit3(d);
        for (int k = 0; k < 3; k++) p[k] -= d[k] * size * 0.45f;
        pl_mix(a, b, pl_rnd() * 0.65f + 0.35f * fmaxf(up, 0), (deep - 0.5f) * 1.9f * (0.72f + 0.28f * fmaxf(up, 0)), col);
        PlLeaf l = { size * pl_in(0.75f, 1.2f), size * pl_in(0.36f, 0.48f), pl_in(0.5f, 1.3f), 0.28f, 0.8f, 0.012f + 0.02f * fmaxf(up, 0), phase, 0.85f, 0.7f, seg };
        pl_leaf(p, d, n, col, &l);
    }
}
// a shoot that hangs over the rim of a pot
static void pl_trail(float x, float y, float z, float turn, float len, const float *fcol) {
    static const float a[3] = { 0.24f, 0.46f, 0.10f }, b[3] = { 0.42f, 0.62f, 0.18f };
    float p[3] = { x, y, z }, d[3], ph = pl_in(0, 6.28f), w = turn;
    int num = (int)(len / 0.065f);
    pl_dir(turn, 0.35f, d);
    for (int i = 0; i < num; i++) {
        float v = (float)i / (float)num, e[3], c[3], out[3] = { cosf(turn), -0.35f, sinf(turn) };
        unit3(out);
        float was[3] = { p[0], p[1], p[2] };
        for (int k = 0; k < 3; k++) p[k] += d[k] * 0.065f;
        for (int k = 0; k < 6; k++) {  // the stem
            int lo = k == 2 || k == 4 || k == 5, r = k == 1 || k == 3 || k == 4;
            const float *m = lo ? p : was;
            float q[3] = { m[0] - sinf(turn) * (r ? 0.006f : -0.006f), m[1], m[2] + cosf(turn) * (r ? 0.006f : -0.006f) };
            pl_put(q, out, a, 0.2f, 0, -1, 0.03f * (v + (lo ? 1.f / (float)num : 0)), ph);
        }
        w += pl_in(-0.25f, 0.25f);
        d[0] = d[0] * 0.80f + cosf(w) * 0.03f; d[2] = d[2] * 0.80f + sinf(w) * 0.03f; d[1] += 0.28f;
        unit3(d);
        float s = i & 1 ? 1.f : -1.f, sz = 0.13f * (1.1f - 0.55f * v);
        e[0] = -sinf(turn) * s * 0.8f + out[0] * 0.5f; e[1] = 0.25f; e[2] = cosf(turn) * s * 0.8f + out[2] * 0.5f;
        unit3(e);
        pl_mix(a, b, pl_rnd() * 0.5f + v * 0.5f, 1, c);
        PlLeaf l = { sz, sz * 0.62f, 0.5f, 0.2f, 0.7f, 0.03f * v, ph, 0.75f, 0.75f, 2 };
        pl_leaf(p, e, out, c, &l);
        if (fcol && i > 3 && i % 6 == 0) pl_flower(p, out, 0.10f, fcol, ph, 0.03f * v);
    }
}

// ---------------------------------------------------------------- small things

static void pl_star(float x, float z, float size, const float *col) {
    float y = -0.006f, t0 = pl_in(0, 6.28f), top[3] = { x, y - size * 0.20f, z };
    for (int i = 0; i < 5; i++) {
        float w = t0 + (float)i * 1.25664f, bend = pl_in(-0.12f, 0.12f);
        float tip[3] = { x + cosf(w + bend) * size, y - size * 0.03f, z + sinf(w + bend) * size }, mid[3] = { x + cosf(w) * size * 0.55f, y - size * 0.15f, z + sinf(w) * size * 0.55f };
        for (int s = -1; s <= 1; s += 2) {
            float a = w + (float)s * 0.6283f, in[3] = { x + cosf(a) * size * 0.36f, y, z + sinf(a) * size * 0.36f };
            float ou[3] = { mid[0] - sinf(w) * (float)s * size * 0.15f, y, mid[2] + cosf(w) * (float)s * size * 0.15f };
            float n[3] = { -sinf(w) * (float)s * 0.7f, -0.7f, cosf(w) * (float)s * 0.7f }, u[3] = { 0, -1, 0 }, dk[3], li[3];
            pl_mix(col, col, 0, 0.72f, dk); pl_mix(col, col, 0, 1.15f, li);
            const float *q[9] = { top, mid, in, mid, ou, in, mid, tip, ou };
            for (int k = 0; k < 9; k++) { int hi = q[k] == top || q[k] == mid; pl_put(q[k], hi ? u : n, hi ? li : dk, 0, 0, -3, 0, 0); }
        }
    }
}
static void pl_scallop(float x, float z, float size, const float *col) {
    float t0 = pl_in(0, 6.28f);
    enum { FAN = 18, RINGS = 4 };
    for (int j = 0; j < FAN; j++) for (int i = 0; i < RINGS; i++) {
        float p[4][3], n[4][3], c[4][3];
        for (int q = 0; q < 4; q++) {
            int a = i + (q >> 1), b = j + (q & 1);
            float v = (float)a / RINGS, w = ((float)b / FAN - 0.5f) * 2.5f, rib = b & 1 ? 1.f : 0.f, l = size * v * (1.f - 0.16f * w * w * 0.6f) * (1 + 0.035f * rib);
            float h = size * 0.30f * sinf(3.14159f * powf(v * 0.93f + 0.05f, 0.8f)) * (1 - 0.35f * fabsf(w) / 1.25f) + rib * size * 0.03f * v;
            p[q][0] = x + cosf(t0 + w) * l; p[q][1] = -0.004f - h; p[q][2] = z + sinf(t0 + w) * l;
            n[q][0] = cosf(t0 + w) * (v - 0.45f) - sinf(t0 + w) * w * 0.35f; n[q][1] = -0.75f; n[q][2] = sinf(t0 + w) * (v - 0.45f) + cosf(t0 + w) * w * 0.35f;
            unit3(n[q]);
            pl_mix(col, pl_whi, 0.5f + 0.5f * sinf(v * 15.f), rib > 0 ? 1.06f : 0.70f, c[q]);
        }
        static const int o[6] = { 0, 1, 2, 1, 3, 2 };
        for (int q = 0; q < 6; q++) pl_put(p[o[q]], n[o[q]], c[o[q]], 0, 0, -3, 0, 0);
    }
}
static void pl_stone(float x, float y, float z, float r, const float *col) {
    float h = r * pl_in(0.55f, 0.8f), p[6][2] = { { r * 0.75f, -0.1f * h }, { r, 0.35f * h }, { r * 0.93f, 0.7f * h }, { r * 0.66f, 1.0f * h }, { r * 0.30f, 1.16f * h }, { 0, 1.2f * h } }, c[3] = { x, y, z };
    pl_lathe(c, p, 6, 11, col, 0.16f, 0, -3);
}
static void pl_coconut(float x, float z, float r) {
    static const float col[3] = { 0.33f, 0.20f, 0.10f };
    float p[8][2], c[3] = { x, 0, z };
    for (int i = 0; i < 8; i++) { float a = (float)i / 7.f * 3.14159f; p[i][0] = sinf(a) * r; p[i][1] = r * 1.06f * (1 - cosf(a)); }
    pl_lathe(c, p, 8, 14, col, 0.035f, 0.05f, -4);
}
// blown sand: flat, thin at its edge
static void pl_sand(float x, float z, float rx, float rz) {
    static const float col[3] = { 0.80f, 0.69f, 0.51f };
    enum { SEG = 40, RINGS = 6 };
    float ph = pl_in(0, 6.28f);
    for (int i = 0; i < RINGS; i++) for (int j = 0; j < SEG; j++) {
        float p[4][3], n[4][3];
        for (int q = 0; q < 4; q++) {
            int a = i + (q >> 1), b = (j + (q & 1)) % SEG;
            float v = (float)a / RINGS, w = 6.2831853f * (float)b / SEG;
            float e = 1 + 0.20f * sinf(w * 2 + ph) + 0.12f * sinf(w * 5 + ph * 3) + 0.07f * sinf(w * 9 + ph * 5);
            p[q][0] = x + cosf(w) * rx * v * e; p[q][2] = z + sinf(w) * rz * v * e;
            p[q][1] = -0.040f * (1 - v * v) + 0.004f * v;
            n[q][0] = cosf(w) * v * 0.16f; n[q][1] = -1; n[q][2] = sinf(w) * v * 0.16f;
            unit3(n[q]);
        }
        static const int o[6] = { 0, 1, 2, 1, 3, 2 };
        for (int q = 0; q < 6; q++) pl_put(p[o[q]], n[o[q]], col, 0, (float)(i + (o[q] >> 1)) / RINGS, -2, 0, 0);
    }
}
static void pl_fallen(float x, float y, float z, float size, const float *col) {
    float w = pl_in(0, 6.28f), p[3] = { x, y, z }, d[3];
    pl_dir(w, 0.30f, d);
    PlLeaf l = { size, size * 0.42f, 0.55f, 0.25f, 0.8f, 0, 0, 0.35f, 0.85f, 4 };
    pl_leaf(p, d, pl_up, col, &l);
}
// ---------------------------------------------------------------- where everything stands

static void pl_litter(float x, float z) {  // leaves and petals around a pot, on the side away from the court
    static const float dry[3] = { 0.55f, 0.34f, 0.12f }, gold[3] = { 0.80f, 0.60f, 0.15f }, green[3] = { 0.36f, 0.50f, 0.14f };
    const float *c[4] = { dry, gold, green, dry };
    pl_begin(x, 0, z, 2.6f, 0);
    for (int i = 0; i < 16; i++) {
        float a = pl_in(0, 6.28f), r = pl_in(1.15f, 2.1f), px = x + cosf(a) * r, pz = z + sinf(a) * r;
        if (fabsf(px) < 7.0f || fabsf(px) > 9.05f || fabsf(pz) > 18.1f) continue;
        pl_fallen(px, -0.012f, pz, pl_in(0.10f, 0.19f), c[i & 3]);
    }
    pl_end();
}
// the four walkways end at the deck here; nothing may stand in their way (x0, x1, z0, z1, with room to walk on)
static int pl_way(float x, float z, float rx, float rz) {
    static const float way[4][4] = { { -9.5f, -6.0f, 7.0f, 10.5f }, { 6.0f, 9.5f, 8.2f, 11.7f }, { 4.4f, 9.5f, -18.5f, -15.0f }, { -5.0f, 0.6f, 15.0f, 18.5f } };
    for (int i = 0; i < 4; i++) if (x + rx > way[i][0] && x - rx < way[i][1] && z + rz > way[i][2] && z - rz < way[i][3]) return 1;
    return 0;
}
static void pl_grow(void) {
    static const float gr0[3] = { 0.24f, 0.42f, 0.10f }, gr1[3] = { 0.52f, 0.62f, 0.20f }, be0[3] = { 0.45f, 0.50f, 0.20f }, be1[3] = { 0.76f, 0.68f, 0.34f };
    static const float stone[3] = { 0.52f, 0.50f, 0.46f }, orange[3] = { 0.93f, 0.42f, 0.12f }, rose[3] = { 0.90f, 0.55f, 0.48f };
    pl_seed = 4711;
    // the four pots with bushes: a crown of real leaves, blossoms, shoots over the rim
    static const float pots[4][2] = { { -8.05f, -17.24f }, { -7.80f, -5.05f }, { -7.70f, 4.88f }, { 8.07f, 17.27f } };
    const float *fc[4] = { pl_red, pl_red, pl_pin, pl_yel };
    for (int i = 0; i < 4; i++) {
        float x = pots[i][0], z = pots[i][1];
        pl_begin(x, -1.6f, z, 2.1f, 0);
        pl_bush(x, -1.45f, z, 1.26f, 1.20f, 1250, 0.195f, 38, fc[i], 4);
        for (int k = 0; k < 9; k++) {
            float a = (float)k * 0.698f + pl_in(-0.25f, 0.25f);
            pl_trail(x + cosf(a) * 0.86f, -1.36f, z + sinf(a) * 0.86f, a, pl_in(0.55f, 1.15f), k % 3 ? NULL : pl_whi);
        }
        pl_end();
        pl_litter(x, z);
    }
    // the palm's pot: bare earth as under a real palm, only a few stones and dry bits of its leaves
    static const float dry[3] = { 0.52f, 0.38f, 0.18f };
    pl_begin(7.85f, -1.3f, -1.0f, 1.0f, 0);
    for (int k = 0; k < 11; k++) {
        float a = (float)k * 2.39996f, r = pl_in(0.28f, 0.50f), g = pl_in(0.7f, 1.1f), c[3] = { stone[0] * g, stone[1] * g, stone[2] * g };
        if (k % 3) pl_stone(7.85f + cosf(a) * r, -1.225f, -1.0f + sinf(a) * r, pl_in(0.025f, 0.055f), c);
        else pl_fallen(7.85f + cosf(a) * r, -1.235f, -1.0f + sinf(a) * r, pl_in(0.13f, 0.20f), dry);
    }
    pl_end();
    pl_litter(7.85f, -1.0f);
    // blown sand with shells, starfish and stones, only at the rim
    static const float sd[][4] = { { 8.85f, -3.1f, 0.36f, 1.3f }, { -8.8f, 12.3f, 0.34f, 0.9f }, { -8.85f, -13.0f, 0.34f, 1.4f }, { 0.8f, -17.95f, 1.6f, 0.34f }, { 8.75f, 2.6f, 0.36f, 1.0f } };
    for (int i = 0; i < 5; i++) {
        float x = sd[i][0], z = sd[i][1], rx = sd[i][2], rz = sd[i][3];
        if (pl_way(x, z, rx * 1.2f, rz * 1.2f)) { log_msg("remaster: sand %d is in the way", i); continue; }
        pl_begin(x, 0, z, (rx > rz ? rx : rz) * 1.5f + 0.2f, 0);
        pl_sand(x, z, rx, rz);
        for (int k = 0; k < 7; k++) {
            float px = x + pl_in(-0.8f, 0.8f) * rx, pz = z + ((float)k / 6.f - 0.5f) * 1.7f * rz;
            if (rx > rz) { px = x + ((float)k / 6.f - 0.5f) * 1.7f * rx; pz = z + pl_in(-0.8f, 0.8f) * rz; }
            float gray = pl_in(0.75f, 1.2f), c[3] = { stone[0] * gray, stone[1] * gray, stone[2] * gray };
            switch ((k + i) % 5) {
            case 0: pl_star(px, pz, pl_in(0.13f, 0.18f), k & 1 ? orange : pl_red); break;
            case 1: case 3: pl_scallop(px, pz, pl_in(0.11f, 0.16f), k & 1 ? rose : orange); break;
            default: pl_stone(px, 0, pz, pl_in(0.04f, 0.09f), c); break;
            }
        }
        pl_end();
    }
    pl_begin(8.7f, 0, 0.9f, 1.0f, 0);
    pl_coconut(8.80f, 0.75f, 0.13f); pl_coconut(8.62f, 1.05f, 0.12f); pl_coconut(8.86f, 1.10f, 0.125f);
    pl_end();
    // the shore: x, z, y and what is there (0 sand, 1 grass, 2 rock); the way up to the temple stays free
    static const struct { float x, z, y; int on; } shore[] = {
        { -67.2f, 27.3f, -4.53f, 2 }, { -61.6f, -19.3f, 0.41f, 2 }, { -47.9f, -11.3f, 1.29f, 0 }, { -62.9f, -68.6f,
        0.78f, 1 }, { -65.3f, 12.7f, -1.19f, 2 }, { -66.2f, 16.1f, -1.81f, 2 }, { -62.9f, -47.4f, 0.73f, 1 }, {
        -32.5f, -47.9f, 1.13f, 1 }, { -59.5f, 26.5f, -0.04f, 2 }, { -65.0f, -31.0f, -0.04f, 2 }, { -69.3f, -54.3f,
        -0.31f, 1 }, { -59.0f, -33.5f, 0.93f, 1 }, { -51.8f, 18.4f, 1.23f, 1 }, { -51.8f, -35.9f, 1.27f, 0 }, {
        -69.6f, 6.1f, -3.43f, 2 }, { -71.0f, 35.3f, -8.64f, 2 }, { -47.7f, -30.5f, 1.28f, 0 }, { -70.0f, -69.0f,
        -0.31f, 1 }, { -31.9f, -50.5f, 1.13f, 1 }, { -40.3f, -48.8f, 0.80f, 1 }, { -57.7f, -60.2f, 1.26f, 0 }, {
        -58.9f, -11.1f, 1.24f, 1 }, { -64.5f, -35.8f, 0.54f, 1 }, { -65.7f, -61.6f, 0.25f, 1 }, { -49.6f, 36.6f,
        -4.58f, 2 }, { -62.0f, -26.2f, 1.01f, 1 }, { -54.3f, -20.8f, 1.22f, 1 }, { -66.5f, 20.6f, -2.50f, 2 }, {
        -36.5f, -53.9f, -1.09f, 2 }, { -53.0f, 35.4f, -4.31f, 2 }, { -65.8f, -26.4f, -2.55f, 2 }, { -57.8f, -16.1f,
        1.23f, 1 }, { -60.6f, -60.4f, 1.02f, 1 }, { -51.6f, -39.7f, 1.27f, 0 }, { -43.8f, -42.9f, 1.30f, 0 }, {
        -43.1f, 24.0f, 1.29f, 0 }, { -49.8f, -14.0f, 1.27f, 1 }, { -64.8f, 8.9f, -0.94f, 2 }, { -47.6f, 14.3f, 1.28f,
        0 }, { -65.3f, -67.0f, 0.39f, 1 }, { -44.7f, -22.4f, 1.29f, 0 }, { -43.2f, -46.3f, 0.98f, 1 }, { -66.4f,
        -64.2f, 0.18f, 1 }, { -70.5f, -49.1f, -1.48f, 2 }, { -54.8f, -39.9f, 1.24f, 1 }, { -37.1f, -57.6f, 0.50f, 1 },
        { -70.5f, -29.6f, -5.96f, 2 }, { -45.0f, 17.8f, 1.29f, 0 }, { -48.3f, -5.6f, 1.29f, 0 }, { -72.0f, 26.5f,
        -6.67f, 2 }, { -53.9f, -29.4f, 1.24f, 1 }, { -59.8f, -45.6f, 0.99f, 1 }, { -61.1f, -5.7f, 0.96f, 2 }, {
        -58.6f, -25.1f, 1.23f, 1 }, { -45.9f, -56.8f, 1.13f, 1 }, { -59.7f, -22.1f, 1.26f, 1 }, { -61.7f, 14.4f,
        0.47f, 2 }, { -65.5f, -41.1f, 0.47f, 1 }, { -59.7f, 36.8f, -4.61f, 2 }, { -67.0f, 10.3f, -2.09f, 2 }, {
        -59.4f, 12.1f, 1.17f, 1 }, { -56.8f, -19.9f, 1.23f, 1 }, { -47.2f, 10.5f, 1.29f, 0 }, { -61.4f, -66.1f, 0.98f,
        1 }, { -49.1f, 25.9f, 1.24f, 1 }, { -47.8f, -23.8f, 1.27f, 1 }, { -63.7f, 22.0f, -1.48f, 2 }, { -36.9f,
        -62.9f, 1.02f, 1 }, { -53.8f, 5.0f, 1.24f, 1 }, { -48.9f, -18.3f, 1.26f, 1 }, { -80.5f, -230.5f, -12.71f, 1 },
        { -104.0f, -154.7f, -9.80f, 2 }, { -121.7f, -183.3f, -11.65f, 1 }, { -83.9f, -245.0f, -13.02f, 1 }, { -47.2f,
        -208.0f, -0.48f, 1 }, { -71.4f, -133.5f, 0.22f, 1 }, { -34.1f, -282.1f, -7.89f, 1 }, { 7.6f, -284.1f, 0.15f, 2
        }, { -72.0f, -288.4f, -13.18f, 1 }, { -112.3f, -177.9f, -11.30f, 1 }, { -99.9f, -209.3f, -13.02f, 1 }, {
        -75.6f, -202.5f, -11.40f, 2 }, { -59.0f, -163.0f, 0.70f, 1 }, { -66.9f, -177.2f, -1.84f, 2 }, { -60.0f,
        -203.7f, -4.87f, 2 }, { -69.0f, -257.6f, -13.11f, 1 }, { -48.8f, -288.3f, -9.86f, 1 }, { -8.4f, -276.0f,
        -3.95f, 1 }, { -84.5f, -259.9f, -13.30f, 1 }, { -90.5f, -237.0f, -12.93f, 1 }, { -59.6f, -197.9f, -1.44f, 2 },
        { -76.5f, -225.8f, -12.59f, 1 }, { -64.4f, -283.8f, -12.18f, 1 }, { -38.4f, -251.5f, -7.78f, 1 }, { -30.0f,
        -233.0f, 0.40f, 1 }, { -18.7f, -257.1f, -3.37f, 2 }, { -55.7f, -272.3f, -10.78f, 1 }, { -84.3f, -159.7f,
        -7.84f, 2 }, { -28.8f, -245.7f, -4.03f, 2 }, { -8.1f, -282.2f, -4.14f, 1 }, { -73.9f, -245.6f, -12.93f, 1 }, {
        -114.0f, -223.3f, -13.48f, 1 }, { -56.3f, -183.9f, -0.27f, 1 }, { -57.3f, -244.5f, -11.64f, 1 }, { -128.3f,
        -208.9f, -13.59f, 1 }, { -75.0f, -216.3f, -10.89f, 1 }, { -99.3f, -174.8f, -10.73f, 1 }, { -81.9f, -164.7f,
        -7.73f, 2 }, { -26.8f, -227.4f, 1.26f, 0 }, { -69.6f, -271.3f, -13.13f, 1 }, { -25.4f, -260.2f, -6.74f, 1 }, {
        -85.6f, -182.8f, -11.49f, 2 }, { -92.3f, -135.6f, -8.61f, 2 }, { -41.5f, -294.1f, -8.70f, 1 }, { -99.8f,
        -142.9f, -10.04f, 2 }, { -71.5f, -182.6f, -8.43f, 2 }, { -62.5f, -179.8f, -1.40f, 1 }, { -39.0f, -246.4f,
        -7.33f, 1 }, { -86.5f, -141.0f, -5.57f, 2 }, { -22.9f, -278.2f, -6.29f, 1 }, { -3.7f, -289.6f, -3.54f, 2 }, {
        -53.7f, -257.6f, -10.15f, 1 }, { -71.2f, -220.4f, -12.06f, 1 }, { -6.4f, -257.6f, -0.54f, 2 }, { -75.6f,
        -234.6f, -12.74f, 1 }, { -89.0f, -255.9f, -13.27f, 1 }, { -79.2f, -274.9f, -13.53f, 1 }, { -74.2f, -171.5f,
        -5.88f, 2 }, { -69.6f, -239.2f, -12.77f, 1 }, { -50.9f, -242.6f, -10.26f, 1 }, { -93.1f, -247.3f, -13.15f, 1
        }, { -124.1f, -193.4f, -12.36f, 1 }, { -121.4f, -208.2f, -13.09f, 1 }, { -71.3f, -198.4f, -9.26f, 2 }, {
        -30.6f, -287.0f, -7.29f, 1 }, { -38.7f, -258.5f, -8.55f, 1 }, { -57.9f, -147.2f, 1.26f, 0 }, { -103.5f,
        -205.3f, -12.21f, 1 }, { -19.5f, -246.5f, -1.22f, 2 }, { -113.3f, -196.9f, -12.04f, 1 }, { -37.4f, -231.4f,
        -3.52f, 2 }, { -74.9f, -283.0f, -13.64f, 1 }, { -94.4f, -144.3f, -9.36f, 2 }, { -79.4f, -170.6f, -6.91f, 2 },
        { -95.3f, -180.7f, -11.05f, 1 } };
    for (size_t i = 0; i < sizeof(shore) / sizeof(shore[0]); i++) {
        float x = shore[i].x, z = shore[i].z, y = shore[i].y + 0.05f, s = sqrtf(x * x + z * z) / 75.f;  // far ones are bushes and small trees
        s = s < 1 ? 1 : s > 2.6f ? 2.6f : s;
        pl_begin(x, y - 0.8f * s, z, 3.2f * s, 1);
        if (!shore[i].on) pl_grass(x, y, z, 50, pl_in(0.9f, 1.4f) * s, 0.6f * s, be0, be1);
        else if (i % 3 == 0 || s > 1.6f) pl_bush(x, y - 0.5f * s, z, pl_in(1.3f, 2.3f) * s, pl_in(1.1f, 1.8f) * s, s > 1.6f ? 330 : 240, (s > 1.6f ? 0.44f : 0.55f) * s, s > 1.6f ? 0 : 14, i & 1 ? pl_red : i & 2 ? pl_yel : pl_pin, 2);
        else if (i % 3 == 1) pl_fern(x, y, z, pl_in(1.8f, 2.8f), 11, 8);
        else pl_grass(x, y, z, 70, pl_in(1.1f, 1.8f), 0.8f, gr0, gr1);
        pl_end();
    }
}

// ---------------------------------------------------------------- drawing

// Shapes that never change. Corners that are the same are kept once, and the triangles are looked at in small groups
// that lie together, so that only what a picture can show is drawn. The numbers of the corners stay as they were built.
typedef struct { float at[3], r; } PlC;
#define PL_CHUNK 384    // corners in a group
#define PL_MESHES 16
static struct { VkBuffer vb, ib; PlC *c; int n, nc; uint32_t *lod; } pl_mesh[PL_MESHES];  // lod: where the coarser lists begin (remaster_lod.inc)
static int pl_nmesh;
enum { PLW_EYE, PLW_SUN, PLW_MIRROR, PLW_SMALL };  // PLW_SMALL: the eye, a small picture
static int pl_view;     // who looks

#include "remaster_lod.inc"

static VkBuffer pl_vkbuf(const void *v, size_t size, VkBufferUsageFlags use) {
    VkBuffer b;
    VkBufferCreateInfo bi = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    bi.size = size; bi.usage = use;
    vk_check(p_vkCreateBuffer(vkd, &bi, NULL, &b), "create buffer");
    VkMemoryRequirements mr;
    p_vkGetBufferMemoryRequirements(vkd, b, &mr);
    VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = vk_memtype(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory mem;
    void *map;
    vk_check(p_vkAllocateMemory(vkd, &ai, NULL, &mem), "allocate memory");
    p_vkBindBufferMemory(vkd, b, mem, 0);
    vk_check(p_vkMapMemory(vkd, mem, 0, VK_WHOLE_SIZE, 0, &map), "map memory");
    memcpy(map, v, size);
    return b;
}
static VkBuffer pl_buffer(const PlV *v, int n) {
    if (pl_nmesh == PL_MESHES) fatal("remaster: too many shapes");
    int m = pl_nmesh++, nu = 0, nc = (n + PL_CHUNK - 1) / PL_CHUNK;
    uint32_t size = 1024;
    while (size < (uint32_t)n * 2) size *= 2;
    uint32_t *ix = malloc(sizeof(*ix) * (size_t)(n + 1)), *tab = calloc(size, sizeof(*tab));
    PlV *u = malloc(sizeof(PlV) * (size_t)(n + 1));
    PlC *c = malloc(sizeof(PlC) * (size_t)(nc + 1));
    if (!ix || !tab || !u || !c) fatal("remaster: no memory for the shapes");
    for (int i = 0; i < n; i++) {
        uint32_t w[sizeof(PlV) / 4], h = 2166136261u;
        memcpy(w, &v[i], sizeof(w));
        for (int k = 0; k < (int)(sizeof(w) / 4); k++) { h = (h ^ w[k]) * 16777619u; h ^= h >> 15; }
        for (h &= size - 1; tab[h] && memcmp(&u[tab[h] - 1], &v[i], sizeof(PlV)); h = (h + 1) & (size - 1)) {}
        if (!tab[h]) { u[nu++] = v[i]; tab[h] = (uint32_t)nu; }
        ix[i] = tab[h] - 1;
    }
    for (int i = 0; i < nc; i++) {
        int e = (i + 1) * PL_CHUNK < n ? (i + 1) * PL_CHUNK : n;
        float lo[3] = { 1e9f, 1e9f, 1e9f }, hi[3] = { -1e9f, -1e9f, -1e9f }, sway = 0, r = 0;
        for (int j = i * PL_CHUNK; j < e; j++) {
            for (int k = 0; k < 3; k++) { if (v[j].p[k] < lo[k]) lo[k] = v[j].p[k]; if (v[j].p[k] > hi[k]) hi[k] = v[j].p[k]; }
            if (fabsf(v[j].sway[0]) > sway) sway = fabsf(v[j].sway[0]);
        }
        for (int k = 0; k < 3; k++) { c[i].at[k] = (lo[k] + hi[k]) * 0.5f; r += (hi[k] - lo[k]) * (hi[k] - lo[k]) * 0.25f; }
        c[i].r = sqrtf(r) + 1.7f * sway + 0.01f;  // rm_plant.vert moves a corner by up to 1.1, 0.18 and 0.5 times its sway
    }
    pl_mesh[m].vb = pl_vkbuf(u, sizeof(PlV) * (size_t)(nu ? nu : 1), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT);
    uint32_t *lod = LO_ON ? malloc(sizeof(*lod) * (size_t)((nc + 1) * LO_LEVELS)) : NULL, *all = NULL;
    int na = n;
    double t0 = vk_ms_now();
    if (lod) all = lo_make(u, nu, ix, n, nc, lod, &na);
    pl_mesh[m].ib = pl_vkbuf(all ? all : ix, sizeof(*ix) * (size_t)(na ? na : 1), VK_BUFFER_USAGE_INDEX_BUFFER_BIT);
    pl_mesh[m].c = c; pl_mesh[m].n = n; pl_mesh[m].nc = nc;
    if (all) {
        pl_mesh[m].lod = lod;
        log_msg("remaster: coarser with %u, %u and %u corners, %.0f ms", lod[nc] - (uint32_t)n, lod[2 * nc + 1] - lod[nc + 1], lod[3 * nc + 2] - lod[2 * nc + 2], vk_ms_now() - t0);
    }
    free(all);
    log_msg("remaster: %d corners, %d of them different, %d groups", n, nu, nc);
    free(ix); free(tab); free(u);
    return pl_mesh[m].vb;
}
// five sides of what is looked at: a * x + b * y + c * z + d >= -r inside
static float pl_side[5][4], pl_eye[2][5][4];  // pl_eye: the picture, and what the water in it can show
static int pl_neye;
static float pl_fine_len, pl_fine[4];  // a step of a pixel in metres: times the distance from the eye; [3]: the same everywhere
static float rm_wat[4];  // where water is in the picture, in PSP pixels (rm_water); empty: x1 < x0
static void pl_look(int view) {
    pl_view = view;
    const float *X = rm_c.px0, *Y = rm_c.px1, *W = rm_c.px2;
    float x0 = -4, x1 = 484, y0 = -4, y1 = 276;
    if (view == PLW_MIRROR) { x0 = rm_wat[0]; y0 = rm_wat[1]; x1 = rm_wat[2]; y1 = rm_wat[3]; }
    for (int k = 0; k < 4; k++) {
        pl_side[0][k] = X[k] - x0 * W[k]; pl_side[1][k] = x1 * W[k] - X[k];
        pl_side[2][k] = Y[k] - y0 * W[k]; pl_side[3][k] = y1 * W[k] - Y[k];
        pl_side[4][k] = W[k];
    }
    if (view == PLW_SUN) for (int k = 0; k < 4; k++) {
        float o = k == 3;
        pl_side[0][k] = rm_c.sx[k]; pl_side[1][k] = o - rm_c.sx[k]; pl_side[2][k] = rm_c.sy[k]; pl_side[3][k] = o - rm_c.sy[k];
        pl_side[4][k] = o;
    }
    for (int i = 0; i < 5; i++) {
        float *s = pl_side[i], l = sqrtf(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]);
        if (l > 1e-9f) for (int k = 0; k < 4; k++) s[k] /= l;
    }
    float px = rm_vp_m[0] * rm_proj_m[0] / 512.f * (view == PLW_MIRROR ? (float)rm_mir.w * 0.92f : view == PLW_SMALL ? (float)rm_pre.w : 512.f * g_gpu_res);
    for (int k = 0; k < 4; k++) pl_fine[k] = view == PLW_SUN ? 0 : rm_c.px2[k] * 0.45f / fabsf(px);
    pl_fine_len = 0.45f / fabsf(px);
    if (view == PLW_SUN) pl_fine[3] = 0.9f * rm_c.res[2];
    if (view == PLW_SUN || view == PLW_SMALL) return;
    memcpy(pl_eye[view == PLW_MIRROR], pl_side, sizeof(pl_side));
    pl_neye = 1 + (view == PLW_MIRROR);
}
// Can the shadow of a ball fall on something that is seen? It reaches from the ball along the light to the ground under water.
static int pl_shades(const float *at, float r) {
    if (!pl_neye) return 1;
    float t = (rm_c.sky[3] + 2.5f - at[1]) / -rm_c.sun[1], end[3];
    if (t < 0) t = 0;
    for (int k = 0; k < 3; k++) end[k] = at[k] - rm_c.sun[k] * t;
    r += 0.6f;  // soft edges
    for (int e = 0; e < pl_neye; e++) {
        int out = 0;
        for (int i = 0; i < 5 && !out; i++) {
            const float *s = pl_eye[e][i];
            float a = s[0] * at[0] + s[2] * at[2] + s[3], b = s[0] * end[0] + s[2] * end[2] + s[3], ya = at[1], yb = end[1];
            if (e) { ya = 2 * rm_c.sky[3] - ya; yb = 2 * rm_c.sky[3] - yb; }
            out = a + s[1] * ya < -r && b + s[1] * yb < -r;
        }
        if (!out) return 1;
    }
    return 0;
}
static int pl_visible(const PlC *c) {
    float y = pl_view == PLW_MIRROR ? 2 * rm_c.sky[3] - c->at[1] : c->at[1];
    for (int i = 0; i < 5; i++) if (pl_side[i][0] * c->at[0] + pl_side[i][1] * y + pl_side[i][2] * c->at[2] + pl_side[i][3] < -c->r) return 0;
    return pl_view != PLW_SUN || pl_shades(c->at, c->r);
}
static int pl_level(const PlC *c) {  // how coarse may it be?
    float y = pl_view == PLW_MIRROR ? 2 * rm_c.sky[3] - c->at[1] : c->at[1];
    float e = pl_fine[0] * c->at[0] + pl_fine[1] * y + pl_fine[2] * c->at[2] + pl_fine[3] - c->r * (pl_view == PLW_SUN ? 0 : pl_fine_len);
    return e >= lo_step[3] ? 3 : e >= lo_step[2] ? 2 : e >= lo_step[1];
}
// draws the corners first .. first + count - 1 of a shape, without what cannot be seen
static void pl_range(VkBuffer vb, int first, int count) {
    static VkBuffer last;
    static uint64_t serial;
    VkCommandBuffer cmd = vk_f()->cmd;
    VkDeviceSize zero = 0;
    int m = 0, end = first + count;
    while (m < pl_nmesh - 1 && pl_mesh[m].vb != vb) m++;
    p_vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &zero);
    vk_vb_bound = 0;
    if (last != vb || serial != vk_f()->serial) { p_vkCmdBindIndexBuffer(cmd, pl_mesh[m].ib, 0, VK_INDEX_TYPE_UINT32); last = vb; serial = vk_f()->serial; }
    const uint32_t *lod = pl_mesh[m].lod;
    int nc = pl_mesh[m].nc;
    if (lod && !strchr(rm_opt(), 'l')) {
        for (int i = first; i < end;) {
            int c = i / PL_CHUNK, a = i, whole = i % PL_CHUNK == 0 && i + PL_CHUNK <= end, to = (c + 1) * PL_CHUNK < end ? (c + 1) * PL_CHUNK : end;
            i = to;
            if (!pl_visible(&pl_mesh[m].c[c])) continue;
            int l = whole ? pl_level(&pl_mesh[m].c[c]) : 0, b = c + 1;
            // the next ones too, as long as they may be as coarse; a little finer than needed is cheaper than another call
            for (int q, saved = 0; i + PL_CHUNK <= end && pl_visible(&pl_mesh[m].c[b]) && (q = pl_level(&pl_mesh[m].c[b])) >= l; b++, i += PL_CHUNK) {
                saved = q > l ? saved + 1 : 0;
                if (saved > 3) { b -= 3; i -= 3 * PL_CHUNK; break; }
            }
            uint32_t p = l ? lod[(l - 1) * (nc + 1) + c] : (uint32_t)a, q = l ? lod[(l - 1) * (nc + 1) + b] : (uint32_t)i;
            if (q > p) { p_vkCmdDrawIndexed(cmd, q - p, 1, p, 0, 0); vk_st.draws++; }
        }
        return;
    }
    for (int i = first; i < end;) {
        int c = i / PL_CHUNK, a = i;
        while (i < end && pl_visible(&pl_mesh[m].c[c])) i = ++c * PL_CHUNK;
        if (i > end) i = end;
        if (i > a) { p_vkCmdDrawIndexed(cmd, (uint32_t)(i - a), 1, (uint32_t)a, 0, 0); vk_st.draws++; }
        else i = (c + 1) * PL_CHUNK;
    }
}
static int pl_ready(void) {
    static int state;  // 0 not tried, 1 ready, -1 not possible
    if (state) return state > 0;
    state = -1;
    double t0 = vk_ms_now();
    pl_v = malloc(sizeof(PlV) * PL_MAX);
    if (!pl_v) return 0;
    pl_grow();
    pl_vb = pl_buffer(pl_v, pl_n);
    free(pl_v);
    pl_v = NULL;
    log_msg("remaster: %d plant triangles in %d groups, %.0f ms%s", pl_n / 3, pl_ng, vk_ms_now() - t0, pl_n >= PL_MAX ? ", FULL" : "");
    state = 1;
    return 1;
}
static int pl_seen(const PlG *g, int shadow) {
    if (shadow == 1) return !g->far_;
    if (shadow) return 1;  // upside down in the water
    const float *a = g->at;
    float x = rm_c.px0[3], y = rm_c.px1[3], w = rm_c.px2[3];
    for (int k = 0; k < 3; k++) { x += rm_c.px0[k] * a[k]; y += rm_c.px1[k] * a[k]; w += rm_c.px2[k] * a[k]; }
    if (w < -g->r) return 0;
    if (w < g->r) return 1;
    float r = g->r * fabsf(rm_vp_m[0] * rm_proj_m[0]) * 1.3f / (w - g->r * 0.5f);
    x /= w; y /= w;
    return x > -r && x < 480 + r && y > -r && y < 272 + r;
}
// draws what can be seen; pipeline, sets and view are bound already
static void pl_draw(int shadow) {
    for (int i = 0; i < pl_ng; i++) {
        if (!pl_seen(&pl_g[i], shadow)) continue;
        int j = i, n = 0;
        while (j < pl_ng && pl_seen(&pl_g[j], shadow)) n += pl_g[j++].count;
        pl_range(pl_vb, pl_g[i].first, n);
        i = j;
    }
}
