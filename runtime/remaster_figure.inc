// The remastered look, Amorette (included by remaster_round.inc): what her parts are made of, and her costume as real shapes.
//
// Her model has one picture for body and clothes: belt, buckle and the folds of the skirt are only painted on it, the bow is
// two flat faces, the hat has eight corners. Here every triangle learns what it is made of (rm.frag lights skin, cloth,
// leather, metal and hair differently), and these parts are built anew in every picture on the triangles the game has just
// moved, so they follow her: a belt of its own with a buckle on it, an upper skirt over a ruffle whose folds lie where they
// were painted, a bow with two sides, a round hat with a curled brim and a ribbon. Places, sizes, colours and the picture
// itself (also the one of a texture pack) stay. World space, metres; picture coordinates: 256ths.

enum { AM_SKIN = 1, AM_LEATHER, AM_METAL, AM_HAIR, AM_SATIN, AM_FELT, AM_SHOE, AM_FACE, AM_COTTON, AM_SILK, AM_BLOND };  // from AM_COTTON: her other costumes (remaster_costume.inc); 1: skin or cloth, the colour decides (rm.frag)
#define AM_OWN 10
#define AM_ROOM 12000  // triangles kept free for these shapes
#define AM_BODY 0xfda59649e43b9c4cull
#define AM_HAIRS 0x38121552cb645672ull
#define AM_HAT 0x2f98847effe5f002ull

typedef struct { int n; float p[12][3], m[12][3], d[12]; } AmRing;  // a closed line through its points
static void am_ring_done(AmRing *r) {
    float e[12][3];
    for (int i = 0; i < r->n; i++) {
        for (int k = 0; k < 3; k++) e[i][k] = r->p[(i + 1) % r->n][k] - r->p[i][k];
        r->d[i] = unit3(e[i]);
        if (r->d[i] < 1e-5f) r->d[i] = 1e-5f;
    }
    for (int i = 0; i < r->n; i++) {
        int b = (i + r->n - 1) % r->n;
        for (int k = 0; k < 3; k++) r->m[i][k] = (e[b][k] * r->d[i] + e[i][k] * r->d[b]) / (r->d[i] + r->d[b]);
    }
}
static void am_ring_at(const AmRing *r, float s, float *o) {
    float fl = floorf(s), f = s - fl;
    int i = (((int)fl) % r->n + r->n) % r->n, j = (i + 1) % r->n;
    float g = f * f * (3 - 2 * f), a = f * (1 - f) * (1 - f) * r->d[i], b = -f * f * (1 - f) * r->d[i];
    for (int k = 0; k < 3; k++) o[k] = r->p[i][k] * (1 - g) + r->p[j][k] * g + a * r->m[i][k] + b * r->m[j][k];
}
static float am_dist2(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return x * x + y * y + z * z; }
static int am_same(const float *a, const float *b) { return am_dist2(a, b) < 9e-6f; }
static void am_cross(const float *a, const float *b, float *o) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }

static int am_mat;        // of the triangles being made
static Vtx am_like;       // colours and light of the ones they replace
static void am_vtx(const float *p, const float *n, float u, float v, Vtx *o) {
    *o = am_like;
    memcpy(o->wp, p, 12); memcpy(o->wn, n, 12);
    unit3(o->wn);
    float *c = &o->x;
    for (int q = 0; q < 4; q++) c[q] = p[0] * rk_c.clip[q][0] + p[1] * rk_c.clip[q][1] + p[2] * rk_c.clip[q][2] + rk_c.clip[q][3];
    o->u = u / 256; o->v = v / 256;
}
static void am_tri(const Vtx *a, const Vtx *b, const Vtx *c) {
    int was = rb_n;
    rk_tri(a, b, c);
    if (rb_n > was) rb_t[was].nrm = 1 + am_mat;
}
static void am_strip(const Vtx *a, const Vtx *b, int n) { for (int i = 0; i < n; i++) { am_tri(&a[i], &b[i], &a[i + 1]); am_tri(&a[i + 1], &b[i], &b[i + 1]); } }

// ---- lines of the game's triangles

typedef struct { float a[3], b[3], ua, ub; int isl; } AmSeg;
typedef struct { AmSeg s[40]; int n; } AmSegs;
static void am_seg(AmSegs *l, const Vtx *a, const Vtx *b, int isl) {
    if (am_same(a->wp, b->wp)) return;
    for (int i = 0; i < l->n; i++) {
        const AmSeg *s = &l->s[i];
        if ((am_same(s->a, a->wp) && am_same(s->b, b->wp)) || (am_same(s->a, b->wp) && am_same(s->b, a->wp))) return;
    }
    if (l->n == 40) return;
    AmSeg *s = &l->s[l->n++];
    memcpy(s->a, a->wp, 12); memcpy(s->b, b->wp, 12);
    s->ua = a->u * 256; s->ub = b->u * 256; s->isl = isl;
}
// walks along the pieces of part isl (-1: all) from point p; gives the corners passed and the picture coordinates of every piece
static int am_walk(const AmSegs *l, int isl, float *p, float u, AmRing *r, float (*us)[2]) {
    int used[40] = { 0 }, n = 0;
    for (;;) {
        int hit = -1, turn = 0;
        for (int i = 0; i < l->n && hit < 0; i++) {
            const AmSeg *s = &l->s[i];
            if (used[i] || (isl >= 0 && s->isl != isl)) continue;
            if (am_same(s->a, p) && (n || u < 0 || fabsf(s->ua - u) < 1)) { hit = i; turn = 0; }
            else if (am_same(s->b, p) && (n || u < 0 || fabsf(s->ub - u) < 1)) { hit = i; turn = 1; }
        }
        if (hit < 0 || r->n == 12) return n;
        const AmSeg *s = &l->s[hit];
        used[hit] = 1;
        memcpy(r->p[r->n], p, 12);
        us[r->n][0] = turn ? s->ub : s->ua; us[r->n][1] = turn ? s->ua : s->ub;
        r->n++; n++;
        memcpy(p, turn ? s->a : s->b, 12);
    }
}

