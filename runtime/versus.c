// Versus on one copy of the game: in a match against the computer, controller 2 takes over the
// computer opponent (like the local versus of the Dissidia 012 PC port). No second instance, no
// ad-hoc network: the game itself already has human-controlled opponents (ad-hoc play), so the
// opponent is switched to "human" and given its own controller.
//
// How the game reads the controller (found with --fncov and the generated code):
//  - 0x0882DC00 reads the PSP pad once per frame (sceCtrlReadBufferPositive) into the raw bytes at
//    0x08B201CC..0x08B201D3 and turns them into the pad object at 0x08B20000 (192 bytes: buttons,
//    edges, repeat, analog as floats).
//  - 0x088AA7B8 updates one player per call (a0 = player). Byte +332 set means computer: the AI
//    builds a virtual pad object (0x08A25144) and hands it to the same control code a human uses.
//    Otherwise the pad object at player +320 is used (0x08B20000 for the local player).
//
// Here: every frame 0x0882DC00 runs a second time with controller 2 as source, on a second pad
// object (swapped into place for the call), and the computer opponent points at that object.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "hle.h"
#include "log.h"
#include "versus.h"
#include "settings.h"
extern uint32_t g_vs_pad_fn, g_vs_player_fn, g_vs_free_fn, g_vs_hub_fn, g_vs_ctor_fn, g_vs_confirm_fn, g_vs_select_fn, g_vs_slotset_fn, g_vs_ov_fn[12];

#define PAD_FN      0x0882DC00u
#define PLAYER_FN   0x088AA7B8u
#define PAD_OBJ     0x08B20000u
#define PAD_SIZE    192
#define PAD_RAW     0x08B201CCu  // previous + current raw pad (buttons, analog), 8 bytes
#define PL_PAD      320
#define PL_TEAM     324           // 0 / 1
#define PL_INDEX    328           // player number 0..3 (2 and 3 only in doubles)
#define PL_COM      332
// Only free play ("Tennis-Solo -> Freies Spiel"): a function of the free play menus sets the mode,
// one of the main / Tennis-Solo menus (which the story mode and everything else pass) clears it.
#define FREE_FN     0x08A6164Cu
#define HUB_FN      0x089E7F20u
#define AVATAR_FN   0x0893B914u  // the story mode's clubs: a figure walking there, once a frame (a0 = Avatar)

uint32_t g_vs_pad_fn = PAD_FN, g_vs_player_fn = PLAYER_FN, g_vs_free_fn = FREE_FN, g_vs_hub_fn = HUB_FN;
static int g_free_play;
static int g_pass, g_have_p1, g_have_p2;  // two-player free play setup, see below
static int g_last_step = -1;
// the free play menu object: a0 of the free play menu function (0x08A6164C); where the game allocates
// it depends on the save, so it is taken from every call
static uint32_t g_free_obj;
static int g_human_team = -1;
int g_ctrl_pad2;  // gfx.c: the ctrl read is for controller 2 right now

static uint32_t g_pad2;          // guest address of player 2's pad object
static uint8_t g_raw2[8];
static int g_busy;
static uint32_t g_taken;         // the player object controller 2 drives
static uint64_t g_taken_at;      // last time it was updated (a new match starts fresh)
static int g_forced;             // --versus: on regardless of the settings (tests)

static int g_mirror = 1;         // controller 2's directions are mirrored (player at the far end)

int versus_mode(void) { return g_forced ? g_forced : g_cfg.versus; }  // 0 off, 1 opponent, 2 partner in doubles
int versus_enabled(void) { return versus_mode() != 0; }
void versus_force(int mode) { g_forced = mode; }
int versus_mirror(void) { return g_mirror; }

// command line (tests): --versus / --versus-partner force the mode, --p2-input FILE scripts controller 2,
// --wwatch ADDR is a debugging aid (see below)
void versus_parse_args(int argc, char **argv) {
    const char *p2_input = NULL;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--versus")) versus_force(1);
        else if (!strcmp(argv[i], "--versus-partner")) versus_force(2);
        else if (!strcmp(argv[i], "--p2-input") && i + 1 < argc) p2_input = argv[++i];
        else if (!strcmp(argv[i], "--wwatch") && i + 1 < argc) { extern uint32_t g_wwatch_addr; g_wwatch_addr = (uint32_t)strtoul(argv[++i], NULL, 16); }
    }
    if (p2_input) platform_load_input_script2(p2_input);
}
int versus_active(void) { return versus_enabled() && g_taken && kernel_time_us() - g_taken_at < 1000000; }

