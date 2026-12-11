"""Where Arcade GDX keeps everything.

Arcade GDX only writes in two places, like a portable emulator:
  * INSTALL — the release folder (read-only for us: the program, the loader, the defaults);
  * DATA    — one data folder with everything made on the player's PC: the game folder we build
              from the player's copy, the Wine prefix, the Banapass cards, logs and caches.

DATA is, in order: --data on the command line, RECOMPLAUNCHER_DATA (set by RecompLauncher),
ARCADEGDX_DATA, or "recompdata" inside the release folder (next to the .AppImage file for the
AppImage; ~/.local/share/ArcadeGDX if the release folder is read-only).
"""
import os
import sys

APP = "Arcade GDX"
VERSION = "1.0.10"
GAME_EXE = "MK_AGP3_FINAL.exe"
# MK_AGP3_FINAL.exe of Mario Kart Arcade GP DX 1.18.16 (JPN, 2018-12-18): the only build the loader knows
GAME_MD5 = "d37248b8711df6a92e04acef8f59a874"

FROZEN = getattr(sys, "frozen", False)
WINDOWS = os.name == "nt"


def _find_install():
    env = os.environ.get("ARCADEGDX_INSTALL")
    if env:
        return os.path.abspath(env)
    here = os.path.dirname(os.path.abspath(sys.executable if FROZEN else __file__))
    d = here
    for _ in range(4):                          # bin/agdx/agdx -> install, or agdx/paths.py -> repo
        if os.path.isdir(os.path.join(d, "hook")):
            return d
        d = os.path.dirname(d)
    return os.path.dirname(here)


INSTALL = _find_install()


def _data():
    for k in ("ARCADEGDX_DATA", "RECOMPLAUNCHER_DATA"):
        v = os.environ.get(k)
        if v:
            return os.path.abspath(os.path.expanduser(v))
    if os.access(INSTALL, os.W_OK):
        return os.path.join(INSTALL, "recompdata")
    # read-only release folder (a mounted AppImage, a system install): use the user's data folder
    if WINDOWS:
        base = os.environ.get("LOCALAPPDATA") or os.path.expanduser("~")
    else:
        base = os.environ.get("XDG_DATA_HOME") or os.path.expanduser("~/.local/share")
    return os.path.join(base, "ArcadeGDX")


DATA = _data()
GAME = os.environ.get("MKDX_GAME") or os.path.join(DATA, "game")
INI = os.path.join(GAME, "mkdxhook.ini")
CARDS = os.path.join(DATA, "cards")
SERVER_LOG = os.path.join(DATA, "server.log")
SETTINGS = os.path.join(DATA, "arcadegdx.ini")
PFX = os.path.join(DATA, "pfx")
CACHE = os.path.join(DATA, "cache")
MOD = os.path.join(CACHE, "english-mod", "files-1.18")
BACKUP = os.path.join(DATA, "english-backup")
SAVES_F = os.path.join(DATA, "saves", "F")
SAVES_G = os.path.join(DATA, "saves", "G")
BUILD_MARK = os.path.join(GAME, ".arcadegdx-build")


def hook_file(name):
    """The loader's files: release/hook/<name>, or hook/out/<name> in a source checkout."""
    for d in (os.path.join(INSTALL, "hook"), os.path.join(INSTALL, "hook", "out")):
        p = os.path.join(d, name)
        if os.path.exists(p):
            return p
    return os.path.join(INSTALL, "hook", name)


HELPER = os.path.join(GAME, "mkdxinput.exe")


def self_cmd(*args):
    """Command line that runs this program again (frozen build or source checkout)."""
    if FROZEN:
        return [sys.executable, *args]
    return [sys.executable, os.path.join(INSTALL, "run.py"), *args]


def child_env(extra=None):
    """Environment for our own sub-processes: they must find the same DATA folder."""
    env = dict(os.environ)
    if FROZEN and not WINDOWS:
        # PyInstaller puts its own libraries (an old libstdc++...) first in LD_LIBRARY_PATH; system
        # programs started from here (wine, gamescope, winetricks) must get the original value back
        orig = env.pop("LD_LIBRARY_PATH_ORIG", None)
        if orig:
            env["LD_LIBRARY_PATH"] = orig
        else:
            env.pop("LD_LIBRARY_PATH", None)
    env["ARCADEGDX_DATA"] = DATA
    env["ARCADEGDX_INSTALL"] = INSTALL
    if extra:
        env.update(extra)
    return env


def wine_env(extra=None):
    env = child_env()
    env.update({
        "WINEPREFIX": PFX,
        "WINEDEBUG": env.get("WINEDEBUG", "-all"),
        "DXVK_LOG_LEVEL": env.get("DXVK_LOG_LEVEL", "none"),
        # shader caches stay in the data folder, not in ~/.cache
        "DXVK_STATE_CACHE_PATH": os.path.join(CACHE, "dxvk"),
        "MESA_SHADER_CACHE_DIR": os.path.join(CACHE, "mesa"),
        "__GL_SHADER_DISK_CACHE_PATH": os.path.join(CACHE, "nvidia"),
        "XDG_CACHE_HOME": os.path.join(CACHE, "xdg"),
        # no menu entries / file associations in the player's desktop, no Mono/Gecko prompts
        "WINEDLLOVERRIDES": "winemenubuilder.exe=d;mscoree=d;mshtml=d",
        # keeps Wine from mapping the player's disks onto F:/G:, which the game uses for its data
        "DBUS_SYSTEM_BUS_ADDRESS": "unix:path=/nonexistent",
    })
    if extra:
        env.update(extra)
    return env
