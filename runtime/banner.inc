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

// the colour picker for Jun's costumes in the locker (ps2char.c): shown while asked for every frame
static volatile int g_pick_on, g_pick_type, g_pick_sel;
static volatile DWORD g_pick_until;
int platform_picker(int on, int type, int sel) {
    g_pick_type = type; g_pick_sel = sel; g_pick_on = on;
    g_pick_until = GetTickCount() + 400;
    return 1;
}
static int picker_now(void) { return g_pick_on && (LONG)(g_pick_until - GetTickCount()) > 0; }
// per costume: main colour, second colour (what the PS2 models wear)
static const uint32_t PICK_COL[2][5][2] = {
    { { 0xFFF4F4F4u, 0xFF2448C8u }, { 0xFF7ED87Eu, 0xFF2E9E3Au }, { 0xFFF08A96u, 0xFFD01828u },
      { 0xFFF8C020u, 0xFFF07010u }, { 0xFF262626u, 0xFFF0C818u } },
    { { 0xFF9A8A18u, 0xFFD02030u }, { 0xFFE07C84u, 0xFF3A5AA8u }, { 0xFF26326Eu, 0xFFE070A8u },
      { 0xFF1E6A3Eu, 0xFFC8A830u }, { 0xFF222222u, 0xFFE8D040u } } };
// texts in the picture are in the game's language (settings_text_language: English, French, Spanish, German, Italian)
static const wchar_t *PICK_NAME[2][5][5] = {
    { { L"White", L"Blanc", L"Blanco", L"Weiß", L"Bianco" }, { L"Green", L"Vert", L"Verde", L"Grün", L"Verde" },
      { L"Red", L"Rouge", L"Rojo", L"Rot", L"Rosso" }, { L"Yellow", L"Jaune", L"Amarillo", L"Gelb", L"Giallo" },
      { L"Black", L"Noir", L"Negro", L"Schwarz", L"Nero" } },
    { { L"Mustard", L"Moutarde", L"Mostaza", L"Senfgelb", L"Senape" }, { L"Pink", L"Rose", L"Rosa", L"Rosa", L"Rosa" },
      { L"Navy", L"Bleu marine", L"Azul marino", L"Marineblau", L"Blu navy" },
      { L"Dark green", L"Vert foncé", L"Verde oscuro", L"Dunkelgrün", L"Verde scuro" }, { L"Black", L"Noir", L"Negro", L"Schwarz", L"Nero" } } };
static const wchar_t *PICK_TITLE[5] = { L"Choose a colour", L"Choisir une couleur", L"Elige un color", L"Farbe wählen", L"Scegli un colore" };
static const wchar_t *PICK_KEYS[5] = { L"\x2715 OK   \x25CB Back", L"\x2715 OK   \x25CB Retour", L"\x2715 OK   \x25CB Volver", L"\x2715 OK   \x25CB Zurück", L"\x2715 OK   \x25CB Indietro" };
static const wchar_t *BAN_TEXT[5] = { L"Player %d", L"Joueur %d", L"Jugador %d", L"Spieler %d", L"Giocatore %d" };
// place in PSP pixels: over the locker's lower half
#define PICK_X 92.0f
#define PICK_Y 150.0f
#define PICK_W 296.0f
#define PICK_H 92.0f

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
        int tl = settings_text_language();
        swprintf(t, 32, BAN_TEXT[tl], player);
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
        GdipAddPathString(p, t, -1, ff, FontStyleRegular, (tl == 4 ? 12.f : 14.5f) * u, &r, sf);  // (Giocatore: longer)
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

