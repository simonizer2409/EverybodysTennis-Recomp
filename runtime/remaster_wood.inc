// The remastered look, huts, posts and ropes around Laguna Beach (included by remaster.inc).
//
// Four huts of the same kind stand on platforms in the water: boards with joints, walls of lapped boards, windows with
// frames and dark panes, a door, round posts and rails, a roof of layered straw. Around the court stand round posts with
// ropes between them on round beams. Wood and straw keep the textures of the game or of the texture pack; what the
// game paints on flat faces gets a shape at the same place. Metres, y points DOWN.

#define WD_MAX 900000
static VkBuffer wd_vb;
static int wd_range[6];  // first corners of: wood of the huts, straw, posts, beams, ropes, end
static float wd_c = 1, wd_s, wd_x, wd_z;  // where the thing being built stands and how it is turned

static void wd_quad(const PlV *a, const PlV *b, const PlV *c, const PlV *d) {
    if (pl_n + 6 > WD_MAX) return;
    PlV *o = pl_v + pl_n;
    o[0] = *a; o[1] = *b; o[2] = *c; o[3] = *c; o[4] = *b; o[5] = *d;
    pl_n += 6;
}
static PlV wd_v(const float *p, const float *n, float tint, float gloss, float u, float v) {
    float q[3] = { wd_x + p[0] * wd_c - p[2] * wd_s, p[1], wd_z + p[0] * wd_s + p[2] * wd_c };
    float m[3] = { n[0] * wd_c - n[2] * wd_s, n[1], n[0] * wd_s + n[2] * wd_c }, c[3] = { tint, tint * 0.985f, tint * 0.965f };
    return cl_v(q, m, c, gloss, u, v, 0, 0);
}

// a face to put boards on: origin, along, across, outwards
typedef struct { float o[3], a[3], b[3], n[3]; } WdF;
typedef struct { float u0, u1, v0, v1; int turn; } WdUv;  // turn: the grain (v) runs along the board
static void wd_board(const WdF *f, float s0, float s1, float t0, float t1, float h, float h2, float thick, float tint, float dark, WdUv uv) {  // h, h2: height of its two long edges
    const float bev = 0.013f, len = s1 - s0, wid = t1 - t0;
    if (len < 0.03f || wid < 0.02f) return;
    float gloss = dark > 0 ? 1.f : 0.42f + 0.08f * pl_rnd();
    const float in[6] = { 0, 0, bev, -bev, 0, 0 }, dr[6] = { thick, 0.8f * bev, 0, 0, 0.8f * bev, thick };
    PlV g[6][6];
    for (int i = 0; i < 6; i++) for (int j = 0; j < 6; j++) {
        float s = (i < 3 ? s0 : s1) + in[i], t = (j < 3 ? t0 : t1) + in[j], k = (t - t0) / wid, d = dr[i] > dr[j] ? dr[i] : dr[j];
        float up = d == 0 ? 1.f : d < thick * 0.9f ? 0.5f : 0.05f, e = (i < 2 ? -1.f : i > 3 ? 1.f : 0) * (dr[i] >= dr[j] ? 1.f : 0), w = (j < 2 ? -1.f : j > 3 ? 1.f : 0) * (dr[j] >= dr[i] ? 1.f : 0);
        float z = h + (h2 - h) * k - d, p[3], n[3];
        w += (d == 0 ? (k - 0.5f) * 0.24f : 0);  // worn boards are a little round
        for (int q = 0; q < 3; q++) { p[q] = f->o[q] + f->a[q] * s + f->b[q] * t + f->n[q] * z; n[q] = f->n[q] * up + f->a[q] * e + f->b[q] * (w - (h2 - h) / wid); }
        unit3(n);
        float a = (s - s0) / len, c = tint * (d == 0 ? 1.f : d < thick * 0.9f ? 0.72f : 0.34f);
        g[i][j] = wd_v(p, n, c, d == 0 ? gloss : 1.f, uv.turn ? uv.u0 + (uv.u1 - uv.u0) * k : uv.u0 + (uv.u1 - uv.u0) * a, uv.turn ? uv.v0 + (uv.v1 - uv.v0) * a : uv.v0 + (uv.v1 - uv.v0) * k);
    }
    for (int i = 0; i < 5; i++) for (int j = 0; j < 5; j++) wd_quad(&g[i][j], &g[i][j + 1], &g[i + 1][j], &g[i + 1][j + 1]);
}
// the boards of the texture: eight, one below the other, right of an upright one
static WdUv wd_plank_uv(int row, float len, float part0, float part1) {
    float w = len / 3.5f;
    if (w > 0.84f) w = 0.84f;
    float u = 0.145f + (0.84f - w) * pl_rnd(), v = (float)(row & 7) / 8.f;
    WdUv r = { u, u + w, v + 0.0135f + 0.098f * part0, v + 0.0135f + 0.098f * part1, 0 };
    if (pl_rnd() < 0.5f) { r.u0 = u + w; r.u1 = u; }
    return r;
}
static WdUv wd_post_uv(float len) { float w = len / 4.5f; if (w > 0.95f) w = 0.95f; float v = 0.02f + (0.96f - w) * pl_rnd(); WdUv r = { 0.008f, 0.108f, v, v + w, 1 }; return r; }

