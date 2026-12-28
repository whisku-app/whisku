#!/usr/bin/env bash
set -euo pipefail

# ./build.sh                Whisku.app (app.whisku), the real app
# ./build.sh --dev [copy]   a test copy that runs next to the installed Whisku with its own settings and
#                           permission: dev = "Whisku Dev.app" (the default), arch, test or promo, one per
#                           agent (see scripts/dev-copy.sh and Sources/DevBuild.swift)
ROOT="$(cd "$(dirname "$0")" && pwd)"
APP_NAME="Whisku"   # the executable's name, in every build
BUNDLE_ID="app.whisku"
BUNDLE_NAME="Whisku"
DEV_COPY=""
if [ "${1:-}" = "--dev" ]; then
    DEV_COPY="${2:-dev}"
    source "$ROOT/scripts/dev-copy.sh"
    dev_copy "$DEV_COPY" || exit 1
    BUNDLE_ID="$DEV_ID"
    BUNDLE_NAME="$DEV_NAME"
fi
APP_BUNDLE="$ROOT/${BUNDLE_NAME}.app"
CONTENTS="$APP_BUNDLE/Contents"
MACOS_DIR="$CONTENTS/MacOS"
RES_DIR="$CONTENTS/Resources"

echo "==> Building ${BUNDLE_NAME}.app..."
mkdir -p "$MACOS_DIR" "$RES_DIR"

cp "$ROOT/Resources/Info.plist" "$CONTENTS/Info.plist"
if [ -n "$DEV_COPY" ]; then
    PLIST="$CONTENTS/Info.plist"
    # The branch and commit it's built from, for Settings › About ("*" = with uncommitted changes).
    SOURCE="$(git -C "$ROOT" branch --show-current 2>/dev/null || true)"
    SOURCE="${SOURCE:-detached} $(git -C "$ROOT" rev-parse --short HEAD 2>/dev/null || echo unknown)"
    git -C "$ROOT" diff --quiet HEAD 2>/dev/null || SOURCE="$SOURCE*"
    /usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier $BUNDLE_ID" -c "Set :CFBundleName $BUNDLE_NAME" \
        -c "Set :CFBundleDisplayName $BUNDLE_NAME" -c "Add :WhiskuDevBuild bool true" \
        -c "Add :WhiskuDevCopy string $DEV_COPY" -c "Add :WhiskuDevSlot integer $DEV_SLOT" \
        -c "Add :WhiskuDevSource string $SOURCE" "$PLIST"
fi

# The license texts, shown in Settings › About › Licenses.
cp "$ROOT/LICENSE" "$ROOT/LICENSE-MIT" "$RES_DIR/"

if [ -f "$ROOT/Resources/AppIcon.icns" ]; then
    cp "$ROOT/Resources/AppIcon.icns" "$RES_DIR/AppIcon.icns"
else
# Generate cute black cat AppIcon.icns using Python + iconutil
python3 - <<'PYEOF' "$RES_DIR"
import os, subprocess, sys
from PIL import Image, ImageDraw

res_dir = sys.argv[1]
iconset = os.path.join(res_dir, "AppIcon.iconset")
os.makedirs(iconset, exist_ok=True)

