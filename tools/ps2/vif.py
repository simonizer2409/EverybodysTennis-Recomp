"""PS2 VIF1 packet walker for the MDL geometry of PS2 Everybody's Tennis (finding the layout)."""
import struct, sys

VL_SIZE = {0: 4, 1: 2, 2: 1, 3: 2}  # bytes per component (V4-5 handled separately)


def unpack_size(vn, vl, num, cl, wl):
    if vn == 3 and vl == 3:  # V4-5: one u16 per vector
        esz = 2
    else:
        esz = VL_SIZE[vl] * (vn + 1)
    if cl == 0: reads = 0
    elif wl <= cl: reads = num
    else: reads = (num // wl) * cl + min(num % wl, cl)
    return (esz * reads + 3) & ~3


def walk(d, pos, end=None, limit=100000):
    """yield (offset, cmd, imm, num, payload) until an unknown command"""
    cl, wl = 1, 1
    end = end or len(d)
    while pos + 4 <= end and limit:
        limit -= 1
        w = struct.unpack_from('<I', d, pos)[0]
        cmd = (w >> 24) & 0x7F; num = (w >> 16) & 0xFF; imm = w & 0xFFFF
        p0 = pos; pos += 4
        if cmd & 0x60 == 0x60:
            vn = (cmd >> 2) & 3; vl = cmd & 3
            n = num or 256
            sz = unpack_size(vn, vl, n, cl, wl)
            yield (p0, cmd, imm, n, d[pos:pos + sz], (cl, wl))
            pos += sz
        elif cmd == 0x01: cl, wl = imm & 0xFF, imm >> 8; yield (p0, cmd, imm, 0, b'', (cl, wl))
        elif cmd in (0x00, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x10, 0x11, 0x13, 0x14, 0x15, 0x17):
            yield (p0, cmd, imm, num, b'', None)
        elif cmd == 0x20: yield (p0, cmd, imm, 0, d[pos:pos + 4], None); pos += 4
        elif cmd in (0x30, 0x31): yield (p0, cmd, imm, 0, d[pos:pos + 16], None); pos += 16
        elif cmd == 0x4A: pos += (num or 256) * 8; yield (p0, cmd, imm, num, b'', None)
        elif cmd in (0x50, 0x51): pos += (imm or 65536) * 16; yield (p0, cmd, imm, 0, b'', None)
        else:
            return


if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    pos = int(sys.argv[2], 16)
    n = int(sys.argv[3]) if len(sys.argv) > 3 else 40
    for i, (o, cmd, imm, num, pl, cyc) in enumerate(walk(d, pos)):
        if i >= n: break
        print('%06X cmd %02X imm %04X num %3d len %4d %s' % (o, cmd, imm, num, len(pl), cyc or ''))
