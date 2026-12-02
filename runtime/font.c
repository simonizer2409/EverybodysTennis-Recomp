// sceLibFont replacement. The game opens firmware font number 9 (ltn8.pgf, "FTT-NewRodin Pro Latin")
// and a small font of its own from memory (sceFontOpenUserMemory, PGF format). The firmware fonts are
// not on the game disc; they are read from bin\data\font or from a PPSSPP installation
// (assets\flash0\font). Glyphs are decoded from the PGF data exactly as the PSP draws them
// (format as documented by PPSSPP's pgf.cpp). Without the font files, Windows' Segoe UI is used at the
// font's nominal size.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "hle.h"
#include "log.h"

// ---------------------------------------------------------------- PGF

typedef struct {
    int w, h, left, top, flags;
    int dimW, dimH, xAdjH, xAdjV, yAdjH, yAdjV, advH, advV;
    uint32_t ptr;  // byte offset of the bitmap in the font data
} Glyph;

typedef struct {
    uint8_t *file;
    size_t size;
    // header
    int revision, charMapLen, charPtrLen, charMapBpe, charPtrBpe, bpp;
    int hSize, vSize, hRes, vRes, firstGlyph, lastGlyph;
    int maxAscender, maxDescender, maxLeftX, maxBaseY, minCenterX, maxTopY, maxAdv[2], maxSize[2];
    int maxGlyphW, maxGlyphH;
    char name[65];
    int *dim[2], *xadj[2], *yadj[2], *adv[2];
    int ndim, nxadj, nyadj, nadv;
    int *charMap;  // char - firstGlyph -> glyph index
    Glyph *glyphs;
    const uint8_t *data;  // glyph data
    size_t dataSize;
} Pgf;

static uint32_t bits_at(const uint8_t *buf, size_t size, size_t pos, int n) {
    uint64_t v = 0;
    size_t byte = pos >> 3;
    for (int i = 0; i < 9 && byte + i < size; i++) v |= (uint64_t)buf[byte + i] << (8 * i);
    v >>= (pos & 7);
    return n >= 32 ? (uint32_t)v : (uint32_t)(v & ((1ull << n) - 1));
}
static uint32_t take(const uint8_t *buf, size_t size, size_t *pos, int n) {
    uint32_t v = bits_at(buf, size, *pos, n);
    *pos += n;
    return v;
}
static int32_t le32(const uint8_t *p) { return (int32_t)(p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24); }
static int le16(const uint8_t *p) { return p[0] | p[1] << 8; }

static int read_pair_table(const uint8_t **p, const uint8_t *end, int n, int *out[2]) {
    out[0] = calloc(n ? n : 1, sizeof(int));
    out[1] = calloc(n ? n : 1, sizeof(int));
    if (*p + n * 8 > end) return 0;
    for (int i = 0; i < n; i++) { out[0][i] = le32(*p); out[1][i] = le32(*p + 4); *p += 8; }
    return 1;
}

static void pgf_free(Pgf *f) {
    if (!f) return;
    for (int k = 0; k < 2; k++) { free(f->dim[k]); free(f->xadj[k]); free(f->yadj[k]); free(f->adv[k]); }
    free(f->charMap);
    free(f->glyphs);
    free(f->file);
    free(f);
}

