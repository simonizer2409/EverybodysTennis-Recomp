// Game controllers: XInput pads and Sony controllers (DualSense, DualSense Edge, DualShock 4) read
// directly over HID, so no extra driver or Steam is needed. Controllers are numbered in a fixed order
// (XInput slots first, then Sony controllers by device path): controller 1 plays for player 1,
// controller 2 for player 2. Both game instances enumerate the same way, so they agree.
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <xinput.h>
#include <tlhelp32.h>
#include "hle.h"
#include "log.h"
#include "pad.h"

static DWORD(WINAPI *pXInputGetState)(DWORD, XINPUT_STATE *);

typedef struct {
    char path[512];
    HANDLE h;
    int kind;  // 1 DualSense, 2 DualShock 4
    volatile LONG alive;
    PadState st;
} SonyPad;
#define MAX_SONY 4
static SonyPad g_sony[MAX_SONY];
static int g_nsony;
static CRITICAL_SECTION g_pcs;
// DS4Windows (and similar tools) pass Sony controllers on as virtual Xbox pads while the real device
// stays visible over HID: the same controller would count twice. While such a tool runs and Xbox pads
// are present, only the Xbox pads are used.
static volatile LONG g_remapper;

static int remapper_running(void) {
    static const char *names[] = { "DS4Windows.exe", "DSX.exe", "DualSenseX.exe", "DS4Tool.exe" };
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32 pe = { sizeof(pe) };
    int found = 0;
    for (BOOL ok = Process32First(s, &pe); ok && !found; ok = Process32Next(s, &pe))
        for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); i++)
            if (!_stricmp(pe.szExeFile, names[i])) found = 1;
    CloseHandle(s);
    return found;
}

enum { B_SELECT = 0x1, B_START = 0x8, B_UP = 0x10, B_RIGHT = 0x20, B_DOWN = 0x40, B_LEFT = 0x80,
       B_L = 0x100, B_R = 0x200, B_TRIANGLE = 0x1000, B_CIRCLE = 0x2000, B_CROSS = 0x4000, B_SQUARE = 0x8000 };

static uint32_t hat(int h) {
    static const uint32_t t[8] = { B_UP, B_UP | B_RIGHT, B_RIGHT, B_DOWN | B_RIGHT, B_DOWN, B_DOWN | B_LEFT, B_LEFT, B_UP | B_LEFT };
    return h < 8 ? t[h] : 0;
}

// b0: hat + face buttons, b1: shoulders/options, sticks and triggers
static void decode(PadState *s, uint8_t lx, uint8_t ly, uint8_t b0, uint8_t b1, uint8_t l2, uint8_t r2) {
    uint32_t b = hat(b0 & 15);
    if (b0 & 0x10) b |= B_SQUARE;
    if (b0 & 0x20) b |= B_CROSS;
    if (b0 & 0x40) b |= B_CIRCLE;
    if (b0 & 0x80) b |= B_TRIANGLE;
    if (b1 & 0x01) b |= B_L;
    if (b1 & 0x02) b |= B_R;
    if (b1 & 0x10) b |= B_SELECT;  // Create / Share
    if (b1 & 0x20) b |= B_START;   // Options
    s->raw = b;
    if (l2 > 64) s->raw |= PR_L2;
    if (r2 > 64) s->raw |= PR_R2;
    if (b1 & 0x40) s->raw |= PR_L3;
    if (b1 & 0x80) s->raw |= PR_R3;
    if (l2 > 64) b |= B_L;
    if (r2 > 64) b |= B_R;
    s->buttons = b;
    s->lx = lx;
    s->ly = ly;
    s->connected = 1;
}

static void parse_report(SonyPad *p, const uint8_t *r, DWORD n) {
    PadState s = { 0 };
    if (p->kind == 1) {  // DualSense
        if (r[0] == 0x01 && n >= 64) decode(&s, r[1], r[2], r[8], r[9], r[5], r[6]);             // USB
        else if (r[0] == 0x31 && n >= 12) decode(&s, r[2], r[3], r[9], r[10], r[6], r[7]);       // Bluetooth, full
        else if (r[0] == 0x01 && n >= 10) decode(&s, r[1], r[2], r[5], r[6], r[8], r[9]);        // Bluetooth, simple
        else return;
    } else {  // DualShock 4
        if (r[0] == 0x01 && n >= 10) decode(&s, r[1], r[2], r[5], r[6], r[8], r[9]);             // USB / BT simple
        else if (r[0] == 0x11 && n >= 12) decode(&s, r[3], r[4], r[7], r[8], r[10], r[11]);      // Bluetooth, full
        else return;
    }
    EnterCriticalSection(&g_pcs);
    p->st = s;
    LeaveCriticalSection(&g_pcs);
}