// ---- a surface of rows and columns; its normals follow from its places

#define AM_R 20
#define AM_C 200
typedef struct { float p[AM_R][AM_C + 1][3], n[AM_R][AM_C + 1][3], uv[AM_R][AM_C + 1][2][2]; int rows, cols, wrap; float sign; } AmGrid;  // uv: as the end of the column before, as the start of the next
static void am_normals(AmGrid *g) {
    for (int i = 0; i < g->rows; i++) for (int j = 0; j <= g->cols; j++) {
        int a = i ? i - 1 : 0, b = i < g->rows - 1 ? i + 1 : i, c = j ? j - 1 : g->wrap ? g->cols - 1 : 0, d = j < g->cols ? j + 1 : g->wrap ? 1 : j;
        float x[3], y[3];
        for (int k = 0; k < 3; k++) { x[k] = g->p[b][j][k] - g->p[a][j][k]; y[k] = g->p[i][d][k] - g->p[i][c][k]; }
        am_cross(x, y, g->n[i][j]);
        for (int k = 0; k < 3; k++) g->n[i][j][k] *= g->sign;
        unit3(g->n[i][j]);
    }
}
static void am_grid_draw(const AmGrid *g) {
    static Vtx a[AM_C + 1][2], b[AM_C + 1][2];
    for (int i = 0; i < g->rows; i++) {
        memcpy(a, b, sizeof(a));
        for (int j = 0; j <= g->cols; j++) for (int s = 0; s < 2; s++) am_vtx(g->p[i][j], g->n[i][j], g->uv[i][j][s][0], g->uv[i][j][s][1], &b[j][s]);
        if (i) for (int j = 0; j < g->cols; j++) { am_tri(&a[j][1], &b[j][1], &a[j + 1][0]); am_tri(&a[j + 1][0], &b[j][1], &b[j + 1][0]); }
    }
}

// ---- the skirt

