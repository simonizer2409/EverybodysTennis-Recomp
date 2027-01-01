#define _GNU_SOURCE
#include <windows.h>
#include <pthread.h>
#include <semaphore.h>
#include <unistd.h>
#include <time.h>
#include <errno.h>
#include <dirent.h>
#include <dlfcn.h>
#include <fnmatch.h>
#include <sys/mman.h>
#undef fopen
#undef remove
#undef rename

// ---------------------------------------------------------------- time
void QueryPerformanceFrequency(LARGE_INTEGER *f) { f->QuadPart = 1000000000; }
void QueryPerformanceCounter(LARGE_INTEGER *c) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    c->QuadPart = (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}
DWORD GetTickCount(void) { LARGE_INTEGER c; QueryPerformanceCounter(&c); return (DWORD)(c.QuadPart / 1000000); }
void Sleep(DWORD ms) { struct timespec t = { ms / 1000, (long)(ms % 1000) * 1000000 }; nanosleep(&t, NULL); }
#define EPOCH 116444736000000000ull
static void from_u64(uint64_t v, FILETIME *ft) { ft->dwLowDateTime = (DWORD)v; ft->dwHighDateTime = (DWORD)(v >> 32); }
static uint64_t to_u64(const FILETIME *ft) { return ((uint64_t)ft->dwHighDateTime << 32) | ft->dwLowDateTime; }
void GetSystemTimeAsFileTime(FILETIME *ft) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    from_u64((uint64_t)t.tv_sec * 10000000 + (uint64_t)t.tv_nsec / 100 + EPOCH, ft);
}
static long tz_offset(time_t t) { struct tm l; localtime_r(&t, &l); return l.tm_gmtoff; }
int FileTimeToLocalFileTime(const FILETIME *a, FILETIME *b) {
    uint64_t v = to_u64(a);
    from_u64(v + (int64_t)tz_offset((time_t)((v - EPOCH) / 10000000)) * 10000000, b);
    return 1;
}
int FileTimeToSystemTime(const FILETIME *ft, SYSTEMTIME *s) {
    uint64_t v = to_u64(ft);
    time_t t = (time_t)((int64_t)(v - EPOCH) / 10000000);
    struct tm m;
    gmtime_r(&t, &m);
    s->wYear = (WORD)(m.tm_year + 1900); s->wMonth = (WORD)(m.tm_mon + 1); s->wDay = (WORD)m.tm_mday; s->wDayOfWeek = (WORD)m.tm_wday;
    s->wHour = (WORD)m.tm_hour; s->wMinute = (WORD)m.tm_min; s->wSecond = (WORD)m.tm_sec; s->wMilliseconds = (WORD)(v % 10000000 / 10000);
    return 1;
}
int SystemTimeToFileTime(const SYSTEMTIME *s, FILETIME *ft) {
    struct tm m = { 0 };
    m.tm_year = s->wYear - 1900; m.tm_mon = s->wMonth - 1; m.tm_mday = s->wDay; m.tm_hour = s->wHour; m.tm_min = s->wMinute; m.tm_sec = s->wSecond;
    from_u64((uint64_t)((int64_t)timegm(&m) * 10000000 + s->wMilliseconds * 10000) + EPOCH, ft);
    return 1;
}
void GetLocalTime(SYSTEMTIME *s) { FILETIME a, b; GetSystemTimeAsFileTime(&a); FileTimeToLocalFileTime(&a, &b); FileTimeToSystemTime(&b, s); }
DWORD GetTimeZoneInformation(TIME_ZONE_INFORMATION *tz) { tz->Bias = (LONG)(-tz_offset(time(NULL)) / 60); return 0; }

