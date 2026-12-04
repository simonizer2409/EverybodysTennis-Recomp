// Reads disc images in CHD format (version 5, as written by `chdman createdvd`) without unpacking them first.
// Compression: zlib, lzma, huff, flac. Not supported: parent files, zstd and the CD variants.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "chd.h"
#ifdef _WIN32
#define fseek64 _fseeki64
#else
#define fseek64(f, o, w) fseeko(f, (off_t)(o), w)
#endif

enum { NONE = 4, SELF = 5, PARENT = 6, ZERO = 7 };
enum { SLOTS = 128 };

typedef struct { uint64_t off; uint32_t len; uint16_t crc; uint8_t type; } Ent;
typedef struct { uint16_t sym; uint8_t len; } HEnt;

struct Chd {
    FILE *f;
    char codec[4][5];
    uint64_t size;
    uint32_t hunk, count;
    int packed;
    Ent *map;
    uint8_t *src, *cache;
    uint32_t have[SLOTS];      // number of the hunk in each place of the cache + 1
    uint16_t prob[1860 + (768 << 3)];
    HEnt table[1 << 16];
};

static uint32_t be(const uint8_t *p, int n) { uint32_t v = 0; while (n--) v = v << 8 | *p++; return v; }
static uint64_t be64(const uint8_t *p) { return (uint64_t)be(p, 4) << 32 | be(p + 4, 4); }

static uint16_t g_crc[256];
static uint16_t crc16(const uint8_t *p, uint32_t n) {
    uint16_t c = 0xFFFF;
    while (n--) c = (uint16_t)(c << 8) ^ g_crc[(c >> 8) ^ *p++];
    return c;
}

// ---------------------------------------------------------------- bits, highest first
typedef struct { const uint8_t *p; uint64_t pos, end; } Bits;
static uint32_t peek(const Bits *b, int n) {
    uint64_t v = 0, at = b->pos >> 3;
    for (int i = 0; i < 5; i++) v = v << 8 | (at + i < b->end >> 3 ? b->p[at + i] : 0);
    return n ? (uint32_t)(v >> (40 - (b->pos & 7) - n)) & (uint32_t)((1ull << n) - 1) : 0;
}
static uint32_t bits(Bits *b, int n) { uint32_t v = peek(b, n); b->pos += n; return v; }

// ---------------------------------------------------------------- Huffman codes
static int huff_build(HEnt *t, const uint8_t *len, int codes, int max) {
    uint32_t h[33] = { 0 }, start = 0;
    for (int i = 0; i < codes; i++) { if (len[i] > max) return 0; h[len[i]]++; }
    for (int l = 32; l > 0; l--) {
        uint32_t next = (start + h[l]) >> 1;
        if (l != 1 && next * 2 != start + h[l]) return 0;
        h[l] = start;
        start = next;
    }
    memset(t, 0, sizeof(*t) << max);
    for (int i = 0; i < codes; i++) {
        if (!len[i]) continue;
        uint32_t s = h[len[i]]++ << (max - len[i]), n = 1u << (max - len[i]);
        if (s + n > 1u << max) return 0;
        for (uint32_t k = 0; k < n; k++) { t[s + k].sym = (uint16_t)i; t[s + k].len = len[i]; }
    }
    return 1;
}
static int huff_get(const HEnt *t, int max, Bits *b) {
    HEnt e = t[peek(b, max)];
    if (!e.len || b->pos > b->end) return -1;
    b->pos += e.len;
    return e.sym;
}
static int un_huff(Chd *c, uint32_t n, uint8_t *dst) {
    Bits b = { c->src, 0, (uint64_t)n * 8 };
    HEnt small[64];
    uint8_t sl[24] = { 0 }, len[256] = { 0 };
    sl[0] = (uint8_t)bits(&b, 3);
    int first = (int)bits(&b, 3) + 1, cnt = 0, last = 0;
    for (int i = 1; i < 24; i++) if (i >= first && cnt != 7) { cnt = (int)bits(&b, 3); sl[i] = cnt == 7 ? 0 : (uint8_t)cnt; }
    if (!huff_build(small, sl, 24, 6)) return 0;
    for (int i = 0; i < 256;) {
        int v = huff_get(small, 6, &b);
        if (v < 0) return 0;
        if (v) { len[i++] = (uint8_t)(last = v - 1); continue; }
        int rep = (int)bits(&b, 3) + 2;
        if (rep == 9) rep += (int)bits(&b, 8);
        while (rep-- && i < 256) len[i++] = (uint8_t)last;
    }
    if (!huff_build(c->table, len, 256, 16)) return 0;
    for (uint32_t i = 0; i < c->hunk; i++) { int v = huff_get(c->table, 16, &b); if (v < 0) return 0; dst[i] = (uint8_t)v; }
    return 1;
}

