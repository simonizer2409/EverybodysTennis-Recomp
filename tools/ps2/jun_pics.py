"""Jun's own 2D pictures for the menus, in place of Amorette's: jun_pics.py PSP.iso PS2CDIR [SHEET.png]

Writes PS2CDIR/jun_pics.bin from the user's own discs (jun_c00..c09.ps2c must be there, jun_build.py):
  - the picture on the "loyalty increased" screen (love_chara005, 128x128), rendered from her PS2 model per costume
  - her face in the icon sheets (info_chr_face00 35x35, info_chara000 64x64): the PS2's own avatar
  - her name in the versus font (info_pcname_vs): J is Lani's L mirrored, u from Hugo, n from Lani
Format: 'JPIC' u32 n, then per picture u32 tw th fmt (the PSP texture it stands in), u32 FNV-1a of that texture's
pixels, s32 u v w h (Amorette's part of it), s32 costume (-1 all), u32 w h, RGBA.
Game data: keep the output out of the repository and releases."""
import os, re, struct, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from ps2iso import Raw
from iso import ISO
from xbx import unpack
from ps2c_render import Model, png, down

GIM = 'love_chara005.gim', 'info_chr_face00.gim', 'info_chara000.gim', 'info_pcname_vs.gim'
WHERE = re.compile(r'(?i)/(040_prize_display|chrsel_030_chrsel|exhibitiondisp01|status_02|adhoc_vshistory|010_inpane|015_itemchip)\.xb\d?$')


def gim(d):
    img = pal = None

    def walk(p, end):
        nonlocal img, pal
        while p + 16 <= end:
            t, _, sz, nx, do = struct.unpack_from('<HHIII', d, p)
            if t in (2, 3): walk(p + do, p + sz)
            elif t in (4, 5):
                h = p + do
                fmt, order, w, hh = struct.unpack_from('<4H', d, h + 4)
                r = (fmt, order, w, hh, h + struct.unpack_from('<I', d, h + 0x1C)[0])
                if t == 4: img = r
                else: pal = r
            p += nx or sz
    walk(16, len(d))
    return img, pal


