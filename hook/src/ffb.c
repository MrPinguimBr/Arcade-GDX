// Force feedback: the cabinet's steering motor board (STR PCB on COM1) driven on a PC wheel (#20).
//
// The game creates no DirectInput force effects at all. On the cabinet every force goes to the STR
// board as a 10-byte frame, about every 10 ms (decoded by mitch030504):
//   FF FF <pos lo> <pos hi, 6 bits> <vibration> 00 <force> 00 <aux, signed> 00
// pos is the steering position the game wants (0 left, 0x200 centre, 0x3FF right); vibration and force
// are 0..127; aux is a signed square wave (bumps, hits). The game only sends these frames when force
// feedback is on in its Test Mode (Game settings).
//
// Here those frames drive three DirectInput effects on the first wheel or pad that has force feedback:
// a spring that pulls the wheel towards pos, a constant force (force and aux) and a sine (vibration).
// This is a mapping chosen for PC wheels, not the cabinet motor's own units.
//   [Options] ForceFeedback = 1 (0 off) · ForceFeedbackStrength = 100 (percent)
//             ForceFeedbackDevice = part of the device name (empty = the first one with force feedback)
#define DIRECTINPUT_VERSION 0x0800
#include "hook.h"
#include <dinput.h>
#include <string.h>
#include <stdlib.h>

static volatile LONG f_pos = 0x200, f_vib, f_force, f_aux, f_seq;
static int ffb_on = -1;

void ffb_frame(const uint8_t *b, DWORD n) {
    if (n < 10 || b[0] != 0xFF || b[1] != 0xFF) return;
    f_pos = b[2] | ((b[3] & 0x3F) << 8);
    f_vib = b[4] & 0x7F;
    f_force = b[6] & 0x7F;
    f_aux = (int8_t)b[8];
    InterlockedIncrement(&f_seq);
}

typedef struct { int found; GUID guid; char want[128]; char name[260]; } pick_ctx;

static BOOL CALLBACK pick_cb(LPCDIDEVICEINSTANCEA di, LPVOID ref) {
    pick_ctx *c = ref;
    if (c->want[0]) {
        char a[260], w[128];
        lstrcpynA(a, di->tszProductName, sizeof a); lstrcpynA(w, c->want, sizeof w);
        CharLowerA(a); CharLowerA(w);
        if (!strstr(a, w)) return DIENUM_CONTINUE;
    }
    lstrcpynA(c->name, di->tszProductName, sizeof c->name);
    c->guid = di->guidInstance; c->found = 1;
    return DIENUM_STOP;
}

static LRESULT CALLBACK wnd_proc(HWND h, UINT m, WPARAM w, LPARAM l) { return DefWindowProcA(h, m, w, l); }

static IDirectInputEffect *make(IDirectInputDevice8A *dev, REFGUID g, void *spec, DWORD spec_size, DWORD dur_inf) {
    DWORD axes[1] = { DIJOFS_X }; LONG dir[1] = { 1 };
    DIEFFECT e; memset(&e, 0, sizeof e);
    e.dwSize = sizeof e;
    e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
    e.dwDuration = dur_inf;
    e.dwGain = DI_FFNOMINALMAX;
    e.dwTriggerButton = DIEB_NOTRIGGER;
    e.cAxes = 1; e.rgdwAxes = axes; e.rglDirection = dir;
    e.cbTypeSpecificParams = spec_size; e.lpvTypeSpecificParams = spec;
    IDirectInputEffect *fx = NULL;
    if (FAILED(IDirectInputDevice8_CreateEffect(dev, g, &e, &fx, NULL))) return NULL;
    IDirectInputEffect_Start(fx, 1, 0);
    return fx;
}

static void set_spec(IDirectInputEffect *fx, void *spec, DWORD size) {
    if (!fx) return;
    DIEFFECT e; memset(&e, 0, sizeof e);
    e.dwSize = sizeof e; e.dwFlags = DIEFF_CARTESIAN | DIEFF_OBJECTOFFSETS;
    e.cbTypeSpecificParams = size; e.lpvTypeSpecificParams = spec;
    IDirectInputEffect_SetParameters(fx, &e, DIEP_TYPESPECIFICPARAMS | DIEP_NODOWNLOAD);
    IDirectInputEffect_Download(fx);
}

static LONG clampl(LONG v, LONG lo, LONG hi) { return v < lo ? lo : v > hi ? hi : v; }