static int glyph_read(const Pgf *f, size_t pos, Glyph *g) {
    const uint8_t *d = f->data;
    size_t n = f->dataSize;
    if (pos / 8 + 8 > n) return 0;
    pos += 14;  // size
    g->w = take(d, n, &pos, 7);
    g->h = take(d, n, &pos, 7);
    g->left = take(d, n, &pos, 7); if (g->left >= 64) g->left -= 128;
    g->top = take(d, n, &pos, 7); if (g->top >= 64) g->top -= 128;
    g->flags = take(d, n, &pos, 6);
    pos += 2 + 2 + 3 + 9;  // shadow flags and id
    if (g->flags & 0x04) { int i = take(d, n, &pos, 8); if (i < f->ndim) { g->dimW = f->dim[0][i]; g->dimH = f->dim[1][i]; } }
    else { g->dimW = (int32_t)take(d, n, &pos, 32); g->dimH = (int32_t)take(d, n, &pos, 32); }
    if (g->flags & 0x08) { int i = take(d, n, &pos, 8); if (i < f->nxadj) { g->xAdjH = f->xadj[0][i]; g->xAdjV = f->xadj[1][i]; } }
    else { g->xAdjH = (int32_t)take(d, n, &pos, 32); g->xAdjV = (int32_t)take(d, n, &pos, 32); }
    if (g->flags & 0x10) { int i = take(d, n, &pos, 8); if (i < f->nyadj) { g->yAdjH = f->yadj[0][i]; g->yAdjV = f->yadj[1][i]; } }
    else { g->yAdjH = (int32_t)take(d, n, &pos, 32); g->yAdjV = (int32_t)take(d, n, &pos, 32); }
    if (g->flags & 0x20) { int i = take(d, n, &pos, 8); if (i < f->nadv) { g->advH = f->adv[0][i]; g->advV = f->adv[1][i]; } }
    else { g->advH = (int32_t)take(d, n, &pos, 32); g->advV = (int32_t)take(d, n, &pos, 32); }
    g->ptr = (uint32_t)(pos / 8);
    return 1;
}

// takes ownership of buf
static Pgf *pgf_load(uint8_t *buf, size_t size) {
    if (size < 392 || memcmp(buf + 4, "PGF0", 4)) { free(buf); return NULL; }
    Pgf *f = calloc(1, sizeof(Pgf));
    f->file = buf;
    f->size = size;
    const uint8_t *h = buf;
    f->revision = le32(h + 8);
    f->charMapLen = le32(h + 16);
    f->charPtrLen = le32(h + 20);
    f->charMapBpe = le32(h + 24);
    f->charPtrBpe = le32(h + 28);
    f->bpp = h[34];
    f->hSize = le32(h + 36); f->vSize = le32(h + 40); f->hRes = le32(h + 44); f->vRes = le32(h + 48);
    memcpy(f->name, h + 53, 64);
    f->firstGlyph = le16(h + 182);
    f->lastGlyph = le16(h + 184);
    f->maxAscender = le32(h + 212); f->maxDescender = le32(h + 216); f->maxLeftX = le32(h + 220);
    f->maxBaseY = le32(h + 224); f->minCenterX = le32(h + 228); f->maxTopY = le32(h + 232);
    f->maxAdv[0] = le32(h + 236); f->maxAdv[1] = le32(h + 240);
    f->maxSize[0] = le32(h + 244); f->maxSize[1] = le32(h + 248);
    f->maxGlyphW = le16(h + 252); f->maxGlyphH = le16(h + 254);
    f->ndim = h[258]; f->nxadj = h[259]; f->nyadj = h[260]; f->nadv = h[261];
    int shadowLen = le32(h + 364), shadowBpe = le32(h + 368);
    const uint8_t *p = buf + 392, *end = buf + size;
    int compLen1 = 0, compLen2 = 0;
    if (f->revision == 3) {
        if (p + 24 > end) goto bad;
        compLen1 = le16(p + 4);
        compLen2 = le16(p + 14);
        p += 24;
    }
    if (!read_pair_table(&p, end, f->ndim, f->dim) || !read_pair_table(&p, end, f->nxadj, f->xadj) ||
        !read_pair_table(&p, end, f->nyadj, f->yadj) || !read_pair_table(&p, end, f->nadv, f->adv)) goto bad;
    if (shadowLen > 0) p += ((size_t)shadowLen * shadowBpe + 31) / 32 * 4;
    if (f->revision == 3) p += (size_t)(compLen1 + compLen2) * 4;
    if (p > end) goto bad;
    {
        size_t mapBytes = ((size_t)f->charMapLen * f->charMapBpe + 31) / 32 * 4;
        if (p + mapBytes > end) goto bad;
        f->charMap = malloc(sizeof(int) * (f->charMapLen ? f->charMapLen : 1));
        for (int i = 0; i < f->charMapLen; i++)
            f->charMap[i] = (int)bits_at(p, mapBytes, (size_t)i * f->charMapBpe, f->charMapBpe);
        p += mapBytes;
        size_t ptrBytes = ((size_t)f->charPtrLen * f->charPtrBpe + 31) / 32 * 4;
        if (p + ptrBytes > end) goto bad;
        const uint8_t *ptrs = p;
        p += ptrBytes;
        f->data = p;
        f->dataSize = (size_t)(end - p);
        f->glyphs = calloc(f->charPtrLen ? f->charPtrLen : 1, sizeof(Glyph));
        for (int i = 0; i < f->charPtrLen; i++) {
            uint32_t off = bits_at(ptrs, ptrBytes, (size_t)i * f->charPtrBpe, f->charPtrBpe);
            glyph_read(f, (size_t)off * 4 * 8, &f->glyphs[i]);
        }
    }
    return f;
bad:
    log_msg("font: PGF data not understood");
    pgf_free(f);
    return NULL;
}

