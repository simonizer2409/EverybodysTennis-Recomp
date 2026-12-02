"""Extract a NID -> function-name table from the locally installed PPSSPP binary.

PPSSPP keeps its HLE tables as arrays of structs {u32 nid; fnptr; const char *name; ...}.
We locate pointers to known names, infer the stride, and walk each table.
"""
import json
import re
import struct
import sys


def main(exe, out):
    d = open(exe, "rb").read()
    pe = struct.unpack("<I", d[0x3C:0x40])[0]
    nsec = struct.unpack("<H", d[pe + 6:pe + 8])[0]
    optsz = struct.unpack("<H", d[pe + 20:pe + 22])[0]
    opt = pe + 24
    imagebase = struct.unpack("<Q", d[opt + 24:opt + 32])[0]
    secs = []
    so = opt + optsz
    for i in range(nsec):
        s = d[so + i * 40:so + i * 40 + 40]
        vsize, va, rsize, raw = struct.unpack("<IIII", s[8:24])
        secs.append((va, vsize, raw, rsize))

    def off2va(o):
        for va, vs, raw, rs in secs:
            if raw <= o < raw + rs:
                return imagebase + va + (o - raw)

    def va2off(v):
        r = v - imagebase
        for va, vs, raw, rs in secs:
            if va <= r < va + rs:
                return raw + (r - va)

    # all candidate HLE names
    names = {}
    for m in re.finditer(rb"\x00(_{0,2}sce[A-Za-z0-9_]{3,60})\x00", d):
        o = m.start(1)
        v = off2va(o)
        if v:
            names[v] = m.group(1).decode()
    # find pointers to those names (8-byte aligned)
    ptrs = []
    for o in range(0, len(d) - 8, 8):
        v = struct.unpack_from("<Q", d, o)[0]
        if v in names:
            ptrs.append((o, names[v]))
    nids = {}
    for o, name in ptrs:
        nid = struct.unpack_from("<I", d, o - 16)[0]
        pad = struct.unpack_from("<I", d, o - 12)[0]
        if pad != 0:
            continue
        nids.setdefault(f"{nid:08X}", name)
    json.dump(nids, open(out, "w"), indent=0, sort_keys=True)
    print(len(nids), "NIDs")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
