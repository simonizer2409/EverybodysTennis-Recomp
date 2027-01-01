// The remastered look, the umpire's chair, the two benches and the three umbrellas beside the court of Laguna Beach
// (included by remaster.inc).
//
// In the game the frames are bars with three sides, the slats are painted on flat sheets, and the umbrellas are pyramids
// with six faces. Here every bar has round edges, every slat is a piece of wood of its own with air beside it, and the cloth
// of the umbrellas is stretched between ribs of wood, with a hem that sags and a fringe that moves in the wind.
// Places, sizes and colours are those of the game; wood, cloth and fringe keep its pictures or those of the texture pack.
// Metres, y points DOWN.

#define SE_MAX 420000
static VkBuffer se_vb;
static int se_range[6];  // first corners of: wood, yellow cloth, its fringe, white cloth, its fringe, end

static void se_quad(const PlV *a, const PlV *b, const PlV *c, const PlV *d) {
    if (pl_n + 6 > SE_MAX) return;
    PlV *o = pl_v + pl_n;
    o[0] = *a; o[1] = *b; o[2] = *c; o[3] = *c; o[4] = *b; o[5] = *d;
    pl_n += 6;
}
static PlV se_v(const float *p, const float *n, float tint, float gloss, float u, float v) {
    float c[3] = { tint * 0.66f, tint * 0.70f, tint * 0.80f };  // the sun of the new look is warm enough
    return cl_v(p, n, c, gloss, u, v, 0, 0);
}
typedef struct { float u0, u1, v0, v1; int turn; } SeUv;  // turn: v runs along the wood
// the picture has sixteen slats, and below them a strip whose grain lies across
static SeUv se_slat_uv(int k, float len) {
    float w = len / 2.0f, u = (float)(k & 15) / 16.f;
    if (w > 0.86f) w = 0.86f;
    float v = 0.02f + (0.88f - w) * pl_rnd();
    SeUv r = { u + 0.009f, u + 0.030f, v, v + w, 1 };
    return r;
}
static SeUv se_strip_uv(float len) {
    float w = len / 2.4f;
    if (w > 0.90f) w = 0.90f;
    float u = 0.02f + (0.96f - w) * pl_rnd();
    SeUv r = { u, u + w, 0.948f, 0.990f, 0 };
    return r;
}
// A bar through the points p with round edges. side: the direction of its width w; h: its other size.
static void se_bar(const float (*p)[3], int n, const float *side, float w, float h, float round, float tint, SeUv uv) {
    enum { ARC = 3, RING = ARC * 4 };
    static const float half = 1.5708f;
    float len = 0, at = 0, gloss = 0.41f + 0.08f * pl_rnd();
    PlV a[RING + 4], b[RING + 4];  // every face shows the whole width of the wood, next to each other mirrored
    int na = RING + 4;
    if (round > 0.45f * (w < h ? w : h)) round = 0.45f * (w < h ? w : h);
    for (int i = 1; i < n; i++) len += sqrtf((p[i][0] - p[i - 1][0]) * (p[i][0] - p[i - 1][0]) + (p[i][1] - p[i - 1][1]) * (p[i][1] - p[i - 1][1]) + (p[i][2] - p[i - 1][2]) * (p[i][2] - p[i - 1][2]));
    for (int st = -2; st < n + 2; st++) {  // outside 0..n - 1: the rounded ends
        int i = st < 0 ? 0 : st >= n ? n - 1 : st, cap = st < 0 ? -1 : st >= n ? 1 : 0, mid = st == -2 || st == n + 1;
        float d[3], x[3], y[3];
        for (int k = 0; k < 3; k++) d[k] = p[i < n - 1 ? i + 1 : i][k] - p[i ? i - 1 : 0][k];
        unit3(d);
        pl_cross(d, side, y); unit3(y);
        pl_cross(y, d, x); unit3(x);
        if (i && !cap) { float e = 0; for (int k = 0; k < 3; k++) e += (p[i][k] - p[i - 1][k]) * (p[i][k] - p[i - 1][k]); at += sqrtf(e); }
        float shrink = mid ? 0 : cap ? 1.f : (i == 0 || i == n - 1) ? 1.f : 1.f, in = cap ? 0 : (i == 0 ? round * 0.7f : i == n - 1 ? -round * 0.7f : 0);
        for (int j = 0; j < na; j++) {
            int side4 = j / (ARC + 1), m = j % (ARC + 1);  // four corners, each an arc; between two arcs lies a flat face
            float g = side4 * half + half * m / ARC, c = cosf(g), s = sinf(g);
            float sx = side4 == 0 || side4 == 3 ? 1.f : -1.f, sy = side4 < 2 ? 1.f : -1.f, rr = cap ? round * 0.55f : round;
            float ex = (sx * (w * 0.5f - round) + c * rr) * shrink, ey = (sy * (h * 0.5f - round) + s * rr) * shrink, P[3], N[3];
            for (int k = 0; k < 3; k++) { P[k] = p[i][k] + x[k] * ex + y[k] * ey + d[k] * in; N[k] = cap ? d[k] * cap : x[k] * c + y[k] * s; }
            float q = side4 & 1 ? 0.f : 1.f, al = len > 0 ? at / len : 0, edge = cap ? 0.70f : 1.f - 0.10f * (m > 0 && m < ARC);
            float r = uv.turn ? uv.u0 + (uv.u1 - uv.u0) * q : uv.v0 + (uv.v1 - uv.v0) * q, t = uv.turn ? uv.v0 + (uv.v1 - uv.v0) * al : uv.u0 + (uv.u1 - uv.u0) * al;
            b[j] = se_v(P, N, tint * edge, cap ? 1.f : gloss, uv.turn ? r : t, uv.turn ? t : r);
        }
        if (st > -2) for (int j = 0; j < na; j++) se_quad(&a[j], &a[(j + 1) % na], &b[j], &b[(j + 1) % na]);
        memcpy(a, b, sizeof(a));
    }
}
static void se_beam(float x0, float y0, float z0, float x1, float y1, float z1, const float *side, float w, float h, float tint, int slat) {  // slat: number of the slat it is cut from, -1: the strip
    float p[2][3] = { { x0, y0, z0 }, { x1, y1, z1 } }, l = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0) + (z1 - z0) * (z1 - z0));
    se_bar(p, 2, side, w, h, 0.007f, tint * pl_in(0.95f, 1.05f), slat < 0 ? se_strip_uv(l) : se_slat_uv(slat, l));
}
static void se_curve(const float (*q)[2], int n, float z, const float *side, float w, float h, float tint, float r) {  // a bent bar through points x, y
    float p[25][3];
    int at = 0;
    for (int i = 0; i < n - 1; i++) for (int k = 0; k < 8 + (i == n - 2); k++) {
        float t = k / 8.f, t2 = t * t, t3 = t2 * t;
        const float *a = q[i ? i - 1 : 0], *b = q[i], *c = q[i + 1], *d = q[i + 2 < n ? i + 2 : n - 1];
        for (int m = 0; m < 2; m++) p[at][m] = 0.5f * (2 * b[m] + (c[m] - a[m]) * t + (2 * a[m] - 5 * b[m] + 4 * c[m] - d[m]) * t2 + (3 * b[m] - a[m] - 3 * c[m] + d[m]) * t3);
        p[at++][2] = z;
    }
    se_bar(p, at, side, w, h, r, tint * pl_in(0.95f, 1.05f), se_strip_uv(1.f));
}
static const float se_x[3] = { 1, 0, 0 }, se_y[3] = { 0, 1, 0 }, se_z[3] = { 0, 0, 1 };

