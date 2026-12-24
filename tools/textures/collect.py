#!/usr/bin/env python3
"""All textures of the game as PNG files, straight from the user's own PSP disc (no playing needed). Standard library only.

  collect.py <PSP.iso|PSP.chd> <output folder>

Every picture is a .gim in one of the .xb archives. Equal pictures are written once, under the path they have on the
disc. A path with different pictures (languages, menus) gets a suffix: ~en ~fr ~es ~de ~it, else ~ and the content's checksum.

textures.csv lists them: file; width; height; format; the checksums (CRC32) of the pixels as they lie in the game's
memory and of the palette, to find a texture again while the game runs; how often and where it is on the disc.

The pictures belong to the game: do not publish them.
"""
import collections
import multiprocessing
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.join(HERE, ".."))
sys.path.append(os.path.join(HERE, "..", "ps2"))
from iso import ISO  # noqa: E402
from ps2iso import Raw  # noqa: E402
from xb import lz  # noqa: E402
from xbx import decode  # noqa: E402

FORMATS = ["5650", "5551", "4444", "8888", "index4", "index8", "index16", "index32", "dxt1", "dxt3", "dxt5"]
BITS = [16, 16, 16, 32, 4, 8, 16, 32, 4, 8, 8]
LANG = {"1": "en", "2": "fr", "3": "es", "4": "de", "5": "it"}

# ---------------------------------------------------------------- GIM


def blocks(d, pos, end):
    """The picture (4) and palette (5) blocks, in order."""
    while pos + 16 <= end:
        kind, _, size, nxt, data = struct.unpack_from("<HHIII", d, pos)
        if kind in (2, 3):
            yield from blocks(d, pos + data, min(end, pos + size))
        elif kind in (4, 5):
            yield kind, pos + data
        if size < 16:
            return
        pos += size


