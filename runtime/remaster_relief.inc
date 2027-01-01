// The remastered look, Amorette's blouse and shoes (included by remaster_round.inc): what is only painted on her becomes layers.
//
// Hem, collar and cuffs of the blouse, the shoes over the socks, their soles, heels and straps are lines in her picture, on
// flat triangles. Every layer here is the area inside such a line. Where a small triangle of her body (already arched) lies
// in a layer, a second surface is laid over it: a wall along the line, then a round edge up to the thickness of the cloth or
// the leather. The surface below stays, so nothing can gape. Picture, colours and places stay; picture coordinates: 256ths.

typedef struct { float thick, round; int n; const float (*p)[2]; float lo[2], hi[2]; } AmLayer;  // thick: metres above her body, round: width of the edge in the picture
static const float am_l_blouse[][2] = { { 102.4f, -9 }, { 102.4f, 37.3f }, { 73, 53.8f }, { 88, 48.3f }, { 104, 42.3f }, { 120, 39 }, { 134, 37.3f }, { 149, 38.2f }, { 164, 42 }, { 180, 47 }, { 196.6f, 53.8f },
    { 216, 56.6f }, { 256, 62 }, { 270, 64 }, { 270, 11 }, { 232, 10 }, { 226.5f, 14 }, { 223.4f, 17 }, { 222.2f, 37 }, { 197.7f, 52 }, { 169.6f, 36.3f }, { 169.6f, -9 }, { 166.5f, -9 }, { 134.8f, 32 }, { 105.2f, -9 } };
static const float am_l_collar[][2] = { { 99, -9 }, { 134.9f, 36.8f }, { 176, -9 }, { 158.2f, -9 }, { 135.2f, 28.8f }, { 112, -9 } };
static const float am_l_back[][2] = { { 202.5f, -9 }, { 218, 12.5f }, { 256, 15.6f }, { 270, 16.7f }, { 270, 8 }, { 233, 7.8f }, { 217, -9 } };
static const float am_l_cuff[][2] = { { 21.6f, -20 }, { 37.1f, -20 }, { 37.1f, 50 }, { 21.6f, 50 } };
static const float am_l_shoe[][2] = { { -12, 98 }, { 2.5f, 99.3f }, { 5.5f, 102 }, { 10, 104.8f }, { 16, 106.3f }, { 20, 106.6f }, { 27, 105.8f }, { 32, 103.8f }, { 36, 100.3f }, { 38.6f, 98.8f }, { 50, 100 }, { 59, 117.5f },
    { 64, 120 }, { 72, 120.2f }, { 82, 118.5f }, { 92, 115.5f }, { 102, 112 }, { 108, 107.5f }, { 114, 102 }, { 118, 100.7f }, { 150, 100.5f }, { 150, 126 }, { 108, 126 }, { 97, 127 }, { 82, 132.8f }, { 64, 141 }, { -12, 142 } };
static const float am_l_sole[][2] = { { -12, 139.7f }, { 60, 139.7f }, { 66, 138.6f }, { 72, 136.5f }, { 82, 132 }, { 92, 128 }, { 100, 126 }, { 106, 124.8f }, { 134, 124.6f }, { 150, 124.6f }, { 150, 146.6f }, { 92.3f, 146.6f },
    { 96.3f, 129.8f }, { 88, 131 }, { 78, 136 }, { 72, 141.5f }, { 66, 146.6f }, { -12, 146.6f } };
// her nails, painted as small rings
static const float am_l_nail[][2] = { { 197.5f, 7.7f }, { 197.3f, 8.8f }, { 196.7f, 9.7f }, { 195.8f, 10.3f }, { 194.8f, 10.5f }, { 193.8f, 10.3f }, { 192.9f, 9.7f }, { 192.3f, 8.8f },
    { 192.1f, 7.7f }, { 192.3f, 6.6f }, { 192.9f, 5.7f }, { 193.8f, 5.1f }, { 194.8f, 4.9f }, { 195.8f, 5.1f }, { 196.7f, 5.7f }, { 197.3f, 6.6f } };
