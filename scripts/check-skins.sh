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
  # The Siamese mask's middle is filled on purpose (its cream showed through as a dot), as on Windows and the website.
  mask='endCenter: .zero, endRadius: 31,\n                    options: []\n                )\n'
  assert source.count(mask)==1
  source=source.replace(mask,mask+'                ctx.setFillColor(siamesePoint.cgColor)\n                ctx.fillEllipse(in: CGRect(x: -3, y: -3, width: 6, height: 6))\n')
  # The tucked hind paws got two toe lines each on purpose, the same lines as in the current renderer.
  arc_end='            ctx.addArc(center: CGPoint(x: 26.5, y: 8.5), radius: 7.5, startAngle: 0.25, endAngle: .pi - 0.25, clockwise: false)\n            ctx.strokePath()\n        }\n'
  current=(root/'Sources/CatRenderer.swift').read_text()
  start=current.index(arc_end)+len(arc_end); toes=current[start:current.index('        ctx.strokePath()\n',start)+len('        ctx.strokePath()\n')]
  assert 'toe lines' in toes and source.count(arc_end)==1
  source=source.replace(arc_end,arc_end+toes)
  # The resting front legs changed on purpose (their colors fade in from the chest between their two lines, which
  # start lower): the legacy renderer draws them with the current code, so the rest of the cat must still match.
  fn='private static func drawIdleFrontLeg'; fn_end='\n    }\n'; doc='    /// Signature tucked sitting front legs'
  legs=current[current.index('    // MARK: - Sitting front legs'):]; legs=legs[:legs.index(fn_end,legs.index(fn))+len(fn_end)]
  at=source.index(doc); end=source.index(fn_end,source.index(fn))+len(fn_end)
  assert source.count(doc)==1 and at<source.index(fn) and source.count('y: seatY - 30)')==2
  stubs=('    private static let drawingLook: LookPaint? = nil\n'
         '    private static func lookColor(_ key: LookColorKey) -> NSColor? { nil }\n'
         '    private static func siameseLine(_ alpha: CGFloat = 0.88) -> NSColor { siameseOutline.withAlphaComponent(alpha) }\n'
         '    private static func clipToLimb(_ ctx: CGContext, outline: CGPath, paw: CGRect) {}\n')
  source=source[:at]+stubs+legs+source[end:]
  source=source.replace('y: seatY - 30)','y: seatY - 33.5)')
 # The drawing functions take a Canvas (Core Graphics or the GPU) since the GPU renderer; the legacy copy too, so
 # the current code put into it above fits. A CGContext is a Canvas, so the legacy drawing is unchanged.
 if name=='LegacyRenderer':source=re.sub(r'\b(in|_) ctx: CGContext\b',r'\1 ctx: Canvas',source).replace('NSGraphicsContext(cgContext: ctx,','NSGraphicsContext(cgContext: ctx.cgContext!,')
 (out/(name+'.swift')).write_text(source)
# The legacy renderer's own coat artwork (today the Shorthair and Orange & white are looks).
(out/'CoatPatterns.swift').write_text(subprocess.check_output(['git','-C',str(root),'show','be51bdcd8fd43fb5ac07ab330a5ac98241fad3ef:Sources/CoatPatterns.swift'],text=True))
PY
swiftc -module-cache-path "$CHECK_DIR/cache" \
 "$ROOT/Sources/Localization.swift" "$ROOT/Sources/Strings.swift" "$ROOT/Sources/KeyMap.swift" "$ROOT/Sources/InputEngine.swift" "$CHECK_DIR/CoatPatterns.swift" "$ROOT/Sources/LookFile.swift" "$ROOT/Sources/BuiltinLooks.swift" "$ROOT/Sources/LookPaint.swift" "$ROOT/Sources/Canvas.swift" "$ROOT/Sources/GPUCanvas.swift" "$ROOT/Sources/LookPictures.swift" "$ROOT/Sources/LookFallback.swift" \
 "$CHECK_DIR/CatPhysics.swift" "$ROOT/Sources/Grooming.swift" "$CHECK_DIR/LegacyRenderer.swift" "$CHECK_DIR/CurrentRenderer.swift" \
 "$ROOT/tests/skins/main.swift" -o "$CHECK_DIR/check" \
 -framework AppKit -framework CoreGraphics -framework QuartzCore -framework IOKit -framework ApplicationServices
"$CHECK_DIR/check" "${1:-$CHECK_DIR}"
