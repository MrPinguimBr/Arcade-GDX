"""Controller input for the Arcade GDX windows that open over the game (card picker, pause).

No extra libraries: evdev devices on Linux (the same /dev/input files SDL reads), XInput and plain
joysticks (winmm: PlayStation controllers, wheels) on Windows. Wheels and joysticks that aren't
gamepads navigate with their D-pad (hat) and face buttons; their axes are left alone, a wheel's
pedals rest at one end.
poll() returns edges: "up", "down", "left", "right", "ok" (A / Cross, on release), "back" (B / Circle,
on release), "start", "lb" and "rb" (on release). Acting on release keeps the press from reaching the game when
it resumes.
"""
import os
import struct

WINDOWS = os.name == "nt"


class _Edges:
    def __init__(self):
        self.prev = set()
        self.ignore = set()      # held when the window opened: their release doesn't count

    def update(self, held):
        out = [n for n in ("up", "down", "left", "right") if n in held and n not in self.prev]
        out += [n for n in ("ok", "back", "start", "lb", "rb") if n in self.prev and n not in held and n not in self.ignore]
        self.ignore &= held
        self.prev = set(held)
        return out


# ---------------------------------------------------------------- Linux (evdev)
EV_KEY, EV_ABS = 1, 3
BTN_SOUTH, BTN_EAST, BTN_START, BTN_TL, BTN_TR = 0x130, 0x131, 0x13B, 0x136, 0x137
BTN_TRIGGER = 0x120              # first button of joysticks and wheels (BTN_JOYSTICK range)
SONY, LOGITECH = 0x054C, 0x046D


def joystick_buttons(vendor):
    """Button numbers (0-based, in the joystick's own order) for ok / back / start / lb / rb on a joystick
    or wheel that isn't an Xbox-style pad. PlayStation: Cross, Circle, Options, L1, R1. Logitech wheels
    (G29/G923: Cross, Circle, Options, left and right paddles; G920: A, X, Menu)."""
    if vendor == SONY:
        return {1: "ok", 2: "back", 9: "start", 4: "lb", 5: "rb"}
    if vendor == LOGITECH:
        return {0: "ok", 2: "back", 9: "start", 5: "lb", 4: "rb"}
    return {0: "ok", 1: "back", 9: "start", 4: "lb", 5: "rb"}
BTN_DPAD = {0x220: "up", 0x221: "down", 0x222: "left", 0x223: "right"}
ABS_X, ABS_Y, ABS_HAT0X, ABS_HAT0Y = 0x00, 0x01, 0x10, 0x11
EVENT = struct.Struct("llHHi")


def _ioc(direction, nr, size):
    return (direction << 30) | (size << 16) | (ord("E") << 8) | nr


