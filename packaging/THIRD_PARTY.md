# Third-party software in this release

- **winetricks** (`third_party/winetricks`, Linux only) — LGPL-2.1-or-later, https://github.com/Winetricks/winetricks.
  Used only when your system has no winetricks, to install DirectX 9 (d3dx9_43, d3dx10_43, d3dcompiler_43),
  the Visual C++ 2010 runtime and DXVK into Arcade GDX's own Wine prefix. Those are downloaded on your PC
  from their official sources by winetricks; none of them ships with Arcade GDX.
- **cabextract** (`third_party/bin`, Linux only) — GPL-3.0-or-later, https://www.cabextract.org.uk.
  Copied from Ubuntu 22.04's package; winetricks needs it to unpack DirectX, and SteamOS has none.
- **certifi** — MPL-2.0, https://github.com/certifi/python-certifi. Certificates for the HTTPS downloads.
- **Qt for Python (PySide6)** — LGPL-3.0, https://www.qt.io/qt-for-python. Bundled by PyInstaller.
- **PyInstaller bootloader** — GPL-2.0 with the bootloader exception, https://pyinstaller.org.
- **MKDX-English-Mod** by Harmmmm and contributors — https://github.com/Harmmmm/MKDX-English-Mod.
  Not shipped: downloaded from its own repository on your PC when you pick English.
