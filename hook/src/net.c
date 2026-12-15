// Rede da "loja" simulada: o jogo exige um IP 192.168.112.11-20 com gateway 192.168.112.254
// (o "content router" da Namco). Só o jogo enxerga isso; rotas reais do sistema não são alteradas.
#include <winsock2.h>
#include <ws2tcpip.h>
#include "hook.h"
#include <iphlpapi.h>
#include <string.h>

static char ip_str[16] = "192.168.112.11", gw_str[16] = "192.168.112.254";
// Where the store-router name (tenporouter.loc) resolves. In standalone this is the fake gateway (a dead
// address -> the game finds no content router and boots). In LinkMode the real gateway is a live home router
// that answers and trips E05-02 CONTENT ROUTER MISMATCH, so we resolve the name to a dead address instead.
static char cr_str[16] = "192.168.112.254";

static DWORD WINAPI h_GetAdaptersInfo(PIP_ADAPTER_INFO ai, PULONG len) {
    if (!len) return ERROR_INVALID_PARAMETER;
    if (!ai || *len < sizeof(IP_ADAPTER_INFO)) { *len = sizeof(IP_ADAPTER_INFO); return ERROR_BUFFER_OVERFLOW; }
    memset(ai, 0, sizeof *ai);
    strcpy(ai->AdapterName, "{4D36E972-E325-11CE-BFC1-08002BE10318}");
    strcpy(ai->Description, "MKDX virtual LAN");
    ai->AddressLength = 6;
    static const BYTE mac[6] = { 0x00, 0x1E, 0x8C, 0x4B, 0x10, 0x11 };
    memcpy(ai->Address, mac, 6);
    ai->Index = 1;
    ai->Type = MIB_IF_TYPE_ETHERNET;
    strcpy(ai->IpAddressList.IpAddress.String, ip_str);
    strcpy(ai->IpAddressList.IpMask.String, "255.255.255.0");
    strcpy(ai->GatewayList.IpAddress.String, gw_str);
    strcpy(ai->GatewayList.IpMask.String, "255.255.255.255");
    static int n; if (n++ < 2) hlog("GetAdaptersInfo -> IP %s gateway %s", ip_str, gw_str);
    return NO_ERROR;
}

typedef struct { ULONG Address, Status, RoundTripTime; USHORT DataSize, Reserved; void *Data; UCHAR opt[8]; } ECHO_REPLY32;
static HANDLE WINAPI h_IcmpCreateFile(void) { return (HANDLE)(uintptr_t)0x1C3F0001; }
static BOOL WINAPI h_IcmpCloseHandle(HANDLE h) { return TRUE; }
static DWORD WINAPI h_IcmpSendEcho(HANDLE h, ULONG dest, LPVOID req, WORD reqsz, void *opt, LPVOID reply, DWORD replysz, DWORD timeout) {
    if (!reply || replysz < sizeof(ECHO_REPLY32)) return 0;
    ECHO_REPLY32 *r = reply;
    memset(r, 0, sizeof *r);
    r->Address = dest; r->Status = 0; r->RoundTripTime = 1;
    r->DataSize = reqsz; r->Data = (uint8_t*)reply + sizeof *r;
    if (req && reqsz && sizeof *r + reqsz <= replysz) memcpy(r->Data, req, reqsz);
    r->opt[0] = 64; // TTL
    return 1;
}
static BOOL WINAPI h_GetRTTAndHopCount(ULONG ip, PULONG hops, ULONG maxhops, PULONG rtt) {
    if (hops) *hops = 1;
    if (rtt) *rtt = 1;
    return TRUE;
}
static DWORD WINAPI h_SetIpForwardEntry(void *r) { return NO_ERROR; }
static DWORD WINAPI h_DeleteIpForwardEntry(void *r) { return NO_ERROR; }

