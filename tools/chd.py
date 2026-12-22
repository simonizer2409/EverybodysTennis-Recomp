"""Minimal CHD v5 reader - lazy hunk access.

Supports `chdman createdvd` (zlib, lzma, huff, flac) and `chdman createcd` (cdzl, cdlz, cdfl; often used for
PS2 discs too: read() then gives the 2048 data bytes of each sector). Not supported: zstd, parent files.
"""
import lzma
import struct
import zlib

CODEC_ZLIB = b"zlib"
CODEC_LZMA = b"lzma"
CODEC_HUFF = b"huff"
CODEC_FLAC = b"flac"
CD_SECTOR, CD_UNIT = 2352, 2448  # a CD sector; with its subcode as stored in a CHD


class BitReader:
    __slots__ = ("data", "pos", "nbits")

    def __init__(self, data):
        self.data = data
        self.pos = 0  # bit position
        self.nbits = len(data) * 8

    def read(self, n):
        if n == 0:
            return 0
        pos = self.pos
        self.pos = end = pos + n
        first, last = pos >> 3, (end + 7) >> 3
        val = int.from_bytes(self.data[first:last].ljust(last - first, b"\0"), "big")
        return (val >> (8 * last - end)) & ((1 << n) - 1)

    def signed(self, n):
        v = self.read(n)
        return v - (1 << n) if n and v >> (n - 1) else v

    def unary(self):
        n = 0
        while not self.read(1):
            n += 1
            if self.pos > self.nbits:
                raise ValueError("flac: data ends early")
        return n


class Huffman:
    def __init__(self, numcodes, maxbits):
        self.numcodes = numcodes
        self.maxbits = maxbits
        self.lengths = [0] * numcodes
        self.table = None

    def build(self):
        histo = [0] * 33
        for l in self.lengths:
            if l > self.maxbits:
                raise ValueError("huffman: code too long")
            histo[l] += 1
        curstart = 0
        for codelen in range(32, 0, -1):
            nextstart = (curstart + histo[codelen]) >> 1
            if codelen != 1 and nextstart * 2 != curstart + histo[codelen]:
                raise ValueError("huffman: bad tree")
            histo[codelen] = curstart
            curstart = nextstart
        # lookup table indexed by maxbits-wide peek
        mb = self.maxbits
        table = [None] * (1 << mb)
        for sym, l in enumerate(self.lengths):
            if l == 0:
                continue
            code = histo[l]
            histo[l] += 1
            shift = mb - l
            base = code << shift
            for i in range(1 << shift):
                table[base + i] = (sym, l)
        self.table = table

    def decode(self, br):
        pos = br.pos
        ent = self.table[br.read(self.maxbits)]  # a peek: the position is set below
        if ent is None:
            raise ValueError("huffman: invalid code")
        br.pos = pos + ent[1]
        return ent[0]

    def import_rle(self, br):
        numbits = 5 if self.maxbits >= 16 else (4 if self.maxbits >= 8 else 3)
        cur = 0
        while cur < self.numcodes:
            nb = br.read(numbits)
            if nb != 1:
                self.lengths[cur] = nb
                cur += 1
            else:
                nb = br.read(numbits)
                if nb == 1:
                    self.lengths[cur] = nb
                    cur += 1
                else:
                    rep = br.read(numbits) + 3
                    for _ in range(rep):
                        if cur >= self.numcodes:
                            raise ValueError("huffman: rle overflow")
                        self.lengths[cur] = nb
                        cur += 1
        self.build()

    def import_huffman(self, br):
        small = Huffman(24, 6)
        small.lengths[0] = br.read(3)
        start = br.read(3) + 1
        count = 0
        for index in range(1, 24):
            if index < start or count == 7:
                small.lengths[index] = 0
            else:
                count = br.read(3)
                small.lengths[index] = 0 if count == 7 else count
        small.build()
        temp = self.numcodes - 9
        rlefullbits = 0
        while temp:
            temp >>= 1
            rlefullbits += 1
        last = 0
        cur = 0
        while cur < self.numcodes:
            value = small.decode(br)
            if value != 0:
                last = value - 1
                self.lengths[cur] = last
                cur += 1
            else:
                count = br.read(3) + 2
                if count == 9:
                    count += br.read(rlefullbits)
                while count and cur < self.numcodes:
                    self.lengths[cur] = last
                    cur += 1
                    count -= 1
        self.build()


