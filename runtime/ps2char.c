// PS2 character in the PSP game ("Weg 2"): a character exported from the user's own PS2 disc
// (tools/ps2/jun_export.py -> ps2/<name>.ps2c next to the program) is drawn in place of a PSP player,
// unchanged: PS2 mesh, PS2 skeleton and PS2 animations. The animations follow the PSP game's motions
// (player_anim in patches.c; upper body from layer A, legs from layer B) and are drawn through the
// normal GE path with the game's own world/view/projection matrices and lights.
//
// The PSP player's model is found by its skinned primitives: their world matrix sits on the player
// (and already holds the mirroring for the far side). The first one of a frame is replaced by the PS2
// character, the rest of the PSP model is skipped.
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cpu.h"
#include "ge.h"
#include "log.h"

void render_prim(uint32_t data);  // render.c
extern uint32_t g_flips;          // gfx.c

typedef struct { char name[24]; int32_t parent, attach, animated; float bt[3]; float m[16]; } Bone;
typedef struct { int32_t tex, cut; float col[3]; } Mat;
typedef struct { uint32_t w, h, addr; } Tex;
typedef struct { uint32_t first, n; float u, v; } Vert;
typedef struct { uint32_t bone; float p[3], w, n[3]; } Ent;
typedef struct { uint32_t a, b, c, mat; } Tri;
typedef struct { uint32_t nrot, npos; const float *rot, *pos; } Track;
// bt: per bone, nrot 0 = no track. walk: walk back on the spot (walk_turn)
typedef struct { int face; uint32_t n; const float *k; } MorT;  // expression track: (seconds, weight)*
typedef struct { char name[32]; float dur; Track *bt; int walk; MorT *mor; int nmor; } Anim;
typedef struct { char name[40]; int32_t anim, mode; float a, b; } MapE;
typedef struct { uint32_t e; float d[3]; } FaceD;
typedef struct { char name[16]; uint32_t n; const FaceD *d; } Face;
#define NFACE 16

#define TEX_BASE 0x0B000000u  // guest memory above the PSP's 32 MiB: textures and vertices of the character
#define VB_BASE 0x0B800000u
#define VSIZE 36              // u v (float), colour 8888, normal, position (float)
#define VTYPE (3 | (7 << 2) | (3 << 5) | (3 << 7))

static struct {
    int ok;
    uint32_t nb, nv, ne, nt, ntex, nmat, nanim, nmap;
    Bone *b; Mat *mat; Tex *tex; Vert *v; Ent *e; Tri *t; Anim *an; MapE *map;
    uint8_t *lower;      // per bone: pose from the lower body layer
    float (*W)[16], (*WL)[16], (*P)[3], (*N)[3];
    float (*R0)[16];     // rest pose in model space (animated bones; hybrid pose)
    int toe[4], ntoe;    // toe bones: the lowest stands on the ground (hybrid pose)
    int body[24], nbody; // other bones with their thickness (m), kept above the ground
    float rad[24];
    int idle;            // fallback animation
    int lhand, lfinger;  // bones for the ball before the serve, -1 if missing
    float axis[3];       // PS2 -> PSP model space (per axis sign)
    unsigned players;    // bit per player index (player_obj) to replace
    int16_t mapcache[512];
    Face face[NFACE];    // face expressions (blink_eye, joy_eye, joy_mouth, ...)
    int nface;
    float (*e0)[3];      // entry positions without expression
    uint32_t icon, iconw, iconh;  // avatar (RGBA in guest memory) for the character select
    int menu;                     // 1 + animation of the character select's figure, 0 none
} J;

// J.players: bits by player number (player +328; the number is the match setup entry the character
// select fills, 0 = player 1, 1 = the opponent in singles), set in the character select (below)
static int is_ps2(int i) {
    uint32_t o = player_obj(i);
    if (!o) return 0;
    uint32_t n = RD32(o + 328);
    return n < 4 && (J.players >> n & 1);
}

static uint32_t g_drawn[4];
static int g_drawn_sc[4];  // her last body was a scene's (found by its vertex data)
static float g_drawn_at[4][2];  // where her PSP body was this frame (world x, z)
// the vertex data of her PSP model's pieces, seen during play: scenes where the game places the figures
// itself (the winners after a match) are found by them, not by the player's position
#define OWNV 2048  // her pieces' vertex data: [0, 512) bodies (kept), [512, OWNV) other pieces (a ring when full)
static uint32_t g_own_v[4][OWNV];
static int g_scene;  // this body is drawn in a scene after the match: Amorette's motion there, never a PS2 one
static int own_v(int i, uint32_t a, int add, int skinned) {
    static unsigned ring[4];  // other pieces, full: the oldest goes; bodies are few and stay (a ring over all lost them)
    int k0 = skinned ? 0 : 512, k1 = skinned ? 512 : OWNV;
    for (int k = k0; k < k1; k++) {
        if (g_own_v[i][k] == a) return 1;
        if (!g_own_v[i][k]) { if (add) g_own_v[i][k] = a; return add; }
    }
    if (add && !skinned) g_own_v[i][512 + ring[i]++ % (OWNV - 512)] = a;
    return add && !skinned;
}
static int g_run[4] = { -1, -1, -1, -1 };  // PS2 run cycle forward, back, left, right (walk_legs)
static float g_hand[4][3];                 // left palm in world space, last drawn frame
static uint32_t g_hand_frame[4];
static void walk_turn(Anim *A);
static void mul4(const float *a, const float *b, float *o);

static const uint8_t *take(const uint8_t **p, size_t n) { const uint8_t *r = *p; *p += n; return r; }
static uint32_t u32(const uint8_t **p) { uint32_t v; memcpy(&v, take(p, 4), 4); return v; }

// Costumes: ps2/jun_c00.ps2c ... jun_c09.ps2c (tools/ps2/jun_build.py; the PS2's two costumes in five colours each,
// c00-04 tennis dress, c05-09 school uniform), else ps2/jun.ps2c. The choice is kept in ps2/costume.txt and
// switched in the locker (below); the switch is done on the drawing thread (ps2char_prim), never while drawing.
static char g_jdir[512];
static uint8_t *g_jdata;
int g_costume = -1, g_costume_want = -1;
#define NCOSTUME 10
static uint32_t g_icon2[2];  // both costumes' avatars for the locker (64x64 RGBA in guest memory)
#define ICON2_BASE 0x0B7E0000u
static int jun_load(const char *path);
static void jun_free(void) {
    for (uint32_t i = 0; J.an && i < J.nanim; i++) { free(J.an[i].bt); free(J.an[i].mor); }
    free(J.b); free(J.mat); free(J.tex); free(J.v); free(J.e); free(J.t); free(J.an); free(J.map); free(J.e0);
    free(J.lower); free(J.W); free(J.WL); free(J.R0); free(J.P); free(J.N); free(g_jdata);
    g_jdata = NULL;
    unsigned pl = J.players;
    memset(&J, 0, sizeof(J));
    J.players = pl;
}
static void costume_path(char *o, size_t n, int c) { snprintf(o, n, "%s/jun_c%02d.ps2c", g_jdir, c); }
// the avatar at the end of a costume file ('ICON' w h RGBA) into guest memory at a
static int icon_tail(const char *path, uint32_t a) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    uint8_t h[12];
    int ok = !fseek(f, -(long)(12 + 64 * 64 * 4), SEEK_END) && fread(h, 1, 12, f) == 12 && !memcmp(h, "ICON", 4) &&
             h[4] == 64 && h[8] == 64 && fread(ADDR(a), 1, 64 * 64 * 4, f) == 64 * 64 * 4;
    fclose(f);
    return ok;
}
static void costume_keep(int c) {
    char p[600];
    snprintf(p, sizeof(p), "%s/costume.txt", g_jdir);
    FILE *f = fopen(p, "w");
    if (f) { fprintf(f, "%d\n", c); fclose(f); }
}
void ps2char_init(const char *path) {
    snprintf(g_jdir, sizeof(g_jdir), "%s", path);
    char *sl = strrchr(g_jdir, '/'), *bs = strrchr(g_jdir, '\\');
    if (bs > sl) sl = bs;
    if (sl) *sl = 0;
    char p[600];
    int c = 0;
    snprintf(p, sizeof(p), "%s/costume.txt", g_jdir);
    FILE *cf = fopen(p, "r");
    if (cf) { if (fscanf(cf, "%d", &c) != 1 || c < 0 || c >= NCOSTUME) c = 0; fclose(cf); }
    costume_path(p, sizeof(p), c);
    if (jun_load(p)) g_costume = g_costume_want = c;
    else if (!jun_load(path)) return;
    for (int k = 0; k < 2; k++) {
        costume_path(p, sizeof(p), 5 * k);
        if (icon_tail(p, ICON2_BASE + k * 0x4000u)) g_icon2[k] = ICON2_BASE + k * 0x4000u;
    }
    J.players = 0;  // nobody until chosen in the character select (PS2 page, below)
}
static int jun_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END); long sz = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc(sz);
    if (fread(d, 1, sz, f) != (size_t)sz) { fclose(f); free(d); return 0; }
    fclose(f);
    const uint8_t *p = d;
    if (memcmp(take(&p, 4), "PS2C", 4) || u32(&p) != 1) { log_msg("ps2char: %s: wrong format", path); free(d); return 0; }
    for (int k = 0; k < 4; k++) g_run[k] = -1;
    J.nb = u32(&p); J.nv = u32(&p); J.ne = u32(&p); J.nt = u32(&p); J.ntex = u32(&p); J.nmat = u32(&p); J.nanim = u32(&p);
#define ARR(dst, n, T) do { dst = malloc(sizeof(T) * (n) + 1); memcpy(dst, take(&p, sizeof(T) * (n)), sizeof(T) * (n)); } while (0)
    ARR(J.b, J.nb, Bone);
    ARR(J.mat, J.nmat, Mat);
    J.tex = calloc(J.ntex + 1, sizeof(Tex));
    uint32_t ta = TEX_BASE;
    for (uint32_t i = 0; i < J.ntex; i++) {
        J.tex[i].w = u32(&p); J.tex[i].h = u32(&p); J.tex[i].addr = ta;
        uint32_t n = J.tex[i].w * J.tex[i].h * 4;
        memcpy(ADDR(ta), take(&p, n), n);
        ta = (ta + n + 15) & ~15u;
    }
    ARR(J.v, J.nv, Vert);
    ARR(J.e, J.ne, Ent);
    ARR(J.t, J.nt, Tri);
    J.an = calloc(J.nanim + 1, sizeof(Anim));
    for (uint32_t i = 0; i < J.nanim; i++) {
        Anim *A = &J.an[i];
        memcpy(A->name, take(&p, 32), 32); A->name[31] = 0;
        memcpy(&A->dur, take(&p, 4), 4);
        uint32_t ntr = u32(&p);
        A->bt = calloc(J.nb, sizeof(Track));
        for (uint32_t k = 0; k < ntr; k++) {
            uint32_t bone = u32(&p), nrot = u32(&p);
            const float *rot = (const float *)take(&p, nrot * 20);
            uint32_t npos = u32(&p);
            const float *pos = (const float *)take(&p, npos * 16);
            if (bone < J.nb) { A->bt[bone].nrot = nrot; A->bt[bone].rot = rot; A->bt[bone].npos = npos; A->bt[bone].pos = pos; }
        }
        if (strstr(A->name, "_ad00") && !strncmp(A->name, "mo_", 3)) J.idle = (int)i;
        if (strstr(A->name, "_pose")) J.menu = (int)i + 1;  // the PS2 character select's pose (pcNN_pose)
        static const char *run[4] = { "_run_f", "_run_b", "_run_l", "_run_r" };
        size_t ln = strlen(A->name);
        for (int k = 0; k < 4; k++)
            if (!strncmp(A->name, "mo_", 3) && ln > 6 && !strcmp(A->name + ln - 6, run[k])) g_run[k] = (int)i;
    }
    J.nmap = u32(&p);
    ARR(J.map, J.nmap, MapE);
#undef ARR
    // face expressions (optional, newer exports)
    J.nface = 0;
    if (p + 8 <= d + sz && !memcmp(p, "MRPH", 4)) {
        p += 4;
        uint32_t n = u32(&p);
        for (uint32_t i = 0; i < n && J.nface < NFACE; i++) {
            Face *F = &J.face[J.nface++];
            memcpy(F->name, take(&p, 16), 16); F->name[15] = 0;
            F->n = u32(&p);
            F->d = (const FaceD *)take(&p, F->n * 16);
        }
        J.e0 = malloc(sizeof(float[3]) * J.ne + 1);
        for (uint32_t i = 0; i < J.ne; i++) memcpy(J.e0[i], J.e[i].p, sizeof(J.e0[i]));
    }
    // the PS2 game's expression tracks per animation (.MOR)
    if (p + 8 <= d + sz && !memcmp(p, "MORA", 4)) {
        p += 4;
        uint32_t n = u32(&p);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t nt = u32(&p);
            Anim *A = i < J.nanim ? &J.an[i] : NULL;
            if (A && nt) A->mor = calloc(nt, sizeof(MorT));
            for (uint32_t k = 0; k < nt; k++) {
                char nm[16];
                memcpy(nm, take(&p, 16), 16); nm[15] = 0;
                uint32_t nk = u32(&p);
                const float *keys = (const float *)take(&p, nk * 8);
                if (!A) continue;
                int fi = -1;
                for (int f = 0; f < J.nface; f++) if (!strcmp(J.face[f].name, nm)) fi = f;
                if (fi >= 0 && nk) { A->mor[A->nmor].face = fi; A->mor[A->nmor].n = nk; A->mor[A->nmor].k = keys; A->nmor++; }
            }
        }
    }
    // avatar for the character select (PS2 page, below), into guest memory after the textures
    if (p + 12 <= d + sz && !memcmp(p, "ICON", 4)) {
        p += 4;
        uint32_t w = u32(&p), h = u32(&p);
        if (w && h && w <= 256 && h <= 256) {
            memcpy(ADDR(ta), take(&p, w * h * 4), w * h * 4);
            J.icon = ta; J.iconw = w; J.iconh = h;
            ta = (ta + w * h * 4 + 15) & ~15u;
        }
    }
    g_jdata = d;  // stays allocated: the animation keys point into it
    J.lhand = J.lfinger = -1;
    for (uint32_t i = 0; i < J.nb; i++) {
        if (!strcmp(J.b[i].name, "Bip01LHand")) J.lhand = (int)i;
        if (!strcmp(J.b[i].name, "Bip01LFinger2")) J.lfinger = (int)i;
    }
    J.lower = calloc(J.nb, 1);
    for (uint32_t i = 0; i < J.nb; i++) {
        const char *n = J.b[i].name;
        J.lower[i] = !strcmp(n, "Bip01") || !strcmp(n, "Bip01Pelvis") || strstr(n, "Thigh") || strstr(n, "Calf") ||
                     strstr(n, "Foot") || strstr(n, "Toe");
    }
    J.W = malloc(sizeof(float[16]) * J.nb); J.WL = malloc(sizeof(float[16]) * J.nb);
    J.R0 = calloc(J.nb, sizeof(float[16]));
    J.ntoe = J.nbody = 0;
    for (uint32_t i = 0; i < J.nb; i++) {
        const Bone *b = &J.b[i];
        if (!b->animated) continue;
        if (b->parent >= 0) mul4(b->m, J.R0[b->parent], J.R0[i]); else memcpy(J.R0[i], b->m, sizeof(b->m));
        if (strstr(b->name, "Toe0") && !strstr(b->name, "Nub") && J.ntoe < 4) J.toe[J.ntoe++] = (int)i;
        static const struct { const char *n; float r; } th[] = {
            { "Pelvis", .12f }, { "Spine", .12f }, { "Spine1", .12f }, { "Neck", .08f }, { "Head", .14f },
            { "LUpperArm", .05f }, { "RUpperArm", .05f }, { "LForearm", .04f }, { "RForearm", .04f },
            { "LHand", .03f }, { "RHand", .03f }, { "LThigh", .08f }, { "RThigh", .08f },
            { "LCalf", .05f }, { "RCalf", .05f }, { "LFoot", .04f }, { "RFoot", .04f } };
        for (size_t k = 0; k < sizeof(th) / sizeof(th[0]); k++)
            if (!strncmp(b->name, "Bip01", 5) && !strcmp(b->name + 5, th[k].n) && J.nbody < 24)
                { J.body[J.nbody] = (int)i; J.rad[J.nbody++] = th[k].r; }
    }
    J.P = malloc(sizeof(float[3]) * J.nv); J.N = malloc(sizeof(float[3]) * J.nv);
    // PS2: metres, y down. PSP player model space: centimetres (world matrix scale 0.01), same axes
    // (found in the game: with y flipped she stood upside down under the court, hidden by it; with x and
    // z negated she faced backwards)
    J.axis[0] = 100; J.axis[1] = 100; J.axis[2] = 100;
    for (uint32_t i = 0; i < J.nanim; i++) walk_turn(&J.an[i]);
    for (int i = 0; i < 512; i++) J.mapcache[i] = -2;
    J.ok = 1;
    log_msg("ps2char: %s: %u bones, %u vertices, %u triangles, %u textures, %u animations, %u motions, %d expressions",
            path, J.nb, J.nv, J.nt, J.ntex, J.nanim, J.nmap, J.nface);
    return 1;
}

// ---------------------------------------------------------------- pose

static void qmat(const float *q, const float *t, float *m) {
    float x = q[0], y = q[1], z = q[2], w = q[3];
    float n = sqrtf(x * x + y * y + z * z + w * w);
    if (n > 0) { x /= n; y /= n; z /= n; w /= n; }
    m[0] = 1 - 2 * (y * y + z * z); m[1] = 2 * (x * y + z * w); m[2] = 2 * (x * z - y * w); m[3] = 0;
    m[4] = 2 * (x * y - z * w); m[5] = 1 - 2 * (x * x + z * z); m[6] = 2 * (y * z + x * w); m[7] = 0;
    m[8] = 2 * (x * z + y * w); m[9] = 2 * (y * z - x * w); m[10] = 1 - 2 * (x * x + y * y); m[11] = 0;
    m[12] = t[0]; m[13] = t[1]; m[14] = t[2]; m[15] = 1;
}

