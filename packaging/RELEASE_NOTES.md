**Mario Kart Arcade GP DX 1.18.16 on Linux and Windows, without TeknoParrot.** No game files included: you need your own dump.

| Download | For |
| --- | --- |
| `ArcadeGDX-v*-Linux-x64.tar.gz` | Linux (unpack, run `ArcadeGDX.sh`) |
| `ArcadeGDX-v*-Linux-x64.AppImage` | Linux, single file |
| `ArcadeGDX-v*-Windows-x64.zip` | Windows 10/11 (experimental, untested on real Windows) |

Open **ArcadeGDX**, pick your game folder, press **Build**, then **Play**. Or install it from RecompLauncher.
Linux needs `wine`, `winetricks` and `cabextract` (`gamescope` optional). See the README for everything else.

### Fixed in 1.0.1
- The Banapass window now opens on the **Card Validation** screen ("Please scan the card now") and the
  chosen card logs in right there. Before, the card reached the game too early and was ignored, so the
  timer ran out and the game said it couldn't sell a Banapassport.

### In this release
- Loader for the cabinet hardware (JVS I/O, wheel board, Banapass reader, dongle, store network)
- Offline Banapass cards with saved progress, card picker window, Start+Select pause with save & quit
- Controls window (keyboard, controllers, wheels), English fan translation, QR promo items, narrator off
- Steady full screen on Linux through gamescope
