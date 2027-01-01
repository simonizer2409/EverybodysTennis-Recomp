// The remastered look, the rock that stands in the water behind the court of Laguna Beach (included by remaster_geo.inc
// for the part that listens to the game, by remaster.inc for the part that builds and draws).
//
// The game draws it with a few dozen large triangles. They are read once while the game draws them; from them a finer one is
// made that lies on top: rounder, with blocks, ledges and cracks. It only ever grows outwards, so the game's own rock
// stays hidden inside, and it uses the same picture at the same place. The far cliffs are left alone.
#ifndef RC_LISTEN
#define RC_LISTEN
#define RC_TRIS 96
typedef struct { float p[3][3], uv[3][2]; uint32_t c[3]; } RcT;
static RcT rc_t[RC_TRIS];
static int rc_n, rc_state;       // rc_state: 0 listening, 1 ready, -1 not possible
static uint32_t rc_new;          // the queue with the last new triangle
static void rc_listen(int type, int ntri) {
    static const float lo[3] = { -5.f, -5.5f, 54.f }, hi[3] = { 13.f, 7.5f, 74.f };
    if (rc_state || !g_ds.P.tex || !g_ds.P.zwrite || ntri > RC_TRIS) return;
    for (int i = 0; i < ntri; i++) {
        int t[3], in = 1;
        rm_tri_idx(type, i, t);
        for (int k = 0; k < 9; k++) { float x = g_vtx[t[k / 3]].wp[k % 3]; in &= x > lo[k % 3] && x < hi[k % 3]; }
        const float *a = g_vtx[t[0]].wp, *b = g_vtx[t[1]].wp, *c = g_vtx[t[2]].wp;
        if (!in || !memcmp(a, b, 12) || !memcmp(b, c, 12) || !memcmp(a, c, 12)) continue;
        for (int j = 0; j < rc_n && in; j++) {
            int same = 0;
            for (int k = 0; k < 9; k++) for (int q = 0; q < 3; q++) if (k < 3 && fabsf(rc_t[j].p[k][0] - g_vtx[t[q]].wp[0]) + fabsf(rc_t[j].p[k][1] - g_vtx[t[q]].wp[1]) + fabsf(rc_t[j].p[k][2] - g_vtx[t[q]].wp[2]) < 0.004f) { same++; break; }
            if (same == 3) in = 0;
        }
        if (!in || rc_n == RC_TRIS) continue;
        RcT *o = &rc_t[rc_n++];
        for (int k = 0; k < 3; k++) { const Vtx *v = &g_vtx[t[k]]; memcpy(o->p[k], v->wp, 12); o->uv[k][0] = v->u * g_ds.tex.w; o->uv[k][1] = v->v * g_ds.tex.h; o->c[k] = rm_colour(v); }
        rc_new = rm_serial;
    }
}
#else
#define RC_M 30  // parts of an edge
#define RC_PTS ((RC_M + 1) * (RC_M + 2) / 2)
#define RC_ID 0x1723691163e024f3ull
static VkBuffer rc_vb;
static int rc_count, rm_rock;
static float rc_rnd(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
    return (h & 0xFFFF) / 65535.f;
}
static float rc_noise(float x, float y, float z) {
    int a = (int)floorf(x), b = (int)floorf(y), c = (int)floorf(z);
    float r = 0, f[3] = { x - a, y - b, z - c };
    for (int k = 0; k < 3; k++) f[k] = f[k] * f[k] * (3 - 2 * f[k]);
    for (int i = 0; i < 8; i++) r += rc_rnd(a + (i & 1), b + (i >> 1 & 1), c + (i >> 2)) * (i & 1 ? f[0] : 1 - f[0]) * (i & 2 ? f[1] : 1 - f[1]) * (i & 4 ? f[2] : 1 - f[2]);
    return r;
}
static float rc_block(const float *p, float size, float *gap) {  // blocks of stone, each as high as it likes; gap: 0 in the crack between two
    float q[3] = { p[0] / size, p[1] / size * 1.35f, p[2] / size }, d1 = 9, d2 = 9, h = 0;
    int c[3] = { (int)floorf(q[0]), (int)floorf(q[1]), (int)floorf(q[2]) };
    for (int i = 0; i < 27; i++) {
        int x = c[0] + i % 3 - 1, y = c[1] + i / 3 % 3 - 1, z = c[2] + i / 9 - 1;
        float e[3] = { x + rc_rnd(x, y, z) - q[0], y + rc_rnd(x + 91, y, z) - q[1], z + rc_rnd(x, y + 57, z) - q[2] }, d = sqrtf(dot3(e, e));
        if (d < d1) { d2 = d1; d1 = d; h = rc_rnd(x, y, z + 33) + 0.5f * (e[0] * (rc_rnd(x + 5, y, z) - 0.5f) + e[1] * (rc_rnd(x, y + 5, z) - 0.5f) + e[2] * (rc_rnd(x, y, z + 5) - 0.5f)); }  // its top is tilted
        else if (d < d2) d2 = d;
    }
    float g = (d2 - d1) / 0.16f;
    *gap = g > 1 ? 1 : g;
    return h;
}
static float rc_high(const float *p, float *dark) {  // metres outwards
    float w[3], g1, g2;
    for (int k = 0; k < 3; k++) w[k] = p[k] + 0.7f * (rc_noise(p[0] * 0.6f + 7 * k, p[1] * 0.6f, p[2] * 0.6f) - 0.5f);
    float big = rc_block(w, 2.7f, &g1), small_ = rc_block(w, 1.0f, &g2);
    float s = (w[1] + 0.35f * w[0] - 0.2f * w[2]) * 0.62f, ledge = s - floorf(s);  // layers, a little tilted
    ledge = ledge < 0.82f ? ledge / 0.82f : (1 - ledge) / 0.18f;
    *dark = (0.70f + 0.30f * g1) * (0.85f + 0.15f * g2);
    return 0.08f + 0.40f * big * g1 + 0.12f * small_ * g2 + 0.13f * ledge + 0.20f * rc_noise(p[0] * 0.3f, p[1] * 0.3f, p[2] * 0.3f);
}
static int rc_ready(void) {
    if (rc_state) return rc_state > 0;
    if (rc_n < 12 || rm_serial - rc_new < 60) return 0;
    double t0 = vk_ms_now();
    int nv = rc_n * RC_PTS, *up = malloc(sizeof(int) * nv), *head = malloc(sizeof(int) * 65536), *next = malloc(sizeof(int) * nv);
    typedef struct { float p[3], n[3], uv[2], c[3], dark; } P;
    P *v = calloc(nv, sizeof(P));
    PlV *keep = pl_v;
    int kn = pl_n, total = rc_n * RC_M * RC_M * 3;
    pl_v = malloc(sizeof(PlV) * (total + 3));
    rc_state = -1;
    if (up && head && next && v && pl_v) {
        float mid[3] = { 0, 0, 0 };
        static float cn[RC_TRIS][3][3];
        for (int i = 0; i < rc_n; i++) for (int k = 0; k < 9; k++) mid[k % 3] += rc_t[i].p[k / 3][k % 3] / (3.f * rc_n);
        mid[1] += 1.0f;
        for (int i = 0; i < rc_n; i++) for (int k = 0; k < 3; k++) {  // the normals of its corners, from all faces around them
            float n[3] = { 0, 0, 0 };
            for (int j = 0; j < rc_n; j++) for (int q = 0; q < 3; q++) {
                const float *a = rc_t[j].p[q], *b = rc_t[j].p[(q + 1) % 3], *c = rc_t[j].p[(q + 2) % 3], *o = rc_t[i].p[k];
                if (fabsf(a[0] - o[0]) + fabsf(a[1] - o[1]) + fabsf(a[2] - o[2]) > 0.004f) continue;
                float x[3], y[3], f[3], out = 0;
                for (int m = 0; m < 3; m++) { x[m] = b[m] - a[m]; y[m] = c[m] - a[m]; }
                pl_cross(x, y, f);
                for (int m = 0; m < 3; m++) out += f[m] * ((a[m] + b[m] + c[m]) / 3 - mid[m]);
                for (int m = 0; m < 3; m++) n[m] += out < 0 ? -f[m] : f[m];
            }
            unit3(n);
            memcpy(cn[i][k], n, 12);
        }
        for (int i = 0, at = 0; i < rc_n; i++) {
            const RcT *t = &rc_t[i];
            for (int a = 0; a <= RC_M; a++) for (int b = 0; b <= a; b++, at++) {
                float w[3] = { 1 - (float)a / RC_M, (float)(a - b) / RC_M, (float)b / RC_M }, p[3] = { 0, 0, 0 }, r[3] = { 0, 0, 0 }, d[3], o = 0;
                P *z = &v[at];
                for (int k = 0; k < 3; k++) for (int m = 0; m < 3; m++) { p[m] += w[k] * t->p[k][m]; z->c[m] += w[k] * (t->c[k] >> 8 * m & 255) / 255.f; if (m < 2) z->uv[m] += w[k] * t->uv[k][m]; }
                for (int k = 0; k < 3; k++) {  // arched: pulled towards the planes at the three corners
                    float e = 0;
                    for (int m = 0; m < 3; m++) e += (p[m] - t->p[k][m]) * cn[i][k][m];
                    for (int m = 0; m < 3; m++) r[m] -= 0.55f * w[k] * e * cn[i][k][m];
                }
                for (int m = 0; m < 3; m++) d[m] = p[m] - mid[m];
                d[1] *= 0.7f;
                unit3(d);
                for (int m = 0; m < 3; m++) o += r[m] * d[m];
                if (o < 0) o = 0;
                float h = o + rc_high(p, &z->dark);
                for (int m = 0; m < 3; m++) z->p[m] = p[m] + d[m] * h;
            }
        }
        for (int i = 0; i < 65536; i++) head[i] = -1;
        for (int i = 0; i < nv; i++) {  // corners at one place share their normal
            const float *p = v[i].p;
            int h = (int)(((uint32_t)(int)floorf(p[0] * 20) * 73856093u ^ (uint32_t)(int)floorf(p[2] * 20) * 83492791u) >> 4 & 65535), j;
            for (j = head[h]; j >= 0; j = next[j]) if (fabsf(v[j].p[0] - p[0]) + fabsf(v[j].p[1] - p[1]) + fabsf(v[j].p[2] - p[2]) < 0.004f) break;
            up[i] = j < 0 ? i : j;
            if (j < 0) { next[i] = head[h]; head[h] = i; }
        }
        pl_n = 0;
        for (int pass = 0; pass < 2; pass++) for (int i = 0; i < rc_n; i++) for (int a = 0; a < RC_M; a++) for (int b = 0; b <= a; b++) for (int s = 0; s < 1 + (b < a); s++) {
            int q0 = i * RC_PTS + a * (a + 1) / 2 + b, q1 = i * RC_PTS + (a + 1) * (a + 2) / 2 + b;
            int c[3] = { q0, s ? q1 + 1 : q1, s ? q0 + 1 : q1 + 1 };
            float x[3], y[3], f[3], o = 0;
            for (int m = 0; m < 3; m++) { x[m] = v[c[1]].p[m] - v[c[0]].p[m]; y[m] = v[c[2]].p[m] - v[c[0]].p[m]; }
            pl_cross(x, y, f);
            for (int m = 0; m < 3; m++) o += f[m] * (v[c[0]].p[m] - mid[m]);
            for (int m = 0; m < 3; m++) if (o < 0) f[m] = -f[m];
            if (!pass) { for (int k = 0; k < 9; k++) v[up[c[k / 3]]].n[k % 3] += f[k % 3]; continue; }
            unit3(f);
            for (int k = 0; k < 3; k++) {
                const P *z = &v[c[k]];
                float n[3], e[3], wet = (z->p[1] - 0.75f + 0.5f * rc_noise(z->p[0], 0, z->p[2])) * 2.5f;  // dark where the waves reach
                memcpy(n, v[up[c[k]]].n, 12);
                unit3(n);
                for (int m = 0; m < 3; m++) n[m] = 0.75f * n[m] + 0.25f * f[m];
                unit3(n);
                wet = 1 - 0.35f * (wet < 0 ? 0 : wet > 1 ? 1 : wet);
                for (int m = 0; m < 3; m++) e[m] = z->c[m] * z->dark * wet * 1.18f;
                pl_v[pl_n++] = cl_v(z->p, n, e, 0, z->uv[0], z->uv[1], 0, 0);
            }
        }
        rc_count = pl_n;
        rc_vb = pl_buffer(pl_v, pl_n);
        rc_state = 1;
        log_msg("remaster: rock in the water, %d triangles of the game, now %d, %.0f ms", rc_n, rc_count / 3, vk_ms_now() - t0);
    }
    free(up); free(head); free(next); free(v); free(pl_v);
    pl_v = keep; pl_n = kn;
    return rc_state > 0;
}
static void rc_draw(void) {
    pl_range(rc_vb, 0, rc_count);
}
#endif
