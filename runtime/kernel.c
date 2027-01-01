// Kernel HLE: cooperative PSP thread scheduler on Win32 fibers, sync objects, time, interrupts.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <mmsystem.h>
#include "hle.h"
#ifdef __ANDROID__
#include <unistd.h>
#endif
#include "log.h"
#include "settings.h"

enum { TS_READY = 1, TS_WAIT = 2, TS_SUSPEND = 4, TS_DORMANT = 8, TS_DEAD = 16 };

struct Thread {
    uint32_t uid;
    char name[32];
    int prio, initprio;
    int status;
    uint32_t entry, stacksize, stackaddr, attr, gp;
    Ctx ctx;
    LPVOID fiber;
    uint32_t argsize, argp;
    // waiting
    WaitPred pred;
    void *predarg;
    uint64_t timeout_at;  // 0 = none
    int timed_out;
    int cb_wait;          // callbacks may run while waiting
    int exit_status;
    int wakeups;
    int suspended;
    int seq;              // round robin ordering
    uint64_t cpu_us;      // host time spent running (since the last thread dump)
    uint32_t switches;
    void (*host_fn)(Ctx *c, void *arg);  // host-side thread body (system threads such as ad-hoc matching)
    void *host_arg;
    Thread *next;
};

static Thread *g_threads;
static Thread *g_cur;
static LPVOID g_sched_fiber;
static uint32_t g_next_uid = 0x100;
static int g_seq;
static LARGE_INTEGER g_qpf, g_qpc0;
static uint64_t g_next_vblank;
static int g_vblank_count;
static Ctx g_intr_ctx;
static uint32_t g_intr_stack;

#define VBLANK_US 16683ull

uint32_t kernel_alloc_uid(void) { return g_next_uid++; }
Thread *kernel_current(void) { return g_cur; }
int kernel_vblank_count(void) { return g_vblank_count; }

static uint64_t g_pause_us, g_skip_us;  // g_skip_us: waiting time left out by fast loading
volatile int g_paused;
void kernel_add_pause(uint64_t us) { g_pause_us += us; }
uint64_t kernel_time_us(void) {
    LARGE_INTEGER n;
    QueryPerformanceCounter(&n);
    return (uint64_t)((n.QuadPart - g_qpc0.QuadPart) * 1000000ull / (uint64_t)g_qpf.QuadPart) - g_pause_us + g_skip_us;
}

// Fast loading: while the game reads from the disc, nothing is audible and no movie runs, the guest clock
// jumps over the time in which every guest thread only waits.
static uint64_t g_disc_read_us;
uint64_t g_idle_us, g_movie_us;
void kernel_note_disc_read(void) { g_disc_read_us = kernel_time_us(); }
uint64_t g_turbo_us;  // --turbo N: no waiting before this time (debugging)
int kernel_fast_loading(void) {
    if (g_turbo_us && kernel_time_us() < g_turbo_us) return 1;
    if (!g_cfg.fastload || !g_disc_read_us) return 0;
    uint64_t now = kernel_time_us();
    if (now - g_disc_read_us > 100000) return 0;
    if (g_movie_us && now - g_movie_us < 500000) return 0;
    return GetTickCount() - g_loud_tick > 250;
}

static Thread *find_thread(uint32_t uid) {
    for (Thread *t = g_threads; t; t = t->next)
        if (t->uid == uid) return t;
    return NULL;
}

// ---------------------------------------------------------------- generic object table

typedef enum { OBJ_SEMA = 1, OBJ_EVF, OBJ_CB, OBJ_FPL, OBJ_MPP, OBJ_LWMUTEX } ObjType;
typedef struct Obj {
    uint32_t uid;
    ObjType type;
    char name[32];
    uint32_t attr;
    int a, b;            // sema: count/max ; evf: bits ; cb: notify count
    uint32_t u1, u2, u3; // cb: func,arg,thread ; fpl: base,blocksize,count ; mpp: base,size
    uint8_t *used;       // fpl block usage
    uint8_t *buf;        // mpp ring buffer
    uint32_t head, fill;
    struct Obj *next;
} Obj;
static Obj *g_objs;

static Obj *obj_new(ObjType t, const char *name) {
    Obj *o = calloc(1, sizeof(Obj));
    o->uid = kernel_alloc_uid();
    o->type = t;
    if (name) strncpy(o->name, name, 31);
    o->next = g_objs;
    g_objs = o;
    return o;
}
static Obj *obj_get(uint32_t uid, ObjType t) {
    for (Obj *o = g_objs; o; o = o->next)
        if (o->uid == uid && o->type == t) return o;
    return NULL;
}
static void obj_del(uint32_t uid) {
    for (Obj **p = &g_objs; *p; p = &(*p)->next)
        if ((*p)->uid == uid) { Obj *o = *p; *p = o->next; free(o->used); free(o->buf); free(o); return; }
}

// ---------------------------------------------------------------- interrupts

typedef struct { uint32_t handler, arg; int enabled; } SubIntr;
static SubIntr g_vblank_handlers[32];

static void run_intr(uint32_t addr, uint32_t a0, uint32_t a1, uint32_t a2) {
    Ctx *c = &g_intr_ctx;
    memset(c->r, 0, sizeof(c->r));
    c->r[4] = a0; c->r[5] = a1; c->r[6] = a2;
    c->r[28] = g_mod_gp;
    c->r[29] = g_intr_stack;
    c->thread = NULL;
    Thread *save = g_cur;
    call_addr(c, addr);
    g_cur = save;
}

uint32_t kernel_call_guest(Ctx *c, uint32_t addr, int nargs, const uint32_t *args) {
    if (!c) {
        // called from scheduler/interrupt context
        Ctx *ic = &g_intr_ctx;
        memset(ic->r, 0, sizeof(ic->r));
        for (int i = 0; i < nargs && i < 8; i++) ic->r[4 + i] = args[i];
        ic->r[28] = g_mod_gp;
        ic->r[29] = g_intr_stack;
        call_addr(ic, addr);
        return ic->r[2];
    }
    Ctx save = *c;
    for (int i = 0; i < nargs && i < 8; i++) c->r[4 + i] = args[i];
    c->r[29] -= 64;
    call_addr(c, addr);
    uint32_t v0 = c->r[2];
    Ctx *keep = c;
    uint32_t r2 = v0;
    *keep = save;
    return r2;
}

