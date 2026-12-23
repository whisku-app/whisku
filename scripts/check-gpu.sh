#!/usr/bin/env bash
# The GPU drawing (Metal) against Core Graphics: every look-preview pose of a set of looks, drawn both ways
# (`Whisku --gpu-check`). Skips where there's no Metal.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CHECK_DIR="$(mktemp -d)"
trap 'rm -rf "$CHECK_DIR"' EXIT
SRCS=()
while IFS= read -r f; do SRCS+=("$ROOT/$f"); done < <(sed -n '/SWIFT_SOURCES=(/,/)/p' "$ROOT/build.sh" | grep -o 'Sources/[A-Za-z]*\.swift')
swiftc -O -swift-version 5 -target "$(uname -m)-apple-macos13.0" -module-cache-path "$CHECK_DIR/cache" "${SRCS[@]}" -o "$CHECK_DIR/whisku-gpu-check" >/dev/null 2>&1 \
  || { echo "FAIL: could not build"; exit 1; }
cd "$ROOT"
"$CHECK_DIR/whisku-gpu-check" --gpu-check none shared/looks/shorthair.whiskulook shared/looks/orangeWhite.whiskulook \
  tests/looks-bench/max-fill-black.whiskulook tests/looks-bench/head6-alpha-black.whiskulook \
  tests/looks-bench/comb-all-black.whiskulook tests/looks/ok-everything.whiskulook