// a round log from p to q; bend: how crooked; bands of the texture: u0..u1 there and back around it, v0..v1 along
static void wd_log(const float *p, const float *q, float r0, float r1, int sides, int steps, float bend, float tint, float u0, float u1, float v0, float v1) {
    float d[3], x[3], y[3], ph = pl_in(0, 6.28f);
    for (int k = 0; k < 3; k++) d[k] = q[k] - p[k];
    float len = unit3(d), side[3] = { fabsf(d[1]) > 0.7f, fabsf(d[1]) <= 0.7f, 0 };
    pl_cross(d, side, x); unit3(x);
    pl_cross(d, x, y);
    PlV a[25], b[25];
    if (sides > 24) sides = 24;
    for (int i = -2; i <= steps + 2; i++) {  // -2, steps + 2: the middles of the ends; -1, steps + 1: their rims
        int e = i < 0 ? 0 : i > steps ? steps : i, cap = i < 0 ? -1 : i > steps ? 1 : 0, mid = i == -2 || i == steps + 2;
        float s = (float)e / steps, off = bend * sinf(3.1416f * s) * sinf(s * 4.f + ph), r = r0 + (r1 - r0) * s;
        float inset = !cap && (e == 0 || e == steps) ? 0.018f : 0;
        for (int j = 0; j <= sides; j++) {
            float g = 6.28318f * j / sides, rr = mid ? 0 : cap ? r - 0.018f : r * (1 + 0.035f * sinf(g * 2 + ph) + 0.022f * sinf(g * 3 + ph + s * 3.f) + 0.016f * sinf(s * len * 3.f + ph + g)), P[3], N[3];
            float w = (float)j / sides * 2; if (w > 1) w = 2 - w;
            for (int k = 0; k < 3; k++) {
                float c = x[k] * cosf(g) + y[k] * sinf(g);
                N[k] = cap ? d[k] * cap : c;
                P[k] = p[k] + d[k] * (len * s + (e == 0 ? inset : -inset)) + x[k] * off + c * rr;
            }
            b[j] = wd_v(P, N, tint * (cap ? 0.92f : 1.f), cap ? 1.f : 0.45f, cap ? u0 + (u1 - u0) * (0.5f + 0.5f * cosf(g) * (mid ? 0 : 1)) : u0 + (u1 - u0) * w, cap ? v0 + (v1 - v0) * 0.02f * (1 + sinf(g) * (mid ? 0 : 1)) : v0 + (v1 - v0) * s);
        }
        if (i > -2) for (int j = 0; j < sides; j++) wd_quad(&a[j], &a[j + 1], &b[j], &b[j + 1]);
        memcpy(a, b, sizeof(a));
    }
}

// ---------------------------------------------------------------- huts, in their own places: x, z from the middle of the platform