static struct { AmRing r[3]; float us[3][12][2]; int part[3][5]; float mid[3]; int ok; } am_sk;  // three lines around it: waist, middle, hem; four parts of the picture
static int am_skirt_read(const int *tri, int nt) {
    static AmSegs l[3];
    static const float at[3] = { 149.1f, 184.4f, 255.2f };
    int up[64], cap[64], ncap = 0;
    if (nt > 64) return 0;
    memset(l, 0, sizeof(l));
    for (int i = 0; i < nt; i++) up[i] = i;
    for (int i = 0; i < nt; i++) for (int j = 0; j < i; j++) for (int c = 0; c < 9; c++) {
        const Vtx *a = &rb_t[tri[i]].v[c / 3], *b = &rb_t[tri[j]].v[c % 3];
        if (fabsf(a->u - b->u) + fabsf(a->v - b->v) > 0.002f || !am_same(a->wp, b->wp)) continue;
        int x = i, y = j;
        while (up[x] != x) x = up[x];
        while (up[y] != y) y = up[y];
        up[x > y ? x : y] = x > y ? y : x;
    }
    for (int i = 0; i < nt; i++) {
        const Vtx *v = rb_t[tri[i]].v;
        int x = i;
        while (up[x] != x) x = up[x];
        if (v[0].v > 0.99f && v[1].v > 0.99f && v[2].v > 0.99f) { cap[ncap++] = tri[i]; continue; }
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) {
            const Vtx *a = &v[c], *b = &v[(c + 1) % 3];
            if (fabsf(a->v * 256 - at[r]) < 1.5f && fabsf(b->v * 256 - at[r]) < 1.5f) am_seg(&l[r], a, b, x);
        }
    }
    if (l[0].n != 8 || l[1].n != 8 || l[2].n != 8 || ncap != 8) return 0;
    int front = -1, side = -1;
    for (int i = 0; i < 8; i++) { int n = 0; for (int j = 0; j < 8; j++) n += l[1].s[j].isl == l[1].s[i].isl; if (n == 3) front = l[1].s[i].isl; }
    if (front < 0) return 0;
    for (int r = 0; r < 3; r++) {
        AmRing *g = &am_sk.r[r];
        float p[3], u = 1e9f, first[3];
        g->n = 0;
        for (int i = 0; i < 8; i++) {
            const AmSeg *s = &l[r].s[i];
            if (s->isl != front) continue;
            if (s->ua < u) { u = s->ua; memcpy(p, s->a, 12); }
            if (s->ub < u) { u = s->ub; memcpy(p, s->b, 12); }
        }
        memcpy(first, p, 12);
        int isl = front, seen[4];
        for (int q = 0; q < 4; q++) {
            am_sk.part[r][q] = g->n;
            seen[q] = isl;
            if (!am_walk(&l[r], isl, p, -1, g, am_sk.us[r])) return 0;
            if (q == 3) break;
            isl = -1;
            for (int i = 0; i < 8; i++) {
                const AmSeg *s = &l[r].s[i];
                int old = 0;
                for (int k = 0; k <= q; k++) old |= s->isl == seen[k];
                if (!old && (am_same(s->a, p) || am_same(s->b, p))) isl = s->isl;
            }
            if (isl < 0) return 0;
            if (q == 0) { if (side < 0) side = isl; else if (side != isl) return 0; }
        }
        am_sk.part[r][4] = g->n;
        if (g->n != 8 || !am_same(first, p)) return 0;
        am_ring_done(g);
    }
    int most = 0;  // where the lining meets: the corner all its triangles share
    for (int c = 0; c < 3; c++) {
        int n = 0;
        for (int i = 0; i < ncap; i++) for (int k = 0; k < 3; k++) n += am_same(rb_t[cap[i]].v[k].wp, rb_t[cap[0]].v[c].wp);
        if (n > most) { most = n; memcpy(am_sk.mid, rb_t[cap[0]].v[c].wp, 12); }
    }
    return 1;
}
static float am_fold(float u, float k) {  // 0..1: how deep in a fold, where the picture has one; k: 0 at the seam, 1 at the hem
    static const float at[4][2] = { { 19.5f, 17.5f }, { 52, 50.5f }, { 100, 100 }, { 131, 134 } };
    float s = 0, w = 4.6f + 3.6f * k;
    for (int i = 0; i < 4; i++) { float d = (u - at[i][0] - (at[i][1] - at[i][0]) * k) / w; s += expf(-d * d); }
    return s > 1 ? 1 : s;
}
static void am_skirt(int f) {
    static AmGrid g, o;
    static const float up[9][2] = { { 149.1f, 0 }, { 158, 0.0005f }, { 167, 0.001f }, { 176, 0.0015f }, { 184.4f, 0.002f }, { 191, 0.0035f }, { 195.6f, 0.0045f }, { 197.2f, 0.0035f }, { 197.2f, -0.003f } };
    static const float ruf[9] = { 194.5f, 198, 203, 210, 219, 229, 240, 249, 255.2f };
    static const int wide[4] = { 3, 4, 3, 4 };
    for (int pass = 0; pass < 3; pass++) {  // upper part, ruffle, lining
        int rows = pass == 0 ? 9 : pass == 1 ? 9 : 5, col = 0;
        if (pass < 2) {
            for (int q = 0; q < 4; q++) for (int j = 0; j <= wide[q] * f; j++) {
                float t = (float)j / (wide[q] * f), P[3][3], U[3], m[3][3], e[2][3], d[2];
                int c = col + j;
                for (int r = 0; r < 3; r++) {
                    int a = am_sk.part[r][q], b = am_sk.part[r][q + 1], i = a;
                    float all = 0, x;
                    for (int k = a; k < b; k++) all += fabsf(am_sk.us[r][k][1] - am_sk.us[r][k][0]);
                    x = t * all;
                    while (i < b - 1 && x > fabsf(am_sk.us[r][i][1] - am_sk.us[r][i][0])) { x -= fabsf(am_sk.us[r][i][1] - am_sk.us[r][i][0]); i++; }
                    x /= fabsf(am_sk.us[r][i][1] - am_sk.us[r][i][0]) + 1e-6f;
                    if (x > 1) x = 1;
                    am_ring_at(&am_sk.r[r], i + x, P[r]);
                    U[r] = am_sk.us[r][i][0] + (am_sk.us[r][i][1] - am_sk.us[r][i][0]) * x;
                }
                for (int r = 0; r < 2; r++) { for (int k = 0; k < 3; k++) e[r][k] = P[r + 1][k] - P[r][k]; d[r] = unit3(e[r]) + 1e-6f; }
                for (int k = 0; k < 3; k++) {
                    m[1][k] = (e[0][k] * d[1] + e[1][k] * d[0]) / (d[0] + d[1]);
                    m[0][k] = 1.5f * e[0][k] - 0.5f * m[1][k]; m[2][k] = 1.5f * e[1][k] - 0.5f * m[1][k];
                }
                for (int i = 0; i < rows; i++) {
                    float v = pass ? ruf[i] : up[i][0];
                    int r = v > 184.4f;
                    float x = r ? (v - 184.4f) / 70.8f : (v - 149.1f) / 35.3f, h = x * x * (3 - 2 * x), a = x * (1 - x) * (1 - x) * d[r], b = -x * x * (1 - x) * d[r];
                    if (j < wide[q] * f || q == 3) for (int k = 0; k < 3; k++) g.p[i][c][k] = P[r][k] * (1 - h) + P[r + 1][k] * h + a * m[r][k] + b * m[r + 1][k];
                    float u = U[r] + (U[r + 1] - U[r]) * x, tv = v > 197 && pass ? 197 + (v - 197) * 49.3f / 58.2f : v;
                    for (int s = 0; s < 2; s++) if (s ? j < wide[q] * f : j > 0) { g.uv[i][c][s][0] = u; g.uv[i][c][s][1] = tv; }
                    if (j < wide[q] * f || q == 3) o.uv[i][c][0][0] = u;
                }
                if (j == wide[q] * f) col = c;
            }
            g.rows = rows; g.cols = col; g.wrap = 1; g.sign = 1;
            am_normals(&g);
            float s = 0;  // which side is out
            for (int j = 0; j < col; j += 4) for (int k = 0; k < 3; k++) s += g.n[3][j][k] * (g.p[3][j][k] - g.p[3][(j + col / 2) % col][k]);
            g.sign = s < 0 ? -1.f : 1.f;
            for (int i = 0; i < rows; i++) for (int j = 0; j <= col; j++) {
                float k = pass ? (ruf[i] - 197) / 58.2f : 0, off = pass ? 0 : up[i][1];
                if (k < 0) k = 0;
                if (pass) off = -0.0025f + 0.003f * k + (0.0050f + 0.0190f * k) * (0.90f - 1.25f * am_fold(o.uv[i][j][0][0], k)) * (i ? 1 : 0.6f);
                for (int c = 0; c < 3; c++) o.p[i][j][c] = g.p[i][j][c] + g.n[i][j][c] * g.sign * off;
            }
            for (int i = 0; i < rows; i++) for (int k = 0; k < 3; k++) o.p[i][0][k] = o.p[i][col][k] = (o.p[i][0][k] + o.p[i][col][k]) / 2;  // the ends meet, whatever the folds there
            memcpy(g.p, o.p, sizeof(g.p));
        } else {  // the dark lining, from the hem up to her
            col = g.cols;
            for (int i = 0; i < rows; i++) {
                static const float in[5] = { 0, 0.02f, 0.30f, 0.65f, 1 };
                for (int j = 0; j <= col; j++) {
                    for (int k = 0; k < 3; k++) o.p[i][j][k] = g.p[8][j][k] + (am_sk.mid[k] - g.p[8][j][k]) * in[i];
                    for (int s = 0; s < 2; s++) { o.uv[i][j][s][0] = 100; o.uv[i][j][s][1] = i ? 255.4f : 249; }
                }
            }
            float sign = g.sign;
            memcpy(g.p, o.p, sizeof(g.p)); memcpy(g.uv, o.uv, sizeof(g.uv));
            g.rows = rows; g.sign = sign;
        }
        am_normals(&g);
        am_mat = AM_SKIN;
        am_grid_draw(&g);
    }
}

