**Mario Kart Arcade GP DX 1.18.16 on Linux and Windows, without TeknoParrot.** No game files included: you need your own dump.

| Download | For |
| --- | --- |
| `ArcadeGDX-v*-Linux-x64.tar.gz` | Linux (unpack, run `ArcadeGDX.sh`) |
| `ArcadeGDX-v*-Linux-x64.AppImage` | Linux, single file |
| `ArcadeGDX-v*-Windows-x64.zip` | Windows 10/11 (experimental, untested on real Windows) |

Open **ArcadeGDX**, pick your game folder, press **Build**, then **Play**. Or install it from RecompLauncher.
Linux needs `wine`, `winetricks` and `cabextract` (`gamescope` optional). Windows needs the
[Visual C++ 2010 Redistributable **x86**](https://www.microsoft.com/download/details.aspx?id=26999) and the
[DirectX End-User Runtime (June 2010)](https://www.microsoft.com/download/details.aspx?id=8109). See the README for everything else.

### New in 1.0.24 (from mitch030504's reverse engineering, thanks!)
- **Force feedback** ([#20](https://github.com/MrPinguimBr/Arcade-GDX/issues/20)): the wheel motor board on COM1 now
  answers like the real one (`C01` once, then `E00`), so the game sends its force frames, and Arcade GDX plays them on
  the first wheel or pad with force feedback (a spring towards the position the game wants, a constant force and a
  vibration). Options: `[Options] ForceFeedback`, `ForceFeedbackStrength`, `ForceFeedbackDevice`. The game only sends
  forces when force feedback is on in its Test Mode.
- **Wheels and joysticks read through winmm came back under Wine** ([#43](https://github.com/MrPinguimBr/Arcade-GDX/issues/43)):
  hiding controllers from the game's DirectInput also hid them from Wine's winmm joystick API in the same process. The
  hook now goes into a copy of the DirectInput table that only the game's own object uses.
- **Wheel and pedals in the game's own calibration** ([#19](https://github.com/MrPinguimBr/Arcade-GDX/issues/19)):
  wheel centre `0x7FFF` (span `0x0FFE..0xF000`), pedals `0xA000` released to `0xD000` pressed. `[Analog]
  GuestCalibration = 0` brings back the old mapping.
- **Card write after a race** ([#21](https://github.com/MrPinguimBr/Arcade-GDX/issues/21)): the reader now calls the
  game back when it asks to write the link to the card, instead of leaving that write in flight.
- **JVS** ([#24](https://github.com/MrPinguimBr/Arcade-GDX/issues/24)): the `0x70` sub-commands `05`, `15` and `16`
  are answered as the real board does.

### Fixed in 1.0.23
- **Steam Deck / SteamOS: the game didn't start after the build** ([#42](https://github.com/MrPinguimBr/Arcade-GDX/issues/42)).
  With only Proton's Wine, Direct3D 10 (`d3d10.dll` → `wined3d.dll`) needs vkd3d DLLs that Proton keeps beside it and
  copies only into its own prefixes, so the game stopped before its first line. Arcade GDX now copies them into its
  prefix (also on Play, so existing builds are fixed). In Game Mode it no longer starts a second gamescope inside
  Steam's. Tested with GE-Proton11-5 and no system Wine.
- **Grand Prix progress wasn't kept** ([#49](https://github.com/MrPinguimBr/Arcade-GDX/issues/49),
  [#38](https://github.com/MrPinguimBr/Arcade-GDX/issues/38)): each credit's cup, round and place are now stored in the
  card, and the next round opens again when you come back, with your best place.
- **Windows DXVK on older GPU drivers** ([#40](https://github.com/MrPinguimBr/Arcade-GDX/issues/40)): current DXVK
  needs Vulkan 1.3 and failed with "No adapters found" on older Intel drivers. When its log says so, Arcade GDX switches
  to DXVK 1.10.3 (Vulkan 1.1) on the next start; `[Video] WindowsDXVK = 2` picks it directly. A newer Intel driver may
  fix the picture without DXVK.

### Fixed in 1.0.22
- **Steam Deck: the build stopped at "Creating the Wine prefix"** with `No such file or directory: 'wineboot'`
  ([#37](https://github.com/MrPinguimBr/Arcade-GDX/issues/37)): Proton has no `wineboot` command, so the prefix is
  now created with `wine wineboot`.
- **Pause screen: "Quit after saving"** ([#38](https://github.com/MrPinguimBr/Arcade-GDX/issues/38)): the game writes
  the Banapass only at the end of a credit, so quitting in the middle of one lost it and the next start asked for a name
  again. When a credit is running, the pause screen now offers *Quit after saving*: the game goes on and closes by
  itself as soon as the credit is saved. *Quit now* says that the credit is lost.
- **Windows: DXVK option for GPUs that draw the game wrong** ([#40](https://github.com/MrPinguimBr/Arcade-GDX/issues/40)):
  on Intel UHD 620 most of the course, the menus and the 2D were missing in Direct3D 10. *Controls & Banapass → Video →
  Use DXVK (Vulkan) on Windows* (`[Video] WindowsDXVK = 1`) runs it on DXVK, as on Linux; downloaded once from the DXVK
  releases, and unticking it removes the DLLs.

### Fixed in 1.0.21: slowdowns in some courses on Linux
- **Some course sections (Splash Circuit and others) fell to ~16 fps on Linux** with the GPU almost idle
  ([#41](https://github.com/MrPinguimBr/Arcade-GDX/issues/41), found and solved by GotSka81). The game now starts with
  the DXVK settings `d3d11.cachedDynamicResources = a` and `d3d11.relaxedBarriers = True`. They go through
  `DXVK_CONFIG`, so your own `dxvk.conf` still works; `[Video] DxvkTweaks = 0` turns them off.

### New in 1.0.20: LAN linking between PCs (PR #32 by w00master)
- **Versus/Co-op across 2-4 PCs on a LAN**: `[Network] LinkMode = 1` on every machine, with a unique `DongleSerial` and
  PCB ID each. Step by step in `docs/LAN-linking.md` (in the download). Verified by w00master with 3 cabinets.
  Off by default: playing alone is unchanged.
- **Test key toggles**: tap Test (F1) to enter the test menu, tap again to leave, like the cabinet's switch
  (`[Options] TestToggle`, Controls & Banapass → Options).
- **Hold Esc for one second to close the game** when it is in front ([#10](https://github.com/MrPinguimBr/Arcade-GDX/issues/10)).
  Off by itself if Esc is bound to a game button; `[Options] EscapeQuits = 0` turns it off.

### Fixed in 1.0.19: unlocks and Grand Prix progress are kept
- **Characters, skins and Grand Prix cups/trophies were lost after each credit** ([#36](https://github.com/MrPinguimBr/Arcade-GDX/issues/36)):
  at the end of a credit the game only sends what it got in that credit, and the server must add it to what the card
  already had. Karts were kept since 1.0.13; characters, colours and special costumes now are too (as in PR #32), and
  each cup's result is kept (cc, cup, mirror, best place, won) and sent back when the card is read.
- **QR code items**: the promo option now also gives the QR characters, their colours and the special costumes, the way
  the game's own QR reader does, and puts them in the lists the game saves. With more than one character the kart
  select shows the full kart list, QR karts included ([#17](https://github.com/MrPinguimBr/Arcade-GDX/issues/17)).
- **E05-54 "network authentication error" after 36 hours without playing** ([#22](https://github.com/MrPinguimBr/Arcade-GDX/issues/22)):
  the game's `boot_limit` files are removed before each start (thanks mitch030504 for the analysis).
- **Steam Deck / SteamOS** ([#30](https://github.com/MrPinguimBr/Arcade-GDX/issues/30), [#31](https://github.com/MrPinguimBr/Arcade-GDX/issues/31)):
  the Linux release carries `cabextract` (winetricks needs it and SteamOS has none), and the English translation
  download no longer fails with `CERTIFICATE_VERIFY_FAILED` (the app brings its own certificates).
- **Ultrawide monitors, Windows** ([#33](https://github.com/MrPinguimBr/Arcade-GDX/issues/33)): the borderless window is never
  "always on top" any more, and on a monitor that isn't 16:9 (21:9, 32:9, 16:10) the picture stays 16:9 in the middle with
  black bars. **Controls & Banapass → Video → Keep 16:9** (`[Video] KeepAspect = 0` stretches it as before).

### Fixed in 1.0.18: saved progress loads again
- **"This card has been saved on an updated version of the game"** ([#16](https://github.com/MrPinguimBr/Arcade-GDX/issues/16),
  [#17](https://github.com/MrPinguimBr/Arcade-GDX/issues/17)): the game saved your progress, but the local server sent it
  back with the player's name in the field where the game expects the version the card was saved with. The game read
  the name as a newer version, refused the card and played as a guest, so no progress (cups, karts, QR items)
  ever came back. Cards now load: "Card data was successfully read!". Progress saved by earlier versions loads too.
- The game saves at the end of each **credit**, not of each race: quitting in the middle of a credit loses it.

### Fixed in 1.0.17
- **"Could not find any compatible Direct3D devices" on PCs with more than one graphics adapter**
  ([#1](https://github.com/MrPinguimBr/Arcade-GDX/issues/1)): the game only looks for display modes on the monitors
  of each adapter. A graphics card without a monitor of its own (a laptop's fast GPU, or a monitor plugged into the
  motherboard) now uses the monitor of another adapter. `mkdxhook.log` lists each adapter and whether it has a monitor.

### Fixed in 1.0.16: black screen after inserting a coin (Windows)
- **Black screen after the coin** ([#18](https://github.com/MrPinguimBr/Arcade-GDX/issues/18)): 1.0.14 put the game back
  in exclusive full screen, and the card window that opens after the coin can't show over it. The borderless window
  is the default again. Since 1.0.12 the game is DPI aware, so the picture is no longer scaled twice: the pixelated
  look reported with 1.0.10 came from that. Exclusive full screen stays in **Controls & Banapass → Video**, for
  players who don't use the card and pause windows.
- **"Could not find any compatible Direct3D devices" without a Direct3D 10 driver** ([#1](https://github.com/MrPinguimBr/Arcade-GDX/issues/1)):
  in a virtual machine, over Remote Desktop or with Windows' basic display driver, the game now starts with WARP,
  Windows' software renderer. It's slow, and `mkdxhook.log` says so: install the graphics card's driver.
  `[Video] WarpFallback = 0` turns it off.

### Fixed in 1.0.15: QR code karts
- **The QR code karts now show up** ([#17](https://github.com/MrPinguimBr/Arcade-GDX/issues/17)). The promo option only
  ticked the karts as owned, but the kart menu and the save read the player's kart list. The loader now adds them to
  that list, the way the game does when a QR code is scanned, so they appear and are saved on your card.

### Fixed in 1.0.14: pixelated picture and controllers that stopped answering (Windows)
- **Sharp picture again.** Since 1.0.10 the game ran in a borderless window by default, and the stretched 1360x768
  picture looked much more pixelated than before. Exclusive full screen is the default again (the graphics card
  scales the picture), with the 1360x768 fix for "no compatible Direct3D devices" kept. If exclusive full screen
  fails, the game falls back to the borderless window by itself. **Controls & Banapass → Video** still offers the
  borderless window (faster Alt+Tab).
- **Controllers that only worked through the game itself answer again.** 1.0.10 hid every controller from the game's
  own DirectInput, to stop Xbox pads from pressing two things at once (#4). Now only the controllers the loader reads
  itself are hidden (Xbox/XInput pads and PlayStation controllers). Other pads, wheels and joysticks reach the game
  as they did up to 1.0.9.

### Fixed in 1.0.13
- **"MSVCR100.dll was not found" and the game never loading** ([#15](https://github.com/MrPinguimBr/Arcade-GDX/issues/15)):
  before starting the game, Arcade GDX on Windows checks the Microsoft runtimes the game needs (Visual C++ 2010 x86,
  DirectX June 2010, Media Foundation) and says which one to install, instead of waiting for a game that can't start.

### Fixed in 1.0.12
- **"Could not find any compatible Direct3D devices" on Windows 11** ([#1](https://github.com/MrPinguimBr/Arcade-GDX/issues/1)):
  the game asks for screen modes in the sRGB format first, and some drivers list none there. With no modes at all,
  the game finds no usable graphics card. The loader now fills that list from the plain 8-bit format (or the desktop
  size). `mkdxhook.log` now records what Direct3D 10 answers and the game's own error text.
- **Drive F: disappeared and the game crashed while loading** ([#3](https://github.com/MrPinguimBr/Arcade-GDX/issues/3)):
  on Windows, Arcade GDX no longer maps any drive letter. The game's F: and G: go to folders in the data folder for
  the game only, so your own disks stay where they are. A mapping left by older versions is removed at start.
- **PermissionError while starting** ([#14](https://github.com/MrPinguimBr/Arcade-GDX/issues/14)): the loader files are
  only replaced when they changed, a locked file is renamed out of the way, and if that fails too you get a message
  instead of a crash (close the game or check the antivirus).
- **Cards and progress carry over to a new version** ([#12](https://github.com/MrPinguimBr/Arcade-GDX/issues/12)):
  each release unpacks into its own folder. When the new one has no cards yet, the cards and saves of the folder
  used last are copied in (the old folder stays untouched).
- **PlayStation controllers** (DualSense, DualSense Edge, DualShock 4) work in the game without DS4Windows or Steam
  Input: Cross = A, Circle = B, Square = X, Triangle = Y, Options = START, Create = BACK. They also move through the
  card picker and pause screen.
- **Wheels** (G29, G920, G923 and other joysticks) move through the card picker and pause screen with their D-pad
  and buttons on Windows and Linux ([#10](https://github.com/MrPinguimBr/Arcade-GDX/issues/10)).
- **4K and scaled screens on Windows** ([#10](https://github.com/MrPinguimBr/Arcade-GDX/issues/10)): the game is DPI
  aware and keeps drawing at 1360x768 stretched to the screen, instead of a small picture in a corner.
- **Steam Deck / no Wine installed** ([#11](https://github.com/MrPinguimBr/Arcade-GDX/issues/11)): when `wine` isn't
  installed, a GE-Proton or Proton from Steam is used. `ARCADEGDX_WINE` can point to any wine.

### Fixed in 1.0.11: game too fast on 120/144 Hz monitors
- The game moves one step per frame, like the cabinet at 60 Hz, so on a 144 Hz monitor it ran 2.4x
  too fast ([#8](https://github.com/MrPinguimBr/Arcade-GDX/issues/8)). The loader now holds it at
  60 frames per second, whatever the monitor.
- New **Video** options in the Controls window: the 60 fps limit, VSync (off = less input lag), and the
  screen mode on Windows (automatic, borderless full screen or exclusive full screen).

### Fixed in 1.0.10: Windows start-up problems (untested on real Windows yet, please report back)
- **"Could not find any compatible Direct3D devices"** ([#1](https://github.com/MrPinguimBr/arcade-gdx/issues/1)):
  the game starts with Direct3D 10, and 1.0.5 only added the cabinet's 1360x768 mode to Direct3D 9.
  The loader now adds it to Direct3D 10 too, and full screen becomes a borderless window that covers the screen.
- **"Drive F: is already in use"** ([#2](https://github.com/MrPinguimBr/arcade-gdx/issues/2)): when F: or G:
  is taken by a disk or card reader, the game's files go to a folder in the data folder instead, and the game starts.
- **Crash on the first loading screen** ([#3](https://github.com/MrPinguimBr/arcade-gdx/issues/3)): a division by
  zero inside the game no longer closes it. The game goes on and `mkdxhook.log` records where it happened, so the
  cause can be found. `[Debug] DivZeroGuard = 0` in `mkdxhook.ini` turns this off.
- The crash log now shows addresses that match the game's exe on every PC, the code around the crash and the
  Windows (or Wine) version. Before, Windows logs came out with an empty stack.
- The Controls & Banapass window, the card picker and the pause screen are in English (Portuguese on a Portuguese system).
- **Damaged game files** ([#3](https://github.com/MrPinguimBr/Arcade-GDX/issues/3)): the usual cause of that
  crash is a damaged `.pac` file (an incomplete download or copy). Build and Play now check the game's files and
  name the damaged ones.
- **Item and Mario buttons** ([#4](https://github.com/MrPinguimBr/Arcade-GDX/issues/4), thanks @medinamanuel):
  the JVS board now reports 16 switches per player (the Mario button, 1.1, was dropped). Item is the wheel's item
  button (1.5, Space / A), the second item button (1.4) is R / Y, and the new **Mario button** (1.1) is E / X.
  The game no longer sees controllers through DirectInput, where its leftover PC bindings made X confirm.
- **Linux AppImage** ([#5](https://github.com/MrPinguimBr/Arcade-GDX/issues/5), thanks @medinamanuel): its data
  goes in `recompdata` next to the `.AppImage` (the AppImage itself is read-only); `wine`, `gamescope` and
  `winetricks` no longer get the bundled libraries in `LD_LIBRARY_PATH`; the Qt platform plugins (X11 / Wayland)
  are in the Linux build again.

### New in 1.0.9: faster cabinet boot
- The game now reaches the attract demo in about 35 s instead of about 80 s:
  textures load in several threads, and only while the game is loading it draws without waiting
  for vsync (it loads a little every frame). Gameplay keeps normal vsync. Option: **Fast boot**.
- The NOTICE screen ("this game is for use exclusively in Japan") is skipped. Option: **Skip NOTICE**.
- The Nintendo and Bandai Namco logos are still shown: they are part of the attract demo itself.

### Fixed in 1.0.8: game froze after creating a new card
- The card picker pauses the game while it is open. When a card (new or old) was handed over right
  after the game resumed, the "Card Validation" screen could hang forever. The loader now waits until
  the game has been running smoothly for about 3 seconds after any pause before it reads the card.

### Fixed in 1.0.6 and 1.0.7: crash at "Checking for Banapassport data"
- After a card with saved progress logged in, the game asked the server for its "judgement" data and
  closed when the answer had no 50-digit field. The local server now answers it properly.
- Saved progress is loaded in the shape the game reads: owned karts and the per-mode records now come
  back after a restart instead of being lost on the next save. Karts are never removed from a card,
  and a save that comes back with the country code in place of the player's name, or with empty
  records, keeps the card's name and the last records.
- The loader logs where and why the game closes (crash address, C++ exceptions, exit calls) in
  `mkdxhook.log`, so a report can say what happened.

### Fixed in 1.0.5: "Could not find any compatible Direct3D devices" on Windows (#1)
- The game looks for the cabinet's 1360x768 display mode, which most PC monitors don't list. On Windows
  the loader now adds that mode to what Direct3D reports and shows the game in a borderless window that
  covers the screen. Linux is unchanged (Wine and gamescope already handle it).
- To turn it off: `Borderless = 0` under `[Video]` in `recompdata/game/mkdxhook.ini`. If the error
  still shows, please attach `recompdata/game/mkdxhook.log` to the issue.

### New in 1.0.4: controllers in the settings and build windows
- **Controls & Banapass** and the **Arcade GDX** window work with a controller: the D-pad or stick moves
  to the nearest control on screen (a yellow frame shows where you are), A presses, ticks or opens a
  list, B closes a list or a dialog, LB / RB switch tabs and left / right move the sliders.
- Binding a control with a controller: move to **＋**, press A, then press the button you want. The
  button you just bound doesn't also press anything in the window.

### New in 1.0.3: controllers in the card and pause windows
- The Banapass picker and the Start + Select pause window work with a controller: D-pad or stick to move,
  A to confirm, B to go back (play without a card / keep playing), Start to use the selected card.
  "Create new card" with a controller uses the default name. Works in RecompLauncher's Big Picture mode.

### New in 1.0.2: RecompLauncher Easy Setup
- `recomplauncher.json` with the setup step's two ticks (English translation; Microsoft DirectX 9 / VC++ 2010 for Wine on Linux, with its license), `keeps_copy`, saves, logs and the game's options.
- The built game is now a copy of yours (reflink or hard link where the disk allows, so usually no extra space) instead of links into it: it keeps playing if you move or delete your copy. The first start after updating builds once more.
- Shader caches and winetricks downloads stay in the data folder.

### Fixed in 1.0.1
- The Banapass window opens on the **Card Validation** screen and the chosen card logs in right there.

### In this release
- Loader for the cabinet hardware (JVS I/O, wheel board, Banapass reader, dongle, store network)
- Offline Banapass cards with saved progress, card picker window, Start+Select pause with save & quit
- Controls window (keyboard, controllers, wheels), English fan translation, QR promo items, narrator off
- Steady full screen on Linux through gamescope
