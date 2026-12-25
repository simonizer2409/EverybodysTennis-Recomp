// CPU context and helpers used by the generated code.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

typedef union { float f; uint32_t u; int32_t i; } FReg;

typedef struct Ctx {
    uint32_t r[32];
    uint32_t hi, lo;
    FReg f[32];
    uint32_t fcr31;
    int fpcond;
    FReg v[128];          // VFPU registers, index == 7-bit single register number
    uint32_t vctrl[16];   // VFPU control: 0 SPFX 1 TPFX 2 DPFX 3 CC 4 INF4 7 REV 8..15 RCX
    void *thread;         // owning HLE thread
} Ctx;

// ring buffer of recently entered guest functions (debugging aid, cheap enough to keep on)
extern uint32_t g_trace[256];
extern uint32_t g_trace_pos;
extern int g_fn_debug;            // --watch or --fncov
extern uint32_t g_watch_addr;   // --watch ADDR[:MINA2]: log calls of one guest function
void watch_hit(struct Ctx *c, uint32_t a);
extern uint16_t *g_fncov;         // --fncov: call counter per guest function (debugging)
// versus on one instance (versus.c)
extern uint32_t g_vs_after_sp;  // versus.c: waiting for a setter to return
void versus_after(struct Ctx *c);
void versus_hit(struct Ctx *c, uint32_t a);
// the functions versus.c wants to know about: a is a constant, so for all others nothing is left of this
#define VS_HOOK(a) ((a) == 0x0882DC00u || \
    (a) == 0x088AA7B8u || \
    (a) == 0x08A6164Cu || \
    (a) == 0x089E7F20u || \
    (a) == 0x0893B914u || \
    (a) == 0x088A54A8u || \
    (a) == 0x08980C50u || \
    (a) == 0x08981740u || \
    (a) == 0x089D1C98u || \
    (a) == 0x089BAACCu || \
    (a) == 0x089BA9C4u || \
    (a) == 0x089BB7FCu || \
    (a) == 0x0891D4D4u || \
    (a) == 0x08A15E3Cu || \
    (a) == 0x089CAADCu || \
    (a) == 0x08A61174u || \
    (a) == 0x08A628F4u || \
    (a) == 0x089039B0u || \
    (a) == 0x089F8C0Cu || \
    (a) == 0x089F9EC8u || \
    (a) == 0x08A019B0u)
#define TRACE_ENTER(a) do { g_trace[(g_trace_pos++) & 255] = (a); \
    if (__builtin_expect(g_fn_debug, 0)) { \
        if ((a) == g_watch_addr) watch_hit(c, (a)); \
        if (g_fncov) { uint16_t *fc_ = &g_fncov[((a) - 0x08800000u) >> 2]; if (*fc_ != 0xFFFF) (*fc_)++; } } \
    if (__builtin_expect(g_vs_after_sp, 0) && c->r[29] >= g_vs_after_sp) versus_after(c); \
    if (VS_HOOK(a)) versus_hit(c, (a)); } while (0)
void trace_dump(const char *why);
void hook_aspect(struct Ctx *c);  // native patches (patches.c, tools/recomp.py HOOKS)
void hook_aspect_x(struct Ctx *c);
void aspect_set(float ratio);
void hook_motion(struct Ctx *c);  // --trace-motion (patches.c)
void hook_portrait(int on);       // the game reads back what it draws (render.c)
void ps2char_portrait(uint32_t player, uint32_t px, uint32_t depth);  // ps2char.c
typedef struct { int32_t mot[2]; uint32_t data[2]; int loop[2]; float weight[2], time[2]; float m[16]; } PlayerAnim;
void player_seen(uint32_t obj);
uint32_t player_obj(int i);                     // players met by hook_motion, 0 = none
int player_anim(uint32_t obj, PlayerAnim *pa);  // 0 if the player has no model yet
const char *psp_motion_name(int32_t n);         // name in the game's motion table, "-" / "?" if none

typedef void (*GuestFn)(Ctx *c);
typedef struct { uint32_t addr; GuestFn fn; } FuncEntry;

extern uint8_t *g_mem;
#define ADDR(a) (g_mem + ((uint32_t)(a) & 0x1FFFFFFFu))

static inline uint32_t RD32(uint32_t a) { uint32_t v; memcpy(&v, ADDR(a), 4); return v; }
static inline uint32_t RD16(uint32_t a) { uint16_t v; memcpy(&v, ADDR(a), 2); return v; }
static inline uint32_t RD8(uint32_t a) { return *ADDR(a); }
static inline void WR32(uint32_t a, uint32_t v) { memcpy(ADDR(a), &v, 4); }
static inline void WR16(uint32_t a, uint32_t v) { uint16_t x = (uint16_t)v; memcpy(ADDR(a), &x, 2); }
static inline void WR8(uint32_t a, uint32_t v) { *ADDR(a) = (uint8_t)v; }