static void do_vblank(void) {
    g_vblank_count++;
    for (int i = 0; i < 32; i++)
        if (g_vblank_handlers[i].handler && g_vblank_handlers[i].enabled)
            run_intr(g_vblank_handlers[i].handler, i, g_vblank_handlers[i].arg, 0);
}

// ---------------------------------------------------------------- callbacks

static int run_callbacks(Thread *t) {
    int ran = 0;
    for (Obj *o = g_objs; o; o = o->next) {
        if (o->type == OBJ_CB && o->u3 == t->uid && o->a > 0) {
            int cnt = o->a;
            uint32_t notifyarg = (uint32_t)o->b;
            o->a = 0;
            uint32_t args[3] = { (uint32_t)cnt, notifyarg, o->u2 };
            kernel_call_guest(&t->ctx, o->u1, 3, args);
            ran++;
        }
    }
    return ran;
}

// ---------------------------------------------------------------- scheduling core

static void switch_to_sched(void) {
    SwitchToFiber(g_sched_fiber);
}

void kernel_yield_to_scheduler(void) {
    if (g_cur) switch_to_sched();
}

void kernel_block_until(Ctx *c, WaitPred pred, void *arg, uint64_t timeout_us, int *timed_out) {
    Thread *t = (Thread *)c->thread;
    if (!t) fatal("blocking call outside of a thread");
    if (pred && pred(arg)) { if (timed_out) *timed_out = 0; return; }
    t->pred = pred;
    t->predarg = arg;
    t->timeout_at = timeout_us ? kernel_time_us() + timeout_us : 0;
    t->timed_out = 0;
    t->status = TS_WAIT;
    switch_to_sched();
    if (timed_out) *timed_out = t->timed_out;
    if (t->cb_wait) run_callbacks(t);
}

void kernel_wake_check(void) {
    // let the scheduler run a higher priority thread that may have become ready
    if (!g_cur) return;
    for (Thread *t = g_threads; t; t = t->next) {
        if (t == g_cur) continue;
        if (t->prio < g_cur->prio && (t->status == TS_READY || (t->status == TS_WAIT && t->pred && t->pred(t->predarg)))) {
            if (t->status == TS_WAIT) { t->status = TS_READY; t->pred = NULL; }
            switch_to_sched();
            return;
        }
    }
}

int32_t g_poll_budget = 4096;

// Called from loop back-edges in generated code: if a vblank is due or a higher-priority thread can
// run, give control to the scheduler as a hardware interrupt would. The thread stays ready.
void cpu_poll(Ctx *c) {
    g_poll_budget = 4096;
    Thread *t = (Thread *)c->thread;
    if (!t || t != g_cur) return;
    if (g_fg_active) platform_fg_tick();
    uint64_t now = kernel_time_us();
    int need = now >= g_next_vblank;
    for (Thread *w = g_threads; w && !need; w = w->next) {
        if (w == t || w->prio >= t->prio || w->suspended) continue;
        if (w->status == TS_READY) need = 1;
        else if (w->status == TS_WAIT) {
            if (w->timeout_at && now >= w->timeout_at) need = 1;
            else if (w->pred && w->pred(w->predarg)) { w->status = TS_READY; w->pred = NULL; need = 1; }
        }
    }
    if (need) switch_to_sched();
}

static VOID CALLBACK thread_fiber(LPVOID p) {
    Thread *t = (Thread *)p;
    Ctx *c = &t->ctx;
    if (t->host_fn) t->host_fn(c, t->host_arg);
    else call_addr(c, t->entry);
    // returned from entry: thread exit
    t->exit_status = (int)c->r[2];
    t->status = TS_DORMANT;
    log_msg("thread '%s' returned (%d)", t->name, t->exit_status);
    for (;;) switch_to_sched();
}

static void thread_prepare(Thread *t, uint32_t argsize, uint32_t argp) {
    Ctx *c = &t->ctx;
    memset(c, 0, sizeof(*c));
    for (int i = 0; i < 128; i++) c->v[i].u = 0;
    c->vctrl[0] = 0xE4; c->vctrl[1] = 0xE4;
    c->thread = t;
    // fill stack with 0xFF like the real kernel; the top 0x100 bytes are the thread context block
    // that $k0 points to (libc keeps per-thread data there)
    memset(ADDR(t->stackaddr), 0xFF, t->stacksize);
    uint32_t k0 = t->stackaddr + t->stacksize - 0x100;
    memset(ADDR(k0), 0, 0x100);
    WR32(k0 + 0xC0, t->uid);
    WR32(k0 + 0xC8, t->stackaddr);
    WR32(k0 + 0xF8, 0xFFFFFFFFu);
    WR32(k0 + 0xFC, 0xFFFFFFFFu);
    c->r[26] = k0;
    uint32_t sp = k0;
    if (argsize && argp) {
        uint32_t asz = (argsize + 0xF) & ~0xFu;
        sp -= asz;
        memmove(ADDR(sp), ADDR(argp), argsize);
        c->r[5] = sp;
    }
    c->r[4] = argsize;
    c->r[29] = sp;
    c->r[28] = t->gp;
    c->r[31] = 0;
    // thread uid at stack bottom, as the real kernel does
    WR32(t->stackaddr, t->uid);
    if (!t->fiber) {
        t->fiber = CreateFiberEx(64 * 1024, 16 * 1024 * 1024, FIBER_FLAG_FLOAT_SWITCH, thread_fiber, t);
        if (!t->fiber) fatal("CreateFiberEx failed");
    }
    t->status = TS_READY;
    t->seq = ++g_seq;
}

