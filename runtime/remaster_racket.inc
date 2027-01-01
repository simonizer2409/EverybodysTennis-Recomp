// The remastered look, the racket (included by remaster_round.inc): its shape.
//
// The game's racket is a ring of fourteen three-sided pieces, a four-sided stick and a flat picture of strings. Here it has a
// hollow-looking frame that runs in one curve, two arms that grow out of the grip, a wrapped grip with a butt cap, and
// strings that pass over and under each other. It takes the place of the game's one, at its size, moved by its matrix; what
// is painted where (red, grey sides, dashes along the rim, dark grip, sign on the strings) stays. Its pictures:
// remaster_racket2.inc. Centimetres in the space of the racket: z along it, y through the strings.

#define RK_LOOP 192
#define RK_X 0.39f   // its middle
#define RK_Y -0.15f
enum { RK_FRAME = 1, RK_GRIP, RK_STRINGS };
static float rk_loop[RK_LOOP + 1][4], rk_len;  // middle of the frame: x, z, outwards x, z; its length
static int rk_ready;  // the pictures are there
static uint64_t rm_tex_id(const DS *st);
static uint64_t rm_tex_id_of(const DS *st);

static void rk_spline(const float (*p)[2], int n, float t, int closed, float *o) {
    int i = (int)t;
    if (!closed && i > n - 2) i = n - 2;
    float f = t - i;
    const float *q[4];
    for (int k = 0; k < 4; k++) { int j = i - 1 + k; q[k] = p[closed ? (j + n) % n : j < 0 ? 0 : j > n - 1 ? n - 1 : j]; }
    for (int k = 0; k < 2; k++) o[k] = 0.5f * (2 * q[1][k] + (q[2][k] - q[0][k]) * f + (2 * q[0][k] - 5 * q[1][k] + 4 * q[2][k] - q[3][k]) * f * f + (3 * q[1][k] - q[0][k] - 3 * q[2][k] + q[3][k]) * f * f * f);
}
static void rk_curve(void) {  // the head: the outer corners of the game's racket, joined by one smooth line, in even steps
    static const float p[14][2] = { { 0, 57.4f }, { 8.3f, 58.9f }, { 15.2f, 63.3f }, { 20.1f, 72.7f }, { 22.2f, 84.8f }, { 19.5f, 96.7f }, { 11.8f, 105.8f },
        { 0, 108.9f }, { -11.8f, 105.8f }, { -19.5f, 96.7f }, { -22.2f, 84.8f }, { -20.1f, 72.7f }, { -15.2f, 63.3f }, { -8.3f, 58.9f } };
    static float q[2801][2], at[2801];
    for (int i = 0; i <= 2800; i++) {
        rk_spline(p, 14, (i % 2800) / 200.f, 1, q[i]);
        at[i] = i ? at[i - 1] + hypotf(q[i][0] - q[i - 1][0], q[i][1] - q[i - 1][1]) : 0;
    }
    rk_len = at[2800];
    for (int i = 0, j = 0; i <= RK_LOOP; i++) {
        float want = rk_len * i / RK_LOOP;
        while (j < 2799 && at[j + 1] < want) j++;
        float f = (want - at[j]) / (at[j + 1] - at[j]);
        int a = (j + 2780) % 2800, b = (j + 21) % 2800;
        float tx = q[b][0] - q[a][0], tz = q[b][1] - q[a][1], l = hypotf(tx, tz);
        rk_loop[i][2] = tz / l; rk_loop[i][3] = -tx / l;
        for (int k = 0; k < 2; k++) rk_loop[i][k] = q[j][k] + (q[j + 1][k] - q[j][k]) * f - rk_loop[i][2 + k] * 1.55f;
    }
}

static int rk_which(int type, int ntri, const VtxFmt *f) {  // is it a part of the racket?
    if (!rk_ready || !g_ds.P.tex || strchr(rm_opt(), 'k')) return 0;
    int w = g_ds.tex.w, h = g_ds.tex.h;
    if (!((w == 64 && h == 64) || (w == 16 && h == 32) || (w == 128 && h == 128)) || !rb_racket(type, ntri, f)) return 0;
    uint64_t id = rm_tex_id_of(&g_ds);
    return id == 0x51ed7871f34d002dull ? RK_FRAME : id == 0x15665b0efe292946ull ? RK_GRIP : id == 0xb578544084d75e84ull ? RK_STRINGS : 0;
}