static void pick_text(GpGraphics *g, const wchar_t *t, float x, float y, float w, float h, float size, uint32_t outline, float ow) {
    static const wchar_t *fonts[] = { L"Arial Rounded MT Bold", L"Segoe UI Black", L"Arial" };
    GpFontFamily *ff = NULL;
    for (int i = 0; i < 3 && !ff; i++) if (GdipCreateFontFamilyFromName(fonts[i], NULL, &ff) != Ok) ff = NULL;
    if (!ff) return;
    GpStringFormat *sf;
    GpPath *p;
    GpPen *pen;
    GpSolidFill *wb;
    GpRectF r = { x, y, w, h };
    GdipCreateStringFormat(0, LANG_NEUTRAL, &sf);
    GdipSetStringFormatAlign(sf, StringAlignmentCenter);
    GdipSetStringFormatLineAlign(sf, StringAlignmentCenter);
    GdipSetStringFormatFlags(sf, StringFormatFlagsNoWrap);
    GdipCreatePath(FillModeWinding, &p);
    GdipAddPathString(p, t, -1, ff, FontStyleRegular, size, &r, sf);
    GdipCreatePen1(outline, ow, UnitPixel, &pen);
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
static void pick_circle(GpGraphics *g, float cx, float cy, float r, uint32_t top, uint32_t bottom) {
    GpPath *p;
    GpLineGradient *b;
    GpPointF a = { 0, cy - r - 1 }, e = { 0, cy + r + 1 };
    GdipCreatePath(FillModeAlternate, &p);
    GdipAddPathEllipse(p, cx - r, cy - r, 2 * r, 2 * r);
    GdipCreateLineBrush(&a, &e, top, bottom, WrapModeTileFlipXY, &b);
    GdipFillPath(g, (GpBrush *)b, p);
    GdipDeleteBrush((GpBrush *)b);
    GdipDeletePath(p);
}
static uint32_t pick_shade(uint32_t c, float k) {
    uint32_t r = (uint32_t)fminf(255, ((c >> 16) & 255) * k), gg = (uint32_t)fminf(255, ((c >> 8) & 255) * k), b = (uint32_t)fminf(255, (c & 255) * k);
    return 0xFF000000u | r << 16 | gg << 8 | b;
}
// the picker: a panel like the player sign (dark rim, white ring, blue gradient, gloss), a title, five colours
// (main colour inside, second colour as ring), the chosen one bigger with a yellow ring, its name, the buttons
static void picker_draw(uint32_t *px, int w, int h, int type, int sel) {
    GpBitmap *bm;
    GpGraphics *g;
    memset(px, 0, (size_t)w * h * 4);
    if (!gdip_start() || GdipCreateBitmapFromScan0(w, h, w * 4, PixelFormat32bppARGB, (BYTE *)px, &bm) != Ok) return;
    GdipGetImageGraphicsContext((GpImage *)bm, &g);
    GdipSetSmoothingMode(g, SmoothingModeAntiAlias);
    float u = h / PICK_H, W = (float)w, H = (float)h, R = 16 * u;
    uint32_t dark = 0xFF0A2A7Au;
    // the panel: pills with a large radius read as the game's rounded boxes
    banner_pill(g, 1.5f * u, 2 * u, W - 3 * u, H - 3 * u, 0x60000000u, 0x60000000u);
    banner_pill(g, 0, 0, W - 3 * u, H - 3 * u, dark, dark);
    banner_pill(g, 1.2f * u, 1.2f * u, W - 5.4f * u, H - 5.4f * u, 0xFFFFFFFFu, 0xFFE4E8EEu);
    banner_pill(g, 3.4f * u, 3.4f * u, W - 9.8f * u, H - 9.8f * u, 0xFF3F8CF0u, 0xFF1450B8u);
    banner_pill(g, 10 * u, 4.4f * u, W - 23 * u, 18 * u, 0x70FFFFFFu, 0x08FFFFFFu);
    int tl = settings_text_language();
    pick_text(g, PICK_TITLE[tl], 0, 6 * u, W - 3 * u, 18 * u, 14 * u, dark, 2.2f * u);
    float step = (W - 3 * u - 60 * u) / 4, cy = 46 * u;
    for (int i = 0; i < 5; i++) {
        float cx = 30 * u + i * step, r = i == sel ? R * 1.18f : R;
        const uint32_t *c = PICK_COL[type & 1][i];
        pick_circle(g, cx + 1.2f * u, cy + 1.6f * u, r + 2.6f * u, 0x50000000u, 0x50000000u);
        if (i == sel) pick_circle(g, cx, cy, r + 4.6f * u, 0xFFFFF27Au, 0xFFF0A000u);
        pick_circle(g, cx, cy, r + 2.2f * u, 0xFFFFFFFFu, 0xFFD8DEE6u);
        pick_circle(g, cx, cy, r, pick_shade(c[1], 1.15f), pick_shade(c[1], 0.8f));
        pick_circle(g, cx, cy, r * 0.62f, pick_shade(c[0], 1.1f), pick_shade(c[0], 0.85f));
        pick_circle(g, cx - r * 0.25f, cy - r * 0.38f, r * 0.32f, 0x90FFFFFFu, 0x00FFFFFFu);  // gloss
    }
    pick_text(g, PICK_NAME[type & 1][sel % 5][tl], 0, 66 * u, W * 0.55f, 16 * u, 11.5f * u, dark, 2 * u);
    pick_text(g, PICK_KEYS[tl], W * 0.5f, 66 * u, W * 0.47f, 16 * u, 9.5f * u, dark, 1.8f * u);
    GdipDeleteGraphics(g);
    GdipDisposeImage((GpImage *)bm);
}

// the sign for a picture of pw*ph window pixels; redrawn when something changes. NULL: nothing to show
static const uint32_t *banner_get(int pw, int ph, int *w, int *h, int *x, int *y) {
    static uint32_t *px;
    static int kw, kh, kp, kl;
    if (picker_now()) {  // the colour picker instead of the sign (they are never needed at the same time)
        int pk = 100 + g_pick_type * 10 + g_pick_sel;
        *w = (int)(PICK_W * pw / 480 + 0.5f); *h = (int)(PICK_H * ph / 272 + 0.5f);
        *x = (int)(PICK_X * pw / 480 + 0.5f); *y = (int)(PICK_Y * ph / 272 + 0.5f);
        if (*w < 40 || *h < 16) return NULL;
        if (!px || kw != *w || kh != *h || kp != pk || kl != settings_text_language()) {
            free(px);
            px = malloc((size_t)*w * *h * 4);
            if (!px) return NULL;
            kw = *w; kh = *h; kp = pk; kl = settings_text_language();
            picker_draw(px, kw, kh, g_pick_type, g_pick_sel);
        }
        return px;
    }
    int pl = banner_now();
    if (!pl) return NULL;
    *w = (int)(BAN_W * pw / 480 + 0.5f); *h = (int)(BAN_H * ph / 272 + 0.5f);
    *x = (int)(BAN_X * pw / 480 + 0.5f); *y = (int)(BAN_Y * ph / 272 + 0.5f);
    if (*w < 20 || *h < 8) return NULL;
    if (!px || kw != *w || kh != *h || kp != pl || kl != settings_text_language()) {
        free(px);
        px = malloc((size_t)*w * *h * 4);
        if (!px) return NULL;
        kw = *w; kh = *h; kp = pl; kl = settings_text_language();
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
    int w = 0, h = 0, x = 0, y = 0, pl = picker_now() ? 100 + g_pick_type * 10 + g_pick_sel : banner_now();
    const uint32_t *px = banner_get(p->right - p->left, p->bottom - p->top, &w, &h, &x, &y);
    if (!px) {
        if (on) { gpu_set_banner(NULL, 0, 0, 0, 0); on = 0; g_force_present = 1; }
        return;
    }
    int n[5] = { w, h, x, y, pl * 8 + settings_text_language() };
    if (on && !memcmp(n, k, sizeof(k))) return;
    memcpy(k, n, sizeof(k));
    gpu_set_banner(px, w, h, x, y);
    on = 1;
    g_force_present = 1;
}
