// Full screen on a PC monitor (Windows).
//
// The game is made for the cabinet's 1360x768 screen: its DXUT start-up looks for that display mode
// and asks Direct3D for exclusive full screen in it. Most PC monitors don't list 1360x768, so on
// Windows the game stops with "Could not find any compatible Direct3D devices".
//
// The game draws with Direct3D 10 (DXGI swap chain); DXUT can also look at Direct3D 9. With
// On Windows the loader always adds 1360x768 to the display modes Direct3D 9 and DXGI report, so DXUT
// finds its mode (#1). Then, by [Video] Borderless:
//   * auto (default) / 1: the device is created windowed, in a borderless window that covers the
//     monitor. Direct3D stretches the 1360x768 picture to it, Alt+Tab is instant, and the card and
//     pause windows can show on top of the game.
//   * 0: exclusive full screen, as the game asks; the graphics card scales the picture. The card and
//     pause windows can't show over it (black screen until the window is answered, #18), so it is
//     only for players who don't use them. If exclusive full screen fails, the borderless window is used.
// 1.0.14 made exclusive full screen the default after a report of a pixelated picture with 1.0.10.
// That picture came from 1.0.10 not being DPI aware (Windows scaled the window a second time), fixed
// in 1.0.12; exclusive full screen hid the card window (#18), so 1.0.16 went back to borderless.
// Under Wine (auto) nothing is changed: Wine and gamescope handle the mode by themselves.
#define COBJMACROS
#include "hook.h"
#include <d3d9.h>
#include <dxgi.h>
#include <d3d10.h>

int iat_hook_quiet(HMODULE mod, const char *dll, const char *func, void *repl, void **orig);  // hook.c

#define GAME_W 1360
#define GAME_H 768

static UINT g_render_w = GAME_W;
static UINT g_render_h = GAME_H;
static int  g_custom_res = 0;
static int  g_video_log = 0;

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
static int g_borderless;          // 1 = windowed device in a borderless window (see the top)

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
    if (!pp || !g_borderless) return;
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

// [Video] KeepAspect (default 1): on a monitor that isn't 16:9 (21:9, 32:9, 16:10...) the window is
// the largest 16:9 rectangle in the middle of the monitor and a black window fills the rest, instead
// of the picture stretched to the whole monitor (#33). The windows are never "always on top": the
// game asked for that and Alt+Tab couldn't get past it (#33).
static int g_keep_aspect = 1;
static HWND g_backdrop;
static void game_rect(HMONITOR mon, RECT *r) {
    MONITORINFO mi = { sizeof mi };
    if (!GetMonitorInfoA(mon, &mi)) { SetRect(r, 0, 0, GAME_W, GAME_H); return; }
    *r = mi.rcMonitor;
    int mw = r->right - r->left, mh = r->bottom - r->top;
    if (!g_keep_aspect || mw <= 0 || mh <= 0) return;
    double a = (double)mw / mh, g = (double)g_render_w / g_render_h;
    if (a > g * 1.02) {                      // wider: bars left and right
        int w = (int)(mh * g + 0.5);
        r->left += (mw - w) / 2; r->right = r->left + w;
    } else if (a < g / 1.02) {               // taller: bars top and bottom
        int h = (int)(mw / g + 0.5);
        r->top += (mh - h) / 2; r->bottom = r->top + h;
    }
}
static LRESULT CALLBACK backdrop_proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (m == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (m == WM_LBUTTONDOWN && game_wnd) SetForegroundWindow(game_wnd);
    return DefWindowProcA(w, m, wp, lp);
}
static DWORD WINAPI backdrop_thread(LPVOID p) {
    (void)p;
    WNDCLASSA wc = { 0 };
    wc.lpfnWndProc = backdrop_proc; wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = CreateSolidBrush(RGB(0, 0, 0)); wc.lpszClassName = "ArcadeGDXBackdrop";
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    RegisterClassA(&wc);
    g_backdrop = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, wc.lpszClassName, "", WS_POPUP,
                                 0, 0, 1, 1, NULL, NULL, wc.hInstance, NULL);
    for (;;) {
        MSG msg;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        HWND gw = game_wnd;
        int want = 0;
        RECT gr, mr;
        if (gw && g_borderless && IsWindowVisible(gw) && !IsIconic(gw) && GetForegroundWindow() == gw) {
            MONITORINFO mi = { sizeof mi };
            game_rect(MonitorFromWindow(gw, MONITOR_DEFAULTTOPRIMARY), &gr);
            if (GetMonitorInfoA(MonitorFromWindow(gw, MONITOR_DEFAULTTOPRIMARY), &mi)) {
                mr = mi.rcMonitor;
                want = !EqualRect(&gr, &mr);
            }
        }
        if (want) {
            SetWindowPos(g_backdrop, gw, mr.left, mr.top, mr.right - mr.left, mr.bottom - mr.top,
                         SWP_NOACTIVATE | (IsWindowVisible(g_backdrop) ? 0 : SWP_SHOWWINDOW));
        } else if (IsWindowVisible(g_backdrop)) {
            ShowWindow(g_backdrop, SW_HIDE);
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 250, QS_ALLINPUT);
    }
    return 0;
}

