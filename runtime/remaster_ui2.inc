// More of what is written over the match (included by remaster_ui.inc): the calls, bubbles, coin toss, court strip,
// the board of the pause menu, attributes and the statistics after the match. Places are those of the game's pictures.

// t so that it fills the place x0..x1, y0..y1 with its rims; at: 0 left, 1 middle; fat: width of the pen as part of a capital
static void ui_fit(const char *t, float x0, float y0, float x1, float y1, int at, float fat, const UiPen *p) {
    float rim = p->w1 + p->w2, up = strchr(t, '$') ? 0.22f : 0, down = strpbrk(t, "gpyj,;") ? 0.3f : 0;
    float cap = (y1 - y0 - 2 * rim) / (1 + fat + up + down);
    ui_wide = 1.22f;
    ui_text(t, x0 - 2, y0 - 2, x1 - x0 + 4, y1 - y0 + 4, at ? (x0 + x1) * 0.5f : x0 + rim, y0 + rim + (fat * 0.5f + up) * cap, x1 - x0 - 2 * rim, at, cap, cap * fat, p);
    ui_wide = 1;
}
static void ui_oval(float cx, float cy, float rx, float ry, float deg, uint32_t c, float rim, uint32_t rc) {
    float r = (rx > ry ? rx : ry) + rim + 1, co = cosf(deg * 0.0174533f), si = sinf(deg * 0.0174533f), m = rx < ry ? rx : ry;
    UI_EACH(cx - r, cy - r, 2 * r, 2 * r) {
        UI_AT;
        float x = px - cx, y = py - cy, u = (x * co + y * si) / rx, v = (y * co - x * si) / ry, q = sqrtf(u * u + v * v), e = sqrtf(u * u / rx / rx + v * v / ry / ry), d = e > 1e-5f ? q * (q - 1) / e : -m;
        if (rim > 0) ui_put(i, j, rc, ui_cov(d - rim));
        if (rim >= 0) ui_put(i, j, c, ui_cov(d));
    }
}
static void ui_ball(float cx, float cy, float R) {
    UI_EACH(cx - R - 2, cy - R - 2, 2 * R + 4, 2 * R + 4) {
        UI_AT;
        float x = (px - cx) / R, y = (py - cy) / R, r = sqrtf(x * x + y * y), z = r < 1 ? sqrtf(1 - r * r) : 0, l = -0.45f * x - 0.60f * y + 0.66f * z;
        float s1 = fabsf(sqrtf((x + 1.25f) * (x + 1.25f) + (y - 0.45f) * (y - 0.45f)) - 1.02f), s2 = fabsf(sqrtf((x - 1.25f) * (x - 1.25f) + (y + 0.45f) * (y + 0.45f)) - 1.02f), sm = s1 < s2 ? s1 : s2;
        uint32_t c = ui_mix(0x4F8410, 0xE2F64A, 0.15f + 0.95f * (l > 0 ? l : 0));
        c = ui_mix(c, ui_mix(0xB9D05C, 0xF6FBC8, l > 0 ? l : 0), sm < 0.07f ? 0.9f : sm < 0.13f ? 0.9f * (0.13f - sm) / 0.06f : 0);  // the seam: pale, but of the colour of the ball
        ui_put(i, j, UI_NAVY, ui_cov((r - 1) * R - 0.8f));
        ui_put(i, j, c, ui_cov((r - 1) * R));
    }
}
static void ui_ring(float cx, float cy, float R) {
    UI_EACH(cx - R - 2, cy - R - 2, 2 * R + 4, 2 * R + 4) {
        UI_AT;
        float d = fabsf(sqrtf((px - cx) * (px - cx) + (py - cy) * (py - cy)) - R + 1.6f);
        ui_put(i, j, UI_NAVY, ui_cov(d - 1.7f));
        ui_put(i, j, 0xFFFFFF, ui_cov(d - 1.1f));
    }
}
static void ui_pill(float x, float y, float w, float h, uint32_t top, uint32_t low, uint32_t rim) {  // coloured, white line, dark rim
    ui_box(x, y, w, h, h * 0.5f, rim, rim, 1);
    ui_box(x + 0.8f, y + 0.8f, w - 1.6f, h - 1.6f, h * 0.5f - 0.8f, 0xFFFFFF, 0xE6EDF9, 1);
    ui_box(x + 1.9f, y + 1.9f, w - 3.8f, h - 3.8f, h * 0.5f - 1.9f, top, low, 1);
}
static void ui_sheet(float x, float y, float w, float h, float r, float a) {  // white plate with a dark line
    UI_EACH(x - 1, y - 1, w + 2, h + 2) {
        UI_AT;
        float d = ui_dbox(px, py, x, y, w, h, r);
        ui_put(i, j, 0x2F62B8, ui_cov(d) * a);
        ui_put(i, j, ui_mix(0xFFFFFF, 0xE9EFF9, (py - y) / h), ui_cov(d + 1.5f) * (a < 1 ? 0.9f : 1));
    }
}
static void ui_scores(float x, float y) {  // 0 15 30 40 Einstand Vorteil below each other, 60 by 28 each
    static const UiPen score = { 0xFFF6C8, 0xFFB81F, UI_NAVY, 0xFFFFFF, 1.7f, 0.8f };
    static const char *const num[4] = { "0", "15", "30", "40" };
    for (int i = 0; i < 4; i++) ui_text(num[i], x, y + 28 * i, 60, 28, x + 30, y + 5.4f + 28 * i, 54, 1, 16.4f, 4.6f, &score);
    ui_text("Einstand", x, y + 112, 60, 28, x + 30, y + 120.5f, 57, 1, 11.5f, 2.3f, &(UiPen){ 0xFFFFFF, 0xFFD257, UI_NAVY, 0xFFFFFF, 1.4f, 0.7f });
    ui_text("Vorteil", x, y + 140, 60, 28, x + 30, y + 148.5f, 57, 1, 12, 2.5f, &(UiPen){ 0xFFFFFF, 0xFF9FB6, 0x7A1230, 0xFFFFFF, 1.4f, 0.7f });
}
static void ui_chance(float x, float y, const char *t, int blue) {  // "Gewinnen Sie den Satz!"
    ui_pill(x, y, 132, 20, ui_side[blue][0], ui_side[blue][1], UI_NAVY);
    ui_text(t, x, y, 132, 20, x + 66, y + 5.4f, 122, 1, 8.8f, 1.7f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, blue ? 0x0E3A86 : 0x86152A, 0, 0.9f, 0 });
}

// ---------------------------------------------------------------- bubbles over the heads

