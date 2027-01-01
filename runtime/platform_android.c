// Android: connection between the app (GameActivity.kt) and the game: screen, input, pause, text input,
// glyphs. The game runs on a thread of its own; its guest threads are fibers, so Java is only called
// from the helper thread below (Java checks the stack of its threads).
#ifdef __ANDROID__
#define _GNU_SOURCE  // sched_setaffinity
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <jni.h>
#include <pthread.h>
#include <unistd.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <dlfcn.h>
#include <sys/prctl.h>
#include <sched.h>
#include <windows.h>
#include "hle.h"
#include "log.h"
#include "settings.h"
#include "versus.h"

int g_iso_fd = -1;
volatile int g_audio_hold;
Settings g_cfg;
static char g_ini[MAX_PATH];
static float g_screen_nits;  // brightest light of the screen, 0: no HDR10
static int g_sys_lang = 1;  // PSP language id of the phone's language

int tennis_main(int argc, char **argv);
static JavaVM *g_vm;
static jobject g_host;  // GameActivity

// ---------------------------------------------------------------- settings (written by the launcher)
static const char *g_lang_code[6] = { "auto", "en", "fr", "es", "de", "it" };
int settings_game_language(void) { return g_cfg.game_lang ? g_cfg.game_lang : g_sys_lang; }
int settings_text_language(void) { int l = settings_game_language(); return l >= 1 && l <= 5 ? l - 1 : 0; }
void settings_save(void) {}

static int get(const char *sec, const char *key, int def, int lo, int hi) {
    int v = (int)GetPrivateProfileIntA(sec, key, def, g_ini);
    return v < lo ? lo : v > hi ? hi : v;
}
void settings_load(void) {
    snprintf(g_ini, sizeof(g_ini), "%s\\tennis.ini", io_root());
    g_cfg.renderer = get("video", "renderer", 1, 0, 1);
    g_cfg.res = get("video", "resolution", 3, 1, 8);
    g_cfg.filter = get("video", "filter", 1, 0, 2);
    g_cfg.msaa = get("video", "msaa", 1, 0, 3);
    g_cfg.up2d = get("video", "upscale2d", 1, 0, 1);
    g_cfg.bright = get("color", "brightness", 100, 50, 150);
    g_cfg.contrast = get("color", "contrast", 100, 50, 150);
    g_cfg.satur = get("color", "saturation", 100, 0, 200);
    g_cfg.bloom = get("color", "glow", 0, 0, 100);
    g_cfg.framegen = get("framegen", "on", 0, 0, 3);
    g_cfg.fg_limit = get("framegen", "limit", 0, 0, 3);
    g_cfg.hdr = g_screen_nits > 0 && get("color", "hdr", 0, 0, 1);
    g_cfg.hdr_white = get("color", "white", 0, 0, 400);
    if (g_cfg.hdr_white && g_cfg.hdr_white < 80) g_cfg.hdr_white = 80;
    g_cfg.hdr_gamut = get("color", "hdrcolours", 20, 0, 100);
    g_cfg.hdr_boost = get("color", "hdrhighlights", 60, 0, 100);
    g_cfg.fxaa = get("video", "fxaa", 0, 0, 1);
    g_cfg.aniso = get("video", "anisotropic", 2, 0, 4);
    g_cfg.scaling = get("video", "scaling", 0, 0, 2);
    g_cfg.show_fps = get("video", "showfps", 0, 0, 1);
    g_cfg.aspect = get("video", "aspect", 0, 0, 4);
    static const float r[5] = { 480.f / 272.f, 1.6f, 1.5f, 4.f / 3.f, 19.5f / 9.f };
    aspect_set(r[g_cfg.aspect]);
    g_cfg.vsync = get("video", "vsync", 1, 0, 1);
    g_cfg.lower = get("video", "lowerwhenbehind", 1, 0, 1);
    g_cfg.sharp = get("video", "sharptext", 1, 0, 1);
    g_cfg.texpack = get("video", "texturepack", 1, 0, 1);
    g_cfg.remaster = get("video", "remaster", 0, 0, 2);  // off unless asked for: heavy for phones
    g_cfg.fastload = get("general", "fastloading", 1, 0, 1);
    g_cfg.versus = get("multiplayer", "versus", 0, 0, 2);
    char lang[16];
    GetPrivateProfileStringA("general", "ui_language", "", lang, sizeof(lang), g_ini);
    g_cfg.ui_lang = !strcmp(lang, "de") ? 0 : !strcmp(lang, "en") ? 1 : g_sys_lang != 4;
    GetPrivateProfileStringA("general", "game_language", "auto", lang, sizeof(lang), g_ini);
    g_cfg.game_lang = 0;
    for (int i = 1; i <= 5; i++) if (!strcmp(lang, g_lang_code[i])) g_cfg.game_lang = i;
    g_cfg.vol_master = get("audio", "volume", 100, 0, 200);
    g_cfg.vol_music = get("audio", "music", 100, 0, 200);
    g_cfg.vol_sfx = get("audio", "effects", 100, 0, 200);
}