static Thread *thread_create(const char *name, uint32_t entry, int prio, uint32_t stacksize, uint32_t attr) {
    Thread *t = calloc(1, sizeof(Thread));
    t->uid = kernel_alloc_uid();
    strncpy(t->name, name ? name : "", 31);
    t->entry = entry;
    t->prio = t->initprio = prio;
    stacksize = (stacksize + 0xFF) & ~0xFFu;
    if (stacksize < 0x200) stacksize = 0x200;
    t->stacksize = stacksize;
    t->stackaddr = mem_alloc_raw(stacksize, 1);
    t->attr = attr;
    t->gp = g_mod_gp;
    t->status = TS_DORMANT;
    t->next = g_threads;
    g_threads = t;
    return t;
}

// A thread that runs a host function on a guest stack, so it can block and call guest callbacks
// like a system thread of the real OS.
uint32_t kernel_create_host_thread(const char *name, int prio, void (*fn)(Ctx *c, void *arg), void *arg) {
    Thread *t = thread_create(name, 0, prio, 0x4000, 0);
    t->host_fn = fn;
    t->host_arg = arg;
    thread_prepare(t, 0, 0);
    return t->uid;
}

uint32_t kernel_create_main_thread(uint32_t entry, uint32_t argsize, uint32_t argp) {
    Thread *t = thread_create("user_main", entry, 0x20, 0x40000, 0x80000000);
    thread_prepare(t, argsize, argp);
    return t->uid;
}

void kernel_init(void) {
    QueryPerformanceFrequency(&g_qpf);
    QueryPerformanceCounter(&g_qpc0);
    g_intr_stack = mem_alloc_raw(0x10000, 1) + 0x10000 - 64;
    g_intr_ctx.vctrl[0] = 0xE4; g_intr_ctx.vctrl[1] = 0xE4;
}

// free fibers, guest stacks and bookkeeping of deleted threads (never the one currently running)
static void reap_dead(void) {
    for (Thread **pp = &g_threads; *pp;) {
        Thread *t = *pp;
        if (t->status == TS_DEAD && t != g_cur) {
            if (t->fiber) DeleteFiber(t->fiber);
            if (t->stackaddr) mem_free_raw(t->stackaddr);
            *pp = t->next;
            free(t);
        } else pp = &t->next;
    }
}

static Thread *pick(void) {
    Thread *best = NULL;
    for (Thread *t = g_threads; t; t = t->next) {
        if (t->status != TS_READY || t->suspended) continue;
        if (!best || t->prio < best->prio || (t->prio == best->prio && t->seq < best->seq)) best = t;
    }
    return best;
}

static const char *pred_name(WaitPred p);

static void dump_threads(void) {
    extern uint64_t g_ge_time_us;
    extern uint64_t g_stat_flushes, g_stat_cmds, g_stat_flush_us;
    log_msg("---- threads (vblank %d) ---- GE time %llu ms, raster %llu ms, %llu flushes, %llu prims",
            g_vblank_count, (unsigned long long)(g_ge_time_us / 1000), (unsigned long long)(g_stat_flush_us / 1000),
            (unsigned long long)g_stat_flushes, (unsigned long long)g_stat_cmds);
    g_ge_time_us = 0;
    g_stat_flushes = g_stat_cmds = g_stat_flush_us = 0;
    for (Thread *t = g_threads; t; t = t->next) {
        if (t->status == TS_DEAD) continue;
        log_msg("  %3X %-28s prio %2d status %2d%s wait=%-10s cpu %5llu ms, %u switches", t->uid, t->name, t->prio,
                t->status, t->suspended ? " SUSP" : "", t->status == TS_WAIT ? pred_name(t->pred) : "-",
                (unsigned long long)(t->cpu_us / 1000), t->switches);
        t->cpu_us = 0;
        t->switches = 0;
    }
}

// Watchdog: a real OS thread that notices when the scheduler stops coming back (a guest thread spinning
// without system calls) and dumps diagnostics.
static volatile LONG g_sched_ticks;

// --profile: sample the most recently entered guest function every millisecond
int g_profile;
#define PROF_SLOTS 4096
static uint32_t g_prof_addr[PROF_SLOTS], g_prof_cnt[PROF_SLOTS];
static void prof_sample(void) {
    uint32_t a = g_trace[(g_trace_pos - 1) & 255];
    uint32_t h = (a >> 2) & (PROF_SLOTS - 1);
    for (int i = 0; i < PROF_SLOTS; i++) {
        uint32_t k = (h + i) & (PROF_SLOTS - 1);
        if (g_prof_addr[k] == a || !g_prof_addr[k]) { g_prof_addr[k] = a; g_prof_cnt[k]++; return; }
    }
}
void profile_dump(void) {
    if (!g_profile) return;
    uint64_t total = 0;
    for (int i = 0; i < PROF_SLOTS; i++) total += g_prof_cnt[i];
    log_msg("---- profile (%llu samples) ----", (unsigned long long)total);
    for (int n = 0; n < 25; n++) {
        int best = -1;
        for (int i = 0; i < PROF_SLOTS; i++) if (g_prof_cnt[i] && (best < 0 || g_prof_cnt[i] > g_prof_cnt[best])) best = i;
        if (best < 0) break;
        log_msg("  %08X %5.1f%%", g_prof_addr[best], 100.0 * g_prof_cnt[best] / (double)total);
        g_prof_cnt[best] = 0;
    }
}
// all sampled functions with counts into a file, then start over (per-phase profiles, debugging)
void profile_phase_dump(int phase) {
    if (!g_profile) return;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\profile_%02d.txt", io_root(), phase);
    FILE *f = fopen(path, "w");
    for (int i = 0; i < PROF_SLOTS; i++) {
        if (f && g_prof_cnt[i]) fprintf(f, "%08X %u\n", g_prof_addr[i], g_prof_cnt[i]);
        g_prof_cnt[i] = 0;
    }
    if (f) fclose(f);
}
// host-side sampling: RIP of the emulation thread, as offsets into the exe
static HANDLE g_main_thread;
#define HPROF 8192
static uint32_t g_hprof_off[HPROF], g_hprof_cnt[HPROF];
#ifdef __ANDROID__
static void hprof_sample_thread(HANDLE th) { (void)th; }
#else
static void hprof_sample_thread(HANDLE th) {
    if (!th) return;
    if (SuspendThread(th) == (DWORD)-1) return;
    CONTEXT ctx;
    ctx.ContextFlags = CONTEXT_CONTROL;
    if (GetThreadContext(th, &ctx)) {
        uint64_t base = (uint64_t)GetModuleHandleA(NULL);
        uint32_t off = (uint32_t)(ctx.Rip - base);
        uint32_t h = (off >> 4) & (HPROF - 1);
        for (int i = 0; i < HPROF; i++) {
            uint32_t k = (h + i) & (HPROF - 1);
            if (g_hprof_off[k] == off || !g_hprof_cnt[k]) { g_hprof_off[k] = off; g_hprof_cnt[k]++; break; }
        }
    }
    ResumeThread(th);
}
#endif
extern void *g_render_worker0;  // first rasteriser thread (render.c)
static void hprof_sample(void) {
    hprof_sample_thread(g_main_thread);
    hprof_sample_thread((HANDLE)g_render_worker0);
}
void hprof_dump(void) {
    if (!g_main_thread) return;
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\host_profile.txt", io_root());
    FILE *f = fopen(path, "w");
    if (!f) return;
    for (int i = 0; i < HPROF; i++) if (g_hprof_cnt[i]) fprintf(f, "%x %u\n", g_hprof_off[i], g_hprof_cnt[i]);
    fclose(f);
}

