"""Unpack a PS2 Everybody's Tennis .XB archive: xbx.py FILE.XB OUTDIR"""
import struct, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from xb import lz, huff

def read_block(d, off):
    raw, comp = struct.unpack_from('<II', d, off)
    out, end = lz(d, off + 8, raw)
    return out, raw, comp, end

def block(d, p, fn):
    """game function 0x12C3F0: [size][flag] then data; flag 0 = stored"""
    size, flag = struct.unpack_from('<II', d, p)
    if not flag: return d[p + 8:p + 8 + size]
    return fn(d + bytes(64), p + 8, size)[0]

def decode(d, off, typ):
    """dispatch at 0x12BC3C: 0 Huffman then LZ, 1 Huffman, 2 LZ, 3 stored"""
    if typ == 3: return d[off:]
    if typ == 2: return block(d, off, lz)
    h = block(d, off, huff)
    return h if typ == 1 else block(h, 0, lz)

def unpack(d, verbose=True):
    assert d[:2] == b'xe', d[:4]
    n = struct.unpack_from('<I', d, 4)[0]
    ents = [struct.unpack_from('<II', d, 8 + 8 * i) for i in range(n)]
    draw, dcomp = struct.unpack_from('<II', d, 8 + 8 * n)
    # dcomp 0: the names are stored (PSP archives)
    dirb = d[8 + 8 * n + 8:8 + 8 * n + 8 + draw] if not dcomp else lz(d, 8 + 8 * n + 8, draw)[0]
    # names: 2 bytes then a zero-terminated string, repeated
    names, p = [], 0
    while p < len(dirb) and len(names) < n:
        q = dirb.index(b'\0', p + 2)
        names.append((dirb[p:p + 2].hex(), dirb[p + 2:q].decode('latin1')))
        p = q + 1
    files = []
    for i, (raw, offw) in enumerate(ents):
        off = (offw & 0x0FFFFFFF) * 4
        flags = offw >> 28
        nm = names[i][1] if i < len(names) else 'file%d' % i
        try:
            out = decode(d, off, flags & 3)
        except Exception as e:
            print('  ERROR', e); out = b''
        if verbose:
            print('%2d %-48s raw %6X off %6X type %d got %X%s' % (i, nm, raw, off, flags & 3, len(out), '' if len(out) == raw else '  SIZE MISMATCH'))
        files.append((nm, out))
    return files

if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    files = unpack(d)
    if len(sys.argv) > 2:
        os.makedirs(sys.argv[2], exist_ok=True)
        for nm, out in files:
            open(os.path.join(sys.argv[2], os.path.basename(nm.replace('\\', '/')) or 'x'), 'wb').write(out)