static void mul4(const float *a, const float *b, float *o) {
    float r[16];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            r[i * 4 + j] = a[i * 4] * b[j] + a[i * 4 + 1] * b[4 + j] + a[i * 4 + 2] * b[8 + j] + a[i * 4 + 3] * b[12 + j];
    memcpy(o, r, sizeof(r));
}

// keys: stride floats each, first the time
static int key_at(const float *k, uint32_t n, int stride, float t, float *frac) {
    if (n < 2 || t <= k[0]) { *frac = 0; return 0; }
    for (uint32_t i = 1; i < n; i++) {
        float t1 = k[i * stride];
        if (t <= t1) {
            float t0 = k[(i - 1) * stride];
            *frac = t1 > t0 ? (t - t0) / (t1 - t0) : 0;
            return (int)i - 1;
        }
    }
    *frac = 0;
    return (int)n - 1;
}

static void slerp(const float *a, const float *b0, float t, float *o) {
    float b[4] = { b0[0], b0[1], b0[2], b0[3] };
    float d = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
    if (d < 0) { for (int i = 0; i < 4; i++) b[i] = -b[i]; d = -d; }
    float ka = 1 - t, kb = t;
    if (d < 0.9995f) { float th = acosf(d), s = sinf(th); ka = sinf((1 - t) * th) / s; kb = sinf(t * th) / s; }
    for (int i = 0; i < 4; i++) o[i] = ka * a[i] + kb * b[i];
}

static void bone_local(const Anim *A, int i, float t, float *m) {
    const Track *tr = &A->bt[i];
    if (!tr->nrot) { memcpy(m, J.b[i].m, sizeof(float) * 16); return; }
    float f, q[4], pos[3];
    int k = key_at(tr->rot, tr->nrot, 5, t, &f);
    if (k + 1 < (int)tr->nrot && f > 0) slerp(tr->rot + k * 5 + 1, tr->rot + (k + 1) * 5 + 1, f, q);
    else memcpy(q, tr->rot + k * 5 + 1, sizeof(q));
    if (tr->npos) {
        k = key_at(tr->pos, tr->npos, 4, t, &f);
        const float *a = tr->pos + k * 4 + 1, *b = k + 1 < (int)tr->npos ? tr->pos + (k + 1) * 4 + 1 : a;
        for (int c = 0; c < 3; c++) pos[c] = a[c] + (b[c] - a[c]) * f;
    } else memcpy(pos, J.b[i].bt, sizeof(pos));
    qmat(q, pos, m);
}

// The PS2 reactions re_gu_set / re_di_set are the walk back after a point: a few steps forward on the spot
// (rendered, the hips do not turn and the root moves about 0.2 m). The PSP walks the player there along
// its heading (re_co01..10, upper body only, legs run_f), so they drive the whole body.
static void walk_turn(Anim *A) {
    size_t n = strlen(A->name);
    A->walk = !strncmp(A->name, "re_", 3) && n > 4 && !strcmp(A->name + n - 4, "_set");
}

// upper body from AU at tU, legs from AL at tL; upper bones hang on the final pelvis
static void pose(const Anim *AU, float tU, const Anim *AL, float tL) {
    float m[16];
    for (uint32_t i = 0; i < J.nb; i++) {
        const Bone *b = &J.b[i];
        if (!b->animated) continue;
        bone_local(AL, (int)i, tL, m);
        if (b->parent >= 0) mul4(m, J.WL[b->parent], J.WL[i]); else memcpy(J.WL[i], m, sizeof(m));
    }
    for (uint32_t i = 0; i < J.nb; i++) {
        const Bone *b = &J.b[i];
        if (!b->animated) {
            if (b->attach >= 0) mul4(b->m, J.W[b->attach], J.W[i]); else memcpy(J.W[i], b->m, sizeof(m));
        } else if (J.lower[i] || AU == AL) {
            memcpy(J.W[i], J.WL[i], sizeof(m));
        } else {
            bone_local(AU, (int)i, tU, m);
            if (b->parent >= 0) mul4(m, J.W[b->parent], J.W[i]); else memcpy(J.W[i], m, sizeof(m));
        }
    }
}

// Face expressions of the PS2 model (offsets of face vertices, tools/ps2/facemorph.py), played from the PS2
// game's own expression tracks of the animation in use (.MOR, tools/ps2/mor.py) at that animation's time.
// Animations without one (fail shots, helpers) take the standing one's (blinking) on the frame clock.
static float g_fw[5][NFACE];  // players 0..3, 4 the figure of the character select

static float mor_at(const MorT *m, float t) {
    const float *k = m->k;
    if (t <= k[0] || m->n == 1) return k[1];
    for (uint32_t i = 1; i < m->n; i++)
        if (t <= k[2 * i]) {
            float a = k[2 * i - 2], b = k[2 * i];
            return b > a ? k[2 * i - 1] + (k[2 * i + 1] - k[2 * i - 1]) * (t - a) / (b - a) : k[2 * i + 1];
        }
    return k[2 * m->n - 1];
}

static int face_no(const char *n) {
    for (int i = 0; i < J.nface; i++) if (!strcmp(J.face[i].name, n)) return i;
    return -1;
}
static int g_after;  // a won scene goes on after the cheer's track: the smile it began with, not its open mouth held

static void face_set(int pl, const Anim *A, float t) {
    if (!J.nface || pl < 0 || pl > 4) return;
    float w[NFACE] = { 0 };
    if (!A || !A->nmor) {
        A = &J.an[J.idle];
        t = A->dur > 0 ? fmodf(g_flips / 30.f, A->dur) : 0;
    }
    for (int i = 0; i < A->nmor; i++) w[A->mor[i].face] = mor_at(&A->mor[i], t);
    if (g_after && pl < 4) {
        const Anim *I = &J.an[J.idle];  // the standing one's blinks
        int bl = face_no("blink_eye"), sm = face_no("smile_mouth");
        for (int i = 0; i < J.nface; i++) w[i] = i == sm;
        for (int i = 0; i < I->nmor; i++) if (I->mor[i].face == bl) w[bl] = mor_at(&I->mor[i], I->dur > 0 ? fmodf(g_flips / 60.f, I->dur) : 0);
    }
    // a switch of animation would jump the face: ease into the new weights (blinks stay quick)
    for (int i = 0; i < J.nface; i++) {
        float *f = &g_fw[pl][i];
        *f = !strcmp(J.face[i].name, "blink_eye") ? w[i] : *f + (w[i] - *f) * 0.5f;
    }
    // entries back to the neutral face, then the expressions on top
    for (int i = 0; i < J.nface; i++)
        for (uint32_t k = 0; k < J.face[i].n; k++) {
            uint32_t e = J.face[i].d[k].e;
            if (e < J.ne) memcpy(J.e[e].p, J.e0[e], sizeof(J.e0[e]));
        }
    for (int i = 0; i < J.nface; i++) {
        float w = g_fw[pl][i];
        if (w < 0.01f) continue;
        for (uint32_t k = 0; k < J.face[i].n; k++) {
            const FaceD *D = &J.face[i].d[k];
            if (D->e < J.ne) for (int c = 0; c < 3; c++) J.e[D->e].p[c] += w * D->d[c];
        }
    }
}

static void skin(void) {
    for (uint32_t v = 0; v < J.nv; v++) {
        float p[3] = { 0, 0, 0 }, n[3] = { 0, 0, 0 };
        const Vert *vt = &J.v[v];
        for (uint32_t k = 0; k < vt->n && vt->first + k < J.ne; k++) {
            const Ent *e = &J.e[vt->first + k];
            const float *W = J.W[e->bone < J.nb ? e->bone : 0];
            for (int c = 0; c < 3; c++) {
                p[c] += e->p[0] * W[c] + e->p[1] * W[4 + c] + e->p[2] * W[8 + c] + e->w * W[12 + c];
                n[c] += e->n[0] * W[c] + e->n[1] * W[4 + c] + e->n[2] * W[8 + c];
            }
        }
        for (int c = 0; c < 3; c++) { J.P[v][c] = p[c] * J.axis[c]; J.N[v][c] = n[c] * (J.axis[c] < 0 ? -1.f : 1.f); }
    }
}

// ---------------------------------------------------------------- motions

static const MapE *map_motion(int32_t mot) {
    if (mot < 0 || mot >= 512) return NULL;
    if (J.mapcache[mot] == -2) {
        J.mapcache[mot] = -1;
        const char *n = psp_motion_name(mot);
        for (uint32_t i = 0; i < J.nmap; i++)
            if (!strcmp(J.map[i].name, n)) { J.mapcache[mot] = (int16_t)i; break; }
    }
    return J.mapcache[mot] >= 0 ? &J.map[J.mapcache[mot]] : NULL;
}

static const Anim *layer_anim(const PlayerAnim *pa, int k, float *t) {
    const MapE *me = map_motion(pa->mot[k]);
    const Anim *A = &J.an[me && me->anim >= 0 && (uint32_t)me->anim < J.nanim ? me->anim : J.idle];
    float len = 0;
    if (pa->data[k] && RD32(pa->data[k])) { FReg r; r.u = RD32(RD32(pa->data[k]) + 8); len = r.f; }
    float ph = len > 1 ? pa->time[k] / len : pa->time[k] / 30.f / (A->dur > 0 ? A->dur : 1);
    if (!me || me->mode == 0) ph -= floorf(ph);
    else ph = ph < 0 ? 0 : ph > 1 ? 1 : ph;
    float a = me ? me->a : 0, b = me ? me->b : 1;
    *t = A->dur * (a + ph * (b - a));
    return A;
}

// ---------------------------------------------------------------- drawing

static uint32_t f24(float f) { FReg r; r.f = f; return r.u >> 8; }
static int log2i(uint32_t v) { int n = 0; while ((1u << n) < v) n++; return n; }

static const int SAVED[] = { GE_VTYPE, GE_VADDR, GE_BASE, GE_TEXADDR0, GE_TEXBUFWIDTH0, GE_TEXSIZE0, GE_TEXFORMAT,
                             GE_TEXMODE, GE_TEXFUNC, GE_TEXFILTER, GE_TEXWRAP, GE_TEXLEVEL, GE_TEXTUREMAPENABLE,
                             GE_TEXSCALEU, GE_TEXSCALEV, GE_TEXOFFSETU, GE_TEXOFFSETV, GE_TEXMAPMODE,
                             GE_ALPHATESTENABLE, GE_ALPHATEST, GE_CULLFACEENABLE, GE_ALPHABLENDENABLE };
#define NSAVED (int)(sizeof(SAVED) / sizeof(SAVED[0]))

// Legs while the game moves a player whose motion stands still: after a point the PSP walks the players
// back with its own reactions (re_co01..10, legs walking, about 1 m/s), mapped to PS2 reactions that
// stand. Then the PS2 run cycle in the direction of travel takes the legs, its phase from the distance.
#define WALK_SPEED 0.012f   // metres per frame (0.36 m/s) from which the legs walk
#define WALK_CYCLE 1.2f     // metres per run cycle
static struct { float x, z, dist; uint32_t frame; } g_walk[4];

static const Anim *walk_legs(int pl, const PlayerAnim *pa, const Anim *AL, float *tL) {
    float x = pa->m[12], z = pa->m[14];
    uint32_t n = g_flips - g_walk[pl].frame;
    float dx = x - g_walk[pl].x, dz = z - g_walk[pl].z;
    g_walk[pl].x = x; g_walk[pl].z = z; g_walk[pl].frame = g_flips;
    if (n < 1 || n > 4) return AL;
    float d = sqrtf(dx * dx + dz * dz);
    if (d / n < WALK_SPEED || d / n > 0.5f) return AL;  // standing, or a jump to a new position
    if (strncmp(AL->name, "re_", 3) && !strstr(AL->name, "_ad0")) return AL;  // the legs move already
    // direction in the player's own frame: rows of the world matrix, forward = z, right = x
    float f = dx * pa->m[8] + dz * pa->m[10], r = dx * pa->m[0] + dz * pa->m[2];
    int k = fabsf(f) >= fabsf(r) ? (f >= 0 ? 0 : 1) : (r >= 0 ? 3 : 2);
    if (g_run[k] < 0) return AL;
    const Anim *A = &J.an[g_run[k]];
    g_walk[pl].dist += d;
    float ph = g_walk[pl].dist / WALK_CYCLE;
    *tL = A->dur * (ph - floorf(ph));
    return A;
}

// ---------------------------------------------------------------- hybrid: PSP joint angles, PS2 skeleton
// The PSP game's own motions (layer A upper body, layer B legs) are sampled where the game keeps them and
// turned into rotations against the PSP rest pose (a T-pose). The same rotations, in model space, turn
// Jun's PS2 bones from her own rest pose (also a T-pose): she moves exactly like the PSP player and keeps
// her proportions. Found in RAM (F8 snapshot):
//   model +88 controller, controller +0x320 skeleton: +0x10 rest local matrices (64 bytes each, node order),
//   +0x1c u16 node per name, +0x20 name pointers (sorted), +0x28 u16 count. PSP space: cm, y up, x to her
//   left, z forward; PS2 space: x and y the other way round.
//   motion (layer +4) -> [0] -> i3m header 'I3D_I3M': +0x14 track count, +0x1c tracks (12 bytes: name,
//   u16 type, u16 key count, keys), +0x20 quaternions (4 x s16 / 32767, x y z w), +0x24 floats (key times
//   in seconds). Key: 11 u16, [0] time (float index), [3] local rotation (quaternion index); the others
//   are tangents and positions (not needed: the bones keep their PS2 lengths).
#define PSPB 64
typedef struct {
    uint32_t sk, hdr[2], trk[2], qpool[2], fpool[2];
    int qf[2];                          // quaternions as 4 floats (header +0x10 low half 0: the scenes' motions), else 4 x s16
    int n;                              // PSP bones (Bip01...)
    char name[PSPB][24];
    float rest[PSPB][16];               // rest local matrix (copied: the model may be freed later)
    int parent[PSPB];
    uint32_t keys[2][PSPB];             // per layer
    int nkeys[2][PSPB];                 // 0 = no track in that layer
    int16_t of[256];                    // PS2 bone -> PSP bone, -1 = none
} PspRig;
static PspRig g_skel;   // the PSP skeleton (names, parents, rest pose): the same biped for every character
static PspRig g_rig[4];  // per player: the motion tracks (hdr, pools, keys)
// the costume chosen in the locker: loaded here, on the drawing thread (the skeleton mapping is made anew)
static void costume_apply(void) {
    int c = g_costume_want;
    if (c == g_costume || c < 0 || c >= NCOSTUME || !g_jdir[0]) return;
    char p[600];
    costume_path(p, sizeof(p), c);
    FILE *f = fopen(p, "rb");
    if (!f) { g_costume_want = g_costume; return; }
    fclose(f);
    jun_free();
    if (!jun_load(p)) { g_costume_want = g_costume = -1; return; }
    g_costume = c;
    memset(&g_skel, 0, sizeof(g_skel));
    memset(g_rig, 0, sizeof(g_rig));
    log_msg("ps2char: costume %d", c);
}

static int guest_ok(uint32_t a) { return a >= 0x08800000u && a < 0x09FF0000u; }
static float rdf(uint32_t a) { FReg r; r.u = RD32(a); return r.f; }
static void rdstr(uint32_t a, char *o, int n) {
    int i = 0;
    if (guest_ok(a)) for (; i < n - 1; i++) { o[i] = (char)RD8(a + i); if (!o[i]) break; }
    o[i] = 0;
}

// biped parent by name (the PSP skeleton has no Bip01 root: the pelvis is the top)
static int biped_parent(const char *n, char *out) {
    if (strncmp(n, "Bip01", 5)) return 0;
    const char *s = n + 5;
    char side[2] = { 0, 0 }, fb[16];
    if ((s[0] == 'L' || s[0] == 'R') && s[1] >= 'A' && s[1] <= 'Z') side[0] = *s++;
    static const char *P[][2] = { { "Spine", "Pelvis" }, { "Thigh", "Pelvis" }, { "Calf", "Thigh" }, { "Foot", "Calf" },
                                  { "Toe0", "Foot" }, { "Toe0Nub", "Toe0" }, { "Spine1", "Spine" }, { "Neck", "Spine1" },
                                  { "Clavicle", "Spine1" }, { "Head", "Neck" }, { "HeadNub", "Head" },
                                  { "UpperArm", "Clavicle" }, { "Forearm", "UpperArm" }, { "Hand", "Forearm" } };
    const char *p = NULL;
    if (!strncmp(s, "Finger", 6) && s[6] >= '0' && s[6] <= '9') {
        if (!strcmp(s + 7, "Nub")) { snprintf(fb, sizeof(fb), "Finger%c", s[6]); p = fb; }
        else if (!s[7]) p = "Hand";
    } else {
        for (size_t k = 0; k < sizeof(P) / sizeof(P[0]); k++) if (!strcmp(s, P[k][0])) p = P[k][1];
    }
    if (!p) return 0;
    int mid = !strcmp(p, "Pelvis") || !strcmp(p, "Spine") || !strcmp(p, "Spine1") || !strcmp(p, "Neck") || !strcmp(p, "Head");
    snprintf(out, 24, "Bip01%s%s", mid ? "" : side, p);
    return 1;
}

static void rig_load(PspRig *R, uint32_t sk) {
    memset(R, 0, sizeof(*R));
    R->sk = sk;
    if (!guest_ok(sk)) return;
    uint32_t loc = RD32(sk + 0x10), map = RD32(sk + 0x1c), nam = RD32(sk + 0x20);
    int cnt = (int)RD16(sk + 0x28);
    if (!guest_ok(loc) || !guest_ok(map) || !guest_ok(nam) || cnt < 10 || cnt > 128) return;
    for (int i = 0; i < cnt && R->n < PSPB; i++) {
        char s[24];
        rdstr(RD32(nam + 4 * i), s, sizeof(s));
        if (strncmp(s, "Bip01", 5)) continue;
        memcpy(R->name[R->n], s, sizeof(s));
        uint32_t a = loc + 64 * RD16(map + 2 * i);
        for (int c = 0; c < 16; c++) R->rest[R->n][c] = rdf(a + 4 * c);
        R->n++;
    }
    for (int j = 0; j < R->n; j++) {
        char p[24];
        R->parent[j] = -1;
        if (biped_parent(R->name[j], p))
            for (int k = 0; k < R->n; k++) if (!strcmp(R->name[k], p)) R->parent[j] = k;
    }
    for (uint32_t i = 0; i < J.nb && i < 256; i++) {
        R->of[i] = -1;
        if (J.b[i].animated) for (int j = 0; j < R->n; j++) if (!strcmp(R->name[j], J.b[i].name)) R->of[i] = (int16_t)j;
    }
    log_msg("ps2char: PSP skeleton %08x, %d bones", sk, R->n);
    for (int j = 0; j < R->n; j++) log_msg("  %s parent %s", R->name[j], R->parent[j] >= 0 ? R->name[R->parent[j]] : "-");
}

