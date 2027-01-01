// The remastered look, crowns of the palms on Laguna Beach (included by remaster.inc).
//
// The game's crowns are flat pictures of leaves. Here every frond is grown: a rib that bends under its weight and
// some eighty narrow leaflets, dense and glossy, moving in the wind. The trunks stay the game's. y points DOWN.

#define PA_MAX 1200000
static VkBuffer pa_vb;
static int pa_n;

typedef struct { float x, y, z, r, turn; int n, dry; } PaCrown;
static const PaCrown pa_crowns[] = {
    { 7.68f, -7.62f, -1.42f, 3.10f, 0.4f, 30, 7 }, { -35.70f, -7.95f, -57.80f, 4.5f, 1.1f, 24, 6 }, { -32.05f, -12.60f, -5.20f, 4.3f, 2.0f, 24, 6 },
    { -31.45f, -7.20f, -3.20f, 4.6f, 0.2f, 24, 6 }, { -15.95f, -15.50f, 85.60f, 4.1f, 2.7f, 22, 6 },
};
static void pa_quad(const PlV *a, const PlV *b, const PlV *c, const PlV *d) {
    if (pl_n + 6 > PA_MAX) return;
    PlV *o = pl_v + pl_n;
    o[0] = *a; o[1] = *b; o[2] = *c; o[3] = *c; o[4] = *b; o[5] = *d;
    pl_n += 6;
}
static void pa_frond(const PaCrown *w, float yaw, float rise, float len, float droop, const float *col, float dry) {
    enum { N = 22 };
    float p[N + 1][3], t[N + 1][3], ph = pl_in(0, 6.28f), roll = pl_in(-0.25f, 0.25f), swing = pl_in(-0.25f, 0.25f), light = pl_in(0.85f, 1.15f);
    float a = rise, y = yaw;
    p[0][0] = w->x + cosf(yaw) * 0.10f; p[0][1] = w->y + pl_in(-0.12f, 0.10f); p[0][2] = w->z + sinf(yaw) * 0.10f;
    for (int i = 0; i <= N; i++) {  // the rib: bends down more and more, to the side a little
        float s = (float)i / N;
        t[i][0] = cosf(a) * cosf(y); t[i][1] = -sinf(a); t[i][2] = cosf(a) * sinf(y);
        if (i < N) for (int k = 0; k < 3; k++) p[i + 1][k] = p[i][k] + t[i][k] * len / N;
        a -= droop / N * (0.35f + 1.3f * s);
        if (a < -1.45f) a = -1.45f;
        y += swing / N;
    }
    #define SWAY(s) (0.02f + 0.20f * (s) * (s))
    float side[N + 1][3], up[N + 1][3];
    for (int i = 0; i <= N; i++) {
        float s = (float)i / N, flat[3] = { -sinf(y), 0, cosf(y) }, u[3], r = roll * s * 2;
        pl_cross(flat, t[i], u); unit3(u);
        if (u[1] > 0) for (int k = 0; k < 3; k++) u[k] = -u[k];
        for (int k = 0; k < 3; k++) { side[i][k] = flat[k] * cosf(r) + u[k] * sinf(r); up[i][k] = u[k] * cosf(r) - flat[k] * sinf(r); }
    }
    const float rib[3] = { 0.42f + 0.10f * dry, 0.40f, 0.14f };
    PlV q[2][4];
    for (int i = 0; i <= N; i++) {
        float s = (float)i / N, r = 0.030f * (1 - s) + 0.005f;
        for (int j = 0; j < 4; j++) {
            float g = 6.28318f * j / 3, P[3], M[3];
            for (int k = 0; k < 3; k++) { M[k] = side[i][k] * cosf(g) + up[i][k] * sinf(g); P[k] = p[i][k] + M[k] * r; }
            q[i & 1][j] = cl_v(P, M, rib, 0.1f, 0, -1, SWAY(s), ph);
        }
        if (i) for (int j = 0; j < 3; j++) pa_quad(&q[~i & 1][j], &q[~i & 1][j + 1], &q[i & 1][j], &q[i & 1][j + 1]);
    }
    int pairs = dry > 0 ? 28 : 52;
    for (int i = 0; i < pairs * 2 + 1; i++) {
        float s = 0.10f + 0.90f * powf((float)(i >> 1) / pairs, 0.95f), f = s * N, sd = i & 1 ? 1.f : -1.f;
        if (i == pairs * 2) { s = 1; f = N; sd = 0; }
        int b = (int)f; if (b >= N) b = N - 1;
        f -= b;
        float full = powf(sinf(3.1416f * powf(0.06f + 0.86f * s, 0.80f)), 0.65f), l = len * 0.255f * (0.22f + 0.78f * full) * pl_in(0.88f, 1.08f), wd = (0.0105f + 0.0125f * full) * len / 3.4f * (dry > 0 ? 0.8f : 1.f);
        float fw = 0.55f + 0.95f * s + pl_in(-0.08f, 0.08f), lift = (dry > 0 ? -0.5f : 0.22f) + pl_in(-0.12f, 0.12f), P[3], D[3], U[3], W[3];
        for (int k = 0; k < 3; k++) {
            P[k] = p[b][k] + (p[b + 1][k] - p[b][k]) * f;
            D[k] = side[b][k] * sd + t[b][k] * fw + up[b][k] * lift * (sd != 0);
            U[k] = up[b][k];
        }
        unit3(D);
        float tone = light * pl_in(0.82f, 1.16f), c[3];
        for (int k = 0; k < 3; k++) c[k] = col[k] * tone;
        c[0] *= 1 + 0.25f * s;
        PlV e[4][2];
        for (int j = 0; j < 4; j++) {
            float g = j / 3.f, hw = wd * (j == 0 ? 0.55f : j == 1 ? 1.f : j == 2 ? 0.72f : 0.04f), Q[3], T[3];
            for (int k = 0; k < 3; k++) { Q[k] = P[k] + D[k] * l * g; T[k] = D[k]; }
            Q[1] += l * (dry > 0 ? 0.55f : 0.30f) * g * g; T[1] += (dry > 0 ? 1.1f : 0.60f) * g;
            pl_cross(T, U, W); unit3(W);
            for (int m = 0; m < 2; m++) {
                float R[3], M[3];
                for (int k = 0; k < 3; k++) { R[k] = Q[k] + W[k] * (m ? hw : -hw); M[k] = U[k] + W[k] * (m ? 0.35f : -0.35f); }
                unit3(M);
                e[j][m] = cl_v(R, M, c, dry > 0 ? 0.35f : 0.80f, m ? 1.f : -1.f, -1, SWAY(s) + 0.035f * g, ph + g);
            }
            if (j) pa_quad(&e[j - 1][0], &e[j - 1][1], &e[j][0], &e[j][1]);
        }
    }
    #undef SWAY
}
static void pa_grow(const PaCrown *w) {
    static const float old_[3] = { 0.27f, 0.44f, 0.075f }, young[3] = { 0.44f, 0.60f, 0.105f }, dead[3] = { 0.56f, 0.39f, 0.18f };
    for (int i = 0; i < w->n; i++) {  // the inner ones are young and stand up, the outer ones hang
        float g = (float)i / (w->n - 1), c[3];
        for (int k = 0; k < 3; k++) c[k] = young[k] + (old_[k] - young[k]) * g;
        pa_frond(w, w->turn + i * 2.39996f + pl_in(-0.12f, 0.12f), 1.12f - 1.42f * powf(g, 0.85f) + pl_in(-0.08f, 0.08f), w->r * (1.02f + 0.18f * sinf(3.1416f * g)) * pl_in(0.92f, 1.06f), 1.35f + 0.35f * (1 - g) + pl_in(-0.12f, 0.12f), c, 0);
    }
    for (int i = 0; i < w->dry; i++) pa_frond(w, w->turn + 0.5f + i * 6.28318f / w->dry + pl_in(-0.3f, 0.3f), -0.75f + pl_in(-0.2f, 0.2f), w->r * pl_in(0.45f, 0.62f), 0.9f, dead, 1);
    // the heart of the crown: brown fibres where the fronds begin
    static const float brown[3] = { 0.27f, 0.18f, 0.095f };
    PlV q[2][13];
    float r = 0.052f * w->r;
    for (int j = 0; j <= 8; j++) {
        float a = 3.14159f * j / 8;
        for (int i = 0; i < 13; i++) {
            float e = 6.28318f * i / 12, n[3] = { sinf(a) * cosf(e), -cosf(a), sinf(a) * sinf(e) }, p[3];
            for (int k = 0; k < 3; k++) p[k] = (&w->x)[k] + n[k] * r * (k == 1 ? 1.9f : 1.f) * (1 + 0.10f * sinf(e * 5 + j));
            q[j & 1][i] = cl_v(p, n, brown, 0, 0, -3, 0, 0);
        }
        if (j) for (int i = 0; i < 12; i++) pa_quad(&q[~j & 1][i], &q[~j & 1][i + 1], &q[j & 1][i], &q[j & 1][i + 1]);
    }
}
static int pa_ready(void) {
    static int state;  // 0 not tried, 1 ready, -1 not possible
    if (state) return state > 0;
    state = -1;
    double t0 = vk_ms_now();
    PlV *keep = pl_v;
    int kn = pl_n;
    pl_v = malloc(sizeof(PlV) * (PA_MAX + 1));
    if (!pl_v) { pl_v = keep; return 0; }
    pl_n = 0;
    pl_seed = 99;
    for (int i = 0; i < (int)(sizeof(pa_crowns) / sizeof(pa_crowns[0])); i++) pa_grow(&pa_crowns[i]);
    pa_n = pl_n;
    pa_vb = pl_buffer(pl_v, pl_n);
    free(pl_v);
    log_msg("remaster: palms of %d triangles, %.0f ms%s", pl_n / 3, vk_ms_now() - t0, pl_n > PA_MAX - 7 ? ", FULL" : "");
    pl_v = keep;
    pl_n = kn;
    state = 1;
    return 1;
}
static void pa_draw(void) {
    pl_range(pa_vb, 0, pa_n);
}