static const float am_l_strap[][2] = { { 196, 237.2f }, { 270, 237.2f }, { 270, 262 }, { 232, 262 }, { 234, 256 }, { 240, 252 }, { 243.3f, 248.7f }, { 196, 248.7f } };
// between sole and heel the shoe is solid, only painted dark: that is cut out, on its sides and from below
static const float am_h_side[][2] = { { 66, 146.6f }, { 72, 141.5f }, { 78, 136 }, { 88, 131 }, { 96.3f, 129.8f }, { 92.3f, 146.6f }, { 92, 152 }, { 60, 152 } };
static const float am_h_below[][2] = { { 39.5f, 79.6f }, { 70, 79.6f }, { 70, 93.9f }, { 39.5f, 93.9f } };
#define AM_L(t, r, p) { t, r, sizeof(p) / sizeof(p[0]), p, { 0, 0 }, { 0, 0 } }
static AmLayer am_layer[] = { AM_L(0.0025f, 1.6f, am_l_blouse), AM_L(0.0048f, 1.4f, am_l_collar), AM_L(0.0048f, 1.4f, am_l_back), AM_L(0.0032f, 1.8f, am_l_cuff),
    AM_L(0.0026f, 1.1f, am_l_shoe), AM_L(0.0052f, 1.1f, am_l_sole), AM_L(0.0032f, 1.3f, am_l_strap), AM_L(0.0012f, 1.0f, am_l_nail) };

static const float ko_h_side[][2] = { { 192, 98.7f }, { 201.1f, 96 }, { 209.7f, 91.7f }, { 219.7f, 87.8f }, { 232.9f, 85.5f }, { 234.9f, 98.7f }, { 235, 104 }, { 186, 104 } };  // the same on the ball gown
static const float ko_h_below[][2] = { { 170, 24 }, { 206, 24 }, { 206, 56 }, { 170, 56 } };
static AmLayer am_hole_[4] = { AM_L(0, 1, am_h_side), AM_L(0, 1, am_h_below), AM_L(0, 1, ko_h_side), AM_L(0, 1, ko_h_below) };

