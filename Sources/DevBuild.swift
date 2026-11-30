import AppKit

// The Mac test copies: "Whisku Dev", "Whisku Arch", "Whisku Test" and "Whisku Promo", one per agent, made with
// `./build.sh --dev <copy>` (or `scripts/dev.sh <copy>`; the list is in scripts/dev-copy.sh), so a new version
// can run next to the installed Whisku. Each is its own app to macOS (app.whisku.dev, app.whisku.dev.arch, …,
// so its own settings and its own Input Monitoring permission), and it leaves the real Whisku and the other
// copies alone: no update checks, no migrations from KuroCat/Whiskerkey, no automatic Claude Code hook setup,
// and its own start-at-login entry, logs and place on the screen. Claude Code bubbles show on every cat,
// since they all listen for the same events.

enum DevBuild {
    private static func info(_ key: String) -> Any? { Bundle.main.object(forInfoDictionaryKey: key) }

    /// True in every test copy (build.sh --dev sets WhiskuDevBuild in its Info.plist).
    static let isDev = info("WhiskuDevBuild") as? Bool ?? false
    /// Which copy: "dev", "arch", "test" or "promo".
    static let copy = info("WhiskuDevCopy") as? String ?? "dev"
    /// Its app name, e.g. "Whisku Arch".
    static let name = info("CFBundleName") as? String ?? "Whisku Dev"
    /// Next to its menu bar cat: DEV, ARCH, TEST or PROMO.
    static var label: String { copy.uppercased() }
    /// The branch and commit it was built from, e.g. "perf c2461e7" ("*" = with uncommitted changes).
    static let source = info("WhiskuDevSource") as? String ?? ""
    /// Its place in the row of cats: 1 = one cat to the left of the real cat, 2 = two, …
    static let slot = info("WhiskuDevSlot") as? Int ?? 1
    /// What a script sends to open or close this copy's Settings window (see SettingsWindow.startDevHooks):
    /// "app.whisku.dev.settings", "app.whisku.dev.arch.settings", …
    static var settingsNotification: Notification.Name {
        Notification.Name((Bundle.main.bundleIdentifier ?? "app.whisku.dev") + ".settings")
    }

    /// Test copies only: the copy's tag (DEV, ARCH, …) beside the cat's head, so the cats on screen can be told
    /// apart. It's a view on top of the cat, not part of its drawing, so pictures made from the drawing code
    /// (README, website, checks, benchmarks) never show it.
    static func addTag(to catView: NSView) {
        guard isDev else { return }
        let tag = TagView(label)
        catView.addSubview(tag)
        tag.place()
    }

    private final class TagView: NSView {
        /// Where the tag goes in the cat's 360 x 320 drawing: its left edge and its middle, right of the head at
        /// cheek height. The whiskers reach x 252 at most (body shift 16 plus tilt), the tail and key bubbles
        /// stay below y 180, and agent bubbles stay above the head.
        static let left: CGFloat = 264, middle: CGFloat = 136
        private let text: NSAttributedString
        init(_ label: String) {
            text = NSAttributedString(string: label, attributes: [.font: NSFont.systemFont(ofSize: 9.5, weight: .bold),
                                                                  .foregroundColor: NSColor.white])
            let size = text.size()
            super.init(frame: NSRect(x: 0, y: 0, width: ceil(size.width) + 12, height: ceil(size.height) + 4))
            autoresizingMask = [.minXMargin, .maxXMargin, .minYMargin, .maxYMargin]   // else AppKit never calls resize(…)
        }
        required init?(coder: NSCoder) { nil }
        /// Keeps its place on the cat when the cat is resized.
        func place() {
            guard let view = superview else { return }
            let sx = view.bounds.width / CatPhysics.canvasSize.width, sy = view.bounds.height / CatPhysics.canvasSize.height
            let middle = view.isFlipped ? Self.middle * sy : view.bounds.height - Self.middle * sy
            setFrameOrigin(NSPoint(x: min(Self.left * sx, view.bounds.width - frame.width).rounded(),   // inside the window
                                   y: (middle - frame.height / 2).rounded()))
        }
        override func resize(withOldSuperviewSize oldSize: NSSize) { place() }
        override func draw(_ dirtyRect: NSRect) {
            NSColor(calibratedWhite: 0.12, alpha: 0.65).setFill()
            NSBezierPath(roundedRect: bounds, xRadius: bounds.height / 2, yRadius: bounds.height / 2).fill()
            text.draw(at: NSPoint(x: 6, y: 2))
        }
        override func hitTest(_ point: NSPoint) -> NSView? { nil }   // clicks go to the cat
    }

    /// ~/Library/Logs/"<name> <kind>.log", e.g. "Whisku Arch hooks.log".
    static func logURL(_ kind: String) -> URL {
        FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Logs/\(name) \(kind).log")
    }

    static let releaseBundleID = "app.whisku"
    private static let copiedKey = "Whisku.DevCopiedReleaseSettings"
    private static let alertSoundKey = "Whisku.ClaudeAlertSound"   // ClaudeCodeAlerts' sound switch
    /// Never copied: Cat Link's code, on/off and pause (the copies would link to each other as "friends"), the
    /// cat's position (a copy starts next to the real cat instead, see startOrigin) and the alert sound switch
    /// (off in copies, since every running cat would play the same alert).
    static let keysNotCopied: Set<String> = ["Whisku.LinkCode", "Whisku.LinkEnabled", "Whisku.LinkPaused",
                                             "Whisku.PosX", "Whisku.PosY", alertSoundKey]

