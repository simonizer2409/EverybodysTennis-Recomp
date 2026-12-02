// Remaining system libraries: utilities, RTC, UMD, power, modules, audio, SAS, ATRAC, net, font, PSMF.
// Many are stubs for now; they log on first use (see hle.c) or return plausible values.
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <windows.h>
#include "hle.h"
#include "log.h"
#include "settings.h"

static void ret0(Ctx *c) { RET(0); }
static void retneg(Ctx *c) { RET(0x80000001); }

// ---------------------------------------------------------------- UtilsForUser
static void sceKernelLibcTime(Ctx *c) {
    uint32_t t = (uint32_t)time(NULL);
    if (A0) WR32(A0, t);
    RET(t);
}
static void sceKernelLibcClock(Ctx *c) { RET((uint32_t)kernel_time_us()); }
static void sceKernelLibcGettimeofday(Ctx *c) {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    uint64_t t = (((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10 - 11644473600000000ull;
    if (A0) { WR32(A0, (uint32_t)(t / 1000000)); WR32(A0 + 4, (uint32_t)(t % 1000000)); }
    RET(0);
}

// ---------------------------------------------------------------- sceRtc
static uint64_t rtc_now_ticks(int local) {
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    if (local) { FILETIME lt; FileTimeToLocalFileTime(&ft, &lt); ft = lt; }
    uint64_t t = (((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime) / 10;  // us since 1601
    return t + 50491123200000000ull;  // PSP ticks are microseconds since 0001-01-01
}
static void write_datetime(uint32_t p, const SYSTEMTIME *s) {
    WR16(p, s->wYear); WR16(p + 2, s->wMonth); WR16(p + 4, s->wDay);
    WR16(p + 6, s->wHour); WR16(p + 8, s->wMinute); WR16(p + 10, s->wSecond);
    WR32(p + 12, s->wMilliseconds * 1000);
}
static void sceRtcGetCurrentClockLocalTime(Ctx *c) {
    SYSTEMTIME s;
    GetLocalTime(&s);
    write_datetime(A0, &s);
    RET(0);
}
static void sceRtcGetCurrentTick(Ctx *c) {
    uint64_t t = rtc_now_ticks(0);
    WR32(A0, (uint32_t)t); WR32(A0 + 4, (uint32_t)(t >> 32));
    RET(0);
}
static void sceRtcConvertUtcToLocalTime(Ctx *c) {
    uint64_t t = ((uint64_t)RD32(A0 + 4) << 32) | RD32(A0);
    TIME_ZONE_INFORMATION tz;
    GetTimeZoneInformation(&tz);
    t -= (int64_t)tz.Bias * 60 * 1000000;
    WR32(A1, (uint32_t)t); WR32(A1 + 4, (uint32_t)(t >> 32));
    RET(0);
}
static void sceRtcSetTick(Ctx *c) {
    uint64_t t = ((uint64_t)RD32(A1 + 4) << 32) | RD32(A1);
    uint64_t ft = (t - 50491123200000000ull) * 10;
    FILETIME f = { (DWORD)ft, (DWORD)(ft >> 32) };
    SYSTEMTIME s;
    FileTimeToSystemTime(&f, &s);
    write_datetime(A0, &s);
    RET(0);
}
static void sceRtcGetTick(Ctx *c) {
    SYSTEMTIME s = { 0 };
    s.wYear = (WORD)RD16(A0); s.wMonth = (WORD)RD16(A0 + 2); s.wDay = (WORD)RD16(A0 + 4);
    s.wHour = (WORD)RD16(A0 + 6); s.wMinute = (WORD)RD16(A0 + 8); s.wSecond = (WORD)RD16(A0 + 10);
    FILETIME f;
    SystemTimeToFileTime(&s, &f);
    uint64_t t = (((uint64_t)f.dwHighDateTime << 32) | f.dwLowDateTime) / 10 + 50491123200000000ull + RD32(A0 + 12);
    WR32(A1, (uint32_t)t); WR32(A1 + 4, (uint32_t)(t >> 32));
    RET(0);
}

// ---------------------------------------------------------------- sceUmdUser
static void sceUmdCheckMedium(Ctx *c) { RET(1); }
static void sceUmdGetDriveStat(Ctx *c) { RET(0x32); }  // inserted | ready | readable
static void sceUmdActivate(Ctx *c) { RET(0); }
static void sceUmdWaitDriveStat(Ctx *c) { RET(0); }

// ---------------------------------------------------------------- ModuleMgr: system libraries are HLE'd
static uint32_t g_next_mod = 0x2000;
static void sceKernelLoadModule(Ctx *c) {
    log_msg("LoadModule('%s') -> HLE", (const char *)ADDR(A0));
    RET(g_next_mod++);
}
static void sceKernelStartModule(Ctx *c) { if (T0) WR32(T0, 0); RET(A0); }
static void sceKernelGetModuleId(Ctx *c) { RET(0x1000); }
static void sceKernelGetModuleIdByAddress(Ctx *c) { RET(0x1000); }

// ---------------------------------------------------------------- sceUtility
static void sceUtilityGetSystemParamInt(Ctx *c) {
    uint32_t v = 0;
    switch (A0) {
    case 1: v = 0; break;   // adhoc channel
    case 2: v = 1; break;   // wlan power save
    case 3: v = 0; break;   // date format YYYYMMDD
    case 4: v = 1; break;   // time format 24h
    case 5: v = 60; break;  // timezone
    case 6: v = 0; break;   // daylight saving
    case 8: v = (uint32_t)settings_game_language(); break;   // language: 0 ja, 1 en, 2 fr, 3 es, 4 de, 5 it
    case 9: v = 1; break;   // button: cross = confirm
    default: break;
    }
    WR32(A1, v);
    RET(0);
}
static int g_dialog_status[8];
// generic dialog emulation: init -> status 2 (visible) -> after update 3 (finished) -> shutdown -> 0
static const char *k_dlg_names[] = { "msg", "osk", "netconf", "gameshare", "install" };
static void dlg_init(int k, Ctx *c) {
    g_dialog_status[k] = 2;
    if (k == 0) {
        // SceUtilityMsgDialogParams: mode @0x34, errorValue @0x38, message @0x3C, options @0x23C, buttonPressed @0x240
        uint32_t p = A0, mode = RD32(p + 0x34), opts = RD32(p + 0x23C);
        char msg[160];
        int i = 0;
        for (; i < 159; i++) { char ch = (char)RD8(p + 0x3C + i); if (!ch) break; msg[i] = ch == '\n' ? ' ' : ch; }
        msg[i] = 0;
        log_msg("MsgDialog mode %u err %08X opts %X: %s -> answering YES", mode, RD32(p + 0x38), opts, mode ? msg : "");
        WR32(p + 0x240, 1);  // PSP_UTILITY_MSGDIALOG_RESULT_YES
        WR32(p + 0x1C, 0);
    } else if (k == 4) {
        // game data install: the install source on the disc is PGD-encrypted, so the install is
        // reported as cancelled by the user; the game then keeps reading its data from the UMD
        static int logged;
        if (!logged++) log_msg("GamedataInstall '%s%s' -> cancelled (data stays on UMD)",
                               (const char *)ADDR(A0 + 0x34), (const char *)ADDR(A0 + 0x44));
        WR32(A0 + 0x1C, 1);  // base.result: cancelled
    } else if (k == 2) {
        void net_netconf_start(uint32_t params);
        net_netconf_start(A0);
    } else log_msg("Utility dialog '%s' started (auto-finished)", k_dlg_names[k]);
    RET(0);
}
static void dlg_update(int k, Ctx *c) { if (g_dialog_status[k] == 2) g_dialog_status[k] = 3; RET(0); }
static void dlg_shutdown(int k, Ctx *c) { g_dialog_status[k] = 4; RET(0); }
static void dlg_status(int k, Ctx *c) {
    int s = g_dialog_status[k];
    RET(s);
    if (s == 4) g_dialog_status[k] = 0;
    if (s == 1) g_dialog_status[k] = 2;
}
#define DLG(k, nm) \
    static void nm##Init(Ctx *c) { dlg_init(k, c); } \
    static void nm##Update(Ctx *c) { dlg_update(k, c); } \
    static void nm##Shutdown(Ctx *c) { dlg_shutdown(k, c); } \
    static void nm##Status(Ctx *c) { dlg_status(k, c); }
DLG(0, msg)
DLG(1, osk)
DLG(2, netconf)
DLG(3, gameshare)
DLG(4, install)

// savedata: report "no data" for loads, accept saves silently (to be implemented)
static void sceUtilitySavedataInitStart(Ctx *c) {
    uint32_t p = A0;
    uint32_t mode = RD32(p + 48);
    log_msg("Savedata mode %u game '%s' save '%s'", mode, (const char *)ADDR(p + 60), (const char *)ADDR(p + 76));
    WR32(p + 28, 0x80110307);  // result: no data
    g_dialog_status[5] = 2;
    RET(0);
}
static void savedataUpdate(Ctx *c) { dlg_update(5, c); }
static void savedataShutdown(Ctx *c) { dlg_shutdown(5, c); }
static void savedataStatus(Ctx *c) {
    // savedata runs without Update calls: advance visible -> finished on its own
    int s = g_dialog_status[5];
    RET(s);
    if (s == 2) g_dialog_status[5] = 3;
    else if (s == 4) g_dialog_status[5] = 0;
}
static void sceUtilityLoadModule(Ctx *c) { RET(0); }

// ---------------------------------------------------------------- net: no network available
static void netfail(Ctx *c) { RET(0x80410D01); }

// ---------------------------------------------------------------- misc
static void scePowerSetClockFrequency(Ctx *c) { RET(0); }
static void sceOpenPSIDGetOpenPSID(Ctx *c) { memset(ADDR(A0), 0x11, 16); RET(0); }
static void sceKernelGetGPI(Ctx *c) { RET(0); }

void misc_register(void) {
    static const HleReg regs[] = {
        { 0x27CC57F0, sceKernelLibcTime }, { 0x91E4F6A7, sceKernelLibcClock },
        { 0x71EC4271, sceKernelLibcGettimeofday }, { 0x79D1C3FA, ret0 }, { 0xB435DEC5, ret0 },
        { 0x3EE30821, ret0 }, { 0x34B9FA9E, ret0 }, { 0x37FB5C42, sceKernelGetGPI },
        { 0xE7C27D1B, sceRtcGetCurrentClockLocalTime }, { 0x3F7AD767, sceRtcGetCurrentTick },
        { 0x34885E0D, sceRtcConvertUtcToLocalTime }, { 0x7ED29E40, sceRtcSetTick }, { 0x6FF40ACC, sceRtcGetTick },
        { 0x46EBB729, sceUmdCheckMedium }, { 0x6B4A146C, sceUmdGetDriveStat }, { 0xC6183D47, sceUmdActivate },
        { 0x8EF08FCE, sceUmdWaitDriveStat }, { 0x4A9E5E29, sceUmdWaitDriveStat },
        { 0x977DE386, sceKernelLoadModule }, { 0x50F0C1EC, sceKernelStartModule },
        { 0xD1FF982A, ret0 }, { 0x2E0911AA, ret0 }, { 0x8F2DF740, ret0 },
        { 0xF0A26395, sceKernelGetModuleId }, { 0xD8B73127, sceKernelGetModuleIdByAddress },
        { 0xA5DA2406, sceUtilityGetSystemParamInt },
        { 0x2AD8E239, msgInit }, { 0x95FC253B, msgUpdate }, { 0x67AF3428, msgShutdown }, { 0x9A1C91D7, msgStatus },
        { 0xF6269B82, oskInit }, { 0x4B85C861, oskUpdate }, { 0x3DFAEBA9, oskShutdown }, { 0xF3F76017, oskStatus },
        { 0x4DB1E739, netconfInit }, { 0x91E70E35, netconfUpdate }, { 0xF88155F6, netconfShutdown }, { 0x6332AA39, netconfStatus },
        { 0xC492F751, gameshareInit }, { 0x7853182D, gameshareUpdate }, { 0xEFC6F80F, gameshareShutdown }, { 0x946963F3, gameshareStatus },
        { 0x32E32DCB, installShutdown }, { 0x4AECD179, installUpdate }, { 0xA5DA2406 + 0, sceUtilityGetSystemParamInt },
        { 0x2A2B3DE0, sceUtilityLoadModule }, { 0xE49BFE92, ret0 }, { 0x24AC31EB, installInit },
        { 0xB57E95D9, installStatus }, { 0x2A2B3DE0 + 0, sceUtilityLoadModule },
        { 0x04B7766E, ret0 }, { 0xDFA8BAF8, ret0 }, { 0xEBD177D6, scePowerSetClockFrequency },
        { 0x682A619B, ret0 }, { 0x874624D6, ret0 }, { 0x36AA6E91, ret0 },
        { 0xC69BEBCE, sceOpenPSIDGetOpenPSID }, { 0x08D98894, ret0 },
    };
    (void)retneg; (void)netfail;
    void net_register(void);
    net_register();  // sceNet*, sceWlan (net.c)
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
void font_register(void);

void savedata_register(void);
void utility_register(void) {
    savedata_register();
    void osk_register(void);
    osk_register();
    void psmf_register(void);
    psmf_register();
    font_register();
    (void)sceUtilitySavedataInitStart; (void)savedataUpdate; (void)savedataShutdown; (void)savedataStatus;
}
