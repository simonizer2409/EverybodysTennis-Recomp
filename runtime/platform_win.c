// Win32 window, presentation, in-game settings menu and input (keyboard + XInput).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <objbase.h>
#include <gdiplus.h>
#include <commdlg.h>
#include <shobjidl.h>
#include <mmsystem.h>
#include "hle.h"
#include "log.h"
#include "settings.h"
#include "versus.h"
#include "pad.h"

static HWND g_hwnd;
static uint32_t *g_pixels;    // composed picture, g_pw x g_ph (0x00RRGGBB)
static int g_pw = 480, g_ph = 272;
static int g_closed;
static int g_fps_shown, g_fps_out;  // game pictures and (generated pictures on) all pictures per second
// "30 fps" or "30 fps -> LSFG 2x -> 60 fps"
static void fps_text(wchar_t *s, int n) {
    if (g_gpu && g_cfg.framegen && g_fg_active) swprintf(s, n, L"%d fps -> LSFG %dx -> %d fps", g_fps_shown, 1 << g_cfg.framegen, g_fps_out);
    else swprintf(s, n, L"%d fps", g_fps_shown);
}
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
    wchar_t f[64];
    fps_text(f, 64);
    if (g_cfg.show_fps && notice) swprintf(s, n, L"%ls   %ls", f, g_notice);
    else if (g_cfg.show_fps) swprintf(s, n, L"%ls", f);
    else if (notice) swprintf(s, n, L"%ls", g_notice);
}

// L2 / R2 are not PSP buttons (mask 0): they switch the character select between PSP and PS2 roster
static const uint32_t g_btn_mask[PB_COUNT] = { 0x10, 0x40, 0x80, 0x20, 0x4000, 0x2000, 0x8000, 0x1000, 0x100, 0x200, 0x8, 0x1, 0, 0 };
static const wchar_t *g_btn_name[2][PB_COUNT] = {
    { L"Hoch", L"Runter", L"Links", L"Rechts", L"Kreuz ✕", L"Kreis ○", L"Quadrat □", L"Dreieck △", L"L", L"R", L"Start", L"Select",
      L"L2 (Charakterliste zurück)", L"R2 (Charakterliste vor)" },
    { L"Up", L"Down", L"Left", L"Right", L"Cross ✕", L"Circle ○", L"Square □", L"Triangle △", L"L", L"R", L"Start", L"Select",
      L"L2 (previous roster)", L"R2 (next roster)" } };
static const int g_key_default[2][PB_COUNT][2] = { {
    { VK_UP, 'W' }, { VK_DOWN, 'S' }, { VK_LEFT, 'A' }, { VK_RIGHT, 'D' }, { 'K', VK_SPACE }, { 'L', 0 },
    { 'J', 0 }, { 'I', 0 }, { 'Q', 0 }, { 'E', 0 }, { VK_RETURN, 0 }, { VK_BACK, VK_SHIFT }, { VK_PRIOR, 0 }, { VK_NEXT, 0 },
}, {  // player 2: the number pad
    { VK_NUMPAD8, 0 }, { VK_NUMPAD5, 0 }, { VK_NUMPAD4, 0 }, { VK_NUMPAD6, 0 }, { VK_NUMPAD0, 0 }, { VK_DECIMAL, 0 },
    { VK_NUMPAD1, 0 }, { VK_NUMPAD3, 0 }, { VK_NUMPAD7, 0 }, { VK_NUMPAD9, 0 }, { VK_ADD, 0 }, { VK_SUBTRACT, 0 }, { 0, 0 }, { 0, 0 },
} };
static uint32_t pad_default(int b) { return b == PB_L2 ? PR_L2 : b == PB_R2 ? PR_R2 : g_btn_mask[b]; }
static void controls_default(int p) {
    memcpy(g_cfg.keys[p], g_key_default[p], sizeof(g_cfg.keys[p]));
    for (int b = 0; b < PB_COUNT; b++) g_cfg.pad[p][b] = pad_default(b);
}
static const char *g_btn_ini[PB_COUNT] = { "up", "down", "left", "right", "cross", "circle", "square", "triangle", "l", "r", "start", "select", "l2", "r2" };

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
int settings_text_language(void) {  // the language the game runs in, also after another one was chosen for the next start
    int keep = g_cfg.game_lang;
    if (g_game_lang_started >= 0) g_cfg.game_lang = g_game_lang_started;
    int l = settings_game_language();
    g_cfg.game_lang = keep;
    return l - 1;
}