// ---------------------------------------------------------------- threads
typedef struct { LPTHREAD_START_ROUTINE fn; LPVOID arg; } Start;
#include <sched.h>
void all_cores(void) {  // the game itself is bound to the fastest cores (platform_android.c), what it starts is not
    cpu_set_t c;
    CPU_ZERO(&c);
    for (int i = 0; i < 64; i++) CPU_SET(i, &c);
    sched_setaffinity(0, sizeof(c), &c);
}
static void *thread_main(void *p) { all_cores(); Start s = *(Start *)p; free(p); s.fn(s.arg); return NULL; }
HANDLE CreateThread(void *sa, size_t stack, LPTHREAD_START_ROUTINE fn, LPVOID arg, DWORD flags, DWORD *id) {
    (void)sa; (void)stack; (void)flags; (void)id;
    Start *s = malloc(sizeof(*s));
    s->fn = fn; s->arg = arg;
    pthread_t t;
    if (pthread_create(&t, NULL, thread_main, s)) { free(s); return NULL; }
    pthread_detach(t);
    return (HANDLE)1;
}
typedef struct { pthread_mutex_t m; pthread_cond_t c; int set, manual; } Event;
HANDLE CreateEventA(void *sa, int manual, int initial, const char *name) {
    (void)sa; (void)name;
    Event *e = calloc(1, sizeof(*e));
    pthread_mutex_init(&e->m, NULL);
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&e->c, &a);
    e->set = initial; e->manual = manual;
    return e;
}
int SetEvent(HANDLE h) { Event *e = h; pthread_mutex_lock(&e->m); e->set = 1; pthread_cond_broadcast(&e->c); pthread_mutex_unlock(&e->m); return 1; }
DWORD WaitForSingleObject(HANDLE h, DWORD ms) {
    Event *e = h;
    DWORD r = 0;
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    if (ms != INFINITE) { t.tv_nsec += (long)(ms % 1000) * 1000000; t.tv_sec += ms / 1000 + t.tv_nsec / 1000000000; t.tv_nsec %= 1000000000; }
    pthread_mutex_lock(&e->m);
    while (!e->set) {
        if (ms == INFINITE) pthread_cond_wait(&e->c, &e->m);
        else if (pthread_cond_timedwait(&e->c, &e->m, &t) == ETIMEDOUT) { r = 0x102; break; }
    }
    if (!r && !e->manual) e->set = 0;
    pthread_mutex_unlock(&e->m);
    return r;
}
DWORD WaitForMultipleObjects(DWORD n, const HANDLE *h, int all, DWORD ms) { (void)all; for (DWORD i = 0; i < n; i++) WaitForSingleObject(h[i], ms); return 0; }
void GetSystemInfo(SYSTEM_INFO *si) { si->dwNumberOfProcessors = (DWORD)sysconf(_SC_NPROCESSORS_ONLN); }
void InitializeCriticalSection(CRITICAL_SECTION *c) {
    pthread_mutexattr_t a;
    pthread_mutexattr_init(&a);
    pthread_mutexattr_settype(&a, PTHREAD_MUTEX_RECURSIVE);
    c->m = malloc(sizeof(pthread_mutex_t));
    pthread_mutex_init(c->m, &a);
}
void EnterCriticalSection(CRITICAL_SECTION *c) { pthread_mutex_lock(c->m); }
void LeaveCriticalSection(CRITICAL_SECTION *c) { pthread_mutex_unlock(c->m); }
void ExitProcess(int code) { _exit(code); }

// ---------------------------------------------------------------- fibers: own stack, callee-saved registers
typedef struct Fiber { void *sp; void *stack; size_t size; void (*fn)(void *); void *arg; } Fiber;
static __thread Fiber *t_cur;
void fiber_switch(void **save_sp, void *load_sp);
#if defined(__aarch64__)
__asm__(
    ".text\n.align 4\n.global fiber_switch\n.hidden fiber_switch\n.type fiber_switch,%function\nfiber_switch:\n"
    "sub sp, sp, #176\n"
    "stp x19, x20, [sp, #0]\nstp x21, x22, [sp, #16]\nstp x23, x24, [sp, #32]\nstp x25, x26, [sp, #48]\n"
    "stp x27, x28, [sp, #64]\nstp x29, x30, [sp, #80]\n"
    "stp d8, d9, [sp, #96]\nstp d10, d11, [sp, #112]\nstp d12, d13, [sp, #128]\nstp d14, d15, [sp, #144]\n"
    "mov x9, sp\nstr x9, [x0]\nmov sp, x1\n"
    "ldp x19, x20, [sp, #0]\nldp x21, x22, [sp, #16]\nldp x23, x24, [sp, #32]\nldp x25, x26, [sp, #48]\n"
    "ldp x27, x28, [sp, #64]\nldp x29, x30, [sp, #80]\n"
    "ldp d8, d9, [sp, #96]\nldp d10, d11, [sp, #112]\nldp d12, d13, [sp, #128]\nldp d14, d15, [sp, #144]\n"
    "add sp, sp, #176\nret\n");
#elif defined(__x86_64__)
__asm__(
    ".text\n.align 16\n.global fiber_switch\n.hidden fiber_switch\n.type fiber_switch,@function\nfiber_switch:\n"
    "pushq %rbp\npushq %rbx\npushq %r12\npushq %r13\npushq %r14\npushq %r15\n"
    "movq %rsp, (%rdi)\nmovq %rsi, %rsp\n"
    "popq %r15\npopq %r14\npopq %r13\npopq %r12\npopq %rbx\npopq %rbp\nret\n");
