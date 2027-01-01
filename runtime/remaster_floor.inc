// The remastered look, the wooden floor of Laguna Beach (included by remaster.inc).
//
// The game's floor is a sheet with a picture of planks. Here every plank is a body of its own with round edges,
// a height and a tilt of a few millimetres and an open joint to the next one. The wood comes from the game's two
// textures (or the texture pack's): each plank takes its strip from between two painted joints, so the painted dark lines are
// not seen any more. On the court every plank stays at its place, there the white lines are in the picture. No plank rises
// above the height the game plays at (y = 0, y points DOWN), so ball and feet touch the wood. Only at the rim of the deck
// some loose ones stand up, at the places where the game's floor does.

static const short fl_seam[14][32] = {  // 1/16 pixel of 512
    { 400, 400, 400, 416, 416, 400, 400, 400, 400, 400, 400, 400, 400, 416, 416, 432, 432, 432, 432, 448, 464, 464, 464, 448, 448, 448, 448, 448, 464, 464, 464, 464 },
    { 976, 976, 976, 976, 976, 992, 992, 992, 992, 992, 1008, 1008, 1024, 1024, 1024, 1024, 1024, 1024, 1024, 1024, 1024, 1024, 1008, 1008, 1008, 1008, 1008, 1008, 1008, 1008, 1008, 1008 },
    { 1600, 1584, 1568, 1568, 1568, 1568, 1568, 1568, 1568, 1584, 1584, 1584, 1584, 1584, 1584, 1584, 1584, 1584, 1600, 1616, 1616, 1616, 1616, 1616, 1616, 1616, 1616, 1616, 1616, 1616, 1616, 1616 },
    { 2192, 2176, 2160, 2144, 2144, 2144, 2144, 2144, 2144, 2144, 2144, 2144, 2144, 2144, 2144, 2144, 2144, 2160, 2160, 2160, 2160, 2160, 2160, 2160, 2160, 2160, 2176, 2192, 2192, 2192, 2192, 2192 },
    { 2752, 2752, 2720, 2720, 2720, 2720, 2720, 2720, 2720, 2720, 2720, 2720, 2720, 2720, 2720, 2736, 2736, 2752, 2752, 2752, 2752, 2768, 2768, 2768, 2768, 2768, 2768, 2768, 2768, 2768, 2768, 2768 },
    { 3472, 3472, 3472, 3488, 3488, 3520, 3520, 3504, 3488, 3488, 3472, 3488, 3488, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472, 3472 },
    { 4304, 4304, 4288, 4288, 4288, 4288, 4288, 4304, 4304, 4304, 4288, 4288, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4304, 4320, 4304, 4304 },
    { 4816, 4768, 4816, 4848, 4848, 4848, 4848, 4864, 4816, 4816, 4816, 4832, 4816, 4864, 4912, 4880, 4832, 4832, 4832, 4832, 4832, 4832, 4832, 4832, 4832, 4832, 4832, 4832, 4832, 4832, 4832, 4832 },
    { 5216, 5200, 5200, 5200, 5200, 5200, 5200, 5200, 5200, 5200, 5216, 5216, 5216, 5200, 5216, 5216, 5216, 5200, 5216, 5216, 5232, 5232, 5280, 5296, 5280, 5248, 5296, 5280, 5232, 5232, 5248, 5248 },
    { 5824, 5824, 5808, 5808, 5808, 5808, 5808, 5808, 5808, 5808, 5808, 5824, 5824, 5824, 5824, 5824, 5824, 5824, 5824, 5824, 5824, 5824, 5840, 5840, 5840, 5840, 5840, 5856, 5840, 5840, 5840, 5840 },
    { 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6352, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368, 6368 },
    { 6928, 6928, 6928, 6928, 6928, 6928, 6944, 6944, 6944, 6944, 6928, 6928, 6928, 6928, 6928, 6928, 6928, 6944, 6944, 6944, 6944, 6944, 6928, 6928, 6928, 6928, 6928, 6928, 6928, 6928, 6928, 6928 },
    { 7520, 7520, 7520, 7520, 7520, 7520, 7568, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7504, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520, 7520 },
    { 8064, 8064, 8064, 8064, 8064, 8080, 8080, 8080, 8080, 8080, 8080, 8080, 8080, 8080, 8096, 8096, 8112, 8112, 8112, 8096, 8096, 8096, 8096, 8096, 8096, 8096, 8096, 8144, 8160, 8160, 8144, 8096 },
};
static const short fl_end[14] = { 289, 483, 240, 265, 177, 19, 335, 298, 226, 405, 41, 239, 73, 254 };  // where a painted plank ends
static const short fl_cseam[32] = { 0, 69, 134, 201, 279, 338, 393, 437, 481, 536, 602, 669, 752, 821, 890, 957, 1040, 1093, 1158, 1225, 1293, 1361, 1427, 1493, 1559, 1625, 1693, 1750, 1845, 1914, 1981, 2048 };  // court, pixels of 2048; beside a white line the joint is moved off it
static const short fl_cend[31] = { 1216, 578, 1900, 1462, 1371, 569, 710, 1943, 210, 411, 268, 976, 1883, 936, 0, 1619, 309, 237, 1829, 0, 380, 197, 245, 168, 1769, 1600, 1296, 0, 786, 1936, 1307 };