extern int g_trace_motion;
static void rig_key(const PspRig *R, int k, uint32_t K, int i, float *q);
static void rig_motion(PspRig *R, int k, uint32_t data) {
    uint32_t p = guest_ok(data) ? RD32(data) : 0, h = guest_ok(p) ? RD32(p) : 0;
    // the same address can hold another motion after a reload: check the header and its track table
    if (h == R->hdr[k] && guest_ok(h) && !memcmp(ADDR(h), "I3D_I3M", 8) && RD32(h + 0x1c) == R->trk[k]) return;
    R->trk[k] = guest_ok(h) ? RD32(h + 0x1c) : 0;
    R->hdr[k] = h;
    memset(R->nkeys[k], 0, sizeof(R->nkeys[k]));
    if (!guest_ok(h) || memcmp(ADDR(h), "I3D_I3M", 8)) return;
    uint32_t nt = RD32(h + 0x14), trk = RD32(h + 0x1c);
    R->qpool[k] = RD32(h + 0x20); R->fpool[k] = RD32(h + 0x24);
    R->qf[k] = !(RD32(h + 0x10) & 0xFFFF);
    if (!guest_ok(trk) || !guest_ok(R->qpool[k]) || !guest_ok(R->fpool[k]) || nt > 128) return;
    for (uint32_t t = 0; t < nt; t++) {
        char s[24];
        rdstr(RD32(trk + 12 * t), s, sizeof(s));
        for (int j = 0; j < g_skel.n; j++)
            if (!strcmp(g_skel.name[j], s)) { R->keys[k][j] = RD32(trk + 12 * t + 8); R->nkeys[k][j] = (int)RD16(trk + 12 * t + 6); }
    }
}

static void slerp(const float *a, const float *b0, float t, float *o);
static void rig_key(const PspRig *R, int k, uint32_t K, int i, float *q) {
    if (R->qf[k]) { uint32_t a = R->qpool[k] + 16 * RD16(K + 22 * i + 6); for (int c = 0; c < 4; c++) q[c] = rdf(a + 4 * c); return; }
    uint32_t a = R->qpool[k] + 8 * RD16(K + 22 * i + 6);
    for (int c = 0; c < 4; c++) q[c] = (float)(int16_t)RD16(a + 2 * c) / 32767.f;
}
static int rig_quat(const PspRig *R, int k, int j, float t, float *q) {
    int n = R->nkeys[k][j];
    uint32_t K = R->keys[k][j];
    if (n <= 0 || !guest_ok(K)) return 0;
#define KT(i) rdf(R->fpool[k] + 4 * RD16(K + 22 * (i)))
    int i = 0;
    while (i + 1 < n && t > KT(i + 1)) i++;
    float a[4], b[4], t0 = KT(i);
    rig_key(R, k, K, i, a);
    if (i + 1 >= n || t <= t0) { memcpy(q, a, sizeof(a)); return 1; }
    float t1 = KT(i + 1);
#undef KT
    rig_key(R, k, K, i + 1, b);
    slerp(a, b, t1 > t0 ? (t - t0) / (t1 - t0) : 0, q);
    float l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!(l > 0.5f && l < 1.5f)) return 0;
    for (int c = 0; c < 4; c++) q[c] /= l;
    return 1;
}

// The skeleton: where a player's animation controller points (+0x320), else a scan of the RAM for its
// header (names at +0x20 starting with Bip01Head). Tried again every 300 frames while not found.
static int skel_ok(uint32_t sk) {
    if (!guest_ok(sk)) return 0;
    uint32_t nam = RD32(sk + 0x20), cnt = RD16(sk + 0x28);
    char s[16];
    // a player's skeleton: 44 bones with legs and fingers. Others found in RAM (23, 17, 34 bones: spectators,
    // umpire, ball kids) have other rest poses and give wrong arms and legs
    if (!guest_ok(nam) || cnt < 44 || cnt > 128 || !guest_ok(RD32(sk + 0x10)) || !guest_ok(RD32(sk + 0x1c))) return 0;
    rdstr(RD32(nam), s, sizeof(s));
    if (strcmp(s, "Bip01Head")) return 0;
    int legs = 0, bip = 0;
    for (uint32_t i = 0; i < cnt; i++) {
        char t[24];
        if (!guest_ok(RD32(nam + 4 * i))) return 0;
        rdstr(RD32(nam + 4 * i), t, sizeof(t));
        bip += !strncmp(t, "Bip01", 5) && !strstr(t, "9");  // not the Head9face/Head9for_hat extras
        legs += !strcmp(t, "Bip01LThigh") || !strcmp(t, "Bip01RThigh") || !strcmp(t, "Bip01LToe0") || !strcmp(t, "Bip01RToe0") || !strcmp(t, "Bip01Pelvis");
    }
    return legs == 5 && bip == 44;
}
static int find_skeleton(void) {
    static uint32_t next;
    if (g_flips < next) return 0;
    next = g_flips + 300;
    uint32_t sk = 0;
    for (int i = 0; i < 4 && !sk; i++) {
        uint32_t obj = player_obj(i), mdl = guest_ok(obj) ? RD32(obj + 1468) : 0, ctl = guest_ok(mdl) ? RD32(mdl + 88) : 0;
        if (guest_ok(ctl) && skel_ok(RD32(ctl + 0x320))) sk = RD32(ctl + 0x320);
    }
    for (uint32_t a = 0x08800000u; !sk && a < 0x09FF0000u; a += 16)
        if (guest_ok(RD32(a + 0x20)) && skel_ok(a)) sk = a;
    if (!sk) { log_msg("ps2char: no PSP skeleton found"); return 0; }
    rig_load(&g_skel, sk);
    return g_skel.n >= 10;
}

// Scenes: the PSP figures are slimmer than Jun, so where their hands rest in front of the body (results screen,
// racket in both hands) hers go into her belly. Each arm is turned at the shoulder, away from the body, until
// hand and forearm are outside it (body: the line pelvis - upper spine, with a radius).
static int bone_named(const char *n) {
    for (uint32_t i = 0; i < J.nb; i++) if (!strcmp(J.b[i].name, n)) return (int)i;
    return -1;
}
static float seg_dist(const float *p, const float *a, const float *b) {
    float ab[3], ap[3], l = 0, d = 0;
    for (int c = 0; c < 3; c++) { ab[c] = b[c] - a[c]; ap[c] = p[c] - a[c]; l += ab[c] * ab[c]; d += ab[c] * ap[c]; }
    float s = l > 0 ? d / l : 0, r = 0;
    s = s < 0 ? 0 : s > 1 ? 1 : s;
    for (int c = 0; c < 3; c++) { float e = ap[c] - s * ab[c]; r += e * e; }
    return sqrtf(r);
}
static void arms_clear(void) {
    static int pel = -2, spn, sh[2], fa[2], hd[2];
    if (pel == -2) {
        pel = bone_named("Bip01Pelvis"); spn = bone_named("Bip01Spine1");
        sh[0] = bone_named("Bip01LUpperArm"); fa[0] = bone_named("Bip01LForearm"); hd[0] = bone_named("Bip01LHand");
        sh[1] = bone_named("Bip01RUpperArm"); fa[1] = bone_named("Bip01RForearm"); hd[1] = bone_named("Bip01RHand");
    }
    if (pel < 0 || spn < 0) return;
    const float R = 0.15f;  // metres from the body's middle line (her hips with the skirt, a hand's thickness)
    const float *a = J.W[pel] + 12, *b = J.W[spn] + 12;
    for (int s = 0; s < 2; s++) {
        if (sh[s] < 0 || fa[s] < 0 || hd[s] < 0) continue;
        for (int step = 0; step < 12; step++) {
            float *S = J.W[sh[s]] + 12, *F = J.W[fa[s]] + 12, *H = J.W[hd[s]] + 12, m[3];
            for (int c = 0; c < 3; c++) m[c] = (F[c] + H[c]) * 0.5f;
            if (seg_dist(H, a, b) >= R && seg_dist(m, a, b) >= R) break;
            // outward: from the body's line towards the shoulder, square to the arm
            float out[3], v[3], ax[3], l = 0;
            float mid[3]; for (int c = 0; c < 3; c++) mid[c] = (a[c] + b[c]) * 0.5f;
            for (int c = 0; c < 3; c++) { out[c] = S[c] - mid[c]; v[c] = H[c] - S[c]; }
            ax[0] = v[1] * out[2] - v[2] * out[1]; ax[1] = v[2] * out[0] - v[0] * out[2]; ax[2] = v[0] * out[1] - v[1] * out[0];
            for (int c = 0; c < 3; c++) l += ax[c] * ax[c];
            if (l < 1e-8f) break;
            l = sqrtf(l);
            for (int c = 0; c < 3; c++) ax[c] /= l;
            float ang = 3.f * 3.14159265f / 180.f, cs = cosf(ang), sn = sinf(ang), Q[9];  // Rodrigues, column vectors
            float x = ax[0], y = ax[1], z = ax[2], C = 1 - cs;
            Q[0] = cs + x * x * C;     Q[1] = x * y * C - z * sn; Q[2] = x * z * C + y * sn;
            Q[3] = y * x * C + z * sn; Q[4] = cs + y * y * C;     Q[5] = y * z * C - x * sn;
            Q[6] = z * x * C - y * sn; Q[7] = z * y * C + x * sn; Q[8] = cs + z * z * C;
            float p[3] = { S[0], S[1], S[2] };
            for (uint32_t i = 0; i < J.nb; i++) {  // the arm: the upper arm and every bone below it
                if (!J.b[i].animated) continue;
                int in = 0;
                for (int k = (int)i, n = 0; k >= 0 && n < 64; k = J.b[k].parent, n++) if (k == sh[s]) { in = 1; break; }
                if (!in) continue;
                float *W = J.W[i], o[16];
                for (int r = 0; r < 3; r++)  // the rows are the bone's axes (row vectors): turned like directions
                    for (int c = 0; c < 3; c++) o[r * 4 + c] = Q[c * 3] * W[r * 4] + Q[c * 3 + 1] * W[r * 4 + 1] + Q[c * 3 + 2] * W[r * 4 + 2];
                for (int c = 0; c < 3; c++) {
                    float d0 = W[12] - p[0], d1 = W[13] - p[1], d2 = W[14] - p[2];
                    o[12 + c] = p[c] + Q[c * 3] * d0 + Q[c * 3 + 1] * d1 + Q[c * 3 + 2] * d2;
                }
                for (int r = 0; r < 3; r++) W[r * 4 + 3] = 0, memcpy(W + r * 4, o + r * 4, 12);
                memcpy(W + 12, o + 12, 12);
            }
        }
    }
}
// The PSP figure's motions hold the head lower than Jun's own ones (waiting: 17 degrees down, the PS2's 7), and with
// her stern brows she looked grim from below. A head bent down is raised, the more the lower it is, by 10 degrees at
// most; looking level or up stays.
static void head_up(void) {
    int h = bone_named("Bip01Head");
    if (h < 0) return;
    const float *H = J.W[h], *R0 = J.R0[h];
    float f[3], p[3] = { H[12], H[13], H[14] };
    for (int c = 0; c < 3; c++) f[c] = R0[2] * H[c] + R0[6] * H[4 + c] + R0[10] * H[8 + c];  // where the face points (rest: +z)
    float down = asinf(fmaxf(-1, fminf(1, f[1]))) * 57.29578f;  // y down
    float x = f[2], z = -f[0], l = sqrtf(x * x + z * z);  // axis f x up, level: turns the face upwards
    if (down <= 0 || l < 0.2f) return;
    x /= l; z /= l;
    float ang = 10.f * fminf(down / 17.f, 1) / 57.29578f, cs = cosf(ang), sn = sinf(ang), C = 1 - cs;
    const float Q[9] = { cs + x * x * C, -z * sn, x * z * C,  z * sn, cs, -x * sn,  z * x * C, x * sn, cs + z * z * C };  // column vectors
    for (uint32_t i = 0; i < J.nb; i++) {  // the head and every bone below it
        if (!J.b[i].animated) continue;
        int in = 0;
        for (int k = (int)i, n = 0; k >= 0 && n < 64; k = J.b[k].parent, n++) if (k == h) { in = 1; break; }
        if (!in) continue;
        float *W = J.W[i];
        for (int r = 0; r < 4; r++) {
            float v[3] = { W[r * 4], W[r * 4 + 1], W[r * 4 + 2] };
            if (r == 3) for (int c = 0; c < 3; c++) v[c] -= p[c];
            for (int c = 0; c < 3; c++) W[r * 4 + c] = Q[c * 3] * v[0] + Q[c * 3 + 1] * v[1] + Q[c * 3 + 2] * v[2] + (r == 3 ? p[c] : 0);
        }
    }
}
static int pose_psp(int pl, const PlayerAnim *pa) {
    if (pl < 0 || pl > 3) return 0;
    if (g_skel.n < 10 && !find_skeleton()) return 0;
    PspRig *R = &g_rig[pl], *K = &g_skel;
    if (R->sk != K->sk) { memset(R, 0, sizeof(*R)); R->sk = K->sk; }
    rig_motion(R, 0, pa->data[0]);
    rig_motion(R, 1, pa->data[1]);
    float G0[PSPB][16], G[PSPB][16];
    int done[PSPB] = { 0 }, left = K->n, any = 0;
    for (int pass = 0; pass < 16 && left; pass++)
        for (int j = 0; j < K->n; j++) {
            int p = K->parent[j];
            if (done[j] || (p >= 0 && !done[p])) continue;
            float L0[16], L[16], q[4];
            memcpy(L0, K->rest[j], sizeof(L0));
            if (rig_quat(R, 0, j, pa->time[0] / 30.f, q) || rig_quat(R, 1, j, pa->time[1] / 30.f, q)) { qmat(q, L0 + 12, L); any = 1; }
            else memcpy(L, L0, sizeof(L));
            if (p >= 0) { mul4(L0, G0[p], G0[j]); mul4(L, G[p], G[j]); }
            else { memcpy(G0[j], L0, sizeof(L0)); memcpy(G[j], L, sizeof(L)); }
            done[j] = 1; left--;
        }
    if (!any) return 0;
    static const float S[3] = { -1, -1, 1 };  // PSP -> PS2 axes
    for (uint32_t i = 0; i < J.nb; i++) {
        const Bone *b = &J.b[i];
        if (!b->animated) continue;
        int j = i < 256 ? K->of[i] : -1;
        float *m = J.W[i];
        if (j >= 0 && done[j]) {
            float D[9];  // rotation since the rest pose, in model space: G0^-1 G (row vectors), then PS2 axes
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 3; c++)
                    D[r * 3 + c] = S[r] * S[c] * (G0[j][r] * G[j][c] + G0[j][4 + r] * G[j][4 + c] + G0[j][8 + r] * G[j][8 + c]);
            for (int r = 0; r < 3; r++) {
                for (int c = 0; c < 3; c++)
                    m[r * 4 + c] = J.R0[i][r * 4] * D[c] + J.R0[i][r * 4 + 1] * D[3 + c] + J.R0[i][r * 4 + 2] * D[6 + c];
                m[r * 4 + 3] = 0;
            }
            if (b->parent >= 0) {
                const float *P = J.W[b->parent];
                for (int c = 0; c < 3; c++) m[12 + c] = b->bt[0] * P[c] + b->bt[1] * P[4 + c] + b->bt[2] * P[8 + c] + P[12 + c];
            } else for (int c = 0; c < 3; c++) m[12 + c] = J.R0[i][12 + c];
            m[15] = 1;
        } else if (b->parent >= 0) mul4(b->m, J.W[b->parent], m);
        else memcpy(m, J.R0[i], sizeof(float) * 16);
    }
    // feet on the ground (y down, the rest pose's toes at 0): the PS2 legs are longer than the PSP ones
    // lying (a dive): the body itself rests on the ground, so torso, head and limbs keep their thickness above it
    float low = -1e9f;
    for (int k = 0; k < J.ntoe; k++) if (J.W[J.toe[k]][13] > low) low = J.W[J.toe[k]][13];
    for (int k = 0; k < J.nbody; k++) if (J.W[J.body[k]][13] + J.rad[k] > low) low = J.W[J.body[k]][13] + J.rad[k];
    // motion data being swapped while it is read gives a broken pose: then the PS2 animation this frame
    for (uint32_t i = 0; i < J.nb; i++)
        for (int c = 0; c < 16; c++) if (!isfinite(J.W[i][c]) || fabsf(J.W[i][c]) > 10.f) return 0;
    if (!(low > -3.f && low < 3.f)) return 0;
    if (J.ntoe)
        for (uint32_t i = 0; i < J.nb; i++) if (J.b[i].animated) J.W[i][13] -= low;
    if (g_scene) arms_clear();
    head_up();
    for (uint32_t i = 0; i < J.nb; i++) {
        const Bone *b = &J.b[i];
        if (b->animated) continue;
        if (b->attach >= 0) mul4(b->m, J.W[b->attach], J.W[i]); else memcpy(J.W[i], b->m, sizeof(b->m));
    }
    return 1;
}

