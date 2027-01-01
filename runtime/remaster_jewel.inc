// The remastered look, what is only painted on Amorette's other two costumes and becomes bodies of its own (included by
// remaster_round.inc): roses with single petals on the hem and in her hair, the necklaces link by link, the pendant with a
// cut stone, the red bow of the maid as a cord. Every piece looks up in each picture where its place in her texture lies on
// her just then, so it moves with her. Places as in remaster_costume.inc: 256ths of the body, 128ths of the small pictures.

typedef struct { Vtx v; float du[3], dv[3]; int b; } KjAt;  // du, dv: the way of the picture there, metres per unit
static int kj_at(int tex, float u, float v, const float *near_, KjAt *o, int max) {  // near_: only the one nearest to it
    const KoTex *X = &ko_tex[tex];
    int n = 0;
    float best = 0.05f * 0.05f, N = (float)X->size;
    for (int b = 0; b < rb_nb; b++) if (rb_b[b].ko == 1 + tex) for (int i = rb_b[b].first; i < rb_b[b].first + rb_b[b].count; i++) {
        const RbT *t = &rb_t[i];
        float ax = t->v[0].u * N, ay = t->v[0].v * N, bx = t->v[1].u * N - ax, by = t->v[1].v * N - ay, cx = t->v[2].u * N - ax, cy = t->v[2].v * N - ay, a = bx * cy - cx * by;
        if (fabsf(a) < 1e-2f) continue;
        float p = ((u - ax) * cy - (v - ay) * cx) / a, q = ((v - ay) * bx - (u - ax) * by) / a, g[3];
        if (p < -0.004f || q < -0.004f || p + q > 1.004f) continue;
        KjAt k;
        for (int c = 0; c < (int)(sizeof(Vtx) / sizeof(float)); c++) ((float *)&k.v)[c] = ((const float *)&t->v[0])[c] * (1 - p - q) + ((const float *)&t->v[1])[c] * p + ((const float *)&t->v[2])[c] * q;
        rb_arch(t, 1 - p - q, p, q, g);
        for (int c = 0; c < 3; c++) k.v.wn[c] = t->n[0][c] * (1 - p - q) + t->n[1][c] * p + t->n[2][c] * q;
        if (unit3(k.v.wn) <= 0) continue;
        float h = t->zone && KO_FOLDS(&X->z[t->zone - 1]) ? ko_h(X, &X->z[t->zone - 1], u, v) : 0;
        for (int c = 0; c < 3; c++) {
            float e = t->v[1].wp[c] - t->v[0].wp[c], f = t->v[2].wp[c] - t->v[0].wp[c];
            k.v.wp[c] += g[c] + k.v.wn[c] * h;
            k.du[c] = (e * cy - f * by) / a; k.dv[c] = (f * bx - e * cx) / a;
        }
        k.b = b;
        if (near_) { float d = am_dist2(near_, k.v.wp); if (d < best) { best = d; o[0] = k; n = 1; } continue; }
        int old = 0;
        for (int j = 0; j < n; j++) old |= am_dist2(o[j].v.wp, k.v.wp) < 0.006f * 0.006f;
        if (!old && n < max) o[n++] = k;
    }
    return n;
}
static void kj_use(const KjAt *k, int mat) {
    g_ds = rb_b[k->b].ds;
    rb_clut_use(rb_clut[rb_b[k->b].clut], rb_clut_of[rb_b[k->b].clut]);
    am_like = k->v;
    g_rm_nrm = 1 + mat;
}
static void kj_vtx(const float *p, const float *n, float u, float v, float tone, Vtx *o) { am_vtx(p, n, u, v, o); for (int k = 0; k < 3; k++) { o->base[k] *= tone; (&o->r)[k] *= tone; } }
static void kj_quad(const Vtx *a, const Vtx *b, const Vtx *c, const Vtx *d, int both) {  // a b / c d
    am_face(a, b, c); am_face(c, b, d);
    if (!both) return;
    Vtx q[4] = { *a, *b, *c, *d };
    for (int i = 0; i < 4; i++) for (int k = 0; k < 3; k++) q[i].wn[k] = -q[i].wn[k];
    am_face(&q[0], &q[1], &q[2]); am_face(&q[2], &q[1], &q[3]);
}

