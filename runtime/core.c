// Core: logging, guest memory, indirect call dispatch, HLE dispatch, entry point.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "hle.h"
#include "log.h"
#include "settings.h"
#include "versus.h"

uint8_t *g_mem;
int g_log_hle = 0;
int g_debug = 0;
uint64_t g_exit_after_us;  // --exit-after N (seconds): clean shutdown for automated test runs
uint64_t g_ge_dump_at_us;  // --ge-dump-at N (seconds): log primitives from then on
uint64_t g_trace_at_us;    // --trace-at N (seconds): enable the HLE call trace from then on
uint32_t g_watch_addr, g_watch_min_a2;
uint16_t *g_fncov;
int g_fn_debug;
void watch_hit(Ctx *c, uint32_t a) {
    static int hits;
    if (c->r[6] < g_watch_min_a2 || hits >= 40) return;
    hits++;
    log_msg("WATCH %08X a0=%08X a1=%08X a2=%08X a3=%08X ra=%08X sp=%08X", a, c->r[4], c->r[5], c->r[6], c->r[7],
            c->r[31], c->r[29]);
    trace_dump("watch");
}
// --memsnap: dumps of guest RAM 0x08800000-0x0A000000 at given times (finding state variables)
double g_memsnap_t[16];
int g_memsnap_n, g_memsnap_done;
void memsnap_check(void) {
    if (g_memsnap_done >= g_memsnap_n) return;
    double now = kernel_time_us() / 1e6;
    if (now < g_memsnap_t[g_memsnap_done]) return;
    char path[MAX_PATH];
    extern const char *io_root(void);
    snprintf(path, sizeof(path), "%s\\memsnap_%02d.bin", io_root(), g_memsnap_done);
    extern int g_profile;
    void profile_phase_dump(int phase);
    if (g_profile) profile_phase_dump(g_memsnap_done);  // with --profile: function samples since the last mark
    if (g_fncov) {  // with --fncov: functions entered since the last mark
        snprintf(path, sizeof(path), "%s\\fncov_%02d.bin", io_root(), g_memsnap_done);
        FILE *fc = fopen(path, "wb");
        if (fc) { fwrite(g_fncov, 2, 0x100000, fc); fclose(fc); }
        memset(g_fncov, 0, 0x100000 * 2);
    }
    FILE *f = (g_profile || g_fncov) ? NULL : fopen(path, "wb");
    if (f) { fwrite(ADDR(0x08800000), 1, 0x01800000, f); fclose(f); }
    log_msg("memsnap %d written", g_memsnap_done);
    g_memsnap_done++;
}
uint32_t g_trace[256];
uint32_t g_trace_pos;

void trace_dump(const char *why) {
    char line[1200];
    int n = snprintf(line, sizeof(line), "recent functions (%s):", why);
    for (int i = 64; i >= 1; i--) {
        n += snprintf(line + n, sizeof(line) - n, " %08X", g_trace[(g_trace_pos - i) & 255]);
        if (n > 1100) break;
    }
    log_msg("%s", line);
}
static FILE *g_logf;
static CRITICAL_SECTION g_logcs;

void log_msg(const char *fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    EnterCriticalSection(&g_logcs);
    double t = g_mem ? kernel_time_us() / 1e6 : 0;
    fprintf(stderr, "%8.3f %s\n", t, buf);
    if (g_logf) { fprintf(g_logf, "%8.3f %s\n", t, buf); fflush(g_logf); }
    LeaveCriticalSection(&g_logcs);
}

#ifdef __ANDROID__
void platform_fatal(const char *text);
#endif
void fatal(const char *fmt, ...) {
    char buf[2048];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    log_msg("FATAL: %s", buf);
#ifdef __ANDROID__
    platform_fatal(buf);
#else
    MessageBoxA(NULL, buf, "Everybody's Tennis Recomp", MB_ICONERROR);
#endif
    ExitProcess(1);
}

// ---------------------------------------------------------------- indirect calls

static const FuncEntry *find_func(uint32_t addr) {
    int lo = 0, hi = g_functable_count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        uint32_t a = g_functable[mid].addr;
        if (a == addr) return &g_functable[mid];
        if (a < addr) lo = mid + 1; else hi = mid - 1;
    }
    return NULL;
}

void call_addr(Ctx *c, uint32_t addr) {
    addr &= 0x3FFFFFFFu;  // strip kernel/uncached bits
    if ((addr & 0x0FFFFFFF) != addr) addr &= 0x0FFFFFFFu;
    const FuncEntry *f = find_func(addr);
    if (!f) fatal("call_addr: no function at %08X (ra=%08X sp=%08X)", addr, c->r[31], c->r[29]);
    f->fn(c);
}

void cpu_unknown(Ctx *c, uint32_t op, uint32_t pc) {
    (void)c;
    log_msg("unknown instruction %08X at %08X", op, pc);
}

void cpu_break(Ctx *c, uint32_t pc) {
    fatal("break instruction at %08X (ra=%08X)", pc, c->r[31]);
}

