"""Starts the game: local Banapass server, F:/G: data drives, Wine (+ gamescope) on Linux."""
import configparser
import os
import re
import shutil
import subprocess
import sys

from . import paths, plat, prepare


def option(key, default):
    c = configparser.ConfigParser(interpolation=None, strict=False)
    try:
        c.read(paths.INI, encoding="utf-8")
        return c.getint("Options", key, fallback=default)
    except (configparser.Error, ValueError):
        return default


def server_port():
    c = configparser.ConfigParser(interpolation=None, strict=False)
    try:
        c.read(paths.INI, encoding="utf-8")
        return c.getint("Banapass", "ServerPort", fallback=9201)
    except (configparser.Error, ValueError):
        return 9201


def render_resolution():
    c = configparser.ConfigParser(interpolation=None, strict=False)
    try:
        c.read(paths.INI, encoding="utf-8")
        w = c.getint("Video", "RenderWidth", fallback=0)
        h = c.getint("Video", "RenderHeight", fallback=0)
        if w >= 640 and h >= 360:
            return w, h
    except (configparser.Error, ValueError):
        pass
    return 1360, 768


def screen_size():
    try:
        out = subprocess.run(["xrandr", "--current"], capture_output=True, text=True, timeout=5).stdout
        m = re.search(r"current (\d+) x (\d+)", out)
        if m:
            return int(m.group(1)), int(m.group(2))
    except Exception:
        pass
    return None


def link_drive(letter, target):
    dd = os.path.join(paths.PFX, "dosdevices")
    os.makedirs(dd, exist_ok=True)
    os.makedirs(target, exist_ok=True)
    p = os.path.join(dd, letter + ":")
    if os.path.islink(p) and os.readlink(p) == target:
        return
    if os.path.lexists(p):
        os.remove(p)
    os.symlink(target, p)


def linux_cmd():
    link_drive("f", paths.SAVES_F)
    link_drive("g", paths.SAVES_G)
    cmd = ["wine", paths.GAME_EXE]
    if shutil.which("gamemoderun"):
        cmd = ["gamemoderun"] + cmd
    # The game runs full screen at 1360x768. Without help, Wine changes the monitor's mode and an
    # Alt+Tab leaves the picture stuck in the top-left corner. Inside gamescope the game sees a real
    # 1360x768 screen and gamescope scales it to the whole monitor.
    if (option("Gamescope", 1) == 1 and shutil.which("gamescope") and os.environ.get("ARCADEGDX_NO_GAMESCOPE") != "1"
            and not inside_gamescope()):
        rw, rh = render_resolution()
        gs = ["gamescope", "-w", str(rw), "-h", str(rh)]
        size = screen_size()
        if size:
            gs += ["-W", str(size[0]), "-H", str(size[1])]
        cmd = gs + ["-f", "-S", "fit", "--"] + cmd
    return cmd, paths.wine_env(dxvk_env())


def inside_gamescope():
    """Already running in a gamescope session: SteamOS Game Mode, or a Steam shortcut with gamescope.
    A second gamescope inside it fails ("Creating swapchain for non-Gamescope swapchain. Hooking has
    failed somewhere!") and the game never shows (#42), and gamescope already gives the game its own
    screen there."""
    e = os.environ
    return bool(e.get("GAMESCOPE_WAYLAND_DISPLAY") or e.get("XDG_CURRENT_DESKTOP", "").lower() == "gamescope"
                or e.get("SteamGamepadUI") == "1" or e.get("SteamDeck") == "1" and e.get("XDG_CURRENT_DESKTOP", "") == "")


# DXVK settings for this game (#41, found by GotSka81): with the defaults some course sections (Splash
# Circuit) fell to ~16 fps with the GPU almost idle, a CPU stall on the game's dynamic buffers. Cached
# dynamic resources and relaxed barriers remove it. Given through DXVK_CONFIG, so a dxvk.conf of the
# player's own in the game folder still works; [Video] DxvkTweaks = 0 turns them off.
DXVK_TWEAKS = "d3d11.cachedDynamicResources = a; d3d11.relaxedBarriers = True"


def dxvk_env():
    if "DXVK_CONFIG" in os.environ:
        return {}
    c = configparser.ConfigParser(interpolation=None, strict=False)
    try:
        c.read(paths.INI, encoding="utf-8")
        on = c.getint("Video", "DxvkTweaks", fallback=1)
    except (configparser.Error, ValueError):
        on = 1
    return {"DXVK_CONFIG": DXVK_TWEAKS} if on else {}


