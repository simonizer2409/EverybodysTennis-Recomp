"""Everybody's Tennis PS2 .XB: LZ decoder (game function 0x12C2E0) and archive helpers."""
import struct, sys

def lz(src, pos, rawsize):
    out = bytearray()
    while len(out) < rawsize:
        b = src[pos]; pos += 1
        if b & 3 == 0:
            n = (b >> 2) + 1
            out += src[pos:pos + n]; pos += n
            continue
        if b & 1:
            v = b | (src[pos] << 8); pos += 1
            n = ((v >> 1) & 7) + 3; dist = v >> 4
        else:
            v = b | (src[pos] << 8) | (src[pos + 1] << 16); pos += 2
            n = ((v >> 2) & 0x3FF) + 3; dist = v >> 12
        s = len(out) - dist
        for i in range(n): out.append(out[s + i])
    return bytes(out[:rawsize]), pos

def huff(src, pos, rawsize):
    """game functions 0x12C0C0 (table) + 0x12C1F0 (decode); returns data, position after the table"""
    maxbits = src[pos]; pos += 1
    table = [(0, 0)] * 1024
    code = 0
    for ln in range(1, maxbits + 1):
        cnt = src[pos]; pos += 1
        for _ in range(cnt):
            rev = 0; c = code
            for _ in range(ln):
                rev = (rev << 1) | (c & 1); c >>= 1
            sym = src[pos]; pos += 1
            step = 1 << ln
            i = rev
            while i < 1024:
                table[i] = (ln, sym); i += step
            if ln < 11: code += 1
        code <<= 1
    if pos & 1: pos += 1
    out = bytearray(); bits = 0; nb = 0
    while len(out) < rawsize:
        if nb < 16:
            bits |= (src[pos] | (src[pos + 1] << 8)) << nb; pos += 2; nb += 16
        ln, sym = table[bits & 0x3FF]
        if ln < 11:
            out.append(sym); bits >>= ln; nb -= ln
        else:
            nb -= 10; bits >>= 10
            if nb < 16:
                bits |= (src[pos] | (src[pos + 1] << 8)) << nb; pos += 2; nb += 16
            out.append(bits & 0xFF); bits >>= 8; nb -= 8
    return bytes(out), pos

if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    off = int(sys.argv[2], 16); raw = int(sys.argv[3], 16)
    out, end = lz(d, off, raw)
    print('consumed to %X' % end, file=sys.stderr)
    sys.stdout.buffer.write(out)
