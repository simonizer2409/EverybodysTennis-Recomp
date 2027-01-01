// The remastered look, net and flags on Laguna Beach (included by remaster.inc).
//
// The net: a band of folded cloth over a cord, a strap with a buckle in the middle, a cord below; its mesh is drawn by
// rm.frag, line by line, so that it stays fine and clear at every distance and the ball is always seen through it.
// The flags: a bent pole, a sleeve around it, cloth with folds that moves in the wind (rm_plant.vert) and an ornament that
// hangs from the tip. Their cloth keeps the texture of the game or of the texture pack.
// All shapes come from the few curves below; metres, y points DOWN.

#define CL_MAX 400000
static VkBuffer cl_vb;
static int cl_range[6];  // first corners of: red flags, yellow flags, net without mesh, mesh, shadow of the mesh, end

static void cl_quad(const PlV *a, const PlV *b, const PlV *c, const PlV *d) {  // a b / c d
    if (pl_n + 6 > CL_MAX) return;
    PlV *o = pl_v + pl_n;
    o[0] = *a; o[1] = *b; o[2] = *c; o[3] = *c; o[4] = *b; o[5] = *d;
    pl_n += 6;
}
static PlV cl_v(const float *p, const float *n, const float *c, float through, float u, float v, float sway, float phase) {
    int at = pl_n;
    PlV r;
    pl_put(p, n, c, through, u, v, sway, phase);
    r = pl_v[at];
    pl_n = at;
    return r;
}
// a sheet of w * h points; thick > 0: cloth with two sides
typedef struct { float p[3], uv[2], sway, phase; } ClP;
#define CL_W 65
#define CL_H 128
static ClP cl_p[CL_H][CL_W];
static void cl_sheet(int w, int h, const float *c, float through, float thick) {
    static PlV o[2][CL_H][CL_W];
    int sides = thick > 0 ? 2 : 1;
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        const ClP *q = &cl_p[j][i], *l = &cl_p[j][i ? i - 1 : 0], *r = &cl_p[j][i < w - 1 ? i + 1 : i], *t = &cl_p[j ? j - 1 : 0][i], *b = &cl_p[j < h - 1 ? j + 1 : j][i];
        float x[3], y[3], n[3];
        for (int k = 0; k < 3; k++) { x[k] = r->p[k] - l->p[k]; y[k] = b->p[k] - t->p[k]; }
        pl_cross(x, y, n);
        if (unit3(n) <= 0) n[2] = 1;
        for (int s = 0; s < sides; s++) {
            float p[3], m[3];
            for (int k = 0; k < 3; k++) { m[k] = s ? -n[k] : n[k]; p[k] = q->p[k] + m[k] * thick * 0.5f; }
            o[s][j][i] = cl_v(p, m, c, through, q->uv[0], q->uv[1], q->sway, q->phase);
        }
    }
    for (int s = 0; s < sides; s++) for (int j = 0; j < h - 1; j++) for (int i = 0; i < w - 1; i++) cl_quad(&o[s][j][i], &o[s][j][i + 1], &o[s][j + 1][i], &o[s][j + 1][i + 1]);
}

// ---------------------------------------------------------------- flags

typedef struct { float x, z; } ClFoot;
static const ClFoot cl_red[] = { { -10.08f, -18.13f }, { -10.01f, -5.77f }, { -10.08f, 5.55f }, { -10.06f, 18.09f }, { 10.20f, -12.03f }, { 10.20f, 0.0f }, { 10.20f, 12.07f } };
static const ClFoot cl_yellow[] = { { -10.11f, -12.16f }, { -10.08f, 0.0f }, { -10.11f, 11.77f }, { 10.22f, -17.96f }, { 10.22f, -5.57f }, { 10.22f, 5.74f }, { 10.22f, 18.27f } };
#define CL_LEN 256
static float cl_curve[CL_LEN + 1][2], cl_len;  // the pole from tip to foot in even steps: inwards, up

