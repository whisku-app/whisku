#!/usr/bin/env bash
# Publish a Whisku release that the apps' auto-update picks up (macOS + Windows).
#
#   scripts/release.sh             publish
#   scripts/release.sh --dry-run   run every check and the macOS build, but don't tag or publish
#
# Publishes the version in Resources/Info.plist (CFBundleShortVersionString), which must equal APP_VERSION
# in windows/src/main.cpp and have a "## v<version>" section in RELEASE_NOTES.md
# (used as the release notes). Run it on main, with everything committed and pushed. It:
#   1. builds Whisku.app here, signed with "Whisku Code Signing" (the certificate never leaves
#      this Mac; it is what lets updates keep macOS's Input Monitoring permission),
#   2. asks the installed Whisku (or Whiskerkey, its old name) whether it would accept this build as an update,
#   3. tags and pushes v<version>, and keeps the Mac program with its function names in dist/symbols/<version>/
#      for reading crash logs (the one in the zip has them stripped); .github/workflows/release.yml then builds
#      and tests the Windows .exe,
#   4. downloads that .exe and publishes the release with both files (only this script creates releases),
#   5. moves the Whisku.app it built to the Trash: a newer copy left here would make the installed
#      app offer "switch to the copy you already downloaded" instead of downloading the update.
set -euo pipefail
cd "$(dirname "$0")/.."

DRY_RUN=0
[ "${1:-}" = "--dry-run" ] && DRY_RUN=1
REPO="whisku-app/whisku"
APP="Whisku.app"
MAC_ZIP="dist/Whisku-macOS-universal.zip"
WIN_ASSET="Whisku-Windows-x64.exe"
die() { echo "release: $*" >&2; exit 1; }
# A dry run reports these problems instead of stopping, so it can still check the rest.
must() { if [ "$DRY_RUN" = 1 ]; then echo "release (dry run would stop here): $*" >&2; else die "$@"; fi; }

VERSION="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' Resources/Info.plist)"
WIN_VERSION="$(sed -n 's/.*APP_VERSION = L"\([^"]*\)".*/\1/p' windows/src/main.cpp)"
TAG="v$VERSION"
[ "$WIN_VERSION" = "$VERSION" ] || die "windows/src/main.cpp APP_VERSION ($WIN_VERSION) differs from Info.plist ($VERSION)"
[ -z "$(git status --porcelain)" ] || must "commit or stash your changes first"
[ "$(git rev-parse --abbrev-ref HEAD)" = "main" ] || die "release from the main branch"
git fetch -q origin main --tags
[ "$(git rev-parse HEAD)" = "$(git rev-parse origin/main)" ] || must "push main first (local and origin/main differ)"
if git rev-parse -q --verify "refs/tags/$TAG" >/dev/null; then die "tag $TAG already exists: bump the version first"; fi

# The program with its function names (build.sh strips the one that ships), kept once per version for crash logs.
SYMBOLS_DIR="dist/symbols/$VERSION"
[ ! -e "$SYMBOLS_DIR" ] || must "$SYMBOLS_DIR already exists: move it away if that build of $VERSION was never published"
KEEP_DIR="$(mktemp -d)"
trap 'rm -rf "$KEEP_DIR"' EXIT
uuids() { dwarfdump --uuid "$1" | awk '{print $2, $3}'; }

echo "==> Building $TAG for macOS"
WHISKU_NO_STRIP= WHISKU_KEEP_SYMBOLS="$KEEP_DIR/Whisku" ./build.sh
uuids "$KEEP_DIR/Whisku" > "$KEEP_DIR/uuids.txt"
[ "$(cat "$KEEP_DIR/uuids.txt")" = "$(uuids "$APP/Contents/MacOS/Whisku")" ] || die "the kept program's UUIDs differ from the app's"
# Read codesign's output first, then search it: piping into `grep -q` makes codesign die of a broken
# pipe once grep has its match, which `set -o pipefail` reports as a failure.
SIGN_INFO="$(codesign -dvv "$APP" 2>&1 || true)"
case "$SIGN_INFO" in
    *"Authority=Whisku Code Signing"*) ;;
    *) die "$APP is not signed with \"Whisku Code Signing\" (updates would lose Input Monitoring)" ;;
