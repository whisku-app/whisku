#!/usr/bin/env bash
# Plays whole grooming sessions through the cat's real motion, frame by frame (tests/grooming/main.swift): nothing jumps,
# the paw waits for the tongue, every session ends at rest, and any input stops it. It also counts the yawns
# in many idle pauses. No app is launched.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CHECK_DIR="$(mktemp -d)"
trap 'rm -rf "$CHECK_DIR"' EXIT
SRCS=()
while IFS= read -r f; do SRCS+=("$ROOT/$f"); done < <(sed -n '/SWIFT_SOURCES=(/,/)/p' "$ROOT/build.sh" | grep -o 'Sources/[A-Za-z]*\.swift' | grep -v main.swift)
swiftc -Onone -j "$(sysctl -n hw.ncpu)" -suppress-warnings -swift-version 5 -target "$(uname -m)-apple-macos13.0" \
  "${SRCS[@]}" "$ROOT/tests/grooming/main.swift" -o "$CHECK_DIR/check"
"$CHECK_DIR/check"