#define ROTR(x, n) ((uint32_t)(((x) >> ((n) & 31)) | ((x) << ((32 - ((n) & 31)) & 31))))
#define CLZ(x) ((x) ? (uint32_t)__builtin_clz(x) : 32u)
#define BSWAP32(x) __builtin_bswap32(x)
#define WSBH(x) ((((x) & 0x00FF00FFu) << 8) | (((x) >> 8) & 0x00FF00FFu))
#define HILO(c) (((uint64_t)(c)->hi << 32) | (c)->lo)

static inline uint32_t BITREV(uint32_t x) {
    uint32_t r = 0;
    for (int i = 0; i < 32; i++) { r = (r << 1) | (x & 1); x >>= 1; }
    return r;
}

static inline void op_div(Ctx *c, uint32_t a, uint32_t b) {
    int32_t x = (int32_t)a, y = (int32_t)b;
    if (y == 0) { c->lo = x < 0 ? 1 : 0xFFFFFFFFu; c->hi = a; return; }
    if (x == INT32_MIN && y == -1) { c->lo = 0x80000000u; c->hi = 0; return; }
    c->lo = (uint32_t)(x / y); c->hi = (uint32_t)(x % y);
}
static inline void op_divu(Ctx *c, uint32_t a, uint32_t b) {
    if (b == 0) { c->lo = 0xFFFFFFFFu; c->hi = a; return; }
    c->lo = a / b; c->hi = a % b;
}

static inline uint32_t op_lwl(uint32_t rt, uint32_t addr) {
    uint32_t shift = (addr & 3) * 8;
    uint32_t mem = RD32(addr & ~3u);
    return (rt & (0x00FFFFFFu >> shift)) | (mem << (24 - shift));
}
static inline uint32_t op_lwr(uint32_t rt, uint32_t addr) {
    uint32_t shift = (addr & 3) * 8;
    uint32_t mem = RD32(addr & ~3u);
    return (rt & (0xFFFFFF00u << (24 - shift))) | (mem >> shift);
}
static inline void op_swl(uint32_t addr, uint32_t rt) {
    uint32_t shift = (addr & 3) * 8;
    uint32_t mem = RD32(addr & ~3u);
    WR32(addr & ~3u, (mem & (0xFFFFFF00u << shift)) | (rt >> (24 - shift)));
}
static inline void op_swr(uint32_t addr, uint32_t rt) {
    uint32_t shift = (addr & 3) * 8;
    uint32_t mem = RD32(addr & ~3u);
    WR32(addr & ~3u, (mem & (0x00FFFFFFu >> (24 - shift))) | (rt << shift));
}

static inline uint32_t fsat_i(double d) {
    if (d != d) return 0x7FFFFFFFu;
    if (d >= 2147483647.0) return 0x7FFFFFFFu;
    if (d <= -2147483648.0) return 0x80000000u;
    return (uint32_t)(int32_t)d;
}
static inline uint32_t fcvt_round(float f) { return fsat_i(nearbyint((double)f)); }
static inline uint32_t fcvt_trunc(float f) { return fsat_i(trunc((double)f)); }
static inline uint32_t fcvt_ceil(float f) { return fsat_i(ceil((double)f)); }
static inline uint32_t fcvt_floor(float f) { return fsat_i(floor((double)f)); }
static inline uint32_t fcvt_w(Ctx *c, float f) {
    switch (c->fcr31 & 3) {
    case 0: return fcvt_round(f);
    case 1: return fcvt_trunc(f);
    case 2: return fcvt_ceil(f);
    default: return fcvt_floor(f);
    }
}
static inline int fcmp(float a, float b, int cond) {
    int un = (a != a) || (b != b);
    int eq = !un && a == b;
    int lt = !un && a < b;
    return ((cond & 1) && un) || ((cond & 2) && eq) || ((cond & 4) && lt);
}
static inline uint32_t fpu_cfc1(Ctx *c, int r) {
    if (r == 31) return (c->fcr31 & ~(1u << 23)) | (c->fpcond ? (1u << 23) : 0);
    if (r == 0) return 0x00003351u;
    return 0;
}
static inline void fpu_ctc1(Ctx *c, int r, uint32_t v) {
    if (r == 31) { c->fcr31 = v & 0x0181FFFFu; c->fpcond = (v >> 23) & 1; }
}

static inline int vfpu_cc(Ctx *c, int cc) { return (c->vctrl[3] >> cc) & 1; }

// loop back-edges count down a budget; when it runs out the runtime checks for due interrupts and
// higher-priority threads (emulates preemption of busy-wait loops)
extern int32_t g_poll_budget;
void cpu_poll(Ctx *c);
#define POLL(c) do { if (--g_poll_budget < 0) cpu_poll(c); } while (0)

void vfpu_exec(Ctx *c, uint32_t op);
void call_addr(Ctx *c, uint32_t addr);
void cpu_unknown(Ctx *c, uint32_t op, uint32_t pc);
void cpu_break(Ctx *c, uint32_t pc);
void hle_syscall_raw(Ctx *c, uint32_t code, uint32_t pc);
