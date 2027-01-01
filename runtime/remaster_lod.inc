// The remastered look, coarser versions of the built shapes (included by remaster_plants.inc, on Windows only).
//
// Every group of triangles gets up to three shorter lists of the same corners: corner after corner is drawn into a
// neighbour as long as the surface, its light and its colours stay where they were, within so many metres. Which list is
// drawn follows from how large such a step would be in the picture (pl_level): always less than half a pixel.
// Corners that a neighbouring group uses too stay in place, so no gaps open between the groups.

#ifdef __ANDROID__
#define LO_ON 0   // measured on a Snapdragon 8 Elite Gen 5: nothing gained, and two seconds more to load
#else
#define LO_ON 1   // 4 to 10 % less work for an Intel Arc
#endif
#define LO_LEVELS 3
static const float lo_step[LO_LEVELS + 1] = { 0, 0.006f, 0.018f, 0.060f };  // metres
typedef struct { uint32_t *ix; int n; } LoList;

static const PlV *lo_u;         // the different corners
static const uint32_t *lo_ix;   // the triangles
static const uint8_t *lo_held;  // corners that must stay
static int lo_n, lo_chunk;
static LoList *lo_out;          // for every group its lists

typedef struct {
    int nt, nw, np;
    int t[PL_CHUNK / 3][3];     // corners (numbers in w); t[i][0] < 0: gone
    uint32_t w[PL_CHUNK];       // number in lo_u
    int pos[PL_CHUNK];          // place of a corner
    int first[PL_CHUNK];        // a corner at this place
    uint8_t held[PL_CHUNK], gone[PL_CHUNK], old[PL_CHUNK];
    float err[PL_CHUNK], cost[PL_CHUNK], m_uv;
    int into[PL_CHUNK];
} LoC;

