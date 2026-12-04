// Android: a Vulkan driver chosen by the user (Turnip for Adreno chips, imported as a zip file) instead of the phone's own.
//
// Android's libvulkan only opens the driver of the phone, so the driver is opened directly (it is an Android hardware
// module with the symbol HMI). It needs system libraries that apps may not use, so the linker is asked in the name of
// a system library. Such a driver knows nothing about windows (that is libvulkan's part), so the pictures for the screen
// are made here: hardware buffers, drawn through VK_ANDROID_native_buffer and shown with ASurfaceControl.
#include <dlfcn.h>
#include <elf.h>
#include <errno.h>
#include <poll.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#include <android/dlext.h>
#include <android/hardware_buffer.h>
#include <android/data_space.h>
#include <android/hdr_metadata.h>
// android/surface_control.h is for C++ only
typedef struct ASurfaceControl ASurfaceControl;
typedef struct ASurfaceTransaction ASurfaceTransaction;
typedef struct ASurfaceTransactionStats ASurfaceTransactionStats;
ASurfaceControl *ASurfaceControl_createFromWindow(ANativeWindow *, const char *);
void ASurfaceControl_release(ASurfaceControl *);
ASurfaceTransaction *ASurfaceTransaction_create(void);
void ASurfaceTransaction_delete(ASurfaceTransaction *);
void ASurfaceTransaction_apply(ASurfaceTransaction *);
void ASurfaceTransaction_setOnComplete(ASurfaceTransaction *, void *, void (*)(void *, ASurfaceTransactionStats *));
int ASurfaceTransactionStats_getPreviousReleaseFenceFd(ASurfaceTransactionStats *, ASurfaceControl *);
void ASurfaceTransaction_reparent(ASurfaceTransaction *, ASurfaceControl *, ASurfaceControl *);
void ASurfaceTransaction_setVisibility(ASurfaceTransaction *, ASurfaceControl *, int8_t);  // 1 show
void ASurfaceTransaction_setBuffer(ASurfaceTransaction *, ASurfaceControl *, AHardwareBuffer *, int);
void ASurfaceTransaction_setBufferTransparency(ASurfaceTransaction *, ASurfaceControl *, int8_t);  // 2 opaque
void ASurfaceTransaction_setBufferDataSpace(ASurfaceTransaction *, ASurfaceControl *, int32_t);
void ASurfaceTransaction_setGeometry(ASurfaceTransaction *, ASurfaceControl *, const ARect *, const ARect *, int32_t);
void ASurfaceTransaction_setHdrMetadata_smpte2086(ASurfaceTransaction *, ASurfaceControl *, struct AHdrMetadata_smpte2086 *);
void ASurfaceTransaction_setHdrMetadata_cta861_3(ASurfaceTransaction *, ASurfaceControl *, struct AHdrMetadata_cta861_3 *);
#include <android/asset_manager.h>

static char g_drv_path[512];
int g_drv_state;  // 0 the phone's driver, 1 the chosen one, -1 the chosen one did not work
static volatile int g_ws_w, g_ws_h;  // size of the view on the screen, as Java knows it
void gpu_view(int w, int h) { g_ws_w = w; g_ws_h = h; }
void gpu_driver(const char *path) { strncpy(g_drv_path, path, sizeof(g_drv_path) - 1); }

