"""Static recompiler: PSP (Allegrex MIPS) PRX -> C.

Usage: python -I tools/recomp.py game/EBOOT.elf analysis/nids.json generated/

Outputs:
  generated/image.bin       relocated module image (loaded by the runtime at BASE)
  generated/module.h/.c     module metadata (entry, gp, imports)
  generated/funcs_NNN.c     translated functions
  generated/functable.c     address -> function table for indirect calls
"""
import bisect
import json
import os
import struct
import sys
from collections import defaultdict

BASE = 0x08810000  # 64K aligned so HI16/LO16 relocations never need carry fix-ups

# Native patches: C code emitted right after the instruction at that address (runtime/patches.c).
# Addresses are in our relocated module (PSP addresses + 0xC000, the PSP loads it at 0x08804000).
HOOKS = {
    # camera projection: f1 = vertical frustum scale (s0+0x214), just loaded, before the top/bottom
    # extents are computed; the picture format setting widens the view vertically (like the
    # "Seitenverhaeltnis 3:2 (Vert+)" CWCheat at 0x0885FF18)
    # 0x0886BEFC: the same for the horizontal extents: wide formats (19.5:9) show more at the sides ("Hor+")
    0x0886BEFC: "hook_aspect_x(c);",
    0x0886BF1C: "hook_aspect(c);",
    # player motion request (upper/lower body), for --trace-motion
    0x088C23A8: "hook_motion(c);",
    # the network object (648 bytes, new): its start fails without a network before it clears its lists, and
    # leaving the search for rooms then freed whatever the memory held there
    0x088CA2D4: "memset(ADDR(c->r[4]), 0, 648);",
    # portraits of the score display: f_088A713C draws a player's head into the middle of the picture, copies
    # 64x64 pixels of it out of VRAM and cuts out the background with the depth buffer
    0x088A72F4: "hook_portrait(1);",
    0x088A7394: "hook_portrait(0);",
    0x088A73AC: "ps2char_portrait(c->r[18], c->r[17], c->r[19]);",  # player, the copy, the depths
    # f_0899BDAC does the same for other pictures (0x0899C370: its end, also when it gives up early)
    0x0899BEC0: "hook_portrait(1);",
    0x0899C148: "hook_portrait(0);",
    0x0899C370: "hook_portrait(0);",
}
CHUNK = 160  # functions per output file

R_NONE, R_16, R_32, R_REL32, R_26, R_HI16, R_LO16, R_GPREL16 = range(8)