// SIO_GET_INTERFACE_LIST: uma interface "de loja" (IFF_UP|IFF_BROADCAST)
typedef struct { ULONG flags; struct sockaddr_in addr; char pad1[8]; struct sockaddr_in bcast; char pad2[8]; struct sockaddr_in mask; char pad3[8]; } IFINFO;
static int (WSAAPI *o_WSAIoctl)(SOCKET, DWORD, LPVOID, DWORD, LPVOID, DWORD, LPDWORD, LPWSAOVERLAPPED, LPWSAOVERLAPPED_COMPLETION_ROUTINE);
static int WSAAPI h_WSAIoctl(SOCKET s, DWORD code, LPVOID in, DWORD inl, LPVOID out, DWORD outl, LPDWORD ret, LPWSAOVERLAPPED ov, LPWSAOVERLAPPED_COMPLETION_ROUTINE cr) {
    if (code == 0x4004747F && out && outl >= sizeof(IFINFO)) {
        IFINFO *f = out; memset(f, 0, sizeof *f);
        f->flags = 1 | 2;
        f->addr.sin_family = f->bcast.sin_family = f->mask.sin_family = AF_INET;
        f->addr.sin_addr.s_addr = inet_addr(ip_str);
        f->mask.sin_addr.s_addr = inet_addr("255.255.255.0");
        f->bcast.sin_addr.s_addr = (f->addr.sin_addr.s_addr & f->mask.sin_addr.s_addr) | ~f->mask.sin_addr.s_addr;
        if (ret) *ret = sizeof *f;
        static int n; if (n++ < 2) hlog("WSAIoctl(SIO_GET_INTERFACE_LIST) -> %s", ip_str);
        return 0;
    }
    return o_WSAIoctl(s, code, in, inl, out, outl, ret, ov, cr);
}