// ---- roses

typedef struct { float u0, u1, v0, v1, tone; } KjCloth;  // where in the picture the petals take their cloth from
static void kj_rose(const float *c, const float *n, const float *x, float R, float flat, float deep, const KjCloth *K, int fine) {
    // how many, reach at the foot and at the rim, height at the foot and at the rim, how far the rim curls out and down, half the width
    static const float la[5][8] = { { 5, 0.04f, 0.98f, -1, 0.30f, 0.12f, 0.14f, 0.86f }, { 5, 0.10f, 0.76f, 0, 0.50f, 0.09f, 0.10f, 0.84f }, { 4, 0.08f, 0.54f, 0, 0.66f, 0.06f, 0.06f, 1.00f }, { 3, 0.06f, 0.35f, 0.1f, 0.76f, 0.03f, 0.03f, 1.25f }, { 2, 0.02f, 0.17f, 0.2f, 0.80f, 0, 0, 1.75f } };
    enum { I = 7, J = 8 };
    int ni = fine > 1 ? I : 5, nj = fine > 1 ? J : 6;
    float y[3];
    am_cross(n, x, y);
    for (int l = 0; l < 5; l++) for (int m = 0; m < (int)la[l][0]; m++) {
        static float p[I + 1][J + 1][3];
        static Vtx o[I + 1][J + 1];
        float a0 = 6.2831853f * (m + 0.37f * l) / la[l][0] + 1.3f * l, z0 = la[l][3] < 0 ? -deep : la[l][3], size = 1 + 0.06f * sinf(m * 2.4f + l * 1.7f);
        for (int i = 0; i <= ni; i++) for (int j = 0; j <= nj; j++) {
            float t = (float)i / ni, s = 2.f * j / nj - 1, w = la[l][7] * (0.62f + 0.38f * sinf(1.5708f * t)), r, z, q = t > 0.70f ? (t - 0.70f) / 0.30f : 0;
            r = la[l][1] + (la[l][2] * size - la[l][1]) * powf(t, 0.72f) + la[l][5] * q * q;
            z = z0 + (la[l][4] - z0) * powf(t, deep > 0 && !l ? 0.9f : 1.25f) - la[l][6] * q * q;
            r *= 1 - 0.09f * s * s; r += 0.055f * s * t;
            z -= 0.13f * s * s * s * s * t * (la[l][4] - z0) - 0.03f * (1 - fabsf(s)) * q;
            float a = a0 + s * w, cs = cosf(a) * r * R, sn = sinf(a) * r * R;
            for (int k = 0; k < 3; k++) p[i][j][k] = c[k] + x[k] * cs + y[k] * sn + n[k] * z * R * flat;
        }
        for (int i = 0; i <= ni; i++) for (int j = 0; j <= nj; j++) {
            float e[3], f[3], g[3], t = (float)i / ni, s = 2.f * j / nj - 1, to = 0;
            for (int k = 0; k < 3; k++) { e[k] = p[i < ni ? i + 1 : i][j][k] - p[i ? i - 1 : i][j][k]; f[k] = p[i][j < nj ? j + 1 : j][k] - p[i][j ? j - 1 : j][k]; }
            am_cross(e, f, g);
            for (int k = 0; k < 3; k++) to += g[k] * (n[k] * 0.8f - (p[i][j][k] - c[k]) / R);  // the side that looks into the flower
            if (to < 0) for (int k = 0; k < 3; k++) g[k] = -g[k];
            unit3(g);
            float tone = K->tone * (l ? 0.34f + 0.66f * am_ease(0.1f, 0.92f, t) : 0.62f + 0.38f * am_ease(0.1f, 0.92f, t)) * (1 + 0.16f * am_ease(0.82f, 1, t)) * (1 - 0.10f * s * s);
            kj_vtx(p[i][j], g, K->u0 + (K->u1 - K->u0) * (0.5f + 0.42f * s), K->v0 + (K->v1 - K->v0) * t, tone, &o[i][j]);
        }
        for (int i = 0; i < ni; i++) for (int j = 0; j < nj; j++) kj_quad(&o[i][j], &o[i][j + 1], &o[i + 1][j], &o[i + 1][j + 1], 1);
    }
}
static void kj_roses(int fine) {
    static const float at[3][2] = { { 20.4f, 230.4f }, { 52.9f, 230.4f }, { 84.9f, 230.4f } };
    static const KjCloth blue = { 140, 156, 212, 172, 0.90f }, red = { 126, 158, 74, 14, 1.0f };
    KjAt k[4];
    for (int i = 0; i < 3; i++) {
        int n = kj_at(KO_GOWN, at[i][0], at[i][1], NULL, k, 4);
        for (int j = 0; j < n; j++) {
            float x[3], c[3], s = sqrtf(dot3(k[j].du, k[j].du)), t = sqrtf(dot3(k[j].dv, k[j].dv)), d = dot3(k[j].du, k[j].v.wn);
            for (int q = 0; q < 3; q++) { x[q] = k[j].du[q] - d * k[j].v.wn[q]; c[q] = k[j].v.wp[q] + 0.004f * k[j].v.wn[q]; }
            if (unit3(x) <= 0) continue;
            kj_use(&k[j], AM_SILK);
            kj_rose(c, k[j].v.wn, x, 8.6f * fminf(0.5f * (s + t), 0.0086f), 0.62f, 0, &blue, fine);
        }
    }
    // in her hair: the middle of the six-sided flower, all its corners say how large it is and where it looks
    for (int b = 0; b < rb_nb; b++) if (rb_b[b].ko == 1 + KO_ROSE) {
        const RbB *B = &rb_b[b];
        float mid[4][3];
        int nm = 0;
        for (int i = B->first; i < B->first + B->count; i++) for (int c = 0; c < 3; c++) {
            const Vtx *v = &rb_t[i].v[c];
            if (fabsf(v->u * 128 - 87) > 1.2f || fabsf(v->v * 128 - 84.5f) > 1.5f) continue;
            int old = 0;
            for (int j = 0; j < nm; j++) old |= am_same(mid[j], v->wp);
            if (!old && nm < 4) memcpy(mid[nm++], v->wp, 12);
        }
        for (int m = 0; m < nm; m++) {
            float n[3] = { 0 }, up[3] = { 0 }, x[3] = { 0 }, R = 0;
            int cnt = 0;
            KjAt like = { 0 };
            for (int i = B->first; i < B->first + B->count; i++) {
                const RbT *t = &rb_t[i];
                int hit = -1;
                for (int c = 0; c < 3; c++) if (am_same(t->v[c].wp, mid[m]) && fabsf(t->v[c].u * 128 - 87) < 1.2f) hit = c;
                if (hit < 0) continue;
                float e[3], f[3], g[3];
                const float *p = t->v[(hit + 1) % 3].wp, *q = t->v[(hit + 2) % 3].wp;
                for (int k = 0; k < 3; k++) { e[k] = p[k] - mid[m][k]; f[k] = q[k] - mid[m][k]; }
                am_cross(e, f, g);
                if (dot3(g, t->v[hit].wn) < 0) for (int k = 0; k < 3; k++) g[k] = -g[k];
                for (int k = 0; k < 3; k++) { n[k] += g[k]; up[k] += t->v[hit].wn[k]; }
                if (!cnt) { memcpy(x, e, 12); like.v = t->v[hit]; like.b = b; }
                R += sqrtf(dot3(e, e)); cnt++;
            }
            if (cnt < 3 || unit3(n) <= 0) continue;
            R /= cnt;
            if (dot3(up, n) < 0) for (int k = 0; k < 3; k++) n[k] = -n[k];
            float d = dot3(x, n);
            for (int k = 0; k < 3; k++) x[k] -= d * n[k];
            if (unit3(x) <= 0) continue;
            kj_use(&like, AM_SILK);
            kj_rose(mid[m], n, x, R * 1.04f, 0.80f, 0.45f, &red, fine + 1);
        }
    }
}

