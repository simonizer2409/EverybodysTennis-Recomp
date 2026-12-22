"""Export a PS2 Everybody's Tennis character model (MDL + MTL + MTI) to OBJ + MTL + PNG (bind pose).
mdl2obj.py MODEL_BASE OUTDIR      e.g. mdl2obj.py jun_c00/pc02_t00_c00 out/jun

MDL layout found so far:
  0x000  header, 0x120: nodes, 0x120 bytes each, more if the name has over 15 letters (+0 type, +0x44 id (1-based), +0x48 name length, +0x50 name, +0x60 world 4x4 row-major)
  then sub-meshes, one material group after the other in MTL order:
    [group: count, ?, 0x00020002 / 0x00020000 / 2 / 0, 0]   (before a material's first sub-mesh; count = its sub-meshes)
    sub-mesh: [nbones][6 bone ids (1-based)][nbatch][?][?][u16 ?][u16 mesh node id][u16][u16][0x0c][0x20|0x30|0x60|0x70][pad]
    per batch: bbox min/max/centre (3 vec4), radius, 8 ints, pad, then a VIF1 packet:
      UNPACK V4-32 @35 x1 header, V4-32 @36 positions (w = skin weight), V4-16 normals
      (w: bit15 = strip restart (ADC), bit13 = more influences follow, bits0-12 = matrix slot*8),
      colour fill, V4-32 UVs (u, v, 1, +-1). Entries with bit13 add up to one vertex.
  Positions are local to their bone and, like the normals, pre-multiplied by the weight:
  world = sum(p_i * R_i + w_i * T_i) over the entries of a vertex. Morph targets (face) are skipped.
MTL: u32 count, 0x50-byte texture entries (w, h, psm 0x13 = 8 bit + CLUT, size), then 0x40-byte materials
     at 0x2D0 + 0x50 * textures (0x690 with 12; name at +0x30, texture index s16 at +0x20, colour floats at +0). MTI: per texture pixels + 1 KiB CLUT."""
import math, os, re, struct, sys, zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from vif import walk


def png_rgba(p, w, h, px):
    raw = b''.join(b'\0' + bytes(px[y * w * 4:(y + 1) * w * 4]) for y in range(h))
    def chunk(t, b): return struct.pack('>I', len(b)) + t + b + struct.pack('>I', zlib.crc32(t + b) & 0xffffffff)
    open(p, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) +
                        chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def textures(mtl, mti):
    n = struct.unpack_from('<I', mtl, 0x10)[0]
    off, res = 0, []
    for i in range(n):
        e = mtl[0x20 + i * 0x50:0x70 + i * 0x50]
        w, h = struct.unpack_from('<HH', e, 2); psm = e[12]; sz = struct.unpack_from('<I', e, 0x10)[0]
        if psm == 0x14 and w * h == sz * 2:  # 4 bit, 16 colours (64 bytes, no CSM1 swizzle), low nibble first
            pal = mti[off + sz:off + sz + 64]
            cl = [bytes((pal[4 * k], pal[4 * k + 1], pal[4 * k + 2], min(255, pal[4 * k + 3] * 2))) for k in range(16)]
            res.append((w, h, b''.join(cl[c >> s & 15] for c in mti[off:off + sz] for s in (0, 4))))
            off += sz + 64
            continue
        if psm != 0x13 or w * h != sz: break
        idx = mti[off:off + sz]; pal = mti[off + sz:off + sz + 1024]; off += sz + 1024
        cl = []
        for k in range(256):
            j = (k & ~0x18) | ((k & 0x08) << 1) | ((k & 0x10) >> 1)  # CLUT CSM1 order
            r, g, b, a = pal[j * 4:j * 4 + 4]
            cl.append(bytes((r, g, b, min(255, a * 2))))
        res.append((w, h, b''.join(cl[c] for c in idx)))
    return res