static DWORD WINAPI profiler(LPVOID p) {
    (void)p;
    timeBeginPeriod(1);
    for (;;) { Sleep(1); prof_sample(); hprof_sample(); }
    return 0;
}

static DWORD WINAPI watchdog(LPVOID p) {
    (void)p;
    LONG last = -1;
    int stuck = 0;
    if (g_profile) CreateThread(NULL, 0, profiler, NULL, 0, NULL);
    (void)hprof_dump;
    for (;;) {
        Sleep(1000);
        LONG now = g_sched_ticks;
        if (g_paused) { stuck = 0; last = -1; continue; }
        if (now == last) {
            if (++stuck == 3) {
                Thread *t = g_cur;
                log_msg("WATCHDOG: scheduler stuck for 3s in thread '%s'", t ? t->name : "(scheduler)");
                if (t) {
                    char b[600];
                    int n = 0;
                    for (int i = 0; i < 32; i++) n += snprintf(b + n, sizeof(b) - n, "r%d=%08X ", i, t->ctx.r[i]);
                    log_msg("  regs: %s", b);
                }
                trace_dump("watchdog");
                extern uint64_t g_exit_after_us;
                if (g_exit_after_us) ExitProcess(2);
            }
        } else stuck = 0;
        last = now;
    }
    return 0;
}

void kernel_run(void) {
    g_sched_fiber = ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH);
#ifndef __ANDROID__
    if (g_profile)
        DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main_thread,
                        THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, 0);
#endif
    CreateThread(NULL, 0, watchdog, NULL, 0, NULL);
    g_next_vblank = kernel_time_us() + VBLANK_US;
    uint64_t last_pump = 0, last_dump = kernel_time_us();
    for (;;) {
        uint64_t now = kernel_time_us();
        g_sched_ticks++;
        if (g_debug && now - last_dump > 5000000) { dump_threads(); last_dump = now; }
        extern uint64_t g_ge_dump_at_us;
        extern int g_ge_dump;
        if (g_ge_dump_at_us && now > g_ge_dump_at_us) { g_ge_dump_at_us = 0; g_ge_dump = 2500; log_msg("GE dump starts"); }
        extern uint64_t g_trace_at_us;
        if (g_trace_at_us && now > g_trace_at_us) { g_trace_at_us = 0; g_log_hle = 1; log_msg("HLE trace starts"); }
        extern uint64_t g_exit_after_us;
        if (g_exit_after_us && now > g_exit_after_us) { log_msg("exit-after reached"); trace_dump("exit"); profile_dump(); hprof_dump(); ExitProcess(0); }
        if (now - last_pump > 4000) {
            if (!platform_pump()) { if (g_gpu) gpu_close(); log_msg("window closed"); ExitProcess(0); }
            last_pump = now;
        }
        if (now >= g_next_vblank) {
            g_next_vblank += VBLANK_US;
            if (now > g_next_vblank + 10 * VBLANK_US) g_next_vblank = now + VBLANK_US;
            do_vblank();
        }
        // wake waiting threads, highest priority first
        for (int pass = 0; pass < 2; pass++) {
            for (Thread *t = g_threads; t; t = t->next) {
                if (t->status != TS_WAIT) continue;
                if (t->pred && t->pred(t->predarg)) { t->status = TS_READY; t->pred = NULL; t->seq = ++g_seq; }
                else if (t->timeout_at && now >= t->timeout_at) {
                    t->status = TS_READY; t->timed_out = 1; t->pred = NULL; t->seq = ++g_seq;
                }
            }
        }
        Thread *t = pick();
        if (!t) {
            // idle: sleep until the next event
            uint64_t next = g_next_vblank;
            for (Thread *w = g_threads; w; w = w->next)
                if (w->status == TS_WAIT && w->timeout_at && w->timeout_at < next) next = w->timeout_at;
            now = kernel_time_us();
            if (g_cfg.framegen) platform_fg_tick();
            if (kernel_fast_loading()) {
                if (next > now) g_skip_us += next - now;
                static uint64_t logged;
                if (g_debug && g_skip_us - logged > 250000) { logged = g_skip_us; log_msg("fast loading: %llu ms left out so far", (unsigned long long)(g_skip_us / 1000)); }
                continue;
            }
#ifdef __ANDROID__  // sleeps precisely; waiting in a loop would heat up the phone
            if (next > now + 150) { uint64_t us = next - now - 100; usleep((useconds_t)(us > 1000 ? 1000 : us)); }
#else
            if (next > now + 1500) Sleep(1);
#endif
            g_idle_us += kernel_time_us() - now;
            continue;
        }
        g_cur = t;
        uint64_t t_in = kernel_time_us();
        SwitchToFiber(t->fiber);
        t->cpu_us += kernel_time_us() - t_in;
        t->switches++;
        g_cur = NULL;
        if (t->status == TS_READY) t->seq = ++g_seq;  // yielded: go to the back of its priority
        reap_dead();
    }
}

