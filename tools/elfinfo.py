"""Analyze a decrypted PSP ELF/PRX: segments, module info, imports/exports."""
import struct
import sys
from collections import Counter


def cstr(b, off):
    return b[off:b.index(b"\0", off)].decode("latin1")


def main(path):
    d = open(path, "rb").read()
    assert d[:4] == b"\x7fELF"
    (e_type, e_machine, _, e_entry, e_phoff, e_shoff, e_flags, _, e_phentsize, e_phnum,
     e_shentsize, e_shnum, e_shstrndx) = struct.unpack("<HHIIIIIHHHHHH", d[16:52])
    print(f"type=0x{e_type:x} machine={e_machine} entry=0x{e_entry:08x} flags=0x{e_flags:x}")
    phdrs = []
    for i in range(e_phnum):
        p = struct.unpack("<8I", d[e_phoff + i * 32:e_phoff + i * 32 + 32])
        phdrs.append(p)
        print(f"  PH type=0x{p[0]:x} off=0x{p[1]:x} vaddr=0x{p[2]:08x} paddr=0x{p[3]:08x} filesz=0x{p[4]:x} memsz=0x{p[5]:x} flags={p[6]}")

    # map vaddr -> file offset via first PT_LOAD segments
    loads = [p for p in phdrs if p[0] == 1]

    def v2o(v):
        for p in loads:
            if p[2] <= v < p[2] + p[4]:
                return v - p[2] + p[1]
        return None

    secs = {}
    if e_shnum:
        sh = [struct.unpack("<10I", d[e_shoff + i * 40:e_shoff + i * 40 + 40]) for i in range(e_shnum)]
        strtab = sh[e_shstrndx][4]
        for s in sh:
            name = cstr(d, strtab + s[0])
            secs[name] = s
            print(f"  SH {name:24s} type=0x{s[1]:x} addr=0x{s[3]:08x} off=0x{s[4]:x} size=0x{s[5]:x}")

    # module info: paddr of first PH (for exec) or .rodata.sceModuleInfo
    if ".rodata.sceModuleInfo" in secs:
        mi_off = secs[".rodata.sceModuleInfo"][4]
    else:
        mi_off = phdrs[0][3] & 0x7FFFFFFF
        if e_type != 0xFFA0:
            mi_off = v2o(phdrs[0][3]) or phdrs[0][3]
    attr, ver = struct.unpack("<HH", d[mi_off:mi_off + 4])
    name = d[mi_off + 4:mi_off + 32].split(b"\0")[0].decode("latin1")
    gp, ent_top, ent_end, stub_top, stub_end = struct.unpack("<5I", d[mi_off + 32:mi_off + 52])
    print(f"module '{name}' attr=0x{attr:x} ver=0x{ver:x} gp=0x{gp:08x}")
    print(f"  exports 0x{ent_top:08x}-0x{ent_end:08x}  imports 0x{stub_top:08x}-0x{stub_end:08x}")

    # imports
    total = 0
    libs = []
    o = v2o(stub_top)
    end = v2o(stub_end)
    while o < end:
        lname, ver, attr, entlen, varcount, funccount, nidp, funcp = struct.unpack("<IHHBBHII", d[o:o + 20])
        lib = cstr(d, v2o(lname)) if lname else "?"
        libs.append((lib, funccount, varcount, nidp, funcp))
        total += funccount
        o += entlen * 4
    print(f"imported libraries: {len(libs)}, functions: {total}")
    for lib, fc, vc, nidp, funcp in libs:
        nids = [struct.unpack("<I", d[v2o(nidp) + 4 * i:v2o(nidp) + 4 * i + 4])[0] for i in range(fc)]
        print(f"  {lib:28s} funcs={fc:3d} vars={vc}  stubs@0x{funcp:08x}")
        print("     " + " ".join(f"{n:08X}" for n in nids))

    # code statistics: count jal targets & instruction classes in executable segments
    text = secs.get(".text")
    if text:
        start, size, base = text[4], text[5], text[3]
        words = struct.unpack(f"<{size // 4}I", d[start:start + size - size % 4])
        ops = Counter(w >> 26 for w in words)
        jal = set((base & 0xF0000000) | ((w & 0x3FFFFFF) << 2) for w in words if w >> 26 == 3)
        vfpu = sum(ops[o] for o in (0x18, 0x19, 0x1B, 0x34, 0x36, 0x3C, 0x3D, 0x3E, 0x3F, 0x37))
        print(f".text: {len(words)} instructions, {len(jal)} distinct jal targets, ~{vfpu} VFPU-class ops, "
              f"{ops[0x11]} COP1 ops")


if __name__ == "__main__":
    main(sys.argv[1])
