// Amorette's hair again: the picture lies straight on every face of the game, so all strands bend sharply where two faces
// meet. Here it runs in curves instead: at every corner the faces around it agree on one direction, and between the corners
// the place in the picture follows a cubic, like the arch of the surface does. Units: 128ths of the picture.

static int am_fl_skin(const RbT *t) {
    if (t->body) return t->zone != (t->body == 1 ? 1 : 6);  // of her other costumes only the skirts are combed
    if (t->nrm == 1 + AM_SATIN || t->nrm == 1 + AM_BLOND) {  // blond: only the two sheets are combed
        float u = (t->v[0].u + t->v[1].u + t->v[2].u) * 128 / 3, v = (t->v[0].v + t->v[1].v + t->v[2].v) * 128 / 3;
        return t->nrm == 1 + AM_SATIN || u > 68.3f || (u > 29.6f && u < 50 && v < 41.5f && v < 58.6f - 0.42f * u);
    }
    return (t->v[0].u + t->v[1].u + t->v[2].u) * 128 < 181.5f && (t->v[0].v + t->v[1].v + t->v[2].v) * 128 < 162; }  // neck and ears
static int am_fl_grad(const RbT *t, float (*g)[3]) {  // of u and v over the face, times its size; which way round the picture is
    float e[3], f[3], n[3] = { 0 };
    for (int k = 0; k < 3; k++) { e[k] = t->v[1].wp[k] - t->v[0].wp[k]; f[k] = t->v[2].wp[k] - t->v[0].wp[k]; n[k] = t->n[0][k] + t->n[1][k] + t->n[2][k]; }
    float ee = dot3(e, e), ef = dot3(e, f), ff = dot3(f, f), det = ee * ff - ef * ef;
    float u1 = (t->v[1].u - t->v[0].u) * 128, u2 = (t->v[2].u - t->v[0].u) * 128, v1 = (t->v[1].v - t->v[0].v) * 128, v2 = (t->v[2].v - t->v[0].v) * 128;
    if (det < 1e-14f) return 0;
    float s = 1 / sqrtf(det);
    for (int k = 0; k < 3; k++) { g[0][k] = ((ff * u1 - ef * u2) * e[k] + (ee * u2 - ef * u1) * f[k]) * s; g[1][k] = ((ff * v1 - ef * v2) * e[k] + (ee * v2 - ef * v1) * f[k]) * s; }
    return (u1 * v2 - u2 * v1) * dot3(t->f, n) < 0 ? -1 : 1;
}
static int am_fl_same(const Vtx *a, const Vtx *b) { return fabsf(a->u - b->u) + fabsf(a->v - b->v) < 0.0015f; }
static int am_fl_inner(int i, int k, int side) {  // does the picture go on over edge k of triangle i?
    const RbT *t = &rb_t[i];
    int a = k, b = (k + 1) % 3, c = (k + 2) % 3;
    for (int q = rb_head[t->id[a]]; q >= 0; q = rb_next[q]) {
        const RbT *o = &rb_t[q / 3];
        float g[2][3];
        if (q / 3 == i || am_fl_skin(o) || !am_fl_same(&o->v[q % 3], &t->v[a])) continue;
        for (int j = 1; j < 3; j++) {
            int m = (q % 3 + j) % 3;
            if (o->id[m] == t->id[b] && am_fl_same(&o->v[m], &t->v[b]) && o->id[3 - q % 3 - m] != t->id[c] && am_fl_grad(o, g) == side) return 1;
        }
    }
    return 0;
}
static void am_fl_corner(int i, int k, int side, float (*g)[3]) {  // the direction of the picture at a corner, per metre
    const RbT *t = &rb_t[i];
    float all = 0, along[3] = { 0 }, du = 0, dv = 0, len = 0;
    memset(g, 0, 24);
    for (int q = rb_head[t->id[k]]; q >= 0; q = rb_next[q]) {
        const RbT *o = &rb_t[q / 3];
        float h[2][3];
        int c = q % 3;
        if (am_fl_skin(o) || !am_fl_same(&o->v[c], &t->v[k]) || dot3(o->n[c], t->n[k]) < 0.5f || am_fl_grad(o, h) != side) continue;
        for (int x = 0; x < 3; x++) { g[0][x] += h[0][x]; g[1][x] += h[1][x]; }
        all += sqrtf(dot3(o->f, o->f));
        // The lower sheets are drawn apart from the rest, neither knows the other. Both know the edge between them.
        for (int j = 0; j < 2; j++) {
            int e = j ? (c + 2) % 3 : c, m = j ? e : (c + 1) % 3;
            const Vtx *a = &o->v[c], *b = &o->v[m];
            float x = (b->u - a->u) * 128, y = (b->v - a->v) * 128, d[3];
            if (t->body || fabsf(x) < 1.2f * fabsf(y) || a->v * 128 < 85 || a->v * 128 > 101 || b->v * 128 < 85 || b->v * 128 > 101 || am_fl_inner(q / 3, e, side)) continue;
            float s = x < 0 ? -1.f : 1.f;
            for (int z = 0; z < 3; z++) { d[z] = (b->wp[z] - a->wp[z]) * s; along[z] += d[z]; }
            du += x * s; dv += y * s; len += sqrtf(dot3(d, d));
        }
    }
    if (all <= 0) return;
    for (int x = 0; x < 3; x++) { g[0][x] /= all; g[1][x] /= all; }
    if (len <= 0) return;
    float p[3], n[3];
    memcpy(n, t->n[k], 12);
    unit3(along);
    am_cross(n, along, p);
    if (unit3(p) <= 0) return;
    float s = dot3(p, g[1]) < 0 ? -1.f : 1.f;
    du /= len; dv /= len;
    for (int x = 0; x < 3; x++) { g[0][x] = du * along[x] - dv * s * p[x]; g[1][x] = dv * along[x] + du * s * p[x]; }  // strands and lines across them stay square
}
static int am_flow_room(const RbB *B) {  // where its triangles are in am_fl; -1: nowhere
    if (am_fln + B->count > AM_FLOW) return -1;
    am_fln += B->count;
    return am_fln - B->count;
}
static void am_flow(const RbB *B, int at) {
    memset(am_fl[at], 0, sizeof(am_fl[0]) * B->count);
    for (int i = B->first; i < B->first + B->count; i++) {
        const RbT *t = &rb_t[i];
        float g[3][2][3], h[2][3], (*o)[2] = am_fl[at + i - B->first];
        if (am_fl_skin(t)) continue;
        int side = am_fl_grad(t, h);
        if (!side) continue;
        for (int k = 0; k < 3; k++) am_fl_corner(i, k, side, g[k]);
        for (int k = 0; k < 3; k++) {
            int m = (k + 1) % 3;
            if (!am_fl_inner(i, k, side)) continue;  // a border stays as it is
            float d[3], lin[2] = { (t->v[m].u - t->v[k].u) * 128, (t->v[m].v - t->v[k].v) * 128 };
            for (int x = 0; x < 3; x++) d[x] = t->v[m].wp[x] - t->v[k].wp[x];
            for (int c = 0; c < 2; c++) {
                float a = (dot3(g[k][c], d) - lin[c]) / 3, b = (lin[c] - dot3(g[m][c], d)) / 3;
                float most = t->body ? 11 : 3;
                o[k * 2][c] = a > most ? most : a < -most ? -most : a;
                o[k * 2 + 1][c] = b > most ? most : b < -most ? -most : b;
            }
        }
        for (int c = 0; c < 2; c++) { float s = 0; for (int k = 0; k < 6; k++) s += o[k][c]; o[6][c] = s / 4; }
    }
}
static void am_flow_at(int n, int l, int ko, Vtx *o) {  // o: from rb_divide; ko: her other costumes, the painted lace and frills at the hem stay in their place
    const float (*f)[2] = am_fl[n];
    for (int i = 0; i <= l; i++) for (int j = 0; j <= i; j++, o++) {
        float b = (float)(i - j) / l, d = (float)j / l, a = (float)(l - i) / l;
        float w[7] = { 3 * a * a * b, 3 * a * b * b, 3 * b * b * d, 3 * b * d * d, 3 * d * d * a, 3 * d * a * a, 6 * a * b * d };
        float s = 1 / 128.f, v = o->v * 256;
        if (ko == 1) s *= 1 - am_ease(188, 212, v);
        if (ko == 2) s *= 1 - am_ease(168, 186, v);
        float du = 0, dv = 0;
        for (int k = 0; k < 7; k++) { du += w[k] * f[k][0]; dv += w[k] * f[k][1]; }
        o->u += du * s; o->v += dv * s;
    }
}

