#!/usr/bin/env bash
# Build "Whisku Dev" from this folder, install it as /Applications/Whisku Dev.app and start it.
#
# Whisku Dev (app.whisku.dev) runs next to the installed Whisku, so a new version can be compared with
# the released one. It has its own settings (copied once from Whisku, except Cat Link's code), its own
# Input Monitoring permission (macOS asks once), no update checks, and never touches Whisku or Claude
# Code's settings. Remove it with: scripts/dev.sh --remove
set -euo pipefail
cd "$(dirname "$0")/.."

APP="/Applications/Whisku Dev.app"
quit_dev() {
    osascript -e 'tell application id "app.whisku.dev" to quit' >/dev/null 2>&1 || true
    for _ in $(seq 1 20); do pgrep -f "Whisku Dev.app/Contents/MacOS/" >/dev/null || return 0; sleep 0.25; done
    pkill -f "Whisku Dev.app/Contents/MacOS/" || true
}

if [ "${1:-}" = "--remove" ]; then
    quit_dev
    [ -d "$APP" ] && mv "$APP" "$HOME/.Trash/Whisku Dev-$(date +%H%M%S).app"
    defaults delete app.whisku.dev >/dev/null 2>&1 || true
    rm -f "$HOME/Library/LaunchAgents/app.whisku.dev.plist"
    echo "==> Whisku Dev removed (app moved to the Trash, its settings deleted)."
    echo "    Its Input Monitoring switch can be removed in System Settings with the − button."
    exit 0
fi

./build.sh --dev
quit_dev
[ -d "$APP" ] && mv "$APP" "$HOME/.Trash/Whisku Dev-$(date +%H%M%S).app"
mv "Whisku Dev.app" "$APP"
open "$APP"
echo "==> Whisku Dev $(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist") is running from $APP"