// ---------------------------------------------------------------- wait predicates

static int pred_never(void *a) { (void)a; return 0; }
static int pred_wakeup(void *a) {
    Thread *t = (Thread *)a;
    if (t->wakeups > 0) { t->wakeups--; return 1; }
    return 0;
}
static int pred_thread_end(void *a) {
    Thread *t = find_thread((uint32_t)(uintptr_t)a);
    return !t || t->status == TS_DORMANT || t->status == TS_DEAD;
}

typedef struct { Obj *o; int n; uint32_t bits, mode, outaddr; } SyncArg;

static int pred_sema(void *a) {
    SyncArg *s = (SyncArg *)a;
    if (s->o->a >= s->n) { s->o->a -= s->n; return 1; }
    return 0;
}
static int evf_match(Obj *o, uint32_t bits, uint32_t mode) {
    return (mode & 1) ? ((uint32_t)o->a & bits) != 0 : ((uint32_t)o->a & bits) == bits;
}
static int pred_evf(void *a) {
    SyncArg *s = (SyncArg *)a;
    if (!evf_match(s->o, s->bits, s->mode)) return 0;
    if (s->outaddr) WR32(s->outaddr, (uint32_t)s->o->a);
    if (s->mode & 0x20) s->o->a = 0;
    else if (s->mode & 0x10) s->o->a &= ~s->bits;
    return 1;
}

static int pred_lw(void *a);
static int pred_vblank(void *a);
static const char *pred_name(WaitPred p) {
    if (!p) return "none";
    if (p == pred_never) return "delay";
    if (p == pred_wakeup) return "sleep";
    if (p == pred_thread_end) return "thread_end";
    if (p == pred_sema) return "sema";
    if (p == pred_evf) return "eventflag";
    if (p == pred_lw) return "lwmutex";
    if (p == pred_vblank) return "vblank";
    return "other";
}

static uint64_t read_timeout(uint32_t ptr) {
    if (!ptr) return 0;
    uint32_t v = RD32(ptr);
    return v ? v : 1;
}

// ---------------------------------------------------------------- thread HLE

#define CUR_THREAD(c) ((Thread *)(c)->thread)

static void sceKernelCreateThread(Ctx *c) {
    const char *name = (const char *)ADDR(A0);
    Thread *t = thread_create(name, A1, (int)A2, A3, T0);
    if (g_debug) log_msg("CreateThread('%s', entry=%08X, prio=%d, stack=%X) -> %X", name, A1, (int)A2, A3, t->uid);
    RET(t->uid);
}
static void sceKernelStartThread(Ctx *c) {
    Thread *t = find_thread(A0);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    thread_prepare(t, A1, A2);
    RET(0);
    kernel_wake_check();
}
static void thread_exit_current(Ctx *c, int status, int del) {
    Thread *t = CUR_THREAD(c);
    if (g_debug || status) log_msg("thread '%s' exits (status %08X, ra=%08X)", t->name, status, c->r[31]);
    if (status) trace_dump("thread exit");
    t->exit_status = status;
    t->status = del ? TS_DEAD : TS_DORMANT;
    for (;;) switch_to_sched();
}
static void sceKernelExitThread(Ctx *c) { thread_exit_current(c, (int)A0, 0); }
static void sceKernelExitDeleteThread(Ctx *c) { thread_exit_current(c, (int)A0, 1); }
static void sceKernelDeleteThread(Ctx *c) {
    Thread *t = find_thread(A0);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    t->status = TS_DEAD;
    if (t->fiber && t != g_cur) { DeleteFiber(t->fiber); t->fiber = NULL; }
    RET(0);
}
static void sceKernelTerminateDeleteThread(Ctx *c) {
    Thread *t = find_thread(A0);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    t->status = TS_DEAD;
    t->exit_status = (int)0x800201AC;
    if (t->fiber && t != g_cur) { DeleteFiber(t->fiber); t->fiber = NULL; }
    RET(0);
}
static void wait_thread_end(Ctx *c, int cb) {
    Thread *t = find_thread(A0);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    int to = 0;
    CUR_THREAD(c)->cb_wait = cb;
    kernel_block_until(c, pred_thread_end, (void *)(uintptr_t)A0, read_timeout(A1), &to);
    CUR_THREAD(c)->cb_wait = 0;
    RET(to ? SCE_KERNEL_ERROR_WAIT_TIMEOUT : (uint32_t)t->exit_status);
}
static void sceKernelWaitThreadEnd(Ctx *c) { wait_thread_end(c, 0); }
static void sceKernelWaitThreadEndCB(Ctx *c) { wait_thread_end(c, 1); }
static void sceKernelGetThreadExitStatus(Ctx *c) {
    Thread *t = find_thread(A0);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    if (t->status != TS_DORMANT && t->status != TS_DEAD) { RET(0x800201A4); return; }  // NOT_DORMANT
    RET(t->exit_status);
}
static void sceKernelGetThreadId(Ctx *c) { RET(CUR_THREAD(c)->uid); }
static void sceKernelChangeThreadPriority(Ctx *c) {
    Thread *t = A0 ? find_thread(A0) : CUR_THREAD(c);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    if (A1) t->prio = (int)A1;
    t->seq = ++g_seq;
    RET(0);
    if (g_cur) switch_to_sched();
}
static void sceKernelGetThreadCurrentPriority(Ctx *c) { RET(CUR_THREAD(c)->prio); }
static void sceKernelSuspendThread(Ctx *c) {
    Thread *t = find_thread(A0);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    t->suspended = 1;
    RET(0);
}
static void sceKernelResumeThread(Ctx *c) {
    Thread *t = find_thread(A0);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    t->suspended = 0;
    RET(0);
    kernel_wake_check();
}
static void sceKernelGetThreadStackFreeSize(Ctx *c) {
    Thread *t = A0 ? find_thread(A0) : CUR_THREAD(c);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    uint32_t n = 0;
    while (n < t->stacksize - 4 && *ADDR(t->stackaddr + 4 + n) == 0xFF) n++;
    RET(n);
}
static void sceKernelSleepThread(Ctx *c) {
    Thread *t = CUR_THREAD(c);
    kernel_block_until(c, pred_wakeup, t, 0, NULL);
    RET(0);
}
static void sceKernelSleepThreadCB(Ctx *c) {
    Thread *t = CUR_THREAD(c);
    t->cb_wait = 1;
    kernel_block_until(c, pred_wakeup, t, 0, NULL);
    t->cb_wait = 0;
    RET(0);
}
static void sceKernelWakeupThread(Ctx *c) {
    Thread *t = find_thread(A0);
    if (!t) { RET(SCE_KERNEL_ERROR_UNKNOWN_THID); return; }
    t->wakeups++;
    RET(0);
    kernel_wake_check();
}

