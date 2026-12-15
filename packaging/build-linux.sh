#!/bin/bash
# Builds the Linux release: dist/ArcadeGDX-<ver>-Linux-x64.tar.gz and .AppImage
# Needs: python3 with pip, MinGW (or a prebuilt hook/out), curl. Run from the repository root.
set -euo pipefail
cd "$(dirname "$0")/.."
VER=$(python3 -c "import re;print(re.search(r'VERSION = \"(.+?)\"', open('agdx/paths.py').read()).group(1))")
[ -f hook/out/bngrw.dll ] || hook/build.sh
python3 -m pip install --quiet ${PIP_EXTRA:-} pyinstaller PySide6-Essentials certifi
rm -rf build/pyi dist/ArcadeGDX
python3 -m PyInstaller --noconfirm --clean --name agdx --onedir --workpath build/pyi --distpath build/pyi/dist \
  --collect-submodules agdx --collect-data certifi --hidden-import certifi --exclude-module tkinter run.py
# Qt's platform plugins must be there, or the windows can't open (PyInstaller drops them silently when
# QtCore can't load on the build machine, as happened up to 1.0.9)
P=build/pyi/dist/agdx/_internal/PySide6/Qt/plugins/platforms
for f in libqxcb.so libqwayland.so; do
  [ -f "$P/$f" ] || { echo "ERROR: $P/$f is missing (Qt platform plugin)"; exit 1; }
done
R=dist/ArcadeGDX
mkdir -p "$R/bin" "$R/hook" "$R/third_party"
cp -r build/pyi/dist/agdx "$R/bin/agdx"
cp hook/out/bngrw.dll hook/out/mkdxinput.exe hook/mkdxhook.ini "$R/hook/"
cp packaging/ArcadeGDX.sh packaging/AppRun packaging/arcadegdx.desktop packaging/arcadegdx.png "$R/"
cp recomplauncher.json README.md LICENSE "$R/"
cp -r docs "$R/"
curl -fsSL https://raw.githubusercontent.com/Winetricks/winetricks/master/src/winetricks -o "$R/third_party/winetricks"
cp packaging/THIRD_PARTY.md "$R/third_party/README.md"
# cabextract for winetricks (SteamOS has none and can't install it easily, #30 #31)
if command -v cabextract >/dev/null; then
  mkdir -p "$R/third_party/bin/lib"; cp "$(command -v cabextract)" "$R/third_party/bin/cabextract.real"
  for l in $(ldd "$(command -v cabextract)" | awk '/=> \// {print $3}' | grep -v -E '/(libc|libm|libdl|libpthread|ld-linux)[.-]'); do
    cp -L "$l" "$R/third_party/bin/lib/"; done
  printf '#!/bin/sh\nD="$(dirname "$(readlink -f "$0")")"\nLD_LIBRARY_PATH="$D/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" exec "$D/cabextract.real" "$@"\n' > "$R/third_party/bin/cabextract"
  chmod +x "$R/third_party/bin/cabextract" "$R/third_party/bin/cabextract.real"; ls -la "$R/third_party/bin" "$R/third_party/bin/lib"
fi
chmod +x "$R/ArcadeGDX.sh" "$R/AppRun" "$R/third_party/winetricks"
tar -C dist -czf "dist/ArcadeGDX-v$VER-Linux-x64.tar.gz" ArcadeGDX
if [ "${NO_APPIMAGE:-0}" != 1 ]; then
  [ -x build/appimagetool ] || { curl -fsSL -o build/appimagetool \
    https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage; chmod +x build/appimagetool; }
  ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 build/appimagetool --no-appstream "$R" "dist/ArcadeGDX-v$VER-Linux-x64.AppImage"
fi
ls -la dist