// Who won the last point, from the game's score: object at [0x08B48F04] (found through the score board 0x089039B0 and
// 0x088EEA4C), per team (player +324) points +208, games +196, sets +184 (the word before each: how many are needed). Once per frame.
static int g_pt_team = -1;
static uint32_t g_pt_flip;
static void score_watch(void) {
    static uint32_t obj;
    static int32_t last[3][2];
    static const int off[3] = { 208, 196, 184 };
    uint32_t s = RD32(0x08B48F04u);
    if (!guest_ok(s) || !guest_ok(s + 255)) { obj = 0; return; }
    int32_t v[3][2];
    int team = -1;
    for (int k = 0; k < 3; k++) for (int i = 0; i < 2; i++) {
        v[k][i] = (int32_t)RD32(s + off[k] + 4 * i);
        if (v[k][i] < 0 || v[k][i] > 200) { obj = 0; return; }  // not a match's
    }
    if (s == obj && memcmp(v, last, sizeof(v))) {
        for (int k = 2; k >= 0 && team < 0; k--)  // a set or game won first: the points go back to 0 then
            for (int i = 0; i < 2; i++) if (v[k][i] == last[k][i] + 1 && v[k][!i] <= last[k][!i]) team = i;
        // advantage lost: one side's points go down by one
        for (int i = 0; i < 2 && team < 0; i++) if (v[0][i] == last[0][i] - 1 && v[0][!i] == last[0][!i] && v[0][i] >= 3) team = !i;
        if (team >= 0) { g_pt_team = team; g_pt_flip = g_flips; }
    }
    obj = s;
    memcpy(last, v, sizeof(v));
}

// Her face after a point. The number of the walk back (re_co01..10) does not say who won the point, so she looked
// sad after points her side had won. The reactions do: a player who cheers (re_gu) won it, one who is annoyed
// (re_di) lost it; sides by player number, even against odd. Often nobody reacts: the score says it (score_watch). Then the PS2's own expression track of the winner's or
// loser's walk back plays; nobody reacting: a neutral face. A winner smiles (g_after) until the next rally,
// and in the scenes after a match she has won.
// The scenes after a match she has won: her own PS2 cheer instead of Amorette's motion,
// from the start again with each new motion of the scene; seconds since then in *t (not limited to its length).
static int g_match_won[4];  // her reaction to the last point of a match (re_gu_set / re_di_set) was a winner's
static const Anim *won_cheer(int pl, const PlayerAnim *pa, float *t) {
    static struct { uint32_t data, from, last; } S[4];
    if (!g_scene || pl < 0 || pl > 3 || !g_match_won[pl]) return NULL;
    const Anim *C = NULL;  // the cheer after a point (re_pcNN_gu): a racket swing, ends with her fist up beside her
    for (uint32_t i = 0; i < J.nanim && !C; i++) {  // (re_pc02_gu_set and pc02_pose end with a hand before her face for this camera)
        size_t n = strlen(J.an[i].name);
        if (!strncmp(J.an[i].name, "re_pc", 5) && n > 3 && !strcmp(J.an[i].name + n - 3, "_gu")) C = &J.an[i];
    }
    if (!C) return NULL;
    int again = S[pl].data != pa->data[0] && (g_flips - S[pl].from) / 60.f > C->dur;  // not in the middle of it
    if (S[pl].data != pa->data[0] && !again) S[pl].data = pa->data[0];
    if (again || g_flips - S[pl].last > 30) {
        S[pl].data = pa->data[0]; S[pl].from = g_flips;
    }
    S[pl].last = g_flips;
    *t = (g_flips - S[pl].from) / 60.f;
    return C;
}
static const Anim *point_face(int pl, const PlayerAnim *pa, const Anim *A, float *t) {
    static int won[4];  // 1 won, -1 lost, 0 not known (yet)
    const Anim *lose = NULL;
    const char *m = psp_motion_name(pa->mot[0]);
    g_after = 0;
    if (pl < 0 || pl > 3) return A;
    if (g_scene) {  // the motion numbers there are another table's
        float tc;
        const Anim *C = won_cheer(pl, pa, &tc);
        if (C) { *t = tc; g_after = tc > C->dur; return C; }  // that cheer's own track, once
        return A;
    }
    if (!strncmp(m, "A_sh", 4)) g_match_won[pl] = 0;
    if (!strstr(m, "re_pc")) { won[pl] = 0; return A; }
    if (strstr(m, "_gu_set")) g_match_won[pl] = 1;
    for (uint32_t i = 0; i < J.nanim; i++) {  // looked up each time: a costume change loads them anew
        if (strstr(J.an[i].name, "_di_set")) lose = &J.an[i];
    }
    uint32_t me = RD32(player_obj(pl) + 328);
    for (int i = 0; i < 4 && !won[pl]; i++) {
        uint32_t o = player_obj(i);
        PlayerAnim qa;
        if (!o || !player_anim(o, &qa)) continue;
        const char *q = psp_motion_name(qa.mot[0]);
        int r = !strstr(q, "re_pc") ? 0 : strstr(q, "_gu") ? 1 : strstr(q, "_di") ? -1 : 0;
        if (r) {
            won[pl] = (RD32(o + 328) ^ me) & 1 ? -r : r;
        }
    }
    if (g_pt_team >= 0 && g_flips - g_pt_flip < 900) {  // this point's: it counts 1 s before the reactions, 5 s when a game is won
        int w = (int)RD32(player_obj(pl) + 324) == g_pt_team ? 1 : -1;
        won[pl] = w;
    }
    if (won[pl] > 0) {
        // walking back: her smile; the track of re_pc02_gu_set belongs to its cheer (bared teeth, angry eyes)
        g_after = !strstr(m, "_gu") || strstr(m, "_set");
        return A;
    }
    if (strstr(m, "_co")) {
        *t = pa->time[0] / 30.f;
        return won[pl] < 0 ? lose : NULL;  // NULL: the standing one's (face_set)
    }
    return A;
}

// Her racket in the scenes after a match. Where Amorette lets go of hers (the lost match: she holds it by its head,
// then throws it down) or holds it the other way round, Jun's own racket takes the PSP racket's place and turn instead
// of staying in her hand (two rackets were seen). Held the normal way it stays in her hand as before.
static struct {
    uint32_t drawn;          // flip her body was drawn (+1), with hand / dir below
    float hand[3], dir[3];   // her racket's handle end and long axis in the world
    int own;                 // her own cheer in a won scene: her racket stays in her hand wherever the PSP one is
    int on, off_hand;        // the racket follows the PSP one; it has left the hand
    uint32_t body;           // flip (+1) her body was drawn without a racket
    uint32_t done, seen;     // flip (+1) the loose racket was drawn; the PSP racket was last seen
    float grip, d[3];        // where along the PSP racket the hand is (m), her hand against that place
} g_rk[4];
static int g_no_racket;    // without her racket (also in the story mode's clubs: nobody carries one there)
static int g_only_racket;  // just the racket, in the PSP racket's own space
static void render_mesh(void);
static void draw(int pl, const PlayerAnim *pa) {
    float tU, tL;
    const Anim *AU = layer_anim(pa, 0, &tU), *AL = layer_anim(pa, 1, &tL);
    const Anim *AL0 = AL;
    AL = walk_legs(pl, pa, AL, &tL);
    int moving = AL != AL0;              // the game moves her while the motion stands (walk back)
    if (AU->walk) { AL = AU; tL = tU; }  // the PS2 walk back: whole body, its own steps
    // her own PS2 reactions after a point (re_gu / re_di) while she stands; walking back and everything
    // else: the PSP motion on her skeleton (pose_psp), so the steps match the way the game moves her
    // only the point's winner (re_gu): on the PS2 the loser just walks back or is off screen while the winner
    // is in close-up, so the loser (re_di) takes the PSP motion
    int own = !strncmp(AU->name, "re_", 3) && strstr(AU->name, "_gu") && !AU->walk && !moving;
    // her own PS2 shots and serve (sh_*), legs from the PSP's lower layer as before; not the fall (sh_*_k01,
    // a guess for the PSP dive): that stays the PSP motion, which lies on the ground right
    if (!strncmp(AU->name, "sh_", 3) && !strstr(AU->name, "_k0")) own = 1;
    if (g_scene) own = 0;
    float tC;
    const Anim *AC = won_cheer(pl, pa, &tC);
    if (pl >= 0 && pl < 4) g_rk[pl].own = AC != NULL;
    if (AC) { if (tC > AC->dur) tC = AC->dur; pose(AC, tC, AC, tC); }
    else if (own || !pose_psp(pl, pa)) {
        if (g_scene) { log_msg("ps2char: scene motion not readable"); g_scene = 0; }
        pose(AU, tU, AL, tL);
    }
    // left palm in the game's world (for the ball before the serve): between hand and middle finger
    if (J.lhand >= 0) {
        float p[3];
        for (int c = 0; c < 3; c++) {
            float v = J.lfinger >= 0 ? (J.W[J.lhand][12 + c] + J.W[J.lfinger][12 + c]) * 0.5f : J.W[J.lhand][12 + c];
            p[c] = v * J.axis[c];
        }
        const float *w = g_ge.world;
        for (int c = 0; c < 3; c++) g_hand[pl][c] = p[0] * w[c] + p[1] * w[3 + c] + p[2] * w[6 + c] + w[9 + c];
        g_hand_frame[pl] = g_flips;
    }
    float tF = tU;
    const Anim *AF = point_face(pl, pa, AU, &tF);
    face_set(pl, AF, tF);
    skin();
    int rb = bone_named("Racket"), loose = 0;
    if (pl >= 0 && pl < 4 && rb >= 0) {
        const float *W = J.W[rb], *w = g_ge.world;
        float l = 0;
        for (int c = 0; c < 3; c++) {
            g_rk[pl].hand[c] = W[12] * J.axis[0] * w[c] + W[13] * J.axis[1] * w[3 + c] + W[14] * J.axis[2] * w[6 + c] + w[9 + c];
            g_rk[pl].dir[c] = W[4] * J.axis[0] * w[c] + W[5] * J.axis[1] * w[3 + c] + W[6] * J.axis[2] * w[6 + c];
            l += g_rk[pl].dir[c] * g_rk[pl].dir[c];
        }
        for (int c = 0; c < 3 && l > 0; c++) g_rk[pl].dir[c] /= sqrtf(l);
        g_rk[pl].drawn = g_flips + 1;
        // another scene without a PSP racket: hers is in her hand again
        if (!g_scene || g_flips - g_rk[pl].seen > 60 || g_rk[pl].own) g_rk[pl].on = 0;
        loose = g_rk[pl].on;
        if (loose) g_rk[pl].body = g_flips + 1;
    }
    g_no_racket = loose;
    render_mesh();
    g_no_racket = 0;
}

// the skinned mesh (J.P, J.N) with the game's current world matrix, lights and view
static void render_mesh(void) {
    uint32_t rb = 0xFFFFFFFFu;
    if (g_no_racket || g_only_racket) for (uint32_t i = 0; i < J.nb; i++) if (!strcmp(J.b[i].name, "Racket")) rb = i;
    uint32_t saved[NSAVED];
    for (int i = 0; i < NSAVED; i++) saved[i] = g_ge.regs[SAVED[i]];
    uint32_t *R = g_ge.regs;
    R[GE_VTYPE] = VTYPE; R[GE_BASE] = (VB_BASE >> 8) & 0x0F0000;
    R[GE_TEXFORMAT] = 3; R[GE_TEXMODE] = 0; R[GE_TEXFUNC] = 0x100; R[GE_TEXFILTER] = 0x101; R[GE_TEXWRAP] = 0;
    R[GE_TEXLEVEL] = 0; R[GE_TEXMAPMODE] = 0;
    R[GE_TEXSCALEU] = R[GE_TEXSCALEV] = f24(1.f); R[GE_TEXOFFSETU] = R[GE_TEXOFFSETV] = 0;
    R[GE_ALPHABLENDENABLE] = 0; R[GE_CULLFACEENABLE] = 0;
    uint32_t vb = VB_BASE;
    for (uint32_t m = 0; m < J.nmat; m++) {
        uint32_t start = vb, n = 0;
        const Mat *mt = &J.mat[m];
        int tex = mt->tex >= 0 && (uint32_t)mt->tex < J.ntex ? mt->tex : -1;
        uint32_t col = 0xFFFFFFFFu;
        if (tex < 0) col = 0xFF000000u | (uint32_t)(mt->col[0] * 255) | (uint32_t)(mt->col[1] * 255) << 8 | (uint32_t)(mt->col[2] * 255) << 16;
        for (uint32_t t = 0; t < J.nt; t++) {
            if (J.t[t].mat != m) continue;
            if ((g_no_racket || g_only_racket) && (J.e[J.v[J.t[t].a].first].bone == rb) == g_no_racket) continue;
            const uint32_t idx[3] = { J.t[t].a, J.t[t].b, J.t[t].c };
            for (int k = 0; k < 3; k++) {
                const Vert *v = &J.v[idx[k]];
                uint8_t *o = ADDR(vb);
                memcpy(o, &v->u, 4); memcpy(o + 4, &v->v, 4); memcpy(o + 8, &col, 4);
                if (g_only_racket) {  // PS2 racket: handle end at 0, long axis y, metres; PSP: long axis z, centimetres
                    const Ent *e = &J.e[v->first];
                    float q[6] = { e->n[0], -e->n[2], e->n[1], e->p[0] * 100.f, -e->p[2] * 100.f, e->p[1] * 100.f };
                    memcpy(o + 12, q, 24);
                } else { memcpy(o + 12, J.N[idx[k]], 12); memcpy(o + 24, J.P[idx[k]], 12); }
                vb += VSIZE;
            }
            n += 3;
        }
        if (!n) continue;
        if (tex >= 0) {
            const Tex *T = &J.tex[tex];
            R[GE_TEXTUREMAPENABLE] = 1;
            R[GE_TEXADDR0] = T->addr & 0xFFFFF0;
            R[GE_TEXBUFWIDTH0] = ((T->addr >> 8) & 0x0F0000) | T->w;
            R[GE_TEXSIZE0] = (uint32_t)(log2i(T->w) | log2i(T->h) << 8);
        } else R[GE_TEXTUREMAPENABLE] = 0;
        R[GE_ALPHATESTENABLE] = mt->cut ? 1 : 0;
        R[GE_ALPHATEST] = 6 | (0x80 << 8) | (0xFF << 16);
        R[GE_VADDR] = start & 0xFFFFFF;
        for (uint32_t done = 0; done < n;) {  // the renderer takes at most 65535 vertices per primitive
            uint32_t c = n - done > 65535 / 3 * 3 ? 65535 / 3 * 3 : n - done;
            render_prim(3u << 16 | c);
            done += c;
        }
    }
    for (int i = 0; i < NSAVED; i++) g_ge.regs[SAVED[i]] = saved[i];
}

// called for every GE primitive: 1 = handled here (skip it)
//
// The PSP player is a skinned body plus unskinned parts (hair/head pieces, face, racket, their second
// alpha pass), each with its own world matrix near the player and above the ground. Their textures are
// mostly in VRAM, but a face part had one in main RAM (GE dumps), like the ball, which is just as close
// during the serve. So the textures of things seen flying far from every player (the ball, also the
// umpire etc.) are remembered and those are never skipped. Shadows and the player markers lie on the
// ground (world y about 0, y is down).
static uint32_t g_free_tex[128];
static unsigned g_nfree;

// textures of parts once taken as hers (her PSP figure's hair, face): never free, even when a scene shows them far
// from every player before her body there (Amorette's hair stayed on Jun after the results)
static uint32_t g_own_tex[64];
static unsigned g_nown;
// An unskinned part's vertices: the box of their positions in the part's own space (lo, hi). 0: not readable
static int part_box(uint32_t data, float *lo, float *hi) {
    uint32_t vt = g_ge.regs[GE_VTYPE], n = data & 0xFFFF;
    if ((vt >> 11) & 3 || !n) return 0;  // indexed: not used for these parts
    static const int CS[8] = { 0, 0, 0, 0, 2, 2, 2, 4 };
    static const int SZ[4] = { 0, 1, 2, 4 };
    int al = 1, o = 0, ts = SZ[vt & 3], cs = CS[(vt >> 2) & 7], ns = SZ[(vt >> 5) & 3], ps = SZ[(vt >> 7) & 3];
    if (!ps) return 0;
#define PART_FIELD(sz, cnt) do { if (sz) { o = (o + (sz) - 1) & -(sz); o += (sz) * (cnt); if ((sz) > al) al = (sz); } } while (0)
    PART_FIELD(ts, 2); PART_FIELD(cs, 1); PART_FIELD(ns, 3);
    int po = (o + ps - 1) & -ps;
    o = po; PART_FIELD(ps, 3);
#undef PART_FIELD
    int st = (o + al - 1) & -al;
    uint32_t a = ((g_ge.regs[GE_BASE] << 8 & 0x0F000000) | (g_ge.regs[GE_VADDR] & 0xFFFFFF)) + po;
    if (!guest_ok(a) || !guest_ok(a + st * n)) return 0;
    for (int c = 0; c < 3; c++) { lo[c] = 1e9f; hi[c] = -1e9f; }
    for (uint32_t i = 0; i < n; i++, a += st)
        for (int c = 0; c < 3; c++) {
            float v;
            if (ps == 4) v = rdf(a + 4 * c);
            else if (ps == 2) { int16_t s; memcpy(&s, ADDR(a + 2 * c), 2); v = s / 32768.f; }
            else v = (int8_t)*ADDR(a + c) / 128.f;
            if (v < lo[c]) lo[c] = v;
            if (v > hi[c]) hi[c] = v;
        }
    return 1;
}

static int is_own_tex(uint32_t tex) {
    for (unsigned k = 0; k < 64 && k < g_nown; k++) if (g_own_tex[k] == tex) return 1;
    return 0;
}
static uint32_t g_ball_tex[8];  // the ball (seen in her hand): free before everything (it vanished in her toss)
static unsigned g_nball;
static int is_ball(uint32_t tex) {
    for (unsigned k = 0; k < 8 && k < g_nball; k++) if (g_ball_tex[k] == tex) return 1;
    return 0;
}
static int is_free(uint32_t tex) {
    if (is_ball(tex)) return 1;
    if (is_own_tex(tex)) return 0;
    for (unsigned k = 0; k < 128 && k < g_nfree; k++) if (g_free_tex[k] == tex) return 1;
    return 0;
}

