"""List / extract files of the PS2 Everybody's Tennis disc image (.iso or .chd).
ps2iso.py ISO ls | ps2iso.py ISO get /PC/PC02C00.XB out.xb"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from chd import CHD
from iso import ISO

_chd = {}


def Raw(p):
    """The image for ISO(): a CHD is read in place, without unpacking it first (its map is read only once)."""
    with open(p, 'rb') as f: head = f.read(8)
    if head != b'MComprHD': return Plain(p)
    if p not in _chd: _chd[p] = CHD(p)
    return _chd[p]


class Plain:
    def __init__(self, p): self.f = open(p, 'rb')
    def read(self, off, n): self.f.seek(off); return self.f.read(n)


if __name__ == '__main__':
    iso = ISO(Raw(sys.argv[1]))
    if sys.argv[2] == 'ls':
        for p, r in iso.walk():
            print(f"{r['lba']:8d} {r['size']:11d} {'D' if r['dir'] else ' '} {p}")
    elif sys.argv[2] == 'get':
        open(sys.argv[4], 'wb').write(iso.read_file(iso.find(sys.argv[3])))
