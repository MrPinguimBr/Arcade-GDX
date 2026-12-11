// DirectInput: no game controllers for the game (issue #4).
#include "hook.h"
#include <string.h>

// ---------------------------------------------------------------- DirectInput: no game controllers
// The game also reads controllers through DirectInput, with leftover PC bindings (X confirms...),
// which collide with the controls the loader sends over JVS (issue #4). It still sees the keyboard and
// mouse; game controllers are left out of its device list.
typedef BOOL (CALLBACK *DIEnumCb)(const void *inst, void *ref);
typedef HRESULT (WINAPI *EnumDev_t)(void *self, DWORD type, DIEnumCb cb, void *ref, DWORD flags);
static EnumDev_t o_EnumDevA, o_EnumDevW;
static HRESULT (WINAPI *o_DirectInput8Create)(HINSTANCE, DWORD, REFIID, void **, IUnknown *);
typedef struct { DIEnumCb cb; void *ref; } enum_ctx;

static BOOL CALLBACK filter_cb(const void *inst, void *ref) {
    enum_ctx *c = ref;
    DWORD t = *(const DWORD *)((const uint8_t *)inst + 36) & 0xff;   // DIDEVICEINSTANCE.dwDevType
    if (t >= 0x14 && t <= 0x18) return TRUE;                          // joystick, gamepad, wheel, flight, 1st person
    return c->cb(inst, c->ref);
}
static HRESULT enum_dev(EnumDev_t o, void *self, DWORD type, DIEnumCb cb, void *ref, DWORD flags) {
    if (type == 4 || (type >= 0x14 && type <= 0x18)) return S_OK;      // DI8DEVCLASS_GAMECTRL / controller types
    enum_ctx c = { cb, ref };
    return o(self, type, filter_cb, &c, flags);
}
static HRESULT WINAPI h_EnumDevA(void *s, DWORD t, DIEnumCb cb, void *r, DWORD f) { return enum_dev(o_EnumDevA, s, t, cb, r, f); }
static HRESULT WINAPI h_EnumDevW(void *s, DWORD t, DIEnumCb cb, void *r, DWORD f) { return enum_dev(o_EnumDevW, s, t, cb, r, f); }

static HRESULT WINAPI h_DirectInput8Create(HINSTANCE h, DWORD ver, REFIID iid, void **out, IUnknown *outer) {
    HRESULT r = o_DirectInput8Create(h, ver, iid, out, outer);
    if (SUCCEEDED(r) && out && *out) {
        static const GUID W = { 0xBF798031, 0x483A, 0x4DA2, { 0xAA, 0x99, 0x5D, 0x64, 0xED, 0x36, 0x97, 0x00 } };
        int wide = iid && !memcmp(iid, &W, sizeof W);
        void **vt = *(void ***)*out;
        EnumDev_t *o = wide ? &o_EnumDevW : &o_EnumDevA;
        void *h2 = wide ? (void *)h_EnumDevW : (void *)h_EnumDevA;
        if (vt[4] != h2) {
            if (!*o) *o = (EnumDev_t)vt[4];
            DWORD old; VirtualProtect(&vt[4], 4, PAGE_EXECUTE_READWRITE, &old); vt[4] = h2; VirtualProtect(&vt[4], 4, old, &old);
            hlog("DirectInput: controles escondidos do jogo (o loader os le e envia pela JVS)");
        }
    }
    return r;
}

void dinput_hooks(HMODULE exe) {
    if (!cfg_int("General", "HideControllersFromDirectInput", 1)) return;
    iat_hook(exe, "DINPUT8.dll", "DirectInput8Create", (void *)h_DirectInput8Create, (void **)&o_DirectInput8Create);
}