# ---------------------------------------------------------------- flac (16 bit, two channels)
def _flac_residual(br, s, n, order):
    method, parts = br.read(2), br.read(4)
    if method > 1:
        raise ValueError("flac: residual")
    for p in range(1 << parts):
        end = (p + 1) * (n >> parts)
        k = br.read(5 if method else 4)
        if k == (31 if method else 15):
            w = br.read(5)
            while len(s) < end:
                s.append(br.signed(w))
        else:
            while len(s) < end:
                v = br.unary() << k | br.read(k)
                s.append((v >> 1) ^ -(v & 1))
    if len(s) != n:
        raise ValueError("flac: block")


def _flac_subframe(br, n, bps):
    br.read(1)
    kind = br.read(6)
    waste = br.unary() + 1 if br.read(1) else 0
    bps -= waste
    if kind == 0:
        s = [br.signed(bps)] * n
    elif kind == 1:
        s = [br.signed(bps) for _ in range(n)]
    elif 8 <= kind <= 12 or kind >= 32:
        order = kind - 8 if kind < 32 else kind - 31
        s = [br.signed(bps) for _ in range(order)]
        shift = 0
        if kind < 32:
            co = ((), (1,), (2, -1), (3, -3, 1), (4, -6, 4, -1))[order]
        else:
            prec, shift = br.read(4) + 1, br.signed(5)
            if shift < 0:
                raise ValueError("flac: shift")
            co = [br.signed(prec) for _ in range(order)]
        _flac_residual(br, s, n, order)
        for i in range(order, n):
            s[i] += sum(c * s[i - j - 1] for j, c in enumerate(co)) >> shift
    else:
        raise ValueError("flac: subframe")
    return [v << waste for v in s] if waste else s


def flac_frames(src, size, big):
    """flac frames without a file header -> size bytes of 16 bit stereo; also returns the bytes used"""
    br = BitReader(src)
    out = []
    while len(out) * 2 < size:
        if br.read(14) != 0x3FFE:
            raise ValueError("flac: no frame")
        br.read(2)
        bs, rate, ch, depth = br.read(4), br.read(4), br.read(4), br.read(3)
        br.read(1)
        u, m = br.read(8), 0x80
        while u & m:
            if m != 0x80:
                br.read(8)
            m >>= 1
        if bs == 1: n = 192
        elif 2 <= bs <= 5: n = 576 << (bs - 2)
        elif bs == 6: n = br.read(8) + 1
        elif bs == 7: n = br.read(16) + 1
        elif bs >= 8: n = 256 << (bs - 8)
        else: raise ValueError("flac: block size")
        br.read(8 if rate == 12 else 16 if rate in (13, 14) else 0)
        br.read(8)
        if depth not in (0, 4) or ch not in (1, 8, 9, 10):
            raise ValueError("flac: format")
        a = _flac_subframe(br, n, 16 + (ch == 9))
        b = _flac_subframe(br, n, 16 + (ch in (8, 10)))
        br.pos = (br.pos + 7) & ~7
        br.read(16)
        for x, y in zip(a, b):
            if ch == 8: y = x - y
            elif ch == 9: x += y
            elif ch == 10:
                mid = x << 1 | (y & 1)
                x, y = (mid + y) >> 1, (mid - y) >> 1
            out += (x & 0xFFFF, y & 0xFFFF)
    if len(out) * 2 != size:
        raise ValueError("flac: size")
    return struct.pack((">" if big else "<") + "%dH" % len(out), *out), br.pos >> 3


# map entry compression types
C_TYPE0, C_TYPE1, C_TYPE2, C_TYPE3 = 0, 1, 2, 3
C_NONE, C_SELF, C_PARENT = 4, 5, 6
C_RLE_SMALL, C_RLE_LARGE = 7, 8
C_SELF_0, C_SELF_1, C_PARENT_SELF, C_PARENT_0, C_PARENT_1 = 9, 10, 11, 12, 13


