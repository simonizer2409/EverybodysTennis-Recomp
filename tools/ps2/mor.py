"""PS2 Everybody's Tennis face expression track (.MOR, one next to each .ANI2 that changes the face).
mor.py FILE.MOR      prints the tracks

Layout (little endian), like ANI2:
  00 u32 0x50, u32 track count, 8 bytes 0
  per track: u32 name length (with the 0), u32 key count, 8 bytes 0,
             name "face\\x01<expression>" padded to 16 bytes,
             key times u32[count] (3ds Max ticks, 4800 per second) padded to 16 bytes,
             weights f32[count] padded to 16 bytes (linear between keys; 1 = full expression)
  The expression names are the face morph targets of the MDL (tools/ps2/facemorph.py), e.g. blink_eye.
  Example mo_pc02_ad00 (standing): blink_eye 0 -> 1 at 0.05 s -> 0 at 0.1 s, held to 2 s (loops)."""
import struct, sys


def parse(d):
    """-> [(expression, [(seconds, weight)])]"""
    magic, n = struct.unpack_from('<II', d, 0)
    p = 0x10
    out = []
    for _ in range(n):
        ln, cnt = struct.unpack_from('<II', d, p)
        p += 0x10
        name = d[p:p + ln].split(b'\0')[0].split(b'\x01')[-1].decode('latin1')
        p += (ln + 15) & ~15
        times = struct.unpack_from('<%dI' % cnt, d, p)
        p += (4 * cnt + 15) & ~15
        vals = struct.unpack_from('<%df' % cnt, d, p)
        p += (4 * cnt + 15) & ~15
        out.append((name, [(t / 4800.0, v) for t, v in zip(times, vals)]))
    return out


if __name__ == '__main__':
    for name, keys in parse(open(sys.argv[1], 'rb').read()):
        print('%-14s %s' % (name, ' '.join('%.2f:%.2f' % k for k in keys)))