static const Glyph *pgf_glyph(const Pgf *f, uint32_t code) {
    if ((int)code < f->firstGlyph || (int)code > f->lastGlyph) return NULL;
    int i = (int)code - f->firstGlyph;
    if (i >= f->charMapLen) return NULL;
    int g = f->charMap[i];
    if (g < 0 || g >= f->charPtrLen) return NULL;
    return &f->glyphs[g];
}

// 4-bit coverage values of a glyph, w*h, row-major
static uint8_t *pgf_pixels(const Pgf *f, const Glyph *g) {
    int total = g->w * g->h;
    uint8_t *px = calloc(total ? total : 1, 1);
    size_t pos = (size_t)g->ptr * 8, limit = f->dataSize * 8;
    int i = 0;
    while (i < total && pos + 8 < limit) {
        int nib = (int)take(f->data, f->dataSize, &pos, 4), count, value = 0;
        if (nib < 8) { value = (int)take(f->data, f->dataSize, &pos, 4); count = nib + 1; }
        else count = 16 - nib;
        for (int k = 0; k < count && i < total; k++, i++) {
            if (nib >= 8) value = (int)take(f->data, f->dataSize, &pos, 4);
            int x, y;
            if (g->flags & 1) { x = i % g->w; y = i / g->w; }
            else { x = i / g->h; y = i % g->h; }
            px[y * g->w + x] = (uint8_t)value;
        }
    }
    return px;
}

// ---------------------------------------------------------------- font handles

typedef struct {
    uint32_t handle;
    Pgf *pgf;        // NULL: GDI fallback
    int px;          // GDI fallback size
    HFONT gdi;
} Font;
#define MAX_FONTS 8
static Font g_fonts[MAX_FONTS];
static HDC g_dc;

static Font *font_of(uint32_t handle) {
    for (int i = 0; i < MAX_FONTS; i++) if (g_fonts[i].handle && g_fonts[i].handle == handle) return &g_fonts[i];
    for (int i = 0; i < MAX_FONTS; i++) if (g_fonts[i].handle) return &g_fonts[i];
    return NULL;
}

static uint8_t *read_file(const char *path, size_t *size) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    uint8_t *buf = n > 0 ? malloc((size_t)n) : NULL;
    if (buf && fread(buf, 1, (size_t)n, fp) != (size_t)n) { free(buf); buf = NULL; }
    fclose(fp);
    *size = (size_t)n;
    return buf;
}

static Pgf *firmware_font(int index) {
    char file[32], path[MAX_PATH];
    if (index == 0) strcpy(file, "jpn0.pgf");
    else if (index >= 1 && index <= 16) snprintf(file, sizeof(file), "ltn%d.pgf", index - 1);
    else strcpy(file, "kr0.pgf");
    const char *dirs[3] = { NULL, "C:\\Program Files\\PPSSPP\\assets\\flash0\\font", "C:\\Program Files (x86)\\PPSSPP\\assets\\flash0\\font" };
    char own[MAX_PATH];
    snprintf(own, sizeof(own), "%s\\data\\font", io_root());
    dirs[0] = own;
    for (int i = 0; i < 3; i++) {
        snprintf(path, sizeof(path), "%s\\%s", dirs[i], file);
        size_t size;
        uint8_t *buf = read_file(path, &size);
        if (!buf) continue;
        Pgf *f = pgf_load(buf, size);
        if (f) { log_msg("font: %s (%s) from %s", file, f->name, dirs[i]); return f; }
    }
    log_msg("font: %s not found (bin\\data\\font or PPSSPP) - using Segoe UI", file);
    return NULL;
}

