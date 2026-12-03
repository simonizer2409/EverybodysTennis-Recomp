// The right side of the settings: small previews made from the paused game picture (g_pixels, g_pw x g_ph).
// Settings whose effect cannot be shown from that picture have only their description.

static int g_pv_capture;            // counts paused pictures (menu_open)
static float g_pv_x, g_pv_y;        // place of the close-ups, PSP pixels (centre)

static uint32_t pv_src(int x, int y) {
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x >= g_pw) x = g_pw - 1;
    if (y >= g_ph) y = g_ph - 1;
    return g_pixels[(size_t)y * g_pw + x];
}
static int pv_lum(uint32_t c) { return (int)(((c >> 16) & 255) * 77 + ((c >> 8) & 255) * 150 + (c & 255) * 29) >> 8; }
static uint32_t pv_rgb(float r, float g, float b) {
    int R = (int)(r + 0.5f), G = (int)(g + 0.5f), B = (int)(b + 0.5f);
    return (uint32_t)(clampv(R, 0, 255) << 16 | clampv(G, 0, 255) << 8 | clampv(B, 0, 255));
}
static void pv_split(uint32_t c, float *o) { o[0] = (float)((c >> 16) & 255); o[1] = (float)((c >> 8) & 255); o[2] = (float)(c & 255); }

// the place with the most detail, away from the displays at the top and bottom
static void pv_find_place(void) {
    static int done = -1;
    if (done == g_pv_capture) return;
    done = g_pv_capture;
    int n = g_pw / 480;
    long best = -1;
    g_pv_x = 240; g_pv_y = 136;
    for (int cy = 70; cy <= 200; cy += 13)
        for (int cx = 60; cx <= 420; cx += 20) {
            long sum = 0;
            for (int y = -14; y < 14; y += 2)
                for (int x = -24; x < 24; x += 2) {
                    int a = pv_lum(pv_src((cx + x) * n, (cy + y) * n));
                    int b = pv_lum(pv_src((cx + x + 1) * n, (cy + y) * n)), c = pv_lum(pv_src((cx + x) * n, (cy + y + 1) * n));
                    int d = abs(a - b) + abs(a - c);
                    if (d > 24) sum += d > 120 ? 120 : d;
                }
            if (sum > best) { best = sum; g_pv_x = (float)cx; g_pv_y = (float)cy; }
        }
}