void hle_syscall_raw(Ctx *c, uint32_t code, uint32_t pc) {
    (void)c;
    log_msg("raw syscall %X at %08X", code, pc);
}

// ---------------------------------------------------------------- HLE dispatch

#define MAX_REGS 2048
static HleReg g_regs[MAX_REGS];
static int g_nregs;
static HleFn *g_import_fn;
static uint8_t *g_import_warned;

void hle_register(const HleReg *regs, int count) {
    for (int i = 0; i < count && g_nregs < MAX_REGS; i++) g_regs[g_nregs++] = regs[i];
}

static void hle_bind(void) {
    g_import_fn = calloc(g_num_imports, sizeof(HleFn));
    g_import_warned = calloc(g_num_imports, 1);
    int missing = 0;
    for (int i = 0; i < g_num_imports; i++) {
        for (int k = 0; k < g_nregs; k++)
            if (g_regs[k].nid == g_imports[i].nid) { g_import_fn[i] = g_regs[k].fn; break; }
        if (!g_import_fn[i]) missing++;
    }
    log_msg("HLE: %d/%d imports implemented", g_num_imports - missing, g_num_imports);
}

void hle_call(Ctx *c, int idx) {
    HleFn fn = g_import_fn[idx];
    if (g_fg_active) platform_fg_tick();
    if (g_log_hle && g_imports[idx].nid != 0x092968F4 && g_imports[idx].nid != 0x5F10D406)
        log_msg("[hle] %s(%08X, %08X, %08X, %08X) ra=%08X", g_imports[idx].name, A0, A1, A2, A3, c->r[31]);
    if (!fn) {
        if (!g_import_warned[idx]) {
            g_import_warned[idx] = 1;
            log_msg("HLE: unimplemented %s::%s (%08X) a0=%08X a1=%08X ra=%08X", g_imports[idx].lib,
                    g_imports[idx].name, g_imports[idx].nid, A0, A1, c->r[31]);
        }
        RET(0);
        return;
    }
    fn(c);
}

// ---------------------------------------------------------------- entry

static char g_root[MAX_PATH];

static void load_image(void) {
    char path[MAX_PATH];
    snprintf(path, sizeof(path), "%s\\data\\image.bin", g_root);
    FILE *f = fopen(path, "rb");
    if (!f) fatal("cannot open %s\nRun tools\\setup.ps1 first.", path);
    size_t n = fread(ADDR(g_mod_base), 1, g_mod_size, f);
    fclose(f);
    if (n != g_mod_size) fatal("image.bin has wrong size (%u, expected %u)", (unsigned)n, g_mod_size);
}

