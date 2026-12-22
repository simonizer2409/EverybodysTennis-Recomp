// Native patches called from the generated code (tools/recomp.py HOOKS).
#include "cpu.h"

// picture format: the camera's vertical frustum is scaled by (480/272) / target aspect, so a narrower
// format (3:2, 4:3) shows more at the top and bottom instead of cutting the sides ("Vert+"); the
// picture is then shown in that format (platform_win.c). 1.0 = the PSP's own 16:9.
float g_aspect_k = 1.0f;
void hook_aspect(Ctx *c) { c->f[1].f *= g_aspect_k; }
// wide formats (19.5:9): the horizontal frustum grows by target aspect / (480/272) instead ("Hor+")
float g_aspect_x = 1.0f;
void hook_aspect_x(Ctx *c) { c->f[1].f *= g_aspect_x; }
// --trace-motion: log every motion request of a player (f_088C23A8: a0 player, a1 upper body motion,
// a3 lower body motion, f12/f13 start frames or blend). The motion table at 0x08ACEBB8 has 16-byte
// entries: s8 layer (0 upper "A_", 1 lower "B_", -1 whole body), ..., +8 name pointer.
#include "log.h"
#include <stdio.h>
int g_trace_motion;
uint64_t kernel_time_us(void);
const char *psp_motion_name(int32_t n) {
    if (n < 0 || n >= 277) return "-";
    uint32_t p = RD32(0x08ACEBB8u + (uint32_t)n * 16 + 8);
    if (p < 0x08800000u || p >= 0x0A000000u) return "?";
    return (const char *)ADDR(p);
}
static float RDF(uint32_t a) { FReg r; r.u = RD32(a); return r.f; }
void hook_motion(Ctx *c) {
    player_seen(c->r[4]);
    if (!g_trace_motion) return;
    if (g_trace_motion == 2) {  // --dump-motion: raw player object per call, for finding fields
        static FILE *df;
        if (!df) df = fopen("motion_dump.bin", "wb");
        if (df) {
            uint32_t hdr[4] = { (uint32_t)(kernel_time_us() / 1000), c->r[4], c->r[5], c->r[7] };
            fwrite(hdr, 4, 4, df);
            fwrite(ADDR(c->r[4]), 1, 4096, df);
            uint32_t m = RD32(c->r[4] + 1468), ctl = m ? RD32(m + 88) : 0;
            static uint8_t zero[512];
            fwrite(ctl ? ADDR(ctl) : zero, 1, 512, df);
        }
        return;
    }
    PlayerAnim pa;
    if (!player_anim(c->r[4], &pa)) return;
    static int calls;  // once per run, 30 s into the first match: log the primitives of a few frames
    if (player_obj(1) && ++calls == 1800) { extern int g_ge_dump; g_ge_dump = 2500; log_msg("GE dump starts (motion)"); }
    uint32_t d0 = pa.data[0] ? RD32(pa.data[0]) : 0;
    log_msg("motion t=%.3f obj=%08x req A=%d B=%d | A=%d %s t=%.1f%s w=%.2f | B=%d %s t=%.1f%s w=%.2f | pos %.2f %.2f %.2f yaw %.1f | d0 %08x %.2f %.2f %.2f %.2f",
            kernel_time_us() / 1e6, c->r[4], (int32_t)c->r[5], (int32_t)c->r[7],
            pa.mot[0], psp_motion_name(pa.mot[0]), pa.time[0], pa.loop[0] ? "L" : "", pa.weight[0],
            pa.mot[1], psp_motion_name(pa.mot[1]), pa.time[1], pa.loop[1] ? "L" : "", pa.weight[1],
            pa.m[12], pa.m[13], pa.m[14], atan2f(pa.m[8], pa.m[10]) * 57.29578f,
            d0, d0 ? RDF(d0) : 0, d0 ? RDF(d0 + 4) : 0, d0 ? RDF(d0 + 8) : 0, d0 ? RDF(d0 + 12) : 0);
}

// Animation state of a player, read where the game keeps it (found with --dump-motion):
// player +1360 world matrix (16 floats, row vectors, metres, y up), player +1468 model,
// model +88 animation controller, controller +240 + 52 * layer (0 upper body, 1 lower body):
// +0 motion number (table above), +4 motion data, +8 loop flag, +16 weight, +20 time in frames (30/s).
static uint32_t g_players[4];
static uint64_t g_players_us[4];  // when each was last seen
// Every match has new player objects: a new one takes the place of those not seen for a second (the last match's;
// after a doubles match all four places stayed taken, and Jun was not found in the next match)
void player_seen(uint32_t obj) {
    uint64_t now = kernel_time_us();
    for (int i = 0; i < 4; i++) if (g_players[i] == obj) { g_players_us[i] = now; return; }
    for (int i = 0; i < 4; i++) if (g_players[i] && now - g_players_us[i] > 1000000) g_players[i] = 0;
    for (int i = 0; i < 4; i++) if (!g_players[i]) { g_players[i] = obj; g_players_us[i] = now; return; }
}
void players_reset(void) { memset(g_players, 0, sizeof(g_players)); }  // the character select opened: no match
uint32_t player_obj(int i) { return i >= 0 && i < 4 ? g_players[i] : 0; }
int player_anim(uint32_t obj, PlayerAnim *pa) {
    uint32_t mdl = obj ? RD32(obj + 1468) : 0, ctl = mdl ? RD32(mdl + 88) : 0;
    if (!ctl) return 0;
    for (int k = 0; k < 2; k++) {
        uint32_t l = ctl + 240 + 52 * k;
        pa->mot[k] = (int32_t)RD32(l);
        pa->data[k] = RD32(l + 4);
        pa->loop[k] = RD8(l + 8);
        pa->weight[k] = RDF(l + 16);
        pa->time[k] = RDF(l + 20);
    }
    for (int k = 0; k < 16; k++) pa->m[k] = RDF(obj + 1360 + 4 * k);
    return 1;
}

void aspect_set(float ratio) {  // width / height of the shown picture
    float k = ratio / (480.f / 272.f);
    g_aspect_k = k < 0.999f ? 1.f / k : 1.f;
    g_aspect_x = k > 1.001f ? k : 1.f;
}
