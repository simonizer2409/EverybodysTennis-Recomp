// The remastered look, the walkways of Laguna Beach (included by remaster_floor.inc).
//
// Five walkways lead from the deck to the huts and to the beach, there are also two steps at the beach. In the game they
// are flat strips with a picture of planks lying across. Here every plank is a body of its own. Joints and cuts lie where the
// picture has them: the two edges of a walkway are given with the texture's u at each corner, so a joint is the line between
// the places with the same u on both edges.

typedef struct { float x, z, u; } StP;
typedef struct { int n; StP e[2][5]; float v[2], y, clip[3]; } Steg;  // edges, v at the edges, height, side to stay on: x * c0 + z * c1 >= c2
static const Steg st_way[] = {
    { 5, { { { 11.960f, -48.144f, -0.780f }, { 11.960f, -42.256f, -0.140f }, { 12.001f, -36.433f, 0.500f }, { 11.938f, -30.611f, 1.140f }, { 11.960f, -24.957f, 1.774f } },
           { { 14.709f, -48.144f, -0.780f }, { 14.667f, -42.256f, -0.140f }, { 14.709f, -36.433f, 0.500f }, { 14.680f, -30.611f, 1.140f }, { 14.695f, -27.680f, 1.473f } } },
      { 0.143f, 0.606f }, 0, { -0.7071f, -0.7071f, 9.215f } },
    { 5, { { { 5.213f, -18.276f, 1.774f }, { 9.274f, -22.366f, 1.140f }, { 13.435f, -26.439f, 0.500f }, { 17.523f, -30.585f, -0.140f }, { 21.686f, -34.749f, -0.780f } },
           { { 9.082f, -18.276f, 1.473f }, { 11.213f, -20.427f, 1.140f }, { 15.350f, -24.524f, 0.500f }, { 19.437f, -28.671f, -0.140f }, { 23.630f, -32.805f, -0.780f } } },
      { 0.114f, 0.637f }, 0, { 0, -1, 18.320f } },
    { 5, { { { -9.087f, 7.390f, -0.780f }, { -14.974f, 7.390f, -0.140f }, { -20.797f, 7.432f, 0.500f }, { -26.619f, 7.369f, 1.140f }, { -32.442f, 7.390f, 1.780f } },
           { { -9.087f, 10.139f, -0.780f }, { -14.974f, 10.097f, -0.140f }, { -20.797f, 10.139f, 0.500f }, { -26.619f, 10.111f, 1.140f }, { -32.442f, 10.139f, 1.780f } } },
      { 0.252f, 0.500f }, 0, { -1, 0, 9.165f } },
    { 5, { { { 9.074f, 8.526f, 1.780f }, { 14.897f, 8.505f, 1.140f }, { 20.719f, 8.568f, 0.500f }, { 26.541f, 8.526f, -0.140f }, { 32.429f, 8.526f, -0.780f } },
           { { 9.074f, 11.276f, 1.780f }, { 14.897f, 11.247f, 1.140f }, { 20.719f, 11.276f, 0.500f }, { 26.541f, 11.234f, -0.140f }, { 32.429f, 11.276f, -0.780f } } },
      { 0.065f, 0.683f }, 0, { 1, 0, 9.165f } },
    { 5, { { { -4.987f, 18.262f, 1.748f }, { -0.918f, 22.291f, 1.140f }, { 3.179f, 26.428f, 0.500f }, { 7.325f, 30.516f, -0.140f }, { 11.459f, 34.709f, -0.780f } },
           { { -1.085f, 18.262f, 1.466f }, { 1.021f, 20.352f, 1.140f }, { 5.093f, 24.514f, 0.500f }, { 9.240f, 28.601f, -0.140f }, { 13.403f, 32.765f, -0.780f } } },
      { 0.754f, 0.215f }, 0, { 0, 1, 18.320f } },
    { 2, { { { -32.316f, 7.390f, 0.375f }, { -33.230f, 7.390f, 0.625f } }, { { -32.316f, 10.139f, 0.375f }, { -33.230f, 10.139f, 0.625f } } }, { 0.25f, 0.50f }, 0.514f, { 0, 0, -1 } },
    { 2, { { { -33.039f, 7.390f, 0.375f }, { -33.953f, 7.390f, 0.625f } }, { { -33.039f, 10.139f, 0.375f }, { -33.953f, 10.139f, 0.625f } } }, { 0.25f, 0.50f }, 1.012f, { 0, 0, -1 } },
};
#define ST_N ((int)(sizeof(st_way) / sizeof(st_way[0])))
static const short st_seam[16] = { 2, 34, 66, 100, 134, 169, 201, 234, 269, 302, 334, 375, 410, 445, 479, 514 };  // pixels of 512
static const short st_end[15] = { 105, 182, 111, 211, 246, 29, 121, 155, 173, 206, -1, 82, 155, 223, 253 };       // where a painted plank ends, pixels of 256; -1: a cracked one, left as it is

