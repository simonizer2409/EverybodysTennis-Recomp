// The remastered look, part 3 (included by remaster_geo.inc): rounder shapes.
//
// The models of the PSP have few triangles, so heads, hair, pots and umbrellas have corners. Parts with one texture come
// one after the other; they are collected here, every triangle is divided and arched (curved PN triangles, Vlachos 2001).
// The curve of an edge depends on nothing but the edge, so its two triangles always meet:
//   - both sides have the same normals there: the surface goes on, the edge follows the normals
//   - a crease or a rim: it follows the line of creases it is part of; where that line has a corner it stays straight
//   - what lies close on a figure (a headband on hair, a strap on a cap) is lifted with the arch below it
// Boards, posts and houses stay as they are.

#define RB_MAX 30000  // triangles
#define RB_HASH 32768
#define RB_EHASH 65536
#define RB_PARTS 128
#define RB_GRID 16384
typedef struct { Vtx v[3]; float n[3][3], f[3], c[10][3], up[3], e1[3], e2[3], ee, ef, ff; int id[3], e[3], nrm, mark, zone, body, flat; } RbT;  // c: the curved triangle
typedef struct { DS ds; int first, count, cull, fig, l, own, rel, clut, flow, ko, kk; float thr, px; } RbB;  // a part: triangles with one state
typedef struct { int first, count, still, own; uint32_t where; float world[12]; } RbP;
typedef struct { int a, b, uses, crease; float na[3], nb[3], ca[3], cb[3]; uint32_t stamp; } RbE;  // ca, cb: the inner points of the curve
typedef struct { float p[3]; int nb, to[2], corner; uint32_t stamp; } RbV;
static RbT *rb_t;
static RbP rb_p[1024];
static RbB rb_b[RB_PARTS];
static struct { int tri, next; } *rb_cell;
static int *rb_grid, rb_ncell, rb_nb;
// The colour tables of the collected parts: the pool they come from is recycled whenever the queue is drawn in between.
static uint32_t rb_clut[RB_PARTS][512], rb_clut_of[RB_PARTS];
static void rb_clut_keep(int b, const DS *d) { if (d->clut32) memcpy(rb_clut[b], d->clut32, sizeof(rb_clut[0])); rb_clut_of[b] = g_clut_epoch; }
static void rb_clut_use(const uint32_t *copy, uint32_t of) {  // for g_ds
    if (!g_ds.clut32 || of == g_clut_epoch) return;
    g_ds.clut32 = NULL;
    uint32_t *t = clut_pool_alloc();
    memcpy(t, copy, sizeof(rb_clut[0]));
    g_ds.clut32 = t;
}
static int rk_drawn;  // the racket of remaster_racket.inc is in this queue; else the game draws its own one, with its own pictures
static _Thread_local struct {     // the lists of the part a thread prepares
    RbE *e; RbV *v; int *head; uint32_t stamp;
    int close[256], nnear, *seen_at, mark;  // seen_at: which triangles were looked at already for this one
} rb_own;
#define rb_e rb_own.e
#define rb_v rb_own.v
#define rb_head rb_own.head
#define rb_stamp rb_own.stamp
#define rb_near rb_own.close
#define rb_nnear rb_own.nnear
#define rb_seen_at rb_own.seen_at
#define rb_mark rb_own.mark
static int rb_np, *rb_next;
static float rb_view[12], rb_proj[16], rb_m[4][3], rb_eye[3];
// the screen the collected triangles are meant for: the game may have set another one (its writing has another depth) before they are drawn
static const uint8_t rb_reg[8] = { GE_VIEWPORTXSCALE, GE_VIEWPORTYSCALE, GE_VIEWPORTZSCALE, GE_VIEWPORTXCENTER, GE_VIEWPORTYCENTER, GE_VIEWPORTZCENTER, GE_OFFSETX, GE_OFFSETY };
static uint32_t rb_screen[8];
static int rb_same_screen(void) {
    for (int i = 0; i < 8; i++) if (rb_screen[i] != R(rb_reg[i])) return 0;
    return 1;
}
static const char *rm_opt(void);

// what the textures are for, learned from the picture before
static struct { uint32_t addr; float round; int known, l; } rb_mat[4096];
static int rb_slot(uint32_t addr) {  // its place in the list; two textures must not share one
    uint32_t h = (addr >> 4) * 2654435761u >> 20;
    for (uint32_t i = 0; i < 16; i++) { uint32_t k = (h + i) & 4095; if (rb_mat[k].addr == addr || !rb_mat[k].addr) return (int)k; }
    return (int)h;
}
static void rb_learn(uint32_t addr, int known, float round) {
    int h = rb_slot(addr);
    rb_mat[h].addr = addr; rb_mat[h].known = known; rb_mat[h].round = round;
}
// 0: leave the primitive alone, else the smallest cosine between faces that still counts as round (-1: the game has normals)
static int rb_racket(int type, int ntri, const VtxFmt *f) {  // small, lit, one stiff piece without normals
    if (f->nrm || f->wt || !(R(GE_LIGHTINGENABLE) & 1)) return 0;
    float lo[3], hi[3], d = 0;
    int c = type == 3 ? ntri * 3 : ntri + 2;
    for (int k = 0; k < 3; k++) lo[k] = hi[k] = g_vtx[0].wp[k];
    for (int i = 1; i < c; i++) for (int k = 0; k < 3; k++) { lo[k] = fminf(lo[k], g_vtx[i].wp[k]); hi[k] = fmaxf(hi[k], g_vtx[i].wp[k]); }
    for (int k = 0; k < 3; k++) d += (hi[k] - lo[k]) * (hi[k] - lo[k]);
    return d > 0.0001f && d < 1.5f;
}
static float rb_want(int type, int ntri, const VtxFmt *f) {
    if (!g_ds.P.ztest || !g_ds.P.zwrite || strchr(rm_opt(), 'r')) return 0;
    uint32_t a = g_ds.tex.addr;
    int h = rb_slot(a);
    if (rb_mat[h].addr != a) return 0;
    if (rb_mat[h].known) return f->nrm && rb_mat[h].round != 0 ? -1.f : rb_mat[h].round;
    if (f->nrm == 1 && (R(GE_LIGHTINGENABLE) & 1)) return -1.f;  // figures
    return rb_racket(type, ntri, f) ? 0.5f : 0;
}

