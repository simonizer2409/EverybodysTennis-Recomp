// The remastered look, Amorette's hair (included by remaster_round.inc): every strand as a real, rounded shape.
//
// Her hair is flat faces with strands painted on them, parted by dark lines and by notches at the tips. Between two of
// these lines the surface is arched here, so the light runs over every strand; at the lines, at the tips and where two
// faces with different pieces of the picture meet it lies on the old surface, which stays below. Picture coordinates: 128ths.

typedef struct { float u, tip, left, right; } AmPart;  // a line between two strands; from v = tip on a notch, so wide at the end
static const AmPart am_h_front[] = { { -3.1f, 0, 0, 0 }, { 11.5f, 0, 0, 0 }, { 19.2f, 104, 1.6f, 3.3f }, { 28.0f, 0, 0, 0 }, { 39.2f, 113, 1.2f, 2.9f }, { 47.0f, 0, 0, 0 }, { 57.6f, 0, 0, 0 } };
static const AmPart am_h_back[] = { { 61.6f, 0, 0, 0 }, { 71.4f, 109, 2.5f, 2.1f }, { 78.0f, 0, 0, 0 }, { 85.2f, 115, 1.6f, 1.9f }, { 90.6f, 0, 0, 0 }, { 100.8f, 0, 0, 0 } };
static const AmPart am_h_edge[] = { { 97.6f, 0, 0, 0 }, { 104.0f, 0, 0, 0 }, { 111.6f, 93, 2.3f, 1.4f }, { 117.8f, 0, 0, 0 }, { 126.7f, 0, 0, 0 } };
static const float am_h_high[7] = { 1.0f, 0.78f, 1.12f, 0.85f, 1.05f, 0.75f, 1.0f };  // no two neighbours alike
// where a face ends or meets one with another piece of the picture: the strands run out there
static const float am_h_rim[4][5][2] = { { { 0, 53 }, { 42.2f, 55.6f }, { 57.1f, 89.9f }, { 57.6f, 127.1f }, { 57.6f, 140 } }, { { 61.6f, 29.5f }, { 74.8f, 10.9f }, { 95.7f, 4.5f }, { 101, 4.5f }, { 110, 4.5f } },
    { { 97.5f, 51.1f }, { 105.7f, 62.5f }, { 106.0f, 93.9f }, { 106.5f, 127.1f }, { 106.5f, 140 } }, { { 103.9f, 51.1f }, { 96.7f, 62.5f }, { 99.8f, 67.9f }, { 99.1f, 99.7f }, { 99.2f, 140 } } };
// the blond hair of the ball gown: the sheet at the back, the one at the side; its strands follow the border of the sheet
static const AmPart am_h_blond[2][8] = { { { 1, 0, 0, 0 }, { 3.8f, 0, 0, 0 }, { 8.8f, 0, 0, 0 }, { 14.2f, 0, 0, 0 }, { 18.4f, 0, 0, 0 }, { 22.6f, 0, 0, 0 }, { 26.2f, 0, 0, 0 }, { 29, 0, 0, 0 } },
    { { 30, 0, 0, 0 }, { 32.4f, 0, 0, 0 }, { 36.9f, 0, 0, 0 }, { 41.7f, 0, 0, 0 }, { 45.6f, 0, 0, 0 }, { 50.4f, 0, 0, 0 }, { 54.3f, 0, 0, 0 }, { 60, 0, 0, 0 } } };
static const float am_h_left[6][2] = { { 26, 67 }, { 43, 40 }, { 62.5f, 37.3f }, { 86, 36.7f }, { 104, 29.5f }, { 122, 35 } }, am_h_right[6][2] = { { 26, 68 }, { 43, 65.5f }, { 60, 64 }, { 87, 66.5f }, { 104, 64.5f }, { 115, 55 } };
static const float am_h_low[5][2] = { { 27, 105 }, { 35, 122.3f }, { 55, 115.5f }, { 64.8f, 104 }, { 65, 103.8f } };
static float am_h_line(const float (*l)[2], float v) {
    int i = 0;
    while (i < 4 && v > l[i + 1][0]) i++;
    float t = (v - l[i][0]) / (l[i + 1][0] - l[i][0]);
    return l[i][1] + (l[i + 1][1] - l[i][1]) * (t < 0 ? 0 : t > 1 ? 1 : t);
}
#define AM_STRAND 0.0062f
// blond: single strands lie in locks, and no two of them are alike; without the locks they look like cords side by side
static const float am_h_fair[7] = { 0.95f, 0.50f, 0.78f, 1.02f, 0.46f, 0.88f, 0.62f };
static const int am_h_lock[2][4] = { { 0, 2, 5, 7 }, { 0, 3, 5, 7 } };
#define AM_LOCK 0.0066f