#define ST_GAP 0.050f    // the painted joints are wide here
#define ST_ROUND 0.018f

static void st_at(const Steg *s, int side, float u, float *x, float *z) {  // the place on an edge with this u; goes on straight behind its ends
    const StP *e = s->e[side];
    int up = e[s->n - 1].u > e[0].u, i = 0;
    while (i < s->n - 2 && (up ? u > e[i + 1].u : u < e[i + 1].u)) i++;
    float f = (u - e[i].u) / (e[i + 1].u - e[i].u);
    *x = e[i].x + (e[i + 1].x - e[i].x) * f;
    *z = e[i].z + (e[i + 1].z - e[i].z) * f;
}
static float st_side(const Steg *s, float x, float z) { return x * s->clip[0] + z * s->clip[1] - s->clip[2]; }

// One plank: c = its corners (first edge at ua, at ub, second edge at ua, at ub), s0..s1 = its part of the way between the edges.
static void st_plank(const Steg *w, float c[4][2], float ta, float tb, float s0, float s1, float ua, float ub, int end0, int end1) {
    enum { NA = 7, NL = 10 };
    static const float drop[3] = { FL_THICK, 0.8f * ST_ROUND, 0 }, in[3] = { 0, 0, ST_ROUND }, up[3] = { 0, 0.25f, 1 };
    float dl[2] = { (c[2][0] + c[3][0] - c[0][0] - c[1][0]) * 0.5f, (c[2][1] + c[3][1] - c[0][1] - c[1][1]) * 0.5f }, len = sqrtf(dl[0] * dl[0] + dl[1] * dl[1]);
    float da[2] = { (c[1][0] + c[3][0] - c[0][0] - c[2][0]) * 0.5f, (c[1][1] + c[3][1] - c[0][1] - c[2][1]) * 0.5f }, wid = sqrtf(da[0] * da[0] + da[1] * da[1]);
    for (int k = 0; k < 2; k++) { dl[k] /= len; da[k] /= wid; }
    float real = (s1 - s0) * len;
    int mid = (int)(real / 0.75f), nl;
    if (mid > NL - 6) mid = NL - 6;
    nl = 6 + mid;
    // the outer ends are not sawn off in one line
    float o0 = end0 ? pl_in(-0.045f, 0.030f) : ST_GAP * 0.4f, o1 = end1 ? pl_in(-0.045f, 0.030f) : ST_GAP * 0.4f;
    float h = pl_in(0.001f, 0.011f), tilt = pl_in(-0.005f, 0.005f), lean = pl_in(-0.045f, 0.045f), lean2 = pl_in(-0.02f, 0.02f), ph = pl_in(0, 6.28f);
    float tint = pl_in(0.74f, 1.06f), warm = pl_in(-0.05f, 0.05f), gloss = 0.4f + 0.1f * pl_rnd();
    float v0 = w->v[0] + (w->v[1] - w->v[0]) * s0, v1 = w->v[0] + (w->v[1] - w->v[0]) * s1, vi = (v1 > v0 ? 1.f : -1.f) * 2.5f / 256.f;
    if (!end0) v0 += vi;
    if (!end1) v1 -= vi;
    PlV g[NL][NA];
    for (int j = 0; j < NA; j++) {
        int q = j < 3 ? j : j >= NA - 3 ? NA - 1 - j : 2, far_ = j >= NA - 3;
        float full = (tb - ta) * wid - ST_GAP, a = j < 3 ? in[j] : far_ ? full - in[q] : full * 0.5f, t = ta + (a + ST_GAP * 0.5f) / wid, tt = a / full - 0.5f;
        float P[2] = { c[0][0] + (c[1][0] - c[0][0]) * t, c[0][1] + (c[1][1] - c[0][1]) * t }, Q[2] = { c[2][0] + (c[3][0] - c[2][0]) * t, c[2][1] + (c[3][1] - c[2][1]) * t };
        float b0 = s0 * len + o0, b1 = s1 * len - o1, dp = st_side(w, P[0], P[1]), dq = st_side(w, Q[0], Q[1]);
        if (dp < 0 || dq < 0) {  // the rim of the deck or another walkway cuts it off
            float s = dp / (dp - dq) * len;
            if (dp < 0 && b0 < s) b0 = s;
            if (dq < 0 && b1 > s) b1 = s;
        }
        if (b1 < b0 + 2.5f * ST_ROUND) { if (dp < 0) b0 = b1 - 2.5f * ST_ROUND; else b1 = b0 + 2.5f * ST_ROUND; }
        for (int i = 0; i < nl; i++) {
            int e = i < 3 ? i : nl - 1 - i < 3 ? nl - 1 - i : 2, back = i >= nl - 3;
            float s = i < 3 ? b0 + in[i] : back ? b1 - in[e] : b0 + ST_ROUND + (b1 - b0 - 2 * ST_ROUND) * (float)(i - 2) / (float)(mid + 1);
            float d = drop[e] > drop[q] ? drop[e] : drop[q], f = s / len;
            float y = h + tilt * tt * 2 + 0.003f * powf(fabsf(2 * tt), 4.f) + 0.001f * sinf(s * 1.7f + ph), na = 0, ne = 0, n[3] = { 0, -1, 0 };
            if (d > 0) {
                n[1] = -(up[e] < up[q] ? up[e] : up[q]);
                na = q < 2 ? sqrtf(1 - up[q] * up[q]) * (far_ ? 1.f : -1.f) : 0; ne = e < 2 ? sqrtf(1 - up[e] * up[e]) * (back ? 1.f : -1.f) : 0;
            } else { na = lean + (j == 2 ? -0.30f : far_ ? 0.30f : 0); ne = lean2; }
            n[0] = da[0] * na + dl[0] * ne; n[2] = da[1] * na + dl[1] * ne;
            unit3(n);
            int open = (e < 2 && (back ? end1 : end0));  // an outer end gets light, a joint does not
            float k = tint * (d == 0 ? j == 2 || far_ ? 0.86f : 1.f : d < FL_THICK * 0.9f ? open ? 0.75f : 0.45f : open ? 0.55f : 0.06f);
            PlV *o = &g[i][j];
            memset(o, 0, sizeof(*o));
            o->p[0] = P[0] + (Q[0] - P[0]) * f; o->p[1] = w->y + (y < 0 ? 0 : y) + d; o->p[2] = P[1] + (Q[1] - P[1]) * f;
            for (int m = 0; m < 3; m++) o->n[m] = (int8_t)(n[m] * 127.f);
            const float col[3] = { 0.920f * (1 + warm), 0.895f, 0.860f * (1 - warm) };
            for (int m = 0; m < 3; m++) { float x = col[m] * k; o->c[m] = (uint8_t)((x > 1 ? 1 : x) * 255.f + 0.5f); }
            o->c[3] = (uint8_t)((e < 2 || q < 2 ? 1.f : gloss) * 255.f);  // dull edges: a shine there would only be specks
            float r = (f - s0) / (s1 - s0) + (e == 0 ? back ? d : -d : 0) / real;  // the grain runs on over the end
            const float ui = 4.0f / 512.f;
            o->uv[0] = ua + ui + (ub - ua - 2 * ui) * t;
            o->uv[1] = v0 + (v1 - v0) * r;
        }
    }
    if (pl_n + (nl - 1) * (NA - 1) * 6 > FL_MAX) return;
    for (int i = 0; i + 1 < nl; i++) for (int j = 0; j + 1 < NA; j++) {
        const PlV *q[6] = { &g[i][j], &g[i][j + 1], &g[i + 1][j], &g[i][j + 1], &g[i + 1][j + 1], &g[i + 1][j] };
        for (int k = 0; k < 6; k++) pl_v[pl_n++] = *q[k];
    }
}
static void st_planks(void) {
    for (int i = 0; i < ST_N; i++) {
        const Steg *w = &st_way[i];
        float u0 = w->e[0][0].u, u1 = w->e[0][w->n - 1].u;
        if (u0 > u1) { float t = u0; u0 = u1; u1 = t; }
        for (int n = (int)floorf(u0) - 1; n <= (int)floorf(u1) + 1; n++) for (int k = 0; k < 15; k++) {
            float ua = (float)st_seam[k] / 512.f + (float)n, ub = (float)st_seam[k + 1] / 512.f + (float)n, c[4][2], ta = 0, tb = 1, hi[2];
            float a = ua < u0 ? u0 : ua, b = ub > u1 ? u1 : ub;
            if (b - a < 0.010f) continue;
            for (int j = 0; j < 4; j++) st_at(w, j >> 1, j & 1 ? ub : ua, &c[j][0], &c[j][1]);
            ta = (a - ua) / (ub - ua); tb = (b - ua) / (ub - ua);
            // only the part of its width that lies on the right side of the border
            for (int j = 0; j < 2; j++) { float p = st_side(w, c[j][0], c[j][1]), q = st_side(w, c[j + 2][0], c[j + 2][1]); hi[j] = p > q ? p : q; }
            if (hi[0] <= 0 && hi[1] <= 0) continue;
            float cut = hi[0] * hi[1] < 0 ? hi[0] / (hi[0] - hi[1]) : -1;
            if (cut >= 0 && hi[0] < 0 && ta < cut) ta = cut;
            if (cut >= 0 && hi[1] < 0 && tb > cut) tb = cut;
            if ((tb - ta) * (ub - ua) < 0.010f) continue;
            float s[4] = { 0 };
            int m = 1;
            if (st_end[k] >= 0) for (int j = -1; j < 2; j++) {
                float q = ((float)st_end[k] / 256.f + (float)j - w->v[0]) / (w->v[1] - w->v[0]);
                if (q > 0.04f && q < 0.96f && m < 3) s[m++] = q;
            }
            s[m] = 1;
            for (int j = 0; j < m; j++) st_plank(w, c, ta, tb, s[j], s[j + 1], ua, ub, j == 0, j == m - 1);
        }
    }
}
static void st_quad(const float *a, const float *b, const float *c, const float *d, const float *n, const float *col) {
    const float *q[6] = { a, b, c, b, d, c };
    for (int k = 0; k < 6; k++) pl_put(q[k], n, col, 0, 0, -6, 0, 0);
}
// what lies below: a dark sheet, so that the joints are dark, and a beam under each edge
static void st_below(void) {
    static const float sea[3] = { 0.020f, 0.040f, 0.042f }, beam[3] = { 0.24f, 0.17f, 0.11f };  // dark, as in the shadow of the planks
    for (int i = 0; i < ST_N; i++) {
        const Steg *w = &st_way[i];
        float y0 = w->y + 0.056f, y1 = w->y + (w->n > 2 ? 0.20f : 0.14f), ys = w->y + 0.110f;
        for (int j = 0; j + 1 < w->n; j++) {
            float L[2][2], R[2][2], P[4][2][2];  // four lines along the way: outer and inner side of the beams
            for (int k = 0; k < 2; k++) {
                const StP *l = &w->e[0][j + k], *r = &w->e[1][j + k];
                L[k][0] = l->x; L[k][1] = l->z; R[k][0] = r->x; R[k][1] = r->z;
                static const float f[4] = { 0.075f, 0.120f, 0.880f, 0.925f };
                for (int q = 0; q < 4; q++) for (int m = 0; m < 2; m++) P[q][k][m] = L[k][m] + (R[k][m] - L[k][m]) * f[q];
            }
            float s[3] = { L[0][1] - L[1][1], 0, L[1][0] - L[0][0] }, flat[3] = { 0, -1, 0 }, down[3] = { 0, 1, 0 }, back[3];
            unit3(s);
            if (s[0] * (L[1][0] - R[1][0]) + s[2] * (L[1][1] - R[1][1]) < 0) { s[0] = -s[0]; s[2] = -s[2]; }  // out of the first edge
            for (int k = 0; k < 3; k++) back[k] = -s[k];
            #define ST_V(q, k, y) (float[3]) { P[q][k][0], y, P[q][k][1] }
            st_quad(ST_V(1, 0, ys), ST_V(2, 0, ys), ST_V(1, 1, ys), ST_V(2, 1, ys), flat, sea);
            for (int q = 0; q < 4; q++) st_quad(ST_V(q, 0, y0), ST_V(q, 0, y1), ST_V(q, 1, y0), ST_V(q, 1, y1), q & 1 ? back : s, beam);
            for (int q = 0; q < 4; q += 2) st_quad(ST_V(q, 0, y1), ST_V(q + 1, 0, y1), ST_V(q, 1, y1), ST_V(q + 1, 1, y1), down, beam);
            #undef ST_V
        }
    }
    // no water between the deck and the first plank
    static const float gap[4][4] = { { 5.30f, 9.05f, -18.36f, -18.24f }, { -4.90f, -1.10f, 18.24f, 18.36f }, { -9.24f, -9.06f, 7.42f, 10.11f }, { 9.06f, 9.24f, 8.55f, 11.25f } };
    for (int i = 0; i < 4; i++) fl_box(gap[i][0], gap[i][1], 0.054f, 0.060f, gap[i][2], gap[i][3], sea);
}
static void st_shadow(const float *col) {  // what throws the shadow
    static const float n[3] = { 0, -1, 0 };
    for (int i = 0; i < ST_N; i++) {
        const Steg *w = &st_way[i];
        for (int j = 0; j + 1 < w->n; j++) {
            float p[4][3];
            for (int k = 0; k < 4; k++) { const StP *e = &w->e[k & 1][j + (k >> 1)]; p[k][0] = e->x; p[k][1] = w->y + 0.018f; p[k][2] = e->z; }
            st_quad(p[0], p[1], p[2], p[3], n, col);
        }
    }
}