// ---------------------------------------------------------------- servidor do jogo -> servidor local
// O jogo fala HTTPS (POST JSON) com o servidor ALL.Net da Namco. Aqui toda conexão WinHTTP do exe é
// redirecionada para o servidor local (mkdx_server.py) em http://127.0.0.1:<porta>; nada sai da máquina.
#include <winhttp.h>
static wchar_t srv_host[64] = L"127.0.0.1";
static INTERNET_PORT srv_port = 9201;
static HINTERNET (WINAPI *o_WinHttpConnect)(HINTERNET, LPCWSTR, INTERNET_PORT, DWORD);
static HINTERNET (WINAPI *o_WinHttpOpenRequest)(HINTERNET, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR *, DWORD);
static BOOL (WINAPI *o_WinHttpSetOption)(HINTERNET, DWORD, LPVOID, DWORD);
static HINTERNET WINAPI h_WinHttpConnect(HINTERNET s, LPCWSTR host, INTERNET_PORT port, DWORD r) {
    hlog("WinHttpConnect %ls:%u -> %ls:%u", host ? host : L"?", port, srv_host, srv_port);
    return o_WinHttpConnect(s, srv_host, srv_port, r);
}
static HINTERNET WINAPI h_WinHttpOpenRequest(HINTERNET c, LPCWSTR verb, LPCWSTR obj, LPCWSTR ver, LPCWSTR ref, LPCWSTR *acc, DWORD flags) {
    hlog("HTTP %ls %ls", verb ? verb : L"GET", obj ? obj : L"/");
    return o_WinHttpOpenRequest(c, verb, obj, ver, ref, acc, flags & ~WINHTTP_FLAG_SECURE);
}
static BOOL WINAPI h_WinHttpSetOption(HINTERNET h, DWORD opt, LPVOID buf, DWORD len) {
    BOOL r = o_WinHttpSetOption(h, opt, buf, len);
    if (!r) { hlog("WinHttpSetOption(%lu) falhou (%lu) - ignorado (conexao local sem TLS)", opt, GetLastError()); SetLastError(0); return TRUE; }
    return r;
}
// No Windows os callbacks assíncronos do WinHTTP chegam numa thread de trabalho, depois que a função
// que os disparou retornou. O winhttp do Wine entrega muitos deles de forma síncrona, DENTRO da chamada
// (WinHttpSendRequest/ReceiveResponse/ReadData). O jogo atualiza o estado da requisição logo depois dessas
// chamadas, então com o Wine ele vê a resposta "antes da hora" e marca erro ou trava em SEND_WAIT.
// Solução: todos os callbacks vão para uma fila e uma thread própria os entrega em ordem, um pouco depois.
static WINHTTP_STATUS_CALLBACK game_cb;
static WINHTTP_STATUS_CALLBACK (WINAPI *o_WinHttpSetStatusCallback)(HINTERNET, WINHTTP_STATUS_CALLBACK, DWORD, DWORD_PTR);
typedef struct cbq { struct cbq *next; HINTERNET h; DWORD_PTR ctx; DWORD st; LPVOID info; DWORD len; uint8_t copy[32]; } cbq;
static cbq *q_head, *q_tail;
static CRITICAL_SECTION q_cs; static HANDLE q_ev; static volatile LONG q_init;
static DWORD WINAPI cb_dispatch(LPVOID p) {
    for (;;) {
        WaitForSingleObject(q_ev, INFINITE);
        Sleep(2);   // deixa o jogo terminar o que fazia depois da chamada ao WinHTTP
        for (;;) {
            EnterCriticalSection(&q_cs);
            cbq *q = q_head;
            if (q) { q_head = q->next; if (!q_head) q_tail = NULL; }
            LeaveCriticalSection(&q_cs);
            if (!q) break;
            if (q->info == (LPVOID)1) q->info = q->copy;
            if (game_cb) game_cb(q->h, q->ctx, q->st, q->info, q->len);
            free(q);
        }
    }
    return 0;
}
static void CALLBACK cb_filter(HINTERNET h, DWORD_PTR ctx, DWORD st, LPVOID info, DWORD len) {
    static int logged;
    if (logged < 300 && cfg_int("Banapass", "LogHttpCallbacks", 0)) { logged++; hlog("cb %p st=%08lx len=%lu", h, st, len); }
    cbq *q = calloc(1, sizeof *q);
    q->h = h; q->ctx = ctx; q->st = st; q->len = len; q->info = info;
    // dados pequenos apontados por info (status, resultado) vivem na pilha do winhttp: copiar.
    // Em READ_COMPLETE, info é o buffer do próprio jogo: manter o ponteiro.
    if (info && st != WINHTTP_CALLBACK_STATUS_READ_COMPLETE && len && len <= sizeof q->copy) {
        memcpy(q->copy, info, len); q->info = (LPVOID)1;
    } else if (info && st == WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) {
        memcpy(q->copy, info, sizeof(WINHTTP_ASYNC_RESULT)); q->info = (LPVOID)1;
    }
    EnterCriticalSection(&q_cs);
    if (q_tail) q_tail->next = q; else q_head = q;
    q_tail = q;
    LeaveCriticalSection(&q_cs);
    SetEvent(q_ev);
}
static void cb_init(void) {
    if (InterlockedExchange(&q_init, 1)) return;
    InitializeCriticalSection(&q_cs);
    q_ev = CreateEventA(NULL, FALSE, FALSE, NULL);
    CloseHandle(CreateThread(NULL, 0, cb_dispatch, NULL, 0, NULL));
}
static WINHTTP_STATUS_CALLBACK WINAPI h_WinHttpSetStatusCallback(HINTERNET h, WINHTTP_STATUS_CALLBACK cb, DWORD flags, DWORD_PTR r) {
    if (cb && cb != (WINHTTP_STATUS_CALLBACK)(LONG_PTR)-1) { cb_init(); game_cb = cb; cb = cb_filter; }
    return o_WinHttpSetStatusCallback(h, cb, flags, r);
}
static void http_hooks(HMODULE exe) {
    if (!cfg_int("Banapass", "Enabled", 1)) return;
    char h[64]; GetPrivateProfileStringA("Banapass", "ServerHost", "127.0.0.1", h, sizeof h, g_ini);
    MultiByteToWideChar(CP_ACP, 0, h, -1, srv_host, 64);
    srv_port = (INTERNET_PORT)cfg_int("Banapass", "ServerPort", 9201);
    iat_hook(exe, "WINHTTP.dll", "WinHttpConnect", (void*)h_WinHttpConnect, (void**)&o_WinHttpConnect);
    iat_hook(exe, "WINHTTP.dll", "WinHttpOpenRequest", (void*)h_WinHttpOpenRequest, (void**)&o_WinHttpOpenRequest);
    iat_hook(exe, "WINHTTP.dll", "WinHttpSetOption", (void*)h_WinHttpSetOption, (void**)&o_WinHttpSetOption);
    iat_hook(exe, "WINHTTP.dll", "WinHttpSetStatusCallback", (void*)h_WinHttpSetStatusCallback, (void**)&o_WinHttpSetStatusCallback);
    hlog("servidor do jogo redirecionado para http://%s:%u", h, srv_port);
}