// ---- belt and buckle

static struct { AmRing t, b; float mid[3], len[9]; } am_be;
static int am_belt_read(const int *tri, int nt) {
    static AmSegs l[2];
    memset(l, 0, sizeof(l));
    for (int i = 0; i < nt; i++) for (int r = 0; r < 2; r++) for (int c = 0; c < 3; c++) {
        const Vtx *a = &rb_t[tri[i]].v[c], *b = &rb_t[tri[i]].v[(c + 1) % 3];
        float y = r ? 99.15f : 75.0f;
        if (fabsf(a->v * 256 - y) < 1 && fabsf(b->v * 256 - y) < 1) am_seg(&l[r], a, b, 0);
    }
    if (l[0].n != 8 || l[1].n != 8) return 0;
    memset(am_be.mid, 0, 12);
    for (int r = 0; r < 2; r++) {
        AmRing *g = r ? &am_be.b : &am_be.t;
        float p[3], us[12][2];
        int at = -1;
        for (int i = 0; i < 8; i++) { const AmSeg *s = &l[r].s[i]; if (s->ua < 74.5f) { at = i; memcpy(p, s->a, 12); } else if (s->ub < 74.5f) { at = i; memcpy(p, s->b, 12); } }
        g->n = 0;
        if (at < 0 || am_walk(&l[r], -1, p, 73.5f, g, us) != 8 || !am_same(g->p[0], p)) return 0;
        am_ring_done(g);
        for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) am_be.mid[k] += g->p[i][k] / 16;
    }
    return 1;
}
typedef struct { float c[3], up[3], out[3], along[3], half; } AmAt;
static void am_belt_at(float s, AmAt *o) {
    float t[3], b[3], a[2][3], q[3];
    am_ring_at(&am_be.t, s, t); am_ring_at(&am_be.b, s, b);
    for (int i = 0; i < 2; i++) { am_ring_at(&am_be.t, s + (i ? 0.03f : -0.03f), a[i]); am_ring_at(&am_be.b, s + (i ? 0.03f : -0.03f), q); for (int k = 0; k < 3; k++) a[i][k] += q[k]; }
    for (int k = 0; k < 3; k++) { o->c[k] = (t[k] + b[k]) / 2; o->up[k] = t[k] - b[k]; o->along[k] = a[1][k] - a[0][k]; }
    o->half = unit3(o->up) / 2;
    unit3(o->along);
    am_cross(o->along, o->up, o->out);
    unit3(o->out);
    float d = 0;
    for (int k = 0; k < 3; k++) d += o->out[k] * (o->c[k] - am_be.mid[k]);
    if (d < 0) for (int k = 0; k < 3; k++) o->out[k] = -o->out[k];
}
#define AM_BELT 0.0045f  // how far it stands out
static void am_belt(int f, int shadow) {
    // height, how far out, normal: up, out
    static const float pr[10][4] = { { 1.02f, -0.010f, 1, 0 }, { 1.02f, 0.0018f, 1, 0.15f }, { 1.005f, 0.0036f, 0.7f, 0.7f }, { 0.96f, 0.0045f, 0.12f, 1 }, { 0.5f, 0.0048f, 0, 1 },
        { -0.5f, 0.0048f, 0, 1 }, { -0.96f, 0.0045f, -0.12f, 1 }, { -1.005f, 0.0036f, -0.7f, 0.7f }, { -1.02f, 0.0018f, -1, 0.15f }, { -1.02f, -0.010f, -1, 0 } };
    static Vtx r[2][10];
    int n = 8 * f;
    am_mat = AM_LEATHER;
    for (int i = 0; i <= n; i++) {
        AmAt a;
        am_belt_at(8.f * i / n, &a);
        int c = i % (2 * f);
        float u = 84 + 26.f * (c > f ? 2 * f - c : c) / f;  // a plain piece of the painted belt with its stitches, to and fro
        for (int j = 0; j < 10; j++) {
            float p[3], m[3];
            for (int k = 0; k < 3; k++) { p[k] = a.c[k] + a.up[k] * a.half * pr[j][0] + a.out[k] * pr[j][1]; m[k] = a.up[k] * pr[j][2] + a.out[k] * pr[j][3]; }
            am_vtx(p, m, u, 87.9f - 9.6f * (pr[j][0] > 1 ? 0.93f : pr[j][0] < -1 ? -0.93f : pr[j][0]), &r[i & 1][j]);
        }
        if (i) am_strip(r[~i & 1], r[i & 1], 9);
    }
    // the buckle: a frame with slanted sides, bent along the belt
    enum { N = 48 };
    // across a bar: from the middle outwards, height; every face has its own normal
    static const float bar[6][2] = { { 1, -1 }, { 1, 0.15f }, { 0.42f, 1 }, { -0.42f, 1 }, { -1, 0.15f }, { -1, -1 } };
    static Vtx q[2][5][2];
    am_mat = AM_METAL;
    int nn = shadow || f < 8 ? 24 : N;
    float s0 = 2.055f, per = 0;
    { float a[3], b[3]; am_ring_at(&am_be.t, 2, a); am_ring_at(&am_be.t, 2.1f, b); per = 0.1f / (sqrtf(am_dist2(a, b)) + 1e-6f); }
    for (int i = 0; i <= nn; i++) {
        const float X = 0.0160f, Y = 0.0335f, rd = 0.0042f, half = 0.0056f, thick = 0.0040f, lift = AM_BELT + 0.0030f;
        int side = i * 4 / nn % 4, k0 = nn / 4;  // a corner and the straight bar behind it
        float t = (float)(i % k0) / (k0 / 2), g = 1.5708f * (side + (t < 1 ? t : 1)), nx = cosf(g), ny = sinf(g);
        static const float cx[4] = { 1, -1, -1, 1 }, cy[4] = { 1, 1, -1, -1 };
        float x = cx[side] * (X - rd) + nx * rd, y = cy[side] * (Y - rd) + ny * rd;
        if (t > 1) {
            int nx_ = (side + 1) % 4;
            float w = t - 1, x1 = cx[nx_] * (X - rd) + nx * rd, y1 = cy[nx_] * (Y - rd) + ny * rd;
            x += (x1 - x) * w; y += (y1 - y) * w;
        }
        for (int j = 0; j < 5; j++) {
            float mz = (bar[j][0] - bar[j + 1][0]) * half, mw = (bar[j + 1][1] - bar[j][1]) * thick, l = hypotf(mw, mz);
            for (int e = 0; e < 2; e++) {
                float w = bar[j + e][0] * half, z = bar[j + e][1] * thick, p[3], m[3];
                AmAt a;
                am_belt_at(s0 + (x + nx * w) * per, &a);
                for (int k = 0; k < 3; k++) {
                    p[k] = a.c[k] + a.up[k] * (y + ny * w) + a.out[k] * (lift + z);
                    m[k] = (a.along[k] * nx + a.up[k] * ny) * mw / l + a.out[k] * mz / l;
                }
                am_vtx(p, m, 131, 82.5f, &q[i & 1][j][e]);
            }
            if (i) am_strip(q[~i & 1][j], q[i & 1][j], 1);
        }
    }
}