def windows_drives():
    """The game keeps its data on F: and G:. On Windows the loader sends the game's paths on those letters
    to folders in DATA, for the game only (MKDX_DRIVE_F / MKDX_DRIVE_G). No drive letter is ever mapped:
    up to 1.0.11 a free-looking F: was mapped with subst, which hid a sleeping external disk on that
    letter (#3). A mapping left by those versions is removed here."""
    env = {}
    try:
        out = subprocess.run(["subst"], capture_output=True, text=True, creationflags=plat.NO_WINDOW).stdout
    except OSError:
        out = ""
    for letter, target in (("F", paths.SAVES_F), ("G", paths.SAVES_G)):
        os.makedirs(target, exist_ok=True)
        target = os.path.abspath(target)
        if f"{letter}:\\: => {target}".lower() in out.lower():
            subprocess.run(["subst", f"{letter}:", "/D"], capture_output=True, creationflags=plat.NO_WINDOW)
        env[f"MKDX_DRIVE_{letter}"] = target
    return [], env


def message(text):
    print(text, flush=True)
    if paths.WINDOWS:
        try:
            import ctypes
            ctypes.windll.user32.MessageBoxW(None, text, paths.APP, 0x10)
        except Exception:
            pass
    elif not sys.stdout or not sys.stdout.isatty():
        for tool in (["kdialog", "--error", text], ["zenity", "--error", "--text", text]):
            if shutil.which(tool[0]):
                subprocess.run(tool, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
                break


def clear_boot_limit():
    """The game writes F:/system/boot_limit_*.bin (and G:/boot_limit_*) with the time it last
    started, and stops with E05-54 when that time is more than 36 hours old (an arcade's "offline
    too long" check, #22). Remove them before each start: the game writes new ones."""
    import glob
    for pat in (os.path.join(paths.SAVES_F, "system", "boot_limit_*"), os.path.join(paths.SAVES_G, "boot_limit_*")):
        for f in glob.glob(pat):
            try:
                os.remove(f)
            except OSError:
                pass


def play(lang=None, extra=()):
    if not prepare.is_built():
        src = prepare.setting("source")
        if not src:
            return None                          # not built and no copy known: the caller opens the builder
        rc = prepare.run(src, prepare.setting("lang", "en"), accept_runtimes=prepare.prefix_ready())
        if rc != 0:
            message("Arcade GDX couldn't build the game. Open Arcade GDX and press Build to see why.")
            return rc
    if lang in ("en", "ja") and lang != prepare.read_mark().get("lang"):
        got = prepare.set_language(lang)
        m = prepare.read_mark(); m["lang"] = lang
        import json
        with open(paths.BUILD_MARK, "w", encoding="utf-8") as f:
            json.dump(m, f)
        prepare.save_settings(lang=lang)
        if got != lang:
            print("The English translation isn't downloaded yet: build again to get it.", flush=True)
    prepare.install_loader()
    if not paths.WINDOWS:
        prepare.proton_prefix_dlls()
    clear_boot_limit()
    if paths.WINDOWS:
        missing = prepare.missing_windows_runtimes()
        if missing:
            # without them Windows stops the exe with "MSVCR100.dll was not found" and Arcade GDX
            # was left waiting for a game that never started (#15)
            message(prepare.runtimes_message(missing))
            return 1
        err = prepare.windows_dxvk()
        if err:
            print(err, flush=True)
    bad = prepare.broken_data(paths.GAME)
    if bad:
        message(f"{len(bad)} game file(s) are damaged and the game would crash on its first loading screen: "
                + ", ".join(bad[:5]) + (" ..." if len(bad) > 5 else "") +
                ". Open Arcade GDX and press Build again; if it says your copy is damaged, get those files "
                "again from your dump.")
        return 1

    from . import server
    srv = server.start(server_port())
    made = []
    try:
        if paths.WINDOWS:
            made, drive_env = windows_drives()
            cmd, env = [os.path.join(paths.GAME, paths.GAME_EXE)], paths.child_env(drive_env)
        else:
            cmd, env = linux_cmd()
        cmd += list(extra)
        p = subprocess.Popen(cmd, cwd=paths.GAME, env=env)
        p.wait()
        if not paths.WINDOWS:
            try:
                plat.run_quiet(["wineserver", "-w"], env=paths.wine_env(), timeout=20)
            except subprocess.TimeoutExpired:
                pass
        return 0                                  # the arcade build has no meaningful exit codes
    except prepare.Fail as e:
        message(str(e))
        return 1
    except FileNotFoundError as e:
        message(f"Couldn't start the game: {e}. On Linux, Wine must be installed.")
        return 1
    finally:
        if srv:
            srv.shutdown()
        for letter in made:
            subprocess.run(["subst", f"{letter}:", "/D"], creationflags=plat.NO_WINDOW)
