// The remastered look, what is written over the match (included by render_vk.inc): score, names, stamina, hints.
//
// The game composes it from sprites of a few pictures. Where one of these sprites is drawn, a part of a picture made
// here takes its place: round letters and numbers, pills, coloured rings around the faces, a glossy bar for the stamina.
// Place, size, movement and fading stay the game's. Letters are lines and arcs with a round pen (ui_glyph), so they are
// sharp at every resolution. Pictures with words are known by the checksum of the German version; other languages
// keep the game's words and get only what has none.

typedef struct { uint32_t top, low, c1, c2; float w1, w2; } UiPen;  // colours 0xRRGGBB: letters from top to bottom, two rims and their widths
enum { UI_BOARD = 1, UI_COIN, UI_SPEED, UI_BALLS, UI_SERVE, UI_KEYS, UI_HINT, UI_RANK,
       UI_PAUSE, UI_RESULT, UI_PANEL, UI_STYLE, UI_SHOUT, UI_TITLE, UI_ATTR, UI_NAMEPLATE, UI_TOSS, UI_COURT, UI_NAMES, UI_EMOTE, UI_SPEECH,
       UI_STATS, UI_HEAD, UI_REMATCH, UI_FINAL, UI_ENDING, UI_REPLAY, UI_CALL };
// the calls: one picture each. Checksum, size, words, place; colours from top to bottom (0: the white glow below), slant, colours behind the |
typedef struct { uint64_t id; int w, h; const char *t; float x0, y0, x1, y1; uint32_t top, low; float slant; uint32_t top2, low2; } UiCall;
static const UiCall ui_calls[] = {
    { 0x02b97afedca2ca5eull, 128, 32, "Spiel", 40, 3, 108, 32, 0xFFF6C8, 0xFFB81F, 0.00f, 0x000000, 0x000000 },
    { 0x33c55cba94bbac9cull, 128, 32, "Aufschlqger", 1, 0, 128, 32, 0xE4FF9A, 0x5FBE1E, 0.00f, 0x000000, 0x000000 },
    { 0x3cb8fa5aac562c27ull, 128, 32, "wechseln", 4, 3, 126, 31, 0xF4FFB8, 0x9CD42A, 0.00f, 0x000000, 0x000000 },
    { 0x3d6ca0d022fed4c3ull, 128, 32, "Netz", 32, 2, 101, 29, 0xFFFFFF, 0x9DB6D6, 0.00f, 0x000000, 0x000000 },
    { 0x4af434679575e259ull, 128, 32, "Satz", 40, 3, 103, 28, 0xFFD0C8, 0xF03A4E, 0.00f, 0x000000, 0x000000 },
    { 0x4f9495389fa837daull, 128, 32, "Aufschlqger", 0, 4, 117, 30, 0xE4FF9A, 0x5FBE1E, 0.00f, 0x000000, 0x000000 },
    { 0x595c4174f16d3938ull, 128, 32, "Einstand!", 2, 3, 126, 30, 0xFFF6C8, 0xFFB81F, 0.20f, 0x000000, 0x000000 },
    { 0x6493c44a4d40c956ull, 128, 32, "Spiel", 31, 2, 101, 32, 0xFFF6C8, 0xFFB81F, 0.00f, 0x000000, 0x000000 },
    { 0x75fe21ad09824d0bull, 128, 32, "Fehler", 20, 3, 110, 30, 0xF2E0FF, 0xA878DC, 0.00f, 0x000000, 0x000000 },
    { 0x8206bedefe11b605ull, 128, 32, "Aus", 32, 3, 92, 29, 0xFFE0D0, 0xFF6A4A, 0.20f, 0x000000, 0x000000 },
    { 0xa813236014bdfd9bull, 128, 32, "Satz", 46, 3, 108, 30, 0xFFD0C8, 0xF03A4E, 0.00f, 0x000000, 0x000000 },
    { 0xadf503ebd0b8a146ull, 128, 32, "Receiver", 0, 3, 110, 30, 0xD2F2FF, 0x3E9DF0, 0.00f, 0x000000, 0x000000 },
    { 0xc04e125ae3ce7489ull, 128, 32, "Netz", 30, 2, 98, 29, 0xFFFFFF, 0x9DB6D6, 0.00f, 0x000000, 0x000000 },
    { 0xd20e8ccf60d1b3ebull, 128, 32, "Returner", 1, 2, 114, 30, 0xD2F2FF, 0x3E9DF0, 0.00f, 0x000000, 0x000000 },
    { 0xdcc81af33c6bec63ull, 128, 32, "Seiten", 23, 5, 107, 32, 0xF4FFB8, 0x9CD42A, 0.00f, 0x000000, 0x000000 },
    { 0x0dfb5b88136b489bull, 256, 32, "Return-Winner!", 48, 4, 216, 29, 0xFFFFD2, 0xFFD41E, 0.20f, 0x000000, 0x000000 },
    { 0x332e547129ceb763ull, 256, 32, "Spielball", 74, 3, 190, 32, 0x000000, 0x000000, 0.00f, 0x000000, 0x000000 },
    { 0x336cec698d213190ull, 256, 32, "Vorteil!", 78, 2, 186, 29, 0xFFE4F0, 0xF0609A, 0.20f, 0x000000, 0x000000 },
    { 0x451c8a91306bab7dull, 256, 32, "Spiel, Satz und Sieg!", 4, 2, 251, 32, 0xFFF6C8, 0xFFB81F, 0.00f, 0x000000, 0x000000 },
    { 0x795452b48aa92dbbull, 256, 32, "Tie-Breaker", 47, 3, 214, 29, 0xFFE6B0, 0xFF7A2E, 0.20f, 0x000000, 0x000000 },
    { 0x90168251374606caull, 256, 32, "Punkten Sie, um |nicht zu verlieren!", 1, 3, 252, 32, 0xFFF6C8, 0xFFB81F, 0.15f, 0xD2F2FF, 0x3E9DF0 },
    { 0x97e4f0eb40bf92c6ull, 256, 32, "$berkopf-Winner!", 25, 1, 231, 31, 0xFFFFD2, 0xFFD41E, 0.20f, 0x000000, 0x000000 },
    { 0x9b949f57143cb420ull, 256, 32, "Doppelfehler", 37, 1, 220, 32, 0xF2E0FF, 0xA878DC, 0.00f, 0x000000, 0x000000 },
    { 0xab8c7a195d8b4425ull, 256, 32, "Ass!", 98, 2, 159, 28, 0xFFFFD2, 0xFFD41E, 0.20f, 0x000000, 0x000000 },
    { 0xb03527af7b140067ull, 256, 32, "Gewinnen Sie |den Satz!", 15, 5, 237, 30, 0xFFF6C8, 0xFFB81F, 0.15f, 0xFFE0D0, 0xFF6A4A },
    { 0xb340f41e4d99a7e7ull, 256, 32, "Satzball", 69, 2, 189, 29, 0xFFE6B0, 0xFF7A2E, 0.00f, 0x000000, 0x000000 },
    { 0xb3fce755fc49f5cdull, 256, 32, "Gewinnen Sie |Ihr Spiel!", 3, 2, 243, 30, 0xFFF6C8, 0xFFB81F, 0.15f, 0xFFE0D0, 0xFF6A4A },
    { 0xb5b767a9e29a67beull, 256, 32, "Matchball!", 50, 2, 202, 29, 0xFFD0C8, 0xF03A4E, 0.00f, 0x000000, 0x000000 },
    { 0xb9d388a0082d984eull, 256, 32, "Start", 95, 2, 166, 29, 0xFFF6C8, 0xFFB81F, 0.00f, 0x000000, 0x000000 },
    { 0xbe4f3da6ddc1efc5ull, 256, 32, "Matchball!", 50, 2, 202, 29, 0x000000, 0x000000, 0.00f, 0x000000, 0x000000 },
    { 0xc3ed21837cea5afbull, 256, 32, "Spielball", 74, 3, 190, 32, 0xFFE6B0, 0xFF7A2E, 0.00f, 0x000000, 0x000000 },
    { 0xd991386cae68d7f5ull, 256, 32, "Gewinnen Sie |zum Breaken!", 10, 3, 237, 30, 0xFFF6C8, 0xFFB81F, 0.15f, 0xFFE0D0, 0xFF6A4A },
    { 0xf274ff14d7821d6cull, 256, 32, "Gewinnen Sie |das Spiel!", 19, 3, 230, 32, 0xFFF6C8, 0xFFB81F, 0.15f, 0xFFE0D0, 0xFF6A4A },
    { 0xfa453a3aac4cbac5ull, 256, 32, "Satzball", 69, 2, 189, 29, 0x000000, 0x000000, 0.00f, 0x000000, 0x000000 },
    { 0x789d3729f4a5dce1ull, 256, 64, "Linie", 76, 13, 179, 52, 0xFFE6B0, 0xFF7A2E, 0.20f, 0x000000, 0x000000 },
};
#define UI_CALLS (int)(sizeof(ui_calls) / sizeof(ui_calls[0]))
#define UI_N (UI_CALL + UI_CALLS)
static struct { uint64_t id; int w, h; } ui_src[UI_CALL] = {
    { 0 }, { 0x4a69f7c20552d0f1ull, 256, 256 }, { 0x2251fc8d31175439ull, 256, 128 }, { 0xe17ddf94c333a31eull, 256, 32 }, { 0x6c7b21f9d7338a3eull, 128, 64 },
    { 0xfbfe1a10d59949e6ull, 128, 64 }, { 0xb4f1089376240366ull, 256, 256 }, { 0x41a3367b92372e91ull, 256, 512 }, { 0x03bf8cbc7abd3c38ull, 128, 512 },
    { 0x623e55f46deb25d1ull, 256, 256 }, { 0xe9ba301ec2088b66ull, 128, 256 }, { 0xb84b0b77e147e7bcull, 512, 128 }, { 0x1e6f24bb7d6b246bull, 128, 128 }, 
    { 0x0edbcf41077d496cull, 128, 128 }, { 0xe3444df9210c9086ull, 128, 128 }, { 0xf585a04b6a39a6eeull, 128, 128 }, { 0x2ccffbaa721b5831ull, 128, 128 }, 
    { 0x3082b9e7ba79dd97ull, 256, 128 }, { 0x78706fef2f543e06ull, 256, 128 }, { 0x73b405b33b609790ull, 256, 512 }, { 0x42a28848dd6cb4eaull, 512, 128 }, 
    { 0xe7e80fcc3167c2b0ull, 128, 64 }, { 0x456b3e916c7ae765ull, 512, 256 }, { 0xc97d23ca94ae1bf9ull, 256, 128 }, { 0xe26d2d55857bf073ull, 256, 256 }, 
    { 0x5fa8de9be10a9d9dull, 256, 256 }, { 0x63d605415c375ac0ull, 256, 128 }, { 0x77fe1b0072b3f3b5ull, 128, 64 },
};
static VImg ui_pic[UI_N];
static int ui_z;             // pixels per unit of the pictures
static int8_t ui_have[UI_N];  // 1: made, -1: could not be made
static float ui_slant, ui_bow, ui_wide = 1;  // letters: leaning, bent upwards in the middle, how much wider they may become
static float ui_cut; static uint32_t ui_alt[2];  // from here on the letters have other colours
static VImg *ui_now;        // what vk_draw_run takes instead of the game's texture

