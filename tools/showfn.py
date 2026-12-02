"""Print the generated C function that contains a guest address: python -I tools/showfn.py 08810FD4"""
import bisect
import glob
import os
import re
import sys

root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "generated")
addr = int(sys.argv[1], 16)
starts = []
locs = {}
for fn in sorted(glob.glob(os.path.join(root, "funcs_*.c"))):
    for i, line in enumerate(open(fn)):
        m = re.match(r"void f_([0-9A-F]{8})\(Ctx \*c\) \{", line)
        if m:
            a = int(m.group(1), 16)
            starts.append(a)
            locs[a] = (fn, i)
starts.sort()
i = bisect.bisect_right(starts, addr) - 1
s = starts[i]
fn, line = locs[s]
lines = open(fn).read().split("\n")
out = []
for l in lines[line:]:
    out.append(l)
    if l == "}":
        break
print(f"// {os.path.basename(fn)} function f_{s:08X}")
print("\n".join(out))
