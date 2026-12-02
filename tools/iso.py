"""ISO9660 reader on top of the CHD reader. List and extract files."""
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from chd import CHD  # noqa: E402

SECTOR = 2048


class ISO:
    def __init__(self, chd):
        self.c = chd
        pvd = chd.read(16 * SECTOR, SECTOR)
        assert pvd[1:6] == b"CD001"
        self.root = self._parse_record(pvd[156:156 + 34])

    @staticmethod
    def _parse_record(r):
        ln = r[0]
        lba = struct.unpack("<I", r[2:6])[0]
        size = struct.unpack("<I", r[10:14])[0]
        flags = r[25]
        nlen = r[32]
        name = r[33:33 + nlen]
        return {"lba": lba, "size": size, "dir": bool(flags & 2), "name": name, "len": ln}

    def listdir(self, rec):
        data = self.c.read(rec["lba"] * SECTOR, rec["size"])
        out = []
        i = 0
        while i < len(data):
            ln = data[i]
            if ln == 0:
                i = (i // SECTOR + 1) * SECTOR
                continue
            r = self._parse_record(data[i:i + ln])
            i += ln
            if r["name"] in (b"\0", b"\1"):
                continue
            r["name"] = r["name"].decode("latin1").split(";")[0]
            out.append(r)
        return out

    def walk(self, rec=None, prefix=""):
        rec = rec or self.root
        for r in self.listdir(rec):
            path = prefix + "/" + r["name"]
            yield path, r
            if r["dir"]:
                yield from self.walk(r, path)

    def find(self, path):
        rec = self.root
        for part in path.strip("/").split("/"):
            rec = next(r for r in self.listdir(rec) if r["name"].upper() == part.upper())
        return rec

    def read_file(self, rec):
        return self.c.read(rec["lba"] * SECTOR, rec["size"])


if __name__ == "__main__":
    iso = ISO(CHD(sys.argv[1]))
    cmd = sys.argv[2]
    if cmd == "ls":
        for p, r in iso.walk():
            print(f"{r['lba']:8d} {r['size']:11d} {'D' if r['dir'] else ' '} {p}")
    elif cmd == "get":
        out = sys.argv[4]
        os.makedirs(os.path.dirname(out) or ".", exist_ok=True)
        with open(out, "wb") as f:
            f.write(iso.read_file(iso.find(sys.argv[3])))
    elif cmd == "extract":
        # full tree extraction
        dest = sys.argv[3]
        for p, r in iso.walk():
            target = os.path.join(dest, p.lstrip("/"))
            if r["dir"]:
                os.makedirs(target, exist_ok=True)
            else:
                os.makedirs(os.path.dirname(target), exist_ok=True)
                try:
                    with open(target, "wb") as f:
                        f.write(iso.read_file(r))
                    print("ok  ", p, flush=True)
                except ValueError as e:
                    print("FAIL", p, e, flush=True)