class CHD:
    def __init__(self, path):
        self.f = open(path, "rb")
        hdr = self.f.read(124)
        if hdr[:8] != b"MComprHD":
            raise ValueError("not a CHD")
        version = struct.unpack(">I", hdr[12:16])[0]
        if version != 5:
            raise ValueError("only CHD v5 supported")
        self.codecs = [hdr[16 + 4 * i:20 + 4 * i] for i in range(4)]
        self.logical, self.mapoffset, self.metaoffset = struct.unpack(">QQQ", hdr[32:56])
        self.hunkbytes, self.unitbytes = struct.unpack(">II", hdr[56:64])
        self.hunkcount = (self.logical + self.hunkbytes - 1) // self.hunkbytes
        for c in self.codecs:
            if c in (b"zstd", b"cdzs"):
                raise ValueError("CHD files with zstd are not supported")
        self._read_map()
        self.cache = {}
        self.cd = self.unitbytes == CD_UNIT
        self.lzma_dict = self._lzma_dict_size(self.hunkbytes // CD_UNIT * CD_SECTOR if self.cd else self.hunkbytes)
        self.skip = 0  # where the 2048 data bytes of a CD sector begin
        self.size = self.logical  # size of the image read() shows
        if self.cd:
            self.size = self.logical // CD_UNIT * 2048
            pvd = self._stored(16 * CD_UNIT, CD_SECTOR)
            self.skip = next((o for o in (0, 16, 24) if pvd[o + 1:o + 6] == b"CD001"), None)
            if self.skip is None:
                raise ValueError("no data track at the start of this CHD")

    @staticmethod
    def _lzma_dict_size(reduce):
        # LzmaEncProps_Normalize for level 9 with reduceSize=hunkbytes
        d = 1 << 26
        for i in range(11, 31):
            if reduce <= (2 << i):
                d = 2 << i
                break
            if reduce <= (3 << i):
                d = 3 << i
                break
        return d

    def _read_map(self):
        self.f.seek(self.mapoffset)
        if self.codecs[0] == bytes(4):  # not compressed: only the place of each hunk (0: empty)
            at = struct.unpack(">%dI" % self.hunkcount, self.f.read(4 * self.hunkcount))
            self.entries = [(C_NONE, a * self.hunkbytes, self.hunkbytes) for a in at]
            self.crcs = [None] * self.hunkcount
            return
        raw = self.f.read(16)
        mapbytes = struct.unpack(">I", raw[0:4])[0]
        firstoffs = int.from_bytes(raw[4:10], "big")
        lengthbits, selfbits, parentbits = raw[12], raw[13], raw[14]
        comp = self.f.read(mapbytes)
        br = BitReader(comp)
        dec = Huffman(16, 8)
        dec.import_rle(br)
        types = bytearray(self.hunkcount)
        last = 0
        rep = 0
        for h in range(self.hunkcount):
            if rep > 0:
                types[h] = last
                rep -= 1
                continue
            v = dec.decode(br)
            if v == C_RLE_SMALL:
                types[h] = last
                rep = 2 + dec.decode(br)
            elif v == C_RLE_LARGE:
                types[h] = last
                rep = 2 + 16 + (dec.decode(br) << 4)
                rep += dec.decode(br)
            else:
                types[h] = last = v
        self.entries = []
        crcs = self.crcs = [None] * self.hunkcount
        cur = firstoffs
        last_self = 0
        last_parent = 0
        upb = self.hunkbytes // self.unitbytes
        for h in range(self.hunkcount):
            t = types[h]
            offset = cur
            length = 0
            if t <= C_TYPE3:
                length = br.read(lengthbits)
                cur += length
                crcs[h] = br.read(16)
            elif t == C_NONE:
                length = self.hunkbytes
                cur += length
                crcs[h] = br.read(16)
            elif t == C_SELF:
                last_self = offset = br.read(selfbits)
            elif t == C_PARENT:
                offset = br.read(parentbits)
                last_parent = offset
            elif t in (C_SELF_1, C_SELF_0):
                if t == C_SELF_1:
                    last_self += 1
                t = C_SELF
                offset = last_self
            elif t == C_PARENT_SELF:
                t = C_PARENT
                last_parent = offset = (h * self.hunkbytes) // self.unitbytes
            elif t in (C_PARENT_1, C_PARENT_0):
                if t == C_PARENT_1:
                    last_parent += upb
                t = C_PARENT
                offset = last_parent
            else:
                raise ValueError(f"bad map type {t}")
            self.entries.append((t, offset, length))

    @staticmethod
    def crc16(data):
        crc = 0xFFFF
        for b in data:
            crc ^= b << 8
            for _ in range(8):
                crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
        return crc

    def codec_stats(self):
        stats = {}
        for t, _, _ in self.entries:
            name = self.codecs[t].decode() if t <= 3 else {4: "none", 5: "self", 6: "parent"}[t]
            stats[name] = stats.get(name, 0) + 1
        return stats

    def hunk(self, h):
        c = self.cache.get(h)
        if c is not None:
            return c
        t, offset, length = self.entries[h]
        if t == C_SELF:
            data = self.hunk(offset)
        elif t == C_NONE:
            self.f.seek(offset)
            data = self.f.read(self.hunkbytes) if offset else bytes(self.hunkbytes)
        elif t <= C_TYPE3:
            self.f.seek(offset)
            data = self._decompress(self.codecs[t], self.f.read(length))
        else:
            raise ValueError("parent CHDs not supported")
        if len(self.cache) * self.hunkbytes > 32 << 20:
            self.cache.clear()
        self.cache[h] = data
        return data

    def _decompress(self, codec, src):
        hb = self.hunkbytes
        if codec in (b"cdzl", b"cdlz", b"cdfl"):
            return self._decompress_cd(codec, src)
        return self._decompress_plain(codec, src, hb)

    def _decompress_cd(self, codec, src):
        """a CD hunk: the sectors, then their subcode. The sync bytes and ECC that chdman leaves out stay empty"""
        n = self.hunkbytes // CD_UNIT
        if codec == b"cdfl":
            base, used = flac_frames(src, n * CD_SECTOR, True)
        else:
            head = (n + 7) // 8
            used = head + (2 if self.hunkbytes < 65536 else 3)
            ln = int.from_bytes(src[head:used], "big")
            base = self._decompress_plain(CODEC_ZLIB if codec == b"cdzl" else CODEC_LZMA, src[used:used + ln], n * CD_SECTOR)
            used += ln
        if len(base) != n * CD_SECTOR:
            raise ValueError("damaged CD hunk")
        sub = zlib.decompress(src[used:], -15)
        return b"".join(base[i * CD_SECTOR:(i + 1) * CD_SECTOR] + sub[i * 96:(i + 1) * 96] for i in range(n))

    def _decompress_plain(self, codec, src, hb):
        if codec == CODEC_ZLIB:
            return zlib.decompress(src, -15, hb)[:hb]
        if codec == CODEC_LZMA:
            d = lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=[{
                "id": lzma.FILTER_LZMA1, "dict_size": self.lzma_dict,
                "lc": 3, "lp": 0, "pb": 2}])
            out = d.decompress(src, max_length=hb)
            return out
        if codec == CODEC_HUFF:
            br = BitReader(src)
            dec = Huffman(256, 16)
            dec.import_huffman(br)
            table = dec.table
            data = src
            pos = br.pos
            out = bytearray(hb)
            n = len(data)
            for i in range(hb):
                byte_i = pos >> 3
                chunk = int.from_bytes(data[byte_i:byte_i + 3].ljust(3, b"\0"), "big")
                val = (chunk >> (8 - (pos & 7))) & 0xFFFF
                sym, l = table[val]
                out[i] = sym
                pos += l
            return bytes(out)
        if codec == CODEC_FLAC and src[:1] in (b"L", b"B"):
            return flac_frames(src[1:], hb, src[:1] == b"B")[0]
        raise ValueError(f"unsupported codec {codec!r} ({len(src)} bytes)")

    def read(self, offset, size):
        if not self.cd:
            return self._stored(offset, size)
        out = bytearray()
        while size > 0:
            s, o = divmod(offset, 2048)
            take = min(size, 2048 - o)
            out += self._stored(s * CD_UNIT + self.skip + o, take)
            offset += take
            size -= take
        return bytes(out)

    def _stored(self, offset, size):
        out = bytearray()
        hb = self.hunkbytes
        while size > 0:
            h, o = divmod(offset, hb)
            data = self.hunk(h)
            take = min(size, hb - o)
            out += data[o:o + take]
            offset += take
            size -= take
        return bytes(out)


if __name__ == "__main__":
    import sys
    c = CHD(sys.argv[1])
    if len(sys.argv) > 3 and sys.argv[2] == "iso":
        # write the raw image: python chd.py game.chd iso out.iso
        with open(sys.argv[3], "wb") as out:
            step = 1 << 20
            for at in range(0, c.size, step):
                out.write(c.read(at, min(step, c.size - at)))
                if at % (64 * step) == 0:
                    print(f"{at // step}/{c.size // step} MB", flush=True)
        sys.exit(0)
    print("logical", c.logical, "hunk", c.hunkbytes, "count", c.hunkcount)
    print("codecs", c.codecs)
    print(c.codec_stats())
    print(c.read(0x8000, 64))