// ---------------------------------------------------------------- seats

// A folding seat, seen from the side: q the long leg that is the back as well, c the short leg across it, s the seat.
typedef struct { float q[3][2], c[2][2], b[2][2], s[3][2], rail[2], front[2], rung[2][2]; float half, slat_half, zq, zc, wide; int slats; } SeSeat;
static void se_seat(const SeSeat *d, float z) {
    for (int i = 0; i < 2; i++) {
        float s = i ? 1.f : -1.f;
        se_curve(d->q, 3, z + s * d->zq, se_z, d->wide, 0.036f, 0.98f, 0.008f);
        se_beam(d->c[0][0], d->c[0][1], z + s * d->zc, d->c[1][0], d->c[1][1], z + s * d->zc, se_z, d->wide, 0.036f, 0.92f, -1);
    }
    float up[3] = { d->b[1][0] - d->b[0][0], d->b[1][1] - d->b[0][1], 0 };
    unit3(up);
    // the upper rail is bent a little to the back and higher in the middle
    float p[17][3];
    for (int i = 0; i < 17; i++) { float t = i / 8.f - 1.f; p[i][0] = d->rail[0] - 0.006f * (1 - t * t); p[i][1] = d->rail[1] + (d->half > 0.5f ? 0.008f : -0.006f) * (1 - t * t); p[i][2] = z + t * d->half; }
    se_bar(p, 17, up, 0.056f, 0.030f, 0.011f, 1.0f, se_strip_uv(2 * d->half));
    se_beam(d->b[1][0] - up[0] * 0.012f, d->b[1][1] - up[1] * 0.012f, z - d->zq, d->b[1][0] - up[0] * 0.012f, d->b[1][1] - up[1] * 0.012f, z + d->zq, up, 0.030f, 0.024f, 0.92f, -1);
    se_beam(d->front[0], d->front[1], z - d->zq, d->front[0], d->front[1], z + d->zq, se_y, 0.034f, 0.038f, 1.0f, -1);
    for (int i = 0; i < 2; i++) se_beam(d->rung[i][0], d->rung[i][1], z - d->zq, d->rung[i][0], d->rung[i][1], z + d->zq, se_y, 0.022f, 0.022f, 0.86f, 3 + i * 4);
    float pitch = 2 * d->slat_half / d->slats, wd = pitch * 0.64f;
    if (wd > 0.05f) wd = 0.05f;
    for (int i = 0; i < d->slats; i++) {
        float zz = z - d->slat_half + (i + 0.5f) * pitch, o = pl_in(-0.0015f, 0.0015f), th = 0.013f;
        se_beam(d->b[0][0] + o, d->b[0][1], zz, d->b[1][0] + o, d->b[1][1], zz, se_z, wd, th, pl_in(0.92f, 1.08f), i);  // the back
        float s[9][3];
        for (int k = 0; k < 9; k++) {  // the seat is a little hollow
            float t = k / 8.f, u = 1 - t;
            s[k][0] = d->s[0][0] + (d->s[2][0] - d->s[0][0]) * t;
            float m = 2 * d->s[1][1] - 0.5f * (d->s[0][1] + d->s[2][1]);
            s[k][1] = u * u * d->s[0][1] + 2 * u * t * m + t * t * d->s[2][1] + th * 0.5f + o;
            s[k][2] = zz;
        }
        se_bar(s, 9, se_z, wd, th, 0.005f, pl_in(0.92f, 1.08f), se_slat_uv(i + 7, 0.45f));
    }
}
static void se_chair(void) {  // the umpire's: four legs, a ladder behind, a floor of slats, arm rests and a folding seat on it
    static const float zl = 0.4915f;
    for (int i = 0; i < 2; i++) {
        float s = i ? 1.f : -1.f, z = s * zl;
        se_beam(-6.597f, -1.905f, z, -6.597f, -0.028f, z, se_x, 0.050f, 0.044f, 1.0f, i * 3);
        se_beam(-7.207f, -1.905f, z, -7.207f, -0.028f, z, se_x, 0.050f, 0.044f, 0.96f, 5 + i * 3);
        float a[9][3];
        for (int k = 0; k < 9; k++) { float t = k / 8.f; a[k][0] = -7.232f + 0.655f * t; a[k][1] = -1.912f - 0.010f * sinf(3.1416f * t); a[k][2] = s * 0.487f; }
        se_bar(a, 9, se_z, 0.062f, 0.026f, 0.011f, 1.02f, se_strip_uv(0.7f));
        se_beam(-7.207f, -0.62f, z, -6.597f, -0.62f, z, se_y, 0.040f, 0.024f, 0.90f, 9 + i);  // stretchers low down
        float lz = i ? -0.0425f : -0.4925f;
        se_beam(-7.254f, -1.428f, lz, -7.6215f, -0.028f, lz, se_x, 0.050f, 0.042f, 0.98f, 2 + i * 7);
    }
    se_beam(-7.207f, -0.62f, -zl, -7.207f, -0.62f, zl, se_y, 0.040f, 0.024f, 0.88f, 12);
    static const float rung[4][2] = { { -7.577f, -0.177f }, { -7.507f, -0.460f }, { -7.437f, -0.743f }, { -7.367f, -1.026f } };
    for (int i = 0; i < 4; i++) se_beam(rung[i][0], rung[i][1] + 0.011f, -0.478f, rung[i][0], rung[i][1] + 0.011f, -0.057f, se_x, 0.060f, 0.022f, 1.0f, -1);
    // the floor for the feet: a frame with slats
    for (int i = 0; i < 2; i++) {
        float s = i ? 1.f : -1.f;
        se_beam(-7.250f, -1.412f, s * 0.508f, -6.560f, -1.412f, s * 0.508f, se_y, 0.068f, 0.036f, 1.0f, -1);
        float x = i ? -6.578f : -7.231f;
        se_beam(x, -1.412f, -0.490f, x, -1.412f, 0.490f, se_y, 0.068f, 0.034f, 0.97f, -1);
    }
    se_beam(-6.905f, -1.412f, -0.488f, -6.905f, -1.412f, 0.488f, se_y, 0.034f, 0.040f, 0.80f, 1);
    for (int i = 0; i < 15; i++) { float z = -0.488f + (i + 0.5f) * 0.976f / 15.f; se_beam(-7.216f, -1.4385f, z, -6.593f, -1.4385f, z, se_z, 0.042f, 0.017f, pl_in(0.92f, 1.08f), i); }
    static const SeSeat seat = { { { -7.181f, -2.195f }, { -7.032f, -1.838f }, { -6.636f, -1.450f } }, { { -7.062f, -1.450f }, { -6.586f, -1.826f } }, { { -7.176f, -2.186f }, { -7.017f, -1.812f } },
        { { -7.012f, -1.826f }, { -6.829f, -1.819f }, { -6.612f, -1.832f } }, { -7.183f, -2.208f }, { -6.603f, -1.812f }, { { -6.853f, -1.616f }, { -6.766f, -1.578f } }, 0.291f, 0.234f, 0.2565f, 0.268f, 0.028f, 13 };
    se_seat(&seat, 0);
}
static const SeSeat se_bench = { { { -7.442f, -0.790f }, { -7.364f, -0.434f }, { -6.968f, -0.028f } }, { { -7.396f, -0.028f }, { -6.918f, -0.422f } }, { { -7.437f, -0.784f }, { -7.350f, -0.408f } },
    { { -7.345f, -0.422f }, { -7.162f, -0.415f }, { -6.945f, -0.428f } }, { -7.444f, -0.804f }, { -6.936f, -0.408f }, { { -7.185f, -0.212f }, { -7.099f, -0.174f } }, 0.9765f, 0.895f, 0.915f, 0.950f, 0.034f, 19 };

