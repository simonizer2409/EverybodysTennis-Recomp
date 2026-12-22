"""PS2 TIM2 (.tm2) pictures -> RGBA. tm2.py IN.tm2 [index]  prints the pictures
For the character select avatars: menu\\2d\\CharacterSelect2_01.tm2 (in /MENU/MENU04.XB0 and others), a 512x256
sheet of 64x64 faces, 8 per row; row 0/1 the characters' first costume, rows 2/3 the second, in character
order (pc00, pc01, pc02 = Jun, ...)."""
import struct, sys


def _col(d, o, bpp):
    if bpp == 4:
        r, g, b, a = d[o:o + 4]
        return (r, g, b, min(255, a * 2))   # PS2 alpha: 0x80 = opaque
    if bpp == 3:
        r, g, b = d[o:o + 3]
        return (r, g, b, 255)
    v = struct.unpack_from('<H', d, o)[0]
    return ((v & 31) << 3, ((v >> 5) & 31) << 3, ((v >> 10) & 31) << 3, 255 if v & 0x8000 else 0)


def pictures(d):
    """-> [(w, h, rgba bytes)]"""
    assert d[:4] == b'TIM2'
    n = struct.unpack_from('<H', d, 6)[0]
    p, out = 16, []
    for _ in range(n):
        tot, clut_sz, img_sz, hdr_sz, ncol, fmt, mip, ctype, itype, w, h = struct.unpack_from('<IIIHHBBBBHH', d, p)
        img = p + hdr_sz
        clut = img + img_sz
        cb = {1: 2, 2: 3, 3: 4}.get(ctype & 0x1F, 4)
        pal = [_col(d, clut + i * cb, cb) for i in range(ncol)]
        if itype == 5 and not ctype & 0x80 and ncol == 256:   # CSM1: 8-colour blocks swapped
            pal = [pal[(i & 0xE7) | ((i & 0x08) << 1) | ((i & 0x10) >> 1)] for i in range(256)]
        px = bytearray()
        for i in range(w * h):
            if itype == 5: c = pal[d[img + i]]
            elif itype == 4: b = d[img + i // 2]; c = pal[(b >> 4) if i & 1 else (b & 15)]
            elif itype == 3: c = _col(d, img + 4 * i, 4)
            elif itype == 2: c = _col(d, img + 3 * i, 3)
            else: c = _col(d, img + 2 * i, 2)
            px += bytes(c)
        out.append((w, h, bytes(px)))
        p += tot
    return out


def crop(pic, x, y, w, h):
    W, H, px = pic
    return w, h, b''.join(px[((y + r) * W + x) * 4:((y + r) * W + x + w) * 4] for r in range(h))


if __name__ == '__main__':
    for i, (w, h, px) in enumerate(pictures(open(sys.argv[1], 'rb').read())):
        print(i, w, h)