static int rb_vert(const float *p) {
    uint32_t start = 0;
    for (int tr = 0; tr < 9; tr++) {  // 1..8: the same place just across the border of a cell
        int32_t q[3];
        int same = tr > 0;
        for (int k = 0; k < 3; k++) {
            float s = p[k] * 1000.f + 0.5f, d = tr ? ((tr - 1) >> k & 1 ? 0.03f : -0.03f) : 0;
            q[k] = (int32_t)floorf(s + d);
            if (q[k] != (int32_t)floorf(s)) same = 0;
        }
        if (same) continue;
        uint32_t h = ((uint32_t)q[0] * 73856093u ^ (uint32_t)q[1] * 19349663u ^ (uint32_t)q[2] * 83492791u);
        h = (h ^ h >> 15) & (RB_HASH - 1);
        while (rb_v[h].stamp == rb_stamp) {
            if (fabsf(rb_v[h].p[0] - p[0]) + fabsf(rb_v[h].p[1] - p[1]) + fabsf(rb_v[h].p[2] - p[2]) < 0.0007f) return (int)h;
            h = (h + 1) & (RB_HASH - 1);
        }
        if (!tr) start = h;
    }
    RbV *v = &rb_v[start];
    memset(v, 0, sizeof(*v));
    v->stamp = rb_stamp;
    memcpy(v->p, p, 12);
    rb_head[start] = -1;
    return (int)start;
}
static float dot3(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static float unit3(float *a) {
    float l = sqrtf(dot3(a, a));
    if (l > 0) for (int k = 0; k < 3; k++) a[k] /= l;
    return l;
}
static int rb_edge(int a, int b, const float *na, const float *nb) {
    if (a > b) { int t = a; a = b; b = t; const float *n = na; na = nb; nb = n; }
    uint32_t h = ((uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u);
    h = (h ^ h >> 15) & (RB_EHASH - 1);
    for (; rb_e[h].stamp == rb_stamp; h = (h + 1) & (RB_EHASH - 1)) {
        RbE *e = &rb_e[h];
        if (e->a != a || e->b != b) continue;
        e->uses++;
        if (fabsf(dot3(e->na, na)) < 0.97f || fabsf(dot3(e->nb, nb)) < 0.97f) e->crease = 1;
        return (int)h;
    }
    RbE *e = &rb_e[h];
    memset(e, 0, sizeof(*e));
    e->stamp = rb_stamp; e->a = a; e->b = b; e->uses = 1;
    memcpy(e->na, na, 12); memcpy(e->nb, nb, 12);
    return (int)h;
}
// the direction of the crease at a corner, towards q; 0: it ends or bends sharply there
static int rb_line(const RbV *v, const float *q, float *t) {
    if (v->nb != 2) return 0;
    const float *a = rb_v[v->to[0]].p, *b = rb_v[v->to[1]].p;
    float x[3], y[3], z[3];
    for (int k = 0; k < 3; k++) { x[k] = v->p[k] - a[k]; y[k] = b[k] - v->p[k]; z[k] = q[k] - v->p[k]; }
    float lx = unit3(x), ly = unit3(y);
    if (lx <= 0 || ly <= 0 || dot3(x, y) < 0.6f) return 0;
    for (int k = 0; k < 3; k++) t[k] = x[k] * ly + y[k] * lx;  // the shorter side counts more
    unit3(t);
    if (dot3(t, z) < 0) for (int k = 0; k < 3; k++) t[k] = -t[k];
    return 1;
}
static void am_rim_find(void);
static void am_rim_curve(const RbT *t, int k, const float *p, const float *q, float *ca, float *cb);
static int ko_shared(const RbB *B, const float *p, const float *q);
static int ko_puffed(const RbT *t, int ko);
static void ko_rim_find(void);
static int ko_rim_at(const float *p, const float *q, float *t);
static void rb_curves(const RbB *B) {
    // creases and rims meet at their corners
    for (int i = B->first * 3; i < (B->first + B->count) * 3; i++) {
        RbE *e = &rb_e[rb_t[i / 3].e[i % 3]];
        if (e->uses == 1 && !(B->ko && B->ko < 3 && ko_shared(B, rb_v[e->a].p, rb_v[e->b].p))) e->crease = 1;
        if (e->crease != 1) continue;
        e->crease = 2;
        for (int k = 0; k < 2; k++) {
            RbV *v = &rb_v[k ? e->b : e->a];
            if (v->nb < 2) v->to[v->nb] = k ? e->a : e->b;
            v->nb++;
        }
    }
    for (int i = B->first * 3; i < (B->first + B->count) * 3; i++) {
        RbE *e = &rb_e[rb_t[i / 3].e[i % 3]];
        if (e->crease == 3) continue;
        const float *p = rb_v[e->a].p, *q = rb_v[e->b].p;
        float d[3], len;
        for (int k = 0; k < 3; k++) { d[k] = q[k] - p[k]; e->ca[k] = p[k] + d[k] / 3; e->cb[k] = q[k] - d[k] / 3; }
        len = sqrtf(dot3(d, d));
        if (e->crease == 2 && B->rel < 0) {  // her hair comes in parts that are arched one by one: straight, their borders meet
            if (B->rel < -1) am_rim_curve(&rb_t[i / 3], i % 3, p, q, e->ca, e->cb);
        }
        else if (e->crease == 2) {
            float t[3];
            if ((B->ko && ko_rim_at(p, q, t)) || rb_line(&rb_v[e->a], q, t)) for (int k = 0; k < 3; k++) e->ca[k] = p[k] + t[k] * len / 3;
            if ((B->ko && ko_rim_at(q, p, t)) || rb_line(&rb_v[e->b], p, t)) for (int k = 0; k < 3; k++) e->cb[k] = q[k] + t[k] * len / 3;
        } else {
            float a = dot3(d, e->na), b = -dot3(d, e->nb), m = 0.6f * len;
            a = a > m ? m : a < -m ? -m : a; b = b > m ? m : b < -m ? -m : b;
            for (int k = 0; k < 3; k++) { e->ca[k] -= a * e->na[k] / 3; e->cb[k] -= b * e->nb[k] / 3; }
        }
        e->crease = 3;
    }
    for (int i = B->first; i < B->first + B->count; i++) {
        RbT *t = &rb_t[i];
        float (*c)[3] = t->c;  // 300 030 003  210 120  021 012  102 201  111
        for (int k = 0; k < 3; k++) {
            memcpy(c[k], t->v[k].wp, 12);
            const RbE *e = &rb_e[t->e[k]];
            int turn = e->a != t->id[k];
            memcpy(c[3 + k * 2], turn ? e->cb : e->ca, 12);
            memcpy(c[4 + k * 2], turn ? e->ca : e->cb, 12);
        }
        for (int k = 0; k < 3; k++) {
            float m = (c[3][k] + c[4][k] + c[5][k] + c[6][k] + c[7][k] + c[8][k]) / 6, v = (c[0][k] + c[1][k] + c[2][k]) / 3;
            c[9][k] = m + (m - v) / 2;
        }
    }
}
// how far the arch moves the place a, b, d of the triangle
static void rb_arch(const RbT *t, float a, float b, float d, float *g) {
    float w[10] = { a * a * a, b * b * b, d * d * d, 3 * a * a * b, 3 * a * b * b, 3 * b * b * d, 3 * b * d * d, 3 * d * d * a, 3 * d * a * a, 6 * a * b * d };
    for (int k = 0; k < 3; k++) {
        g[k] = -(t->c[0][k] * a + t->c[1][k] * b + t->c[2][k] * d);
        for (int q = 0; q < 10; q++) g[k] += w[q] * t->c[q][k];
    }
}

// figures are clothed in layers: which triangles are near a place?
#define RB_CELL 0.08f
#define RB_NEAR 0.03f
static uint32_t rb_gridh(int x, int y, int z) {
    uint32_t h = (uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)z * 83492791u;
    return (h ^ h >> 14) & (RB_GRID - 1);
}
static inline int rb_floor(float x) { int i = (int)x; return i - (x < (float)i); }
static int rb_box(const RbT *t, float room, int *lo, int *hi) {
    int n = 1;
    for (int k = 0; k < 3; k++) {
        float a = t->v[0].wp[k], b = t->v[1].wp[k], c = t->v[2].wp[k];
        lo[k] = rb_floor((fminf(a, fminf(b, c)) - room) / RB_CELL);
        hi[k] = rb_floor((fmaxf(a, fmaxf(b, c)) + room) / RB_CELL);
        n *= hi[k] - lo[k] + 1;
        if (n > 200 || n <= 0) return 0;
    }
    return n;
}
static void rb_fill_grid(void) {
    memset(rb_grid, 0xFF, sizeof(int) * RB_GRID);
    rb_ncell = 0;
    for (int p = 0; p < rb_nb; p++) {
        if (!rb_b[p].fig || rb_b[p].l < 2) continue;
        for (int i = rb_b[p].first; i < rb_b[p].first + rb_b[p].count; i++) {
            RbT *t = &rb_t[i];
            int lo[3], hi[3], n = rb_box(t, RB_NEAR, lo, hi);
            memcpy(t->up, t->f, 12);
            if (unit3(t->up) < 1e-9f) continue;
            if (dot3(t->up, t->n[0]) + dot3(t->up, t->n[1]) + dot3(t->up, t->n[2]) < 0) for (int k = 0; k < 3; k++) t->up[k] = -t->up[k];
            for (int k = 0; k < 3; k++) { t->e1[k] = t->v[1].wp[k] - t->v[0].wp[k]; t->e2[k] = t->v[2].wp[k] - t->v[0].wp[k]; }
            float ee = dot3(t->e1, t->e1), ef = dot3(t->e1, t->e2), ff = dot3(t->e2, t->e2), det = ee * ff - ef * ef;
            if (det <= 0) continue;
            t->ee = ee / det; t->ef = ef / det; t->ff = ff / det;
            float rise = 0;  // flat ones lift nothing
            for (int q = 3; q < 9; q++) { float d[3]; for (int k = 0; k < 3; k++) d[k] = t->c[q][k] - t->v[0].wp[k]; rise = fmaxf(rise, dot3(d, t->up)); }
            if (rise < 0.0004f) continue;
            if (!n || rb_ncell + n > RB_MAX * 24) continue;
            for (int x = lo[0]; x <= hi[0]; x++) for (int y = lo[1]; y <= hi[1]; y++) for (int z = lo[2]; z <= hi[2]; z++) {
                uint32_t h = rb_gridh(x, y, z);
                rb_cell[rb_ncell].tri = i; rb_cell[rb_ncell].next = rb_grid[h];
                rb_grid[h] = rb_ncell++;
            }
        }
    }
}
static void rb_find_near(const RbB *B, int i) {
    int lo[3], hi[3];
    rb_nnear = 0;
    if (!rb_ncell || !B->fig || !rb_box(&rb_t[i], 0, lo, hi)) return;
    if (!rb_seen_at) rb_seen_at = calloc(RB_MAX, sizeof(int));
    int mark = ++rb_mark;
    for (int x = lo[0]; x <= hi[0]; x++) for (int y = lo[1]; y <= hi[1]; y++) for (int z = lo[2]; z <= hi[2]; z++)
        for (int c = rb_grid[rb_gridh(x, y, z)]; c >= 0; c = rb_cell[c].next) {
            int j = rb_cell[c].tri;
            if (rb_seen_at[j] == mark || (j >= B->first && j < B->first + B->count)) continue;
            rb_seen_at[j] = mark;
            const RbT *a = &rb_t[j], *b = &rb_t[i];  // too far above, below or beside it?
            float s[3], v[3], w[3], q[3][3];
#define RB_ALL(x, op, y) (x[0] op y && x[1] op y && x[2] op y)
            for (int c = 0; c < 3; c++) {
                for (int k = 0; k < 3; k++) q[c][k] = b->v[c].wp[k] - a->v[0].wp[k];
                s[c] = dot3(q[c], a->up);
            }
            if (RB_ALL(s, <, -0.004f) || RB_ALL(s, >, RB_NEAR)) continue;  // most of them
            if (a->body && B->ko && B->ko < 3 && !ko_puffed(b, B->ko)) continue;  // two parts of one skirt lie beside each other, not on each other
            for (int c = 0; c < 3; c++) {
                float qe = dot3(q[c], a->e1), qf = dot3(q[c], a->e2);
                v[c] = a->ff * qe - a->ef * qf; w[c] = a->ee * qf - a->ef * qe;
            }
            if (RB_ALL(v, <, -0.02f) || RB_ALL(w, <, -0.02f) ||
                (v[0] + w[0] > 1.02f && v[1] + w[1] > 1.02f && v[2] + w[2] > 1.02f)) continue;
            if (rb_nnear < 256) rb_near[rb_nnear++] = j;
        }
}
// p: a place before the arch, g: its arch, made larger where the surface right below it rises more
static void rb_lift(const float *p, float *g) {
    float best = 0, dir[3] = { 0 };
    for (int i = 0; i < rb_nnear; i++) {
        const RbT *t = &rb_t[rb_near[i]];
        const float *a = t->v[0].wp, *n = t->up;
        float q[3] = { p[0] - a[0], p[1] - a[1], p[2] - a[2] }, s = dot3(q, n);
        if (s < -0.004f || s > RB_NEAR) continue;
        float qe = dot3(q, t->e1), qf = dot3(q, t->e2), v = t->ff * qe - t->ef * qf, w = t->ee * qf - t->ef * qe, u = 1 - v - w;
        if (u < -0.02f || v < -0.02f || w < -0.02f) continue;
        float h[3];
        rb_arch(t, u, v, w, h);
        float up = (dot3(h, n) - dot3(g, n)) * (s < RB_NEAR * 0.5f ? 1.f : (RB_NEAR - s) / (RB_NEAR * 0.5f));
        if (up > best) { best = up; memcpy(dir, n, 12); }
    }
    for (int k = 0; k < 3; k++) g[k] += best * dir[k];
}
// the corners of triangle t divided into l x l; o: (l + 1) * (l + 2) / 2 places
static void rb_divide(const RbT *t, int l, Vtx *o) {
    for (int i = 0; i <= l; i++) for (int j = 0; j <= i; j++, o++) {
        float b = (float)(i - j) / l, d = (float)j / l, a = (float)(l - i) / l;
        const float *x = &t->v[0].x, *y = &t->v[1].x, *z = &t->v[2].x;
        float *r = &o->x, n[3];
        for (int k = 0; k < (int)(sizeof(Vtx) / sizeof(float)); k++) r[k] = x[k] * a + y[k] * b + z[k] * d;
        for (int k = 0; k < 3; k++) n[k] = t->n[0][k] * a + t->n[1][k] * b + t->n[2][k] * d;
        if (unit3(n) > 0) memcpy(o->wn, n, 12); else memcpy(o->wn, t->f, 12);
        int corner = i == 0 || (i == l && (j == 0 || j == l));
        if (corner && !rb_nnear) continue;
        float g[3] = { 0 };
        if (!corner) rb_arch(t, a, b, d, g);
        if (rb_nnear) rb_lift(o->wp, g);
        for (int k = 0; k < 3; k++) o->wp[k] += g[k];
        for (int q = 0; q < 4; q++) r[q] += g[0] * rb_m[q][0] + g[1] * rb_m[q][1] + g[2] * rb_m[q][2];
    }
}
static int rb_at(int i, int j) { return i * (i + 1) / 2 + j; }
static int rb_sub(int l, int n, int *q) {  // corners of the n-th small triangle; 0: no more
    int i = 0;
    while (n >= 2 * i + 1) n -= 2 * i++ + 1;
    if (i >= l) return 0;
    int j = n >> 1;
    if (n & 1) { q[0] = rb_at(i, j); q[1] = rb_at(i + 1, j + 1); q[2] = rb_at(i, j + 1); }
    else { q[0] = rb_at(i, j); q[1] = rb_at(i + 1, j); q[2] = rb_at(i + 1, j + 1); }
    return 1;
}
static int rb_away(const RbT *t) {  // beside the picture, with some room for the arch
    for (int k = 0; k < 4; k++) {
        int out = 1;
        for (int c = 0; c < 3; c++) { const float *p = &t->v[c].x; if (!((k & 1 ? -p[k >> 1] : p[k >> 1]) > p[3] * 1.3f + 0.2f)) out = 0; }
        if (out) return 1;
    }
    return t->v[0].w < 0 && t->v[1].w < 0 && t->v[2].w < 0;
}
static CastG *rm_cast_group(int corners);
static void rm_keep_prim(int first, int count, int group, uint32_t where);

#define AM_FLOW 1024
static float am_fl[AM_FLOW][7][2];  // how far the inner points of the cubic are from the straight picture; order as in RbT.c, from 3
static int am_fln;
static void am_flow(const RbB *B, int at);
static int am_flow_room(const RbB *B);
static void am_flow_at(int n, int l, int ko, Vtx *o);
static void rb_prepare(RbB *B) {  // corners, normals, curves and how far they rise on the screen; several threads, each its own part
    B->px = 0;
    if (B->own) return;  // a shape of mine, finished
    if (!rb_e) { rb_e = calloc(RB_EHASH, sizeof(RbE)); rb_v = calloc(RB_HASH, sizeof(RbV)); rb_head = malloc(sizeof(int) * RB_HASH); }
    if (!++rb_stamp) { memset(rb_v, 0, sizeof(RbV) * RB_HASH); memset(rb_e, 0, sizeof(RbE) * RB_EHASH); rb_stamp = 1; }
    int end = B->first + B->count;
    for (int i = B->first; i < end; i++) {
        RbT *t = &rb_t[i];
        for (int k = 0; k < 3; k++) { int d = t->id[k] = rb_vert(t->v[k].wp); rb_next[i * 3 + k] = rb_head[d]; rb_head[d] = i * 3 + k; }
        float e[3], f[3];
        for (int k = 0; k < 3; k++) { e[k] = t->v[1].wp[k] - t->v[0].wp[k]; f[k] = t->v[2].wp[k] - t->v[0].wp[k]; }
        t->f[0] = e[1] * f[2] - e[2] * f[1]; t->f[1] = e[2] * f[0] - e[0] * f[2]; t->f[2] = e[0] * f[1] - e[1] * f[0];
        t->mark = 0;
    }
    for (int i = B->first; i < end; i++) {
        RbT *t = &rb_t[i];
        for (int k = 0; k < 3; k++) {
            if (t->nrm) { memcpy(t->n[k], t->v[k].wn, 12); continue; }
            float s[3] = { 0 }, a = sqrtf(dot3(t->f, t->f));
            for (int c = rb_head[t->id[k]]; c >= 0; c = rb_next[c]) {
                const float *f = rb_t[c / 3].f;
                float b = sqrtf(dot3(f, f)), d = dot3(t->f, f);
                if (a > 0 && b > 0 && fabsf(d) >= B->thr * a * b) for (int q = 0; q < 3; q++) s[q] += d < 0 ? -f[q] : f[q];
            }
            if (unit3(s) <= 0) { s[0] = s[2] = 0; s[1] = -1; }
            memcpy(t->n[k], s, 12);
        }
        for (int k = 0; k < 3; k++) t->e[k] = rb_edge(t->id[k], t->id[(k + 1) % 3], t->n[k], t->n[(k + 1) % 3]);
    }
    rb_curves(B);
    if (B->flow >= 0) am_flow(B, B->flow);
    // As fine as the arch shows on the screen: divided by l, an edge that rises by h is off by h / l / l at most.
    double sum = 0;
    int cnt = 0;
    for (int i = B->first; i < end; i++) {
        const RbT *t = &rb_t[i];
        if (rb_away(t)) continue;
        for (int k = 0; k < 3; k++) {
            float w = 0.5f * (t->v[k].w + t->v[(k + 1) % 3].w), g[3];
            if (w < 0.05f) continue;
            rb_arch(t, k == 1 ? 0 : 0.5f, k == 2 ? 0 : 0.5f, k == 0 ? 0 : 0.5f, g);
            float x = dot3(g, rb_m[0]) / w * 240.f, y = dot3(g, rb_m[1]) / w * 136.f, h = x * x + y * y;
            if (h < 0.0025f) continue;  // flat
            sum += h;
            cnt++;
        }
    }
    if (cnt) B->px = (rm_lite() ? 1.0f : 1.6f) * sqrtf((float)(sum / cnt)) * gpu_res();
}
static void rb_fineness(RbB *B) {
    if (B->own) { B->l = 1; return; }
    float px = B->px;
    B->l = B->rel < 0 ? -B->rel : 1;  // strands need some places along them
    if (px <= 0) return;
    while (B->l < (rm_lite() ? 4 : 6) && B->l * B->l * 0.6f < px) B->l++;
    // stays as fine as before until it is clearly smaller: a camera that moves a little must not make it change to and fro
    int *was = &rb_mat[rb_slot(B->ds.tex.addr)].l;
    while (B->l < *was && B->l * B->l * 0.35f < px) B->l++;
    *was = B->l;
}
static int am_fl_skin(const RbT *t);
static int ko_skirted(const RbT *t);
static void rb_shadows(const RbP *p) {  // always the same number of triangles, rm_keep_prim knows the things by it
    static const int part[4][3] = { { 0, 3, 5 }, { 3, 1, 4 }, { 5, 4, 2 }, { 3, 4, 5 } };
    CastG *g = rm_cast_group(p->count * 12);
    if (!g) return;
    int first = g_ncast;
    for (int k = 0; k < p->count; k++) {
        const RbT *t = &rb_t[p->first + k];
        CastV o[6];  // the corners and the middles of the edges
        for (int c = 0; c < 3; c++) {
            const Vtx *a = &t->v[c], *b = &t->v[(c + 1) % 3];
            for (int q = 0; q < 3; q++) {
                o[c].w[q] = a->wp[q];
                o[3 + c].w[q] = 0.125f * (a->wp[q] + b->wp[q]) + 0.375f * (t->c[3 + c * 2][q] + t->c[4 + c * 2][q]);
            }
            o[c].uv[0] = a->u; o[c].uv[1] = a->v;
            o[c].col = o[3 + c].col = rm_colour(a);
            o[3 + c].uv[0] = 0.5f * (a->u + b->u); o[3 + c].uv[1] = 0.5f * (a->v + b->v);
        }
        if (t->body && !am_fl_skin(t)) for (int c = 0; c < 3; c++) for (int q = 0; q < 3; q++) {  // folds go into the skirt: it must not shade its own valleys
            float in = ko_skirted(t) ? (t->body == 1 ? 0.055f : 0.030f) : t->body == 2 && t->zone == 7 ? -0.016f : 0.012f;  // the apron hangs in front of the skirt
            o[c].w[q] -= in * t->n[c][q];
            o[3 + c].w[q] -= 0.5f * in * (t->n[c][q] + t->n[(c + 1) % 3][q]);
        }
        if (t->flat) for (int c = 0; c < 6; c++) memcpy(o[c].w, t->v[0].wp, 12);  // built anew by remaster_jewel.inc: the flat one must not shade it
        for (int n = 0; n < 12; n++) g_cast[g_ncast++] = o[part[n / 3][n % 3]];
    }
    g->count = g_ncast - g->first;
    memcpy(g_ge.world, p->world, sizeof(p->world));
    if (p->still) rm_keep_prim(first, g_ncast - first, g_ncastg - 1, p->where);
}
static void am_flush(void);
static void am_relief(const Vtx *x, const Vtx *y, const Vtx *z, int k);
static int am_hole(const Vtx *x, const Vtx *y, const Vtx *z, int k);
static void am_gaps(void);
static void kj_all(void);
static int ko_draw(int tex, int zone, const Vtx *x, const Vtx *y, const Vtx *z, int fine);
static int ko_cost(const RbB *B);
static void am_hair(const Vtx *of, const Vtx *x, const Vtx *y, const Vtx *z);
static int rb_outside(const Vtx *x, const Vtx *y, const Vtx *z) {  // clearly beside the picture (with room for wide screens and raised parts)
    if (x->w < 0.05f || y->w < 0.05f || z->w < 0.05f) return 0;
    const Vtx *v[3] = { x, y, z };
    int out = 15;
    for (int k = 0; k < 3; k++) {
        float a = v[k]->w * 1.5f, b = v[k]->w * 1.2f;
        out &= (v[k]->x > a) | (v[k]->x < -a) << 1 | (v[k]->y > b) << 2 | (v[k]->y < -b) << 3;
    }
    return out != 0;
}
static int rb_seen(const RbB *B) {  // how many of its triangles are in the picture
    int n = 0;
    for (int i = B->first; i < B->first + B->count; i++) n += !rb_outside(&rb_t[i].v[0], &rb_t[i].v[1], &rb_t[i].v[2]);
    return n;
}
static void rb_draw(const RbB *B, int i) {
    Vtx o[28];
    SV s[28];
    RV r[28];
    const RbT *t = &rb_t[i];
    int m = B->l;
    if (!B->own && rb_away(t)) return;
    if (rb_outside(&t->v[0], &t->v[1], &t->v[2])) return;
    if (t->nrm && B->cull && B->fig) {  // its back, also after the arch
        int back = 1;
        for (int k = 0; k < 3; k++) {
            float e[3] = { rb_eye[0] - t->v[k].wp[0], rb_eye[1] - t->v[k].wp[1], rb_eye[2] - t->v[k].wp[2] };
            unit3(e);
            if (dot3(e, t->n[k]) > -0.4f) back = 0;
        }
        if (back) return;
    }
    if (B->own && B->own < 10) rk_drawn = 1;
    if (B->own) for (int k = 0; k < 3; k++) { o[k] = t->v[k]; memcpy(o[k].wn, t->n[k], 12); }
    else { rb_find_near(B, i); rb_divide(t, m, o); if (B->flow >= 0) am_flow_at(B->flow + i - B->first, m, B->ko, o); }
    rb_nnear = 0;
    g_rm_nrm = t->nrm;
    int num = (m + 1) * (m + 2) / 2, front = 1;  // front: nothing to cut off, every corner is worked out only once
    for (int k = 0; k < num; k++) if (o[k].w < 1e-3f || o[k].z + o[k].w < 0) front = 0;
    if (front) for (int k = 0; k < num; k++) {
        to_screen(&o[k], &s[k], 0);
        rm_corner(&r[k], &o[k], &o[k]);
        r[k].n[3] = RM_NRMW(t->nrm);
    }
    for (int n = 0, q[3]; rb_sub(m, n, q); n++) {
        const Vtx *x = &o[q[0]], *y = &o[q[1]], *z = &o[q[2]];
        if (B->rel < -1) am_hair(t->v, x, y, z);
        if (B->rel > 0) { am_relief(x, y, z, B->rel); if (am_hole(x, y, z, B->rel)) continue; }
        if (B->ko) { if (B->ko == 1 && am_hole(x, y, z, B->kk)) continue; if (ko_draw(B->ko - 1, t->zone, x, y, z, B->kk)) continue; }
        if (B->cull && x->w > 0 && y->w > 0 && z->w > 0) {
            float ax = x->x / x->w, ay = x->y / x->w;
            float d = (y->x / y->w - ax) * (z->y / z->w - ay) - (y->y / y->w - ay) * (z->x / z->w - ax);
            if (B->cull == 2 ? d <= 0 : d > 0) continue;
        }
        int turn = 0;
        if (!t->nrm) {  // a normal without a known side looks at the eye
            float a[3], b[3], c[3];
            for (int k = 0; k < 3; k++) { a[k] = y->wp[k] - x->wp[k]; b[k] = z->wp[k] - x->wp[k]; c[k] = rb_eye[k] - x->wp[k]; }
            float f[3] = { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0] };
            turn = dot3(f, c) < 0;
        }
        if (front) {
            emit_tri(&s[q[0]], &s[q[1]], &s[q[2]], 0, &s[q[2]]);
            CmdR *e = last_cmdr();
            e->kind = x->lit > 0.5f ? 2 : 1;
            for (int k = 0; k < 3; k++) {
                e->v[k] = r[q[k]];
                if (turn) for (int c = 0; c < 3; c++) e->v[k].n[c] = (int16_t)-e->v[k].n[c];
            }
            continue;
        }
        Vtx v[3] = { *x, *y, *z };
        if (turn) for (int k = 0; k < 9; k++) v[k / 3].wn[k % 3] = -v[k / 3].wn[k % 3];
        draw_tri_clip(&v[0], &v[1], &v[2], 0, 0, &v[2]);
    }
}
// The triangles of all parts are divided on several threads. Every thread keeps what it made, piece by piece; then the
// pieces are copied into the queue in the order the game drew them.
#define RB_PIECE 12
typedef struct { int b, first, count, who, at, n, dst, state; } RbW;
static RbW *rb_w;
static int rb_nw;
static Rec rb_rec[JOB_MAX];
static void rb_job_draw(int k) {
    t_rec = &rb_rec[k];
    t_rec->n = t_rec->ymax = 0;
    for (int i; (i = next_part()) < rb_nw;) {
        RbW *w = &rb_w[i];
        const RbB *B = &rb_b[w->b];
        S = &B->ds;
        w->who = k; w->at = t_rec->n;
        for (int t = w->first; t < w->first + w->count; t++) rb_draw(B, t);
        w->n = t_rec->n - w->at;
    }
    S = &g_ds;
    t_rec = NULL;
}
static void rb_job_copy(int k) {
    (void)k;
    for (int i; (i = next_part()) < rb_nw;) {
        const RbW *w = &rb_w[i];
        if (!w->n) continue;
        const Rec *t = &rb_rec[w->who];
        memcpy(&g_cmds[w->dst], &t->c[w->at], sizeof(Cmd) * (size_t)w->n);
        memcpy(&g_cmdr[w->dst], &t->r[w->at], sizeof(CmdR) * (size_t)w->n);
        for (int c = w->dst; c < w->dst + w->n; c++) g_cmds[c].state = (uint16_t)w->state;
    }
}
static void am_boxes(void);
static void ko_boxes(void);
static void rb_draw_all(void) {
    if (!rb_w) rb_w = malloc(sizeof(RbW) * (RB_MAX / RB_PIECE + RB_PARTS + 1));
    rb_nw = 0;
    for (int b = 0; b < rb_nb; b++) for (int i = 0; i < rb_b[b].count; i += RB_PIECE) {
        int n = rb_b[b].count - i;
        rb_w[rb_nw++] = (RbW){ b, rb_b[b].first + i, n < RB_PIECE ? n : RB_PIECE };
    }
    am_boxes();
    ko_boxes();
    rm_opt();
    run_job(rb_job_draw);
#ifdef RB_CHECK
    {
        static Rec one; static int runs, bad, most; int at = 0;
        t_rec = &one; one.n = 0;
        for (int b = 0; b < rb_nb; b++) { S = &rb_b[b].ds; for (int i = rb_b[b].first; i < rb_b[b].first + rb_b[b].count; i++) rb_draw(&rb_b[b], i); }
        S = &g_ds; t_rec = NULL;
        int all_ = 0;
        for (int i = 0; i < rb_nw; i++) all_ += rb_w[i].n;
        if (all_ != one.n) bad++;
        else for (int i = 0; i < rb_nw; i++) for (int q = 0; q < rb_w[i].n; q++, at++) {
            const Cmd *x = &rb_rec[rb_w[i].who].c[rb_w[i].at + q], *y = &one.c[at];
            const CmdR *u = &rb_rec[rb_w[i].who].r[rb_w[i].at + q], *v = &one.r[at];
            if (x->y0 != y->y0 || x->y1 != y->y1 || memcmp(x->v, y->v, sizeof(x->v)) || memcmp(&x->fv, &y->fv, sizeof(SV)) || u->kind != v->kind || memcmp(u->v, v->v, sizeof(u->v))) bad++;
        }
        if (one.n > most) most = one.n;
        if (++runs % 300 == 0) log_msg("rb check: %d runs, %d differences, most %d", runs, bad, most);
    }
#endif
    int all = 0, w = 0;
    for (int i = 0; i < rb_nw; i++) all += rb_w[i].n;
    // the queue may have to be drawn in between: then one after the other
    int room = g_ncmds + all <= MAX_CMDS && g_nstates + rb_nb < MAX_STATES && (g_res == 1 || g_ntg + 2 * rb_nb + 2 <= MAX_TGT) && g_clut_pool_n + rb_nb < CLUT_POOL;
    for (int b = 0, p = 0; b < rb_nb; b++) {
        const RbB *B = &rb_b[b];
        g_ds = B->ds;
        rb_clut_use(rb_clut[B->clut], rb_clut_of[B->clut]);
        for (; p < rb_np && rb_p[p].first < B->first + B->count; p++) if (!rb_p[p].own && rb_p[p].count) rb_shadows(&rb_p[p]);
        for (int made = 0; w < rb_nw && rb_w[w].b == b; w++) {
            RbW *W = &rb_w[w];
            if (!W->n) continue;
            if (room) {
                if (!made++) queue_state();
                W->state = g_nstates - 1; W->dst = g_ncmds;
                g_ncmds += W->n;
                continue;
            }
            const Rec *t = &rb_rec[W->who];
            for (int i = W->at; i < W->at + W->n; i++) {
                Cmd *c = new_cmd(t->c[i].kind);
                int state = c->state;
                *c = t->c[i];
                c->state = (uint16_t)state;
                g_cmdr[g_ncmds - 1] = t->r[i];
                if (c->y1 > g_queue_ymax) g_queue_ymax = c->y1;
            }
        }
    }
    if (!room) return;
    for (int k = 0; k < JOB_MAX; k++) if (rb_rec[k].ymax > g_queue_ymax) g_queue_ymax = rb_rec[k].ymax;
    run_job(rb_job_copy);
}
static void rb_job_prepare(int k) {
    (void)k;
    for (int i; (i = next_part()) < rb_nb;) rb_prepare(&rb_b[i]);
}
static void rb_prepare_all(void) {
    for (int i = 0; i < rb_nb; i++) { RbB *B = &rb_b[i]; B->flow = !B->own && (B->rel < -1 || (B->ko && B->ko < 3)) ? am_flow_room(B) : -1; }
    rm_opt();
    run_job(rb_job_prepare);
#ifdef RB_CHECK
    {
        static RbT *was; static float fl[AM_FLOW][7][2]; static float px[RB_PARTS]; static int runs, bad;
        if (!was) was = malloc(sizeof(RbT) * RB_MAX);
        memcpy(was, rb_t, sizeof(RbT) * (size_t)rb_n); memcpy(fl, am_fl, sizeof(fl));
        for (int i = 0; i < rb_nb; i++) { px[i] = rb_b[i].px; rb_prepare(&rb_b[i]); bad += px[i] != rb_b[i].px; }
        if (memcmp(was, rb_t, sizeof(RbT) * (size_t)rb_n) || memcmp(fl, am_fl, sizeof(fl))) bad++;
        if (++runs % 300 == 0) log_msg("prepare check: %d runs, %d differences, %d parts, %d triangles", runs, bad, rb_nb, rb_n);
    }
#endif
    for (int i = 0; i < rb_nb; i++) rb_fineness(&rb_b[i]);
}
static void rb_flush(void) {
    if (!rb_n || rb_busy) return;
    rb_busy = 1;
    DS now = g_ds;
    static uint32_t now_clut[512];
    uint32_t now_of = g_clut_epoch;
    if (now.clut32) memcpy(now_clut, now.clut32, sizeof(now_clut));
    float world[12];
    int nrm_was = g_rm_nrm, all, finer;
    memcpy(world, g_ge.world, sizeof(world));
    uint32_t screen[8];
    for (int i = 0; i < 8; i++) { screen[i] = R(rb_reg[i]); R(rb_reg[i]) = rb_screen[i]; }
    rb_nnear = 0;
    am_fln = 0;
    am_flush();
    am_rim_find();
    ko_rim_find();
    rb_prepare_all();
    int seen[RB_PARTS], same = 1, fine = 1;
    for (int i = 0; i < rb_nb; i++) if (rb_b[i].ko == 1 || rb_b[i].ko == 2) { same = rb_b[i].l > same ? rb_b[i].l : same; fine = rb_b[i].kk > fine ? rb_b[i].kk : fine; }
    for (int i = 0; i < rb_nb; i++) { seen[i] = rb_seen(&rb_b[i]); if (rb_b[i].ko == 1 || rb_b[i].ko == 2) { rb_b[i].l = same; rb_b[i].kk = fine; } }  // her body comes in pieces: folds meet only where all are as fine
    do {  // never more than the queue holds
        all = g_ncmds; finer = 0;
        for (int i = 0; i < rb_nb; i++) all += seen[i] * rb_b[i].l * rb_b[i].l * ((rb_b[i].rel < -1 ? 6 : rb_b[i].rel > 0 ? 3 : 1) + (rb_b[i].ko ? ko_cost(&rb_b[i]) : 0));
        if (all > MAX_CMDS - 18000) for (int i = 0; i < rb_nb; i++) { if (rb_b[i].l > (rb_b[i].rel < 0 ? -rb_b[i].rel : 1)) { rb_b[i].l--; finer = 1; } else if (rb_b[i].kk > 1) { rb_b[i].kk--; finer = 1; } }
    } while (finer);
    for (int i = 0; i < rb_nb; i++) if (rb_b[i].rel > 0) { int k = (rb_b[i].l + (rm_lite() ? 5 : 9)) / rb_b[i].l; if (rb_b[i].rel > k) rb_b[i].rel = k; }  // layers: ten steps along an edge are enough
    rb_fill_grid();
    rb_draw_all();
    am_gaps();
    kj_all();
    g_ds = now;
    rb_clut_use(now_clut, now_of);
    g_rm_nrm = nrm_was;
    for (int i = 0; i < 8; i++) R(rb_reg[i]) = screen[i];
    memcpy(g_ge.world, world, sizeof(world));
    rb_n = rb_np = rb_nb = 0;
    rb_busy = 0;
}

// Floats, poles and arms of the boats are three-sided bars, six corners each: here they become round.
#define RM_BOAT 0.51f
static uint8_t rb_skip[MAXV];  // triangles that are drawn already
static void rb_bar(int *pt, int type, int ntri, const int *own) {  // its corners in g_vtx
    enum { N = 12, M = 4 };
    float best = -1, ax[3], at[6];
    for (int i = 0; i < 6; i++) for (int j = 0; j < i; j++) {
        float d[3];
        for (int k = 0; k < 3; k++) d[k] = g_vtx[pt[i]].wp[k] - g_vtx[pt[j]].wp[k];
        if (dot3(d, d) > best) { best = dot3(d, d); memcpy(ax, d, 12); }
    }
    unit3(ax);
    int o[6] = { 0, 1, 2, 3, 4, 5 };
    for (int i = 0; i < 6; i++) at[i] = dot3(g_vtx[pt[i]].wp, ax);
    for (int i = 0; i < 6; i++) for (int j = i + 1; j < 6; j++) if (at[o[j]] < at[o[i]]) { int t = o[i]; o[i] = o[j]; o[j] = t; }
    int side[6] = { -1, -1, -1, -1, -1, -1 };  // the corners as its long sides have them: the picture on its ends is another one
    for (int i = 0; i < ntri; i++) {
        int t[3], at_[3], ends = 0;
        rm_tri_idx(type, i, t);
        for (int k = 0; k < 3; k++) {
            at_[k] = -1;
            for (int j = 0; j < 6; j++) if (own[t[k]] == pt[o[j]]) { at_[k] = j; ends |= j < 3 ? 1 : 2; }
        }
        if (ends == 3 && at_[0] != at_[1] && at_[1] != at_[2] && at_[0] != at_[2]) for (int k = 0; k < 3; k++) if (at_[k] >= 0 && side[at_[k]] < 0) side[at_[k]] = t[k];
    }
    for (int j = 0; j < 6; j++) if (side[j] >= 0) pt[o[j]] = side[j];
    enum { F = sizeof(Vtx) / sizeof(float) };
    float e[2][3][F], c[2][F], lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
    for (int s = 0; s < 2; s++) {
        for (int k = 0; k < 3; k++) memcpy(e[s][k], &g_vtx[pt[o[s * 3 + k]]], sizeof(Vtx));
        for (int q = 0; q < F; q++) c[s][q] = (e[s][0][q] + e[s][1][q] + e[s][2][q]) / 3;
    }
    const int w = (int)(offsetof(Vtx, wp) / sizeof(float));

    for (int k = 0; k < 3; k++) {  // which corner of the other end belongs to this one
        float near_ = 1e9f, t[F];
        int b = k;
        for (int j = k; j < 3; j++) {
            float d = 0;
            for (int q = 0; q < 3; q++) { float x = (e[0][k][w + q] - c[0][w + q]) - (e[1][j][w + q] - c[1][w + q]); d += x * x; }
            if (d < near_) { near_ = d; b = j; }
        }
        memcpy(t, e[1][k], sizeof(t)); memcpy(e[1][k], e[1][b], sizeof(t)); memcpy(e[1][b], t, sizeof(t));
    }
    for (int i = 0; i < 6; i++) { const Vtx *v = &g_vtx[pt[i]]; lo[0] = fminf(lo[0], v->u); hi[0] = fmaxf(hi[0], v->u); lo[1] = fminf(lo[1], v->v); hi[1] = fmaxf(hi[1], v->v); }
    static Vtx g[M + 1][N + 1], mid[2];
    for (int s = 0; s < 2; s++) memcpy(&mid[s], c[s], sizeof(Vtx));
    for (int j = 0; j <= N; j++) {
        float a = 6.28318f * j / N, f[3], end[2][F];
        for (int k = 0; k < 3; k++) f[k] = 2.f / 3 * cosf(a - 2.0944f * k);
        for (int s = 0; s < 2; s++) for (int q = 0; q < F; q++) { end[s][q] = c[s][q]; for (int k = 0; k < 3; k++) end[s][q] += f[k] * (e[s][k][q] - c[s][q]); }
        for (int i = 0; i <= M; i++) {
            float t = (float)i / M, *r = (float *)&g[i][j], n[3];
            for (int q = 0; q < F; q++) r[q] = end[0][q] + (end[1][q] - end[0][q]) * t;
            Vtx *v = &g[i][j];
            v->u = fminf(fmaxf(v->u, lo[0]), hi[0]); v->v = fminf(fmaxf(v->v, lo[1]), hi[1]);
            for (int k = 0; k < 3; k++) n[k] = v->wp[k] - (c[0][w + k] + (c[1][w + k] - c[0][w + k]) * t);
            float d = dot3(n, ax);
            for (int k = 0; k < 3; k++) n[k] -= ax[k] * d;
            unit3(n);
            memcpy(v->wn, n, 12);
        }
    }
    int was = g_rm_nrm;
    g_rm_nrm = 1;
    for (int i = 0; i < M; i++) for (int j = 0; j < N; j++) {
        Vtx q[4] = { g[i][j], g[i][j + 1], g[i + 1][j], g[i + 1][j + 1] };
        draw_tri_clip(&q[0], &q[1], &q[2], 0, 0, &q[2]);
        draw_tri_clip(&q[2], &q[1], &q[3], 0, 0, &q[3]);
    }
    for (int s = 0; s < 2; s++) for (int j = 0; j < N; j++) {
        Vtx q[3] = { mid[s], g[s * M][j], g[s * M][j + 1] };
        for (int k = 0; k < 9; k++) q[k / 3].wn[k % 3] = s ? ax[k % 3] : -ax[k % 3];
        draw_tri_clip(&q[0], &q[1], &q[2], 0, 0, &q[2]);
    }
    g_rm_nrm = was;
}
static int rb_bars(int type, int ntri, int count) {
    static int up[MAXV];
    int found = 0;
    for (int i = 0; i < count; i++) {
        up[i] = i;
        for (int j = 0; j < i; j++) if (fabsf(g_vtx[i].wp[0] - g_vtx[j].wp[0]) + fabsf(g_vtx[i].wp[1] - g_vtx[j].wp[1]) + fabsf(g_vtx[i].wp[2] - g_vtx[j].wp[2]) < 0.002f) { up[i] = j; break; }
    }
    #define ROOT(x) while (up[x] != x) x = up[x]
    static int own[MAXV];
    memcpy(own, up, sizeof(int) * count);  // the first corner at this place
    for (int i = 0; i < ntri; i++) {
        int t[3];
        rm_tri_idx(type, i, t);
        rb_skip[i] = 0;
        int a = own[t[0]], b = own[t[1]], c = own[t[2]];
        if (a == b || b == c || a == c) continue;
        ROOT(a); ROOT(b); ROOT(c);
        if (a > b) { int x = a; a = b; b = x; }
        up[b] = a;
        ROOT(c); ROOT(a);
        if (a != c) up[a > c ? a : c] = a > c ? c : a;
    }
    for (int r = 0; r < count; r++) {
        if (up[r] != r) continue;
        int pt[6], n = 0, tris = 0;
        for (int i = 0; i < count && n < 7; i++) {
            if (own[i] != i) continue;
            int x = i;
            ROOT(x);
            if (x == r) { if (n < 6) pt[n] = i; n++; }
        }
        if (n != 6) continue;
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < ntri; i++) {
                int t[3];
                rm_tri_idx(type, i, t);
                int a = own[t[0]], b = own[t[1]], c = own[t[2]], x = a;
                ROOT(x);
                if (x != r || a == b || b == c || a == c) continue;
                if (pass) rb_skip[i] = 1; else tris++;
            }
            if (tris < 6 || tris > 8) break;
        }
        if (tris < 6 || tris > 8) continue;
        rb_bar(pt, type, ntri, own);
        found = 1;
    }
    #undef ROOT
    return found;
}

