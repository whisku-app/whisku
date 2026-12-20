#!/usr/bin/env bash
# Native renderer regression and action sheets; never launches the app or changes settings.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
CHECK_DIR="$(mktemp -d)"
trap 'rm -rf "$CHECK_DIR"' EXIT
python3 "$ROOT/scripts/generate-coat-patterns.py" --check
python3 - "$ROOT" "$CHECK_DIR" <<'PY'
from pathlib import Path
import re,subprocess,sys
root,out=map(Path,sys.argv[1:])
# Rename every whole-word CatRenderer: the renderer refers to itself, and CatPhysics calls the current one.
p=re.sub(r'\bCatRenderer\b','CurrentRenderer',(root/'Sources/CatPhysics.swift').read_text().replace('private(set) ',''))
(out/'CatPhysics.swift').write_text(p)
for name,source in [('LegacyRenderer',subprocess.check_output(['git','-C',str(root),'show','be51bdcd8fd43fb5ac07ab330a5ac98241fad3ef:Sources/CatRenderer.swift'],text=True)),('CurrentRenderer',(root/'Sources/CatRenderer.swift').read_text())]:
 source=re.sub(r'\bCatRenderer\b',name,source).replace('CatSettings.shared','RenderSettings.shared')
 if name=='LegacyRenderer':source=source.replace('CatHitZone','LegacyCatHitZone')
 # Classic black's leg lines changed color on purpose (mint to gray); the rest of the cat must still match.
 if name=='LegacyRenderer':
  mint='NSColor(calibratedRed: 0.82, green: 0.92, blue: 0.89, alpha: 0.76)'
  assert source.count(mint)==1
  source=source.replace(mint,'NSColor(calibratedRed: 154.0 / 255, green: 160.0 / 255, blue: 166.0 / 255, alpha: 1)')
  # The tucked hind paws got two toe lines each on purpose, the same lines as in the current renderer.
  arc_end='            ctx.addArc(center: CGPoint(x: 26.5, y: 8.5), radius: 7.5, startAngle: 0.25, endAngle: .pi - 0.25, clockwise: false)\n            ctx.strokePath()\n        }\n'
  current=(root/'Sources/CatRenderer.swift').read_text()
  start=current.index(arc_end)+len(arc_end); toes=current[start:current.index('        ctx.strokePath()\n',start)+len('        ctx.strokePath()\n')]
  assert 'toe lines' in toes and source.count(arc_end)==1
  source=source.replace(arc_end,arc_end+toes)
  # The resting front legs' own colors lie between their two lines on purpose, as in the current renderer.
  fn='private static func drawIdleFrontLeg'; sign_line='        let sign: CGFloat = isLeft ? -1.0 : 1.0\n'
  cur_fn=current[current.index(fn):]; prelude=cur_fn[cur_fn.index(sign_line)+len(sign_line):cur_fn.index('        ctx.saveGState()\n')]
  at=source.index(sign_line,source.index(fn))+len(sign_line); source=source[:at]+prelude+source[at:]
  box='            let legRect = CGRect(x: bottom.x - 7.5, y: top.y, width: 15.0, height: bottom.y - top.y + 1.0)\n            let legPath = CGPath(roundedRect: legRect, cornerWidth: 6.5, cornerHeight: 6.5, transform: nil)\n            ctx.saveGState()\n            ctx.addPath(legPath)\n'
  doc='    /// Signature tucked sitting front legs'
  helpers=current[current.index('    // MARK: - Sitting front legs'):current.index(doc)]
  assert 'func between' in prelude and source.count(box)==1 and source.count(doc)==1 and 'func idleLegEdges' in helpers
  source=source.replace(doc,helpers+doc)
  source=source.replace(box,'            ctx.saveGState()\n            ctx.addPath(between(downTo: bottom.y + 6))\n')
 (out/(name+'.swift')).write_text(source)
PY
swiftc -module-cache-path "$CHECK_DIR/cache" \
 "$ROOT/Sources/Localization.swift" "$ROOT/Sources/Strings.swift" "$ROOT/Sources/KeyMap.swift" "$ROOT/Sources/InputEngine.swift" "$ROOT/Sources/CoatPatterns.swift" "$ROOT/Sources/LookFile.swift" "$ROOT/Sources/LookPaint.swift" \
 "$CHECK_DIR/CatPhysics.swift" "$CHECK_DIR/LegacyRenderer.swift" "$CHECK_DIR/CurrentRenderer.swift" \
 "$ROOT/tests/skins/main.swift" -o "$CHECK_DIR/check" \
 -framework AppKit -framework CoreGraphics -framework QuartzCore -framework IOKit -framework ApplicationServices
"$CHECK_DIR/check" "${1:-$CHECK_DIR}"