static float ui_dseg(float px, float py, float ax, float ay, float bx, float by) {
    float dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy, u = l > 0 ? ((px - ax) * dx + (py - ay) * dy) / l : 0;
    u = u < 0 ? 0 : u > 1 ? 1 : u;
    return sqrtf((px - ax - dx * u) * (px - ax - dx * u) + (py - ay - dy * u) * (py - ay - dy * u));
}
static void ui_line(float ax, float ay, float bx, float by, float w, uint32_t c) {
    float x0 = (ax < bx ? ax : bx) - w - 1, x1 = (ax > bx ? ax : bx) + w + 1, y0 = (ay < by ? ay : by) - w - 1, y1 = (ay > by ? ay : by) + w + 1;
    UI_EACH(x0, y0, x1 - x0, y1 - y0) { UI_AT; ui_put(i, j, c, ui_cov(ui_dseg(px, py, ax, ay, bx, by) - w * 0.5f)); }
}
static void ui_bubble(float ox, float oy, int form, uint32_t mid, uint32_t edge, uint32_t rim) {  // 0 round, 1 with points, 2 like a flower
    UI_EACH(ox, oy, 64, 64) {
        UI_AT;
        float x = px - ox - 32, y = py - oy - 28.5f, r = sqrtf(x * x + y * y), an = atan2f(y, x), R = 26.5f;
        if (form == 1) { float q = an * 14 / 6.2831853f + 0.5f; q = fabsf(q - floorf(q) - 0.5f) * 2; R = 23.6f + 5.0f * q; }
        else if (form == 2) R = 24.2f + 2.6f * fabsf(cosf(an * 4));
        float d = (r - R) * (form == 1 ? 0.8f : 1), t = y > 0 ? (fabsf(x) - (33.5f - y) * 0.55f) * 0.87f : 99;  // the tail
        if (y > 33.5f) t = 99;
        if (y > 15 && t < d) d = t;
        ui_put(i, j, 0xFFFFFF, ui_cov(d) * 0.95f);
        ui_put(i, j, rim, ui_cov(d + 0.9f));
        ui_put(i, j, ui_mix(mid, edge, (r - 10) / 14), ui_cov(d + 3.1f));
    }
}
static void ui_note(float cx, float cy, uint32_t c, int broken) {
    ui_oval(cx - 5, cy + 9, 6.2f, 4.6f, -22, c, 0, 0);
    if (broken) { ui_line(cx + 0.4f, cy + 8, cx - 1.6f, cy + 1, 2.8f, c); ui_line(cx - 1.6f, cy + 1, cx + 3.4f, cy - 2, 2.8f, c); ui_line(cx + 3.4f, cy - 2, cx + 1.2f, cy - 13, 2.8f, c); }
    else ui_line(cx + 0.4f, cy + 8, cx + 0.4f, cy - 13, 2.8f, c);
    ui_line(cx + 0.8f, cy - 13, cx + 6, cy - 7, 3.4f, c);
    ui_line(cx + 6, cy - 7, cx + 8.6f, cy - 1, 2.6f, c);
}
static void ui_bunny(float cx, float cy) {
    cy += 2;
    const uint32_t f = 0xFFF4F6, l = 0x5A3442;
    ui_oval(cx - 6.5f, cy - 9.5f, 3.3f, 9.5f, -14, f, 1.4f, l); ui_oval(cx + 4.5f, cy - 10, 3.3f, 9.5f, 10, f, 1.4f, l);
    ui_oval(cx - 6.6f, cy - 9.5f, 1.4f, 6.2f, -14, 0xFFA9BC, 0, 0); ui_oval(cx + 4.6f, cy - 10, 1.4f, 6.2f, 10, 0xFFA9BC, 0, 0);
    ui_oval(cx - 1, cy + 5.5f, 11, 9.2f, 0, f, 1.4f, l);
    ui_oval(cx - 5.4f, cy + 4.2f, 1.5f, 2.1f, 0, l, 0, 0); ui_oval(cx + 3.4f, cy + 4.2f, 1.5f, 2.1f, 0, l, 0, 0);
    ui_oval(cx - 1, cy + 8.2f, 1.8f, 1.2f, 0, 0xF0607F, 0, 0);
    ui_oval(cx - 8, cy + 8.4f, 2, 1.3f, 0, 0xFFB7C6, 0, 0); ui_oval(cx + 6, cy + 8.4f, 2, 1.3f, 0, 0xFFB7C6, 0, 0);
}
static void ui_turtle(float cx, float cy) {
    const uint32_t s = 0x9BE36A, l = 0x1F4B2A;
    ui_oval(cx + 13.5f, cy + 7, 3.4f, 1.8f, 24, s, 1.3f, l);
    ui_oval(cx - 4.5f, cy + 10, 3.4f, 4.2f, 10, s, 1.3f, l); ui_oval(cx + 8, cy + 10, 3.4f, 4.2f, -10, s, 1.3f, l);
    ui_oval(cx - 12.5f, cy - 0.5f, 6, 5.2f, -10, s, 1.3f, l);
    UI_EACH(cx - 11, cy - 11, 26, 22) {  // the shell
        UI_AT;
        float x = (px - cx - 2) / 11.5f, y = (py - cy - 7) / 15, d = (sqrtf(x * x + y * y) - 1) * 11.5f, b = py - cy - 7;
        if (b > d) d = b;
        ui_put(i, j, l, ui_cov(d - 1.3f));
        ui_put(i, j, ui_mix(0x4FCB66, 0x1E8B48, (py - cy + 8) / 15), ui_cov(d));
        float g = fabsf(ui_dbox(px, py, cx - 2.2f, cy - 4.4f, 8.4f, 7, 2.4f));
        ui_put(i, j, 0xBDF5A6, ui_cov(g - 0.7f) * ui_cov(d));
    }
    ui_oval(cx - 14, cy - 1.8f, 1.2f, 1.6f, 0, l, 0, 0);
}
static void ui_skull(float cx, float cy) {
    const uint32_t w = 0xFFFFFF, l = 0x33145E;
    for (int s = 0; s < 2; s++) for (int k = 0; k < 2; k++) ui_line(cx - 11, cy + (k ? 6 : 14.f), cx + 11, cy + (k ? 14.f : 6), s ? 2.8f : 5.2f, s ? w : l);
    ui_oval(cx, cy - 4, 11, 9.8f, 0, w, 1.4f, l);
    ui_box(cx - 6.4f, cy + 2, 12.8f, 8.6f, 2.4f, l, l, 1); ui_box(cx - 5, cy + 1, 10, 8.2f, 1.6f, w, w, 1);
    ui_oval(cx - 4.4f, cy - 2.8f, 3, 3.4f, 12, l, 0, 0); ui_oval(cx + 4.4f, cy - 2.8f, 3, 3.4f, -12, l, 0, 0);
    ui_oval(cx, cy + 3, 1.2f, 1.7f, 0, l, 0, 0);
    ui_line(cx - 1.8f, cy + 6.4f, cx - 1.8f, cy + 9, 0.9f, l); ui_line(cx + 1.8f, cy + 6.4f, cx + 1.8f, cy + 9, 0.9f, l);
}