// Before the serve (PSP motion sh_serve_aw*) the game keeps the ball where the PSP player's hand is,
// which is in the air next to the PS2 pose. The ball (texture in main RAM, below head height, close to
// the server's left palm) is drawn in her palm instead; shadows (texture in VRAM) stay where they are.
static int ball_in_hand(uint32_t tex, uint32_t data) {
    if ((tex & 0x0F000000) == 0x04000000) return 0;
    float y = g_ge.world[10];
    if (y < -1.6f || y > -0.2f) return 0;  // not the shadows and markers on the ground
    for (int i = 0; i < 4; i++) {
        if (!is_ps2(i) || g_flips - g_hand_frame[i] > 2) continue;
        uint32_t obj = player_obj(i);
        PlayerAnim pa;
        if (!obj || !player_anim(obj, &pa) || !strstr(psp_motion_name(pa.mot[0]), "serve_aw")) continue;
        if (fabsf(g_ge.world[9] - g_hand[i][0]) > 0.8f || fabsf(g_ge.world[11] - g_hand[i][2]) > 0.8f) continue;
        // the ball is held at hip height, like her hand (log: ball -0.50, hand -0.55..-0.66); a face part
        // of the PSP player has its texture in main RAM too but sits at head height (-1.23), shadows at 0
        if (fabsf(y - g_hand[i][1]) > 0.3f && !is_free(tex)) continue;
        if (!is_free(tex)) g_free_tex[g_nfree++ & 127] = tex;  // the ball: also drawn during the toss
        if (!is_ball(tex)) g_ball_tex[g_nball++ & 7] = tex;
        float keep[3] = { g_ge.world[9], g_ge.world[10], g_ge.world[11] };
        for (int c = 0; c < 3; c++) g_ge.world[9 + c] = g_hand[i][c];
        render_prim(data);
        for (int c = 0; c < 3; c++) g_ge.world[9 + c] = keep[c];
        return 1;
    }
    return 0;
}

// ---------------------------------------------------------------- character select: the PS2 page
// L2 / R2 (keyboard: Page Up / Page Down) switch the character grid between the PSP roster and the PS2
// one (just Jun for now). Jun takes Amorette's place in the game: on the PS2 page the cursor is moved to
// Amorette's slot and held there, and what the select draws is changed:
//  - the grid (2D sprites, 35 pixels a slot, found with GE dumps): the first slot shows Jun's PS2
//    avatar, the other portraits are left out, cursor frame and hand are moved to the first slot
//  - the figure (the only 3D on that screen: a skinned body with world = identity plus a few parts) is
//    replaced by Jun in her standing animation.
// Confirming a choice on the PS2 page makes that player Jun in the match (J.players, by player number).
// Select object (a0 of the select function, versus.c): +112 state (4 = characters), +0x4F4 column,
// +0x4F8 row, +0x184 / +0x18C frames left of a cursor move.
#define SEL_STATE 112
#define SEL_COL   0x4F4
#define SEL_ROW   0x4F8
#define SEL_MOVX  0x184
#define SEL_MOVY  0x18C
#define AMO_COL   1        // Amorette's slot
#define AMO_ROW   1
#define SLOT      35.f
uint64_t kernel_time_us(void);
extern void (*g_vtx_hook)(void *v, int n);
typedef struct { float x, y, z, w, u, v, r, g, b, a, fog, rm[10]; } PVtx;  // render.c's Vtx
static int g_sel_page;        // 0 PSP roster, 1 PS2 roster
static int g_sel_done;        // the choice on the PS2 page was confirmed (the cheer plays, state 7)
static int g_sel_jun;         // Jun was chosen in this select already (doubles: her place, Amorette's, is taken then)
static uint32_t g_sel_obj, g_cheer_from;
static uint64_t g_sel_us;     // last frame of the character select
static uint64_t g_match_us;   // last player update of a match
static int g_ov;              // after the select until the match: the overview shows the chosen figures
static uint32_t g_ov_cheer;   // the overview confirmed (X): her cheer plays, as the PSP figures' animations do
static uint32_t g_menu_drawn;
static float g_fig_x[2], g_fig_xn[2];  // overview: the figures' places (smallest x = player 1), last / this frame
static uint32_t g_fig_frame;

static int g_left;
static int sel_on(void) { return J.ok && g_sel_obj && kernel_time_us() - g_sel_us < 200000; }
static int sel_state(void) { return (int)RD32(g_sel_obj + SEL_STATE); }

static uint64_t g_club_us;   // Jun was last seen walking in a club of the story mode (0: not since the hub)
// versus.c: the select function runs (every frame)
void ps2sel_select(uint32_t obj) {
    uint64_t now = kernel_time_us();
    if (now - g_sel_us > 1500000) { void players_reset(void); g_sel_jun = g_sel_done = 0; players_reset(); }  // g_sel_done: left from the last match
    if (now - g_sel_us > 1500000 && g_sel_page) { g_sel_page = 0; log_msg("ps2sel: PSP page (select opened again)"); }
    // from a club where she is the own figure: her page at once, the panel is built with her name and loyalty
    if (now - g_sel_us > 1500000 && g_club_us && now - g_club_us < 15000000) { g_sel_page = 1; log_msg("ps2sel: PS2 page (Jun is the story's character)"); }
    g_sel_obj = obj;
    g_sel_us = now;
    g_ov = 0;  // the overview comes after the select
    g_left = 0;
    int st = sel_state();
    if (st == 4 && g_sel_done) { g_sel_done = 0; g_sel_page = 0; }  // the next player's turn (two players)
    if (st == 7 && g_sel_page && !g_cheer_from) g_cheer_from = g_flips + 1;
    if (st != 7) g_cheer_from = 0;
}
// versus.c: a match runs
void ps2sel_match(void) { g_match_us = kernel_time_us(); g_ov = 0; g_left = 0; }
// versus.c: the overview builds its panels (once); it lasts until the select or a match comes, or free play is left
void ps2sel_overview(int on) {
    if (on && !g_ov) { log_msg("ps2sel: overview"); g_ov_cheer = 0; }
    g_ov = on;
}

// Is the character in Amorette's slot Jun right now (her loyalty, name and pictures)? In the select on the PS2 page,
// then from the choice to the results; not in the hub's menus afterwards (g_left)
void ps2sel_hub(void) { g_club_us = 0; if (!g_left) { g_left = 1; if (J.players) log_msg("ps2sel: back in the hub"); } }
static int jun_here(void) { return sel_on() ? g_sel_page || g_sel_done : J.players && !g_left; }
// a player with the real Amorette too (match setup: 288 bytes per player, the character at +24)
static int amorette_too(void) {
    if (sel_on() || !J.players) return 0;
    int np = RD8(0x08B520F0u) ? 4 : 2;  // doubles or singles: the other entries are left from an earlier match
    for (int n = 0; n < np; n++) if (!(J.players >> n & 1) && RD16(0x08B51B70u + 288 * n + 24) == 5) return 1;
    return 0;
}

// Her own loyalty: the profile (the game keeps the whole save loaded, pointer at PROFILE) has 56 bytes per character
// from +132, the loyalty points at +4 of them (float; nine levels, 1176 is the most). While Jun is there hers stand
// in Amorette's record (from PS2JUN.BIN in the save folder) and Amorette's are kept aside; they go back when Jun is
// left, and into every save the game writes. The save has no checksum (the bytes at its start are a profile id)
#define PROFILE     0x08B51968u
#define PROFILE_LEN 620992u
#define LOY_OFF     (132 + 5 * 56 + 4)
#define LOY_MAX     1176.f
static char g_jun_file[300];
static float g_loy_amo, g_loy_jun;
static int g_loy_in, g_loy_read;
static int g_pend = -1;      // Amorette's place was chosen outside free play: 1 as Jun, 0 as herself (not yet in g_story_jun)
static uint8_t g_story_jun;  // the story mode's character is Jun (the game's save only knows Amorette's number)
static uint32_t g_loy_wait;  // the game is copying a loaded save to the profile: no swap until then
static void wrf(uint32_t a, float f) { FReg r; r.f = f; WR32(a, r.u); }
static uint32_t profile(void) {
    uint32_t p = RD32(PROFILE);
    return p >= 0x08800000u && guest_ok(p) && guest_ok(p + PROFILE_LEN - 1) ? p : 0;
}
static void loy_file(const char *dir) {
    char f[300];
    snprintf(f, sizeof(f), "%s/PS2JUN.BIN", dir);
    if (strcmp(f, g_jun_file)) { memcpy(g_jun_file, f, sizeof(f)); g_loy_read = 0; }
}
static void loy_write(void) {
    FILE *f = fopen(g_jun_file, "wb");
    if (f) { fwrite("JLOY", 1, 4, f); fwrite(&g_loy_jun, 1, 4, f); fwrite(&g_story_jun, 1, 1, f); fclose(f); }
}
static void loy_read(void) {
    if (g_loy_read) return;
    char h[4];
    float v = 0;
    g_loy_read = 1;
    g_story_jun = 0;
    FILE *f = fopen(g_jun_file, "rb");
    if (f) {
        if (fread(h, 1, 4, f) != 4 || memcmp(h, "JLOY", 4) || fread(&v, 1, 4, f) != 4 || !(v >= 0 && v <= LOY_MAX)) v = 0;
        else if (fread(&g_story_jun, 1, 1, f) != 1) g_story_jun = 0;
        fclose(f);
    }
    g_loy_jun = v;
}
static void loy_set(int in) {
    uint32_t p = profile();
    if (in == g_loy_in || !p || !g_jun_file[0]) return;
    if (in) {
        loy_read();
        g_loy_amo = rdf(p + LOY_OFF);
        wrf(p + LOY_OFF, g_loy_jun);
    } else {
        g_loy_jun = rdf(p + LOY_OFF);
        wrf(p + LOY_OFF, g_loy_amo);
        loy_write();
    }
    g_loy_in = in;
    log_msg("ps2sel: loyalty is %s now (Jun %.1f, Amorette %.1f)", in ? "Jun's" : "Amorette's", g_loy_jun, g_loy_amo);
}
static void loy_update(void) {  // every frame
    if ((int32_t)(g_flips - g_loy_wait) < 0) return;
    loy_set(jun_here());
    uint32_t p = g_loy_in ? profile() : 0;
    float v = p ? rdf(p + LOY_OFF) : 0;
    if (p && v != g_loy_jun) {
        log_msg("ps2sel: Jun's loyalty %.1f -> %.1f", g_loy_jun, v);
        g_loy_jun = v;
        loy_write();
    }
}
// savedata.c: the game loaded its save (dir: its folder). It copies the data to the profile afterwards
void ps2char_saveload(uint32_t buf, uint32_t size, const char *dir) {
    (void)buf;
    if (size != PROFILE_LEN) return;
    loy_set(0);
    loy_file(dir);
    g_loy_wait = g_flips + 180;
}
// savedata.c: the game writes its save (buf): Amorette's own loyalty goes there
void ps2char_save(uint32_t buf, uint32_t size, const char *dir) {
    uint32_t p = profile();
    if (size != PROFILE_LEN || !p || !guest_ok(buf) || !guest_ok(buf + size - 1)) return;
    if (memcmp(ADDR(buf + 4), ADDR(p + 4), 16)) return;  // another profile's data
    loy_file(dir);
    if (g_pend >= 0 && RD16(buf + 4276) == 5) {  // the story's character (profile + 128 + 4148): Jun or Amorette
        loy_read();
        if (g_story_jun != g_pend) { g_story_jun = (uint8_t)g_pend; loy_write(); }
        g_pend = -1;
    }
    if (!g_loy_in) return;
    if (buf == p) { loy_set(0); return; }  // (written from the profile itself; the next frame puts Jun's back)
    wrf(buf + LOY_OFF, g_loy_amo);
    log_msg("ps2sel: saved with Amorette's loyalty %.1f, Jun's %.1f kept", g_loy_amo, g_loy_jun);
}

// Her pictures in place of Amorette's (ps2/jun_pics.bin, tools/ps2/jun_pics.py): the one on the loyalty screen, her
// face in the icon sheets, her name in the versus font. The game's texture is known by its size and its pixels' FNV-1a
typedef struct { uint32_t tw, th, fmt, hash; int32_t u, v, w, h, costume; uint32_t pw, ph; } PicH;
typedef struct { PicH h; uint32_t addr; } Pic;
#define PIC_BASE 0x0B790000u  // below ICON2_BASE
#define PIC_END  0x0B7DFFF0u  // 16 bytes behind it: "Amorette" (ps2sel_ov_text)
#define NAME_BASE 0x0B788000u  // the select's names with hers (name_sheet), 32 KB below PIC_BASE
static Pic g_pic[16];
static int g_npic, g_pic_costume = -2;
static void pics_load(void) {
    if (g_pic_costume == g_costume) return;
    g_pic_costume = g_costume;
    g_npic = 0;
    char p[600];
    snprintf(p, sizeof(p), "%s/jun_pics.bin", g_jdir);
    FILE *f = fopen(p, "rb");
    if (!f) { log_msg("ps2sel: no %s", p); return; }
    char m[4];
    uint32_t n = 0, at = PIC_BASE;
    if (fread(m, 1, 4, f) == 4 && !memcmp(m, "JPIC", 4) && fread(&n, 4, 1, f) == 1)
        for (uint32_t i = 0; i < n && g_npic < 16; i++) {
            Pic *q = &g_pic[g_npic];
            if (fread(&q->h, sizeof(PicH), 1, f) != 1 || !q->h.pw || !q->h.ph || q->h.pw > 256 || q->h.ph > 256) break;
            uint32_t sz = q->h.pw * q->h.ph * 4;
            if ((q->h.costume >= 0 && q->h.costume != (g_costume < 0 ? 0 : g_costume)) || at + sz > PIC_END) { fseek(f, (long)sz, SEEK_CUR); continue; }
            if (fread(ADDR(at), 1, sz, f) != sz) break;
            q->addr = at;
            at += sz;
            g_npic++;
        }
    fclose(f);
    log_msg("ps2sel: %d pictures of Jun's", g_npic);
}
// Her name: the game's lists of names (loaded text: the overview's "...Colin\0Amorette\0Toshi...", another
// one for the select's panel) get "Jun" in place of every "Amorette" standing alone, while Jun is shown
// (PS2 page) or chosen; the real Amorette's panel in the overview gets her name back (ps2sel_ov_text)
static uint32_t g_name_at[8];
static int g_nname;
static void name_update(void) {
    static uint32_t next;
    for (int i = 0; i < g_nname; i++)
        if (RD8(g_name_at[i] - 1) || (memcmp(ADDR(g_name_at[i]), "Amorette", 9) && memcmp(ADDR(g_name_at[i]), "Jun\0ette", 9))) {
            g_nname = 0;  // the text was unloaded: look again
            break;
        }
    if (!g_nname) {
        if (g_flips < next) return;
        next = g_flips + 120;
        for (uint32_t a = 0x08800001u; a < 0x09FF0000u - 9 && g_nname < 8; a++)
            if (RD8(a) == 'A' && !RD8(a - 1) && !memcmp(ADDR(a), "Amorette", 9)) g_name_at[g_nname++] = a;
        if (!g_nname) return;
        log_msg("ps2sel: %d name lists", g_nname);
    }
    // in the match player 1 goes by the profile's name: if only that one is Jun, a player with her character is
    // the real Amorette and keeps her name
    int jun = jun_here() && (g_ov || J.players != 1 || !amorette_too());
    static int was = -1;
    if (was != jun) { was = jun; log_msg("ps2sel: the name is %s now", jun ? "Jun" : "Amorette"); }
    for (int i = 0; i < g_nname; i++) memcpy(ADDR(g_name_at[i]), jun ? "Jun\0" : "Amor", 4);
    // the match setup copied a computer opponent's name (+228) from the list while it said Jun: the real Amorette
    if (!sel_on() && J.players)
        for (int n = 1; n < (RD8(0x08B520F0u) ? 4 : 2); n++) {
            uint32_t e = 0x08B51B70u + 288 * n;
            if ((J.players >> n & 1) || RD16(e + 24) != 5 || !RD8(e + 224) || memcmp(ADDR(e + 228), "Jun", 4)) continue;
            memcpy(ADDR(e + 228), "Amorette", 9);
            log_msg("ps2sel: player %d of the match is Amorette", n + 1);
        }
}
// versus.c: the overview builds the panel of a slot, then sets its texts (+248: the string). The real Amorette is
// another player than Jun there, but both names come from the same list: hers gets a string of its own
static int g_ov_slot;
void ps2sel_ov_panel(int slot) {  // 0, 1 the player's side, 2, 3 the other one; the opponent in singles is player 2
    g_ov_slot = slot == 2 && !RD8(0x08B520F0u) ? 1 : slot;
}
void ps2sel_ov_text(uint32_t obj) {
    if (!g_ov || sel_on() || !J.players || g_ov_slot < 0 || g_ov_slot > 3 || (J.players >> g_ov_slot & 1)) return;
    uint32_t t = guest_ok(obj + 251) ? RD32(obj + 248) : 0;
    for (int i = 0; i < g_nname; i++) {
        if (t != g_name_at[i]) continue;
        memcpy(ADDR(PIC_END), "Amorette", 9);
        WR32(obj + 248, PIC_END);
        log_msg("ps2sel: overview: slot %d is Amorette", g_ov_slot);
        return;
    }
}
// sas.c: a sound about to play. While Jun is shown or chosen, a sound of Amorette's that has one of Jun's in
// bin/ps2/voice/sas.bin (tools/ps2/jun_voice.py: 64 bytes of Amorette's sound from its second block, then
// Jun's rate and PS-ADPCM) plays Jun's: the sounds loaded before she was chosen (the locker's cheer)
// Amorette herself in the match too (an opponent; Jun has her place, so the same character and the same sounds):
// who says it is whose shot or reaction started last. 1: hers, so her own voice plays
static int amorette_speaks(void) {
    if (sel_on()) return 0;
    uint32_t jc = 0xFFFFFFFFu;
    for (int i = 0; i < 4; i++)
        if (is_ps2(i)) jc = RD16(0x08B51B70u + 288 * (RD32(player_obj(i) + 328) & 3) + 24);  // the character (low half; costume above)
    if (jc == 0xFFFFFFFFu) return 0;
    float jun = 1e9f, amo = 1e9f;
    int amos = 0;
    for (int i = 0; i < 4; i++) {
        uint32_t o = player_obj(i);
        PlayerAnim pa;
        if (!o || !player_anim(o, &pa)) continue;
        int ps2 = is_ps2(i);
        if (!ps2 && RD16(0x08B51B70u + 288 * (RD32(o + 328) & 3) + 24) != jc) continue;
        if (!ps2) amos++;
        const char *m = psp_motion_name(pa.mot[0]);
        if (strncmp(m, "A_sh", 4) && strncmp(m, "A_re", 4) && strncmp(m, "re_", 3)) continue;  // shots, reactions
        float age = pa.time[0];
        if (!(age >= 0 && age < 20)) continue;  // only one that just started (a call to the partner after the other side's shot stays Jun's)
        if (ps2) jun = fminf(jun, age); else amo = fminf(amo, age);
    }
    return amos && amo < jun;
}
int ps2char_sas(uint32_t vag, uint32_t size, const uint8_t **host, uint32_t *n, uint32_t *scale) {
    static uint8_t *bank;
    static long blen;
    static int tried;
    if (!J.ok || size < 80) return 0;
    if (!((sel_on() && (g_sel_page || g_sel_done)) || (!sel_on() && J.players))) return 0;
    if (!tried) {
        tried = 1;
        const char *io_root(void);
        char p[260];
        snprintf(p, sizeof(p), "%s/ps2/voice/sas.bin", io_root());
        FILE *f = fopen(p, "rb");
        if (f) {
            fseek(f, 0, SEEK_END); blen = ftell(f); fseek(f, 0, SEEK_SET);
            bank = malloc(blen);
            if (bank) blen = (long)fread(bank, 1, blen, f);
            fclose(f);
        }
        if (!bank || blen < 8 || memcmp(bank, "JSAS", 4)) { free(bank); bank = NULL; log_msg("ps2char: no %s", p); }
    }
    if (!bank) return 0;
    uint32_t cnt;
    memcpy(&cnt, bank + 4, 4);
    long o = 8;
    for (uint32_t i = 0; i < cnt && o + 72 <= blen; i++) {
        uint32_t rate, len;
        memcpy(&rate, bank + o + 64, 4);
        memcpy(&len, bank + o + 68, 4);
        if (o + 72 + (long)len > blen) break;
        if (!memcmp(ADDR(vag + 16), bank + o, 64)) {
            if (amorette_speaks()) return 0;
            *host = bank + o + 72;
            *n = len;
            *scale = (uint32_t)((uint64_t)rate * 0x10000 / 24000);  // the game's voices: about 24000 Hz (files say 44100)
            return 1;
        }
        o += 72 + len;
    }
    return 0;
}