static uint32_t *ui_px;
static int ui_w, ui_h;

// ---------------------------------------------------------------- drawing

static float ui_cov(float d) { float c = 0.5f - d * ui_z; return c < 0 ? 0 : c > 1 ? 1 : c; }
static uint32_t ui_mix(uint32_t a, uint32_t b, float t) {
    uint32_t r = 0;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    for (int k = 0; k < 24; k += 8) r |= (uint32_t)((float)(a >> k & 255) * (1 - t) + (float)(b >> k & 255) * t + 0.5f) << k;
    return r;
}
static void ui_put(int x, int y, uint32_t rgb, float a) {  // over what is there; also colours what stays clear, so that no dark rim shows
    if (x < 0 || y < 0 || x >= ui_w || y >= ui_h) return;
    uint32_t *p = &ui_px[y * ui_w + x], o = *p;
    float da = (float)(o >> 24) / 255.f, na = a + da * (1 - a);
    if (a <= 0 && da > 0) return;
    float t = na > 0 ? a / na : 1;
    uint32_t c = 0;
    static const int from[3] = { 16, 8, 0 };
    for (int k = 0; k < 3; k++) c |= (uint32_t)((float)(rgb >> from[k] & 255) * t + (float)(o >> (k * 8) & 255) * (1 - t) + 0.5f) << (k * 8);
    *p = c | (uint32_t)(na * 255.f + 0.5f) << 24;
}
static float ui_dbox(float px, float py, float x, float y, float w, float h, float r) {  // distance to a box with round corners
    float qx = fabsf(px - x - w * 0.5f) - w * 0.5f + r, qy = fabsf(py - y - h * 0.5f) - h * 0.5f + r;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, in = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - r;
}
#define UI_EACH(x, y, w, h) \
    for (int j = (int)((y) * ui_z); j < (int)(((y) + (h)) * ui_z); j++) for (int i = (int)((x) * ui_z); i < (int)(((x) + (w)) * ui_z); i++)
#define UI_AT float px = (i + 0.5f) / ui_z, py = (j + 0.5f) / ui_z