#define FL_GAP 0.020f    // joint between two planks
#define FL_ROUND 0.015f  // radius of the edges
#define FL_THICK 0.050f
#define FL_X 9.1f        // half the size of the floor, of the court
#define FL_Z 18.285f
#define FL_CX 5.485f
#define FL_CZ 11.885f
#define FL_UPX 5.7f      // from here on loose planks bend upwards
#define FL_MAX 900000
typedef struct { int court, src, flip; float a0, a1, b0, b1, l0, l1, v0, vs, up; } FlPlank;  // a: across, l: along (metres); b: the whole width of the painted plank; v = v0 + l * vs; up: how far the outer end stands up
// loose planks: side, place, height of the end (metres)
static const float fl_loose[][3] = { { 1, -5.35f, 0.088f }, { 1, -4.95f, 0.030f }, { 1, 11.35f, 0.065f }, { 1, 6.80f, 0.030f }, { 1, -10.0f, 0.030f }, { 1, 14.5f, 0.028f }, { -1, 6.75f, 0.060f }, { -1, -7.0f, 0.022f } };
static int fl_up[16][2], fl_nup;  // their corners: they throw shadows of their own
static VkBuffer fl_vb;
static int fl_range[6];  // first corners of: planks of the deck, of the court, of the walkways, what lies below, what throws the shadow, end

