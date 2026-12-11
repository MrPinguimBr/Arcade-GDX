#!/usr/bin/env python3
"""Shows the code of MK_AGP3_FINAL.exe around an address from mkdxhook.log ("exe 008552ff").

    python3 disasm.py MK_AGP3_FINAL.exe 0x8552ff [more addresses...]

Needs the capstone module (Arch/CachyOS: sudo pacman -S python-capstone; others: pip install capstone).
Addresses are the ones the log prints (preferred base 0x400000). For each one it prints the function
that holds it (from the nearest "push ebp; mov ebp, esp" before it) and the places that call it.
Nothing of the game is copied anywhere: it only reads the exe you point it at.
"""
import struct
import sys

import capstone


class PE:
    def __init__(self, path):
        self.d = open(path, 'rb').read()
        e = struct.unpack_from('<I', self.d, 0x3C)[0]
        nsec, = struct.unpack_from('<H', self.d, e + 6)
        optsz, = struct.unpack_from('<H', self.d, e + 20)
        self.base, = struct.unpack_from('<I', self.d, e + 24 + 28)
        self.secs = []
        for i in range(nsec):
            o = e + 24 + optsz + 40 * i
            name = self.d[o:o + 8].rstrip(b'\0').decode('latin-1')
            vsz, va, rsz, raw = struct.unpack_from('<IIII', self.d, o + 8)
            ch, = struct.unpack_from('<I', self.d, o + 36)
            self.secs.append((name, self.base + va, max(vsz, rsz), raw, rsz, ch))

    def off(self, va):
        for name, sva, sz, raw, rsz, ch in self.secs:
            if sva <= va < sva + rsz:
                return raw + va - sva
        return None

    def code(self):
        return [s for s in self.secs if s[5] & 0x20000000]   # executable


def func_start(pe, va, back=0x1000):
    o = pe.off(va)
    for k in range(o, max(o - back, 0), -1):
        if pe.d[k:k + 3] in (b'\x55\x8b\xec', b'\x55\x89\xe5'):     # push ebp; mov ebp, esp
            if pe.d[k - 1] in (0xCC, 0xC3, 0x90) or pe.d[k - 3] == 0xC2:  # after padding or a ret
                return va - (o - k)
    return None


def callers(pe, target):
    out = []
    for name, sva, sz, raw, rsz, ch in pe.code():
        d = pe.d[raw:raw + rsz]
        i = d.find(b'\xe8')
        while i != -1:
            if i + 5 <= len(d):
                rel, = struct.unpack_from('<i', d, i + 1)
                if sva + i + 5 + rel == target:
                    out.append(sva + i)
            i = d.find(b'\xe8', i + 1)
    return out


def show(pe, va):
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
    va = va - 0x400000 + pe.base
    start = func_start(pe, va) or (va - 0x60)
    print(f'=== {va:08x} (funcao em {start:08x})')
    o = pe.off(start)
    end = va + 0x30
    for ins in md.disasm(pe.d[o:o + (end - start)], start):
        mark = '>>' if ins.address == va else '  '
        print(f'{mark} {ins.address:08x}  {ins.bytes.hex():<20} {ins.mnemonic} {ins.op_str}')
        if ins.address > end:
            break
    cs = callers(pe, start)
    print('chamada de:', ' '.join(f'{c:08x}' for c in cs[:20]) or 'nenhum call direto')


if __name__ == '__main__':
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(1)
    pe = PE(sys.argv[1])
    for a in sys.argv[2:]:
        show(pe, int(a, 16))