void kernel_delay(Ctx *c, uint32_t usec, int cb) {
    Thread *t = CUR_THREAD(c);
    if (usec < 200) usec = 200;
    t->cb_wait = cb;
    int to;
    kernel_block_until(c, pred_never, NULL, usec, &to);
    t->cb_wait = 0;
}
static void sceKernelDelayThread(Ctx *c) { kernel_delay(c, A0, 0); RET(0); }
static void sceKernelDelayThreadCB(Ctx *c) { kernel_delay(c, A0, 1); RET(0); }

static int pred_vblank(void *a) { return g_vblank_count >= (int)(intptr_t)a; }
void kernel_wait_vblank(Ctx *c, int cb) {
    Thread *t = CUR_THREAD(c);
    t->cb_wait = cb;
    kernel_block_until(c, pred_vblank, (void *)(intptr_t)(g_vblank_count + 1), 0, NULL);
    t->cb_wait = 0;
}

static void sceKernelGetSystemTime(Ctx *c) {
    uint64_t t = kernel_time_us();
    WR32(A0, (uint32_t)t);
    WR32(A0 + 4, (uint32_t)(t >> 32));
    RET(0);
}
static void sceKernelGetSystemTimeLow(Ctx *c) { RET((uint32_t)kernel_time_us()); }
static void sceKernelGetSystemTimeWide(Ctx *c) { RET64(kernel_time_us()); }

// ---------------------------------------------------------------- semaphores

static void sceKernelCreateSema(Ctx *c) {
    Obj *o = obj_new(OBJ_SEMA, (const char *)ADDR(A0));
    o->attr = A1; o->a = (int)A2; o->b = (int)A3;
    RET(o->uid);
}
static void sceKernelDeleteSema(Ctx *c) { obj_del(A0); RET(0); }
static void sceKernelSignalSema(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_SEMA);
    if (!o) { RET(SCE_KERNEL_ERROR_UNKNOWN_SEMID); return; }
    if (o->a + (int)A1 > o->b) { RET(0x800201AE); return; }  // SEMA_OVF
    o->a += (int)A1;
    RET(0);
    kernel_wake_check();
}
static void sceKernelWaitSema(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_SEMA);
    if (!o) { RET(SCE_KERNEL_ERROR_UNKNOWN_SEMID); return; }
    SyncArg s = { o, (int)A1, 0, 0, 0 };
    int to = 0;
    uint32_t tp = A2;
    kernel_block_until(c, pred_sema, &s, read_timeout(tp), &to);
    if (to && tp) WR32(tp, 0);
    RET(to ? SCE_KERNEL_ERROR_WAIT_TIMEOUT : 0);
}
static void sceKernelPollSema(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_SEMA);
    if (!o) { RET(SCE_KERNEL_ERROR_UNKNOWN_SEMID); return; }
    if (o->a >= (int)A1) { o->a -= (int)A1; RET(0); } else RET(SCE_KERNEL_ERROR_SEMA_ZERO);
}

// ---------------------------------------------------------------- event flags

static void sceKernelCreateEventFlag(Ctx *c) {
    Obj *o = obj_new(OBJ_EVF, (const char *)ADDR(A0));
    o->attr = A1; o->a = (int)A2;
    RET(o->uid);
}
static void sceKernelDeleteEventFlag(Ctx *c) { obj_del(A0); RET(0); }
static void sceKernelSetEventFlag(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_EVF);
    if (!o) { RET(SCE_KERNEL_ERROR_UNKNOWN_EVFID); return; }
    o->a |= (int)A1;
    RET(0);
    kernel_wake_check();
}
static void sceKernelClearEventFlag(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_EVF);
    if (!o) { RET(SCE_KERNEL_ERROR_UNKNOWN_EVFID); return; }
    o->a &= (int)A1;
    RET(0);
}
static void sceKernelWaitEventFlag(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_EVF);
    if (!o) { RET(SCE_KERNEL_ERROR_UNKNOWN_EVFID); return; }
    SyncArg s = { o, 0, A1, A2, A3 };
    int to = 0;
    kernel_block_until(c, pred_evf, &s, read_timeout(T0), &to);
    RET(to ? SCE_KERNEL_ERROR_WAIT_TIMEOUT : 0);
}
static void sceKernelPollEventFlag(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_EVF);
    if (!o) { RET(SCE_KERNEL_ERROR_UNKNOWN_EVFID); return; }
    SyncArg s = { o, 0, A1, A2, A3 };
    RET(pred_evf(&s) ? 0 : SCE_KERNEL_ERROR_EVF_COND);
}

// ---------------------------------------------------------------- lightweight mutex (state lives in guest memory)
// workarea: +0 count, +4 owner thread, +8 attr, +12 numWaitThreads, +16 uid