static void cl_pole_curve(void) {
    static const float b[4][2] = { { 3.63f, -8.65f }, { 1.21f, -9.87f }, { 0.04f, -3.71f }, { 0, -0.60f } };
    static float q[2049][2], at[2049];
    for (int i = 0; i <= 2048; i++) {
        float t = i / 2048.f, s = 1 - t;
        for (int k = 0; k < 2; k++) q[i][k] = s * s * s * b[0][k] + 3 * s * s * t * b[1][k] + 3 * s * t * t * b[2][k] + t * t * t * b[3][k];
        at[i] = i ? at[i - 1] + hypotf(q[i][0] - q[i - 1][0], q[i][1] - q[i - 1][1]) : 0;
    }
    cl_len = at[2048];
    for (int i = 0, j = 0; i <= CL_LEN; i++) {
        float want = cl_len * i / CL_LEN;
        while (j < 2047 && at[j + 1] < want) j++;
        float f = (want - at[j]) / (at[j + 1] - at[j]);
        for (int k = 0; k < 2; k++) cl_curve[i][k] = q[j][k] + (q[j + 1][k] - q[j][k]) * f;
    }
}
static void cl_at(float s, float *p, float *t) {  // s metres from the tip: place and direction; goes on straight at both ends
    float f = s / cl_len * CL_LEN;
    int i = (int)floorf(f);
    i = i < 0 ? 0 : i > CL_LEN - 1 ? CL_LEN - 1 : i;
    f -= (float)i;
    t[0] = cl_curve[i + 1][0] - cl_curve[i][0]; t[1] = cl_curve[i + 1][1] - cl_curve[i][1];
    for (int k = 0; k < 2; k++) p[k] = cl_curve[i][k] + t[k] * f;
    float l = hypotf(t[0], t[1]);
    t[0] /= l; t[1] /= l;
}
static float cl_width(float s) { return 0.06f + 0.54f * (1.f - expf(-s / 3.f)); }  // of the cloth
// a tube along the pole: r0, r1 its radius; gathers: small folds of the sleeve
static void cl_tube(const ClFoot *f, float dir, float s0, float s1, int steps, float r0, float r1, float gathers, float u0, float u1, float vper) {
    static const float white[3] = { 1, 1, 1 };
    const int w = 9;
    for (int j = 0; j <= steps; j++) {
        float s = s0 + (s1 - s0) * j / steps, p[2], t[2];
        cl_at(s, p, t);
        float r = r0 + (r1 - r0) * j / steps;
        for (int i = 0; i < w; i++) {
            float a = 6.28318f * i / (w - 1), g = 1.f + gathers * (sinf(s * 41.f + 1.3f * sinf(a)) + 0.6f * sinf(s * 67.f + a));
            float o = cosf(a) * r * g, z = sinf(a) * r * g;
            ClP *q = &cl_p[j][i];
            q->p[0] = f->x + dir * (p[0] - t[1] * o); q->p[1] = p[1] + t[0] * o; q->p[2] = f->z + dir * z;
            float m = (float)i / (w - 1) * 2.f; if (m > 1) m = 2 - m;
            q->uv[0] = u0 + (u1 - u0) * m; q->uv[1] = s * vper;
            q->sway = q->phase = 0;
        }
    }
    cl_sheet(w, steps + 1, white, 1, 0);
}
static void cl_flag(const ClFoot *f, int no) {
    static const float white[3] = { 1, 1, 1 };
    float dir = f->x > 0 ? -1.f : 1.f, ph = (float)no * 1.7f;  // inwards
    cl_tube(f, dir, -0.10f, 0.05f, 2, 0.012f, 0.020f, 0, 0.035f, 0.080f, 1.1f);       // the tip
    cl_tube(f, dir, cl_len - 0.03f, cl_len + 0.90f, 5, 0.036f, 0.040f, 0, 0.032f, 0.083f, 1.1f);  // the foot
    cl_tube(f, dir, 0.f, cl_len, 72, 0.026f, 0.046f, 0.045f, 0.925f, 0.985f, 0.72f);  // the sleeve
    // the cloth
    const int w = 12, h = 64;
    float v = 0, last = 0;
    for (int j = 0; j < h; j++) {
        float g = (float)j / (h - 1), s = 0.02f + (cl_len - 0.02f) * g, p[2], t[2], wd = cl_width(s), big = wd / 0.57f;
        cl_at(s, p, t);
        v += (s - last) / (2.3f * wd + 0.25f);
        last = s;
        for (int i = 0; i < w; i++) {
            float q = (float)i / (w - 1), d = wd * q;
            ClP *o = &cl_p[j][i];
            float in[2] = { t[1], -t[0] };  // across, away from the pole
            if (in[0] < 0) { in[0] = -in[0]; in[1] = -in[1]; }
            float fold = 0.026f * sinf(6.2832f * (s * 0.85f + q * 1.1f) + ph) + 0.013f * sinf(6.2832f * (s * 1.9f + q * 1.9f) + ph * 2.f);
            float belly = 0.085f * sinf(2.6f * q) * (0.7f + 0.3f * sinf(s * 0.8f + ph));
            float z = big * (belly + fold * (0.25f + 0.75f * q));
            o->p[0] = f->x + dir * (p[0] + in[0] * d); o->p[1] = p[1] + in[1] * d; o->p[2] = f->z + dir * z;
            o->uv[0] = 0.93f - 0.385f * q; o->uv[1] = v;
            o->sway = 0.13f * big * q * q; o->phase = -s * 1.6f + ph;
        }
    }
    cl_sheet(w, h, white, 1, 0.006f);
    // the ornament at the tip: a leaf of cloth, a smaller one, a tassel
    const float len = 3.05f;
    const int tw = 5, th = 48;
    float tip[2], td[2];
    cl_at(0, tip, td);
#define TAIL_AT(s, o) { float e_ = (s) / len; (o)[0] = f->x + dir * (tip[0] + 0.05f + 0.22f * e_ + 0.05f * sinf((s) * 1.5f + ph)); (o)[1] = tip[1] + 0.02f + (s); (o)[2] = f->z + 0.06f * sinf((s) * 1.9f + ph); }
#define TAIL_SWAY(s) (0.46f * powf((s) / len, 1.6f))
    for (int j = 0; j < th; j++) {
        float s = 2.44f * j / (th - 1), a = 0.55f * sinf(s * 1.4f + ph) + 0.3f, c[3], hw = 0.011f;
        if (s > 0.10f && s < 1.38f) { float x = (s - 0.10f) / 1.28f; hw += 0.135f * powf(sinf(3.14159f * powf(x, 0.75f)), 0.8f); }
        if (s > 1.72f && s < 2.40f) { float x = (s - 1.72f) / 0.68f; hw += 0.088f * powf(sinf(3.14159f * powf(x, 0.8f)), 0.8f); }
        TAIL_AT(s, c)
        for (int i = 0; i < tw; i++) {
            float q = (float)i / (tw - 1) * 2 - 1, cup = 0.22f * hw * q * q + 0.012f * sinf(s * 9.f + q * 2.f) * fabsf(q);
            ClP *o = &cl_p[j][i];
            o->p[0] = c[0] + q * hw * cosf(a) - cup * sinf(a); o->p[1] = c[1]; o->p[2] = c[2] + q * hw * sinf(a) + cup * cosf(a);
            o->uv[0] = 0.75f + q * hw * 0.9f; o->uv[1] = s * 0.8f + ph;
            o->sway = TAIL_SWAY(s); o->phase = -s * 0.9f + ph;
        }
    }
    cl_sheet(tw, th, white, 1, 0.006f);
    for (int b = 0; b < 3; b++) {  // beads where the parts meet
        static const float at[3] = { 0.07f, 1.55f, 2.45f }, br[3] = { 0.024f, 0.030f, 0.036f };
        float c[3];
        TAIL_AT(at[b], c)
        for (int j = 0; j < 7; j++) for (int i = 0; i < 9; i++) {
            float a = 3.14159f * j / 6, e = 6.28318f * i / 8;
            ClP *o = &cl_p[j][i];
            o->p[0] = c[0] + br[b] * sinf(a) * cosf(e); o->p[1] = c[1] - br[b] * 1.2f * cosf(a); o->p[2] = c[2] + br[b] * sinf(a) * sinf(e);
            o->uv[0] = 0.035f + 0.045f * (i < 5 ? i : 8 - i) / 4.f; o->uv[1] = 0.05f + 0.05f * j / 6;
            o->sway = TAIL_SWAY(at[b]); o->phase = -at[b] * 0.9f + ph;
        }
        cl_sheet(9, 7, white, 1, 0);
    }
    for (int k = 0; k < 9; k++) {
        float e = 6.28318f * k / 9.f + ph, l = 0.50f + 0.10f * sinf(k * 2.4f);
        for (int j = 0; j < 9; j++) {
            float g = j / 8.f, s = 2.47f + l * g, c[3], out = 0.018f + 0.050f * g * g + 0.012f * sinf(g * 3.1f), r = 0.0105f * (1.f - 0.45f * g);
            TAIL_AT(s, c)
            for (int i = 0; i < 5; i++) {
                float a = 6.28318f * i / 4;
                ClP *o = &cl_p[j][i];
                o->p[0] = c[0] + out * cosf(e) + r * cosf(a); o->p[1] = c[1]; o->p[2] = c[2] + out * sinf(e) + r * sinf(a);
                o->uv[0] = 0.70f + 0.01f * i; o->uv[1] = s;
                o->sway = TAIL_SWAY(s); o->phase = -s * 0.9f + ph;
            }
        }
        cl_sheet(5, 9, white, 1, 0);
    }
}