// ---------------------------------------------------------------- opening the driver
// a function of the linker itself: its symbol table lies in memory
static void *linker_sym(const char *name) {
    const uint8_t *b = (const uint8_t *)getauxval(AT_BASE);
    if (!b || memcmp(b, ELFMAG, SELFMAG)) return NULL;
    const Elf64_Ehdr *eh = (const Elf64_Ehdr *)b;
    const Elf64_Phdr *ph = (const Elf64_Phdr *)(b + eh->e_phoff);
    const Elf64_Dyn *d = NULL;
    for (int i = 0; i < eh->e_phnum; i++) if (ph[i].p_type == PT_DYNAMIC) d = (const Elf64_Dyn *)(b + ph[i].p_vaddr);
    const Elf64_Sym *sym = NULL;
    const char *str = NULL;
    const uint32_t *gh = NULL, *sh = NULL;
    for (; d && d->d_tag != DT_NULL; d++) {
        const void *p = b + d->d_un.d_ptr;
        if (d->d_tag == DT_SYMTAB) sym = p;
        else if (d->d_tag == DT_STRTAB) str = p;
        else if (d->d_tag == DT_GNU_HASH) gh = p;
        else if (d->d_tag == DT_HASH) sh = p;
    }
    if (!sym || !str) return NULL;
    uint32_t n = sh ? sh[1] : 0;
    if (!n && gh) {  // the last symbol of the last chain
        const uint32_t *bk = gh + 4 + gh[2] * 2, *ch = bk + gh[0];
        for (uint32_t i = 0; i < gh[0]; i++) if (bk[i] > n) n = bk[i];
        if (n >= gh[1]) { while (!(ch[n - gh[1]] & 1)) n++; n++; }
    }
    for (uint32_t i = 0; i < n; i++) if (sym[i].st_shndx && !strcmp(str + sym[i].st_name, name)) return (void *)(b + sym[i].st_value);
    return NULL;
}
static void *drv_open(const char *path) {
    void *(*op)(const char *, int, const void *) = linker_sym("__loader_dlopen");
    void *(*ext)(const char *, int, const android_dlextinfo *, const void *) = linker_sym("__loader_android_dlopen_ext");
    const void *caller = (const void *)AAssetManager_open;  // in libandroid.so
    void *h = op ? op(path, RTLD_NOW | RTLD_LOCAL, caller) : NULL;
    if (h) return h;
    const char *e = dlerror();
    log_msg("driver: %s", e ? e : "no way to the linker");
    if (ext) {  // a file in memory is allowed everywhere
        int f = open(path, O_RDONLY | O_CLOEXEC), m = (int)syscall(__NR_memfd_create, "driver", 1);
        char buf[65536];
        ssize_t k = 0, w = 0;
        while (f >= 0 && m >= 0 && (k = read(f, buf, sizeof(buf))) > 0 && (w = write(m, buf, (size_t)k)) == k) {}
        if (f >= 0 && m >= 0 && !k) {
            android_dlextinfo x = { 0 };
            x.flags = ANDROID_DLEXT_USE_LIBRARY_FD;
            x.library_fd = m;
            h = ext("driver.so", RTLD_NOW | RTLD_LOCAL, &x, caller);
            if (!h && (e = dlerror()) != NULL) log_msg("driver: %s", e);
        }
        if (f >= 0) close(f);
        if (m >= 0) close(m);
    }
    if (!h) { h = dlopen(path, RTLD_NOW | RTLD_LOCAL); if (!h && (e = dlerror()) != NULL) log_msg("driver: %s", e); }
    return h;
}

// Android's interface to drivers (hardware.h, hwvulkan.h)
typedef struct HwModule HwModule;
typedef struct HwDevice { uint32_t tag, version; HwModule *module; uint64_t reserved[12]; int (*close)(struct HwDevice *); } HwDevice;
struct HwModule {
    uint32_t tag;
    uint16_t api, hal;
    const char *id, *name, *author;
    struct { int (*open)(const HwModule *, const char *, HwDevice **); } *methods;
    void *dso;
    uint64_t reserved[25];
};
typedef struct {
    HwDevice common;
    PFN_vkEnumerateInstanceExtensionProperties ext;
    PFN_vkCreateInstance create;
    PFN_vkGetInstanceProcAddr gipa;
} HwVulkan;
static HwVulkan *drv;
static PFN_vkGetDeviceProcAddr drv_gdpa;

typedef struct { VkStructureType sType; const void *pNext; const void *handle; int stride, format, usage; uint64_t consumer, producer, usage3; void *ahb; } NativeBuffer;
#define ST_NATIVE_BUFFER ((VkStructureType)1000010000)
typedef VkResult (*PFN_acquire_image)(VkDevice, VkImage, int, VkSemaphore, VkFence);
typedef VkResult (*PFN_release_image)(VkQueue, uint32_t, const VkSemaphore *, VkImage, int *);
static PFN_acquire_image drv_acquire;
static PFN_release_image drv_release;