// ---------------------------------------------------------------- calls into Java
enum { CALL_GLYPH = 1, CALL_TEXT, CALL_FATAL, CALL_OVERLAY };
static pthread_mutex_t g_call_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_call_c = PTHREAD_COND_INITIALIZER;
static int g_call, g_call_done;
static int g_arg[4], g_out[8];
static uint8_t *g_out_bits;
static const char *g_call_text;
static uint16_t g_text16[512];   // prompt / text in, text out
static int g_text16_n;

static void *java_thread(void *p) {
    (void)p;
    JNIEnv *e;
    (*g_vm)->AttachCurrentThread(g_vm, &e, NULL);
    jclass k = (*e)->GetObjectClass(e, g_host);
    jmethodID m_glyph = (*e)->GetMethodID(e, k, "glyph", "(II[I)[B");
    jmethodID m_text = (*e)->GetMethodID(e, k, "askText", "(Ljava/lang/String;I)Ljava/lang/String;");
    jmethodID m_fatal = (*e)->GetMethodID(e, k, "fatal", "(Ljava/lang/String;)V");
    jmethodID m_overlay = (*e)->GetMethodID(e, k, "overlay", "(IIII)V");
    for (;;) {
        pthread_mutex_lock(&g_call_m);
        while (!g_call) pthread_cond_wait(&g_call_c, &g_call_m);
        int what = g_call;
        pthread_mutex_unlock(&g_call_m);
        (*e)->PushLocalFrame(e, 16);
        if (what == CALL_GLYPH) {
            jintArray a = (*e)->NewIntArray(e, 8);
            jbyteArray b = (*e)->CallObjectMethod(e, g_host, m_glyph, g_arg[0], g_arg[1], a);
            (*e)->GetIntArrayRegion(e, a, 0, 8, g_out);
            jsize n = b ? (*e)->GetArrayLength(e, b) : 0;
            g_out_bits = malloc((size_t)n + 1);
            if (n) (*e)->GetByteArrayRegion(e, b, 0, n, (jbyte *)g_out_bits);
        } else if (what == CALL_TEXT) {
            jstring s = (*e)->NewString(e, g_text16, g_text16_n);
            jstring r = (*e)->CallObjectMethod(e, g_host, m_text, s, g_arg[0]);
            g_text16_n = -1;
            if (r) {
                g_text16_n = (*e)->GetStringLength(e, r);
                if (g_text16_n > 127) g_text16_n = 127;
                (*e)->GetStringRegion(e, r, 0, g_text16_n, g_text16);
            }
        } else if (what == CALL_FATAL) {
            (*e)->CallVoidMethod(e, g_host, m_fatal, (*e)->NewStringUTF(e, g_call_text));
        } else if (what == CALL_OVERLAY) {
            (*e)->CallVoidMethod(e, g_host, m_overlay, g_arg[0], g_arg[1], g_arg[2], g_arg[3]);
        }
        if ((*e)->ExceptionCheck(e)) { (*e)->ExceptionDescribe(e); (*e)->ExceptionClear(e); }
        (*e)->PopLocalFrame(e, NULL);
        pthread_mutex_lock(&g_call_m);
        g_call = 0;
        g_call_done = 1;
        pthread_cond_broadcast(&g_call_c);
        pthread_mutex_unlock(&g_call_m);
    }
    return NULL;
}
static pthread_mutex_t g_one = PTHREAD_MUTEX_INITIALIZER;
static void java_call(int what) {  // g_one is held
    pthread_mutex_lock(&g_call_m);
    g_call_done = 0;
    g_call = what;
    pthread_cond_broadcast(&g_call_c);
    while (!g_call_done) pthread_cond_wait(&g_call_c, &g_call_m);
    pthread_mutex_unlock(&g_call_m);
}
int platform_glyph(int px, uint32_t code, int *m, uint8_t **bits) {
    pthread_mutex_lock(&g_one);
    g_arg[0] = px; g_arg[1] = (int)code;
    g_out_bits = NULL;
    memset(g_out, 0, sizeof(g_out));
    java_call(CALL_GLYPH);
    memcpy(m, g_out, sizeof(g_out));
    *bits = g_out_bits;
    pthread_mutex_unlock(&g_one);
    return 1;
}
// ---------------------------------------------------------------- texture packs in a folder the user chose (texpack.inc)
// Called on the threads of texpack.inc only, which are no fibers: they may talk to Java themselves.
static JNIEnv *java_env(void) {
    JNIEnv *e = NULL;
    if ((*g_vm)->GetEnv(g_vm, (void **)&e, JNI_VERSION_1_6) != JNI_OK) (*g_vm)->AttachCurrentThread(g_vm, &e, NULL);
    return e;
}
void platform_java_detach(void) { (*g_vm)->DetachCurrentThread(g_vm); }
static int java_failed(JNIEnv *e) {
    if (!(*e)->ExceptionCheck(e)) return 0;
    (*e)->ExceptionDescribe(e);
    (*e)->ExceptionClear(e);
    return 1;
}
int platform_packs(char (*name)[64], int max) {  // -1: no folder chosen
    JNIEnv *e = java_env();
    if (!e || (*e)->PushLocalFrame(e, 48)) return -1;
    jmethodID m = (*e)->GetMethodID(e, (*e)->GetObjectClass(e, g_host), "packs", "()[Ljava/lang/String;");
    jobjectArray a = m ? (*e)->CallObjectMethod(e, g_host, m) : NULL;
    int n = java_failed(e) ? 0 : a ? (*e)->GetArrayLength(e, a) : -1;
    if (n > max) n = max;
    for (int i = 0; i < n; i++) {
        jstring s = (*e)->GetObjectArrayElement(e, a, i);
        const char *c = (*e)->GetStringUTFChars(e, s, NULL);
        snprintf(name[i], 64, "%s", c);
        (*e)->ReleaseStringUTFChars(e, s, c);
    }
    (*e)->PopLocalFrame(e, NULL);
    return n;
}
int platform_pack_open(int folder, const char *name) {
    JNIEnv *e = java_env();
    if (!e || (*e)->PushLocalFrame(e, 8)) return -1;
    static jmethodID m;
    if (!m) m = (*e)->GetMethodID(e, (*e)->GetObjectClass(e, g_host), "packFile", "(ILjava/lang/String;)I");
    int fd = m ? (*e)->CallIntMethod(e, g_host, m, folder, (*e)->NewStringUTF(e, name)) : -1;
    if (java_failed(e)) fd = -1;
    (*e)->PopLocalFrame(e, NULL);
    return fd;
}
char *platform_pack_names(int folder) {
    JNIEnv *e = java_env();
    if (!e || (*e)->PushLocalFrame(e, 8)) return NULL;
    jmethodID m = (*e)->GetMethodID(e, (*e)->GetObjectClass(e, g_host), "packNames", "(I)Ljava/lang/String;");
    jstring s = m ? (*e)->CallObjectMethod(e, g_host, m, folder) : NULL;
    char *r = NULL;
    if (!java_failed(e) && s) {
        const char *c = (*e)->GetStringUTFChars(e, s, NULL);
        if (c) { r = strdup(c); (*e)->ReleaseStringUTFChars(e, s, c); }
    }
    (*e)->PopLocalFrame(e, NULL);
    return r;
}
void platform_fatal(const char *text) {
    pthread_mutex_lock(&g_one);
    g_call_text = text;
    java_call(CALL_FATAL);
    pthread_mutex_unlock(&g_one);
    for (;;) sleep(1);  // the app shows the message and ends the process
}

