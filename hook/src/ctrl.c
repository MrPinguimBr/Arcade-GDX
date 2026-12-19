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
// jogador = *(0xEAEE5C). Como o próprio jogo faz ao ler um QR code (0x7F3CB2): kart novo = contador
// +0x760 = 1, marca "novo" +0x764 = 1 e o número do kart entra na lista de karts do jogador
// (std::vector em jogador+0x273C, push_back em 0x47B310: edi = vetor, eax = &valor). É essa lista que
// o jogo salva no cartão e mostra na escolha de kart: até a 1.0.14 só o contador era marcado e os karts
// de QR não apareciam (#17). A lista é mexida no fio do jogo (depois do Present), nunca de outro fio.
static uint8_t *ex;
#define EVA(x) (ex + ((x) - 0x400000))
static int seq_cur_id(void) { uint8_t *m = *(uint8_t**)EVA(0xEAEE58); return !m ? -1 : (*(int*)(m + 0x3C) == 19 || *(int*)(m + 0x44) == 19) ? 19 : 0; }
static void vec_push(uint8_t *P, int off, int32_t val) {
    void *vec = P + off, *fn = EVA(0x47B310);
    int32_t v = val; int32_t *pv = &v;
    __asm__ volatile("call *%2" : "+a"(pv), "+D"(vec) : "b"(fn) : "ecx", "edx", "memory", "cc");
}
// -1 = vector not readable yet, 0 = not in it, 1 = in it
static int in_vec(uint8_t *P, int off, int32_t val) {
    int32_t *b = *(int32_t **)(P + off), *e = *(int32_t **)(P + off + 4);
    if (!b && !e) return 0;                     // empty (new player)
    if (!b || !e || e < b || e - b > 4096 || IsBadReadPtr(b, (e - b) * 4 + 1)) return -1;
    for (int32_t *q = b; q < e; q++) if (*q == val) return 1;
    return 0;
}
// Special costume s in colour col, as the game's 0x7F3B80 does: owned +0x5A8+s*2, colour
// +0x5D0+(s*4+col)*2, and s goes in the costume list +0x2714 that the save sends (A[0]).
static int grant_costume(uint8_t *P, int s, int col) {
    if (s < 0 || s >= 0x14 || col < 0 || col > 3) return 0;
    uint8_t *own = P + 0x5A8 + s * 2, *c = P + 0x5D0 + (s * 4 + col) * 2;
    int in = in_vec(P, 0x2714, s);
    if (in < 0 || (*own && *c && in)) return 0;
    int n = !*own || !*c;
    if (!*own) { own[0] = 1; own[1] = 0; }
    if (!*c) { c[0] = 1; c[1] = 1; }
    if (!in) vec_push(P, 0x2714, s);              // every credit: the save sends only this list
    return n;
}
static int grant_promo(void) {
    uint8_t *P = *(uint8_t**)EVA(0xEAEE5C);
    if (!P || IsBadWritePtr(P, 0x2800)) return 0;
    if (in_vec(P, 0x273C, -2) < 0 || in_vec(P, 0x2728, -2) < 0 || in_vec(P, 0x2714, -2) < 0) return 0;
    int n = 0;
    for (int i = 0; i < 10; i++) {                       // special costumes (0x98C150, 36 bytes each)
        int32_t *e = (int32_t*)EVA(0x98C150 + 36 * i);
        n += grant_costume(P, e[0], e[1]);
    }
    for (int i = 0; i < 18; i++) {                       // QR items (0x98C3D0, 32 bytes each), as 0x7F3CB2
        int32_t *e = (int32_t*)EVA(0x98C3D0 + 32 * i);
        int32_t *karts = (int32_t*)(intptr_t)e[0], *chars = (int32_t*)(intptr_t)e[1], *cols = (int32_t*)(intptr_t)e[2];
        for (int k = 0; karts && k < 16 && karts[k] != -1; k++) {
            int kart = karts[k];
            if (kart < 0 || kart >= 0x86) break;
            uint8_t *f = P + 0x760 + kart * 8;
            if (!*f) *f = 1;
            if (!in_vec(P, 0x273C, kart)) { f[4] = 1; vec_push(P, 0x273C, kart); n++; }
        }
        for (int k = 0; chars && k < 32 && chars[k] != 31; k++) {
            int c = chars[k];
            if (c < 0 || c >= 31) break;
            uint8_t *f = P + 0x670 + c * 2;
            if (!*f) { f[0] = 1; f[1] = 1; n++; }
            for (int j = 0; cols && j < 4 && cols[j] != 0; j++) {
                int col = cols[j];
                if (col < 0 || col > 2) break;
                uint8_t *g = P + 0x6AC + (c * 3 + col) * 2;
                if (!*g) { g[0] = 1; g[1] = 1; n++; }
            }
            if (!in_vec(P, 0x2728, c)) vec_push(P, 0x2728, c);   // saved as A[1] at the end of the credit
        }
        n += grant_costume(P, e[6], e[7]);
    }
    return n;
}
// chamado depois de cada Present, no fio do jogo
void promo_tick(void) {
    static int k, on = -1, allk = -1;
    if (++k % 30) return;
    if (allk < 0) { char e[4]; allk = GetEnvironmentVariableA("MKDX_ALLKARTS", e, sizeof e) > 0 ? atoi(e) : 0; }
    if (allk) {   // teste: todos os karts marcados como possuídos
        uint8_t *P = *(uint8_t**)EVA(0xEAEE5C);
        if (P && !IsBadWritePtr(P + 0x760, 256 * 8))
        {   int n = 0;
            for (int i = 0; i < 134; i++) if (P[0x760 + i * 8] < allk) { P[0x760 + i * 8] = (uint8_t)allk; n++; }
            if (GetEnvironmentVariableA("MKDX_ALLKARTS_VEC", NULL, 0))
                for (int i = 0; i < 134; i++) if (in_vec(P, 0x273C, i) == 0) { P[0x764 + i * 8] = 1; vec_push(P, 0x273C, i); n++; }
            if (n) { static int c; if (c++ < 10) hlog("teste: %d karts marcados (P=%p)", n, P); }
        }
    }
    {   static int pd = -1; static DWORD plast;                 // debug: MKDX_DUMPP=1 saves the player block every 5 s
        if (pd < 0) { char e[4]; pd = GetEnvironmentVariableA("MKDX_DUMPP", e, sizeof e) > 0; }
        if (pd && GetTickCount() - plast > 5000) {
            plast = GetTickCount();
            uint8_t *P = *(uint8_t**)EVA(0xEAEE5C);
            if (P && !IsBadReadPtr(P, 0x2800)) {
                char fn[MAX_PATH]; static int seq;
                snprintf(fn, sizeof fn, "%.*spdump", (int)(strrchr(g_ini, '\\') - g_ini + 1), g_ini);
                CreateDirectoryA(fn, NULL);
                SYSTEMTIME t; GetLocalTime(&t);
                snprintf(fn + strlen(fn), sizeof fn - strlen(fn), "\\%04d_%02d%02d%02d.bin", seq++, t.wHour, t.wMinute, t.wSecond);
                HANDLE h = CreateFileA(fn, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
                if (h != INVALID_HANDLE_VALUE) { DWORD w; WriteFile(h, P, 0x2800, &w, NULL); CloseHandle(h); }
            }
        }
    }
    {   static int dump = -1; static DWORD last;
        if (dump < 0) { char e[4]; dump = GetEnvironmentVariableA("MKDX_DUMPKART", e, sizeof e) > 0; }
        if (dump && seq_cur_id() == 19 && GetTickCount() - last > 4000) {
            last = GetTickCount();
            uint8_t *m = *(uint8_t**)EVA(0xEAEE58), *P = *(uint8_t**)EVA(0xEAEE5C);
            uint8_t *seq = m ? *(uint8_t**)(m + 0x38) : NULL, *sc = seq ? *(uint8_t**)(seq + 0x30) : NULL;
            uint8_t *ui = sc ? *(uint8_t**)(sc + 0xd0) : NULL;
            hlog("dump: seq=%p cena=%p ui_d0=%p ui_ec=%p simples=%d", seq, sc, ui, sc ? *(void**)(sc + 0xec) : NULL,
                 sc ? sc[0x902] : -1);
            if (ui && P && !IsBadReadPtr(ui, 0x620)) {
                int cat = *(int*)(ui + 0x46c);
                for (int c = 0; c < 3; c++) {
                    int n = *(int*)(ui + 0x268 + c * 4); char line[1024]; int o = 0;
                    for (int i = 0; i < n && i < 39 && o < 980; i++) {
                        int id = *(int*)(ui + 0x94 + (c * 0x27 + i) * 4);
                        o += snprintf(line + o, sizeof line - o, " %d:%d/%d/%d", id, id < 0x86 ? ui[0x48a + id] : -1,
                                      id < 0x86 ? P[0x760 + id * 8] : -1, id < 0x86 ? ui[0x598 + id] : -1);
                    }
                    hlog("dump: cat %d%s n=%d%s", c, c == cat ? "*" : "", n, line);
                }
            }
        }
    }
    if (k % 300 == 0 || on < 0) on = cfg_int("Options", "PromoItems", 1);
    if (!on) return;
    int n = grant_promo();
    if (n) { static int c; if (c++ < 20) hlog("itens de codigo promocional liberados (%d karts na lista do jogador)", n); }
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
    }
    return 0;
}