// 0x0882DC00 entered: before the game reads controller 1, read controller 2 into its own object
static void pad_hit(Ctx *c) {
    if (g_busy || !versus_enabled()) return;
    if (!g_pad2) {
        g_pad2 = mem_alloc_raw(256, 1);
        if (!g_pad2) { g_forced = 0; g_cfg.versus = 0; log_msg("versus: no memory for the second pad"); return; }
        memcpy(ADDR(g_pad2), ADDR(PAD_OBJ), PAD_SIZE);
        memcpy(g_raw2, ADDR(PAD_RAW), 8);
        log_msg("versus: second pad object at %08X", g_pad2);
    }
    uint8_t save[PAD_SIZE], raw[8];
    memcpy(save, ADDR(PAD_OBJ), PAD_SIZE);
    memcpy(raw, ADDR(PAD_RAW), 8);
    memcpy(ADDR(PAD_OBJ), ADDR(g_pad2), PAD_SIZE);
    memcpy(ADDR(PAD_RAW), g_raw2, 8);
    Ctx keep;
    memcpy(&keep, c, sizeof(keep));
    g_busy = 1;
    g_ctrl_pad2 = 1;
    c->r[31] = 0;
    call_addr(c, PAD_FN);
    g_ctrl_pad2 = 0;
    g_busy = 0;
    memcpy(c, &keep, sizeof(keep));
    memcpy(ADDR(g_pad2), ADDR(PAD_OBJ), PAD_SIZE);
    memcpy(g_raw2, ADDR(PAD_RAW), 8);
    memcpy(ADDR(PAD_OBJ), save, PAD_SIZE);
    memcpy(ADDR(PAD_RAW), raw, 8);
}

// 0x088AA7B8 entered with a player. During the first moments of a match all players are seen once
// (human team, singles or doubles); then one computer player goes to controller 2: an opponent, or
// in doubles with the partner setting player 1's partner.
static uint64_t g_seen_from, g_last_update;
static int g_max_index;

static void player_hit(Ctx *c) {
    { void ps2sel_match(void); ps2sel_match(); extern uint64_t g_match_seen; g_match_seen = kernel_time_us(); }  // ps2char.c: a match runs (the menus' figures are over)
    if (!versus_enabled() || !g_pad2) return;
    uint32_t pl = c->r[4];
    uint64_t now = kernel_time_us();
    if (g_last_update && now - g_last_update > 1000000) {  // no player updates for a second: match over
        if (g_taken) log_msg("versus: match over");
        g_taken = 0;
        g_human_team = -1;
        g_seen_from = 0;
        g_max_index = 0;
    }
    g_last_update = now;
    if (!g_free_play && !g_taken) return;
    if (!g_seen_from) g_seen_from = now;
    if ((int)RD32(pl + PL_INDEX) > g_max_index && RD32(pl + PL_INDEX) < 4) g_max_index = (int)RD32(pl + PL_INDEX);
    if (!RD8(pl + PL_COM) && RD32(pl + PL_PAD) == PAD_OBJ) g_human_team = (int)RD32(pl + PL_TEAM);
    if (g_debug) {  // list the players of a match once (finding fields)
        static uint32_t seen[8];
        static int nseen;
        int known = 0;
        for (int i = 0; i < nseen; i++) if (seen[i] == pl) known = 1;
        if (!known && nseen < 8) {
            seen[nseen++] = pl;
            log_msg("versus: player %08X com %d pad %08X", pl, RD8(pl + PL_COM), RD32(pl + PL_PAD));
        }
    }
    if (pl == g_taken) {
        g_taken_at = now;
        if (RD8(pl + PL_COM)) WR8(pl + PL_COM, 0);   // the game set it back (new point, new game)
        if (RD32(pl + PL_PAD) != g_pad2) WR32(pl + PL_PAD, g_pad2);
        return;
    }
    // a rematch: the opponent is already set to controller 2
    if (!g_taken && !RD8(pl + PL_COM) && RD32(pl + PL_PAD) == g_pad2) {
        log_msg("versus: controller 2 goes on with player %08X", pl);
        g_mirror = g_human_team < 0 || (int)RD32(pl + PL_TEAM) != g_human_team;
        g_taken = pl;
        g_taken_at = now;
        return;
    }
    if (g_taken || !RD8(pl + PL_COM) || g_human_team < 0 || now - g_seen_from < 300000) return;
    int partner = versus_mode() == 2 && g_max_index >= 2;  // the partner setting only matters in doubles
    int same_team = (int)RD32(pl + PL_TEAM) == g_human_team;
    if (same_team != partner) return;
    log_msg("versus: controller 2 takes over player %08X as %s (pad was %08X)", pl, partner ? "partner" : "opponent",
            RD32(pl + PL_PAD));
    g_mirror = !same_team;  // the opponents play at the far end of the picture
    g_taken = pl;
    g_taken_at = now;
    WR8(pl + PL_COM, 0);
    WR32(pl + PL_PAD, g_pad2);
}

