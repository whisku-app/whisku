#!/usr/bin/env bash
# The GPU drawing (Metal) against Core Graphics, in every look-preview pose (`Whisku --gpu-check`): each body part
# painted on its own (its paint must land in the same place), then a set of whole looks (frames must match apart from
# edge smoothing), and what happens when the GPU fails (simulated). Skips where there is no Metal.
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
  tests/looks-bench/comb-all-black.whiskulook tests/looks-bench/head-rim-black.whiskulook tests/looks/ok-everything.whiskulook \
  | tee "$CHECK_DIR/gpu-check.txt"
grep -q "^SKIP" "$CHECK_DIR/gpu-check.txt" && exit 0
# When the GPU fails: each failure simulated in a real cat window (3 seconds each). The GPU must be given up only where
# it keeps failing, Core Graphics must keep drawing, the look must keep its paint, no pictures made on the main thread.
# Every mode runs even if one fails, so a report shows them all.
failed=0
for mode in none startup texture command drawable; do
  WHISKU_GPU=1 WHISKU_GPU_FAIL=$mode "$CHECK_DIR/whisku-gpu-check" --gpu-fallback-selftest tests/looks/ok-everything.whiskulook \
    | grep -E "^(PASS|FAIL|NOTE|ALL PASS|[0-9]+ FAILED|      GPU ticks)" || failed=1
done
exit $failed