def rgba(d):
    (f, order, w, h, off), pal = gim(d)
    assert f in (4, 5) and pal[0] == 3
    bits = 4 if f == 4 else 8
    st = (w * bits // 8 + 15) // 16 * 16
    out = bytearray()
    for y in range(h):
        for x in range(w):
            b = x * bits // 8
            q = d[off + ((y // 8 * (st // 16) + b // 16) * 128 + y % 8 * 16 + b % 16 if order else y * st + b)]
            if f == 4: q = q >> 4 * (x & 1) & 15
            out += d[pal[4] + 4 * q:pal[4] + 4 * q + 4]
    return w, h, bytes(out), d[off:off + st * h], f


def fnv(b):
    h = 0x811C9DC5
    for x in b: h = (h ^ x) * 0x01000193 & 0xFFFFFFFF
    return h


def love(path, f=1, at=.29, half=.79, hx=36, hy=47, pitch=8, yaw=0):
    """head and shoulders with the racket, inside the heart: cut along its lower left edge as the game's pictures are,
    with their light rim. f: the picture f times as large (for the texture pack)"""
    m = Model(path); n = 128 * f; ss = 4 if f == 1 else 2
    a = 're_pc02_gu_set'
    m.pose(a, m.anims[a][0] * at)
    h = m.bone('Bip01Head')[12:15]
    px = 2 * half / 128
    c = (h[0] + (64 - hx) * px, h[1] + (64 - hy) * px, h[2])
    N = n * ss; q = f * ss
    big = bytearray(m.render((N, N), c, half, yaw=yaw, pitch=pitch, ss=1, expr={'smile_mouth': .6, 'joy_mouth': .4, 'sorrow_eye': 1}))
    for y in range(N):   # the heart (124x114 from 0, 0): nothing below its slanted edges
        x0 = max(0, int((y / q - 43) / .975 * q)); x1 = min(N, int((62 + (103 - y / q) / 1.03) * q))
        if x1 <= x0: big[4 * y * N:4 * (y + 1) * N] = bytes(4 * N); continue
        for x in range(x0): big[4 * (y * N + x) + 3] = 0
        for x in range(x1, N): big[4 * (y * N + x) + 3] = 0
    fig = down(big, N, N, ss)
    al = [fig[4 * i + 3] for i in range(n * n)]
    if f > 1: al = [sum(al[(y * f + j) * n + x * f + i] for j in range(f) for i in range(f)) // (f * f) for y in range(128) for x in range(128)]
    rim = [0] * (128 * 128)   # light grey behind the figure, always worked out at 128
    disc = [(dx, dy, 1 - max(0, (dx * dx + dy * dy) ** .5 - 1) / 2.6) for dy in range(-3, 4) for dx in range(-3, 4) if dx * dx + dy * dy <= 9]
    for y in range(128):
        for x in range(128):
            if y > 41 + .975 * x: continue
            rim[y * 128 + x] = .85 * max(al[(y + dy) * 128 + x + dx] * w for dx, dy, w in disc if 0 <= x + dx < 128 and 0 <= y + dy < 128)
    out = bytearray(fig)
    for y in range(n):
        v = min(127, max(0, (y + .5) / f - .5)); y0 = int(v); v -= y0; y1 = min(127, y0 + 1)
        for x in range(n):
            i = 4 * (y * n + x); a0 = fig[i + 3]
            if a0 > 250: continue
            u = min(127, max(0, (x + .5) / f - .5)); x0 = int(u); u -= x0; x1 = min(127, x0 + 1)
            g = (rim[y0 * 128 + x0] * (1 - u) + rim[y0 * 128 + x1] * u) * (1 - v) + (rim[y1 * 128 + x0] * (1 - u) + rim[y1 * 128 + x1] * u) * v
            t = a0 + g * (255 - a0) / 255
            if t < 1: continue
            for k in range(3): out[i + k] = int((fig[i + k] * a0 + 232 * (t - a0)) / t)
            out[i + 3] = int(t)
    return bytes(out)

def scale(px, w, h, W, H):
    out = bytearray()
    S = 4
    for y in range(H):
        for x in range(W):
            r = [0] * 4
            for j in range(S):
                for i in range(S):
                    q = 4 * (int((y + (j + .5) / S) * h / H) * w + int((x + (i + .5) / S) * w / W)); a = px[q + 3]
                    for k in range(3): r[k] += px[q + k] * a
                    r[3] += a
            out += bytes((*(c // r[3] for c in r[:3]), r[3] // (S * S))) if r[3] else b'\0\0\0\0'
    return bytes(out)


def put(px, w, h, W, H, x0=0, y0=0):
    out = bytearray(4 * W * H)
    for y in range(h): out[4 * ((y + y0) * W + x0):4 * ((y + y0) * W + x0 + w)] = px[4 * y * w:4 * (y + 1) * w]
    return bytes(out)


def name(sheet):
    """Jun in the versus font, 128x64 with the row's 34 lines at the top"""
    W, _, px = sheet[:3]
    org = lambda p, i: p[i + 3] > 128 and p[i] > 200 and p[i + 2] < 150   # orange, not the white rim or the shadow
    fill = lambda x, y: org(px, 4 * (y * W + x))

    def glyphs(row):   # columns of each letter's fill
        cols = [any(fill(x, y) for y in range(row, row + 34)) for x in range(W)]
        r, s = [], None
        for x, c in enumerate(cols + [False]):
            if c and s is None: s = x
            if not c and s is not None: r.append((s, x - 1)); s = None
        return r
    hugo, lani = glyphs(34), glyphs(238)
    out = bytearray(4 * 128 * 64); at = hugo[0][0]; gap = hugo[1][0] - hugo[0][1] - 1
    print('letters: Hugo %s, Lani %s' % (hugo, lani))
    for (a, b), row, mirror in ((lani[0], 238, 1), (hugo[1], 34, 0), (lani[2], 238, 0)):
        for y in range(34):
            for k in range(-2, b - a + 3):
                sx = b - k if mirror else a + k
                if not 0 <= sx < W: continue
                # the rim between two letters belongs to both: only this letter's half
                if any(s <= sx <= e for s, e in (hugo if row == 34 else lani) if (s, e) != (a, b)): continue
                s = 4 * ((row + y) * W + sx); d = 4 * (y * 128 + at + k)
                                # fill over white rim over shadow
                rank = lambda p, i: 0 if not p[i + 3] else 3 if org(p, i) else 2 if p[i] > 170 else 1
                if rank(px, s) > rank(out, d): out[d:d + 4] = px[s:s + 4]
        at += b - a + 1 + gap
    return bytes(out)


def main(psp, outdir, sheet=None):
    i = ISO(Raw(psp)); got = {}
    for path, r in i.walk():
        if r['dir'] or not WHERE.search(path): continue
        for k, v in unpack(i.read_file(r), verbose=False):
            b = k.split('\\')[-1]
            if b in GIM: got.setdefault((b, fnv(rgba(v)[3]) if b != GIM[0] else 0, len(v)), v)
    pics = []; show = []

    def add(t, rect, costume, w, h, px): pics.append(struct.pack('<4I5i2I', t[0], t[1], t[4], fnv(t[3]), *rect, costume, w, h) + px)
    tail = lambda c: open(os.path.join(outdir, 'jun_c%02d.ps2c' % c), 'rb').read()[-64 * 64 * 4:]
    loves = [love(os.path.join(outdir, 'jun_c%02d.ps2c' % c)) for c in range(10)]
    for (b, _, _), v in sorted(got.items()):
        t = rgba(v); print(b, t[0], t[1], 'fmt', t[4], '%08X' % fnv(t[3]))
        if b == GIM[0]:
            for c in range(10): add(t, (0, 0, 128, 128), c, 128, 128, loves[c])
        elif b == GIM[1]:
            for c in range(10): add(t, (180, 0, 35, 35), c, 64, 64, put(scale(tail(c), 64, 64, 35, 35), 35, 35, 64, 64))
        elif b == GIM[2]:
            for c in range(10): add(t, (320, 0, 63, 63), c, 64, 64, tail(c))
        else:
            nm = name(t); add(t, (0, 170, 128, 34), -1, 128, 64, nm); show.append(put(nm, 128, 64, 128, 128))
    open(os.path.join(outdir, 'jun_pics.bin'), 'wb').write(b'JPIC' + struct.pack('<I', len(pics)) + b''.join(pics))
    print('%d pictures' % len(pics))
    if sheet:
        from ps2c_render import sheet as mk
        z = lambda p: b''.join(b''.join(p[4 * (y // 2 * 128 + x // 2):4 * (y // 2 * 128 + x // 2) + 4] for x in range(256)) for y in range(256))
        w, h, px = mk([z(p) for p in loves + [put(tail(0), 64, 64, 128, 128), put(tail(5), 64, 64, 128, 128)] + show[:3]], 256, 256, 5)
        png(sheet, w, h, px, (150, 60, 70))


if __name__ == '__main__':
    main(*sys.argv[1:4])