static void ctor_hit(Ctx *c);
static void slotset_hit(Ctx *c);
static void ww_arm(void);
static void confirm_hit(void);
static void select_hit(uint32_t obj);
static void free_menu_hit(void);
static void ov_hit(Ctx *c, uint32_t a);
static void ov_name_hit(Ctx *c);
static void rematch_hit(uint32_t obj);
static int g_new_choice;  // "change character" after a match: both players choose again
static int p2_ready(void);
static int g_ov_name;
static int g_launch;         // free play menu: 1 start the character select, 2 asked, 3 waiting for it
static uint64_t g_launch_at;
static uint32_t g_free_sp;
static Ctx *g_after_ctx;
static int g_after_what;
// score display, two boards of the pause menu: in free play (game mode 49) they show "---" as the
// opponent's rank. For player 2 they get the real one: the mode reads 0 while they run.
#define LEVEL1_FN    0x089039B0u
#define LEVEL2_FN    0x089F8C0Cu
#define LEVEL3_FN    0x089F9EC8u
#define MODE         0x08B5AA28u
#define REMATCH_FN   0x08A019B0u  // the menu after a match (change character, rematch, no rematch)
#define MENU_FN      0x08A628F4u
#define OV_PANEL_FN  0x089BAACCu  // overview: text panel of a player (a1 = slot)
#define OV_PANEL2_FN 0x089BA9C4u
#define OV_ATTR_FN   0x089BB7FCu  // the panel with the attributes
#define OV_TEXT_FN   0x0891D4D4u  // a text was set (a0 = text object)
#define OV_FIG_FN    0x08A15E3Cu  // load a player's figure (a0 figure, a2 = character, 4 parts, hand)
#define STEP_FN      0x08A61174u  // free play menu: next screen (a0 menu, a1 screen)
#define OV_OPP_FN    0x089CAADCu  // load the opponents' figures
uint32_t g_vs_ov_fn[12] = { OV_PANEL_FN, OV_PANEL2_FN, OV_ATTR_FN, OV_TEXT_FN, OV_FIG_FN, OV_OPP_FN, STEP_FN, MENU_FN, LEVEL1_FN, LEVEL2_FN, LEVEL3_FN, REMATCH_FN };
void versus_hit(Ctx *c, uint32_t a) {
    if (a == g_vs_pad_fn) pad_hit(c);
    else if (a == g_vs_player_fn) player_hit(c);
    else if (a == AVATAR_FN) { void ps2char_avatar(uint32_t); ps2char_avatar(c->r[4]); }  // ps2char.c
    else if (a == g_vs_free_fn) {
        g_free_obj = c->r[4];
        g_free_sp = c->r[29];
        if (g_launch == 2) {  // started: the picture stays as it was
            WR32(g_free_obj + 0x2F8, 1);
            g_launch = 3;
        }
        if (!g_free_play) log_msg("versus: free play");
        g_free_play = 1;
        free_menu_hit();
    }
    else if (a == g_vs_select_fn) select_hit(c->r[4]);
    else if (a == g_vs_confirm_fn) confirm_hit();
    else if (a == g_vs_ctor_fn) ctor_hit(c);
    else if (a == g_vs_slotset_fn) slotset_hit(c);
    else if (a == LEVEL1_FN || a == LEVEL2_FN || a == LEVEL3_FN) {
        if (p2_ready() && !g_vs_after_sp && RD32(MODE) == 49) {
            WR32(MODE, 0);
            g_after_what = 6;
            g_after_ctx = c;
            g_vs_after_sp = c->r[29];
        }
    }
    else if (a == REMATCH_FN) rematch_hit(c->r[4]);
    else if (a == STEP_FN) {  // singles chosen: no level, no opponent list. The menu keeps its first screen
        if (c->r[31] == 0x08A61AE8u && c->r[5] == 2 && !g_busy && versus_enabled() && g_free_play && RD8(c->r[4] + 0x318) == 1) {
            c->r[5] = 1;
            g_launch = 1;
            g_launch_at = kernel_time_us();
            g_after_what = 5;
            g_after_ctx = c;
            g_vs_after_sp = g_free_sp;  // when the menu function has returned
        }
    }
    else if (a == MENU_FN) {  // looks at the screen number: 5 starts the character select
        if (g_launch == 1 && RD32(c->r[4] + 4) == 0 && RD32(c->r[4]) == g_free_obj) {
            WR32(g_free_obj + 0x2F8, 5);
            g_launch = 2;
        }
    }
    else if (a == OV_TEXT_FN) { void ps2sel_ov_text(uint32_t); ps2sel_ov_text(c->r[4]); if (g_ov_name) ov_name_hit(c); }
    else if (a == g_vs_ov_fn[0] || a == g_vs_ov_fn[1] || a == g_vs_ov_fn[2] || a == g_vs_ov_fn[4] || a == g_vs_ov_fn[5]) {
        if (a == OV_PANEL_FN || a == OV_PANEL2_FN || a == OV_ATTR_FN) { void ps2sel_overview(int), ps2sel_ov_panel(int); ps2sel_overview(1); ps2sel_ov_panel((int)c->r[5]); if (g_debug) log_msg("versus: overview panel %08X slot %d", a, (int)c->r[5]); }  // ps2char.c
        ov_hit(c, a);
    }
    else if (a == g_vs_hub_fn && !g_taken) {
        { void ps2sel_hub(void); ps2sel_hub(); }  // ps2char.c
        if (!g_free_play) return;
        void ps2sel_overview(int); ps2sel_overview(0); log_msg("versus: left free play"); g_free_play = 0; g_pass = 0; g_have_p1 = g_have_p2 = 0; g_last_step = -1; g_free_obj = 0;
    }
}