class _LinuxPads:
    def __init__(self):
        import fcntl
        self.fcntl = fcntl
        self.devs = []
        self.state = {}
        try:
            names = sorted(n for n in os.listdir("/dev/input") if n.startswith("event"))
        except OSError:
            names = []
        for n in names:
            path = "/dev/input/" + n
            try:
                fd = os.open(path, os.O_RDONLY | os.O_NONBLOCK)
            except OSError:
                continue
            kind = self._kind(fd)
            if kind == "pad":
                self.devs.append((fd, self._abs_ranges(fd), None))
            elif kind == "joy":
                # wheels and joysticks: buttons from BTN_TRIGGER on, the hat for directions
                self.devs.append((fd, {}, joystick_buttons(self._vendor(fd))))
            else:
                os.close(fd)

    def _kind(self, fd):
        buf = bytearray(96)
        try:
            self.fcntl.ioctl(fd, _ioc(2, 0x20 + EV_KEY, len(buf)), buf)
        except OSError:
            return None
        if buf[BTN_SOUTH // 8] & (1 << (BTN_SOUTH % 8)):
            return "pad"
        if buf[BTN_TRIGGER // 8] & (1 << (BTN_TRIGGER % 8)):
            return "joy"
        return None

    def _vendor(self, fd):
        info = bytearray(8)
        try:
            self.fcntl.ioctl(fd, _ioc(2, 0x02, 8), info)
            return struct.unpack_from("HHHH", info)[1]
        except OSError:
            return 0

    def _abs_ranges(self, fd):
        ranges = {}
        for code in (ABS_X, ABS_Y):
            info = bytearray(24)
            try:
                self.fcntl.ioctl(fd, _ioc(2, 0x40 + code, 24), info)
                _, lo, hi = struct.unpack_from("iii", info)
                if hi > lo:
                    ranges[code] = (lo, hi)
            except OSError:
                pass
        return ranges

    def held(self):
        for fd, ranges, joy in self.devs:
            st = self.state.setdefault(fd, {})
            while True:
                try:
                    data = os.read(fd, EVENT.size * 64)
                except BlockingIOError:
                    break
                except OSError:
                    break
                if not data:
                    break
                for off in range(0, len(data) - EVENT.size + 1, EVENT.size):
                    _, _, typ, code, val = EVENT.unpack_from(data, off)
                    if typ == EV_KEY and joy is not None:
                        name = joy.get(code - BTN_TRIGGER) if code >= BTN_TRIGGER else None
                        if name:
                            st[name] = val != 0
                    elif typ == EV_KEY:
                        name = {BTN_SOUTH: "ok", BTN_EAST: "back", BTN_START: "start", BTN_TL: "lb",
                                BTN_TR: "rb"}.get(code) or BTN_DPAD.get(code)
                        if name:
                            st[name] = val != 0
                    elif typ == EV_ABS:
                        if code == ABS_HAT0Y:
                            st["up"], st["down"] = val < 0, val > 0
                        elif code == ABS_HAT0X:
                            st["left"], st["right"] = val < 0, val > 0
                        elif code in ranges:
                            lo, hi = ranges[code]
                            x = (val - lo) / (hi - lo) * 2 - 1
                            a, b = ("up", "down") if code == ABS_Y else ("left", "right")
                            st[a + "_s"], st[b + "_s"] = x < -0.6, x > 0.6
        out = set()
        for st in self.state.values():
            for k, v in st.items():
                if v:
                    out.add(k.replace("_s", ""))
        return out

    def close(self):
        for fd, _, _ in self.devs:
            try:
                os.close(fd)
            except OSError:
                pass


# ---------------------------------------------------------------- Windows (XInput, winmm)
class _WinPads:
    def __init__(self):
        import ctypes
        from ctypes import wintypes

        class GAMEPAD(ctypes.Structure):
            _fields_ = [("wButtons", wintypes.WORD), ("bLeftTrigger", ctypes.c_ubyte), ("bRightTrigger", ctypes.c_ubyte),
                        ("sThumbLX", ctypes.c_short), ("sThumbLY", ctypes.c_short),
                        ("sThumbRX", ctypes.c_short), ("sThumbRY", ctypes.c_short)]

        class STATE(ctypes.Structure):
            _fields_ = [("dwPacketNumber", wintypes.DWORD), ("Gamepad", GAMEPAD)]

        class JOYINFOEX(ctypes.Structure):
            _fields_ = [(n, wintypes.DWORD) for n in ("dwSize", "dwFlags", "dwXpos", "dwYpos", "dwZpos", "dwRpos",
                                                      "dwUpos", "dwVpos", "dwButtons", "dwButtonNumber", "dwPOV",
                                                      "dwReserved1", "dwReserved2")]

        class JOYCAPSW(ctypes.Structure):
            _fields_ = [("wMid", wintypes.WORD), ("wPid", wintypes.WORD), ("szPname", ctypes.c_wchar * 32)] + \
                       [(n, wintypes.UINT) for n in ("wXmin", "wXmax", "wYmin", "wYmax", "wZmin", "wZmax",
                                                     "wNumButtons", "wPeriodMin", "wPeriodMax", "wRmin", "wRmax",
                                                     "wUmin", "wUmax", "wVmin", "wVmax", "wCaps", "wMaxAxes",
                                                     "wNumAxes", "wMaxButtons")] + \
                       [("szRegKey", ctypes.c_wchar * 32), ("szOEMVxD", ctypes.c_wchar * 260)]

        self.JOYINFOEX = JOYINFOEX
        self.joys = []           # (id, buttons map, is PlayStation)
        try:
            self.mm = ctypes.windll.winmm
            for i in range(min(self.mm.joyGetNumDevs(), 16)):
                caps = JOYCAPSW()
                if self.mm.joyGetDevCapsW(i, ctypes.byref(caps), ctypes.sizeof(caps)) == 0:
                    self.joys.append((i, joystick_buttons(caps.wMid), caps.wMid == SONY,
                                      (caps.wXmin, caps.wXmax, caps.wYmin, caps.wYmax)))
        except (OSError, AttributeError):
            self.mm = None
        self.ctypes, self.STATE = ctypes, STATE
        self.x = None
        for dll in ("xinput1_4", "xinput1_3", "xinput9_1_0"):
            try:
                self.x = getattr(ctypes.windll, dll)
                break
            except OSError:
                continue

    def held(self):
        out = set()
        self._joysticks(out)
        if not self.x:
            return out
        for i in range(4):
            s = self.STATE()
            if self.x.XInputGetState(i, self.ctypes.byref(s)) != 0:
                continue
            g = s.Gamepad
            b = g.wButtons
            for bit, name in ((0x1, "up"), (0x2, "down"), (0x4, "left"), (0x8, "right"), (0x10, "start"),
                              (0x1000, "ok"), (0x2000, "back"), (0x100, "lb"), (0x200, "rb")):
                if b & bit:
                    out.add(name)
            if g.sThumbLY > 20000: out.add("up")
            if g.sThumbLY < -20000: out.add("down")
            if g.sThumbLX < -20000: out.add("left")
            if g.sThumbLX > 20000: out.add("right")
        return out

    def _joysticks(self, out):
        if not self.mm:
            return
        for i, buttons, sony, (xlo, xhi, ylo, yhi) in self.joys:
            st = self.JOYINFOEX()
            st.dwSize, st.dwFlags = self.ctypes.sizeof(st), 0xFF       # JOY_RETURNALL
            if self.mm.joyGetPosEx(i, self.ctypes.byref(st)) != 0:
                continue
            for bit, name in buttons.items():
                if st.dwButtons >> bit & 1:
                    out.add(name)
            p = st.dwPOV
            if p <= 36000:
                if p >= 31500 or p <= 4500: out.add("up")
                if 4500 <= p <= 13500: out.add("right")
                if 13500 <= p <= 22500: out.add("down")
                if 22500 <= p <= 31500: out.add("left")
            if sony:             # a PlayStation controller's left stick too
                def norm(v, lo, hi):
                    return (v - lo) / (hi - lo) * 2 - 1 if hi > lo else 0
                x, y = norm(st.dwXpos, xlo, xhi), norm(st.dwYpos, ylo, yhi)
                if x < -0.6: out.add("left")
                if x > 0.6: out.add("right")
                if y < -0.6: out.add("up")
                if y > 0.6: out.add("down")

    def close(self):
        pass


class Gamepads:
    def __init__(self):
        try:
            self.backend = _WinPads() if WINDOWS else _LinuxPads()
        except Exception:
            self.backend = None
        self.edges = _Edges()
        if self.backend:
            # buttons already held when the window opens (the Start + Select that opened it) don't count
            self.edges.prev = self.backend.held()
            self.edges.ignore = set(self.edges.prev)

    def poll(self):
        if not self.backend:
            return []
        try:
            return self.edges.update(self.backend.held())
        except Exception:
            return []

    def hold_off(self):
        """Ignore what is held right now (a button just used to bind a control, for instance)."""
        if self.backend:
            try:
                held = self.backend.held()
            except Exception:
                return
            self.edges.prev = set(held)
            self.edges.ignore = set(held)

    def close(self):
        if self.backend:
            self.backend.close()