static Font *font_new(Pgf *pgf, int pt64) {
    for (int i = 0; i < MAX_FONTS; i++) {
        if (g_fonts[i].handle) continue;
        Font *f = &g_fonts[i];
        f->handle = 0x0F000100u + (uint32_t)i;
        f->pgf = pgf;
        f->px = pgf ? 0 : (pt64 * 128 / 72 + 32) / 64;  // nominal size at 128 dpi
        if (!pgf) {
            if (!g_dc) g_dc = CreateCompatibleDC(NULL);
            f->gdi = CreateFontW(-f->px, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                 ANTIALIASED_QUALITY, VARIABLE_PITCH | FF_SWISS, L"Segoe UI");
        }
        return f;
    }
    return NULL;
}

// ---------------------------------------------------------------- GDI fallback

static const MAT2 k_identity = { { 0, 1 }, { 0, 0 }, { 0, 0 }, { 0, 1 } };

static int gdi_glyph(Font *f, uint32_t code, GLYPHMETRICS *gm, uint8_t **bits, DWORD *size) {
    SelectObject(g_dc, f->gdi);
    DWORD n = GetGlyphOutlineW(g_dc, code, GGO_GRAY8_BITMAP, gm, 0, NULL, &k_identity);
    if (n == GDI_ERROR) {
        code = '?';
        n = GetGlyphOutlineW(g_dc, code, GGO_GRAY8_BITMAP, gm, 0, NULL, &k_identity);
        if (n == GDI_ERROR) return 0;
    }
    *size = n;
    if (bits) *bits = NULL;
    if (n && bits) {
        *bits = malloc(n);
        GetGlyphOutlineW(g_dc, code, GGO_GRAY8_BITMAP, gm, n, *bits, &k_identity);
    }
    return 1;
}

// ---------------------------------------------------------------- sceLibFont

static void sceFontNewLib(Ctx *c) { if (A1) WR32(A1, 0); RET(0x0F000001); }
static void sceFontDoneLib(Ctx *c) { RET(0); }

static void sceFontOpen(Ctx *c) {
    int index = (int)A1;
    Font *f = font_new(firmware_font(index), index >= 9 && index <= 16 ? 0x1C0 : 0x288);
    if (A3) WR32(A3, f ? 0 : 0x80460001);
    RET(f ? f->handle : 0);
}

static void sceFontOpenUserMemory(Ctx *c) {
    uint8_t *buf = A2 ? malloc(A2) : NULL;
    if (buf) memcpy(buf, ADDR(A1), A2);
    Pgf *pgf = buf ? pgf_load(buf, A2) : NULL;
    if (pgf) log_msg("font: game font from memory (%s, %d glyphs)", pgf->name, pgf->charPtrLen);
    Font *f = font_new(pgf, 0x288);
    if (A3) WR32(A3, f ? 0 : 0x80460001);
    RET(f ? f->handle : 0);
}

static void sceFontClose(Ctx *c) {
    for (int i = 0; i < MAX_FONTS; i++)
        if (g_fonts[i].handle == A0) {
            pgf_free(g_fonts[i].pgf);
            if (g_fonts[i].gdi) DeleteObject(g_fonts[i].gdi);
            memset(&g_fonts[i], 0, sizeof(g_fonts[i]));
        }
    RET(0);
}

static void wr_f32(uint32_t a, float v) { uint32_t u; memcpy(&u, &v, 4); WR32(a, u); }