// ---------------------------------------------------------------- net

#define CL_NETX 4.93f
#define CL_BAND 0.076f
static float cl_top(float x) { x = fabsf(x) / 4.95f; return -0.845f - 0.12f * x * x * x; }  // of the mesh; it hangs a little to the middle
static const float cl_white[3] = { 0.97f, 0.95f, 0.98f }, cl_metal[3] = { 0.60f, 0.60f, 0.62f };

static void cl_bar(float x0, float y0, float x1, float y1, float r, float z, const float *c, float mode) {  // a round bar in the plane of the net
    float d[2] = { x1 - x0, y1 - y0 }, l = hypotf(d[0], d[1]);
    PlV q[2][7];
    for (int j = 0; j < 2; j++) for (int i = 0; i < 7; i++) {
        float a = 6.28318f * i / 6, n[3] = { -d[1] / l * cosf(a), d[0] / l * cosf(a), sinf(a) };
        float p[3] = { x0 + d[0] * j + n[0] * r, y0 + d[1] * j + n[1] * r, z + n[2] * r };
        q[j][i] = cl_v(p, n, c, 0, 0, mode, 0, 0);
    }
    for (int i = 0; i < 6; i++) cl_quad(&q[0][i], &q[0][i + 1], &q[1][i], &q[1][i + 1]);
}
static void cl_net(void) {
    // the band: folded over the cord, both sides; the side of the game's camera lies in the shade, its normals are bent up so that it stays as light as it was
    static const float prof[9][2] = { { 0.076f, -0.0065f }, { 0.050f, -0.0085f }, { 0.016f, -0.0110f }, { 0.004f, -0.0085f }, { 0, 0 }, { 0.004f, 0.0085f }, { 0.016f, 0.0110f }, { 0.050f, 0.0085f }, { 0.076f, 0.0065f } };
    static const float nrm[9][2] = { { -0.76f, -0.65f }, { -0.78f, -0.62f }, { -0.80f, -0.60f }, { -0.88f, -0.47f }, { -1, 0 }, { -0.80f, 0.60f }, { -0.45f, 0.89f }, { -0.30f, 0.95f }, { -0.25f, 0.97f } };
    static PlV o[2][9];
    const int n = 160;
    for (int j = 0; j <= n; j++) {
        float x = -CL_NETX + 2 * CL_NETX * j / n;
        for (int i = 0; i < 9; i++) {
            float low = prof[i][0] / CL_BAND, wave = low * (0.0030f * sinf(x * 17.f) + 0.0022f * sinf(x * 29.f + 1.f));
            float p[3] = { x, cl_top(x) - CL_BAND + prof[i][0] + low * 0.0015f * sinf(x * 23.f), prof[i][1] + wave };
            float m[3] = { -low * (0.051f * cosf(x * 17.f) + 0.064f * cosf(x * 29.f + 1.f)) * (nrm[i][1] < 0 ? -1.f : 1.f), nrm[i][0], nrm[i][1] };
            unit3(m);
            o[j & 1][i] = cl_v(p, m, cl_white, 0.75f, prof[i][0], -7, 0, 0);
        }
        if (j) for (int i = 0; i < 8; i++) cl_quad(&o[~j & 1][i], &o[~j & 1][i + 1], &o[j & 1][i], &o[j & 1][i + 1]);
    }
    // the strap in the middle: over the band, down to the floor on both sides
    const float top = cl_top(0) - CL_BAND - 0.004f, foot = -0.035f;
    for (int s = -1; s <= 1; s += 2) {
        static PlV q[2][11];
        for (int j = 0; j < 11; j++) {
            float g = j / 10.f, y = j == 0 ? top : j == 1 ? top + 0.005f : top + 0.016f + (foot - top - 0.016f) * (j - 2) / 8.f, z = j == 0 ? 0 : j == 1 ? 0.0115f : j < 4 ? 0.0145f : 0.0100f;
            float m[3] = { 0, j == 0 ? -1.f : j == 1 ? -0.8f : s < 0 ? -1.2f : -0.28f, j == 0 ? 0 : (float)s };
            unit3(m);
            for (int e = 0; e < 2; e++) {
                float p[3] = { e ? 0.047f : -0.047f, y, s * (z + 0.0012f * sinf(g * 9.f)) };
                q[e][j] = cl_v(p, m, cl_white, 0.6f, 0.03f, -8, 0, 0);
            }
        }
        for (int j = 0; j < 10; j++) cl_quad(&q[0][j], &q[1][j], &q[0][j + 1], &q[1][j + 1]);
        float z = s * 0.018f;  // the buckle
        cl_bar(-0.053f, -0.280f, 0.053f, -0.280f, 0.0055f, z, cl_metal, -1);
        cl_bar(-0.053f, -0.200f, 0.053f, -0.200f, 0.0055f, z, cl_metal, -1);
        cl_bar(-0.053f, -0.280f, -0.053f, -0.200f, 0.0055f, z, cl_metal, -1);
        cl_bar(0.053f, -0.280f, 0.053f, -0.200f, 0.0055f, z, cl_metal, -1);
        cl_bar(-0.050f, -0.240f, 0.050f, -0.240f, 0.0045f, z, cl_metal, -1);
    }
    static const float cord[3] = { 0.30f, 0.31f, 0.29f };
    cl_bar(-CL_NETX, -0.026f, CL_NETX, -0.026f, 0.0055f, 0, cord, -1);
}
static void cl_mesh(void) {
    static const float dark[3] = { 0.17f, 0.18f, 0.16f }, n[3] = { 0, 0, -1 };
    PlV o[2][2];
    for (int j = 0; j <= 80; j++) {
        float x = -CL_NETX + 2 * CL_NETX * j / 80;
        for (int e = 0; e < 2; e++) {
            float p[3] = { x, e ? -0.026f : cl_top(x) - 0.004f, 0 };
            o[j & 1][e] = cl_v(p, n, dark, 0.5f, e * 17.f, -6, 0, 0);
        }
        if (j) cl_quad(&o[~j & 1][0], &o[j & 1][0], &o[~j & 1][1], &o[j & 1][1]);
    }
}
static void cl_mesh_shadow(void) {  // coarser and thicker cords: the soft edge of the shadow blurs them to a light shade
    static const float no[3] = { 0, 0, 0 }, n[3] = { 0, 0, -1 };
    PlV o[4];
    for (int i = 0; i < 98 + 8; i++) for (int part = 0; part < (i < 98 ? 1 : 24); part++) {
        float x0, x1, x = -CL_NETX + 0.1f * i;
        if (i < 98) { x0 = x; x1 = x + 0.016f; } else { x0 = -CL_NETX + 2 * CL_NETX * part / 24; x1 = x0 + 2 * CL_NETX / 24; }
        float g = (i - 98 + 0.5f) / 8.f;
        for (int k = 0; k < 4; k++) {
            float px = k & 1 ? x1 : x0, t = cl_top(px), p[3] = { px, i < 98 ? (k & 2 ? -0.03f : t) : t * (1 - g) - 0.03f * g + (k & 2 ? 0.016f : 0), 0 };
            o[k] = cl_v(p, n, no, 0, 0, -1, 0, 0);
        }
        cl_quad(&o[0], &o[1], &o[2], &o[3]);
    }
}
static int cl_ready(void) {
    static int state;  // 0 not tried, 1 ready, -1 not possible
    if (state) return state > 0;
    state = -1;
    double t0 = vk_ms_now();
    PlV *keep = pl_v;
    int kn = pl_n;
    pl_v = malloc(sizeof(PlV) * (CL_MAX + 1));
    if (!pl_v) { pl_v = keep; return 0; }
    pl_n = 0;
    cl_pole_curve();
    for (int i = 0; i < 7; i++) cl_flag(&cl_red[i], i);
    cl_range[1] = pl_n;
    for (int i = 0; i < 7; i++) cl_flag(&cl_yellow[i], i + 7);
    cl_range[2] = pl_n;
    cl_net();
    cl_range[3] = pl_n;
    cl_mesh();
    cl_range[4] = pl_n;
    cl_mesh_shadow();
    cl_range[5] = pl_n;
    cl_vb = pl_buffer(pl_v, pl_n);
    free(pl_v);
    log_msg("remaster: net and flags of %d triangles, %.0f ms%s", pl_n / 3, vk_ms_now() - t0, pl_n > CL_MAX - 7 ? ", FULL" : "");
    pl_v = keep;
    pl_n = kn;
    state = 1;
    return 1;
}
static void cl_draw(int from, int to) {  // the parts from..to - 1
    pl_range(cl_vb, cl_range[from], (cl_range[to] - cl_range[from]));
}
