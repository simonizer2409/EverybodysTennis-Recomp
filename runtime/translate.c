// Android: translates the game's program into machine code of the phone, at every start and from the user's own disc
// image. The app holds none of the game. The program is read as in tools/recomp.py (relocations, functions, jump tables),
// but instead of C it becomes ARM64 code right away, in memory; this takes about as long as the first loading screen.
//
// The code works on the same Ctx as the C code of the Windows version and calls the same runtime. Within a stretch without
// jumps the PSP's registers stay in registers of the phone; before every jump and call they are written back.
//   x19 Ctx, x20 g_mem, x21 table of runtime functions, x22 start of the code, w23 a condition or a jump target,
//   x24 image word -> code offset of functions and of the targets of jump tables, x25 g_poll_budget, w26 start of the image,
//   w27 its words, x28 g_vs_after_sp; w3-w7, w9-w15 and s2-s7, s16-s23 hold PSP registers, w0-w2, w8, w16, w17, s0 are free
#if defined(__ANDROID__) || defined(TR_TEST)
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "hle.h"
#include "log.h"

#define BASE 0x08810000u  // as in tools/recomp.py
typedef uint32_t u32;

// ---------------------------------------------------------------- the program (Module and Analyzer in recomp.py)
typedef struct { u32 at, tbl; int n; } Jt;
typedef struct { u32 at, nid; const char *lib; } Imp;
static struct {
    uint8_t *img; u32 size, words, entry, gp, ts, te, stub0, stub1;
    uint8_t *r32, *start, *jt_to;  // per word: a relocated pointer; a function starts here; a jump table leads here
    uint8_t *has_lo; u32 *lo;      // per word: full value of a LO16 instruction
    u32 rs[16], re[16]; int nr;    // where code is
    Jt *jt; int njt;
    u32 *fn; int nfn;              // functions, sorted
    u32 *exp; int nexp;
    Imp *imp; int nimp;
} P;

