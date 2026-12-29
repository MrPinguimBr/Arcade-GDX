// DirectInput: the game doesn't see the controllers the loader already reads (issue #4).
#include "hook.h"
#include <string.h>
#include <stdlib.h>
#include <ctype.h>

// ---------------------------------------------------------------- DirectInput: no game controllers
// The game also reads controllers through DirectInput, with leftover PC bindings (X confirms...),
// which collide with the controls the loader sends over JVS (issue #4). [General]
// HideControllersFromDirectInput:
//   1 (default): only the controllers the loader reads itself are hidden: XInput pads (Xbox and
//      compatible) and PlayStation controllers. Other pads, wheels and joysticks stay visible to the
//      game, as before 1.0.10: 1.0.10 to 1.0.13 hid them all, and controllers that only worked through
//      the game's own DirectInput stopped answering.
//   2: every controller is hidden (1.0.10 to 1.0.13).   0: nothing is hidden.
// Under Wine, 1 behaves like 2 (Wine's device names don't tell XInput pads apart).
static int hide_mode;
static DWORD xin_ids[16]; static int n_xin;     // MAKELONG(VID, PID) of the XInput devices

static void find_xinput_devices(void) {
    UINT n = 0;
    if (GetRawInputDeviceList(NULL, &n, sizeof(RAWINPUTDEVICELIST)) != 0 || !n) return;
    RAWINPUTDEVICELIST *l = calloc(n, sizeof *l);
    if (!l) return;
    n = GetRawInputDeviceList(l, &n, sizeof *l);
    for (UINT i = 0; i < n && i < 256 && n_xin < 16; i++) {
        if (l[i].dwType != RIM_TYPEHID) continue;
        char name[512]; UINT sz = sizeof name;
        if (GetRawInputDeviceInfoA(l[i].hDevice, RIDI_DEVICENAME, name, &sz) == (UINT)-1) continue;
        for (char *c = name; *c; c++) *c = (char)toupper((unsigned char)*c);
        if (!strstr(name, "IG_")) continue;              // XInput devices carry "IG_" in their path
        char *v = strstr(name, "VID_"), *p = strstr(name, "PID_");
        if (!v || !p) continue;
        DWORD id = MAKELONG(strtoul(v + 4, NULL, 16), strtoul(p + 4, NULL, 16));
        int dup = 0;
        for (int k = 0; k < n_xin; k++) if (xin_ids[k] == id) dup = 1;
        if (!dup) xin_ids[n_xin++] = id;
    }
    free(l);
}

static int loader_reads(const void *inst) {
    if (hide_mode == 2) return 1;
    DWORD prod = *(const DWORD *)((const uint8_t *)inst + 20);   // guidProduct.Data1 = MAKELONG(VID, PID)
    if (LOWORD(prod) == 0x054C || LOWORD(prod) == 0x045E) return 1;   // Sony, Microsoft
    for (int k = 0; k < n_xin; k++) if (xin_ids[k] == prod) return 1;
    return 0;
}
typedef BOOL (CALLBACK *DIEnumCb)(const void *inst, void *ref);
typedef HRESULT (WINAPI *EnumDev_t)(void *self, DWORD type, DIEnumCb cb, void *ref, DWORD flags);
static EnumDev_t o_EnumDevA, o_EnumDevW;
static HRESULT (WINAPI *o_DirectInput8Create)(HINSTANCE, DWORD, REFIID, void **, IUnknown *);
typedef struct { DIEnumCb cb; void *ref; } enum_ctx;

static BOOL CALLBACK filter_cb(const void *inst, void *ref) {
    enum_ctx *c = ref;
    DWORD t = *(const DWORD *)((const uint8_t *)inst + 36) & 0xff;   // DIDEVICEINSTANCE.dwDevType
    if (t >= 0x14 && t <= 0x18 && loader_reads(inst)) {              // joystick, gamepad, wheel, flight, 1st person
        static int said;
        if (said++ < 8) hlog("DirectInput: controle %08lx escondido do jogo (o loader le e envia pela JVS)",
                             (unsigned long)*(const DWORD *)((const uint8_t *)inst + 20));
        return TRUE;
    }
    return c->cb(inst, c->ref);
}
static HRESULT enum_dev(EnumDev_t o, void *self, DWORD type, DIEnumCb cb, void *ref, DWORD flags) {
    if (hide_mode == 2 && (type == 4 || (type >= 0x14 && type <= 0x18))) return S_OK;   // DI8DEVCLASS_GAMECTRL / controller types
    enum_ctx c = { cb, ref };
    return o(self, type, filter_cb, &c, flags);
}
static HRESULT WINAPI h_EnumDevA(void *s, DWORD t, DIEnumCb cb, void *r, DWORD f) { return enum_dev(o_EnumDevA, s, t, cb, r, f); }
static HRESULT WINAPI h_EnumDevW(void *s, DWORD t, DIEnumCb cb, void *r, DWORD f) { return enum_dev(o_EnumDevW, s, t, cb, r, f); }

// The hook goes into a copy of the vtable, given only to the game's own IDirectInput8 (#43). Patching
// the shared static table also filtered the DirectInput instance that Wine's winmm joystick API makes
// inside the same process, so joyGetDevCaps failed (JOYERR_PARMS) for every id and the loader lost
// the wheels and joysticks it reads through winmm. winmm keeps the original table.
#define DI8_SLOTS 11        // IUnknown (3) + CreateDevice ... ConfigureDevices (8)
static void **vt_clone[2];
static HRESULT WINAPI h_DirectInput8Create(HINSTANCE h, DWORD ver, REFIID iid, void **out, IUnknown *outer) {
    HRESULT r = o_DirectInput8Create(h, ver, iid, out, outer);
    if (SUCCEEDED(r) && out && *out) {
        static const GUID W = { 0xBF798031, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };
        int wide = iid && !memcmp(iid, &W, sizeof W);
        void **vt = *(void ***)*out;
        if (vt == vt_clone[wide]) return r;
        EnumDev_t *o = wide ? &o_EnumDevW : &o_EnumDevA;
        if (!vt_clone[wide]) {
            void **c = malloc(DI8_SLOTS * sizeof *c);
            if (!c) return r;
            memcpy(c, vt, DI8_SLOTS * sizeof *c);
            *o = (EnumDev_t)vt[4];
            c[4] = wide ? (void *)h_EnumDevW : (void *)h_EnumDevA;
            vt_clone[wide] = c;
            hlog("DirectInput: %s", hide_mode == 2 ? "todos os controles escondidos do jogo"
                                     : "controles XInput e PlayStation escondidos do jogo; os outros ficam visiveis");
        }
        *(void ***)*out = vt_clone[wide];      // only this object; the shared table is untouched
    }
    return r;
}

void dinput_hooks(HMODULE exe) {
    hide_mode = cfg_int("General", "HideControllersFromDirectInput", 1);
    if (!hide_mode) return;
    HMODULE nt = GetModuleHandleA("ntdll.dll");
    if (hide_mode == 1 && nt && GetProcAddress(nt, "wine_get_version")) hide_mode = 2;
    if (hide_mode == 1) find_xinput_devices();
    iat_hook(exe, "DINPUT8.dll", "DirectInput8Create", (void *)h_DirectInput8Create, (void **)&o_DirectInput8Create);
}