static void sceKernelCreateLwMutex(Ctx *c) {
    uint32_t wa = A0;
    WR32(wa + 0, A3);
    WR32(wa + 4, A3 ? CUR_THREAD(c)->uid : 0);
    WR32(wa + 8, A2);
    WR32(wa + 12, 0);
    WR32(wa + 16, kernel_alloc_uid());
    RET(0);
}
static void sceKernelDeleteLwMutex(Ctx *c) { WR32(A0 + 16, 0); RET(0); }
typedef struct { uint32_t wa; uint32_t count; uint32_t self; } LwArg;
static int pred_lw(void *a) {
    LwArg *l = (LwArg *)a;
    if (RD32(l->wa) == 0) { WR32(l->wa, l->count); WR32(l->wa + 4, l->self); return 1; }
    return 0;
}
static void sceKernelLockLwMutex(Ctx *c) {
    uint32_t wa = A0, cnt = A1;
    uint32_t self = CUR_THREAD(c)->uid;
    if (RD32(wa + 4) == self && RD32(wa) > 0) {
        if (RD32(wa + 8) & 0x200) { WR32(wa, RD32(wa) + cnt); RET(0); }
        else RET(0x800201C4);  // LWMUTEX_RECURSIVE_NOT_ALLOWED
        return;
    }
    LwArg l = { wa, cnt, self };
    WR32(wa + 12, RD32(wa + 12) + 1);
    int to = 0;
    kernel_block_until(c, pred_lw, &l, read_timeout(A2), &to);
    WR32(wa + 12, RD32(wa + 12) - 1);
    RET(to ? SCE_KERNEL_ERROR_WAIT_TIMEOUT : 0);
}
static void sceKernelTryLockLwMutex(Ctx *c) {
    uint32_t wa = A0, self = CUR_THREAD(c)->uid;
    if (RD32(wa) == 0) { WR32(wa, A1); WR32(wa + 4, self); RET(0); return; }
    if (RD32(wa + 4) == self && (RD32(wa + 8) & 0x200)) { WR32(wa, RD32(wa) + A1); RET(0); return; }
    RET(0x800201C3);  // LWMUTEX_LOCKED
}
static void sceKernelUnlockLwMutex(Ctx *c) {
    uint32_t wa = A0;
    int32_t n = (int32_t)RD32(wa) - (int32_t)A1;
    if (n < 0) n = 0;
    WR32(wa, (uint32_t)n);
    if (n == 0) WR32(wa + 4, 0);
    RET(0);
    kernel_wake_check();
}

// ---------------------------------------------------------------- callbacks

static void sceKernelCreateCallback(Ctx *c) {
    Obj *o = obj_new(OBJ_CB, (const char *)ADDR(A0));
    o->u1 = A1; o->u2 = A2; o->u3 = CUR_THREAD(c)->uid;
    RET(o->uid);
}
static void sceKernelDeleteCallback(Ctx *c) { obj_del(A0); RET(0); }
static void sceKernelNotifyCallback(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_CB);
    if (!o) { RET(0x800201A1); return; }
    o->a++; o->b = (int)A1;
    RET(0);
}
static void sceKernelCheckCallback(Ctx *c) { RET(run_callbacks(CUR_THREAD(c)) ? 1 : 0); }

// ---------------------------------------------------------------- fixed pools

static void sceKernelCreateFpl(Ctx *c) {
    Obj *o = obj_new(OBJ_FPL, (const char *)ADDR(A0));
    uint32_t bs = (T0 + 3) & ~3u, n = T1;
    o->u1 = mem_alloc_raw(bs * n, (A2 & 0x4000) ? 1 : 0);
    o->u2 = bs; o->u3 = n;
    o->used = calloc(n ? n : 1, 1);
    RET(o->uid);
}
static void sceKernelDeleteFpl(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_FPL);
    if (o) mem_free_raw(o->u1);
    obj_del(A0);
    RET(0);
}
static void sceKernelTryAllocateFpl(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_FPL);
    if (!o) { RET(0x800201B0); return; }
    for (uint32_t i = 0; i < o->u3; i++)
        if (!o->used[i]) { o->used[i] = 1; WR32(A1, o->u1 + i * o->u2); RET(0); return; }
    RET(SCE_KERNEL_ERROR_NO_MEMORY_FPL);
}
static void sceKernelFreeFpl(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_FPL);
    if (!o) { RET(0x800201B0); return; }
    uint32_t i = (A1 - o->u1) / o->u2;
    if (i < o->u3) o->used[i] = 0;
    RET(0);
}

// ---------------------------------------------------------------- message pipes (byte ring buffer)

static void sceKernelCreateMsgPipe(Ctx *c) {
    Obj *o = obj_new(OBJ_MPP, (const char *)ADDR(A0));
    o->u2 = A3 ? A3 : 0x100;
    o->buf = calloc(o->u2, 1);
    RET(o->uid);
}
static void sceKernelDeleteMsgPipe(Ctx *c) { obj_del(A0); RET(0); }
static void sceKernelTrySendMsgPipe(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_MPP);
    if (!o) { RET(0x8002019E); return; }
    uint32_t size = A2, mode = A3, freeb = o->u2 - o->fill;
    if (size > freeb && mode == 0) { RET(SCE_KERNEL_ERROR_MPP_FULL); return; }
    uint32_t n = size < freeb ? size : freeb;
    for (uint32_t i = 0; i < n; i++) o->buf[(o->head + o->fill + i) % o->u2] = *ADDR(A1 + i);
    o->fill += n;
    if (T0) WR32(T0, n);
    RET(0);
    kernel_wake_check();
}
static void sceKernelTryReceiveMsgPipe(Ctx *c) {
    Obj *o = obj_get(A0, OBJ_MPP);
    if (!o) { RET(0x8002019E); return; }
    uint32_t size = A2, mode = A3;
    if (size > o->fill && mode == 0) { RET(SCE_KERNEL_ERROR_MPP_EMPTY); return; }
    if (o->fill == 0) { RET(SCE_KERNEL_ERROR_MPP_EMPTY); return; }
    uint32_t n = size < o->fill ? size : o->fill;
    for (uint32_t i = 0; i < n; i++) *ADDR(A1 + i) = o->buf[(o->head + i) % o->u2];
    o->head = (o->head + n) % o->u2;
    o->fill -= n;
    if (T0) WR32(T0, n);
    RET(0);
}

// ---------------------------------------------------------------- interrupts