static DWORD WINAPI sony_reader(LPVOID arg) {
    SonyPad *p = (SonyPad *)arg;
    uint8_t buf[128];
    OVERLAPPED ov = { 0 };
    ov.hEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
    for (;;) {
        DWORD got = 0;
        ResetEvent(ov.hEvent);
        if (!ReadFile(p->h, buf, sizeof(buf), &got, &ov)) {
            if (GetLastError() != ERROR_IO_PENDING) break;
            if (WaitForSingleObject(ov.hEvent, 1000) == WAIT_TIMEOUT) { CancelIo(p->h); continue; }
            if (!GetOverlappedResult(p->h, &ov, &got, FALSE)) break;
        }
        if (got) parse_report(p, buf, got);
    }
    EnterCriticalSection(&g_pcs);
    memset(&p->st, 0, sizeof(p->st));
    InterlockedExchange(&p->alive, 0);
    LeaveCriticalSection(&g_pcs);
    CloseHandle(p->h);
    CloseHandle(ov.hEvent);
    return 0;
}

// (re)scan for Sony controllers; keeps the order sorted by device path
static void sony_scan(void) {
    GUID hid;
    HidD_GetHidGuid(&hid);
    HDEVINFO set = SetupDiGetClassDevsA(&hid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA ifd = { sizeof(ifd) };
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, NULL, &hid, i, &ifd); i++) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailA(set, &ifd, NULL, 0, &need, NULL);
        SP_DEVICE_INTERFACE_DETAIL_DATA_A *det = malloc(need);
        det->cbSize = sizeof(*det);
        if (!SetupDiGetDeviceInterfaceDetailA(set, &ifd, det, need, NULL, NULL)) { free(det); continue; }
        int known = 0;
        for (int k = 0; k < g_nsony; k++) if (g_sony[k].alive && !_stricmp(g_sony[k].path, det->DevicePath)) known = 1;
        if (!known) {
            HANDLE h = CreateFileA(det->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                                   OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
            if (h == INVALID_HANDLE_VALUE)
                h = CreateFileA(det->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                                FILE_FLAG_OVERLAPPED, NULL);
            if (h != INVALID_HANDLE_VALUE) {
                HIDD_ATTRIBUTES at = { sizeof(at) };
                int kind = 0;
                if (HidD_GetAttributes(h, &at) && at.VendorID == 0x054C) {
                    if (at.ProductID == 0x0CE6 || at.ProductID == 0x0DF2) kind = 1;
                    else if (at.ProductID == 0x05C4 || at.ProductID == 0x09CC || at.ProductID == 0x0BA0) kind = 2;
                }
                // only the game-pad collection (usage page 1, usage 5)
                PHIDP_PREPARSED_DATA pp;
                if (kind && HidD_GetPreparsedData(h, &pp)) {
                    HIDP_CAPS caps;
                    if (HidP_GetCaps(pp, &caps) != HIDP_STATUS_SUCCESS || caps.UsagePage != 1 || caps.Usage != 5) kind = 0;
                    HidD_FreePreparsedData(pp);
                }
                int slot = -1;
                for (int k = 0; k < MAX_SONY && kind; k++) if (!g_sony[k].alive) { slot = k; break; }
                if (kind && slot >= 0) {
                    SonyPad *p = &g_sony[slot];
                    memset(p, 0, sizeof(*p));
                    strncpy(p->path, det->DevicePath, sizeof(p->path) - 1);
                    p->h = h;
                    p->kind = kind;
                    p->alive = 1;
                    if (slot >= g_nsony) g_nsony = slot + 1;
                    CreateThread(NULL, 0, sony_reader, p, 0, NULL);
                    log_msg("pad: %s connected", kind == 1 ? "DualSense" : "DualShock 4");
                } else CloseHandle(h);
            }
        }
        free(det);
    }
    SetupDiDestroyDeviceInfoList(set);
}

static DWORD WINAPI scanner(LPVOID arg) {
    (void)arg;
    for (;;) {
        LONG r = remapper_running();
        if (r != g_remapper) {
            InterlockedExchange(&g_remapper, r);
            if (r) log_msg("pad: DS4Windows or similar is running - Sony controllers are read as Xbox pads");
        }
        sony_scan();
        Sleep(2000);
    }
    return 0;
}