#endif
static void fiber_entry(void) { Fiber *f = t_cur; f->fn(f->arg); abort(); }
LPVOID ConvertThreadToFiberEx(LPVOID p, DWORD flags) { (void)p; (void)flags; t_cur = calloc(1, sizeof(Fiber)); return t_cur; }
LPVOID CreateFiberEx(size_t commit, size_t reserve, DWORD flags, void (*fn)(LPVOID), LPVOID arg) {
    (void)commit; (void)flags;
    Fiber *f = calloc(1, sizeof(*f));
    f->size = reserve;
    f->stack = mmap(NULL, reserve, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (f->stack == MAP_FAILED) { free(f); return NULL; }
    mprotect(f->stack, 16384, PROT_NONE);  // guard
    f->fn = fn; f->arg = arg;
    uint64_t *sp = (uint64_t *)(((uintptr_t)f->stack + reserve - 64) & ~(uintptr_t)15);
#if defined(__aarch64__)
    sp -= 22;
    memset(sp, 0, 176);
    sp[11] = (uint64_t)fiber_entry;  // x30
#else
    *--sp = 0;                        // keeps the stack aligned at the entry
    *--sp = (uint64_t)fiber_entry;
    for (int i = 0; i < 6; i++) *--sp = 0;
#endif
    f->sp = sp;
    return f;
}
void SwitchToFiber(LPVOID p) { Fiber *from = t_cur, *to = p; t_cur = to; fiber_switch(&from->sp, to->sp); }
void DeleteFiber(LPVOID p) { Fiber *f = p; if (f->stack) munmap(f->stack, f->size); free(f); }

// ---------------------------------------------------------------- files
extern int g_iso_fd;  // the disc image chosen in the launcher (already open)
static const char *fix(const char *p, char *b) {
    size_t i = 0;
    for (; p[i] && i < 1023; i++) b[i] = p[i] == '\\' ? '/' : p[i];
    b[i] = 0;
    return b;
}
FILE *compat_fopen(const char *path, const char *mode) {
    char b[1024];
    fix(path, b);
    size_t n = strlen(b);
    if (g_iso_fd >= 0 && n > 9 && !strcmp(b + n - 9, "/disc.iso")) return fdopen(dup(g_iso_fd), "rb");
    return fopen(b, mode);
}
int compat_remove(const char *p) { char b[1024]; return remove(fix(p, b)); }
int compat_rename(const char *x, const char *y) { char a[1024], b[1024]; return rename(fix(x, a), fix(y, b)); }
int _mkdir(const char *p) { char b[1024]; return mkdir(fix(p, b), 0770); }
int _rmdir(const char *p) { char b[1024]; return rmdir(fix(p, b)); }
int CreateDirectoryA(const char *p, void *sa) { (void)sa; return _mkdir(p) == 0; }
int RemoveDirectoryA(const char *p) { return _rmdir(p) == 0; }
int DeleteFileA(const char *p) { return compat_remove(p) == 0; }
int MoveFileExA(const char *a, const char *b, DWORD f) { (void)f; return compat_rename(a, b) == 0; }
static int st_fill(const char *p, WIN32_FILE_ATTRIBUTE_DATA *d) {
    struct stat s;
    if (stat(p, &s)) return 0;
    d->dwFileAttributes = S_ISDIR(s.st_mode) ? FILE_ATTRIBUTE_DIRECTORY : 0x80;
    from_u64((uint64_t)s.st_mtime * 10000000 + EPOCH, &d->ftLastWriteTime);
    d->ftCreationTime = d->ftLastAccessTime = d->ftLastWriteTime;
    d->nFileSizeHigh = (DWORD)((uint64_t)s.st_size >> 32);
    d->nFileSizeLow = (DWORD)s.st_size;
    return 1;
}
DWORD GetFileAttributesA(const char *p) { char b[1024]; WIN32_FILE_ATTRIBUTE_DATA d; return st_fill(fix(p, b), &d) ? d.dwFileAttributes : INVALID_FILE_ATTRIBUTES; }
int GetFileAttributesExA(const char *p, int l, WIN32_FILE_ATTRIBUTE_DATA *d) { (void)l; char b[1024]; return st_fill(fix(p, b), d); }
typedef struct { DIR *d; char dir[1024], pat[260]; } Find;
int FindNextFileA(HANDLE h, WIN32_FIND_DATAA *o) {
    Find *f = h;
    struct dirent *e;
    while ((e = readdir(f->d))) {
        if (strcmp(f->pat, "*") && strcmp(f->pat, "*.*") && fnmatch(f->pat, e->d_name, FNM_CASEFOLD)) continue;
        char p[1400];
        snprintf(p, sizeof(p), "%s/%s", f->dir, e->d_name);
        WIN32_FILE_ATTRIBUTE_DATA d;
        if (!st_fill(p, &d)) continue;
        memcpy(o, &d, sizeof(d));
        strncpy(o->cFileName, e->d_name, 259);
        o->cFileName[259] = 0;
        return 1;
    }
    return 0;
}
HANDLE FindFirstFileA(const char *pattern, WIN32_FIND_DATAA *d) {
    Find *f = calloc(1, sizeof(*f));
    fix(pattern, f->dir);
    char *s = strrchr(f->dir, '/');
    if (s) { strncpy(f->pat, s + 1, 259); *s = 0; } else strcpy(f->pat, "*");
    f->d = opendir(f->dir);
    if (!f->d) { free(f); return INVALID_HANDLE_VALUE; }
    if (!FindNextFileA(f, d)) { FindClose(f); return INVALID_HANDLE_VALUE; }
    return f;
}
int FindClose(HANDLE h) { Find *f = h; closedir(f->d); free(f); return 1; }

// ini files
DWORD GetPrivateProfileStringA(const char *sec, const char *key, const char *def, char *out, DWORD n, const char *ini) {
    char b[1024], line[600];
    int in = 0;
    strncpy(out, def ? def : "", n - 1);
    out[n - 1] = 0;
    FILE *f = fopen(fix(ini, b), "r");
    if (!f) return (DWORD)strlen(out);
    size_t sl = strlen(sec), kl = strlen(key);
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        size_t l = strlen(p);
        while (l && (p[l - 1] == '\n' || p[l - 1] == '\r' || p[l - 1] == ' ')) p[--l] = 0;
        if (*p == '[') in = !strncasecmp(p + 1, sec, sl) && p[sl + 1] == ']';
        else if (in && !strncasecmp(p, key, kl)) {
            char *q = p + kl;
            while (*q == ' ') q++;
            if (*q != '=') continue;
            q++;
            while (*q == ' ') q++;
            strncpy(out, q, n - 1);
            out[n - 1] = 0;
            break;
        }
    }
    fclose(f);
    return (DWORD)strlen(out);
}
UINT GetPrivateProfileIntA(const char *sec, const char *key, int def, const char *ini) {
    char v[64];
    if (!GetPrivateProfileStringA(sec, key, "", v, sizeof(v), ini)) return (UINT)def;
    return (UINT)atoi(v);
}