enum { PV_NEAREST, PV_LINEAR, PV_SHARPEN };
// a piece of the picture, w x h pixels, showing pw PSP pixels of width around the close-up place, as it would look
// at `f` times the PSP resolution (at most the resolution of the paused picture)
static uint32_t *pv_closeup(int w, int h, float pw, int f, int mode, int fxaa) {
    int n = g_pw / 480;
    if (n < 1) return NULL;
    if (f > n) f = n;
    float ph = pw * h / w, x0 = g_pv_x - pw / 2, y0 = g_pv_y - ph / 2;
    int tx0 = (int)(x0 * f) - 4, ty0 = (int)(y0 * f) - 4, tw = (int)(pw * f) + 10, th = (int)(ph * f) + 10;
    float *t = malloc((size_t)tw * th * 3 * sizeof(float));
    uint32_t *o = malloc((size_t)w * h * 4);
    if (!t || !o) { free(t); free(o); return NULL; }
    for (int y = 0; y < th; y++)
        for (int x = 0; x < tw; x++) {  // average of the captured pixels below one pixel at resolution f
            int sx0 = (tx0 + x) * n / f, sx1 = (tx0 + x + 1) * n / f, sy0 = (ty0 + y) * n / f, sy1 = (ty0 + y + 1) * n / f, cnt = 0;
            float s[3] = { 0, 0, 0 }, p[3];
            for (int yy = sy0; yy < (sy1 > sy0 ? sy1 : sy0 + 1); yy++)
                for (int xx = sx0; xx < (sx1 > sx0 ? sx1 : sx0 + 1); xx++) {
                    pv_split(pv_src(xx, yy), p);
                    s[0] += p[0]; s[1] += p[1]; s[2] += p[2];
                    cnt++;
                }
            for (int k = 0; k < 3; k++) t[(y * tw + x) * 3 + k] = s[k] / cnt;
        }
    if (fxaa) {  // a simple stand-in for the graphics card's filter: average along the direction of an edge
        float *u = malloc((size_t)tw * th * 3 * sizeof(float));
        if (u) {
            memcpy(u, t, (size_t)tw * th * 3 * sizeof(float));
            for (int y = 2; y < th - 2; y++)
                for (int x = 2; x < tw - 2; x++) {
#define PL(dx, dy) (u[((y + (dy)) * tw + x + (dx)) * 3] * 0.299f + u[((y + (dy)) * tw + x + (dx)) * 3 + 1] * 0.587f + u[((y + (dy)) * tw + x + (dx)) * 3 + 2] * 0.114f)
                    float a = PL(-1, -1), b = PL(1, -1), d = PL(-1, 1), e = PL(1, 1), m = PL(0, 0);
                    float lo = fminf(m, fminf(fminf(a, b), fminf(d, e))), hi = fmaxf(m, fmaxf(fmaxf(a, b), fmaxf(d, e)));
                    if (hi - lo < fmaxf(10.f, hi * 0.125f)) continue;
                    float gx = (d + e) - (a + b), gy = (a + d) - (b + e);
                    int dx = fabsf(gx) >= fabsf(gy) * 0.5f ? (gx > 0 ? 1 : -1) : 0, dy = fabsf(gy) >= fabsf(gx) * 0.5f ? (gy > 0 ? 1 : -1) : 0;
                    for (int k = 0; k < 3; k++)
                        t[(y * tw + x) * 3 + k] = (u[((y - dy) * tw + x - dx) * 3 + k] + 2 * u[(y * tw + x) * 3 + k] + u[((y + dy) * tw + x + dx) * 3 + k]) / 4;
                }
            free(u);
        }
    }
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float X = (x0 + (x + 0.5f) * pw / w) * f - tx0 - (mode == PV_NEAREST ? 0 : 0.5f), Y = (y0 + (y + 0.5f) * ph / h) * f - ty0 - (mode == PV_NEAREST ? 0 : 0.5f);
            int ix = clampv((int)X, 1, tw - 3), iy = clampv((int)Y, 1, th - 3);
            float fx = X - ix, fy = Y - iy, c[3];
            for (int k = 0; k < 3; k++) {
                const float *q = &t[(iy * tw + ix) * 3 + k];
                if (mode == PV_NEAREST) { c[k] = q[0]; continue; }
                float p00 = q[0], p10 = q[3], p01 = q[tw * 3], p11 = q[tw * 3 + 3];
                c[k] = (p00 * (1 - fx) + p10 * fx) * (1 - fy) + (p01 * (1 - fx) + p11 * fx) * fy;
                if (mode == PV_SHARPEN) {
                    float avg = 0, mn = fminf(fminf(p00, p10), fminf(p01, p11)), mx = fmaxf(fmaxf(p00, p10), fmaxf(p01, p11));
                    for (int j = -1; j <= 2; j++) for (int i = -1; i <= 2; i++) avg += t[((iy + j) * tw + ix + i) * 3 + k];
                    float v = c[k] + (c[k] - avg / 16) * 1.2f, d = (mx - mn) * 0.25f;
                    c[k] = v < mn - d ? mn - d : v > mx + d ? mx + d : v;
                }
            }
            o[y * w + x] = pv_rgb(c[0], c[1], c[2]);
        }
    free(t);
    return o;
}
// the whole picture, w x h
static uint32_t *pv_whole(int w, int h) {
    uint32_t *o = malloc((size_t)w * h * 4);
    if (!o) return NULL;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            int sx0 = (int)((int64_t)x * g_pw / w), sx1 = (int)((int64_t)(x + 1) * g_pw / w), sy0 = (int)((int64_t)y * g_ph / h), sy1 = (int)((int64_t)(y + 1) * g_ph / h), n = 0;
            int stepx = (sx1 - sx0) / 3 + 1, stepy = (sy1 - sy0) / 3 + 1;
            float s[3] = { 0, 0, 0 }, p[3];
            for (int yy = sy0; yy < (sy1 > sy0 ? sy1 : sy0 + 1); yy += stepy)
                for (int xx = sx0; xx < (sx1 > sx0 ? sx1 : sx0 + 1); xx += stepx) { pv_split(pv_src(xx, yy), p); s[0] += p[0]; s[1] += p[1]; s[2] += p[2]; n++; }
            o[y * w + x] = pv_rgb(s[0] / n, s[1] / n, s[2] / n);
        }
    return o;
}
// colour settings as on the way to the screen
static void pv_grade(uint32_t *o, int w, int h) {
    float *gl = NULL;
    if (g_cfg.bloom) {  // glow: the bright parts, blurred
        int bw = w / 4 + 1, bh = h / 4 + 1;
        float *a = calloc((size_t)bw * bh * 3, sizeof(float)), *b = calloc((size_t)bw * bh * 3, sizeof(float));
        if (a && b) {
            for (int y = 0; y < bh; y++)
                for (int x = 0; x < bw; x++) {
                    float p[3];
                    pv_split(o[(y * 4 < h ? y * 4 : h - 1) * w + (x * 4 < w ? x * 4 : w - 1)], p);
                    float m = fmaxf(p[0], fmaxf(p[1], p[2])) / 255.f, k = (m - 0.7f) / 0.3f;
                    if (k < 0) k = 0;
                    for (int c = 0; c < 3; c++) a[(y * bw + x) * 3 + c] = p[c] * k * 0.8f;
                }
            for (int pass = 0; pass < 2; pass++) {
                for (int y = 0; y < bh; y++)
                    for (int x = 0; x < bw; x++)
                        for (int c = 0; c < 3; c++) {
                            float s = 0;
                            for (int k = -4; k <= 4; k++) {
                                int xx = pass ? x : clampv(x + k, 0, bw - 1), yy = pass ? clampv(y + k, 0, bh - 1) : y;
                                s += a[(yy * bw + xx) * 3 + c];
                            }
                            b[(y * bw + x) * 3 + c] = s / 9;
                        }
                float *tmp = a; a = b; b = tmp;
            }
            gl = a;
            a = NULL;
        }
        free(a);
        free(b);
    }
    float con = g_cfg.contrast / 100.f, br = g_cfg.bright / 100.f, sat = g_cfg.satur / 100.f, bl = g_cfg.bloom / 100.f;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float p[3];
            pv_split(o[y * w + x], p);
            if (gl) for (int c = 0; c < 3; c++) p[c] += gl[(y / 4 * (w / 4 + 1) + x / 4) * 3 + c] * bl;
            for (int c = 0; c < 3; c++) p[c] = ((p[c] - 127.5f) * con + 127.5f) * br;
            float l = p[0] * 0.2126f + p[1] * 0.7152f + p[2] * 0.0722f;
            o[y * w + x] = pv_rgb(l + (p[0] - l) * sat, l + (p[1] - l) * sat, l + (p[2] - l) * sat);
        }
    free(gl);
}