// ---------------------------------------------------------------- pictures for the screen
#define WS_N 4
typedef struct {
    ASurfaceControl *ctl;
    AHardwareBuffer *ahb[WS_N];
    VkImage img[WS_N];
    int state[WS_N];  // 0 free, 1 being drawn, 2 on its way to the screen or on it
    int fence[WS_N];  // free once this is through
    int last, w, h, hdr, refs, vsync, waiting;
    pthread_mutex_t m;
    pthread_cond_t c;
} Ws;
typedef struct { Ws *s; int prev; } WsDone;
static void ws_unref(Ws *s) {
    pthread_mutex_lock(&s->m);
    int n = --s->refs;
    pthread_mutex_unlock(&s->m);
    if (n) return;
    for (int i = 0; i < WS_N; i++) { if (s->fence[i] >= 0) close(s->fence[i]); if (s->ahb[i]) AHardwareBuffer_release(s->ahb[i]); }
    if (s->ctl) ASurfaceControl_release(s->ctl);
    pthread_mutex_destroy(&s->m);
    pthread_cond_destroy(&s->c);
    free(s);
}
static void ws_done(void *p, ASurfaceTransactionStats *st) {  // on a thread of the system: the picture before is free
    WsDone *d = p;
    Ws *s = d->s;
    int fd = d->prev >= 0 ? ASurfaceTransactionStats_getPreviousReleaseFenceFd(st, s->ctl) : -1;
    pthread_mutex_lock(&s->m);
    s->waiting--;
    if (d->prev >= 0) { s->fence[d->prev] = fd; s->state[d->prev] = 0; }
    pthread_cond_broadcast(&s->c);
    pthread_mutex_unlock(&s->m);
    free(d);
    ws_unref(s);
}
// in VkSurfaceKHR and VkSwapchainKHR: our own pointers
static VKAPI_ATTR VkResult VKAPI_CALL ws_surface(VkInstance i, const VkAndroidSurfaceCreateInfoKHR *ci, const VkAllocationCallbacks *a, VkSurfaceKHR *out) {
    (void)i; (void)a;
    ANativeWindow_acquire(ci->window);
    *out = (VkSurfaceKHR)(uintptr_t)ci->window;
    return VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL ws_surface_free(VkInstance i, VkSurfaceKHR s, const VkAllocationCallbacks *a) { (void)i; (void)a; ANativeWindow_release((ANativeWindow *)(uintptr_t)s); }
static VKAPI_ATTR VkResult VKAPI_CALL ws_support(VkPhysicalDevice p, uint32_t q, VkSurfaceKHR s, VkBool32 *ok) { (void)p; (void)q; (void)s; *ok = VK_TRUE; return VK_SUCCESS; }
static VKAPI_ATTR VkResult VKAPI_CALL ws_caps(VkPhysicalDevice p, VkSurfaceKHR s, VkSurfaceCapabilitiesKHR *c) {
    (void)p;
    memset(c, 0, sizeof(*c));
    c->minImageCount = c->maxImageCount = WS_N;
    c->currentExtent.width = (uint32_t)ANativeWindow_getWidth((ANativeWindow *)(uintptr_t)s);
    c->currentExtent.height = (uint32_t)ANativeWindow_getHeight((ANativeWindow *)(uintptr_t)s);
    if (g_ws_w > 0 && g_ws_h > 0) { c->currentExtent.width = (uint32_t)g_ws_w; c->currentExtent.height = (uint32_t)g_ws_h; }
    c->supportedTransforms = c->currentTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    c->supportedCompositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    c->supportedUsageFlags = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL ws_formats(VkPhysicalDevice p, VkSurfaceKHR s, uint32_t *n, VkSurfaceFormatKHR *f) {
    (void)p; (void)s;
    f[0].format = VK_FORMAT_R8G8B8A8_UNORM; f[0].colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    f[1].format = VK_FORMAT_A2B10G10R10_UNORM_PACK32; f[1].colorSpace = VK_COLOR_SPACE_HDR10_ST2084_EXT;
    *n = 2;
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL ws_modes(VkPhysicalDevice p, VkSurfaceKHR s, uint32_t *n, VkPresentModeKHR *m) {
    (void)p; (void)s;
    m[0] = VK_PRESENT_MODE_FIFO_KHR; m[1] = VK_PRESENT_MODE_MAILBOX_KHR;
    *n = 2;
    return VK_SUCCESS;
}
static VKAPI_ATTR void VKAPI_CALL ws_free(VkDevice dev, VkSwapchainKHR sc, const VkAllocationCallbacks *a) {
    (void)a;
    Ws *s = (Ws *)(uintptr_t)sc;
    for (int i = 0; i < WS_N; i++) if (s->img[i]) p_vkDestroyImage(dev, s->img[i], NULL);
    if (s->ctl) {
        ASurfaceTransaction *t = ASurfaceTransaction_create();
        ASurfaceTransaction_reparent(t, s->ctl, NULL);
        ASurfaceTransaction_apply(t);
        ASurfaceTransaction_delete(t);
    }
    ws_unref(s);
}
static VKAPI_ATTR VkResult VKAPI_CALL ws_make(VkDevice dev, const VkSwapchainCreateInfoKHR *ci, const VkAllocationCallbacks *a, VkSwapchainKHR *out) {
    static const void *(*handle)(const AHardwareBuffer *);
    if (!handle) handle = (const void *(*)(const AHardwareBuffer *))dlsym(dlopen("libnativewindow.so", RTLD_NOW), "AHardwareBuffer_getNativeHandle");
    Ws *s = calloc(1, sizeof(*s));
    if (!handle || !s) { free(s); return VK_ERROR_INITIALIZATION_FAILED; }
    s->refs = 1; s->last = -1;
    s->w = (int)ci->imageExtent.width; s->h = (int)ci->imageExtent.height;
    s->hdr = ci->imageColorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT;
    s->vsync = ci->presentMode == VK_PRESENT_MODE_FIFO_KHR;
    pthread_mutex_init(&s->m, NULL);
    pthread_cond_init(&s->c, NULL);
    for (int i = 0; i < WS_N; i++) s->fence[i] = -1;
    s->ctl = ASurfaceControl_createFromWindow((ANativeWindow *)(uintptr_t)ci->surface, "tennis");
    VkResult r = s->ctl ? VK_SUCCESS : VK_ERROR_SURFACE_LOST_KHR;
    for (int i = 0; i < WS_N && r == VK_SUCCESS; i++) {
        AHardwareBuffer_Desc d = { 0 };
        d.width = (uint32_t)s->w; d.height = (uint32_t)s->h; d.layers = 1;
        d.format = s->hdr ? AHARDWAREBUFFER_FORMAT_R10G10B10A2_UNORM : AHARDWAREBUFFER_FORMAT_R8G8B8A8_UNORM;
        d.usage = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY;
        if (AHardwareBuffer_allocate(&d, &s->ahb[i])) { r = VK_ERROR_OUT_OF_DEVICE_MEMORY; break; }
        AHardwareBuffer_describe(s->ahb[i], &d);
        NativeBuffer nb = { ST_NATIVE_BUFFER };
        nb.handle = handle(s->ahb[i]); nb.stride = (int)d.stride; nb.format = (int)d.format; nb.usage = (int)d.usage;
        nb.producer = AHARDWAREBUFFER_USAGE_GPU_COLOR_OUTPUT;
        nb.consumer = AHARDWAREBUFFER_USAGE_GPU_SAMPLED_IMAGE | AHARDWAREBUFFER_USAGE_COMPOSER_OVERLAY;
        nb.usage3 = d.usage; nb.ahb = s->ahb[i];
        VkImageCreateInfo ic = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
        ic.pNext = &nb; ic.imageType = VK_IMAGE_TYPE_2D; ic.format = ci->imageFormat;
        ic.extent.width = ci->imageExtent.width; ic.extent.height = ci->imageExtent.height; ic.extent.depth = 1;
        ic.mipLevels = ic.arrayLayers = 1; ic.samples = VK_SAMPLE_COUNT_1_BIT; ic.tiling = VK_IMAGE_TILING_OPTIMAL; ic.usage = ci->imageUsage;
        r = p_vkCreateImage(dev, &ic, NULL, &s->img[i]);
        if (r != VK_SUCCESS) s->img[i] = 0;
    }
    if (r != VK_SUCCESS) { log_msg("driver: no pictures for the screen (%d)", (int)r); ws_free(dev, (VkSwapchainKHR)(uintptr_t)s, a); return r; }
    *out = (VkSwapchainKHR)(uintptr_t)s;
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL ws_images(VkDevice dev, VkSwapchainKHR sc, uint32_t *n, VkImage *img) {
    (void)dev;
    memcpy(img, ((Ws *)(uintptr_t)sc)->img, sizeof(VkImage) * WS_N);
    *n = WS_N;
    return VK_SUCCESS;
}
static VKAPI_ATTR VkResult VKAPI_CALL ws_acquire(VkDevice dev, VkSwapchainKHR sc, uint64_t ns, VkSemaphore sem, VkFence fence, uint32_t *idx) {
    Ws *s = (Ws *)(uintptr_t)sc;
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_sec += (time_t)(ns / 1000000000u);
    pthread_mutex_lock(&s->m);
    int k = -1;
    for (int r = 0;;) {
        if (!s->vsync || s->waiting < 2)  // with VSync at most two pictures wait for the screen
            for (int i = 0; i < WS_N && k < 0; i++) if (!s->state[i]) k = i;
        if (k >= 0 || r) break;
        r = pthread_cond_timedwait(&s->c, &s->m, &t);
    }
    int fd = -1;
    if (k >= 0) { s->state[k] = 1; fd = s->fence[k]; s->fence[k] = -1; }
    pthread_mutex_unlock(&s->m);
    if (k < 0) return VK_TIMEOUT;
    *idx = (uint32_t)k;
    if (fd >= 0) {  // wait for the screen here: not every driver waits well for fences of others
        struct pollfd pf = { fd, POLLIN, 0 };
        if (poll(&pf, 1, 100) > 0) { close(fd); fd = -1; }
    }
    VkResult r = drv_acquire(dev, s->img[k], fd, sem, fence);  // takes the fence
    if (r != VK_SUCCESS) { pthread_mutex_lock(&s->m); s->state[k] = 0; pthread_mutex_unlock(&s->m); }
    return r;
}
static VKAPI_ATTR VkResult VKAPI_CALL ws_present(VkQueue q, const VkPresentInfoKHR *pi) {
    Ws *s = (Ws *)(uintptr_t)pi->pSwapchains[0];
    int k = (int)pi->pImageIndices[0], fd = -1;
    VkResult r = drv_release(q, pi->waitSemaphoreCount, pi->pWaitSemaphores, s->img[k], &fd);
    if (r != VK_SUCCESS) { pthread_mutex_lock(&s->m); s->state[k] = 0; pthread_mutex_unlock(&s->m); return r; }
    WsDone *d = malloc(sizeof(*d));
    d->s = s;
    pthread_mutex_lock(&s->m);
    d->prev = s->last;
    s->last = k;
    s->state[k] = 2;
    s->refs++;
    s->waiting++;
    pthread_mutex_unlock(&s->m);
    ASurfaceTransaction *t = ASurfaceTransaction_create();
    int vw = g_ws_w > 0 ? g_ws_w : s->w, vh = g_ws_h > 0 ? g_ws_h : s->h;
    ARect full = { 0, 0, s->w, s->h }, view = { 0, 0, vw, vh };
    ASurfaceTransaction_setBuffer(t, s->ctl, s->ahb[k], fd);  // takes the fence
    ASurfaceTransaction_setBufferTransparency(t, s->ctl, 2);
    ASurfaceTransaction_setBufferDataSpace(t, s->ctl, s->hdr ? ADATASPACE_BT2020_PQ : ADATASPACE_SRGB);
    if (s->hdr) {
        struct AHdrMetadata_smpte2086 md = { { .708f, .292f }, { .17f, .797f }, { .131f, .046f }, { .3127f, .329f }, g_hdr_max, 0.001f };
        struct AHdrMetadata_cta861_3 ml = { g_hdr_max, g_hdr_max / 2 };
        ASurfaceTransaction_setHdrMetadata_smpte2086(t, s->ctl, &md);
        ASurfaceTransaction_setHdrMetadata_cta861_3(t, s->ctl, &ml);
    }
    ASurfaceTransaction_setGeometry(t, s->ctl, &full, &view, 0);
    ASurfaceTransaction_setVisibility(t, s->ctl, 1);
    static void (*rate)(ASurfaceTransaction *, ASurfaceControl *, float, int8_t);  // Android 11
    static int rate_seen;
    if (!rate_seen) {
        rate_seen = 1;
        rate = (void (*)(ASurfaceTransaction *, ASurfaceControl *, float, int8_t))dlsym(RTLD_DEFAULT, "ASurfaceTransaction_setFrameRate");
    }
    if (rate) rate(t, s->ctl,g_cfg.framegen && g_fg_hz > 60 ? (float)g_fg_hz : 60.f, 0);  // screens that slow down by themselves
    ASurfaceTransaction_setOnComplete(t, d, ws_done);
    ASurfaceTransaction_apply(t);
    ASurfaceTransaction_delete(t);
    return vw != s->w || vh != s->h ? VK_ERROR_OUT_OF_DATE_KHR : VK_SUCCESS;
}

// ---------------------------------------------------------------- the driver's functions and our own
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL drv_dev_proc(VkDevice dev, const char *n) {
    static const struct { const char *n; PFN_vkVoidFunction f; } own[] = {
        { "vkCreateSwapchainKHR", (PFN_vkVoidFunction)ws_make }, { "vkDestroySwapchainKHR", (PFN_vkVoidFunction)ws_free },
        { "vkGetSwapchainImagesKHR", (PFN_vkVoidFunction)ws_images }, { "vkAcquireNextImageKHR", (PFN_vkVoidFunction)ws_acquire },
        { "vkQueuePresentKHR", (PFN_vkVoidFunction)ws_present } };
    for (size_t i = 0; i < sizeof(own) / sizeof(own[0]); i++) if (!strcmp(n, own[i].n)) return own[i].f;
    return drv_gdpa(dev, n);
}
static VKAPI_ATTR PFN_vkVoidFunction VKAPI_CALL drv_proc(VkInstance i, const char *n) {
    static const struct { const char *n; PFN_vkVoidFunction f; } own[] = {
        { "vkCreateAndroidSurfaceKHR", (PFN_vkVoidFunction)ws_surface }, { "vkDestroySurfaceKHR", (PFN_vkVoidFunction)ws_surface_free },
        { "vkGetPhysicalDeviceSurfaceSupportKHR", (PFN_vkVoidFunction)ws_support }, { "vkGetPhysicalDeviceSurfaceCapabilitiesKHR", (PFN_vkVoidFunction)ws_caps },
        { "vkGetPhysicalDeviceSurfaceFormatsKHR", (PFN_vkVoidFunction)ws_formats }, { "vkGetPhysicalDeviceSurfacePresentModesKHR", (PFN_vkVoidFunction)ws_modes } };
    for (size_t k = 0; k < sizeof(own) / sizeof(own[0]); k++) if (!strcmp(n, own[k].n)) return own[k].f;
    if (!strcmp(n, "vkCreateInstance")) return (PFN_vkVoidFunction)drv->create;
    if (!strcmp(n, "vkGetDeviceProcAddr")) {
        drv_gdpa = (PFN_vkGetDeviceProcAddr)drv->gipa(i, n);
        return drv_gdpa ? (PFN_vkVoidFunction)drv_dev_proc : NULL;
    }
    return drv->gipa(i, n);
}
static PFN_vkGetInstanceProcAddr drv_load(void) {
    void *h = drv_open(g_drv_path);
    HwModule *m = h ? dlsym(h, "HMI") : NULL;
    HwDevice *d = NULL;
    if (h && !m) log_msg("driver: not an Android Vulkan driver");
    if (!m || !m->methods || !m->methods->open || m->methods->open(m, "vk0", &d) || !d) return NULL;
    drv = (HwVulkan *)d;
    return drv_proc;
}
static int drv_device(void) {
    drv_acquire = (PFN_acquire_image)drv_gdpa(vkd, "vkAcquireImageANDROID");
    drv_release = (PFN_release_image)drv_gdpa(vkd, "vkQueueSignalReleaseImageANDROID");
    return drv_acquire && drv_release;
}
