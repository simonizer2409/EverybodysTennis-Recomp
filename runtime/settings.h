#pragma once
#include <stdint.h>
// User settings (bin\tennis.ini), changed in the in-game menu (Esc / F1, controller Select+Start).
enum { PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT, PB_CROSS, PB_CIRCLE, PB_SQUARE, PB_TRIANGLE, PB_L, PB_R, PB_START, PB_SELECT,
       PB_L2, PB_R2,  // no PSP buttons: the character select's roster page back / next (ps2char.c)
       PB_COUNT };

typedef struct {
    int renderer;     // 1 graphics card (Vulkan), 0 software; takes effect at the next start
    int res;          // internal resolution factor 1..4
    int scale;        // window size factor 1..6
    int fullscreen;
    int filter;       // 0 sharp (nearest), 1 smooth, 2 upscaling with sharpening (graphics card)
    int msaa;         // edge smoothing: 0 off, 1 2x, 2 4x, 3 8x (graphics card)
    int framegen;     // generated pictures (framegen.inc): 0 off, 1 2x, 2 4x, 3 8x
    int fg_limit;     // at most: 0 60, 1 120, 2 240 pictures per second, 3 no limit
    char fg_dll[260]; // the user's own Lossless.dll (empty: look in the usual places)
    int up2d;         // smoother enlarged 2D pictures (graphics card)
    int texpack;      // use texture packs (texpack.inc; graphics card)
    char tex_dir[260]; // folder with texture packs the user chose (empty: textures next to the game)
    int hdr;          // HDR output, after a restart (graphics card)
    int hdr_white;    // brightness of normal white in nits with HDR, 0: as set in Windows
    int hdr_gamut;    // HDR colours: percent of the way from sRGB to the wider P3 colours
    int hdr_boost;    // HDR: how much brighter bright areas get, percent
    int bright, contrast, satur, bloom;  // percent: 100 = unchanged, bloom 0 = off
    int fxaa;         // edge smoothing on the finished picture (graphics card)
    int remaster_light;  // the new look with less work for the graphics card (Windows; phones always)
    int remaster;     // new look (remaster.inc): 0 off, 1 on where a place was prepared for it, 2 everywhere (to try; graphics card)
    int aniso;        // anisotropic filtering: 0 off, 1 2x, 2 4x, 3 8x, 4 16x (graphics card)
    int scaling;      // 0 keep aspect, 1 integer steps, 2 stretch
    int show_fps;
    int aspect;       // picture format: 0 16:9 (the PSP's own), 1 16:10, 2 3:2, 3 4:3 (more view at the top and bottom), 4 19.5:9 (more at the sides)
    int versus;       // matches against the computer: controller 2 plays the opponent (versus.c)
    int vsync;        // wait for the screen's refresh when showing a picture (graphics card)
    int fastload;     // let the guest clock run ahead while the game loads silently (kernel.c)
    int lower;        // show fewer pictures when the PC cannot keep up
    int sharp;        // sharp edges for the game's text at higher resolutions (graphics card)
    int ui_lang;      // language of this menu and the window texts: 0 German, 1 English
    int game_lang;    // the game's language (PSP system language): 0 automatic, 1 English, 2 French, 3 Spanish,
                      // 4 German, 5 Italian; read by the game at start
    int vol_master, vol_music, vol_sfx;  // percent 0..200
    // controls of player 1 and 2
    char dev[2][24];                     // "auto", "keyboard" or the id of a controller (pad.c)
    int keys[2][PB_COUNT][2];            // virtual-key codes, two per PSP button
    uint32_t pad[2][PB_COUNT];           // controller buttons (PR_ bits in pad.h) for each PSP button
} Settings;

extern Settings g_cfg;
void settings_load(void);
void settings_save(void);
int settings_text_language(void);  // for texts within the game picture: 0 English, 1 French, 2 Spanish, 3 German, 4 Italian
int settings_game_language(void);  // PSP language id for the game (automatic resolved)
// a text in the menu language: TR(L"Deutsch", L"English")
#define TR(de, en) (g_cfg.ui_lang ? (en) : (de))

// renderer (render.c)
void render_set_resolution(int n);
int render_max_resolution(void);  // 8 with the GPU renderer, 4 in software
int render_compose(uint32_t fb, int stride, int fmt, uint32_t *dst);  // returns the factor used
extern int g_res;

// Vulkan backend (render_vk.inc)
extern int g_gpu;
int render_gpu_init(void *hwnd);
void gpu_resize(int cw, int ch);
extern int g_fg_flip, g_fg_pending, g_fg_active, g_fg_shown;  // framegen.inc
int fg_saving(void);       // generated pictures can fill up what is left out
int fg_due(void);          // another picture should be shown now
extern double g_fg_hz;     // refresh rate of the screen
void platform_fg_tick(void);
int fg_dll_path(char *out, int n);
int fg_failed(void);
void fg_retry(void);
int gpu_texpack_state(int look);  // 0 no texture pack, 1 ready, 2 ktx.dll is missing, 3 not with this graphics card; look: search again
void gpu_texpack_folder(void);    // g_cfg.tex_dir has changed
float gpu_hdr_white(void);  // nits in use
int gpu_hdr_state(void);  // 0 off, 1 shown, 2 Windows or the screen is not in HDR mode, 3 after a restart, 4 not offered by the driver
void gpu_close(void);         // at the end of the game
void gpu_skip_present(void);  // a picture that is not shown
extern int g_gpu_novsync;    // fast loading: do not wait for the screen
int gpu_res(void);
void gpu_present(uint32_t fb, int stride, int fmt, int x, int y, int w, int h, int filter);
void gpu_present_image(const uint32_t *bgrx, int w, int h);
void gpu_set_overlay(const uint32_t *bgrx, int w, int h);
extern int g_gpu_cover;      // black picture
void gpu_set_banner(const uint32_t *bgra, int w, int h, int x, int y);
int gpu_read_display(uint32_t fb, int stride, int fmt, uint32_t *dst);