// ---- necklaces

static void kj_ring(const float *c, const float *x, const float *y, const float *n, float rx, float ry, float r, float u, float v, float tone, int m, int k_) {  // a closed bar in the plane x y
    static Vtx o[2][13];
    for (int i = 0; i <= m; i++) {
        float a = 6.2831853f * (i % m) / m, cs = cosf(a), sn = sinf(a), out[3], p[3], q[3];
        for (int k = 0; k < 3; k++) { out[k] = x[k] * cs * ry + y[k] * sn * rx; q[k] = c[k] + x[k] * cs * rx + y[k] * sn * ry; }
        unit3(out);
        for (int j = 0; j <= k_; j++) {
            float b = 6.2831853f * (j % k_) / k_, g[3];
            for (int k = 0; k < 3; k++) { g[k] = out[k] * cosf(b) + n[k] * sinf(b); p[k] = q[k] + g[k] * r; }
            kj_vtx(p, g, u, v, tone, &o[i & 1][j]);
        }
        if (i) for (int j = 0; j < k_; j++) kj_quad(&o[~i & 1][j], &o[i & 1][j], &o[~i & 1][j + 1], &o[i & 1][j + 1], 0);
    }
}
static void kj_ball(const float *c, const float *x, const float *y, const float *n, float r, float u, float v, float tone, int m) {
    static Vtx o[2][17];
    for (int i = 0; i <= m / 2; i++) {
        float a = 3.14159265f * i / (m / 2);
        for (int j = 0; j <= m; j++) {
            float b = 6.2831853f * (j % m) / m, g[3], p[3];
            for (int k = 0; k < 3; k++) { g[k] = n[k] * cosf(a) + (x[k] * cosf(b) + y[k] * sinf(b)) * sinf(a); p[k] = c[k] + g[k] * r; }
            kj_vtx(p, g, u, v, tone, &o[i & 1][j]);
        }
        if (i) for (int j = 0; j < m; j++) kj_quad(&o[~i & 1][j], &o[i & 1][j], &o[~i & 1][j + 1], &o[i & 1][j + 1], 0);
    }
}
#define KJ_LINE 64
// places along a line in the picture, step units apart, all on the same side of her; from: one of its middle places
static int kj_walk(int tex, const float (*l)[2], int nl, float step, const KjAt *from, int at, KjAt *o, uint8_t *ok, int all) {
    static float q[KJ_LINE][2];
    float len = 0, seg = 0;
    int k = 0, n = 0;
    for (int i = 0; i < nl - 1; i++) len += hypotf(l[i + 1][0] - l[i][0], l[i + 1][1] - l[i][1]);
    n = (int)(len / step + 0.5f) + 1;
    if (n > KJ_LINE) n = KJ_LINE;
    if (n < 2) n = 2;
    for (int i = 0; i < n; i++) {
        float s = len * i / (n - 1), e = hypotf(l[k + 1][0] - l[k][0], l[k + 1][1] - l[k][1]);
        while (k < nl - 2 && s > seg + e) { seg += e; k++; e = hypotf(l[k + 1][0] - l[k][0], l[k + 1][1] - l[k][1]); }
        float t = (s - seg) / e;
        q[i][0] = l[k][0] + (l[k + 1][0] - l[k][0]) * t; q[i][1] = l[k][1] + (l[k + 1][1] - l[k][1]) * t;
    }
    if (at < 0) return kj_at(tex, q[n / 2][0], q[n / 2][1], NULL, o, all);
    at = n / 2;
    o[at] = *from; ok[at] = 1;
    for (int way = -1; way < 2; way += 2) {
        const float *was = from->v.wp;
        for (int i = at + way; i >= 0 && i < n; i += way) { ok[i] = (uint8_t)kj_at(tex, q[i][0], q[i][1], was, &o[i], 1); if (ok[i]) was = o[i].v.wp; }
    }
    return n;
}
static void kj_chains(int fine) {
    static const float a[][2] = { { 5, 9 }, { 17.9f, 5 }, { 28.6f, 2.1f } }, b[][2] = { { 104, 0.8f }, { 114.3f, 5.6f }, { 124.3f, 10 }, { 131, 12.9f } }, c[][2] = { { 58.5f, 32.6f }, { 82.5f, 32.6f } };
    static const struct { const float (*l)[2]; int n; } line[3] = { { a, 3 }, { b, 4 }, { c, 2 } };
    static KjAt o[KJ_LINE];
    static uint8_t ok[KJ_LINE];
    for (int i = 0; i < 3; i++) {
        KjAt from[4];
        int nf = kj_walk(KO_GOWN, line[i].l, line[i].n, 2.7f, NULL, -1, from, NULL, 4);
        for (int f = 0; f < nf; f++) {
            int n = kj_walk(KO_GOWN, line[i].l, line[i].n, 2.7f, &from[f], 0, o, ok, 0);
            for (int j = 0; j < n; j++) {
                if (!ok[j]) continue;
                int p = j && ok[j - 1] ? j - 1 : j, q = j < n - 1 && ok[j + 1] ? j + 1 : j;
                float x[3], y[3], nn[3], m[3], at[3], len;
                if (p == q) continue;
                memcpy(nn, o[j].v.wn, 12);
                for (int k = 0; k < 3; k++) x[k] = o[q].v.wp[k] - o[p].v.wp[k];
                len = sqrtf(dot3(x, x)) / (q - p);
                if (len > 0.02f || len < 0.002f) continue;
                float d = dot3(x, nn);
                for (int k = 0; k < 3; k++) x[k] -= d * nn[k];
                unit3(x);
                am_cross(nn, x, y);
                // every second link stands on edge, a little tilted
                float g = j & 1 ? 1.15f : 0.25f, w[3];
                for (int k = 0; k < 3; k++) { w[k] = y[k] * cosf(g) + nn[k] * sinf(g); at[k] = o[j].v.wp[k] + nn[k] * 0.0042f; }
                am_cross(x, w, m);
                kj_use(&o[j], AM_METAL);
                kj_ring(at, x, w, m, len * 0.78f, len * 0.44f, len * 0.155f, 11.4f, 34, 1.15f, fine > 1 ? 12 : 8, fine > 1 ? 6 : 4);
            }
        }
    }
    KjAt k[2], t[2];
    if (kj_at(KO_GOWN, 3.4f, 23.4f, NULL, k, 1) && kj_at(KO_GOWN, 3.4f, 9.1f, k[0].v.wp, t, 1)) {  // the pendant hangs in the middle, where both halves of her meet
        float n[3], y[3], x[3], c[3], e[3], s = sqrtf(dot3(k[0].dv, k[0].dv)), R = 6.1f * s, d;
        memcpy(n, k[0].v.wn, 12);
        for (int q = 0; q < 3; q++) y[q] = k[0].dv[q];
        d = dot3(y, n);
        for (int q = 0; q < 3; q++) y[q] -= d * n[q];
        unit3(y); am_cross(y, n, x);
        for (int q = 0; q < 3; q++) { c[q] = k[0].v.wp[q] + n[q] * 0.0045f; e[q] = t[0].v.wp[q] + n[q] * 0.0050f; }
        kj_use(&k[0], AM_METAL);
        int m = fine > 1 ? 12 : 8;
        kj_ball(e, x, y, n, 1.8f * s, 11.4f, 34, 1.2f, m);
        kj_ring(c, x, y, n, R * 0.92f, R * 0.92f, R * 0.13f, 11.4f, 34, 1.15f, 24, 6);
        for (int i = 0; i < 12; i++) {
            float a_ = 6.2831853f * (i + 0.5f) / 12, p[3];
            for (int q = 0; q < 3; q++) p[q] = c[q] + (x[q] * cosf(a_) + y[q] * sinf(a_)) * R * 0.92f + n[q] * R * 0.10f;
            kj_ball(p, x, y, n, R * 0.105f, 11.4f, 34, 1.35f, 6);
        }
        for (int i = 0; i < 2; i++) {  // the two rings it hangs on
            float p[3];
            for (int q = 0; q < 3; q++) p[q] = c[q] - y[q] * (R * 1.10f + i * R * 0.22f) + n[q] * 0.001f;
            kj_ring(p, y, i ? n : x, i ? x : n, R * 0.20f, R * 0.15f, R * 0.05f, 11.4f, 34, 1.1f, 10, 5);
        }
        g_rm_nrm = 1 + AM_SHOE;
        static const float cut[4][2] = { { 0.82f, 0.02f }, { 0.74f, 0.22f }, { 0.44f, 0.42f }, { 0, 0.42f } };
        for (int r = 0; r < 3; r++) for (int i = 0; i < 8; i++) {  // the stone: flat faces, each with its own light
            float p[4][3], g[3], u[3], v[3];
            Vtx o_[4];
            for (int j = 0; j < 4; j++) { float a_ = 0.7853982f * (i + (j & 1)) + (r && j > 1 ? 0 : 0), rr = cut[r + (j > 1)][0] * R; for (int q = 0; q < 3; q++) p[j][q] = c[q] + (x[q] * cosf(a_) + y[q] * sinf(a_)) * rr + n[q] * cut[r + (j > 1)][1] * R; }
            for (int q = 0; q < 3; q++) { u[q] = p[1][q] - p[0][q]; v[q] = p[2][q] - p[0][q]; }
            am_cross(u, v, g); unit3(g);
            if (dot3(g, n) < 0) for (int q = 0; q < 3; q++) g[q] = -g[q];
            for (int j = 0; j < 4; j++) kj_vtx(p[j], g, 3.2f, 24, r == 2 ? 1.5f : (i & 1 ? 0.8f : 1.25f), &o_[j]);
            kj_quad(&o_[0], &o_[1], &o_[2], &o_[3], 0);
        }
    }
}

