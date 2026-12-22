// sceGe_user: display list processing. Drawing is delegated to the renderer (render.c).
#include <string.h>
#include "ge.h"
#include "hle.h"
#include "log.h"
#include "settings.h"

GeState g_ge;
uint32_t g_ge_call;     // target of the GE_CALL being executed, 0 outside (debugging)
uint64_t g_ge_time_us;  // host time spent executing display lists (performance stats)

typedef struct {
    int used;
    uint32_t start, pc, stall;
    int cbid;
    int done;
    uint32_t stack[32];
    int sp;
} GeList;

#define MAX_LISTS 64
static GeList g_lists[MAX_LISTS];
typedef struct { uint32_t signal_func, signal_arg, finish_func, finish_arg; int used; } GeCb;
static GeCb g_cbs[16];
static int g_last_list = -1;

void ge_init(void) { memset(&g_ge, 0, sizeof(g_ge)); render_init(); }

static uint32_t target_addr(uint32_t data) {
    return (((g_ge.regs[GE_BASE] << 8) & 0x0F000000u) | (data & 0x00FFFFFFu)) + g_ge.offset;
}

static void ge_callback(int cbid, int finish, uint32_t value, int listid) {
    if (cbid < 0 || cbid >= 16 || !g_cbs[cbid].used) return;
    uint32_t fn = finish ? g_cbs[cbid].finish_func : g_cbs[cbid].signal_func;
    uint32_t arg = finish ? g_cbs[cbid].finish_arg : g_cbs[cbid].signal_arg;
    if (!fn) return;
    uint32_t args[3] = { value, arg, (uint32_t)listid };
    kernel_call_guest(NULL, fn, 3, args);
}

// Runs a list until END, stall address or a FINISH.
static void run_list(int id) {
    GeList *l = &g_lists[id];
    int guard = 0;
    while (!l->done) {
        if (l->stall && (l->pc & 0x0FFFFFFF) == (l->stall & 0x0FFFFFFF)) { render_flush(); return; }
        uint32_t w = RD32(l->pc);
        uint32_t cmd = w >> 24, data = w & 0xFFFFFF;
        uint32_t cur = l->pc;
        l->pc += 4;
        if (++guard > 50000000) { log_msg("GE: runaway list at %08X", cur); l->done = 1; return; }
        if (g_fg_active && !(guard & 127)) platform_fg_tick();  // generated pictures keep their rhythm
        switch (cmd) {
        case GE_JUMP: l->pc = target_addr(data) & ~3u; break;
        case GE_BJUMP: if (!render_bbox_visible()) l->pc = target_addr(data) & ~3u; break;
        case GE_CALL:
            if (l->sp < 32) { l->stack[l->sp++] = l->pc; l->stack[l->sp++] = g_ge.offset; }
            l->pc = target_addr(data) & ~3u;
            g_ge_call = l->pc;
            break;
        case GE_RET:
            if (l->sp >= 2) { g_ge.offset = l->stack[--l->sp]; l->pc = l->stack[--l->sp]; }
            g_ge_call = 0;
            break;
        case GE_SIGNAL: {
            uint32_t next = RD32(l->pc);
            int behaviour = (data >> 16) & 0xFF;
            l->pc += 4;  // the END that follows
            if (behaviour == 0x10) {  // jump
                l->pc = (((data & 0xFFFF) << 16) | (next & 0xFFFF)) & ~3u;
            } else if (behaviour == 0x11) {  // call
                if (l->sp < 32) { l->stack[l->sp++] = l->pc; l->stack[l->sp++] = g_ge.offset; }
                l->pc = (((data & 0xFFFF) << 16) | (next & 0xFFFF)) & ~3u;
            } else if (behaviour == 0x12) {  // ret
                if (l->sp >= 2) { g_ge.offset = l->stack[--l->sp]; l->pc = l->stack[--l->sp]; }
            } else {
                ge_callback(l->cbid, 0, data & 0xFFFF, id);
            }
            break;
        }
        case GE_FINISH:
            l->pc += 4;  // END
            l->done = 1;
            render_flush();
            ge_callback(l->cbid, 1, data & 0xFFFF, id);
            return;
        case GE_END:
            l->done = 1;
            render_flush();
            return;
        case GE_OFFSETADDR: g_ge.offset = data << 8; g_ge.regs[cmd] = data; break;
        case GE_ORIGIN: g_ge.offset = cur; g_ge.regs[cmd] = data; break;
        default:
            ge_cmd(cmd, data, w);
            break;
        }
    }
}