// draws and frees a picture
static void pv_put(uint32_t *buf, int w, int h, float x, float y) {
    GpBitmap *b = NULL;
    if (!buf) return;
    if (GdipCreateBitmapFromScan0(w, h, w * 4, PixelFormat32bppRGB, (BYTE *)buf, &b) == Ok) {
        // drawn pixel by pixel (no soft edges), one pixel larger than the rounded-down size so that no gap stays
        GdipSetInterpolationMode(g_gp, InterpolationModeNearestNeighbor);
        GdipSetPixelOffsetMode(g_gp, PixelOffsetModeHalf);
        GdipDrawImageRectI(g_gp, (GpImage *)b, (int)x, (int)y, w + 1, h + 1);
        GdipSetPixelOffsetMode(g_gp, PixelOffsetModeDefault);
        GdipSetInterpolationMode(g_gp, InterpolationModeDefault);
        GdipDisposeImage((GpImage *)b);
    }
    free(buf);
}
static void pv_frame(float x, float y, float w, float h, int chosen) {
    float u = g_u, b = (chosen ? 2.5f : 1.0f) * u;
    GpPen *p;
    GdipCreatePen1(chosen ? 0xFF0B5D4Bu : 0xFFA9BDB2u, b, UnitPixel, &p);
    GdipDrawRectangle(g_gp, p, x - b / 2 - u, y - b / 2 - u, w + b + 2 * u, h + b + 2 * u);
    GdipDeletePen(p);
}
static void pv_label(const wchar_t *s, int chosen, float x, float y, float w) {
    text(s, 11.5f * g_u, chosen, chosen ? 0xFF0B5D4Bu : C_INK2, x, y, w, 17 * g_u, AL_LEFT, 0);
}
static void pv_head(const wchar_t *s, float x, float y, float w) { text(s, 11.5f * g_u, 1, 0xFF0B5D4Bu, x, y, w, 17 * g_u, AL_LEFT, 0); }

