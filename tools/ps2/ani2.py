"""PS2 Everybody's Tennis animation (.ANI2) reader.
ani2.py FILE.ANI2      prints the tracks

Layout (little endian):
  00 u32 0x50, u32 track count, 8 bytes 0
  per track: u32 name length (with the 0), f32 distance to the parent joint, 8 bytes 0, name (padded to 16 bytes)
             then always 3 channels (rotation, translation, scale):
             u32 key count, 12 bytes 0, key times u32[count] (padded to 16 bytes), values vec4 f32[count]
Playback (checked by rendering the MDL):
  - times are 3ds Max ticks (4800 per second)
  - rotation keys are quaternions xyzw, conjugated relative to the MDL matrices: use (-x, -y, -z, w)
  - translation keys exist for Bip01/Pelvis; other bones keep the local bind translation from the MDL
  - parent = the earlier MDL node whose bind distance equals f (Thighs hang on Spine, Clavicles on Neck)
  - local = quat_mat(conj(q), t), world = local * parentWorld (row vectors); MDL vertices are bone-local"""
import struct, sys


def parse(d, verbose=False):
    magic, n = struct.unpack_from('<II', d, 0)
    p = 0x10
    tracks = []
    for t in range(n):
        flags, f = struct.unpack_from('<If', d, p)
        name = d[p + 0x10:p + 0x10 + flags].split(b'\0')[0].decode('latin1')
        p += 0x10 + (flags + 15 & ~15)
        chans = []
        for bit in range(3):   # rotation, translation, scale
            cnt = struct.unpack_from('<I', d, p)[0]
            p += 0x10
            times = struct.unpack_from('<%dI' % cnt, d, p)
            p += (4 * cnt + 15) & ~15
            vals = [struct.unpack_from('<4f', d, p + 16 * k) for k in range(cnt)]
            p += 16 * cnt
            chans.append((bit, times, vals))
        tracks.append((name, flags, f, chans))
        if verbose:
            print('%3d %-16s flags %x f %.4f %s' % (t, name, flags, f, ' '.join('b%d:%d' % (b, len(ti)) for b, ti, v in chans)))
    return tracks, p


def from_ani(d):
    """The menus' .ANI (e.g. /MENU/PC/PC02.XB pc02_pose.ANI, the character select pose) -> .ANI2 bytes.
    A 'scene root' track (0x10..0x60) wraps the bone tracks; their third channel is a count without keys."""
    p, out, n = 0x60, b'', 0
    if d[0x20:0x40] == bytes(0x20): raise ValueError('not a menu .ANI')
    while p + 0x20 <= len(d):
        size = 0x10 + (struct.unpack_from('<I', d, p)[0] + 15 & ~15)
        out += d[p:p + size]; p += size
        for ch in range(2):
            cnt = struct.unpack_from('<I', d, p)[0]
            size = 16 + ((4 * cnt + 15) & ~15) + 16 * cnt
            out += d[p:p + size]; p += size
        out += bytes(16); p += 16
        n += 1
    return struct.pack('<II8x', 0x50, n) + out


if __name__ == '__main__':
    d = open(sys.argv[1], 'rb').read()
    tr, end = parse(d, True)
    print('end %x of %x' % (end, len(d)))
