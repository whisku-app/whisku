#!/usr/bin/env bash
# Keyboard pixel check: the current keyboard drawing against REFERENCE's (every keyboard style, labels on/off,
# 1x/2x, lit keys). Only the keyboard is drawn, not the rest of the cat. Allows at most 1 per color channel.
# Never launches the app or changes settings.
#   bash scripts/check-keyboard.sh [folder]   (a failing frame is saved there; in a new temporary folder otherwise)
#
# If the keyboard's look changes on purpose, this check fails. Then:
#   1. In that change, set REFERENCE to "" below: the check is skipped and says so.
#   2. Right after the change is on main, set REFERENCE to that main commit (it has the new look).
# If the reference version's drawing no longer compiles against today's code, set REFERENCE to a newer commit on
# main where this check passed (its keyboard looks the same). Use commits on main or release tags only: a commit
# on another branch may be gone after a squash merge.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REFERENCE=d98bd3784a120e88915cb64dec85a73d06e52b81   # v1.4.4
if [ -z "$REFERENCE" ]; then
    SKIPPED="no reference set (the keyboard's look is changing on purpose): once this is on main, set REFERENCE to that commit (see the top of scripts/check-keyboard.sh)"
    echo "SKIPPED: $SKIPPED"
    # On GitHub Actions, also a warning on the run's page, so step 2 isn't forgotten.
    if [ -n "${GITHUB_ACTIONS:-}" ]; then echo "::warning title=Keyboard check skipped::$SKIPPED"; fi
    exit 0
fi
NAME="$(git -C "$ROOT" describe --tags --exact-match "$REFERENCE" 2>/dev/null || git -C "$ROOT" rev-parse --short "$REFERENCE")"
CHECK_DIR="$(mktemp -d)"
trap 'rm -rf "$CHECK_DIR"' EXIT
python3 - "$ROOT" "$CHECK_DIR" "$REFERENCE" <<'PY'
from pathlib import Path
import re, subprocess, sys
root, out, reference = Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3]
# Rename every whole-word CatRenderer: the renderer refers to itself, and CatPhysics calls the current one.
physics = re.sub(r'\bCatRenderer\b', 'CurrentRenderer', (root/'Sources/CatPhysics.swift').read_text().replace('private(set) ', ''))
(out/'CatPhysics.swift').write_text(physics)
old = subprocess.check_output(['git', '-C', str(root), 'show', f'{reference}:Sources/CatRenderer.swift'], text=True)
# v1.4.4 wrote its text as tr("中文", "English"); keep the English (only the permission pill, not drawn here).
old = re.sub(r'\btr\("(?:[^"\\]|\\.)*",\s*("(?:[^"\\]|\\.)*")\)', r'\1', old)
for name, source in [('ReferenceRenderer', old), ('CurrentRenderer', (root/'Sources/CatRenderer.swift').read_text())]:
    source = re.sub(r'\bCatRenderer\b', name, source).replace('CatSettings.shared', 'RenderSettings.shared')
    if name == 'ReferenceRenderer':
        source = re.sub(r'\bCatHitZone\b', 'ReferenceCatHitZone', source)
    # The check calls the keyboard drawing on its own.
    if source.count('private static func drawKeyboard(') != 1:
        sys.exit(f'check-keyboard: {name} has no single "private static func drawKeyboard(": update tests/keyboard/main.swift')
    source = source.replace('private static func drawKeyboard(', 'static func drawKeyboard(')
    (out/(name + '.swift')).write_text(source)
# The reference version's coat artwork, which its renderer draws the Shorthair and Orange & white with (today they're
# looks); an empty one if it had none.
try:
    coats = subprocess.check_output(['git', '-C', str(root), 'show', f'{reference}:Sources/CoatPatterns.swift'], text=True, stderr=subprocess.DEVNULL)
except subprocess.CalledProcessError:
    coats = ''
(out/'CoatPatterns.swift').write_text(coats)
PY
swiftc -O -module-cache-path "$CHECK_DIR/cache" \
    "$ROOT/Sources/Localization.swift" "$ROOT/Sources/Strings.swift" "$ROOT/Sources/KeyMap.swift" "$ROOT/Sources/InputEngine.swift" \
    "$CHECK_DIR/CoatPatterns.swift" "$ROOT/Sources/LookFile.swift" "$ROOT/Sources/BuiltinLooks.swift" "$ROOT/Sources/LookPaint.swift" "$ROOT/Sources/Canvas.swift" "$ROOT/Sources/GPUCanvas.swift" "$ROOT/Sources/LookPictures.swift" "$ROOT/Sources/LookFallback.swift" "$CHECK_DIR/CatPhysics.swift" "$ROOT/Sources/Grooming.swift" "$CHECK_DIR/ReferenceRenderer.swift" "$CHECK_DIR/CurrentRenderer.swift" \
    "$ROOT/tests/keyboard/main.swift" -o "$CHECK_DIR/check" \
    -framework AppKit -framework CoreGraphics -framework QuartzCore -framework IOKit -framework ApplicationServices
# Failing frames go to the given folder, or to a new temporary one that is kept only if the check fails.
OUT="${1:-}"
if [ -z "$OUT" ]; then TEMP="${TMPDIR:-/tmp}"; OUT="$(mktemp -d "${TEMP%/}/keyboard-check.XXXXXX")"; fi
if "$CHECK_DIR/check" "$OUT" "$NAME"; then
    if [ -z "${1:-}" ]; then rm -rf "$OUT"; fi
else
    exit 1
fi
