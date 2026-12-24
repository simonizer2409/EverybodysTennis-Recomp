// High-level emulation of the PSP OS: shared declarations.
#pragma once
#include <stdint.h>
#include "cpu.h"

typedef struct { uint32_t stub; const char *lib; uint32_t nid; const char *name; } HleImport;
#ifdef TENNIS_SPLIT  // the translated game is a library of its own, loaded at start (Android)
extern const HleImport *g_imports;
extern int g_num_imports;
extern const FuncEntry *g_functable;
extern int g_functable_count;
extern uint32_t g_mod_base, g_mod_size, g_mod_entry, g_mod_gp, g_mod_text_start, g_mod_text_end;
#else
extern const HleImport g_imports[];
extern const int g_num_imports;
extern const FuncEntry g_functable[];
extern const int g_functable_count;
extern const uint32_t g_mod_base, g_mod_size, g_mod_entry, g_mod_gp, g_mod_text_start, g_mod_text_end;
#endif

void hle_call(Ctx *c, int idx);

// argument helpers
#define A0 (c->r[4])
#define A1 (c->r[5])
#define A2 (c->r[6])
#define A3 (c->r[7])
#define T0 (c->r[8])
#define T1 (c->r[9])
#define T2 (c->r[10])
#define T3 (c->r[11])
#define RET(v) (c->r[2] = (uint32_t)(v))
#define RET64(v) do { uint64_t _v = (uint64_t)(v); c->r[2] = (uint32_t)_v; c->r[3] = (uint32_t)(_v >> 32); } while (0)

typedef void (*HleFn)(Ctx *c);
typedef struct { uint32_t nid; HleFn fn; } HleReg;
void hle_register(const HleReg *regs, int count);

// error codes
#define SCE_KERNEL_ERROR_ILLEGAL_THID 0x80020198
#define SCE_KERNEL_ERROR_UNKNOWN_THID 0x80020198
#define SCE_KERNEL_ERROR_UNKNOWN_SEMID 0x80020199
#define SCE_KERNEL_ERROR_UNKNOWN_EVFID 0x8002019A
#define SCE_KERNEL_ERROR_WAIT_TIMEOUT 0x800201A8
#define SCE_KERNEL_ERROR_WAIT_CANCEL 0x800201A9
#define SCE_KERNEL_ERROR_SEMA_ZERO 0x800201AD
#define SCE_KERNEL_ERROR_EVF_COND 0x800201AF
#define SCE_KERNEL_ERROR_NO_MEMORY 0x80020190
#define SCE_KERNEL_ERROR_NOFILE 0x80010002
#define SCE_KERNEL_ERROR_MPP_EMPTY 0x800201B4   // the game compares against this value
#define SCE_KERNEL_ERROR_MPP_FULL 0x800201B3
#define SCE_KERNEL_ERROR_NO_MEMORY_FPL 0x800201B2

// memory (mem.c)
void mem_init(void);
uint32_t mem_alloc(int partition, int type, uint32_t size, uint32_t addr, const char *name);
int mem_free_block(uint32_t uid);
uint32_t mem_block_addr(uint32_t uid);
uint32_t mem_alloc_raw(uint32_t size, int high);  // returns address
void mem_free_raw(uint32_t addr);
void mem_register(void);

// kernel objects / threads (kernel.c)
typedef struct Thread Thread;
void kernel_init(void);
void kernel_run(void);                  // runs the scheduler forever
uint32_t kernel_create_main_thread(uint32_t entry, uint32_t argsize, uint32_t argp);
uint64_t kernel_time_us(void);
void kernel_add_pause(uint64_t us);  // settings menu: stop the guest clock for this long
extern volatile int g_paused;
void kernel_note_disc_read(void);    // fast loading: the game reads from the disc
int kernel_fast_loading(void);       // the guest clock is running ahead right now
extern uint64_t g_idle_us;           // host time without any runnable guest thread
extern volatile uint32_t g_loud_tick;   // GetTickCount of the last audible sound (audio.c)
extern uint64_t g_movie_us;          // guest time of the last movie activity (psmf.c)
int font_is_text_texture(uint32_t addr, uint32_t bufw, int w, int h);  // the game's glyph picture (font.c)
void kernel_wait_vblank(Ctx *c, int cb);
void kernel_delay(Ctx *c, uint32_t usec, int cb);
void kernel_yield_to_scheduler(void);
void kernel_wake_check(void);  // reschedule if a higher priority thread became ready
int kernel_vblank_count(void);
void kernel_register(void);
// call a guest function synchronously on the current thread (for callbacks)
uint32_t kernel_call_guest(Ctx *c, uint32_t addr, int nargs, const uint32_t *args);
Thread *kernel_current(void);
uint32_t kernel_create_host_thread(const char *name, int prio, void (*fn)(Ctx *c, void *arg), void *arg);
uint32_t kernel_alloc_uid(void);

// waitable helpers so other modules can block the current thread
typedef int (*WaitPred)(void *arg);
void kernel_block_until(Ctx *c, WaitPred pred, void *arg, uint64_t timeout_us, int *timed_out);

// io (io.c)
void io_init(const char *root);
void io_register(void);
const char *io_root(void);
const char *io_memstick(void);  // memory stick folder below the root ("memstick")
uint8_t *io_load_disc_file_by_header(const uint8_t *hdr, size_t n, uint32_t *size_out);
uint8_t *io_load_disc_path(const char *psp_path, uint32_t *size_out);
void audio_init(void);
#define LIM_AHEAD 64
typedef struct { int32_t delay[LIM_AHEAD * 2]; float need[LIM_AHEAD], ramp[LIM_AHEAD], down; int pos, busy; } Limiter;  // all 0 at the start
void audio_limit(Limiter *l, int32_t *x, int frames, int top);  // audio.c

// display / ctrl / ge (gfx.c, ge.c)
void gfx_register(void);
void ge_register(void);
void ge_init(void);
void misc_register(void);
void audio_register(void);
void utility_register(void);

// platform window (platform_win.c)
void platform_init(void);
int platform_pump(void);   // returns 0 when window closed
void platform_present(uint32_t fbaddr, int stride, int fmt);
uint32_t platform_buttons(void);
void platform_analog(uint8_t *x, uint8_t *y);