// ---------------------------------------------------------------- umbrellas

typedef struct { float at[3], y; } SeUmb;  // tip of the cloth; where the pole ends below
static const SeUmb se_umb[3] = { { { -7.575f, -3.493f, 0.446f }, -1.390f }, { { -7.844f, -2.098f, 2.124f }, -0.004f }, { { -7.844f, -2.098f, -2.226f }, -0.004f } };
static const float se_ax[3][3] = { { 0.2588f, 0.9659f, 0 }, { 0.9659f, -0.2588f, 0 }, { 0, 0, 1 } };  // it leans by 15 degrees: along the pole, across, across
static void se_place(const SeUmb *u, float d, float x, float z, float *p) { for (int k = 0; k < 3; k++) p[k] = u->at[k] + se_ax[0][k] * d + se_ax[1][k] * x + se_ax[2][k] * z; }
static void se_rib(float s, float *d, float *r) {  // a rib from the tip (0) to the rim (1), through the edges of the game's cloth
    float a = 1 - s;
    *d = 2 * a * s * 0.020f + s * s * 0.3317f;
    *r = 2 * a * s * 0.415f + s * s * 0.7124f;
}
static void se_cloth(const SeUmb *u, int fringe, int from, int to) {  // rows of the cloth or of its fringe
    enum { W = 25, H = 22, F = 7 };
    static ClP g[H][W];
    const float white[3] = { u == se_umb ? 0.86f : 0.94f, u == se_umb ? 0.86f : 0.94f, u == se_umb ? 0.85f : 0.94f };
    int rows = fringe ? F : H;
    for (int k = 0; k < 6; k++) {
        float a0 = k * 1.0472f, a1 = a0 + 1.0472f, ph = u->at[2] * 1.3f;
        for (int j = 0; j < rows; j++) for (int i = 0; i < W; i++) {
            float t = (float)i / (W - 1), s = fringe ? 1.f : (float)j / (H - 1), f = fringe ? (float)j / (F - 1) : 0, d, r, arch = 4 * t * (1 - t);
            se_rib(s, &d, &r);
            // tight between two ribs: it hangs in a little, the rim is cut in a curve, folds run from the ends of the ribs
            float tug = (powf(1 - t, 5.f) * sinf(t * 46.f) + powf(t, 5.f) * sinf((1 - t) * 46.f)) * 0.010f * s * s * s;
            float x = (cosf(a0) * (1 - t) + cosf(a1) * t) * r, z = (sinf(a0) * (1 - t) + sinf(a1) * t) * r, in = 1.f - 0.030f * arch * s * s;
            d += arch * s * (0.030f * (1 - s) + 0.004f) - arch * s * s * 0.016f + tug + 0.0020f * s * sinf(s * 17.f + t * 9.f + k * 2.f);
            x *= in; z *= in;
            float n = sqrtf(x * x + z * z) + 1e-5f, wave = sinf(t * 31.4159f + k) * 0.6f + sinf(t * 56.5f + k * 2.f) * 0.4f;
            float out = f * 0.034f + 0.012f * wave * f, down = f * 0.190f;
            ClP *q = &g[j][i];
            se_place(u, d + down * 0.80f, x + x / n * out, z + z / n * out, q->p);
            q->p[1] += down * 0.20f;  // the fringe hangs down more than the cloth
            float half = 0.415f * s * (1 - 0.11f * s) ;
            q->uv[0] = 0.5f + (t - 0.5f) * 2.f * (fringe ? half + 0.028f * f : half);
            q->uv[1] = fringe ? 0.779f + 0.203f * f : 0.012f + 0.766f * s;
            q->sway = 0.006f * s * s + 0.030f * f * f; q->phase = ph;
        }
        // like cl_sheet, but at the ribs both sides share the direction of their light
        static PlV o[H][W];
        for (int j = 0; j < rows; j++) for (int i = 0; i < W; i++) {
            const ClP *l = &g[j][i ? i - 1 : 0], *r = &g[j][i < W - 1 ? i + 1 : i], *b = &g[j < rows - 1 ? j + 1 : j][i], *t = &g[j ? j - 1 : 0][i];
            float x[3], y[3], n[3];
            if (!fringe && j == 0) { l = &g[1][0]; r = &g[1][W - 1]; }
            for (int m = 0; m < 3; m++) { x[m] = r->p[m] - l->p[m]; y[m] = b->p[m] - t->p[m]; }
            pl_cross(x, y, n);
            if (unit3(n) <= 0) n[1] = -1;
            float dot = 0;
            for (int m = 0; m < 3; m++) dot += n[m] * se_ax[0][m];
            if (dot > 0) for (int m = 0; m < 3; m++) n[m] = -n[m];  // upwards
            float edge = fringe ? 1.f - 0.10f * (float)j / (F - 1) : 1.f - 0.16f * expf(-powf((i < W / 2 ? i : W - 1 - i) * 1.1f, 2.f)) * (j > 0);  // the seam over a rib
            float c[3] = { white[0] * edge, white[1] * edge, white[2] * edge };
            o[j][i] = cl_v(g[j][i].p, n, c, 1, g[j][i].uv[0], g[j][i].uv[1], g[j][i].sway, g[j][i].phase);
        }
        for (int j = from; j < rows - 1 && j < to; j++) for (int i = 0; i < W - 1; i++) se_quad(&o[j][i], &o[j][i + 1], &o[j + 1][i], &o[j + 1][i + 1]);
    }
}
#define SE_HEM 18  // from this row on there are holes in the picture: not in the list of what hides the water
static void se_hem(const SeUmb *u) { se_cloth(u, 0, SE_HEM, 99); se_cloth(u, 1, 0, 99); }
static void se_round(const float (*p)[3], const float *r, int n, float tint) {  // a turned piece of wood
    PlV a[13], b[13];
    SeUv uv = se_slat_uv(6, 1.9f);
    for (int i = 0; i < n; i++) {
        float d[3], x[3], y[3], lean = 0;
        for (int k = 0; k < 3; k++) d[k] = p[i < n - 1 ? i + 1 : i][k] - p[i ? i - 1 : 0][k];
        float l = unit3(d);
        if (l > 0) lean = -(r[i < n - 1 ? i + 1 : i] - r[i ? i - 1 : 0]) / l;
        float s[3] = { fabsf(d[1]) > 0.7f, 0, fabsf(d[1]) <= 0.7f };
        pl_cross(d, s, x); unit3(x);
        pl_cross(d, x, y);
        for (int j = 0; j <= 12; j++) {
            float g = 6.28318f * j / 12, P[3], N[3], w = j / 6.f;
            if (w > 1) w = 2 - w;
            for (int k = 0; k < 3; k++) { float c = x[k] * cosf(g) + y[k] * sinf(g); N[k] = c + d[k] * lean; P[k] = p[i][k] + c * r[i]; }
            unit3(N);
            b[j] = se_v(P, N, tint, 0.42f, uv.u0 + (uv.u1 - uv.u0) * w, uv.v0 + (uv.v1 - uv.v0) * i / (n > 1 ? n - 1 : 1));
        }
        if (i) for (int j = 0; j < 12; j++) se_quad(&a[j], &a[j + 1], &b[j], &b[j + 1]);
        memcpy(a, b, sizeof(a));
    }
}
static void se_frame(const SeUmb *u) {  // pole, knob on the top, ribs below the cloth and the struts that hold them
    static const float kn[9][2] = { { -0.100f, 0 }, { -0.0985f, 0.009f }, { -0.093f, 0.0155f }, { -0.086f, 0.0180f }, { -0.070f, 0.0172f }, { -0.040f, 0.0168f }, { -0.012f, 0.0168f }, { -0.008f, 0.026f }, { 0.012f, 0.026f } };
    float p[13][3], r[13], down = (u->y - u->at[1]) / se_ax[0][1];
    for (int i = 0; i < 9; i++) { se_place(u, kn[i][0], -0.0008f, 0, p[i]); r[i] = kn[i][1]; }
    se_round(p, r, 9, 0.95f);
    for (int i = 0; i < 13; i++) { se_place(u, down * i / 12.f, 0, 0, p[i]); r[i] = 0.0165f; }
    se_round(p, r, 13, 1.0f);
    static const float ru[6][2] = { { 0.330f, 0.0165f }, { 0.332f, 0.030f }, { 0.350f, 0.032f }, { 0.372f, 0.032f }, { 0.388f, 0.026f }, { 0.390f, 0.0165f } };  // the ring that slides on the pole
    for (int i = 0; i < 6; i++) { se_place(u, ru[i][0], 0, 0, p[i]); r[i] = ru[i][1]; }
    se_round(p, r, 6, 0.80f);
    for (int k = 0; k < 6; k++) {
        float c = cosf(k * 1.0472f), s = sinf(k * 1.0472f), d, q, sd[3];
        for (int m = 0; m < 3; m++) sd[m] = se_ax[2][m] * c - se_ax[1][m] * s;
        for (int i = 0; i < 13; i++) { se_rib(0.03f + 0.985f * i / 12.f, &d, &q); se_place(u, d + 0.019f, q * 0.992f * c, q * s, p[i]); }
        se_bar(p, 13, sd, 0.013f, 0.013f, 0.004f, 0.85f, se_slat_uv(k, 0.8f));
        se_rib(0.55f, &d, &q);
        se_place(u, 0.360f, 0.026f * c, 0.026f * s, p[0]); se_place(u, d + 0.024f, q * c, q * s, p[1]);
        se_bar(p, 2, sd, 0.011f, 0.011f, 0.003f, 0.80f, se_slat_uv(k + 8, 0.5f));
    }
}