static void sceFontGetFontInfo(Ctx *c) {
    Font *f = font_of(A0);
    uint32_t p = A1;
    memset(ADDR(p), 0, 264);
    if (!f) { RET(0x80460005); return; }
    int32_t iv[10];
    int bpp = 4, mgw, mgh, n;
    float fh, fv;
    if (f->pgf) {
        Pgf *g = f->pgf;
        int32_t v[10] = { g->maxSize[0], g->maxSize[1], g->maxAscender, g->maxDescender, g->maxLeftX,
                          g->maxBaseY, g->minCenterX, g->maxTopY, g->maxAdv[0], g->maxAdv[1] };
        memcpy(iv, v, sizeof(iv));
        mgw = g->maxGlyphW; mgh = g->maxGlyphH; n = g->charPtrLen; bpp = g->bpp;
        fh = g->hSize / 64.0f; fv = g->vSize / 64.0f;
    } else {
        TEXTMETRICW tm;
        SelectObject(g_dc, f->gdi);
        GetTextMetricsW(g_dc, &tm);
        int asc = tm.tmAscent, desc = tm.tmDescent, hgt = tm.tmHeight, w = tm.tmMaxCharWidth;
        int32_t v[10] = { w * 64, hgt * 64, asc * 64, -desc * 64, 0, asc * 64, 0, asc * 64, w * 64, hgt * 64 };
        memcpy(iv, v, sizeof(iv));
        mgw = w; mgh = hgt; n = 0xFFFF;
        fh = fv = f->px * 72.0f / 128.0f;
    }
    for (int i = 0; i < 10; i++) WR32(p + 4 * i, (uint32_t)iv[i]);
    for (int i = 0; i < 10; i++) wr_f32(p + 40 + 4 * i, iv[i] / 64.0f);
    WR16(p + 80, (uint16_t)mgw);
    WR16(p + 82, (uint16_t)mgh);
    WR32(p + 84, (uint32_t)n);
    WR32(p + 88, 0);  // shadow map length
    wr_f32(p + 92, fh); wr_f32(p + 96, fv); wr_f32(p + 100, 128.0f); wr_f32(p + 104, 128.0f); wr_f32(p + 108, 0.0f);
    WR16(p + 112, 1);  // family sans
    WR16(p + 114, 1);  // style regular
    WR16(p + 118, 2);  // language latin
    WR8(p + 260, (uint8_t)bpp);
    RET(0);
}

static void sceFontGetCharInfo(Ctx *c) {
    Font *f = font_of(A0);
    uint32_t p = A2;
    memset(ADDR(p), 0, 60);
    if (!f) { RET(0x80460005); return; }
    if (f->pgf) {
        const Glyph *g = pgf_glyph(f->pgf, A1);
        if (!g) g = pgf_glyph(f->pgf, '?');
        if (!g) { RET(0); return; }
        WR32(p + 0, g->w); WR32(p + 4, g->h); WR32(p + 8, g->left); WR32(p + 12, g->top);
        WR32(p + 16, g->dimW); WR32(p + 20, g->dimH);
        WR32(p + 24, g->yAdjH); WR32(p + 28, g->yAdjH - g->dimH);
        WR32(p + 32, g->xAdjH); WR32(p + 36, g->yAdjH); WR32(p + 40, g->xAdjV); WR32(p + 44, g->yAdjV);
        WR32(p + 48, g->advH); WR32(p + 52, g->advV);
        RET(0);
        return;
    }
    GLYPHMETRICS gm;
    DWORD size;
    if (!gdi_glyph(f, A1, &gm, NULL, &size)) { RET(0x80460005); return; }
    TEXTMETRICW tm;
    GetTextMetricsW(g_dc, &tm);
    int bw = size ? (int)gm.gmBlackBoxX : 0, bh = size ? (int)gm.gmBlackBoxY : 0;
    WR32(p + 0, bw); WR32(p + 4, bh);
    WR32(p + 8, gm.gmptGlyphOrigin.x); WR32(p + 12, gm.gmptGlyphOrigin.y);
    WR32(p + 16, bw * 64); WR32(p + 20, bh * 64);
    WR32(p + 24, gm.gmptGlyphOrigin.y * 64); WR32(p + 28, (uint32_t)((gm.gmptGlyphOrigin.y - bh) * 64));
    WR32(p + 32, gm.gmptGlyphOrigin.x * 64); WR32(p + 36, gm.gmptGlyphOrigin.y * 64);
    WR32(p + 48, gm.gmCellIncX * 64); WR32(p + 52, tm.tmHeight * 64);
    RET(0);
}

// pixel formats: 0/1 4 bit (low/high nibble first), 2 8 bit, 3 24 bit, 4 32 bit
static void put_px(uint32_t base, int bpl, int fmt, int x, int y, int v4) {
    switch (fmt) {
    case 0: case 1: {
        uint32_t a = base + y * bpl + x / 2;
        uint8_t old = (uint8_t)RD8(a);
        if ((x & 1) != fmt) old = (uint8_t)((old & 0x0F) | (v4 << 4));
        else old = (uint8_t)((old & 0xF0) | v4);
        WR8(a, old);
        break;
    }
    case 2: WR8(base + y * bpl + x, v4 * 17); break;
    case 3: { uint32_t a = base + y * bpl + x * 3; WR8(a, v4 * 17); WR8(a + 1, v4 * 17); WR8(a + 2, v4 * 17); break; }
    default: WR32(base + y * bpl + x * 4, (uint32_t)(v4 * 17) * 0x01010101u); break;
    }
}