static float fl_seam_at(int k, float v) {  // joint k (0..14) at the height v of the texture
    float y = (v - floorf(v)) * 32.f - 0.25f, o = k == 14 ? 8192.f : 0.f;
    if (y < 0) y += 32.f;
    int i = (int)y & 31;
    const short *s = fl_seam[k % 14];
    float f = y - floorf(y);
    return (s[i] + (s[(i + 1) & 31] - s[i]) * f + o) / 8192.f;
}
static void fl_uv(const FlPlank *p, float across, float along, float *uv) {
    float v = p->v0 + along * p->vs;
    uv[1] = v;
    if (p->court) {
        // everything stays where it is painted; only beside a joint the wood is taken from a little further inside
        float w = p->a1 - p->a0, d = across - p->a0, k = 0.075f, in = 0.030f;
        int m0 = fl_cseam[p->src], m1 = fl_cseam[p->src + 1], t = p->flip;
        int n0 = t ? m1 : m0, n1 = t ? m0 : m1;
        #define FL_FREE(m) ((m) == 0 || (m) == 279 || (m) == 1040 || (m) == 2048)  // no painted joint here
        if (d < k && !FL_FREE(n0)) d = in + d * (k - in) / k;
        else if (w - d < k && !FL_FREE(n1)) d = w - (in + (w - d) * (k - in) / k);
        #undef FL_FREE
        float x = p->a0 + d;
        uv[0] = p->flip ? (FL_CX - x) / (2 * FL_CX) : (x + FL_CX) / (2 * FL_CX);
    } else {
        float t = (across - p->b0) / (p->b1 - p->b0), a = fl_seam_at(p->src, v) + 4.5f / 512.f, b = fl_seam_at(p->src + 1, v) - 4.5f / 512.f;
        if (p->flip) t = 1 - t;
        uv[0] = a + (b - a) * t;
    }
}
static void fl_plank(const FlPlank *p) {
    enum { NA = 9, NL = 24 };  // the edge is one slope, its roundness comes from the normals
    static const float drop[3] = { FL_THICK, 0.8f * FL_ROUND, 0 }, in[3] = { 0, 0, FL_ROUND }, up[3] = { 0, 0.25f, 1 };
    float len = p->l1 - p->l0 - FL_GAP, wid = p->a1 - p->a0 - FL_GAP;
    int mid = (int)(len / 0.8f);
    if (mid > NL - 6) mid = NL - 6;
    int nl = 6 + mid;
    float h = pl_in(0.0015f, 0.0075f), tilt = pl_in(-0.0030f, 0.0030f), lean = pl_in(-0.035f, 0.035f), lean2 = pl_in(-0.02f, 0.02f), ph = pl_in(0, 6.28f), wob = p->court ? 0.0012f : 0.0028f;
    float tint = pl_in(0.88f, 1.16f), warm = pl_in(-0.05f, 0.05f), gloss = 0.4f + 0.1f * pl_rnd();  // 0.4..0.5; 1: an edge without shine
   
    static PlV g[NL][NA];
    for (int i = 0; i < nl; i++) {
        int e = i < 3 ? i : nl - 1 - i < 3 ? nl - 1 - i : 2, back = i >= nl - 3;
        float s = i < 3 ? in[i] : back ? len - in[e] : FL_ROUND + (len - 2 * FL_ROUND) * (float)(i - 2) / (float)(mid + 1);
        float l = p->l0 + FL_GAP * 0.5f + s;
        float e0 = wob * (sinf(l * 2.3f + ph) + 0.6f * sinf(l * 5.9f + ph * 3)), e1 = wob * (sinf(l * 2.7f + ph * 2) + 0.6f * sinf(l * 6.7f + ph));
        for (int j = 0; j < NA; j++) {
            int q = j < 3 ? j : j >= NA - 3 ? NA - 1 - j : 2, far_ = j >= NA - 3;
            float w = wid + e1 - e0, sho = 0.050f, a = j < 3 ? in[j] : far_ ? w - in[q] : j == 3 ? sho : j == NA - 4 ? w - sho : w * 0.5f;
            float across = p->a0 + FL_GAP * 0.5f + e0 + a, t = a / w - 0.5f, d = drop[e] > drop[q] ? drop[e] : drop[q];
            float y = h + tilt * t * 2 + 0.0025f * powf(fabsf(2 * t), 4.f) + 0.0008f * sinf(l * 1.3f + ph);
            float n[3] = { 0, -1, 0 };
            if (d > 0) {
                n[1] = -(up[e] < up[q] ? up[e] : up[q]);
                float na = q < 2 ? sqrtf(1 - up[q] * up[q]) * (far_ ? 1.f : -1.f) : 0, ne = e < 2 ? sqrtf(1 - up[e] * up[e]) * (back ? 1.f : -1.f) : 0;
                n[0] = na; n[2] = ne;
            } else { n[0] = lean + (t < 0 ? -1.f : 1.f) * 0.30f * powf(fabsf(2 * t), 3.f); n[2] = lean2; }  // a little more than the shape: worn wood is round
            unit3(n);
            float c = tint * (d == 0 ? j == 2 || j == NA - 3 ? 0.86f : 1.f : d < FL_THICK * 0.9f ? p->up > 0 ? 0.62f : 0.45f : p->up > 0 ? 0.50f : 0.06f);
            float rise = 0;
            if (p->up > 0) {  // held by its nails near the court, bent upwards from there
                float b = (fabsf(l) - FL_UPX) / (FL_X - FL_UPX);
                if (b > 0) {
                    rise = p->up * powf(b, 1.6f) * (1 + 0.25f * t);
                    n[2] += (l < 0 ? -1.f : 1.f) * -p->up * 1.6f * powf(b, 0.6f) / (FL_X - FL_UPX) * 1.6f;
                    unit3(n);
                }
            }
            PlV *o = &g[i][j];
            memset(o, 0, sizeof(*o));
            float across2 = p->court ? across : l, along2 = p->court ? l : across;
            o->p[0] = across2; o->p[1] = (y < 0 ? 0 : y) + d - rise; o->p[2] = along2;
            float nx = p->court ? n[0] : n[2], nz = p->court ? n[2] : n[0];
            o->n[0] = (int8_t)(nx * 127.f); o->n[1] = (int8_t)(n[1] * 127.f); o->n[2] = (int8_t)(nz * 127.f);
            const float col[3] = { 0.920f * (1 + warm), 0.895f, 0.860f * (1 - warm) };
            for (int k = 0; k < 3; k++) { float x = col[k] * c; o->c[k] = (uint8_t)((x > 1 ? 1 : x) * 255.f + 0.5f); }
            o->c[3] = (uint8_t)(gloss * 255.f);
            fl_uv(p, across, l, o->uv);
        }
    }
    if (pl_n + (nl - 1) * (NA - 1) * 6 > FL_MAX) return;
    if (p->up > 0 && fl_nup < 16) { fl_up[fl_nup][0] = pl_n; fl_up[fl_nup++][1] = (nl - 1) * (NA - 1) * 6; }
    for (int i = 0; i + 1 < nl; i++) for (int j = 0; j + 1 < NA; j++) {
        const PlV *q[6] = { &g[i][j], &g[i][j + 1], &g[i + 1][j], &g[i][j + 1], &g[i + 1][j + 1], &g[i + 1][j] };
        for (int k = 0; k < 6; k++) pl_v[pl_n++] = *q[k];
    }
}
// The deck around the court: every plank and every cut lies where the game's floor has it (texture: u = -z * FL_PER,
// v = 0.391 - x * FL_PER; 14 planks side by side, each cut once in the height of the texture).
#define FL_PER 0.1747f
static void fl_deck_piece(int src, float b0, float b1, float a0, float a1, float x0, float x1) {
    const float per = 1.f / FL_PER, cut = 3.5f / 512.f;
    float out0 = -FL_X - pl_in(-0.02f, 0.05f), out1 = FL_X + pl_in(-0.02f, 0.05f);
    if (x0 < -FL_X) x0 = out0;
    if (x1 > FL_X) x1 = out1;
    float j0 = (0.391f - fl_end[(src + 1) % 14] / 512.f) * per;  // one of the cuts
    for (float a = j0 + floorf((x0 - j0) / per) * per; a < x1; a += per) {
        float l0 = a > x0 ? a : x0, l1 = a + per < x1 ? a + per : x1;
        if (l1 - l0 < 0.06f) continue;
        FlPlank p = { 0 };
        p.src = src; p.flip = 1;
        p.a0 = a0; p.a1 = a1; p.b0 = b0; p.b1 = b1; p.l0 = l0; p.l1 = l1;
        // the painted cut itself is left out: the wood between two cuts, a little stretched
        float v = 0.391f - a * FL_PER;
        p.vs = -(1 - 2 * cut) * FL_PER;
        p.v0 = v - cut - a * p.vs;
        for (size_t i = 0; i < sizeof(fl_loose) / sizeof(fl_loose[0]); i++)
            if (fl_loose[i][1] >= b0 && fl_loose[i][1] < b1 && (fl_loose[i][0] > 0 ? l1 > FL_UPX : l0 < -FL_UPX)) p.up = fl_loose[i][2];
        fl_plank(&p);
    }
}
static float fl_seam_mid(int k) { float m = 0; for (int i = 0; i < 32; i++) m += fl_seam_at(k, (float)i / 32.f); return m / 32.f; }
static void fl_deck(void) {
    const float per = 1.f / FL_PER, thin = 0.10f;  // narrower strips at a border go to their neighbour
    for (int n = 4; n >= -4; n--) for (int k = 13; k >= 0; k--) {
        float b0 = -(fl_seam_mid(k + 1) + (float)n) * per, b1 = -(fl_seam_mid(k) + (float)n) * per, a0 = b0, a1 = b1;
        if (a0 < -FL_Z) a0 = -FL_Z;
        if (a1 > FL_Z) a1 = FL_Z;
        if (a1 - a0 < thin) continue;
        if (a0 + FL_Z < thin) { a0 = -FL_Z; b0 = b0 > a0 ? a0 : b0; }
        if (FL_Z - a1 < thin) { a1 = FL_Z; b1 = b1 < a1 ? a1 : b1; }
        // the part beside the court, and what of the row lies behind its ends
        float m0 = a0, m1 = a1;
        if (a1 > -FL_CZ && a0 < FL_CZ) {
            if (a0 < -FL_CZ) m1 = -FL_CZ;
            else if (a1 > FL_CZ) m0 = FL_CZ;
            else m1 = m0;
        }
        float c0 = b0, c1 = b1;
        if (m1 < -FL_CZ + 1e-3f && -FL_CZ - m1 < thin) { m1 = -FL_CZ; if (c1 < m1) c1 = m1; }
        if (m0 > FL_CZ - 1e-3f && m0 - FL_CZ < thin) { m0 = FL_CZ; if (c0 > m0) c0 = m0; }
        if (fabsf(a0 + 12.96f) < 0.12f || fabsf(a0 - 12.70f) < 0.12f) { a0 += 0.055f; m0 += 0.055f; }  // two wide joints of the game's floor
        if (m0 == a0 && m1 == a1) fl_deck_piece(k, b0, b1, a0, a1, -99, 99);
        else {
            fl_deck_piece(k, b0, b1, a0, a1, -99, -FL_CX);
            fl_deck_piece(k, b0, b1, a0, a1, FL_CX, 99);
            if (m1 - m0 >= thin) fl_deck_piece(k, c0, c1, m0, m1, -FL_CX, FL_CX);
        }
    }
}
static void fl_court(void) {
    const float v1 = 0.0839f, v0 = 0.0036f;
    for (int half = 0; half < 2; half++) for (int k = 0; k < 31; k++) {
        float end[4] = { 0, 0, 0, 0 };
        int n = 1;
        if (fl_cend[k]) end[n++] = (fl_cend[k] / 2048.f - v0) / v1;
        end[n] = FL_CZ;
        for (int i = 0; i < n; i++) {
            float s0 = end[i], s1 = end[i + 1];
            FlPlank p = { 0 };
            p.court = 1; p.src = k; p.v0 = v0;
            float x0 = fl_cseam[k] / 2048.f * 2 * FL_CX - FL_CX, x1 = fl_cseam[k + 1] / 2048.f * 2 * FL_CX - FL_CX;
            if (half) { p.flip = 1; p.a0 = -x1; p.a1 = -x0; p.l0 = -s1; p.l1 = -s0; p.vs = -v1; }
            else { p.a0 = x0; p.a1 = x1; p.l0 = s0; p.l1 = s1; p.vs = v1; }
            fl_plank(&p);
        }
    }
}
static void fl_box(float x0, float x1, float y0, float y1, float z0, float z1, const float *c) {
    const float P[8][3] = { { x0, y0, z0 }, { x1, y0, z0 }, { x0, y1, z0 }, { x1, y1, z0 }, { x0, y0, z1 }, { x1, y0, z1 }, { x0, y1, z1 }, { x1, y1, z1 } };
    static const uint8_t f[6][4] = { { 0, 1, 2, 3 }, { 4, 5, 6, 7 }, { 0, 2, 4, 6 }, { 1, 3, 5, 7 }, { 0, 1, 4, 5 }, { 2, 3, 6, 7 } };
    static const float N[6][3] = { { 0, 0, -1 }, { 0, 0, 1 }, { -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 } };
    for (int i = 0; i < 6; i++) {
        static const uint8_t o[6] = { 0, 1, 2, 1, 3, 2 };
        for (int k = 0; k < 6; k++) pl_put(P[f[i][o[k]]], N[i], c, 0, 0, -6, 0, 0);
    }
}
#include "remaster_steg.inc"