static int clampv(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// picture format (g_cfg.aspect): width / height of the shown picture; the camera is widened to match
static double aspect_ratio(void) {
    static const double r[5] = { 480.0 / 272.0, 16.0 / 10.0, 3.0 / 2.0, 4.0 / 3.0, 19.5 / 9.0 };
    return r[g_cfg.aspect];
}
static void aspect_apply(void) { aspect_set((float)aspect_ratio()); }
static int window_h(int scale) { return (int)(480 * scale / aspect_ratio() + 0.5); }

void settings_load(void) {
    snprintf(g_ini, sizeof(g_ini), "%s\\tennis.ini", io_root());
    g_cfg.renderer = clampv((int)GetPrivateProfileIntA("video", "renderer", 1, g_ini), 0, 1);
    g_cfg.res = clampv((int)GetPrivateProfileIntA("video", "resolution", 1, g_ini), 1, 8);
    g_cfg.scale = clampv((int)GetPrivateProfileIntA("video", "scale", 2, g_ini), 1, 6);
    g_cfg.fullscreen = GetPrivateProfileIntA("video", "fullscreen", 0, g_ini) != 0;
    g_cfg.filter = clampv((int)GetPrivateProfileIntA("video", "filter", 1, g_ini), 0, 2);
    g_cfg.msaa = clampv((int)GetPrivateProfileIntA("video", "msaa", 2, g_ini), 0, 3);
    g_cfg.framegen = clampv((int)GetPrivateProfileIntA("framegen", "on", 0, g_ini), 0, 3);
    g_cfg.fg_limit = clampv((int)GetPrivateProfileIntA("framegen", "limit", 0, g_ini), 0, 3);
    if (g_cfg.framegen) timeBeginPeriod(1);
    GetPrivateProfileStringA("framegen", "dll", "", g_cfg.fg_dll, sizeof(g_cfg.fg_dll), g_ini);
    g_cfg.up2d = GetPrivateProfileIntA("video", "upscale2d", 1, g_ini) != 0;
    g_cfg.texpack = GetPrivateProfileIntA("video", "texturepack", 1, g_ini) != 0;
    GetPrivateProfileStringA("video", "texturefolder", "", g_cfg.tex_dir, sizeof(g_cfg.tex_dir), g_ini);
    g_cfg.hdr = GetPrivateProfileIntA("color", "hdr", 0, g_ini) != 0;
    g_cfg.hdr_white = clampv((int)GetPrivateProfileIntA("color", "white", 0, g_ini), 0, 400);
    if (g_cfg.hdr_white && g_cfg.hdr_white < 80) g_cfg.hdr_white = 80;
    g_cfg.hdr_gamut = clampv((int)GetPrivateProfileIntA("color", "hdrcolours", 20, g_ini), 0, 100);
    g_cfg.hdr_boost = clampv((int)GetPrivateProfileIntA("color", "hdrhighlights", 60, g_ini), 0, 100);
    g_cfg.bright = clampv((int)GetPrivateProfileIntA("color", "brightness", 100, g_ini), 50, 150);
    g_cfg.contrast = clampv((int)GetPrivateProfileIntA("color", "contrast", 100, g_ini), 50, 150);
    g_cfg.satur = clampv((int)GetPrivateProfileIntA("color", "saturation", 100, g_ini), 0, 200);
    g_cfg.bloom = clampv((int)GetPrivateProfileIntA("color", "glow", 0, g_ini), 0, 100);
    g_cfg.fxaa = GetPrivateProfileIntA("video", "fxaa", 0, g_ini) != 0;
    g_cfg.remaster = GetPrivateProfileIntA("video", "remaster", 0, g_ini);
    if (g_cfg.remaster < 0 || g_cfg.remaster > 2) g_cfg.remaster = 0;
    g_cfg.remaster_light = GetPrivateProfileIntA("video", "remaster_light", 0, g_ini) != 0;
    g_cfg.aniso = clampv((int)GetPrivateProfileIntA("video", "anisotropic", 4, g_ini), 0, 4);
    g_cfg.scaling = clampv((int)GetPrivateProfileIntA("video", "scaling", 0, g_ini), 0, 2);
    g_cfg.show_fps = GetPrivateProfileIntA("video", "showfps", 0, g_ini) != 0;
    g_cfg.aspect = clampv((int)GetPrivateProfileIntA("video", "aspect", 0, g_ini), 0, 4);
    aspect_apply();
    g_cfg.vsync = GetPrivateProfileIntA("video", "vsync", 1, g_ini) != 0;
    g_cfg.lower = GetPrivateProfileIntA("video", "lowerwhenbehind", 1, g_ini) != 0;
    g_cfg.sharp = GetPrivateProfileIntA("video", "sharptext", 1, g_ini) != 0;
    g_cfg.fastload = GetPrivateProfileIntA("general", "fastloading", 1, g_ini) != 0;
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
    for (int p = 0; p < 2; p++) {
        controls_default(p);
        GetPrivateProfileStringA("input", p ? "player2" : "player1", "auto", g_cfg.dev[p], sizeof(g_cfg.dev[p]), g_ini);
        for (int b = 0; b < PB_COUNT; b++) {
            char v[32];
            if (GetPrivateProfileStringA(p ? "keys2" : "keys", g_btn_ini[b], "", v, sizeof(v), g_ini) > 0) {
                int k1 = 0, k2 = 0;
                if (sscanf(v, "%d,%d", &k1, &k2) >= 1) { g_cfg.keys[p][b][0] = k1; g_cfg.keys[p][b][1] = k2; }
            }
            if (GetPrivateProfileStringA(p ? "pad2" : "pad1", g_btn_ini[b], "", v, sizeof(v), g_ini) > 0)
                g_cfg.pad[p][b] = (uint32_t)strtoul(v, NULL, 16);
        }
        // older settings: L2 / R2 were the PSP's L / R as well; now they have rows of their own
        char v[32];
        if (!GetPrivateProfileStringA(p ? "pad2" : "pad1", "l2", "", v, sizeof(v), g_ini)) {
            g_cfg.pad[p][PB_L] &= ~(uint32_t)PR_L2;
            g_cfg.pad[p][PB_R] &= ~(uint32_t)PR_R2;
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
    wr_int("video", "msaa", g_cfg.msaa);
    wr_int("framegen", "on", g_cfg.framegen);
    wr_int("framegen", "limit", g_cfg.fg_limit);
    if (g_cfg.fg_dll[0]) WritePrivateProfileStringA("framegen", "dll", g_cfg.fg_dll, g_ini);
    wr_int("video", "upscale2d", g_cfg.up2d);
    wr_int("video", "texturepack", g_cfg.texpack);
    WritePrivateProfileStringA("video", "texturefolder", g_cfg.tex_dir[0] ? g_cfg.tex_dir : NULL, g_ini);
    wr_int("color", "hdr", g_cfg.hdr);
    wr_int("color", "white", g_cfg.hdr_white);
    wr_int("color", "hdrcolours", g_cfg.hdr_gamut);
    wr_int("color", "hdrhighlights", g_cfg.hdr_boost);
    wr_int("color", "brightness", g_cfg.bright);
    wr_int("color", "contrast", g_cfg.contrast);
    wr_int("color", "saturation", g_cfg.satur);
    wr_int("color", "glow", g_cfg.bloom);
    wr_int("video", "fxaa", g_cfg.fxaa);
    wr_int("video", "remaster", g_cfg.remaster);
    wr_int("video", "remaster_light", g_cfg.remaster_light);
    wr_int("video", "anisotropic", g_cfg.aniso);
    wr_int("video", "scaling", g_cfg.scaling);
    wr_int("video", "showfps", g_cfg.show_fps);
    wr_int("video", "aspect", g_cfg.aspect);
    wr_int("video", "vsync", g_cfg.vsync);
    wr_int("video", "lowerwhenbehind", g_cfg.lower);
    wr_int("video", "sharptext", g_cfg.sharp);
    wr_int("general", "fastloading", g_cfg.fastload);
    wr_int("multiplayer", "versus", g_cfg.versus);
    WritePrivateProfileStringA("general", "ui_language", g_cfg.ui_lang ? "en" : "de", g_ini);
    WritePrivateProfileStringA("general", "game_language", g_lang_code[g_cfg.game_lang], g_ini);
    wr_int("audio", "volume", g_cfg.vol_master);
    wr_int("audio", "music", g_cfg.vol_music);
    wr_int("audio", "effects", g_cfg.vol_sfx);
    for (int p = 0; p < 2; p++) {
        WritePrivateProfileStringA("input", p ? "player2" : "player1", g_cfg.dev[p], g_ini);
        for (int b = 0; b < PB_COUNT; b++) {
            char s[32];
            snprintf(s, sizeof(s), "%d,%d", g_cfg.keys[p][b][0], g_cfg.keys[p][b][1]);
            WritePrivateProfileStringA(p ? "keys2" : "keys", g_btn_ini[b], s, g_ini);
            snprintf(s, sizeof(s), "%X", (unsigned)g_cfg.pad[p][b]);
            WritePrivateProfileStringA(p ? "pad2" : "pad1", g_btn_ini[b], s, g_ini);
        }
    }
}

// ---------------------------------------------------------------- window

static int g_fullscreen;
static WINDOWPLACEMENT g_wp = { sizeof(WINDOWPLACEMENT) };

static int g_menu_open;
static void cursor_update(void) {  // hidden in fullscreen, except in the menu
    static int shown = 1;
    int want = !g_fullscreen || g_menu_open;
    if (want != shown) { ShowCursor(want); shown = want; }
}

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
    } else {
        SetWindowLongA(g_hwnd, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
        SetWindowPlacement(g_hwnd, &g_wp);
        SetWindowPos(g_hwnd, NULL, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    g_fullscreen = on;
    cursor_update();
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
    wchar_t t[160], f[64];
    fps_text(f, 64);
    swprintf(t, 160, L"Everybody's Tennis (Recomp) - %ls%ls", f,
             g_fullscreen ? L"" : TR(L"  [Esc: Menü, F11: Vollbild]", L"  [Esc: menu, F11: fullscreen]"));
    SetWindowTextW(g_hwnd, t);
}

// ---------------------------------------------------------------- menu

enum { MI_RESUME, MI_VERSUS, MI_RENDERER, MI_RES, MI_FILTER, MI_SCALING, MI_ASPECT, MI_SIZE, MI_FULL, MI_FPS, MI_VOL, MI_MUSIC, MI_SFX,
       MI_LANG, MI_GAMELANG, MI_KEYS, MI_SETTINGS, MI_KEYRESET, MI_TEXDIR, MI_VSYNC, MI_LOWER, MI_FASTLOAD, MI_SHARP, MI_MSAA, MI_FXAA, MI_ANISO, MI_DEV, MI_PLAYER, MI_FRAMEGEN, MI_FGLIMIT, MI_FGDLL, MI_UP2D, MI_TEXPACK, MI_HDR, MI_HDRWHITE, MI_HDRGAMUT, MI_HDRBOOST, MI_BRIGHT, MI_CONTRAST, MI_SATUR, MI_BLOOM, MI_COLRESET, MI_REMASTER, MI_RMLIGHT, MI_QUIT, MI_COUNT };
static int g_menu_sel, g_menu_page;  // pages: see menu.inc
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

// ---------------------------------------------------------------- which device belongs to which player

static int dev_is(int p, const char *what) { return !_stricmp(g_cfg.dev[p], what); }
static int dev_auto(int p) { return dev_is(p, "auto"); }
static int pad_by_id(const char *id, PadState *ps) {
    for (int i = 0; i < 8 && pad_read(i, ps); i++) if (!_stricmp(ps->id, id)) return 1;
    return 0;
}
// the controller of a player. "auto": player 1 gets the first controller nobody chose, player 2 the next one
static int player_pad(int p, PadState *ps) {
    if (dev_is(p, "keyboard")) return 0;
    if (!dev_auto(p) && pad_by_id(g_cfg.dev[p], ps)) return 1;
    if (!dev_auto(p) && p == 1) return 0;  // player 1 falls back to "auto" when the chosen controller is missing
    int want = p == 1 && (dev_auto(0) || (!dev_is(0, "keyboard") && !pad_by_id(g_cfg.dev[0], ps))) ? 1 : 0;
    for (int i = 0; i < 8 && pad_read(i, ps); i++) {
        if (!dev_auto(1 - p) && !_stricmp(ps->id, g_cfg.dev[1 - p])) continue;
        if (want-- == 0) return 1;
    }
    return 0;
}
// player 1 has the keyboard unless a (connected) controller was chosen; player 2 only when chosen
static int player_keyboard(int p) {
    PadState ps;
    if (dev_is(p, "keyboard")) return 1;
    return p == 0 && (dev_auto(0) || !pad_by_id(g_cfg.dev[0], &ps));
}
static int key(int vk);
static uint32_t player_buttons(int p) {
    uint32_t b = 0;
    PadState ps;
    if (player_keyboard(p))
        for (int i = 0; i < PB_COUNT; i++)
            if (key(g_cfg.keys[p][i][0]) || key(g_cfg.keys[p][i][1])) b |= g_btn_mask[i];
    if (player_pad(p, &ps))
        for (int i = 0; i < PB_COUNT; i++) if (ps.raw & g_cfg.pad[p][i]) b |= g_btn_mask[i];
    return b;
}
// one row of the controls (also the ones without a PSP button) held by player p
static int player_held(int p, int b) {
    PadState ps;
    if (player_keyboard(p) && (key(g_cfg.keys[p][b][0]) || key(g_cfg.keys[p][b][1]))) return 1;
    return player_pad(p, &ps) && g_cfg.pad[p][b] && (ps.raw & g_cfg.pad[p][b]);
}
static void player_analog(int p, uint8_t *x, uint8_t *y) {
    PadState ps;
    *x = *y = 128;
    if (player_pad(p, &ps)) { *x = ps.lx; *y = ps.ly; }
}
static void pad_label(const PadState *ps, int number, wchar_t *v, int n) {
    swprintf(v, n, L"%d: %ls", number, ps->kind == 1 ? L"DualSense" : ps->kind == 2 ? L"DualShock 4" : TR(L"Xbox-Controller", L"Xbox controller"));
}
static void device_name(int p, wchar_t *v, int n) {
    PadState ps;
    if (dev_is(p, "keyboard")) { wcsncpy(v, TR(L"Tastatur", L"Keyboard"), n); return; }
    if (dev_auto(p)) {
        wcsncpy(v, p ? TR(L"Automatisch (Controller)", L"Automatic (controller)") : TR(L"Automatisch (Tastatur und Controller)", L"Automatic (keyboard and controller)"), n);
        return;
    }
    for (int i = 0; i < 8 && pad_read(i, &ps); i++) if (!_stricmp(ps.id, g_cfg.dev[p])) { pad_label(&ps, i + 1, v, n); return; }
    wcsncpy(v, TR(L"Controller (nicht verbunden)", L"Controller (not connected)"), n);
}
static void device_step(int p, int d) {  // auto, keyboard, connected controllers
    char list[10][24] = { "auto", "keyboard" };
    int n = 2, cur = -1;
    PadState ps;
    for (int i = 0; i < 8 && pad_read(i, &ps); i++) strcpy(list[n++], ps.id);
    for (int i = 0; i < n; i++) if (dev_is(p, list[i])) cur = i;
    cur = cur < 0 ? 0 : (cur + n + d) % n;
    strcpy(g_cfg.dev[p], list[cur]);
    // one controller cannot belong to both players
    if (cur > 1 && dev_is(1 - p, list[cur])) strcpy(g_cfg.dev[1 - p], "auto");
}
static const wchar_t *raw_name(uint32_t bit) {
    switch (bit) {
    case 0x10: return L"↑"; case 0x40: return L"↓"; case 0x80: return L"←"; case 0x20: return L"→";
    case 0x4000: return L"✕/A"; case 0x2000: return L"○/B"; case 0x8000: return L"□/X"; case 0x1000: return L"△/Y";
    case 0x100: return L"L1"; case 0x200: return L"R1"; case 0x8: return L"Start"; case 0x1: return L"Select";
    case PR_L2: return L"L2"; case PR_R2: return L"R2"; case PR_L3: return L"L3"; case PR_R3: return L"R3";
    }
    return L"?";
}
static void pad_map_text(uint32_t m, wchar_t *v, int n) {
    v[0] = 0;
    if (!m) wcsncpy(v, L"–", n);
    for (uint32_t b = 1; b && b <= PR_R3; b <<= 1)
        if (m & b) { if (v[0]) wcsncat(v, L" / ", n - wcslen(v) - 1); wcsncat(v, raw_name(b), n - wcslen(v) - 1); }
}
static int menu_player(void);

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
        swprintf(v, n, L"%ls%ls", g_cfg.renderer ? L"Vulkan" : L"Software",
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
        wcsncpy(v, g_cfg.filter == 2 ? TR(L"Upscaling mit Schärfung", L"Upscaling with sharpening") :
                   g_cfg.filter ? TR(L"Weich", L"Smooth") : TR(L"Scharf", L"Sharp"), n);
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
        else swprintf(v, n, L"%ls (%ls)", (const wchar_t *[]){ L"", L"16:10", L"3:2", L"4:3", L"19.5:9" }[g_cfg.aspect], g_cfg.aspect == 4 ? TR(L"mehr links/rechts", L"more at the sides") : more);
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
    case MI_KEYS: wcsncpy(l, TR(L"Steuerung", L"Controls"), n); break;
    case MI_VSYNC: wcsncpy(l, L"VSync", n); wcsncpy(v, g_cfg.vsync ? on : off, n); break;
    case MI_LOWER: wcsncpy(l, TR(L"Bildrate bei Überlast senken", L"Lower when behind"), n); wcsncpy(v, g_cfg.lower ? on : off, n); break;
    case MI_FASTLOAD: wcsncpy(l, TR(L"Schnelles Laden", L"Fast loading"), n); wcsncpy(v, g_cfg.fastload ? on : off, n); break;
    case MI_SHARP: wcsncpy(l, TR(L"Scharfe Schrift", L"Sharp text"), n); wcsncpy(v, g_cfg.sharp ? on : off, n); break;
    case MI_MSAA:
        wcsncpy(l, TR(L"Kantenglättung (MSAA)", L"Anti-aliasing (MSAA)"), n);
        if (g_cfg.msaa) swprintf(v, n, L"%dx", 1 << g_cfg.msaa); else wcsncpy(v, off, n);
        break;
    case MI_ANISO:
        wcsncpy(l, TR(L"Anisotrope Filterung", L"Anisotropic filtering"), n);
        if (g_cfg.aniso) swprintf(v, n, L"%dx", 1 << g_cfg.aniso); else wcsncpy(v, off, n);
        break;
    case MI_FRAMEGEN: {
        char path[MAX_PATH];
        wcsncpy(l, TR(L"Zwischenbilder (LSFG)", L"Generated pictures (LSFG)"), n);
        if (!g_cfg.framegen) wcsncpy(v, off, n);
        else if (!g_gpu) wcsncpy(v, TR(L"Nur mit Grafikkarte", L"Graphics card only"), n);
        else if (!fg_dll_path(path, sizeof(path))) wcsncpy(v, TR(L"Lossless.dll fehlt", L"Lossless.dll missing"), n);
        else if (fg_failed()) wcsncpy(v, TR(L"Lossless.dll passt nicht", L"Lossless.dll does not fit"), n);
        else swprintf(v, n, L"%dx", 1 << g_cfg.framegen);
        break;
    }
    case MI_FGLIMIT: {
        wcsncpy(l, TR(L"Zwischenbilder: Ziel", L"Generated pictures: target"), n);
        const wchar_t *t[4] = { L"60 fps", L"120 fps", L"240 fps", L"Max." };
        wcsncpy(v, t[g_cfg.fg_limit & 3], n);
        break;
    }
    case MI_FGDLL: wcsncpy(l, TR(L"Lossless.dll auswählen …", L"Choose Lossless.dll …"), n); break;
    case MI_REMASTER: wcsncpy(l, TR(L"Neuer Look", L"New look"), n); wcsncpy(v, g_cfg.remaster ? on : off, n); break;
    case MI_RMLIGHT: wcsncpy(l, TR(L"Neuer Look: sparsam", L"New look: lighter"), n); wcsncpy(v, g_cfg.remaster_light ? on : off, n); break;
    case MI_UP2D: wcsncpy(l, TR(L"2D-Grafiken glätten", L"Smooth 2D pictures"), n); wcsncpy(v, g_cfg.up2d ? on : off, n); break;
    case MI_TEXPACK: {
        int st = gpu_texpack_state(0);
        wcsncpy(l, TR(L"Texturpaket", L"Texture pack"), n);
        wcsncpy(v, !g_gpu ? TR(L"Nur mit Grafikkarte", L"Graphics card only") : !st ? TR(L"Kein Paket gefunden", L"No pack found") :
                   st == 2 ? TR(L"ktx.dll fehlt", L"ktx.dll missing") : st == 3 ? TR(L"Grafikkarte kann kein BC7", L"Graphics card lacks BC7") :
                   g_cfg.texpack ? on : off, n);
        break;
    }
    case MI_TEXDIR: {
        wcsncpy(l, TR(L"Ordner für Texturpakete …", L"Folder for texture packs …"), n);
        if (!g_cfg.tex_dir[0]) { wcsncpy(v, TR(L"textures neben dem Spiel", L"textures next to the game"), n); break; }
        wchar_t w[260] = L"";
        MultiByteToWideChar(CP_ACP, 0, g_cfg.tex_dir, -1, w, 260);
        size_t len = wcslen(w);  // the end of a long path says more than its beginning
        if (len > 34) swprintf(v, n, L"…%ls", w + len - 33); else wcsncpy(v, w, n);
        break;
    }
    case MI_HDR: {
        wcsncpy(l, TR(L"HDR-Ausgabe", L"HDR output"), n);
        int st = gpu_hdr_state();
        wcsncpy(v, g_cfg.hdr ? on : off, n);
        if (!g_gpu) wcsncpy(v, TR(L"Nur mit Grafikkarte", L"Graphics card only"), n);
        else if (st == 3) wcsncat(v, TR(L" – nach Neustart", L" – after restart"), n - wcslen(v) - 1);
        else if (st == 2) wcsncat(v, TR(L" – HDR ist in Windows aus", L" – HDR is off in Windows"), n - wcslen(v) - 1);
        else if (st == 4) wcsncat(v, TR(L" – nicht vom Grafiktreiber angeboten", L" – not offered by the graphics driver"), n - wcslen(v) - 1);
        break;
    }
    case MI_HDRWHITE: wcsncpy(l, TR(L"HDR: Helligkeit von Weiß", L"HDR: brightness of white"), n); if (g_cfg.hdr_white) swprintf(v, n, L"%d Nits", g_cfg.hdr_white);
        else swprintf(v, n, TR(L"Wie in Windows (%d Nits)", L"As in Windows (%d nits)"), (int)(gpu_hdr_white() + 0.5f));
        break;
    case MI_HDRGAMUT: wcsncpy(l, TR(L"HDR: kräftige Farben", L"HDR: vivid colours"), n); swprintf(v, n, L"%d %%", g_cfg.hdr_gamut); break;
    case MI_HDRBOOST: wcsncpy(l, TR(L"HDR: Stärke heller Stellen", L"HDR: strength of bright areas"), n); swprintf(v, n, L"%d %%", g_cfg.hdr_boost); break;
    case MI_BRIGHT: wcsncpy(l, TR(L"Helligkeit", L"Brightness"), n); swprintf(v, n, L"%d %%", g_cfg.bright); break;
    case MI_CONTRAST: wcsncpy(l, TR(L"Kontrast", L"Contrast"), n); swprintf(v, n, L"%d %%", g_cfg.contrast); break;
    case MI_SATUR: wcsncpy(l, TR(L"Farbsättigung", L"Colour saturation"), n); swprintf(v, n, L"%d %%", g_cfg.satur); break;
    case MI_BLOOM: wcsncpy(l, TR(L"Leuchten heller Stellen", L"Glow of bright areas"), n); swprintf(v, n, L"%d %%", g_cfg.bloom); break;
    case MI_COLRESET: wcsncpy(l, TR(L"Farben zurücksetzen", L"Reset colours"), n); break;
    case MI_FXAA: wcsncpy(l, TR(L"Kantenglättung (FXAA)", L"Anti-aliasing (FXAA)"), n); wcsncpy(v, g_cfg.fxaa ? on : off, n); break;
    case MI_PLAYER: wcsncpy(l, TR(L"Belegung für", L"Controls of"), n); wcsncpy(v, menu_player() ? TR(L"Spieler 2", L"Player 2") : TR(L"Spieler 1", L"Player 1"), n); break;
    case MI_DEV: wcsncpy(l, TR(L"Gerät", L"Device"), n); device_name(menu_player(), v, n); break;
    case MI_SETTINGS: wcsncpy(l, TR(L"Einstellungen", L"Settings"), n); break;
    case MI_KEYRESET: wcsncpy(l, TR(L"Standard wiederherstellen", L"Restore defaults"), n); break;
    case MI_QUIT: wcsncpy(l, TR(L"Spiel beenden", L"Quit game"), n); break;
    }
}

#include "menu.inc"
#include "banner.inc"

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
    else banner_paint(mdc, &p);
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
        if (w == VK_F9) {  // debugging (--trace-motion): log the primitives of the next frames
            extern int g_trace_motion, g_ge_dump;
            if (g_trace_motion && g_ge_dump <= 0) { g_ge_dump = 2500; log_msg("GE dump starts (F9)"); }
            return 0;
        }
        break;
    case WM_MOUSEMOVE: if (g_menu_open) menu_mouse_move(GET_X_LPARAM(l), GET_Y_LPARAM(l)); break;
    case WM_LBUTTONDOWN: if (g_menu_open) { menu_mouse_click(GET_X_LPARAM(l), GET_Y_LPARAM(l)); return 0; } break;
    case WM_MOUSEWHEEL:
        if (g_menu_open && g_capture < 0) { menu_nav(GET_WHEEL_DELTA_WPARAM(w) > 0 ? -1 : 1); InvalidateRect(h, NULL, FALSE); return 0; }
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
    wc.hIcon = LoadIconA(wc.hInstance, MAKEINTRESOURCEA(1));  // tennis.rc, or added by the setup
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
    PadState ps;  // every controller can work the menu
    uint32_t b = 0;
    for (int i = 0; i < 8 && pad_read(i, &ps); i++) b |= ps.buttons;
    return b;
}

// While the menu is open the game is paused: the scheduler stays here and the guest clock stops.
static void menu_loop(void) {
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    g_paused = 1;
    uint32_t prev = pad_buttons();
    DWORD rep_at = 0;
    int rep_dir = 0, cap_fresh = 1;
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
            if (down & 0x100) menu_key(VK_PRIOR);
            if (down & 0x200) menu_key(VK_NEXT);
            if (down & 0x4000) menu_key(VK_RETURN);
            if (down & (0x2000 | 0x1)) menu_key(VK_ESCAPE);
            if (down & 0x8) menu_close();
            if (!(b & 0x50)) rep_dir = 0;
            else if (rep_dir && GetTickCount() >= rep_at) { menu_key(rep_dir < 0 ? VK_UP : VK_DOWN); rep_at = GetTickCount() + 90; }
        }
        // key binding: a button of the player's controller
        static uint32_t cap_prev;
        PadState cps;
        uint32_t raw = g_menu_page == PG_CONTROLS && player_pad(menu_player(), &cps) ? cps.raw : 0, cdown = raw & ~cap_prev;
        cap_prev = raw;
        if (g_capture >= 0 && cdown && !cap_fresh) capture_pad(cdown & (0u - cdown));
        cap_fresh = g_capture < 0;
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

int g_shot_from = 0;    // --shots-from N: only from this frame on
int g_shot_every = 0;  // --shots N: write a BMP every N presented frames (debugging)
static int g_present_count;
// --shots-at "t1,t2,...": pictures at these seconds of the game's clock (debugging)
static double g_shot_t[64];
static int g_shot_tn, g_shot_ti;
void platform_shots_at(const char *s) {
    for (char *e; g_shot_tn < 64; s = e + 1) { g_shot_t[g_shot_tn++] = strtod(s, &e); if (*e != ',') break; }
}
static int shot_due(char *path, size_t n) {
    if (g_shot_ti < g_shot_tn && kernel_time_us() / 1e6 >= g_shot_t[g_shot_ti]) {
        snprintf(path, n, "%s\\shots\\t_%07.2f.bmp", io_root(), g_shot_t[g_shot_ti++]);
        return 1;
    }
    if (!g_shot_every || g_present_count < g_shot_from || g_present_count % g_shot_every) return 0;
    snprintf(path, n, "%s\\shots\\frame_%05d.bmp", io_root(), g_present_count);
    return 1;
}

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
    int flip = fb != last_fb, skip = 0;
    last_fb = fb;
    // lower when behind: the PC had little idle time and fewer than 28 pictures in each of the last 4 seconds;
    // then every second picture is not shown, for 5 seconds, before full speed is tried again
    static int lowered, odd;
    static uint64_t lowered_at;
    if (!g_cfg.lower) lowered = 0;
    if (lowered && flip) odd ^= 1;
    if (lowered && odd && !g_force_present) skip = 1;
    // fast loading: frames run faster than the screen; show at most about 60 per second
    g_gpu_novsync = kernel_fast_loading();
    static DWORD fast_shown;
    if (g_gpu_novsync) {
        if (GetTickCount() - fast_shown < 15) skip = 1;
        else fast_shown = GetTickCount();
    }
    static uint32_t total_flips, flips_t0;
    total_flips += flip;
    if (flip && !skip) fps_frames++;
    if (now - fps_t0 >= 1000000) {
        static uint64_t idle_t0;
        uint64_t span = now - fps_t0, idle = g_idle_us - idle_t0;
        uint32_t flips = total_flips - flips_t0;
        idle_t0 = g_idle_us; flips_t0 = total_flips;
        if (g_debug) {
            extern double g_vk_wait_ms;
            static double wait0;
            log_msg("load: %u flips, idle %u%%, waiting for the card %d%%, lowered %d", flips, (unsigned)(idle * 100 / span), (int)((g_vk_wait_ms - wait0) * 100000 / span), lowered);
            wait0 = g_vk_wait_ms;
        }
        static int behind;
        static uint64_t rest_until, rest_len = 20000000;
        extern int g_fg_rest;
        unsigned least = g_cfg.framegen && !g_fg_rest && !fg_failed() ? 25 : 28;  // generated pictures fill up what is missing from 25 on
        behind = flips >= 10 && flips < least && span < 1300000 && !g_gpu_novsync ? behind + 1 : 0;
        // generated pictures only make way when the PC has (almost) no time left; slow loading is no reason
        static int full;
        extern double g_io_wait_ms;
        static double io0;
        double io = (g_io_wait_ms - io0) * 1000;   // us
        io0 = g_io_wait_ms;
        full = flips >= 1 && flips < 25 && span < 5000000 && !g_gpu_novsync && idle * 100 < span * 15 && io * 10 < span ? full + 1 : 0;
        if (g_fg_rest && now >= rest_until) g_fg_rest = 0;
        if (full >= 2 && g_cfg.framegen && !g_fg_rest) {  // the game itself comes first
            g_fg_rest = 1; rest_until = now + rest_len; behind = full = 0;
            log_msg("framegen: too slow here (%u pictures, idle %u%%), off for %u s", flips, (unsigned)(idle * 100 / span), (unsigned)(rest_len / 1000000));
            if (rest_len < 160000000) rest_len *= 2;
        } else if (g_cfg.lower && !lowered && behind >= 4 && idle * 20 < span * 7) {
            lowered = 1; lowered_at = now;
            if (g_debug) log_msg("behind: %u pictures, idle %llu us - showing fewer", flips, (unsigned long long)idle);
        } else if (lowered && now - lowered_at > 5000000) lowered = behind = 0;
        g_fps_shown = (int)(fps_frames * 1000000.0 / (now - fps_t0) + 0.5);
        static int shown0;
        g_fps_out = (int)((g_fg_shown - shown0) * 1000000.0 / (now - fps_t0) + 0.5);
        shown0 = g_fg_shown;
        DEVMODEA dm = { 0 };
        MONITORINFOEXA mi;
        mi.cbSize = sizeof(mi);
        dm.dmSize = sizeof(dm);
        if (GetMonitorInfoA(MonitorFromWindow(g_hwnd, MONITOR_DEFAULTTOPRIMARY), (MONITORINFO *)&mi) &&
            EnumDisplaySettingsA(mi.szDevice, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) g_fg_hz = dm.dmDisplayFrequency;
        if (g_debug) log_msg("fps %d (internal %dx)", fps_frames, g_res);
        update_title();
        fps_t0 = now;
        fps_frames = 0;
    }
    if (skip) {
        if (g_gpu && flip) gpu_skip_present();
        return;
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
            const int ow = 620, oh = 34;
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
        {
            RECT rc, p;
            GetClientRect(g_hwnd, &rc);
            picture_rect(rc.right, rc.bottom, &p);
            banner_update(&p);
        }
        if (flip) g_fg_flip = 1;
        if (g_force_present || g_fg_pending || memcmp(k, gl_key, sizeof(k)) || g_stat_flushes != gl_flushes || (g_present_count & 3) == 0) {
            RECT rc, p;
            GetClientRect(g_hwnd, &rc);
            picture_rect(rc.right, rc.bottom, &p);
            gpu_resize(rc.right, rc.bottom);
            gpu_present(fb, stride, fmt, p.left, p.top, p.right - p.left, p.bottom - p.top, g_cfg.filter);
            memcpy(gl_key, k, sizeof(k));
            gl_flushes = g_stat_flushes;
            g_force_present = 0;
        }
        char path[MAX_PATH];
        if (shot_due(path, sizeof(path))) {
            ensure_pixels();
            int n2 = gpu_read_display(fb, stride, fmt, g_pixels);
            if (n2) { g_pw = 480 * n2; g_ph = 272 * n2; }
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
    char path[MAX_PATH];
    if (shot_due(path, sizeof(path))) {
        write_bmp(path);
        if (g_present_count == g_shot_every) log_msg("screenshot %s (fb %08X stride %d fmt %d)", path, fb, stride, fmt);
    }
}

// how long one turn of the screen takes, in ms; Windows knows it exactly (59.94 Hz are given as 59 elsewhere)
double platform_refresh(void) {
    extern double g_fg_hz;
    static HRESULT (WINAPI *timing)(HWND, DWM_TIMING_INFO *);
    static int tried;
    if (!tried) {
        HMODULE m = LoadLibraryA("dwmapi.dll");
        tried = 1;
        if (m) timing = (HRESULT (WINAPI *)(HWND, DWM_TIMING_INFO *))(void *)GetProcAddress(m, "DwmGetCompositionTimingInfo");
    }
    DWM_TIMING_INFO t;
    LARGE_INTEGER f;
    memset(&t, 0, sizeof(t));
    t.cbSize = sizeof(t);
    QueryPerformanceFrequency(&f);
    if (timing && timing(NULL, &t) == S_OK && t.qpcRefreshPeriod) {
        double ms = (double)t.qpcRefreshPeriod * 1000 / (double)f.QuadPart;
        if (fabs(1000 / ms - g_fg_hz) < 1.5) return ms;  // else: the window is on another screen
    }
    return 1000 / g_fg_hz;
}

// between two game pictures: show the next generated picture when it is due
void platform_fg_tick(void) {
    if (!g_gpu || g_menu_open || !g_disp_fb || !fg_due()) return;
    RECT rc, p;
    GetClientRect(g_hwnd, &rc);
    picture_rect(rc.right, rc.bottom, &p);
    gpu_present(g_disp_fb, (int)g_disp_stride, (int)g_disp_fmt, p.left, p.top, p.right - p.left, p.bottom - p.top, g_cfg.filter);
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
        { "START", 0x8 }, { "SELECT", 0x1 }, { "L2", 0x10000 }, { "R2", 0x20000 },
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
    uint32_t user = player_buttons(0);
    PadState ps;
    // Select + Start together opens the menu (player 1)
    if (player_pad(0, &ps) && (ps.raw & 0x9) == 0x9) { menu_open(); return 0; }
    // versus in free play: between matches controller 2 can work the menus too (pick the opponent)
    if (versus_menu_pad2()) {
        b |= script_events(g_script2, g_nscript2);
        user |= player_buttons(1);
    }
    uint32_t inj;
    if (versus_inject(&inj)) return inj;  // the recomp leaves the first confirmation screen (versus.c)
    if (g_input_block) {
        if (user) return b;  // keys that closed the menu must not reach the game
        g_input_block = 0;
    }
    // character select: L2 / R2 (keyboard Page Up / Page Down) switch between PSP and PS2 roster (ps2char.c)
    uint32_t ps2sel_buttons(uint32_t b, int l2, int r2);
    int l2 = (b & 0x10000) != 0, r2 = (b & 0x20000) != 0;  // from an input script
    b &= 0xFFFF;
    return ps2sel_buttons(b | user, l2 || player_held(0, PB_L2), r2 || player_held(0, PB_R2));
}

void platform_analog(uint8_t *x, uint8_t *y) {
    player_analog(0, x, y);
}

// versus on one instance: the second player's device (the menu is not opened from it). The game reads
// a player's controls as seen from their own end of the court; player 2 plays at the far end of
// player 1's picture, so directions are mirrored to match the screen.
uint32_t platform_buttons_p2(void) {
    uint32_t b = script_events(g_script2, g_nscript2);
    b |= player_buttons(1);
    if (g_menu_open) return 0;
    return versus_mirror() ? mirror_buttons(b) : b;
}
void platform_analog_p2(uint8_t *x, uint8_t *y) {
    player_analog(1, x, y);
    if (versus_mirror()) { *x = (uint8_t)(255 - *x); *y = (uint8_t)(255 - *y); }
}