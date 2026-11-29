#!/usr/bin/env bash
# Keyboard pixel check: the current renderer against v1.4.4 (every keyboard style, labels on/off, 1x/2x, lit
# keys). Allows at most 1 per color channel. Never launches the app or changes settings.
#   bash scripts/check-keyboard.sh [folder]   (a failing frame is saved there; a temporary folder otherwise)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CHECK_DIR="$(mktemp -d)"
trap 'rm -rf "$CHECK_DIR"' EXIT
# v1.4.4 (on main). Its keyboard drawing is the one every later version must keep.
REFERENCE=d98bd3784a120e88915cb64dec85a73d06e52b81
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
    (out/(name + '.swift')).write_text(source)
PY
swiftc -O -module-cache-path "$CHECK_DIR/cache" \
    "$ROOT/Sources/Localization.swift" "$ROOT/Sources/Strings.swift" "$ROOT/Sources/KeyMap.swift" "$ROOT/Sources/InputEngine.swift" \
    "$ROOT/Sources/CoatPatterns.swift" "$CHECK_DIR/CatPhysics.swift" "$CHECK_DIR/ReferenceRenderer.swift" "$CHECK_DIR/CurrentRenderer.swift" \
    "$ROOT/tests/keyboard/main.swift" -o "$CHECK_DIR/check" \
    -framework AppKit -framework CoreGraphics -framework QuartzCore -framework IOKit -framework ApplicationServices
"$CHECK_DIR/check" "${1:-$CHECK_DIR}"