def make_icon(size):
    img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    s = size / 512.0

    # Rounded macOS squircle background (warm soft cream)
    pad = int(28 * s)
    rad = int(112 * s)
    d.rounded_rectangle([pad, pad, size - pad, size - pad], radius=rad, fill=(244, 242, 234, 255))

    # Matte black cat ears
    black = (22, 22, 26, 255)
    d.polygon([
        (118*s, 238*s), (132*s, 96*s), (222*s, 178*s)
    ], fill=black)
    d.polygon([
        (394*s, 238*s), (380*s, 96*s), (290*s, 178*s)
    ], fill=black)

    # Rounded head + upper shoulders
    d.ellipse([104*s, 152*s, 408*s, 398*s], fill=black)
    d.rounded_rectangle([140*s, 310*s, 372*s, 484*s], radius=int(72*s), fill=black)

    # Signature chartreuse eyes
    lime = (202, 242, 64, 255)
    d.ellipse([160*s, 232*s, 238*s, 298*s], fill=lime)
    d.ellipse([274*s, 232*s, 352*s, 298*s], fill=lime)

    # Vertical dark pupils
    d.ellipse([190*s, 244*s, 212*s, 286*s], fill=black)
    d.ellipse([300*s, 244*s, 322*s, 286*s], fill=black)

    # Delicate whiskers
    wcol = (225, 228, 232, 200)
    lw = max(1, int(4*s))
    for dy, tilt in [(0, -8), (18, 0), (36, 10)]:
        d.line([(132*s, (306+dy)*s), (76*s, (300+dy+tilt)*s)], fill=wcol, width=lw)
        d.line([(380*s, (306+dy)*s), (436*s, (300+dy+tilt)*s)], fill=wcol, width=lw)

    # Mini keyboard hint at bottom
    d.rounded_rectangle([118*s, 412*s, 394*s, 466*s], radius=int(14*s), fill=(30, 30, 34, 255))
    d.rounded_rectangle([128*s, 420*s, 174*s, 440*s], radius=int(5*s), fill=(246, 176, 39, 255))
    for i in range(5):
        x0 = (182 + i * 38) * s
        d.rounded_rectangle([x0, 420*s, x0 + 30*s, 440*s], radius=int(5*s), fill=(244, 242, 236, 255))
    d.rounded_rectangle([168*s, 444*s, 336*s, 458*s], radius=int(5*s), fill=(244, 242, 236, 255))
    d.rounded_rectangle([344*s, 444*s, 384*s, 458*s], radius=int(5*s), fill=(246, 176, 39, 255))

    return img

for sz in [16, 32, 128, 256, 512]:
    make_icon(sz).save(os.path.join(iconset, f"icon_{sz}x{sz}.png"))
    make_icon(sz * 2).save(os.path.join(iconset, f"icon_{sz}x{sz}@2x.png"))

subprocess.run(["iconutil", "-c", "icns", iconset, "-o", os.path.join(res_dir, "AppIcon.icns")], check=True)
import shutil
shutil.rmtree(iconset)
PYEOF
fi

SWIFT_SOURCES=(
    "$ROOT/Sources/Localization.swift"
    "$ROOT/Sources/Strings.swift"
    "$ROOT/Sources/KeyMap.swift"
    "$ROOT/Sources/InputEngine.swift"
    "$ROOT/Sources/CatPhysics.swift"
    "$ROOT/Sources/Grooming.swift"
    "$ROOT/Sources/FrameScheduler.swift"
    "$ROOT/Sources/CatRenderer.swift"
    "$ROOT/Sources/OverlayWindow.swift"
    "$ROOT/Sources/AppDelegate.swift"
    "$ROOT/Sources/AudioOutputMonitor.swift"
    "$ROOT/Sources/CatLink.swift"
    "$ROOT/Sources/CatLinkController.swift"
    "$ROOT/Sources/ClaudeCodeAlerts.swift"
    "$ROOT/Sources/SessionNames.swift"
    "$ROOT/Sources/BreakReminder.swift"
    "$ROOT/Sources/KuroCatMigration.swift"
    "$ROOT/Sources/DevBuild.swift"
    "$ROOT/Sources/SettingsWindow.swift"
    "$ROOT/Sources/FullScreenWatcher.swift"
    "$ROOT/Sources/RenderBenchmark.swift"
    "$ROOT/Sources/LookFile.swift"
    "$ROOT/Sources/BuiltinLooks.swift"
    "$ROOT/Sources/LookPaint.swift"
    "$ROOT/Sources/LookPreview.swift"
    "$ROOT/Sources/LookLibrary.swift"
    "$ROOT/Sources/Canvas.swift"
    "$ROOT/Sources/GPUCanvas.swift"
    "$ROOT/Sources/LookPictures.swift"
    "$ROOT/Sources/LookLoader.swift"
    "$ROOT/Sources/LookFallback.swift"
    "$ROOT/Sources/GPUCompare.swift"
    "$ROOT/Sources/GPULoadTest.swift"
    "$ROOT/Sources/main.swift"
)