static void wd_sheet4(const WdF *f, float s0, float s1, float t0, float t1, float h, float tint) {  // a dark sheet behind boards
    PlV q[4];
    for (int i = 0; i < 4; i++) {
        float p[3], s = i & 1 ? s1 : s0, t = i & 2 ? t1 : t0;
        for (int k = 0; k < 3; k++) p[k] = f->o[k] + f->a[k] * s + f->b[k] * t + f->n[k] * h;
        q[i] = wd_v(p, f->n, tint, 1, 0.3f + 0.1f * (i & 1), 0.03f + 0.05f * (i >> 1));
    }
    wd_quad(&q[0], &q[1], &q[2], &q[3]);
}
static void wd_window(const WdF *f, float s0, float s1, float t0, float t1) {
    wd_sheet4(f, s0, s1, t0, t1, -0.035f, 0.10f);
    const float w = 0.085f, mid = (s0 + s1) * 0.5f, half = 0.075f * (s1 - s0);
    #define BAR(a, b, c, d, h, t) wd_board(f, a, b, c, d, h, h, h + 0.05f, t, 0, (b) - (a) > (d) - (c) ? wd_plank_uv((int)(pl_rnd() * 8), (b) - (a), 0.2f, 0.8f) : (WdUv){ 0.15f + 0.6f * pl_rnd(), 0.80f, 0.02f, 0.10f, 0 })
    BAR(s0 - 0.09f, s1 + 0.09f, t1 - 0.02f, t1 + 0.09f, 0.075f, 0.86f);       // the sill
    BAR(s0 - 0.07f, s1 + 0.07f, t0 - 0.09f, t0 + 0.02f, 0.060f, 0.80f);
    BAR(s0 - 0.06f, s0 + 0.045f, t0, t1, 0.050f, 0.78f);
    BAR(s1 - 0.045f, s1 + 0.06f, t0, t1, 0.050f, 0.78f);
    BAR(mid - half, mid + half, t0, t1, 0.045f, 0.80f);
    for (int k = 0; k < 2; k++) {
        float a = k ? mid + half : s0 + 0.045f, b = k ? s1 - 0.045f : mid - half, m = (a + b) * 0.5f;
        BAR(a, a + w * 0.45f, t0, t1, 0.018f, 1.08f); BAR(b - w * 0.45f, b, t0, t1, 0.018f, 1.08f);
        BAR(m - w * 0.4f, m + w * 0.4f, t0, t1, 0.022f, 1.08f);
        for (int j = 0; j < 4; j++) { float t = t0 + 0.02f + (t1 - t0 - 0.04f) * j / 3.f, o = j == 0 || j == 3 ? 0.022f : 0.013f; BAR(a, b, t - o, t + o, 0.014f, 1.08f); }
    }
    #undef BAR
}
static void wd_door(const WdF *f, float s0, float s1, float t0, float t1) {  // a sliding door of boards, a little open
    wd_sheet4(f, s0, s1, t0, t1, -0.02f, 0.03f);
    float e = s1 - 0.10f, top = t0 + 0.13f;
    WdF r;  // upright boards, held by two across and one aslant
    r = *f;
    for (int k = 0; k < 3; k++) { r.a[k] = f->b[k]; r.b[k] = f->a[k]; }
    for (int i = 0; i < 7; i++) { float a = s0 + 0.03f + (e - s0 - 0.03f) * i / 7.f, b = s0 + 0.03f + (e - s0 - 0.03f) * (i + 1) / 7.f; wd_board(&r, top, t1 - 0.05f, a + 0.005f, b - 0.005f, 0.020f + pl_in(-0.004f, 0.004f), 0.022f, 0.04f, pl_in(0.62f, 0.86f), 0, wd_plank_uv(i + 3, t1 - top, 0, 1)); }
    for (int i = 0; i < 2; i++) { float t = i ? t1 - 0.55f : top + 0.38f; wd_board(f, s0 + 0.06f, e - 0.03f, t, t + 0.15f, 0.052f, 0.052f, 0.05f, 0.95f, 0, wd_plank_uv(i + 2, e - s0, 0, 1)); }
    wd_board(f, s0 - 0.12f, s1 + 0.12f, t0 + 0.01f, top + 0.01f, 0.085f, 0.085f, 0.12f, 0.82f, 0, wd_plank_uv(1, s1 - s0, 0.1f, 0.9f));  // the rail it hangs on
    wd_board(f, s0 - 0.05f, s1 + 0.05f, t1 - 0.05f, t1, 0.060f, 0.060f, 0.09f, 0.75f, 0, wd_plank_uv(5, s1 - s0, 0.1f, 0.6f));
}
typedef struct { WdF f; float len; float post[4][2]; int np; float hole[2][4]; int nh, door; } WdWall;  // hole: s0, s1, t0, t1; door: 1 = the first hole is one
#define WD_TOP -2.81f
#define WD_WALLH 2.66f
static void wd_wall(const WdWall *w) {
    const WdF *f = &w->f;
    wd_sheet4(f, 0, w->len, 0, WD_WALLH, -0.045f, 0.05f);
    float cut[12];
    int nc = 0;
    cut[nc++] = 0;
    for (int i = 0; i < w->np; i++) { cut[nc++] = w->post[i][0]; cut[nc++] = w->post[i][1]; }
    cut[nc++] = w->len;
    for (int row = 0; row < 8; row++) {
        float t0 = WD_WALLH * row / 8.f, t1 = WD_WALLH * (row + 1) / 8.f;
        for (int i = 0; i < nc; i += 2) {
            float a = cut[i], b = cut[i + 1];
            if (b - a < 0.05f) continue;
            // around the holes: beside, above, below
            float seg[6][4] = { { a, b, t0, t1 } };
            int ns = 1;
            for (int h = 0; h < w->nh; h++) for (int j = 0, m = ns; j < m; j++) {
                const float *o = w->hole[h];
                float s[4];
                memcpy(s, seg[j], sizeof(s));
                if (s[1] <= o[0] || s[0] >= o[1] || s[3] <= o[2] || s[2] >= o[3]) continue;
                seg[j][1] = o[0]; if (seg[j][1] < s[0]) seg[j][1] = s[0];
                if (s[1] > o[1] && ns < 6) { memcpy(seg[ns], s, 16); seg[ns++][0] = o[1]; }
                if (s[2] < o[2] && ns < 6) { memcpy(seg[ns], s, 16); seg[ns][0] = s[0] > o[0] ? s[0] : o[0]; seg[ns][1] = s[1] < o[1] ? s[1] : o[1]; seg[ns++][3] = o[2]; }
                if (s[3] > o[3] && ns < 6) { memcpy(seg[ns], s, 16); seg[ns][0] = s[0] > o[0] ? s[0] : o[0]; seg[ns][1] = s[1] < o[1] ? s[1] : o[1]; seg[ns++][2] = o[3]; }
            }
            float tint = pl_in(0.86f, 1.10f);
            for (int j = 0; j < ns; j++) {  // every board covers the upper edge of the one below
                float p0 = (seg[j][2] - t0) / (t1 - t0), p1 = (seg[j][3] - t0) / (t1 - t0);
                wd_board(f, seg[j][0] + 0.004f, seg[j][1] - 0.004f, seg[j][2] + 0.002f, seg[j][3] + (p1 > 0.99f ? 0.012f : 0), -0.016f + 0.042f * p0, -0.016f + 0.042f * p1, 0.030f, tint, 0, wd_plank_uv(row, seg[j][1] - seg[j][0], p0, p1));
            }
        }
    }
    WdF r = *f;
    for (int k = 0; k < 3; k++) { r.a[k] = f->b[k]; r.b[k] = f->a[k]; }
    for (int i = 0; i < w->np; i++) wd_board(&r, 0, WD_WALLH, w->post[i][0], w->post[i][1], 0.055f, 0.055f, 0.07f, pl_in(0.90f, 1.05f), 0, wd_post_uv(WD_WALLH));
    for (int h = 0; h < w->nh; h++) if (h == 0 && w->door) wd_door(f, w->hole[h][0], w->hole[h][1], w->hole[h][2], w->hole[h][3]); else wd_window(f, w->hole[h][0], w->hole[h][1], w->hole[h][2], w->hole[h][3]);
}
static void wd_hut(void) {
    // the platform: twenty wide boards side by side, crossed by three
    WdF f = { { 0, -0.21f, 0 }, { 0, 0, 1 }, { 1, 0, 0 }, { 0, -1, 0 } }, x = { { 0, -0.21f, 0 }, { 1, 0, 0 }, { 0, 0, 1 }, { 0, -1, 0 } };
    static const float cross[3][2] = { { -5.50f, -4.97f }, { -0.29f, 0.38f }, { 5.05f, 5.50f } };
    const float w = 14.f / 2.48f / 8.f, first = -7.f + 0.74f * w * 8.f - 6 * w;  // the joints lie at the eighths of the texture
    for (int i = -1; i < 20; i++) {
        float a = first + i * w + 0.006f, b = first + (i + 1) * w - 0.006f;
        if (a < -7) a = -7;
        if (b > 7) b = 7;
        for (int j = 0; j < 2; j++) wd_board(&f, cross[j][1] + 0.006f, cross[j + 1][0] - 0.006f, a, b, pl_in(-0.006f, 0.003f), pl_in(-0.006f, 0.003f), 0.05f, pl_in(0.88f, 1.10f), 0, wd_plank_uv(i + 8 + j * 3, 4.7f, 0, 1));
    }
    for (int j = 0; j < 3; j++) for (int i = 0; i < 4; i++) wd_board(&x, -7 + 3.5f * i + 0.005f, -3.5f + 3.5f * i - 0.005f, cross[j][0], cross[j][1], 0.004f, 0.004f, 0.05f, pl_in(0.90f, 1.05f), 0, wd_post_uv(3.5f));
    wd_sheet4(&f, -5.48f, 5.48f, -6.98f, 6.98f, -0.055f, 0.04f);
    static const WdF rim[4] = { { { -7, -0.155f, 0 }, { 0, 0, 1 }, { 0, 1, 0 }, { -1, 0, 0 } }, { { 7, -0.155f, 0 }, { 0, 0, 1 }, { 0, 1, 0 }, { 1, 0, 0 } }, { { 0, -0.155f, -5.5f }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } }, { { 0, -0.155f, 5.5f }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } } };
    for (int i = 0; i < 4; i++) { float l = i < 2 ? 5.45f : 6.95f; for (int j = 0; j < 2; j++) wd_board(&rim[i], j ? 0.004f : -l, j ? l : -0.004f, 0, 0.16f, -0.02f, -0.02f, 0.10f, 0.72f, 0, wd_plank_uv(i + j, l, 0.1f, 0.9f)); }
    // posts and rails
    static const float post[10][2] = { { 0.11f, -5.21f }, { 6.59f, -5.05f }, { -6.57f, -5.05f }, { -6.55f, 0.02f }, { 6.60f, 0.07f }, { 6.60f, 5.00f }, { -6.55f, 5.00f }, { -3.34f, 5.00f }, { 3.33f, 5.00f }, { 0.11f, 5.00f } };
    for (int i = 0; i < 10; i++) { float p[3] = { post[i][0], -1.16f, post[i][1] }, q[3] = { post[i][0], 4.76f, post[i][1] }; wd_log(p, q, 0.135f, 0.150f, 12, 10, 0.02f, pl_in(0.85f, 1.0f), 0.010f, 0.106f, 0.02f, 0.97f); }
    static const int rail[8][2] = { { 2, 0 }, { 0, 1 }, { 1, 4 }, { 4, 5 }, { 5, 8 }, { 8, 9 }, { 2, 3 }, { 3, 6 } };
    for (int i = 0; i < 9; i++) {
        const float *a = post[i < 8 ? rail[i][0] : 6], *b = post[i < 8 ? rail[i][1] : 7];
        float p[3] = { a[0], -0.99f + pl_in(-0.02f, 0.02f), a[1] }, q[3] = { b[0], -0.99f + pl_in(-0.02f, 0.02f), b[1] };
        wd_log(p, q, 0.062f, 0.055f, 9, 8, 0.03f, pl_in(0.90f, 1.05f), 0.010f, 0.106f, 0.05f, 0.95f);
    }
    static const WdWall wall[4] = {
        { { { -2.82f, WD_TOP, -4.21f }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 } }, 7.23f, { { 0, 0.31f }, { 3.37f, 3.80f }, { 6.86f, 7.23f } }, 3, { { 4.57f, 6.37f, 0.75f, 1.90f } }, 1, 0 },
        { { { -2.82f, WD_TOP, -4.21f }, { 0, 0, 1 }, { 0, 1, 0 }, { -1, 0, 0 } }, 6.96f, { { 0, 0.24f }, { 3.22f, 3.65f }, { 6.63f, 6.96f } }, 3, { { 0.61f, 2.84f, 0.75f, 1.90f } }, 1, 0 },
        { { { -2.82f, WD_TOP, 2.75f }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }, 7.23f, { { 0, 0.27f }, { 3.65f, 3.92f }, { 6.84f, 7.23f } }, 3, { { 2.27f, 3.65f, 0, 2.66f }, { 4.04f, 6.28f, 0.75f, 1.90f } }, 2, 1 },
        { { { 4.41f, WD_TOP, -4.21f }, { 0, 0, 1 }, { 0, 1, 0 }, { 1, 0, 0 } }, 6.96f, { { 0, 0.33f }, { 3.35f, 3.77f }, { 6.75f, 6.96f } }, 3, { { 0 } }, 0, 0 },
    };
    for (int i = 0; i < 4; i++) wd_wall(&wall[i]);
}
// straw: layers one above the other, each with a ragged rim that stands off from the next
static float wd_noise(float x) { return sinf(x * 1.7f) * 0.5f + sinf(x * 4.1f + 1.3f) * 0.3f + sinf(x * 9.7f + 0.4f) * 0.2f; }
static void wd_roof(void) {
    enum { SEG = 112, COURSE = 13 };
    static const float rim = 4.42f, knee = 2.05f, y0 = -2.40f, y1 = -4.58f, y2 = -7.14f, cx = 0.92f, cz = -0.79f;
    for (int c = 0; c < COURSE; c++) {
        static PlV row[2][SEG + 1];
        float lo = (float)c / COURSE, hi = (float)(c + 1) / COURSE + 0.05f, ph = c * 2.3f;
        for (int j = 0; j < 5; j++) {  // 0 the inner side of the rim, 1 rim, 2..4 upwards
            static const float at[5] = { 0.10f, 0, 0.12f, 0.45f, 1 };
            for (int i = 0; i <= SEG; i++) {
                float g = 6.28318f * (i % SEG) / SEG, rag = c || j ? 0.055f * wd_noise((i % SEG) * 2.9f + ph) + 0.03f * sinf(i % SEG * 2.1f + ph * 3) : 0;
                float t = lo + (hi - lo) * at[j] + (j < 2 ? rag * 0.10f : j == 2 ? rag * 0.04f : 0);
                if (t > 1) t = 1;
                float k = t < 0.5f ? t * 2 : t * 2 - 1, r = t < 0.5f ? rim + (knee - rim) * k : knee * (1 - k), y = t < 0.5f ? y0 + (y1 - y0) * k : y1 + (y2 - y1) * k;
                float e = 0.10f * expf(-powf((t - 0.5f) * 9.f, 2.f));  // no hard bend between the two slopes
                r -= e;
                // between a square and a circle, rounder towards the top
                float co = cosf(g), si = sinf(g), ex = 0.42f + 0.45f * t, X = (co < 0 ? -1.f : 1.f) * powf(fabsf(co), ex), Z = (si < 0 ? -1.f : 1.f) * powf(fabsf(si), ex);
                float mx = fabsf(X) > fabsf(Z) ? fabsf(X) : fabsf(Z), sq = 1 / (mx + (1 - mx) * (0.4f + 0.6f * t));
                X *= sq; Z *= sq;
                float out = (j == 0 ? -0.02f : j == 1 ? 0.085f : j == 2 ? 0.095f : 0.05f * (1 - at[j]) + 0.01f) + 0.018f * wd_noise((i % SEG) * 1.1f + ph + j);
                float sag = j == 1 ? 0.05f : 0;
                float nl = sqrtf(X * X + Z * Z) + 1e-4f, slope = t < 0.5f ? 0.92f : 1.25f;
                float p[3] = { cx + X * r + X / nl * out, y + sag - out * 0.5f, cz + Z * r + Z / nl * out }, n[3] = { X / nl * slope + 0.25f * wd_noise((i % SEG) * 3.3f + ph), j == 0 ? 0.9f : j == 1 ? 0.1f : -1, Z / nl * slope + 0.25f * wd_noise((i % SEG) * 2.7f + ph + 2) };
                unit3(n);
                float tint = j == 0 ? 0.30f : j == 1 ? 0.95f : j == 4 ? 0.72f : 1.08f;
                row[j & 1][i] = wd_v(p, n, tint, 1, (float)i / SEG * 9.f + c * 0.37f, 0.06f + 0.11f * (1 - at[j]) + 0.047f * ((c * 5) % 13));
            }
            if (j) for (int i = 0; i < SEG; i++) wd_quad(&row[~j & 1][i], &row[~j & 1][i + 1], &row[j & 1][i], &row[j & 1][i + 1]);
        }
        // loose stalks hang over the rim
        for (int i = 0; i < 90; i++) {
            float g = pl_in(0, 6.28318f), t = lo, k = t < 0.5f ? t * 2 : t * 2 - 1, r = (t < 0.5f ? rim + (knee - rim) * k : knee * (1 - k)) + 0.08f, y = t < 0.5f ? y0 + (y1 - y0) * k : y1 + (y2 - y1) * k;
            float co = cosf(g), si = sinf(g), ex = 0.42f + 0.45f * t, X = (co < 0 ? -1.f : 1.f) * powf(fabsf(co), ex), Z = (si < 0 ? -1.f : 1.f) * powf(fabsf(si), ex);
            float mx = fabsf(X) > fabsf(Z) ? fabsf(X) : fabsf(Z), sq = 1 / (mx + (1 - mx) * (0.4f + 0.6f * t)), l = pl_in(0.10f, c ? 0.20f : 0.32f), w = pl_in(0.008f, 0.018f);
            X *= sq * r; Z *= sq * r;
            float nl = sqrtf(X * X + Z * Z) + 1e-4f, dx = X / nl, dz = Z / nl, lean = pl_in(-0.25f, 0.25f);
            PlV q[4];
            for (int m = 0; m < 4; m++) {
                float s = m & 1 ? w : -w, d = m & 2 ? 1.f : 0.f, wd = d ? 0.3f : 1.f;
                float p[3] = { cx + X + dx * (0.02f + 0.05f * d) - dz * (s * wd + lean * l * d), y - 0.05f + (0.05f + l) * d, cz + Z + dz * (0.02f + 0.05f * d) + dx * (s * wd + lean * l * d) }, n[3] = { dx, -0.5f, dz };
                unit3(n);
                q[m] = wd_v(p, n, 1.05f, 1, 0.31f + s * 2, 0.20f + 0.08f * d + 0.01f * (i % 9));
            }
            wd_quad(&q[0], &q[1], &q[2], &q[3]);
        }
    }
}