// ---------------------------------------------------------------- text input (sceUtilityOsk)
char g_osk_auto[64];
static int g_osk_status;
static void sceUtilityOskInitStart(Ctx *c) {
    uint32_t p = A0, data = RD32(p + 0x34);
    uint32_t in = RD32(data + 0x20), out = RD32(data + 0x28);
    int limit = (int)RD32(data + 0x30), n = 0;
    if (limit <= 0 || limit > 127) limit = 127;
    pthread_mutex_lock(&g_one);
    g_text16_n = 0;
    if (g_osk_auto[0]) { for (; g_osk_auto[n]; n++) g_text16[n] = (uint8_t)g_osk_auto[n]; g_text16_n = n; }
    else {
        if (in) for (; n < 127 && RD16(in + (uint32_t)n * 2); n++) g_text16[n] = (uint16_t)RD16(in + (uint32_t)n * 2);
        g_text16_n = n;
        g_arg[0] = limit;
        java_call(CALL_TEXT);
    }
    int ok = g_text16_n >= 0;
    if (ok) {
        for (n = 0; n < limit && n < g_text16_n; n++) WR16(out + (uint32_t)n * 2, g_text16[n]);
    } else for (n = 0; in && n < limit && RD16(in + (uint32_t)n * 2); n++) WR16(out + (uint32_t)n * 2, (uint16_t)RD16(in + (uint32_t)n * 2));
    pthread_mutex_unlock(&g_one);
    WR16(out + (uint32_t)n * 2, 0);
    WR32(data + 0x2C, ok ? 2 : 1);
    WR32(p + 0x1C, 0);
    WR32(p + 0x38, 0);
    g_osk_status = 1;
    RET(0);
}
static void sceUtilityOskUpdate(Ctx *c) { if (g_osk_status == 2) g_osk_status = 3; RET(0); }
static void sceUtilityOskShutdownStart(Ctx *c) { g_osk_status = 4; RET(0); }
static void sceUtilityOskGetStatus(Ctx *c) {
    int s = g_osk_status;
    RET(s);
    if (s == 1) g_osk_status = 2;
    else if (s == 4) g_osk_status = 0;
}
void osk_register(void) {
    static const HleReg regs[] = {
        { 0xF6269B82, sceUtilityOskInitStart }, { 0x4B85C861, sceUtilityOskUpdate },
        { 0x3DFAEBA9, sceUtilityOskShutdownStart }, { 0xF3F76017, sceUtilityOskGetStatus },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}

// ---------------------------------------------------------------- scripted input (tests)
typedef struct { double t; uint32_t b; int hold; } Ev;
static Ev g_ev[2][512];
static int g_nev[2];
int g_autopress, g_shot_every, g_shot_from;
static void load_script(const char *path, int p) {
    static const struct { const char *n; uint32_t b; } map[] = {
        { "UP", 0x10 }, { "DOWN", 0x40 }, { "LEFT", 0x80 }, { "RIGHT", 0x20 }, { "CROSS", 0x4000 }, { "CIRCLE", 0x2000 },
        { "SQUARE", 0x8000 }, { "TRIANGLE", 0x1000 }, { "L", 0x100 }, { "R", 0x200 }, { "START", 0x8 }, { "SELECT", 0x1 },
        { "L2", 0x10000 }, { "R2", 0x20000 } };
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[256], btn[128];
    while (fgets(line, sizeof(line), f) && g_nev[p] < 512) {
        Ev e = { 0, 0, 150 };
        if (sscanf(line, "%lf %127s %d", &e.t, btn, &e.hold) < 2) continue;
        for (size_t i = 0; i < sizeof(map) / sizeof(map[0]); i++) if (!strcasecmp(btn, map[i].n)) e.b = map[i].b;
        if (e.b) g_ev[p][g_nev[p]++] = e;
    }
    fclose(f);
    log_msg("input script %s: %d events", path, g_nev[p]);
}
void platform_load_input_script(const char *path) { load_script(path, 0); }
void platform_load_input_script2(const char *path) { load_script(path, 1); }
static uint32_t script(int p) {
    double now = kernel_time_us() / 1e6;
    uint32_t b = 0;
    for (int i = 0; i < g_nev[p]; i++) if (now >= g_ev[p][i].t && now < g_ev[p][i].t + g_ev[p][i].hold / 1000.0) b |= g_ev[p][i].b;
    return b;
}

// ---------------------------------------------------------------- input
static volatile uint32_t g_pad[2];
static volatile int g_stick[2] = { 0x8080, 0x8080 };  // y << 8 | x
static int g_last_was_back;
// the triggers (L2 0x10000, R2 0x20000) are L / R, except in the character select, where they switch between the PSP
// and the PS2 roster (ps2char.c)
static uint32_t triggers(uint32_t b) { return (b & 0xFFFF) | (b & 0x10000 ? 0x100u : 0) | (b & 0x20000 ? 0x200u : 0); }
uint32_t ps2sel_buttons(uint32_t b, int l2, int r2);
int ps2sel_roster(void);
uint32_t platform_buttons(void) {
    uint32_t v = g_pad[0] | script(0), inj;
    if (versus_menu_pad2()) v |= g_pad[1] | script(1);
    if (versus_inject(&inj)) v = inj;
    else v = ps2sel_buttons(triggers(v), (v & 0x10000) != 0, (v & 0x20000) != 0);
    static uint32_t prev;
    if (v & ~prev & 0x6000) g_last_was_back = (v & ~prev & 0x2000) != 0;
    prev = v;
    return v;
}
int platform_last_was_back(void) { return g_last_was_back; }
void platform_analog(uint8_t *x, uint8_t *y) { int s = g_stick[0]; *x = (uint8_t)s; *y = (uint8_t)(s >> 8); }
uint32_t platform_buttons_p2(void) {
    uint32_t b = triggers(g_pad[1] | script(1));
    if (!versus_mirror()) return b;
    uint32_t o = b & ~0xF0u;
    if (b & 0x10) o |= 0x40;
    if (b & 0x40) o |= 0x10;
    if (b & 0x20) o |= 0x80;
    if (b & 0x80) o |= 0x20;
    return o;
}
void platform_analog_p2(uint8_t *x, uint8_t *y) {
    int s = g_stick[1];
    *x = (uint8_t)s; *y = (uint8_t)(s >> 8);
    if (versus_mirror()) { *x = (uint8_t)(255 - *x); *y = (uint8_t)(255 - *y); }
}

// ---------------------------------------------------------------- sign of the character select, black picture
static volatile int g_banner;
static volatile DWORD g_banner_until;
void platform_banner(int player) { g_banner = player; g_banner_until = GetTickCount() + 300; }
// the colour picker for Jun's costumes, asked for every frame; the app draws it (GameActivity.overlay)
static volatile int g_pick;  // 0 none, else 1 + costume * 5 + colour
static volatile DWORD g_pick_until;
int platform_picker(int on, int type, int sel) {
    g_pick = on ? 1 + (type & 1) * 5 + sel % 5 : 0;
    g_pick_until = GetTickCount() + 400;
    return 1;
}
static volatile DWORD g_cover_until;
static volatile int g_cover;
void platform_cover(int ms) { g_cover = ms > 0; g_cover_until = GetTickCount() + (DWORD)ms; }
void platform_notice(const char *utf8) { (void)utf8; }
void platform_shots_at(const char *s) { (void)s; }  // only for tests on the PC

// ---------------------------------------------------------------- screen
static pthread_mutex_t g_win_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t g_win_c = PTHREAD_COND_INITIALIZER;
static ANativeWindow *g_win;       // set by the app
static int g_win_changed;
static volatile int g_hold;        // the app is in the background
extern int g_drv_state;
extern double g_vk_wait_ms;
volatile int g_fps, g_fps_out;  // out: with generated pictures (0: none, -1: not possible)
extern int g_res;

static uint32_t *g_pixels;
static int g_pixels_n;
static void software_present(uint32_t fb, int stride, int fmt) {
    if (g_pixels_n != g_res) { free(g_pixels); g_pixels = malloc((size_t)480 * 272 * 4 * g_res * g_res); g_pixels_n = g_res; }
    int n = render_compose(fb, stride, fmt, g_pixels), w = 480 * n, h = 272 * n;
    if (ANativeWindow_getWidth(g_win) != w || ANativeWindow_getHeight(g_win) != h)
        ANativeWindow_setBuffersGeometry(g_win, w, h, WINDOW_FORMAT_RGBX_8888);
    ANativeWindow_Buffer b;
    if (ANativeWindow_lock(g_win, &b, NULL)) return;
    for (int y = 0; y < h && y < b.height; y++) {
        const uint32_t *s = g_pixels + (size_t)y * w;
        uint32_t *d = (uint32_t *)b.bits + (size_t)y * b.stride;
        if (g_cover) { memset(d, 0, (size_t)w * 4); continue; }
        for (int x = 0; x < w && x < b.width; x++) d[x] = ((s[x] >> 16) & 0xFF) | (s[x] & 0xFF00) | ((s[x] & 0xFF) << 16) | 0xFF000000u;
    }
    ANativeWindow_unlockAndPost(g_win);
}

// Android 13: tells the system how long the work for a picture takes, so that the processor runs fast enough
typedef struct Hints Hints;
static Hints *g_hint;
static int (*hint_report)(Hints *, int64_t);
static int (*hint_threads)(Hints *, const int32_t *, size_t);  // Android 14
static int32_t g_game_tid;
extern int32_t g_helper_tid[8], g_show_tid;
static void hint_helpers(void) {  // the threads that share the work of a picture, as soon as they run
    static int known;
    int32_t t[10] = { g_game_tid };
    int n = 1;
    for (int i = 0; i < 8; i++) { int32_t h = __atomic_load_n(&g_helper_tid[i], __ATOMIC_ACQUIRE); if (h) t[n++] = h; }
    int32_t show = __atomic_load_n(&g_show_tid, __ATOMIC_ACQUIRE);
    if (show) t[n++] = show;
    if (!hint_threads || n - 1 == known) return;
    known = n - 1;
    int r = hint_threads(g_hint, t, (size_t)n);
    log_msg("performance hints: %d threads%s", n, r ? ", refused" : "");
}
// Some phones leave the game on a middle core although their fastest cores have nothing to do. Every core whose top speed
// is the highest one may be used; if there is only one of them, the system decides as before.
static void fast_cores(void) {
    static cpu_set_t fast;
    static int n = -1, told;
    if (n < 0) {
        long best = 0;
        n = 0;
        for (int i = 0; i < 64; i++) {
            char p[96];
            long mhz = 0;
            snprintf(p, sizeof(p), "/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", i);
            FILE *f = fopen(p, "r");
            if (!f) continue;
            if (fscanf(f, "%ld", &mhz) != 1) mhz = 0;
            fclose(f);
            if (mhz > best) { best = mhz; n = 0; CPU_ZERO(&fast); }
            if (mhz && mhz == best) { CPU_SET(i, &fast); n++; }
        }
    }
    if (n < 2) return;
    int r = sched_setaffinity(0, sizeof(fast), &fast);
    if (!told++) log_msg("game thread: on the %d fastest cores%s", n, r ? ", refused" : "");
}
static void hint_init(void) {
    prctl(PR_SET_TIMERSLACK, 20000ul);
    void *l = dlopen("libandroid.so", RTLD_NOW);
    void *(*mgr)(void) = (void *(*)(void))dlsym(l, "APerformanceHint_getManager");
    Hints *(*make)(void *, const int32_t *, size_t, int64_t) = (Hints *(*)(void *, const int32_t *, size_t, int64_t))dlsym(l, "APerformanceHint_createSession");
    hint_report = (int (*)(Hints *, int64_t))dlsym(l, "APerformanceHint_reportActualWorkDuration");
    hint_threads = (int (*)(Hints *, const int32_t *, size_t))dlsym(l, "APerformanceHint_setThreads");
    int32_t tid = g_game_tid = gettid();
    void *m = mgr && make && hint_report ? mgr() : NULL;
    if (m) g_hint = make(m, &tid, 1, 14000000);  // a third of the time is kept free
    log_msg("performance hints: %s", g_hint ? "on" : "not on this phone");
}
void platform_init(void) {
    hint_init();
    settings_load();
    if (g_cfg.renderer && !render_gpu_init(NULL)) log_msg("renderer: software");
    render_set_resolution(g_cfg.res);
    log_msg("settings: %dx, msaa %d, aniso %d, fxaa %d, glow %d, hdr %d, generated pictures %d (limit %d), vsync %d, driver %d", g_cfg.res, g_cfg.msaa,
            g_cfg.aniso, g_cfg.fxaa, g_cfg.bloom, g_cfg.hdr, g_cfg.framegen, g_cfg.fg_limit, g_cfg.vsync, g_drv_state);
}

static int wait_window(void) {  // a window to draw on; the guest clock stands still without one
    if (g_win && !g_hold && !g_win_changed) return 1;
    LARGE_INTEGER a, b;
    QueryPerformanceCounter(&a);
    pthread_mutex_lock(&g_win_m);
    g_audio_hold = 1;
    if (g_gpu) gpu_resize(0, 0);          // gives the old surface back
    g_win_changed = 0;
    pthread_cond_broadcast(&g_win_c);
    while (!g_win || g_hold) {
        pthread_cond_wait(&g_win_c, &g_win_m);
        if (g_win_changed) { g_win_changed = 0; pthread_cond_broadcast(&g_win_c); }
    }
    g_audio_hold = 0;
    pthread_mutex_unlock(&g_win_m);
    QueryPerformanceCounter(&b);
    kernel_add_pause((uint64_t)(b.QuadPart - a.QuadPart) / 1000);
    return 1;
}
int platform_pump(void) {
    if (!g_win || g_hold || g_win_changed) { g_paused = 1; wait_window(); g_paused = 0; }
    return 1;
}
ANativeWindow *platform_window(void) { return g_win; }

static uint32_t g_disp_fb;
static int g_disp_stride, g_disp_fmt;
// between two game pictures: show the next generated picture when it is due
void platform_fg_tick(void) {
    if (!g_gpu || !g_disp_fb || !g_win || g_hold || g_win_changed || !fg_due()) return;
    gpu_present(g_disp_fb, g_disp_stride, g_disp_fmt, 0, 0, 0, 0, g_cfg.filter);
}

void platform_present(uint32_t fb, int stride, int fmt) {
    static uint32_t last;
    static int frames;
    static DWORD t0;
    if (g_cover && (int32_t)(g_cover_until - GetTickCount()) <= 0) g_cover = 0;
    int flip = fb != last;
    last = fb;
    DWORD now = GetTickCount();
    if (flip) frames++;
    static uint32_t flips;
    if (flip && ++flips % 150 == 0) fast_cores();  // not at the very start: the driver's threads would inherit it
    if (flip && g_hint) {  // work since the last picture, without waiting
        hint_helpers();
        extern uint64_t g_idle_us;
        static uint64_t t_us, idle_us;
        static double wait_ms;
        uint64_t t = kernel_time_us();
        int64_t busy = (int64_t)(t - t_us) - (int64_t)(g_idle_us - idle_us) - (int64_t)((g_vk_wait_ms - wait_ms) * 1000);
        if (t_us && busy > 0 && busy < 200000) hint_report(g_hint, busy * 1000);
        t_us = t; idle_us = g_idle_us; wait_ms = g_vk_wait_ms;
    }
    if (now - t0 >= 1000) {
        static int shown0;
        g_fps = (int)(frames * 1000u / (now - t0));
        g_fps_out = g_gpu && g_cfg.framegen && fg_failed() ? -1 : (int)((uint32_t)(g_fg_shown - shown0) * 1000u / (now - t0));
        shown0 = g_fg_shown;
        frames = 0; t0 = now;
    }
    static int shown[4];
    int over[4] = { g_banner && (int32_t)(g_banner_until - now) > 0 ? g_banner : 0, settings_text_language(), ps2sel_roster(),
                    g_pick && (int32_t)(g_pick_until - now) > 0 ? g_pick : 0 };
    if (memcmp(over, shown, sizeof(over))) {
        memcpy(shown, over, sizeof(shown));
        pthread_mutex_lock(&g_one);
        memcpy(g_arg, over, sizeof(over));
        java_call(CALL_OVERLAY);
        pthread_mutex_unlock(&g_one);
    }
    static uint32_t count;
    if ((!flip && (++count & 3)) || !g_win) return;  // pictures the processor writes do not flip
    // the phone cannot keep up: every second picture only, so that the game does not slow down
    extern uint64_t g_idle_us;
    extern int g_debug;
    static DWORD bt0, lowered_at;
    static uint64_t idle0;
    static int lowered, fl, odd;
    fl += flip;
    if (now - bt0 >= 1000) {
        uint64_t idle = g_idle_us - idle0, span = (uint64_t)(now - bt0) * 1000;
        static double wait0;
        static int behind, logs, every;
        static DWORD rest_until, rest_len = 8000;
        extern int g_fg_rest;
        double wait = g_vk_wait_ms - wait0;
        wait0 = g_vk_wait_ms;
        int least = g_cfg.framegen && !g_fg_rest && !fg_failed() ? 25 : 28;  // generated pictures fill up what is missing from 25 on
        behind = fl >= 10 && fl < least && span < 1300000 && !kernel_fast_loading() ? behind + 1 : 0;
        // generated pictures only make way when the phone has (almost) no time left; slow loading is no reason
        static int full;
        extern double g_io_wait_ms;
        static double io0;
        double io = (g_io_wait_ms - io0) * 1000;   // us
        io0 = g_io_wait_ms;
        full = fl >= 1 && fl < 25 && span < 5000000 && !kernel_fast_loading() && idle * 100 < span * 15 && io * 10 < span ? full + 1 : 0;
        if (g_debug || (behind && logs++ < 300) || ++every % 5 == 0)
            log_msg("load: %d flips, idle %d%%, waiting %d%%, lowered %d, behind %d", fl, (int)(idle * 100 / span), (int)(wait * 100000 / span), lowered, behind);
        if (g_fg_rest && (int32_t)(now - rest_until) >= 0) g_fg_rest = 0;
        if (full >= 2 && g_cfg.framegen && !g_fg_rest) {  // the game itself comes first; short pauses, longer only when it happens again and again
            if (now - rest_until > 45000) rest_len = 8000;
            g_fg_rest = 1; rest_until = now + rest_len; behind = full = 0;
            log_msg("framegen: too slow here (%d pictures, idle %d%%), off for %u s", fl, (int)(idle * 100 / span), (unsigned)(rest_len / 1000));
            if (rest_len < 32000) rest_len *= 2;
        } else if (behind >= 4 && g_gpu && g_cfg.lower && !lowered && idle * 20 < span * 7) { lowered = 1; lowered_at = now; }
        else if (lowered && now - lowered_at > 5000) lowered = behind = 0;
        idle0 = g_idle_us; bt0 = now; fl = 0;
    }
    if (flip) odd = lowered && !odd;  // left out until the next picture comes
    if (odd) { if (g_gpu && flip) gpu_skip_present(); return; }
    static DWORD fast_shown;  // fast loading: at most about 60 pictures per second
    g_gpu_novsync = kernel_fast_loading();
    if (g_gpu_novsync) {
        if (now - fast_shown < 15) { if (g_gpu && flip) gpu_skip_present(); return; }
        fast_shown = now;
    }
    g_disp_fb = fb; g_disp_stride = stride; g_disp_fmt = fmt;
    if (flip) g_fg_flip = 1;
    if (g_gpu) gpu_present(fb, stride, fmt, 0, 0, 0, 0, g_cfg.filter);
    else software_present(fb, stride, fmt);
}
int platform_covered(void) { return g_cover; }

// ---------------------------------------------------------------- JNI
typedef struct { char root[512], args[1024]; } StartArg;
static void *game_thread(void *p) {
    StartArg *s = p;
    char *argv[64] = { "tennis", "--root", s->root };
    int argc = 3;
    for (char *t = strtok(s->args, " "); t && argc < 63; t = strtok(NULL, " ")) argv[argc++] = t;
    argv[argc] = NULL;
    pthread_setname_np(pthread_self(), "game");
    nice(-4);
    tennis_main(argc, argv);
    return NULL;
}

// stderr goes to logcat
static void *log_thread(void *p) {
    int fd = (int)(intptr_t)p;
    char b[1024];
    int n = 0;
    for (;;) {
        ssize_t k = read(fd, b + n, sizeof(b) - 1 - (size_t)n);
        if (k <= 0) return NULL;
        n += (int)k;
        char *nl;
        b[n] = 0;
        while ((nl = strchr(b, '\n'))) { *nl = 0; __android_log_write(ANDROID_LOG_INFO, "tennis", b); n -= (int)(nl + 1 - b); memmove(b, nl + 1, (size_t)n + 1); }
        if (n >= (int)sizeof(b) - 2) n = 0;
    }
}

static void copy_str(JNIEnv *e, jstring s, char *d, size_t n) {
    const char *c = (*e)->GetStringUTFChars(e, s, NULL);
    strncpy(d, c, n - 1);
    d[n - 1] = 0;
    (*e)->ReleaseStringUTFChars(e, s, c);
}
#define JFN(name) JNIEXPORT void JNICALL Java_de_tennisrecomp_app_Native_##name
JFN(start)(JNIEnv *e, jclass k, jobject host, jstring root, jint iso_fd, jint lang, jstring args) {
    (void)k;
    static int started;
    if (started) return;
    started = 1;
    (*e)->GetJavaVM(e, &g_vm);
    g_host = (*e)->NewGlobalRef(e, host);
    g_iso_fd = iso_fd;
    g_sys_lang = lang;
    StartArg *s = calloc(1, sizeof(*s));
    copy_str(e, root, s->root, sizeof(s->root));
    copy_str(e, args, s->args, sizeof(s->args));
    int fds[2];
    pthread_t t;
    if (!pipe(fds)) { dup2(fds[1], 2); setvbuf(stderr, NULL, _IOLBF, 0); pthread_create(&t, NULL, log_thread, (void *)(intptr_t)fds[0]); }
    pthread_create(&t, NULL, java_thread, NULL);
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 8 << 20);
    pthread_create(&t, &a, game_thread, s);
}
JNIEXPORT jint JNICALL Java_de_tennisrecomp_app_Native_checkDisc(JNIEnv *e, jclass k, jint fd) {
    int io_check(FILE *f);
    (void)e; (void)k;
    FILE *f = fdopen(dup(fd), "rb");
    if (!f) return 1;
    int r = io_check(f);
    fclose(f);
    return r;
}
JFN(surface)(JNIEnv *e, jclass k, jobject surface) {
    (void)k;
    pthread_mutex_lock(&g_win_m);
    ANativeWindow *old = g_win;
    g_win = surface ? ANativeWindow_fromSurface(e, surface) : NULL;
    g_win_changed = 1;
    pthread_cond_broadcast(&g_win_c);
    if (old) {  // until the game has let go of the old window
        for (int i = 0; g_win_changed && i < 20; i++) {
            struct timespec t;
            clock_gettime(CLOCK_REALTIME, &t);
            t.tv_nsec += 50000000;
            if (t.tv_nsec >= 1000000000) { t.tv_sec++; t.tv_nsec -= 1000000000; }
            pthread_cond_timedwait(&g_win_c, &g_win_m, &t);
        }
        ANativeWindow_release(old);
    }
    pthread_mutex_unlock(&g_win_m);
}
JFN(hold)(JNIEnv *e, jclass k, jboolean on) {
    (void)e; (void)k;
    pthread_mutex_lock(&g_win_m);
    g_hold = on;
    pthread_cond_broadcast(&g_win_c);
    pthread_mutex_unlock(&g_win_m);
}
JFN(pad)(JNIEnv *e, jclass k, jint player, jint buttons, jint x, jint y) {
    (void)e; (void)k;
    g_pad[player & 1] = (uint32_t)buttons;
    g_stick[player & 1] = (y << 8) | (x & 0xFF);
}
void gpu_driver(const char *path);
void gpu_view(int w, int h);
JFN(view)(JNIEnv *e, jclass k, jint w, jint h) { (void)e; (void)k; gpu_view(w, h); }
JFN(driver)(JNIEnv *e, jclass k, jstring path, jint draw, jboolean flicker) {  // a Vulkan driver of the user, before the start
    (void)k;
    char p[512];
    copy_str(e, path, p, sizeof(p));
    gpu_driver(p);
    // switches of the Turnip driver, which it reads when it starts
    if (draw == 1) setenv("TU_DEBUG", "sysmem", 1);
    else if (draw == 2) setenv("TU_DEBUG", "gmem", 1);
    if (flicker) setenv("FD_DEV_FEATURES", "enable_tp_ubwc_flag_hint=1", 1);
}
JNIEXPORT jint JNICALL Java_de_tennisrecomp_app_Native_driverState(JNIEnv *e, jclass k) { (void)e; (void)k; return g_drv_state; }
JNIEXPORT jint JNICALL Java_de_tennisrecomp_app_Native_fpsOut(JNIEnv *e, jclass k) { (void)e; (void)k; return g_fps_out; }
void gpu_hdr_max(float nits);
JFN(screen)(JNIEnv *e, jclass k, jfloat hz, jfloat nits) {  // refresh rate, brightest light
    (void)e; (void)k;
    if (hz > 1) g_fg_hz = hz;
    g_screen_nits = nits;
    gpu_hdr_max(nits);
}
JNIEXPORT jint JNICALL Java_de_tennisrecomp_app_Native_fps(JNIEnv *e, jclass k) { (void)e; (void)k; return g_fps; }
#endif
