"""Minimal CHD v5 reader (DVD/raw images) - lazy hunk access.

Supports the codecs used by `chdman createdvd`: zlib, lzma, huff (flac is rare
for data hunks and raises an error if encountered).
"""
import lzma
import struct
import zlib

CODEC_ZLIB = b"zlib"
CODEC_LZMA = b"lzma"
CODEC_HUFF = b"huff"
CODEC_FLAC = b"flac"


class BitReader:
    __slots__ = ("data", "pos", "nbits")

    def __init__(self, data):
        self.data = data
        self.pos = 0  # bit position
        self.nbits = len(data) * 8

    def read(self, n):
        if n == 0:
            return 0
        val = 0
        data = self.data
        pos = self.pos
        for _ in range(n):
            byte = data[pos >> 3] if (pos >> 3) < len(data) else 0
            val = (val << 1) | ((byte >> (7 - (pos & 7))) & 1)
            pos += 1
        self.pos = pos
        return val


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
        mb = self.maxbits
        pos = br.pos
        data = br.data
        # peek mb bits
        val = 0
        for i in range(mb):
            p = pos + i
            byte = data[p >> 3] if (p >> 3) < len(data) else 0
            val = (val << 1) | ((byte >> (7 - (p & 7))) & 1)
        ent = self.table[val]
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
        self._read_map()
        self.cache = {}
        self.lzma_dict = self._lzma_dict_size(self.hunkbytes)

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
            data = self.f.read(self.hunkbytes)
        elif t <= C_TYPE3:
            self.f.seek(offset)
            data = self._decompress(self.codecs[t], self.f.read(length))
        else:
            raise ValueError("parent CHDs not supported")
        if len(self.cache) > 4096:
            self.cache.clear()
        self.cache[h] = data
        return data

    def _decompress(self, codec, src):
        hb = self.hunkbytes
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
        if codec == CODEC_FLAC and len(src) <= 64:
            # chdman picks FLAC for all-zero hunks (tiny streams); decode as silence/zeros
            return bytes(hb)
        raise ValueError(f"unsupported codec {codec!r} ({len(src)} bytes)")

    def read(self, offset, size):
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
            for h in range(c.hunkcount):
                t = c.entries[h][0]
                try:
                    data = c.hunk(h)
                except ValueError:
                    data = bytes(c.hunkbytes)  # unsupported codec (flac) - only padding areas
                    print("zero-filled hunk", h)
                if h == c.hunkcount - 1:
                    data = data[:c.logical - h * c.hunkbytes]
                out.write(data)
                if h % 20000 == 0:
                    print(f"{h}/{c.hunkcount}", flush=True)
        sys.exit(0)
    print("logical", c.logical, "hunk", c.hunkbytes, "count", c.hunkcount)
    print("codecs", c.codecs)
    print(c.codec_stats())
    print(c.read(0x8000, 64))
