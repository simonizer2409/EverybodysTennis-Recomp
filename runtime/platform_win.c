// Win32 window, presentation, in-game settings menu and input (keyboard + XInput).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include "hle.h"
#include "log.h"
#include "settings.h"
#include "versus.h"
#include "pad.h"

static HWND g_hwnd;
static uint32_t *g_pixels;    // composed picture, g_pw x g_ph (0x00RRGGBB)
static int g_pw = 480, g_ph = 272;
static int g_closed;
static int g_fps_shown;
void platform_script_tick(void);

// short notices in the picture's corner (e.g. player 2's locker), next to the frame rate
static wchar_t g_notice[64];
static volatile DWORD g_notice_until;
void platform_notice(const char *utf8) {
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, g_notice, 64);
    g_notice_until = GetTickCount() + 2500;
}
static void overlay_text(wchar_t *s, int n) {
    s[0] = 0;
    int notice = g_notice[0] && (LONG)(g_notice_until - GetTickCount()) > 0;
    if (g_cfg.show_fps && notice) swprintf(s, n, L"%d fps   %ls", g_fps_shown, g_notice);
    else if (g_cfg.show_fps) swprintf(s, n, L"%d fps", g_fps_shown);
    else if (notice) swprintf(s, n, L"%ls", g_notice);
}

static const uint32_t g_btn_mask[PB_COUNT] = { 0x10, 0x40, 0x80, 0x20, 0x4000, 0x2000, 0x8000, 0x1000, 0x100, 0x200, 0x8, 0x1 };
static const wchar_t *g_btn_name[2][PB_COUNT] = {
    { L"Hoch", L"Runter", L"Links", L"Rechts", L"Kreuz ✕", L"Kreis ○", L"Quadrat □", L"Dreieck △", L"L", L"R", L"Start", L"Select" },
    { L"Up", L"Down", L"Left", L"Right", L"Cross ✕", L"Circle ○", L"Square □", L"Triangle △", L"L", L"R", L"Start", L"Select" } };
static const int g_key_default[PB_COUNT][2] = {
    { VK_UP, 'W' }, { VK_DOWN, 'S' }, { VK_LEFT, 'A' }, { VK_RIGHT, 'D' }, { 'K', VK_SPACE }, { 'L', 0 },
    { 'J', 0 }, { 'I', 0 }, { 'Q', 0 }, { 'E', 0 }, { VK_RETURN, 0 }, { VK_BACK, VK_SHIFT },
};
static const char *g_btn_ini[PB_COUNT] = { "up", "down", "left", "right", "cross", "circle", "square", "triangle", "l", "r", "start", "select" };

// ---------------------------------------------------------------- settings

Settings g_cfg;
static char g_ini[MAX_PATH];
// game languages by PSP language id (the European disc has English, French, Spanish, German and Italian)
static const char *g_lang_code[6] = { "auto", "en", "fr", "es", "de", "it" };
static const wchar_t *g_lang_name[6] = { L"", L"English", L"Français", L"Español", L"Deutsch", L"Italiano" };
static int g_game_lang_started = -1;  // the language the game was started with (it reads it once)

int settings_game_language(void) {
    int l = g_cfg.game_lang;
    if (!l) {  // automatic: the Windows display language if the game has it, otherwise English
        switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
        case LANG_FRENCH: l = 2; break;
        case LANG_SPANISH: l = 3; break;
        case LANG_GERMAN: l = 4; break;
        case LANG_ITALIAN: l = 5; break;
        default: l = 1; break;
        }
    }
    if (g_game_lang_started < 0) g_game_lang_started = g_cfg.game_lang;
    return l;
}

