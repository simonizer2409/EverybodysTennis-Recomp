// Windows: what the window and the menu need from the Vulkan backend, and HDR settings of the screen

#define COBJMACROS
#include <dxgi1_6.h>  // only asks for the HDR mode and the brightness of the screen
#define REL(p) do { if (p) { ((IUnknown *)(p))->lpVtbl->Release((IUnknown *)(p)); (p) = NULL; } } while (0)

static HWND g_hdr_wnd;
// is the screen with the window in HDR mode? Asked every 2 seconds
static int hdr_on(void) {
    static DWORD asked;
    static int on;
    if (!g_hdr_chain) return 0;
    if (asked && GetTickCount() - asked < 2000) return on;
    asked = GetTickCount();
    on = 0;
    typedef HRESULT(WINAPI * pCF)(REFIID, void **);
    static pCF cf;
    if (!cf) cf = (pCF)GetProcAddress(LoadLibraryA("dxgi.dll"), "CreateDXGIFactory1");
    IDXGIFactory1 *f = NULL;
    IDXGIAdapter1 *a = NULL;
    IDXGIOutput *o = NULL;
    HMONITOR mon = MonitorFromWindow(g_hdr_wnd, MONITOR_DEFAULTTOPRIMARY);
    if (!cf || FAILED(cf(&IID_IDXGIFactory1, (void **)&f))) return 0;
    for (UINT i = 0; IDXGIFactory1_EnumAdapters1(f, i, &a) == S_OK; i++) {
        for (UINT k = 0; IDXGIAdapter1_EnumOutputs(a, k, &o) == S_OK; k++) {
            IDXGIOutput6 *o6 = NULL;
            DXGI_OUTPUT_DESC1 d;
            if (SUCCEEDED(IDXGIOutput_QueryInterface(o, &IID_IDXGIOutput6, (void **)&o6)) && SUCCEEDED(IDXGIOutput6_GetDesc1(o6, &d)) &&
                d.Monitor == mon && d.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020) {
                on = 1;
                if (d.MaxLuminance > 100) g_hdr_max = d.MaxLuminance;
            }
            REL(o6); REL(o);
        }
        REL(a);
    }
    REL(f);
    return on;
}
// the brightness Windows shows normal (not HDR) programs with on this screen, in nits
static float sdr_white(void) {
    static DWORD asked;
    static float nits = 200;
    if (asked && GetTickCount() - asked < 2000) return nits;
    asked = GetTickCount();
    MONITORINFOEXW mi;
    mi.cbSize = sizeof(mi);
    UINT32 np = 0, nm = 0;
    if (!GetMonitorInfoW(MonitorFromWindow(g_hdr_wnd, MONITOR_DEFAULTTOPRIMARY), (MONITORINFO *)&mi) ||
        GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm)) return nits;
    DISPLAYCONFIG_PATH_INFO *paths = calloc(np ? np : 1, sizeof(*paths));
    DISPLAYCONFIG_MODE_INFO *modes = calloc(nm ? nm : 1, sizeof(*modes));
    if (paths && modes && !QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths, &nm, modes, NULL))
        for (UINT32 i = 0; i < np; i++) {
            DISPLAYCONFIG_SOURCE_DEVICE_NAME src = { 0 };
            src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
            src.header.size = sizeof(src);
            src.header.adapterId = paths[i].sourceInfo.adapterId;
            src.header.id = paths[i].sourceInfo.id;
            if (DisplayConfigGetDeviceInfo(&src.header) || wcscmp(src.viewGdiDeviceName, mi.szDevice)) continue;
            struct { DISPLAYCONFIG_DEVICE_INFO_HEADER header; ULONG level; } w = { 0 };
            w.header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)11;  // SDR white level, 1000 = 80 nits
            w.header.size = sizeof(w);
            w.header.adapterId = paths[i].targetInfo.adapterId;
            w.header.id = paths[i].targetInfo.id;
            if (!DisplayConfigGetDeviceInfo(&w.header) && w.level) nits = w.level * 80.f / 1000.f;
        }
    free(paths);
    free(modes);
    return nits;
}
float gpu_hdr_white(void) { return g_cfg.hdr_white ? (float)g_cfg.hdr_white : sdr_white(); }
int gpu_hdr_state(void) {
    if (g_cfg.hdr != g_hdr_chain) return 3;
    return !g_cfg.hdr ? 0 : !hdr_on() ? 2 : vk_sc_hdr ? 1 : 4;
}

void gpu_resize(int cw, int ch) { if (cw > 0 && ch > 0 && ((uint32_t)cw != vk_ext.width || (uint32_t)ch != vk_ext.height)) vk_sc_old = 1; }
void gpu_set_overlay(const uint32_t *bgrx, int w, int h) { vk_ovl_set(0, bgrx, w, h, 12, 8, 0.7f); }
// the sign of the character select (with alpha), at x,y of the picture
void gpu_set_banner(const uint32_t *bgra, int w, int h, int x, int y) { vk_ovl_set(1, bgra, w, h, x, y, -1.f); }
int g_gpu_cover;
// draws the PSP picture into the window rectangle (x,y,w,h) and presents
void gpu_present(uint32_t fb, int stride, int fmt, int x, int y, int w, int h, int filter) { vk_present(fb, stride, fmt, x, y, w, h, filter, g_gpu_cover, NULL); }
// whole window picture from the CPU (settings menu)
void gpu_present_image(const uint32_t *bgrx, int w, int h) {
    if (w <= 0 || h <= 0) return;
    vk_begin();
    if (vk_still.img && (vk_still.w != w || vk_still.h != h)) vk_img_free(&vk_still);
    if (!vk_still.img && !vk_img_make(&vk_still, w, h, VK_FORMAT_B8G8R8A8_UNORM, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, 1)) return;
    vk_upload(&vk_still, bgrx, w, 0, h, 0);
    vk_present(0, 0, 0, 0, 0, 0, 0, 0, 0, &vk_still);
}
// displayed picture at internal resolution as 0x00RRGGBB (menu background, screenshots); returns N
int gpu_read_display(uint32_t fb, int stride, int fmt, uint32_t *dst) { return vk_read_display(fb, stride, fmt, dst); }

int render_gpu_init(void *hwnd) {
    g_hdr_wnd = (HWND)hwnd;
    g_vk_hwnd = hwnd;
    return vk_init();
}