static u32 rd32(const void *p) { u32 v; memcpy(&v, p, 4); return v; }
static u32 rd16(const void *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static u32 W(u32 a) { u32 o = a - BASE; return o + 4 <= P.size ? rd32(P.img + o) : 0; }
static u32 IX(u32 a) { return (a - BASE) >> 2; }
static int is_r32(u32 a) { return a - BASE < P.size && !(a & 3) && P.r32[IX(a)]; }
#define OP(w) ((w) >> 26)
#define RS(w) ((w) >> 21 & 31)
#define RT(w) ((w) >> 16 & 31)
#define RD(w) ((w) >> 11 & 31)
#define SA(w) ((w) >> 6 & 31)
#define FN(w) ((w) & 63)
#define SIMM(w) ((int)(int16_t)(w))

static int in_text(u32 a) { for (int i = 0; i < P.nr; i++) if (a >= P.rs[i] && a < P.re[i]) return 1; return 0; }
static u32 range_end(u32 a) { for (int i = 0; i < P.nr; i++) if (a >= P.rs[i] && a < P.re[i]) return P.re[i]; return a; }

enum { K_NONE, K_B, K_BL, K_J, K_JAL, K_JR, K_JALR, K_BAL };  // BL: likely, the delay slot only counts when it jumps
static int branch_kind(u32 w, u32 pc, u32 *to) {
    u32 o = OP(w), r = RT(w);
    *to = pc + 4 + ((u32)SIMM(w) << 2);
    switch (o) {
    case 0: *to = 0; return FN(w) == 8 ? K_JR : FN(w) == 9 ? K_JALR : K_NONE;
    case 1: return r < 2 ? K_B : r < 4 ? K_BL : r >= 16 && r < 20 ? K_BAL : K_NONE;
    case 2: case 3: *to = (pc & 0xF0000000u) | (w & 0x3FFFFFF) << 2; return o == 2 ? K_J : K_JAL;
    case 4: case 5: case 6: case 7: return K_B;
    case 0x14: case 0x15: case 0x16: case 0x17: return K_BL;
    case 0x11: case 0x12: return RS(w) == 8 ? (w >> 17 & 1 ? K_BL : K_B) : K_NONE;
    }
    return K_NONE;
}

static int bad_elf(const char *why) { log_msg("translate: %s", why); return 0; }
static int load_elf(const uint8_t *d, u32 n) {
    if (n < 0x200 || rd16(d + 16) != 0xFFA0) return bad_elf("not a PSP program");
    u32 ph = rd32(d + 28), shoff = rd32(d + 32), nsh = rd16(d + 48), str = rd16(d + 50);
    if (ph + 64 > n || (uint64_t)shoff + 40 * nsh > n || str >= nsh) return bad_elf("damaged header");
    #define SH(i, k) rd32(d + shoff + 40 * (i) + 4 * (k))
    u32 names = SH(str, 4), text = 0, stub = 0, data = 0, info = 0;
    for (u32 i = 0; i < nsh; i++) {
        const char *s = (const char *)d + names + SH(i, 0);
        if (names + SH(i, 0) + 32 > n) continue;
        if (!strcmp(s, ".text")) text = i;
        if (!strcmp(s, ".sceStub.text")) stub = i;
        if (!strcmp(s, ".data")) data = i;
        if (!strcmp(s, ".rodata.sceModuleInfo")) info = i;
    }
    if (!text || !stub || !data || !info) return bad_elf("a section is missing");
    u32 foff = rd32(d + ph + 4), fsz = rd32(d + ph + 16);
    P.size = (rd32(d + ph + 20) + 3) & ~3u;
    if (P.size > 32u << 20 || fsz > P.size || (uint64_t)foff + fsz > n) return bad_elf("damaged segment");
    P.words = P.size / 4;
    P.img = calloc(1, P.size); P.r32 = calloc(1, P.words); P.start = calloc(1, P.words + 1); P.jt_to = calloc(1, P.words); P.has_lo = calloc(1, P.words); P.lo = calloc(P.words, 4);
    if (!P.img || !P.r32 || !P.start || !P.jt_to || !P.has_lo || !P.lo) return bad_elf("no memory");
    memcpy(P.img, d + foff, fsz);
    P.entry = rd32(d + 24) + BASE;
    P.ts = BASE + SH(text, 3); P.te = P.ts + SH(text, 5);
    P.stub0 = BASE + SH(stub, 3); P.stub1 = P.stub0 + SH(stub, 5);
    int have_hi = 0; u32 hi = 0;
    for (u32 i = 0; i < nsh; i++) if (SH(i, 1) == 0x700000A0u) for (u32 k = 0; k < SH(i, 5) / 8; k++) {
        u32 at = SH(i, 4) + 8 * k;
        if (at + 8 > n) return bad_elf("damaged relocations");
        u32 off = rd32(d + at), inf = rd32(d + at + 4), t = inf & 255;
        u32 a = rd32(d + ph + 32 * (inf >> 8 & 255) + 8) + off, rel = BASE + rd32(d + ph + 32 * (inf >> 16 & 255) + 8);
        if ((uint64_t)a + 4 > P.size || (rel & 0xFFFF)) return bad_elf("unknown relocation");
        u32 w = rd32(P.img + a), v = w;
        if (t == 2) { v = w + rel; P.r32[a / 4] = 1; }
        else if (t == 4) v = (w & 0xFC000000u) | ((((w & 0x3FFFFFF) << 2) + rel) >> 2 & 0x3FFFFFF);
        else if (t == 5) { v = (w & 0xFFFF0000u) | ((w + (rel >> 16)) & 0xFFFF); hi = w & 0xFFFF; have_hi = 1; }
        else if (t == 6) { if (have_hi) { P.has_lo[a / 4] = 1; P.lo[a / 4] = (hi << 16) + (u32)SIMM(w) + rel; } }
        else if (t != 0 && t != 7) return bad_elf("unknown relocation");
        memcpy(P.img + a, &v, 4);
    }
    u32 mi = BASE + SH(info, 3);
    #undef SH
    P.gp = W(mi + 32);
    u32 e0 = W(mi + 36), e1 = W(mi + 40), s0 = W(mi + 44), s1 = W(mi + 48);
    P.imp = calloc(1024, sizeof(Imp)); P.exp = calloc(1024, 4);
    for (u32 o = s0; o < s1 && o - BASE + 20 <= P.size;) {
        u32 l = P.img[o - BASE + 8], c = rd16(P.img + (o - BASE) + 10), nid = W(o + 12), f = W(o + 16);
        for (u32 k = 0; k < c && P.nimp < 1024; k++) P.imp[P.nimp++] = (Imp){ f + 8 * k, W(nid + 4 * k), (const char *)P.img + (W(o) - BASE) };
        if (!l) break;
        o += l * 4;
    }
    for (int i = 1; i < P.nimp; i++) for (int k = i; k && P.imp[k].at < P.imp[k - 1].at; k--) { Imp x = P.imp[k]; P.imp[k] = P.imp[k - 1]; P.imp[k - 1] = x; }
    for (u32 o = e0; o < e1 && o - BASE + 16 <= P.size;) {
        u32 l = P.img[o - BASE + 8], v = P.img[o - BASE + 9], c = rd16(P.img + (o - BASE) + 10), t = W(o + 12);
        for (u32 k = 0; k < c && P.nexp < 1024; k++) P.exp[P.nexp++] = W(t + 4 * (c + v) + 4 * k);
        if (!l) break;
        o += l * 4;
    }
    // some code of the static initialisers lies in .data
    P.rs[0] = P.ts; P.re[0] = P.te; P.nr = 1;
    u32 shd = shoff + 40 * data, d0 = BASE + rd32(d + shd + 12), d1 = d0 + rd32(d + shd + 20), cur = 0;
    if (d1 > BASE + P.size) d1 = BASE + P.size;
    for (u32 a = d0 & ~511u;; a += 512) {
        int good = 0, end = a >= d1 - 512;
        if (a < d0) continue;
        if (!end) {
            int s = 0;
            for (int i = 0; i < 128; i++) {
                u32 w = W(a + 4 * i), o = OP(w), f = FN(w);
                static const uint8_t os[] = { 9, 0x23, 0x2b, 0xf, 3, 2, 4, 5, 0xd, 0xc, 0xa, 0xb, 0x21, 0x25, 0x24, 0x20, 0x28, 0x29, 0x31, 0x39 }, fs[] = { 0x21, 0x25, 0x24, 0x2a, 0x2b, 0x23, 8, 9, 0xa, 0xb };
                if (!w) s += 1;
                else if (memchr(os, (int)o, sizeof(os)) || (!o && ((!SA(w) && memchr(fs, (int)f, sizeof(fs))) || f == 0 || f == 2 || f == 3))) s += 2;
            }
            good = s * 10 >= 9 * 256;
        }
        if (good && !cur) cur = a;
        else if (!good && cur) {
            u32 r0 = cur, r1 = end ? d1 : a, st = 0xFFFFFFFFu;
            cur = 0;
            if (r1 - r0 >= 0x400) {
                for (u32 i = 0; i < P.words; i++) if (P.r32[i]) { u32 v = rd32(P.img + 4 * i); if (v >= d0 && v < d1 && v >= r0 - 512 && v < r1 + 512 && v < st) st = v; }
                if (st != 0xFFFFFFFFu && P.nr < 16) {
                    u32 e = r1 + 512;
                    for (u32 x = st; x < e && x < d1; x += 4) if (is_r32(x)) { e = x; break; }
                    P.rs[P.nr] = st; P.re[P.nr++] = e;
                }
            }
        }
        if (end) break;
    }
    return 1;
}

static void find_jump_tables(void) {  // lw rY, %lo(table)(rX) ... jr rY
    P.jt = calloc(4096, sizeof(Jt));
    for (int r = 0; r < P.nr; r++) for (u32 pc = P.rs[r]; pc < P.re[r]; pc += 4) {
        u32 w = W(pc), reg = RS(w), tbl = 0;
        if (OP(w) || FN(w) != 8 || reg == 31) continue;
        int have = 0, count = -1;
        for (u32 b = 1; b < 24 && pc - 4 * b >= P.rs[r]; b++) {
            u32 a = pc - 4 * b, x = W(a), i = IX(a);
            if (!have && OP(x) == 0x23 && RT(x) == reg && P.has_lo[i]) { tbl = P.lo[i]; have = 1; }
            if (!have && OP(x) == 9 && P.has_lo[i] && is_r32(P.lo[i])) { tbl = P.lo[i]; have = 1; }
            if (OP(x) == 0xB && count < 0) count = (int)(x & 0xFFFF);
            if (have && count >= 0) break;
        }
        if (!have || !is_r32(tbl)) continue;
        int n = 0;
        while (is_r32(tbl + 4 * n) && (count < 0 || n < count) && in_text(W(tbl + 4 * n))) n++;
        if (n && P.njt < 4096) P.jt[P.njt++] = (Jt){ pc, tbl, n };
    }
    for (int i = 0; i < P.njt; i++) for (int k = 0; k < P.jt[i].n; k++) P.jt_to[IX(W(P.jt[i].tbl + 4 * k))] = 1;
}

static u32 func_end(int i) { u32 e = range_end(P.fn[i]); return i + 1 < P.nfn && P.fn[i + 1] < e ? P.fn[i + 1] : e; }
static void list_functions(void) {
    P.nfn = 0;
    for (u32 i = 0; i < P.words; i++) if (P.start[i]) P.fn[P.nfn++] = BASE + 4 * i;
}
static int split(u32 s, u32 e) {  // more starts within s..e: targets outside, and what follows a return nothing jumps across
    static u32 (*ed)[2]; static int cap;
    int n = 0, add = 0;
    u32 to;
    for (u32 pc = s; pc < e; pc += 4) {
        int k = branch_kind(W(pc), pc, &to);
        if (k == K_NONE || k == K_JR || k == K_JALR || k == K_JAL || k == K_BAL) continue;
        if (to < s || to >= e) { if (in_text(to) && !P.start[IX(to)]) P.start[IX(to)] = 1, add = 1; continue; }
        if (n == cap) ed = realloc(ed, sizeof(*ed) * (size_t)(cap = cap * 2 + 64));
        ed[n][0] = pc; ed[n++][1] = to;
    }
    for (u32 pc = s; pc + 8 < e; pc += 4) {
        u32 w = W(pc), cut = pc + 8;
        if (OP(w) || FN(w) != 8 || RS(w) != 31) continue;
        if (P.jt_to[IX(cut)]) continue;
        int x = 0;
        for (int i = 0; i < n && !x; i++) x = (ed[i][0] < cut) != (ed[i][1] < cut);
        for (int i = 0; i < P.njt && !x; i++) if (P.jt[i].at >= s && P.jt[i].at < e)
            for (int k = 0; k < P.jt[i].n && !x; k++) { u32 t = W(P.jt[i].tbl + 4 * k); if (t >= s && t < e) x = (t < cut) != (P.jt[i].at < cut); }
        if (x) continue;
        while (cut < e && !W(cut)) cut += 4;
        if (cut < e && !P.start[IX(cut)]) P.start[IX(cut)] = 1, add = 1;
        break;
    }
    return add;
}
static void find_functions(void) {
    find_jump_tables();
    #define START(a) do { u32 a_ = (a); if (in_text(a_)) P.start[IX(a_)] = 1; } while (0)
    START(P.entry);
    for (int i = 0; i < P.nexp; i++) START(P.exp[i]);
    for (int r = 0; r < P.nr; r++) {
        START(P.rs[r]);
        for (u32 pc = P.rs[r]; pc < P.re[r]; pc += 4) { u32 to; int k = branch_kind(W(pc), pc, &to); if (k == K_JAL || k == K_BAL) START(to); }
    }
    for (u32 i = 0; i < P.words; i++) {
        u32 v = rd32(P.img + 4 * i);
        if (P.r32[i] && !(v & 3) && in_text(v) && !P.jt_to[IX(v)]) START(v);
        v = P.lo[i];
        if (P.has_lo[i] && !(v & 3) && in_text(v) && !P.jt_to[IX(v)]) START(v);
    }
    P.fn = calloc(P.words, 4);
    uint8_t *done = calloc(1, P.words);  // a function that did not change since it was looked at has nothing new
    u32 *was = calloc(P.words, 4);
    for (int more = 1; more;) {
        more = 0;
        list_functions();
        for (int i = 0; i < P.nfn; i++) {
            u32 e = func_end(i), k = IX(P.fn[i]);
            if (done[k] && was[k] == e) continue;
            done[k] = 1; was[k] = e;
            more |= split(P.fn[i], e);
        }
    }
    free(done); free(was);
    list_functions();
}

// ---------------------------------------------------------------- ARM64 instructions
static u32 *C, *C_end;           // the code, where the next instruction goes
static u32 *C0;
static int tr_full;
static void I(u32 w) { if (C < C_end) *C++ = w; else tr_full = 1; }
enum { EQ, NE, HS, LO, MI, PL, VS, VC, HI, LS, GE, LT, GT, LE, AL };
#define R3(op, d, n, m) I((op) | (u32)(m) << 16 | (u32)(n) << 5 | (u32)(d))
#define ADD 0x0B000000u
#define SUB 0x4B000000u
#define AND 0x0A000000u
#define ORR 0x2A000000u
#define EOR 0x4A000000u
#define CMP(n, m) R3(0x6B000000u, 31, n, m)
#define MOV(d, m) R3(ORR, d, 31, m)
#define MOVX(d, m) R3(0xAA000000u, d, 31, m)
#define UBFM(d, n, r, s) I(0x53000000u | (u32)(r) << 16 | (u32)(s) << 10 | (u32)(n) << 5 | (u32)(d))
#define SBFM(d, n, r, s) I(0x13000000u | (u32)(r) << 16 | (u32)(s) << 10 | (u32)(n) << 5 | (u32)(d))
#define CSET(d, c) I(0x1A9F07E0u | (u32)((c) ^ 1) << 12 | (u32)(d))
#define CSEL(d, n, m, c) I(0x1A800000u | (u32)(m) << 16 | (u32)(c) << 12 | (u32)(n) << 5 | (u32)(d))
#define LDRX(t, n, o) I(0xF9400000u | (u32)(o) / 8 << 10 | (u32)(n) << 5 | (u32)(t))
#define LDRW(t, n, o) I(0xB9400000u | (u32)(o) / 4 << 10 | (u32)(n) << 5 | (u32)(t))
#define STRW(t, n, o) I(0xB9000000u | (u32)(o) / 4 << 10 | (u32)(n) << 5 | (u32)(t))
#define ENTER() (I(0xA9BF7BFDu))  // stp x29, x30, [sp, #-16]!
#define LEAVE() (I(0xA8C17BFDu))  // ldp x29, x30, [sp], #16
#define RETURN() (I(0xD65F03C0u))
static void movi(int d, u32 v) {
    if (!(v >> 16)) I(0x52800000u | v << 5 | (u32)d);
    else if (!(~v >> 16)) I(0x12800000u | (~v & 0xFFFF) << 5 | (u32)d);
    else { u32 l = v & 0xFFFF, h = v >> 16; if (l) { I(0x52800000u | l << 5 | (u32)d); I(0x72A00000u | h << 5 | (u32)d); } else I(0x52A00000u | h << 5 | (u32)d); }
}
static void addi(int d, int n, int v) {  // n: not the zero register
    if (v >= 0 && v < 4096) { if (v || d != n) I(0x11000000u | (u32)v << 10 | (u32)n << 5 | (u32)d); }
    else if (v < 0 && v > -4096) I(0x51000000u | (u32)-v << 10 | (u32)n << 5 | (u32)d);
    else { movi(16, (u32)v); R3(ADD, d, n, 16); }
}

// ---------------------------------------------------------------- where the PSP's registers are
enum { G_HI = 32, G_LO, G_FC, NG };
#define NPG 12
#define NPF 14
static const uint8_t pool_g[NPG] = { 3, 4, 5, 6, 7, 9, 10, 11, 12, 13, 14, 15 }, pool_f[NPF] = { 2, 3, 4, 5, 6, 7, 16, 17, 18, 19, 20, 21, 22, 23 };
typedef struct { int8_t g; uint8_t dirty; u32 used; } Slot;
typedef struct { Slot g[NPG], f[NPF]; } Regs;
static Regs R;
static u32 tick;
static u32 off_g(int g) { return g < 32 ? 4u * (u32)g : g == G_HI ? offsetof(Ctx, hi) : g == G_LO ? offsetof(Ctx, lo) : offsetof(Ctx, fpcond); }
#define OFF_F(r) ((u32)offsetof(Ctx, f) + 4u * (u32)(r))
#define STRF(t, r) I(0xBD000000u | OFF_F(r) / 4 << 10 | 19u << 5 | (u32)(t))
#define LDRF(t, r) I(0xBD400000u | OFF_F(r) / 4 << 10 | 19u << 5 | (u32)(t))
static void forget(void) { for (int i = 0; i < NPG; i++) R.g[i] = (Slot){ -1, 0, 0 }; for (int i = 0; i < NPF; i++) R.f[i] = (Slot){ -1, 0, 0 }; }
static void flush(void) {  // everything is in the Ctx again; what is in registers stays usable
    for (int i = 0; i < NPG; i++) if (R.g[i].dirty) { STRW(pool_g[i], 19, off_g(R.g[i].g)); R.g[i].dirty = 0; }
    for (int i = 0; i < NPF; i++) if (R.f[i].dirty) { STRF(pool_f[i], R.f[i].g); R.f[i].dirty = 0; }
}
static int slot(Slot *s, int n, int g, int *old) {
    int b = 0;
    for (int i = 0; i < n; i++) if (s[i].g == g) { s[i].used = ++tick; *old = 1; return i; }
    for (int i = 0; i < n; i++) if (s[i].g < 0) { b = i; goto found; } else if (s[i].used < s[b].used) b = i;
found:
    *old = 0;
    if (s[b].dirty) { if (s == R.g) STRW(pool_g[b], 19, off_g(s[b].g)); else STRF(pool_f[b], s[b].g); }
    s[b] = (Slot){ (int8_t)g, 0, ++tick };
    return b;
}
static int G(int g) { int o, i; if (!g) return 31; i = slot(R.g, NPG, g, &o); if (!o) LDRW(pool_g[i], 19, off_g(g)); return pool_g[i]; }  // to read
static int D(int g) { int o, i = slot(R.g, NPG, g, &o); R.g[i].dirty = 1; return pool_g[i]; }                                       // to write
static int F(int f) { int o, i = slot(R.f, NPF, f, &o); if (!o) LDRF(pool_f[i], f); return pool_f[i]; }
static int DF(int f) { int o, i = slot(R.f, NPF, f, &o); R.f[i].dirty = 1; return pool_f[i]; }

// ---------------------------------------------------------------- the runtime
static u32 h_lwl(u32 rt, u32 a) { return op_lwl(rt, a); }
static u32 h_lwr(u32 rt, u32 a) { return op_lwr(rt, a); }
static void h_swl(u32 a, u32 rt) { op_swl(a, rt); }
static void h_swr(u32 a, u32 rt) { op_swr(a, rt); }
static u32 h_cfc1(Ctx *c, int r) { return fpu_cfc1(c, r); }
static void h_ctc1(Ctx *c, int r, u32 v) { fpu_ctc1(c, r, v); }
static void h_cvtw(Ctx *c, int fd, int fs) { c->f[fd].u = fcvt_w(c, c->f[fs].f); }
static void h_after(Ctx *c) { if (g_vs_after_sp && c->r[29] >= g_vs_after_sp) versus_after(c); }
// HOOKS in tools/recomp.py, the same addresses and meaning
static void hk_net(Ctx *c) { memset(ADDR(c->r[4]), 0, 648); }
static void hk_portrait1(Ctx *c) { (void)c; hook_portrait(1); }
static void hk_portrait0(Ctx *c) { (void)c; hook_portrait(0); }
static void hk_face(Ctx *c) { ps2char_portrait(c->r[18], c->r[17], c->r[19]); }
enum { H_VFPU, H_CALL, H_UNKNOWN, H_BREAK, H_SYSCALL, H_POLL, H_HLE, H_LWL, H_LWR, H_SWL, H_SWR, H_CFC1, H_CTC1, H_CVTW, H_AFTER, H_VS, H_HOOK };
static const struct { u32 at; void (*fn)(Ctx *); } hooks[] = {
    { 0x0886BEFC, hook_aspect_x }, { 0x0886BF1C, hook_aspect }, { 0x088C23A8, hook_motion }, { 0x088CA2D4, hk_net },
    { 0x088A72F4, hk_portrait1 }, { 0x088A7394, hk_portrait0 }, { 0x088A73AC, hk_face },
    { 0x0899BEC0, hk_portrait1 }, { 0x0899C148, hk_portrait0 }, { 0x0899C370, hk_portrait0 },
};
#define NHOOK (int)(sizeof(hooks) / sizeof(hooks[0]))
static void *helpers[H_HOOK + NHOOK];
static void fill_helpers(void) {
    void *h[H_HOOK] = { vfpu_exec, call_addr, cpu_unknown, cpu_break, hle_syscall_raw, cpu_poll, hle_call, h_lwl, h_lwr, h_swl, h_swr, h_cfc1, h_ctc1, h_cvtw, h_after, versus_hit };
    memcpy(helpers, h, sizeof(h));
    for (int i = 0; i < NHOOK; i++) helpers[H_HOOK + i] = (void *)hooks[i].fn;
}
static void raw_call(int h) { LDRX(16, 21, 8 * h); I(0xD63F0200u); }  // blr x16
static void ctx_call(int h) { flush(); MOVX(0, 19); raw_call(h); forget(); }

static u32 o_ind, o_after;  // shared pieces: call the function at PSP address w23; h_after
static void branch_to(u32 op, u32 word) { I(op | ((word - (u32)(C - C0)) & 0x3FFFFFF)); }

typedef struct { u32 at, to; } Fix;
static Fix *fx_call, *fx_loc;  // branches to PSP addresses: functions, places in this function
static int nfc, cfc, nfl, cfl;
static void fix_add(Fix **f, int *n, int *cap, u32 at, u32 to) {
    if (*n == *cap) *f = realloc(*f, sizeof(Fix) * (size_t)(*cap = *cap * 2 + 256));
    (*f)[(*n)++] = (Fix){ at, to };
}
static void patch(u32 at, u32 to) {  // word offsets
    u32 *p = C0 + at, d = to - at;
    if ((*p & 0x7C000000u) == 0x14000000u) *p = (*p & 0xFC000000u) | (d & 0x3FFFFFF);
    else { if ((int)d >= 1 << 18 || (int)d < -(1 << 18)) tr_full = 1; *p = (*p & 0xFF00001Fu) | (d & 0x7FFFF) << 5; }
}
#define HERE ((u32)(C - C0))
#define TO_LOCAL(op, t) (fix_add(&fx_loc, &nfl, &cfl, HERE, t), I(op))

static int is_func(u32 a) { u32 i = IX(a); return !(a & 3) && a >= BASE && i < P.words && P.start[i]; }
static int is_stub(u32 a) { int lo = 0, hi = P.nimp - 1; while (lo <= hi) { int m = (lo + hi) / 2; if (P.imp[m].at == a) return 1; if (P.imp[m].at < a) lo = m + 1; else hi = m - 1; } return 0; }
static void call_to(u32 a, int tail) {  // the Ctx is up to date
    u32 op = tail ? 0x14000000u : 0x94000000u;
    int known = is_func(a) || is_stub(a);
    if (!known) movi(23, a);
    if (tail) LEAVE();
    if (known) { fix_add(&fx_call, &nfc, &cfc, HERE, a); I(op); }
    else branch_to(op, o_ind);
}

// ---------------------------------------------------------------- one instruction that does not jump
static void ea(u32 w) {  // w8: the address, x20 + x8 is the place
    int s = (int)RS(w), v = SIMM(w);
    if (!s) { movi(8, (u32)v & 0x1FFFFFFFu); return; }
    int n = G(s);
    if (v) { addi(8, n, v); n = 8; }
    I(0x12007000u | (u32)n << 5 | 8);  // and w8, n, #0x1FFFFFFF
}
static void ea_raw(int d, u32 w) { int s = (int)RS(w); if (!s) movi(d, (u32)SIMM(w)); else { int n = G(s); addi(d, n, SIMM(w)); if (!SIMM(w) && d == n) return; } }
#define MEM(op, t) I((op) | 8u << 16 | 20u << 5 | (u32)(t))
static void unknown(u32 w, u32 pc) { flush(); MOVX(0, 19); movi(1, w); movi(2, pc); raw_call(H_UNKNOWN); forget(); }
static void hilo(void) { int l = G(G_LO), h = G(G_HI); MOV(16, l); I(0xB3407C00u | 32u << 16 | (u32)h << 5 | 16); }  // x16 = hi:lo
static void set_hilo(int x) { MOV(D(G_LO), x); I(0xD360FC00u | (u32)x << 5 | (u32)D(G_HI)); }

static void fpu(u32 w, u32 pc) {
    int f = (int)RS(w), t = (int)RT(w), s = (int)RD(w), d = (int)SA(w), fn = (int)FN(w), a, b;
    if (f == 0) { if (t) { a = F(s); I(0x1E260000u | (u32)a << 5 | (u32)D(t)); } return; }
    if (f == 2) { flush(); MOVX(0, 19); movi(1, (u32)s); raw_call(H_CFC1); forget(); if (t) MOV(D(t), 0); return; }
    if (f == 4) { a = G(t); I(0x1E270000u | (u32)a << 5 | (u32)DF(s)); return; }
    if (f == 6) { a = G(t); flush(); MOV(2, a); MOVX(0, 19); movi(1, (u32)s); raw_call(H_CTC1); forget(); return; }
    if (f == 0x14 && fn == 0x20) { a = F(s); I(0x1E260000u | (u32)a << 5 | 16); I(0x1E220000u | 16u << 5 | (u32)DF(d)); return; }
    if (f == 0x10) {
        static const u32 two[4] = { 0x1E202800u, 0x1E203800u, 0x1E200800u, 0x1E201800u }, one[4] = { 0x1E21C000u, 0x1E20C000u, 0x1E204000u, 0x1E214000u };
        static const u32 cvt[4] = { 0x1E200000u, 0x1E380000u, 0x1E280000u, 0x1E300000u };  // nearest, zero, up, down
        if (fn < 4) { a = F(s); b = F(t); R3(two[fn], DF(d), a, b); return; }
        if (fn < 8) { a = F(s); I(one[fn - 4] | (u32)a << 5 | (u32)DF(d)); return; }
        if (fn >= 12 && fn < 16) {
            a = F(s);
            I(cvt[fn - 12] | (u32)a << 5 | 16);
            R3(0x1E202000u, 0, a, a);  // no number: the largest one
            movi(17, 0x7FFFFFFFu);
            CSEL(16, 17, 16, VS);
            I(0x1E270000u | 16u << 5 | (u32)DF(d));
            return;
        }
        if (fn == 0x24) { flush(); MOVX(0, 19); movi(1, (u32)d); movi(2, (u32)s); raw_call(H_CVTW); forget(); return; }
        if (fn >= 0x30) {
            static const uint8_t cc[8] = { AL, VS, EQ, EQ, MI, LT, LS, LE };
            int c = fn & 7;
            if (!c) { MOV(D(G_FC), 31); return; }
            a = F(s); b = F(t);
            R3(0x1E202000u, 0, a, b);
            if (c == 3) { CSET(16, EQ); CSET(17, VS); R3(ORR, D(G_FC), 16, 17); }
            else CSET(D(G_FC), cc[c]);
            return;
        }
    }
    unknown(w, pc);
}

static void simple(u32 w, u32 pc) {
    u32 o = OP(w), f = FN(w);
    int s = (int)RS(w), t = (int)RT(w), d = (int)RD(w), h = (int)SA(w), a, b;
    if (!w) return;
    if (o == 0) {
        static const uint8_t alu[] = { 0, 2, 3, 4, 6, 7, 0xA, 0xB, 0x10, 0x12, 0x16, 0x17, 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x2A, 0x2B, 0x2C, 0x2D };
        if (!d && (f == 0 || memchr(alu, (int)f, sizeof(alu)))) return;
        switch (f) {
        case 0: a = G(t); b = D(d); if (h) UBFM(b, a, 32 - h, 31 - h); else MOV(b, a); return;
        case 2: a = G(t); b = D(d); if (s == 1) I(0x13800000u | (u32)a << 16 | (u32)h << 10 | (u32)a << 5 | (u32)b); else UBFM(b, a, h, 31); return;
        case 3: a = G(t); SBFM(D(d), a, h, 31); return;
        case 4: a = G(t); b = G(s); R3(0x1AC02000u, D(d), a, b); return;
        case 6: a = G(t); b = G(s); R3(h == 1 ? 0x1AC02C00u : 0x1AC02400u, D(d), a, b); return;
        case 7: a = G(t); b = G(s); R3(0x1AC02800u, D(d), a, b); return;
        case 0xA: case 0xB: { a = G(s); b = G(t); int old = G(d); CMP(b, 31); CSEL(D(d), a, old, f == 0xA ? EQ : NE); return; }
        case 0xC: flush(); MOVX(0, 19); movi(1, w >> 6 & 0xFFFFF); movi(2, pc); raw_call(H_SYSCALL); forget(); return;
        case 0xD: flush(); MOVX(0, 19); movi(1, pc); raw_call(H_BREAK); forget(); return;
        case 0xF: return;
        case 0x10: a = G(G_HI); MOV(D(d), a); return;
        case 0x11: a = G(s); MOV(D(G_HI), a); return;
        case 0x12: a = G(G_LO); MOV(D(d), a); return;
        case 0x13: a = G(s); MOV(D(G_LO), a); return;
        case 0x16: a = G(s); I(0x5AC01000u | (u32)a << 5 | (u32)D(d)); return;
        case 0x17: a = G(s); R3(0x2A200000u, 16, 31, a); I(0x5AC01000u | 16u << 5 | (u32)D(d)); return;
        case 0x18: a = G(s); b = G(t); R3(0x9B207C00u, 17, a, b); set_hilo(17); return;
        case 0x19: a = G(s); b = G(t); R3(0x9BA07C00u, 17, a, b); set_hilo(17); return;
        case 0x1C: case 0x1D: case 0x2E: case 0x2F:
            hilo(); a = G(s); b = G(t);
            R3((f == 0x1C ? 0x9B200000u : f == 0x1D ? 0x9BA00000u : f == 0x2E ? 0x9B208000u : 0x9BA08000u) | 16u << 10, 17, a, b);
            set_hilo(17);
            return;
        case 0x1A: case 0x1B:
            a = G(s); b = G(t);
            R3(f == 0x1A ? 0x1AC00C00u : 0x1AC00800u, 16, a, b);
            I(0x1B008000u | (u32)b << 16 | (u32)a << 10 | 16u << 5 | 17);  // the rest; by 0 it is a
            if (f == 0x1A) { I(0x35000000u | 4u << 5 | (u32)b); UBFM(16, a, 31, 31); UBFM(16, 16, 31, 30); I(0x51000400u | 16u << 5 | 16); }
            else { I(0x35000000u | 2u << 5 | (u32)b); I(0x12800000u | 16); }
            MOV(D(G_LO), 16); MOV(D(G_HI), 17);
            return;
        case 0x20: case 0x21: a = G(s); b = G(t); R3(ADD, D(d), a, b); return;
        case 0x22: case 0x23: a = G(s); b = G(t); R3(SUB, D(d), a, b); return;
        case 0x24: a = G(s); b = G(t); R3(AND, D(d), a, b); return;
        case 0x25: a = G(s); b = G(t); R3(ORR, D(d), a, b); return;
        case 0x26: a = G(s); b = G(t); R3(EOR, D(d), a, b); return;
        case 0x27: a = G(s); b = G(t); R3(ORR, 16, a, b); R3(0x2A200000u, D(d), 31, 16); return;
        case 0x2A: case 0x2B: a = G(s); b = G(t); CMP(a, b); CSET(D(d), f == 0x2A ? LT : LO); return;
        case 0x2C: case 0x2D: a = G(s); b = G(t); CMP(a, b); CSEL(D(d), a, b, f == 0x2C ? GT : LT); return;
        }
        unknown(w, pc);
        return;
    }
    if (o >= 8 && o < 16) {
        int v = SIMM(w);
        u32 u = w & 0xFFFF;
        if (!t) return;
        if (o == 15) { movi(D(t), u << 16); return; }
        if (o < 10) { if (!s) movi(D(t), (u32)v); else { a = G(s); addi(D(t), a, v); } return; }
        a = G(s);
        if (o < 12) {
            if (s && v >= 0 && v < 4096) I(0x7100001Fu | (u32)v << 10 | (u32)a << 5);
            else if (s && v < 0 && v > -4096) I(0x3100001Fu | (u32)-v << 10 | (u32)a << 5);
            else { movi(16, (u32)v); CMP(a, 16); }
            CSET(D(t), o == 10 ? LT : LO);
            return;
        }
        if (o == 12 && u && !(u & (u + 1))) { I(0x12000000u | (u32)(31 - __builtin_clz(u)) << 10 | (u32)a << 5 | (u32)D(t)); return; }
        movi(16, u);
        R3(o == 12 ? AND : o == 13 ? ORR : EOR, D(t), a, 16);
        return;
    }
    switch (o) {
    case 0x10: case 0x1C: case 0x2F: return;
    case 0x11: fpu(w, pc); return;
    case 0x1F:
        if (f == 0) { if (!t) return; int e = h + d; a = G(s); UBFM(D(t), a, h, e > 31 ? 31 : e); return; }
        if (f == 4 && d >= h) { if (!t) return; a = G(s); G(t); I(0x33000000u | (u32)((32 - h) & 31) << 16 | (u32)(d - h) << 10 | (u32)a << 5 | (u32)D(t)); return; }
        if (f == 0x20) {
            static const struct { uint8_t h; u32 op; } x[] = { { 0x10, 0x13001C00u }, { 0x18, 0x13003C00u }, { 2, 0x5AC00400u }, { 3, 0x5AC00800u }, { 0x14, 0x5AC00000u } };
            for (int i = 0; i < 5; i++) if (x[i].h == h) { if (d) { a = G(t); I(x[i].op | (u32)a << 5 | (u32)D(d)); } return; }
        }
        unknown(w, pc);
        return;
    case 0x20: case 0x21: case 0x23: case 0x24: case 0x25: case 0x30:
        if (!t) return;
        ea(w);
        MEM(o == 0x20 ? 0x38E06800u : o == 0x21 ? 0x78E06800u : o == 0x24 ? 0x38606800u : o == 0x25 ? 0x78606800u : 0xB8606800u, D(t));
        return;
    case 0x22: case 0x26: a = G(t); flush(); ea_raw(1, w); MOV(0, a); raw_call(o == 0x22 ? H_LWL : H_LWR); forget(); if (t) MOV(D(t), 0); return;
    case 0x2A: case 0x2E: a = G(t); flush(); ea_raw(0, w); MOV(1, a); raw_call(o == 0x2A ? H_SWL : H_SWR); forget(); return;
    case 0x28: case 0x29: case 0x2B: case 0x38:
        ea(w); a = G(t);
        MEM(o == 0x28 ? 0x38206800u : o == 0x29 ? 0x78206800u : 0xB8206800u, a);
        if (o == 0x38 && t) movi(D(t), 1);
        return;
    case 0x31: ea(w); MEM(0xBC606800u, DF(t)); return;
    case 0x39: ea(w); a = F(t); MEM(0xBC206800u, a); return;
    case 0x12: case 0x18: case 0x19: case 0x1B: case 0x32: case 0x34: case 0x35: case 0x36: case 0x37: case 0x3A: case 0x3C: case 0x3D: case 0x3E: case 0x3F:
        flush(); MOVX(0, 19); movi(1, w); raw_call(H_VFPU); forget(); return;
    }
    unknown(w, pc);
}

// ---------------------------------------------------------------- jumps
// may w (a delay slot) come before the condition of b is looked at?
static int independent(u32 w, u32 b) {
    u32 o = OP(w), f = FN(w);
    int d = -1;
    if (!w) return 1;
    if (o == 0) { if (f == 0xC || f == 0xD) return 0; d = (int)RD(w); if (f == 0x11 || f == 0x13 || (f >= 0x18 && f < 0x1E) || f == 0x2E || f == 0x2F) d = -1; }
    else if ((o >= 8 && o < 16) || (o >= 0x20 && o < 0x27) || o == 0x30 || o == 0x38) d = (int)RT(w);
    else if (o == 0x11) { if (RS(w) == 6 || (RS(w) == 16 && f >= 0x30)) return OP(b) != 0x11; if (RS(w) == 0 || RS(w) == 2) d = (int)RT(w); }
    else if (o == 0x1F) d = f == 0x20 ? (int)RD(w) : (int)RT(w);
    else if (o != 0x28 && o != 0x29 && o != 0x2B && o != 0x2A && o != 0x2E && o != 0x31 && o != 0x39) return 0;
    if (OP(b) == 0x11 || OP(b) == 0x12) return 1;
    return d <= 0 || (d != (int)RS(b) && !((OP(b) & 0x2E) == 4 && d == (int)RT(b)));
}
// the instruction that jumps if the condition of w holds (or not); before it everything is written back
static u32 cond_jump(u32 w, int yes) {
    u32 o = OP(w);
    int s = (int)RS(w), t = (int)RT(w), a, b, c;
    if (o == 4 || o == 5 || o == 0x14 || o == 0x15) {
        int ne = (o & 1) == (u32)yes;
        a = G(s); b = G(t);
        flush();
        if (!t || !s) return (ne ? 0x35000000u : 0x34000000u) | (u32)(t ? b : a);
        CMP(a, b);
        return 0x54000000u | (u32)(ne ? NE : EQ);
    }
    if (o == 0x11 || o == 0x12) {
        int on = o == 0x11 ? t & 1 : (int)(w >> 16 & 1);
        if (o == 0x11) a = G(G_FC);
        else { LDRW(16, 19, offsetof(Ctx, vctrl) + 12); a = 16; int cc = (int)(w >> 18 & 7); UBFM(16, 16, cc, cc); }
        flush();
        return (on == yes ? 0x35000000u : 0x34000000u) | (u32)a;
    }
    c = o == 1 ? (t & 1 ? GE : LT) : (o & 0xF) == 6 ? LE : GT;
    a = G(s);
    flush();
    CMP(a, 31);
    return 0x54000000u | (u32)(yes ? c : c ^ 1);
}
static void cond_set(u32 w) {  // w23 = the condition
    u32 j = cond_jump(w, 1);
    if (j >> 24 == 0x54) CSET(23, j & 15);
    else { CMP((int)(j & 31), 31); CSET(23, j >> 24 == 0x35 ? NE : EQ); }
}
static void poll(void) {
    LDRW(16, 25, 0);
    I(0x71000400u | 16u << 5 | 16);  // subs
    STRW(16, 25, 0);
    I(0x54000000u | 4u << 5 | PL);
    MOVX(0, 19); raw_call(H_POLL);
}

static u32 *where;    // image word -> word of the code (functions and labels)
static uint8_t *label;
static u32 *lab_at;   // image word -> word of the code, labels of all functions

static void function(u32 s, u32 e) {
    u32 to;
    for (u32 pc = s; pc < e; pc += 4) {
        int k = branch_kind(W(pc), pc, &to);
        if (k != K_NONE && k != K_JAL && k != K_BAL && k != K_JR && k != K_JALR && to >= s && to < e) label[IX(to)] = 1;
    }
    int j0 = 0, j1 = P.njt;  // tables in order of address (per stretch of code)
    for (int i = j0; i < j1; i++) if (P.jt[i].at >= s && P.jt[i].at < e)
        for (int k = 0; k < P.jt[i].n; k++) { u32 t = W(P.jt[i].tbl + 4 * k); if (t >= s && t < e) label[IX(t)] = 1; }
    nfl = 0;
    // for calls from C: the pointer in FuncEntry
    I(0x10000050u);  // adr x16, body
    branch_to(0x14000000u, 0);
    where[IX(s)] = HERE;
    ENTER();
    LDRW(16, 28, 0);
    I(0x34000000u | 2u << 5 | 16);
    branch_to(0x94000000u, o_after);
    if (VS_HOOK(s)) { MOVX(0, 19); movi(1, s); raw_call(H_VS); }
    forget();
    int dead = 0;
    for (u32 pc = s; pc < e;) {
        u32 w = W(pc);
        if (label[IX(pc)]) { flush(); forget(); lab_at[IX(pc)] = HERE; dead = 0; }
        int k = branch_kind(w, pc, &to);
        if (k == K_NONE) {
            simple(w, pc);
            for (int i = 0; i < NHOOK; i++) if (hooks[i].at == pc) ctx_call(H_HOOK + i);
            pc += 4;
            continue;
        }
        u32 dw = W(pc + 4), dto;
        if (branch_kind(dw, pc + 4, &dto) != K_NONE) dw = 0;  // a jump in a delay slot: ignored, as in recomp.py
        int local = to >= s && to < e, back = local && to <= pc;
        if (k == K_B || k == K_BAL) {
            u32 j;
            int direct = k == K_B && local && !back;
            if (independent(dw, w)) { simple(dw, pc + 4); j = cond_jump(w, direct); }
            else { cond_set(w); simple(dw, pc + 4); flush(); j = (direct ? 0x35000000u : 0x34000000u) | 23; }
            if (direct) TO_LOCAL(j, to);
            else {
                u32 at = HERE;
                I(j);
                if (k == K_BAL) { movi(16, pc + 8); STRW(16, 19, off_g(31)); call_to(to, 0); }
                else if (local) { poll(); TO_LOCAL(0x14000000u, to); }
                else call_to(to, 1);
                patch(at, HERE);
                if (k == K_BAL) forget();
            }
        } else if (k == K_BL) {
            u32 at, j = cond_jump(w, 0);
            Regs keep = R;
            at = HERE;
            I(j);
            simple(dw, pc + 4);
            flush();
            if (local) { if (back) poll(); TO_LOCAL(0x14000000u, to); } else call_to(to, 1);
            patch(at, HERE);
            R = keep;
        } else if (k == K_J) {
            simple(dw, pc + 4);
            flush();
            if (local) { if (back) poll(); TO_LOCAL(0x14000000u, to); } else call_to(to, 1);
            forget(); dead = 1;
        } else if (k == K_JAL) {
            simple(dw, pc + 4);
            movi(D(31), pc + 8);
            flush();
            call_to(to, 0);
            forget();
        } else if (k == K_JR && RS(w) == 31) {
            simple(dw, pc + 4);
            flush();
            LEAVE(); RETURN();
            forget(); dead = 1;
        } else {
            int a = G((int)RS(w)), link = (int)RD(w);
            MOV(23, a);
            simple(dw, pc + 4);
            if (k == K_JALR) {
                if (link) movi(D(link), pc + 8);
                flush();
                branch_to(0x94000000u, o_ind);
            } else {
                flush();
                int jt = 0;
                for (int i = j0; i < j1; i++) jt |= P.jt[i].at == pc;
                if (jt) {  // the places in this function
                    movi(16, s);
                    R3(SUB, 17, 23, 16);
                    movi(16, e - s);
                    CMP(17, 16);
                    I(0x54000000u | 6u << 5 | HS);
                    R3(SUB, 17, 23, 26);
                    I(0xB8605800u | 0u);  // placeholder, set below
                    C[-1] = 0x53027E31u;  // lsr w17, w17, #2
                    I(0xB8715B11u);       // ldr w17, [x24, w17, uxtw #2]
                    I(0x8B3142D0u);       // add x16, x22, w17, uxtw
                    I(0xD61F0200u);       // br x16
                }
                LEAVE();
                branch_to(0x14000000u, o_ind);
                dead = 1;
            }
            forget();
        }
        if (label[IX(pc + 4)] && pc + 4 < e) {  // something jumps to the delay slot itself
            u32 at = HERE;
            flush();
            at = HERE;
            I(0x14000000u);
            forget();
            lab_at[IX(pc + 4)] = HERE;
            simple(dw, pc + 4);
            flush();
            patch(at, HERE);
            forget();
            dead = 0;
        }
        pc += 8;
    }
    if (!dead) { flush(); call_to(e, 1); }
    for (int i = 0; i < nfl; i++) patch(fx_loc[i].at, lab_at[IX(fx_loc[i].to)]);
}

static void shared(const void *lits) {  // the first word of the code: C calls a function, x0 Ctx, x16 its code
    I(0xA9BA7BFDu);  // stp x29, x30, [sp, #-96]!
    I(0xA90153F3u); I(0xA9025BF5u); I(0xA90363F7u); I(0xA9046BF9u); I(0xA90573FBu);
    MOVX(19, 0);
    uint64_t p = (uint64_t)(uintptr_t)lits;  // x17
    for (int i = 0; i < 4; i++) I((i ? 0xF2800000u : 0xD2800000u) | (u32)i << 21 | (u32)(p >> 16 * i & 0xFFFF) << 5 | 17);
    LDRX(20, 17, 0); LDRX(21, 17, 8); LDRX(22, 17, 16); LDRX(24, 17, 24); LDRX(25, 17, 32); LDRX(28, 17, 40);
    movi(26, BASE); movi(27, P.words);
    I(0xD63F0200u);
    I(0xA94153F3u); I(0xA9425BF5u); I(0xA94363F7u); I(0xA9446BF9u); I(0xA94573FBu);
    I(0xA8C67BFDu);  // ldp x29, x30, [sp], #96
    RETURN();
    o_ind = HERE;    // function at the PSP address w23
    I(0x12006C00u | 23u << 5 | 16);  // and w16, w23, #0x0FFFFFFF
    R3(SUB, 16, 16, 26);
    UBFM(16, 16, 2, 31);
    CMP(16, 27);
    I(0x54000000u | 5u << 5 | HS);
    I(0xB8705B11u);                  // ldr w17, [x24, w16, uxtw #2]
    I(0x34000000u | 3u << 5 | 17);
    I(0x8B3142D0u);                  // add x16, x22, w17, uxtw
    I(0xD61F0200u);                  // br x16
    ENTER(); MOVX(0, 19); MOV(1, 23); raw_call(H_CALL); LEAVE(); RETURN();  // tells what is missing
    o_after = HERE;
    ENTER(); MOVX(0, 19); raw_call(H_AFTER); LEAVE(); RETURN();
}

static struct { void *mem, *help, *code, *where; int32_t *poll; u32 *after; } lits;
static FuncEntry *table; static int ntable;
static HleImport *imports;

// the code for P into mem; 0 if it does not fit
static int generate(void *mem, size_t bytes) {
    C0 = C = mem; C_end = C0 + bytes / 4; tr_full = 0; nfc = 0;
    where = calloc(P.words + 1, 4); label = calloc(1, P.words + 2); lab_at = calloc(P.words + 1, 4);
    table = calloc((size_t)P.nfn + (size_t)P.nimp, sizeof(FuncEntry));
    imports = calloc((size_t)P.nimp + 1, sizeof(HleImport));
    fill_helpers();
    shared(&lits);
    for (int i = 0; i < P.nfn; i++) function(P.fn[i], func_end(i));
    for (int i = 0; i < P.nimp; i++) {
        I(0x10000050u); branch_to(0x14000000u, 0);
        where[IX(P.imp[i].at)] = HERE;
        ENTER(); MOVX(0, 19); movi(1, (u32)i); raw_call(H_HLE); LEAVE(); RETURN();
        char *nm = malloc(strlen(P.imp[i].lib) + 12);
        sprintf(nm, "%s_%08X", P.imp[i].lib, P.imp[i].nid);
        imports[i].stub = P.imp[i].at; imports[i].lib = P.imp[i].lib; imports[i].nid = P.imp[i].nid; imports[i].name = nm;
    }
    if (tr_full) return 0;
    for (int i = 0; i < nfc; i++) patch(fx_call[i].at, where[IX(fx_call[i].to)]);
    ntable = 0;
    for (u32 i = 0; i < P.words; i++) if (where[i]) table[ntable++] = (FuncEntry){ BASE + 4 * i, (GuestFn)(void *)(C0 + where[i] - 2) };
    // one table for both: a function never starts at the target of a jump table (find_functions)
    for (u32 i = 0; i < P.words; i++) { if (!where[i] && P.jt_to[i]) where[i] = lab_at[i]; where[i] *= 4; }
    lits.mem = g_mem; lits.help = helpers; lits.code = C0; lits.where = where; lits.poll = &g_poll_budget; lits.after = &g_vs_after_sp;
    free(label); free(lab_at); free(fx_call); free(fx_loc);
    label = NULL; lab_at = NULL; fx_call = fx_loc = NULL; cfc = cfl = 0;
    return !tr_full;
}

#ifndef TR_TEST
// ---------------------------------------------------------------- the program on the disc
#include <sys/mman.h>
#include <time.h>
static uint8_t as[256], ai[256]; static u32 at_[4][256];
static uint8_t xt(uint8_t a) { return (uint8_t)(a << 1 ^ (a & 128 ? 27 : 0)); }
static uint8_t gm(uint8_t a, int b) { uint8_t r = 0; for (; b; b >>= 1, a = xt(a)) if (b & 1) r ^= a; return r; }
static int aes_cbc_decrypt(const uint8_t key[16], uint8_t *buf, size_t len) {
    if (!as[0]) {
        uint8_t p = 1, q = 1;
        do {
            p ^= xt(p);
            q ^= (uint8_t)(q << 1); q ^= (uint8_t)(q << 2); q ^= (uint8_t)(q << 4); if (q & 128) q ^= 9;
            uint8_t x = q;
            for (int k = 1; k < 5; k++) x ^= (uint8_t)(q << k | q >> (8 - k));
            as[p] = x ^ 0x63;
        } while (p != 1);
        as[0] = 0x63;
        for (int i = 0; i < 256; i++) ai[as[i]] = (uint8_t)i;
        for (int i = 0; i < 256; i++) {
            uint8_t s = ai[i];
            u32 v = (u32)gm(s, 14) | (u32)gm(s, 9) << 8 | (u32)gm(s, 13) << 16 | (u32)gm(s, 11) << 24;
            for (int k = 0; k < 4; k++) { at_[k][i] = v; v = v << 8 | v >> 24; }
        }
    }
    u32 rk[44];
    memcpy(rk, key, 16);
    uint8_t rc = 1;
    for (int i = 4; i < 44; i++) {
        u32 t = rk[i - 1];
        if (!(i & 3)) { t = t >> 8 | t << 24; t = as[t & 255] | (u32)as[t >> 8 & 255] << 8 | (u32)as[t >> 16 & 255] << 16 | (u32)as[t >> 24] << 24; t ^= rc; rc = xt(rc); }
        rk[i] = rk[i - 4] ^ t;
    }
    for (int i = 4; i < 40; i++) { u32 t = rk[i]; rk[i] = at_[0][as[t & 255]] ^ at_[1][as[t >> 8 & 255]] ^ at_[2][as[t >> 16 & 255]] ^ at_[3][as[t >> 24]]; }
    u32 iv[4] = { 0 };
    for (size_t p = 0; p + 16 <= len; p += 16) {
        u32 in[4], a[4], b[4];
        memcpy(in, buf + p, 16);
        for (int i = 0; i < 4; i++) a[i] = in[i] ^ rk[40 + i];
        for (int r = 9; r; r--) {
            for (int i = 0; i < 4; i++) b[i] = at_[0][a[i] & 255] ^ at_[1][a[(i + 3) & 3] >> 8 & 255] ^ at_[2][a[(i + 2) & 3] >> 16 & 255] ^ at_[3][a[(i + 1) & 3] >> 24] ^ rk[4 * r + i];
            memcpy(a, b, 16);
        }
        for (int i = 0; i < 4; i++) b[i] = (ai[a[i] & 255] | (u32)ai[a[(i + 3) & 3] >> 8 & 255] << 8 | (u32)ai[a[(i + 2) & 3] >> 16 & 255] << 16 | (u32)ai[a[(i + 1) & 3] >> 24] << 24) ^ rk[i] ^ iv[i];
        memcpy(buf + p, b, 16);
        memcpy(iv, in, 16);
    }
    return 1;
}
#define ROL(x, n) ((x) << (n) | (x) >> (32 - (n)))
static int sha1(const uint8_t *const parts[], const size_t lens[], int n, uint8_t out[20]) {  // a few hundred bytes
    uint8_t m[1024] = { 0 };
    size_t l = 0;
    for (int i = 0; i < n; i++) { if (l + lens[i] > sizeof(m) - 72) return 0; memcpy(m + l, parts[i], lens[i]); l += lens[i]; }
    size_t all = (l + 72) / 64 * 64;
    m[l] = 0x80;
    for (int i = 0; i < 4; i++) m[all - 1 - (size_t)i] = (uint8_t)(l * 8 >> 8 * i);
    u32 h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 }, w[80];
    for (size_t p = 0; p < all; p += 64) {
        for (int i = 0; i < 16; i++) w[i] = __builtin_bswap32(rd32(m + p + 4 * i));
        for (int i = 16; i < 80; i++) w[i] = ROL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            u32 f = i < 20 ? ((b & c) | (~b & d)) + 0x5A827999 : i < 40 ? (b ^ c ^ d) + 0x6ED9EBA1 : i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDC : (b ^ c ^ d) + 0xCA62C1D6;
            u32 t = ROL(a, 5) + f + e + w[i];
            e = d; d = c; c = ROL(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (int i = 0; i < 5; i++) { u32 v = __builtin_bswap32(h[i]); memcpy(out + 4 * i, &v, 4); }
    return 1;
}
#include "eboot.inc"
static u32 crc32_of(const uint8_t *d, u32 n) { u32 c = ~0u; while (n--) { c ^= *d++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xEDB88320u : 0); } return ~c; }
#define ELF_SIZE 4179844u  // the program of the European disc, the only version the addresses in this repo fit
#define ELF_CRC 0xB5240F10u

const HleImport *g_imports;
int g_num_imports;
const FuncEntry *g_functable;
int g_functable_count;
uint32_t g_mod_base, g_mod_size, g_mod_entry, g_mod_gp, g_mod_text_start, g_mod_text_end;
uint8_t *io_load_disc_path(const char *psp_path, uint32_t *size_out);

static double ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1e3 + t.tv_nsec / 1e6; }
// after io_init: reads the program from the disc, puts its image into the memory of the game and makes the code for it
void translate_game(void) {
    double t0 = ms();
    u32 n = 0, en = 0;
    int err = 0;
    uint8_t *f = io_load_disc_path("disc0:/PSP_GAME/SYSDIR/EBOOT.BIN", &n);
    if (!f) fatal("The game's program is missing on the disc image.");
    uint8_t *elf = eboot_decrypt(f, n, &en, &err);
    free(f);
    if (!elf) fatal("The game's program cannot be read (%d). The disc image is damaged or another version; the European disc UCES01420 is needed.", err);
    u32 crc = crc32_of(elf, en);
    double t1 = ms();
    if (crc != ELF_CRC || en != ELF_SIZE) fatal("The disc image is damaged or another version (%08X); the European disc UCES01420 is needed.", crc);
    if (!load_elf(elf, en)) fatal("The game's program cannot be read.");
    free(elf);
    find_functions();
    double t2 = ms();
    size_t room = 48u << 20;
    void *m = mmap(NULL, room, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (m == MAP_FAILED || !generate(m, room)) fatal("The game could not be translated (no memory).");
    size_t used = ((size_t)HERE * 4 + 65535) & ~(size_t)65535;
    munmap((char *)m + used, room - used);
    if (mprotect(m, used, PROT_READ | PROT_EXEC)) fatal("This phone does not let the app run the translated game.");
    __builtin___clear_cache((char *)m, (char *)m + used);
    memcpy(ADDR(BASE), P.img, P.size);
    g_imports = imports; g_num_imports = P.nimp; g_functable = table; g_functable_count = ntable;
    g_mod_base = BASE; g_mod_size = P.size; g_mod_entry = P.entry; g_mod_gp = P.gp; g_mod_text_start = P.ts; g_mod_text_end = P.te;
    free(P.r32); free(P.start); free(P.jt_to); free(P.has_lo); free(P.lo); free(P.jt); free(P.exp);  // P.img holds the names of the imports
    log_msg("translate: %u bytes crc %08X, %d functions, %d jump tables, %d imports, %.1f MB of code; read %.0f, looked through %.0f, made %.0f ms", en, crc, P.nfn, P.njt, P.nimp,
            (double)HERE * 4 / 1048576, t1 - t0, t2 - t1, ms() - t2);
}
#endif
#endif