static float am_step(float a, float b, float x) { x = (x - a) / (b - a); x = x < 0 ? 0 : x > 1 ? 1 : x; return x * x * (3 - 2 * x); }
typedef struct { Vtx v; float s, f, lit; } AmH;  // s: number of the strand and place across it, f: how much of the height is left, lit: the same for the light
static float am_h_free(const float (*l)[2], float u, float v) {
    float best = 1e9f;
    for (int i = 0; i < 4; i++) {
        float x = l[i + 1][0] - l[i][0], y = l[i + 1][1] - l[i][1], t = ((u - l[i][0]) * x + (v - l[i][1]) * y) / (x * x + y * y);
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        float d = hypotf(u - l[i][0] - x * t, v - l[i][1] - y * t);
        if (l == am_h_rim[0] && !i) d = fmaxf(d - 3, 0) * 0.42f;  // the fringe comes out from under the crown: slowly
        best = fminf(best, d);
    }
    return am_step(0.2f, 5, best);
}
static float am_h_place(const AmPart *p, float u, float v) {  // across the strand that begins at line p: 0 to 1, further out in the notches beside it
    float a = p[0].u + (p[0].tip > 0 && v > p[0].tip ? p[0].right * (v - p[0].tip) / (126 - p[0].tip) : 0);
    float b = p[1].u - (p[1].tip > 0 && v > p[1].tip ? p[1].left * (v - p[1].tip) / (126 - p[1].tip) : 0);
    return (u - a) / (b - a);
}
static const AmPart *am_h_at(int part, int rim, AmH *h, float *su) {
    const AmPart *p = part == 0 ? am_h_front : part == 1 ? am_h_back : part == 2 ? am_h_edge : am_h_blond[part - 3];
    int n = part == 0 ? 7 : part == 1 ? 6 : part == 2 ? 5 : 8, i = 0;
    float u = h->v.u * 128, v = h->v.v * 128, a;
    h->f = am_step(126.3f, 120, v);
    if (part) h->f *= am_step(4, 16, v);
    if (part == 4) {
        float l = am_h_line(am_h_left, v), r = am_h_line(am_h_right, v);
        h->f = am_step(30, 48, v) * am_h_free(am_h_low, u, v);
        u = 30 + 30 * (u - l) / (r - l);
    }
    if (rim >= 0) h->f *= am_h_free(am_h_rim[rim], u, v);
    if (part == 1 && v < 29.5f) u = 95.7f - (95.7f - u) / powf((v < 2 ? 2 : v) / 29.5f, 0.65f);  // at the crown they run together
    while (i < n - 2 && u >= p[i + 1].u) i++;
    a = am_h_place(&p[i], u, v);
    h->lit = h->f;  // without the next step, which would show every small face
    for (int k = 0; k < 2; k++) if (p[i + k].tip > 0) {  // flat beside a notch: a steep side there would show the old outline through
        float w = am_step(p[i + k].tip - 10, p[i + k].tip, v), d = (k ? 1 - a : a) * (p[i + 1].u - p[i].u);
        h->f *= 1 - w * (1 - am_step(0.6f, 4.2f, d));
    }
    h->s = i + (a < 0 ? 0 : a > 1 ? 1 : a);
    *su = u;
    return p;
}
static int am_h_cut(const AmH *in, int n, float at, float side, AmH *o) {
    int m = 0;
    for (int i = 0; i < n; i++) {
        const AmH *a = &in[i], *b = &in[(i + 1) % n];
        float x = (a->s - at) * side, y = (b->s - at) * side;
        if (x >= 0) o[m++] = *a;
        if ((x > 0 && y < 0) || (x < 0 && y > 0)) {
            float t = x / (x - y), *r = (float *)&o[m];
            for (int k = 0; k < (int)(sizeof(AmH) / sizeof(float)); k++) r[k] = ((const float *)a)[k] + (((const float *)b)[k] - ((const float *)a)[k]) * t;
            o[m++].s = at;
        }
    }
    return m;
}
static void am_hair(const Vtx *of, const Vtx *x, const Vtx *y, const Vtx *z) {  // of: the game's triangle
    static const float at[7] = { 0, 0.07f, 0.24f, 0.5f, 0.76f, 0.93f, 1 };
    float cu = (x->u + y->u + z->u) * 128 / 3, cv = (x->v + y->v + z->v) * 128 / 3;
    int blond = g_rm_nrm == 1 + AM_BLOND;
    if (blond ? cu > 68.3f || (cu > 29.6f && cv < 25) || (cu > 29.6f && cu < 50 && cv < 41.5f && cv < 58.6f - 0.42f * cu) : cu < 60.5f && cv < 54) return;  // her neck and ears
    if (g_rm_nrm == 1 + AM_SATIN) return;
    int part = blond ? (cu < 29.3f ? 3 : 4) : cu < 59.5f ? 0 : cu < 95.7f ? 1 : 2, rim = part < 2 ? part : -1;
    if (part == 2) for (int i = 0; i < 3; i++) {
        float u = of[i].u * 128, v = of[i].v * 128;
        if (v > 60 && u > 105.4f && u < 106.7f) rim = 2;
        else if (v > 60 && ((u > 96.6f && u < 96.9f) || (u > 98.9f && u < 100))) rim = 3;
    }
    AmH p[3] = { { *x, 0, 0, 0 }, { *y, 0, 0, 0 }, { *z, 0, 0, 0 } };
    float lo = 99, hi = 0, e[3], f[3], g[3], q[3], su[3];
    const AmPart *line = NULL;
    for (int i = 0; i < 3; i++) { line = am_h_at(part, rim, &p[i], &su[i]); lo = fminf(lo, p[i].s); hi = fmaxf(hi, p[i].s); }
    if (p[0].f + p[1].f + p[2].f <= 0) return;
    for (int k = 0; k < 3; k++) { e[k] = y->wp[k] - x->wp[k]; f[k] = z->wp[k] - x->wp[k]; }
    float ee = dot3(e, e), ef = dot3(e, f), ff = dot3(f, f), det = ee * ff - ef * ef;
    if (det < 1e-18f) return;
    for (int k = 0; k < 3; k++) {  // how the height grows, per metre
        float f1 = p[1].lit - p[0].lit, f2 = p[2].lit - p[0].lit;
        q[k] = ((ff * f1 - ef * f2) * e[k] + (ee * f2 - ef * f1) * f[k]) / det;
    }
    int last = (part == 0 ? 7 : part == 1 ? 6 : part == 2 ? 5 : 8) - 2;
    for (int i = (int)lo; i <= (int)hi && i <= last; i++) for (int b = 0; b < 6; b++) {
        AmH c[8], w[8];
        if (!b) {  // every strand by its own lines: a triangle may reach across a notch
            float l = 1e9f, h = -1e9f;
            for (int j = 0; j < 3; j++) { float t = am_h_place(&line[i], su[j], p[j].v.v * 128); p[j].s = i + t; l = fminf(l, t); h = fmaxf(h, t); }
            if (l >= 1 || h <= 0) break;
            float s1 = p[1].s - p[0].s, s2 = p[2].s - p[0].s;
            for (int k = 0; k < 3; k++) g[k] = ((ff * s1 - ef * s2) * e[k] + (ee * s2 - ef * s1) * f[k]) / det;  // how the place across it grows, per metre
        }
        int n = am_h_cut(p, 3, i + at[b], 1, c);
        if (n < 3) continue;
        n = am_h_cut(c, n, i + at[b + 1], -1, w);
        if (n < 3) continue;
        float high = AM_STRAND * (blond ? am_h_fair[(i + part * 3) % 7] : am_h_high[(i + part * 2) % 7]), la = 0, lb = 1;
        if (blond) for (int k = 0; k < 3; k++) if (i >= am_h_lock[part - 3][k] && i < am_h_lock[part - 3][k + 1]) { la = (float)am_h_lock[part - 3][k]; lb = (float)am_h_lock[part - 3][k + 1]; }
        Vtx o[8];
        for (int j = 0; j < n; j++) {
            float t = w[j].s - i, r = sqrtf(fmaxf(4 * t * (1 - t), 0)), d = 2 * (1 - 2 * t) / fmaxf(r, 0.4f), m[3];
            float T = (w[j].s - la) / (lb - la), Rl = blond ? sqrtf(fmaxf(4 * T * (1 - T), 0)) : 0, D = blond ? 2 * (1 - 2 * T) / fmaxf(Rl, 0.4f) / (lb - la) : 0;
            for (int k = 0; k < 3; k++) m[k] = w[j].v.wn[k] - high * (d * w[j].lit * g[k] + r * q[k]) - AM_LOCK * (D * w[j].lit * g[k] + Rl * q[k]);
            AmP a = { w[j].v, 0 };
            am_put(&a, (high * r + AM_LOCK * Rl) * w[j].f + 0.0006f, m, &o[j]);
            if (blond) {  // deep between two strands, deeper between two locks, it is darker and warmer; every strand has its own tone
                float dk = (1 - 0.30f * (1 - r) * w[j].lit) * (1 - 0.26f * (1 - Rl) * w[j].lit) * (0.93f + 0.13f * am_h_fair[(i * 2 + part) % 7]);
                o[j].r *= dk; o[j].g *= dk * (0.94f + 0.06f * r); o[j].b *= dk * (0.86f + 0.14f * r);
                o[j].base[0] *= dk; o[j].base[1] *= dk * (0.94f + 0.06f * r); o[j].base[2] *= dk * (0.86f + 0.14f * r);
            }
        }
        for (int j = 2; j < n; j++) am_face(&o[0], &o[j - 1], &o[j]);
    }
}