// versus.c: a choice was confirmed for player number n
void ps2sel_commit(int n) {
    if (!J.ok || n < 0 || n > 3 || kernel_time_us() - g_sel_us > 1500000) return;  // not from the select (rematch)
    unsigned m = g_sel_page ? J.players | 1u << n : J.players & ~(1u << n);
    log_msg("ps2sel: player %d chose %s", n + 1, g_sel_page ? "Jun (PS2)" : "a PSP character");
    J.players = m;
    g_sel_done = g_sel_page;
    if (g_sel_page) g_sel_jun = 1;
}
// The locker on the PS2 page: her two costumes are the first two; the game's cursor starts on Amorette's one and is
// moved to hers by taps. The cursor is the word after the type (LOCKER_TYPE) of the locker's list. Where that list
// lies depends on the game's language (Italian: far from the select object): found through the select object's
// pointer, else by its type.
#define LOCKER_TYPE 0x08B194B0u  // then: cursor, pointer, 4 (lockers), 4
static uint32_t g_lk_at;  // the cursor's address
static int locker_list(uint32_t a) {
    return !(a & 3) && guest_ok(a) && guest_ok(a + 16) && RD32(a) == LOCKER_TYPE && RD32(a + 4) < 4 && RD32(a + 12) == 4 && RD32(a + 16) == 4;
}
static uint32_t locker_find(void) {
    uint32_t a = RD32(g_sel_obj + 0x178);
    if (locker_list(a)) return a + 4;
    if (locker_list(g_sel_obj + 0xDC0)) return g_sel_obj + 0xDC4;
    for (a = 0x08C00000u; a < 0x09FF0000u; a += 4) if (locker_list(a)) return a + 4;
    return 0;
}
static int g_lk;
static uint32_t g_lk_pb;  // buttons of the last frame (edges)
static uint32_t g_lk_held;  // Cross / Circle still down from the step before (choosing her, the colours): nothing until they are let go
static int g_pick_type, g_pick_sel, g_pick_back;
int platform_picker(int on, int type, int sel);  // the colour picker over the picture (platform); 0: none there
static uint32_t g_lk_t;
static uint32_t locker_buttons(uint32_t b) {
    uint32_t now = g_flips;
    if (g_lk < 3) g_lk_held |= b & 0x6000u;
    if (g_lk != 4 && g_lk != 5) b &= ~g_lk_held;  // (those two answer on their own)
    if (g_lk == 9) return b;  // not found: the player moves it himself
    if (g_lk < 3) b &= ~0xA0u;  // left / right: the runtime's own taps first, then the player's (two costumes, colours)
    switch (g_lk) {
    case 0: g_lk = 1; g_lk_t = now;  // fall through
    case 1:  // the list may come a moment later
        g_lk_at = locker_find();
        if (g_lk_at) { g_lk = 2; g_lk_t = now; }
        else if (now - g_lk_t > 30) { g_lk = 9; log_msg("ps2sel: locker cursor not found, left free"); }
        return b & ~0x4000u;
    case 2: {  // to the chosen costume's place (0 tennis dress, 1 school uniform)
        uint32_t c = RD32(g_lk_at), want = g_costume >= 5 ? 1u : 0u;
        if (c > 3) { g_lk = 9; break; }
        if (c == want) { g_lk = 3; break; }
        uint32_t k = (now - g_lk_t) % 10;
        return (k < 3 ? b | (c > want ? 0x80u : 0x20u) : b) & ~0x4000u;
    }
    case 3: {  // her two costumes; Cross asks for the colour
        uint32_t c = RD32(g_lk_at);
        if (c > 3) return b;
        if (c >= 1) b &= ~0x20u;
        if (c == 0) b &= ~0x80u;
        if (c > 1) b |= (now & 4) ? 0x80u : 0;  // (only if it got there anyway)
        if (b & 0x4000u & ~g_lk_pb) {
            g_lk_pb = b;
            g_pick_type = (int)c;
            g_pick_back = g_costume;
            g_pick_sel = g_costume >= 0 && g_costume / 5 == (int)c ? g_costume % 5 : 0;
            g_costume_want = g_pick_type * 5 + g_pick_sel;  // shown on the figure right away
            if (platform_picker(1, g_pick_type, g_pick_sel)) { g_lk = 4; log_msg("ps2sel: costume %u, choosing the colour", c); return 0; }
            costume_keep(g_costume_want);  // no picker on this platform: the costume in its first colour
            return b;
        }
        g_lk_pb = b;
        return b;
    }
    case 4: {  // the colour: left / right, Cross takes it, Circle goes back
        uint32_t e = b & ~g_lk_pb;
        g_lk_pb = b;
        if (e & 0x80u) g_pick_sel = (g_pick_sel + 4) % 5;
        if (e & 0x20u) g_pick_sel = (g_pick_sel + 1) % 5;
        g_costume_want = g_pick_type * 5 + g_pick_sel;
        if (e & 0x2000u) {
            g_costume_want = g_pick_back;
            platform_picker(0, 0, 0);
            g_lk = 3; g_lk_held = b & 0x6000u;
            return 0;
        }
        if (e & 0x4000u) {
            costume_keep(g_costume_want);
            platform_picker(0, 0, 0);
            log_msg("ps2sel: costume %d chosen", g_costume_want);
            g_lk = 5; g_lk_t = now; g_lk_held = b & 0x6000u;
            return 0;
        }
        platform_picker(1, g_pick_type, g_pick_sel);
        return 0;
    }
    case 5:  // the game's own Cross for the locker, once the button is up again
        if (now - g_lk_t < 2) return 0;
        if (now - g_lk_t < 5) return 0x4000u;
        g_lk = 3;
        return 0;
    }
    return b;
}
// the roster a touch button can switch to (platform): 0 none now, 1 the PS2 page, 2 back to the PSP page
int ps2sel_roster(void) { return !sel_on() || sel_state() != 4 || (g_sel_jun && !g_sel_page) ? 0 : g_sel_page ? 2 : 1; }
// platform: player 1's buttons (b) with the triggers' state (l2 / r2 held)
uint32_t ps2sel_buttons(uint32_t b, int l2, int r2) {
    static int pl2, pr2;
    int el = l2 && !pl2, er = r2 && !pr2;
    pl2 = l2; pr2 = r2;
    static uint32_t pb;
    int ex = (b & 0x4000) && !(pb & 0x4000);
    pb = b;
    g_lk_held &= b;
    if (g_ov && !sel_on() && ex && !g_ov_cheer) { g_ov_cheer = g_flips + 1; log_msg("ps2sel: overview confirmed"); }
    if (!sel_on()) return b;
    if (l2 || r2) b &= ~0x300u;  // here the triggers switch the roster, not the racket (L / R)
    if (sel_state() != 5) {
        if (g_lk == 4) { g_costume_want = g_pick_back; platform_picker(0, 0, 0); }
        g_lk = 0;
        b &= ~g_lk_held;  // the press that took the colour does not count for the next step either
        g_lk_pb = b;
    }
    if (sel_state() == 5 && g_sel_page) return locker_buttons(b);  // the locker: her one costume
    if (sel_state() != 4) return b;
    // on Amorette's slot already: the cursor goes one slot away and back, so the panel shows the name anew
    static int bump;
    int col = (int)RD32(g_sel_obj + SEL_COL), row = (int)RD32(g_sel_obj + SEL_ROW), there = col == AMO_COL && row == AMO_ROW;
    if ((el || er) && g_sel_jun && !g_sel_page) {  // Jun is taken: her slot (Amorette's) cannot be reached, no PS2 page
        log_msg("ps2sel: Jun is taken, PSP page stays");
        bump = 0;
        return b;
    }
    if (el || er) {
        g_sel_page ^= 1;
        log_msg("ps2sel: %s page", g_sel_page ? "PS2" : "PSP");
        bump = there;
    }
    if (!g_sel_page && !bump) return b;
    b &= ~0xF0u;  // Jun is the only one here
    if (RD32(g_sel_obj + SEL_MOVX) || RD32(g_sel_obj + SEL_MOVY)) return b & ~0x4000u;  // cursor still moving
    uint32_t dir = col < AMO_COL ? 0x20 : col > AMO_COL ? 0x80 : row < AMO_ROW ? 0x40 : row > AMO_ROW ? 0x10 : 0;
    if (bump == 1) { if (there) dir = 0x20; else bump = 2; }
    if (bump == 2 && there) bump = 0;
    if (!dir) return b;
    b &= ~0x4000u;  // not confirmed before the cursor is there
    if ((kernel_time_us() / 70000) & 1) b |= dir;  // one tap at a time
    return b;
}

