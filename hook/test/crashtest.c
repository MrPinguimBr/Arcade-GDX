// Teste do registro de falhas do loader (roda no Wine ou no Windows):
//   crashtest.exe -> carrega bngrw.dll e faz uma divisao inteira por zero dentro de duas funcoes.
// O exe e ligado numa base diferente de 0x400000 (como o Windows faz com o jogo por causa do ASLR),
// e o mkdxhook.log ao lado dele deve mostrar a falha, os bytes do codigo, a pilha e os quadros.
// Com [Debug] DivZeroGuard = 1 (padrao) a divisao da 0, o log diz "divisao por zero ... ignorada" e o
// programa imprime "resultado 1"; com DivZeroGuard = 0 num mkdxhook.ini ao lado, ele fecha com a FALHA.
#include <windows.h>
#include <stdio.h>

__attribute__((noinline)) int divide(volatile int a, volatile int b) { return a / b; }
__attribute__((noinline)) int middle(int a, int b) { int r = divide(a, b); return r + 1; }

int main(void) {
    if (!LoadLibraryA("bngrw.dll")) { printf("bngrw.dll nao carregou (%lu)\n", GetLastError()); return 2; }
    printf("main=%p divide=%p\n", (void*)main, (void*)divide);
    fflush(stdout);
    int r = middle(20, 0);
    printf("resultado %d (a divisao por zero foi ignorada)\n", r);
    return 0;
}
