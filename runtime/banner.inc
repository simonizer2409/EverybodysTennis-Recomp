// the sign next to the title of the character select: whose turn it is (own drawing)
static volatile int g_banner_player;       // 1, 2
static volatile DWORD g_banner_until;
void platform_banner(int player) {
    g_banner_player = player;
    g_banner_until = GetTickCount() + 300;
}
static volatile DWORD g_cover_until;
static volatile int g_cover;
void platform_cover(int ms) {
    g_cover = ms > 0;
    g_cover_until = GetTickCount() + (DWORD)ms;
}
static int cover_now(void) {
    if (g_cover && (LONG)(g_cover_until - GetTickCount()) <= 0) g_cover = 0;
    return g_cover;
}
static int banner_now(void) { return g_banner_player && (LONG)(g_banner_until - GetTickCount()) > 0 ? g_banner_player : 0; }

// place in PSP pixels (the picture is 480x272): right of the title
#define BAN_X 146.0f
#define BAN_Y 4.0f
#define BAN_W 92.0f
#define BAN_H 27.0f

static void banner_pill(GpGraphics *g, float x, float y, float w, float h, uint32_t top, uint32_t bottom) {
    GpPath *p;
    GpLineGradient *b;
    GpPointF a = { 0, y - 1 }, e = { 0, y + h + 1 };
    GdipCreatePath(FillModeAlternate, &p);
    GdipAddPathArc(p, x, y, h, h, 90, 180);
    GdipAddPathArc(p, x + w - h, y, h, h, 270, 180);
    GdipClosePathFigure(p);
    GdipCreateLineBrush(&a, &e, top, bottom, WrapModeTileFlipXY, &b);
    GdipFillPath(g, (GpBrush *)b, p);
    GdipDeleteBrush((GpBrush *)b);
    GdipDeletePath(p);
}

// draws the sign with ordinary (not premultiplied) alpha into w*h pixels
static void banner_draw(uint32_t *px, int w, int h, int player) {
    GpBitmap *bm;
    GpGraphics *g;
    memset(px, 0, (size_t)w * h * 4);
    if (!gdip_start() || GdipCreateBitmapFromScan0(w, h, w * 4, PixelFormat32bppARGB, (BYTE *)px, &bm) != Ok) return;
    GdipGetImageGraphicsContext((GpImage *)bm, &g);
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    float u = h / BAN_H, W = (float)w, H = (float)h;
    uint32_t dark = player == 1 ? 0xFF7A0A16u : 0xFF0A2A7Au, top = player == 1 ? 0xFFF0404Cu : 0xFF3F8CF0u,
             bot = player == 1 ? 0xFFC0101Eu : 0xFF1450B8u;
    banner_pill(g, 0.5f * u, 1.5f * u, W - 1.5f * u, H - 2 * u, 0x60000000u, 0x60000000u);  // shadow
    banner_pill(g, 0, 0, W - 1.5f * u, H - 2 * u, dark, dark);
    banner_pill(g, u, u, W - 3.5f * u, H - 4 * u, 0xFFFFFFFFu, 0xFFE4E8EEu);
    banner_pill(g, 2.6f * u, 2.6f * u, W - 6.7f * u, H - 7.2f * u, top, bot);
    banner_pill(g, 5 * u, 3.4f * u, W - 11.5f * u, 7 * u, 0x80FFFFFFu, 0x10FFFFFFu);  // gloss
    static const wchar_t *fonts[] = { L"Arial Rounded MT Bold", L"Segoe UI Black", L"Arial" };
    GpFontFamily *ff = NULL;
    for (int i = 0; i < 3 && !ff; i++) if (GdipCreateFontFamilyFromName(fonts[i], NULL, &ff) != Ok) ff = NULL;
    if (ff) {
        wchar_t t[32];
        swprintf(t, 32, g_cfg.ui_lang ? L"Player %d" : L"Spieler %d", player);
        GpStringFormat *sf;
        GpPath *p;
        GpPen *pen;
        GpSolidFill *wb;
        GpRectF r = { 0, 0.4f * u, W - 1.5f * u, H - 2 * u };
        GdipCreateStringFormat(0, LANG_NEUTRAL, &sf);
        GdipSetStringFormatAlign(sf, StringAlignmentCenter);
        GdipSetStringFormatLineAlign(sf, StringAlignmentCenter);
        GdipSetStringFormatFlags(sf, StringFormatFlagsNoWrap);
        GdipCreatePath(FillModeWinding, &p);
        GdipAddPathString(p, t, -1, ff, FontStyleRegular, 14.5f * u, &r, sf);
        GdipCreatePen1(dark, 2.2f * u, UnitPixel, &pen);
        GdipSetPenLineJoin(pen, LineJoinRound);
        GdipDrawPath(g, pen, p);
        GdipCreateSolidFill(0xFFFFFFFFu, &wb);
        GdipFillPath(g, (GpBrush *)wb, p);
        GdipDeleteBrush((GpBrush *)wb);
        GdipDeletePen(pen);
        GdipDeletePath(p);
        GdipDeleteStringFormat(sf);
        GdipDeleteFontFamily(ff);
    }
    GdipDeleteGraphics(g);
    GdipDisposeImage((GpImage *)bm);
}