// ---------------------------------------------------------------- zlib (raw deflate)
typedef struct { const uint8_t *p, *e; uint32_t v; int n, bad; } In;
typedef struct { uint16_t count[16], sym[288]; } Canon;
static uint32_t lsb(In *s, int n) {
    while (s->n < n) { if (s->p < s->e) s->v |= (uint32_t)*s->p++ << s->n; else s->bad++; s->n += 8; }
    uint32_t r = s->v & ((1u << n) - 1);
    s->v >>= n; s->n -= n;
    return r;
}
static void canon(Canon *h, const uint8_t *len, int n) {
    uint16_t off[16] = { 0 };
    memset(h->count, 0, sizeof(h->count));
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0;
    for (int i = 1; i < 15; i++) off[i + 1] = off[i] + h->count[i];
    for (int i = 0; i < n; i++) if (len[i]) h->sym[off[len[i]]++] = (uint16_t)i;
}
static int canon_get(const Canon *h, In *s) {
    int code = 0, first = 0, index = 0;
    for (int l = 1; l <= 15; l++) {
        code |= (int)lsb(s, 1);
        if (s->bad > 8) return -1;
        if (code - h->count[l] < first) return h->sym[index + (code - first)];
        index += h->count[l];
        first = (first + h->count[l]) << 1;
        code <<= 1;
    }
    return -1;
}
static int un_zlib(Chd *c, uint32_t n, uint8_t *dst) {
    static const uint16_t lb[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
    static const uint8_t lx[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
    static const uint16_t db[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
    static const uint8_t dx[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
    static const uint8_t ord[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
    In s = { c->src, c->src + n, 0, 0, 0 };
    Canon lit, dist;
    uint8_t len[320];
    uint32_t o = 0;
    for (int fin = 0; !fin && o < c->hunk;) {
        fin = (int)lsb(&s, 1);
        int type = (int)lsb(&s, 2);
        if (type == 0) {
            lsb(&s, s.n & 7);
            uint32_t k = lsb(&s, 16);
            lsb(&s, 16);
            if (o + k > c->hunk) return 0;
            while (k--) { dst[o++] = (uint8_t)lsb(&s, 8); if (s.bad > 8) return 0; }
            continue;
        }
        if (type == 3 || s.bad > 8) return 0;
        if (type == 1) {
            for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
            canon(&lit, len, 288);
            memset(len, 5, 30);
            canon(&dist, len, 30);
        } else {
            int nl = (int)lsb(&s, 5) + 257, nd = (int)lsb(&s, 5) + 1, nc = (int)lsb(&s, 4) + 4;
            if (nl > 286 || nd > 30) return 0;
            memset(len, 0, sizeof(len));
            for (int i = 0; i < nc; i++) len[ord[i]] = (uint8_t)lsb(&s, 3);
            canon(&lit, len, 19);
            memset(len, 0, sizeof(len));
            for (int i = 0; i < nl + nd;) {
                int v = canon_get(&lit, &s), rep = 0, val = 0;
                if (v < 0) return 0;
                if (v < 16) { len[i++] = (uint8_t)v; continue; }
                if (v == 16) { if (!i) return 0; val = len[i - 1]; rep = 3 + (int)lsb(&s, 2); }
                else rep = v == 17 ? 3 + (int)lsb(&s, 3) : 11 + (int)lsb(&s, 7);
                if (i + rep > nl + nd) return 0;
                while (rep--) len[i++] = (uint8_t)val;
            }
            canon(&dist, len + nl, nd);
            canon(&lit, len, nl);
        }
        for (;;) {
            int v = canon_get(&lit, &s);
            if (v < 0) return 0;
            if (v == 256) break;
            if (v < 256) { if (o >= c->hunk) return 0; dst[o++] = (uint8_t)v; continue; }
            if ((v -= 257) >= 29) return 0;
            uint32_t k = lb[v] + lsb(&s, lx[v]);
            if ((v = canon_get(&dist, &s)) < 0 || v >= 30) return 0;
            uint32_t d = db[v] + lsb(&s, dx[v]);
            if (d > o || o + k > c->hunk) return 0;
            while (k--) { dst[o] = dst[o - d]; o++; }
        }
    }
    return o == c->hunk;
}

// ---------------------------------------------------------------- lzma (raw, lc 3, lp 0, pb 2)
typedef struct { const uint8_t *p, *e; uint32_t range, code; } Rc;
static inline void rc_norm(Rc *r) { if (r->range < 1u << 24) { r->range <<= 8; r->code = r->code << 8 | (r->p < r->e ? *r->p : 0); r->p++; } }
static inline int rc_bit(Rc *r, uint16_t *p) {
    rc_norm(r);
    uint32_t b = (r->range >> 11) * *p;
    if (r->code < b) { r->range = b; *p += (2048 - *p) >> 5; return 0; }
    r->range -= b; r->code -= b; *p -= *p >> 5;
    return 1;
}
static uint32_t rc_tree(Rc *r, uint16_t *p, int n) {
    uint32_t m = 1;
    for (int i = 0; i < n; i++) m = m << 1 | (uint32_t)rc_bit(r, p + m);
    return m - (1u << n);
}
static uint32_t rc_rev(Rc *r, uint16_t *p, int n) {
    uint32_t m = 1, v = 0;
    for (int i = 0; i < n; i++) { uint32_t b = (uint32_t)rc_bit(r, p + m); m = m << 1 | b; v |= b << i; }
    return v;
}
static uint32_t rc_len(Rc *r, uint16_t *p, uint32_t ps) {
    if (!rc_bit(r, p)) return 2 + rc_tree(r, p + 2 + (ps << 3), 3);
    if (!rc_bit(r, p + 1)) return 10 + rc_tree(r, p + 130 + (ps << 3), 3);
    return 18 + rc_tree(r, p + 258, 8);
}
static int un_lzma(Chd *c, uint32_t n, uint8_t *dst) {
    enum { MATCH = 0, REP = 192, G0 = 204, G1 = 216, G2 = 228, R0L = 240, SLOT = 432, SPEC = 688, ALIGN = 816, LEN = 832, RLEN = 1346, LIT = 1860 };
    if (n < 6) return 0;
    uint16_t *P = c->prob;
    for (int i = 0; i < LIT + (768 << 3); i++) P[i] = 1024;
    Rc r = { c->src + 5, c->src + n, 0xFFFFFFFF, be(c->src + 1, 4) };
    uint32_t st = 0, r0 = 0, r1 = 0, r2 = 0, r3 = 0, o = 0;
    int ok = 0;
    while (o < c->hunk) {
        if (r.p > r.e + 4) goto out;
        uint32_t ps = o & 3, k;
        if (!rc_bit(&r, P + MATCH + (st << 4) + ps)) {
            uint16_t *q = P + LIT + 768 * (o ? dst[o - 1] >> 5 : 0);
            uint32_t m = 1;
            if (st >= 7) {
                uint32_t mb = dst[o - r0 - 1];
                while (m < 0x100) {
                    uint32_t t = (mb >> 7) & 1;
                    mb <<= 1;
                    uint32_t b = (uint32_t)rc_bit(&r, q + ((1 + t) << 8) + m);
                    m = m << 1 | b;
                    if (t != b) break;
                }
            }
            while (m < 0x100) m = m << 1 | (uint32_t)rc_bit(&r, q + m);
            dst[o++] = (uint8_t)m;
            st = st < 4 ? 0 : st < 10 ? st - 3 : st - 6;
            continue;
        }
        if (rc_bit(&r, P + REP + st)) {
            if (!o) goto out;
            if (!rc_bit(&r, P + G0 + st)) {
                if (!rc_bit(&r, P + R0L + (st << 4) + ps)) {
                    if (r0 >= o) goto out;
                    dst[o] = dst[o - r0 - 1]; o++;
                    st = st < 7 ? 9 : 11;
                    continue;
                }
            } else {
                uint32_t d;
                if (!rc_bit(&r, P + G1 + st)) d = r1;
                else {
                    if (!rc_bit(&r, P + G2 + st)) d = r2; else { d = r3; r3 = r2; }
                    r2 = r1;
                }
                r1 = r0; r0 = d;
            }
            k = rc_len(&r, P + RLEN, ps);
            st = st < 7 ? 8 : 11;
        } else {
            r3 = r2; r2 = r1; r1 = r0;
            k = rc_len(&r, P + LEN, ps);
            st = st < 7 ? 7 : 10;
            uint32_t slot = rc_tree(&r, P + SLOT + ((k < 6 ? k - 2 : 3) << 6), 6);
            if (slot < 4) r0 = slot;
            else {
                int nb = (int)(slot >> 1) - 1;
                r0 = (2 | (slot & 1)) << nb;
                if (slot < 14) r0 += rc_rev(&r, P + SPEC + r0 - slot, nb);
                else {
                    uint32_t v = 0;
                    for (int i = nb - 4; i > 0; i--) {
                        rc_norm(&r);
                        r.range >>= 1;
                        uint32_t t = r.code >= r.range;
                        if (t) r.code -= r.range;
                        v = v << 1 | t;
                    }
                    r0 += v << 4;
                    r0 += rc_rev(&r, P + ALIGN, 4);
                }
            }
        }
        if (r0 >= o || o + k > c->hunk) goto out;
        while (k--) { dst[o] = dst[o - r0 - 1]; o++; }
    }
    ok = 1;
out:
    return ok;
}

// ---------------------------------------------------------------- flac (16 bit, two channels)
static int32_t sbits(Bits *b, int n) { uint32_t v = bits(b, n); return n && v >> (n - 1) ? (int32_t)(v - (n < 32 ? 1u << n : 0)) : (int32_t)v; }
static uint32_t unary(Bits *b) { uint32_t n = 0; while (b->pos < b->end && !bits(b, 1)) n++; return n; }
static int residual(Bits *b, int32_t *s, uint32_t n, int order) {
    int method = (int)bits(b, 2), po = (int)bits(b, 4);
    if (method > 1) return 0;
    uint32_t i = (uint32_t)order;
    for (uint32_t p = 0; p < 1u << po; p++) {
        uint32_t end = (p + 1) * (n >> po);
        int k = (int)bits(b, method ? 5 : 4);
        if (end > n || b->pos > b->end) return 0;
        if (k == (method ? 31 : 15)) { int w = (int)bits(b, 5); for (; i < end; i++) s[i] = sbits(b, w); }
        else for (; i < end; i++) { uint32_t v = unary(b) << k; v |= bits(b, k); s[i] = (int32_t)(v >> 1) ^ -(int32_t)(v & 1); }
    }
    return i == n;
}
static int subframe(Bits *b, int32_t *s, uint32_t n, int bps) {
    bits(b, 1);
    int type = (int)bits(b, 6), waste = 0;
    if (bits(b, 1)) waste = (int)unary(b) + 1;
    if (waste >= bps) return 0;
    bps -= waste;
    if (type == 0) { int32_t v = sbits(b, bps); for (uint32_t i = 0; i < n; i++) s[i] = v; }
    else if (type == 1) for (uint32_t i = 0; i < n; i++) s[i] = sbits(b, bps);
    else if (type >= 8 && type <= 12) {
        static const int co[5][4] = { { 0 }, { 1 }, { 2, -1 }, { 3, -3, 1 }, { 4, -6, 4, -1 } };
        int o = type - 8;
        if ((uint32_t)o > n) return 0;
        for (int i = 0; i < o; i++) s[i] = sbits(b, bps);
        if (!residual(b, s, n, o)) return 0;
        for (uint32_t i = (uint32_t)o; i < n; i++) { int32_t v = 0; for (int j = 0; j < o; j++) v += co[o][j] * s[i - j - 1]; s[i] += v; }
    } else if (type >= 32) {
        int o = type - 31;
        int32_t q[32];
        if ((uint32_t)o > n) return 0;
        for (int i = 0; i < o; i++) s[i] = sbits(b, bps);
        int prec = (int)bits(b, 4) + 1, shift = sbits(b, 5);
        if (shift < 0) return 0;
        for (int i = 0; i < o; i++) q[i] = sbits(b, prec);
        if (!residual(b, s, n, o)) return 0;
        for (uint32_t i = (uint32_t)o; i < n; i++) { int64_t v = 0; for (int j = 0; j < o; j++) v += (int64_t)q[j] * s[i - j - 1]; s[i] += (int32_t)(v >> shift); }
    } else return 0;
    if (waste) for (uint32_t i = 0; i < n; i++) s[i] = (int32_t)((uint32_t)s[i] << waste);
    return b->pos <= b->end;
}
static int un_flac(Chd *c, uint32_t n, uint8_t *dst) {
    if (n < 2 || (c->src[0] != 'L' && c->src[0] != 'B')) return 0;
    int big = c->src[0] == 'B', ok = 0;
    Bits b = { c->src, 8, (uint64_t)n * 8 };
    int32_t *l = malloc(65536 * 2 * sizeof(int32_t)), *r = l + 65536;
    if (!l) return 0;
    for (uint32_t done = 0; done < c->hunk / 4;) {
        if (bits(&b, 14) != 0x3FFE) goto out;
        bits(&b, 2);
        uint32_t bs = bits(&b, 4), rate = bits(&b, 4), ch = bits(&b, 4), depth = bits(&b, 3), m, count;
        bits(&b, 1);
        uint32_t u = bits(&b, 8);
        for (m = 0x80; u & m; m >>= 1) if (m != 0x80) bits(&b, 8);
        count = bs == 1 ? 192 : bs >= 2 && bs <= 5 ? 576u << (bs - 2) : bs == 6 ? bits(&b, 8) + 1 : bs == 7 ? bits(&b, 16) + 1 : bs >= 8 ? 256u << (bs - 8) : 0;
        if (rate == 12) bits(&b, 8); else if (rate == 13 || rate == 14) bits(&b, 16);
        bits(&b, 8);
        if (!count || count > 65535 || done + count > c->hunk / 4 || (depth != 0 && depth != 4) || ch == 0 || (ch > 1 && ch < 8) || ch > 10) goto out;
        if (!subframe(&b, l, count, 16 + (ch == 9)) || !subframe(&b, r, count, 16 + (ch == 8 || ch == 10))) goto out;
        b.pos = (b.pos + 7) & ~7ull;
        bits(&b, 16);
        for (uint32_t i = 0; i < count; i++, done++) {
            int32_t x = l[i], y = r[i];
            if (ch == 8) y = x - y;
            else if (ch == 9) x += y;
            else if (ch == 10) { int32_t mid = (int32_t)((uint32_t)x << 1) | (y & 1), side = y; x = (mid + side) >> 1; y = (mid - side) >> 1; }
            uint8_t *d = dst + done * 4;
            d[big] = (uint8_t)x; d[!big] = (uint8_t)(x >> 8);
            d[2 + big] = (uint8_t)y; d[2 + !big] = (uint8_t)(y >> 8);
        }
    }
    ok = 1;
out:
    free(l);
    return ok;
}

// ---------------------------------------------------------------- the file
static int get(Chd *c, uint64_t off, void *p, uint32_t n) { return !fseek64(c->f, off, SEEK_SET) && fread(p, 1, n, c->f) == n; }

static int read_map(Chd *c, uint64_t at) {
    if (!c->packed) {
        for (uint32_t h = 0; h < c->count; h++) {
            uint8_t e[4];
            if (!get(c, at + h * 4ull, e, 4)) return 0;
            c->map[h].off = (uint64_t)be(e, 4) * c->hunk;
            c->map[h].type = c->map[h].off ? NONE : ZERO;
        }
        return 1;
    }
    uint8_t hd[16], len[16] = { 0 };
    if (!get(c, at, hd, 16)) return 0;
    uint32_t n = be(hd, 4);
    if (n > 64u << 20) return 0;
    uint8_t *m = malloc(n + 1);
    HEnt t[256];
    int ok = 0, last = 0;
    uint32_t rep = 0, self = 0;
    if (!m || !get(c, at + 16, m, n)) goto out;
    Bits b = { m, 0, (uint64_t)n * 8 };
    for (int i = 0; i < 16;) {
        int v = (int)bits(&b, 4);
        if (v == 1) {
            v = (int)bits(&b, 4);
            if (v != 1) {
                uint32_t k = bits(&b, 4) + 3;
                if (i + k > 16) goto out;
                while (k--) len[i++] = (uint8_t)v;
                continue;
            }
        }
        len[i++] = (uint8_t)v;
    }
    if (!huff_build(t, len, 16, 8)) goto out;
    for (uint32_t h = 0; h < c->count; h++) {
        if (rep) { rep--; c->map[h].type = (uint8_t)last; continue; }
        int v = huff_get(t, 8, &b);
        if (v < 0) goto out;
        if (v == 7) { rep = 2 + huff_get(t, 8, &b); }
        else if (v == 8) { rep = 2 + 16 + (huff_get(t, 8, &b) << 4); rep += huff_get(t, 8, &b); }
        else last = v;
        c->map[h].type = (uint8_t)last;
    }
    uint64_t cur = be64(hd + 2) & 0xFFFFFFFFFFFFull;
    for (uint32_t h = 0; h < c->count; h++) {
        Ent *e = &c->map[h];
        if (e->type <= NONE) {
            e->len = e->type == NONE ? c->hunk : bits(&b, hd[12]);
            e->off = cur;
            cur += e->len;
            e->crc = (uint16_t)bits(&b, 16);
            if (e->len > c->hunk) goto out;
        } else if (e->type == SELF || e->type == 9 || e->type == 10) {
            if (e->type == SELF) self = bits(&b, hd[13]); else if (e->type == 10) self++;
            e->type = SELF;
            e->off = self;
            if (self >= h) goto out;
        } else goto out;  // needs a parent file
    }
    ok = b.pos <= b.end;
out:
    free(m);
    return ok;
}

void chd_close(Chd *c) { if (c) { free(c->map); free(c->src); free(c->cache); free(c); } }

int chd_is(FILE *f) {
    char m[8] = { 0 };
    return !fseek64(f, 0, SEEK_SET) && fread(m, 1, 8, f) == 8 && !memcmp(m, "MComprHD", 8);
}

Chd *chd_open(FILE *f) {
    for (int i = 0; i < 256; i++) { uint16_t v = (uint16_t)(i << 8); for (int k = 0; k < 8; k++) v = (uint16_t)(v << 1) ^ (v & 0x8000 ? 0x1021 : 0); g_crc[i] = v; }
    Chd *c = calloc(1, sizeof(Chd));
    uint8_t h[124];
    if (!c) return NULL;
    c->f = f;
    if (!get(c, 0, h, 124) || memcmp(h, "MComprHD", 8) || be(h + 12, 4) != 5) goto bad;
    for (int i = 0; i < 4; i++) memcpy(c->codec[i], h + 16 + 4 * i, 4);
    c->packed = be(h + 16, 4) != 0;
    c->size = be64(h + 32);
    c->hunk = be(h + 56, 4);
    if (c->hunk < 512 || c->hunk > 1 << 20 || c->size > 1ull << 36 || be(h + 60, 4) == 2448) goto bad;
    c->count = (uint32_t)((c->size + c->hunk - 1) / c->hunk);
    c->map = calloc(c->count, sizeof(Ent));
    c->src = malloc(c->hunk);
    c->cache = malloc((size_t)c->hunk * SLOTS);
    if (!c->map || !c->src || !c->cache || !read_map(c, be64(h + 40))) goto bad;
    for (uint32_t i = 0; i < c->count; i++) if (c->map[i].type < NONE) {
        const char *n = c->codec[c->map[i].type];
        if (strcmp(n, "zlib") && strcmp(n, "lzma") && strcmp(n, "huff") && strcmp(n, "flac")) goto bad;
    }
    return c;
bad:
    chd_close(c);
    return NULL;
}

int64_t chd_size(const Chd *c) { return (int64_t)c->size; }

static const uint8_t *hunk(Chd *c, uint32_t h) {
    for (int i = 0; c->map[h].type == SELF && i < 1000; i++) h = (uint32_t)c->map[h].off;
    uint32_t s = h % SLOTS;
    uint8_t *d = c->cache + (size_t)s * c->hunk;
    if (c->have[s] == h + 1) return d;
    c->have[s] = 0;
    const Ent *e = &c->map[h];
    int ok = 0;
    if (e->type == ZERO) { memset(d, 0, c->hunk); ok = 1; }
    else if (e->type == NONE) ok = get(c, e->off, d, c->hunk);
    else if (e->type < NONE && get(c, e->off, c->src, e->len)) {
        char k = c->codec[e->type][0];
        ok = k == 'z' ? un_zlib(c, e->len, d) : k == 'l' ? un_lzma(c, e->len, d) : k == 'h' ? un_huff(c, e->len, d) : un_flac(c, e->len, d);
    }
    if (!ok || (c->packed && crc16(d, c->hunk) != e->crc)) return NULL;
    c->have[s] = h + 1;
    return d;
}

uint32_t chd_read(Chd *c, int64_t off, void *dst, uint32_t len) {
    uint32_t done = 0;
    while (done < len && off >= 0 && (uint64_t)off < c->size) {
        uint32_t h = (uint32_t)(off / c->hunk), o = (uint32_t)(off % c->hunk), n = c->hunk - o;
        if (n > len - done) n = len - done;
        const uint8_t *d = hunk(c, h);
        if (!d) break;
        memcpy((uint8_t *)dst + done, d + o, n);
        done += n;
        off += n;
    }
    return done;
}
