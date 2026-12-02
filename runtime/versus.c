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
}int versus_active(void) { return versus_enabled() && g_taken && kernel_time_us() - g_taken_at < 1000000; }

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
static void select_hit(void);
static void free_menu_hit(void);
void versus_hit(Ctx *c, uint32_t a) {
    if (a == g_vs_pad_fn) pad_hit(c);
    else if (a == g_vs_player_fn) player_hit(c);
    else if (a == g_vs_free_fn) {
        g_free_obj = c->r[4];
        if (!g_free_play) log_msg("versus: free play");
        g_free_play = 1;
        free_menu_hit();
    }
    else if (a == g_vs_select_fn) select_hit();
    else if (a == g_vs_confirm_fn) confirm_hit();
    else if (a == g_vs_ctor_fn) ctor_hit(c);
    else if (a == g_vs_slotset_fn) slotset_hit(c);
    else if (g_free_play && !g_taken) { log_msg("versus: left free play"); g_free_play = 0; g_pass = 0; g_have_p1 = g_have_p2 = 0; g_last_step = -1; g_free_obj = 0; }
}

// menus of free play: controller 2 may help (e.g. pick the opponent) while nobody plays
int versus_menu_pad2(void) { return versus_enabled() && g_free_play && !versus_active(); }

// ---------------------------------------------------------------- free play setup for two players (singles)
// The match setup holds one 288-byte entry per player at 0x08B51B70 (+24 costume: character, parts,
// racket ...; +224 computer flag; +228 name). The game's own character select (player 1's) runs twice:
//  - The level and opponent screens are skipped: the free play menu object (a0 of 0x08A6164C; step
//    at +0x2F8: 1 singles/doubles, 2 level, 3 opponent list; +0x318 = 1 singles) gets Cross pressed
//    when a screen is reached going forward and Circle when going back.
//  - Pass 1 player 1, pass 2 player 2 (character, locker, racket, hand). Each confirmation commits the
//    choice to entry 0 through the setter 0x089D1C98(number, ...) (called from 0x089D1864); right after
//    it returns the entry is kept. The first confirmation screen (0x08980C50) is left again with Circle.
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
static uint64_t g_last_select_us, g_select_enter_us, g_last_confirm_us, g_back_at_us, g_notice_at_us;
static uint32_t g_tap_btn;
static int g_tap_step;
static uint64_t g_tap_from;

static int scene_step(void) { return g_free_obj ? (int)RD32(g_free_obj + 0x2F8) : -1; }
static int scene_singles(void) { return g_free_obj && RD32(g_free_obj + 0x318) == 1; }
static int two_player_setup(void) { return versus_enabled() && g_free_play && !RD8(DOUBLES_FLAG); }

