// Native test of div_insn_len:  gcc -I../src divlen_test.c -o /tmp/divlen_test && /tmp/divlen_test
#include <stdio.h>
#include "divlen.h"

static int fails;
static void t(const char *name, const unsigned char *b, int len, int size) {
    int s = 0, l = div_insn_len(b, &s);
    int ok = l == len && (len == 0 || s == size);
    if (!ok) fails++;
    printf("%s %-28s len %d size %d\n", ok ? "ok  " : "FAIL", name, l, s);
}
int main(void) {
    t("idiv ecx",               (unsigned char[]){0xF7, 0xF9}, 2, 4);
    t("div ebx",                (unsigned char[]){0xF7, 0xF3}, 2, 4);
    t("idiv dword [ebp-8]",     (unsigned char[]){0xF7, 0x7D, 0xF8}, 3, 4);
    t("div dword [esp+10]",     (unsigned char[]){0xF7, 0x74, 0x24, 0x10}, 4, 4);
    t("div dword [disp32]",     (unsigned char[]){0xF7, 0x35, 1, 2, 3, 4}, 6, 4);
    t("div dword [eax*4+disp]", (unsigned char[]){0xF7, 0x34, 0x85, 0, 0x10, 0x40, 0}, 7, 4);
    t("idiv dword [esi+disp32]",(unsigned char[]){0xF7, 0xBE, 1, 2, 3, 4}, 6, 4);
    t("div cx",                 (unsigned char[]){0x66, 0xF7, 0xF1}, 3, 2);
    t("div cl",                 (unsigned char[]){0xF6, 0xF1}, 2, 1);
    t("test ecx, imm (not div)",(unsigned char[]){0xF7, 0xC1, 0, 0, 0, 0}, 0, 0);
    t("mul ecx (not div)",      (unsigned char[]){0xF7, 0xE1}, 0, 0);
    t("16-bit addressing",      (unsigned char[]){0x67, 0xF7, 0x37}, 0, 0);
    printf(fails ? "%d falha(s)\n" : "tudo certo\n", fails);
    return fails != 0;
}