// menus of free play: controller 2 may help (e.g. pick the opponent) while nobody plays
int versus_menu_pad2(void) { return versus_enabled() && g_free_play && !versus_active(); }

// ---------------------------------------------------------------- free play setup for two players (singles)
// The match setup holds one 288-byte entry per player at 0x08B51B70 (+24 costume: character, parts,
// racket ...; +224 computer flag; +228 name). The game's own character select (player 1's) runs twice:
//  - The level and opponent screens are left out (STEP_FN, MENU_FN); should one appear after all, Cross
//    (Circle on the way back) is pressed. Menu object: screen at +0x2F8, +0x318 = 1 singles (one byte).
//  - Pass 1 player 1, pass 2 player 2 (character, locker, racket, hand). Each confirmation commits the
//    choice to entry 0 through the setter 0x089D1C98(number, ...) (called from 0x089D1864); right after
//    it returns the entry is kept. After player 1 the select starts over instead of leaving (select_hit).
//  - While the match loads the game sets entry 1 (the computer opponent) and entry 0 (from the last
//    choice) with the same setter; right after each, entry 1 gets player 2's choice (computer flag kept,
//    name from [multiplayer] name2) and entry 0 player 1's. The models are loaded from them afterwards.
// Doubles keep the normal flow (the partner screen has its own choice).
#define SETUP        0x08B51B70u
#define SETUP_SIZE   288
#define CTOR_FN      0x088A54A8u
#define CONFIRM_FN   0x08980C50u
#define SELECT_FN    0x08981740u
#define SLOTSET_FN   0x089D1C98u
#define COMMIT_RA    0x089D1864u  // the character select's call of the setter
#define DOUBLES_FLAG 0x08B520F0u  // match settings: 0 singles, 1 doubles (set before the character select)

uint32_t g_vs_ctor_fn = CTOR_FN, g_vs_confirm_fn = CONFIRM_FN, g_vs_select_fn = SELECT_FN, g_vs_slotset_fn = SLOTSET_FN;
// g_pass: 0 player 1 chooses, 1 player 2 chooses, 2 both done
static uint8_t g_p1entry[SETUP_SIZE], g_p2entry[SETUP_SIZE];
static uint64_t g_last_select_us, g_last_confirm_us;
static uint32_t g_tap_btn;
static int g_tap_step;
static uint64_t g_tap_from;

static int scene_step(void) { return g_free_obj ? (int)RD32(g_free_obj + 0x2F8) : -1; }
static int scene_singles(void) { return g_free_obj && RD8(g_free_obj + 0x318) == 1; }  // one byte, the rest is left over from before
static int two_player_setup(void) { return versus_enabled() && g_free_play && !RD8(DOUBLES_FLAG); }

