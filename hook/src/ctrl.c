// Comunicação do loader com o servidor local (mkdx_server.py) e opções extras do jogo:
//  - avisos ao servidor: pedido de Banapass (abre a janela de escolha) e pausa (Start+Select)
//  - itens de código promocional (QR) liberados
//  - narrador desligado
#include <winsock2.h>
#include "hook.h"
#include <string.h>

typedef struct { char path[128]; } note;
static DWORD WINAPI notify_thread(LPVOID p) {
    note *n = p;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s != INVALID_SOCKET) {
        struct sockaddr_in a = {0};
        a.sin_family = AF_INET; a.sin_port = htons((u_short)cfg_int("Banapass", "ServerPort", 9201));
        a.sin_addr.s_addr = htonl(0x7F000001);
        if (connect(s, (struct sockaddr*)&a, sizeof a) == 0) {
            char req[256];
            int l = snprintf(req, sizeof req, "POST %s HTTP/1.0\r\nHost: 127.0.0.1\r\nContent-Length: 2\r\n\r\n[]", n->path);
            send(s, req, l, 0);
            char buf[256]; recv(s, buf, sizeof buf, 0);
        } else hlog("aviso ao servidor falhou (%s): servidor local fora do ar?", n->path);
        closesocket(s);
    }
    free(n); return 0;
}
void server_notify(const char *path) {
    static int wsa; if (!wsa) { WSADATA w; WSAStartup(MAKEWORD(2, 2), &w); wsa = 1; }
    note *n = calloc(1, sizeof *n); strncpy(n->path, path, sizeof n->path - 1);
    hlog("aviso ao servidor: %s", path);
    CloseHandle(CreateThread(NULL, 0, notify_thread, n, 0, NULL));
}

// ---------------------------------------------------------------- itens de código promocional (QR)
// Tabelas do próprio jogo (MK_AGP3_FINAL.exe 1.18.16) com o que cada QR code libera:
//   0x98C150 + 36*i (i<10): cores especiais de personagem {personagem, cor, ...}
//      posse = halfword em jogador+0x5D0 + (personagem*4 + cor)*2
//   0x98C3D0 + 32*i (i<18): primeiro campo = ponteiro para lista de karts (termina em -1)
//      posse = byte em jogador+0x760 + kart*8
// jogador = *(0xEAEE5C). O jogo salva essas posses no cartão junto com o resto do progresso.
static uint8_t *ex;
#define EVA(x) (ex + ((x) - 0x400000))
static int grant_promo(void) {
    uint8_t *P = *(uint8_t**)EVA(0xEAEE5C);
    if (!P || IsBadWritePtr(P, 0x800)) return 0;
    int n = 0;
    for (int i = 0; i < 10; i++) {
        int32_t *e = (int32_t*)EVA(0x98C150 + 36 * i);
        int ch = e[0], col = e[1];
        if (ch < 0 || ch > 30 || col < 0 || col > 3) continue;
        uint8_t *f = P + 0x5D0 + (ch * 4 + col) * 2;
        if (!*f) { *f = 1; n++; }
    }
    for (int i = 0; i < 18; i++) {
        int32_t *list = *(int32_t**)EVA(0x98C3D0 + 32 * i);
        if (!list || IsBadReadPtr(list, 4)) continue;
        for (int k = 0; k < 16 && list[k] != -1; k++) {
            int kart = list[k];
            if (kart < 0 || kart > 160) break;
            uint8_t *f = P + 0x760 + kart * 8;
            if (!*f) { *f = 1; n++; }
        }
    }
    return n;
}
// Configuração da máquina (menu de teste): settings = *(*(*(0xEC2A08)+0x190)+0x34)
//   byte +0x1A = vendedora de cartões IC instalada. Sem vendedora o jogo não tenta vender cartão
//   no meio da partida (senão dá E23-01 "IC CARD VENDOR DISCONNECT ERROR").
static void no_card_vendor(void) {
    uint8_t *sys = *(uint8_t**)EVA(0xEC2A08);
    if (!sys || IsBadReadPtr(sys + 0x190, 4)) return;
    uint8_t *a = *(uint8_t**)(sys + 0x190);
    if (!a || IsBadReadPtr(a + 0x34, 4)) return;
    uint8_t *st = *(uint8_t**)(a + 0x34);
    if (!st || IsBadWritePtr(st + 0x1A, 1)) return;
    if (st[0x1A]) { st[0x1A] = 0; hlog("configuracao: vendedora de cartoes IC = nenhuma"); }
}
static DWORD WINAPI promo_thread(LPVOID p) {
    for (;;) {
        Sleep(700);
        if (cfg_int("General", "DisableCardVender", 1)) no_card_vendor();
        if (!cfg_int("Options", "PromoItems", 1)) continue;
        int n = grant_promo();
        if (n) { static int c; if (c++ < 20) hlog("itens de codigo promocional liberados (%d marcados)", n); }
    }
    return 0;
}

static int bytes_eq(uint8_t *a, const char *hex) {
    for (int i = 0; hex[i * 2]; i++) { unsigned v; sscanf(hex + i * 2, "%2x", &v); if (a[i] != v) return 0; }
    return 1;
}
static void put_bytes(uint8_t *a, const void *d, size_t n) {
    DWORD old; VirtualProtect(a, n, PAGE_EXECUTE_READWRITE, &old);
    memcpy(a, d, n); VirtualProtect(a, n, old, &old); FlushInstructionCache(GetCurrentProcess(), a, n);
}

// ---------------------------------------------------------------- janela de escolha do Banapass
// Quando o jogo entra na sequência "Banapass" (antes de pedir o cartão), avisa o servidor local,
// que pausa o jogo e mostra a janela de escolha. (O leitor também é usado na tela de atração,
// então não dá para usar o pedido de leitura em si.)
void *possess_orig;
extern void possess_stub(void);
void __cdecl possess_notify(void) {
    if (cfg_int("Options", "CardPicker", 1)) server_notify("/mkdx/cardprompt");
}
static void hook_possess(void) {
    uint32_t *slot = (uint32_t*)EVA(0x9F4CE0 + 8);
    uint32_t want = (uint32_t)(uintptr_t)EVA(0x75ABE0);
    if (*slot != want || !bytes_eq(EVA(0x75ABE0), "A13837EC00")) {
        // os bytes do mov eax,[0xEC3738] ficam realocados; confere só o opcode
        if (*slot != want || *EVA(0x75ABE0) != 0xA1) { hlog("opcao: janela do Banapass NAO instalada"); return; }
    }
    possess_orig = (void*)(uintptr_t)want;
    uint32_t v = (uint32_t)(uintptr_t)possess_stub;
    put_bytes((uint8_t*)slot, &v, 4);
    hlog("opcao: janela de escolha do Banapass instalada");
}

void options_apply(HMODULE exe) {
    ex = (uint8_t*)exe;
    hook_possess();
    // Narrador (clLiveSound): o update por quadro pula a fila de falas quando [obj+0x1518]==0.
    // Narrator=0 -> desvio incondicional (je -> jmp) em 0x48BE96.
    if (!cfg_int("Options", "Narrator", 0)) {
        uint8_t *at = EVA(0x48BE96);
        if (bytes_eq(at, "0F84A8010000")) { put_bytes(at, "\xE9\xA9\x01\x00\x00\x90", 6); hlog("opcao: narrador desligado"); }
        else hlog("opcao: narrador NAO desligado (versao diferente?)");
    }
    CloseHandle(CreateThread(NULL, 0, promo_thread, NULL, 0, NULL));
}