// vertex k of a through-mode primitive, read like the GE does (no weights, normals, index)
static int through_v(int k, float *x, float *y, float *u, float *v) {
    uint32_t vt = g_ge.regs[GE_VTYPE];
    int tc = vt & 3, col = (vt >> 2) & 7, nrm = (vt >> 5) & 3, pos = (vt >> 7) & 3, wt = (vt >> 9) & 3, idx = (vt >> 11) & 3;
    if (nrm || wt || idx || !pos) return 0;
    uint32_t a = (g_ge.regs[GE_BASE] << 8 & 0x0F000000) | (g_ge.regs[GE_VADDR] & 0xFFFFFF);
    int o = 0, ts = tc == 1 ? 1 : tc == 2 ? 2 : 4;
    int cs = col == 7 ? 4 : col >= 4 ? 2 : 0, ps = pos == 1 ? 1 : pos == 2 ? 2 : 4;
    if (k) {
        int sz = tc ? 2 * ts : 0, al = tc ? ts : 1;
        if (cs) { sz = ((sz + cs - 1) & ~(cs - 1)) + cs; if (cs > al) al = cs; }
        sz = ((sz + ps - 1) & ~(ps - 1)) + 3 * ps;
        if (ps > al) al = ps;
        a += (uint32_t)(k * ((sz + al - 1) & ~(al - 1)));
    }
    if (!guest_ok(a)) return 0;
    *u = *v = 0;
    if (tc) {
        if (tc == 1) { *u = RD8(a); *v = RD8(a + 1); }
        else if (tc == 2) { *u = (float)RD16(a); *v = (float)RD16(a + 2); }
        else { FReg r; r.u = RD32(a); *u = r.f; r.u = RD32(a + 4); *v = r.f; }
        o = 2 * ts;
    }
    if (cs) o = ((o + cs - 1) & ~(cs - 1)) + cs;
    o = (o + ps - 1) & ~(ps - 1);
    if (ps == 1) { *x = (int8_t)RD8(a + o); *y = (int8_t)RD8(a + o + 1); }
    else if (ps == 2) { *x = (int16_t)RD16(a + o); *y = (int16_t)RD16(a + o + 2); }
    else { FReg r; r.u = RD32(a + o); *x = r.f; r.u = RD32(a + o + 4); *y = r.f; }
    return 1;
}
static int through_v0(float *x, float *y, float *u, float *v) { return through_v(0, x, y, u, v); }
static int grid_slot(float x, float y, int *c, int *r) {  // x, y from the first slot's corner
    *c = (int)floorf(x / SLOT + 0.5f); *r = (int)floorf(y / SLOT + 0.5f);
    return *c >= 0 && *c < 4 && *r >= 0 && *r < 4 && fabsf(x - *c * SLOT) < 2 && fabsf(y - *r * SLOT) < 2;
}
static float g_hdx, g_hdy, g_hdu, g_hdv;
static uint32_t g_icon_at;  // another 64x64 avatar than J.icon (the locker's second costume)
static int g_huv;  // 1: the whole avatar, 2: the avatar with the sprite's own texture coordinates
static void sel_edit(void *vv, int n) {
    PVtx *v = vv;
    if (g_huv == 3 && n >= 2) {  // a square in the sprite's middle: her face (the PSP pictures show the body)
        float w = v[1].x - v[0].x, h = v[1].y - v[0].y;
        v[0].y += (h - w) / 2;
        v[1].y = v[0].y + w;
    }
    for (int i = 0; i < n; i++) {
        v[i].x += g_hdx; v[i].y += g_hdy; v[i].u += g_hdu; v[i].v += g_hdv;
        if (g_huv == 3) { v[i].u = (i & 1) ? (float)J.iconw : 0; v[i].v = (i & 1) ? (float)J.iconh : 0; }
        if (g_huv == 1) { v[i].u = (i & 1) ? (float)J.iconw : 0; v[i].v = (i & 1) ? (float)J.iconh : 0; }
    }
}
static void sel_draw(uint32_t data, float dx, float dy, int icon, float du) {
    uint32_t *R = g_ge.regs, keep[5] = { R[GE_TEXADDR0], R[GE_TEXBUFWIDTH0], R[GE_TEXSIZE0], R[GE_TEXFORMAT], R[GE_TEXMODE] };
    if (icon) {
        R[GE_TEXMODE] = 0;  // the game's portraits are swizzled, the avatar is not
        uint32_t ic = g_icon_at ? g_icon_at : J.icon;
        R[GE_TEXADDR0] = ic & 0xFFFFF0;
        R[GE_TEXBUFWIDTH0] = ((ic >> 8) & 0x0F0000) | J.iconw;
        R[GE_TEXSIZE0] = (uint32_t)(log2i(J.iconw) | log2i(J.iconh) << 8);
        R[GE_TEXFORMAT] = 3;
    }
    g_hdx = dx; g_hdy = dy; g_huv = icon;
    g_vtx_hook = sel_edit;
    uint32_t va = R[GE_VADDR];
    render_prim(data);
    if (du) {  // the same sprite once more, unmoved, with other texture coordinates
        uint32_t after = R[GE_VADDR];
        R[GE_VADDR] = va;
        g_hdx = g_hdy = 0; g_hdu = du;
        render_prim(data);
        g_hdu = 0;
        R[GE_VADDR] = after;
    }
    g_vtx_hook = NULL;
    R[GE_TEXADDR0] = keep[0]; R[GE_TEXBUFWIDTH0] = keep[1]; R[GE_TEXSIZE0] = keep[2]; R[GE_TEXFORMAT] = keep[3]; R[GE_TEXMODE] = keep[4];
}
// a 2D primitive of the select on the PS2 page: 1 = handled
// Her name for the select's panel: the game's names are pictures, one under the other (128x512, 4 bit,
// swizzled, 20 rows each: Emily, Hugo, ... Amorette at 100). There is no J: it is Lani's L mirrored, then
// Hugo's u and Lani's n, written into an empty row (320) of a copy: the game's own picture stays as it is, so that
// a texture pack still knows it
#define NAME_ROW 320
static int atlas_px(uint32_t a, int x, int y) {
    uint32_t o = a + (uint32_t)((y >> 3) * 4 + (x >> 5)) * 128 + (y & 7) * 16 + ((x >> 1) & 15);
    return RD8(o) >> ((x & 1) * 4) & 15;
}
static void atlas_set(uint32_t a, int x, int y, int p) {
    uint32_t o = a + (uint32_t)((y >> 3) * 4 + (x >> 5)) * 128 + (y & 7) * 16 + ((x >> 1) & 15);
    int s = (x & 1) * 4;
    WR8(o, (uint8_t)((RD8(o) & ~(15 << s)) | p << s));
}
// one letter: the source columns sx0..sx1 of a name (rows sy..sy+19); its fill (index 7 and up) starts at
// *at, the next one 3 columns after its end (one outline column each, as the game's names have them)
static void atlas_glyph(uint32_t a, int sx0, int sx1, int sy, int *at, int mirror) {
    int f0 = 99, f1 = -1;
    for (int y = 0; y < 20; y++)
        for (int x = sx0; x <= sx1; x++)
            if (atlas_px(a, x, sy + y) >= 7) { if (x < f0) f0 = x; if (x > f1) f1 = x; }
    if (f1 < 0) return;
    for (int y = 0; y < 20; y++)
        for (int k = -1; k <= f1 - f0 + 1; k++) {
            int sx = mirror ? f1 - k : f0 + k, X = *at + k;
            if (sx < sx0 || sx > sx1) continue;
            int p = atlas_px(a, sx, sy + y), q = atlas_px(a, X, NAME_ROW + y);
            // fill over outline over shadow over background
            int rp = p >= 7 ? 3 : p <= 2 ? 2 : p == 3 ? 0 : 1, rq = q >= 7 ? 3 : q <= 2 ? 2 : q == 3 ? 0 : 1;
            if (rp > rq) atlas_set(a, X, NAME_ROW + y, p);
        }
    *at += f1 - f0 + 3;
}
static int name_atlas(uint32_t a) {
    for (int y = NAME_ROW; y < NAME_ROW + 20; y++)
        for (int x = 0; x < 64; x++) if (atlas_px(a, x, y) != 3) return 0;  // not empty: another picture
    int at = 5;
    atlas_glyph(a, 3, 13, 140, &at, 1);   // L of Lani, mirrored: J
    atlas_glyph(a, 16, 25, 20, &at, 0);   // u of Hugo
    at--;                                 // (u's fill reaches one column less far)
    atlas_glyph(a, 26, 34, 140, &at, 0);  // n of Lani
    // clean up as the game's names are: an outline all round the fill, none of it open between letters,
    // no shadow pixels left alone
#define NPX(x, y) ((x) < 0 || (x) >= 64 || (y) < 0 || (y) >= 20 ? 3 : atlas_px(a, x, NAME_ROW + (y)))
#define NRANK(p) ((p) >= 7 ? 3 : (p) <= 2 ? 2 : (p) == 3 ? 0 : 1)
    for (int y = 0; y < 20; y++)
        for (int x = 0; x < 64; x++)
            if (NPX(x, y) >= 7) {
                static const int d[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
                for (int k = 0; k < 4; k++)
                    if (NPX(x + d[k][0], y + d[k][1]) == 3) atlas_set(a, x + d[k][0], NAME_ROW + y + d[k][1], 2);
            }
    for (int y = 0; y < 20; y++)
        for (int x = 1; x < 63; x++)
            if (NPX(x, y) == 3 && NRANK(NPX(x - 1, y)) >= 2 && NRANK(NPX(x + 1, y)) >= 2) atlas_set(a, x, NAME_ROW + y, 2);
    for (int y = 0; y < 20; y++)
        for (int x = 0; x < 64; x++) {
            int p = NPX(x, y), near = 0;
            if (p < 4 || p > 6) continue;
            for (int dy = -1; dy <= 1; dy++)
                for (int dx = -1; dx <= 1; dx++) near |= NRANK(NPX(x + dx, y + dy)) >= 2;
            if (!near) atlas_set(a, x, NAME_ROW + y, 3);
        }
#undef NPX
#undef NRANK
    atlas_set(a, 127, NAME_ROW + 19, 9);
    log_msg("ps2sel: name written");
    return 1;
}
static int name_sheet(uint32_t ta) {  // the copy with her name in it; 0: ta is another picture
    static int ok;
    if (!guest_ok(ta) || !guest_ok(ta + 128 * 512 / 2 - 1)) return 0;
    if (memcmp(ADDR(NAME_BASE), ADDR(ta), 160 * 64)) {  // new or another one (the first eight names are never changed)
        memcpy(ADDR(NAME_BASE), ADDR(ta), 128 * 512 / 2);
        ok = name_atlas(NAME_BASE);
    }
    return ok;
}
static int sel_sprite(uint32_t data) {
    uint32_t *R = g_ge.regs;
    if (((data >> 16) & 7) != 6 || !(R[GE_TEXTUREMAPENABLE] & 1)) return 0;
    float x, y, u, v;
    if (!through_v0(&x, &y, &u, &v)) return 0;
    int tw = 1 << (R[GE_TEXSIZE0] & 15), th = 1 << ((R[GE_TEXSIZE0] >> 8) & 15), c, r;
    // the panel's name (Amorette's row)
    if (tw == 128 && th == 512 && (R[GE_TEXFORMAT] & 7) == 4 && fabsf(v - 101) < 2) {
        uint32_t ta = (R[GE_TEXADDR0] & 0xFFFFF0) | (R[GE_TEXBUFWIDTH0] << 8 & 0x0F000000);
        if (!name_sheet(ta)) return 0;
        uint32_t ka = R[GE_TEXADDR0], kb = R[GE_TEXBUFWIDTH0];
        R[GE_TEXADDR0] = NAME_BASE & 0xFFFFF0;
        R[GE_TEXBUFWIDTH0] = (NAME_BASE >> 8 & 0x0F0000) | (kb & 0xFFFF);
        g_hdv = NAME_ROW - 100;
        sel_draw(data, 0, 0, 0, 0);
        g_hdv = 0;
        R[GE_TEXADDR0] = ka; R[GE_TEXBUFWIDTH0] = kb;
        return 1;
    }
    // the locker: her avatar in place of the first costume's picture
    // (Amorette's further costumes: left empty, Jun has one)
    if (tw == 64 && th == 64 && J.icon && y > 55 && y < 95 && x < 130) {
        static float pitch;  // between the slots: the smallest distance seen from the first one
        if (x - 14 > 10 && (!pitch || x - 14 < pitch)) { pitch = x - 14; log_msg("ps2sel: locker slots %.0f apart", pitch); }
        int k = fabsf(x - 14) < 3 ? 0 : pitch && fabsf(x - 14 - pitch) < 3 ? 1 : -1;
        if (k >= 0 && (g_icon2[k] || !k)) { g_icon_at = g_icon2[k]; sel_draw(data, 0, 0, 3, 0); g_icon_at = 0; }
        return 1;
    }
    if (sel_state() != 4) return 0;
    float dx = -AMO_COL * SLOT, dy = -AMO_ROW * SLOT;
    if (tw == 256 && th == 128 && grid_slot(x - 18, y - 38, &c, &r)) {  // portraits
        if (c || r || !J.icon) return 1;
        sel_draw(data, 0, 0, 1, 0);
        return 1;
    }
    if (tw == 512 && th == 256 && fabsf(v - 221) < 1 && grid_slot(x - 15, y - 35, &c, &r)) {  // slot frames
        // the cursor's frame (u 175) to the first slot; Amorette's slot keeps an empty frame (u 345)
        if (u < 300) { sel_draw(data, dx, dy, 0, 345 - u); return 1; }
        return !c && !r;  // the first slot gets the cursor's frame
    }
    // the hand, which points at Amorette's slot (not the L / R signs below the grid)
    if (tw == 256 && th == 256 && fabsf(x - 27) < 12 && fabsf(y - 50) < 12) {  // seen there in a GE dump; it bobs
        sel_draw(data, dx, dy, 0, 0);
        return 1;
    }
    return 0;
}
// Jun in place of the select's figure: standing still in the first frame of her PS2 select pose (pc02_pose;
// the rest of it is a cheer), else her ready stance; the figure's model space is the players' one
// cheer: once confirmed the whole pose plays (her cheer in the PS2 select), then its last frame stays
static void draw_menu(uint32_t from) {
    const Anim *A = &J.an[J.menu ? J.menu - 1 : J.idle];
    float t = 0;
    if (from) { t = (g_flips - from) / 30.f; if (t > A->dur) t = A->dur; if (t < 0) t = 0; }
    pose(A, t, A, t);
    face_set(4, A, t);  // the pose's own expression (still while she stands)
    skin();
    // the figure turns on the spot: its world matrix (the body's, this primitive's) holds the turn, the
    // bones the size (menus show the figures larger than a match); Jun gets both
    float keep[12];
    memcpy(keep, g_ge.world, sizeof(keep));
    const float *b = g_ge.bone;
    float bs = sqrtf(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    float ws = sqrtf(keep[0] * keep[0] + keep[1] * keep[1] + keep[2] * keep[2]);
    float s = bs * ws > 1e-4f && bs * ws < 1 ? bs * ws : 0.01f;
    static float logged;
    if (fabsf(s - logged) > 1e-4f) { logged = s; log_msg("ps2sel: figure scale %.4f (bones %.4f, world %.4f)", s, bs, ws); }
    for (int r = 0; r < 3; r++) {
        float *w = g_ge.world + 3 * r, l = sqrtf(w[0] * w[0] + w[1] * w[1] + w[2] * w[2]);
        for (int c = 0; c < 3; c++) w[c] = l > 1e-6f ? w[c] / l * s : (r == c ? s : 0);
    }
    render_mesh();
    memcpy(g_ge.world, keep, sizeof(keep));
}

// motion data of a scene (victory, results): its rotations are floats (header +0x10 low half 0), a match's are not
static int scene_motion(uint32_t data) {
    uint32_t p = guest_ok(data) ? RD32(data) : 0, h = guest_ok(p) ? RD32(p) : 0;
    return guest_ok(h) && !memcmp(ADDR(h), "I3D_I3M", 8) && !(RD32(h + 0x10) & 0xFFFF);
}
static float g_obody[8][2];  // PSP players' bodies drawn lately (world x, z), ring
static uint32_t g_obody_f[8], g_nobody;
// The side of the net each PS2 player is really on (1: her world position is the mirrored one). Learned from bodies
// at one of her two places with no PSP player there; it changes after 10 such bodies in a row (change of ends)
static int g_side[4] = { -1, -1, -1, -1 }, g_side_n[4];
static void side_learn(int i, int mir) {
    if (g_side[i] == mir) { g_side_n[i] = 0; return; }
    if (g_side[i] >= 0 && ++g_side_n[i] < 10) return;
    g_side[i] = mir;
    g_side_n[i] = 0;
}
// Another match's player in a place of the list: what was learned about the last one there (side of the net, vertex
// data, textures) is over; the memory now holds other models
static void players_changed(void) {
    static uint32_t was[4];
    int any = 0;
    for (int i = 0; i < 4; i++) {
        uint32_t o = player_obj(i);
        if (o == was[i]) continue;
        was[i] = o;
        any = 1;
        g_side[i] = -1; g_side_n[i] = 0;
        g_drawn[i] = 0; g_drawn_sc[i] = 0;
        memset(g_own_v[i], 0, sizeof(g_own_v[i]));
    }
    if (!any) return;
    g_nfree = g_nown = g_nball = 0;
    memset(g_free_tex, 0, sizeof(g_free_tex));
    memset(g_own_tex, 0, sizeof(g_own_tex));
    memset(g_ball_tex, 0, sizeof(g_ball_tex));
    memset(g_obody_f, 0, sizeof(g_obody_f));
    log_msg("ps2char: players %08X %08X %08X %08X", was[0], was[1], was[2], was[3]);
}
// a 2D primitive outside the select: Amorette's part of a known picture gets Jun's. 1 = drawn
static int pic_sprite(uint32_t data) {
    uint32_t *R = g_ge.regs;
    if (!(R[GE_TEXTUREMAPENABLE] & 1) || !jun_here()) return 0;
    uint32_t tw = 1u << (R[GE_TEXSIZE0] & 15), th = 1u << ((R[GE_TEXSIZE0] >> 8) & 15), fmt = R[GE_TEXFORMAT] & 7;
    if (fmt != 4 && fmt != 5) return 0;
    pics_load();
    float x, y, u, v, x1, y1, u1, v1;
    int got = 0;
    for (int i = 0; i < g_npic; i++) {
        const PicH *q = &g_pic[i].h;
        if (q->tw != tw || q->th != th || q->fmt != fmt) continue;
        if (!got && (!through_v(0, &x, &y, &u, &v) || !through_v(1, &x1, &y1, &u1, &v1))) return 0;
        got = 1;
        // the sprite's middle in Amorette's part of the picture (its corners touch the neighbours' parts)
        float mu = (u + u1) / 2, mv = (v + v1) / 2;
        if (mu < q->u || mu > q->u + q->w || mv < q->v || mv > q->v + q->h) continue;
        uint32_t ta = (R[GE_TEXADDR0] & 0xFFFFF0) | (R[GE_TEXBUFWIDTH0] << 8 & 0x0F000000), len = tw * th * (fmt == 4 ? 1 : 2) / 2;
        if (!guest_ok(ta) || !guest_ok(ta + len - 1)) return 0;
        static uint32_t c_at, c_len, c_flip, c_hash;  // hashed once a frame
        if (c_at != ta || c_len != len || c_flip != g_flips) {
            const uint8_t *b = ADDR(ta);
            uint32_t h = 0x811C9DC5u;
            for (uint32_t k = 0; k < len; k++) h = (h ^ b[k]) * 0x01000193u;
            c_at = ta; c_len = len; c_flip = g_flips; c_hash = h;
        }
        if (c_hash != q->hash) continue;
        // the real Amorette's name and face are on the other side (the loyalty picture, 128x128, is always the player's)
        int skip = (data & 0xFFFF) > 4 || (th == 128 && tw == 128 ? 0 : amorette_too() && x >= 240);
        if (skip) return 0;
        uint32_t keep[5] = { R[GE_TEXADDR0], R[GE_TEXBUFWIDTH0], R[GE_TEXSIZE0], R[GE_TEXFORMAT], R[GE_TEXMODE] }, a = g_pic[i].addr;
        R[GE_TEXMODE] = 0;
        R[GE_TEXADDR0] = a & 0xFFFFF0;
        R[GE_TEXBUFWIDTH0] = ((a >> 8) & 0x0F0000) | q->pw;
        R[GE_TEXSIZE0] = (uint32_t)(log2i(q->pw) | log2i(q->ph) << 8);
        R[GE_TEXFORMAT] = 3;
        g_hdx = g_hdy = 0; g_huv = 0; g_hdu = (float)-q->u; g_hdv = (float)-q->v;
        g_vtx_hook = sel_edit;
        render_prim(data);
        g_vtx_hook = NULL;
        g_hdu = g_hdv = 0;
        R[GE_TEXADDR0] = keep[0]; R[GE_TEXBUFWIDTH0] = keep[1]; R[GE_TEXSIZE0] = keep[2]; R[GE_TEXFORMAT] = keep[3]; R[GE_TEXMODE] = keep[4];
        return 1;
    }
    return 0;
}
// The score display's portrait of a player (tools/recomp.py HOOKS): px is the game's copy of the head it has just
// drawn (64x64, 5551), the depths (512 a row, the copy's corner at 208, 104) say what is background. Jun's head was
// Amorette's there: her own face goes in, the game then cuts out the circle
void ps2char_portrait(uint32_t player, uint32_t px, uint32_t depth) {
    uint32_t n = guest_ok(player) && guest_ok(player + 331) ? RD32(player + 328) : 4;
    if (n > 3 || !(J.players >> n & 1) || !J.icon || J.iconw != 64 || J.iconh != 64 || !guest_ok(px) || !guest_ok(px + 8191)) return;
    for (uint32_t y = 0; y < 64; y++) for (uint32_t x = 0; x < 64; x++) {
        uint32_t c = RD32(J.icon + 4 * (y * 64 + x)), v = (c >> 3 & 31) | (c >> 11 & 31) << 5 | (c >> 19 & 31) << 10;
        WR16(px + 2 * (y * 64 + x), v);
        WR16(depth + 2 * ((104 + y) * 512 + 208 + x), c >> 31 ? 0xFFFF : 0);
    }
}
// ---------------------------------------------------------------- the story mode's clubs
// There the figures are not match players but the game's class Avatar (its update function runs once a frame for
// each): it is the model itself (+88 the animation controller, as a player's model), +432 position, +484 yaw,
// +596 1 = the player's own figure, +852 the character. Her body there is found by its place and replaced, moved by
// the PSP's motions; the pieces hung on it (hair, face, racket) are left out.
#define AV_OWN  596
#define AV_POS  432
#define AV_YAW  484
#define NAV     32
static struct { uint32_t obj, seen; float x, y, z, yaw; int own; } g_av[NAV];
static uint32_t g_av_own;         // flip of the own figure's last update
void ps2sel_story(void) {         // versus.c: a choice outside free play, before ps2sel_commit
    if (!sel_on()) return;
    if (g_sel_page) g_pend = 1;
    else if ((int)RD32(g_sel_obj + SEL_COL) == AMO_COL && (int)RD32(g_sel_obj + SEL_ROW) == AMO_ROW) g_pend = 0;
}
void ps2char_avatar(uint32_t o) {
    if (!J.ok || !guest_ok(o)) return;
    int k = -1;
    for (int i = 0; i < NAV; i++) {
        if (g_av[i].obj == o) { k = i; break; }
        if (k < 0 && (!g_av[i].obj || g_flips - g_av[i].seen > 30)) k = i;
    }
    if (k < 0) return;
    int own = RD8(o + AV_OWN) == 1;
    if (own && (!g_av_own || g_flips - g_av_own > 60)) {  // a club was entered
        uint32_t prof = RD32(0x08B52084u);  // the club's figure is loaded from there (0x089A4E4C)
        int ch = guest_ok(prof) ? (int)RD16(prof + 4148) : -1;
        if (g_jun_file[0]) loy_read();
        if (ch == 5 && g_pend >= 0 && g_story_jun != g_pend) { g_story_jun = (uint8_t)g_pend; if (g_jun_file[0]) loy_write(); }
        g_pend = -1;
        J.players = ch == 5 && g_story_jun ? J.players | 1u : J.players & ~1u;
        g_ov = 0;
        log_msg("ps2char: club: own figure %08X, character %d (%d), %s", o, ch, (int)RD32(o + 852), J.players & 1 ? "Jun" : "not Jun");
    }
    if (own) { g_av_own = g_flips ? g_flips : 1; g_club_us = 0; if (J.players & 1) { g_left = 0; g_club_us = kernel_time_us(); } }
    g_av[k].obj = o; g_av[k].seen = g_flips; g_av[k].own = own;
    g_av[k].x = rdf(o + AV_POS); g_av[k].y = rdf(o + AV_POS + 4); g_av[k].z = rdf(o + AV_POS + 8);
    g_av[k].yaw = rdf(o + AV_YAW);
}
static int av_on(void) { return g_av_own && g_flips - g_av_own < 4 && (J.players & 1) && !sel_on(); }

static void av_draw(int k) {
    uint32_t ctl = RD32(g_av[k].obj + 88);
    PlayerAnim pa;
    memset(&pa, 0, sizeof(pa));
    if (guest_ok(ctl))
        for (int i = 0; i < 2; i++) {
            uint32_t l = ctl + 240 + 52 * i;
            pa.mot[i] = (int32_t)RD32(l); pa.data[i] = RD32(l + 4); pa.loop[i] = RD8(l + 8);
            pa.weight[i] = rdf(l + 16); pa.time[i] = rdf(l + 20);
        }
    const Anim *I = &J.an[J.idle];
    float t = I->dur > 0 ? fmodf(g_flips / 60.f, I->dur) : 0;
    g_scene = 0;
    int ok = pose_psp(3, &pa);
    if (!ok) pose(I, t, I, t);
    face_set(4, I, t);
    skin();
    g_no_racket = 1;
    render_mesh();
    g_no_racket = 0;
}

// a 3D primitive in a club. 1 = it is hers and done
static int av_prim(uint32_t data) {
    (void)data;
    float wx = g_ge.world[9], wy = g_ge.world[10], wz = g_ge.world[11];
    int skinned = (g_ge.regs[GE_VTYPE] >> 9) & 3, best = -1;
    float bd = 1e9f;
    for (int i = 0; i < NAV; i++) {
        if (!g_av[i].obj || g_flips - g_av[i].seen > 3) continue;
        float d = hypotf(wx - g_av[i].x, wz - g_av[i].z);
        if (d < bd) { bd = d; best = i; }
    }
    if (best < 0 || !g_av[best].own) return 0;
    if (skinned) {
        if (bd > 0.5f) return 0;
        static uint32_t drawn;
        if (drawn != g_flips + 1) { drawn = g_flips + 1; av_draw(best); }
        return 1;
    }
    float up = fabsf(wy - g_av[best].y);
    if (bd > 0.7f || up < 0.3f || up > 2.2f) return 0;
    // furniture keeps its place while she walks past, her pieces never do
    uint32_t va = (g_ge.regs[GE_BASE] << 8 & 0x0F000000) | (g_ge.regs[GE_VADDR] & 0xFFFFFF);
    static struct { uint32_t va; float x, z, ax, az; int fixed; } S[256];
    int k = (int)((va >> 4) * 2654435761u >> 24);
    if (S[k].va != va) { S[k].va = va; S[k].x = wx; S[k].z = wz; S[k].ax = g_av[best].x; S[k].az = g_av[best].z; S[k].fixed = 0; }
    if (hypotf(wx - S[k].x, wz - S[k].z) > 0.01f) { S[k].x = wx; S[k].z = wz; S[k].ax = g_av[best].x; S[k].az = g_av[best].z; S[k].fixed = 0; }
    else if (hypotf(g_av[best].x - S[k].ax, g_av[best].z - S[k].az) > 0.1f) S[k].fixed = 1;
    return !S[k].fixed;
}

// A part of the PSP racket in a scene (g_rk): 1 = handled. The racket is several parts with one world matrix; the
// biggest one is known by its shape (long axis z, flat in y) and by its vertex data, which was hers during play.
static int racket_part(uint32_t data) {
    static uint32_t rva[64], fva[64], fflip;  // the racket's parts; this frame's parts
    static float fm[64][12];
    static unsigned nr, nf;
    int pl = -1;
    float best = 6.f;
    const float *w = g_ge.world;
    for (int i = 0; i < 4; i++) {
        if (!is_ps2(i) || !g_drawn_sc[i] || g_rk[i].drawn != g_flips + 1) continue;
        float d = fmaxf(fabsf(w[9] - g_drawn_at[i][0]), fabsf(w[11] - g_drawn_at[i][1]));
        if (d < best) { best = d; pl = i; }
    }
    if (pl < 0) return 0;
    if (fflip != g_flips) { fflip = g_flips; nf = 0; }
    uint32_t va = (g_ge.regs[GE_BASE] << 8 & 0x0F000000) | (g_ge.regs[GE_VADDR] & 0xFFFFFF);
    int known = 0;
    for (unsigned k = 0; k < 64 && k < nr; k++) if (rva[k] == va) known = 1;
    float lo[3], hi[3];
    int main_part = own_v(pl, va, 0, 0) && part_box(data, lo, hi) && hi[2] > 85 && hi[2] < 130 && hi[2] - lo[2] > 45
        && hi[0] - lo[0] > 28 && hi[0] - lo[0] < 65 && hi[1] - lo[1] < 9;
    if (main_part) {
        for (unsigned k = 0; k < nf; k++) {  // the parts before it with the same matrix
            int have = memcmp(fm[k], w, sizeof(fm[k])) != 0;
            for (unsigned j = 0; j < 64 && j < nr; j++) if (rva[j] == fva[k]) have = 1;
            if (!have) rva[nr++ & 63] = fva[k];
        }
        if (!known) { rva[nr++ & 63] = va; known = 1; }
    } else if (!known) {
        for (unsigned j = 0; j < nf && !known; j++)  // after it: same matrix as a known part of this frame
            for (unsigned k = 0; k < 64 && k < nr; k++) if (rva[k] == fva[j] && !memcmp(fm[j], w, sizeof(fm[j]))) { rva[nr++ & 63] = va; known = 1; break; }
    }
    if (nf < 64) { fva[nf] = va; memcpy(fm[nf], w, sizeof(fm[nf])); nf++; }
    if (!known) return 0;
    if (main_part) {
        float z[3], l = 0, dot = 0, s = 0, dd = 0;
        for (int c = 0; c < 3; c++) l += w[6 + c] * w[6 + c];
        l = sqrtf(l);
        if (l < 1e-6f) return 0;
        for (int c = 0; c < 3; c++) { z[c] = w[6 + c] / l; dot += z[c] * g_rk[pl].dir[c]; s += (g_rk[pl].hand[c] - w[9 + c]) * z[c]; }
        s = s < 0 ? 0 : s > 0.94f ? 0.94f : s;
        for (int c = 0; c < 3; c++) { float e = g_rk[pl].hand[c] - w[9 + c] - s * z[c]; dd += e * e; }
        dd = sqrtf(dd);
        if (g_rk[pl].own) { dd = 0; dot = 1; }
        g_rk[pl].seen = g_flips;
        if (!g_rk[pl].on && (dd > 0.45f || (dot < -0.5f && dd < 0.45f))) {
            g_rk[pl].on = 1; g_rk[pl].off_hand = 0; g_rk[pl].grip = s;
            for (int c = 0; c < 3; c++) g_rk[pl].d[c] = 0;
        } else if (g_rk[pl].on && dot > 0.7f && dd < 0.2f && s < 0.2f) {
            g_rk[pl].on = 0;
        }
        if (g_rk[pl].on && g_rk[pl].done != g_flips + 1) {
            if (!g_rk[pl].off_hand && dd > 0.35f) { g_rk[pl].off_hand = 1; }
            for (int c = 0; c < 3; c++)
                g_rk[pl].d[c] = g_rk[pl].off_hand ? g_rk[pl].d[c] * 0.85f : g_rk[pl].hand[c] - w[9 + c] - g_rk[pl].grip * z[c];
        }
    }
    if (!g_rk[pl].on) return 0;
    if (main_part && g_rk[pl].body == g_flips + 1 && g_rk[pl].done != g_flips + 1) {
        g_rk[pl].done = g_flips + 1;
        for (int c = 0; c < 3; c++) g_ge.world[9 + c] += g_rk[pl].d[c];
        g_only_racket = 1;
        render_mesh();
        g_only_racket = 0;
        for (int c = 0; c < 3; c++) g_ge.world[9 + c] -= g_rk[pl].d[c];
    }
    return 1;
}

int ps2char_prim(uint32_t data) {
    costume_apply();
    if (!J.ok) return 0;
    players_changed();
    uint32_t vt = g_ge.regs[GE_VTYPE];
    static uint32_t named;
    if (named != g_flips) { named = g_flips; loy_update(); name_update(); score_watch(); }
    if (g_sel_page && sel_on()) {
        if ((vt >> 23) & 1) return sel_sprite(data);
        // only at the figure's body (world at its place); not at what is drawn while another figure loads
        int body = ((vt >> 9) & 3) && fabsf(g_ge.world[9]) < 2 && fabsf(g_ge.world[10]) < 2 && fabsf(g_ge.world[11]) < 2;
        if (body && g_menu_drawn != g_flips) {
            g_menu_drawn = g_flips;
            draw_menu(g_cheer_from);
        }
        return 1;
    }
    // the overview before the match ("Bestaetigen"): again only the figures are 3D (body world at its place,
    // parts close to it); player 1's is the left one (smallest x)
    if (g_ov && J.players && !sel_on() && !((vt >> 23) & 1)) {
        int sk = (vt >> 9) & 3;
        float x = g_ge.world[9];
        if (g_fig_frame != g_flips) {
            g_fig_frame = g_flips;
            if (g_fig_xn[0] < 1e8f) { g_fig_x[0] = g_fig_xn[0]; g_fig_x[1] = g_fig_xn[1]; }
            g_fig_xn[0] = 1e9f; g_fig_xn[1] = -1e9f;
        }
        if (sk) { if (x < g_fig_xn[0]) g_fig_xn[0] = x; if (x > g_fig_xn[1]) g_fig_xn[1] = x; }
        // player 1's figure stands at +x (left in the picture, 0.95 in a GE dump), the opponent's at -x
        int two = g_fig_x[1] - g_fig_x[0] > 0.3f;
        int n = two && fabsf(x - g_fig_x[0]) < fabsf(x - g_fig_x[1]) ? 1 : 0;
        float fx = n ? g_fig_x[0] : g_fig_x[1];  // the place of figure n
        if (!(J.players >> n & 1)) return 0;
        // doubles: four figures, the partners between the outer two: only the outer ones are players 1 / 2
        if (sk && two && fabsf(x - fx) > 0.3f) return 0;
        if (!sk && two && fabsf(x - fx) > 0.6f) return 0;
        if (!sk) return fabsf(x - fx) < 0.6f || !fx;
        static uint32_t drawn[2];
        if (drawn[n] != g_flips) { drawn[n] = g_flips; draw_menu(g_ov_cheer); }
        return 1;
    }
    if ((vt >> 23) & 1) return pic_sprite(data);  // 2D (through mode)
    if (av_on()) return av_prim(data);
    int skinned = (vt >> 9) & 3;
    uint32_t tex = 0;
    if (!skinned) {
        tex = (g_ge.regs[GE_TEXADDR0] & 0xFFFFF0) | ((g_ge.regs[GE_TEXBUFWIDTH0] << 8) & 0x0F000000);
        if (!(g_ge.regs[GE_TEXTUREMAPENABLE] & 1)) return 0;
        if (ball_in_hand(tex, data)) return 1;
        if (racket_part(data)) return 1;
        // shadows and markers lie on the ground; hair and head parts of a diving player are just above it
        if (g_ge.world[10] > -0.06f || is_free(tex)) return 0;
    }
    // A player's position is kept as if on the near side; the far side's world matrices are turned by 180
    // degrees (x and z negated). Which one a body is: from its yaw against the player's own. Each prim goes
    // to the closest player, so a receiver standing diagonal to the server (same position once mirrored)
    // is not taken for the server.
    float wx = g_ge.world[9], wz = g_ge.world[11];
    g_scene = 0;
    int seen = 0, best = -1, bmir = -1, bsure = 0, other = 0;  // other: a PSP player's body is right here (its close-up after a point)
    float bestd = 1e9f;
    PlayerAnim bpa;
    for (int i = 0; i < 4; i++) {
        uint32_t obj = player_obj(i);
        PlayerAnim pa;
        if (!obj || !player_anim(obj, &pa)) continue;
        if (!is_ps2(i)) {
            // near a PSP player: one of its parts, not a free thing (with Amorette as the opponent her hair
            // was taken for free, and then her own copy on Jun was never skipped)
            float od = fminf(fmaxf(fabsf(wx - pa.m[12]), fabsf(wz - pa.m[14])), fmaxf(fabsf(wx + pa.m[12]), fabsf(wz + pa.m[14])));
            if (!skinned && od < 2.5f) seen = 2;
            if (skinned && od < 0.6f) {  // a PSP player's body: where it is drawn (its head and hair stay its own, below)
                other = 1;
                g_obody[g_nobody & 7][0] = wx; g_obody[g_nobody & 7][1] = wz; g_obody_f[g_nobody & 7] = g_flips; g_nobody++;
            }
            continue;
        }
        if (!seen) seen = 1;
        float px = pa.m[12], pz = pa.m[14];
        // in a dive or fall the body is drawn up to a metre from the player's position; otherwise keep it
        // tight, or a ball kid or the umpire standing near the server would be taken for her body
        const char *ma = psp_motion_name(pa.mot[0]), *mb = psp_motion_name(pa.mot[1]);
        int dive = strstr(ma, "_air") || strstr(mb, "_air") || strstr(ma, "_ko") || strstr(mb, "_ko") || strstr(ma, "rcv") || strstr(mb, "rcv");
        float r = skinned ? (dive ? 1.0f : 0.6f) : (dive ? 1.2f : 1.0f);
        float dd = fmaxf(fabsf(wx - px), fabsf(wz - pz)), dm = fmaxf(fabsf(wx + px), fabsf(wz + pz)), d;
        int mir = -1;  // unskinned parts are skipped whoever they belong to: either side is fine for them
        if (skinned) {
            float dy = atan2f(g_ge.world[6], g_ge.world[8]) - atan2f(pa.m[8], pa.m[10]);
            while (dy > 3.14159f) dy -= 6.28318f;
            while (dy < -3.14159f) dy += 6.28318f;
            mir = fabsf(dy) > 1.5708f;
        }
        d = mir < 0 ? fminf(dd, dm) : mir ? dm : dd;
        if (!skinned && d < 2.5f) seen = 2;
        if (d < r && d < bestd) { bestd = d; best = i; bpa = pa; bmir = mir; bsure = fabsf(dd - dm) > 2; }
    }
    if (skinned && best >= 0 && bsure) {
        if (!other) side_learn(best, bmir);
        else if (g_side[best] >= 0 && g_side[best] != bmir) {
            // a PSP player stands there, and it is not Jun's side of the net: that player (Emily turned round in her
            // close-up after a point, and Jun was drawn in her place for a moment)
            best = -1;
        }
    }
    uint32_t va = (g_ge.regs[GE_BASE] << 8 & 0x0F000000) | (g_ge.regs[GE_VADDR] & 0xFFFFFF);
    if (best < 0 && seen) {  // not at any player's place: one of her pieces by its vertex data?
        for (int i = 0; i < 4 && best < 0; i++) {
            uint32_t obj = player_obj(i);
            if (!is_ps2(i) || !obj || !own_v(i, va, 0, skinned) || !player_anim(obj, &bpa)) continue;
            if (skinned) {  // a scene (victory, results): her controller plays the scene's own motion data
                // not a body at a PSP player's own place while she plays a match motion (Emily's close-up after a point
                // showed Jun too); in the scenes her controller has the scene's motion (float rotations), and there the
                // figures may stand anywhere, also where a PSP player's position is
                if (other && !scene_motion(bpa.data[0])) continue;
                if (g_drawn[i] != g_flips + 1 || fmaxf(fabsf(wx - g_drawn_at[i][0]), fabsf(wz - g_drawn_at[i][1])) < 0.3f) { best = i; g_scene = 1; }
                continue;
            }
            if (g_flips + 1 - g_drawn[i] < 3 && fmaxf(fabsf(wx - g_drawn_at[i][0]), fabsf(wz - g_drawn_at[i][1])) < 1.2f) best = i;
        }
        // in a scene: a piece right at her body there is hers, known or not
        for (int i = 0; i < 4 && best < 0 && !skinned; i++)
            if (is_ps2(i) && g_drawn_sc[i] && g_flips + 1 - g_drawn[i] < 3 && fmaxf(fabsf(wx - g_drawn_at[i][0]), fabsf(wz - g_drawn_at[i][1])) < 0.35f) best = i;
    }
    if (best >= 0 && !skinned) {  // a part where a PSP player's body was just drawn, hers not: theirs (Emily's head in
        // her close-up after an ace: Jun, diagonal to her, is in the same place once mirrored)
        int theirs = 0;
        for (int k = 0; k < 8; k++)
            if (g_flips - g_obody_f[k] < 3 && fmaxf(fabsf(wx - g_obody[k][0]), fabsf(wz - g_obody[k][1])) < 0.6f) theirs = 1;
        if (theirs && (g_flips + 1 - g_drawn[best] >= 3 || fmaxf(fabsf(wx - g_drawn_at[best][0]), fabsf(wz - g_drawn_at[best][1])) > 0.6f)) return 0;
    }
    if (best >= 0) {
        if (!g_scene) own_v(best, va, 1, skinned);
        // head height only (hair, face): not the ball in her hand, which must stay free
        if (!skinned && !g_scene && g_ge.world[10] < -0.9f && !is_own_tex(tex) && !is_ball(tex)) g_own_tex[g_nown++ & 63] = tex;
        if (!skinned && g_ge.world[10] < -2.5f) return 0;
        // a part in her mirrored place belongs to the one diagonal to her (the opponent's hair vanished)
        if (!skinned && g_flips + 1 - g_drawn[best] < 3 && fmaxf(fabsf(wx - g_drawn_at[best][0]), fabsf(wz - g_drawn_at[best][1])) > 1.2f) return 0;
        if (skinned && g_drawn[best] != g_flips + 1) {
            g_drawn[best] = g_flips + 1; g_drawn_at[best][0] = wx; g_drawn_at[best][1] = wz;
            int sc = g_scene;
            g_drawn_sc[best] = sc;
            draw(best, &bpa);
            g_scene = 0;
        } else if (skinned && fmaxf(fabsf(wx - g_drawn_at[best][0]), fabsf(wz - g_drawn_at[best][1])) > 0.3f)
            return 0;  // another body: the receiver diagonal to her serve is in her mirrored place (Emily vanished)
        return 1;
    }
    if (!skinned && seen == 1 && !is_own_tex(tex)) g_free_tex[g_nfree++ & 127] = tex;  // far from all players: not a part
    return 0;
}