REGN = ["zero", "at", "v0", "v1", "a0", "a1", "a2", "a3", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7",
        "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "t8", "t9", "k0", "k1", "gp", "sp", "fp", "ra"]


def sext16(v):
    return v - 0x10000 if v & 0x8000 else v


# ----------------------------------------------------------------------------- loading

class Module:
    def __init__(self, path):
        d = bytearray(open(path, "rb").read())
        self.raw = d
        (e_type, _, _, e_entry, e_phoff, e_shoff, _, _, _, e_phnum, _, e_shnum,
         e_shstrndx) = struct.unpack("<HHIIIIIHHHHHH", d[16:52])
        assert e_type == 0xFFA0, "expected relocatable PRX"
        self.phdrs = [struct.unpack("<8I", d[e_phoff + 32 * i:e_phoff + 32 * i + 32]) for i in range(e_phnum)]
        sh = [struct.unpack("<10I", d[e_shoff + 40 * i:e_shoff + 40 * i + 40]) for i in range(e_shnum)]
        strtab = sh[e_shstrndx][4]
        self.secs = {}
        for s in sh:
            name = d[strtab + s[0]:d.index(b"\0", strtab + s[0])].decode()
            self.secs[name] = s
        ph = self.phdrs[0]
        self.memsz = ph[5]
        img = bytearray(ph[5])
        img[:ph[4]] = d[ph[1]:ph[1] + ph[4]]
        self.img = img
        self.entry = e_entry + BASE
        self.text_start = BASE + self.secs[".text"][3]
        self.text_end = self.text_start + self.secs[".text"][5]
        st = self.secs[".sceStub.text"]
        self.stub_start = BASE + st[3]
        self.stub_end = self.stub_start + st[5]
        self.r32_sites = set()      # image addresses holding relocated 32-bit pointers
        self.hilo_value = {}        # address of LO16 instruction -> full relocated value
        self.hi_value = {}          # address of HI16 instruction -> full relocated value
        self._relocate(sh)
        self._read_modinfo()

    def w(self, a):
        return struct.unpack_from("<I", self.img, a - BASE)[0]

    def setw(self, a, v):
        struct.pack_into("<I", self.img, a - BASE, v & 0xFFFFFFFF)

    def _relocate(self, sh):
        rels = []
        for s in sh:
            if s[1] == 0x700000A0:
                for i in range(s[5] // 8):
                    rels.append(struct.unpack_from("<II", self.raw, s[4] + 8 * i))
        n = len(rels)
        i = 0
        last_hi = None
        while i < n:
            off, info = rels[i]
            typ = info & 0xFF
            ofs_ph = (info >> 8) & 0xFF
            val_ph = (info >> 16) & 0xFF
            addr = BASE + self.phdrs[ofs_ph][2] + off
            reloc = BASE + self.phdrs[val_ph][2]
            word = self.w(addr)
            if typ == R_32:
                self.setw(addr, word + reloc)
                self.r32_sites.add(addr)
            elif typ == R_26:
                tgt = ((word & 0x3FFFFFF) << 2) + reloc
                self.setw(addr, (word & 0xFC000000) | ((tgt >> 2) & 0x3FFFFFF))
            elif typ == R_HI16:
                # BASE is 64K aligned, so the low half never changes and HI16 needs no carry
                assert reloc & 0xFFFF == 0
                self.setw(addr, (word & 0xFFFF0000) | ((word + (reloc >> 16)) & 0xFFFF))
                last_hi = word & 0xFFFF
                self.hi_value[addr] = None
            elif typ == R_LO16:
                assert reloc & 0xFFFF == 0
                # analysis only: pair with most recent HI16 to recover the full pointer value
                if last_hi is not None:
                    self.hilo_value[addr] = ((last_hi << 16) + sext16(word & 0xFFFF) + reloc) & 0xFFFFFFFF
            elif typ in (R_NONE, R_GPREL16):
                pass
            else:
                raise ValueError(f"unhandled reloc type {typ} at {addr:08x}")
            i += 1

    def _read_modinfo(self):
        mi = BASE + self.secs[".rodata.sceModuleInfo"][3]
        self.gp = self.w(mi + 32)
        ent_top, ent_end, stub_top, stub_end = (self.w(mi + 36), self.w(mi + 40), self.w(mi + 44), self.w(mi + 48))
        self.imports = []  # (stub_addr, libname, nid)
        o = stub_top
        while o < stub_end:
            lname = self.w(o)
            entlen = self.img[o - BASE + 8]
            fc = struct.unpack_from("<H", self.img, o - BASE + 10)[0]
            nidp = self.w(o + 12)
            funcp = self.w(o + 16)
            lib = self.cstr(lname)
            for k in range(fc):
                self.imports.append((funcp + 8 * k, lib, self.w(nidp + 4 * k)))
            o += entlen * 4
        self.exports = []
        o = ent_top
        while o < ent_end:
            entlen = self.img[o - BASE + 8]
            vc = self.img[o - BASE + 9]
            fc = struct.unpack_from("<H", self.img, o - BASE + 10)[0]
            tbl = self.w(o + 12)
            for k in range(fc + vc):
                nid = self.w(tbl + 4 * k)
                val = self.w(tbl + 4 * (fc + vc) + 4 * k)
                self.exports.append((nid, val, k < fc))
            o += entlen * 4

    def cstr(self, a):
        o = a - BASE
        return self.img[o:self.img.index(b"\0", o)].decode("latin1")


# ----------------------------------------------------------------------------- analysis

def op(w):
    return w >> 26


def rs(w):
    return (w >> 21) & 31


def rt(w):
    return (w >> 16) & 31


def rd(w):
    return (w >> 11) & 31


def sa(w):
    return (w >> 6) & 31


def fn(w):
    return w & 63


def imm(w):
    return w & 0xFFFF


def simm(w):
    return sext16(w & 0xFFFF)


def branch_info(w, pc):
    """Returns (kind, target) for control-flow instructions, else None.
    kinds: 'b' cond branch, 'bl' likely branch, 'j', 'jal', 'jr', 'jalr', 'bal' (branch-and-link)"""
    o = op(w)
    bt = (pc + 4 + (simm(w) << 2)) & 0xFFFFFFFF
    if o == 0:
        f = fn(w)
        if f == 8:
            return ("jr", None)
        if f == 9:
            return ("jalr", None)
        return None
    if o == 1:
        r = rt(w)
        if r in (0, 1):
            return ("b", bt)
        if r in (2, 3):
            return ("bl", bt)
        if r in (16, 17):
            return ("bal", bt)
        if r in (18, 19):
            return ("bal", bt)  # likely variants, treated as call
        return None
    if o == 2:
        return ("j", (pc & 0xF0000000) | ((w & 0x3FFFFFF) << 2))
    if o == 3:
        return ("jal", (pc & 0xF0000000) | ((w & 0x3FFFFFF) << 2))
    if o in (4, 5, 6, 7):
        return ("b", bt)
    if o in (0x14, 0x15, 0x16, 0x17):
        return ("bl", bt)
    if o == 0x11 and rs(w) == 8:  # bc1x
        return ("bl" if rt(w) & 2 else "b", bt)
    if o == 0x12 and rs(w) == 8:  # bvf/bvt (VFPU)
        return ("bl" if (w >> 17) & 1 else "b", bt)
    return None


def code_score(w):
    o = w >> 26
    if w == 0:
        return 0.5
    if o in (0x09, 0x23, 0x2b, 0x0f, 0x03, 0x02, 0x04, 0x05, 0x0d, 0x0c, 0x0a, 0x0b, 0x21, 0x25, 0x24, 0x20,
             0x28, 0x29, 0x31, 0x39):
        return 1
    if o == 0 and ((w >> 6) & 0x1f) == 0 and (w & 63) in (0x21, 0x25, 0x24, 0x2a, 0x2b, 0x23, 0x08, 0x09, 0x0a, 0x0b):
        return 1
    if o == 0 and (w & 63) in (0, 2, 3):
        return 1
    return 0


class Analyzer:
    def __init__(self, m):
        self.m = m
        self.ts, self.te = m.text_start, m.text_end
        self.ranges = [(self.ts, self.te)] + self.find_data_code()

    def find_data_code(self):
        """Some static-initialiser code is linked into .data. Find dense code runs there that are
        referenced by relocated pointers, bounded by the first pointer table that follows."""
        m = self.m
        dstart = BASE + m.secs[".data"][3]
        dend = dstart + m.secs[".data"][5]
        blk = 0x200
        good = []
        for a in range(dstart & ~(blk - 1), dend - blk, blk):
            if a < dstart:
                continue
            s = sum(code_score(m.w(a + 4 * i)) for i in range(blk // 4)) / (blk // 4)
            good.append((a, s >= 0.9))
        runs = []
        cur = None
        for a, g in good:
            if g and cur is None:
                cur = a
            elif not g and cur is not None:
                runs.append((cur, a))
                cur = None
        if cur is not None:
            runs.append((cur, dend))
        targets = sorted(m.w(a) for a in m.r32_sites if dstart <= m.w(a) < dend)
        out = []
        for rs_, re_ in runs:
            if re_ - rs_ < 0x400:
                continue
            inside = [t for t in targets if rs_ - blk <= t < re_ + blk]
            if not inside:
                continue
            start = min(inside)
            # end: first relocated pointer word (a table) at or after the run's code
            end = re_ + blk
            for a in range(start, min(re_ + blk, dend), 4):
                if a in m.r32_sites:
                    end = a
                    break
            out.append((start, end))
        for s, e in out:
            print(f"code in .data: {s:08X}-{e:08X}")
        return out

    def in_text(self, a):
        for s, e in self.ranges:
            if s <= a < e:
                return True
        return False

    def range_end(self, a):
        for s, e in self.ranges:
            if s <= a < e:
                return e
        return a

    def all_code(self):
        for s, e in self.ranges:
            yield from range(s, e, 4)

    def func_end(self, ss, i):
        re_ = self.range_end(ss[i])
        if i + 1 < len(ss) and ss[i + 1] < re_:
            return ss[i + 1]
        return re_

    def find_jump_tables(self):
        """Locate `lw rY, %lo(tbl)(rX); ...; jr rY` patterns. Returns {jr_addr: [targets]}."""
        m = self.m
        tables = {}
        for pc in self.all_code():
            w = m.w(pc)
            if op(w) != 0 or fn(w) != 8 or rs(w) == 31:
                continue
            reg = rs(w)
            tbl = None
            count = None
            rstart = next(s for s, e in self.ranges if s <= pc < e)
            for back in range(1, 24):
                a = pc - 4 * back
                if a < rstart:
                    break
                bw = m.w(a)
                if tbl is None and op(bw) == 0x23 and rt(bw) == reg and a in m.hilo_value:
                    tbl = m.hilo_value[a]
                    idxreg = None
                elif tbl is None and op(bw) == 0x23 and rt(bw) == reg:
                    # lw reg, 0(rX) where rX = base+idx; base loaded via lui/addiu pair earlier
                    pass
                if tbl is None:
                    # pattern: addiu rB, rB, %lo(tbl) ... addu ... lw reg, 0(rX)
                    if op(bw) in (0x09,) and a in m.hilo_value:
                        cand = m.hilo_value[a]
                        if cand in m.r32_sites:
                            tbl = cand
                if op(bw) == 0x0B and count is None:  # sltiu
                    count = imm(bw)
                if tbl is not None and count is not None:
                    break
            if tbl is None or tbl not in m.r32_sites:
                continue
            targets = []
            a = tbl
            while a in m.r32_sites and (count is None or len(targets) < count):
                t = m.w(a)
                if not self.in_text(t):
                    break
                targets.append(t)
                a += 4
            if targets:
                tables[pc] = targets
        return tables

    def discover(self):
        m = self.m
        self.jumptables = self.find_jump_tables()
        jt_targets = set(t for ts in self.jumptables.values() for t in ts)
        starts = {m.entry}
        for nid, val, isfunc in m.exports:
            if isfunc and self.in_text(val):
                starts.add(val)
        for s, e in self.ranges:
            starts.add(s)
        for pc in self.all_code():
            bi = branch_info(m.w(pc), pc)
            if bi and bi[0] in ("jal", "bal") and self.in_text(bi[1]):
                starts.add(bi[1])
        for a in m.r32_sites:
            v = m.w(a)
            if self.in_text(v) and v not in jt_targets and (v & 3) == 0:
                starts.add(v)
        for a, v in m.hilo_value.items():
            if self.in_text(v) and v not in jt_targets and (v & 3) == 0:
                starts.add(v)
        self.jt_targets = jt_targets
        # iterate: split at out-of-range branch targets and after unreachable returns
        changed = True
        while changed:
            changed = False
            ss = sorted(starts)
            for i, s in enumerate(ss):
                e = self.func_end(ss, i)
                new = self._split_candidates(s, e)
                for n in new:
                    if n not in starts:
                        starts.add(n)
                        changed = True
        self.starts = sorted(starts)
        return self.starts

    def _split_candidates(self, s, e):
        m = self.m
        out = []
        edges = []
        for pc in range(s, e, 4):
            bi = branch_info(m.w(pc), pc)
            if not bi or bi[1] is None:
                continue
            kind, t = bi
            if kind in ("jal", "bal"):
                continue
            if not (s <= t < e) and self.in_text(t):
                out.append(t)
            edges.append((pc, t))
        # split after jr ra if no edge crosses the boundary
        for pc in range(s, e - 8, 4):
            w = m.w(pc)
            if op(w) == 0 and fn(w) == 8 and rs(w) == 31:
                cut = pc + 8
                if cut >= e or cut in self.jt_targets:
                    continue
                crosses = any((a < cut) != (t < cut) for a, t in edges if s <= t < e)
                if crosses:
                    continue
                # also do not cut inside jump-table driven code
                if any(s <= t < e and (t < cut) != (jr < cut) for jr, ts in self.jumptables.items()
                       if s <= jr < e for t in ts):
                    continue
                # skip padding nops
                while cut < e and m.w(cut) == 0:
                    cut += 4
                if cut < e:
                    out.append(cut)
                break
        return out


# ----------------------------------------------------------------------------- code generation

def R(n):
    return "0" if n == 0 else f"c->r[{n}]"


def W(n, expr):
    if n == 0:
        return f"(void)({expr});"
    return f"c->r[{n}] = (uint32_t)({expr});"


def F(n):
    return f"c->f[{n}].f"


def FU(n):
    return f"c->f[{n}].u"


class Gen:
    def __init__(self, m, an):
        self.m = m
        self.an = an
        self.starts = an.starts
        self.startset = set(self.starts)
        self.stubs = {a: (lib, nid) for a, lib, nid in m.imports}
        self.unknown_ops = defaultdict(int)

    def fname(self, a):
        if a in self.stubs:
            return f"stub_{a:08X}"
        return f"f_{a:08X}"

    def call_expr(self, t):
        if t in self.startset or t in self.stubs:
            return f"{self.fname(t)}(c);"
        return f"call_addr(c, 0x{t:08X}u);"

    def simple(self, w, pc):
        """Translate a non-control-flow instruction into a C statement."""
        o = op(w)
        s, t, d = rs(w), rt(w), rd(w)
        if w == 0:
            return ";"
        if o == 0:
            f = fn(w)
            h = sa(w)
            if f == 0:
                return W(d, f"{R(t)} << {h}")
            if f == 2:
                if s == 1:
                    return W(d, f"ROTR({R(t)}, {h})")
                return W(d, f"{R(t)} >> {h}")
            if f == 3:
                return W(d, f"(int32_t){R(t)} >> {h}")
            if f == 4:
                return W(d, f"{R(t)} << ({R(s)} & 31)")
            if f == 6:
                if h == 1:
                    return W(d, f"ROTR({R(t)}, {R(s)} & 31)")
                return W(d, f"{R(t)} >> ({R(s)} & 31)")
            if f == 7:
                return W(d, f"(int32_t){R(t)} >> ({R(s)} & 31)")
            if f == 0x0A:
                return f"if ({R(t)} == 0) {{ {W(d, R(s))} }}"
            if f == 0x0B:
                return f"if ({R(t)} != 0) {{ {W(d, R(s))} }}"
            if f == 0x0C:
                return f"hle_syscall_raw(c, 0x{(w >> 6) & 0xFFFFF:X}, 0x{pc:08X}u);"
            if f == 0x0D:
                return f"cpu_break(c, 0x{pc:08X}u);"
            if f == 0x0F:
                return ";"
            if f == 0x10:
                return W(d, "c->hi")
            if f == 0x11:
                return f"c->hi = {R(s)};"
            if f == 0x12:
                return W(d, "c->lo")
            if f == 0x13:
                return f"c->lo = {R(s)};"
            if f == 0x16:
                return W(d, f"CLZ({R(s)})")
            if f == 0x17:
                return W(d, f"CLZ(~{R(s)})")
            if f == 0x18:
                return f"{{ int64_t r = (int64_t)(int32_t){R(s)} * (int32_t){R(t)}; c->lo = (uint32_t)r; c->hi = (uint32_t)(r >> 32); }}"
            if f == 0x19:
                return f"{{ uint64_t r = (uint64_t){R(s)} * {R(t)}; c->lo = (uint32_t)r; c->hi = (uint32_t)(r >> 32); }}"
            if f == 0x1A:
                return f"op_div(c, {R(s)}, {R(t)});"
            if f == 0x1B:
                return f"op_divu(c, {R(s)}, {R(t)});"
            if f == 0x1C:
                return f"{{ int64_t r = (int64_t)HILO(c) + (int64_t)(int32_t){R(s)} * (int32_t){R(t)}; c->lo = (uint32_t)r; c->hi = (uint32_t)((uint64_t)r >> 32); }}"
            if f == 0x1D:
                return f"{{ uint64_t r = HILO(c) + (uint64_t){R(s)} * {R(t)}; c->lo = (uint32_t)r; c->hi = (uint32_t)(r >> 32); }}"
            if f == 0x2E:
                return f"{{ int64_t r = (int64_t)HILO(c) - (int64_t)(int32_t){R(s)} * (int32_t){R(t)}; c->lo = (uint32_t)r; c->hi = (uint32_t)((uint64_t)r >> 32); }}"
            if f == 0x2F:
                return f"{{ uint64_t r = HILO(c) - (uint64_t){R(s)} * {R(t)}; c->lo = (uint32_t)r; c->hi = (uint32_t)(r >> 32); }}"
            if f in (0x20, 0x21):
                return W(d, f"{R(s)} + {R(t)}")
            if f in (0x22, 0x23):
                return W(d, f"{R(s)} - {R(t)}")
            if f == 0x24:
                return W(d, f"{R(s)} & {R(t)}")
            if f == 0x25:
                return W(d, f"{R(s)} | {R(t)}")
            if f == 0x26:
                return W(d, f"{R(s)} ^ {R(t)}")
            if f == 0x27:
                return W(d, f"~({R(s)} | {R(t)})")
            if f == 0x2A:
                return W(d, f"(int32_t){R(s)} < (int32_t){R(t)}")
            if f == 0x2B:
                return W(d, f"{R(s)} < {R(t)}")
            if f == 0x2C:
                return W(d, f"(int32_t){R(s)} > (int32_t){R(t)} ? {R(s)} : {R(t)}")
            if f == 0x2D:
                return W(d, f"(int32_t){R(s)} < (int32_t){R(t)} ? {R(s)} : {R(t)}")
        elif o in (8, 9):
            return W(t, f"{R(s)} + {simm(w)}")
        elif o == 0x0A:
            return W(t, f"(int32_t){R(s)} < {simm(w)}")
        elif o == 0x0B:
            return W(t, f"{R(s)} < 0x{simm(w) & 0xFFFFFFFF:X}u")
        elif o == 0x0C:
            return W(t, f"{R(s)} & 0x{imm(w):X}")
        elif o == 0x0D:
            return W(t, f"{R(s)} | 0x{imm(w):X}")
        elif o == 0x0E:
            return W(t, f"{R(s)} ^ 0x{imm(w):X}")
        elif o == 0x0F:
            return W(t, f"0x{imm(w) << 16:X}u")
        elif o == 0x10:
            return ";  /* cop0 */"
        elif o == 0x11:
            return self.fpu(w, pc)
        elif o == 0x1C:
            return ";  /* special2 */"
        elif o == 0x1F:
            f = fn(w)
            if f == 0:  # ext
                size = rd(w) + 1
                pos = sa(w)
                mask = (1 << size) - 1
                return W(t, f"({R(s)} >> {pos}) & 0x{mask:X}u")
            if f == 4:  # ins
                pos = sa(w)
                size = rd(w) - pos + 1
                mask = ((1 << size) - 1) << pos
                return W(t, f"({R(t)} & 0x{(~mask) & 0xFFFFFFFF:X}u) | (({R(s)} << {pos}) & 0x{mask:X}u)")
            if f == 0x20:
                sf = sa(w)
                if sf == 0x10:
                    return W(d, f"(int32_t)(int8_t){R(t)}")
                if sf == 0x18:
                    return W(d, f"(int32_t)(int16_t){R(t)}")
                if sf == 0x02:
                    return W(d, f"WSBH({R(t)})")
                if sf == 0x03:
                    return W(d, f"BSWAP32({R(t)})")
                if sf == 0x14:
                    return W(d, f"BITREV({R(t)})")
        elif o in (0x20, 0x21, 0x23, 0x24, 0x25, 0x22, 0x26):
            addr = f"{R(s)} + {simm(w)}"
            if o == 0x20:
                return W(t, f"(int32_t)(int8_t)RD8({addr})")
            if o == 0x21:
                return W(t, f"(int32_t)(int16_t)RD16({addr})")
            if o == 0x23:
                return W(t, f"RD32({addr})")
            if o == 0x24:
                return W(t, f"RD8({addr})")
            if o == 0x25:
                return W(t, f"RD16({addr})")
            if o == 0x22:
                return W(t, f"op_lwl({R(t)}, {addr})")
            if o == 0x26:
                return W(t, f"op_lwr({R(t)}, {addr})")
        elif o == 0x28:
            return f"WR8({R(s)} + {simm(w)}, {R(t)});"
        elif o == 0x29:
            return f"WR16({R(s)} + {simm(w)}, {R(t)});"
        elif o == 0x2B:
            return f"WR32({R(s)} + {simm(w)}, {R(t)});"
        elif o == 0x2A:
            return f"op_swl({R(s)} + {simm(w)}, {R(t)});"
        elif o == 0x2E:
            return f"op_swr({R(s)} + {simm(w)}, {R(t)});"
        elif o == 0x2F:
            return ";  /* cache */"
        elif o == 0x30:  # ll
            return W(t, f"RD32({R(s)} + {simm(w)})")
        elif o == 0x38:  # sc
            return f"WR32({R(s)} + {simm(w)}, {R(t)}); {W(t, '1')}"
        elif o == 0x31:
            return f"{FU(t)} = RD32({R(s)} + {simm(w)});"
        elif o == 0x39:
            return f"WR32({R(s)} + {simm(w)}, {FU(t)});"
        elif o in (0x12, 0x18, 0x19, 0x1B, 0x32, 0x34, 0x35, 0x36, 0x37, 0x3A, 0x3C, 0x3D, 0x3E, 0x3F):
            return f"vfpu_exec(c, 0x{w:08X}u);"
        self.unknown_ops[o] += 1
        return f"cpu_unknown(c, 0x{w:08X}u, 0x{pc:08X}u);"

    def fpu(self, w, pc):
        f = rs(w)  # fmt field
        t, fs, fd = rt(w), rd(w), sa(w)
        if f == 0:
            return W(t, FU(fs))
        if f == 2:
            return W(t, "fpu_cfc1(c, %d)" % fs)
        if f == 4:
            return f"{FU(fs)} = {R(t)};"
        if f == 6:
            return f"fpu_ctc1(c, {fs}, {R(t)});"
        ft = t
        func = fn(w)
        if f == 0x10:
            if func == 0:
                return f"{F(fd)} = {F(fs)} + {F(ft)};"
            if func == 1:
                return f"{F(fd)} = {F(fs)} - {F(ft)};"
            if func == 2:
                return f"{F(fd)} = {F(fs)} * {F(ft)};"
            if func == 3:
                return f"{F(fd)} = {F(fs)} / {F(ft)};"
            if func == 4:
                return f"{F(fd)} = sqrtf({F(fs)});"
            if func == 5:
                return f"{F(fd)} = fabsf({F(fs)});"
            if func == 6:
                return f"{FU(fd)} = {FU(fs)};"
            if func == 7:
                return f"{FU(fd)} = {FU(fs)} ^ 0x80000000u;"
            if func == 0x0C:
                return f"{FU(fd)} = fcvt_round({F(fs)});"
            if func == 0x0D:
                return f"{FU(fd)} = fcvt_trunc({F(fs)});"
            if func == 0x0E:
                return f"{FU(fd)} = fcvt_ceil({F(fs)});"
            if func == 0x0F:
                return f"{FU(fd)} = fcvt_floor({F(fs)});"
            if func == 0x24:
                return f"{FU(fd)} = fcvt_w(c, {F(fs)});"
            if func >= 0x30:
                return f"c->fpcond = fcmp({F(fs)}, {F(ft)}, {func & 15});"
        if f == 0x14 and func == 0x20:
            return f"{F(fd)} = (float)(int32_t){FU(fs)};"
        self.unknown_ops[0x11] += 1
        return f"cpu_unknown(c, 0x{w:08X}u, 0x{pc:08X}u);"

    def cond(self, w):
        o = op(w)
        s, t = rs(w), rt(w)
        if o in (4, 0x14):
            return f"{R(s)} == {R(t)}"
        if o in (5, 0x15):
            return f"{R(s)} != {R(t)}"
        if o in (6, 0x16):
            return f"(int32_t){R(s)} <= 0"
        if o in (7, 0x17):
            return f"(int32_t){R(s)} > 0"
        if o == 1:
            return f"(int32_t){R(s)} < 0" if (t & 1) == 0 else f"(int32_t){R(s)} >= 0"
        if o == 0x11:
            return "c->fpcond" if t & 1 else "!c->fpcond"
        if o == 0x12:
            cc = (w >> 18) & 7
            return f"vfpu_cc(c, {cc})" if (w >> 16) & 1 else f"!vfpu_cc(c, {cc})"
        raise ValueError(hex(w))

    def gen_function(self, s, e):
        m = self.m
        lines = []
        # labels: branch targets within the function
        labels = set()
        for pc in range(s, e, 4):
            bi = branch_info(m.w(pc), pc)
            if bi and bi[1] is not None and bi[0] not in ("jal", "bal") and s <= bi[1] < e:
                labels.add(bi[1])
        jt_local = {}
        for jr, ts in self.an.jumptables.items():
            if s <= jr < e:
                jt_local[jr] = ts
                for t in ts:
                    if s <= t < e:
                        labels.add(t)
        lines.append(f"void {self.fname(s)}(Ctx *c) {{")
        lines.append(f"  TRACE_ENTER(0x{s:08X}u);")
        pc = s
        while pc < e:
            w = m.w(pc)
            if pc in labels:
                lines.append(f"L_{pc:08X}:;")
            bi = branch_info(w, pc)
            if bi is None:
                lines.append(f"  {self.simple(w, pc)}")
                if pc in HOOKS:
                    lines.append(f"  {HOOKS[pc]}")
                pc += 4
                continue
            kind, tgt = bi
            delay = m.w(pc + 4) if pc + 4 < e + 4 else 0
            dbi = branch_info(delay, pc + 4)
            dstmt = ";" if dbi else self.simple(delay, pc + 4)
            if dbi:
                dstmt = f"/* branch in delay slot @{pc + 4:08X} ignored */;"
            if (pc + 4) in labels:
                # something jumps into our delay slot: emit it standalone afterwards
                pass
            ra = f"c->r[31] = 0x{pc + 8:08X}u;"
            # backward jumps (loops) poll for pending interrupts / preemption
            poll = "POLL(c); " if tgt is not None and s <= tgt <= pc else ""
            if kind == "b":
                if tgt is not None and s <= tgt < e:
                    jump = f"{{ {poll}goto L_{tgt:08X}; }}"
                else:
                    jump = f"{{ {self.call_expr(tgt)} return; }}"
                lines.append(f"  {{ int cnd = {self.cond(w)}; {dstmt} if (cnd) {jump} }}")
            elif kind == "bl":
                if s <= tgt < e:
                    jump = f"{poll}goto L_{tgt:08X};"
                else:
                    jump = f"{{ {self.call_expr(tgt)} return; }}"
                lines.append(f"  if ({self.cond(w)}) {{ {dstmt} {jump} }}")
            elif kind == "bal":
                lines.append(f"  {{ int cnd = {self.cond(w)}; {dstmt} if (cnd) {{ {ra} {self.call_expr(tgt)} }} }}")
            elif kind == "j":
                if s <= tgt < e:
                    lines.append(f"  {dstmt} {poll}goto L_{tgt:08X};")
                else:
                    lines.append(f"  {dstmt} {self.call_expr(tgt)} return;")
            elif kind == "jal":
                lines.append(f"  {dstmt} {ra} {self.call_expr(tgt)}")
            elif kind == "jr":
                reg = rs(w)
                if reg == 31:
                    lines.append(f"  {dstmt} return;")
                else:
                    lines.append(f"  {{ uint32_t tgt = {R(reg)}; {dstmt}")
                    if pc in jt_local:
                        lines.append("    switch (tgt) {")
                        for t in sorted(set(jt_local[pc])):
                            if s <= t < e:
                                lines.append(f"      case 0x{t:08X}u: goto L_{t:08X};")
                        lines.append("    }")
                    lines.append("    call_addr(c, tgt); return; }")
            elif kind == "jalr":
                reg = rs(w)
                link = rd(w)
                lines.append(f"  {{ uint32_t tgt = {R(reg)}; {dstmt} {W(link, f'0x{pc + 8:08X}u')} call_addr(c, tgt); }}")
            # handle delay slot being a branch target: emit it as a separate labelled stmt
            if (pc + 4) in labels:
                # path: label -> delay slot -> continue after branch
                lines.append(f"  goto SKIP_{pc + 4:08X};")
                lines.append(f"L_{pc + 4:08X}:;")
                lines.append(f"  {dstmt}")
                lines.append(f"SKIP_{pc + 4:08X}:;")
                # NOTE: reaching the delay slot via the label only happens for non-taken fallthrough
                # paths in practice; the 'goto SKIP' keeps the normal path correct.
            pc += 8
        # fallthrough into the next function
        last = m.w(e - 8) if e - 8 >= s else 0
        lines.append(f"  {self.call_expr(e)}")
        lines.append("}")
        return "\n".join(lines)

    def write(self, outdir):
        os.makedirs(outdir, exist_ok=True)
        m = self.m
        starts = self.starts
        funcs = [(s, self.an.func_end(starts, i)) for i, s in enumerate(starts)]
        decls = []
        for s, _ in funcs:
            decls.append(f"void {self.fname(s)}(Ctx *c);")
        for a in sorted(self.stubs):
            decls.append(f"void {self.fname(a)}(Ctx *c);")
        with open(os.path.join(outdir, "funcs.h"), "w", newline="\n") as f:
            f.write("#pragma once\n#include \"cpu.h\"\n")
            f.write("\n".join(decls) + "\n")
        nfiles = 0
        for i in range(0, len(funcs), CHUNK):
            with open(os.path.join(outdir, f"funcs_{i // CHUNK:03d}.c"), "w", newline="\n") as f:
                f.write("#include \"funcs.h\"\n\n")
                for s, e in funcs[i:i + CHUNK]:
                    f.write(self.gen_function(s, e))
                    f.write("\n\n")
            nfiles += 1
        # stubs
        # NID -> function names are only used in log output; the file is optional ("-" = none)
        nidfile = getattr(self, "nidfile", None)
        names = json.load(open(nidfile)) if nidfile and os.path.exists(nidfile) else {}
        with open(os.path.join(outdir, "stubs.c"), "w", newline="\n") as f:
            f.write("#include \"funcs.h\"\n#include \"hle.h\"\n\n")
            for idx, (a, lib, nid) in enumerate(sorted(m.imports)):
                f.write(f"void {self.fname(a)}(Ctx *c) {{ hle_call(c, {idx}); }}\n")
            f.write("\nconst HleImport g_imports[] = {\n")
            for a, lib, nid in sorted(m.imports):
                nm = names.get(f"{nid:08X}", f"{lib}_{nid:08X}")
                f.write(f"  {{ 0x{a:08X}u, \"{lib}\", 0x{nid:08X}u, \"{nm}\" }},\n")
            f.write("};\nconst int g_num_imports = %d;\n" % len(m.imports))
        # function table
        allf = sorted([(s, self.fname(s)) for s, _ in funcs] + [(a, self.fname(a)) for a in self.stubs])
        with open(os.path.join(outdir, "functable.c"), "w", newline="\n") as f:
            f.write("#include \"funcs.h\"\n\nconst FuncEntry g_functable[] = {\n")
            for a, n in allf:
                f.write(f"  {{ 0x{a:08X}u, {n} }},\n")
            f.write("};\nconst int g_functable_count = %d;\n" % len(allf))
        with open(os.path.join(outdir, "module.c"), "w", newline="\n") as f:
            f.write("#include \"cpu.h\"\n")
            f.write(f"const uint32_t g_mod_base = 0x{BASE:08X}u;\n")
            f.write(f"const uint32_t g_mod_size = 0x{m.memsz:X}u;\n")
            f.write(f"const uint32_t g_mod_entry = 0x{m.entry:08X}u;\n")
            f.write(f"const uint32_t g_mod_gp = 0x{m.gp:08X}u;\n")
            f.write(f"const uint32_t g_mod_text_start = 0x{m.text_start:08X}u;\n")
            f.write(f"const uint32_t g_mod_text_end = 0x{m.text_end:08X}u;\n")
        with open(os.path.join(outdir, "image.bin"), "wb") as f:
            f.write(m.img)
        return nfiles, len(funcs)


def main():
    elf, nidfile, outdir = sys.argv[1:4]
    m = Module(elf)
    an = Analyzer(m)
    starts = an.discover()
    g = Gen(m, an)
    g.nidfile = nidfile
    nfiles, nfuncs = g.write(outdir)
    print(f"base=0x{BASE:08X} entry=0x{m.entry:08X} gp=0x{m.gp:08X}")
    print(f"functions={nfuncs} jumptables={len(an.jumptables)} files={nfiles} imports={len(m.imports)}")
    if g.unknown_ops:
        print("unknown opcodes:", {hex(k): v for k, v in g.unknown_ops.items()})


if __name__ == "__main__":
    main()
