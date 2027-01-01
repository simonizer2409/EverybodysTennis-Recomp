// sceDisplay + sceCtrl
#include <string.h>
#include "hle.h"
#include "log.h"
#include "versus.h"
#include "settings.h"

static uint32_t g_fb_addr = 0x04000000, g_fb_stride = 512, g_fb_fmt = 3;
static uint32_t g_ctrl_prev;

int g_force_court = -1;  // --court N: every match is on this court (debugging)
static int g_presents;
static void present(void) {
    void memsnap_check(void);
    memsnap_check();
    if (g_force_court >= 0) WR8(0x08B51B84u, (uint8_t)g_force_court);  // match settings, see ENTRY_KEEP in versus.c
    if (g_presents++ % 600 == 0 && g_debug) log_msg("present #%d fb=%08X stride=%u fmt=%u", g_presents, g_fb_addr, g_fb_stride, g_fb_fmt);
    platform_present(g_fb_addr, (int)g_fb_stride, (int)g_fb_fmt);
}

// --debug: once per second, how often the game waits for vblank and flips (frame pacing)
static int g_n_vbs, g_n_vb, g_n_flip, g_n_late;
uint32_t g_flips;  // frames shown so far (sceDisplaySetFrameBuf)
static uint32_t g_ra_vbs, g_ra_vb;
static void pacing_stat(void) {
    static uint64_t t0;
    uint64_t now = kernel_time_us();
    if (!t0) t0 = now;
    if (now - t0 < 1000000) return;
    if (g_debug) log_msg("pacing: %d WaitVblankStart (ra %08X), %d WaitVblank (ra %08X), %d flips, %d late", g_n_vbs, g_ra_vbs, g_n_vb, g_ra_vb, g_n_flip, g_n_late);
    g_n_vbs = g_n_vb = g_n_flip = g_n_late = 0;
    t0 = now;
}

static void sceDisplaySetMode(Ctx *c) { RET(0); }
uint64_t g_match_seen;           // versus.c: a match runs
static int match_on(void) { return g_gpu && kernel_time_us() - g_match_seen < 300000 && !kernel_fast_loading() && fg_saving(); }  // with generated pictures
static void sceDisplaySetFrameBuf(Ctx *c) {
    if (A0) { g_fb_addr = A0; g_fb_stride = A1; g_fb_fmt = A2; }
    g_n_flip++;
    g_flips++;
    if (match_on()) present();  // at once: shown after the next one is drawn, the pictures would come in pairs
    RET(0);
}
static void sceDisplayGetFrameBuf(Ctx *c) {
    if (A0) WR32(A0, g_fb_addr);
    if (A1) WR32(A1, g_fb_stride);
    if (A2) WR32(A2, g_fb_fmt);
    RET(0);
}
// The game shows a picture every two vblanks (its interrupt counts them) and always waits for at least one more. A picture
// that is late by a millisecond would so take three: 20 pictures per second instead of 29. It goes on at once instead.
#define PACE_WAIT 0x088582CCu   // where the game waits, returned to
#define PACE_COUNT 0x08B2141Cu  // vblanks since the last picture
static int pace_late(uint32_t ra) {
    static int row, debt;
    if (ra == PACE_WAIT && match_on()) {  // a quick picture makes up for the time the ones before it took too long
        int n = (int)RD32(PACE_COUNT);
        if (n > 2) { debt += n - 2; if (debt > 2) debt = 2; }
        else if (n == 1 && debt > 0) { debt--; WR32(PACE_COUNT, 2); g_n_late++; return 1; }
    } else debt = 0;
    if (ra != PACE_WAIT || RD32(PACE_COUNT) < 2 || ++row > 8) { row = 0; return 0; }  // now and then a real wait: threads of low priority need time as well
    g_n_late++;
    return 1;
}
static void sceDisplayWaitVblankStart(Ctx *c) {
    g_n_vbs++; g_ra_vbs = c->r[31]; pacing_stat(); present();
    if (!pace_late(c->r[31])) kernel_wait_vblank(c, 0);
    RET(0);
}
static void sceDisplayWaitVblankStartCB(Ctx *c) { present(); kernel_wait_vblank(c, 1); RET(0); }
static void sceDisplayWaitVblank(Ctx *c) { g_n_vb++; g_ra_vb = c->r[31]; pacing_stat(); present(); kernel_wait_vblank(c, 0); RET(0); }
static void sceDisplayGetVcount(Ctx *c) { RET(kernel_vblank_count()); }
static void sceDisplayGetAccumulatedHcount(Ctx *c) { RET((uint32_t)(kernel_time_us() * 286 / 16683)); }

static void fill_ctrl(uint32_t p) {
    uint8_t x, y;
    if (g_ctrl_pad2) platform_analog_p2(&x, &y);
    else platform_analog(&x, &y);
    WR32(p + 0, (uint32_t)kernel_time_us());
    WR32(p + 4, g_ctrl_pad2 ? platform_buttons_p2() : platform_buttons());
    WR8(p + 8, x);
    WR8(p + 9, y);
    for (int i = 10; i < 16; i++) WR8(p + i, 0);
}
static void sceCtrlSetSamplingCycle(Ctx *c) { RET(0); }
static void sceCtrlSetSamplingMode(Ctx *c) { RET(1); }
static void sceCtrlReadBufferPositive(Ctx *c) {
    int n = (int)A1;
    static int logged;
    if (g_debug && logged < 3) { logged++; log_msg("ctrl: read buffer %08X n %d (ra %08X)", A0, n, c->r[31]); }
    if (n < 1) n = 1;
    for (int i = 0; i < n; i++) fill_ctrl(A0 + 16 * i);
    RET(n);
}
static void sceCtrlPeekBufferPositive(Ctx *c) { sceCtrlReadBufferPositive(c); }
static void sceCtrlReadLatch(Ctx *c) {
    static int logged;
    if (g_debug && logged < 3) { logged++; log_msg("ctrl: read latch %08X (ra %08X)", A0, c->r[31]); }
    uint32_t b = platform_buttons();
    WR32(A0 + 0, b & ~g_ctrl_prev);
    WR32(A0 + 4, ~b & g_ctrl_prev);
    WR32(A0 + 8, b);
    WR32(A0 + 12, ~b);
    g_ctrl_prev = b;
    RET(1);
}

void gfx_register(void) {
    static const HleReg regs[] = {
        { 0x0E20F177, sceDisplaySetMode }, { 0x289D82FE, sceDisplaySetFrameBuf },
        { 0xEEDA2E54, sceDisplayGetFrameBuf }, { 0x984C27E7, sceDisplayWaitVblankStart },
        { 0x46F186C3, sceDisplayWaitVblankStartCB }, { 0x36CDFADE, sceDisplayWaitVblank },
        { 0x9C6EAAD7, sceDisplayGetVcount }, { 0x210EAB3A, sceDisplayGetAccumulatedHcount },
        { 0x6A2774F3, sceCtrlSetSamplingCycle }, { 0x1F4011E6, sceCtrlSetSamplingMode },
        { 0x1F803938, sceCtrlReadBufferPositive }, { 0x3A622550, sceCtrlPeekBufferPositive },
        { 0x0B588501, sceCtrlReadLatch },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