static float lo_len(const float *a, const float *b) { float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2]; return sqrtf(x * x + y * y + z * z); }
// the point of triangle abc nearest to p: its shares of the corners, returns the distance squared
static float lo_near(const float *p, const float *a, const float *b, const float *c, float *s) {
    float ab[3], ac[3], ap[3], d1 = 0, d2 = 0, d3 = 0, d4 = 0, d5 = 0, d6 = 0, v, w;
    for (int k = 0; k < 3; k++) { ab[k] = b[k] - a[k]; ac[k] = c[k] - a[k]; ap[k] = p[k] - a[k]; }
    for (int k = 0; k < 3; k++) { d1 += ab[k] * ap[k]; d2 += ac[k] * ap[k]; d3 += ab[k] * (p[k] - b[k]); d4 += ac[k] * (p[k] - b[k]); d5 += ab[k] * (p[k] - c[k]); d6 += ac[k] * (p[k] - c[k]); }
    float va = d3 * d6 - d5 * d4, vb = d5 * d2 - d1 * d6, vc = d1 * d4 - d3 * d2;
    if (d1 <= 0 && d2 <= 0) v = w = 0;
    else if (d3 >= 0 && d4 <= d3) { v = 1; w = 0; }
    else if (d6 >= 0 && d5 <= d6) { v = 0; w = 1; }
    else if (vc <= 0 && d1 >= 0 && d3 <= 0) { v = d1 / (d1 - d3); w = 0; }
    else if (vb <= 0 && d2 >= 0 && d6 <= 0) { v = 0; w = d2 / (d2 - d6); }
    else if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) { w = (d4 - d3) / (d4 - d3 + d5 - d6); v = 1 - w; }
    else { float q = va + vb + vc; if (!(q > 1e-20f)) { v = w = 0; } else { v = vb / q; w = vc / q; } }
    s[0] = 1 - v - w; s[1] = v; s[2] = w;
    float o = 0;
    for (int k = 0; k < 3; k++) { float x = ap[k] - ab[k] * v - ac[k] * w; o += x * x; }
    return o;
}
static float lo_odd(const PlV *a, const PlV *b) {  // how different two corners look
    float o = 0;
    for (int k = 0; k < 3; k++) o += fabsf((float)(a->n[k] - b->n[k])) / 127.f + fabsf((float)(a->c[k] - b->c[k])) / 64.f;
    return o + fabsf(a->uv[0] - b->uv[0]) + fabsf(a->uv[1] - b->uv[1]);
}
// the corner at place b that takes the part of corner w
static int lo_match(const LoC *c, int w, int b) {
    int o = -1;
    float best = 1e9f;
    for (int i = 0; i < c->nw; i++) if (c->pos[i] == b) { float d = lo_odd(&lo_u[c->w[w]], &lo_u[c->w[i]]); if (d < best) { best = d; o = i; } }
    return o;
}
// what it costs to draw place a into place b, in metres; more than most: not looked at further
static float lo_cost(const LoC *c, int a, int b, float most) {
    const PlV *A = &lo_u[c->w[c->first[a]]], *B = &lo_u[c->w[c->first[b]]];
    float ab = lo_len(A->p, B->p), worst = 0;
    int fan[PL_CHUNK / 3], nf = 0, ws[24], as[24], nws = 0;
    for (int i = 0; i < c->nt; i++) {
        const int *t = c->t[i];
        if (t[0] < 0) continue;
        int at = -1, has = 0;
        for (int k = 0; k < 3; k++) { if (c->pos[t[k]] == a) at = k; if (c->pos[t[k]] == b) has = 1; }
        if (at < 0) continue;
        int k = 0;
        while (k < nws && ws[k] != t[at]) k++;
        if (k == nws) { if (nws == 24) return 1e9f; ws[nws] = t[at]; as[nws++] = lo_match(c, t[at], b); }
        if (has) continue;
        fan[nf++] = i;
        const float *q = lo_u[c->w[t[(at + 1) % 3]]].p, *r = lo_u[c->w[t[(at + 2) % 3]]].p;  // no triangle may turn over or shrink to a line
        float e[3], f[3], g[3], n0[3], n1[3];
        for (int j = 0; j < 3; j++) { e[j] = q[j] - A->p[j]; f[j] = r[j] - A->p[j]; }
        pl_cross(e, f, n0);
        for (int j = 0; j < 3; j++) { e[j] = q[j] - B->p[j]; f[j] = r[j] - B->p[j]; g[j] = r[j] - q[j]; }
        pl_cross(e, f, n1);
        float l0 = n0[0] * n0[0] + n0[1] * n0[1] + n0[2] * n0[2], l1 = n1[0] * n1[0] + n1[1] * n1[1] + n1[2] * n1[2], d = n0[0] * n1[0] + n0[1] * n1[1] + n0[2] * n1[2];
        if (l1 < 1e-16f || (l0 > 1e-16f && d < 0.3f * sqrtf(l0 * l1))) return 1e9f;
        (void)g;
    }
    if (!nf) return 1e9f;  // small things stay, however small
    for (int k = 0; k < nws; k++) {
        const PlV *W = &lo_u[c->w[ws[k]]];
        float dist_ = 1e9f, s[3] = { 1, 0, 0 };
        int own = 0;
        const PlV *N[3] = { W, W, W };
        for (int pass = 0; pass < 2 && !own; pass++) for (int i = 0; i < nf; i++) {  // first the triangles it belonged to
            const int *t = c->t[fan[i]];
            int at = c->pos[t[0]] == a ? 0 : c->pos[t[1]] == a ? 1 : 2, q = 0;
            if (!pass && t[at] != ws[k]) continue;
            if (!pass) own = 1;
            while (q < nws - 1 && ws[q] != t[at]) q++;
            const PlV *v[3] = { &lo_u[c->w[t[0]]], &lo_u[c->w[t[1]]], &lo_u[c->w[t[2]]] };
            v[at] = &lo_u[c->w[as[q]]];
            float o[3], d = lo_near(W->p, v[0]->p, v[1]->p, v[2]->p, o);
            if (d < dist_) { dist_ = d; memcpy(s, o, sizeof(s)); memcpy(N, v, sizeof(v)); }
        }
        float dn = 0, dc = 0, du = 0, ds = 0, l = 0, m[3];
        for (int j = 0; j < 3; j++) { m[j] = s[0] * N[0]->n[j] + s[1] * N[1]->n[j] + s[2] * N[2]->n[j]; l += m[j] * m[j]; }
        l = l > 1 ? 127.f / sqrtf(l) : 1;
        for (int j = 0; j < 3; j++) { float x = (m[j] * l - W->n[j]) / 127.f; dn += x * x; }
        for (int j = 0; j < 4; j++) { float x = (s[0] * N[0]->c[j] + s[1] * N[1]->c[j] + s[2] * N[2]->c[j] - W->c[j]) / 255.f; dc += x * x; }
        for (int j = 0; j < 2; j++) { float x = s[0] * N[0]->uv[j] + s[1] * N[1]->uv[j] + s[2] * N[2]->uv[j] - W->uv[j]; du += x * x; }
        ds = fabsf(s[0] * N[0]->sway[0] + s[1] * N[1]->sway[0] + s[2] * N[2]->sway[0] - W->sway[0]);
        for (int j = 0; j < 3; j++) if (N[j]->uv[1] < 0 && W->uv[1] < 0 && floorf(N[j]->uv[1] + 0.5f) != floorf(W->uv[1] + 0.5f) && dc + dn > 1e-4f && du > 0.2f) return 1e9f;  // another kind of surface
        float x = sqrtf(dist_) + ab * (0.5f * sqrtf(dn) + 1.5f * sqrtf(dc)) + sqrtf(du) * c->m_uv + ds;
        if (x > worst) worst = x;
        if (worst + c->err[a] > most) return 1e9f;
    }
    return worst + c->err[a];
}
static void lo_best(LoC *c, int a, float most) {
    c->cost[a] = 1e9f; c->old[a] = 0;
    if (c->gone[a] || c->held[a]) return;
    uint8_t seen[PL_CHUNK] = { 0 };
    for (int i = 0; i < c->nt; i++) {
        const int *t = c->t[i];
        if (t[0] < 0 || (c->pos[t[0]] != a && c->pos[t[1]] != a && c->pos[t[2]] != a)) continue;
        for (int k = 0; k < 3; k++) {
            int b = c->pos[t[k]];
            if (b == a || seen[b]) continue;
            seen[b] = 1;
            float x = lo_cost(c, a, b, most < c->cost[a] ? most : c->cost[a]);
            if (x < c->cost[a]) { c->cost[a] = x; c->into[a] = b; }
        }
    }
}
static void lo_one(LoC *c, int g) {
    int from = g * PL_CHUNK, n = lo_n - from < PL_CHUNK ? lo_n - from : PL_CHUNK;
    memset(c, 0, sizeof(*c));
    float dp = 0, du = 0;
    for (int i = 0; i < n; i++) {
        uint32_t u = lo_ix[from + i];
        int k = 0;
        while (k < c->nw && c->w[k] != u) k++;
        if (k == c->nw) {
            c->w[c->nw++] = u;
            int p = 0;
            while (p < c->np && memcmp(lo_u[c->w[c->first[p]]].p, lo_u[u].p, 12)) p++;
            if (p == c->np) c->first[c->np++] = k;
            c->pos[k] = p;
            c->held[p] |= lo_held[u];
        }
        c->t[i / 3][i % 3] = k;
    }
    c->nt = n / 3;
    for (int i = 0; i < c->nt; i++) {
        int *t = c->t[i];
        const PlV *a = &lo_u[c->w[t[0]]], *b = &lo_u[c->w[t[1]]];
        dp += lo_len(a->p, b->p); du += fabsf(a->uv[0] - b->uv[0]) + fabsf(a->uv[1] - b->uv[1]);
        if (c->pos[t[0]] == c->pos[t[1]] || c->pos[t[1]] == c->pos[t[2]] || c->pos[t[2]] == c->pos[t[0]]) t[0] = -1;  // no area
    }
    c->m_uv = du > 1e-3f ? dp / du : 0;
    if (c->m_uv > 3) c->m_uv = 3;
    for (int l = 1; l <= LO_LEVELS; l++) {
        float most = lo_step[l];
        for (int a = 0; a < c->np; a++) c->old[a] = 1;
        for (;;) {
            int a = -1;
            for (int i = 0; i < c->np; i++) {
                if (c->old[i]) lo_best(c, i, most);
                if (c->cost[i] <= most && (a < 0 || c->cost[i] < c->cost[a])) a = i;
            }
            if (a < 0) break;
            int b = c->into[a], map[PL_CHUNK];
            for (int i = 0; i < c->nw; i++) map[i] = c->pos[i] == a ? lo_match(c, i, b) : i;
            for (int i = 0; i < c->nt; i++) {
                int *t = c->t[i];
                if (t[0] < 0 || (c->pos[t[0]] != a && c->pos[t[1]] != a && c->pos[t[2]] != a)) continue;
                for (int k = 0; k < 3; k++) { c->old[c->pos[t[k]]] = 1; t[k] = map[t[k]]; }
                if (c->pos[t[0]] == c->pos[t[1]] || c->pos[t[1]] == c->pos[t[2]] || c->pos[t[2]] == c->pos[t[0]]) t[0] = -1;
            }
            if (c->cost[a] > c->err[b]) c->err[b] = c->cost[a];
            c->gone[a] = 1; c->cost[a] = 1e9f; c->old[a] = 0;
        }
        LoList *o = &lo_out[g * LO_LEVELS + l - 1];
        o->n = 0;
        for (int i = 0; i < c->nt; i++) o->n += c->t[i][0] >= 0 ? 3 : 0;
        o->ix = malloc(sizeof(uint32_t) * (size_t)(o->n + 1));
        if (!o->ix) { o->n = 0; return; }
        for (int i = 0, k = 0; i < c->nt; i++) if (c->t[i][0] >= 0) for (int j = 0; j < 3; j++) o->ix[k++] = c->w[c->t[i][j]];
    }
}
static void lo_job(int k) {
    (void)k;
    LoC *c = malloc(sizeof(LoC));
    if (!c) return;
    for (int g; (g = next_part()) < lo_chunk;) lo_one(c, g);
    free(c);
}
// The lists of all groups; u: nu different corners, ix: n numbers. Returns all numbers in one piece, first ix itself, then
// level after level; from[(level - 1) * (groups + 1) + group]: where they begin. NULL: no memory, only ix is there.
static uint32_t *lo_make(const PlV *u, int nu, const uint32_t *ix, int n, int groups, uint32_t *from, int *all) {
    uint32_t size = 1024;
    while (size < (uint32_t)nu * 2) size *= 2;
    int32_t *tab = calloc(size, sizeof(*tab)), *at = malloc(sizeof(*at) * (size_t)(nu + 1)), *own = malloc(sizeof(*own) * (size_t)(nu + 1));
    uint8_t *held = calloc((size_t)nu + 1, 1);
    lo_out = calloc((size_t)(groups * LO_LEVELS + 1), sizeof(LoList));
    uint32_t *o = NULL;
    if (tab && at && own && held && lo_out) {
        for (int i = 0; i < nu; i++) {  // at: the first corner at the same place
            uint32_t w[3];
            memcpy(w, u[i].p, 12);
            uint32_t h = (w[0] * 73856093u ^ w[1] * 19349663u ^ w[2] * 83492791u);
            for (h = (h ^ h >> 15) & (size - 1); tab[h] && memcmp(u[tab[h] - 1].p, u[i].p, 12); h = (h + 1) & (size - 1)) {}
            if (!tab[h]) tab[h] = i + 1;
            at[i] = tab[h] - 1; own[i] = -1;
        }
        for (int i = 0; i < n; i++) { int p = at[ix[i]], g = i / PL_CHUNK; if (own[p] < 0) own[p] = g; else if (own[p] != g) held[p] = 1; }
        for (int i = 0; i < nu; i++) held[i] = held[at[i]];
        lo_u = u; lo_ix = ix; lo_held = held; lo_n = n; lo_chunk = groups;
        run_job(lo_job);
        size_t sum = (size_t)n;
        for (int i = 0; i < groups * LO_LEVELS; i++) sum += (size_t)lo_out[i].n;
        o = malloc(sizeof(uint32_t) * (sum + 1));
        if (o) {
            memcpy(o, ix, sizeof(uint32_t) * (size_t)n);
            uint32_t k = (uint32_t)n;
            for (int l = 0; l < LO_LEVELS; l++) {
                for (int g = 0; g < groups; g++) {
                    LoList *s = &lo_out[g * LO_LEVELS + l];
                    from[l * (groups + 1) + g] = k;
                    if (s->n) memcpy(o + k, s->ix, sizeof(uint32_t) * (size_t)s->n);
                    k += (uint32_t)s->n;
                }
                from[l * (groups + 1) + groups] = k;
            }
            *all = (int)k;
        }
        for (int i = 0; i < groups * LO_LEVELS; i++) free(lo_out[i].ix);
    }
    free(tab); free(at); free(own); free(held); free(lo_out);
    return o;
}
