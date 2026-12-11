// Amostrador de pilha para depurar o boot (MKDX_PROFILE=1): a cada 300 ms, para cada thread do jogo,
// registra onde ela esta e os enderecos de retorno do exe (convertidos para a base 0x400000).
#include "hook.h"
#include <tlhelp32.h>
#include <psapi.h>

static DWORD g_self;

// ---- medidores de tempo (so com MKDX_PROFILE=1) ----
static volatile LONG64 t_sleep, t_fx, t_srv, n_sleep, n_fx, n_srv;
static LARGE_INTEGER qf;
static LONG64 now_us(void) { LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart * 1000000 / qf.QuadPart; }
#define SLOTS 32
static DWORD s_caller[SLOTS]; static volatile LONG64 s_ms[SLOTS], s_n[SLOTS];
static void (WINAPI *o_Sleep)(DWORD);
static void WINAPI h_Sleep(DWORD ms) {
    DWORD ra = (DWORD)__builtin_return_address(0) - (DWORD)GetModuleHandleA(NULL) + 0x400000;
    LONG64 a = now_us(); o_Sleep(ms); LONG64 d = now_us() - a;
    InterlockedAdd64(&t_sleep, d); InterlockedIncrement64(&n_sleep);
    for (int i = 0; i < SLOTS; i++) {
        if (s_caller[i] == ra || (!s_caller[i] && InterlockedCompareExchange((LONG*)&s_caller[i], ra, 0) == 0) || s_caller[i] == ra) {
            InterlockedAdd64(&s_ms[i], d); InterlockedIncrement64(&s_n[i]); break; }
    }
}
typedef HRESULT (WINAPI *fx_t)(void*,void*,void*,void*,UINT,UINT,void*,void*,void*,void*,void*,void*);
static fx_t o_FxA, o_FxW;
static HRESULT WINAPI h_FxA(void*a,void*b,void*c,void*d,UINT e,UINT f,void*g,void*h,void*i,void*j,void*k,void*l){
    LONG64 t=now_us(); HRESULT r=o_FxA(a,b,c,d,e,f,g,h,i,j,k,l); t=now_us()-t; InterlockedAdd64(&t_fx,t); InterlockedIncrement64(&n_fx);
    hlog("prof fx %s %.1f ms flags %x/%x", (char*)a, t/1000.0, e, f); return r; }
static HRESULT WINAPI h_FxW(void*a,void*b,void*c,void*d,UINT e,UINT f,void*g,void*h,void*i,void*j,void*k,void*l){
    LONG64 t=now_us(); HRESULT r=o_FxW(a,b,c,d,e,f,g,h,i,j,k,l); t=now_us()-t; InterlockedAdd64(&t_fx,t); InterlockedIncrement64(&n_fx);
    hlog("prof fxW %ls %.1f ms flags %x/%x", (wchar_t*)a, t/1000.0, e, f); return r; }
typedef HRESULT (WINAPI *srvm_t)(void*,void*,SIZE_T,void*,void*,void*,void*);
static srvm_t o_SrvM;
static HRESULT WINAPI h_SrvM(void*a,void*b,SIZE_T c,void*d,void*e,void*f,void*g){
    LONG64 t=now_us(); HRESULT r=o_SrvM(a,b,c,d,e,f,g); t=now_us()-t; InterlockedAdd64(&t_srv,t); InterlockedIncrement64(&n_srv); return r; }

typedef HRESULT (WINAPI *srvf_t)(void*,const char*,void*,void*,void*,void*);
static srvf_t o_SrvF;
static HRESULT WINAPI h_SrvF(void*a,const char*b,void*c,void*d,void*e,void*f){
    LONG64 t=now_us(); HRESULT r=o_SrvF(a,b,c,d,e,f); t=now_us()-t; hlog("prof tex %s %.1f ms", b, t/1000.0); return r; }
static HANDLE (WINAPI *o_CFW)(LPCWSTR,DWORD,DWORD,LPSECURITY_ATTRIBUTES,DWORD,DWORD,HANDLE);
static HANDLE WINAPI h_CFW(LPCWSTR n,DWORD a,DWORD b,LPSECURITY_ATTRIBUTES c,DWORD d,DWORD e,HANDLE f){
    hlog("prof openW %ls", n); return o_CFW(n,a,b,c,d,e,f); }
