# LAN cabinet linking (Versus / Co-op across PCs)

`[Network] LinkMode` links **2–4 PCs over a LAN** for *Mario Kart Arcade GP DX* Versus/Co-op —
no TeknoParrot, no store server, no internet. (Verified working with **3 cabinets**.)

Do the setup below on **every** machine. Each cabinet needs a **unique DongleSerial** *and* a
**unique PCB ID** — if either collides, the link fails.

---

## 1. Same LAN + real gateway
Put all PCs on the same network. Find the default gateway with `ipconfig` (e.g. `192.168.1.1`).

## 2. `recompdata/game/mkdxhook.ini`
```ini
[General]
; 0x11 clears the E05-02 "content router" error that only appears on a real LAN (added by itself when LinkMode = 1)
IgnoreErrors = 0x47,0x39,0x11
; UNIQUE per cabinet: ...0001, ...0002, ...0003, ...
DongleSerial = 271001020001

[Network]
LinkMode = 1
Gateway  = 192.168.1.1          ; your real default gateway (from ipconfig)
```

## 3. Unique Cabinet / PCB ID — set IN-GAME, not in the ini
**This is the one step that is not a file edit.** MKDX stores the PCB ID in the game's own save
area, so it is **not** in `mkdxhook.ini` and it **resets to 1 on a fresh build**. Set it once per
machine:

1. Boot, press **Test** (F1), open **Game Options (Drive Unit)**.
2. Set **PCB ID** to a unique number per cabinet (1, 2, 3, …).
3. A red **"PCB ID CONFLICT, PLEASE CHANGE PCB ID"** means another cabinet on the LAN already uses
   that ID — which also *confirms the cabinets can see each other*. Just pick a free number.

> Tip: `[Options] TestToggle = 1` (added by itself when LinkMode = 1) makes the Test key a tap-toggle, so you can
> enter/leave this menu with a momentary key instead of holding it.

## 4. Firewall (Windows)
Allow the link ports inbound, and remove any auto-created **block** rule for the game exe (Windows
creates one if an "allow access" prompt is dismissed — and a block rule overrides an allow rule):
```powershell
New-NetFirewallRule -DisplayName "MKDX Link UDP In" -Direction Inbound -Protocol UDP -LocalPort 20100-20200 -Action Allow -Profile Any
Get-NetFirewallRule -Direction Inbound -Action Block -Enabled True |
  Where-Object { ($_ | Get-NetFirewallApplicationFilter).Program -match 'AGP3|Mario Kart|recompdata|ArcadeGDX' } |
  Remove-NetFirewallRule
```

---

## Verify the link
Boot all cabinets and leave them at **attract** (a cabinet sitting in the Test menu drops off the
link and only counts itself) for ~60s, then on any one check
**Game Options → CONNECTED DRIVE UNITS** — it should equal the number of cabinets.

## Per-cabinet settings at a glance
| Machine | `[General] DongleSerial` | PCB ID (Test menu) |
|---------|--------------------------|--------------------|
| 1       | `271001020001`           | 1                  |
| 2       | `271001020002`           | 2                  |
| 3       | `271001020003`           | 3                  |
| 4       | `271001020004`           | 4                  |

## How it works
MKDX discovers peers by UDP broadcast on `:20199` and links on `:20100`. Standalone Arcade GDX fakes
the entire store network on one PC (so link packets never leave the machine); `LinkMode = 1` instead
presents the **real** LAN adapter IP + gateway so cabinets can reach each other, and `0x11` in
`IgnoreErrors` suppresses the content-router (E05-02) check that only fires on a real LAN.
