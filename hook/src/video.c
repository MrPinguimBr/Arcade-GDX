// Full screen on a PC monitor (Windows).
//
// The game is made for the cabinet's 1360x768 screen: its DXUT start-up looks for that display mode
// and asks Direct3D for exclusive full screen in it. Most PC monitors don't list 1360x768, so on
// Windows the game stops with "Could not find any compatible Direct3D devices".
//
// With [Video] Borderless = 1 (auto, the default, means on for Windows and off under Wine, where Wine
// and gamescope handle the mode by themselves), the loader:
//   * adds 1360x768 to the display modes Direct3D reports, so DXUT finds its mode;
//   * creates the device windowed instead of exclusive full screen, in a borderless window that
//     covers the monitor. Direct3D stretches the 1360x768 picture to it, and Alt+Tab is instant.
#define COBJMACROS
#include "hook.h"
#include <d3d9.h>

#define GAME_W 1360
#define GAME_H 768

static HRESULT (WINAPI *o_Direct3DCreate9Ex)(UINT, IDirect3D9Ex **);

typedef UINT (WINAPI *ModeCount_t)(IDirect3D9Ex *, UINT, D3DFORMAT);
typedef HRESULT (WINAPI *EnumModes_t)(IDirect3D9Ex *, UINT, D3DFORMAT, UINT, D3DDISPLAYMODE *);
typedef UINT (WINAPI *ModeCountEx_t)(IDirect3D9Ex *, UINT, const D3DDISPLAYMODEFILTER *);
typedef HRESULT (WINAPI *EnumModesEx_t)(IDirect3D9Ex *, UINT, const D3DDISPLAYMODEFILTER *, UINT, D3DDISPLAYMODEEX *);
typedef HRESULT (WINAPI *CreateDev_t)(IDirect3D9Ex *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *,
                                      IDirect3DDevice9 **);
typedef HRESULT (WINAPI *CreateDevEx_t)(IDirect3D9Ex *, UINT, D3DDEVTYPE, HWND, DWORD, D3DPRESENT_PARAMETERS *,
                                        D3DDISPLAYMODEEX *, IDirect3DDevice9Ex **);
typedef HRESULT (WINAPI *Reset_t)(IDirect3DDevice9 *, D3DPRESENT_PARAMETERS *);
typedef HRESULT (WINAPI *ResetEx_t)(IDirect3DDevice9Ex *, D3DPRESENT_PARAMETERS *, D3DDISPLAYMODEEX *);

static ModeCount_t o_ModeCount;
static EnumModes_t o_EnumModes;
static ModeCountEx_t o_ModeCountEx;
static EnumModesEx_t o_EnumModesEx;
static CreateDev_t o_CreateDevice;
static CreateDevEx_t o_CreateDeviceEx;
static Reset_t o_Reset;
static ResetEx_t o_ResetEx;
static HWND game_wnd;

static void put_ptr(void **slot, void *v) {
    DWORD old;
    VirtualProtect(slot, sizeof v, PAGE_EXECUTE_READWRITE, &old);
    *slot = v;
    VirtualProtect(slot, sizeof v, old, &old);
}

// ---------------------------------------------------------------- 1360x768 in the mode list
static int has_mode(IDirect3D9Ex *d, UINT ad, D3DFORMAT f, UINT n, UINT *refresh) {
    int found = 0; *refresh = 60;
    for (UINT i = 0; i < n; i++) {
        D3DDISPLAYMODE m;
        if (o_EnumModes(d, ad, f, i, &m) != D3D_OK) continue;
        if (m.Width == GAME_W && m.Height == GAME_H) found = 1;
        if (m.RefreshRate == 60) *refresh = 60;
    }
    return found;
}

static UINT WINAPI h_ModeCount(IDirect3D9Ex *d, UINT ad, D3DFORMAT f) {
    UINT n = o_ModeCount(d, ad, f), r;
    if (n && !has_mode(d, ad, f, n, &r)) {
        static int said;
        if (!said++) hlog("video: o monitor nao tem %dx%d; o modo foi acrescentado", GAME_W, GAME_H);
        n++;
    }
    return n;
}