esac
# Ask the installed app itself (`--verify-update`, the same check its updater makes) whether it would
# install this build. That also covers a certificate change it was told to trust.
for INSTALLED in "/Applications/$APP" "/Applications/Whiskerkey.app"; do
    [ -d "$INSTALLED" ] || continue
    EXE="$INSTALLED/Contents/MacOS/$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$INSTALLED/Contents/Info.plist")"
    "$EXE" --verify-update "$APP" || die "$INSTALLED would refuse this build as an update"
done
mkdir -p dist
rm -f "$MAC_ZIP"
ditto -c -k --keepParent "$APP" "$MAC_ZIP"

# Release notes: this version's section of RELEASE_NOTES.md (a short, general summary in 中文 and English; the
# detailed CHANGELOG.md / CHANGELOG.en.md stay on this Mac).
section() {   # print the body of "## <tag>..." up to the next "## " heading
    awk -v tag="$2" '$0 ~ "^## " { if (found) exit; if ($0 == "## " tag || index($0, "## " tag " ") == 1) { found = 1; next } } found' "$1"
}
NOTES="$(section RELEASE_NOTES.md "$TAG")"
[ -n "$(echo "$NOTES" | tr -d '[:space:]')" ] || die "RELEASE_NOTES.md has no section for $TAG"
grep -q -i "^## $TAG .*unreleased" RELEASE_NOTES.md && die "RELEASE_NOTES.md: replace \"unreleased\" in the $TAG heading with the date"

if [ "$DRY_RUN" = 1 ]; then
    echo "==> Dry run OK: $TAG would be published with $MAC_ZIP ($(du -h "$MAC_ZIP" | cut -f1)) and these notes:"
    printf "%s\n" "$NOTES" | sed -n "1,12p"
    exit 0
fi

echo "==> Tagging $TAG"
git tag -a "$TAG" -m "Whisku $TAG"
git push -q origin "$TAG"
mkdir -p dist/symbols && mv "$KEEP_DIR" "$SYMBOLS_DIR" && echo "==> Kept the program with its function names in $SYMBOLS_DIR"

echo "==> Waiting for the Windows build"
SHA="$(git rev-parse HEAD)"
RUN=""
for _ in $(seq 1 30); do
    RUN="$(gh run list -R "$REPO" --workflow release.yml --limit 10 --json databaseId,headSha \
        -q "map(select(.headSha == \"$SHA\")) | .[0].databaseId // empty")"
    [ -n "$RUN" ] && break
    sleep 10
done
[ -n "$RUN" ] || die "the Windows release build did not start (check GitHub Actions)"
gh run watch "$RUN" -R "$REPO" --exit-status --interval 20 >/dev/null || die "the Windows release build failed: gh run view $RUN -R $REPO --log-failed"

WIN_DIR="dist/windows"
rm -rf "$WIN_DIR"
gh run download "$RUN" -R "$REPO" -n Whisku-Windows-x64 -D "$WIN_DIR"
WIN_EXE="$WIN_DIR/$WIN_ASSET"
[ "$(head -c 2 "$WIN_EXE")" = "MZ" ] || die "the downloaded Windows build is not a Windows program"
python3 -I -c 'import sys; sys.exit(0 if sys.argv[2].encode("utf-16-le") in open(sys.argv[1], "rb").read() else 1)' "$WIN_EXE" "$VERSION" \
    || die "the Windows build does not contain version $VERSION"

echo "==> Publishing the release"
if gh release view "$TAG" -R "$REPO" >/dev/null 2>&1; then die "a release for $TAG already exists"; fi
gh release create "$TAG" -R "$REPO" --verify-tag --latest --title "Whisku $TAG" --notes "$NOTES" "$MAC_ZIP" "$WIN_EXE"
ASSETS="$(gh release view "$TAG" -R "$REPO" --json assets -q '.assets[].name')"
grep -qx "$(basename "$MAC_ZIP")" <<<"$ASSETS" || die "the release has no macOS zip"
grep -qx "$WIN_ASSET" <<<"$ASSETS" || die "the release has no Windows exe"
echo "==> Published $TAG: https://github.com/$REPO/releases/tag/$TAG"
mv "$APP" "$HOME/.Trash/Whisku-$VERSION-build-$(date +%H%M%S).app" && echo "==> Moved the local $APP build to the Trash"