// ---------------------------------------------------------------- posts, beams and ropes around the court

// a rope: untextured; rm.frag draws its strands from one number that runs around and along it
static void wd_rope(const float (*p)[3], int n, float r) {
    static const float col[3] = { 0.62f, 0.46f, 0.22f };
    PlV a[9], b[9];
    float at = 0;
    for (int i = 0; i < n; i++) {
        float d[3], x[3], y[3];
        for (int k = 0; k < 3; k++) d[k] = p[i < n - 1 ? i + 1 : i][k] - p[i ? i - 1 : 0][k];
        unit3(d);
        float s[3] = { fabsf(d[1]) > 0.8f, fabsf(d[1]) <= 0.8f, 0 };
        pl_cross(d, s, x); unit3(x);
        pl_cross(d, x, y);
        if (i) { float e = 0; for (int k = 0; k < 3; k++) e += (p[i][k] - p[i - 1][k]) * (p[i][k] - p[i - 1][k]); at += sqrtf(e); }
        for (int j = 0; j <= 8; j++) {
            float g = 6.28318f * j / 8, P[3], N[3];
            for (int k = 0; k < 3; k++) { N[k] = x[k] * cosf(g) + y[k] * sinf(g); P[k] = p[i][k] + N[k] * r; }
            b[j] = cl_v(P, N, col, 0.15f, at / (r * 3.2f) + (float)j / 8 * 2, -9, 0, 0);
        }
        if (i) for (int j = 0; j < 8; j++) wd_quad(&a[j], &a[j + 1], &b[j], &b[j + 1]);
        memcpy(a, b, sizeof(a));
    }
}
static void wd_wind(const float *c, const float *d, float R, float r, float turns) {  // wound around a log with the direction d
    float x[3], y[3], s[3] = { fabsf(d[1]) > 0.8f, fabsf(d[1]) <= 0.8f, 0 };
    pl_cross(d, s, x); unit3(x);
    pl_cross(d, x, y);
    float p[97][3];
    int n = (int)(turns * 16) + 1;
    if (n > 97) n = 97;
    for (int i = 0; i < n; i++) {
        float t = (float)i / 16, g = 6.28318f * t, h = (t - turns * 0.5f) * r * 2.05f;
        for (int k = 0; k < 3; k++) p[i][k] = c[k] + (x[k] * cosf(g) + y[k] * sinf(g)) * (R + r * 0.75f) + d[k] * h;
    }
    wd_rope(p, n, r);
}
static void wd_hang(float x0, float z0, float x1, float z1, float y, float sag) {
    float p[25][3];
    for (int i = 0; i < 25; i++) { float t = i / 24.f; p[i][0] = x0 + (x1 - x0) * t; p[i][1] = y + sag * 4 * t * (1 - t); p[i][2] = z0 + (z1 - z0) * t; }
    wd_rope(p, 25, 0.036f);
}
typedef struct { float x, z, top; } WdPost;
static const WdPost wd_posts[] = {
    { 14.82f, -39.33f, -2.36f }, { 11.85f, -39.33f, -2.36f }, { 21.20f, -34.33f, -2.36f }, { 11.84f, -32.17f, -2.36f }, { 14.82f, -32.17f, -2.36f }, { 8.49f, -21.64f, -2.36f }, { 10.40f, -19.56f, -2.36f },
    { -5.20f, -19.73f, -0.28f }, { 5.24f, -19.73f, -0.28f }, { -5.20f, 19.68f, -0.28f }, { 5.24f, 19.68f, -0.28f },
    { -16.70f, 7.40f, -0.42f }, { -24.10f, 7.40f, -0.42f }, { -9.24f, 7.40f, -0.42f }, { -16.70f, 10.12f, -0.42f }, { -24.10f, 10.12f, -0.42f }, { -9.24f, 10.12f, -0.42f }, { -32.33f, 7.40f, -0.42f }, { -32.33f, 10.12f, -0.42f },
    { 31.74f, 11.40f, -2.36f }, { 20.76f, 11.42f, -2.36f }, { 4.18f, 23.52f, -0.66f }, { 2.16f, 25.47f, -0.66f }, { 10.78f, 34.09f, -2.36f },
};
static const float wd_side[7] = { -18.12f, -12.12f, -5.67f, -0.08f, 5.51f, 11.78f, 18.00f };  // the posts on both sides of the court
static void wd_post(float x, float z, float top) {
    float p[3] = { x, top, z }, q[3] = { x, 5.18f, z };
    wd_log(p, q, 0.140f, 0.165f, 14, 14, 0.025f, pl_in(0.92f, 1.06f), 0.565f, 0.985f, 0.38f + 0.02f * pl_rnd(), 0.99f);
}
static void wd_around(void) {
    wd_c = 1; wd_s = wd_x = wd_z = 0;
    for (int i = 0; i < (int)(sizeof(wd_posts) / sizeof(wd_posts[0])); i++) wd_post(wd_posts[i].x, wd_posts[i].z, wd_posts[i].top);
    for (int i = 0; i < 14; i++) wd_post(i < 7 ? -10.345f : 10.395f, wd_side[i % 7], -2.36f);
    for (int i = 0; i < 2; i++) {  // the two that lean at the beach
        float z = i ? 10.12f : 7.40f, p[3] = { -32.40f, -0.12f, z }, q[3] = { -33.95f, 1.40f, z };
        wd_log(p, q, 0.14f, 0.15f, 14, 6, 0.01f, 0.98f, 0.565f, 0.985f, 0.4f, 0.7f);
    }
    wd_range[3] = pl_n;
    for (int i = 0; i < 14; i++) {
        int k = i % 7, full = k == 0 || k == 6;
        float s = i < 7 ? -1.f : 1.f, p[3] = { s * (full ? 0.f : 5.35f), 0.405f, wd_side[k] + 0.02f }, q[3] = { s * 10.70f, 0.405f, wd_side[k] + 0.02f };
        wd_log(p, q, 0.225f, 0.235f, 16, 12, 0.015f, pl_in(0.92f, 1.04f), 0.02f, 0.98f, 0.27f, 0.79f);
    }
    for (int i = 0; i < 4; i++) {
        float x = i & 1 ? 5.25f : -5.19f, s = i & 2 ? 1.f : -1.f, p[3] = { x, 0.785f, s * 14.96f }, q[3] = { x, 0.785f, s * 19.96f };
        wd_log(p, q, 0.225f, 0.235f, 16, 12, 0.015f, pl_in(0.92f, 1.04f), 0.02f, 0.98f, 0.27f, 0.79f);
    }
    wd_range[4] = pl_n;
    static const float up[3] = { 0, 1, 0 }, ax[3] = { 1, 0, 0 }, az[3] = { 0, 0, 1 };
    for (int i = 0; i < 24 + 14; i++) {
        float x = i < 24 ? wd_posts[i].x : i < 31 ? -10.345f : 10.395f, z = i < 24 ? wd_posts[i].z : wd_side[(i - 24) % 7], top = i < 24 ? wd_posts[i].top : -2.36f, l = 5.18f - top;
        float a[3] = { x, top + 0.185f * l, z }, b[3] = { x, top + 0.330f * l, z };
        wd_wind(a, up, 0.148f, 0.026f, 4.3f);
        wd_wind(b, up, 0.153f, 0.026f, 4.3f);
        if (top < -2) { float c[3] = { x, -1.55f, z }, e[3] = { x, -0.40f, z }; wd_wind(c, up, 0.144f, 0.030f, 2.2f); wd_wind(e, up, 0.150f, 0.030f, 2.2f); }
    }
    for (int i = 0; i < 14; i++) { float s = i < 7 ? -1.f : 1.f, c[3] = { s * 9.88f, 0.405f, wd_side[i % 7] + 0.02f }; wd_wind(c, ax, 0.236f, 0.030f, 4.3f); }
    for (int i = 0; i < 4; i++) { float c[3] = { i & 1 ? 5.25f : -5.19f, 0.785f, i & 2 ? 19.2f : -19.2f }; wd_wind(c, az, 0.236f, 0.030f, 4.3f); }
    for (int h = 0; h < 2; h++) {
        float y = h ? -0.40f : -1.55f;
        for (int s = 0; s < 2; s++) for (int k = 0; k < 6; k++) if (k != 4) wd_hang(s ? 10.31f : -10.25f, wd_side[k], s ? 10.31f : -10.25f, wd_side[k + 1], y, 0.25f);
        wd_hang(14.75f, -39.33f, 14.75f, -32.17f, y, 0.20f);
        wd_hang(11.90f, -39.33f, 11.90f, -32.17f, y, 0.20f);
        wd_hang(20.76f, 11.30f, 31.74f, 11.28f, y, 0.22f);
        wd_hang(10.40f, 11.79f, 20.76f, 11.37f, y, 0.24f);
    }
}
static const float wd_huts[4][3] = { { 14.88f, -49.53f, 0 }, { 24.41f, -23.88f, 0.7854f }, { 25.21f, 3.18f, 0 }, { 19.29f, 29.00f, 2.3562f } };
static int wd_ready(void) {
    static int state;  // 0 not tried, 1 ready, -1 not possible
    if (state) return state > 0;
    state = -1;
    double t0 = vk_ms_now();
    PlV *keep = pl_v;
    int kn = pl_n;
    pl_v = malloc(sizeof(PlV) * (WD_MAX + 1));
    if (!pl_v) { pl_v = keep; return 0; }
    pl_n = 0;
    pl_seed = 4711;
    for (int part = 0; part < 2; part++) {
        for (int i = 0; i < 4; i++) {
            wd_x = wd_huts[i][0]; wd_z = wd_huts[i][1]; wd_c = cosf(wd_huts[i][2]); wd_s = sinf(wd_huts[i][2]);
            if (part) wd_roof(); else wd_hut();
        }
        wd_range[part + 1] = pl_n;
    }
    wd_around();
    wd_range[5] = pl_n;
    wd_vb = pl_buffer(pl_v, pl_n);
    free(pl_v);
    log_msg("remaster: huts, posts and ropes of %d triangles (%d %d %d %d %d), %.0f ms%s", pl_n / 3, wd_range[1] / 3, (wd_range[2] - wd_range[1]) / 3, (wd_range[3] - wd_range[2]) / 3, (wd_range[4] - wd_range[3]) / 3, (pl_n - wd_range[4]) / 3, vk_ms_now() - t0, pl_n > WD_MAX - 7 ? ", FULL" : "");
    pl_v = keep;
    pl_n = kn;
    state = 1;
    return 1;
}
static void wd_draw(int from, int to) {
    pl_range(wd_vb, wd_range[from], (wd_range[to] - wd_range[from]));
}