// where the game collects its glyphs: it uses these pictures directly as 4-bit textures ("sharp text")
typedef struct { uint32_t addr; int w, h, bpl; } TextTex;
static TextTex g_text_tex[4];
static void note_text_texture(uint32_t addr, int w, int h, int bpl) {
    addr &= 0x1FFFFFFF;
    static int next;
    for (int i = 0; i < 4; i++)
        if (g_text_tex[i].addr == addr) { g_text_tex[i].w = w; g_text_tex[i].h = h; g_text_tex[i].bpl = bpl; return; }
    g_text_tex[next++ & 3] = (TextTex){ addr, w, h, bpl };
}
int font_is_text_texture(uint32_t addr, uint32_t bufw, int w, int h) {
    for (int i = 0; i < 4; i++)
        if (g_text_tex[i].addr && g_text_tex[i].addr == (addr & 0x1FFFFFFF) && (uint32_t)g_text_tex[i].bpl * 2 == bufw &&
            g_text_tex[i].w == w && g_text_tex[i].h == h) return 1;
    return 0;
}

static void sceFontGetCharGlyphImage(Ctx *c) {
    Font *f = font_of(A0);
    uint32_t gi = A2;
    int fmt = (int)RD32(gi + 0);
    int x0 = (int)RD32(gi + 4) >> 6, y0 = (int)RD32(gi + 8) >> 6;
    int bufw = (int)RD16(gi + 12), bufh = (int)RD16(gi + 14), bpl = (int)RD16(gi + 16);
    uint32_t buf = RD32(gi + 20);
    if (!f) { RET(0x80460005); return; }
    if (fmt <= 1) note_text_texture(buf, bufw, bufh, bpl);
    int maxw = fmt <= 1 ? bpl * 2 : fmt == 2 ? bpl : fmt == 3 ? bpl / 3 : bpl / 4;
    if (f->pgf) {
        const Glyph *g = pgf_glyph(f->pgf, A1);
        if (!g) g = pgf_glyph(f->pgf, '?');
        if (g) {
            uint8_t *px = pgf_pixels(f->pgf, g);
            for (int y = 0; y < g->h; y++)
                for (int x = 0; x < g->w; x++) {
                    int dx = x0 + x, dy = y0 + y;
                    if (dx < 0 || dy < 0 || dx >= bufw || dy >= bufh || dx >= maxw) continue;
                    put_px(buf, bpl, fmt, dx, dy, px[y * g->w + x]);
                }
            free(px);
        }
        RET(0);
        return;
    }
    GLYPHMETRICS gm;
    uint8_t *bits = NULL;
    DWORD size;
    if (!gdi_glyph(f, A1, &gm, &bits, &size)) { RET(0x80460005); return; }
    if (size && bits) {
        int pitch = ((int)gm.gmBlackBoxX + 3) & ~3;
        for (int y = 0; y < (int)gm.gmBlackBoxY; y++)
            for (int x = 0; x < (int)gm.gmBlackBoxX; x++) {
                int dx = x0 + x, dy = y0 + y;
                if (dx < 0 || dy < 0 || dx >= bufw || dy >= bufh || dx >= maxw) continue;
                int g = bits[y * pitch + x];  // 0..64
                put_px(buf, bpl, fmt, dx, dy, g >= 64 ? 15 : g / 4);
            }
    }
    free(bits);
    RET(0);
}

void font_register(void) {
    static const HleReg regs[] = {
        { 0x67F17ED7, sceFontNewLib }, { 0x574B6FBC, sceFontDoneLib }, { 0xA834319D, sceFontOpen },
        { 0xBB8E7FE6, sceFontOpenUserMemory }, { 0x3AEA8CB6, sceFontClose },
        { 0x0DA7535E, sceFontGetFontInfo }, { 0xDCC80C2F, sceFontGetCharInfo },
        { 0x980F4895, sceFontGetCharGlyphImage },
    };
    hle_register(regs, sizeof(regs) / sizeof(regs[0]));
}