COMMON_FLAGS=(
    -swift-version 5
    -O
    -Xlinker -dead_strip    # leave out code nothing calls, as Xcode's release builds do
    -framework AppKit
    -framework SwiftUI
    -framework CoreGraphics
    -framework QuartzCore
    -framework Metal
    -framework MetalPerformanceShaders
    -framework IOKit
    -framework CoreAudio
    -framework CryptoKit
    -framework Carbon
    -framework ApplicationServices
)

TMP_BIN_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_BIN_DIR"' EXIT

echo "==> Compiling arm64 slice..."
swiftc "${COMMON_FLAGS[@]}" -target arm64-apple-macos13.0 "${SWIFT_SOURCES[@]}" -o "$TMP_BIN_DIR/${APP_NAME}_arm64"

echo "==> Compiling x86_64 (Intel) slice..."
swiftc "${COMMON_FLAGS[@]}" -target x86_64-apple-macos13.0 "${SWIFT_SOURCES[@]}" -o "$TMP_BIN_DIR/${APP_NAME}_x86_64"

echo "==> Creating Universal binary (arm64 + x86_64)..."
lipo -create "$TMP_BIN_DIR/${APP_NAME}_arm64" "$TMP_BIN_DIR/${APP_NAME}_x86_64" -output "$MACOS_DIR/$APP_NAME"
lipo -info "$MACOS_DIR/$APP_NAME"

# Take out the function names, as Xcode's release builds do: they are about a third of the program, and only
# crash logs need them. Every build is stripped, test copies too, so the checks test what ships.
# WHISKU_KEEP_SYMBOLS=<file> keeps a copy with the names first (scripts/release.sh, for reading crash logs).
# WHISKU_NO_STRIP=1 leaves the names in, for profiling a test copy: `WHISKU_NO_STRIP=1 scripts/dev.sh arch`.
if [ -n "${WHISKU_KEEP_SYMBOLS:-}" ]; then
    cp "$MACOS_DIR/$APP_NAME" "$WHISKU_KEEP_SYMBOLS"
fi
if [ "${WHISKU_NO_STRIP:-}" != 1 ]; then
    strip "$MACOS_DIR/$APP_NAME"
fi

# Keep a consistent signing identity across builds so macOS keeps the Input Monitoring grant.
# (Ported from upstream v1.3.4.) Order of preference:
#   1. $WHISKU_SIGN_IDENTITY
#   2. Developer ID Application certificate in the keychain
#   3. Self-signed "Whisku Code Signing" certificate (create once: scripts/create-macos-signing-cert.sh)
#   4. Apple Development certificate
#   5. Ad-hoc (last resort: permission is lost on every rebuild)
SIGN_IDENTITY="${WHISKU_SIGN_IDENTITY:-}"
if [ -z "$SIGN_IDENTITY" ]; then
    SIGN_IDENTITY="$(security find-identity -v -p codesigning 2>/dev/null | awk -F'"' '/Developer ID Application:/{print $2; exit}')"
fi
if [ -z "$SIGN_IDENTITY" ]; then
    if security find-identity -p codesigning 2>/dev/null | grep -q '"Whisku Code Signing"'; then
        SIGN_IDENTITY="Whisku Code Signing"
    fi
fi
if [ -z "$SIGN_IDENTITY" ]; then
    SIGN_IDENTITY="$(security find-identity -v -p codesigning 2>/dev/null | awk -F'"' '/Apple Development:/{print $2; exit}')"
fi

if [ -n "$SIGN_IDENTITY" ]; then
    echo "==> Signing with stable certificate: $SIGN_IDENTITY"
    codesign --force --deep --sign "$SIGN_IDENTITY" --identifier "$BUNDLE_ID" "$APP_BUNDLE"
else
    echo "==> WARNING: no stable signing certificate found — signing ad-hoc." >&2
    echo "    Input Monitoring must be re-enabled after EVERY rebuild." >&2
    echo "    Run scripts/create-macos-signing-cert.sh once to fix this." >&2
    codesign --force --deep --sign - --identifier "$BUNDLE_ID" "$APP_BUNDLE"
fi
echo "==> Designated requirement (what macOS uses to recognise Whisku across rebuilds):"
codesign -d -r- "$APP_BUNDLE" 2>&1 | grep -i designated || true

echo "==> Built successfully: $APP_BUNDLE"