static void am_box(AmLayer *l) {
    if (l->lo[0] != l->hi[0]) return;
    l->lo[0] = l->lo[1] = 1e9f; l->hi[0] = l->hi[1] = -1e9f;
    for (int i = 0; i < l->n; i++) for (int c = 0; c < 2; c++) { l->lo[c] = fminf(l->lo[c], l->p[i][c]); l->hi[c] = fmaxf(l->hi[c], l->p[i][c]); }
}
static void am_boxes(void) { for (int q = 0; q < (int)(sizeof(am_layer) / sizeof(am_layer[0])); q++) am_box(&am_layer[q]); }
static float am_inside(const AmLayer *l, float u, float v) {  // how far inside the line; outside: negative
    float best = 1e9f;
    int in = 0;
    for (int i = 0, j = l->n - 1; i < l->n; j = i++) {
        const float *a = l->p[j], *b = l->p[i];
        float ex = b[0] - a[0], ey = b[1] - a[1], x = u - a[0], y = v - a[1], t = x * ex + y * ey, all = ex * ex + ey * ey;
        t = t <= 0 ? 0 : t >= all ? 1 : t / all;
        x -= t * ex; y -= t * ey;
        best = fminf(best, x * x + y * y);
        if ((a[1] > v) != (b[1] > v) && u < a[0] + ex * (v - a[1]) / ey) in = !in;
    }
    return in ? sqrtf(best) : -sqrtf(best);
}
typedef struct { Vtx v; float d, way[3]; } AmP;  // way: a layer rises there; all 0: as the surface looks
static void am_mix(const AmP *a, const AmP *b, float t, AmP *o) {
    const float *x = (const float *)a, *y = (const float *)b;
    float *r = (float *)o;
    for (int k = 0; k < (int)(sizeof(AmP) / sizeof(float)); k++) r[k] = x[k] + (y[k] - x[k]) * t;
    unit3(o->v.wn);
}
static int am_cut(const AmP *in, int n, float at, float side, AmP *o) {  // what lies on one side of a line of equal depth
    int m = 0;
    for (int i = 0; i < n; i++) {
        const AmP *a = &in[i], *b = &in[(i + 1) % n];
        float x = (a->d - at) * side, y = (b->d - at) * side;
        if (x >= 0) o[m++] = *a;
        if ((x > 0 && y < 0) || (x < 0 && y > 0)) { am_mix(a, b, x / (x - y), &o[m]); o[m++].d = at; }
    }
    return m;
}
static void am_put(const AmP *p, float h, const float *n, Vtx *o) {  // h above her body, lit like n
    *o = p->v;
    float g[3];
    const float *w = p->way[0] || p->way[1] || p->way[2] ? p->way : p->v.wn;
    for (int k = 0; k < 3; k++) { g[k] = w[k] * h; o->wp[k] += g[k]; }
    float *c = &o->x;
    for (int q = 0; q < 4; q++) c[q] += g[0] * rb_m[q][0] + g[1] * rb_m[q][1] + g[2] * rb_m[q][2];
    memcpy(o->wn, n, 12);
    unit3(o->wn);
}
static void am_face(const Vtx *a, const Vtx *b, const Vtx *c) {
    float e[3], f[3], n[3], m = 0, s = 0;
    for (int k = 0; k < 3; k++) { e[k] = b->wp[k] - a->wp[k]; f[k] = c->wp[k] - a->wp[k]; }
    am_cross(e, f, n);
    for (int k = 0; k < 3; k++) { m += n[k] * (a->wn[k] + b->wn[k] + c->wn[k]); s += n[k] * (rb_eye[k] - a->wp[k]); }
    if (m * s <= 0) return;  // looks away
    Vtx v[3] = { *a, *b, *c };
    draw_tri_clip(&v[0], &v[1], &v[2], 0, 0, &v[2]);
}
static float ko_scale(float v);
static float am_flat(const AmLayer *l, const AmP *p) {  // the narrow strip above the gap: two edges so close would only glitter
    float u = p->v.u * 256, v = p->v.v * 256, a;
    a = ko_scale(v);
    if (a >= 0) return a;
    if (l->p != am_l_sole || v < 100 || u < 60 || u > 116) return 1;
    a = u < 78 ? (78 - u) / 18 : u > 96 ? (u - 96) / 20 : 0;
    return 0.12f + 0.88f * a * a * (3 - 2 * a);
}
static void am_layer_tri(const AmLayer *l, const AmP *p) {
    static const float at[5] = { 0, 0.25f, 0.6f, 1, 1e6f }, up[5] = { 0.5f, 0.80f, 0.96f, 1, 1 }, lean[5] = { 1.3f, 0.75f, 0.25f, 0, 0 };
    if (p[0].d <= 0 && p[1].d <= 0 && p[2].d <= 0) return;
    float e[3], f[3], g[3] = { 0 };  // where the depth grows, per metre
    for (int k = 0; k < 3; k++) { e[k] = p[1].v.wp[k] - p[0].v.wp[k]; f[k] = p[2].v.wp[k] - p[0].v.wp[k]; }
    float ee = dot3(e, e), ef = dot3(e, f), ff = dot3(f, f), det = ee * ff - ef * ef, x = p[1].d - p[0].d, y = p[2].d - p[0].d;
    if (det > 1e-20f) for (int k = 0; k < 3; k++) g[k] = ((ff * x - ef * y) * e[k] + (ee * y - ef * x) * f[k]) / det;
    float u1 = (p[1].v.u - p[0].v.u) * 256, v1 = (p[1].v.v - p[0].v.v) * 256, u2 = (p[2].v.u - p[0].v.u) * 256, v2 = (p[2].v.v - p[0].v.v) * 256, a = u1 * v2 - u2 * v1, gu = 0, gv = 0;
    if (fabsf(a) > 1e-6f) { gu = (x * v2 - y * v1) / a; gv = (y * u1 - x * u2) / a; a = hypotf(gu, gv); if (a > 1) { gu /= a; gv /= a; } }
    for (int b = 0; b < 4; b++) {
        float lo = at[b] * l->round, hi = b == 3 ? 1e6f : at[b + 1] * l->round;
        AmP q[8], w[8];
        int n = am_cut(p, 3, lo, 1, q);
        if (n < 3) break;
        n = am_cut(q, n, hi, -1, w);
        if (n < 3) continue;
        Vtx o[8];
        if (b < 2) for (int i = 0; i < n; i++) {  // the picture there is the dark line: its edge shows what lies inside
            float in = 0.7f - w[i].d;
            if (in > 0) { w[i].v.u += gu * in / 256; w[i].v.v += gv * in / 256; }
        }
        for (int i = 0; i < n; i++) {
            float t = b == 3 ? 0 : (w[i].d - lo) / (hi - lo), s = (lean[b] + (lean[b + 1] - lean[b]) * t) * l->thick / l->round * (g_rm_nrm == 1 + AM_SHOE ? 0.6f : 1), m[3], fl = am_flat(l, &w[i]);
            s *= fl;
            for (int k = 0; k < 3; k++) m[k] = w[i].v.wn[k] - s * g[k];
            am_put(&w[i], (up[b] + (up[b + 1] - up[b]) * t) * l->thick * fl, m, &o[i]);
        }
        for (int i = 2; i < n; i++) am_face(&o[0], &o[i - 1], &o[i]);
        if (!b) for (int i = 0; i < n; i++) {  // the wall along the line
            const AmP *c = &w[i], *d = &w[(i + 1) % n];
            if (c->d > 1e-5f || d->d > 1e-5f) continue;
            float wall = g_rm_nrm == 1 + AM_SHOE ? 1.6f : 0.9f, m[2][3], r[3] = { g[0], g[1], g[2] };
            Vtx z[4];
            unit3(r);
            for (int k = 0; k < 3; k++) { m[0][k] = wall * c->v.wn[k] - r[k]; m[1][k] = wall * d->v.wn[k] - r[k]; }
            am_put(c, 0, m[0], &z[0]); am_put(d, 0, m[1], &z[1]); am_put(c, up[0] * l->thick * am_flat(l, c), m[0], &z[2]); am_put(d, up[0] * l->thick * am_flat(l, d), m[1], &z[3]);
            am_face(&z[0], &z[1], &z[2]); am_face(&z[2], &z[1], &z[3]);
        }
    }
}
static void am_fine(const AmLayer *l, const AmP *c, int k, AmP *g) {
    for (int i = 0; i <= k; i++) for (int j = 0; j <= i; j++) {
        AmP a, b, *o = &g[rb_at(i, j)];
        am_mix(&c[0], &c[1], (float)i / k, &a); am_mix(&c[0], &c[2], (float)i / k, &b);
        am_mix(&a, &b, i ? (float)j / i : 0, o);
        o->d = am_inside(l, o->v.u * 256, o->v.v * 256);
    }
}
// 1: a part of the small triangle is cut out, the rest is drawn
static int am_hole(const Vtx *x, const Vtx *y, const Vtx *z, int k) {
    float u[3] = { x->u * 256, y->u * 256, z->u * 256 }, v[3] = { x->v * 256, y->v * 256, z->v * 256 };
    float cu = (u[0] + u[1] + u[2]) / 3, cv = (v[0] + v[1] + v[2]) / 3, far_ = 0;
    int gown = g_rm_nrm > AM_FACE + 1 || (g_rm_nrm == 1 + AM_SHOE && cu > 150);
    if (gown ? cu < 170 || cu > 240 || cv < 20 || cv > 100 || (cu > 205 && cv < 60) : cu < 30 || cu > 110 || cv < 70 || cv > 148) return 0;
    for (int i = 0; i < 3; i++) far_ = fmaxf(far_, hypotf(u[i] - cu, v[i] - cv));
    for (int q = 0; q < 2; q++) {
        const AmLayer *l = &am_hole_[q + 2 * gown];
        float d = am_inside(l, cu, cv);
        if (d + far_ <= 0) continue;
        if (d - far_ >= 0) return 1;
        AmP c[3] = { { *x, 0 }, { *y, 0 }, { *z, 0 } }, g[45];
        am_fine(l, c, k, g);
        for (int n = 0, t[3]; rb_sub(k, n, t); n++) {
            AmP p[3] = { g[t[0]], g[t[1]], g[t[2]] }, w[8];
            int m = am_cut(p, 3, 0, -1, w);
            for (int i = 2; i < m; i++) am_face(&w[0].v, &w[i - 1].v, &w[i].v);
        }
        return 1;
    }
    return 0;
}
// the walls of these gaps: the arched underside of the sole and the front of the heel, from one side of the shoe to the other
static void am_gaps_of(int gown) {
    enum { MAX = 256, N = 28, M = 4 };
    const float (*H)[2] = gown ? ko_h_side : am_h_side;
    static int tri[MAX], of[MAX], up[MAX];
    int nt = 0;
    for (int b = 0; b < rb_nb; b++) if (gown ? rb_b[b].ko == 1 : rb_b[b].rel > 0) for (int i = rb_b[b].first; i < rb_b[b].first + rb_b[b].count; i++) {
        float lu = 1e9f, hu = 0, lv = 1e9f, hv = 0;
        for (int c = 0; c < 3; c++) { float u = rb_t[i].v[c].u * 256, v = rb_t[i].v[c].v * 256; lu = fminf(lu, u); hu = fmaxf(hu, u); lv = fminf(lv, v); hv = fmaxf(hv, v); }
        if ((gown ? lu < 136 || hv > 99.5f || (lu > 205 && hv < 50) : hu > 136 || lv < 57 || hv > 148) || nt == MAX) continue;
        up[nt] = nt; of[nt] = b; tri[nt++] = i;
    }
    for (int i = 0; i < nt; i++) for (int j = 0; j < i; j++) for (int c = 0; c < 9; c++) {  // what belongs to one shoe
        if (!am_same(rb_t[tri[i]].v[c / 3].wp, rb_t[tri[j]].v[c % 3].wp)) continue;
        int x = i, y = j;
        while (up[x] != x) x = up[x];
        while (up[y] != y) y = up[y];
        up[x > y ? x : y] = x > y ? y : x;
        break;
    }
    for (int s = 0; s < nt; s++) if (up[s] == s) {
        static Vtx e[N + 1][2];
        float len[6] = { 0 }, axis[3], mid[3] = { 0 };
        int ok = 1, own = -1;
        for (int i = 0; i < 5; i++) len[i + 1] = len[i] + hypotf(H[i + 1][0] - H[i][0], H[i + 1][1] - H[i][1]);
        for (int i = 0; i <= N && ok; i++) {
            // 0..20: the sole, 21..N: the heel; the corner between them is there twice
            float at = i <= 20 ? len[4] * i / 20 : len[4] + (len[5] - len[4]) * (i - 21) / (N - 21), u, v;
            int k = 0, got = 0;
            while (k < 4 && at > len[k + 1]) k++;
            at = (at - len[k]) / (len[k + 1] - len[k]);
            u = H[k][0] + (H[k + 1][0] - H[k][0]) * at;
            v = fminf(H[k][1] + (H[k + 1][1] - H[k][1]) * at, gown ? 98.35f : 146.45f);
            for (int j = 0; j < nt && got < 2; j++) {
                int x = j;
                while (up[x] != x) x = up[x];
                if (x != s) continue;
                const RbT *t = &rb_t[tri[j]];
                float ax = t->v[0].u * 256, ay = t->v[0].v * 256, bx = t->v[1].u * 256 - ax, by = t->v[1].v * 256 - ay, cx = t->v[2].u * 256 - ax, cy = t->v[2].v * 256 - ay, a = bx * cy - cx * by;
                if (fabsf(a) < 1e-3f) continue;
                float p = ((u - ax) * cy - (v - ay) * cx) / a, q = ((v - ay) * bx - (u - ax) * by) / a, g[3];
                if (p < -1e-4f || q < -1e-4f || p + q > 1.0001f) continue;
                Vtx *o = &e[i][got];
                for (int c = 0; c < (int)(sizeof(Vtx) / sizeof(float)); c++) ((float *)o)[c] = ((const float *)&t->v[0])[c] * (1 - p - q) + ((const float *)&t->v[1])[c] * p + ((const float *)&t->v[2])[c] * q;
                rb_arch(t, 1 - p - q, p, q, g);
                for (int c = 0; c < 3; c++) o->wp[c] += g[c];
                if (got && am_dist2(o->wp, e[i][0].wp) < 1e-4f) continue;  // the same side, on an edge between two triangles
                got++;
                own = of[j];
            }
            if (got < 2) { ok = 0; break; }
            float d[3];
            for (int c = 0; c < 3; c++) d[c] = e[i][1].wp[c] - e[i][0].wp[c];
            if (!i) memcpy(axis, d, 12);
            else if (dot3(d, axis) < 0) { Vtx t = e[i][0]; e[i][0] = e[i][1]; e[i][1] = t; }
        }
        if (!ok) continue;
        for (int c = 0; c < 3; c++) mid[c] = 0.25f * (e[0][0].wp[c] + e[0][1].wp[c] + e[N][0].wp[c] + e[N][1].wp[c]);  // in the gap, on the ground
        g_ds = rb_b[own].ds;
        rb_clut_use(rb_clut[rb_b[own].clut], rb_clut_of[rb_b[own].clut]);
        g_rm_nrm = 1 + AM_SHOE;
        for (int part = 0; part < 2; part++) {
            int from = part ? 21 : 0, to = part ? N : 20;
            Vtx g[2][M + 1];
            for (int i = from; i <= to; i++) {
                int a = i > from ? i - 1 : i, b = i < to ? i + 1 : i;
                float x[3], y[3], n[3], m[3], f = (float)(i - from) / (to - from);
                for (int c = 0; c < 3; c++) { x[c] = e[b][0].wp[c] + e[b][1].wp[c] - e[a][0].wp[c] - e[a][1].wp[c]; y[c] = e[i][1].wp[c] - e[i][0].wp[c]; m[c] = mid[c] - 0.5f * (e[i][0].wp[c] + e[i][1].wp[c]); }
                am_cross(x, y, n);
                unit3(n);
                if (i == from) {  // at the tip of the sole the middle of the gap lies in the surface: the next row knows better
                    int o = from + (to - from) / 2;
                    float p[3];
                    for (int c = 0; c < 3; c++) p[c] = mid[c] - 0.5f * (e[o][0].wp[c] + e[o][1].wp[c]);
                    axis[0] = dot3(n, p) < 0 ? -1 : 1;
                }
                for (int j = 0; j <= M; j++) {
                    float t = (float)j / M;
                    AmP p = { e[i][0], 0 }, q = { e[i][1], 0 }, o;
                    am_mix(&p, &q, t, &o);
                    for (int c = 0; c < 3; c++) o.v.wn[c] = n[c] * axis[0];
                    for (int c = 0; c < 4; c++) (&o.v.x)[c] = o.v.wp[0] * rk_c.clip[c][0] + o.v.wp[1] * rk_c.clip[c][1] + o.v.wp[2] * rk_c.clip[c][2] + rk_c.clip[c][3];
                    o.v.u = (gown ? 180 + 14 * t : part ? 98 + 14 * t : 45 + 20 * t) / 256; o.v.v = (gown ? (part ? 57.5f + 4 * f : 9 + 8 * f) : part ? 128 + 17 * f : 64 + 10 * f) / 256;
                    g[i & 1][j] = o.v;
                }
                if (i > from) for (int j = 0; j < M; j++) { am_face(&g[~i & 1][j], &g[i & 1][j], &g[~i & 1][j + 1]); am_face(&g[~i & 1][j + 1], &g[i & 1][j], &g[i & 1][j + 1]); }
            }
        }
    }
}
static void am_gaps(void) { am_gaps_of(0); am_gaps_of(1); }
// ---- the purple top: gathered cloth, its folds run down into the belt where they are painted
static float am_ease(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
static float am_top_h(float u, float v) {  // metres above her body
    static const float fold[][4] = {  // where it meets the belt, where it begins, how far up it reaches, half its width
        { 90, 94, 67, 3.0f }, { 103, 101, 70, 2.4f }, { 117, 114, 60, 3.4f }, { 135.5f, 135.5f, 40, 3.6f }, { 158, 161, 58, 3.4f }, { 169, 170, 69, 2.4f }, { 180, 182, 63, 3.0f },
        { 190.5f, 188, 54, 2.4f }, { 207, 209, 66, 2.6f }, { 221, 219, 60, 3.4f }, { 236.5f, 234, 56, 3.2f }, { 246.5f, 248, 62, 2.4f } };
    if (v > 77) return 0;
    float side = am_ease(73, 78, u) * (1 - am_ease(251, 256, u)) * am_ease(0, 5, fabsf(u - 197)), over = am_ease(1, 8, -am_inside(&am_layer[0], u, v)), deep = 0;
    if (over <= 0) return 0;
    for (int i = 0; i < (int)(sizeof(fold) / sizeof(fold[0])); i++) {
        const float *f = fold[i];
        float t = (77 - v) / (77 - f[2]);
        if (t >= 1) continue;
        float x = (u - f[0] - (f[1] - f[0]) * t) / (f[3] * (1 + 0.5f * t));
        if (x * x < 6) deep += expf(-x * x) * (1 - am_ease(0.35f, 1, t));
    }
    // her shape stays: the cloth lies close, only the folds between are deep (never below her body, which is still drawn)
    float tuck = 1 - am_ease(71, 76.6f, v);
    deep = deep > 1 ? 1 : deep;
    return over * tuck * (0.0006f + 0.0030f * am_ease(40, 58, v) * (1 - side * deep));
}
static void am_top(const Vtx *x, const Vtx *y, const Vtx *z, int k) {
    AmP g[45];
    Vtx o[45];
    AmP c[3] = { { *x, 0 }, { *y, 0 }, { *z, 0 } };
    float e[3], f[3], gu[3], gv[3], u1 = (y->u - x->u) * 256, u2 = (z->u - x->u) * 256, v1 = (y->v - x->v) * 256, v2 = (z->v - x->v) * 256;
    for (int i = 0; i < 3; i++) { e[i] = y->wp[i] - x->wp[i]; f[i] = z->wp[i] - x->wp[i]; }
    float ee = dot3(e, e), ef = dot3(e, f), ff = dot3(f, f), det = ee * ff - ef * ef;
    if (det < 1e-20f) return;
    for (int i = 0; i < 3; i++) { gu[i] = ((ff * u1 - ef * u2) * e[i] + (ee * u2 - ef * u1) * f[i]) / det; gv[i] = ((ff * v1 - ef * v2) * e[i] + (ee * v2 - ef * v1) * f[i]) / det; }
    for (int i = 0; i <= k; i++) for (int j = 0; j <= i; j++) {
        AmP a, b, *q = &g[rb_at(i, j)];
        am_mix(&c[0], &c[1], (float)i / k, &a); am_mix(&c[0], &c[2], (float)i / k, &b);
        am_mix(&a, &b, i ? (float)j / i : 0, q);
        float u = q->v.u * 256, v = q->v.v * 256, h = am_top_h(u, v), n[3];
        float du = am_top_h(u + 0.5f, v) - am_top_h(u - 0.5f, v), dv = am_top_h(u, v + 0.5f) - am_top_h(u, v - 0.5f);
        for (int w = 0; w < 3; w++) n[w] = q->v.wn[w] - 1.4f * (du * gu[w] + dv * gv[w]);  // a little stronger in the light than in shape: her outline stays
        q->d = h;
        am_put(q, h, n, &o[rb_at(i, j)]);
    }
    for (int n = 0, t[3]; rb_sub(k, n, t); n++) if (g[t[0]].d > 0 || g[t[1]].d > 0 || g[t[2]].d > 0) am_face(&o[t[0]], &o[t[1]], &o[t[2]]);
}
// a small triangle of her body, k: how often it is divided where an edge runs through it
static void am_relief(const Vtx *x, const Vtx *y, const Vtx *z, int k) {
    float u[3] = { x->u * 256, y->u * 256, z->u * 256 }, v[3] = { x->v * 256, y->v * 256, z->v * 256 };
    float cu = (u[0] + u[1] + u[2]) / 3, cv = (v[0] + v[1] + v[2]) / 3, far_ = 0;
    for (int i = 0; i < 3; i++) far_ = fmaxf(far_, hypotf(u[i] - cu, v[i] - cv));
    if (cu > 73 && cv > 36 && cv < 77 && am_inside(&am_layer[0], cu, cv) < far_ && !strchr(rm_opt(), 'e')) am_top(x, y, z, k * 2 > 8 ? 8 : k * 2);
    for (int q = 0; q < (int)(sizeof(am_layer) / sizeof(am_layer[0])); q++) {
        AmLayer *l = &am_layer[q];
        if (cu + far_ < l->lo[0] || cu - far_ > l->hi[0] || cv + far_ < l->lo[1] || cv - far_ > l->hi[1]) continue;
        float d = am_inside(l, cu, cv);
        if (d + far_ <= 0) continue;
        if (l->p == am_l_nail && strchr(rm_opt(), 'z')) continue;
        AmP c[3] = { { *x, 0 }, { *y, 0 }, { *z, 0 } };
        int was = g_rm_nrm, m = k;
        if (l->p == am_l_nail) { g_rm_nrm = 1 + AM_LEATHER; m = k < 3 ? 4 : 7; }  // varnish
        if (d - far_ >= l->round) { for (int i = 0; i < 3; i++) c[i].d = 1e3f; am_layer_tri(l, c); g_rm_nrm = was; continue; }
        AmP g[45];
        am_fine(l, c, m, g);
        for (int n = 0, t[3]; rb_sub(m, n, t); n++) { AmP p[3] = { g[t[0]], g[t[1]], g[t[2]] }; am_layer_tri(l, p); }
        g_rm_nrm = was;
    }
}