def materials(mtl):
    # records: 0x30 bytes, then the name, zero-terminated and padded to 16 bytes
    # after the texture entries: u32 count of 0x2A0-byte blocks (shading ramps; Gloria has 2, the others 1), then those
    o = 0x20 + 0x50 * struct.unpack_from('<I', mtl, 0x10)[0]
    res, o = [], o + 0x10 + 0x2A0 * struct.unpack_from('<I', mtl, o)[0]
    for i in range(struct.unpack_from('<I', mtl, 0)[0]):
        if o + 0x30 > len(mtl): break
        col = struct.unpack_from('<3f', mtl, o)
        tex = struct.unpack_from('<h', mtl, o + 0x20)[0]
        raw = mtl[o + 0x30:].split(b'\0')[0]
        # +0x26 == 7: skin. Its texture alpha is a mask for the skin shading (0 = lashes, stockings, socks), like the
        # others' gloss mask, and no cut-out: nothing on a body has holes, only the racket's strings (racket.py)
        cut = False
        res.append((raw.decode('ascii', 'replace'), tex, tuple(min(1.0, c / 128.0) for c in col), cut))
        o += 0x30 + ((len(raw) // 16 + 1) * 16 if raw else 0)   # (Kaito's second outfit has one without a name)
    return res


def xf(W, p):
    x, y, z = p
    return (x * W[0] + y * W[4] + z * W[8] + W[12], x * W[1] + y * W[5] + z * W[9] + W[13], x * W[2] + y * W[6] + z * W[10] + W[14])


def xn(W, n):
    x, y, z = n
    return (x * W[0] + y * W[4] + z * W[8], x * W[1] + y * W[5] + z * W[9], x * W[2] + y * W[6] + z * W[10])


def batch_starts(d):
    r = []
    for o in range(0, len(d) - 8, 4):
        # (the 16 bytes a packet starts with can hold leftovers that look like another start: Ryu's fifth colour)
        if d[o:o + 8] == b'\x04\x04\x00\x01\x35\x80\x01\x6c' and not (r and o - r[-1] < 24): r.append(o)
    return r


def parse(d):
    nodes = []
    o = 0x120
    for i in range(128):  # numbered from 1; the name's field is its length (with the 0) rounded up to 16 bytes
        num, ln = struct.unpack_from('<2I', d, o + 0x44)
        if num != i + 1 or not 1 < ln <= 64: break
        nm = d[o + 0x50:o + 0x50 + ln].split(b'\0')[0]
        nm = nm.decode() if all(31 < c < 127 for c in nm) else 'node%d' % num   # a few helpers have Japanese names
        o += (ln + 15) & ~15
        nodes.append((nm, struct.unpack_from('<16f', d, o + 0x50)))
        o += 0x110
    subs = []
    for m in re.finditer(re.compile(b'\x01\x00\x0c[\x20\x30\x60\x70]', re.S), d):
        h = m.start() - 0x2E
        if h % 4: continue
        nb = struct.unpack_from('<I', d, h)[0]
        if nb > 6: continue
        # a material's first sub-mesh: [number of its sub-meshes, ?, 0x00020002 / 0x00020000 / 2 / 0, 0] before it;
        # the others have 0x80808080 there
        cnt, _, fl = struct.unpack_from('<3I', d, h - 16)
        group = cnt < 0x100 and fl in (0x00020002, 0x00020000, 2, 0)
        node = struct.unpack_from('<H', d, h + 0x2A)[0]
        subs.append(dict(h=h, bones=list(struct.unpack_from('<%dI' % nb, d, h + 4)), nbat=struct.unpack_from('<I', d, h + 0x1C)[0],
                         group=group, node=node))
    starts = batch_starts(d)
    mat, left = -1, 0
    for s in subs:   # the header's count says how many sub-meshes are the material's (the next header comes after them)
        s['group'] = s['group'] and left <= 0
        if s['group']: mat += 1; left = struct.unpack_from('<I', d, s['h'] - 16)[0]
        left -= 1; s['mat'] = mat
        s['batches'] = [x for x in starts if x > s['h']][:s['nbat']]
    return nodes, subs


def batch(d, s, bones, nodes, offs=None):
    """offs: optional {vertex entry index: (dx, dy, dz)} added before skinning (face morphs)"""
    ups = []
    for (o, cmd, imm, num, pl, cyc) in walk(d, s, limit=40):
        if cmd & 0x60 != 0x60: continue
        if ups and cmd == 0x6C and imm & 0x3FF == 0x35: break
        ups.append((cmd, num, pl))
    pos, nrm = ups[1], ups[2]
    uv = [u for u in ups[3:] if u[0] == 0x6C][0]
    P = [struct.unpack_from('<4f', pos[2], 16 * i) for i in range(pos[1])]
    if offs:
        P = [(p[0] + offs[i][0], p[1] + offs[i][1], p[2] + offs[i][2], p[3]) if i in offs else p for i, p in enumerate(P)]
    N = [struct.unpack_from('<4h', nrm[2], 8 * i) for i in range(nrm[1])]
    U = [struct.unpack_from('<4f', uv[2], 16 * i) for i in range(uv[1])]
    skinned = any(n[3] & 0x2000 for n in N)
    out, acc, accn = [], [0.0] * 3, [0.0] * 3
    for p, n in zip(P, N):
        flag = n[3] & 0xFFFF
        slot = (flag & 0x1FFF) >> 3
        W = nodes[bones[min(slot, len(bones) - 1)] - 1][1] if bones else nodes[0][1]
        w = p[3] if skinned else 1.0
        # positions and normals of skinned entries are stored pre-multiplied by their weight:
        # world = sum(p_i * R_i + w_i * T_i)
        q = xn(W, p[:3]); nn = xn(W, [c / 16384.0 for c in n[:3]])
        acc = [acc[k] + q[k] + w * W[12 + k] for k in range(3)]; accn = [accn[k] + nn[k] for k in range(3)]
        if not flag & 0x2000:
            out.append((tuple(acc), tuple(accn), bool(flag & 0x8000)))
            acc, accn = [0.0] * 3, [0.0] * 3
    m = min(len(out), len(U))
    return out[:m], [(u[0], u[1]) for u in U[:m]]


def export(base, outdir, skip=('iki',)):
    d = open(base + '.MDL', 'rb').read(); mtl = open(base + '.MTL', 'rb').read(); mti = open(base + '.MTI', 'rb').read()
    os.makedirs(outdir, exist_ok=True)
    name = os.path.basename(base)
    texs = textures(mtl, mti); mats = materials(mtl)
    cutout = {m[1] for m in mats if m[3]}
    for i, (w, h, px) in enumerate(texs):
        px = bytearray(px)
        for k in range(3, len(px), 4): px[k] = 0 if i in cutout and px[k] < 8 else 255
        png_rgba(os.path.join(outdir, 'tex%02d.png' % i), w, h, px)
    nodes, subs = parse(d)
    V, VT, VN, F = [], [], [], {}
    for s in subs:
        if s['mat'] >= len(mats) or mats[s['mat']][0] in skip: continue
        for b in s['batches']:
            vs, uvs = batch(d, b, s['bones'], nodes)
            base_i = len(V)
            for (p, n, _), u in zip(vs, uvs):
                V.append((p[0], -p[1], p[2])); VN.append((n[0], -n[1], n[2])); VT.append((u[0], 1 - u[1]))
            for i in range(2, len(vs)):
                if vs[i][2]: continue
                a, bb, c = base_i + i - 2, base_i + i - 1, base_i + i
                A, B, C = V[a], V[bb], V[c]
                g = ((B[1] - A[1]) * (C[2] - A[2]) - (B[2] - A[2]) * (C[1] - A[1]),
                     (B[2] - A[2]) * (C[0] - A[0]) - (B[0] - A[0]) * (C[2] - A[2]),
                     (B[0] - A[0]) * (C[1] - A[1]) - (B[1] - A[1]) * (C[0] - A[0]))
                nsum = [VN[a][k] + VN[bb][k] + VN[c][k] for k in range(3)]
                if sum(g[k] * nsum[k] for k in range(3)) < 0: a, bb = bb, a
                F.setdefault(s['mat'], []).append((a, bb, c))
    with open(os.path.join(outdir, name + '.mtl'), 'w') as f:
        for i, (mn, tex, col, cut) in enumerate(mats):
            f.write('newmtl %s\nKa 0 0 0\nKd %.3f %.3f %.3f\nKs 0 0 0\n' % (mn, *col) if tex < 0 else 'newmtl %s\nKa 0 0 0\nKd 1 1 1\nKs 0 0 0\n' % mn)
            if 0 <= tex < len(texs):
                f.write('map_Kd tex%02d.png\n' % tex)
                if cut: f.write('map_d tex%02d.png\n' % tex)
            f.write('\n')
    with open(os.path.join(outdir, name + '.obj'), 'w') as f:
        f.write('# exported from the PS2 disc by tools/ps2/mdl2obj.py\nmtllib %s.mtl\n' % name)
        for v in V: f.write('v %.5f %.5f %.5f\n' % v)
        for t in VT: f.write('vt %.5f %.5f\n' % t)
        for n in VN:
            l = math.sqrt(sum(c * c for c in n)) or 1
            f.write('vn %.4f %.4f %.4f\n' % tuple(c / l for c in n))
        for mi in sorted(F):
            f.write('g %s\nusemtl %s\n' % (mats[mi][0], mats[mi][0]))
            for a, b, c in F[mi]: f.write('f %d/%d/%d %d/%d/%d %d/%d/%d\n' % (a + 1, a + 1, a + 1, b + 1, b + 1, b + 1, c + 1, c + 1, c + 1))
    print('%d vertices, %d triangles, %d textures, %d materials' % (len(V), sum(len(x) for x in F.values()), len(texs), len(mats)))
    for mi in sorted(F): print('  %-18s tex %2d  %4d tris' % (mats[mi][0], mats[mi][1], len(F[mi])))


if __name__ == '__main__':
    export(sys.argv[1], sys.argv[2])