def planes(d, h):
    """Header at h: format, order, width, height and the data of each frame's largest level."""
    _, _, fmt, order, w, ht, bpp, pa, ha = struct.unpack_from("<9H", d, h)
    offs, images, total = struct.unpack_from("<III", d, h + 0x18)
    levels, _, frames = struct.unpack_from("<HHH", d, h + 0x2A)
    pitch = ((w * bpp + 7) // 8 + pa - 1) // pa * pa
    rows = (ht + ha - 1) // ha * ha
    if fmt >= 8:  # DXT: blocks of 4x4
        pitch, rows = (w + 3) // 4 * (8 if fmt == 8 else 16), (ht + 3) // 4
    out = []
    for f in range(max(1, frames)):
        o = h + struct.unpack_from("<I", d, h + offs + 4 * f * max(1, levels))[0]
        out.append(d[o:o + pitch * rows])
        if len(out[-1]) != pitch * rows:
            raise ValueError("picture is cut off")
    return fmt, order, w, ht, pitch, rows, out


def unswizzle(p, pitch, rows):
    out = bytearray(len(p))
    pos = 0
    for y in range(0, rows, 8):
        for x in range(0, pitch, 16):
            for k in range(8):
                o = (y + k) * pitch + x
                out[o:o + 16] = p[pos:pos + 16]
                pos += 16
    return bytes(out)


def _wide(fmt):
    t = []
    for v in range(65536):
        if fmt == 0:
            r, g, b, a = v & 31, v >> 5 & 63, v >> 11, 255
            c = (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, a)
        elif fmt == 1:
            r, g, b = v & 31, v >> 5 & 31, v >> 10 & 31
            c = (r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2, 255 if v >> 15 else 0)
        else:
            c = tuple((v >> s & 15) * 17 for s in (0, 4, 8, 12))
        t.append(bytes(c))
    return t


_tables = {}


def rgba(fmt, data):
    if fmt == 3:
        return data
    if fmt not in _tables:
        _tables[fmt] = _wide(fmt)
    t = _tables[fmt]
    return b"".join([t[v] for v in struct.unpack("<%dH" % (len(data) // 2), data)])


def dxt(fmt, d, w, h):
    """DXT1/3/5 in the PSP's order of words: colour bits, colours, then alpha."""
    out = bytearray(w * h * 4)
    step, pos = (8 if fmt == 8 else 16), 0
    for by in range(0, h, 4):
        for bx in range(0, w, 4):
            bits, c0, c1 = struct.unpack_from("<IHH", d, pos)
            c = []
            for v in (c0, c1):
                r, g, b = v >> 11, v >> 5 & 63, v & 31
                c.append((r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, 255))
            a, b = c
            if c0 > c1 or fmt != 8:
                c.append(tuple((2 * x + y) // 3 for x, y in zip(a, b)))
                c.append(tuple((x + 2 * y) // 3 for x, y in zip(a, b)))
            else:
                c.append(tuple((x + y) // 2 for x, y in zip(a, b)))
                c.append((0, 0, 0, 0))
            al = None
            if fmt == 9:
                v = struct.unpack_from("<Q", d, pos + 8)[0]
                al = [(v >> 4 * i & 15) * 17 for i in range(16)]
            elif fmt == 10:
                v = int.from_bytes(d[pos + 8:pos + 14], "little")
                a0, a1 = d[pos + 14], d[pos + 15]
                lv = [a0, a1] + ([((7 - i) * a0 + i * a1) // 7 for i in range(1, 7)] if a0 > a1 else
                                 [((5 - i) * a0 + i * a1) // 5 for i in range(1, 5)] + [0, 255])
                al = [lv[v >> 3 * i & 7] for i in range(16)]
            pos += step
            for i in range(16):
                x, y = bx + (i & 3), by + (i >> 2)
                if x < w and y < h:
                    r, g, b, aa = c[bits >> 2 * i & 3]
                    o = (y * w + x) * 4
                    out[o:o + 4] = bytes((r, g, b, al[i] if al else aa))
    return bytes(out)


def png(w, h, stride, rows, palette=None):
    def chunk(k, b):
        return struct.pack(">I", len(b)) + k + b + struct.pack(">I", zlib.crc32(k + b))
    raw = b"".join([b"\0" + rows[y * stride:y * stride + (w if palette else w * 4)] for y in range(h)])
    out = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3 if palette else 6, 0, 0, 0))
    if palette:
        out += chunk(b"PLTE", b"".join([palette[i:i + 3] for i in range(0, len(palette), 4)]))
        if any(a != 255 for a in palette[3::4]):
            out += chunk(b"tRNS", palette[3::4])
    return out + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b"")


NIBBLES = [bytes((v & 15, v >> 4)) for v in range(256)]


def pictures(d):
    """[(png, width, height, format, crc of the pixels, crc of the palette)] of a .gim"""
    if d[:4] != b"MIG.":
        raise ValueError("not a GIM")
    found = list(blocks(d, 16, len(d)))
    pals = [planes(d, h) for k, h in found if k == 5]
    pals = [(p[0], x[:p[2] * BITS[p[0]] // 8]) for p in pals for x in p[6]]
    out = []
    for n, h in enumerate(h for k, h in found if k == 4):
        fmt, order, w, ht, pitch, rows, frames = planes(d, h)
        for f, raw in enumerate(frames):
            crc, pcrc = zlib.crc32(raw), 0
            lin = unswizzle(raw, pitch, rows) if order == 1 and fmt < 8 else raw
            if fmt in (4, 5):
                pf, pal = pals[min(max(n, f), len(pals) - 1)]
                pcrc = zlib.crc32(pal)
                pal = rgba(pf, pal)
                if fmt == 4:
                    lin = b"".join([NIBBLES[v] for v in lin])
                    pitch2 = pitch * 2
                else:
                    pitch2 = pitch
                pal = (pal + bytes(1024))[:64 if fmt == 4 else 1024]
                img = png(w, ht, pitch2, lin, pal)
            elif fmt >= 8:
                img = png(w, ht, w * 4, dxt(fmt, lin, w, ht))
            elif fmt < 4:
                img = png(w, ht, pitch * 32 // BITS[fmt], rgba(fmt, lin))
            else:
                raise ValueError("format %s" % FORMATS[fmt])
            out.append((img, w, ht, FORMATS[fmt], crc, pcrc))
    return out


# ---------------------------------------------------------------- the archives

_disc = None


def start(image, work):
    global _disc
    raw = Raw(image)
    _disc = raw, work


def archive(job):
    """All pictures of one archive; the files go into the work folder under their content's name."""
    path, lba, size = job
    raw, work = _disc
    d = raw.read(lba * 2048, size)
    n = struct.unpack_from("<I", d, 4)[0]
    dr, dc = struct.unpack_from("<II", d, 8 + 8 * n)
    b = 16 + 8 * n
    names = d[b:b + dr] if not dc else lz(d, b, dr)[0]
    q, res, bad = 0, [], []
    for i in range(n):
        e = names.index(b"\0", q + 2)
        nm = names[q + 2:e].decode("latin1").replace("\\", "/")
        q = e + 1
        if not nm.lower().endswith((".gim", ".png")):
            continue
        o = struct.unpack_from("<I", d, 12 + 8 * i)[0]
        try:
            f = decode(d, (o & 0x0FFFFFFF) * 4, o >> 28 & 3)
            if f[:4] == b"\x89PNG":
                w, h = struct.unpack_from(">II", f, 16)
                pics = [(f, w, h, "png", zlib.crc32(f), 0)]
            else:
                pics = pictures(f)
        except Exception as x:  # one broken picture must not stop the rest
            bad.append((path, nm, repr(x)))
            continue
        for k, (img, w, h, fmt, crc, pcrc) in enumerate(pics):
            key = "%s-%dx%d-%08x-%08x" % (fmt, w, h, crc, pcrc)
            t = os.path.join(work, key + ".png")
            if not os.path.exists(t):
                tmp = t + ".%d" % os.getpid()
                with open(tmp, "wb") as g:
                    g.write(img)
                try:
                    os.replace(tmp, t)
                except OSError:  # another process was faster
                    os.remove(tmp)
            res.append((nm + ("" if len(pics) == 1 else "#%d" % k), key))
    return path, res, bad


def main(argv):
    if len(argv) != 2:
        raise SystemExit(__doc__)
    image, out = argv
    if os.path.exists(os.path.join(out, "textures.csv")):
        raise SystemExit("%s already holds a collection; choose another folder" % out)
    work = os.path.join(out, ".work")
    os.makedirs(work, exist_ok=True)
    jobs = [(p, r["lba"], r["size"]) for p, r in ISO(Raw(image)).walk()
            if not r["dir"] and re.search(r"\.xb\d?$", p, re.I)]
    jobs.sort(key=lambda j: -j[2])
    where, langs, uses, bad, total = {}, collections.defaultdict(set), collections.defaultdict(list), [], 0
    with multiprocessing.Pool(max(1, (os.cpu_count() or 2) - 2), start, (image, work)) as pool:
        for n, (path, res, b) in enumerate(pool.imap_unordered(archive, jobs, 4), 1):
            bad += b
            for nm, key in res:
                total += 1
                uses[key].append(path)
                where.setdefault(nm.lower(), collections.defaultdict(set))[key].add(path)
            if n % 300 == 0:
                print("%d of %d archives" % (n, len(jobs)), flush=True)
    done, names, rows = {}, set(), []
    for nm in sorted(where):
        keys = sorted(where[nm], key=lambda k: (-len(where[nm][k]), k))
        for key in keys:
            if key in done:
                continue
            base, frame = (nm.split("#") + [""])[:2]
            base = re.sub(r'[<>:"|?*]', "_", base.rsplit(".", 1)[0].lstrip("/"))
            base = "/".join(x for x in base.split("/") if x not in ("", ".", ".."))
            if base.startswith("data/"):
                base = base[5:]
            if frame:
                base += "#" + frame
            if len(keys) > 1:
                ls = {LANG.get(p[-1], "") for p in where[nm][key]}
                base += "~" + (ls.pop() if len(ls) == 1 and "" not in ls else key.split("-")[2])
            name, k = base + ".png", 2
            while name in names:
                name = "%s_%d.png" % (base, k)
                k += 1
            done[key] = name
            names.add(name)
            t = os.path.join(out, name)
            os.makedirs(os.path.dirname(t), exist_ok=True)
            os.replace(os.path.join(work, key + ".png"), t)
            fmt, sz, crc, pcrc = key.split("-")
            w, h = sz.split("x")
            rows.append(";".join((name, w, h, fmt, crc, pcrc, str(len(uses[key])), uses[key][0])))
    os.rmdir(work)
    with open(os.path.join(out, "textures.csv"), "w", encoding="utf-8", newline="\n") as f:
        f.write("file;width;height;format;pixels_crc32;palette_crc32;uses;first archive\n" + "\n".join(rows) + "\n")
    if bad:
        with open(os.path.join(out, "errors.txt"), "w", encoding="utf-8") as f:
            f.writelines("%s %s: %s\n" % b for b in bad)
    print("%d pictures on the disc, %d different ones saved, %d not readable" % (total, len(rows), len(bad)))


if __name__ == "__main__":
    main(sys.argv[1:])