static int clampv(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// picture format (g_cfg.aspect): width / height of the shown picture; the camera is widened to match
static double aspect_ratio(void) {
    static const double r[4] = { 480.0 / 272.0, 16.0 / 10.0, 3.0 / 2.0, 4.0 / 3.0 };
    return r[g_cfg.aspect & 3];
}
static void aspect_apply(void) { g_aspect_k = g_cfg.aspect ? (float)((480.0 / 272.0) / aspect_ratio()) : 1.0f; }
static int window_h(int scale) { return (int)(480 * scale / aspect_ratio() + 0.5); }

void settings_load(void) {
    snprintf(g_ini, sizeof(g_ini), "%s\\tennis.ini", io_root());
    g_cfg.renderer = GetPrivateProfileIntA("video", "renderer", 1, g_ini) != 0;
    g_cfg.res = clampv((int)GetPrivateProfileIntA("video", "resolution", 1, g_ini), 1, 8);
    g_cfg.scale = clampv((int)GetPrivateProfileIntA("video", "scale", 2, g_ini), 1, 6);
    g_cfg.fullscreen = GetPrivateProfileIntA("video", "fullscreen", 0, g_ini) != 0;
    g_cfg.filter = clampv((int)GetPrivateProfileIntA("video", "filter", 1, g_ini), 0, 1);
    g_cfg.scaling = clampv((int)GetPrivateProfileIntA("video", "scaling", 0, g_ini), 0, 2);
    g_cfg.show_fps = GetPrivateProfileIntA("video", "showfps", 0, g_ini) != 0;
    g_cfg.aspect = clampv((int)GetPrivateProfileIntA("video", "aspect", 0, g_ini), 0, 3);
    aspect_apply();
    g_cfg.versus = clampv((int)GetPrivateProfileIntA("multiplayer", "versus", 0, g_ini), 0, 2);
    // languages: [general] ui_language = de / en (default: the Windows display language),
    // game_language = auto / en / fr / es / de / it
    char lang[16];
    GetPrivateProfileStringA("general", "ui_language", "", lang, sizeof(lang), g_ini);
    if (!_stricmp(lang, "de")) g_cfg.ui_lang = 0;
    else if (!_stricmp(lang, "en")) g_cfg.ui_lang = 1;
    else g_cfg.ui_lang = PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_GERMAN ? 0 : 1;
    GetPrivateProfileStringA("general", "game_language", "auto", lang, sizeof(lang), g_ini);
    g_cfg.game_lang = 0;
    for (int i = 1; i <= 5; i++) if (!_stricmp(lang, g_lang_code[i])) g_cfg.game_lang = i;
    g_cfg.vol_master = clampv((int)GetPrivateProfileIntA("audio", "volume", 100, g_ini), 0, 200);
    g_cfg.vol_music = clampv((int)GetPrivateProfileIntA("audio", "music", 100, g_ini), 0, 200);
    g_cfg.vol_sfx = clampv((int)GetPrivateProfileIntA("audio", "effects", 100, g_ini), 0, 200);
    for (int b = 0; b < PB_COUNT; b++) {
        char v[32];
        g_cfg.keys[b][0] = g_key_default[b][0];
        g_cfg.keys[b][1] = g_key_default[b][1];
        if (GetPrivateProfileStringA("keys", g_btn_ini[b], "", v, sizeof(v), g_ini) > 0) {
            int k1 = 0, k2 = 0;
            if (sscanf(v, "%d,%d", &k1, &k2) >= 1) { g_cfg.keys[b][0] = k1; g_cfg.keys[b][1] = k2; }
        }
    }
}

static void wr_int(const char *sec, const char *key, int v) {
    char s[16];
    snprintf(s, sizeof(s), "%d", v);
    WritePrivateProfileStringA(sec, key, s, g_ini);
}

void settings_save(void) {
    wr_int("video", "renderer", g_cfg.renderer);
    wr_int("video", "resolution", g_cfg.res);
    wr_int("video", "scale", g_cfg.scale);
    wr_int("video", "fullscreen", g_cfg.fullscreen);
    wr_int("video", "filter", g_cfg.filter);
    wr_int("video", "scaling", g_cfg.scaling);
    wr_int("video", "showfps", g_cfg.show_fps);
    wr_int("video", "aspect", g_cfg.aspect);
    wr_int("multiplayer", "versus", g_cfg.versus);
    WritePrivateProfileStringA("general", "ui_language", g_cfg.ui_lang ? "en" : "de", g_ini);
    WritePrivateProfileStringA("general", "game_language", g_lang_code[g_cfg.game_lang], g_ini);
    wr_int("audio", "volume", g_cfg.vol_master);
    wr_int("audio", "music", g_cfg.vol_music);
    wr_int("audio", "effects", g_cfg.vol_sfx);
    for (int b = 0; b < PB_COUNT; b++) {
        char s[32];
        snprintf(s, sizeof(s), "%d,%d", g_cfg.keys[b][0], g_cfg.keys[b][1]);
        WritePrivateProfileStringA("keys", g_btn_ini[b], s, g_ini);
    }
}

// ---------------------------------------------------------------- window

static int g_fullscreen;
static WINDOWPLACEMENT g_wp = { sizeof(WINDOWPLACEMENT) };

static void set_fullscreen(int on) {
    if (on == g_fullscreen) return;
    DWORD style = (DWORD)GetWindowLongA(g_hwnd, GWL_STYLE);
    if (on) {
        MONITORINFO mi = { sizeof(mi) };
        if (GetWindowPlacement(g_hwnd, &g_wp) && GetMonitorInfoA(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongA(g_hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(g_hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
        ShowCursor(FALSE);
    } else {
        SetWindowLongA(g_hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(g_hwnd, &g_wp);
        SetWindowPos(g_hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        ShowCursor(TRUE);
    }
    g_fullscreen = on;
    g_cfg.fullscreen = on;
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void apply_window_size(void) {
    if (g_fullscreen) return;
    RECT r = { 0, 0, 480 * g_cfg.scale, window_h(g_cfg.scale) };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    SetWindowPos(g_hwnd, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
}

static void update_title(void) {
    wchar_t t[160];
    swprintf(t, 160, L"Everybody's Tennis (Recomp) - %d fps%ls", g_fps_shown,
             g_fullscreen ? L"" : TR(L"  [Esc: Menü, F11: Vollbild]", L"  [Esc: menu, F11: fullscreen]"));
    SetWindowTextW(g_hwnd, t);
}

// ---------------------------------------------------------------- menu

enum { MI_RESUME, MI_VERSUS, MI_RENDERER, MI_RES, MI_FILTER, MI_SCALING, MI_ASPECT, MI_SIZE, MI_FULL, MI_FPS, MI_VOL, MI_MUSIC, MI_SFX,
       MI_LANG, MI_GAMELANG, MI_KEYS, MI_QUIT, MI_COUNT };
static int g_menu_open, g_menu_sel, g_menu_page;  // page 0 main, 1 keys
static int g_capture = -1;                         // key page: button waiting for a key press
static int g_input_block;                          // after closing: ignore input until everything is released

static void key_label(int vk, wchar_t *out, int n) {
    if (!vk) { wcsncpy(out, L"–", n); return; }
    switch (vk) {
    case VK_UP: wcsncpy(out, TR(L"Pfeil hoch", L"Arrow up"), n); return;
    case VK_DOWN: wcsncpy(out, TR(L"Pfeil runter", L"Arrow down"), n); return;
    case VK_LEFT: wcsncpy(out, TR(L"Pfeil links", L"Arrow left"), n); return;
    case VK_RIGHT: wcsncpy(out, TR(L"Pfeil rechts", L"Arrow right"), n); return;
    }
    LONG sc = (LONG)MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC) << 16;
    if (vk == VK_INSERT || vk == VK_DELETE || vk == VK_HOME || vk == VK_END || vk == VK_PRIOR || vk == VK_NEXT) sc |= 1 << 24;
    if (!GetKeyNameTextW(sc, out, n)) swprintf(out, n, TR(L"Taste %d", L"Key %d"), vk);
}

static void item_text(int i, wchar_t *l, wchar_t *v, int n) {
    const wchar_t *on = TR(L"An", L"On"), *off = TR(L"Aus", L"Off");
    v[0] = 0;
    switch (i) {
    case MI_RESUME: wcsncpy(l, TR(L"Weiterspielen", L"Resume"), n); break;
    case MI_VERSUS: {
        const wchar_t *modes[] = { off, TR(L"Als Gegner", L"As opponent"), TR(L"Doppel: als Partner", L"Doubles: as partner") };
        wcsncpy(l, TR(L"Spieler 2 im Freien Spiel", L"Player 2 in Free Play"), n);
        swprintf(v, n, L"%ls%ls", modes[g_cfg.versus], versus_active() ? TR(L" – spielt gerade", L" – playing now") : L"");
        break;
    }
    case MI_RENDERER:
        wcsncpy(l, L"Renderer", n);
        swprintf(v, n, L"%ls%ls", g_cfg.renderer ? TR(L"Grafikkarte (Direct3D 11)", L"Graphics card (Direct3D 11)") : L"Software",
                 g_cfg.renderer != g_gpu ? TR(L" – nach Neustart", L" – after restart") : L"");
        break;
    case MI_RES: {
        static const wchar_t *name[9] = { L"", L", PSP", L"", L"", L", Full HD", L", WQHD", L"", L"", L", 4K" };
        int r = g_cfg.res > render_max_resolution() ? render_max_resolution() : g_cfg.res;
        wcsncpy(l, TR(L"Interne Auflösung", L"Internal resolution"), n);
        swprintf(v, n, L"%dx  (%d×%d%ls)%ls", r, 480 * r, 272 * r, name[r],
                 g_cfg.res > r ? TR(L" – mehr nur mit Grafikkarte", L" – more only with the graphics card") : L"");
        break;
    }
    case MI_FILTER:
        wcsncpy(l, TR(L"Bildfilter", L"Picture filter"), n);
        wcsncpy(v, g_cfg.filter ? TR(L"Weich", L"Smooth") : TR(L"Scharf", L"Sharp"), n);
        break;
    case MI_SCALING: {
        const wchar_t *scal[] = { TR(L"Seitenrichtig", L"Keep aspect"), TR(L"Ganzzahlig", L"Integer steps"), TR(L"Gestreckt", L"Stretched") };
        wcsncpy(l, TR(L"Skalierung", L"Scaling"), n);
        wcsncpy(v, scal[g_cfg.scaling], n);
        break;
    }
    case MI_ASPECT: {
        const wchar_t *more = TR(L"mehr Bild in der Höhe", L"more picture at the top and bottom");
        wcsncpy(l, TR(L"Bildformat", L"Picture format"), n);
        if (!g_cfg.aspect) wcsncpy(v, L"16:9 (Original)", n);
        else swprintf(v, n, L"%ls (%ls)", (const wchar_t *[]){ L"", L"16:10", L"3:2", L"4:3" }[g_cfg.aspect & 3], more);
        break;
    }
    case MI_SIZE:
        wcsncpy(l, TR(L"Fenstergröße", L"Window size"), n);
        swprintf(v, n, L"%dx  (%d×%d)", g_cfg.scale, 480 * g_cfg.scale, window_h(g_cfg.scale));
        break;
    case MI_FULL: wcsncpy(l, TR(L"Vollbild", L"Fullscreen"), n); wcsncpy(v, g_fullscreen ? on : off, n); break;
    case MI_FPS: wcsncpy(l, TR(L"Bildrate anzeigen", L"Show frame rate"), n); wcsncpy(v, g_cfg.show_fps ? on : off, n); break;
    case MI_VOL: wcsncpy(l, TR(L"Gesamtlautstärke", L"Master volume"), n); swprintf(v, n, L"%d %%", g_cfg.vol_master); break;
    case MI_MUSIC: wcsncpy(l, TR(L"Musik und Sprache", L"Music and voices"), n); swprintf(v, n, L"%d %%", g_cfg.vol_music); break;
    case MI_SFX: wcsncpy(l, TR(L"Effekte", L"Sound effects"), n); swprintf(v, n, L"%d %%", g_cfg.vol_sfx); break;
    case MI_LANG: wcsncpy(l, TR(L"Menüsprache", L"Menu language"), n); wcsncpy(v, g_cfg.ui_lang ? L"English" : L"Deutsch", n); break;
    case MI_GAMELANG:
        wcsncpy(l, TR(L"Spielsprache", L"Game language"), n);
        if (g_cfg.game_lang) wcsncpy(v, g_lang_name[g_cfg.game_lang], n);
        else swprintf(v, n, TR(L"Automatisch (%ls)", L"Automatic (%ls)"), g_lang_name[settings_game_language()]);
        if (g_game_lang_started >= 0 && g_cfg.game_lang != g_game_lang_started)
            wcsncat(v, TR(L" – nach Neustart", L" – after restart"), n - wcslen(v) - 1);
        break;
    case MI_KEYS: wcsncpy(l, TR(L"Tastenbelegung …", L"Key bindings …"), n); break;
    case MI_QUIT: wcsncpy(l, TR(L"Spiel beenden", L"Quit game"), n); break;
    }
}

static int menu_count(void) { return g_menu_page == 0 ? MI_COUNT : PB_COUNT + 2; }

static uint32_t g_disp_fb, g_disp_stride, g_disp_fmt;  // last displayed PSP framebuffer
static int g_force_present;
static void ensure_pixels(void) { if (!g_pixels) g_pixels = malloc((size_t)480 * 8 * 272 * 8 * 4); }  // up to 8x

static void menu_open(void) {
    if (g_menu_open) return;
    g_menu_open = 1; g_menu_sel = 0; g_menu_page = 0; g_capture = -1;
    if (g_gpu && g_disp_fb) {  // the menu is drawn by GDI over a still of the GPU picture
        ensure_pixels();
        int n = gpu_read_display(g_disp_fb, (int)g_disp_stride, (int)g_disp_fmt, g_pixels);
        if (n) { g_pw = 480 * n; g_ph = 272 * n; }
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}
static void menu_close(void) {
    g_menu_open = 0;
    g_capture = -1;
    g_input_block = 1;
    g_force_present = 1;
    settings_save();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

// dir: -1 left, +1 right, 0 confirm
static void menu_change(int dir) {
    if (g_menu_page == 1) {
        if (dir) return;
        if (g_menu_sel < PB_COUNT) g_capture = g_menu_sel;
        else if (g_menu_sel == PB_COUNT) memcpy(g_cfg.keys, g_key_default, sizeof(g_cfg.keys));
        else { g_menu_page = 0; g_menu_sel = MI_KEYS; }
        return;
    }
    int step = dir ? dir : 1;
    switch (g_menu_sel) {
    case MI_RESUME: if (!dir) menu_close(); break;
    case MI_VERSUS: g_cfg.versus = (g_cfg.versus + 3 + step) % 3; break;
    case MI_RENDERER: g_cfg.renderer = !g_cfg.renderer; break;
    case MI_RES:
        g_cfg.res = dir ? clampv(g_cfg.res + dir, 1, render_max_resolution()) : (g_cfg.res % render_max_resolution()) + 1;
        render_set_resolution(g_cfg.res);
        break;
    case MI_FILTER: g_cfg.filter = !g_cfg.filter; break;
    case MI_SCALING: g_cfg.scaling = (g_cfg.scaling + 3 + step) % 3; break;
    case MI_ASPECT: g_cfg.aspect = (g_cfg.aspect + 4 + step) % 4; aspect_apply(); apply_window_size(); break;
    case MI_SIZE:
        g_cfg.scale = dir ? clampv(g_cfg.scale + dir, 1, 6) : (g_cfg.scale % 6) + 1;
        apply_window_size();
        break;
    case MI_FULL: set_fullscreen(!g_fullscreen); break;
    case MI_FPS: g_cfg.show_fps = !g_cfg.show_fps; break;
    case MI_VOL: g_cfg.vol_master = clampv(g_cfg.vol_master + step * 10, 0, 200); break;
    case MI_MUSIC: g_cfg.vol_music = clampv(g_cfg.vol_music + step * 10, 0, 200); break;
    case MI_SFX: g_cfg.vol_sfx = clampv(g_cfg.vol_sfx + step * 10, 0, 200); break;
    case MI_LANG: g_cfg.ui_lang = !g_cfg.ui_lang; update_title(); break;
    case MI_GAMELANG: g_cfg.game_lang = (g_cfg.game_lang + 6 + step) % 6; break;
    case MI_KEYS: if (!dir) { g_menu_page = 1; g_menu_sel = 0; } break;
    case MI_QUIT: if (!dir) g_closed = 1; break;
    }
}

static void menu_back(void) {
    if (g_capture >= 0) g_capture = -1;
    else if (g_menu_page == 1) { g_menu_page = 0; g_menu_sel = MI_KEYS; }
    else menu_close();
}

static void menu_nav(int d) {
    int n = menu_count();
    g_menu_sel = (g_menu_sel + n + d) % n;
}

static void menu_key(int vk) {
    if (g_capture >= 0) {
        if (vk == VK_ESCAPE) { g_capture = -1; }
        else {
            // a key belongs to one button only
            for (int b = 0; b < PB_COUNT; b++)
                for (int k = 0; k < 2; k++)
                    if (g_cfg.keys[b][k] == vk) g_cfg.keys[b][k] = 0;
            g_cfg.keys[g_capture][0] = vk;
            g_cfg.keys[g_capture][1] = 0;
            g_capture = -1;
        }
    } else switch (vk) {
        case VK_UP: menu_nav(-1); break;
        case VK_DOWN: menu_nav(1); break;
        case VK_LEFT: menu_change(-1); break;
        case VK_RIGHT: menu_change(1); break;
        case VK_RETURN: case VK_SPACE: case 'K': menu_change(0); break;
        case VK_ESCAPE: case VK_F1: case VK_BACK: menu_back(); break;
        default: break;
        }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void draw_menu(HDC dc, int cw, int ch) {
    // darken the frozen game picture
    HDC sh = CreateCompatibleDC(dc);
    BITMAPINFO bi = { 0 };
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = 1; bi.bmiHeader.biHeight = 1; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
    void *bits;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    *(uint32_t *)bits = 0;
    HGDIOBJ old = SelectObject(sh, bm);
    BLENDFUNCTION bf = { AC_SRC_OVER, 0, 170, 0 };
    AlphaBlend(dc, 0, 0, cw, ch, sh, 0, 0, 1, 1, bf);
    SelectObject(sh, old);
    DeleteObject(bm);
    DeleteDC(sh);

    int n = menu_count();
    int lh = ch / (n + 6);
    if (lh > 46) lh = 46;
    if (lh < 14) lh = 14;
    HFONT f = CreateFontW(-lh * 7 / 10, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    HFONT fb = CreateFontW(-lh * 9 / 10, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    SetBkMode(dc, TRANSPARENT);
    int pw = lh * 20;
    if (pw > cw - 20) pw = cw - 20;
    int px = (cw - pw) / 2, py = (ch - lh * (n + 3)) / 2;
    HGDIOBJ of = SelectObject(dc, fb);
    SetTextColor(dc, RGB(255, 255, 255));
    RECT r = { px, py, px + pw, py + lh * 3 / 2 };
    DrawTextW(dc, g_menu_page == 0 ? TR(L"Einstellungen", L"Settings") : TR(L"Tastenbelegung", L"Key bindings"), -1, &r,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, f);
    py += lh * 2;
    HBRUSH hl = CreateSolidBrush(RGB(0, 103, 192));
    for (int i = 0; i < n; i++) {
        wchar_t l[96], v[96];
        if (g_menu_page == 0) item_text(i, l, v, 96);
        else if (i < PB_COUNT) {
            wchar_t a[40], b[40];
            wcsncpy(l, g_btn_name[g_cfg.ui_lang][i], 96);
            if (g_capture == i) wcsncpy(v, TR(L"Taste drücken … (Esc: abbrechen)", L"Press a key … (Esc: cancel)"), 96);
            else {
                key_label(g_cfg.keys[i][0], a, 40);
                key_label(g_cfg.keys[i][1], b, 40);
                if (g_cfg.keys[i][1]) swprintf(v, 96, L"%ls / %ls", a, b); else wcsncpy(v, a, 96);
            }
        } else if (i == PB_COUNT) { wcsncpy(l, TR(L"Standard wiederherstellen", L"Restore defaults"), 96); v[0] = 0; }
        else { wcsncpy(l, TR(L"Zurück", L"Back"), 96); v[0] = 0; }
        RECT row = { px, py + i * lh, px + pw, py + (i + 1) * lh };
        if (i == g_menu_sel) {
            RECT b = row;
            b.left -= lh / 3; b.right += lh / 3;
            FillRect(dc, &b, hl);
        }
        SetTextColor(dc, RGB(255, 255, 255));
        DrawTextW(dc, l, -1, &row, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        if (v[0]) {
            SetTextColor(dc, i == g_menu_sel ? RGB(255, 255, 255) : RGB(190, 200, 215));
            wchar_t vv[110];
            if (g_menu_page == 0 && i == g_menu_sel && i != MI_RESUME && i != MI_KEYS && i != MI_QUIT) swprintf(vv, 110, L"‹  %ls  ›", v);
            else wcsncpy(vv, v, 110);
            DrawTextW(dc, vv, -1, &row, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
        }
    }
    SetTextColor(dc, RGB(150, 160, 175));
    RECT hint = { px, py + n * lh + lh / 3, px + pw, py + (n + 1) * lh + lh / 3 };
    SelectObject(dc, f);
    DrawTextW(dc, g_menu_page == 0 ? TR(L"←→ ändern · Enter/A wählen · Esc/B zurück", L"←→ change · Enter/A select · Esc/B back")
                                   : TR(L"Enter/A neu belegen · Esc/B zurück", L"Enter/A rebind · Esc/B back"), -1, &hint,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc, of);
    DeleteObject(hl);
    DeleteObject(f);
    DeleteObject(fb);
}

// ---------------------------------------------------------------- painting

static void picture_rect(int cw, int ch, RECT *o) {
    int w2 = cw, h2 = ch, bw = 480;
    double ar = aspect_ratio();  // the picture format (16:9 = the PSP's 480:272)
    if (g_cfg.scaling != 2) {
        w2 = cw; h2 = (int)(cw / ar + 0.5);
        if (h2 > ch) { h2 = ch; w2 = (int)(ch * ar + 0.5); }
        if (g_cfg.scaling == 1 && g_cfg.aspect == 0) {  // whole multiples: only in the PSP's own format
            int k = cw / bw < ch / 272 ? cw / bw : ch / 272;
            if (k >= 1) { w2 = bw * k; h2 = 272 * k; }
        }
    }
    o->left = (cw - w2) / 2; o->top = (ch - h2) / 2; o->right = o->left + w2; o->bottom = o->top + h2;
}

static void paint(HDC wdc) {
    RECT rc;
    GetClientRect(g_hwnd, &rc);
    int cw = rc.right, ch = rc.bottom;
    if (cw <= 0 || ch <= 0) return;
    if (g_gpu && !g_menu_open) {  // the GPU draws the picture; just show the last frame again
        if (g_disp_fb) {
            RECT p;
            picture_rect(cw, ch, &p);
            gpu_resize(cw, ch);
            gpu_present(g_disp_fb, (int)g_disp_stride, (int)g_disp_fmt, p.left, p.top, p.right - p.left, p.bottom - p.top, g_cfg.filter);
        }
        return;
    }
    static HDC mdc;
    static HBITMAP mbm;
    static uint32_t *mbits;
    static int mw, mh;
    if (!mdc) mdc = CreateCompatibleDC(wdc);
    if (cw != mw || ch != mh) {
        if (mbm) DeleteObject(mbm);
        BITMAPINFO mi = { 0 };
        mi.bmiHeader.biSize = sizeof(mi.bmiHeader);
        mi.bmiHeader.biWidth = cw; mi.bmiHeader.biHeight = -ch; mi.bmiHeader.biPlanes = 1; mi.bmiHeader.biBitCount = 32;
        mbm = CreateDIBSection(wdc, &mi, DIB_RGB_COLORS, (void **)&mbits, NULL, 0);
        SelectObject(mdc, mbm);
        mw = cw; mh = ch;
    }
    FillRect(mdc, &rc, (HBRUSH)GetStockObject(BLACK_BRUSH));
    RECT p;
    picture_rect(cw, ch, &p);
    BITMAPINFO bi = { 0 };
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = g_pw;
    bi.bmiHeader.biHeight = -g_ph;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    int w2 = p.right - p.left, h2 = p.bottom - p.top;
    // exact size or "sharp": plain copy; "smooth": area filter (also anti-aliases a larger render)
    SetStretchBltMode(mdc, (g_cfg.filter && (w2 != g_pw || h2 != g_ph)) ? HALFTONE : COLORONCOLOR);
    SetBrushOrgEx(mdc, 0, 0, NULL);
    if (g_pixels) StretchDIBits(mdc, p.left, p.top, w2, h2, 0, 0, g_pw, g_ph, g_pixels, &bi, DIB_RGB_COLORS, SRCCOPY);

    wchar_t s[96];
    overlay_text(s, 96);
    if (s[0] && !g_menu_open) {
        int fh = ch / 30 < 14 ? 14 : ch / 30;
        HFONT f = CreateFontW(-fh, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        HGDIOBJ of = SelectObject(mdc, f);
        SetBkMode(mdc, TRANSPARENT);
        RECT r = { p.left + fh / 2 + 1, p.top + fh / 3 + 1, p.left + fh * 24, p.top + fh * 2 };
        SetTextColor(mdc, RGB(0, 0, 0));
        DrawTextW(mdc, s, -1, &r, DT_LEFT | DT_TOP | DT_SINGLELINE);
        OffsetRect(&r, -1, -1);
        SetTextColor(mdc, RGB(255, 255, 80));
        DrawTextW(mdc, s, -1, &r, DT_LEFT | DT_TOP | DT_SINGLELINE);
        SelectObject(mdc, of);
        DeleteObject(f);
    }
    if (g_menu_open) draw_menu(mdc, cw, ch);
    if (g_gpu) {
        GdiFlush();
        gpu_resize(cw, ch);
        gpu_present_image(mbits, cw, ch);
    } else BitBlt(wdc, 0, 0, cw, ch, mdc, 0, 0, SRCCOPY);
    // test runs (--shots): keep a picture of the window with the menu, one per menu page/selection
    extern int g_shot_every;
    static int last_shot_key = -1, menu_shots;
    int shot_key = g_menu_open ? g_menu_page * 100 + g_menu_sel + (g_capture >= 0 ? 1000 : 0) : -1;
    if (g_shot_every && g_menu_open && shot_key != last_shot_key && menu_shots < 40) {
        BITMAPINFO bi2 = { 0 };
        bi2.bmiHeader.biSize = sizeof(bi2.bmiHeader);
        bi2.bmiHeader.biWidth = cw; bi2.bmiHeader.biHeight = -ch; bi2.bmiHeader.biPlanes = 1; bi2.bmiHeader.biBitCount = 32;
        void *buf = NULL;
        HDC tdc = CreateCompatibleDC(mdc);
        HBITMAP dib = CreateDIBSection(mdc, &bi2, DIB_RGB_COLORS, &buf, NULL, 0);
        HGDIOBJ oldt = SelectObject(tdc, dib);
        BitBlt(tdc, 0, 0, cw, ch, mdc, 0, 0, SRCCOPY);
        GdiFlush();
        if (buf) {
            char path[MAX_PATH];
            snprintf(path, sizeof(path), "%s\\shots\\menu_%02d.bmp", io_root(), menu_shots++);
            FILE *f = fopen(path, "wb");
            if (f) {
                BITMAPFILEHEADER fh = { 0 };
                fh.bfType = 0x4D42;
                fh.bfOffBits = sizeof(fh) + sizeof(BITMAPINFOHEADER);
                fh.bfSize = fh.bfOffBits + (DWORD)cw * ch * 4;
                fwrite(&fh, sizeof(fh), 1, f);
                fwrite(&bi2.bmiHeader, sizeof(BITMAPINFOHEADER), 1, f);
                fwrite(buf, (size_t)cw * ch * 4, 1, f);
                fclose(f);
            }
        }
        SelectObject(tdc, oldt);
        DeleteObject(dib);
        DeleteDC(tdc);
        last_shot_key = shot_key;
    }
}

static LRESULT CALLBACK wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CLOSE: g_closed = 1; return 0;
    case WM_ERASEBKGND: return 1;
    case WM_SIZE:
        if (g_gpu) { gpu_resize(LOWORD(l), HIWORD(l)); InvalidateRect(h, NULL, FALSE); }
        break;
    case WM_SYSKEYDOWN:
        if (w == VK_RETURN && (l & (1 << 29))) { set_fullscreen(!g_fullscreen); return 0; }  // Alt+Enter
        break;
    case WM_KEYDOWN:
        if (w == VK_F11) { set_fullscreen(!g_fullscreen); return 0; }
        if (g_menu_open) { menu_key((int)w); return 0; }
        if ((w == VK_ESCAPE || w == VK_F1) ) { menu_open(); return 0; }
        break;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        paint(dc);
        EndPaint(h, &ps);
        return 0;
    }
    }
    return DefWindowProcA(h, m, w, l);
}

void platform_init(void) {
    settings_load();
    WNDCLASSA wc = { 0 };
    wc.lpfnWndProc = wndproc;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(1));  // added by the setup (the game's own icon)
    wc.lpszClassName = "EverybodysTennisRecomp";
    RegisterClassA(&wc);
    RECT r = { 0, 0, 480 * g_cfg.scale, window_h(g_cfg.scale) };
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    g_hwnd = CreateWindowA(wc.lpszClassName, "Everybody's Tennis (Recomp)", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                           CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, NULL, NULL, wc.hInstance, NULL);
    if (g_cfg.renderer && !render_gpu_init(g_hwnd)) log_msg("renderer: falling back to the software renderer");
    if (!g_gpu) log_msg("renderer: software");
    render_set_resolution(g_cfg.res);
    if (g_cfg.fullscreen) set_fullscreen(1);
    pad_init();
}

static uint32_t pad_buttons(void) {
    PadState ps;
    return pad_read(0, &ps) ? ps.buttons : 0;
}

// While the menu is open the game is paused: the scheduler stays here and the guest clock stops.
static void menu_loop(void) {
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    g_paused = 1;
    uint32_t prev = pad_buttons();
    DWORD rep_at = 0;
    int rep_dir = 0;
    while (g_menu_open && !g_closed) {
        MSG msg;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        uint32_t b = pad_buttons(), down = b & ~prev;
        prev = b;
        if (g_capture < 0) {
            if (down & 0x10) { menu_key(VK_UP); rep_dir = -1; rep_at = GetTickCount() + 400; }
            if (down & 0x40) { menu_key(VK_DOWN); rep_dir = 1; rep_at = GetTickCount() + 400; }
            if (down & 0x80) menu_key(VK_LEFT);
            if (down & 0x20) menu_key(VK_RIGHT);
            if (down & 0x4000) menu_key(VK_RETURN);
            if (down & (0x2000 | 0x1)) menu_key(VK_ESCAPE);
            if (down & 0x8) menu_close();
            if (!(b & 0x50)) rep_dir = 0;
            else if (rep_dir && GetTickCount() >= rep_at) { menu_key(rep_dir < 0 ? VK_UP : VK_DOWN); rep_at = GetTickCount() + 90; }
        }
        platform_script_tick();
        Sleep(15);
    }
    g_paused = 0;
    QueryPerformanceCounter(&t1);
    kernel_add_pause((uint64_t)((t1.QuadPart - t0.QuadPart) * 1000000ull / (uint64_t)f.QuadPart));
}

int platform_pump(void) {
    MSG msg;
    while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    platform_script_tick();
    if (g_menu_open && !g_closed) menu_loop();
    return !g_closed;
}

int g_shot_every = 0;  // --shots N: write a BMP every N presented frames (debugging)
static int g_present_count;

static void write_bmp(const char *path) {
    FILE *f = fopen(path, "wb");
    if (!f) return;
    BITMAPFILEHEADER fh = { 0 };
    BITMAPINFOHEADER ih = { 0 };
    uint32_t size = (uint32_t)g_pw * g_ph * 4;
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(fh) + sizeof(ih);
    fh.bfSize = fh.bfOffBits + size;
    ih.biSize = sizeof(ih); ih.biWidth = g_pw; ih.biHeight = -g_ph; ih.biPlanes = 1; ih.biBitCount = 32;
    fwrite(&fh, sizeof(fh), 1, f);
    fwrite(&ih, sizeof(ih), 1, f);
    fwrite(g_pixels, size, 1, f);
    fclose(f);
}

void platform_present(uint32_t fb, int stride, int fmt) {
    if (!fb) return;
    g_present_count++;
    // frame rate: counts buffer flips (the game double-buffers)
    static uint64_t fps_t0;
    static int fps_frames;
    static uint32_t last_fb;
    uint64_t now = kernel_time_us();
    if (fb != last_fb) fps_frames++;
    last_fb = fb;
    if (now - fps_t0 >= 1000000) {
        g_fps_shown = fps_frames;
        if (g_debug) log_msg("fps %d (internal %dx)", fps_frames, g_res);
        update_title();
        fps_t0 = now;
        fps_frames = 0;
    }
    g_disp_fb = fb; g_disp_stride = (uint32_t)stride; g_disp_fmt = (uint32_t)fmt;
    if (g_gpu) {
        extern uint64_t g_stat_flushes;
        static uint64_t gl_flushes;
        static uint32_t gl_key[3];
        static int ovl_on;
        static wchar_t ovl_text[96];
        uint32_t k[3] = { fb, (uint32_t)stride, (uint32_t)fmt };
        // overlay (frame rate, short notices): a small GDI picture, rebuilt when the text changes
        wchar_t s[96];
        overlay_text(s, 96);
        if (s[0] && wcscmp(s, ovl_text)) {
            static uint32_t *obits;
            static HDC odc;
            static HBITMAP obm;
            const int ow = 360, oh = 34;
            if (!odc) {
                BITMAPINFO bi = { 0 };
                bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
                bi.bmiHeader.biWidth = ow; bi.bmiHeader.biHeight = -oh; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 32;
                odc = CreateCompatibleDC(NULL);
                obm = CreateDIBSection(odc, &bi, DIB_RGB_COLORS, (void **)&obits, NULL, 0);
                SelectObject(odc, obm);
            }
            RECT r = { 0, 0, ow, oh };
            FillRect(odc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
            HFONT f = CreateFontW(-22, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI");
            HGDIOBJ of = SelectObject(odc, f);
            SetBkMode(odc, TRANSPARENT);
            SetTextColor(odc, RGB(255, 255, 80));
            RECT rt = { 8, 0, ow, oh };
            DrawTextW(odc, s, -1, &rt, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_CALCRECT);
            int tw = rt.right + 8 > ow ? ow : rt.right + 8;
            RECT rd = { 8, 0, ow, oh };
            DrawTextW(odc, s, -1, &rd, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            SelectObject(odc, of);
            DeleteObject(f);
            GdiFlush();
            // only the used width (rows of the DIB are ow pixels apart)
            static uint32_t *tight;
            if (!tight) tight = malloc((size_t)ow * oh * 4);
            for (int y = 0; y < oh; y++) memcpy(tight + (size_t)y * tw, obits + (size_t)y * ow, (size_t)tw * 4);
            gpu_set_overlay(tight, tw, oh);
            wcscpy(ovl_text, s);
            ovl_on = 1;
        } else if (!s[0] && ovl_on) { gpu_set_overlay(NULL, 0, 0); ovl_on = 0; ovl_text[0] = 0; }
        if (g_force_present || memcmp(k, gl_key, sizeof(k)) || g_stat_flushes != gl_flushes || (g_present_count & 3) == 0) {
            RECT rc, p;
            GetClientRect(g_hwnd, &rc);
            picture_rect(rc.right, rc.bottom, &p);
            gpu_resize(rc.right, rc.bottom);
            gpu_present(fb, stride, fmt, p.left, p.top, p.right - p.left, p.bottom - p.top, g_cfg.filter);
            memcpy(gl_key, k, sizeof(k));
            gl_flushes = g_stat_flushes;
            g_force_present = 0;
        }
        if (g_shot_every && g_present_count % g_shot_every == 0) {
            ensure_pixels();
            int n2 = gpu_read_display(fb, stride, fmt, g_pixels);
            if (n2) { g_pw = 480 * n2; g_ph = 272 * n2; }
            char path[MAX_PATH];
            snprintf(path, sizeof(path), "%s\\shots\\frame_%05d.bmp", io_root(), g_present_count);
            write_bmp(path);
        }
        return;
    }
    int n = g_res;
    int realloc_ = !g_pixels || g_pw != 480 * n;
    if (realloc_) {
        ensure_pixels();
        g_pw = 480 * n;
        g_ph = 272 * n;
    }
    // compose only when something can have changed: new buffer, drawing since the last time, and
    // every 4th vblank anyway for pictures the CPU writes directly
    extern uint64_t g_stat_flushes;
    static uint64_t last_flushes;
    static uint32_t last_key[3];
    uint32_t keyv[3] = { fb, (uint32_t)stride, (uint32_t)fmt };
    if (realloc_ || memcmp(keyv, last_key, sizeof(keyv)) || g_stat_flushes != last_flushes || (g_present_count & 3) == 0) {
        render_compose(fb, stride, fmt, g_pixels);
        memcpy(last_key, keyv, sizeof(keyv));
        last_flushes = g_stat_flushes;
        InvalidateRect(g_hwnd, NULL, FALSE);
    }
    if (g_shot_every && g_present_count % g_shot_every == 0) {
        char path[MAX_PATH];
        snprintf(path, sizeof(path), "%s\\shots\\frame_%05d.bmp", io_root(), g_present_count);
        write_bmp(path);
        if (g_present_count == g_shot_every) log_msg("screenshot %s (fb %08X stride %d fmt %d)", path, fb, stride, fmt);
    }
}

static int key(int vk) { return vk && (GetAsyncKeyState(vk) & 0x8000) != 0 && GetForegroundWindow() == g_hwnd; }

int g_autopress;  // --autopress: tap CROSS every 2 seconds (automated menu testing)

// --input FILE: scripted input for automated tests. Lines: "<seconds> <BTN[+BTN..]> [hold_ms]"
// The pseudo button MENU opens the settings menu, MENUKEY:<vk> sends a key to it.
typedef struct { double t; uint32_t buttons; int hold_ms; int menu_vk; int done; } InputEv;
static InputEv g_script[512];
static int g_nscript;
static InputEv g_script2[512];  // versus tests: controller 2
static int g_nscript2;

static uint32_t parse_buttons(const char *s) {
    static const struct { const char *n; uint32_t b; } map[] = {
        { "UP", 0x10 }, { "DOWN", 0x40 }, { "LEFT", 0x80 }, { "RIGHT", 0x20 }, { "CROSS", 0x4000 },
        { "CIRCLE", 0x2000 }, { "SQUARE", 0x8000 }, { "TRIANGLE", 0x1000 }, { "L", 0x100 }, { "R", 0x200 },
        { "START", 0x8 }, { "SELECT", 0x1 },
    };
    uint32_t b = 0;
    char tmp[128];
    strncpy(tmp, s, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = 0;
    for (char *tok = strtok(tmp, "+"); tok; tok = strtok(NULL, "+"))
        for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++)
            if (!_stricmp(tok, map[i].n)) b |= map[i].b;
    return b;
}

static void load_script(const char *path, InputEv *g_script, int *count);
void platform_load_input_script(const char *path) { load_script(path, g_script, &g_nscript); }
void platform_load_input_script2(const char *path) { load_script(path, g_script2, &g_nscript2); }

static void load_script(const char *path, InputEv *g_script, int *count) {
    int g_nscript = *count;
    FILE *f = fopen(path, "r");
    if (!f) { log_msg("input script %s not found", path); return; }
    char line[256];
    while (fgets(line, sizeof(line), f) && g_nscript < 512) {
        double t;
        char btn[128];
        int hold = 150;
        if (line[0] == '#') continue;
        int n = sscanf(line, "%lf %127s %d", &t, btn, &hold);
        if (n < 2) continue;
        InputEv *e = &g_script[g_nscript++];
        memset(e, 0, sizeof(*e));
        e->t = t;
        e->hold_ms = hold;
        if (!_stricmp(btn, "MENU")) e->menu_vk = -1;
        else if (!_strnicmp(btn, "MENUKEY:", 8)) e->menu_vk = atoi(btn + 8);
        else e->buttons = parse_buttons(btn);
    }
    fclose(f);
    *count = g_nscript;
    log_msg("input script %s: %d events", path, g_nscript);
}

// scripted menu events use wall-clock time since start, because the guest clock stops in the menu
static void script_menu_events(void) {
    static LARGE_INTEGER f, t0;
    if (!f.QuadPart) { QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t0); }
    LARGE_INTEGER n;
    QueryPerformanceCounter(&n);
    double now = (double)(n.QuadPart - t0.QuadPart) / (double)f.QuadPart;
    for (int i = 0; i < g_nscript; i++) {
        InputEv *e = &g_script[i];
        if (!e->menu_vk || e->done || now < e->t) continue;
        e->done = 1;
        if (e->menu_vk < 0) menu_open();
        else if (g_menu_open) menu_key(e->menu_vk);
    }
}

static uint32_t script_events(const InputEv *ev, int n) {
    double now = kernel_time_us() / 1e6;
    uint32_t b = 0;
    for (int i = 0; i < n; i++)
        if (!ev[i].menu_vk && now >= ev[i].t && now < ev[i].t + ev[i].hold_ms / 1000.0)
            b |= ev[i].buttons;
    return b;
}
static uint32_t script_buttons(void) { return script_events(g_script, g_nscript); }

void platform_script_tick(void) { if (g_nscript) script_menu_events(); }


// mirrored controls for player 2 while player 1's view of the court is shown
static uint32_t mirror_buttons(uint32_t b) {
    uint32_t o = b & ~0xF0u;
    if (b & 0x10) o |= 0x40;
    if (b & 0x40) o |= 0x10;
    if (b & 0x20) o |= 0x80;
    if (b & 0x80) o |= 0x20;
    return o;
}

static uint32_t buttons_p1(void);
static int g_last_was_back;
uint32_t platform_buttons(void) {
    uint32_t v = buttons_p1();
    static uint32_t prev;
    if (v & ~prev & 0x6000) {  // remember whether the last confirm/back press was Circle (versus.c)
        g_last_was_back = (v & ~prev & 0x2000) != 0;
        if (g_debug) log_msg("input: player 1 %s", g_last_was_back ? "Circle" : "Cross");
    }
    prev = v;
    return v;
}
int platform_last_was_back(void) { return g_last_was_back; }
static uint32_t buttons_p1(void) {
    uint32_t b = script_buttons();
    if (g_autopress) {
        uint64_t t = kernel_time_us() / 100000;  // 0.1 s ticks: tap every 2 s, alternating START and CROSS
        if (t % 20 == 0) b |= ((t / 20) & 1) ? 0x8 : 0x4000;
    }
    uint32_t user = 0;
    for (int i = 0; i < PB_COUNT; i++)
            if (key(g_cfg.keys[i][0]) || key(g_cfg.keys[i][1])) user |= g_btn_mask[i];
    PadState ps;
    if (pad_read(0, &ps)) {
        user |= ps.buttons;
        // Select + Start together opens the menu (player 1)
        if ((ps.buttons & 0x9) == 0x9) { menu_open(); return 0; }
    }
    // versus in free play: between matches controller 2 can work the menus too (pick the opponent)
    if (versus_menu_pad2()) {
        b |= script_events(g_script2, g_nscript2);
        if (pad_read(1, &ps)) user |= ps.buttons;
    }
    uint32_t inj;
    if (versus_inject(&inj)) return inj;  // the recomp leaves the first confirmation screen (versus.c)
    if (g_input_block) {
        if (user) return b;  // keys that closed the menu must not reach the game
        g_input_block = 0;
    }
    return b | user;
}

void platform_analog(uint8_t *x, uint8_t *y) {
    *x = 128; *y = 128;
    PadState ps;
    if (pad_read(0, &ps)) { *x = ps.lx; *y = ps.ly; }
}

// versus on one instance: controller 2 (no keyboard; the menu is not opened from it). The game reads
// a player's controls as seen from their own end of the court; player 2 plays at the far end of
// player 1's picture, so directions are mirrored to match the screen.
uint32_t platform_buttons_p2(void) {
    uint32_t b = script_events(g_script2, g_nscript2);
    PadState ps;
    if (pad_read(1, &ps)) b |= ps.buttons;
    if (g_menu_open) return 0;
    return versus_mirror() ? mirror_buttons(b) : b;
}
void platform_analog_p2(uint8_t *x, uint8_t *y) {
    *x = 128; *y = 128;
    PadState ps;
    if (!pad_read(1, &ps)) return;
    *x = ps.lx; *y = ps.ly;
    if (versus_mirror()) { *x = (uint8_t)(255 - ps.lx); *y = (uint8_t)(255 - ps.ly); }
}