// ---- the bow

static const uint32_t *rm_texels(const DS *st, int w, int h);
#define AM_BW 112
#define AM_BH 96
static float am_high[AM_BH][AM_BW];  // how far it bulges, learned once from its outline and the creases painted on it
static int am_bow_known;
static void am_bow_learn(void) {  // the picture is loaded, g_ds: its state
    static uint8_t in[AM_BH][AM_BW];
    static float lum[AM_BH][AM_BW], h2[AM_BH][AM_BW], rim[AM_BH][AM_BW];
    if (am_bow_known || g_ds.tex.w != 256 || g_ds.tex.h != 256 || rm_tex_id_of(&g_ds) != AM_BODY) return;
    am_bow_known = 1;
    const uint32_t *px = rm_texels(&g_ds, 256, 256);
    for (int y = 0; y < AM_BH; y++) for (int x = 0; x < AM_BW; x++) {
        uint32_t c = px[(y + 100) * 256 + x + 144];
        in[y][x] = c >> 24 > 127 && x > 4;
        lum[y][x] = (c >> 8 & 255) / 255.f;
    }
    for (int y = 0; y < AM_BH; y++) for (int x = 0; x < AM_BW; x++) {
        float d = 13;
        rim[y][x] = 0;
        if (!in[y][x]) { am_high[y][x] = 0; continue; }
        for (int b = -13; b <= 13; b++) for (int a = -13; a <= 13; a++) {
            int X = x + a, Y = y + b;
            float e = sqrtf((float)(a * a + b * b));
            if (e < d && (X < 0 || Y < 0 || X >= AM_BW || Y >= AM_BH || !in[Y][X])) d = e;
        }
        rim[y][x] = d < 1.5f ? 0 : d > 5.5f ? 1 : sqrtf((d - 1.5f) / 4);
        float r = 1 - d / 13, l = 0;
        for (int b = -1; b < 2; b++) for (int a = -1; a < 2; a++) l += lum[y + b < 0 ? 0 : y + b > AM_BH - 1 ? AM_BH - 1 : y + b][x + a < 0 ? 0 : x + a > AM_BW - 1 ? AM_BW - 1 : x + a] / 9;
        l = (l - 0.42f) / 0.42f; l = l < 0 ? 0 : l > 1 ? 1 : l;
        float kx = x + 144 - 198.5f, ky = y + 100 - 117.5f, tail = (y + 100 - 145) / 25.f;
        tail = tail < 0 ? 0 : tail > 1 ? 1 : tail;
        am_high[y][x] = 0.021f * sqrtf(1 - r * r) * (0.50f + 0.50f * l) * (1 - 0.45f * tail) + 0.012f * expf(-(kx * kx + 0.6f * ky * ky) / 45);
    }
    for (int pass = 0; pass < 2; pass++) {
        memcpy(h2, am_high, sizeof(h2));
        for (int y = 1; y < AM_BH - 1; y++) for (int x = 1; x < AM_BW - 1; x++) {
            float s = 0;
            for (int b = -1; b < 2; b++) for (int a = -1; a < 2; a++) s += h2[y + b][x + a] * (a && b ? 1 : a || b ? 2 : 4) / 16;
            am_high[y][x] = s;
        }
    }
    for (int y = 0; y < AM_BH; y++) for (int x = 0; x < AM_BW; x++) am_high[y][x] *= rim[y][x];  // front and back meet at the outline
}
static float am_bulge(float u, float v) {
    float x = u - 144.5f, y = v - 100.5f;
    if (x < 0 || y < 0 || x >= AM_BW - 1 || y >= AM_BH - 1) return 0;
    int i = (int)x, j = (int)y;
    x -= i; y -= j;
    return (am_high[j][i] * (1 - x) + am_high[j][i + 1] * x) * (1 - y) + (am_high[j + 1][i] * (1 - x) + am_high[j + 1][i + 1] * x) * y;
}
static struct { float p[2][3][3], n[3]; } am_bo;
static int am_bow_read(const int *tri, int nt) {
    int got = 0;
    if (nt != 4 || !am_bow_known) return 0;
    memset(am_bo.n, 0, 12);
    for (int i = 0; i < nt * 3; i++) {
        const Vtx *v = &rb_t[tri[i / 3]].v[i % 3];
        int x = v->u * 256 < 170 ? 0 : v->u * 256 > 230 ? 2 : 1, y = v->v * 256 > 150;
        memcpy(am_bo.p[y][x], v->wp, 12);
        got |= 1 << (y * 3 + x);
        for (int k = 0; k < 3; k++) am_bo.n[k] += v->wn[k];
    }
    unit3(am_bo.n);
    return got == 63;
}
static void am_bow(int f) {
    static AmGrid g;
    int rows = f > 8 ? AM_R - 1 : f > 6 ? 16 : 12, bands = f > 8 ? 2 : 1, cols = f > 8 ? 46 : f > 6 ? 26 : 18;
    am_mat = AM_SATIN;
    for (int side = 0; side < 2; side++) for (int b = 0; b < bands; b++) {
        g.rows = rows + 1; g.cols = cols; g.wrap = 0; g.sign = 1;
        for (int i = 0; i <= rows; i++) for (int j = 0; j <= cols; j++) {
            float y = (b + (float)i / rows) / bands, u = 151.2f + 103.4f * j / cols, v = 103.3f + 88.8f * y, x = u < 202.9f ? (u - 151.2f) / 51.7f : (u - 202.9f) / 51.7f, h = am_bulge(u, v);
            int q = u >= 202.9f;
            float off = 0.008f + 0.010f * y * y + (side ? -0.4f * h : h);
            for (int k = 0; k < 3; k++) g.p[i][j][k] = (am_bo.p[0][q][k] * (1 - x) + am_bo.p[0][q + 1][k] * x) * (1 - y) + (am_bo.p[1][q][k] * (1 - x) + am_bo.p[1][q + 1][k] * x) * y + am_bo.n[k] * off;
            for (int s = 0; s < 2; s++) { g.uv[i][j][s][0] = u; g.uv[i][j][s][1] = v; }
        }
        am_normals(&g);
        float d = dot3(g.n[rows / 2][cols / 2], am_bo.n);
        if ((d < 0) != side) for (int i = 0; i <= rows; i++) for (int j = 0; j <= cols; j++) for (int k = 0; k < 3; k++) g.n[i][j][k] = -g.n[i][j][k];
        am_grid_draw(&g);
    }
}