static int g_again;  // player 1 has chosen: the character select starts again for player 2
static void select_hit(uint32_t obj) {
    g_last_step = 5;
    { void ps2sel_select(uint32_t obj); ps2sel_select(obj); }  // ps2char.c: the PS2 page of the grid
    {   // --trace-motion: which words of the character select object change (cursor, character)
        extern int g_trace_motion;
        static uint32_t prev[0x800 / 4], seen_obj;
        static uint16_t changes[0x800 / 4];
        if (g_trace_motion) {
            if (obj != seen_obj) { seen_obj = obj; memset(changes, 0, sizeof(changes)); for (int i = 0; i < 0x200; i++) prev[i] = RD32(obj + 4 * i); log_msg("select: obj %08x", obj); }
            for (int i = 0; i < 0x200; i++) {
                uint32_t v = RD32(obj + 4 * i);
                if (v == prev[i]) continue;
                if (changes[i] < 0xFFFF) changes[i]++;
                if (changes[i] <= 40) log_msg("select: +%03x %08x -> %08x (state %u)", 4 * i, prev[i], v, RD32(obj + 112));
                prev[i] = v;
            }
        }
    }
    // state +112, next state +116: 4 characters, 5 locker, 7 chosen, 37 leave for the overview
    if (g_again && RD32(obj + 116) == 37) {
        g_again = 0;
        // the state that shows a screen of the select again (found by its code); +1404 says which one
        for (uint32_t i = 0; i < 42; i++) {
            if (RD32(0x08AD1ED0u + 4 * i) != 0x08983264u) continue;
            WR32(obj + 1404, 4);
            WR32(obj + 412, 0);
            WR32(obj + 116, i);
            break;
        }
        log_msg("versus: player 2's turn");
    }
    if (!two_player_setup()) return;
    g_last_select_us = kernel_time_us();
    g_launch = 0;
    if (RD32(obj + 108) == 2) platform_cover(0);
    if (RD32(obj + 108) == 2) platform_banner(g_pass == 0 ? 1 : 2);  // not while it fades in
}

// free play setup screens (singles/doubles, level, opponent list): skip level and opponent list; back
// here from the character select: start over
static void free_menu_hit(void) {
    uint64_t now = kernel_time_us();
    if (g_pass && now - g_last_select_us > 1500000 && now - g_last_confirm_us > 1500000) {
        g_pass = 0;
        g_have_p1 = g_have_p2 = 0;
    }
    int st = scene_step();
    if (g_new_choice && st == 1 && versus_enabled()) {  // straight on to the character select, the menu is not shown
        g_new_choice = 0;
        WR8(g_free_obj + 0x318, 1);
        g_launch = 1;
        g_launch_at = now;
        platform_cover(8000);
        log_msg("versus: both players choose again");
    }
    if (st == g_last_step) return;
    int prev = g_last_step;
    g_last_step = st;
    if (g_debug) log_msg("versus: free play step %d -> %d", prev, st);
    // back here after a match with Jun: the opponent list shows Amorette again (ps2char.c). With two players in singles
    // the list is skipped, and the step stays 1 behind the character select
    if (st >= 1 && st <= 3 && !(versus_enabled() && scene_singles())) { void ps2sel_hub(void); ps2sel_hub(); }
    if (!versus_enabled() || !scene_singles() || (st != 2 && st != 3)) return;
    int forward = st == 2 ? prev != 3 : prev == 2;
    if (g_debug) log_msg("versus: skip screen %d with %s", st, forward ? "Cross" : "Circle");
    g_tap_btn = forward ? 0x4000 : 0x2000;  // Cross / Circle
    g_tap_step = st;
    g_tap_from = now;
}

static void confirm_hit(void) {
    if (!versus_enabled() || !g_free_play) return;
    uint64_t now = kernel_time_us();
    g_last_confirm_us = now;
}

static int p2_ready(void);
// a choice was confirmed in the character select (the setter call from 0x089D1864 for entry 0)
static int choice_confirmed(void) {
    uint64_t now = kernel_time_us();
    if (platform_last_was_back()) {  // the screen was left with Circle: start over
        g_pass = 0;
        g_have_p1 = g_have_p2 = 0;
        g_again = 0;
        return 0;
    }
    if (g_pass == 0) {
        g_pass = 1;
        g_again = 1;
        log_msg("versus: player 1 has chosen");
    } else if (g_pass >= 2) {
        // a rematch calls the setter as well: both choices stay. Back from the overview: player 2 chose again
        if (now - g_last_select_us > 1500000) return p2_ready() ? 3 : 0;  // entry 0 stays player 1
        log_msg("versus: player 2 has chosen again");
    } else if (g_pass == 1) {
        g_pass = 2;
        log_msg("versus: player 2 has chosen");
        ww_arm();
    }
    return 1;
}