static void ui_hand(float cx, float cy, float deg) {  // a white glove that points to the right
    static const float g[8][5] = { { -9.6f, -2.6f, -9.6f, 5, 4.4f }, { -4.2f, 0.4f, -2.4f, 3.4f, 9.6f }, { -4, -2, -2, -9.2f, 4.2f }, { -2, -1.6f, 11, -1.6f, 4.6f }, { 0, 2.6f, 5, 2.6f, 4.2f }, { -0.6f, 5.8f, 4.2f, 5.8f, 4 }, { -1.4f, 8.8f, 2.4f, 8.8f, 3.6f }, { -5, 3, -2, 7, 6 } };
    float c = cosf(deg * 0.0174533f), s = sinf(deg * 0.0174533f);
    for (int pass = 0; pass < 3; pass++) for (int i = 0; i < 8; i++) {
        float ax = cx + g[i][0] * c - g[i][1] * s, ay = cy + g[i][0] * s + g[i][1] * c, bx = cx + g[i][2] * c - g[i][3] * s, by = cy + g[i][2] * s + g[i][3] * c;
        if (pass == 0) ui_line(ax, ay, bx, by, g[i][4] + 2.4f, UI_NAVY);
        else if (pass == 1) ui_line(ax, ay, bx, by, g[i][4], 0xFFFFFF);
        else if (i == 0 || (i >= 4 && i < 7)) { ui_line(ax, ay, bx, by, g[i][4] + (i ? 0.5f : 1.2f), 0x7F8FB2); ui_line(ax, ay, bx, by, g[i][4] - 0.7f, 0xFFFFFF); }
    }
}
// a struck coin: a relief, lit from the upper left. ball: a golden ball, else the court
static float ui_bump(float d, float w) { d = 1 - fabsf(d) / w; return d <= 0 ? 0 : d >= 0.5f ? 1 : d * 2 * d * 2 * (3 - 4 * d); }  // a ridge with soft sides
static float ui_ridge(float x, float y, float x0, float y0, float x1, float y1) {
    float dx = x1 - x0, dy = y1 - y0, t = ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    dx = x - x0 - t * dx; dy = y - y0 - t * dy;
    return ui_bump(sqrtf(dx * dx + dy * dy), 0.052f);
}
static float ui_relief(float x, float y, int ball) {  // height, the coin has the radius 1
    float r = sqrtf(x * x + y * y), h = ui_bump(r - 0.93f, 0.11f), a = atan2f(y, x) * 32 / 6.2831853f, m = 0;
    a = (a - floorf(a + 0.5f)) * 6.2831853f / 32 * r;  // beads
    float b = ui_bump(sqrtf(a * a + (r - 0.80f) * (r - 0.80f)), 0.062f);
    h = fmaxf(fmaxf(h, b * 0.7f), 0.7f * ui_bump(r - 0.685f, 0.045f));
    if (ball) {
        float s1 = fabsf(sqrtf((x + 0.68f) * (x + 0.68f) + (y - 0.44f) * (y - 0.44f)) - 0.60f), s2 = fabsf(sqrtf((x - 0.68f) * (x - 0.68f) + (y + 0.44f) * (y + 0.44f)) - 0.60f);
        return r < 0.62f ? 2.6f * sqrtf(0.3844f - r * r) - 0.8f * ui_bump(s1 < s2 ? s1 : s2, 0.06f) : h;
    }
    static const float l[8][4] = { { -0.33f, -0.40f, 0.33f, -0.40f }, { -0.50f, 0.40f, 0.50f, 0.40f }, { -0.33f, -0.40f, -0.50f, 0.40f }, { 0.33f, -0.40f, 0.50f, 0.40f },
        { -0.55f, -0.02f, 0.55f, -0.02f }, { 0, -0.24f, 0, 0.19f }, { -0.36f, -0.24f, 0.36f, -0.24f }, { -0.45f, 0.19f, 0.45f, 0.19f } };
    for (int i = 0; i < 8; i++) m = fmaxf(m, ui_ridge(x, y, l[i][0], l[i][1], l[i][2], l[i][3]));
    return fmaxf(h, m);
}
static void ui_coin(float cx, float cy, int ball) {
    const float R = 14.2f, e = 0.012f;
    UI_EACH(cx - 16, cy - 16, 32, 32) {
        UI_AT;
        float x = (px - cx) / R, y = (py - cy) / R, r = sqrtf(x * x + y * y);
        if (r > 1.12f) continue;
        ui_put(i, j, UI_NAVY, ui_cov((r - 1) * R - 0.9f));
        float h = ui_relief(x, y, ball), gx = (ui_relief(x + e, y, ball) - h) / e * 0.075f, gy = (ui_relief(x, y + e, ball) - h) / e * 0.075f;
        float l = (0.50f * gx + 0.62f * gy + 0.60f) / sqrtf(1 + gx * gx + gy * gy);  // slopes that rise to the lower right look at the light
        float band = 0.5f + 0.5f * sinf((x + y) * 3.4f + 0.9f), v = 0.12f + 0.95f * (l > 0 ? l : 0) + 0.14f * (band - 0.5f);  // metal mirrors a bright and a dark sky
        int gold = ball && r < 0.62f, reed = r > 0.955f && ((int)floorf((atan2f(y, x) + 3.2f) * 72 / 6.2831853f) & 1);
        if (reed) v -= 0.16f;
        if (!ball && r < 0.66f) v -= 0.30f * (1 - (h > 1 ? 1 : h));  // the struck ground is dull, the lines shine
        v = v < 0 ? 0 : v > 1 ? 1 : v;
        uint32_t c = gold ? (v < 0.6f ? ui_mix(0x7A4A06, 0xF0B21E, v / 0.6f) : ui_mix(0xF0B21E, 0xFFF6B4, (v - 0.6f) / 0.4f))
                          : (v < 0.6f ? ui_mix(0x3E465A, 0xB6BFCE, v / 0.6f) : ui_mix(0xB6BFCE, 0xFFFFFF, (v - 0.6f) / 0.4f));
        ui_put(i, j, c, ui_cov((r - 1) * R));
    }
}

// ---------------------------------------------------------------- pictures

static const char *const ui_hints[2][25] = {
    { "Fortfahren", "Zur~ck", "Bestqtigen", "Ansicht qndern", "Drehen", "Zur~ckdrehen", "Frisur qndern", "Stimmprobe", "Details einblenden", "Details ausblenden", "Abbrechen", "$berspringen", "Automatisch",
      "Wiederh.", "Erneut ansehen", "Nqchster Schlag", "Fertig", "Ansicht qndern", "Ergebnis anzeigen", "Attribute verbergen", "Aufgeben", "Zur~ck zum Men~", "Fortsetzen", "Raum verl.", "Auswahl" },
    { "Kaufen", "Modi qndern", "Alles anzeigen", "Einzeln anzeigen", "Brief lesen", "Kost~m", "Partner absagen", "Zufqllig starten", "Hand wechseln", "Suche starten", "Statistik zeigen", "Zielort wqhlen", "Spielen",
      "In Einkaufswagen", "Aus Einkaufswagen", "Attribute anzeigen", "Spielerinfo", "Keine Anzeige", "Sortierung qndern", "L^schen", "Schlie#en", "", "", "Zur~ck zum Titelmen~", "Spielen wie ein Profi" } };