// ---- the hat: picture coordinates in 128ths, as its texture is

static struct { float c[4][3], r[4], top[3], up[3]; } am_ha;  // under the brim, crown below, edge of the brim, crown above
static int am_hat_read(int first, int count) {
    static const float at[4][2] = { { 127.4f, 65.9f }, { 119.1f, 67.7f }, { 127.4f, 55.6f }, { 119.1f, 51.3f } };
    float p[4][8][3];
    int n[4] = { 0 }, top = 0;
    memset(am_ha.up, 0, 12);
    for (int i = first; i < first + count; i++) for (int c = 0; c < 3; c++) {
        const Vtx *v = &rb_t[i].v[c];
        float u = v->u * 128, w = v->v * 128;
        if (w < 42) { memcpy(am_ha.top, v->wp, 12); top = 1; }
        for (int r = 0; r < 4; r++) {
            if (fabsf(u - at[r][0]) > 1 || fabsf(w - at[r][1]) > 0.8f) continue;
            int k = 0;
            while (k < n[r] && !am_same(p[r][k], v->wp)) k++;
            if (k == n[r]) { if (k == 8) return 0; memcpy(p[r][n[r]++], v->wp, 12); }
        }
    }
    if (!top) return 0;
    for (int r = 0; r < 4; r++) {
        if (n[r] != 8) return 0;
        memset(am_ha.c[r], 0, 12);
        for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) am_ha.c[r][k] += p[r][i][k] / 8;
        am_ha.r[r] = 0;
        for (int i = 0; i < 8; i++) am_ha.r[r] += sqrtf(am_dist2(p[r][i], am_ha.c[r])) / 8;
    }
    for (int k = 0; k < 3; k++) am_ha.up[k] = am_ha.c[3][k] - am_ha.c[0][k];
    return unit3(am_ha.up) > 0.05f;
}
static void am_hat(int f) {
    // from ring, to ring, how far, times the radius, radius more, height more, picture, material
    static const float pr[][9] = {
        { 0, 0, 0, 0, 0, 0.004f, 127.4f, 65, 0 }, { 0, 0, 0, 0.6f, 0, 0.002f, 127.4f, 65, 0 }, { 0, 2, 0, 0.90f, 0, 0, 127.4f, 64, 0 }, { 0, 2, 0.10f, 1.01f, 0, 0, 127.4f, 63, 0 },
        { 0, 2, 0.35f, 1.06f, 0, 0, 127.4f, 61, 0 }, { 0, 2, 0.70f, 1.065f, 0, 0, 127.4f, 58.5f, 0 }, { 0, 2, 0.98f, 1.03f, 0, 0, 127.4f, 56.5f, 0 }, { 0, 2, 1.04f, 0.985f, 0, 0, 127.4f, 56, 0 },
        { 0, 2, 0.95f, 0.93f, 0, 0, 127.4f, 56, 0 }, { 2, 1, 0.55f, 1, 0, 0, 127.4f, 55, 0 }, { 2, 1, 1, 1, 0.004f, 0.001f, 127.4f, 53, 0 }, { 1, 3, 0, 1, 0, 0, 127.4f, 52, 0 },
        { 1, 3, 0.01f, 1, 0, 0, 119.1f, 67.6f, 1 }, { 1, 3, 0.02f, 1, 0.0032f, 0, 119.1f, 67.2f, 1 }, { 1, 3, 0.20f, 1, 0.0040f, 0, 119.1f, 64.2f, 1 }, { 1, 3, 0.38f, 1, 0.0032f, 0, 119.1f, 61.3f, 1 }, { 1, 3, 0.39f, 1, 0, 0, 119.1f, 61, 1 },
        { 1, 3, 0.39f, 1, 0, 0, 119.1f, 60, 0 }, { 1, 3, 0.60f, 1.01f, 0, 0, 119.1f, 57.5f, 0 }, { 1, 3, 0.80f, 1.015f, 0, 0, 119.1f, 54.5f, 0 }, { 1, 3, 0.93f, 1.0f, 0, 0, 119.1f, 52, 0 }, { 1, 3, 1.02f, 0.93f, 0, 0, 119.1f, 49, 0 },
        { 1, 3, 1.075f, 0.80f, 0, 0, 119.1f, 46.5f, 0 }, { 1, 3, 1.11f, 0.55f, 0, 0, 119.1f, 43, 0 }, { 1, 3, 1.125f, 0.28f, 0, 0, 119.1f, 40.5f, 0 }, { 1, 3, 1.13f, 0, 0, 0, 119.1f, 39, 0 } };
    enum { P = sizeof(pr) / sizeof(pr[0]) };
    static Vtx v[2][65];
    float e1[3] = { 1, 0, 0 }, e2[3], c[P][3], rad[P], hi[P];
    float d = dot3(e1, am_ha.up);
    if (fabsf(d) > 0.8f) { e1[0] = 0; e1[2] = 1; d = am_ha.up[2]; }
    for (int k = 0; k < 3; k++) e1[k] -= am_ha.up[k] * d;
    unit3(e1);
    am_cross(am_ha.up, e1, e2);
    for (int i = 0; i < P; i++) {
        int a = (int)pr[i][0], b = (int)pr[i][1];
        for (int k = 0; k < 3; k++) c[i][k] = am_ha.c[a][k] + (am_ha.c[b][k] - am_ha.c[a][k]) * pr[i][2] + am_ha.up[k] * pr[i][5];
        float t = pr[i][2] > 1 ? 1 : pr[i][2];
        rad[i] = (am_ha.r[a] + (am_ha.r[b] - am_ha.r[a]) * t) * pr[i][3] + pr[i][4];
        hi[i] = 0;
        for (int k = 0; k < 3; k++) hi[i] += (c[i][k] - am_ha.c[0][k]) * am_ha.up[k];
    }
    int m = f > 8 ? 64 : f > 6 ? 40 : 24;
    for (int i = 0; i < P; i++) {
        int band = pr[i][8] > 0, start = i && (pr[i][8] != pr[i - 1][8] || pr[i][6] != pr[i - 1][6]);
        int a = i && !start ? i - 1 : i, b = i < P - 1 && pr[i + 1][8] == pr[i][8] && pr[i + 1][6] == pr[i][6] ? i + 1 : i;
        float nr = hi[b] - hi[a], nh = rad[a] - rad[b];
        if (i == 0) { nr = 0; nh = -1; }
        if (i == P - 1) { nr = 0; nh = 1; }
        for (int j = 0; j <= m; j++) {
            float g = 6.2831853f * (j % m) / m, cs = cosf(g), sn = sinf(g), p[3], n[3];
            for (int k = 0; k < 3; k++) { float o = e1[k] * cs + e2[k] * sn; p[k] = c[i][k] + o * rad[i]; n[k] = o * nr + am_ha.up[k] * nh; }
            am_vtx(p, n, pr[i][6] * 2, pr[i][7] * 2, &v[i & 1][j]);
        }
        am_mat = band ? AM_SATIN : AM_FELT;
        if (i && !start) am_strip(v[~i & 1], v[i & 1], m);
    }
}

