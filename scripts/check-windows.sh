#!/usr/bin/env bash
# Builds the Windows app on this Mac with MinGW, to catch Windows build errors before pushing.
# It's a quick first check: the real build uses MSVC on GitHub Actions, which also runs the self-tests.
# Needs MinGW: brew install mingw-w64
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PREFIX=x86_64-w64-mingw32
if ! command -v "$PREFIX-g++" >/dev/null; then
    echo "MinGW isn't installed. Install it with: brew install mingw-w64" >&2
    exit 1
fi
OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
cd "$ROOT/windows"

# The same commands as the MinGW part of windows/build.bat: keep them in step.
"$PREFIX-windres" app.rc -O coff -o "$OUT/app_res.o"
"$PREFIX-g++" -std=c++17 -O2 -mwindows -municode -DUNICODE -D_UNICODE -static \
    src/main.cpp "$OUT/app_res.o" -o "$OUT/Whisku.exe" \
    -luser32 -lgdi32 -lgdiplus -ld3d11 -lshell32 -ladvapi32 -lwinhttp -lwtsapi32 -lbcrypt -lole32 -loleaut32 -lcomdlg32 -luuid -lcomctl32
echo "Windows build OK (MinGW)"
