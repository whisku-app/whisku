#!/usr/bin/env bash
# Build one of the Mac test copies from this folder, install it in /Applications and start it.
#
#   scripts/dev.sh [copy]            build, install and start it
#   scripts/dev.sh --stop [copy]     quit it
#   scripts/dev.sh --remove [copy]   quit it, move it to the Trash and delete its settings
#
# copy is dev ("Whisku Dev", the default), arch, test or promo: one per agent (scripts/dev-copy.sh, AGENTS.md).
# Each copy runs next to the installed Whisku and the other copies, so a new version can be compared with the
# released one. It has its own settings (copied once from Whisku, except Cat Link's code), its own Input
# Monitoring permission (macOS asks once per copy), no update checks, and never touches Whisku, the other
# copies or Claude Code's settings. Installing, stopping or removing one copy leaves the others alone.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/dev-copy.sh

ACTION=install
case "${1:-}" in
    --stop|--remove) ACTION="${1#--}"; shift ;;
esac
COPY="${1:-dev}"
dev_copy "$COPY" || exit 1
APP="/Applications/$DEV_NAME.app"

# Only the installed copy: a build in an agent's own folder (e.g. --render-settings) is left alone.
running() { pgrep -f "/Applications/$DEV_NAME.app/Contents/MacOS/" >/dev/null; }
quit_copy() {
    running || return 0   # asking an app that isn't running to quit could start it
    osascript -e "tell application id \"$DEV_ID\" to quit" >/dev/null 2>&1 || true
    for _ in $(seq 1 20); do running || return 0; sleep 0.25; done
    pkill -f "/Applications/$DEV_NAME.app/Contents/MacOS/" || true
}
trash_app() { if [ -d "$APP" ]; then mv "$APP" "$HOME/.Trash/$DEV_NAME-$(date +%H%M%S).app"; fi; }

case "$ACTION" in
    stop)
        if running; then quit_copy; echo "==> $DEV_NAME stopped."; else echo "==> $DEV_NAME isn't running."; fi
        ;;
    remove)
        quit_copy
        trash_app
        defaults delete "$DEV_ID" >/dev/null 2>&1 || true
        rm -f "$HOME/Library/LaunchAgents/$DEV_ID.plist"
        echo "==> $DEV_NAME removed (app moved to the Trash, its settings deleted)."
        echo "    Its Input Monitoring switch can be removed in System Settings with the − button."
        ;;
    install)
        ./build.sh --dev "$COPY"
        quit_copy
        trash_app
        mv "$DEV_NAME.app" "$APP"
        open "$APP"
        echo "==> $DEV_NAME $(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$APP/Contents/Info.plist")" \
             "($(/usr/libexec/PlistBuddy -c 'Print :WhiskuDevSource' "$APP/Contents/Info.plist")) is running from $APP"
        echo "    Stop it after testing: scripts/dev.sh --stop $COPY"
        ;;
esac
