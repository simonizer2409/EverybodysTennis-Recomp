// The remastered look, the racket (included by remaster.inc): what is painted on it. Drawn once, beside the game.

static VImg rk_pic[4];
static uint32_t *rk_buf[4];
static int rk_w[4], rk_h[4], rk_painted;  // rk_painted: 1 all in rk_buf (set by the thread that draws)

static float rk_sat(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
static float rk_step(float a, float b, float x) { x = rk_sat((x - a) / (b - a)); return x * x * (3 - 2 * x); }
static void rk_mix(float *c, uint32_t rgb, float a) {
    a = rk_sat(a);
    for (int k = 0; k < 3; k++) c[k] += ((float)(rgb >> (16 - 8 * k) & 255) - c[k]) * a;
}
static float rk_noise(int x, int y) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u; h = (h ^ h >> 13) * 1274126177u; return (float)((h ^ h >> 16) & 1023) / 1023.f - 0.5f; }
static uint32_t rk_rgb(const float *c, float a) {
    uint32_t o = (uint32_t)(rk_sat(a) * 255 + 0.5f) << 24;
    for (int k = 0; k < 3; k++) o |= (uint32_t)(rk_sat(c[k] / 255) * 255 + 0.5f) << (8 * k);
    return o;
}
static void rk_paint_frame(uint32_t *px, int w, int h) {  // u around: 0 outside, 0.5 inside; v along: 0..0.75 the head, 0.77..1 the arms
    for (int j = 0; j < h; j++) {
        float v = (j + 0.5f) / h, s = v / 0.75f, t = (v - 0.77f) / 0.23f, z = 0, side = 1;
        int head = v < 0.76f;
        if (head) { float f = rk_sat(s) * RK_LOOP; int i = (int)f; if (i >= RK_LOOP) i = RK_LOOP - 1; f -= i; z = rk_loop[i][1] * (1 - f) + rk_loop[i + 1][1] * f; side = s < 0.5f ? 1.f : -1.f; }
        for (int i = 0; i < w; i++) {
            float u = (i + 0.5f) / w, out = u > 0.5f ? 1 - u : u, in = 0.5f - out, c[3] = { 208, 16, 22 }, sp = rk_noise(i, j);
            for (int k = 0; k < 3; k++) c[k] += sp * 5;  // fine flakes in the paint
            if (head) {
                float slant = z + (out - 0.25f) * 14 * (z > 85 ? 1 : -1), low = slant - 72.5f, high = 96.5f - slant, d = low < high ? low : high;  // the grey sides, their ends cut slantwise
                rk_mix(c, 0xF4F5F7, rk_step(-0.95f, -0.80f, d)); rk_mix(c, 0x15171C, rk_step(-0.40f, -0.25f, d));
                rk_mix(c, 0xA9AEB8, rk_step(0.05f, 0.20f, d));
                if (d > 0.2f) for (int k = 0; k < 3; k++) c[k] += rk_noise(i, j / 24) * 7;  // brushed
                float red = d < -0.9f;
                rk_mix(c, red > 0 ? 0xE8474A : 0xDDE1E8, (1 - rk_step(0.004f, 0.008f, fabsf(out - 0.128f))) * 0.85f);  // the light line beside the rim
                float run = s * rk_len / 3.9f, dash = fabsf(run - floorf(run) - 0.5f);
                rk_mix(c, 0x17181C, 1 - rk_step(0.074f, 0.080f, out));  // guard
                rk_mix(c, 0xF3F3F0, (1 - rk_step(0.030f, 0.036f, out)) * (1 - rk_step(0.27f, 0.29f, dash)));
                rk_mix(c, 0x1A1B20, 1 - rk_step(0.045f, 0.060f, in));  // channel of the strings
                float hole = s * rk_len / 2.2f, hx = (hole - floorf(hole) - 0.5f) * 2.2f, hy = in * 17, r = sqrtf(hx * hx + hy * hy);
                rk_mix(c, 0x6A6E78, 1 - rk_step(0.42f, 0.50f, r)); rk_mix(c, 0x08090B, 1 - rk_step(0.22f, 0.30f, r));
                (void)side;
            } else {
                float wide = 0.135f * rk_sat(1 - t / 0.78f), d = wide - out;  // a dark wedge outside, as if the grip ran out into the arms
                if (t < 0.78f) { rk_mix(c, 0xF4F5F7, rk_step(-0.016f, -0.012f, d)); rk_mix(c, 0x17181D, rk_step(-0.004f, 0.000f, d)); }
                rk_mix(c, 0xE8474A, (1 - rk_step(0.004f, 0.008f, fabsf(out - 0.30f))) * rk_step(0.12f, 0.2f, t) * (1 - rk_step(0.72f, 0.86f, t)) * 0.8f);
                float dark = 1 - 0.5f * (1 - rk_step(0.03f, 0.16f, t));
                for (int k = 0; k < 3; k++) c[k] *= dark;
            }
            px[(size_t)j * w + i] = rk_rgb(c, 1);
        }
    }
}
static void rk_paint_grip(uint32_t *px, int w, int h) {
    for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
        float u = (i + 0.5f) / w, v = (j + 0.5f) / h, z = (v - 0.05f) / 0.95f * 38.12f - 0.72f, n = rk_noise(i, j), c[3] = { 44, 45, 50 };
        if (v < 0.05f) {  // the cap from below
            float r = v / 0.05f;
            rk_mix(c, 0x1B1C20, 1); rk_mix(c, 0xBC1016, rk_step(0.58f, 0.62f, r) * (1 - rk_step(0.78f, 0.82f, r)));
            rk_mix(c, 0xE9EAEC, 1 - rk_step(0.26f, 0.30f, r));
        } else if (z > 33.3f) {  // collar
            rk_mix(c, 0x1C1D21, 1); rk_mix(c, 0xBC1016, rk_step(34.75f, 34.85f, z) * (1 - rk_step(35.45f, 35.55f, z)));
        } else {  // tape, wound around: a soft fold where it lies on the turn below, rows of small holes
            float turn = (z + 4.7f * u) / 4.7f, f = turn - floorf(turn), k = u * 20 + floorf(turn) * 0.37f;
            float body = 46 + 12 * sinf(f * 3.1416f) + n * 9;
            for (int q = 0; q < 3; q++) c[q] = body + (q == 2 ? 4 : 0);
            rk_mix(c, 0x8E9097, rk_step(0.03f, 0.055f, f) * (1 - rk_step(0.12f, 0.17f, f)));
            rk_mix(c, 0x0A0B0D, 1 - rk_step(0.02f, 0.045f, f) + rk_step(0.975f, 0.995f, f));
            for (int q = 0; q < 3; q++) {
                float a = k + 0.5f * (q & 1), dx = (a - floorf(a) - 0.5f) * 1.05f, dy = (f - 0.40f - 0.19f * q) * 4.7f;
                rk_mix(c, 0x101114, (1 - rk_step(0.13f, 0.19f, sqrtf(dx * dx + dy * dy))) * 0.9f);
            }
        }
        px[(size_t)j * w + i] = rk_rgb(c, 1);
    }
}
static float rk_seg(float x, float y, float ax, float ay, float bx, float by, float *t) {
    float dx = bx - ax, dy = by - ay, q = rk_sat(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy));
    if (t) *t = q;
    return hypotf(x - ax - q * dx, y - ay - q * dy);
}
static float rk_sign(float x, float z) {  // the sign on the strings: distance to its edge, inside < 0. x to the right, z towards the tip
    // an arrowhead that opens downwards into three legs, a small ring in its tip
    float a = fabsf(x), hw = (100.6f - z) * 0.53f, d = (a - hw) * 0.88f, e;
    if (77.6f - z > d) d = 77.6f - z;
    float cut = 0.95f - a;
    if (a - hw + 3.1f > cut) cut = a - hw + 3.1f;
    if (z - 89.f > cut) cut = z - 89.f;
    if (-cut > d) d = -cut;
    cut = hypotf(x, (z - 94.2f) * 0.8f) - 1.0f;
    if (-cut > d) d = -cut;
    // BIGWIN: strokes in boxes of 1 x 1.5
    static const float s[][5] = { { 0, 0, 0, 0, 1.5f }, { 0, 0, 1.5f, 0.75f, 1.5f }, { 0, 0.75f, 1.5f, 0.8f, 0.8f }, { 0, 0, 0.8f, 0.8f, 0.8f }, { 0, 0.8f, 0.8f, 0.9f, 0 }, { 0, 0, 0, 0.9f, 0 },
        { 1, 0.5f, 0, 0.5f, 1.5f }, { 2, 0.95f, 1.5f, 0, 1.5f }, { 2, 0, 1.5f, 0, 0 }, { 2, 0, 0, 0.95f, 0 }, { 2, 0.95f, 0, 0.95f, 0.75f }, { 2, 0.95f, 0.75f, 0.5f, 0.75f },
        { 3, -0.1f, 1.5f, 0.2f, 0 }, { 3, 0.2f, 0, 0.5f, 1.1f }, { 3, 0.5f, 1.1f, 0.8f, 0 }, { 3, 0.8f, 0, 1.1f, 1.5f }, { 4, 0.5f, 0, 0.5f, 1.5f }, { 5, 0, 0, 0, 1.5f }, { 5, 0, 1.5f, 0.95f, 0 }, { 5, 0.95f, 0, 0.95f, 1.5f } };
    for (int i = 0; i < (int)(sizeof(s) / sizeof(s[0])); i++) {
        float ox = -12.0f + 4.15f * s[i][0];
        e = rk_seg(x, z, ox + s[i][1] * 2.9f, 70.3f + s[i][2] * 2.9f, ox + s[i][3] * 2.9f, 70.3f + s[i][4] * 2.9f, NULL) - 0.62f;
        if (e < d) d = e;
    }
    return d;
}
static void rk_paint_strings(uint32_t *px, int w, int h) {
    const float gap = 1.8f, R = 0.295f, soft = 48.f / w;
    static float half[1024];  // how far the head reaches to the side at a height
    for (int i = 0; i < 1024; i++) {
        float z = 54 + 58 * (i + 0.5f) / 1024;
        half[i] = 0;
        for (int k = 0; k < RK_LOOP / 2; k++) { const float *a = rk_loop[k], *b = rk_loop[k + 1]; if ((a[1] - z) * (b[1] - z) <= 0 && a[1] != b[1]) { float x = a[0] + (b[0] - a[0]) * (z - a[1]) / (b[1] - a[1]); if (x > half[i]) half[i] = x; } }
    }
    for (int j = 0; j < h; j++) {
        float z = 112 - 58 * (j + 0.5f) / h, b = (z - 83.2f) / gap, bi = floorf(b + 0.5f), dz = (b - bi) * gap;
        int hi = (int)((z - 54) / 58 * 1024);
        float reach = half[hi < 0 ? 0 : hi > 1023 ? 1023 : hi] + 0.2f;
        if (reach < 0.3f) reach = -1;  // above and below the head
        for (int i = 0; i < w; i++) {
            float x = (0.5f - (i + 0.5f) / w) * 48, a = x / gap - 0.5f, ai = floorf(a + 0.5f), dx = (a - ai) * gap;
            float cx = rk_sat((R - fabsf(dx)) / soft + 0.5f), cz = rk_sat((R - fabsf(dz)) / soft + 0.5f), cov = cx > cz ? cx : cz;
            int over = ((int)ai + (int)bi) & 1;  // 1: the long string lies on top here
            float px_ = sqrtf(rk_sat(1 - dx * dx / (R * R))), pz_ = sqrtf(rk_sat(1 - dz * dz / (R * R)));
            int lng = cx > 0.5f && (over || cz <= 0.5f);
            if (cx <= 0.5f && cz <= 0.5f) lng = cx > cz;
            float lit = 0.72f + 0.28f * (lng ? px_ : pz_) , near_ = lng ? fabsf(dz) : fabsf(dx), c[3] = { 255, 255, 252 };
            if (lng != over && near_ < R * 3.2f) lit *= 0.66f + 0.34f * rk_step(R * 0.9f, R * 3.2f, near_);  // the one below lies in the shade of the other
            float d = rk_sign(-x, z);
            rk_mix(c, 0xE3141B, 1 - rk_step(0.02f, 0.20f, d));
            for (int k = 0; k < 3; k++) c[k] *= lit;
            px[(size_t)j * w + i] = rk_rgb(c, cov * rk_sat((reach - fabsf(x)) / soft + 0.5f));
        }
    }
}
static void rk_paint(int res) {  // by the thread of remaster_ui.inc
    static const short size[4][2] = { { 0, 0 }, { 256, 1024 }, { 256, 512 }, { 1024, 1024 } };
    int z = res >= 4 ? 2 : 1, ok = 1;
    rk_curve();
    for (int k = 1; k < 4; k++) {
        rk_w[k] = size[k][0] * z; rk_h[k] = size[k][1] * z;
        rk_buf[k] = malloc((size_t)rk_w[k] * rk_h[k] * 4 * 2);  // with the smaller ones
        if (!rk_buf[k]) { ok = 0; break; }
        (k == RK_FRAME ? rk_paint_frame : k == RK_GRIP ? rk_paint_grip : rk_paint_strings)(rk_buf[k], rk_w[k], rk_h[k]);
        uint32_t *a = rk_buf[k];
        for (int w = rk_w[k], h = rk_h[k]; w > 1 || h > 1;) {
            uint32_t *b = a + (size_t)w * h;
            int nw = w > 1 ? w / 2 : 1, nh = h > 1 ? h / 2 : 1;
            for (int y = 0; y < nh; y++) for (int x = 0; x < nw; x++) {
                int x1 = x * 2 + 1 < w ? x * 2 + 1 : x * 2, y1 = y * 2 + 1 < h ? y * 2 + 1 : y * 2;
                uint32_t p[4] = { a[y * 2 * w + x * 2], a[y * 2 * w + x1], a[y1 * w + x * 2], a[y1 * w + x1] }, o = 0;
                for (int s = 0; s < 32; s += 8) o |= (((p[0] >> s & 255) + (p[1] >> s & 255) + (p[2] >> s & 255) + (p[3] >> s & 255) + 2) >> 2) << s;
                b[y * nw + x] = o;
            }
            a = b; w = nw; h = nh;
        }
    }
    __atomic_store_n(&rk_painted, ok ? 1 : -1, __ATOMIC_RELEASE);
}
static void rk_upload(void) {  // once, when they are painted
    if (rk_ready || __atomic_load_n(&rk_painted, __ATOMIC_ACQUIRE) != 1) return;
    rk_painted = 2;
    for (int k = 1; k < 4; k++) {
        int w = rk_w[k], h = rk_h[k], lv = 1;
        while (w >> lv || h >> lv) lv++;
        vk_mips = lv;
        int ok = vk_img_make(&rk_pic[k], w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1);
        vk_mips = 1;
        if (!ok) return;
        VkCommandBuffer cb = vk_f()->up;
        vk_barrier(cb, rk_pic[k].img, rk_pic[k].asp, rk_pic[k].lay, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
        const uint32_t *px = rk_buf[k];
        for (int l = 0; l < lv; l++) {
            VkBuffer b;
            VkDeviceSize off;
            size_t n = (size_t)w * h;
            memcpy(vk_alloc(n * 4, 16, &b, &off), px, n * 4);
            VkBufferImageCopy c = { 0 };
            c.bufferOffset = off;
            c.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; c.imageSubresource.layerCount = 1; c.imageSubresource.mipLevel = (uint32_t)l;
            c.imageExtent.width = (uint32_t)w; c.imageExtent.height = (uint32_t)h; c.imageExtent.depth = 1;
            p_vkCmdCopyBufferToImage(cb, b, rk_pic[k].img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
            px += n;
            w = w > 1 ? w / 2 : 1; h = h > 1 ? h / 2 : 1;
        }
        vk_barrier(cb, rk_pic[k].img, rk_pic[k].asp, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        rk_pic[k].lay = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        free(rk_buf[k]); rk_buf[k] = NULL;
    }
    rk_ready = 1;
    log_msg("remaster: racket ready");
}
static VImg *rk_img(const RmMat *m) { return rk_drawn && m && m->shared == 2 ? &rk_pic[(int)m->through] : NULL; }