typedef struct { float p[3], n[3], uv[2]; } RkV;
static struct { float dir[3][3], clip[4][4]; Vtx like; int shadow; } rk_c;  // the matrices of the racket being built
static void rk_vtx(const RkV *a, Vtx *o) {
    const float *W = g_ge.world;
    *o = rk_c.like;
    for (int k = 0; k < 3; k++) {
        o->wp[k] = a->p[0] * W[k] + a->p[1] * W[3 + k] + a->p[2] * W[6 + k] + W[9 + k];
        o->wn[k] = a->n[0] * rk_c.dir[0][k] + a->n[1] * rk_c.dir[1][k] + a->n[2] * rk_c.dir[2][k];
    }
    unit3(o->wn);
    float *c = &o->x;
    for (int q = 0; q < 4; q++) c[q] = o->wp[0] * rk_c.clip[q][0] + o->wp[1] * rk_c.clip[q][1] + o->wp[2] * rk_c.clip[q][2] + rk_c.clip[q][3];
    o->u = a->uv[0]; o->v = a->uv[1];
}
static void rk_tri(const Vtx *a, const Vtx *b, const Vtx *c) {
    const Vtx *v[3] = { a, b, c };
    if (rk_c.shadow) {
        for (int k = 0; k < 3; k++) {
            CastV *o = &g_cast[g_ncast++];
            memcpy(o->w, v[k]->wp, 12);
            o->uv[0] = v[k]->u; o->uv[1] = v[k]->v; o->col = rm_colour(v[k]);
        }
        return;
    }
    int back = 1;  // what looks away from the eye is hidden by the rest
    for (int k = 0; k < 3; k++) { float e[3] = { rb_eye[0] - v[k]->wp[0], rb_eye[1] - v[k]->wp[1], rb_eye[2] - v[k]->wp[2] }; if (dot3(e, v[k]->wn) > -0.02f) back = 0; }
    if (back || rb_n >= RB_MAX) return;
    RbT *t = &rb_t[rb_n++];
    for (int k = 0; k < 3; k++) { t->v[k] = *v[k]; memcpy(t->n[k], v[k]->wn, 12); memcpy(t->f, v[k]->wn, 12); }
    t->nrm = 1; t->mark = 0;
}
static void rk_strip(const Vtx *a, const Vtx *b, int n) { for (int i = 0; i < n; i++) { rk_tri(&a[i], &b[i], &a[i + 1]); rk_tri(&a[i + 1], &b[i], &b[i + 1]); } }