// the game picture inside a screen of shape sw:sh, as the scaling and format settings would place it
static void pv_screen(float x, float y, float w, float h, float ar, int scaling) {
    fill_rect(0xFF000000u, x, y, w, h);
    float pw = w, ph = h;
    if (scaling != 2) {
        ph = w / ar;
        if (ph > h) { ph = h; pw = h * ar; }
        if (scaling == 1) {  // whole multiples of 480 x 272 in the real window
            RECT rc;
            GetClientRect(g_hwnd, &rc);
            int k = rc.right / 480 < rc.bottom / 272 ? rc.right / 480 : rc.bottom / 272;
            if (k >= 1 && rc.right > 0) { pw = w * (480.f * k / rc.right); ph = h * (272.f * k / rc.bottom); }
        }
    }
    int iw = (int)pw, ih = (int)ph;
    if (iw > 0 && ih > 0) pv_put(pv_whole(iw, ih), iw, ih, x + (w - pw) / 2, y + (h - ph) / 2);
}

static float pv_text_height(const wchar_t *s, float size, float w) {
    GpFontFamily *fam = NULL;
    GpFont *font = NULL;
    GpRectF in = { 0, 0, w, 10000 }, out = { 0 };
    if (GdipCreateFontFamilyFromName(L"Segoe UI", NULL, &fam) != Ok && GdipGetGenericFontFamilySansSerif(&fam) != Ok) return size * 4;
    GdipCreateFont(fam, size, FontStyleRegular, UnitPixel, &font);
    if (font) { GdipMeasureString(g_gp, s, -1, font, &in, NULL, &out, NULL, NULL); GdipDeleteFont(font); }
    GdipDeleteFontFamily(fam);
    return out.Height;
}

// largest height of a tile so that `rows` rows with labels fit between y and y1
static float pv_fit(float th, int rows, float y, float y1) {
    float m = (y1 - y) / rows - 24 * g_u;
    return th > m ? m : th;
}

