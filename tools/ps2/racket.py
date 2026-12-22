"""PS2 racket model (e.g. jun_c00/racket_02.{MDL,MTL,MTI}): unskinned, in the Racket node's space.
The MDL has no node table, so mdl2obj.parse does not apply; the batches are found directly.

MTL: u32 count (also at 0x10), 0x50-byte texture entries at 0x20 (w, h at +2, psm at +12: 0x14 = 4 bit
     + 16-colour CLUT, 0x13 = 8 bit), materials after them and zero padding (0x30 bytes + name,
     texture s16 at +0x20). The strings' texture has alpha 0/255: drawn with alpha test.
MTI: per texture the pixels (4 bit: low nibble first) and the CLUT (RGBA, alpha 0..128).
Batches: the VIF start pattern; every batch up to the next sub-mesh header belongs to it. Material per
batch from the sub-mesh order: frame, grip, strings (the last batch's header is not matched by the
regex, it is the one left over)."""
import re, struct, sys, os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vif import walk
import mdl2obj

START = b'\x04\x04\x00\x01\x35\x80\x01\x6c'


def textures(mtl, mti):
    n = struct.unpack_from('<I', mtl, 0x10)[0]
    off, res = 0, []
    for i in range(n):
        e = mtl[0x20 + i * 0x50:0x70 + i * 0x50]
        w, h = struct.unpack_from('<HH', e, 2); psm = e[12]
        if psm == 0x14:
            sz = w * h // 2; ncol = 16
        elif psm == 0x13:
            sz = w * h; ncol = 256
        else:
            raise ValueError('texture %d: psm %#x' % (i, psm))
        idx = mti[off:off + sz]; pal = mti[off + sz:off + sz + ncol * 4]; off += sz + ncol * 4
        cl = []
        for k in range(ncol):
            j = (k & ~0x18) | ((k & 0x08) << 1) | ((k & 0x10) >> 1) if ncol == 256 else k
            r, g, b, a = pal[j * 4:j * 4 + 4]
            cl.append(bytes((r, g, b, min(255, a * 2))))
        if ncol == 16:
            px = b''.join(cl[c & 15] + cl[c >> 4] for c in idx)
        else:
            px = b''.join(cl[c] for c in idx)
        res.append((w, h, px))
    return res


def materials(mtl):
    n = struct.unpack_from('<I', mtl, 0)[0]
    res, o = [], 0x20 + struct.unpack_from('<I', mtl, 0x10)[0] * 0x50
    while o < len(mtl) and not any(mtl[o:o + 16]): o += 16  # padding (racket_02: materials at 0x120)
    for i in range(n):
        col = struct.unpack_from('<3f', mtl, o)
        tex = struct.unpack_from('<h', mtl, o + 0x20)[0]
        raw = mtl[o + 0x30:].split(b'\0')[0]
        res.append((raw.decode('ascii', 'replace'), tex, tuple(min(1.0, c / 128.0) for c in col), mtl[o + 0x26]))
        o += 0x30 + (len(raw) // 16 + 1) * 16
    return res


def batches(d):
    """[(material index, [(pos, normal, restart)], [(u, v)])]"""
    heads = []
    for m in re.finditer(re.compile(b'\x01\x00\x0c[\x20\x30\x70]', re.S), d):
        h = m.start() - 0x2E
        if h % 4 == 0 and struct.unpack_from('<I', d, h)[0] <= 6: heads.append(h)
    starts = [o for o in range(0, len(d) - 8, 4) if d[o:o + 8] == START]
    out = []
    for b in starts:
        mat = sum(1 for h in heads if h < b) - 1
        if mat < 0: mat = 0
        vs, uvs = mdl2obj.batch(d, b, [], [('Racket', [1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0, 0, 0, 0, 0, 1.0])])
        out.append((mat, vs, uvs))
    return out, heads, starts


if __name__ == '__main__':
    base = sys.argv[1]
    d = open(base + '.MDL', 'rb').read(); mtl = open(base + '.MTL', 'rb').read(); mti = open(base + '.MTI', 'rb').read()
    print('mats', materials(mtl))
    bs, heads, starts = batches(d)
    print('heads', heads, 'starts', starts)
    for mat, vs, uvs in bs:
        ys = [v[0][1] for v in vs]
        print('mat', mat, len(vs), 'y %.3f..%.3f' % (min(ys), max(ys)), 'uv', uvs[0])
    for i, (w, h, px) in enumerate(textures(mtl, mti)):
        a = sorted(set(px[3::4]))
        print('tex', i, w, h, 'alpha', a[:8], len(a))
        if len(sys.argv) > 2:
            mdl2obj.png_rgba(os.path.join(sys.argv[2], 'racket_tex%d.png' % i), w, h, px)