// a ring around the frame at c, outwards o: a box with round corners, a channel inside for the strings, a guard outside
#define RK_M 28
static void rk_ring(const float *c, const float *o, float ra, float ry, float guard, float v, int m, Vtx *r) {
    for (int j = 0; j <= m; j++) {
        float g = 6.2831853f * j / m, cs = cosf(g), sn = sinf(g), e = 2 / 2.7f;
        float x = ra * copysignf(powf(fabsf(cs), e), cs), y = ry * copysignf(powf(fabsf(sn), e), sn);
        float nx = copysignf(powf(fabsf(cs), 2 - e), cs) / ra, ny = copysignf(powf(fabsf(sn), 2 - e), sn) / ry;
        float k = y / (0.42f * ry), dent = 0.34f * expf(-k * k);
        if (cs < 0) { x += guard * dent; ny -= guard * nx * dent * -2 * k / (0.42f * ry) * 0.8f; }
        else { float b = fabsf(y) / ry; x += guard * 0.20f * (b < 0.46f ? 1 : b > 0.62f ? 0 : (0.62f - b) / 0.16f); }
        RkV q = { { RK_X + c[0] + o[0] * x, RK_Y + y, c[1] + o[1] * x }, { o[0] * nx, ny, o[1] * nx }, { (float)j / m, v } };
        rk_vtx(&q, &r[j]);
    }
}
static const float rk_arm[7][2] = { { 1.50f, 35.6f }, { 1.62f, 39.0f }, { 2.70f, 43.6f }, { 5.05f, 49.4f }, { 8.90f, 55.8f }, { 13.0f, 61.6f }, { 15.9f, 66.6f } };
static void rk_frame(int n, int m) {
    static Vtx r[2][RK_M + 1];
    for (int i = 0; i <= n; i++) {
        const float *l = rk_loop[i * RK_LOOP / n];
        float tip = (l[1] - 60) / 48;  // a little thinner towards the tip
        rk_ring(l, l + 2, 1.50f, 2.95f - 0.45f * tip * tip, 1, 0.75f * i / n, m, r[i & 1]);
        if (i) rk_strip(r[~i & 1], r[i & 1], m);
    }
    int k = n / 5;
    for (int s = -1; s < 2; s += 2) for (int i = 0; i <= k; i++) {
        float t = (float)i / k, a[2], b[2], c[2], o[2];
        rk_spline(rk_arm, 7, t * 6, 0, c);
        rk_spline(rk_arm, 7, t < 0.01f ? 0 : t * 6 - 0.05f, 0, a);
        rk_spline(rk_arm, 7, t > 0.99f ? 6 : t * 6 + 0.05f, 0, b);
        float x = b[0] - a[0], z = b[1] - a[1], d = hypotf(x, z);
        o[0] = z / d * s; o[1] = -x / d;
        c[0] *= s;
        rk_ring(c, o, 1.80f - 0.15f * sinf(t * 3.1416f), 2.98f, 0, 0.77f + 0.23f * t, m, r[i & 1]);
        if (i) rk_strip(r[~i & 1], r[i & 1], m);
    }
}
static void rk_grip(int m, int fine) {
    // height, radius: cap, flare, grip, rubber collar
    static const float p[][2] = { { -1.05f, 0.01f }, { -1.0f, 2.2f }, { -0.72f, 3.45f }, { -0.1f, 3.92f }, { 1.4f, 3.95f }, { 3.0f, 3.62f }, { 5.0f, 3.38f }, { 9, 3.30f }, { 16, 3.26f }, { 24, 3.22f },
        { 33.2f, 3.18f }, { 33.5f, 3.42f }, { 33.9f, 3.56f }, { 36.6f, 3.52f }, { 37.1f, 3.30f }, { 37.35f, 2.6f }, { 37.4f, 0.01f } };
    enum { P = sizeof(p) / sizeof(p[0]) };
    static Vtx r[2][RK_M + 1];
    int at = 0;
    for (int i = 0; i < P; i++) {
        if (!fine && i > 5 && i < 10) continue;
        const float *a = p[i ? i - 1 : 0], *b = p[i < P - 1 ? i + 1 : i];
        float dz = b[0] - a[0], dr = b[1] - a[1], l = hypotf(dz, dr), v = i < 2 ? 0.05f * p[i][1] / 3.45f : 0.05f + 0.95f * (p[i][0] + 0.72f) / 38.12f;
        if (i == 0 || i == P - 1) { dz = 0; dr = i ? -1 : 1; l = 1; }
        for (int j = 0; j <= m; j++) {
            float g = 6.2831853f * j / m, w = fmodf(g + 0.3927f, 0.7854f) - 0.3927f, k = i > 1 && i < 11 ? 0.965f / cosf(w) : 1, oct = k > 1.015f ? 1.015f : k;  // eight sides with round edges
            float skew = i > 1 && i < 11 ? w * 0.55f : 0, h = g - skew;
            RkV q = { { RK_X + cosf(g) * p[i][1] * oct, RK_Y + sinf(g) * p[i][1] * oct, p[i][0] }, { cosf(h) * dz / l, sinf(h) * dz / l, -dr / l }, { (float)j / m, v } };
            rk_vtx(&q, &r[at & 1][j]);
        }
        if (at++) rk_strip(r[at & 1], r[~at & 1], m);
    }
}
static void rk_strings(void) {
    Vtx v[4];
    const float *W = g_ge.world;
    float side = 0;
    for (int k = 0; k < 3; k++) side += (rb_eye[k] - W[9 + k] - W[6 + k] * 80) * W[3 + k];
    for (int i = 0; i < 4; i++) {
        float u = (float)(i & 1), w = (float)(i >> 1);
        RkV q = { { RK_X + (0.5f - u) * 48, RK_Y, 112 - 58 * w }, { 0, side < 0 ? -1.f : 1.f, 0 }, { u, w } };
        rk_vtx(&q, &v[i]);
    }
    rk_tri(&v[0], &v[1], &v[2]); rk_tri(&v[2], &v[1], &v[3]);
}
static void rk_matrix(void) {
    const float *V = rb_view, *m = rb_proj;
    for (int q = 0; q < 4; q++) {
        for (int k = 0; k < 3; k++) rk_c.clip[q][k] = V[k * 3] * m[q] + V[k * 3 + 1] * m[4 + q] + V[k * 3 + 2] * m[8 + q];
        rk_c.clip[q][3] = V[9] * m[q] + V[10] * m[4 + q] + V[11] * m[8 + q] + m[12 + q];
    }
}
static void rk_build(int part) {
    const float *W = g_ge.world, *m = rb_proj;
    for (int r = 0; r < 3; r++) { memcpy(rk_c.dir[r], W + r * 3, 12); unit3(rk_c.dir[r]); }
    rk_matrix();
    rk_c.like = g_vtx[0];
    float c[3], w = rk_c.clip[3][3], px;  // how long it is on the screen
    for (int k = 0; k < 3; k++) { c[k] = W[9 + k] + 60 * W[6 + k]; w += c[k] * rk_c.clip[3][k]; }
    px = 1.1f * fabsf(m[0]) * 240 * gpu_res() / (w < 0.3f ? 0.3f : w);
    int fine = px > 900 ? 2 : px > 260;
    for (int s = 0; s < 2; s++) {
        rk_c.shadow = s;
        CastG *g = NULL;
        if (s && !(g = rm_cast_group(5000))) break;
        if (part == RK_FRAME) rk_frame(s ? 32 : fine == 2 ? 96 : fine ? 64 : 32, s ? 8 : fine == 2 ? 28 : fine ? 20 : 12);
        else if (part == RK_GRIP) rk_grip(s ? 8 : fine ? 24 : 12, fine && !s);
        else rk_strings();
        if (g) g->count = g_ncast - g->first;
    }
}