// ---------------------------------------------------------------- libraries
HMODULE LoadLibraryA(const char *name) {
    char so[128];
    snprintf(so, sizeof(so), "lib%s", name);  // avcodec-62.dll -> libavcodec.so
    char *dash = strchr(so, '-');
    if (dash) strcpy(dash, ".so");
    return dlopen(so, RTLD_NOW);
}
FARPROC GetProcAddress(HMODULE m, const char *name) { return dlsym(m, name); }

// ---------------------------------------------------------------- glyphs
int platform_glyph(int px, uint32_t code, int *m, uint8_t **bits);  // platform_android.c
typedef struct { int px; } SysFont;
static SysFont *g_sel;
HFONT compat_font(int px) { SysFont *f = calloc(1, sizeof(*f)); f->px = px; return f; }
HGDIOBJ SelectObject(HDC dc, HGDIOBJ o) { (void)dc; g_sel = o; return o; }
int DeleteObject(HGDIOBJ o) { if (o == g_sel) g_sel = NULL; free(o); return 1; }
// m: width, height, left, top, advance, ascent, descent, max width
DWORD GetGlyphOutlineW(HDC dc, UINT code, UINT fmt, GLYPHMETRICS *gm, DWORD n, void *buf, const MAT2 *mat) {
    (void)dc; (void)fmt; (void)mat;
    int m[8];
    uint8_t *bits = NULL;
    if (!g_sel || !platform_glyph(g_sel->px, code, m, &bits)) return GDI_ERROR;
    gm->gmBlackBoxX = (UINT)m[0]; gm->gmBlackBoxY = (UINT)m[1];
    gm->gmptGlyphOrigin.x = m[2]; gm->gmptGlyphOrigin.y = m[3];
    gm->gmCellIncX = (short)m[4]; gm->gmCellIncY = 0;
    DWORD stride = ((DWORD)m[0] + 3) & ~3u, size = stride * (DWORD)m[1];
    if (buf && n >= size)
        for (int y = 0; y < m[1]; y++)
            for (int x = 0; x < m[0]; x++) ((uint8_t *)buf)[(DWORD)y * stride + (DWORD)x] = (uint8_t)(bits[y * m[0] + x] * 64 / 255);
    free(bits);
    return size;
}
int GetTextMetricsW(HDC dc, TEXTMETRICW *tm) {
    (void)dc;
    int m[8] = { 0 };
    uint8_t *bits = NULL;
    if (g_sel) platform_glyph(g_sel->px, 'M', m, &bits);
    free(bits);
    tm->tmAscent = m[5]; tm->tmDescent = m[6]; tm->tmHeight = m[5] + m[6]; tm->tmMaxCharWidth = m[7];
    return 1;
}