// the sign for a picture of pw*ph window pixels; redrawn when something changes. NULL: nothing to show
static const uint32_t *banner_get(int pw, int ph, int *w, int *h, int *x, int *y) {
    static uint32_t *px;
    static int kw, kh, kp, kl;
    int pl = banner_now();
    if (!pl) return NULL;
    *w = (int)(BAN_W * pw / 480 + 0.5f); *h = (int)(BAN_H * ph / 272 + 0.5f);
    *x = (int)(BAN_X * pw / 480 + 0.5f); *y = (int)(BAN_Y * ph / 272 + 0.5f);
    if (*w < 20 || *h < 8) return NULL;
    if (!px || kw != *w || kh != *h || kp != pl || kl != g_cfg.ui_lang) {
        free(px);
        px = malloc((size_t)*w * *h * 4);
        if (!px) return NULL;
        kw = *w; kh = *h; kp = pl; kl = g_cfg.ui_lang;
        banner_draw(px, kw, kh, pl);
    }
    return px;
}

// software path: blended into the window picture
static void banner_paint(HDC dc, const RECT *p) {
    int w, h, x, y;
    if (cover_now()) { FillRect(dc, p, (HBRUSH)GetStockObject(BLACK_BRUSH)); return; }
    const uint32_t *px = banner_get(p->right - p->left, p->bottom - p->top, &w, &h, &x, &y);
    GpBitmap *bm;
    GpGraphics *g;
    if (!px || GdipCreateBitmapFromScan0(w, h, w * 4, PixelFormat32bppARGB, (BYTE *)px, &bm) != Ok) return;
    if (GdipCreateFromHDC(dc, &g) == Ok) {
        GdipDrawImageI(g, (GpImage *)bm, p->left + x, p->top + y);
        GdipDeleteGraphics(g);
    }
    GdipDisposeImage((GpImage *)bm);
}

// GPU path: handed over when it changes
static void banner_update(const RECT *p) {
    static int k[5], on;
    int cv = cover_now();
    if (cv != g_gpu_cover) { g_gpu_cover = cv; g_force_present = 1; }
    int w = 0, h = 0, x = 0, y = 0, pl = banner_now();
    const uint32_t *px = banner_get(p->right - p->left, p->bottom - p->top, &w, &h, &x, &y);
    if (!px) {
        if (on) { gpu_set_banner(NULL, 0, 0, 0, 0); on = 0; g_force_present = 1; }
        return;
    }
    int n[5] = { w, h, x, y, pl * 2 + g_cfg.ui_lang };
    if (on && !memcmp(n, k, sizeof(k))) return;
    memcpy(k, n, sizeof(k));
    gpu_set_banner(px, w, h, x, y);
    on = 1;
    g_force_present = 1;
}