// The outlines of the sheets bend sharply too where one sheet ends and the next begins. The sides that run along the
// strands become curves; all parts look them up in one list, so neighbours still meet.
static struct { float a[3], b[3]; } am_rim[256];  // from the crown to the tips
static int am_rims;
static int am_rim_long(const RbT *t, int k) {  // 1: edge k runs down, -1: up, 0: across
    const Vtx *a = &t->v[k], *b = &t->v[(k + 1) % 3];
    float du = b->u - a->u, dv = b->v - a->v;
    if (am_fl_skin(t) || fabsf(dv) <= fabsf(du) || a->v + b->v < 0.8f) return 0;
    return dv > 0 ? 1 : -1;
}
static int am_near(const float *a, const float *b) { return fabsf(a[0] - b[0]) + fabsf(a[1] - b[1]) + fabsf(a[2] - b[2]) < 0.0007f; }
static void am_rim_find(void) {
    am_rims = 0;
    for (int p = 0; p < rb_nb; p++) {
        const RbB *B = &rb_b[p];
        if (B->rel >= -1) continue;
        for (int i = B->first; i < B->first + B->count; i++) for (int k = 0; k < 3; k++) {
            int way = am_rim_long(&rb_t[i], k), lone = 1;
            if (!way) continue;
            const float *a = rb_t[i].v[k].wp, *b = rb_t[i].v[(k + 1) % 3].wp;
            for (int j = B->first; j < B->first + B->count && lone; j++) for (int m = 0; m < 3; m++) {
                if (j == i && m == k) continue;
                const float *c = rb_t[j].v[m].wp, *d = rb_t[j].v[(m + 1) % 3].wp;
                if ((am_near(a, c) && am_near(b, d)) || (am_near(a, d) && am_near(b, c))) lone = 0;
            }
            if (way < 0) { const float *c = a; a = b; b = c; }
            for (int j = 0; j < am_rims && lone; j++) if (am_near(am_rim[j].a, a) && am_near(am_rim[j].b, b)) lone = 0;
            if (!lone || am_rims == 256) continue;
            memcpy(am_rim[am_rims].a, a, 12); memcpy(am_rim[am_rims++].b, b, 12);
        }
    }
}
static int am_rim_at(const float *p, float *t) {  // the way down at a corner
    float up[3] = { 0 }, dn[3] = { 0 };
    for (int i = 0; i < am_rims; i++) {
        int in = am_near(am_rim[i].b, p);
        if (!in && !am_near(am_rim[i].a, p)) continue;
        for (int k = 0; k < 3; k++) (in ? up : dn)[k] += am_rim[i].b[k] - am_rim[i].a[k];
    }
    float lu = unit3(up), ld = unit3(dn);
    if (lu <= 0 || ld <= 0 || dot3(up, dn) < 0.3f) return 0;
    for (int k = 0; k < 3; k++) t[k] = up[k] * ld + dn[k] * lu;  // the shorter side counts more
    return unit3(t) > 0;
}
static void am_rim_curve(const RbT *t, int k, const float *p, const float *q, float *ca, float *cb) {  // p, q: its ends in any order
    int way = am_rim_long(t, k);
    if (!way) return;
    if (!am_near(p, t->v[k].wp)) way = -way;
    float d[3], g[3];
    for (int i = 0; i < 3; i++) d[i] = q[i] - p[i];
    float len = sqrtf(dot3(d, d)) * way / 3;
    if (am_rim_at(p, g)) for (int i = 0; i < 3; i++) ca[i] = p[i] + g[i] * len;
    if (am_rim_at(q, g)) for (int i = 0; i < 3; i++) cb[i] = q[i] - g[i] * len;
}