    /// Once: start from the installed Whisku's settings (see keysNotCopied), with Claude Code alert sounds off.
    static func copyReleaseSettingsOnce(from release: [String: Any]? = UserDefaults.standard.persistentDomain(forName: releaseBundleID),
                                        into defaults: UserDefaults = .standard) {
        guard !defaults.bool(forKey: copiedKey) else { return }
        defaults.set(true, forKey: copiedKey)
        for (key, value) in release ?? [:] where key.hasPrefix("Whisku.") && !keysNotCopied.contains(key) {
            defaults.set(value, forKey: key)
        }
        defaults.set(false, forKey: alertSoundKey)
    }

    /// Where this copy's cat starts, and where "Move to the bottom" puts it: on the real cat's screen, the
    /// `slot`-th free place next to the real cat (its saved spot, or else its default spot at the bottom
    /// right of the main screen), so the cats don't overlap and stay on screen.
    static func startOrigin(for size: CGSize) -> CGPoint {
        let main = NSScreen.main?.visibleFrame ?? CGRect(x: 0, y: 0, width: 1440, height: 900)
        func middle(_ p: CGPoint) -> CGPoint { CGPoint(x: p.x + size.width / 2, y: p.y + size.height / 2) }
        var anchor = CGPoint(x: main.maxX - size.width - 28, y: main.minY + 18)
        let release = UserDefaults.standard.persistentDomain(forName: releaseBundleID) ?? [:]
        if let x = release["Whisku.PosX"] as? Double, let y = release["Whisku.PosY"] as? Double,
           NSScreen.screens.contains(where: { $0.frame.contains(middle(CGPoint(x: x, y: y))) }) {
            anchor = CGPoint(x: x, y: y)
        }
        let screen = NSScreen.screens.first { $0.frame.contains(middle(anchor)) }?.visibleFrame ?? main
        return spot(slot, nextTo: anchor, size: size, in: screen)
    }

    /// The place for copy number `slot` (of `copies`) next to the real cat's window at `anchor`, always inside
    /// `screen`. Every copy works out the same plan for all of them, so they never pick the same spot:
    /// - Spots are cat-sized cells 24 pt apart, on grid lines lined up with the real cat or with the screen's
    ///   corner, that don't overlap the real cat.
    /// - Nearer spots come first (a step sideways counts half as much as a step up or down, so the cats fill a
    ///   row first). The plan takes the nearest spots that don't overlap each other, and backs up when a
    ///   choice would leave too little room for the rest.
    /// - Only when the screen has no room for all of them (big cats on a small screen) are the copies placed
    ///   one by one, each extra one 40 pt up and left of the previous one, overlapping a little.
    static func spot(_ slot: Int, nextTo anchor: CGPoint, size: CGSize, in screen: CGRect, copies: Int = 4) -> CGPoint {
        func clamped(_ p: CGPoint) -> CGPoint {
            CGPoint(x: max(screen.minX, min(p.x, screen.maxX - size.width)),
                    y: max(screen.minY, min(p.y, screen.maxY - size.height)))
        }
        /// Grid lines from `start`, `step` apart, for cells of `length` that fit between `low` and `high`.
        func gridLines(_ start: CGFloat, _ step: CGFloat, _ low: CGFloat, _ high: CGFloat, _ length: CGFloat) -> [CGFloat] {
            var v = start - ((start - low) / step).rounded(.down) * step, lines: [CGFloat] = []
            while v + length <= high + 0.5 { lines.append(v); v += step }
            return lines
        }
        func overlap(_ a: CGPoint, _ b: CGPoint) -> Bool {
            CGRect(origin: a, size: size).insetBy(dx: 0.5, dy: 0.5).intersects(CGRect(origin: b, size: size))
        }
        func distance(_ p: CGPoint) -> CGFloat { abs(p.x - anchor.x) + 2 * abs(p.y - anchor.y) }

        let home = clamped(anchor), corner = CGPoint(x: screen.minX, y: screen.minY)
        let stepX = size.width + 24, stepY = size.height + 24
        let xs = Set(gridLines(home.x, stepX, screen.minX, screen.maxX, size.width)
                     + gridLines(corner.x, stepX, screen.minX, screen.maxX, size.width))
        let ys = Set(gridLines(home.y, stepY, screen.minY, screen.maxY, size.height)
                     + gridLines(corner.y, stepY, screen.minY, screen.maxY, size.height))
        let spots = xs.flatMap { x in ys.map { CGPoint(x: x, y: $0) } }
            .filter { !overlap(anchor, $0) }
            .sorted { (distance($0), $0.y, $0.x) < (distance($1), $1.y, $1.x) }

        // The nearest set of spots that don't overlap each other, backing up when stuck (with a limit, so
        // a crowded screen can't take long).
        let wanted = max(slot, copies)
        var plan: [CGPoint] = [], budget = 100_000
        func fill(from first: Int) -> Bool {
            if plan.count == wanted { return true }
            var i = first
            while i < spots.count && budget > 0 {
                budget -= 1
                if !plan.contains(where: { overlap($0, spots[i]) }) {
                    plan.append(spots[i])
                    if fill(from: i + 1) { return true }
                    plan.removeLast()
                }
                i += 1
            }
            return false
        }
        if fill(from: 0) { return plan[slot - 1] }

        var place = home
        plan = []
        for _ in 0..<max(slot, 1) {
            place = spots.first { p in !plan.contains { overlap($0, p) } } ?? clamped(CGPoint(x: place.x - 40, y: place.y + 40))
            plan.append(place)
        }
        return place
    }
}