// O ALL.NetCheck procura o roteador da loja pelos nomes "tenporouter.loc"/"mobirouter.loc".
static int (WSAAPI *o_getaddrinfo)(PCSTR, PCSTR, const ADDRINFOA *, PADDRINFOA *);
static int WSAAPI h_getaddrinfo(PCSTR node, PCSTR svc, const ADDRINFOA *hints, PADDRINFOA *res) {
    if (node && (!_stricmp(node, "tenporouter.loc") || !_stricmp(node, "mobirouter.loc"))) {
        static int n; if (n++ < 2) hlog("getaddrinfo(%s) -> %s", node, cr_str);
        node = cr_str;
    }
    return o_getaddrinfo(node, svc, hints, res);
}

// ---------------------------------------------------------------- LAN link: real network + socket log
// For cabinet-to-cabinet VS linking the game must use the REAL LAN (so packets reach the other machine),
// the way TeknoParrot does it: keep real adapters/sockets, only resolve the store-router names to the
// real gateway. [Network] LinkMode=1 turns this on instead of the standalone fake. [Debug] NetLog=1 logs
// the link sockets (bind/connect/sendto destinations) so we can see exactly what the game does.
static int net_log;
static int (WSAAPI *o_bind)(SOCKET, const struct sockaddr *, int);
static int (WSAAPI *o_connect)(SOCKET, const struct sockaddr *, int);
static int (WSAAPI *o_sendto)(SOCKET, const char *, int, int, const struct sockaddr *, int);
static void log_sa(const char *what, const struct sockaddr *sa) {
    if (!net_log || !sa || sa->sa_family != AF_INET) return;
    const struct sockaddr_in *in = (const struct sockaddr_in *)sa;
    char key[40]; snprintf(key, sizeof key, "%s %s:%u", what, inet_ntoa(in->sin_addr), ntohs(in->sin_port));
    static char seen[128][40]; static int ns;                 // dedup so the log stays readable
    for (int i = 0; i < ns; i++) if (!strcmp(seen[i], key)) return;
    if (ns < 128) strcpy(seen[ns++], key);
    hlog("NET %s", key);
}
static int (WSAAPI *o_recvfrom)(SOCKET, char *, int, int, struct sockaddr *, int *);
static int WSAAPI h_bind(SOCKET s, const struct sockaddr *a, int l) { log_sa("bind", a); return o_bind(s, a, l); }
static int WSAAPI h_connect(SOCKET s, const struct sockaddr *a, int l) { log_sa("connect", a); return o_connect(s, a, l); }
static int WSAAPI h_sendto(SOCKET s, const char *b, int n, int f, const struct sockaddr *a, int l) { log_sa("sendto", a); return o_sendto(s, b, n, f, a, l); }
static int WSAAPI h_recvfrom(SOCKET s, char *b, int n, int f, struct sockaddr *a, int *l) {
    int r = o_recvfrom(s, b, n, f, a, l);
    if (r > 0) log_sa("recvfrom<=", a);      // who actually sent us a packet
    return r;
}

// Find this PC's real IP on the gateway's /24, so LinkMode can present ONE clean adapter with the real IP
// (needed for the link sockets to actually reach the other cabinet) + the configured gateway. Without this,
// the game picks whatever adapter it likes on a multi-NIC box and may see no gateway at all (GATEWAY 0.0.0.0).
static void detect_real_ip(const char *gw, char *out) {
    out[0] = 0;
    HMODULE ih = LoadLibraryA("iphlpapi.dll");
    if (!ih) return;
    DWORD (WINAPI *gai)(PIP_ADAPTER_INFO, PULONG) = (DWORD (WINAPI *)(PIP_ADAPTER_INFO, PULONG))GetProcAddress(ih, "GetAdaptersInfo");
    if (gai) {
        ULONG sz = 0; gai(NULL, &sz);
        PIP_ADAPTER_INFO buf = sz ? malloc(sz) : NULL;
        if (buf && gai(buf, &sz) == NO_ERROR) {
            unsigned ga = inet_addr(gw);                       // same /24 as the gateway (low 3 bytes, LE)
            for (PIP_ADAPTER_INFO a = buf; a && !out[0]; a = a->Next)
                for (IP_ADDR_STRING *s = &a->IpAddressList; s; s = s->Next) {
                    unsigned ia = inet_addr(s->IpAddress.String);
                    if (ia && ia != INADDR_NONE && (ia & 0x00FFFFFFu) == (ga & 0x00FFFFFFu)) {
                        strncpy(out, s->IpAddress.String, 15); out[15] = 0; break;
                    }
                }
        }
        free(buf);
    }
    FreeLibrary(ih);
}