static void sceGeListEnQueue(Ctx *c) {
    int id = -1;
    for (int i = 0; i < MAX_LISTS; i++) if (!g_lists[i].used || g_lists[i].done) { id = i; break; }
    if (id < 0) { RET(0x80000022); return; }
    GeList *l = &g_lists[id];
    memset(l, 0, sizeof(*l));
    l->used = 1;
    l->start = l->pc = A0 & 0x0FFFFFFF;
    l->stall = A1 & 0x0FFFFFFF;
    l->cbid = (int)A2;
    g_last_list = id;
    run_list(id);
    RET(id);
}
static void sceGeListEnQueueHead(Ctx *c) { sceGeListEnQueue(c); }
static void sceGeListUpdateStallAddr(Ctx *c) {
    int id = (int)A0;
    if (id < 0 || id >= MAX_LISTS || !g_lists[id].used) { RET(0x80000100); return; }
    uint32_t from = g_lists[id].pc;
    g_lists[id].stall = A1 & 0x0FFFFFFF;
    uint64_t t0 = kernel_time_us();
    run_list(id);
    uint64_t dt = kernel_time_us() - t0;
    g_ge_time_us += dt;
    static int slow_logged;
    if (dt > 100000 && slow_logged++ < 5) {
        log_msg("GE: slow list segment %08X-%08X took %llu ms", from, g_lists[id].pc, (unsigned long long)(dt / 1000));
        extern int g_ge_dump;
        g_ge_dump = 60;
    }
    RET(0);
}
static void sceGeListSync(Ctx *c) {
    int id = (int)A0;
    if (id < 0 || id >= MAX_LISTS) { RET(0x80000100); return; }
    GeList *l = &g_lists[id];
    if (A1 == 1) RET(l->done ? 0 : (l->stall && l->pc == l->stall ? 3 : 2));
    else RET(0);
}
static void sceGeDrawSync(Ctx *c) {
    if (A1 == 1 || A0 == 1) {
        for (int i = 0; i < MAX_LISTS; i++)
            if (g_lists[i].used && !g_lists[i].done) { RET(2); return; }
    }
    RET(0);
}
static void sceGeSetCallback(Ctx *c) {
    for (int i = 0; i < 16; i++) {
        if (!g_cbs[i].used) {
            g_cbs[i].used = 1;
            g_cbs[i].signal_func = RD32(A0);
            g_cbs[i].signal_arg = RD32(A0 + 4);
            g_cbs[i].finish_func = RD32(A0 + 8);
            g_cbs[i].finish_arg = RD32(A0 + 12);
            RET(i);
            return;
        }
    }
    RET(0x80000022);
}
static void sceGeUnsetCallback(Ctx *c) { if (A0 < 16) g_cbs[A0].used = 0; RET(0); }
static void sceGeEdramGetSize(Ctx *c) { RET(0x00200000); }
static void sceGeEdramGetAddr(Ctx *c) { RET(0x04000000); }
static void sceGeGetCmd(Ctx *c) { RET(A0 < 256 ? g_ge.regs[A0] : 0); }

void ge_register(void) {
    static const HleReg regs[] = {
        { 0xAB49E76A, sceGeListEnQueue }, { 0x1C0D95A6, sceGeListEnQueueHead },
        { 0xE0D68148, sceGeListUpdateStallAddr }, { 0x03444EB4, sceGeListSync },
        { 0xB287BD61, sceGeDrawSync }, { 0xA4FC06A4, sceGeSetCallback },
        { 0x05DB22CE, sceGeUnsetCallback }, { 0x1F6752AD, sceGeEdramGetSize },
        { 0xE47E40E4, sceGeEdramGetAddr }, { 0xDC93CFEF, sceGeGetCmd },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