// [Options] EscapeQuits (default 1): holding Esc for one second while the game window is in front
// closes the game. A way out even when nothing else works (#10, also in PR #32 by w00master).
// Off when Esc is bound to a game button.
static DWORD WINAPI esc_thread(LPVOID p) {
    DWORD since = 0;
    for (;;) {
        Sleep(50);
        HWND fg = GetForegroundWindow(); DWORD pid = 0;
        if (fg) GetWindowThreadProcessId(fg, &pid);
        if (pid == GetCurrentProcessId() && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) {
            if (!since) since = GetTickCount();
            else if (GetTickCount() - since > 1000) { hlog("Esc segurado: fechando o jogo"); ExitProcess(0); }
        } else since = 0;
    }
    return 0;
}
static int esc_is_bound(void) {
    char buf[16384];
    DWORD n = GetPrivateProfileSectionA("Bindings", buf, sizeof buf, g_ini);
    for (DWORD i = 0; i + 3 <= n; i++) {
        if ((buf[i] == 'E' || buf[i] == 'e') && (buf[i+1] == 'S' || buf[i+1] == 's') && (buf[i+2] == 'C' || buf[i+2] == 'c')
            && (i == 0 || buf[i-1] == ':' || buf[i-1] == '=' || buf[i-1] == ' ' || buf[i-1] == ',' || buf[i-1] == '\0')
            && (buf[i+3] == '\0' || buf[i+3] == ',' || buf[i+3] == ' ')) return 1;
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

volatile int g_turbo, g_frames; void *present_ret, *seq_ret;
static int g_skip_notice;
extern void seq_stub(void);
// Sequencias do jogo (fabrica em 0x755260): 0 boot, 1 "Now Loading", 2 aviso (NOTICE), 3 logos
// (Nintendo / Bandai Namco), 4 demonstracao. Chamado na troca de sequencia, na thread principal.
int __cdecl seq_remap(int id) {
    int cur = -1; { uint8_t *m = *(uint8_t**)EVA(0xEAEE58); if (m) cur = *(int*)(m + 0x3c); }
    int to = id;
    static int dbg = -1; if (dbg < 0) dbg = cfg_int("Debug", "SeqLog", 0);
    if (dbg) hlog("seq: troca %d -> %d", cur, id);
    if (to == 2 && g_skip_notice) to = 4;   // o proprio aviso vai para a 4 quando termina
    if (g_turbo && to > 1) { g_turbo = 0; hlog("boot: fim do carregamento, vsync normal"); }
    if (to != id) hlog("boot: aviso pulado (sequencia %d -> %d)", id, to);
    return to;
}
// sequencia atual do jogo: *(0xEAEE58)+0x44 (proxima em +0x40)
static int seq_cur(void) { uint8_t *m = *(uint8_t**)EVA(0xEAEE58); return m ? *(int*)(m + 0x44) : -1; }
static int seq_next(void) { uint8_t *m = *(uint8_t**)EVA(0xEAEE58); return m ? *(int*)(m + 0x40) : -1; }
// depuracao: registra as animacoes de flash tocadas (metodo 5 do tocador de flash)
typedef char (__thiscall *flplay_t)(void *self, uint32_t hash, int mode);
static flplay_t o_flplay;
static char __fastcall h_flplay(void *self, void *edx, uint32_t hash, int mode) {
    static struct { void *o; uint32_t h; } seen[512]; static int ns;
    int f = 0; for (int i = 0; i < ns; i++) if (seen[i].o == self && seen[i].h == hash) { f = 1; break; }
    if (!f && ns < 512) { seen[ns].o = self; seen[ns].h = hash; ns++;
        hlog("flash: tocar %08x modo %d (obj %p) de %08x", hash, mode, self, (unsigned)((uintptr_t)__builtin_return_address(0) - (uintptr_t)ex + 0x400000)); }
    return o_flplay(self, hash, mode);
}
static void flash_hook_try(void) {
    if (o_flplay) return;
    uint8_t *g = *(uint8_t**)EVA(0xEAEE6C); if (!g) return;
    uint8_t *o = *(uint8_t**)(g + 0x24); if (!o) return;
    void **vt = *(void***)(o + 0x94); if (!vt) return;
    o_flplay = (flplay_t)vt[5];
    hlog("flash: tocador em %08x (vt %08x)", (unsigned)((uintptr_t)vt[5] - (uintptr_t)ex + 0x400000), (unsigned)((uintptr_t)vt - (uintptr_t)ex + 0x400000));
    DWORD old; VirtualProtect(&vt[5], 4, PAGE_EXECUTE_READWRITE, &old); vt[5] = (void*)h_flplay; VirtualProtect(&vt[5], 4, old, &old);
}
static DWORD WINAPI seq_watch(LPVOID p) {
    int lc = -2, ln = -2, k = 0, lf = 0; void *lo = (void*)1;
    for (;;) {
        if (++k % 100 == 0) { hlog("seq: fps %d", g_frames - lf); lf = g_frames; }
        flash_hook_try();
        uint8_t *m = *(uint8_t**)EVA(0xEAEE58);
        int c = m ? *(int*)(m + 0x3c) : -1, n = m ? *(int*)(m + 0x40) : -1;
        void *o = m ? *(void**)(m + 0x38) : NULL; uintptr_t vt = o ? *(uintptr_t*)o - (uintptr_t)ex + 0x400000 : 0;
        if (c != lc || n != ln || o != lo) { hlog("seq: atual %d proxima %d obj vt %08x", c, n, (unsigned)vt); lc = c; ln = n; lo = o; }
        Sleep(10);
    }
    return 0;
}
extern void present_stub(void);
// ---------------------------------------------------------------- limite de quadros (issue #8)
volatile int g_novsync; static int g_fps;
static LARGE_INTEGER pace_freq, pace_next;
void __cdecl frame_pace(void) {
    promo_tick();
    if (g_turbo || g_fps <= 0) return;
    LARGE_INTEGER now; QueryPerformanceCounter(&now);
    LONGLONG period = pace_freq.QuadPart / g_fps;
    if (!pace_next.QuadPart || now.QuadPart - pace_next.QuadPart > period * 4) { pace_next.QuadPart = now.QuadPart + period; return; }
    for (;;) {
        QueryPerformanceCounter(&now);
        LONGLONG left = pace_next.QuadPart - now.QuadPart;
        if (left <= 0) break;
        LONGLONG ms = left * 1000 / pace_freq.QuadPart;
        if (ms > 2) Sleep((DWORD)(ms - 2)); else if (ms > 0) Sleep(0); else YieldProcessor();
    }
    pace_next.QuadPart += period;
}
static int install_present(void) {
    if (present_ret) return 1;
    uint8_t *at = EVA(0x841C27);
    if (!bytes_eq(at, "8B0B8B5120565053FFD2")) return 0;
    present_ret = EVA(0x841C31);
    uint8_t j[10] = { 0xE9, 0,0,0,0, 0x90,0x90,0x90,0x90,0x90 };
    int32_t rel = (int32_t)((uintptr_t)present_stub - ((uintptr_t)at + 5)); memcpy(j + 1, &rel, 4);
    put_bytes(at, j, 10);
    return 1;
}
void options_apply(HMODULE exe) {
    ex = (uint8_t*)exe;
    // Narrador (clLiveSound): o update por quadro pula a fila de falas quando [obj+0x1518]==0.
    // Narrator=0 -> desvio incondicional (je -> jmp) em 0x48BE96.
    if (!cfg_int("Options", "Narrator", 0)) {
        uint8_t *at = EVA(0x48BE96);
        if (bytes_eq(at, "0F84A8010000")) { put_bytes(at, "\xE9\xA9\x01\x00\x00\x90", 6); hlog("opcao: narrador desligado"); }
        else hlog("opcao: narrador NAO desligado (versao diferente?)");
    }
    // Boot rapido (FastBoot=1):
    //  - a fila de carregamento do D3DX10 (D3DX10CreateThreadPump em 0x866FFD) passa de 1 para varias
    //    threads de processamento (as texturas sao decodificadas em paralelo);
    //  - ate o fim do carregamento (sequencias 0 = boot e 1 = "Now Loading"), o jogo desenha sem esperar
    //    o vsync: ele carrega um pouco a cada quadro, entao mais quadros = carregamento mais rapido.
    //    O tempo do jogo e medido em segundos, entao nada acelera alem do carregamento.
    if (cfg_int("Options", "FastBoot", 1)) {
        SYSTEM_INFO si; GetSystemInfo(&si);
        int n = (int)si.dwNumberOfProcessors - 1; if (n < 2) n = 2; if (n > 6) n = 6;
        char e[8]; if (GetEnvironmentVariableA("MKDX_PUMP", e, sizeof e)) n = atoi(e);
        uint8_t *at = EVA(0x866FFD);
        if (n > 1 && bytes_eq(at, "566A016A01")) { uint8_t v = (uint8_t)n; put_bytes(at + 2, &v, 1); }
        else n = 1;
        if (install_present()) g_turbo = 1;
        hlog("opcao: boot rapido (%d threads de carregamento%s)", n, g_turbo ? ", sem vsync no boot" : ", vsync NAO alterado");
    }
    // Video: limite de quadros (padrao 60, como no gabinete; 0 = sem limite) e vsync
    g_fps = cfg_int("Video", "FpsLimit", 60);
    g_novsync = !cfg_int("Video", "VSync", 1);
    if ((g_fps > 0 || g_novsync) && install_present()) {
        QueryPerformanceFrequency(&pace_freq);
        timeBeginPeriod(1);
        hlog("video: limite de %d quadros por segundo, vsync %s", g_fps, g_novsync ? "desligado" : "ligado");
    }
    if (!install_present()) hlog("Present NAO encontrado: limite de quadros e karts de QR desligados");
    g_skip_notice = cfg_int("Options", "SkipNotice", 1);
    {   uint8_t *at = EVA(0x7551F7);
        if (bytes_eq(at, "8B4640508BC6E8")) {
            seq_ret = EVA(0x7551FD);
            uint8_t j[6] = { 0xE9, 0,0,0,0, 0x90 };
            int32_t rel = (int32_t)((uintptr_t)seq_stub - ((uintptr_t)at + 5)); memcpy(j + 1, &rel, 4);
            put_bytes(at, j, 6);
            hlog("opcao: aviso %s", g_skip_notice ? "pulado" : "normal");
        } else { hlog("troca de sequencia NAO encontrada: aviso normal, vsync normal"); g_turbo = 0; }
    }
    if (cfg_int("Debug", "SeqLog", 0)) CloseHandle(CreateThread(NULL, 0, seq_watch, NULL, 0, NULL));
    CloseHandle(CreateThread(NULL, 0, promo_thread, NULL, 0, NULL));
    if (cfg_int("Options", "EscapeQuits", 1) && !esc_is_bound()) CloseHandle(CreateThread(NULL, 0, esc_thread, NULL, 0, NULL));
}