// ---- wrists

#include "remaster_wrist.inc"

// ---- all together

static void am_batch(const RbB *like, int part, int f) {  // part: 1 skirt, 2 belt, 4 bow, 8 hat
    if (rb_nb == RB_PARTS) return;
    RbB *B = &rb_b[rb_nb++];
    *B = *like;
    B->first = rb_n; B->cull = 0; B->thr = 0; B->fig = 0; B->own = AM_OWN; B->rel = B->ko = 0;
    g_ds = B->ds;
    rb_clut_use(rb_clut[B->clut], rb_clut_of[B->clut]);
    for (int s = 0; s < 2; s++) {
        CastG *g = NULL;
        rk_c.shadow = s;
        if (s && !(g = rm_cast_group(60000))) break;
        int q = s ? 6 : f;
        if (part & 1) am_skirt(q);
        if (part & 2) am_belt(q, s);
        if (part & 4) am_bow(q);
        if (part & 8) am_hat(q);
        if (g) g->count = g_ncast - g->first;
    }
    B->count = rb_n - B->first;
}
static void am_drop(void) {  // takes out the triangles marked with nrm -1
    int to = 0, b = 0, p = 0, bf = 0, pf = 0;
    for (int i = 0; i <= rb_n; i++) {
        while (b < rb_nb && i == rb_b[b].first + rb_b[b].count) { int n = to - bf; rb_b[b].first = bf; rb_b[b].count = n; bf = to; b++; if (b < rb_nb && rb_b[b].count) break; }
        while (p < rb_np && i == rb_p[p].first + rb_p[p].count) { int n = to - pf; rb_p[p].first = pf; rb_p[p].count = n; pf = to; p++; if (p < rb_np && rb_p[p].count) break; }
        if (i == rb_n) break;
        if (rb_t[i].nrm < 0) continue;
        if (to != i) rb_t[to] = rb_t[i];
        to++;
    }
    rb_n = to;
}
// the game sends her in several parts with different states: they are put together by where they are (she may meet herself)
typedef struct { float at[3]; int n[5], tri[5][64], like[5], f, ko; } AmFig;  // skirt, belt, bow, end of the hands, forearms
static void am_note(AmFig *g, int what, int i, int batch) {
    if (g->n[what] == 64) return;
    if (!g->n[what]) g->like[what] = batch;
    g->tri[what][g->n[what]++] = i;
}
static int ko_note(RbB *B, uint64_t id, float px);
static int ko_wrists(int first, int count, int maid, const float *at);
static void am_flush(void) {  // looks for her among the collected parts
    struct { RbB like; Vtx v; int part, f; } todo[4];
    static AmFig fig[2];
    int nt = 0, nf = 0, all = rb_nb, gone = 0;
    if (strchr(rm_opt(), 'd')) return;
    for (int b = 0; b < all; b++) {
        RbB *B = &rb_b[b];
        if (!B->fig || B->own || !B->count) continue;
        int w = B->ds.tex.w, h = B->ds.tex.h;
        if (!(w == 256 && h == 256) && !(w == 128 && h == 128)) continue;
        uint64_t id = rm_tex_id_of(&B->ds);
        int end = B->first + B->count, other = 0;
        if (id == AM_HAIRS) for (int i = B->first; i < end; i++) rb_t[i].nrm = 1 + AM_HAIR;
        else if (id != AM_BODY && id != AM_HAT && (w == 128 || !strchr(rm_opt(), 'q'))) other = 1;
        else if (id != AM_BODY && id != AM_HAT) continue;
        const float *at = rb_t[B->first].v[0].wp, *W = rk_c.clip[3];
        rk_matrix();
        float d = at[0] * W[0] + at[1] * W[1] + at[2] * W[2] + W[3], px = 1.5f * fabsf(rb_proj[0]) * 240 * gpu_res() / (d < 0.3f ? 0.3f : d);
        int f = px > 1000 ? 12 : px > 420 ? 8 : 6;
        if (other && (strchr(rm_opt(), 'q') || !ko_note(B, id, px) || w == 128)) continue;
        if (id == AM_HAIRS) { B->rel = strchr(rm_opt(), 'z') ? 0 : px > 700 ? -4 : px > 350 ? -3 : px > 200 ? -2 : -1; continue; }
        if (id == AM_HAT) {
            for (int i = B->first; i < end; i++) rb_t[i].nrm = 1 + AM_FELT;
            if (B->count == 62 && nt < 4 && am_hat_read(B->first, B->count)) {
                todo[nt].like = *B; todo[nt].v = rb_t[B->first].v[0]; todo[nt].part = 8; todo[nt++].f = f;
                for (int i = B->first; i < end; i++) rb_t[i].nrm = -1;
                gone = 1;
            }
            continue;
        }
        if (!other) B->rel = strchr(rm_opt(), 'q') ? 0 : px > 1000 ? 4 : px > 500 ? 3 : px > 250 ? 2 : 0;  // blouse and shoes in layers
        AmFig *g = NULL;
        for (int k = 0; k < nf && !g; k++) if (am_dist2(fig[k].at, at) < 1.5f * 1.5f) g = &fig[k];
        if (!g) {
            if (nf == 2) continue;
            g = &fig[nf++];
            memset(g, 0, sizeof(*g));
            memcpy(g->at, at, 12);
            g->f = f;
            g->ko = other ? B->ko : 0;
        }
        if (other) continue;
        for (int i = B->first; i < end; i++) {
            RbT *t = &rb_t[i];
            float u[3], v[3], lu = 1e9f, hu = 0, lv = 1e9f, hv = 0;
            for (int c = 0; c < 3; c++) { u[c] = t->v[c].u * 256; v[c] = t->v[c].v * 256; lu = fminf(lu, u[c]); hu = fmaxf(hu, u[c]); lv = fminf(lv, v[c]); hv = fmaxf(hv, v[c]); }
            t->nrm = 1 + AM_SKIN;
            if (lu > 185.5f && hu < 188 && lv > 23.5f && hv < 24.6f) am_note(g, 3, i, b);
            else if (lu > 39 && hu < 79 && hv < 49) am_note(g, 4, i, b);
            if (lv > 147.5f && hu < 152) am_note(g, 0, i, b);
            else if (lu > 148 && lv > 101 && hv < 193) { am_note(g, 2, i, b); t->nrm = 1 + AM_SATIN; }
            else if (lu > 71 && lv > 73 && hv < 101) { am_note(g, 1, i, b); t->nrm = 1 + AM_LEATHER; }
            else if ((hu < 136 && lv > 57 && hv < 148) || (lu > 206 && lv > 196)) t->nrm = 1 + AM_SHOE;
        }
    }
    for (int k = 0; k < nf; k++) for (int w = 0; w < 3; w++) {
        const AmFig *g = &fig[k];
        if (!(w == 0 ? am_skirt_read(g->tri[0], g->n[0]) : w == 1 ? am_belt_read(g->tri[1], g->n[1]) : am_bow_read(g->tri[2], g->n[2]))) continue;
        for (int i = 0; i < g->n[w]; i++) rb_t[g->tri[w][i]].nrm = -1;
        RbB like = rb_b[g->like[w]];
        am_like = rb_t[g->tri[w][0]].v[0];
        am_batch(&like, 1 << w, g->f);
        gone = 1;
    }
    for (int k = 0; k < nf; k++) {
        const AmFig *g = &fig[k];
        if (g->ko) { if (!strchr(rm_opt(), 'z')) ko_wrists(0, 0, g->ko == 2, g->at); continue; }
        if (!strchr(rm_opt(), 'z') && am_wrists(g->tri[3], g->n[3], g->tri[4], g->n[4], rb_n)) gone = 1;
    }
    if (!strchr(rm_opt(), 'y')) for (int b = 0; b + 1 < all; b++) {  // her face, whatever it shows
        RbB *B = &rb_b[b], *C = B + 1;
        if (!B->fig || B->count != 49 || C->count != 49 || B->ds.tex.w != 64 || B->ds.tex.h != 128 || B->ds.tex.addr != C->ds.tex.addr || B->ds.clut_id != C->ds.clut_id) continue;
        int hers = 0;
        for (int k = 0; k < nf; k++) if (am_dist2(fig[k].at, rb_t[B->first].v[0].wp) < 1.5f * 1.5f) hers = 1;
        if (!hers) continue;
        for (int i = B->first; i < B->first + 98; i++) rb_t[i].nrm = 1 + AM_FACE;
        B->count = 98;  // it comes in two halves with the same colours: one surface again, so that its middle is round as well
        C->first += 49; C->count = 0;
    }
    for (int i = 0; i < nt; i++) { am_like = todo[i].v; am_batch(&todo[i].like, todo[i].part, todo[i].f); }
    if (gone) am_drop();
}