// buttons the recomp presses for player 1 (returns 1 while it overrides player 1's buttons with *b):
// Cross/Circle through the setup screens, should one of them appear after all
int versus_inject(uint32_t *b) {
    uint64_t now = kernel_time_us();
    if (g_launch) {  // no input until the character select opens
        if (now - g_launch_at > 8000000 || g_last_select_us > g_launch_at) g_launch = 0;
        else { *b = 0; return 1; }
    }
    if (g_tap_btn) {
        uint64_t t = now - g_tap_from;
        if (t > 4000000 || scene_step() != g_tap_step) g_tap_btn = 0;
        else {
            // one press; again only if the screen has not changed after a while (no double steps)
            *b = (t > 250000 && (t - 250000) % 1400000 < 120000) ? g_tap_btn : 0;
            return 1;
        }
    }
    return 0;
}
// --wwatch ADDR (debugging): once player 1 has chosen, log the game functions that write to the guest
// page holding ADDR..ADDR+0xA0 (page protection + single step, so the game keeps running)
uint32_t g_wwatch_addr;
#ifdef __ANDROID__
static void ww_arm(void) {}
#else
static volatile LONG g_ww_armed;
static uint8_t *g_ww_page;
static LONG CALLBACK ww_handler(EXCEPTION_POINTERS *e) {
    DWORD code = e->ExceptionRecord->ExceptionCode;
    DWORD old;
    if (code == EXCEPTION_ACCESS_VIOLATION && g_ww_page) {
        uint8_t *at = (uint8_t *)e->ExceptionRecord->ExceptionInformation[1];
        if (at < g_ww_page || at >= g_ww_page + 4096) return EXCEPTION_CONTINUE_SEARCH;
        VirtualProtect(g_ww_page, 4096, PAGE_READWRITE, &old);
        uint32_t ga = (uint32_t)(at - g_mem);
        if (ga >= g_wwatch_addr && ga < g_wwatch_addr + 0xA0) {
            static int n;
            if (n++ < 40) {
                char s[200];
                int k = 0;
                for (int i = 1; i <= 6; i++) k += snprintf(s + k, sizeof(s) - k, " %08X", g_trace[(g_trace_pos - i) & 255]);
                log_msg("wwatch: write %08X, recent functions%s", ga | 0x08000000, s);
            }
        }
        e->ContextRecord->EFlags |= 0x100;  // single step, then protect again
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    if (code == EXCEPTION_SINGLE_STEP && g_ww_page && g_ww_armed) {
        VirtualProtect(g_ww_page, 4096, PAGE_READONLY, &old);
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
static void ww_arm(void) {
    if (!g_wwatch_addr || g_ww_armed) return;
    g_ww_page = (uint8_t *)((uintptr_t)ADDR(g_wwatch_addr) & ~(uintptr_t)4095);
    AddVectoredExceptionHandler(1, ww_handler);
    g_ww_armed = 1;
    DWORD old;
    VirtualProtect(g_ww_page, 4096, PAGE_READONLY, &old);
    log_msg("wwatch: armed for %08X", g_wwatch_addr);
}
#endif

// shown by the game in its own font: default name in the game's language
static void p2_name(char *name, int n) {
    const char *def = (const char *[]){ "Player 2", "Joueur 2", "Jugador 2", "Spieler 2", "Giocatore 2" }[settings_text_language()];
    char ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%s\\tennis.ini", io_root());
    GetPrivateProfileStringA("multiplayer", "name2", def, name, n, ini);
    name[15] = 0;
}

// Bytes 0..23 of an entry are not the player's choice: while the match loads the game writes the match
// settings into entry 0 right after the setter (0x089D1A2C: court at +20, then sets, games ... at +0..+10).
// The court is written before versus_after runs, so copying the whole entry put back the court of the
// moment the character was chosen (the wrong court in two-player free play). Only +24 on is copied.
#define ENTRY_KEEP 24
static void put_entry(int n, const uint8_t *src) {
    uint32_t e = SETUP + (uint32_t)n * SETUP_SIZE;
    uint8_t com = RD8(e + 224);
    memcpy(ADDR(e + ENTRY_KEEP), src + ENTRY_KEEP, SETUP_SIZE - ENTRY_KEEP);
    WR8(e + 224, com);
    if (n != 1) return;
    char name[32];
    p2_name(name, sizeof(name));
    memset(ADDR(e + 228), 0, 16);
    memcpy(ADDR(e + 228), name, strlen(name));
}

static void ov_keep(Ctx *c, int who);
static int p2_ready(void) { return versus_enabled() && g_free_play && g_have_p1 && g_have_p2 && g_pass >= 2; }

// work after a setter call has returned: the first function entered by the same thread with the stack
// pointer back at the setter's level
uint32_t g_vs_after_sp;
// 1 keep entry 0 (choice confirmed), 2 entry 1 <- player 2, 3 entry 0 <- player 1
static void slotset_hit(Ctx *c) {
    if (g_debug) log_msg("versus: setup entry %u set (ra %08X)", c->r[4], c->r[31]);
    if (c->r[31] == COMMIT_RA && c->r[4] == 0 && !platform_last_was_back()) {
        void ps2sel_commit(int n);  // ps2char.c: chosen on the PS2 page or not (player 2: second pass)
        if (!g_free_play) { void ps2sel_story(void); ps2sel_story(); }
        ps2sel_commit(two_player_setup() && g_pass >= 1 ? 1 : 0);
    }
    if (!two_player_setup()) return;
    int what = 0;
    if (c->r[31] == COMMIT_RA && c->r[4] == 0) {
        what = choice_confirmed();
        if (what == 1) ov_keep(c, g_pass == 1 ? 0 : 1);
    }
    else if (c->r[31] != COMMIT_RA && p2_ready()) what = c->r[4] == 1 ? 2 : c->r[4] == 0 ? 3 : 0;
    if (!what) return;
    g_after_what = what;
    g_after_ctx = c;
    g_vs_after_sp = c->r[29];
}
static void ov_done(void);
static uint32_t ov_call(Ctx *c, uint32_t fn, uint32_t a0, uint32_t a1);
void versus_after(Ctx *c) {
    if (c != g_after_ctx) return;
    g_vs_after_sp = 0;
    if (g_after_what == 6) { WR32(MODE, 49); return; }
    if (g_after_what == 5) {  // the small signs of the next screen
        ov_call(c, 0x0890FB68u, RD32(g_free_obj + 164), 1);
        ov_call(c, 0x0890FB68u, RD32(g_free_obj + 192), 1);
        return;
    }
    if (g_after_what == 4) { ov_done(); return; }
    if (g_after_what == 1) {
        if (g_pass == 1) { memcpy(g_p1entry, ADDR(SETUP), SETUP_SIZE); g_have_p1 = 1; log_msg("versus: kept player 1's choice"); }
        else {
            memcpy(g_p2entry, ADDR(SETUP), SETUP_SIZE);
            g_have_p2 = 1;
            log_msg("versus: kept player 2's choice");
            put_entry(0, g_p1entry);
        }
    } else if (g_after_what == 2) {
        put_entry(1, g_p2entry);
        log_msg("versus: the opponent is player 2's choice");
    } else if (g_after_what == 3) {
        put_entry(0, g_p1entry);
        log_msg("versus: player 1's entry restored");
    }
}

// ---------------------------------------------------------------- the overview ("Bestaetigen") before the match
// The game shows its own last choice on the left and a question mark on the right. Its object
// ([0x08B51B44]) has a list of four 48-byte slots at +352 (0 player, 1 partner, 2/3 opponents): byte +0
// used, +4 the player's record (OV_REC bytes for a player's own character). Both choices are kept from
// the setter's arguments. Slot 0 gets player 1's, and the opponent's panel is drawn like slot 0 with
// player 2's record; the opponent's figure is loaded with player 2's choice instead of the question mark.
#define OV_OBJ   0x08B51B44u
#define OV_REC   156
static uint32_t g_ov_mem;        // guest memory: two records, two figure choices, a name
static int g_ov_rec;             // both records are there
static uint32_t g_ov_fig[2][6];  // character, 4 parts, hand
static uint32_t g_ov_figargs[2][4], g_ov_type[2];
static uint32_t g_ov_slot0, g_ov_old, g_ov_used;  // after the call
#define OV_MEM_REC(i) (g_ov_mem + (uint32_t)(i) * 160)
#define OV_MEM_FIG(i) (g_ov_mem + 320 + (uint32_t)(i) * 32)
#define OV_MEM_NAME   (g_ov_mem + 384)

// the arguments of the setter when a choice is confirmed
static void ov_keep(Ctx *c, int who) {
    uint32_t sp = c->r[29];
    for (int i = 0; i < 6; i++) g_ov_fig[who][i] = c->r[6 + i];
    g_ov_figargs[who][0] = RD32(sp + 8);
    g_ov_figargs[who][1] = RD32(sp + 0);
    g_ov_figargs[who][2] = RD32(sp + 4);
    g_ov_type[who] = RD32(sp + 32);
    g_ov_figargs[who][3] = g_ov_type[who] == 2;
    g_ov_rec = 0;
}
static uint32_t ov_call(Ctx *c, uint32_t fn, uint32_t a0, uint32_t a1) {
    Ctx keep;
    memcpy(&keep, c, sizeof(keep));
    c->r[29] -= 64;
    c->r[4] = a0;
    c->r[5] = a1;
    c->r[31] = 0;
    int busy = g_busy;
    g_busy = 1;
    call_addr(c, fn);
    g_busy = busy;
    uint32_t r = c->r[2];
    memcpy(c, &keep, sizeof(keep));
    return r;
}
static int ov_ready(void) { return g_pass >= 2 && g_have_p1 && g_have_p2 && g_ov_rec; }
static void ov_call_after(Ctx *c) {
    g_after_what = 4;
    g_after_ctx = c;
    g_vs_after_sp = c->r[29];
}
static void ov_done(void) {
    if (g_ov_old) WR32(g_ov_slot0 + 4, g_ov_old);
    if (g_ov_used) WR8(g_ov_used, 1);
    g_ov_old = g_ov_used = 0;
    g_ov_name = 0;
}
static void ov_hit(Ctx *c, uint32_t a) {
    uint32_t obj = RD32(OV_OBJ);
    if (g_busy || !obj || !two_player_setup() || !g_pass || g_vs_after_sp) return;
    if (!g_ov_mem && !(g_ov_mem = mem_alloc_raw(512, 1))) return;
    uint32_t slots = RD32(obj + 352);
    if (a == OV_FIG_FN) {
        if (c->r[31] != 0x089CACB4u || g_pass < 2 || !g_have_p1 || !g_have_p2) return;  // the figure of slot 0
        for (int p = 0; p < 2; p++) for (int i = 0; i < 6; i++) WR32(OV_MEM_FIG(p) + 4 * (uint32_t)i, g_ov_fig[p][i]);
        // the game's record is player 2's (the last choice); player 1's is made the same way (0x089ADC3C)
        memcpy(ADDR(OV_MEM_REC(1)), ADDR(RD32(slots + 4)), OV_REC);
        memcpy(ADDR(OV_MEM_REC(0)), ADDR(RD32(slots + 4)), OV_REC);
        for (int i = 0; i < 6; i++) WR16(OV_MEM_REC(0) + 2 * (uint32_t)i, g_ov_fig[0][i]);
        uint32_t info = ov_call(c, 0x089A34A0u, g_ov_fig[0][0], 0);
        if (info) {
            WR8(OV_MEM_REC(0) + 12, RD8(info + 12));
            WR8(OV_MEM_REC(0) + 13, RD8(info + 13));
        }
        WR8(OV_MEM_REC(0) + 124, g_ov_type[0]);
        g_ov_rec = 1;
        if (g_debug) log_msg("versus: overview: characters %u and %u", g_ov_fig[0][0], g_ov_fig[1][0]);
        memcpy(ADDR(c->r[6]), ADDR(OV_MEM_FIG(0)), 24);
        for (int i = 0; i < 4; i++) c->r[7 + i] = g_ov_figargs[0][i];
    } else if (a == OV_OPP_FN) {
        if (!ov_ready() || !RD8(slots + 96)) return;
        uint32_t figs = c->r[4], fig = RD32(RD32(figs + 4) + 8);
        Ctx keep;
        memcpy(&keep, c, sizeof(keep));
        c->r[29] -= 64;
        c->r[4] = fig;
        c->r[5] = RD8(obj + RD32(fig + 4) + 92);
        c->r[6] = OV_MEM_FIG(1);
        for (int i = 0; i < 4; i++) c->r[7 + i] = g_ov_figargs[1][i];
        c->r[31] = 0;
        g_busy = 1;
        call_addr(c, OV_FIG_FN);
        g_busy = 0;
        memcpy(c, &keep, sizeof(keep));
        WR8(figs + 18, 1);
        WR8(figs + 22, 1);
        WR8(figs + 26, 0);
        g_ov_used = slots + 96;  // the game's own loading of this figure is left out
        WR8(g_ov_used, 0);
        ov_call_after(c);
    } else {
        uint32_t slot = c->r[5];
        if (!ov_ready() || (slot != 0 && slot != 2)) return;
        if (!RD8(RD32(obj + 136) + 16 + slot)) return;
        g_ov_slot0 = slots;
        g_ov_old = RD32(slots + 4);
        WR32(slots + 4, OV_MEM_REC(slot ? 1 : 0));
        if (slot) {
            c->r[5] = 0;
            p2_name((char *)ADDR(OV_MEM_NAME), 24);
            g_ov_name = 1;
        }
        ov_call_after(c);
    }
}
// player 2's panel: the name
static void ov_name_hit(Ctx *c) {
    if (c->r[31] == 0x089BB480u || c->r[31] == 0x089BBCD4u) WR32(c->r[4] + 248, OV_MEM_NAME);
}

// The menu after a match: entries at [+0x8184], number at +0x8178, state at +0x8170 (1 waits for a button),
// values 0 change character, 1 rematch, 2 no rematch. "Change character" only changes the computer opponent;
// with two players it becomes "no rematch" when Cross is pressed, and the free play menu goes on by itself.
static void rematch_hit(uint32_t obj) {
    if (!p2_ready() || RD32(obj + 0x8170) != 1) return;
    uint32_t pad = RD8(RD32(0x08AE006Cu) + 139);  // two bits per button, 0 = just pressed
    if (((pad >> 4) & 3) == 0 || ((pad >> 2) & 3) != 0) return;
    uint32_t e = RD32(obj + 0x8184) + 4 * RD32(obj + 0x8178);
    g_new_choice = RD32(e) == 0;
    if (g_new_choice) WR32(e, 2);
}

static void ctor_hit(Ctx *c) {
    if (p2_ready() && c->r[6] == 1) put_entry(1, g_p2entry);  // once more for the player object
}