// a pen stroke for every letter: M go, L line, A arc (middle, radii, from, to in degrees; 90 is down). Capitals are 10 high.
typedef struct { char c; float w; const char *s; } UiGlyph;
static const UiGlyph ui_glyph[] = {
    { '0', 6.4f, "A3.2 5 3.2 5 0 360" }, { '1', 3.2f, "M0.2 2.2 L3 0 L3 10" }, { '2', 6.3f, "A3.1 3 3 3 192 400 L0.2 10 L6.3 10" },
    { '3', 6.1f, "A3 2.4 2.6 2.4 205 450 A3 7.3 3.1 2.7 270 515" }, { '4', 6.8f, "M4.8 10 L4.8 0 L0 7.1 L6.8 7.1" },
    { '5', 6.3f, "M5.8 0 L1.2 0 L0.7 4.6 A3.1 6.7 3.2 3.3 222 505" }, { '6', 6.3f, "A3.2 6.7 3.1 3.3 0 360 A6.2 6.7 6.1 6.9 180 256" },
    { '7', 6.2f, "M0 0 L6.2 0 L2.3 10" }, { '8', 6.4f, "A3.2 2.4 2.6 2.4 0 360 A3.2 7.35 3.2 2.65 0 360" }, { '9', 6.3f, "A3.2 3.3 3.1 3.3 0 360 A0.2 3.3 6.1 6.9 0 76" },
    { 'A', 7.2f, "M0 10 L3.6 0 L7.2 10 M1.4 6.8 L5.8 6.8" }, { 'B', 5.8f, "M0 0 L0 10 M0 0 L2.8 0 A2.8 2.4 2.5 2.4 270 450 L0 4.8 M2.8 4.8 A2.9 7.4 2.9 2.6 270 450 L0 10" },
    { 'E', 5.2f, "M5 0 L0 0 L0 10 L5.2 10 M0 4.9 L4.4 4.9" }, { 'F', 5.0f, "M5 0 L0 0 L0 10 M0 5 L4.3 5" }, { 'G', 7.0f, "A3.8 5 3.8 5 318 45 M7 8.4 L7 5.6 L4.4 5.6" }, { 'H', 6.2f, "M0 0 L0 10 M6.2 0 L6.2 10 M0 5 L6.2 5" }, { 'I', 0.0f, "M0 0 L0 10" },
    { 'L', 4.8f, "M0 0 L0 10 L4.8 10" }, { 'R', 5.8f, "M0 10 L0 0 L2.8 0 A2.8 2.6 2.7 2.6 270 450 L0 5.2 M2.8 5.2 L5.8 10" }, { 'v', 4.8f, "M0 3.4 L2.4 10 L4.8 3.4" },
    { '?', 5.0f, "A2.5 2.5 2.5 2.5 185 430 L2.5 6.4 M2.5 10 L2.5 10" }, { 'M', 7.8f, "M0 10 L0 0 L3.9 6.2 L7.8 0 L7.8 10" },
    { 'N', 6.0f, "M0 10 L0 0 L6 10 L6 0" }, { 'S', 6.0f, "A3 2.5 2.9 2.5 325 90 A3 7.4 3 2.6 270 510" }, { 'T', 6.6f, "M0 0 L6.6 0 M3.3 0 L3.3 10" },
    { 'V', 6.8f, "M0 0 L3.4 10 L6.8 0" }, { 'W', 9.6f, "M0 0 L2.5 10 L4.8 1.6 L7.1 10 L9.6 0" },
    { 'a', 5.4f, "A2.7 6.6 2.7 3.4 0 360 M5.4 3.2 L5.4 10" }, { 'q', 5.4f, "A2.7 6.6 2.7 3.4 0 360 M5.4 3.2 L5.4 10 M1.4 0.7 L1.4 0.7 M4 0.7 L4 0.7" },  // q stands for an a with two dots
    { 'b', 5.4f, "M0 0 L0 10 A2.7 6.6 2.7 3.4 0 360" }, { 'c', 4.8f, "A2.8 6.6 2.8 3.4 45 315" }, { 'd', 5.4f, "A2.7 6.6 2.7 3.4 0 360 M5.4 0 L5.4 10" },
    { 'e', 5.5f, "M0.2 6.6 L5.5 6.6 A2.8 6.6 2.7 3.4 360 45" }, { 'f', 3.4f, "M1.4 10 L1.4 2.2 A3.4 2.2 2 2.2 180 275 M0 3.6 L3.3 3.6" },
    { 'g', 5.4f, "A2.7 6.6 2.7 3.4 0 360 M5.4 3.2 L5.4 10.4 A2.8 10.4 2.6 2.6 0 140" }, { 'h', 5.2f, "M0 0 L0 10 M0 5.8 A2.6 5.8 2.6 2.6 180 360 L5.2 10" },
    { 'i', 0.0f, "M0 3.4 L0 10 M0 0.5 L0 0.5" }, { 'k', 4.9f, "M0 0 L0 10 M4.6 3.4 L0 7.2 M1.8 6 L4.9 10" }, { 'l', 0.0f, "M0 0 L0 10" },
    { 'm', 8.4f, "M0 3.2 L0 10 M0 5.4 A2.1 5.4 2.1 2.2 180 360 L4.2 10 M4.2 5.4 A6.3 5.4 2.1 2.2 180 360 L8.4 10" }, { 'n', 5.2f, "M0 3.2 L0 10 M0 5.8 A2.6 5.8 2.6 2.6 180 360 L5.2 10" },
    { 'o', 5.8f, "A2.9 6.6 2.9 3.4 0 360" }, { 'p', 5.4f, "M0 3.2 L0 13 A2.7 6.6 2.7 3.4 0 360" }, { 'r', 3.4f, "M0 3.2 L0 10 M0 5.9 A2.6 5.9 2.6 2.6 180 290" },
    { 's', 4.7f, "A2.35 4.85 2.2 1.65 320 90 A2.35 8.2 2.35 1.75 270 500" }, { 't', 3.4f, "M1.4 0.9 L1.4 7.8 A3.2 7.8 1.8 2.2 180 85 M0 3.5 L3.3 3.5" },
    { 'u', 5.2f, "M0 3.2 L0 7.4 A2.6 7.4 2.6 2.6 180 0 M5.2 3.2 L5.2 10" }, { 'z', 4.9f, "M0.2 3.4 L4.6 3.4 L0 10 L4.9 10" },
    { 'C', 6.6f, "A3.8 5 3.8 5 318 42" }, { 'D', 6.4f, "M0 0 L0 10 M0 0 L2.4 0 A2.4 5 4 5 270 450 L0 10" }, { 'J', 4.4f, "M4.4 0 L4.4 7.4 A2 7.4 2.4 2.6 0 150" }, { 'K', 6.0f, "M0 0 L0 10 M5.6 0 L0 6 M2.2 4 L6 10" },
    { 'Q', 7.4f, "A3.7 5 3.7 5 0 360 M4.6 7.2 L7.2 10.4" }, { '{', 7.6f, "M0 9.4 L3.8 1.6 L7.6 9.4 L0 9.4" },
    { 'O', 7.4f, "A3.7 5 3.7 5 0 360" }, { 'P', 5.8f, "M0 10 L0 0 L2.8 0 A2.8 2.8 2.9 2.8 270 450 L0 5.6" }, { 'U', 6.2f, "M0 0 L0 6.8 A3.1 6.8 3.1 3.2 180 0 M6.2 0 L6.2 6.8" },
    { '$', 6.2f, "M0 0 L0 6.8 A3.1 6.8 3.1 3.2 180 0 M6.2 0 L6.2 6.8 M1.7 -2.2 L1.7 -2.2 M4.5 -2.2 L4.5 -2.2" }, { 'X', 6.2f, "M0 0 L6.2 10 M6.2 0 L0 10" }, { 'Z', 6.2f, "M0 0 L6.2 0 L0 10 L6.2 10" },  // $ stands for U with two dots, ~ for u, ^ for o, # for sz
    { 'j', 1.4f, "M1.4 3.4 L1.4 11 A-0.6 11 2 2 0 90 M1.4 0.5 L1.4 0.5" }, { 'w', 7.6f, "M0 3.4 L2 10 L3.8 4.4 L5.6 10 L7.6 3.4" }, { 'x', 4.8f, "M0 3.4 L4.8 10 M4.8 3.4 L0 10" }, { 'y', 4.8f, "M0 3.4 L2.5 9.8 M4.8 3.4 L1.6 13" },
    { '~', 5.2f, "M0 3.2 L0 7.4 A2.6 7.4 2.6 2.6 180 0 M5.2 3.2 L5.2 10 M1.2 0.4 L1.2 0.4 M4 0.4 L4 0.4" }, { '^', 5.8f, "A2.9 6.6 2.9 3.4 0 360 M1.5 0.4 L1.5 0.4 M4.3 0.4 L4.3 0.4" },
    { '#', 5.0f, "M0 10 L0 2.6 A2.3 2.6 2.3 2.6 180 400 L2.4 4.6 A2.4 7.3 2.6 2.7 270 455" }, { '!', 0.0f, "M0 0 L0 6 M0 10 L0 10" }, { ',', 0.8f, "M0.8 9.8 L0 12.2" },
    { '%', 8.0f, "A1.9 2.3 1.9 2.3 0 360 A6.1 7.7 1.9 2.3 0 360 M6.4 0 L1.6 10" }, { '-', 3.0f, "M0 6 L3 6" }, { '/', 3.6f, "M0 10.6 L3.6 -0.6" }, { '.', 0.0f, "M0 10 L0 10" }, { ':', 0.0f, "M0 4.2 L0 4.2 M0 9.4 L0 9.4" }, { ' ', 1.6f, "" },
};
typedef struct { float ax, ay, bx, by; } UiSeg;
static int ui_letters(const char *t, float gap, UiSeg *o, int max, float *wid) {  // the lines of a word, in tenths of a capital
    int n = 0;
    float at = 0, cx = 0, cy = 0;
    ui_cut = 1e9f;
    for (; *t; t++) {
        if (*t == '|') { ui_cut = at - gap * 0.5f; continue; }
        const UiGlyph *g = NULL;
        for (size_t i = 0; i < sizeof(ui_glyph) / sizeof(ui_glyph[0]); i++) if (ui_glyph[i].c == *t) g = &ui_glyph[i];
        if (!g) continue;
        for (const char *s = g->s; *s;) {
            char c = *s++, *e;
            float v[6];
            for (int k = 0; k < (c == 'A' ? 6 : 2); k++) { v[k] = strtof(s, &e); s = e; }
            while (*s == ' ') s++;
            if (c == 'A') {
                int m = 4 + (int)(fabsf(v[5] - v[4]) / 15.f);
                for (int k = 0; k <= m; k++) {
                    float a = (v[4] + (v[5] - v[4]) * k / m) * 0.0174533f, x = v[0] + v[2] * cosf(a), y = v[1] + v[3] * sinf(a);
                    if (k && n < max) o[n++] = (UiSeg){ at + cx, cy, at + x, y };
                    cx = x; cy = y;
                }
            } else { if (c == 'L' && n < max) o[n++] = (UiSeg){ at + cx, cy, at + v[0], v[1] }; cx = v[0]; cy = v[1]; }
        }
        at += g->w + gap;
    }
    *wid = at - gap;
    return n;
}
// t inside the box x, y, w, h (all that is touched); cap: height of a capital whose top is at ty; pen: width of the lines; at: 0 left, 1 middle; slant
static void ui_text(const char *t, float x, float y, float w, float h, float tx, float ty, float room, int mid, float cap, float pen, const UiPen *p) {
    static UiSeg sg[1200];
    float wid, sc = cap / 10.f, sx = sc;
    int n = ui_letters(t, pen / sc + 1.25f, sg, 1200, &wid);
    if (wid * sx + pen > room) {  // long words become narrower, but not the space between the letters; if that is not enough, the pen becomes thinner
        int m = -1;
        for (const char *q = t; *q; q++) if (*q != '|') m++;
        float g = wid - m * (pen / sc + 1.25f), full = pen;
        for (;; pen *= 0.95f) { sx = (room - pen * (m + 1)) / (g + m * 0.9f); if (sx > sc * 0.72f || pen < full * 0.62f) break; }
        if (sx < sc * 0.4f) sx = sc * 0.4f;
        n = ui_letters(t, pen / sx + 0.9f, sg, 1200, &wid);
        if (wid * sx + pen > room) sx = (room - pen) / wid;
    }
    else if (ui_wide > 1 && wid > 12) { float q = (room - pen) / wid; sx = q < sx * ui_wide ? q : sx * ui_wide; }
    if (ui_slant != 0) sx *= room / (room + ui_slant * cap);
    float left = mid ? tx - wid * sx * 0.5f : tx + pen * 0.5f, rim = p->w1 + p->w2 + pen * 0.5f + 0.6f;
    for (int i = 0; i < n; i++) { sg[i].ax = left + sg[i].ax * sx; sg[i].bx = left + sg[i].bx * sx; sg[i].ay = ty + sg[i].ay * sc; sg[i].by = ty + sg[i].by * sc; }
    float cut = left + ui_cut * sx, half = wid * sx * 0.5f;
    if (ui_slant != 0) for (int i = 0; i < n; i++) { sg[i].ax += ui_slant * (ty + cap * 0.5f - sg[i].ay); sg[i].bx += ui_slant * (ty + cap * 0.5f - sg[i].by); }
    if (ui_bow != 0) for (int i = 0; i < n; i++) { float a = (sg[i].ax - left) / half - 1, b = (sg[i].bx - left) / half - 1; sg[i].ay += ui_bow * a * a; sg[i].by += ui_bow * b * b; }
    int x0 = (int)(x * ui_z), y0 = (int)(y * ui_z), bw = (int)((x + w) * ui_z) - x0, bh = (int)((y + h) * ui_z) - y0;
    float *best = malloc(sizeof(float) * (size_t)bw * bh);  // squared distance to the lines; every line only visits what is near it
    if (!best) return;
    for (int i = 0; i < bw * bh; i++) best[i] = 1e9f;
    for (int k = 0; k < n; k++) {
        const UiSeg *s = &sg[k];
        float dx = s->bx - s->ax, dy = s->by - s->ay, l = dx * dx + dy * dy;
        int i0 = (int)(((dx < 0 ? s->bx : s->ax) - rim) * ui_z) - x0, i1 = (int)(((dx < 0 ? s->ax : s->bx) + rim) * ui_z) + 1 - x0;
        int j0 = (int)(((dy < 0 ? s->by : s->ay) - rim) * ui_z) - y0, j1 = (int)(((dy < 0 ? s->ay : s->by) + rim) * ui_z) + 1 - y0;
        for (int j = j0 < 0 ? 0 : j0; j < j1 && j < bh; j++) for (int i = i0 < 0 ? 0 : i0; i < i1 && i < bw; i++) {
            float px = (x0 + i + 0.5f) / ui_z, py = (y0 + j + 0.5f) / ui_z;
            float u = l > 0 ? ((px - s->ax) * dx + (py - s->ay) * dy) / l : 0;
            u = u < 0 ? 0 : u > 1 ? 1 : u;
            float ex = px - s->ax - dx * u, ey = py - s->ay - dy * u, d = ex * ex + ey * ey;
            if (d < best[j * bw + i]) best[j * bw + i] = d;
        }
    }
    for (int j = 0; j < bh; j++) for (int i = 0; i < bw; i++) {
        if (best[j * bw + i] > 1e8f) continue;
        float d = sqrtf(best[j * bw + i]) - pen * 0.5f, py = (y0 + j + 0.5f) / ui_z;
        if (p->w2 > 0) ui_put(x0 + i, y0 + j, p->c2, ui_cov(d - p->w1 - p->w2));
        if (p->w1 > 0) ui_put(x0 + i, y0 + j, p->c1, ui_cov(d - p->w1));
        int other = (x0 + i + 0.5f) / ui_z - ui_slant * (ty + cap * 0.5f - py) > cut;
        ui_put(x0 + i, y0 + j, ui_mix(other ? ui_alt[0] : p->top, other ? ui_alt[1] : p->low, (py - ty) / cap), ui_cov(d));
    }
    free(best);
}
static void ui_box(float x, float y, float w, float h, float r, uint32_t top, uint32_t low, float a) {
    UI_EACH(x - 1, y - 1, w + 2, h + 2) { UI_AT; ui_put(i, j, ui_mix(top, low, (py - y) / h), ui_cov(ui_dbox(px, py, x, y, w, h, r)) * a); }
}