static int fl_ready(void) {
    static int state;  // 0 not tried, 1 ready, -1 not possible
    if (state) return state > 0;
    state = -1;
    double t0 = vk_ms_now();
    PlV *keep = pl_v;
    int kn = pl_n;
    pl_v = malloc(sizeof(PlV) * FL_MAX);
    if (!pl_v) { pl_v = keep; return 0; }
    pl_n = 0;
    pl_seed = 77;
    fl_deck();
    fl_range[1] = pl_n;
    fl_court();
    fl_range[2] = pl_n;
    st_planks();
    fl_range[3] = pl_n;
    static const float sea[3] = { 0.030f, 0.085f, 0.095f }, beam[3] = { 0.62f, 0.45f, 0.29f }, none[3] = { 0, 0, 0 };
    fl_box(-FL_X + 0.2f, FL_X - 0.2f, 0.45f, 0.46f, -FL_Z + 0.2f, FL_Z - 0.2f, sea);
    for (int s = -1; s <= 1; s += 2) {  // closes the view between beam and dark ground through a wide joint
        fl_box(s < 0 ? -FL_X + 0.12f : FL_X - 0.75f, s < 0 ? -FL_X + 0.75f : FL_X - 0.12f, 0.200f, 0.208f, -FL_Z + 0.12f, FL_Z - 0.12f, sea);
        fl_box(-FL_X + 0.12f, FL_X - 0.12f, 0.200f, 0.208f, s < 0 ? -FL_Z + 0.12f : FL_Z - 0.75f, s < 0 ? -FL_Z + 0.75f : FL_Z - 0.12f, sea);
    }
    fl_box(-FL_X + 0.03f, -FL_X + 0.13f, 0.056f, 0.21f, -FL_Z + 0.03f, FL_Z - 0.03f, beam);
    fl_box(FL_X - 0.13f, FL_X - 0.03f, 0.056f, 0.21f, -FL_Z + 0.03f, FL_Z - 0.03f, beam);
    fl_box(-FL_X + 0.03f, FL_X - 0.03f, 0.056f, 0.21f, -FL_Z + 0.03f, -FL_Z + 0.13f, beam);
    fl_box(-FL_X + 0.03f, FL_X - 0.03f, 0.056f, 0.21f, FL_Z - 0.13f, FL_Z - 0.03f, beam);
    st_below();
    fl_range[4] = pl_n;
    fl_box(-FL_X, FL_X, 0.012f, 0.05f, -FL_Z, FL_Z, none);
    for (int i = 0; i < fl_nup; i++) { memcpy(pl_v + pl_n, pl_v + fl_up[i][0], sizeof(PlV) * (size_t)fl_up[i][1]); pl_n += fl_up[i][1]; }
    st_shadow(none);
    fl_range[5] = pl_n;
    fl_vb = pl_buffer(pl_v, pl_n);
    free(pl_v);
    log_msg("remaster: floor of %d triangles, %.0f ms%s", pl_n / 3, vk_ms_now() - t0, pl_n > FL_MAX - 3000 ? ", FULL" : "");
    pl_v = keep;
    pl_n = kn;
    state = 1;
    return 1;
}
static void fl_draw(int part) {
    pl_range(fl_vb, fl_range[part], (fl_range[part + 1] - fl_range[part]));
}
