# The Mac test copies of Whisku, one per agent (see AGENTS.md). Sourced by build.sh and scripts/dev.sh.
# dev_copy <copy> sets DEV_NAME (the app's name), DEV_ID (its app ID) and DEV_SLOT (its place in the row of
# cats: 1 = one cat to the left of the real cat, 2 = two, …).
dev_copy() {
    case "$1" in
        dev)   DEV_NAME="Whisku Dev";   DEV_SLOT=1 ;;   # feature agent (the first test copy)
        arch)  DEV_NAME="Whisku Arch";  DEV_SLOT=2 ;;   # architecture agent
        test)  DEV_NAME="Whisku Test";  DEV_SLOT=3 ;;   # review and testing agent
        promo) DEV_NAME="Whisku Promo"; DEV_SLOT=4 ;;   # marketing agent
        *) echo "Unknown test copy \"$1\": use dev, arch, test or promo." >&2; return 1 ;;
    esac
    DEV_ID="app.whisku.dev"
    if [ "$1" != dev ]; then DEV_ID="app.whisku.dev.$1"; fi
}
