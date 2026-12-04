// Parts of the graphics card backend (render_vk.inc) that do not depend on Vulkan

int g_gpu;                      // 0 software, 1 Vulkan
static int g_gpu_res = 1, g_gpu_res_req = 1;
static uint64_t g_gpu_frame, g_flush_id;

typedef struct { float x, y, z, iw, u, v, r, g, b, a, fog; } GV;  // main vertex, 44 bytes
typedef struct { float x, y, u, v; } QV;                          // quad vertex
#define GV_MAX (MAX_CMDS * 6)

typedef struct {
    float envc[4], fogc[4], fixa[4], texs[4], texr[4];
    int f0[4], f1[4], f2[4];
    float vp[4];
} MainCB;

static uint32_t g_up_buf[512 * 512];
static uint32_t g_tex_buf[1024 * 1024];

// decode PSP rows y0..y1 of a buffer into g_up_buf (RGBA8, 512 wide)
static void rows_decode(uint32_t base, uint32_t fbw, int fmt, int y0, int y1) {
    int bpp = tbpp(fmt), w = fbw > 512 ? 512 : (int)fbw;
    for (int y = y0; y <= y1; y++) {
        const uint8_t *v = ADDR(base + (uint32_t)y * fbw * bpp);
        uint32_t *d = g_up_buf + y * 512;
        for (int x = 0; x < w; x++) d[x] = px_decode(v + x * bpp, fmt) | (fmt == 0 ? 0xFF000000u : 0);
        for (int x = w; x < 512; x++) d[x] = 0;
    }
}

static uint64_t hash_mem(const void *data, size_t n) {
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = 0x9E3779B97F4A7C15ull ^ (uint64_t)n;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t v;
        memcpy(&v, p + i, 8);
        h ^= v * 0x87C37B91114253D5ull;
        h = ((h << 31) | (h >> 33)) * 0x4CF5AD432745937Full;
    }
    for (; i < n; i++) h = (h ^ p[i]) * 0x100000001B3ull;
    return h ^ (h >> 29);
}

static void tex_decode_rows(const DS *st, int w, int y0, int y1) {
    const DS *old = S;
    S = st;
    for (int y = y0; y < y1; y++)
        for (int x = 0; x < w; x++) g_tex_buf[y * w + x] = fetch_texel(&st->tex, x, y);
    S = old;
}
static void tex_decode(const DS *st, int w, int h) { tex_decode_rows(st, w, 0, h); }

static void unpack_f(uint32_t c, float *o) {
    o[0] = (c & 255) / 255.f; o[1] = ((c >> 8) & 255) / 255.f; o[2] = ((c >> 16) & 255) / 255.f; o[3] = (c >> 24) / 255.f;
}

static int *g_cmd_first, *g_cmd_count;

static void gv_from_sv(GV *o, const SV *s, const SV *col) {
    o->x = s->x; o->y = s->y; o->z = s->z / 65535.f; o->iw = s->iw;
    o->u = s->uw / s->iw; o->v = s->vw / s->iw;
    o->r = col->r; o->g = col->g; o->b = col->b; o->a = col->a; o->fog = s->fog;
}

static int emit_cmd(const Cmd *c, GV *v) {
    if (c->kind == CMD_TRI) {
        for (int i = 0; i < 3; i++) gv_from_sv(&v[i], &c->v[i], c->flat ? &c->fv : &c->v[i]);
        return 3;
    }
    if (c->kind == CMD_SPRITE) {
        const SV *a = &c->v[0], *b = &c->v[1];
        float u0 = a->uw / a->iw, v0 = a->vw / a->iw, u1 = b->uw / b->iw, v1 = b->vw / b->iw;
        GV k[4];
        float xs[4] = { a->x, b->x, a->x, b->x }, ys[4] = { a->y, a->y, b->y, b->y };
        float us[4] = { u0, u1, u0, u1 }, vs[4] = { v0, v0, v1, v1 };
        for (int i = 0; i < 4; i++) {
            k[i].x = xs[i]; k[i].y = ys[i]; k[i].z = b->z / 65535.f; k[i].iw = 1.f; k[i].u = us[i]; k[i].v = vs[i];
            k[i].r = b->r; k[i].g = b->g; k[i].b = b->b; k[i].a = b->a; k[i].fog = b->fog;
        }
        v[0] = k[0]; v[1] = k[1]; v[2] = k[2]; v[3] = k[1]; v[4] = k[3]; v[5] = k[2];
        return 6;
    }
    // line or point: a one pixel wide quad through the pixel centres
    const SV *a = &c->v[0], *b = &c->v[1];
    float ax = floorf(a->x) + 0.5f, ay = floorf(a->y) + 0.5f, bx = floorf(b->x) + 0.5f, by = floorf(b->y) + 0.5f;
    float dx = bx - ax, dy = by - ay, len = sqrtf(dx * dx + dy * dy);
    float tx = len > 1e-3f ? dx / len * 0.5f : 0.5f, ty = len > 1e-3f ? dy / len * 0.5f : 0.f;
    float nx = -ty, ny = tx;
    if (len <= 1e-3f) { nx = 0; ny = 0.5f; }
    GV p0, p1;
    gv_from_sv(&p0, a, a);
    gv_from_sv(&p1, b, b);
    GV k[4] = { p0, p0, p1, p1 };
    k[0].x = ax - tx + nx; k[0].y = ay - ty + ny;
    k[1].x = ax - tx - nx; k[1].y = ay - ty - ny;
    k[2].x = bx + tx + nx; k[2].y = by + ty + ny;
    k[3].x = bx + tx - nx; k[3].y = by + ty - ny;
    v[0] = k[0]; v[1] = k[1]; v[2] = k[2]; v[3] = k[1]; v[4] = k[3]; v[5] = k[2];
    return 6;
}

static const Cmd *g_draw_cmd;  // first primitive of the run