void pad_init(void) {
    InitializeCriticalSection(&g_pcs);
    HMODULE xi = LoadLibraryA("xinput1_4.dll");
    if (!xi) xi = LoadLibraryA("xinput9_1_0.dll");
    if (xi) pXInputGetState = (DWORD(WINAPI *)(DWORD, XINPUT_STATE *))GetProcAddress(xi, "XInputGetState");
    sony_scan();
    CreateThread(NULL, 0, scanner, NULL, 0, NULL);
}

static void xinput_state(const XINPUT_STATE *x, PadState *s) {
    WORD w = x->Gamepad.wButtons;
    uint32_t b = 0;
    if (w & XINPUT_GAMEPAD_DPAD_UP) b |= B_UP;
    if (w & XINPUT_GAMEPAD_DPAD_DOWN) b |= B_DOWN;
    if (w & XINPUT_GAMEPAD_DPAD_LEFT) b |= B_LEFT;
    if (w & XINPUT_GAMEPAD_DPAD_RIGHT) b |= B_RIGHT;
    if (w & XINPUT_GAMEPAD_A) b |= B_CROSS;
    if (w & XINPUT_GAMEPAD_B) b |= B_CIRCLE;
    if (w & XINPUT_GAMEPAD_X) b |= B_SQUARE;
    if (w & XINPUT_GAMEPAD_Y) b |= B_TRIANGLE;
    if (w & XINPUT_GAMEPAD_START) b |= B_START;
    if (w & XINPUT_GAMEPAD_BACK) b |= B_SELECT;
    if (w & XINPUT_GAMEPAD_LEFT_SHOULDER) b |= B_L;
    if (w & XINPUT_GAMEPAD_RIGHT_SHOULDER) b |= B_R;
    s->raw = b;
    if (x->Gamepad.bLeftTrigger > 64) { s->raw |= PR_L2; b |= B_L; }
    if (x->Gamepad.bRightTrigger > 64) { s->raw |= PR_R2; b |= B_R; }
    if (w & XINPUT_GAMEPAD_LEFT_THUMB) s->raw |= PR_L3;
    if (w & XINPUT_GAMEPAD_RIGHT_THUMB) s->raw |= PR_R3;
    s->buttons = b;
    s->lx = (uint8_t)((x->Gamepad.sThumbLX + 32768) >> 8);
    s->ly = (uint8_t)(255 - ((x->Gamepad.sThumbLY + 32768) >> 8));
    s->connected = 1;
}

// controller number `index` (0 = first) in the fixed order
int pad_read(int index, PadState *out) {
    memset(out, 0, sizeof(*out));
    out->lx = out->ly = 128;
    int n = 0;
    if (pXInputGetState) {
        static DWORD next_probe[4];
        for (DWORD i = 0; i < 4; i++) {
            // probing empty XInput slots is slow: retry them only every 2 s
            if (next_probe[i] && GetTickCount() < next_probe[i]) continue;
            XINPUT_STATE x;
            if (pXInputGetState(i, &x) != ERROR_SUCCESS) { next_probe[i] = GetTickCount() + 2000; continue; }
            next_probe[i] = 0;
            if (n++ == index) {
                xinput_state(&x, out);
                snprintf(out->id, sizeof(out->id), "xbox%d", (int)i + 1);
                return 1;
            }
        }
    }
    if (g_remapper && n > 0) return 0;  // see g_remapper
    EnterCriticalSection(&g_pcs);
    for (int k = 0; k < g_nsony; k++) {
        if (!g_sony[k].alive) continue;
        if (n++ == index) {
            *out = g_sony[k].st;
            if (!out->connected) { out->lx = out->ly = 128; }
            out->connected = 1;
            out->kind = g_sony[k].kind;
            uint32_t h = 2166136261u;  // the device path tells two equal controllers apart
            for (const char *q = g_sony[k].path; *q; q++) h = (h ^ (uint8_t)(*q | 32)) * 16777619u;
            snprintf(out->id, sizeof(out->id), "sony-%08x", (unsigned)h);
            LeaveCriticalSection(&g_pcs);
            return 1;
        }
    }
    LeaveCriticalSection(&g_pcs);
    return 0;
}

int pad_count(void) {
    int n = 0;
    PadState s;
    while (n < 8 && pad_read(n, &s)) n++;
    return n;
}