static HRESULT WINAPI h_EnumModes(IDirect3D9Ex *d, UINT ad, D3DFORMAT f, UINT i, D3DDISPLAYMODE *m) {
    UINT n = o_ModeCount(d, ad, f), r;
    if (n && i == n && !has_mode(d, ad, f, n, &r)) {
        m->Width = GAME_W; m->Height = GAME_H; m->RefreshRate = r; m->Format = f;
        return D3D_OK;
    }
    return o_EnumModes(d, ad, f, i, m);
}

static int has_mode_ex(IDirect3D9Ex *d, UINT ad, const D3DDISPLAYMODEFILTER *flt, UINT n) {
    for (UINT i = 0; i < n; i++) {
        D3DDISPLAYMODEEX m = { sizeof m };
        if (o_EnumModesEx(d, ad, flt, i, &m) == D3D_OK && m.Width == GAME_W && m.Height == GAME_H) return 1;
    }
    return 0;
}

static UINT WINAPI h_ModeCountEx(IDirect3D9Ex *d, UINT ad, const D3DDISPLAYMODEFILTER *flt) {
    UINT n = o_ModeCountEx(d, ad, flt);
    if (n && !has_mode_ex(d, ad, flt, n)) n++;
    return n;
}

static HRESULT WINAPI h_EnumModesEx(IDirect3D9Ex *d, UINT ad, const D3DDISPLAYMODEFILTER *flt, UINT i,
                                    D3DDISPLAYMODEEX *m) {
    UINT n = o_ModeCountEx(d, ad, flt);
    if (n && i == n && !has_mode_ex(d, ad, flt, n)) {
        m->Width = GAME_W; m->Height = GAME_H; m->RefreshRate = 60;
        m->Format = flt ? flt->Format : D3DFMT_X8R8G8B8;
        m->ScanLineOrdering = D3DSCANLINEORDERING_PROGRESSIVE;
        return D3D_OK;
    }
    return o_EnumModesEx(d, ad, flt, i, m);
}

// ---------------------------------------------------------------- windowed device, borderless window
static void to_windowed(D3DPRESENT_PARAMETERS *pp, HWND focus) {
    if (!pp) return;
    hlog("video: dispositivo %ux%u %s %uHz swap=%d", pp->BackBufferWidth, pp->BackBufferHeight,
         pp->Windowed ? "janela" : "tela cheia", pp->FullScreen_RefreshRateInHz, (int)pp->SwapEffect);
    if (!pp->Windowed) {
        static int said;
        if (!said++) hlog("video: tela cheia sem trocar a resolucao do monitor (%ux%u esticado)",
                          pp->BackBufferWidth, pp->BackBufferHeight);
    }
    pp->Windowed = TRUE;
    pp->FullScreen_RefreshRateInHz = 0;
    if (pp->SwapEffect == D3DSWAPEFFECT_FLIPEX || pp->SwapEffect == D3DSWAPEFFECT_OVERLAY)
        pp->SwapEffect = D3DSWAPEFFECT_DISCARD;   // DISCARD stretches the picture to the window
    if (pp->hDeviceWindow) game_wnd = pp->hDeviceWindow;
    else if (focus) game_wnd = focus;
}