static void sceKernelRegisterSubIntrHandler(Ctx *c) {
    if (A0 == 30 && A1 < 32) { g_vblank_handlers[A1].handler = A2; g_vblank_handlers[A1].arg = A3; RET(0); return; }
    log_msg("RegisterSubIntrHandler(int=%u, sub=%u, %08X) ignored", A0, A1, A2);
    RET(0);
}
static void sceKernelReleaseSubIntrHandler(Ctx *c) {
    if (A0 == 30 && A1 < 32) memset(&g_vblank_handlers[A1], 0, sizeof(SubIntr));
    RET(0);
}
static void sceKernelEnableSubIntr(Ctx *c) {
    if (A0 == 30 && A1 < 32) g_vblank_handlers[A1].enabled = 1;
    RET(0);
}
static void sceKernelDisableSubIntr(Ctx *c) {
    if (A0 == 30 && A1 < 32) g_vblank_handlers[A1].enabled = 0;
    RET(0);
}
static uint32_t g_intr_flag = 1;
static void sceKernelCpuSuspendIntr(Ctx *c) { RET(g_intr_flag); g_intr_flag = 0; }
static void sceKernelCpuResumeIntr(Ctx *c) { g_intr_flag = A0; RET(0); }

// ---------------------------------------------------------------- misc kernel

static void sceKernelMemset(Ctx *c) { memset(ADDR(A0), (int)A1, A2); RET(A0); }
static void sceKernelMemcpy(Ctx *c) { memmove(ADDR(A0), ADDR(A1), A2); RET(A0); }
static void sceKernelExitGame(Ctx *c) { (void)c; log_msg("sceKernelExitGame"); ExitProcess(0); }
static void ret0(Ctx *c) { RET(0); }
static void sceKernelRegisterExitCallback(Ctx *c) { RET(0); }

void kernel_register(void) {
    static const HleReg regs[] = {
        { 0x446D8DE6, sceKernelCreateThread },
        { 0xF475845D, sceKernelStartThread },
        { 0xAA73C935, sceKernelExitThread },
        { 0x809CE29B, sceKernelExitDeleteThread },
        { 0x9FA03CD3, sceKernelDeleteThread },
        { 0x383F7BCC, sceKernelTerminateDeleteThread },
        { 0x278C0DF5, sceKernelWaitThreadEnd },
        { 0x840E8133, sceKernelWaitThreadEndCB },
        { 0x3B183E26, sceKernelGetThreadExitStatus },
        { 0x293B45B8, sceKernelGetThreadId },
        { 0x71BC9871, sceKernelChangeThreadPriority },
        { 0x94AA61EE, sceKernelGetThreadCurrentPriority },
        { 0x9944F31F, sceKernelSuspendThread },
        { 0x75156E8F, sceKernelResumeThread },
        { 0x52089CA1, sceKernelGetThreadStackFreeSize },
        { 0x9ACE131E, sceKernelSleepThread },
        { 0x82826F70, sceKernelSleepThreadCB },
        { 0xD59EAD2F, sceKernelWakeupThread },
        { 0xCEADEB47, sceKernelDelayThread },
        { 0x68DA9E36, sceKernelDelayThreadCB },
        { 0xDB738F35, sceKernelGetSystemTime },
        { 0x369ED59D, sceKernelGetSystemTimeLow },
        { 0x82BC5777, sceKernelGetSystemTimeWide },
        { 0xD6DA4BA1, sceKernelCreateSema },
        { 0x28B6489C, sceKernelDeleteSema },
        { 0x3F53E640, sceKernelSignalSema },
        { 0x4E3A1105, sceKernelWaitSema },
        { 0x58B1F937, sceKernelPollSema },
        { 0x55C20A00, sceKernelCreateEventFlag },
        { 0xEF9E4C70, sceKernelDeleteEventFlag },
        { 0x1FB15A32, sceKernelSetEventFlag },
        { 0x812346E4, sceKernelClearEventFlag },
        { 0x402FCF22, sceKernelWaitEventFlag },
        { 0x30FD48F0, sceKernelPollEventFlag },
        { 0x19CFF145, sceKernelCreateLwMutex },
        { 0x60107536, sceKernelDeleteLwMutex },
        { 0xBEA46419, sceKernelLockLwMutex },
        { 0xDC692EE3, sceKernelTryLockLwMutex },
        { 0x15B6446B, sceKernelUnlockLwMutex },
        { 0xE81CAF8F, sceKernelCreateCallback },
        { 0xEDBA5844, sceKernelDeleteCallback },
        { 0xC11BA8C4, sceKernelNotifyCallback },
        { 0x349D6D6C, sceKernelCheckCallback },
        { 0xC07BB470, sceKernelCreateFpl },
        { 0xED1410E0, sceKernelDeleteFpl },
        { 0x623AE665, sceKernelTryAllocateFpl },
        { 0xF6414A71, sceKernelFreeFpl },
        { 0x7C0DC2A0, sceKernelCreateMsgPipe },
        { 0xF0B7DA1C, sceKernelDeleteMsgPipe },
        { 0x884C9F90, sceKernelTrySendMsgPipe },
        { 0xDF52098F, sceKernelTryReceiveMsgPipe },
        { 0xCA04A2B9, sceKernelRegisterSubIntrHandler },
        { 0xD61E6961, sceKernelReleaseSubIntrHandler },
        { 0xFB8E22EC, sceKernelEnableSubIntr },
        { 0x8A389411, sceKernelDisableSubIntr },
        { 0x092968F4, sceKernelCpuSuspendIntr },
        { 0x5F10D406, sceKernelCpuResumeIntr },
        { 0xA089ECA4, sceKernelMemset },
        { 0x1839852A, sceKernelMemcpy },
        { 0x05572A5F, sceKernelExitGame },
        { 0x4AC57943, sceKernelRegisterExitCallback },
        // power / suspend: no-ops
        { 0xEADB1BD7, ret0 }, { 0x3AEE7261, ret0 }, { 0x090CCB3F, ret0 },
        { 0x3E0271D3, ret0 }, { 0xA569E425, ret0 },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