static void cover_monitor(void) {
    if (!game_wnd || !g_borderless) return;
    RECT r;
    game_rect(MonitorFromWindow(game_wnd, MONITOR_DEFAULTTOPRIMARY), &r);
    SetWindowLongA(game_wnd, GWL_STYLE, WS_POPUP | WS_VISIBLE);
    SetWindowLongA(game_wnd, GWL_EXSTYLE, 0);
    SetWindowPos(game_wnd, HWND_NOTOPMOST, r.left, r.top, r.right - r.left, r.bottom - r.top,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    static int started;
    if (g_keep_aspect && !started++) CloseHandle(CreateThread(NULL, 0, backdrop_thread, NULL, 0, NULL));
}

static HRESULT WINAPI h_Reset(IDirect3DDevice9 *dev, D3DPRESENT_PARAMETERS *pp) {
    to_windowed(pp, NULL);
    HRESULT r = o_Reset(dev, pp);
    if (SUCCEEDED(r)) cover_monitor();
    return r;
}

static HRESULT WINAPI h_ResetEx(IDirect3DDevice9Ex *dev, D3DPRESENT_PARAMETERS *pp, D3DDISPLAYMODEEX *fm) {
    to_windowed(pp, NULL);
    HRESULT r = o_ResetEx(dev, pp, g_borderless ? NULL : fm);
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
    HRESULT r = o_CreateDeviceEx(d, ad, t, focus, fl, pp, g_borderless ? NULL : fm, out);   // windowed: no full-screen mode
    if (SUCCEEDED(r) && out && *out) { hook_device((IDirect3DDevice9 *)*out, 1); cover_monitor(); }
    else hlog("video: CreateDeviceEx falhou (0x%08lx)", (unsigned long)r);
    return r;
}


// ---------------------------------------------------------------- D3D10 internal resolution scaling
typedef struct {
    void *res;          // ID3D10Texture2D* / ID3D10Resource*
    UINT  orig_w, orig_h;
    UINT  new_w,  new_h;
} scaled_tex_t;

#define MAX_SCALED_TEX 512
static scaled_tex_t g_scaled[MAX_SCALED_TEX];
static int g_nscaled;
static CRITICAL_SECTION g_res_cs;
static int g_res_cs_init;

static void res_lock_init(void) {
    if (!g_res_cs_init) { InitializeCriticalSection(&g_res_cs); g_res_cs_init = 1; }
}

static void scaled_register(void *res, UINT ow, UINT oh, UINT nw, UINT nh) {
    if (!res) return;
    EnterCriticalSection(&g_res_cs);
    for (int i = 0; i < g_nscaled; i++) {
        if (g_scaled[i].res == res) {
            g_scaled[i].orig_w = ow; g_scaled[i].orig_h = oh;
            g_scaled[i].new_w  = nw; g_scaled[i].new_h  = nh;
            LeaveCriticalSection(&g_res_cs);
            return;
        }
    }
    if (g_nscaled < MAX_SCALED_TEX)
        g_scaled[g_nscaled++] = (scaled_tex_t){ res, ow, oh, nw, nh };
    LeaveCriticalSection(&g_res_cs);
}

static void scaled_unregister(void *res) {
    if (!res) return;
    EnterCriticalSection(&g_res_cs);
    for (int i = 0; i < g_nscaled; i++) {
        if (g_scaled[i].res == res) {
            g_scaled[i] = g_scaled[--g_nscaled];
            break;
        }
    }
    LeaveCriticalSection(&g_res_cs);
}

static int scaled_find(void *res, scaled_tex_t *out) {
    if (!res) return 0;
    EnterCriticalSection(&g_res_cs);
    for (int i = 0; i < g_nscaled; i++) {
        if (g_scaled[i].res == res) {
            if (out) *out = g_scaled[i];
            LeaveCriticalSection(&g_res_cs);
            return 1;
        }
    }
    LeaveCriticalSection(&g_res_cs);
    return 0;
}

static UINT scale_x(UINT v, UINT ow, UINT nw) {
    return ow ? (UINT)(((uint64_t)v * nw + ow / 2) / ow) : v;
}
static UINT scale_y(UINT v, UINT oh, UINT nh) {
    return oh ? (UINT)(((uint64_t)v * nh + oh / 2) / oh) : v;
}
static INT scale_ix(INT v, UINT ow, UINT nw) {
    return ow ? (INT)(((int64_t)v * (int64_t)nw) / (int64_t)ow) : v;
}
static INT scale_iy(INT v, UINT oh, UINT nh) {
    return oh ? (INT)(((int64_t)v * (int64_t)nh) / (int64_t)oh) : v;
}

static int g_rt_scaled = 0;
static UINT g_rt_ow = GAME_W, g_rt_oh = GAME_H;
static UINT g_rt_nw = GAME_W, g_rt_nh = GAME_H;
static D3D10_VIEWPORT g_raw_vps[16];
static UINT g_num_raw_vps = 0;
static D3D10_RECT g_raw_rects[16];
static UINT g_num_raw_rects = 0;

static const GUID k_IID_ID3D10Texture2D = {
    0x9b7e4c04, 0x342c, 0x4106, { 0xa1, 0x9f, 0x4f, 0x27, 0x04, 0xf6, 0x89, 0xf0 }
};

static int should_scale_rt(const D3D10_TEXTURE2D_DESC *d) {
    if (d->MiscFlags & D3D10_RESOURCE_MISC_TEXTURECUBE) return 0;
    if (!(d->BindFlags & (D3D10_BIND_RENDER_TARGET | D3D10_BIND_DEPTH_STENCIL))) return 0;
    UINT w = d->Width, h = d->Height;
    if ((w == 1360 && h == 768) || (w == 680 && h == 384) ||
        (w == 340  && h == 192) || (w == 170 && h == 96)) return 1;
    if ((w == 1280 && h == 720) || (w == 640 && h == 360)) return 1;
    return 0;
}

typedef HRESULT (STDMETHODCALLTYPE *CreateTex2D_t)(ID3D10Device *, const D3D10_TEXTURE2D_DESC *,
                                                   const D3D10_SUBRESOURCE_DATA *, ID3D10Texture2D **);
typedef void (STDMETHODCALLTYPE *OMSetRT_t)(ID3D10Device *, UINT, ID3D10RenderTargetView *const *,
                                            ID3D10DepthStencilView *);
typedef void (STDMETHODCALLTYPE *RSSetVP_t)(ID3D10Device *, UINT, const D3D10_VIEWPORT *);
typedef void (STDMETHODCALLTYPE *RSGetVP_t)(ID3D10Device *, UINT *, D3D10_VIEWPORT *);
typedef void (STDMETHODCALLTYPE *RSSetScissor_t)(ID3D10Device *, UINT, const D3D10_RECT *);
typedef void (STDMETHODCALLTYPE *RSGetScissor_t)(ID3D10Device *, UINT *, D3D10_RECT *);
typedef void (STDMETHODCALLTYPE *CopyRes_t)(ID3D10Device *, ID3D10Resource *, ID3D10Resource *);
typedef void (STDMETHODCALLTYPE *CopySub_t)(ID3D10Device *, ID3D10Resource *, UINT, UINT, UINT, UINT,
                                            ID3D10Resource *, UINT, const D3D10_BOX *);
typedef HRESULT (STDMETHODCALLTYPE *CreatePS_t)(ID3D10Device *, const void *, SIZE_T, ID3D10PixelShader **);
typedef void (STDMETHODCALLTYPE *Tex2DGetDesc_t)(ID3D10Texture2D *, D3D10_TEXTURE2D_DESC *);
typedef HRESULT (STDMETHODCALLTYPE *SCGetDesc_t)(IDXGISwapChain *, DXGI_SWAP_CHAIN_DESC *);

static CreateTex2D_t  o_CreateTexture2D;
static OMSetRT_t      o_OMSetRenderTargets;
static RSSetVP_t      o_RSSetViewports;
static RSGetVP_t      o_RSGetViewports;
static RSSetScissor_t o_RSSetScissorRects;
static RSGetScissor_t o_RSGetScissorRects;
static CopyRes_t      o_CopyResource;
static CopySub_t      o_CopySubresourceRegion;
static CreatePS_t     o_CreatePixelShader;
static Tex2DGetDesc_t o_Tex2DGetDesc;
static SCGetDesc_t    o_SCGetDesc;

static void STDMETHODCALLTYPE h_Tex2DGetDesc(ID3D10Texture2D *tex, D3D10_TEXTURE2D_DESC *desc) {
    o_Tex2DGetDesc(tex, desc);
    if (g_custom_res && desc) {
        scaled_tex_t st;
        if (scaled_find(tex, &st)) {
            desc->Width  = st.orig_w;
            desc->Height = st.orig_h;
        }
    }
}

static void hook_tex2d(ID3D10Texture2D *tex) {
    if (!tex || !g_custom_res) return;
    ID3D10Texture2DVtbl *vt = (ID3D10Texture2DVtbl *)tex->lpVtbl;
    if ((void *)vt->GetDesc == (void *)h_Tex2DGetDesc) return;
    if (!o_Tex2DGetDesc) o_Tex2DGetDesc = (Tex2DGetDesc_t)vt->GetDesc;
    put_ptr((void **)&vt->GetDesc, (void *)h_Tex2DGetDesc);
}

static HRESULT STDMETHODCALLTYPE h_SCGetDesc(IDXGISwapChain *sc, DXGI_SWAP_CHAIN_DESC *desc) {
    HRESULT r = o_SCGetDesc(sc, desc);
    if (SUCCEEDED(r) && g_custom_res && desc) {
        desc->BufferDesc.Width  = GAME_W;
        desc->BufferDesc.Height = GAME_H;
    }
    return r;
}

static HRESULT STDMETHODCALLTYPE h_CreateTexture2D(ID3D10Device *dev, const D3D10_TEXTURE2D_DESC *desc,
                                                   const D3D10_SUBRESOURCE_DATA *init,
                                                   ID3D10Texture2D **out) {
    if (!desc || init) return o_CreateTexture2D(dev, desc, init, out);

    int is_rt = (desc->BindFlags & (D3D10_BIND_RENDER_TARGET | D3D10_BIND_DEPTH_STENCIL)) != 0;
    if (g_custom_res && is_rt && should_scale_rt(desc)) {
        D3D10_TEXTURE2D_DESC mod = *desc;
        mod.Width  = scale_x(desc->Width,  GAME_W, g_render_w);
        mod.Height = scale_y(desc->Height, GAME_H, g_render_h);
        HRESULT r = o_CreateTexture2D(dev, &mod, init, out);
        if (SUCCEEDED(r) && out && *out) {
            hook_tex2d(*out);
            scaled_register(*out, desc->Width, desc->Height, mod.Width, mod.Height);
            if (g_video_log)
                hlog("video: RT scaled %ux%u -> %ux%u (fmt=%d bind=0x%x)",
                     desc->Width, desc->Height, mod.Width, mod.Height, (int)desc->Format, desc->BindFlags);
        }
        return r;
    }

    HRESULT r = o_CreateTexture2D(dev, desc, init, out);
    if (SUCCEEDED(r) && out && *out) {
        scaled_unregister(*out);
        if (is_rt && g_video_log)
            hlog("video: RT kept   %ux%u (fmt=%d bind=0x%x)",
                 desc->Width, desc->Height, (int)desc->Format, desc->BindFlags);
    }
    return r;
}

static void apply_viewports(ID3D10Device *dev) {
    if (!g_num_raw_vps) return;
    if (!g_rt_scaled) {
        o_RSSetViewports(dev, g_num_raw_vps, g_raw_vps);
        return;
    }
    D3D10_VIEWPORT mod[16];
    for (UINT i = 0; i < g_num_raw_vps; i++) {
        mod[i] = g_raw_vps[i];
        if (g_raw_vps[i].Width > g_rt_ow || g_raw_vps[i].Height > g_rt_oh) continue;
        mod[i].TopLeftX = scale_ix(g_raw_vps[i].TopLeftX, g_rt_ow, g_rt_nw);
        mod[i].TopLeftY = scale_iy(g_raw_vps[i].TopLeftY, g_rt_oh, g_rt_nh);
        mod[i].Width    = scale_x(g_raw_vps[i].Width,     g_rt_ow, g_rt_nw);
        mod[i].Height   = scale_y(g_raw_vps[i].Height,    g_rt_oh, g_rt_nh);
    }
    o_RSSetViewports(dev, g_num_raw_vps, mod);
}

static void apply_scissors(ID3D10Device *dev) {
    if (!g_num_raw_rects) return;
    if (!g_rt_scaled) {
        o_RSSetScissorRects(dev, g_num_raw_rects, g_raw_rects);
        return;
    }
    D3D10_RECT mod[16];
    for (UINT i = 0; i < g_num_raw_rects; i++) {
        mod[i] = g_raw_rects[i];
        if (g_raw_rects[i].right > (LONG)g_rt_ow || g_raw_rects[i].bottom > (LONG)g_rt_oh) continue;
        mod[i].left   = scale_ix(g_raw_rects[i].left,   g_rt_ow, g_rt_nw);
        mod[i].top    = scale_iy(g_raw_rects[i].top,    g_rt_oh, g_rt_nh);
        mod[i].right  = scale_ix(g_raw_rects[i].right,  g_rt_ow, g_rt_nw);
        mod[i].bottom = scale_iy(g_raw_rects[i].bottom, g_rt_oh, g_rt_nh);
    }
    o_RSSetScissorRects(dev, g_num_raw_rects, mod);
}

static void STDMETHODCALLTYPE h_OMSetRenderTargets(ID3D10Device *dev, UINT n,
                                                   ID3D10RenderTargetView *const *rtvs,
                                                   ID3D10DepthStencilView *dsv) {
    int prev_scaled = g_rt_scaled;
    UINT prev_ow = g_rt_ow, prev_oh = g_rt_oh, prev_nw = g_rt_nw, prev_nh = g_rt_nh;

    if (g_custom_res) {
        ID3D10Resource *res = NULL;
        for (UINT i = 0; i < n && !res; i++) {
            if (rtvs && rtvs[i]) ID3D10RenderTargetView_GetResource(rtvs[i], &res);
        }
        if (!res && dsv) ID3D10DepthStencilView_GetResource(dsv, &res);

        scaled_tex_t st;
        if (res && scaled_find(res, &st)) {
            g_rt_scaled = 1;
            g_rt_ow = st.orig_w; g_rt_oh = st.orig_h;
            g_rt_nw = st.new_w;  g_rt_nh = st.new_h;
        } else {
            g_rt_scaled = 0;
            g_rt_ow = g_rt_nw = GAME_W;
            g_rt_oh = g_rt_nh = GAME_H;
        }
        if (res) ID3D10Resource_Release(res);
    }
    o_OMSetRenderTargets(dev, n, rtvs, dsv);

    if (g_custom_res && (g_rt_scaled != prev_scaled || g_rt_ow != prev_ow || g_rt_oh != prev_oh ||
                         g_rt_nw != prev_nw || g_rt_nh != prev_nh)) {
        apply_viewports(dev);
        apply_scissors(dev);
    }
}

static void STDMETHODCALLTYPE h_RSSetViewports(ID3D10Device *dev, UINT n, const D3D10_VIEWPORT *vps) {
    if (!g_custom_res) { o_RSSetViewports(dev, n, vps); return; }
    if (!n || !vps || n > 16) {
        g_num_raw_vps = 0;
        o_RSSetViewports(dev, n, vps);
        return;
    }
    g_num_raw_vps = n;
    memcpy(g_raw_vps, vps, n * sizeof(D3D10_VIEWPORT));
    apply_viewports(dev);
}

static void STDMETHODCALLTYPE h_RSGetViewports(ID3D10Device *dev, UINT *n, D3D10_VIEWPORT *vps) {
    if (!g_custom_res || !n || !g_num_raw_vps) { o_RSGetViewports(dev, n, vps); return; }
    if (!vps) { *n = g_num_raw_vps; return; }
    UINT k = *n < g_num_raw_vps ? *n : g_num_raw_vps;
    memcpy(vps, g_raw_vps, k * sizeof(D3D10_VIEWPORT));
    if (*n > k) memset(vps + k, 0, (*n - k) * sizeof(D3D10_VIEWPORT));
    *n = k;
}

static void STDMETHODCALLTYPE h_RSSetScissorRects(ID3D10Device *dev, UINT n, const D3D10_RECT *rects) {
    if (!g_custom_res) { o_RSSetScissorRects(dev, n, rects); return; }
    if (!n || !rects || n > 16) {
        g_num_raw_rects = 0;
        o_RSSetScissorRects(dev, n, rects);
        return;
    }
    g_num_raw_rects = n;
    memcpy(g_raw_rects, rects, n * sizeof(D3D10_RECT));
    apply_scissors(dev);
}

static void STDMETHODCALLTYPE h_RSGetScissorRects(ID3D10Device *dev, UINT *n, D3D10_RECT *rects) {
    if (!g_custom_res || !n || !g_num_raw_rects) { o_RSGetScissorRects(dev, n, rects); return; }
    if (!rects) { *n = g_num_raw_rects; return; }
    UINT k = *n < g_num_raw_rects ? *n : g_num_raw_rects;
    memcpy(rects, g_raw_rects, k * sizeof(D3D10_RECT));
    if (*n > k) memset(rects + k, 0, (*n - k) * sizeof(D3D10_RECT));
    *n = k;
}

static void STDMETHODCALLTYPE h_CopyResource(ID3D10Device *dev, ID3D10Resource *dst, ID3D10Resource *src) {
    if (g_custom_res && g_video_log) {
        int hd = scaled_find(dst, NULL), hs = scaled_find(src, NULL);
        if (hd != hs) hlog("video: AVISO CopyResource mismatch dst_scaled=%d src_scaled=%d", hd, hs);
    }
    o_CopyResource(dev, dst, src);
}

static void STDMETHODCALLTYPE h_CopySubresourceRegion(ID3D10Device *dev, ID3D10Resource *dst, UINT dstSub,
                                                      UINT dstX, UINT dstY, UINT dstZ,
                                                      ID3D10Resource *src, UINT srcSub,
                                                      const D3D10_BOX *box) {
    if (g_custom_res) {
        scaled_tex_t sd, ss;
        int hd = scaled_find(dst, &sd), hs = scaled_find(src, &ss);
        if (hd && hs) {
            D3D10_BOX mb;
            if (box) {
                mb = *box;
                mb.left   = scale_x(box->left,   ss.orig_w, ss.new_w);
                mb.right  = scale_x(box->right,  ss.orig_w, ss.new_w);
                mb.top    = scale_y(box->top,    ss.orig_h, ss.new_h);
                mb.bottom = scale_y(box->bottom, ss.orig_h, ss.new_h);
            }
            o_CopySubresourceRegion(dev, dst, dstSub,
                                    scale_x(dstX, sd.orig_w, sd.new_w),
                                    scale_y(dstY, sd.orig_h, sd.new_h),
                                    dstZ, src, srcSub, box ? &mb : NULL);
            return;
        }
        if (g_video_log && hd != hs)
            hlog("video: AVISO CopySubresourceRegion mismatch dst_scaled=%d src_scaled=%d", hd, hs);
    }
    o_CopySubresourceRegion(dev, dst, dstSub, dstX, dstY, dstZ, src, srcSub, box);
}

// Pixel shaders that sample screen-space render targets (e.g. UI alpha masks like g_maskTexture)
// hardcode SV_Position.xy * float2(1/1360, 1/768) in DXBC. Patch those screen-size literals to
// match the scaled render resolution and recompute the DXBC container checksum.
static int dxbc_uses_svpos(const void *p, SIZE_T len) {
    if (!p || len < 36) return 0;
    const uint8_t *b = (const uint8_t *)p;
    if (b[0] != 'D' || b[1] != 'X' || b[2] != 'B' || b[3] != 'C') return 0;
    uint32_t nchunks = 0;
    memcpy(&nchunks, b + 28, 4);
    if (nchunks > 32 || 32 + (SIZE_T)nchunks * 4 > len) return 0;
    for (uint32_t i = 0; i < nchunks; i++) {
        uint32_t off = 0;
        memcpy(&off, b + 32 + i * 4, 4);
        if ((SIZE_T)off + 16 > len) continue;
        if (b[off] == 'I' && b[off+1] == 'S' && b[off+2] == 'G' && (b[off+3] == 'N' || b[off+3] == '1')) {
            uint32_t csz = 0, cnt = 0;
            memcpy(&csz, b + off + 4, 4);
            if ((SIZE_T)off + 8 + csz > len || csz < 8) continue;
            memcpy(&cnt, b + off + 8, 4);
            uint32_t stride = (b[off+3] == '1') ? 32 : 24;
            uint32_t sv_off = (b[off+3] == '1') ? 12 : 8;
            uint32_t rw_off = (b[off+3] == '1') ? 25 : 21;
            for (uint32_t k = 0; k < cnt && 8 + (k + 1) * stride <= csz; k++) {
                uint32_t sv = 0;
                memcpy(&sv, b + off + 8 + 8 + k * stride + sv_off, 4);
                uint8_t rw = b[off + 8 + 8 + k * stride + rw_off];
                if (sv == 1 && rw != 0) return 1;
            }
        }
    }
    return 0;
}

static uint32_t dxbc_rol32(uint32_t x, unsigned n) {
    return (x << n) | (x >> (32u - n));
}

static void dxbc_md5_block(uint32_t st[4], const uint8_t blk[64]) {
    static const uint32_t k[64] = {
        0xd76aa478u,0xe8c7b756u,0x242070dbu,0xc1bdceeeu,0xf57c0fafu,0x4787c62au,0xa8304613u,0xfd469501u,
        0x698098d8u,0x8b44f7afu,0xffff5bb1u,0x895cd7beu,0x6b901122u,0xfd987193u,0xa679438eu,0x49b40821u,
        0xf61e2562u,0xc040b340u,0x265e5a51u,0xe9b6c7aau,0xd62f105du,0x02441453u,0xd8a1e681u,0xe7d3fbc8u,
        0x21e1cde6u,0xc33707d6u,0xf4d50d87u,0x455a14edu,0xa9e3e905u,0xfcefa3f8u,0x676f02d9u,0x8d2a4c8au,
        0xfffa3942u,0x8771f681u,0x6d9d6122u,0xfde5380cu,0xa4beea44u,0x4bdecfa9u,0xf6bb4b60u,0xbebfbc70u,
        0x289b7ec6u,0xeaa127fau,0xd4ef3085u,0x04881d05u,0xd9d4d039u,0xe6db99e5u,0x1fa27cf8u,0xc4ac5665u,
        0xf4292244u,0x432aff97u,0xab9423a7u,0xfc93a039u,0x655b59c3u,0x8f0ccc92u,0xffeff47du,0x85845dd1u,
        0x6fa87e4fu,0xfe2ce6e0u,0xa3014314u,0x4e0811a1u,0xf7537e82u,0xbd3af235u,0x2ad7d2bbu,0xeb86d391u
    };
    static const uint8_t s[64] = {
        7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
        5, 9,14,20,5, 9,14,20,5, 9,14,20,5, 9,14,20,
        4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
        6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
    };
    uint32_t m[16];
    memcpy(m, blk, 64);
    uint32_t a = st[0], b = st[1], c = st[2], d = st[3];
    for (unsigned i = 0; i < 64; i++) {
        uint32_t f, g;
        if (i < 16)      { f = (b & c) | ((~b) & d); g = i; }
        else if (i < 32) { f = (d & b) | ((~d) & c); g = (5u * i + 1u) & 15u; }
        else if (i < 48) { f = b ^ c ^ d;            g = (3u * i + 5u) & 15u; }
        else             { f = c ^ (b | (~d));       g = (7u * i) & 15u; }
        uint32_t t = d;
        d = c; c = b;
        b = b + dxbc_rol32(a + f + k[i] + m[g], s[i]);
        a = t;
    }
    st[0] += a; st[1] += b; st[2] += c; st[3] += d;
}

static void dxbc_compute_checksum(const uint8_t *blob, size_t len, uint8_t out[16]) {
    uint32_t st[4] = { 0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u };
    const uint8_t *msg = blob + 20;
    uint32_t n = (uint32_t)(len - 20);
    uint32_t off = 0;
    while (off + 64u <= n) {
        dxbc_md5_block(st, msg + off);
        off += 64u;
    }
    uint32_t rem = n - off;
    uint32_t bits = n * 8u;
    uint32_t tail = (n << 1) | 1u;
    uint8_t blk[64];
    if (rem >= 56u) {
        memset(blk, 0, 64);
        memcpy(blk, msg + off, rem);
        blk[rem] = 0x80;
        dxbc_md5_block(st, blk);
        memset(blk, 0, 64);
        memcpy(blk, &bits, 4);
        memcpy(blk + 60, &tail, 4);
        dxbc_md5_block(st, blk);
    } else {
        memset(blk, 0, 64);
        memcpy(blk, &bits, 4);
        if (rem) memcpy(blk + 4, msg + off, rem);
        blk[4 + rem] = 0x80;
        memcpy(blk + 60, &tail, 4);
        dxbc_md5_block(st, blk);
    }
    memcpy(out, st, 16);
}

static int flt_near(float a, float b) {
    float d = a - b;
    if (d < 0.0f) d = -d;
    float ab = b < 0.0f ? -b : b;
    return d <= ab * 1e-5f;
}

static int patch_float_pair(uint32_t *wx, uint32_t *wy) {
    static const UINT pairs[][2] = {
        { 1360, 768 }, { 680, 384 }, { 340, 192 }, { 170, 96 }
    };
    float fx, fy;
    memcpy(&fx, wx, 4);
    memcpy(&fy, wy, 4);
    float sx = fx < 0.0f ? -1.0f : 1.0f, ax = fx < 0.0f ? -fx : fx;
    float sy = fy < 0.0f ? -1.0f : 1.0f, ay = fy < 0.0f ? -fy : fy;
    for (int i = 0; i < 4; i++) {
        float ow = (float)pairs[i][0], oh = (float)pairs[i][1];
        float nw = (float)scale_x(pairs[i][0], GAME_W, g_render_w);
        float nh = (float)scale_y(pairs[i][1], GAME_H, g_render_h);
        if (flt_near(ax, 1.0f / ow) && flt_near(ay, 1.0f / oh)) {
            float nfx = sx / nw, nfy = sy / nh;
            memcpy(wx, &nfx, 4);
            memcpy(wy, &nfy, 4);
            return 1;
        }
        if (flt_near(ax, ow) && flt_near(ay, oh)) {
            float nfx = sx * nw, nfy = sy * nh;
            memcpy(wx, &nfx, 4);
            memcpy(wy, &nfy, 4);
            return 1;
        }
    }
    return 0;
}

static int patch_ps_dxbc(const void *bc, SIZE_T len, uint8_t **out_buf) {
    *out_buf = NULL;
    if (!bc || len < 36 || !dxbc_uses_svpos(bc, len)) return 0;
    const uint8_t *src = (const uint8_t *)bc;
    if (memcmp(src, "DXBC", 4) != 0) return 0;

    uint8_t check[16];
    dxbc_compute_checksum(src, (size_t)len, check);
    if (memcmp(check, src + 4, 16) != 0) return 0;

    uint32_t nchunks = 0;
    memcpy(&nchunks, src + 28, 4);
    if (nchunks > 32 || 32 + (SIZE_T)nchunks * 4 > len) return 0;

    uint8_t *buf = (uint8_t *)malloc((size_t)len);
    if (!buf) return 0;
    memcpy(buf, src, (size_t)len);

    int hits = 0;
    for (uint32_t c = 0; c < nchunks; c++) {
        uint32_t off = 0;
        memcpy(&off, buf + 32 + c * 4, 4);
        if ((SIZE_T)off + 16 > len) continue;
        if (memcmp(buf + off, "SHDR", 4) != 0 && memcmp(buf + off, "SHEX", 4) != 0) continue;
        uint32_t csz = 0;
        memcpy(&csz, buf + off + 4, 4);
        if ((SIZE_T)off + 8 + csz > len || csz < 8) continue;
        uint32_t ndw = csz / 4;
        uint32_t *w = (uint32_t *)(buf + off + 8);
        uint32_t idx = 2;
        int has_rx = 0, has_ry = 0, has_dx = 0, has_dy = 0;
        while (idx < ndw) {
            uint32_t tok = w[idx];
            uint32_t op = tok & 0x7ffu;
            uint32_t ilen = (op == 0x6cu) ? (idx + 1 < ndw ? w[idx + 1] : 1u) : ((tok >> 24) & 0x7fu);
            if (ilen == 0 || idx + ilen > ndw) break;
            if (op != 0x6cu && !(op >= 0x58u && op <= 0x6bu)) {
                for (uint32_t j = idx + 1; j < idx + ilen; j++) {
                    if (w[j] == 0x00004002u && j + 4 < idx + ilen) {
                        if (patch_float_pair(&w[j + 1], &w[j + 2])) hits++;
                        if (patch_float_pair(&w[j + 3], &w[j + 4])) hits++;
                        j += 4;
                    } else if (w[j] == 0x00004001u && j + 1 < idx + ilen) {
                        float fv; memcpy(&fv, &w[j + 1], 4);
                        float af = fv < 0.0f ? -fv : fv;
                        if (flt_near(af, 1.0f / (float)GAME_W)) has_rx = 1;
                        if (flt_near(af, 1.0f / (float)GAME_H)) has_ry = 1;
                        if (flt_near(af, (float)GAME_W)) has_dx = 1;
                        if (flt_near(af, (float)GAME_H)) has_dy = 1;
                        j += 1;
                    }
                }
            }
            idx += ilen;
        }
        if ((has_rx && has_ry) || (has_dx && has_dy)) {
            idx = 2;
            while (idx < ndw) {
                uint32_t tok = w[idx];
                uint32_t op = tok & 0x7ffu;
                uint32_t ilen = (op == 0x6cu) ? (idx + 1 < ndw ? w[idx + 1] : 1u) : ((tok >> 24) & 0x7fu);
                if (ilen == 0 || idx + ilen > ndw) break;
                if (op != 0x6cu && !(op >= 0x58u && op <= 0x6bu)) {
                    for (uint32_t j = idx + 1; j < idx + ilen; j++) {
                        if (w[j] == 0x00004002u && j + 4 < idx + ilen) {
                            j += 4;
                        } else if (w[j] == 0x00004001u && j + 1 < idx + ilen) {
                            float fv; memcpy(&fv, &w[j + 1], 4);
                            float sg = fv < 0.0f ? -1.0f : 1.0f, af = fv < 0.0f ? -fv : fv;
                            if (has_rx && has_ry && flt_near(af, 1.0f / (float)GAME_W)) {
                                float nf = sg / (float)g_render_w; memcpy(&w[j + 1], &nf, 4); hits++;
                            } else if (has_rx && has_ry && flt_near(af, 1.0f / (float)GAME_H)) {
                                float nf = sg / (float)g_render_h; memcpy(&w[j + 1], &nf, 4); hits++;
                            } else if (has_dx && has_dy && flt_near(af, (float)GAME_W)) {
                                float nf = sg * (float)g_render_w; memcpy(&w[j + 1], &nf, 4); hits++;
                            } else if (has_dx && has_dy && flt_near(af, (float)GAME_H)) {
                                float nf = sg * (float)g_render_h; memcpy(&w[j + 1], &nf, 4); hits++;
                            }
                            j += 1;
                        }
                    }
                }
                idx += ilen;
            }
        }
    }

    if (hits > 0) {
        uint8_t digest[16];
        dxbc_compute_checksum(buf, (size_t)len, digest);
        memcpy(buf + 4, digest, 16);
        *out_buf = buf;
        return hits;
    }
    free(buf);
    return 0;
}

static HRESULT STDMETHODCALLTYPE h_CreatePixelShader(ID3D10Device *dev, const void *bc, SIZE_T len,
                                                     ID3D10PixelShader **out) {
    if (g_custom_res) {
        uint8_t *patched = NULL;
        int hits = patch_ps_dxbc(bc, len, &patched);
        if (hits > 0 && patched) {
            HRESULT r = o_CreatePixelShader(dev, patched, len, out);
            free(patched);
            if (SUCCEEDED(r)) {
                if (g_video_log) {
                    static UINT patched_cnt;
                    hlog("video: PS patched (%uB, hits=%d, total=%u)", (unsigned)len, hits, ++patched_cnt);
                }
                return r;
            }
        }
    }
    return o_CreatePixelShader(dev, bc, len, out);
}

static void hook_d3d10_device(void *dev) {
    if (!dev || !g_custom_res) return;
    ID3D10Device *d = (ID3D10Device *)dev;
    ID3D10DeviceVtbl *vt = (ID3D10DeviceVtbl *)d->lpVtbl;
    if ((void *)vt->CreateTexture2D == (void *)h_CreateTexture2D) return;

    if (!o_CreateTexture2D) {
        o_CreateTexture2D       = (CreateTex2D_t)vt->CreateTexture2D;
        o_OMSetRenderTargets    = (OMSetRT_t)vt->OMSetRenderTargets;
        o_RSSetViewports        = (RSSetVP_t)vt->RSSetViewports;
        o_RSGetViewports        = (RSGetVP_t)vt->RSGetViewports;
        o_RSSetScissorRects     = (RSSetScissor_t)vt->RSSetScissorRects;
        o_RSGetScissorRects     = (RSGetScissor_t)vt->RSGetScissorRects;
        o_CopyResource          = (CopyRes_t)vt->CopyResource;
        o_CopySubresourceRegion = (CopySub_t)vt->CopySubresourceRegion;
        o_CreatePixelShader     = (CreatePS_t)vt->CreatePixelShader;
    }

    put_ptr((void **)&vt->CreateTexture2D,       (void *)h_CreateTexture2D);
    put_ptr((void **)&vt->OMSetRenderTargets,    (void *)h_OMSetRenderTargets);
    put_ptr((void **)&vt->RSSetViewports,        (void *)h_RSSetViewports);
    put_ptr((void **)&vt->RSGetViewports,        (void *)h_RSGetViewports);
    put_ptr((void **)&vt->RSSetScissorRects,     (void *)h_RSSetScissorRects);
    put_ptr((void **)&vt->RSGetScissorRects,     (void *)h_RSGetScissorRects);
    put_ptr((void **)&vt->CopyResource,          (void *)h_CopyResource);
    put_ptr((void **)&vt->CopySubresourceRegion, (void *)h_CopySubresourceRegion);
    put_ptr((void **)&vt->CreatePixelShader,     (void *)h_CreatePixelShader);
    hlog("video: ID3D10Device hooked para renderizacao em %ux%u", g_render_w, g_render_h);
}

// ---------------------------------------------------------------- Direct3D 10 / DXGI
// DXUT loads dxgi.dll and d3d10.dll itself and asks for CreateDXGIFactory / D3D10CreateDevice* with
// GetProcAddress, so the loader wraps what GetProcAddress hands the exe. Vtable slots:
//   IDXGIFactory: 7 EnumAdapters, 10 CreateSwapChain, 12 EnumAdapters1 (IDXGIFactory1)
//   IDXGIAdapter: 7 EnumOutputs      IDXGIOutput: 8 GetDisplayModeList
//   IDXGISwapChain: 10 SetFullscreenState
typedef HRESULT (WINAPI *CreateFactory_t)(REFIID, void **);
typedef HRESULT (WINAPI *EnumAdapters_t)(void *, UINT, void **);
typedef HRESULT (WINAPI *EnumOutputs_t)(void *, UINT, void **);
typedef HRESULT (WINAPI *ModeList_t)(void *, DXGI_FORMAT, UINT, UINT *, DXGI_MODE_DESC *);
typedef HRESULT (WINAPI *CreateSwapChain_t)(void *, IUnknown *, DXGI_SWAP_CHAIN_DESC *, void **);
typedef HRESULT (WINAPI *SetFullscreen_t)(void *, BOOL, void *);
typedef HRESULT (WINAPI *D3D10DevSwap_t)(void *, UINT, HMODULE, UINT, UINT, DXGI_SWAP_CHAIN_DESC *, void **, void **);
typedef HRESULT (WINAPI *D3D10DevSwap1_t)(void *, UINT, HMODULE, UINT, UINT, UINT, DXGI_SWAP_CHAIN_DESC *, void **, void **);

static CreateFactory_t o_CreateDXGIFactory, o_CreateDXGIFactory1;
static EnumAdapters_t o_EnumAdapters, o_EnumAdapters1;
static EnumOutputs_t o_EnumOutputs;
static ModeList_t o_GetDisplayModeList;
static CreateSwapChain_t o_CreateSwapChain;
static SetFullscreen_t o_SetFullscreenState;
static D3D10DevSwap_t o_D3D10CreateDeviceAndSwapChain;
static D3D10DevSwap1_t o_D3D10CreateDeviceAndSwapChain1;

// Builds the list the game sees: what the monitor lists for that format; when it lists none (some
// Windows 11 drivers give no modes for R8G8B8A8_UNORM_SRGB, the format the game asks for first),
// the modes of a plain 8-bit format with the format rewritten, or else the desktop size; plus
// 1360x768 when it's missing. DXUT finds "no compatible devices" when every list is empty (#1).
static int mode_list(void *out, DXGI_FORMAT f, UINT flags, DXGI_MODE_DESC **res) {
    static const DXGI_FORMAT alt[] = { DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM,
                                       DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_B8G8R8A8_UNORM_SRGB };
    int eight = f == DXGI_FORMAT_R8G8B8A8_UNORM || f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ||
                f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    UINT n = 0; DXGI_MODE_DESC *all = NULL; const char *from = "monitor";
    for (int k = -1; k < 4 && !n; k++) {
        DXGI_FORMAT q = k < 0 ? f : alt[k];
        if (k >= 0 && (!eight || q == f)) continue;
        UINT c = 0;
        if (FAILED(o_GetDisplayModeList(out, q, flags, &c, NULL)) || !c) continue;
        all = calloc(c + 2, sizeof *all);
        if (!all) return -1;
        if (FAILED(o_GetDisplayModeList(out, q, flags, &c, all)) || !c) { free(all); all = NULL; continue; }
        for (UINT i = 0; i < c; i++) all[i].Format = f;
        n = c; if (k >= 0) from = "outro formato";
    }
    if (!n && eight) {                              // nothing at all: the desktop size, at 60 Hz
        DXGI_OUTPUT_DESC od; memset(&od, 0, sizeof od);
        typedef HRESULT (WINAPI *GetDesc_t)(void *, DXGI_OUTPUT_DESC *);
        if (SUCCEEDED(((GetDesc_t)(*(void ***)out)[7])(out, &od))) {
            all = calloc(3, sizeof *all);
            if (!all) return -1;
            all[0].Width = od.DesktopCoordinates.right - od.DesktopCoordinates.left;
            all[0].Height = od.DesktopCoordinates.bottom - od.DesktopCoordinates.top;
            all[0].RefreshRate.Numerator = 60; all[0].RefreshRate.Denominator = 1; all[0].Format = f;
            n = 1; from = "area de trabalho";
        }
    }
    if (!n) return -1;
    int has = 0, has_custom = 0, pick = n - 1;
    for (UINT i = 0; i < n; i++) {
        if (all[i].Width == GAME_W && all[i].Height == GAME_H) has = 1;
        if (g_custom_res && all[i].Width == g_render_w && all[i].Height == g_render_h) has_custom = 1;
        if (all[i].RefreshRate.Denominator && all[i].RefreshRate.Numerator / all[i].RefreshRate.Denominator == 60) pick = i;
    }
    if (!has) {
        all[n] = all[pick]; all[n].Width = GAME_W; all[n].Height = GAME_H;
        if (!all[n].RefreshRate.Denominator) { all[n].RefreshRate.Numerator = 60; all[n].RefreshRate.Denominator = 1; }
        n++;
    }
    if (g_custom_res && !has_custom) {
        all[n] = all[pick]; all[n].Width = g_render_w; all[n].Height = g_render_h;
        if (!all[n].RefreshRate.Denominator) { all[n].RefreshRate.Numerator = 60; all[n].RefreshRate.Denominator = 1; }
        n++;
    }
    static int said[128];
    if ((unsigned)f < 128 && !said[f]++)
        hlog("video: modos DXGI do formato %d: %u (%s%s)", (int)f, n, from, has ? "" : ", 1360x768 acrescentado");
    *res = all;
    return (int)n;
}

static HRESULT WINAPI h_GetDisplayModeList(void *out, DXGI_FORMAT f, UINT flags, UINT *num, DXGI_MODE_DESC *d) {
    if (!num) return o_GetDisplayModeList(out, f, flags, num, d);
    DXGI_MODE_DESC *all = NULL;
    int n = mode_list(out, f, flags, &all);
    if (n < 0) return o_GetDisplayModeList(out, f, flags, num, d);
    HRESULT r = S_OK;
    if (d) {
        UINT k = *num < (UINT)n ? *num : (UINT)n;
        memcpy(d, all, k * sizeof *d);
        if (k < (UINT)n) r = DXGI_ERROR_MORE_DATA;
        *num = k;
    } else *num = (UINT)n;
    free(all);
    return r;
}

static void hook_output(void *o) {
    void **vt = *(void ***)o;
    if (vt[8] == (void *)h_GetDisplayModeList) return;
    o_GetDisplayModeList = (ModeList_t)vt[8]; put_ptr(&vt[8], (void *)h_GetDisplayModeList);
}
static void adapter_name(void *ad, char *buf, int n) {
    DXGI_ADAPTER_DESC d; memset(&d, 0, sizeof d);
    typedef HRESULT (WINAPI *GetDesc_t)(void *, DXGI_ADAPTER_DESC *);
    buf[0] = 0;
    if (SUCCEEDED(((GetDesc_t)(*(void ***)ad)[8])(ad, &d)))
        snprintf(buf, n, "%ls (%04x:%04x)", d.Description, d.VendorId, d.DeviceId);
}
// An adapter with no monitor of its own (the fast graphics card of a laptop with two cards, a card
// whose monitor is plugged into the motherboard): DXUT finds no display modes there and, when no
// adapter has a monitor, says "Could not find any compatible Direct3D devices" (#1). Such an adapter
// is handed the first monitor of another adapter: Windows shows the picture across cards.
static int borrowed;
static HRESULT borrow_output(void *ad, void **out) {
    void *fac = NULL;
    typedef HRESULT (WINAPI *GetParent_t)(void *, REFIID, void **);
    if (FAILED(((GetParent_t)(*(void ***)ad)[6])(ad, &IID_IDXGIFactory, &fac)) || !fac) return DXGI_ERROR_NOT_FOUND;
    HRESULT r = DXGI_ERROR_NOT_FOUND;
    for (UINT j = 0; j < 8 && FAILED(r); j++) {
        void *other = NULL;
        if (FAILED(o_EnumAdapters(fac, j, &other)) || !other) break;
        if (other != ad) {
            r = o_EnumOutputs(other, 0, out);
            if (SUCCEEDED(r) && !borrowed++) {
                char a[200], b[200]; adapter_name(ad, a, sizeof a); adapter_name(other, b, sizeof b);
                hlog("video: %s nao tem monitor; usando o monitor de %s", a, b);
            }
        }
        IUnknown_Release((IUnknown *)other);
    }
    IUnknown_Release((IUnknown *)fac);
    return r;
}
static HRESULT WINAPI h_EnumOutputs(void *ad, UINT i, void **out) {
    HRESULT r = o_EnumOutputs(ad, i, out);
    if (r == DXGI_ERROR_NOT_FOUND && i == 0 && out && o_EnumAdapters && cfg_int("Video", "BorrowMonitor", 1))
        r = borrow_output(ad, out);
    static int said;
    if (said < 16 && i == 0) {
        char a[200]; adapter_name(ad, a, sizeof a);
        hlog("video: placa %s, monitor 0: %s", a, SUCCEEDED(r) ? "sim" : "nenhum"); said++;
    }
    if (SUCCEEDED(r) && out && *out) hook_output(*out);
    return r;
}
static void hook_adapter(void *a) {
    void **vt = *(void ***)a;
    if (vt[7] == (void *)h_EnumOutputs) return;
    o_EnumOutputs = (EnumOutputs_t)vt[7]; put_ptr(&vt[7], (void *)h_EnumOutputs);
}
static HRESULT WINAPI h_EnumAdapters(void *fac, UINT i, void **out) {
    HRESULT r = o_EnumAdapters(fac, i, out);
    if (SUCCEEDED(r) && out && *out) hook_adapter(*out);
    return r;
}
static HRESULT WINAPI h_EnumAdapters1(void *fac, UINT i, void **out) {
    HRESULT r = o_EnumAdapters1(fac, i, out);
    if (SUCCEEDED(r) && out && *out) hook_adapter(*out);
    return r;
}

// Full screen stays a borderless window: the game asking for exclusive full screen is a no-op.
static void sc_windowed(DXGI_SWAP_CHAIN_DESC *d);
static HRESULT WINAPI h_SetFullscreenState(void *sc, BOOL fs, void *target) {
    if (fs && !g_borderless) {
        HRESULT r = o_SetFullscreenState(sc, fs, target);
        if (SUCCEEDED(r)) return r;
        hlog("video: tela cheia exclusiva falhou (0x%08lx); passando para janela sem borda", (unsigned long)r);
        g_borderless = 1;
        cover_monitor();
        return S_OK;
    }
    if (fs) { static int said; if (!said++) hlog("video: pedido de tela cheia exclusiva ignorado (janela sem borda)"); return S_OK; }
    return o_SetFullscreenState(sc, fs, target);
}
// The back buffer stays at g_render_w x g_render_h and DXGI stretches it to the window. DXUT resizes
// it to the window's size on WM_SIZE, but the game keeps drawing in its fixed coordinate space (#10).
static void *g_backbuffer;
static void register_backbuffer(void *sc) {
    if (!sc || !g_custom_res) return;
    if (g_backbuffer) { scaled_unregister(g_backbuffer); g_backbuffer = NULL; }
    ID3D10Texture2D *bb = NULL;
    if (SUCCEEDED(IDXGISwapChain_GetBuffer((IDXGISwapChain *)sc, 0, &k_IID_ID3D10Texture2D, (void **)&bb)) && bb) {
        g_backbuffer = bb;
        hook_tex2d(bb);
        scaled_register(bb, GAME_W, GAME_H, g_render_w, g_render_h);
        ID3D10Texture2D_Release(bb);
    }
}
typedef HRESULT (WINAPI *ResizeBuffers_t)(void *, UINT, UINT, UINT, DXGI_FORMAT, UINT);
static ResizeBuffers_t o_ResizeBuffers;
static HRESULT WINAPI h_ResizeBuffers(void *sc, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT fl) {
    if (g_backbuffer) { scaled_unregister(g_backbuffer); g_backbuffer = NULL; }
    UINT tw = (g_borderless || g_custom_res) ? g_render_w : w;
    UINT th = (g_borderless || g_custom_res) ? g_render_h : h;
    HRESULT r = o_ResizeBuffers(sc, n, tw, th, f, fl);
    if (SUCCEEDED(r)) register_backbuffer(sc);
    return r;
}
static void hook_swapchain(void *sc) {
    void **vt = *(void ***)sc;
    if (vt[10] != (void *)h_SetFullscreenState) {
        o_SetFullscreenState = (SetFullscreen_t)vt[10]; put_ptr(&vt[10], (void *)h_SetFullscreenState);
        o_ResizeBuffers = (ResizeBuffers_t)vt[13]; put_ptr(&vt[13], (void *)h_ResizeBuffers);
    }
    if (g_custom_res) {
        IDXGISwapChainVtbl *svt = (IDXGISwapChainVtbl *)((IDXGISwapChain *)sc)->lpVtbl;
        if ((void *)svt->GetDesc != (void *)h_SCGetDesc) {
            if (!o_SCGetDesc) o_SCGetDesc = (SCGetDesc_t)svt->GetDesc;
            put_ptr((void **)&svt->GetDesc, (void *)h_SCGetDesc);
        }
    }
    register_backbuffer(sc);
}
static void sc_windowed(DXGI_SWAP_CHAIN_DESC *d) {
    if (!d) return;
    if (d->OutputWindow) game_wnd = d->OutputWindow;
    if (g_custom_res) {
        d->BufferDesc.Width  = g_render_w;
        d->BufferDesc.Height = g_render_h;
    }
    if (!g_borderless) {
        hlog("video: swap chain %ux%u %s (tela cheia exclusiva; a placa de video ajusta ao monitor)",
             d->BufferDesc.Width, d->BufferDesc.Height, d->Windowed ? "janela" : "tela cheia");
        return;
    }
    hlog("video: swap chain %ux%u %s %u/%u Hz", d->BufferDesc.Width, d->BufferDesc.Height,
         d->Windowed ? "janela" : "tela cheia", d->BufferDesc.RefreshRate.Numerator, d->BufferDesc.RefreshRate.Denominator);
    if (!d->Windowed) {
        static int said;
        if (!said++) hlog("video: tela cheia sem trocar a resolucao do monitor (%ux%u esticado)",
                          d->BufferDesc.Width, d->BufferDesc.Height);
    }
    d->Windowed = TRUE;
    d->BufferDesc.RefreshRate.Numerator = 0; d->BufferDesc.RefreshRate.Denominator = 0;
    if (d->OutputWindow) game_wnd = d->OutputWindow;
}
static HRESULT WINAPI h_CreateSwapChain(void *fac, IUnknown *dev, DXGI_SWAP_CHAIN_DESC *d, void **out) {
    DXGI_SWAP_CHAIN_DESC copy;
    DXGI_SWAP_CHAIN_DESC *use = d;
    if (d) { copy = *d; use = &copy; }
    sc_windowed(use);
    HRESULT r = o_CreateSwapChain(fac, dev, use, out);
    if (FAILED(r) && !g_borderless && use && !use->Windowed) {
        hlog("video: swap chain em tela cheia exclusiva falhou (0x%08lx); passando para janela sem borda", (unsigned long)r);
        g_borderless = 1;
        sc_windowed(use);
        r = o_CreateSwapChain(fac, dev, use, out);
    }
    if (SUCCEEDED(r)) {
        if (dev) hook_d3d10_device(dev);
        if (out && *out) { hook_swapchain(*out); cover_monitor(); }
    } else hlog("video: CreateSwapChain falhou (0x%08lx)", (unsigned long)r);
    return r;
}
static void hook_factory(void *f, int v1) {
    void **vt = *(void ***)f;
    static int said; if (!said++) hlog("video: fabrica DXGI criada (%s)", v1 ? "DXGI 1.1" : "DXGI 1.0");
    if (vt[7] != (void *)h_EnumAdapters) { o_EnumAdapters = (EnumAdapters_t)vt[7]; put_ptr(&vt[7], (void *)h_EnumAdapters); }
    if (vt[10] != (void *)h_CreateSwapChain) { o_CreateSwapChain = (CreateSwapChain_t)vt[10]; put_ptr(&vt[10], (void *)h_CreateSwapChain); }
    if (v1 && vt[12] != (void *)h_EnumAdapters1) { o_EnumAdapters1 = (EnumAdapters_t)vt[12]; put_ptr(&vt[12], (void *)h_EnumAdapters1); }
}
static HRESULT WINAPI h_CreateDXGIFactory(REFIID iid, void **out) {
    HRESULT r = o_CreateDXGIFactory(iid, out);
    if (SUCCEEDED(r) && out && *out) hook_factory(*out, IsEqualGUID(iid, &IID_IDXGIFactory1));
    return r;
}
static HRESULT WINAPI h_CreateDXGIFactory1(REFIID iid, void **out) {
    HRESULT r = o_CreateDXGIFactory1(iid, out);
    if (SUCCEEDED(r) && out && *out) hook_factory(*out, 1);
    return r;
}
static HRESULT WINAPI h_D3D10CreateDeviceAndSwapChain(void *a, UINT t, HMODULE sw, UINT fl, UINT sdk,
                                                      DXGI_SWAP_CHAIN_DESC *d, void **sc, void **dev) {
    DXGI_SWAP_CHAIN_DESC copy;
    DXGI_SWAP_CHAIN_DESC *use = d;
    if (d) { copy = *d; use = &copy; }
    sc_windowed(use);
    HRESULT r = o_D3D10CreateDeviceAndSwapChain(a, t, sw, fl, sdk, use, sc, dev);
    if (FAILED(r) && !g_borderless && use && !use->Windowed) {
        g_borderless = 1; sc_windowed(use);
        r = o_D3D10CreateDeviceAndSwapChain(a, t, sw, fl, sdk, use, sc, dev);
    }
    if (SUCCEEDED(r)) {
        if (dev && *dev) hook_d3d10_device(*dev);
        if (sc && *sc) { hook_swapchain(*sc); cover_monitor(); }
    }
    return r;
}
static HRESULT WINAPI h_D3D10CreateDeviceAndSwapChain1(void *a, UINT t, HMODULE sw, UINT fl, UINT lvl, UINT sdk,
                                                       DXGI_SWAP_CHAIN_DESC *d, void **sc, void **dev) {
    DXGI_SWAP_CHAIN_DESC copy;
    DXGI_SWAP_CHAIN_DESC *use = d;
    if (d) { copy = *d; use = &copy; }
    sc_windowed(use);
    HRESULT r = o_D3D10CreateDeviceAndSwapChain1(a, t, sw, fl, lvl, sdk, use, sc, dev);
    if (FAILED(r) && !g_borderless && use && !use->Windowed) {
        g_borderless = 1; sc_windowed(use);
        r = o_D3D10CreateDeviceAndSwapChain1(a, t, sw, fl, lvl, sdk, use, sc, dev);
    }
    if (SUCCEEDED(r)) {
        if (dev && *dev) hook_d3d10_device(*dev);
        if (sc && *sc) { hook_swapchain(*sc); cover_monitor(); }
    }
    return r;
}

// Diagnostico (#1): o que o Direct3D 10 responde na enumeracao do DXUT, e as placas e monitores.
typedef HRESULT (WINAPI *D3D10Dev_t)(void *, UINT, HMODULE, UINT, UINT, void **);
typedef HRESULT (WINAPI *D3D10Dev1_t)(void *, UINT, HMODULE, UINT, UINT, UINT, void **);
static D3D10Dev_t o_D3D10CreateDevice;
static D3D10Dev1_t o_D3D10CreateDevice1;
// No Direct3D 10 graphics driver (a virtual machine, Remote Desktop, Windows' basic display driver):
// the hardware device can't be made and DXUT says "Could not find any compatible Direct3D devices".
// Then the device is made with WARP, Windows' software renderer (slow, but the game starts).
#define DRV_HARDWARE 0
#define DRV_WARP 5
static int warp_used;
static void warp_note(HRESULT r) {
    if (!warp_used++) hlog("video: placa de video sem Direct3D 10 (0x%08lx); usando WARP, o renderizador de software "
                           "do Windows (lento). Instale o driver da placa de video.", (unsigned long)r);
}
static HRESULT WINAPI h_D3D10CreateDevice(void *a, UINT t, HMODULE sw, UINT fl, UINT sdk, void **dev) {
    HRESULT r = o_D3D10CreateDevice(a, t, sw, fl, sdk, dev);
    static int n; if (n++ < 12) hlog("video: D3D10CreateDevice(tipo %u, flags %x) = 0x%08lx", t, fl, (unsigned long)r);
    if (FAILED(r) && t == DRV_HARDWARE && cfg_int("Video", "WarpFallback", 1)) {
        HRESULT w = o_D3D10CreateDevice(NULL, DRV_WARP, NULL, fl, sdk, dev);
        if (SUCCEEDED(w)) { warp_note(r); if (dev && *dev) hook_d3d10_device(*dev); return w; }
    }
    if (SUCCEEDED(r) && dev && *dev) hook_d3d10_device(*dev);
    return r;
}
static HRESULT WINAPI h_D3D10CreateDevice1(void *a, UINT t, HMODULE sw, UINT fl, UINT lvl, UINT sdk, void **dev) {
    HRESULT r = o_D3D10CreateDevice1(a, t, sw, fl, lvl, sdk, dev);
    static int n; if (n++ < 12) hlog("video: D3D10CreateDevice1(tipo %u, nivel %x) = 0x%08lx", t, lvl, (unsigned long)r);
    if (FAILED(r) && t == DRV_HARDWARE && cfg_int("Video", "WarpFallback", 1)) {
        HRESULT w = o_D3D10CreateDevice1(NULL, DRV_WARP, NULL, fl, lvl, sdk, dev);
        if (SUCCEEDED(w)) { warp_note(r); if (dev && *dev) hook_d3d10_device(*dev); return w; }
    }
    if (SUCCEEDED(r) && dev && *dev) hook_d3d10_device(*dev);
    return r;
}
static int (WINAPI *o_MessageBoxW)(HWND, LPCWSTR, LPCWSTR, UINT);
static int WINAPI h_MessageBoxW(HWND w, LPCWSTR text, LPCWSTR cap, UINT fl) {
    hlog("mensagem do jogo: %ls", text ? text : L"");
    return o_MessageBoxW(w, text, cap, fl);
}

static FARPROC (WINAPI *o_GetProcAddress)(HMODULE, LPCSTR);
static FARPROC WINAPI h_GetProcAddress(HMODULE m, LPCSTR name) {
    FARPROC p = o_GetProcAddress(m, name);
    if (!p || !HIWORD(name)) return p;
#define WRAP(fn, T) if (!strcmp(name, #fn)) { if (!o_##fn) o_##fn = (T)p; if ((T)p == o_##fn) return (FARPROC)h_##fn; }
    WRAP(CreateDXGIFactory, CreateFactory_t)
    WRAP(CreateDXGIFactory1, CreateFactory_t)
    WRAP(D3D10CreateDeviceAndSwapChain, D3D10DevSwap_t)
    WRAP(D3D10CreateDeviceAndSwapChain1, D3D10DevSwap1_t)
    WRAP(D3D10CreateDevice, D3D10Dev_t)
    WRAP(D3D10CreateDevice1, D3D10Dev1_t)
#undef WRAP
    return p;
}

// The borderless window keeps covering the monitor when the game moves or resizes its window.
static BOOL (WINAPI *o_SetWindowPos)(HWND, HWND, int, int, int, int, UINT);
static BOOL WINAPI h_SetWindowPos(HWND w, HWND after, int x, int y, int cx, int cy, UINT fl) {
    if (g_borderless && w && w == game_wnd) {
        if (after == HWND_TOPMOST) after = HWND_NOTOPMOST;    // never always-on-top (#33)
        if (!(fl & SWP_NOSIZE)) {
            RECT r;
            game_rect(MonitorFromWindow(w, MONITOR_DEFAULTTOPRIMARY), &r);
            x = r.left; y = r.top; cx = r.right - r.left; cy = r.bottom - r.top;
            fl &= ~SWP_NOMOVE;
        }
    }
    return o_SetWindowPos(w, after, x, y, cx, cy, fl);
}
// DXUT marks its full-screen window WS_EX_TOPMOST: keep that bit off the borderless window (#33)
static LONG (WINAPI *o_SetWindowLongW)(HWND, int, LONG);
static LONG WINAPI h_SetWindowLongW(HWND w, int i, LONG v) {
    if (g_borderless && w && w == game_wnd && i == GWL_EXSTYLE) v &= ~WS_EX_TOPMOST;
    return o_SetWindowLongW(w, i, v);
}
static LONG (WINAPI *o_SetWindowLongA)(HWND, int, LONG);
static LONG WINAPI h_SetWindowLongA(HWND w, int i, LONG v) {
    if (g_borderless && w && w == game_wnd && i == GWL_EXSTYLE) v &= ~WS_EX_TOPMOST;
    return o_SetWindowLongA(w, i, v);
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
    iat_hook_quiet(exe, "USER32.dll", "MessageBoxW", (void *)h_MessageBoxW, (void **)&o_MessageBoxW);
    res_lock_init();

    int rw = cfg_int("Video", "RenderWidth", 0);
    int rh = cfg_int("Video", "RenderHeight", 0);
    if (rw >= 640 && rh >= 360) {
        g_render_w = (UINT)rw;
        g_render_h = (UINT)rh;
        g_custom_res = (g_render_w != GAME_W || g_render_h != GAME_H);
    }
    g_video_log = cfg_int("Debug", "VideoLog", 0);

    char b[16];
    GetPrivateProfileStringA("Video", "Borderless", "auto", b, sizeof b, g_ini);
    int is_auto = !(b[0] >= '0' && b[0] <= '9');
    int on_wine = running_on_wine();
    if (is_auto && on_wine && !g_custom_res) return;   // Wine / gamescope handle native 1360x768
    g_borderless = (is_auto && on_wine) ? 0 : (is_auto || atoi(b) != 0);
    g_keep_aspect = GetPrivateProfileIntA("Video", "KeepAspect", 1, g_ini) != 0;
    if (!on_wine) {
        // DPI aware: on a scaled monitor (4K at 200%...) Windows would otherwise draw the game at a
        // fraction of the screen (#10)
        HMODULE u = GetModuleHandleA("user32.dll");
        BOOL (WINAPI *ctx)(HANDLE) = u ? (void *)GetProcAddress(u, "SetProcessDpiAwarenessContext") : NULL;
        BOOL (WINAPI *old)(void) = u ? (void *)GetProcAddress(u, "SetProcessDPIAware") : NULL;
        if (!(ctx && (ctx((HANDLE)-4) || ctx((HANDLE)-3))) && old) old();
    }
    int d9 = 0;
    if (!on_wine)
        d9 = iat_hook_quiet(exe, "d3d9.dll", "Direct3DCreate9Ex", (void *)h_Direct3DCreate9Ex, (void **)&o_Direct3DCreate9Ex);
    // Direct3D 10: through GetProcAddress (DXUT) and, if the exe imports them, directly
    int gp = iat_hook_quiet(exe, "KERNEL32.dll", "GetProcAddress", (void *)h_GetProcAddress, (void **)&o_GetProcAddress);
    iat_hook_quiet(exe, "dxgi.dll", "CreateDXGIFactory", (void *)h_CreateDXGIFactory, (void **)&o_CreateDXGIFactory);
    iat_hook_quiet(exe, "dxgi.dll", "CreateDXGIFactory1", (void *)h_CreateDXGIFactory1, (void **)&o_CreateDXGIFactory1);
    iat_hook_quiet(exe, "d3d10.dll", "D3D10CreateDeviceAndSwapChain", (void *)h_D3D10CreateDeviceAndSwapChain,
                   (void **)&o_D3D10CreateDeviceAndSwapChain);
    iat_hook_quiet(exe, "d3d10_1.dll", "D3D10CreateDeviceAndSwapChain1", (void *)h_D3D10CreateDeviceAndSwapChain1,
                   (void **)&o_D3D10CreateDeviceAndSwapChain1);
    iat_hook_quiet(exe, "d3d10.dll", "D3D10CreateDevice", (void *)h_D3D10CreateDevice, (void **)&o_D3D10CreateDevice);
    iat_hook_quiet(exe, "d3d10_1.dll", "D3D10CreateDevice1", (void *)h_D3D10CreateDevice1, (void **)&o_D3D10CreateDevice1);
    if (!on_wine) {
        iat_hook_quiet(exe, "USER32.dll", "SetWindowPos", (void *)h_SetWindowPos, (void **)&o_SetWindowPos);
        iat_hook_quiet(exe, "USER32.dll", "SetWindowLongW", (void *)h_SetWindowLongW, (void **)&o_SetWindowLongW);
        iat_hook_quiet(exe, "USER32.dll", "SetWindowLongA", (void *)h_SetWindowLongA, (void **)&o_SetWindowLongA);
    }
    hlog("video: render %ux%u (modo 1360x768 garantido), %s (Direct3D 9 %s, Direct3D 10 %s)",
         g_render_w, g_render_h,
         g_borderless ? "tela cheia em janela sem borda" : "tela cheia exclusiva",
         d9 ? "sim" : "nao importado", gp ? "sim" : "GetProcAddress nao importado");
}