// ---------------------------------------------------------------- the pictures

#define UI_NAVY 0x13233F
static const uint32_t ui_side[2][2] = { { 0xFF8A70, 0xE23B3F }, { 0x62C4FF, 0x1E6FE0 } };  // left player coral, right player blue
static void ui_key(float cx, float cy, int kind) {  // 0 triangle, 1 square, 2 circle, 3 cross
    UI_EACH(cx - 12, cy - 12, 24, 24) {
        UI_AT;
        float x = (px - cx) / 0.87f, y = (py - cy) / 0.87f, r = sqrtf(x * x + y * y), d;  // 0.87: lower than the strip they stand on
        if (kind == 0) { float a = fabsf(x) * 0.866f - (y + 5.6f) * 0.5f, b = y - 3.0f; d = fabsf(a > b ? a : b); }
        else if (kind == 1) d = fabsf(ui_dbox(x, y, -3.9f, -3.9f, 7.8f, 7.8f, 0.3f));
        else if (kind == 2) d = fabsf(r - 4.7f);
        else { float a = fabsf(x) + fabsf(y) , b = fabsf(fabsf(x) - fabsf(y)) * 0.7071f; d = a > 8.8f ? (a - 8.8f) * 0.7071f + b : b; }
        // one flat colour, a pale disc with the sign cut into it, as on the grey and white pads of today
        ui_put(i, j, UI_NAVY, ui_cov((r - 9.9f) * 0.87f) * 0.55f);
        ui_put(i, j, 0xF4F6FA, ui_cov((r - 9.2f) * 0.87f));
        ui_put(i, j, 0x2A3040, ui_cov((d - 0.88f) * 0.87f));
    }
}
#include "remaster_ui2.inc"
static void ui_draw_pic(int k) {
    static const UiPen score = { 0xFFF6C8, 0xFFB81F, UI_NAVY, 0xFFFFFF, 1.7f, 0.8f }, small = { 0xFFFFFF, 0xF1F5FF, UI_NAVY, 0, 1.0f, 0 };
    if (k == UI_BOARD) {
        static const char *const num[4] = { "0", "15", "30", "40" };
        for (int i = 0; i < 4; i++) ui_text(num[i], 192, 4.f + 28 * i, 60, 28, 222, 9.4f + 28 * i, 54, 1, 16.4f, 4.6f, &score);
        ui_text("Einstand", 192, 116, 60, 28, 222, 124.5f, 57, 1, 11.5f, 2.3f, &(UiPen){ 0xFFFFFF, 0xFFD257, UI_NAVY, 0xFFFFFF, 1.4f, 0.7f });
        ui_text("Vorteil", 192, 144, 60, 28, 222, 152.5f, 57, 1, 12, 2.5f, &(UiPen){ 0xFFFFFF, 0xFF9FB6, 0x7A1230, 0xFFFFFF, 1.4f, 0.7f });
        static const char *const ch[5] = { "Gewinnen Sie Ihr Spiel!", "Gewinnen Sie den Satz!", "Gewinnen Sie das Spiel!", "Gewinnen Sie zum Breaken!", "Punkten Sie, oder Sie verlieren" };
        for (int i = 0; i < 5; i++) ui_chance(4, 4.f + 21 * i, ch[i], i == 4);
        ui_box(167.5f, 9.1f, 17, 5.8f, 2.9f, UI_NAVY, UI_NAVY, 1);
        ui_box(168.9f, 10.5f, 14.2f, 3.0f, 1.5f, 0xFFFFFF, 0xE4ECFA, 1);
        UI_EACH(144, 4, 16, 16) {  // the ball of the one who serves
            UI_AT;
            float x = (px - 152) / 6.6f, y = (py - 12) / 6.6f, r = sqrtf(x * x + y * y), z = r < 1 ? sqrtf(1 - r * r) : 0, l = -0.45f * x - 0.60f * y + 0.66f * z;
            float s1 = fabsf(sqrtf((x + 1.25f) * (x + 1.25f) + (y - 0.45f) * (y - 0.45f)) - 1.02f), s2 = fabsf(sqrtf((x - 1.25f) * (x - 1.25f) + (y + 0.45f) * (y + 0.45f)) - 1.02f), sm = s1 < s2 ? s1 : s2;
            uint32_t c = ui_mix(0x5E8A08, 0xF1FF62, 0.15f + 0.95f * (l > 0 ? l : 0));
            c = ui_mix(c, 0xFFFFFF, sm < 0.10f ? 0.85f : sm < 0.16f ? 0.85f * (0.16f - sm) / 0.06f : 0);
            ui_put(i, j, 0xFFFFFF, ui_cov((r - 1) * 6.6f - 1.0f));
            ui_put(i, j, c, ui_cov((r - 1) * 6.6f));
        }
        for (int s = 0; s < 2; s++) {
            float ox = s ? 92 : 144, oy = s ? 150 : 23;
            UI_EACH(ox, oy, 32, 32) {  // ring around the face
                UI_AT;
                float x = px - ox - 16, y = py - oy - 16, r = sqrtf(x * x + y * y);
                ui_put(i, j, 0xFFFFFF, ui_cov(fabsf(r - 14.1f) - 1.7f));
                ui_put(i, j, ui_mix(ui_side[s][0], ui_side[s][1], (y + 15) / 30), ui_cov(fabsf(r - 13.8f) - 1.15f));
            }
            if (s) ox += 34; else oy += 37;
            UI_EACH(ox, oy, 32, 32) {  // what lies behind it
                UI_AT;
                float x = px - ox - 16, y = py - oy - 16, r = sqrtf(x * x + y * y);
                ui_put(i, j, ui_mix(ui_mix(0xFFFFFF, ui_side[s][0], 0.45f), ui_mix(0xFFFFFF, ui_side[s][1], 0.75f), r / 15 + y / 40), ui_cov(r - 14.2f));
            }
            oy = 111.f + 20 * s;
            UI_EACH(4, oy, 136, 18) {  // plate for the name: bright, with the colour of the player at the face
                UI_AT;
                float t = (px - 4) / 136, d = ui_dbox(px, py, 5, oy + 1, 134, 16, 8), v = (py - oy) / 18;
                if (s) t = 1 - t;
                t = 1 - t / 0.34f; t = t < 0 ? 0 : t;
                uint32_t c = ui_mix(ui_mix(0xFFFFFF, 0xDCE5F3, v), ui_mix(ui_side[s][0], ui_side[s][1], v), t * t * (3 - 2 * t));
                ui_put(i, j, 0xFFFFFF, ui_cov(d) * 0.95f);
                ui_put(i, j, c, ui_cov(d + 0.8f) * 0.96f);
            }
        }
        ui_box(5, 186.5f, 62, 17, 8.5f, 0xFFFFFF, 0xD8D8D8, 1);
        ui_text("Sqtze", 72, 185, 36, 20, 90, 190.4f, 34, 1, 9.0f, 1.75f, &small);
        ui_text("Spiele", 112, 185, 36, 20, 130, 190.4f, 34, 1, 9.0f, 1.75f, &small);
        ui_text(":", 152, 185, 8, 20, 156, 190.4f, 8, 1, 9.0f, 1.9f, &small);
        for (int i = 0; i < 10; i++) { char t[2] = { (char)('0' + i), 0 }; ui_text(t, 4.f + 14 * i, 206, 12, 20, 10.f + 14 * i, 210.0f, 11.5f, 1, 11.4f, 2.5f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0x1E2A44, 0, 1.2f, 0 }); }
        // stamina: a white capsule with a dark rim; what is used up is dark grey, easy to tell from the rest
        ui_box(4.4f, 153.3f, 82.2f, 12.4f, 6.0f, 0x2B3C60, UI_NAVY, 1);
        ui_box(5.4f, 154.3f, 80.2f, 10.4f, 5.0f, 0xFFFFFF, 0xDCE5F3, 1);
        ui_box(48.0f, 155.2f, 34.0f, 8.6f, 2.0f, 0x4A4D52, 0x62666C, 1);
        ui_text("Ausdauer", 4, 153, 44, 13, 9.0f, 156.3f, 37, 0, 6.3f, 1.25f, &(UiPen){ 0x2B3C60, UI_NAVY, 0, 0, 0, 0 });
        UI_EACH(3, 166, 34, 9) { UI_AT; (void)px; float v = (py - 167) / 7, g = v < 0.42f ? 1.f - 0.10f * v : 0.90f - 0.34f * (v - 0.42f); g += v > 0.08f && v < 0.30f ? 0.10f : 0; uint32_t q = (uint32_t)((g > 1 ? 1 : g) * 255.f); ui_put(i, j, q << 16 | q << 8 | q, 1); }
    } else if (k == UI_COIN) {
        for (int i = 0; i < 6; i++) { char t[2] = { (char)('1' + i), 0 }; ui_text(t, 1.f + 24 * i, 30, 24, 24, 13.f + 24 * i, 33.6f, 22, 1, 16.5f, 3.9f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0x10182A, 0, 1.5f, 0 }); }
        ui_text("Einstand", 147, 30, 108, 24, 201, 35.5f, 100, 1, 13.0f, 2.7f, &(UiPen){ 0xF2FFC4, 0xA4E83A, UI_NAVY, 0, 1.5f, 0 });
        ui_text("No-Ad", 147, 54, 108, 24, 201, 59.5f, 100, 1, 13.0f, 2.7f, &(UiPen){ 0xE6DCFF, 0xA98BFF, UI_NAVY, 0, 1.5f, 0 });
        ui_text("Sqtze", 192, 79, 50, 24, 196, 89.5f, 44, 0, 10.0f, 2.0f, &small);
        ui_text("Spiele", 192, 103, 50, 24, 196, 113.5f, 44, 0, 10.0f, 2.0f, &small);
        UI_EACH(0, 92, 134, 36) {  // the strip behind it
            UI_AT;
            float f = px < 66 ? px / 40 : (133 - px) / 40, y0 = fabsf(py - 110);
            f = f < 0 ? 0 : f > 1 ? 1 : f; f = f * f * (3 - 2 * f);
            ui_put(i, j, y0 > 15.8f ? 0xFFFFFF : ui_mix(0x1D3158, 0x0F1D3A, (py - 94) / 32), y0 > 16.8f ? 0 : (y0 > 15.8f ? 0.95f : 0.80f) * f);
        }
    } else if (k == UI_SPEED) {
        static const UiPen sp = { 0xFFFFFF, 0xA6F3FF, 0x0C4A66, 0xFFFFFF, 1.4f, 0.6f };
        for (int i = 0; i < 10; i++) { char t[2] = { (char)('0' + i), 0 }; ui_text(t, 18.f * i, 0, 18, 24, 9.f + 18 * i, 4.4f, 17.5f, 1, 14.6f, 3.4f, &sp); }
        ui_text("km/h", 180, 0, 44, 24, 201, 7.6f, 39, 1, 11.4f, 2.3f, &sp);
    } else if (k == UI_BALLS) {
        static const char *const t[4] = { "Spielball", "Satzball", "Matchball", "Tie-Break" };
        static const uint32_t c[4] = { 0xFFB52E, 0xFF8A45, 0xFF6F8E, 0xFFB52E };
        for (int i = 0; i < 4; i++) ui_text(t[i], 1, 16.f * i, 94, 16, 48, 3.0f + 16 * i, 84, 1, 8.6f, 1.9f, &(UiPen){ 0xFFFFFF, c[i], UI_NAVY, 0xFFFFFF, 1.2f, 0.5f });
    } else if (k == UI_SERVE) {
        static const char *const t[3] = { "Flacher Aufschlag", "Spin-Aufschlag", "Slice-Aufschlag" };
        for (int i = 0; i < 3; i++) ui_text(t[i], 0, 16.f * i, 82, 16, 2.0f, 3.6f + 16 * i, 78, 0, 8.4f, 1.55f, &small);
    } else if (k == UI_KEYS) {
        for (int b = 0; b < 4; b++) {  // not i or j: UI_EACH counts with them
            ui_key(68.f + 24 * b, 12, b);
            UI_EACH(56.f + 24 * b, 48, 24, 24) { UI_AT; float x = px - 68 - 24 * b, y = py - 60, r = sqrtf(x * x + y * y); ui_put(i, j, 0xFFFFFF, ui_cov(r - 9.6f)); }
        }
        static const char *const kn[4] = { "L", "R", "START", "SELECT" };
        static const float kw[4] = { 20, 20, 23.4f, 23.4f };
        for (int b = 0; b < 4; b++) {  // the other buttons, pale like the round ones
            float x = 164.f + 24 * b;
            ui_box(x - kw[b] / 2, 5.6f, kw[b], 13, b < 2 ? 4 : 6.5f, UI_NAVY, UI_NAVY, 0.55f);
            ui_box(x - kw[b] / 2 + 0.7f, 6.3f, kw[b] - 1.4f, 11.6f, b < 2 ? 3.4f : 5.8f, 0xF4F6FA, 0xF4F6FA, 1);
            ui_text(kn[b], x - 12, 0, 24, 24, x, b < 2 ? 8.4f : 9.3f, kw[b] - 4.6f, 1, b < 2 ? 7.4f : 5.6f, b < 2 ? 1.5f : 1.05f, &(UiPen){ 0x2A3040, 0x2A3040, 0, 0, 0, 0 });
            ui_box(x - kw[b] / 2 - 0.3f, 53, kw[b] + 0.6f, 14.2f, b < 2 ? 4.6f : 7.1f, 0xFFFFFF, 0xFFFFFF, 1);
        }
        ui_hand(15, 15, 36); ui_hand(14.5f, 47, 0); ui_hand(15, 80, -36);
        for (int d = 0; d < 4; d++) {
            float x = 44 + (d == 0 ? -6.2f : d == 1 ? 6.2f : 0), y = 12 + (d == 2 ? -6.2f : d == 3 ? 6.2f : 0);
            ui_box(x - 4.1f, y - 4.1f, 8.2f, 8.2f, 2.6f, UI_NAVY, UI_NAVY, 0.6f); ui_box(x - 3.4f, y - 3.4f, 6.8f, 6.8f, 2, 0xF4F6FA, 0xF4F6FA, 1);
        }
        ui_fit("Ja", 168, 193, 198, 220, 1, 0.24f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0x141B2B, 0, 2.0f, 0 });
        ui_fit("Nein", 155, 226, 208, 251, 1, 0.24f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0x141B2B, 0, 2.0f, 0 });
        ui_sheet(85.6f, 207.6f, 47, 47, 9, 1);
    } else if (k == UI_HINT) {
        for (int c = 0; c < 2; c++) for (int i = 0; i < 25; i++) if (ui_hint_w[c][i]) ui_text(ui_hints[c][i], 86.f * c, 20.f * i, 86, 20, 86.f * c + 2.6f, 5.2f + 20 * i, ui_hint_w[c][i] - 2.f, 0, 9.2f, 1.75f, &small);
    } else if (k == UI_RANK) {
        static const char *const t[19] = { "Lv.1", "Lv.2", "Lv.3", "Lv.4", "Lv.5", "Hoffnung", "Stufe II", "Stufe III", "Stufe IV", "Stufe V", "Meister", "Elite", "Guru", "Legende", "Engel", "Gott", "Ruhm", "---", "??" };
        for (int i = 0; i < 19; i++) {
            float x = 1.f + 35 * (i % 3), y = 370.f + 20 * (i / 3);
            ui_box(x + 1.0f, y + 2.0f, 33, 16, 8, 0x3A5284, UI_NAVY, 1);
            ui_text(t[i], x + 2, y, 31, 20, x + 17.5f, y + 5.4f, 27, 1, 9.2f, 1.7f, &(UiPen){ 0xFFFFFF, 0xFFE9B0, UI_NAVY, 0, 0.3f, 0 });
        }
    } else ui_draw_more(k);
}
// A thread draws them: those of a match ahead, while the camera flies over the court, the others when the game asks.
#ifdef _WIN32
static SRWLOCK ui_mx = SRWLOCK_INIT;
static CONDITION_VARIABLE ui_cv = CONDITION_VARIABLE_INIT;
static HANDLE ui_thr;
#define UI_LOCK() AcquireSRWLockExclusive(&ui_mx)
#define UI_UNLOCK() ReleaseSRWLockExclusive(&ui_mx)
#define UI_WAIT() SleepConditionVariableSRW(&ui_cv, &ui_mx, INFINITE, 0)
#define UI_WAKE() WakeAllConditionVariable(&ui_cv)
#define UI_START() ((ui_thr = CreateThread(NULL, 0, ui_draw_all, NULL, 0, NULL)) != NULL)
#define UI_JOIN() (WaitForSingleObject(ui_thr, INFINITE), CloseHandle(ui_thr))
#else
#include <pthread.h>
static pthread_mutex_t ui_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t ui_cv = PTHREAD_COND_INITIALIZER;
static pthread_t ui_thr;
#define UI_LOCK() pthread_mutex_lock(&ui_mx)
#define UI_UNLOCK() pthread_mutex_unlock(&ui_mx)
#define UI_WAIT() pthread_cond_wait(&ui_cv, &ui_mx)
#define UI_WAKE() pthread_cond_broadcast(&ui_cv)
#define UI_START() !pthread_create(&ui_thr, NULL, ui_draw_all, NULL)
#define UI_JOIN() pthread_join(ui_thr, NULL)
#endif
static int ui_running, ui_quit, ui_want;
static uint32_t *ui_buf[UI_N];
static int8_t ui_drawn[UI_N];  // 1: in ui_buf, -1: no memory
static void ui_size(int k, int *w, int *h) {
    *w = (k < UI_CALL ? ui_src[k].w : ui_calls[k - UI_CALL].w) * ui_z; *h = (k < UI_CALL ? ui_src[k].h : ui_calls[k - UI_CALL].h) * ui_z;
}
#ifdef _WIN32
static DWORD WINAPI ui_draw_all(void *arg) {
#else
void all_cores(void);
static void *ui_draw_all(void *arg) {
    all_cores();
#endif
    static const uint8_t first[] = { UI_COURT, UI_NAMES, UI_HINT, UI_KEYS, UI_TOSS, UI_COIN, UI_BOARD, UI_RANK, UI_SPEED, UI_EMOTE, UI_SHOUT, UI_BALLS, UI_SERVE, UI_PANEL, UI_RESULT, UI_STYLE, UI_SPEECH };
    (void)arg;
    UI_LOCK();
    for (;;) {
        int k = 0;
        while (!ui_quit) {
            k = ui_want && !ui_drawn[ui_want] ? ui_want : 0;
            for (int i = 0; !k && i < (int)sizeof(first); i++) {
                if (i == 5 && !rk_painted) { UI_UNLOCK(); rk_paint(ui_z - 2); UI_LOCK(); i = -1; continue; }
                if (!ui_drawn[first[i]]) k = first[i];
            }
            for (int i = UI_CALL; !k && i < UI_N; i++) if (!ui_drawn[i]) k = i;
            if (k) break;
            UI_WAIT();
        }
        if (ui_quit) break;
        UI_UNLOCK();
        ui_size(k, &ui_w, &ui_h);
        ui_px = calloc((size_t)ui_w * ui_h, 4);
        if (ui_px) ui_draw_pic(k);
        UI_LOCK();
        ui_buf[k] = ui_px;
        ui_drawn[k] = ui_px ? 1 : -1;
        UI_WAKE();
    }
    UI_UNLOCK();
    return 0;
}
static int ui_ready(void) {
    int z = g_gpu_res + 2;
    if (z > 8) z = 8;
    if (ui_z == z) return ui_running;
    if (ui_running) {  // another size: from the beginning
        UI_LOCK(); ui_quit = 1; UI_WAKE(); UI_UNLOCK();
        UI_JOIN();
        vk_idle();
        for (int k = 1; k < UI_N; k++) {
            if (ui_have[k] > 0) vk_img_destroy(&ui_pic[k]);
            memset(&ui_pic[k], 0, sizeof(ui_pic[k]));
            free(ui_buf[k]); ui_buf[k] = NULL;
            ui_have[k] = ui_drawn[k] = 0;
        }
    }
    ui_z = z; ui_quit = ui_want = 0;
    ui_running = UI_START();
    return ui_running;
}
static int ui_make(int k) {  // the picture goes to the graphics card when the game uses it for the first time
    if (ui_have[k]) return ui_have[k] > 0;
    double t0 = vk_ms_now();
    UI_LOCK();
    int wait = !ui_drawn[k];
    if (wait) { ui_want = k; UI_WAKE(); while (!ui_drawn[k]) UI_WAIT(); ui_want = 0; }
    uint32_t *px = ui_buf[k];
    ui_buf[k] = NULL;
    UI_UNLOCK();
    ui_have[k] = -1;
    int w, h;
    ui_size(k, &w, &h);
    if (!px || !vk_img_make(&ui_pic[k], w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) { free(px); return 0; }
    vk_upload(&ui_pic[k], px, w, 0, h, 1);
    if (getenv("TENNIS_UI_DUMP")) { char p[64]; snprintf(p, sizeof(p), "ui_%d_%dx%d.raw", k, w, h); FILE *f = fopen(p, "wb"); if (f) { fwrite(px, 4, (size_t)w * h, f); fclose(f); } }
    free(px);
    ui_have[k] = 1;
    log_msg("remaster: writing over the match, picture %d, %.0f ms%s", k, vk_ms_now() - t0, wait ? ", waited" : "");
    return 1;
}

// ---------------------------------------------------------------- in place of the game's sprites

// part of a picture of the game -> the same place of mine, moved by dx, dy (second pair: on the right half of the screen)
typedef struct { int pic; float x0, y0, x1, y1, dx, dy, ex, ey; uint32_t tint; } UiPart;
static const UiPart ui_part[] = {
    { UI_BOARD, 192, 4, 252, 172 }, { UI_BOARD, 144, 4, 160, 20 }, { UI_BOARD, 164, 4, 188, 20 },
    { UI_BOARD, 144, 23, 176, 55, 0, 0, -52, 127 }, { UI_BOARD, 4, 227, 140, 245, 0, -116, 0, -96 },
    { UI_BOARD, 4, 185, 68, 205, 0, 0, 0, 0, UI_NAVY }, { UI_BOARD, 72, 185, 160, 205 }, { UI_BOARD, 4, 206, 144, 226 },
    { UI_BOARD, 4, 153, 87, 166 }, { UI_BOARD, 4, 167, 36, 174 },
    { UI_COIN, 1, 30, 145, 54 }, { UI_COIN, 147, 30, 255, 78 }, { UI_COIN, 192, 79, 242, 127 }, { UI_COIN, 0, 92, 134, 128 },
    { UI_SPEED, 0, 0, 224, 24 }, { UI_BALLS, 1, 0, 95, 64 }, { UI_SERVE, 0, 0, 82, 48 },
    { UI_KEYS, 56, 0, 248, 24 }, { UI_KEYS, 128, 48, 248, 72 }, { UI_KEYS, 0, 0, 56, 24 }, { UI_KEYS, 0, 0, 32, 96 }, { UI_KEYS, 135, 191, 231, 256 }, { UI_KEYS, 85, 207, 133, 255 }, { UI_HINT, 0, 0, 172, 500 }, { UI_RANK, 1, 370, 106, 510 },
    { UI_BOARD, 0, 3, 140, 110 }, { UI_PAUSE, 0, 0, 140, 256 }, { UI_PAUSE, 0, 121, 164, 186 }, { UI_PAUSE, 140, 0, 256, 42 }, { UI_PAUSE, 138, 90, 190, 116 }, { UI_PAUSE, 192, 86, 256, 256 }, { UI_PAUSE, 100, 184, 192, 256 },
    { UI_RESULT, 0, 0, 114, 109 }, { UI_RESULT, 0, 156, 88, 237 }, { UI_RESULT, 88, 156, 120, 188 }, { UI_PANEL, 0, 0, 470, 101 }, { UI_PANEL, 0, 102, 242, 128 }, { UI_PANEL, 243, 102, 431, 119 },
    { UI_STYLE, 0, 0, 128, 128 }, { UI_SHOUT, 0, 0, 128, 128 }, { UI_TITLE, 0, 0, 128, 128 }, { UI_ATTR, 0, 0, 128, 128 }, { UI_NAMEPLATE, 0, 0, 128, 105 }, { UI_TOSS, 0, 0, 256, 128 },
    { UI_COURT, 0, 0, 256, 128 }, { UI_NAMES, 0, 0, 256, 480 }, { UI_EMOTE, 0, 0, 512, 128 }, { UI_SPEECH, 0, 0, 128, 64 }, { UI_STATS, 0, 0, 512, 170 }, { UI_STATS, 0, 0, 28, 229 }, { UI_STATS, 290, 100, 512, 236 }, { UI_STATS, 0, 236, 354, 256 },
    { UI_HEAD, 0, 0, 150, 108 }, { UI_REMATCH, 0, 0, 160, 190 }, { UI_REMATCH, 196, 180, 256, 256 }, { UI_FINAL, 0, 0, 256, 170 }, { UI_ENDING, 0, 0, 256, 128 }, { UI_REPLAY, 0, 0, 128, 64 },
};
#define UI_RING 3
static int ui_of(VTex *e, const DS *st) {  // which of the pictures this texture is; 0: none
    if (e->ui_known) return e->ui;
    e->ui_known = 1;
    e->ui = 0;
    int k = 1, call = st->tex.h == 32 || st->tex.h == 64;
    while (k < UI_CALL && !(ui_src[k].w == (int)st->tex.w && ui_src[k].h == (int)st->tex.h)) k++;
    if (k == UI_CALL && !call) return 0;
    uint64_t id = rm_tex_id(st);
    for (k = 1; k < UI_CALL; k++) if (ui_src[k].id == id) e->ui = k;
    if (call) for (k = 0; k < UI_CALLS; k++) if (ui_calls[k].id == id) e->ui = UI_CALL + k;
    return e->ui;
}
static const UiPart *ui_find(int pic, const Cmd *c, float *u) {
    if (c->kind != CMD_SPRITE) return NULL;
    const SV *a = &c->v[0], *b = &c->v[1];
    float r[4] = { a->uw / a->iw, a->vw / a->iw, b->uw / b->iw, b->vw / b->iw };
    memcpy(u, r, sizeof(r));
    for (size_t i = 0; i < sizeof(ui_part) / sizeof(ui_part[0]); i++) {
        const UiPart *p = &ui_part[i];
        if (p->pic == pic && r[0] > p->x0 - 0.3f && r[1] > p->y0 - 0.3f && r[2] < p->x1 + 0.3f && r[3] < p->y1 + 0.3f) return p;
    }
    return NULL;
}
static int ui_disc_at[8], ui_disc_v[8], ui_disc_cmd[8], ui_discs;
static int ui_on;
static uint8_t ui_st[MAX_STATES];
static void vk_draw_run(const DS *st, int first, int count);
static void ui_begin(int *nv) {  // before a queue is drawn
    ui_discs = 0;
    ui_on = 0;
    if (!g_cfg.remaster || !rm_seen || g_flush_id - rm_seen > 240 || strchr(rm_opt(), 'u') || !ui_ready()) return;
    { static int all; if (!all && getenv("TENNIS_UI_DUMP")) for (int k = all = 1; k < UI_N; k++) ui_make(k); }  // to look at them
    memset(ui_st, 0xFF, sizeof(ui_st));
    ui_on = 1;
    for (int i = 0; i < g_ncmds; i++) {
        const Cmd *c = &g_cmds[i];
        int s = c->state;
        const DS *st = &g_states[s];
        if ((c->kind != CMD_SPRITE || c->v[0].iw != 1.f) && !(c->kind == CMD_TRI && st->tex.w >= 128 && st->tex.h <= 64)) continue;  // the calls stand in the scene
        if (ui_st[s] == 0xFF) {
            ui_st[s] = 0;
            float texs[4];
            if (!st->P.tex || st->P.clear || vk_rt_containing(st->tex.addr & 0x1FFFFFFF)) continue;
            VTex *e = vk_tex_lookup(st, texs);
            ui_st[s] = e ? (uint8_t)ui_of(e, st) : 0;
            if (ui_st[s] && !ui_make(ui_st[s])) ui_st[s] = 0;
        }
        if (!ui_st[s] || ui_st[s] >= UI_CALL) continue;
        float u[4];
        const UiPart *p = ui_find(ui_st[s], c, u);
        if (!p) continue;
        GV *g = vk_gv + g_cmd_first[i];
        int right = (c->v[0].x + c->v[1].x) * 0.5f > 240;
        for (int k = 0; k < 6; k++) {
            g[k].u += right ? p->ex : p->dx; g[k].v += right ? p->ey : p->dy;
            if (p->tint) { g[k].r = (float)(p->tint >> 16 & 255) / 510.f; g[k].g = (float)(p->tint >> 8 & 255) / 510.f; g[k].b = (float)(p->tint & 255) / 510.f; if (!st->P.dbl) { g[k].r *= 2; g[k].g *= 2; g[k].b *= 2; } }
        }
        if (p - ui_part != UI_RING || ui_discs == 8 || *nv + 6 > GV_MAX) continue;
        for (int j = i - 1; j >= 0 && j > i - 400; j--) {  // the face is drawn before its ring: a coloured disc goes below it
            const Cmd *f = &g_cmds[j];
            if (f->kind != CMD_SPRITE || f->state == s || fabsf(f->v[0].x - c->v[0].x) > 2.5f || fabsf(f->v[1].x - c->v[1].x) > 2.5f || fabsf(f->v[0].y - c->v[0].y) > 2.5f || fabsf(f->v[1].y - c->v[1].y) > 2.5f) continue;
            memcpy(vk_gv + *nv, g, sizeof(GV) * 6);
            for (int k = 0; k < 6; k++) { if (right) vk_gv[*nv + k].u += 34; else vk_gv[*nv + k].v += 37; }
            ui_disc_at[ui_discs] = j; ui_disc_cmd[ui_discs] = i; ui_disc_v[ui_discs++] = *nv;
            *nv += 6;
            break;
        }
    }
}
static void ui_discs_before(int from, int to) {
    for (int i = 0; i < ui_discs; i++) if (ui_disc_at[i] >= from && ui_disc_at[i] < to) {
        const Cmd *keep = g_draw_cmd;
        g_draw_cmd = &g_cmds[ui_disc_cmd[i]];
        ui_now = &ui_pic[UI_BOARD];
        vk_draw_run(&g_states[g_draw_cmd->state], ui_disc_v[i], 6);
        ui_now = NULL;
        g_draw_cmd = keep;
    }
}
static int ui_run(int i, int j) {  // commands i..j share a state; 1: drawn here
    int s = g_cmds[i].state, pic = ui_on && ui_st[s] != 0xFF ? ui_st[s] : 0;
    if (!pic) return 0;
    if (pic >= UI_CALL) {  // the whole picture
        int cnt = 0;
        for (int k = i; k < j; k++) cnt += g_cmd_count[k];
        g_draw_cmd = &g_cmds[i];
        ui_now = &ui_pic[pic];
        if (cnt) vk_draw_run(&g_states[s], g_cmd_first[i], cnt);
        ui_now = NULL;
        return 1;
    }
    while (i < j) {
        float u[4];
        int mine = ui_find(pic, &g_cmds[i], u) != NULL, k = i, cnt = 0;
        while (k < j && (ui_find(pic, &g_cmds[k], u) != NULL) == mine) cnt += g_cmd_count[k++];
        g_draw_cmd = &g_cmds[i];
        ui_now = mine ? &ui_pic[pic] : NULL;
        if (cnt) vk_draw_run(&g_states[s], g_cmd_first[i], cnt);
        ui_now = NULL;
        i = k;
    }
    return 1;
}