static void cover_monitor(void) {
    if (!game_wnd) return;
    MONITORINFO mi = { sizeof mi };
    if (!GetMonitorInfoA(MonitorFromWindow(game_wnd, MONITOR_DEFAULTTOPRIMARY), &mi)) return;
    SetWindowLongA(game_wnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowLongA(game_wnd, GWL_EXSTYLE, 0);
    SetWindowPos(game_wnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top,
                 mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

static HRESULT WINAPI h_Reset(IDirect3DDevice9 *dev, D3DPRESENT_PARAMETERS *pp) {
    to_windowed(pp, NULL);
    HRESULT r = o_Reset(dev, pp);
    if (SUCCEEDED(r)) cover_monitor();
    return r;
}

static HRESULT WINAPI h_ResetEx(IDirect3DDevice9Ex *dev, D3DPRESENT_PARAMETERS *pp, D3DDISPLAYMODEEX *fm) {
    to_windowed(pp, NULL);
    HRESULT r = o_ResetEx(dev, pp, NULL);
    if (SUCCEEDED(r)) cover_monitor();
    return r;
}

static void hook_device(IDirect3DDevice9 *dev, int ex) {
    void **vt = *(void ***)dev;
    if (!o_Reset) { o_Reset = (Reset_t)vt[16]; }
    if (vt[16] != (void *)h_Reset) put_ptr(&vt[16], (void *)h_Reset);
    if (ex) {
        if (!o_ResetEx) o_ResetEx = (ResetEx_t)vt[132];
        if (vt[132] != (void *)h_ResetEx) put_ptr(&vt[132], (void *)h_ResetEx);
    }
}

static HRESULT WINAPI h_CreateDevice(IDirect3D9Ex *d, UINT ad, D3DDEVTYPE t, HWND focus, DWORD fl,
                                     D3DPRESENT_PARAMETERS *pp, IDirect3DDevice9 **out) {
    to_windowed(pp, focus);
    HRESULT r = o_CreateDevice(d, ad, t, focus, fl, pp, out);
    if (SUCCEEDED(r) && out && *out) { hook_device(*out, 0); cover_monitor(); }
    else hlog("video: CreateDevice falhou (0x%08lx)", (unsigned long)r);
    return r;
}

static HRESULT WINAPI h_CreateDeviceEx(IDirect3D9Ex *d, UINT ad, D3DDEVTYPE t, HWND focus, DWORD fl,
                                       D3DPRESENT_PARAMETERS *pp, D3DDISPLAYMODEEX *fm, IDirect3DDevice9Ex **out) {
    to_windowed(pp, focus);
    HRESULT r = o_CreateDeviceEx(d, ad, t, focus, fl, pp, NULL, out);   // windowed: no full-screen mode
    if (SUCCEEDED(r) && out && *out) { hook_device((IDirect3DDevice9 *)*out, 1); cover_monitor(); }
    else hlog("video: CreateDeviceEx falhou (0x%08lx)", (unsigned long)r);
    return r;
}

static HRESULT WINAPI h_Direct3DCreate9Ex(UINT sdk, IDirect3D9Ex **out) {
    HRESULT r = o_Direct3DCreate9Ex(sdk, out);
    if (FAILED(r) || !out || !*out) return r;
    void **vt = *(void ***)*out;
    if (vt[6] != (void *)h_ModeCount) {
        o_ModeCount = (ModeCount_t)vt[6];       put_ptr(&vt[6], (void *)h_ModeCount);
        o_EnumModes = (EnumModes_t)vt[7];       put_ptr(&vt[7], (void *)h_EnumModes);
        o_CreateDevice = (CreateDev_t)vt[16];   put_ptr(&vt[16], (void *)h_CreateDevice);
        o_ModeCountEx = (ModeCountEx_t)vt[17];  put_ptr(&vt[17], (void *)h_ModeCountEx);
        o_EnumModesEx = (EnumModesEx_t)vt[18];  put_ptr(&vt[18], (void *)h_EnumModesEx);
        o_CreateDeviceEx = (CreateDevEx_t)vt[20]; put_ptr(&vt[20], (void *)h_CreateDeviceEx);
    }
    return r;
}

static int running_on_wine(void) {
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    return nt && GetProcAddress(nt, "wine_get_version");
}

void video_hooks(HMODULE exe) {
    char b[16];
    GetPrivateProfileStringA("Video", "Borderless", "auto", b, sizeof b, g_ini);
    int v = (b[0] >= '0' && b[0] <= '9') ? atoi(b) : (running_on_wine() ? 0 : 1);   // auto
    if (!v) return;
    if (iat_hook(exe, "d3d9.dll", "Direct3DCreate9Ex", (void *)h_Direct3DCreate9Ex, (void **)&o_Direct3DCreate9Ex))
        hlog("video: modo 1360x768 garantido e tela cheia em janela sem borda");
    else
        hlog("video: Direct3DCreate9Ex nao encontrado; tela cheia exclusiva");
}