static void select_hit(void) {
    g_last_step = 5;
    if (!two_player_setup()) return;
    uint64_t now = kernel_time_us();
    if (now - g_last_select_us > 500000) g_select_enter_us = now;  // the screen (re)opened
    g_last_select_us = now;
    if (g_pass < 2 && now - g_notice_at_us > 2000000) {
        platform_notice(g_pass == 0 ? (g_cfg.ui_lang ? "Player 1 chooses" : "Spieler 1 wählt")
                                    : (g_cfg.ui_lang ? "Player 2 chooses: character, locker, racket" : "Spieler 2 wählt: Charakter, Spind, Schläger"));
        g_notice_at_us = now;
    }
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
    if (st == g_last_step) return;
    int prev = g_last_step;
    g_last_step = st;
    if (g_debug) log_msg("versus: free play step %d -> %d", prev, st);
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

// a choice was confirmed in the character select (the setter call from 0x089D1864 for entry 0)
static int choice_confirmed(void) {
    uint64_t now = kernel_time_us();
    if (platform_last_was_back()) {  // the screen was left with Circle: start over
        g_pass = 0;
        g_have_p1 = g_have_p2 = 0;
        g_back_at_us = 0;
        return 0;
    }
    if (g_pass == 0) {
        g_pass = 1;
        g_back_at_us = now;  // tap Circle until the character select runs again; no other input until then
        log_msg("versus: player 1 has chosen, back to the character select for player 2");
    } else if (g_pass == 1) {
        g_pass = 2;
        log_msg("versus: player 2 has chosen");
        ww_arm();
    }
    return 1;
}

// buttons the recomp presses for player 1 (returns 1 while it overrides player 1's buttons with *b):
// Circle out of the first confirmation screen, Cross/Circle through the skipped setup screens
int versus_inject(uint32_t *b) {
    uint64_t now = kernel_time_us();
    if (g_back_at_us) {
        uint64_t t = now - g_back_at_us;
        if (t > 6000000 || g_select_enter_us > g_back_at_us) g_back_at_us = 0;
        else {
            *b = (t > 400000 && t % 500000 < 150000) ? 0x2000 : 0;  // a dialog that opened closes too
            return 1;
        }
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

static void put_entry(int n, const uint8_t *src) {
    uint32_t e = SETUP + (uint32_t)n * SETUP_SIZE;
    uint8_t com = RD8(e + 224);
    memcpy(ADDR(e), src, SETUP_SIZE);
    WR8(e + 224, com);
    if (n != 1) return;
    // shown by the game in its own font: default name in the game's language
    const char *def = settings_game_language() == 4 ? "Spieler 2" : "Player 2";
    char name[32], ini[MAX_PATH];
    snprintf(ini, sizeof(ini), "%s\\tennis.ini", io_root());
    GetPrivateProfileStringA("multiplayer", "name2", def, name, sizeof(name), ini);
    name[15] = 0;
    memset(ADDR(e + 228), 0, 16);
    memcpy(ADDR(e + 228), name, strlen(name));
}

static int p2_ready(void) { return versus_enabled() && g_free_play && g_have_p1 && g_have_p2 && g_pass >= 2; }

// work after a setter call has returned: the first function entered by the same thread with the stack
// pointer back at the setter's level
uint32_t g_vs_after_sp;
static Ctx *g_after_ctx;
static int g_after_what;  // 1 keep entry 0 (choice confirmed), 2 entry 1 <- player 2, 3 entry 0 <- player 1
static void slotset_hit(Ctx *c) {
    if (g_debug) log_msg("versus: setup entry %u set (ra %08X)", c->r[4], c->r[31]);
    if (!two_player_setup()) return;
    int what = 0;
    if (c->r[31] == COMMIT_RA && c->r[4] == 0) what = choice_confirmed();
    else if (c->r[31] != COMMIT_RA && p2_ready()) what = c->r[4] == 1 ? 2 : c->r[4] == 0 ? 3 : 0;
    if (!what) return;
    g_after_what = what;
    g_after_ctx = c;
    g_vs_after_sp = c->r[29];
}
void versus_after(Ctx *c) {
    if (c != g_after_ctx) return;
    g_vs_after_sp = 0;
    if (g_after_what == 1) {
        if (g_pass == 1) { memcpy(g_p1entry, ADDR(SETUP), SETUP_SIZE); g_have_p1 = 1; log_msg("versus: kept player 1's choice"); }
        else {
            memcpy(g_p2entry, ADDR(SETUP), SETUP_SIZE);
            g_have_p2 = 1;
            log_msg("versus: kept player 2's choice");
        }
    } else if (g_after_what == 2) {
        put_entry(1, g_p2entry);
        log_msg("versus: the opponent is player 2's choice");
    } else if (g_after_what == 3) {
        put_entry(0, g_p1entry);
        log_msg("versus: player 1's entry restored");
    }
}

static void ctor_hit(Ctx *c) {
    if (p2_ready() && c->r[6] == 1) put_entry(1, g_p2entry);  // once more for the player object
}