// takes the primitive in g_vtx; 0: it is drawn as it is
#include "remaster_racket.inc"
#include "remaster_figure.inc"
#include "remaster_relief.inc"
#include "remaster_costume.inc"
#include "remaster_hair.inc"
#include "remaster_flow.inc"
#include "remaster_jewel.inc"

static int rb_add(int type, int ntri, const VtxFmt *f, int flat, uint32_t where) {
    int own = flat ? 0 : rk_which(type, ntri, f), room = own ? 6500 : ntri;
    static struct { float m[12]; int part; uint32_t n; } rk_last[3];  // the parts of one racket come in pieces: with the first one all is built
    if (own) {
        if (rk_last[own - 1].n == rm_serial && !memcmp(rk_last[own - 1].m, g_ge.world, 48)) return 1;
        rk_last[own - 1].n = rm_serial; memcpy(rk_last[own - 1].m, g_ge.world, 48);
    }
    float thr = own ? 0.5f : flat ? 0 : rb_want(type, ntri, f);
    if (thr == 0 || ntri > RB_MAX - AM_ROOM) return 0;
    int cull = R(GE_CULLFACEENABLE) & 1 ? 1 + (int)(R(GE_CULL) & 1) : 0;
    if (rb_n && (rb_n + room > RB_MAX - AM_ROOM || rb_np == 1024 || rb_nb == RB_PARTS || memcmp(rb_view, g_ge.view, sizeof(rb_view)) || memcmp(rb_proj, g_ge.proj, sizeof(rb_proj)) || !rb_same_screen())) rb_flush();
    if (!rb_t) {
        rb_t = malloc(sizeof(RbT) * RB_MAX);
        rb_next = malloc(sizeof(int) * RB_MAX * 3);
        rb_grid = malloc(sizeof(int) * RB_GRID); rb_cell = malloc(sizeof(*rb_cell) * RB_MAX * 24);
    }
    if (!rb_n) {
        rb_np = rb_nb = 0;
        for (int i = 0; i < 8; i++) rb_screen[i] = R(rb_reg[i]);
        memcpy(rb_view, g_ge.view, sizeof(rb_view)); memcpy(rb_proj, g_ge.proj, sizeof(rb_proj));
        const float *V = rb_view, *m = rb_proj;
        for (int k = 0; k < 3; k++) {
            rb_eye[k] = -(V[9] * V[k * 3] + V[10] * V[k * 3 + 1] + V[11] * V[k * 3 + 2]);
            for (int q = 0; q < 4; q++) rb_m[q][k] = V[k * 3] * m[q] + V[k * 3 + 1] * m[4 + q] + V[k * 3 + 2] * m[8 + q];
        }
    }
    RbB *B = rb_nb ? &rb_b[rb_nb - 1] : NULL;
    if (!B || cull != B->cull || thr != B->thr || own != B->own || memcmp(&B->ds, &g_ds, sizeof(DS))) {
        B = &rb_b[rb_nb++];
        B->ds = g_ds; B->first = rb_n; B->count = 0; B->cull = own ? 0 : cull; B->thr = thr; B->own = own; B->rel = B->ko = B->kk = 0;
        rb_clut_keep(B->clut = rb_nb - 1, &g_ds);
        B->fig = thr < 0 && !rb_mat[rb_slot(g_ds.tex.addr)].known;
    }
    if (B->fig && !am_bow_known) am_bow_learn();
    int was = rb_n, bars = !own && thr == RM_BOAT && MAXV >= ntri && ntri < 1200 && rb_bars(type, ntri, type == 3 ? ntri * 3 : ntri + 2);
    if (bars) rm_cast(type, ntri, !f->wt, where ^ 0x5bd1u);
    RbP *p = &rb_p[rb_np];
    p->first = rb_n; p->still = !f->wt; p->where = where; p->own = own;
    memcpy(p->world, g_ge.world, sizeof(p->world));
    if (own) rk_build(own);
    else
    for (int i = 0; i < ntri; i++) {
        int t[3];
        if (bars && rb_skip[i]) continue;
        rm_tri_idx(type, i, t);
        const float *a = g_vtx[t[0]].wp, *b = g_vtx[t[1]].wp, *c = g_vtx[t[2]].wp;
        if (!memcmp(a, b, 12) || !memcmp(b, c, 12) || !memcmp(a, c, 12)) continue;  // only joins strips
        RbT *o = &rb_t[rb_n++];
        for (int k = 0; k < 3; k++) o->v[k] = g_vtx[t[k]];
        o->nrm = f->nrm != 0; o->zone = o->body = o->flat = 0;
    }
    p->count = rb_n - was;
    B->count += p->count;
    if (p->count) rb_np++;
    return 1;
}
