# Builds the Windows release: dist\ArcadeGDX-v<ver>-Windows-x64.zip
# Needs Python 3 and hook\out\bngrw.dll + mkdxinput.exe (built with MinGW on Linux, or by the CI).
$ErrorActionPreference = "Stop"
Set-Location (Join-Path $PSScriptRoot "..")
$ver = (Select-String -Path agdx\paths.py -Pattern 'VERSION = "(.+?)"').Matches[0].Groups[1].Value
python -m pip install --quiet pyinstaller PySide6-Essentials
if (Test-Path build\pyi) { Remove-Item -Recurse -Force build\pyi }
if (Test-Path dist\ArcadeGDX) { Remove-Item -Recurse -Force dist\ArcadeGDX }
python -m PyInstaller --noconfirm --clean --name ArcadeGDX --onedir --windowed --icon packaging\arcadegdx.ico `
  --workpath build\pyi --distpath build\pyi\dist --collect-submodules agdx --exclude-module tkinter run.py
$r = "dist\ArcadeGDX"
New-Item -ItemType Directory -Force -Path "$r\hook" | Out-Null
Copy-Item -Recurse build\pyi\dist\ArcadeGDX\* $r
Copy-Item hook\out\bngrw.dll, hook\out\mkdxinput.exe, hook\mkdxhook.ini "$r\hook\"
Copy-Item recomplauncher.json, README.md, LICENSE $r
Copy-Item -Recurse docs $r
Compress-Archive -Path "$r\*" -DestinationPath "dist\ArcadeGDX-v$ver-Windows-x64.zip" -Force
Get-ChildItem dist