// the preview of a setting below its description; y1 is the lower end of the card
static void draw_preview(int it, float x, float y, float w, float y1) {
    float u = g_u, gap = 12 * u, tw = (w - gap) / 2, th = tw * 9 / 16, lh = 18 * u;
    int W = (int)tw, H = (int)th, has = g_pixels && g_pw >= 480 && g_ph >= 272;
    wchar_t s[96];
    if (W < 16 || H < 9) return;
    if (has) pv_find_place();
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    float war = rc.bottom > 0 ? (float)rc.right / rc.bottom : 16.f / 9;
    switch (it) {
    case MI_RES: {
        if (!has) return;
        int n = g_pw / 480, list[4], cnt = 0;
        static const int f[4] = { 1, 2, 4, 8 };
        for (int i = 0; i < 4; i++) if (f[i] < n) list[cnt++] = f[i];
        if (cnt == 4) cnt = 3;
        list[cnt++] = n;
        pv_head(TR(L"Nahaufnahme des angehaltenen Spiels", L"Close-up of the paused game"), x, y, w);
        y += lh + 2 * u;
        th = pv_fit(th, (cnt + 1) / 2, y, y1);
        tw = th * 16 / 9;
        W = (int)tw;
        H = (int)th;
        if (W < 16 || H < 9) return;
        for (int i = 0; i < cnt; i++) {
            float tx = x + (i & 1) * (tw + gap), ty = y + (i / 2) * (th + lh + 6 * u);
            pv_put(pv_closeup(W, H, 56, list[i], PV_LINEAR, 0), W, H, tx, ty);
            pv_frame(tx, ty, tw, th, list[i] == g_cfg.res);
            swprintf(s, 96, L"%dx, %d×%d", list[i], 480 * list[i], 272 * list[i]);
            pv_label(s, list[i] == g_cfg.res, tx, ty + th + 3 * u, tw);
        }
        break;
    }
    case MI_FILTER: case MI_FXAA: {
        if (!has) return;
        const wchar_t *names[3] = { TR(L"Scharf", L"Sharp"), TR(L"Weich", L"Smooth"), TR(L"Mit Schärfung", L"With sharpening") };
        const wchar_t *fx[2] = { TR(L"Aus", L"Off"), TR(L"An", L"On") };
        int cnt = it == MI_FILTER ? 3 : 2, cur = it == MI_FILTER ? g_cfg.filter : g_cfg.fxaa, n = g_pw / 480;
        pv_head(TR(L"Nahaufnahme des angehaltenen Spiels", L"Close-up of the paused game"), x, y, w);
        y += lh + 2 * u;
        th = pv_fit(th, (cnt + 1) / 2, y, y1);
        tw = th * 16 / 9;
        W = (int)tw;
        H = (int)th;
        if (W < 16 || H < 9) return;
        for (int i = 0; i < cnt; i++) {
            float tx = x + (i & 1) * (tw + gap), ty = y + (i / 2) * (th + lh + 6 * u);
            pv_put(it == MI_FILTER ? pv_closeup(W, H, 72.f / n, n, i, 0) : pv_closeup(W, H, 100.f / n, n, PV_NEAREST, i), W, H, tx, ty);
            pv_frame(tx, ty, tw, th, i == cur);
            pv_label(it == MI_FILTER ? names[i] : fx[i], i == cur, tx, ty + th + 3 * u, tw);
        }
        break;
    }
    case MI_ASPECT: case MI_SCALING: {
        if (!has) return;
        const wchar_t *sc[3] = { TR(L"Seitenrichtig", L"Keep aspect"), TR(L"Ganzzahlig", L"Integer steps"), TR(L"Gestreckt", L"Stretched") };
        static const wchar_t *as[5] = { L"16:9", L"16:10", L"3:2", L"4:3", L"19.5:9" };
        static const float ar[5] = { 480.f / 272, 1.6f, 1.5f, 4.f / 3, 19.5f / 9 };
        int cnt = it == MI_ASPECT ? 5 : 3, cur = it == MI_ASPECT ? g_cfg.aspect : g_cfg.scaling;
        // tiles in the shape of the screen (format) or of the window (scaling)
        float shape = it == MI_ASPECT ? (float)GetSystemMetrics(SM_CXSCREEN) / GetSystemMetrics(SM_CYSCREEN) : war;
        float hh = tw / shape;
        if (hh > th * 1.15f) hh = th * 1.15f;
        float ww = hh * shape;
        pv_head(it == MI_ASPECT ? TR(L"Auf deinem Bildschirm (Vollbild)", L"On your screen (fullscreen)") : TR(L"In deinem Fenster", L"In your window"), x, y, w);
        y += lh + 2 * u;
        hh = pv_fit(hh, (cnt + 1) / 2, y, y1);
        ww = hh * shape;
        if (hh < 9) return;
        for (int i = 0; i < cnt; i++) {
            float tx = x + (i & 1) * ((tw > ww ? ww + gap : tw + gap) < 84 * u ? 84 * u : ww + gap), ty = y + (i / 2) * (hh + lh + 6 * u);
            pv_screen(tx, ty, ww, hh, it == MI_ASPECT ? ar[i] : ar[g_cfg.aspect], it == MI_ASPECT ? 0 : i);
            pv_frame(tx, ty, ww, hh, i == cur);
            pv_label(it == MI_ASPECT ? as[i] : sc[i], i == cur, tx, ty + hh + 3 * u, tw);
        }
        break;
    }
    case MI_FULL: case MI_SIZE: {  // the window on the screen
        float W2 = (float)GetSystemMetrics(SM_CXSCREEN), H2 = (float)GetSystemMetrics(SM_CYSCREEN), sw = w * 0.8f, sh = sw * H2 / W2;
        if (y + lh + sh + 4 * u > y1) { sh = y1 - y - lh - 4 * u; sw = sh * W2 / H2; }
        if (sh < 20 * u) return;
        pv_head(TR(L"Auf deinem Bildschirm", L"On your screen"), x, y, w);
        y += lh + 2 * u;
        fill_rect(0xFFB9CFC3u, x, y, sw, sh);
        int full = g_fullscreen;
        float pw = full ? sw : sw * 480.f * g_cfg.scale / W2, ph = full ? sh : sh * window_h(g_cfg.scale) / H2;
        if (pw > sw) pw = sw;
        if (ph > sh) ph = sh;
        if (has) pv_screen(x + (sw - pw) / 2, y + (sh - ph) / 2, pw, ph, (float)aspect_ratio(), full ? g_cfg.scaling : 2);
        else fill_rect(0xFF2E8B6Fu, x + (sw - pw) / 2, y + (sh - ph) / 2, pw, ph);
        pv_frame(x, y, sw, sh, 0);
        break;
    }
    case MI_BRIGHT: case MI_CONTRAST: case MI_SATUR: case MI_BLOOM: {
        if (!has) return;
        pv_head(TR(L"Angehaltenes Spiel", L"Paused game"), x, y, w);
        y += lh + 2 * u;
        for (int i = 0; i < 2; i++) {
            float tx = x + i * (tw + gap);
            uint32_t *o = pv_whole(W, H);
            if (o && i) pv_grade(o, W, H);
            pv_put(o, W, H, tx, y);
            pv_frame(tx, y, tw, th, i);
            pv_label(i ? TR(L"Mit deinen Werten", L"With your settings") : TR(L"Ohne Änderung", L"Unchanged"), i, tx, y + th + 3 * u, tw);
        }
        break;
    }
    case MI_FRAMEGEN: case MI_FGLIMIT: {  // which pictures are the game's own and which are generated
        static const int lim[4] = { 60, 120, 240, 100000 };
        int n = 1 << g_cfg.framegen, m = lim[g_cfg.fg_limit & 3] / 30;
        if (g_cfg.vsync && (g_fg_hz + 2) / 30 < m) m = (int)((g_fg_hz + 2) / 30);
        if (n > m) n = m < 1 ? 1 : m;
        if (!g_cfg.framegen) n = 1;
        swprintf(s, 96, TR(L"Bilder in 1/10 Sekunde (%d fps)", L"Pictures in 1/10 second (%d fps)"), 30 * n);
        pv_head(s, x, y, w);
        y += lh + 8 * u;
        float step = w / (3.f * n), bw = step * 0.62f, bh = 46 * u;
        for (int i = 0; i < 3 * n; i++) {
            int own = i % n == n - 1;
            fill_round(own ? 0xFF0B5D4Bu : C_BALL, x + i * step + (step - bw) / 2, own ? y : y + bh * 0.2f, bw, own ? bh : bh * 0.8f, bw * 0.2f < 3 * u ? bw * 0.2f : 3 * u);
        }
        y += bh + 8 * u;
        fill_round(0xFF0B5D4Bu, x, y + 4 * u, 10 * u, 10 * u, 2 * u);
        pv_label(TR(L"Spiel", L"Game"), 0, x + 15 * u, y, 60 * u);
        if (n > 1) {
            fill_round(C_BALL, x + 80 * u, y + 4 * u, 10 * u, 10 * u, 2 * u);
            pv_label(TR(L"berechnet", L"generated"), 0, x + 95 * u, y, 100 * u);
        }
        break;
    }
    case MI_VERSUS: {  // who stands where on the court
        float ch = 104 * u, cw = w;
        if (y + ch > y1) return;
        fill_rect(0xFF2E8B6Fu, x, y, cw, ch);
        float l = 2 * u, m = 8 * u, a = ch * 0.12f;
        draw_line(C_LINE, l, x + m, y + m, x + cw - m, y + m);
        draw_line(C_LINE, l, x + m, y + ch - m, x + cw - m, y + ch - m);
        draw_line(C_LINE, l, x + m, y + m, x + m, y + ch - m);
        draw_line(C_LINE, l, x + cw - m, y + m, x + cw - m, y + ch - m);
        draw_line(C_LINE, l, x + m, y + m + a, x + cw - m, y + m + a);
        draw_line(C_LINE, l, x + m, y + ch - m - a, x + cw - m, y + ch - m - a);
        draw_line(C_INK, 3 * u, x + cw / 2, y - 3 * u, x + cw / 2, y + ch + 3 * u);
        // left: player 1's side, right: the other side; 1 player 1, 2 player 2, 0 computer
        int dbl = g_cfg.versus == 2, who[4] = { 1, dbl ? 2 : -1, g_cfg.versus == 1 ? 2 : 0, dbl ? 0 : -1 };
        for (int i = 0; i < 4; i++) {
            if (who[i] < 0) continue;
            float d = 26 * u, px = x + cw * (i < 2 ? 0.22f : 0.78f) - d / 2, py = y + ch * (dbl ? (i & 1 ? 0.70f : 0.30f) : 0.5f) - d / 2;
            fill_round(who[i] == 1 ? C_BALL : who[i] == 2 ? C_LINE : 0xFF8FB8A8u, px, py, d, d, d / 2);
            text(who[i] == 1 ? L"1" : who[i] == 2 ? L"2" : L"C", 14 * u, 1, C_INK, px, py, d, d, AL_CENTER, 0);
        }
        pv_label(TR(L"1 Spieler 1, 2 Spieler 2, C Computer", L"1 player 1, 2 player 2, C computer"), 0, x, y + ch + 5 * u, w);
        break;
    }
    }
}
