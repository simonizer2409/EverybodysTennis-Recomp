"""Face morph targets of a PS2 Everybody's Tennis character MDL.

After the VIF packet of every face batch the MDL stores a table with one record per expression, in the order
of the name table at the end of the MDL (u32 count, then entries "face\\x01<name>"). The low byte of the word
0x10 before the batch is the number of expressions. A record is 16 bytes: [n + 3, n, 3, 0] followed by
  VIF UNPACK V4-32 @1 x1 (u32 count, rest unused)  +  UNPACK V4-32 @5 x n (f32 dx, dy, dz, u32 vertex index),
in face-node space, or 16 zero bytes if the expression does not move this batch. So the zero records before,
between and after the blocks say which expression a block belongs to (checked on all 14 characters).
Before the table: the moved vertices' rest positions (w 0) and, for vertices shared between bones, their weights
(UNPACK V1-32 @5)."""
import struct

BLOCK = b'\x04\x04\x00\x01\x01\x80\x01\x6c'

def names(d):
    # u32 count (16 bytes), then per entry: u32 name length (16 bytes), name padded to a multiple of 16 bytes
    o = d.rfind(b'face\x01') - 0x10
    while True:   # walk back to the first entry
        prev = d.rfind(b'face\x01', 0, o) - 0x10
        if prev < 0 or o - prev > 0x40: break
        o = prev
    n = struct.unpack_from('<I', d, o - 0x10)[0]
    res = []
    for i in range(n):
        ln = struct.unpack_from('<I', d, o)[0]
        res.append(d[o + 0x10:o + 0x10 + ln].split(b'\x01')[1].split(b'\0')[0].decode())   # length includes the 0
        o += 0x10 + (ln + 15) // 16 * 16
    return res


def load(d, subs):
    """-> {batch offset: {name: {vertex index: (dx, dy, dz)}}}"""
    NAMES = names(d)
    out = {}
    from mdl2obj import batch_starts
    starts = batch_starts(d) + [len(d)]
    for s in subs:
        for o in s['batches']:
            end = min(_next_sub(subs, s), next(x for x in starts if x > o))
            p = d.find(BLOCK, o + 8, end)
            if p < 0: continue
            # zero records before the first block (its own record is at p - 24)
            q = p - 24; i = 0; lo = o
            w = d.rfind(b'\x04\x04\x00\x01\x05\x80', o, p)
            if w > 0 and d[w + 7] == 0x60: lo = w + 8 + 4 * (d[w + 6] or 256) + 15 & ~15   # weights may be 0 too
            while q - 16 >= lo and d[q - 16:q] == bytes(16): i += 1; q -= 16
            res = {}
            while p > 0:
                n = d[p + 0x26] or 256; q = p + 0x28
                if i >= len(NAMES): raise ValueError('face batch %X: more blocks than expressions' % o)
                res[NAMES[i]] = {struct.unpack_from('<I', d, q + 16 * k + 12)[0]: struct.unpack_from('<3f', d, q + 16 * k) for k in range(n)}
                e = q + 16 * n
                p = d.find(BLOCK, e, end)
                i += 1 + (p - e - 24) // 16
            out[o] = res
    return out


def blend(morphs, batch_off, weights):
    """weights {name: w} -> {vertex index: offset} for one batch"""
    r = {}
    for name, w in weights.items():
        for vi, dl in morphs.get(batch_off, {}).get(name, {}).items():
            a = r.get(vi, (0.0, 0.0, 0.0)); r[vi] = (a[0] + w * dl[0], a[1] + w * dl[1], a[2] + w * dl[2])
    return r


def _next_sub(subs, s):
    later = [x['h'] for x in subs if x['h'] > s['h']]
    return min(later) if later else s['batches'][-1] + 0x4000
