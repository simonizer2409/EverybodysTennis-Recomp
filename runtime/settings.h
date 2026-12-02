#pragma once
#include <stdint.h>
// User settings (bin\tennis.ini), changed in the in-game menu (Esc / F1, controller Select+Start).
enum { PB_UP, PB_DOWN, PB_LEFT, PB_RIGHT, PB_CROSS, PB_CIRCLE, PB_SQUARE, PB_TRIANGLE, PB_L, PB_R, PB_START, PB_SELECT, PB_COUNT };

typedef struct {
    int renderer;     // 1 GPU (Direct3D 11), 0 software; takes effect at the next start
    int res;          // internal resolution factor 1..4
    int scale;        // window size factor 1..6
    int fullscreen;
    int filter;       // 0 sharp (nearest), 1 smooth
    int scaling;      // 0 keep aspect, 1 integer steps, 2 stretch
    int show_fps;
    int aspect;       // picture format: 0 16:9 (the PSP's own), 1 16:10, 2 3:2, 3 4:3 (more view at the top and bottom)
    int versus;       // matches against the computer: controller 2 plays the opponent (versus.c)
    int ui_lang;      // language of this menu and the window texts: 0 German, 1 English
    int game_lang;    // the game's language (PSP system language): 0 automatic, 1 English, 2 French, 3 Spanish,
                      // 4 German, 5 Italian; read by the game at start
    int vol_master, vol_music, vol_sfx;  // percent 0..200
    int keys[PB_COUNT][2];               // virtual-key codes, two per PSP button
} Settings;

extern Settings g_cfg;
void settings_load(void);
void settings_save(void);
int settings_game_language(void);  // PSP language id for the game (automatic resolved)
// a text in the menu language: TR(L"Deutsch", L"English")
#define TR(de, en) (g_cfg.ui_lang ? (en) : (de))

// renderer (render.c)
void render_set_resolution(int n);
int render_max_resolution(void);  // 8 with the GPU renderer, 4 in software
int render_compose(uint32_t fb, int stride, int fmt, uint32_t *dst);  // returns the factor used
extern int g_res;

// Direct3D 11 backend (render_gpu.inc)
extern int g_gpu;
int render_gpu_init(void *hwnd);
void gpu_resize(int cw, int ch);
int gpu_res(void);
void gpu_present(uint32_t fb, int stride, int fmt, int x, int y, int w, int h, int filter);
void gpu_present_image(const uint32_t *bgrx, int w, int h);
void gpu_set_overlay(const uint32_t *bgrx, int w, int h);
int gpu_read_display(uint32_t fb, int stride, int fmt, uint32_t *dst);
