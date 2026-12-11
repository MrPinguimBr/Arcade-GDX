// Teste do registro de falhas do loader (roda no Wine ou no Windows):
//   crashtest.exe -> carrega bngrw.dll e faz uma divisao inteira por zero dentro de duas funcoes.
// O exe e ligado numa base diferente de 0x400000 (como o Windows faz com o jogo por causa do ASLR),
// e o mkdxhook.log ao lado dele deve mostrar a falha, os bytes do codigo, a pilha e os quadros.
#include <windows.h>
#include <stdio.h>

__attribute__((noinline)) int divide(volatile int a, volatile int b) { return a / b; }
__attribute__((noinline)) int middle(int a, int b) { int r = divide(a, b); return r + 1; }

int main(void) {
    if (!LoadLibraryA("bngrw.dll")) { printf("bngrw.dll nao carregou (%lu)\n", GetLastError()); return 2; }
    printf("main=%p divide=%p\n", (void*)main, (void*)divide);
    fflush(stdout);
    return middle(20, 0);
}
