#!/bin/sh
# Arcade GDX — Mario Kart Arcade GP DX on Linux. Run with no options for the Arcade GDX window.
HERE="$(cd "$(dirname "$0")" && pwd)"
export ARCADEGDX_INSTALL="$HERE"
export ARCADEGDX_LAUNCHER="$HERE/ArcadeGDX.sh"
exec "$HERE/bin/agdx/agdx" "$@"