#ifndef __ANDROID__
static LONG WINAPI crash_handler(EXCEPTION_POINTERS *ep) {
    EXCEPTION_RECORD *er = ep->ExceptionRecord;
    if (er->ExceptionCode == EXCEPTION_ACCESS_VIOLATION || er->ExceptionCode == EXCEPTION_INT_DIVIDE_BY_ZERO ||
        er->ExceptionCode == EXCEPTION_STACK_OVERFLOW || er->ExceptionCode == EXCEPTION_ILLEGAL_INSTRUCTION) {
        HMODULE base = GetModuleHandleA(NULL);
        log_msg("CRASH: code %08lX at host %p (exe+0x%llx), data address %p", er->ExceptionCode, er->ExceptionAddress,
                (unsigned long long)((uint8_t *)er->ExceptionAddress - (uint8_t *)base),
                er->NumberParameters > 1 ? (void *)er->ExceptionInformation[1] : NULL);
        trace_dump("crash");
        ExitProcess(3);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

#endif

#ifdef __ANDROID__
#include <dlfcn.h>
#include <sys/mman.h>
const HleImport *g_imports;
int g_num_imports;
const FuncEntry *g_functable;
int g_functable_count;
uint32_t g_mod_base, g_mod_size, g_mod_entry, g_mod_gp, g_mod_text_start, g_mod_text_end;
// the translated game (a library built from the user's disc)
static void load_game(const char *path) {
    void *h = dlopen(path, RTLD_NOW);
    if (!h) fatal("cannot load the game: %s", dlerror());
#define SYM(v, n) do { void *p = dlsym(h, n); if (!p) fatal("game library: %s missing", n); memcpy(&v, p, sizeof(v)); } while (0)
    g_imports = dlsym(h, "game_imports");
    g_functable = dlsym(h, "game_functable");
    SYM(g_num_imports, "game_num_imports"); SYM(g_functable_count, "game_functable_count");
    SYM(g_mod_base, "game_mod_base"); SYM(g_mod_size, "game_mod_size"); SYM(g_mod_entry, "game_mod_entry");
    SYM(g_mod_gp, "game_mod_gp"); SYM(g_mod_text_start, "game_mod_text_start"); SYM(g_mod_text_end, "game_mod_text_end");
#undef SYM
    if (!g_imports || !g_functable) fatal("game library: tables missing");
}
int tennis_main(int argc, char **argv) {
    InitializeCriticalSection(&g_logcs);
#else
int main(int argc, char **argv) {
    InitializeCriticalSection(&g_logcs);
    AddVectoredExceptionHandler(1, crash_handler);
    GetModuleFileNameA(NULL, g_root, sizeof(g_root));
    char *slash = strrchr(g_root, '\\');
    if (slash) *slash = 0;
#endif
    for (int i = 1; i < argc; i++) {
        extern int g_shot_every, g_autopress;
        extern int g_record_audio, g_shot_from;
        if (!strcmp(argv[i], "--autopress")) g_autopress = 1;
        if (!strcmp(argv[i], "--debug")) g_debug = 1;
        if (!strcmp(argv[i], "--record-audio")) g_record_audio = 1;
        if (!strcmp(argv[i], "--watch") && i + 1 < argc) {
            unsigned a = 0, m = 0;
            sscanf(argv[i + 1], "%x:%x", &a, &m);
            g_watch_addr = a; g_watch_min_a2 = m; g_fn_debug = 1;
        }
        if (!strcmp(argv[i], "--profile")) { extern int g_profile; g_profile = 1; }
        if (!strcmp(argv[i], "--fncov")) { g_fncov = calloc(0x100000, 2); g_fn_debug = 1; }
        if (!strcmp(argv[i], "--memsnap") && i + 1 < argc) {  // debugging: "t1,t2,..." seconds
            extern double g_memsnap_t[16]; extern int g_memsnap_n;
            char tmp[256]; strncpy(tmp, argv[i + 1], 255); tmp[255] = 0;
            for (char *tok = strtok(tmp, ",/"); tok && g_memsnap_n < 16; tok = strtok(NULL, ",/")) g_memsnap_t[g_memsnap_n++] = atof(tok);
        }
        if (!strcmp(argv[i], "--trace-at") && i + 1 < argc) g_trace_at_us = (uint64_t)atoi(argv[i + 1]) * 1000000ull;
        if (!strcmp(argv[i], "--ge-dump-at") && i + 1 < argc) g_ge_dump_at_us = (uint64_t)atoi(argv[i + 1]) * 1000000ull;
        if (!strcmp(argv[i], "--name") && i + 1 < argc) { extern char g_osk_auto[64]; strncpy(g_osk_auto, argv[i + 1], 63); }
        if (!strcmp(argv[i], "--input") && i + 1 < argc) { void platform_load_input_script(const char *); platform_load_input_script(argv[i + 1]); }
        if (!strcmp(argv[i], "--shots-from") && i + 1 < argc) g_shot_from = atoi(argv[i + 1]);
        if (!strcmp(argv[i], "--trace-hle")) g_log_hle = 1;
        if (!strcmp(argv[i], "--trace-motion")) { extern int g_trace_motion; g_trace_motion = 1; }
        if (!strcmp(argv[i], "--dump-motion")) { extern int g_trace_motion; g_trace_motion = 2; }
        else if (!strcmp(argv[i], "--shots") && i + 1 < argc) g_shot_every = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--exit-after") && i + 1 < argc) g_exit_after_us = (uint64_t)atoi(argv[++i]) * 1000000ull;
        else if (!strcmp(argv[i], "--root") && i + 1 < argc) strncpy(g_root, argv[++i], sizeof(g_root) - 1);
    }
    versus_parse_args(argc, argv);
    char logpath[MAX_PATH];
    snprintf(logpath, sizeof(logpath), "%s\\tennis.log", g_root);
    g_logf = fopen(logpath, "w");
    log_msg("Everybody's Tennis recomp - root %s", g_root);

    // the whole masked 512 MB window is backed so stray guest pointers cannot fault the host
    // (pages are only materialised when touched)
#ifdef __ANDROID__
    const char *game = "libgame.so";
    for (int i = 1; i + 1 < argc; i++) if (!strcmp(argv[i], "--game")) game = argv[i + 1];
    load_game(game);
    g_mem = mmap(NULL, 0x20000000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (g_mem == MAP_FAILED) g_mem = NULL;
#else
    g_mem = VirtualAlloc(NULL, 0x20000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
#endif
    if (!g_mem) fatal("cannot allocate guest memory");
    load_image();
    mem_init();
    io_init(g_root);
    kernel_init();
    ge_init();
    {   // PS2 character exported from the user's PS2 disc (tools/ps2/jun_export.py), optional
        void ps2char_init(const char *path);
        char p2[MAX_PATH + 32];
        snprintf(p2, sizeof(p2), "%s/ps2/jun.ps2c", g_root);
        ps2char_init(p2);
    }
    platform_init();
    audio_init();

    mem_register();
    kernel_register();
    io_register();
    gfx_register();
    ge_register();
    audio_register();
    utility_register();
    misc_register();
    hle_bind();

    // argument block: path of the executable
    const char *argp = "disc0:/PSP_GAME/SYSDIR/EBOOT.BIN";
    uint32_t len = (uint32_t)strlen(argp) + 1;
    uint32_t a = mem_alloc_raw(256, 1);
    memcpy(ADDR(a), argp, len);
    kernel_create_main_thread(g_mod_entry, len, a);
    kernel_run();
    return 0;
}