void net_hooks(HMODULE exe) {
    http_hooks(exe);
    GetPrivateProfileStringA("Network", "IP", "192.168.112.11", ip_str, sizeof ip_str, g_ini);
    GetPrivateProfileStringA("Network", "Gateway", "192.168.112.254", gw_str, sizeof gw_str, g_ini);
    strcpy(cr_str, gw_str);              // standalone: content router = the (fake, dead) gateway
    net_log = cfg_int("Debug", "NetLog", 0);
    int link = cfg_int("Network", "LinkMode", 0);

    if (link) {
        // LinkMode: resolve the content-router name to a DEAD address (default), so the game sees no content
        // router instead of mistaking the real home router for a corrupt one. The real gateway still routes.
        GetPrivateProfileStringA("Network", "ContentRouter", "192.168.112.254", cr_str, sizeof cr_str, g_ini);
        // LAN link: present ONE clean adapter built from the REAL LAN IP (on the gateway's subnet) + the
        // gateway you set, so the game always sees a sane network no matter how messy the real adapters are.
        char real[16] = "";
        detect_real_ip(gw_str, real);
        if (real[0]) { strncpy(ip_str, real, sizeof ip_str - 1); ip_str[sizeof ip_str - 1] = 0; }
        else hlog("LinkMode: AVISO - nenhum adaptador real na sub-rede de %s; usando %s", gw_str, ip_str);
        if (net_log) {
            // MKDX imports the BSD-socket calls from WS2_32 BY ORDINAL (bind=2, connect=4, recvfrom=17,
            // sendto=20), so name-based iat_hook never found them. Hook by ordinal to log the link traffic.
            int nb = iat_hook_ord(exe, "WS2_32.dll", 2,  (void *)h_bind,     (void **)&o_bind);
            int nc = iat_hook_ord(exe, "WS2_32.dll", 4,  (void *)h_connect,  (void **)&o_connect);
            int nr = iat_hook_ord(exe, "WS2_32.dll", 17, (void *)h_recvfrom, (void **)&o_recvfrom);
            int ns = iat_hook_ord(exe, "WS2_32.dll", 20, (void *)h_sendto,   (void **)&o_sendto);
            hlog("NetLog: hooks por ordinal bind=%d connect=%d recvfrom=%d sendto=%d", nb, nc, nr, ns);
        }
        // fall through: install the same clean-adapter hooks, now carrying the real IP + real gateway
    } else if (!cfg_int("General", "FakeStoreNetwork", 1)) {
        return;
    }

    void *dummy;
#define N(fn) dummy = NULL; iat_hook(exe, "IPHLPAPI.DLL", #fn, (void*)h_##fn, &dummy)
    N(GetAdaptersInfo); N(IcmpCreateFile); N(IcmpCloseHandle); N(IcmpSendEcho);
    N(GetRTTAndHopCount); N(SetIpForwardEntry); N(DeleteIpForwardEntry);
#undef N
    iat_hook(exe, "WS2_32.dll", "getaddrinfo", (void*)h_getaddrinfo, (void**)&o_getaddrinfo);
    iat_hook(exe, "WS2_32.dll", "WSAIoctl", (void*)h_WSAIoctl, (void**)&o_WSAIoctl);
    hlog("%s: IP %s / gateway %s%s", link ? "LinkMode LAN (adaptador limpo, rede real)" : "rede da loja simulada",
         ip_str, gw_str, (link && net_log) ? " [NetLog]" : "");
}
