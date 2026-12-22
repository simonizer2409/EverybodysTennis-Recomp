"""Minimal MIPS (R5900 subset) disassembler for the PS2 ELF (SCES_545.35). dis.py ELF VA_START COUNT
Found with it: XB decoders at 0x12C0C0 (Huffman table), 0x12C1F0 (Huffman), 0x12C2E0 (LZ), dispatch 0x12BC3C."""
import os, struct, sys
ELF = sys.argv[1] if __name__ == '__main__' else os.environ.get('PS2_ELF', 'SCES_545.35')
d = open(ELF, 'rb').read()
BASE_OFF, BASE_VA = 0x100, 0x100000
R = ['zero', 'at', 'v0', 'v1', 'a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3', 't4', 't5', 't6', 't7',
     's0', 's1', 's2', 's3', 's4', 's5', 's6', 's7', 't8', 't9', 'k0', 'k1', 'gp', 'sp', 'fp', 'ra']
def word(va): return struct.unpack_from('<I', d, va - BASE_VA + BASE_OFF)[0]
def s16(x): return x - 0x10000 if x & 0x8000 else x
I = {0x08: 'addi', 0x09: 'addiu', 0x0A: 'slti', 0x0B: 'sltiu', 0x0C: 'andi', 0x0D: 'ori', 0x0E: 'xori'}
L = {0x20: 'lb', 0x21: 'lh', 0x23: 'lw', 0x24: 'lbu', 0x25: 'lhu', 0x28: 'sb', 0x29: 'sh', 0x2B: 'sw', 0x37: 'ld', 0x3F: 'sd',
     0x1E: 'lq', 0x1F: 'sq', 0x31: 'lwc1', 0x39: 'swc1', 0x1A: 'ldl', 0x1B: 'ldr', 0x22: 'lwl', 0x26: 'lwr', 0x2A: 'swl', 0x2E: 'swr', 0x27: 'lwu'}
SP = {0x00: 'sll', 0x02: 'srl', 0x03: 'sra', 0x04: 'sllv', 0x06: 'srlv', 0x07: 'srav', 0x08: 'jr', 0x09: 'jalr', 0x0A: 'movz', 0x0B: 'movn',
      0x10: 'mfhi', 0x12: 'mflo', 0x18: 'mult', 0x19: 'multu', 0x1A: 'div', 0x1B: 'divu', 0x20: 'add', 0x21: 'addu', 0x22: 'sub', 0x23: 'subu',
      0x24: 'and', 0x25: 'or', 0x26: 'xor', 0x27: 'nor', 0x2A: 'slt', 0x2B: 'sltu', 0x2D: 'daddu', 0x2F: 'dsubu', 0x38: 'dsll', 0x3A: 'dsrl', 0x3C: 'dsll32', 0x3E: 'dsrl32', 0x3F: 'dsra32', 0x14: 'dsllv', 0x16: 'dsrlv'}
def dis(va):
    w = word(va); o = w >> 26; rs = (w >> 21) & 31; rt = (w >> 16) & 31; rd = (w >> 11) & 31; sa = (w >> 6) & 31; im = w & 0xFFFF
    if w == 0: return 'nop'
    if o == 0:
        f = w & 63; n = SP.get(f, 'sp%02X' % f)
        if f in (0, 2, 3, 0x38, 0x3A, 0x3C, 0x3E, 0x3F): return '%s %s,%s,%d' % (n, R[rd], R[rt], sa)
        if f == 8: return 'jr %s' % R[rs]
        if f == 9: return 'jalr %s,%s' % (R[rd], R[rs])
        if f in (0x10, 0x12): return '%s %s' % (n, R[rd])
        if f in (0x18, 0x19, 0x1A, 0x1B): return '%s %s,%s' % (n, R[rs], R[rt])
        if f in (4, 6, 7, 0x14, 0x16): return '%s %s,%s,%s' % (n, R[rd], R[rt], R[rs])
        return '%s %s,%s,%s' % (n, R[rd], R[rs], R[rt])
    if o in (2, 3): return '%s %08X' % ('j' if o == 2 else 'jal', (va & 0xF0000000) | ((w & 0x3FFFFFF) << 2))
    if o in (4, 5, 0x14, 0x15): return '%s %s,%s,%08X' % ({4: 'beq', 5: 'bne', 0x14: 'beql', 0x15: 'bnel'}[o], R[rs], R[rt], va + 4 + s16(im) * 4)
    if o in (6, 7, 0x16, 0x17): return '%s %s,%08X' % ({6: 'blez', 7: 'bgtz', 0x16: 'blezl', 0x17: 'bgtzl'}[o], R[rs], va + 4 + s16(im) * 4)
    if o == 1: return '%s %s,%08X' % ({0: 'bltz', 1: 'bgez', 2: 'bltzl', 3: 'bgezl'}.get(rt, 'regimm%d' % rt), R[rs], va + 4 + s16(im) * 4)
    if o == 0x0F: return 'lui %s,0x%X' % (R[rt], im)
    if o in I: return '%s %s,%s,%s' % (I[o], R[rt], R[rs], hex(im) if o >= 0x0C else s16(im))
    if o in L: return '%s %s,%d(%s)' % (L[o], R[rt], s16(im), R[rs])
    if o == 0x19: return 'daddiu %s,%s,%d' % (R[rt], R[rs], s16(im))
    if o == 0x1C: return 'mmi %08X' % w
    return '??? %08X' % w
if __name__ == '__main__':
    va = int(sys.argv[2], 16); n = int(sys.argv[3])
    for i in range(n):
        print('%08X  %08X  %s' % (va + 4 * i, word(va + 4 * i), dis(va + 4 * i)))