// ---- the red bow of the maid: cords that rise from her blouse

typedef struct { int tex, mat; float step, u, v, tone, wide; } KjBand;  // where it lies, what it is made of, the place of the picture its colour comes from
static void kj_cord(const KjBand *B, const float (*l)[2], int nl, float r, float lo, float hi, int loop) {
    static KjAt o[KJ_LINE];
    static uint8_t ok[KJ_LINE];
    static Vtx g[2][9];
    KjAt from[4];
    int nf = kj_walk(B->tex, l, nl, B->step, NULL, -1, from, NULL, B->tex == KO_MAID ? 1 : 4);
    for (int side = 0; side < nf; side++) {
    int n = kj_walk(B->tex, l, nl, B->step, &from[side], 0, o, ok, 0), had = 0;
    static float p[KJ_LINE][3], s[KJ_LINE][3];
    for (int i = 0; i < n; i++) { float t = (float)i / (n - 1), h = lo + (hi - lo) * (loop ? sinf(3.14159265f * t) : t); if (ok[i]) for (int k = 0; k < 3; k++) p[i][k] = o[i].v.wp[k] + o[i].v.wn[k] * (h + r); }
    for (int w = 0; w < 2; w++) { memcpy(s, p, sizeof(s)); for (int i = 1; i < n - 1; i++) if (ok[i - 1] && ok[i] && ok[i + 1]) for (int k = 0; k < 3; k++) p[i][k] = (s[i - 1][k] + 2 * s[i][k] + s[i + 1][k]) / 4; }
    for (int i = 0; i < n; i++) {
        if (!ok[i]) { had = 0; continue; }
        int a = i && ok[i - 1] ? i - 1 : i, b = i < n - 1 && ok[i + 1] ? i + 1 : i;
        float x[3], y[3], nn[3], t = (float)i / (n - 1);
        if (a == b) { had = 0; continue; }
        for (int k = 0; k < 3; k++) x[k] = p[b][k] - p[a][k];
        unit3(x);
        am_cross(o[i].v.wn, x, y); if (unit3(y) <= 0) { had = 0; continue; }
        am_cross(x, y, nn);
        kj_use(&o[i], B->mat);
        for (int j = 0; j <= 8; j++) {
            float an = 6.2831853f * (j & 7) / 8, q[3], m[3], wide = B->wide * (1 + 0.075f * sinf(t * 60));
            for (int k = 0; k < 3; k++) { q[k] = p[i][k] + y[k] * cosf(an) * r * wide + nn[k] * sinf(an) * r; m[k] = y[k] * cosf(an) / wide + nn[k] * sinf(an); }
            kj_vtx(q, m, B->u, B->v, B->tone, &g[i & 1][j]);
        }
        if (had) for (int j = 0; j < 8; j++) kj_quad(&g[~i & 1][j], &g[i & 1][j], &g[~i & 1][j + 1], &g[i & 1][j + 1], 0);
        had = 1;
    }
    }
}
// the neckline of the gown is a real edge: a piping between the lace and her skin
static void kj_edge(void) {
    static const KjBand b = { KO_GOWN, AM_SILK, 2.0f, 38.7f, 14, 0.98f, 1.15f };
    static const float l[][2] = { { 0.6f, 49.6f }, { 14.3f, 49.6f }, { 23.1f, 47.6f }, { 30.4f, 43.3f }, { 35.5f, 35.9f }, { 37.6f, 28.6f }, { 37.9f, 0.6f } },
        r[][2] = { { 98.4f, 0.6f }, { 98.6f, 30.8f }, { 101, 35.4f }, { 106.9f, 39.1f }, { 115.6f, 41.9f }, { 132, 43 } };
    kj_cord(&b, l, 7, 0.0026f, 0.0052f, 0.0052f, 0); kj_cord(&b, r, 6, 0.0026f, 0.0052f, 0.0052f, 0);
}
static void kj_bow(void) {
    static const KjBand b_ = { KO_MAID, AM_SATIN, 1.1f, 146.8f, 32.6f, 1.05f, 1.35f }, *b = &b_;
    static const float cl[][2] = { { 123, 24.6f }, { 133.2f, 28 }, { 144.6f, 31.4f } }, cr[][2] = { { 149.6f, 31.4f }, { 160.3f, 28.6f }, { 170.2f, 24.6f } },
        ll[][2] = { { 146, 32.4f }, { 140.5f, 33.2f }, { 136, 34.4f }, { 131.8f, 37 }, { 130.3f, 40 }, { 132, 43.9f }, { 135.3f, 45.6f }, { 138.8f, 44.1f }, { 141.4f, 39.5f }, { 144, 35 }, { 146, 33 } },
        lr[][2] = { { 148, 32.4f }, { 152.5f, 33.2f }, { 157.4f, 34.4f }, { 161.4f, 37 }, { 162.8f, 40 }, { 161.2f, 43.9f }, { 157.8f, 45.6f }, { 154.2f, 44.1f }, { 152, 39.5f }, { 149.8f, 35 }, { 148, 33 } },
        tl[][2] = { { 146, 34 }, { 142, 39 }, { 139.8f, 48 }, { 138.6f, 56 } }, tr[][2] = { { 147.8f, 34 }, { 151.4f, 39 }, { 153.1f, 48 }, { 154.4f, 56 } }, kn[][2] = { { 146.9f, 30 }, { 146.9f, 35.6f } };
    kj_cord(b, cl, 3, 0.0024f, 0.0035f, 0.0050f, 0); kj_cord(b, cr, 3, 0.0024f, 0.0050f, 0.0035f, 0);
    kj_cord(b, ll, 11, 0.0027f, 0.0050f, 0.0150f, 1); kj_cord(b, lr, 11, 0.0027f, 0.0050f, 0.0150f, 1);
    kj_cord(b, tl, 4, 0.0025f, 0.0060f, 0.0100f, 0); kj_cord(b, tr, 4, 0.0025f, 0.0060f, 0.0100f, 0);
    kj_cord(b, kn, 2, 0.0068f, 0.0040f, 0.0060f, 1);
}
static void kj_all(void) {
    int gown = 0, maid = 0;
    for (int b = 0; b < rb_nb; b++) if (rb_b[b].count) { if (rb_b[b].ko == 1) gown = rb_b[b].kk > gown ? rb_b[b].kk : gown; if (rb_b[b].ko == 2) maid = rb_b[b].kk > maid ? rb_b[b].kk : maid; }
    if (gown) kj_roses(gown > 2 ? 2 : 1);
    if (gown > 1) { kj_chains(gown > 3 ? 2 : 1); kj_edge(); }
    if (maid > 1) kj_bow();
}