int g_prof_files;
static void report(void) {
    hlog("prof totais: Sleep %lld x %.0f ms | efeitos %lld x %.0f ms | texturas %lld x %.0f ms",
         n_sleep, t_sleep/1000.0, n_fx, t_fx/1000.0, n_srv, t_srv/1000.0);
    for (int i = 0; i < SLOTS && s_caller[i]; i++)
        if (s_ms[i] > 200000) hlog("prof   Sleep de %08lx: %lld x %.0f ms", s_caller[i], s_n[i], s_ms[i]/1000.0);
}

static void sample(void) {
    HMODULE exe = GetModuleHandleA(NULL);
    DWORD base = (DWORD)exe, end = base + 0x600000;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return;
    THREADENTRY32 te = { .dwSize = sizeof te };
    DWORD pid = GetCurrentProcessId();
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == g_self) continue;
        HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID);
        if (!t) continue;
        if (SuspendThread(t) != (DWORD)-1) {
            CONTEXT c = { .ContextFlags = CONTEXT_CONTROL | CONTEXT_INTEGER };
            if (GetThreadContext(t, &c)) {
                char line[512]; int k = 0;
                char mod[64] = "?";
                HMODULE m = NULL;
                if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       (LPCSTR)c.Eip, &m) && m) {
                    char full[MAX_PATH]; GetModuleFileNameA(m, full, sizeof full);
                    char *s = strrchr(full, '\\'); snprintf(mod, sizeof mod, "%s", s ? s + 1 : full);
                }
                if (c.Eip >= base && c.Eip < end) k += snprintf(line + k, sizeof line - k, "eip=%08lx", c.Eip - base + 0x400000);
                else k += snprintf(line + k, sizeof line - k, "eip=%s", mod);
                DWORD *sp = (DWORD*)c.Esp; int n = 0;
                for (int i = 0; i < 2048 && n < 10; i++) {
                    if (IsBadReadPtr(sp + i, 4)) break;
                    DWORD v = sp[i];
                    if (v >= base + 0x1000 && v < end) { k += snprintf(line + k, sizeof line - k, " %08lx", v - base + 0x400000); n++; }
                }
                hlog("prof t%lu %s", te.th32ThreadID, line);
            }
            ResumeThread(t);
        }
        CloseHandle(t);
    }
    CloseHandle(snap);
}

static DWORD WINAPI prof_thread(LPVOID p) {
    g_self = GetCurrentThreadId();
    Sleep(1500);
    for (int i = 0; i < 400; i++) { sample(); if (i % 10 == 9) report(); Sleep(300); }
    return 0;
}

void profile_start(void) {
    char v[8];
    if (GetEnvironmentVariableA("MKDX_PROFILE", v, sizeof v) && v[0] == '1')
    {
        QueryPerformanceFrequency(&qf);
        HMODULE exe = GetModuleHandleA(NULL);
        iat_hook(exe, "KERNEL32.dll", "Sleep", (void*)h_Sleep, (void**)&o_Sleep);
        iat_hook(exe, "d3dx10_43.dll", "D3DX10CreateEffectFromFileA", (void*)h_FxA, (void**)&o_FxA);
        iat_hook(exe, "d3dx10_43.dll", "D3DX10CreateEffectFromFileW", (void*)h_FxW, (void**)&o_FxW);
        iat_hook(exe, "d3dx10_43.dll", "D3DX10CreateShaderResourceViewFromMemory", (void*)h_SrvM, (void**)&o_SrvM);
        iat_hook(exe, "d3dx10_43.dll", "D3DX10CreateShaderResourceViewFromFileA", (void*)h_SrvF, (void**)&o_SrvF);
        iat_hook(exe, "KERNEL32.dll", "CreateFileW", (void*)h_CFW, (void**)&o_CFW);
        g_prof_files = 1;
        CreateThread(NULL, 0, prof_thread, NULL, 0, NULL);
    }
}
