#pragma once
// Length of an x86 (32-bit) DIV/IDIV instruction, for the divide-by-zero guard in hook.c.
// Returns the length in bytes and the operand size (1, 2 or 4) in *size, or 0 when the bytes are
// not a DIV/IDIV the guard knows how to step over (16-bit addressing, other opcodes).
// Header only, so hook/build.sh needs no new file; tested natively by hook/test/divlen_test.c.

static int div_insn_len(const unsigned char *p, int *size) {
    int i = 0, opsz = 4;
    for (;; i++) {
        unsigned char b = p[i];
        if (b == 0x66) opsz = 2;
        else if (b == 0xF0 || b == 0x2E || b == 0x36 || b == 0x3E || b == 0x26 || b == 0x64 || b == 0x65) ;
        else break;
        if (i >= 4) return 0;
    }
    unsigned char op = p[i++];
    if (op == 0xF6) opsz = 1;
    else if (op != 0xF7) return 0;
    unsigned char modrm = p[i++];
    int mod = modrm >> 6, reg = (modrm >> 3) & 7, rm = modrm & 7;
    if (reg != 6 && reg != 7) return 0;            // /6 DIV, /7 IDIV
    if (mod != 3) {
        if (rm == 4) {                             // SIB
            unsigned char sib = p[i++];
            if (mod == 0 && (sib & 7) == 5) i += 4;
        } else if (mod == 0 && rm == 5) i += 4;    // [disp32]
        if (mod == 1) i += 1;
        else if (mod == 2) i += 4;
    }
    if (size) *size = opsz;
    return i;
}