static DWORD WINAPI ffb_thread(void *unused) {
    // wait for the first frame: no device is opened when the game never sends any
    while (!f_seq) Sleep(200);
    int strength = cfg_int("Options", "ForceFeedbackStrength", 100);
    pick_ctx c; memset(&c, 0, sizeof c);
    GetPrivateProfileStringA("Options", "ForceFeedbackDevice", "", c.want, sizeof c.want, g_ini);
    IDirectInput8A *di = NULL;
    if (FAILED(DirectInput8Create(GetModuleHandleA(NULL), DIRECTINPUT_VERSION, &IID_IDirectInput8A, (void **)&di, NULL))) {
        hlog("force feedback: DirectInput indisponivel"); return 0;
    }
    IDirectInputDevice8A *dev = NULL;
    for (int tries = 0; tries < 30 && !dev; tries++) {      // a wheel can wake up late; try for a minute
        memset(c.name, 0, sizeof c.name); c.found = 0;
        IDirectInput8_EnumDevices(di, DI8DEVCLASS_GAMECTRL, pick_cb, &c, DIEDFL_ATTACHEDONLY | DIEDFL_FORCEFEEDBACK);
        if (c.found) {
            if (FAILED(IDirectInput8_CreateDevice(di, &c.guid, &dev, NULL))) dev = NULL;
        }
        if (!dev) {
            if (!tries) hlog("force feedback: o jogo manda forca ao volante, mas nenhum controle com force feedback%s%s foi achado",
                             c.want[0] ? " com o nome " : "", c.want);
            Sleep(2000);
        }
    }
    if (!dev) return 0;
    WNDCLASSA wc = { 0 }; wc.lpfnWndProc = wnd_proc; wc.hInstance = GetModuleHandleA(NULL); wc.lpszClassName = "ArcadeGDXFFB";
    RegisterClassA(&wc);
    HWND hw = CreateWindowA(wc.lpszClassName, "", WS_POPUP, 0, 0, 1, 1, NULL, NULL, wc.hInstance, NULL);
    IDirectInputDevice8_SetDataFormat(dev, &c_dfDIJoystick2);
    HRESULT hr = IDirectInputDevice8_SetCooperativeLevel(dev, hw, DISCL_EXCLUSIVE | DISCL_BACKGROUND);
    if (FAILED(hr)) hlog("force feedback: SetCooperativeLevel = %08lx", hr);
    DIPROPDWORD ac; memset(&ac, 0, sizeof ac);
    ac.diph.dwSize = sizeof ac; ac.diph.dwHeaderSize = sizeof ac.diph; ac.diph.dwHow = DIPH_DEVICE; ac.dwData = DIPROPAUTOCENTER_OFF;
    IDirectInputDevice8_SetProperty(dev, DIPROP_AUTOCENTER, &ac.diph);
    hr = IDirectInputDevice8_Acquire(dev);
    DICONSTANTFORCE cf = { 0 };
    DICONDITION sp; memset(&sp, 0, sizeof sp);
    sp.lPositiveCoefficient = sp.lNegativeCoefficient = 0; sp.dwPositiveSaturation = sp.dwNegativeSaturation = DI_FFNOMINALMAX;
    DIPERIODIC pe; memset(&pe, 0, sizeof pe); pe.dwPeriod = 50000;
    IDirectInputEffect *fx_sp = make(dev, &GUID_Spring, &sp, sizeof sp, INFINITE);
    IDirectInputEffect *fx_cf = make(dev, &GUID_ConstantForce, &cf, sizeof cf, INFINITE);
    IDirectInputEffect *fx_pe = make(dev, &GUID_Sine, &pe, sizeof pe, INFINITE);
    hlog("force feedback: %s (acquire %08lx; mola %s, forca constante %s, vibracao %s; forca %d%%)", c.name, hr,
         fx_sp ? "ok" : "nao", fx_cf ? "ok" : "nao", fx_pe ? "ok" : "nao", strength);
    if (!fx_sp && !fx_cf && !fx_pe) return 0;
    LONG last_seq = -1; DWORD last_frame = GetTickCount(); int idle = 0;
    for (;;) {
        Sleep(16);
        LONG seq = f_seq;
        if (seq == last_seq) {
            // no frames (menus, game closed the port): let the wheel go after half a second
            if (!idle && GetTickCount() - last_frame > 500) {
                DICONDITION z = sp; z.lPositiveCoefficient = z.lNegativeCoefficient = 0; set_spec(fx_sp, &z, sizeof z);
                DICONSTANTFORCE zc = { 0 }; set_spec(fx_cf, &zc, sizeof zc);
                DIPERIODIC zp = pe; zp.dwMagnitude = 0; set_spec(fx_pe, &zp, sizeof zp);
                idle = 1;
            }
            continue;
        }
        last_seq = seq; last_frame = GetTickCount(); idle = 0;
        LONG pos = f_pos - 0x200, vib = f_vib, force = f_force, aux = f_aux;
        // spring towards the position the game asks for, stiffer the further from the centre it is
        DICONDITION s = sp;
        s.lOffset = clampl(pos * 10000 / 0x200, -10000, 10000);
        s.lPositiveCoefficient = s.lNegativeCoefficient = clampl((2500 + labs(pos) * 5000 / 0x200) * strength / 100, 0, 10000);
        set_spec(fx_sp, &s, sizeof s);
        LONG side = pos > 0 ? 1 : pos < 0 ? -1 : 0;
        cf.lMagnitude = clampl((side * force * 7000 / 127 + aux * 1500 / 127) * strength / 100, -10000, 10000);
        set_spec(fx_cf, &cf, sizeof cf);
        DIPERIODIC p = pe; p.dwMagnitude = (DWORD)clampl(vib * 7000 / 127 * strength / 100, 0, 10000);
        set_spec(fx_pe, &p, sizeof p);
    }
    return 0;
}

void ffb_start(void) {
    if (ffb_on >= 0) return;
    ffb_on = cfg_int("Options", "ForceFeedback", 1);
    if (ffb_on) CloseHandle(CreateThread(NULL, 0, ffb_thread, NULL, 0, NULL));
}