static int se_ready(void) {
    static int state;  // 0 not tried, 1 ready, -1 not possible
    if (state) return state > 0;
    state = -1;
    double t0 = vk_ms_now();
    PlV *keep = pl_v;
    int kn = pl_n;
    pl_v = malloc(sizeof(PlV) * (SE_MAX + 1));
    if (!pl_v) { pl_v = keep; return 0; }
    pl_n = 0;
    pl_seed = 815;
    se_chair();
    se_seat(&se_bench, 2.124f);
    se_seat(&se_bench, -2.226f);
    for (int i = 0; i < 3; i++) se_frame(&se_umb[i]);
    se_range[1] = pl_n; se_cloth(&se_umb[1], 0, 0, SE_HEM); se_cloth(&se_umb[2], 0, 0, SE_HEM);
    se_range[2] = pl_n; se_hem(&se_umb[1]); se_hem(&se_umb[2]);
    se_range[3] = pl_n; se_cloth(&se_umb[0], 0, 0, SE_HEM);
    se_range[4] = pl_n; se_hem(&se_umb[0]);
    se_range[5] = pl_n;
    se_vb = pl_buffer(pl_v, pl_n);
    free(pl_v);
    log_msg("remaster: chair, benches and umbrellas of %d triangles (%d wood), %.0f ms%s", pl_n / 3, se_range[1] / 3, vk_ms_now() - t0, pl_n > SE_MAX - 7 ? ", FULL" : "");
    pl_v = keep;
    pl_n = kn;
    state = 1;
    return 1;
}
static void se_draw(int from, int to) {
    pl_range(se_vb, se_range[from], (se_range[to] - se_range[from]));
}