static const uint8_t ui_hint_w[2][25] = {
    { 54, 46, 54, 77, 36, 63, 78, 75, 85, 84, 69, 68, 61, 48, 84, 85, 46, 82, 82, 84, 69, 83, 53, 60, 58 },
    { 55, 79, 70, 80, 70, 51, 84, 82, 85, 79, 80, 80, 49, 85, 82, 84, 69, 85, 81, 58, 65, 0, 0, 84, 83 } };
static const UiPen ui_white = { 0xFFFFFF, 0xF1F5FF, UI_NAVY, 0, 1.0f, 0 }, ui_ink = { 0x2B3C60, UI_NAVY, 0, 0, 0, 0 },
                   ui_gold = { 0xFFF6B0, 0xFFB52E, UI_NAVY, 0, 1.4f, 0 };

static void ui_draw_more(int k) {
    if (k == UI_PAUSE) {
        static const char *const t[5] = { "Gewinnen Sie Ihr Spiel!", "Gewinnen Sie zum Breaken!", "Gewinnen Sie den Satz!", "Gewinnen Sie das Spiel!", "Punkten Sie, oder Sie verlieren" };
        for (int i = 0; i < 5; i++) ui_chance(3, 1.f + 24 * i, t[i], i == 4);
        ui_fit("Einstand", 165, 3, 231, 20, 1, 0.21f, &(UiPen){ 0xE4FF9A, 0x8FD92C, UI_NAVY, 0, 1.2f, 0 });
        ui_fit("No-Ad", 173, 23, 223, 40, 1, 0.21f, &(UiPen){ 0xE6DCFF, 0xA98BFF, UI_NAVY, 0, 1.2f, 0 });
        UI_EACH(136, 88, 55, 30) { UI_AT; (void)px; ui_put(i, j, py < 92 || py > 114 ? 0x5F8BD8 : 0x0F1D3A, py < 91 || py > 115 ? 0 : py < 91.8f || py > 114.2f ? 0.9f : 0.80f); }
        ui_scores(193, 87);
        UI_EACH(1, 121, 163, 64) {  // the points now
            UI_AT;
            float d = ui_dbox(px, py, 3, 123, 158, 60, 9);
            ui_put(i, j, UI_NAVY, ui_cov(d) * 0.9f);
            ui_put(i, j, 0xFFFFFF, ui_cov(d + 0.8f));
            if (d < -1.5f) { int q = (j * ui_w + i); ui_px[q] = 0; }
            ui_put(i, j, py < 141.5f ? ui_mix(0xFFFFFF, 0xD6E0F1, (py - 124) / 17) : ui_mix(0x1D3158, 0x0F1D3A, (py - 142) / 40), ui_cov(d + 1.4f) * (py < 141.5f ? 0.97f : 0.80f));
        }
        ui_fit("Punkt", 60, 126, 104, 140, 1, 0.21f, &ui_ink);
        ui_box(75, 158.4f, 13, 5.6f, 2.8f, UI_NAVY, UI_NAVY, 1); ui_box(76.3f, 159.7f, 10.4f, 3, 1.5f, 0xFFFFFF, 0xE4ECFA, 1);
        for (int i = 0; i < 10; i++) { char t2[2] = { (char)('0' + i), 0 }; ui_text(t2, 2.f + 16 * i, 186, 16, 20, 10.f + 16 * i, 190.3f, 14, 1, 11.6f, 2.8f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0x10182A, 0, 1.4f, 0 }); }
        UI_EACH(0, 207, 102, 30) { UI_AT; (void)px; ui_put(i, j, py > 232.4f ? 0x2F62B8 : ui_mix(0xFFFFFF, 0xDCE5F3, (py - 209) / 23), py < 209 || py > 234 ? 0 : 0.95f); }
        ui_fit("Spiele", 107, 215, 146, 230, 0, 0.2f, &ui_ink);
        ui_fit("Satz", 107, 232, 137, 243.5f, 0, 0.21f, &ui_ink);
    } else if (k == UI_RESULT) {
        static const char *const t[6] = { "Dominanz", "Sieg", "Knapper Sieg", "Untergang", "Niederlage", "Knp. Niederlage" };
        static const float r[6][4] = { { 18, 1, 97, 17 }, { 38, 18, 76, 35 }, { 6, 36, 108, 53 }, { 17, 54, 97, 71 }, { 16, 73, 99, 89 }, { 4, 91, 110, 107 } };
        static const uint32_t c[6][2] = { { 0xFFF1A0, 0xFF8A1E }, { 0xFFF6A8, 0xFFC21E }, { 0xFFF0D0, 0xF2B45A }, { 0xD8DCF2, 0x8088B8 }, { 0xBFE6FF, 0x4E9BE0 }, { 0xD6F0FF, 0x7CBBE6 } };
        for (int i = 0; i < 6; i++) ui_fit(t[i], r[i][0], r[i][1], r[i][2], r[i][3], 1, 0.22f, &(UiPen){ c[i][0], c[i][1], UI_NAVY, 0, 1.2f, 0 });
        ui_fit("Spiele", 21, 159, 59, 172, 1, 0.2f, &ui_ink);
        ui_fit("Sqtze", 21, 175, 59, 185.5f, 1, 0.2f, &ui_ink);
        ui_ball(9.5f, 196.2f, 6.2f);
        ui_fit("Aufschlqger", 19, 191, 77, 203.6f, 0, 0.2f, &ui_ink);
        ui_fit("Returner", 15, 207, 65, 217, 1, 0.2f, &ui_ink);
        ui_fit("Spieler", 17, 223, 63, 235.5f, 1, 0.2f, &ui_ink);
        ui_ring(104, 172, 15.6f);
    } else if (k == UI_PANEL) {
        UI_EACH(0, 0, 471, 101) {
            UI_AT;
            static const float cut[4] = { 153, 195, 276.7f, 319 };
            float d = ui_dbox(px, py, 1, 1, 468, 99, 10), t = px < 235 ? 1 - (px - 3) / 128 : (px - 339) / 128, e = 9;
            int right = px > 235;
            for (int q = 0; q < 4; q++) { float w = fabsf(px - cut[q]); if (w < e) e = w; }
            t = t < 0 ? 0 : t; t = t * t * (3 - 2 * t);
            float v = (py - 52) / 49;
            ui_put(i, j, UI_NAVY, ui_cov(d) * 0.9f);
            ui_put(i, j, 0xFFFFFF, ui_cov(d + 0.8f));
            if (d < -1.5f) ui_px[j * ui_w + i] = 0;
            if (py < 22.4f) ui_put(i, j, ui_mix(ui_mix(0xFFFFFF, 0xD6E0F1, py / 22), ui_side[right][0], t * 0.30f), ui_cov(d + 1.4f) * 0.97f);
            else ui_put(i, j, ui_mix(ui_mix(0x1D3158, 0x0F1D3A, v), ui_mix(ui_side[right][0], ui_side[right][1], 0.3f + v), t * 0.80f), ui_cov(d + 1.4f) * (0.80f + 0.10f * t));
            if (py > 4 && d < -2) ui_put(i, j, py < 22.4f ? 0x8FA3C6 : 0xFFFFFF, ui_cov(e - 0.55f) * 0.85f);
        }
        for (int i = 0; i < 10; i++) {
            char t[2] = { (char)('0' + i), 0 };
            ui_text(t, 22.f * i, 102, 22, 26, 11.f + 22 * i, 107.0f, 19, 1, 16.0f, 4.0f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0x10182A, 0, 1.8f, 0 });
            ui_text(t, 243.f + 12 * i, 102, 12, 17, 249.5f + 12 * i, 105.4f, 11.5f, 1, 9.4f, 2.2f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0x10182A, 0, 1.1f, 0 });
        }
        ui_box(225, 112, 9, 9, 4.5f, 0x10182A, 0x10182A, 1); ui_box(226.8f, 113.8f, 5.4f, 5.4f, 2.7f, 0xFFFFFF, 0xFFFFFF, 1);
        ui_box(376.4f, 107.6f, 13.2f, 5.8f, 2.9f, UI_NAVY, UI_NAVY, 1); ui_box(377.7f, 108.9f, 10.6f, 3.2f, 1.6f, 0xFFFFFF, 0xE4ECFA, 1);
        ui_box(393, 102.8f, 37, 15.4f, 7.7f, 0x3A5284, UI_NAVY, 1);  // below the name of the rank
    } else if (k == UI_STYLE) {
        static const char *const t[5] = { "Allrounder", "Netz", "Grundlinie", "Aufschlqger", "Comeback" };
        static const float r[5][3] = { { 2, 19, 76 }, { 22, 38, 42 }, { 41, 59, 76 }, { 61, 80, 77 }, { 82, 98, 76 } };
        for (int i = 0; i < 5; i++) ui_fit(t[i], 1, r[i][0], r[i][2], r[i][1], 0, 0.2f, &ui_white);
    } else if (k == UI_SHOUT) {
        ui_fit("Matchball!", 9, 5, 121, 26, 1, 0.24f, &(UiPen){ 0xFFE0B8, 0xFF7A2E, 0x5A1E0C, 0xFFFFFF, 1.6f, 0.8f });
        static const char *const t[3] = { "Aufschlag-Ass!", "Return-Ass!", "$berkopf-Ass!" };
        static const float r[3][4] = { { 1, 28, 125, 51 }, { 4, 54, 124, 75 }, { 1, 76, 127, 101 } };
        ui_slant = 0.2f;
        for (int i = 0; i < 3; i++) ui_fit(t[i], r[i][0], r[i][1], r[i][2], r[i][3], 1, 0.23f, &(UiPen){ 0xFFFFD2, 0xFFD41E, UI_NAVY, 0xFFFFFF, 1.5f, 0.8f });
        ui_fit("Linie", 26, 102, 70, 119, 1, 0.24f, &(UiPen){ 0xFFE0B8, 0xFF7A2E, 0x5A1E0C, 0xFFFFFF, 1.3f, 0.6f });
        ui_slant = 0;
    } else if (k == UI_TITLE) {
        ui_fit("Spielstand", 1, 1, 89, 20, 0, 0.22f, &ui_gold);
        for (int i = 1; i < 6; i++) { char t[24]; snprintf(t, sizeof(t), "Ende des %d. Satzes", i); ui_fit(t, 0, 2.f + 20 * i, 125, 18.f + 20 * i, 0, 0.21f, &ui_gold); }
    } else if (k == UI_ATTR) {
        static const char *const t[5] = { "Kraft", "Kontrolle", "Tempo", "Wucht", "Ausdauer" };
        static const uint32_t c[5][2] = { { 0xFF7D86, 0xE0404F }, { 0xFFB05A, 0xEA7F1E }, { 0x7FB4FF, 0x3E78E6 }, { 0x74DC78, 0x35A94A }, { 0xF59AE0, 0xD254B8 } };
        for (int i = 0; i < 5; i++) {
            float y = 0.3f + 13.1f * i;
            ui_box(0.2f, y, 94.6f, 12.9f, 3.2f, UI_NAVY, UI_NAVY, 1);
            ui_box(1, y + 0.8f, 93, 11.3f, 2.4f, c[i][0], c[i][1], 1);
            ui_box(62, y + 1.7f, 25, 9.5f, 4.7f, 0xFFFFFF, 0xEEF3FB, 1);
            ui_text(t[i], 0, y, 62, 13, 4, y + 3.0f, 54, 0, 7.0f, 1.4f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, UI_NAVY, 0, 0.7f, 0 });
        }
        for (int s = 0; s < 2; s++) {
            float y = 67.3f + 16 * s;
            ui_box(0.2f, y, 94.6f, 15, 7.5f, UI_NAVY, UI_NAVY, 1);
            ui_box(1, y + 0.8f, 93, 13.4f, 6.7f, s ? 0x9BE8FF : 0xFFF08A, s ? 0x3CC0F0 : 0xFFCF2E, 1);
            ui_oval(8, y + 7.5f, 5.4f, 5.4f, 0, s ? 0x5AA8F0 : 0xFFE14A, 0.8f, UI_NAVY);
            ui_oval(6.1f, y + 6.2f, 0.8f, 1.2f, 0, UI_NAVY, 0, 0); ui_oval(9.9f, y + 6.2f, 0.8f, 1.2f, 0, UI_NAVY, 0, 0);
            for (int q = 0; q < 6; q++) {
                float a = (30 + 20 * q) * 0.0174533f, b = (50 + 20 * q) * 0.0174533f, g = s ? -1.f : 1.f, m = s ? y + 11.8f : y + 7.6f;
                ui_line(8 + 3 * cosf(a), m + g * 2.6f * sinf(a), 8 + 3 * cosf(b), m + g * 2.6f * sinf(b), 0.9f, UI_NAVY);
            }
        }
        ui_box(97.4f, 83.6f, 26.2f, 14.8f, 7.4f, 0x1D3158, 0x0F1D3A, 0.6f);
        ui_fit("GEGEN", 1, 102, 54, 126, 1, 0.24f, &(UiPen){ 0xFFE6A0, 0xFF7A2E, 0x5A1E0C, 0xFFFFFF, 1.5f, 0.9f });
        static const uint32_t g[6] = { 0xE88A10, 0xE0303C, 0x2FA33A, 0x2078D8, 0x8A3AC8, 0x5A6478 };
        for (int i = 0; i < 6; i++) { char q[2] = { "SABCDE"[i], 0 }; ui_text(q, 56.f + 10 * i, 101, 10, 10, 61.f + 10 * i, 102.7f, 8.4f, 1, 6.6f, 1.7f, &(UiPen){ g[i], g[i], 0, 0, 0, 0 }); }
    } else if (k == UI_NAMEPLATE) {
        static const uint32_t c[4][2] = { { 0xFF8A70, 0xE23B3F }, { 0xFFB85A, 0xE88414 }, { 0x62C4FF, 0x1E6FE0 }, { 0x86E070, 0x2E9E3C } };
        ui_ring(17, 18, 15.6f);
        for (int i = 0; i < 4; i++) ui_pill(1.4f, 36.8f + 17 * i, 97.6f, 15.6f, c[i][0], c[i][1], UI_NAVY);
    } else if (k == UI_TOSS) {
        ui_slant = 0.12f;
        ui_fit("M~nzwurf", 20, 2, 146, 30, 1, 0.24f, &(UiPen){ 0xFFF6C8, 0xFFB81F, UI_NAVY, 0xFFFFFF, 1.9f, 1.0f });
        ui_slant = 0;
        ui_fit("f~r Aufschlqger", 4, 34, 146, 58, 0, 0.23f, &(UiPen){ 0xE4FF9A, 0x6FC41E, UI_NAVY, 0xFFFFFF, 1.5f, 0.8f });
        ui_fit("f~r Returner", 3, 61, 129, 81, 0, 0.23f, &(UiPen){ 0xD2F2FF, 0x3E9DF0, UI_NAVY, 0xFFFFFF, 1.5f, 0.8f });
        ui_coin(236, 73, 1); ui_coin(236, 108.5f, 0);
        UI_EACH(0, 90, 174, 36) {  // behind the winner
            UI_AT;
            float f = px < 87 ? (px - 4) / 50 : (170 - px) / 50, v = fabsf(py - 108) / 17;
            f = f < 0 ? 0 : f > 1 ? 1 : f; f = f * f * (3 - 2 * f);
            ui_put(i, j, v > 0.93f ? 0xFFFFFF : ui_mix(0xFFE884, 0xFFA91E, v * v), (v > 1 ? 0 : 0.92f) * f);
        }
    } else if (k == UI_COURT) {
        UI_EACH(2, 2, 32, 52) { UI_AT; (void)px; ui_put(i, j, py < 5 ? 0x5F8BD8 : ui_mix(0x1D3158, 0x0F1D3A, (py - 4) / 48), py < 4 || py > 52 ? 0 : py < 5 ? 0.9f : 0.78f); }
        ui_fit("Aufprall:", 37, 7, 99, 26.5f, 0, 0.2f, &(UiPen){ 0xFFFFFF, 0xF1F5FF, UI_NAVY, 0, 1.2f, 0 });
        ui_fit("Tempo", 36, 31, 83, 50.5f, 0, 0.2f, &(UiPen){ 0xFFFFFF, 0xF1F5FF, UI_NAVY, 0, 1.2f, 0 });
        ui_fit(":", 90, 33, 99, 47, 1, 0.24f, &(UiPen){ 0xFFFFFF, 0xF1F5FF, UI_NAVY, 0, 1.2f, 0 });
        ui_ball(114, 14, 7.6f);
        UI_EACH(4, 55, 120, 6) { UI_AT; float f = 1 - (px - 12) / 108; ui_put(i, j, 0xFFFFFF, ui_cov(fabsf(py - 58) - 0.6f) * (f > 1 ? 1 : f < 0 ? 0 : f)); }
        ui_fit("Sandplatz", 16, 88, 97, 107, 0, 0.22f, &(UiPen){ 0xFFD9A0, 0xFF8A1E, UI_NAVY, 0, 1.3f, 0 });
        ui_fit("Hartplatz", 148, 88, 222, 108, 0, 0.22f, &(UiPen){ 0xFFFFFF, 0xC4CFE2, UI_NAVY, 0, 1.3f, 0 });
        ui_fit("Rasenplatz", 16, 108, 106, 127, 0, 0.22f, &(UiPen){ 0xCFFFA8, 0x55C43A, UI_NAVY, 0, 1.3f, 0 });
    } else if (k == UI_NAMES) {
        static const char *const t[20] = { "Nagisa-Hill-Tennisplatz", "Sakuragaoka-Sportzentrum", "Sunflower-Village-Tennisplatz", "Tennisresort Laguna Beach", "Fighill-Tennispark", "Lakewood-Tennisanlage", "Spezialplatz Wunderland C.C.",
            "Privatplatz Villa Victor", "Zentral-Arena", "---", "---", "---", "Nakagawa Platz Nr. 2", "Rasenplatz der Universitqt", "K^nigliche Shiranui-Anlage", "Tennisplatz Studio A", "Happy-Tennis-Trainingsraum", "Tianlongshan-Trainingsanlage", "---", "Dubno-B~roturm-Platz" };
        static const uint8_t w[20] = { 169, 198, 216, 199, 142, 180, 213, 161, 101, 33, 33, 33, 159, 193, 198, 152, 208, 219, 33, 174 };
        for (int i = 0; i < 20; i++) ui_text(t[i], 0, 24.f * i, 256, 24, 2.8f, 5.6f + 24 * i, w[i] - 2.f, 0, 11.4f, 2.4f, &(UiPen){ 0xFFFFE0, 0xFFE04A, UI_NAVY, 0, 1.4f, 0 });
    } else if (k == UI_EMOTE) {
        const uint32_t dark = 0x3A4356, red = 0xE8463A;
        ui_bubble(0, 0, 0, 0xFFFFFF, 0xF4F7FD, dark); ui_note(32, 28, dark, 0);
        ui_bubble(64, 0, 0, 0xFFFFFF, 0xFFC2DE, dark); ui_bunny(97, 30);
        ui_bubble(128, 0, 0, 0xFFFFFF, 0xBDF58A, dark); ui_turtle(160, 28);
        ui_bubble(192, 0, 1, 0xFF7A4E, 0xE0261E, 0x5A0E12);
        ui_slant = 0.1f; ui_text("!", 192, 0, 64, 64, 224, 15, 40, 1, 26, 7.4f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0x5A0E12, 0, 1.8f, 0 }); ui_slant = 0;
        ui_bubble(256, 0, 0, 0xFFFFFF, 0xF4F7FD, dark);
        UI_EACH(276, 8, 24, 42) {  // a drop of sweat
            UI_AT;
            float x = px - 288, y = py - 34, r = sqrtf(x * x + y * y) - 8.4f, c = y < 0 ? (fabsf(x) * 0.95f - (y + 24) * 0.33f) : r;
            float d = y < -3 ? c : r < c ? r : c;
            if (y < -24) d = 9;
            ui_put(i, j, 0x1E5AA8, ui_cov(d - 1.3f)); ui_put(i, j, ui_mix(0xC4F0FF, 0x3E9DF0, (y + 20) / 28), ui_cov(d));
            ui_put(i, j, 0xFFFFFF, ui_cov(ui_dseg(px, py, 284.2f, 33, 285.4f, 38) - 1.1f) * 0.9f);
        }
        for (int i = 0; i < 10; i++) { char t[2] = { (char)('0' + i), 0 }; float x = (i < 5 ? 321.f : 321.f) + 15 * (i % 5), y = i < 5 ? 1 : 22; ui_text(t, x, y, 15, 21, x + 7.2f, y + 3.4f, 13.6f, 1, 14, 3.4f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0, 0, 0, 0 }); }
        ui_bubble(448, 0, 2, 0xFFFFFF, 0xF4F7FD, dark); ui_note(480, 28, dark, 0);
        ui_bubble(0, 64, 1, 0xD9B8FF, 0x9A62F0, 0x33145E); ui_skull(32, 90);
        ui_bubble(64, 64, 1, 0xFFFBC0, 0xFFDC1E, dark); ui_bunny(97, 94);
        ui_bubble(128, 64, 1, 0xFFFBC0, 0xFFDC1E, dark); ui_turtle(160, 92);
        ui_bubble(192, 64, 1, 0xFFFFFF, 0xFFC2DE, red); ui_bunny(225, 94);
        ui_bubble(256, 64, 1, 0xFFFFFF, 0xBDF58A, red); ui_turtle(288, 92);
        ui_bubble(320, 64, 1, 0xFFFBC0, 0xFFDC1E, dark); ui_note(352, 92, dark, 1);
        ui_bubble(384, 64, 2, 0xFFFFFF, 0xFFC2DE, dark); ui_bunny(417, 94);
        ui_bubble(448, 64, 2, 0xFFFFFF, 0xBDF58A, dark); ui_turtle(480, 92);
    } else if (k == UI_SPEECH) {
        UI_EACH(0, 0, 64, 64) {
            UI_AT;
            float x = (px - 32) / 30.4f, y = (py - 30) / 18.6f, d = (sqrtf(x * x + y * y) - 1) * 18.6f, t = py > 40 ? (fabsf(px - 32) - (55.6f - py) * 0.4f) * 0.93f : 99;
            if (py > 55.6f) t = 99;
            if (t < d) d = t;
            ui_put(i, j, UI_NAVY, ui_cov(d)); ui_put(i, j, ui_mix(0xFFFFFF, 0xEAF1FC, (py - 12) / 36), ui_cov(d + 1.5f));
        }
        UI_EACH(64, 0, 64, 64) {
            UI_AT;
            float x = px - 96, y = (py - 32) * 1.32f, r = sqrtf(x * x + y * y), q = atan2f(y, x) * 15 / 6.2831853f, w = fabsf(q - floorf(q) - 0.5f) * 2, d = (r - 23.4f - 7 * w) * 0.72f;
            ui_put(i, j, 0xC4283A, ui_cov(d)); ui_put(i, j, ui_mix(0xFFFFFF, 0xFFE2E4, r / 28), ui_cov(d + 1.5f));
        }
    } else if (k == UI_STATS) {
        static const char *const l[2][7] = { { "Schnellster Aufschlag", "Erzielte Punkte", "Winner", "Asse", "Fehlschlqge", "Doppelfehler", "Netzspiel-Quote" }, { "Harte Schlqge", "Vorhandschlqge", "Hechtschlqge", "Gelaufen", "Schlqge m. X-Taste", "Schlqge m. O-Taste", "Schlqge m. {-Taste" } };
        static const uint32_t c[4][2] = { { 0xFF8A70, 0xE23B3F }, { 0xFFD86A, 0xF0A81E }, { 0x62C4FF, 0x1E6FE0 }, { 0x9BE884, 0x3FA94A } };
        UI_EACH(0, 0, 28, 229) {  // the large plate
            UI_AT;
            float d = ui_dbox(px, py, 1, 1, 26, 227, 6);
            ui_put(i, j, 0x2F62B8, ui_cov(d) * 0.9f);
            if (d < -1.3f) ui_px[j * ui_w + i] = 0;
            ui_put(i, j, py < 26 ? ui_mix(0xFFFFFF, 0xDCE5F3, py / 26) : 0xE6EEFA, ui_cov(d + 1.4f) * (py < 26 ? 0.95f : 0.62f));
        }
        for (int s = 0; s < 2; s++) UI_EACH(s ? 133.5f : 28.5f, 0, s ? 13 : 105, 170) {
            UI_AT;
            float v = (py - 35.5f) / 19.05f, f = v - floorf(v), ln = (f < 0.5f ? f : 1 - f) * 19.05f;
            if (py < 35.3f) { if (!s) ui_put(i, j, ui_mix(0x2C4680, UI_NAVY, py / 35), 1); continue; }
            ui_put(i, j, s ? 0x6F7E9C : (int)v & 1 ? 0xE6EDF8 : 0xFBFCFF, 1);
            ui_put(i, j, 0x5B6B8C, ui_cov(ln - 0.35f) * 0.8f);
        }
        ui_fit("Statistik", 43, 8, 119, 29, 1, 0.21f, &(UiPen){ 0xFFFFFF, 0xDCE8FF, 0x0A1428, 0, 1.2f, 0 });
        for (int i = 0; i < 4; i++) {
            float x = i == 3 ? 419 : 146.f + 91.f * i + (i == 2 ? 1 : 0);
            ui_box(x + 0.3f, 1.2f, 89.8f, 34, 4, UI_NAVY, UI_NAVY, 1); ui_box(x + 1.1f, 2, 88.2f, 32.4f, 3.2f, c[i][0], c[i][1], 1);
            ui_box(x + 3.6f, 4, 83.2f, 13.6f, 5, UI_NAVY, UI_NAVY, 0.35f);
            ui_box(x + 3.6f, 19, 28, 14.6f, 7.3f, 0x3A5284, UI_NAVY, 1);
            ui_box(1.f + 88 * i, 236, 88, 20, 0, c[i][0], c[i][1], 1);
        }
        for (int s = 0; s < 2; s++) {
            float x = 147.f + 140 * s, w = s ? 60 : 77;
            ui_box(x + 0.3f, 38.3f, 138.4f, 19.4f, 6, UI_NAVY, UI_NAVY, 1); ui_box(x + 1.1f, 39.1f, 136.8f, 17.8f, 5.2f, 0xFFFFFF, 0xE9EFF9, 1);
            ui_box(x + 1.1f, 39.1f, w, 17.8f, 5.2f, 0xFFB05A, 0xEE7A1E, 1); ui_box(x + w - 6, 39.1f, 7, 17.8f, 0, 0xFFB05A, 0xEE7A1E, 1);
            ui_fit(s ? "Spieldauer" : "Lqngster Ballw.", x + 3, 41, x + w - 1, 56, 0, 0.2f, &ui_white);
        }
        for (int i = 0; i < 3; i++) ui_box(306.f + 9 * i, 68.4f, 5.4f, 3.4f, 1.6f, 0xFFFFFF, 0xFFFFFF, 1);
        static const UiPen plain = { 0xFFFFFF, 0xFFFFFF, 0, 0, 0, 0 };
        for (int i = 0; i < 10; i++) {
            char t[2] = { (char)('0' + i), 0 };
            ui_text(t, 148.f + 10 * i, 83, 10, 18, 153.f + 10 * i, 87.6f, 9.2f, 1, 9.0f, 1.9f, &plain);
            ui_text(t, 148.f + 14 * i, 143, 14, 19, 155.f + 14 * i, 146.6f, 13, 1, 11.2f, 2.7f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, 0x10182A, 0, 1.3f, 0 });
        }
        ui_box(250, 94.8f, 2.4f, 2.4f, 1.2f, 0xFFFFFF, 0xFFFFFF, 1); ui_box(255.8f, 89.6f, 2.4f, 2.4f, 1.2f, 0xFFFFFF, 0xFFFFFF, 1); ui_box(255.8f, 94.8f, 2.4f, 2.4f, 1.2f, 0xFFFFFF, 0xFFFFFF, 1);
        ui_text("m", 275, 83, 14, 18, 281, 88.6f, 11, 1, 8, 1.4f, &plain); ui_text("km/h", 290, 83, 26, 18, 301.6f, 88.0f, 23, 1, 8.4f, 1.4f, &plain); ui_text("%", 317, 83, 15, 18, 324.4f, 88.0f, 12, 1, 8.4f, 1.4f, &plain);
        ui_fit("Sqtze", 148, 105, 183, 119, 0, 0.21f, &ui_white); ui_fit("Spiele", 148, 124, 186, 141, 0, 0.21f, &ui_white);
        ui_fit("Einstand", 203, 105, 254, 119, 0, 0.21f, &(UiPen){ 0xE4FF9A, 0x8FD92C, UI_NAVY, 0, 1.0f, 0 }); ui_fit("No-Ad", 203, 125, 240, 139, 0, 0.21f, &(UiPen){ 0xE6DCFF, 0xA98BFF, UI_NAVY, 0, 1.0f, 0 });
        for (int s = 0; s < 2; s++) for (int i = 0; i < 7; i++) {
            static const uint8_t w[2][7] = { { 101, 71, 34, 25, 58, 60, 76 }, { 72, 84, 70, 48, 97, 97, 95 } };
            ui_text(l[s][i], 301.f + 102 * s, 103.f + 19 * i, 102, 19, 352.f + 102.5f * s, 108.4f + 19 * i, w[s][i] > 98 ? 98 : w[s][i] + 2.f, 1, 8.0f, 1.35f, &ui_ink);
        }
    } else if (k == UI_HEAD) {
        static const uint32_t c[2][2] = { { 0x54E0DC, 0x129BAE }, { 0xFFB05A, 0xE8701A } };
        for (int s = 0; s < 2; s++) {
            float y = 2.4f + 54 * s;
            UI_EACH(0, y - 1, 150, 34) {
                UI_AT;
                float d = ui_dbox(px, py, -30, y, 178.6f, 30.4f, 15.2f);
                ui_put(i, j, UI_NAVY, ui_cov(d)); ui_put(i, j, 0xFFFFFF, ui_cov(d + 0.9f)); ui_put(i, j, ui_mix(c[s][0], c[s][1], (py - y) / 30), ui_cov(d + 2.6f));
            }
            ui_fit(s ? "Doppelergebnisse" : "Einzelergebnisse", 6, y + 4.6f, 132, y + 27.4f, 0, 0.21f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, UI_NAVY, 0, 1.4f, 0 });
        }
    } else if (k == UI_REMATCH) {
        ui_sheet(2, 1, 120, 77, 5, 0.62f);
        ui_pill(1.6f, 90.4f, 153, 20, 0x3A5284, 0x1A2A4C, UI_NAVY); ui_pill(1.6f, 111.6f, 153, 20, 0xFFB05A, 0xEE7A1E, UI_NAVY);
        static const char *const t[3] = { "Charakter qndern", "Revanche", "Keine Revanche" };
        static const uint8_t w[3] = { 102, 60, 97 };
        for (int i = 0; i < 3; i++) ui_text(t[i], 9, 138.f + 17 * i, 135, 17, 75.5f, 142.2f + 17 * i, w[i] + 2.f, 1, 9.0f, 1.8f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, UI_NAVY, 0, 0.8f, 0 });
        ui_sheet(205, 185.4f, 44, 67.2f, 8, 1);
    } else if (k == UI_FINAL) {
        static const char *const t[6] = { "Dominanz", "Untergang", "Sieg", "Niederlage", "Knp. Sieg", "Knp. Ndrl." };
        static const float r[6][4] = { { 8, 13, 119, 49 }, { 137, 11, 244, 54 }, { 26, 66, 103, 110 }, { 135, 65, 247, 109 }, { 7, 123, 124, 165 }, { 131, 121, 251, 165 } };
        static const uint32_t c[6][2] = { { 0xFFF1A0, 0xFF8A1E }, { 0xD8DCF2, 0x7078A8 }, { 0xFFF9C0, 0xFFC21E }, { 0xBFE6FF, 0x3E8BD6 }, { 0xFFF6DC, 0xE0B060 }, { 0xD6F4FF, 0x62B4E4 } };
        for (int i = 0; i < 6; i++) ui_fit(t[i], r[i][0], r[i][1], r[i][2], r[i][3], 1, 0.23f, &(UiPen){ c[i][0], c[i][1], UI_NAVY, 0xFFFFFF, 2.0f, 1.2f });
    } else if (k == UI_ENDING) {
        ui_bow = 13;
        ui_text("Spiel, Satz und Sieg!", 0, 0, 256, 48, 127, 8.6f, 208, 1, 15.6f, 3.7f, &(UiPen){ 0xF4FFD0, 0x7FD02A, UI_NAVY, 0xFFFFFF, 1.8f, 1.0f });
        ui_bow = 0;
        static const UiPen red = { 0xFFFFFF, 0xFF8A90, 0x5A0E1E, 0xFFFFFF, 1.3f, 0.7f };
        ui_fit("Gesamtwertung", 2, 78, 73, 100, 0, 0.21f, &red);
        for (int i = 0; i < 10; i++) { char t[2] = { (char)('0' + i), 0 }; ui_text(t, 1.f + 18 * i, 102, 18, 23, 10.2f + 18 * i, 106.6f, 17, 1, 12.6f, 3.0f, &red); }
        ui_fit("P.", 182, 108, 200, 125, 0, 0.22f, &red);
    } else if (k == UI_REPLAY) {
        ui_fit("Wiederholung", 5, 2, 112, 24, 0, 0.22f, &ui_gold);
        for (int i = 0; i < 10; i++) { char t[2] = { (char)('0' + i), 0 }; ui_text(t, 0.5f + 12.1f * i, 27, 12, 19, 6.6f + 12.1f * i, 31.2f, 11.4f, 1, 10.6f, 2.5f, &(UiPen){ 0xFFFFFF, 0xFFFFFF, UI_NAVY, 0, 1.2f, 0 }); }
        ui_fit("Dauer", 31, 47, 72, 61, 0, 0.2f, &ui_white); ui_fit("Restzeit", 77, 47, 106, 61, 0, 0.2f, &ui_white); ui_fit("Sek.", 110, 47, 128, 61, 0, 0.2f, &ui_white);
    } else if (k >= UI_CALL) {
        const UiCall *c = &ui_calls[k - UI_CALL];
        static const UiPen glow = { 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 0xFFFFFF, 2.0f, 1.0f };
        UiPen p = { c->top, c->low, UI_NAVY, 0xFFFFFF, c->w > 180 ? 1.5f : 1.9f, c->w > 180 ? 0.8f : 1.0f };
        ui_slant = c->slant; ui_alt[0] = c->top2; ui_alt[1] = c->low2;
        ui_fit(c->t, c->x0, c->y0, c->x1, c->y1, 1, 0.24f, c->top ? &p : &glow);
        ui_slant = 0;
    }
}
