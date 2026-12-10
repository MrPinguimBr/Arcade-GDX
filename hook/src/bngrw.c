// Leitor Banapass emulado (exports do bngrw.dll, convenção stdcall 32-bit).
// Semântica (engenharia reversa do MK_AGP3_FINAL.exe 1.18.16):
//   IsCmdExec(u) = 1 enquanto um comando (espera de cartão) está em andamento, 0 se ocioso.
//   ReqWaitTouch  = 1 se aceitou; quando um cartão é lido chama cb(0, 0, dados[168], ctx).
//   ReqCancel     = 1, encerra a espera.
#include "hook.h"
#include <string.h>

extern int call_cb3(void *fn, int a, int b, void *c);
extern int call_cb4(void *fn, int a, int b, void *c, void *d);

typedef struct { void *fn; void *arg; int delay; } cbjob;
static DWORD WINAPI cb_thread(LPVOID p) {
    cbjob *j = p; Sleep(j->delay);
    call_cb3(j->fn, 0, 0, j->arg);
    free(j); return 0;
}
static void async_cb(void *fn, void *arg) {
    if (!fn) return;
    cbjob *j = malloc(sizeof *j); j->fn = fn; j->arg = arg; j->delay = 50;
    CloseHandle(CreateThread(NULL, 0, cb_thread, j, 0, NULL));
}

static volatile LONG waiting[8];
static void *wait_cb[8], *wait_ctx[8];
static volatile LONG gen[8];

static void card_data(uint8_t *d) {
    static const uint8_t base[168] = {
        0x01,0x01,0x00,0x00,0x04,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x92,0x2E,0x58,0x32,0x00,0x00,0x00,0x00,
        0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x7F,0x5C,0x97,0x44,0xF0,0x88,0x04,0x00,0x43,0x26,0x2C,0x33,
        0x00,0x04,0x06,0x10 };
    memcpy(d, base, sizeof base);
    char access[24], chip[40];
    GetPrivateProfileStringA("Card", "AccessCode", "30764352518498791337", access, sizeof access, g_ini);
    GetPrivateProfileStringA("Card", "ChipId", "7F5C9744F111111143262C3300040610", chip, sizeof chip, g_ini);
    size_t cl = strlen(chip) + 1; if (cl > 0x50 - 0x2C) cl = 0x50 - 0x2C;
    memcpy(d + 0x2C, chip, cl);
    memcpy(d + 0x50, access, strlen(access) + 1);
    memcpy(d + 0x78, "NBGIC6\0\0\xFA\xE9\x69\x00\xF6\x03", 14);
}

typedef struct { int unit; LONG g; } waitjob;
// O configurador pode "encostar" o cartão: ele incrementa [Card] InsertRequest no .ini.
static int insert_seen = -1;
static int insert_requested(void) {
    int v = GetPrivateProfileIntA("Card", "InsertRequest", 0, g_ini);
    if (insert_seen < 0) insert_seen = v;
    if (v != insert_seen) { insert_seen = v; return 1; }
    return 0;
}
static DWORD WINAPI wait_thread(LPVOID p) {
    waitjob j = *(waitjob*)p; free(p);
    int tick = 0;
    while (waiting[j.unit] && gen[j.unit] == j.g) {
        input_state in; input_poll(&in);
        int gui = (++tick % 10 == 0) ? insert_requested() : 0;
        if ((in.card || gui) && j.unit == 0) {
            uint8_t d[168]; card_data(d);
            char nm[64]; GetPrivateProfileStringA("Card", "Name", "", nm, sizeof nm, g_ini);
            hlog("Banapass: cartao inserido (%s)%s", nm, gui ? " pelo configurador" : "");
            InterlockedExchange(&waiting[j.unit], 0);
            server_notify("/mkdx/cardinserted");
            call_cb4(wait_cb[j.unit], 0, 0, d, wait_ctx[j.unit]);
            break;
        }
        Sleep(30);
    }
    return 0;
}

int __stdcall BngRwInit(void) { hlog("BngRwInit"); insert_requested(); return 0; }
void __stdcall BngRwFin(void) { hlog("BngRwFin"); }
int __stdcall BngRwAttach(int a, char *b, int c, int d, void *cb, void *arg) {
    hlog("BngRwAttach(%d, %s, %d, %d)", a, b ? b : "", c, d);
    async_cb(cb, arg); return 1;
}
int __stdcall BngRwDevReset(int a, void *cb, void *arg) { hlog("BngRwDevReset(%d)", a); async_cb(cb, arg); return 1; }
int __stdcall BngRwSetLedPower(int a, int b, int c) { return 0; }
int __stdcall BngRwReqLed(int a, int b, int c, int d) { return 1; }
int __stdcall BngRwReqBeep(int a, int b, int c, int d) { return 1; }
int __stdcall BngRwReqCancel(int a) {
    if (a < 0 || a > 7) return -100;
    InterlockedExchange(&waiting[a], 0);
    return 1;
}
int __stdcall BngRwIsCmdExec(int a) { return (a >= 0 && a < 8 && waiting[a]) ? 1 : 0; }
int __stdcall BngRwReqSendUrlTo(int a, int b, int c, int *d, char *e, char *f, int g, int h) { return 1; }
int __stdcall BngRwReqWaitTouch(int a, int b, int c, void *cb, void *arg) {
    static int n; if (n++ < 5) hlog("BngRwReqWaitTouch(%d, %d, %d)", a, b, c);
    if (a < 0 || a > 7) return -1;
    wait_cb[a] = cb; wait_ctx[a] = arg;
    LONG g = InterlockedIncrement(&gen[a]);
    InterlockedExchange(&waiting[a], 1);
    waitjob *j = malloc(sizeof *j); j->unit = a; j->g = g;
    CloseHandle(CreateThread(NULL, 0, wait_thread, j, 0, NULL));
    return 1;
}
