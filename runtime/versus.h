#pragma once
#include <stdint.h>
// Two players on one PC (versus.c): in free play, controller 2 plays the computer opponent (or the
// partner in doubles). One instance of the game; no network.

void versus_parse_args(int argc, char **argv);  // --versus, --versus-partner, --p2-input, --wwatch
int versus_enabled(void);  // setting on
int versus_active(void);   // controller 2 drives a player right now
void versus_force(int mode); // --versus / --versus-partner (tests)
int versus_mode(void);     // 0 off, 1 opponent, 2 partner in doubles
int versus_mirror(void);   // controller 2's player is at the far end of the picture
int versus_menu_pad2(void); // free play menus: controller 2 works the menus as well
int versus_inject(uint32_t *b);  // 1: player 1's buttons are *b (the recomp presses them itself)
extern int g_ctrl_pad2;    // the game is reading controller 2 right now

// platform_win.c
void platform_cover(int ms);              // black picture for at most ms (0: show it again)
void platform_banner(int player);         // sign next to the title of the character select
void platform_notice(const char *utf8);  // short text in the picture's corner
int platform_last_was_back(void);        // the last Cross/Circle press of player 1 was Circle
uint32_t platform_buttons_p2(void);
void platform_analog_p2(uint8_t *x, uint8_t *y);
void platform_load_input_script2(const char *path);
