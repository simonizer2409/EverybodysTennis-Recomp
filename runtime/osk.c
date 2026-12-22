// sceUtilityOsk (on-screen keyboard) replaced by a small Windows text input window.
// `--name TEXT` answers every OSK request automatically (for scripted test runs).
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "hle.h"
#include "log.h"
#include "settings.h"

char g_osk_auto[64];  // set by --name
static int g_status;

// OSK data block layout (SceUtilityOskData)
enum { OD_LANG = 0x08, OD_INPUTTYPE = 0x10, OD_LINES = 0x14, OD_DESC = 0x1C, OD_INTEXT = 0x20,
       OD_OUTLEN = 0x24, OD_OUTTEXT = 0x28, OD_RESULT = 0x2C, OD_OUTLIMIT = 0x30 };

static void read_u16str(uint32_t a, WCHAR *out, int max) {
    int i = 0;
    if (a) for (; i < max - 1; i++) { WCHAR ch = (WCHAR)RD16(a + i * 2); if (!ch) break; out[i] = ch; }
    out[i] = 0;
}

static WCHAR g_prompt[256], g_text[128];
static int g_done;

static LRESULT CALLBACK osk_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_COMMAND:
        if (LOWORD(w) == IDOK) { GetDlgItemTextW(h, 100, g_text, 128); g_done = 1; DestroyWindow(h); }
        else if (LOWORD(w) == IDCANCEL) { g_done = 2; DestroyWindow(h); }
        return 0;
    case WM_CLOSE: g_done = 2; DestroyWindow(h); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

// title, cancel, default question in the game's language (settings_text_language)
static const WCHAR *OSK_TEXT[5][3] = {
    { L"Text input", L"Cancel", L"Enter text:" }, { L"Saisie", L"Annuler", L"Saisir un texte :" }, { L"Entrada de texto", L"Cancelar", L"Introducir texto:" },
    { L"Eingabe", L"Abbrechen", L"Text eingeben:" }, { L"Inserimento testo", L"Annulla", L"Inserisci il testo:" } };

static int ask_text(int maxlen) {
    const WCHAR **tx = OSK_TEXT[settings_text_language()];
    WNDCLASSW wc = { 0 };
    wc.lpfnWndProc = osk_proc;
    wc.hInstance = GetModuleHandleW(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"TennisOsk";
    RegisterClassW(&wc);
    HWND h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_DLGMODALFRAME, L"TennisOsk", tx[0],
                             WS_CAPTION | WS_SYSMENU | WS_VISIBLE, CW_USEDEFAULT, CW_USEDEFAULT, 420, 170,
                             NULL, NULL, wc.hInstance, NULL);
    HFONT font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HWND lbl = CreateWindowW(L"STATIC", g_prompt, WS_CHILD | WS_VISIBLE, 12, 10, 380, 36, h, NULL, wc.hInstance, NULL);
    HWND ed = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", g_text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                              12, 50, 380, 24, h, (HMENU)100, wc.hInstance, NULL);
    HWND ok = CreateWindowW(L"BUTTON", L"OK", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON, 212, 86, 86, 28,
                            h, (HMENU)IDOK, wc.hInstance, NULL);
    HWND ca = CreateWindowW(L"BUTTON", tx[1], WS_CHILD | WS_VISIBLE | WS_TABSTOP, 306, 86, 86, 28, h,
                            (HMENU)IDCANCEL, wc.hInstance, NULL);
    SendMessageW(lbl, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageW(ed, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageW(ok, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageW(ca, WM_SETFONT, (WPARAM)font, TRUE);
    SendMessageW(ed, EM_LIMITTEXT, maxlen > 0 ? maxlen : 127, 0);
    SendMessageW(ed, EM_SETSEL, 0, -1);
    SetFocus(ed);
    g_done = 0;
    MSG msg;
    while (!g_done && GetMessageW(&msg, NULL, 0, 0)) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN) { SendMessageW(h, WM_COMMAND, IDOK, 0); continue; }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE) { SendMessageW(h, WM_COMMAND, IDCANCEL, 0); continue; }
        if (!IsDialogMessageW(h, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    return g_done == 1;
}

static void sceUtilityOskInitStart(Ctx *c) {
    uint32_t p = A0;
    uint32_t data = RD32(p + 0x34);
    WCHAR desc[128], intext[128];
    read_u16str(RD32(data + OD_DESC), desc, 128);
    read_u16str(RD32(data + OD_INTEXT), intext, 128);
    int limit = (int)RD32(data + OD_OUTLIMIT);
    if (limit <= 0 || limit > 127) limit = 127;
    int ok = 1;
    if (g_osk_auto[0]) {
        MultiByteToWideChar(CP_UTF8, 0, g_osk_auto, -1, g_text, 128);
    } else {
        lstrcpynW(g_prompt, desc[0] ? desc : OSK_TEXT[settings_text_language()][2], 256);
        lstrcpynW(g_text, intext, 128);
        ok = ask_text(limit);
    }
    uint32_t out = RD32(data + OD_OUTTEXT);
    int n = 0;
    if (ok) for (; n < limit && g_text[n]; n++) WR16(out + n * 2, g_text[n]);
    else for (; n < limit && intext[n]; n++) WR16(out + n * 2, intext[n]);
    WR16(out + n * 2, 0);
    WR32(data + OD_RESULT, ok ? 2 : 1);  // 2 = changed, 1 = cancelled
    char utf8[256];
    WideCharToMultiByte(CP_UTF8, 0, ok ? g_text : intext, -1, utf8, sizeof(utf8), NULL, NULL);
    log_msg("OSK: '%s' -> '%s'%s", "", utf8, ok ? "" : " (cancelled)");
    WR32(p + 0x1C, 0);   // base.result
    WR32(p + 0x38, 0);   // state
    g_status = 1;
    RET(0);
}
static void sceUtilityOskUpdate(Ctx *c) { if (g_status == 2) g_status = 3; RET(0); }
static void sceUtilityOskShutdownStart(Ctx *c) { g_status = 4; RET(0); }
static void sceUtilityOskGetStatus(Ctx *c) {
    int s = g_status;
    RET(s);
    if (s == 1) g_status = 2;
    else if (s == 4) g_status = 0;
}

void osk_register(void) {
    static const HleReg regs[] = {
        { 0xF6269B82, sceUtilityOskInitStart }, { 0x4B85C861, sceUtilityOskUpdate },
        { 0x3DFAEBA9, sceUtilityOskShutdownStart }, { 0xF3F76017, sceUtilityOskGetStatus },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
