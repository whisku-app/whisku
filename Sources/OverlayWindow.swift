import Foundation
import AppKit

final class CatCanvasView: NSView {
    let physics = CatPhysics()
    var onRequestPermission: (() -> Void)?
    var onRightClickMenu: ((NSEvent) -> Void)?
    /// Cat Link: this view shows a friend's cat (no permission pill; petting is also sent to them).
    var isRemote = false
    var onPetStroke: ((_ canvasPoint: CGPoint, _ delta: CGFloat, _ isHead: Bool) -> Void)?
    /// The pointer moved over the tail (after the cat felt it).
    var onTailTouch: (() -> Void)?
    /// Small name tag above the cat, e.g. "小明 · 在线"; dimmed while the friend is offline.
    var nameLabel: String? { didSet { if nameLabel != oldValue { needsDisplay = true } } }
    var nameLabelDimmed = false
    var positionKey = "Whisku.Pos"
    /// Our own cat shows Claude Code bubbles above its head (never the friend's cat).
    var showsClaudeAlerts = false
    /// Our own cat also shows the break reminder; while it is up, it takes the Claude bubbles' place.
    var showsBreakReminder = false
    private var isShowingBreakBubble: Bool { showsBreakReminder && BreakReminderCenter.shared.isShowingBubble }

    private var lastHoverCanvasPt: CGPoint?
    private(set) var isDragging = false
    private var dragStartScreenPt: CGPoint = .zero
    private var dragStartWindowOrigin: CGPoint = .zero
    private var isShowingOpenHand = false

    override var isFlipped: Bool { true }
    override var isOpaque: Bool { false }
    override var acceptsFirstResponder: Bool { false }

    override func draw(_ dirtyRect: NSRect) {
        guard let ctx = NSGraphicsContext.current?.cgContext else { return }
        drawContents(in: ctx, showPermissionPill: !isRemote && InputEngine.shared.status == .needsPermission)
    }

    /// Everything the window shows. `--bench-render` draws through here too.
    func drawContents(in ctx: CGContext, showPermissionPill showPill: Bool) {
        ctx.clear(bounds)

        let scaleX = bounds.width / CatPhysics.canvasSize.width
        let scaleY = bounds.height / CatPhysics.canvasSize.height
        ctx.saveGState()
        ctx.scaleBy(x: scaleX, y: scaleY)

        CatRenderer.draw(in: ctx, physics: physics, showPermissionPill: showPill)
        if let label = nameLabel { drawNameLabel(label, in: ctx) }
        if isShowingBreakBubble {
            BreakReminderCenter.shared.draw(in: ctx)
        } else if showsClaudeAlerts {
            ClaudeAlertCenter.shared.draw(in: ctx, now: CACurrentMediaTime())
        }

        ctx.restoreGState()
    }

    /// Top of the friend's name tag on the 360×320 canvas: just above the ear tips (y ≈ 74 at rest).
    static let nameLabelTop: CGFloat = 46

    private static let nameLabelFont = NSFont.systemFont(ofSize: 11, weight: .semibold)
    private static let nameLabelInk = NSColor.white
    private static let dimmedNameLabelInk = NSColor.white.withAlphaComponent(0.7)

    private func drawNameLabel(_ label: String, in ctx: CGContext) {
        let text = CatRenderer.TextLine.cached(label, font: Self.nameLabelFont,
                                               color: nameLabelDimmed ? Self.dimmedNameLabelInk : Self.nameLabelInk)
        let size = text.size
        let pill = CGRect(x: CatPhysics.seatAnchor.x - size.width / 2 - 9, y: Self.nameLabelTop, width: size.width + 18, height: size.height + 6)
        ctx.setFillColor(NSColor.black.withAlphaComponent(nameLabelDimmed ? 0.35 : 0.62).cgColor)
        ctx.addPath(CGPath(roundedRect: pill, cornerWidth: pill.height / 2, cornerHeight: pill.height / 2, transform: nil))
        ctx.fillPath()
        text.draw(at: CGPoint(x: pill.minX + 9, y: pill.minY + 3), in: ctx)
    }

    func canvasPoint(fromScreenPoint screenPt: CGPoint) -> CGPoint? {
        guard let win = window else { return nil }
        let frame = win.frame
        guard frame.contains(screenPt) else { return nil }
        let localX = (screenPt.x - frame.minX) / frame.width * CatPhysics.canvasSize.width
        // Convert bottom-up screen Y to flipped top-down canvas Y
        let localY = (frame.maxY - screenPt.y) / frame.height * CatPhysics.canvasSize.height
        return CGPoint(x: localX, y: localY)
    }

    /// Called on every 60fps tick to handle smart click-through AND petting strokes.
    func updateHoverAndClickThrough() {
        guard let win = window else { return }
        let screenPt = NSEvent.mouseLocation
        let showPill = !isRemote && InputEngine.shared.status == .needsPermission

        if isDragging {
            win.ignoresMouseEvents = false
            return
        }

        guard let pt = canvasPoint(fromScreenPoint: screenPt) else {
            lastHoverCanvasPt = nil
            if !win.ignoresMouseEvents {
                win.ignoresMouseEvents = true
            }
            resetCursorIfNeeded()
            return
        }

        let zone = CatRenderer.hitTest(point: pt, physics: physics, showPermissionPill: showPill)
        let breakHit = breakReminderHit(at: pt)
        let overButton: Bool
        if case .button = breakHit { overButton = true } else { overButton = claudeAlertID(at: pt) != nil }
        let overAlert = overButton || breakHit != nil

        // Petting works in both Smart Mode and Full Click-Through Mode!
        if zone == .head || zone == .body {
            if let prev = lastHoverCanvasPt {
                let delta = hypot(pt.x - prev.x, pt.y - prev.y)
                // Low minimum so slow, gentle strokes still count.
                if delta > 0.5 && delta < 80 {
                    physics.registerPetStroke(canvasPoint: pt, delta: delta, isHead: zone == .head)
                    onPetStroke?(pt, delta, zone == .head)
                }
            }
            lastHoverCanvasPt = pt
        } else if zone == .tail {
            if let prev = lastHoverCanvasPt {
                let delta = hypot(pt.x - prev.x, pt.y - prev.y)
                if delta > 0.5 && delta < 80 { physics.registerTailTouch(); onTailTouch?() }
            }
            lastHoverCanvasPt = pt
        } else {
            lastHoverCanvasPt = nil
        }

        // Smart Click-Through logic (hold Option ⌥ to temporarily unlock Full Click-Through!)
        let optionHeld = NSEvent.modifierFlags.contains(.option)
        if CatSettings.shared.fullClickThrough && !optionHeld {
            // Keep permission pill clickable only if permission isn't granted yet
            win.ignoresMouseEvents = (zone != .permissionPill) && !overAlert
            resetCursorIfNeeded()
            if overButton { NSCursor.pointingHand.set() }
        } else {
            let shouldCapture = (zone != .none) || overAlert
            if win.ignoresMouseEvents == shouldCapture {
                win.ignoresMouseEvents = !shouldCapture
            }
            if zone == .head || zone == .body || zone == .keyboard {
                if !isShowingOpenHand {
                    NSCursor.openHand.set()
                    isShowingOpenHand = true
                }
            } else if zone == .permissionPill || overButton {
                NSCursor.pointingHand.set()
                isShowingOpenHand = false
            } else if overAlert {
                NSCursor.arrow.set()
                isShowingOpenHand = false
            } else {
                resetCursorIfNeeded()
            }
        }
    }

    private func claudeAlertID(at pt: CGPoint) -> UUID? {
        showsClaudeAlerts && !isShowingBreakBubble ? ClaudeAlertCenter.shared.alertID(at: pt, now: CACurrentMediaTime()) : nil
    }

    private func breakReminderHit(at pt: CGPoint) -> BreakReminderCenter.Hit? {
        showsBreakReminder ? BreakReminderCenter.shared.hit(at: pt) : nil
    }

    private func resetCursorIfNeeded() {
        if isShowingOpenHand {
            NSCursor.arrow.set()
            isShowingOpenHand = false
        }
    }

    override func mouseDown(with event: NSEvent) {
        guard let win = window else { return }
        let screenPt = NSEvent.mouseLocation
        let showPill = !isRemote && InputEngine.shared.status == .needsPermission

        if let pt = canvasPoint(fromScreenPoint: screenPt) {
            let zone = CatRenderer.hitTest(point: pt, physics: physics, showPermissionPill: showPill)
            if zone == .permissionPill {
                onRequestPermission?()
                return
            }
            if let hit = breakReminderHit(at: pt) {
                if case .button(let button) = hit { BreakReminderCenter.shared.tap(button) }
                needsDisplay = true
                return
            }
            if let id = claudeAlertID(at: pt) {
                ClaudeAlertCenter.shared.activate(id)
                needsDisplay = true
                return
            }
        }

        isDragging = true
        dragStartScreenPt = screenPt
        dragStartWindowOrigin = win.frame.origin
        NSCursor.closedHand.set()
    }

    override func mouseDragged(with event: NSEvent) {
        guard isDragging, let win = window else { return }
        let currentScreenPt = NSEvent.mouseLocation
        let newOrigin = CGPoint(
            x: dragStartWindowOrigin.x + (currentScreenPt.x - dragStartScreenPt.x),
            y: dragStartWindowOrigin.y + (currentScreenPt.y - dragStartScreenPt.y)
        )
        win.setFrameOrigin(newOrigin)
    }

    override func mouseUp(with event: NSEvent) {
        guard isDragging, let win = window else { return }
        isDragging = false
        NSCursor.openHand.set()
        // Save position
        UserDefaults.standard.set(Double(win.frame.origin.x), forKey: positionKey + "X")
        UserDefaults.standard.set(Double(win.frame.origin.y), forKey: positionKey + "Y")
    }

    override func rightMouseDown(with event: NSEvent) {
        onRightClickMenu?(event)
    }
}

final class OverlayWindow: NSPanel {
    let catView = CatCanvasView()
    private let positionKey: String
    private let defaultShiftX: CGFloat
    private let defaultPlacement: ((CGSize) -> CGPoint)?

    /// `positionKey` keeps each cat's saved position separate; `defaultShiftX` moves the default
    /// spot (a friend's cat sits to the left of yours); `defaultPlacement`, if given, picks the default
    /// spot instead (a test copy's cat sits next to the real cat).
    init(positionKey: String = "Whisku.Pos", defaultShiftX: CGFloat = 0, defaultPlacement: ((CGSize) -> CGPoint)? = nil) {
        self.positionKey = positionKey
        self.defaultShiftX = defaultShiftX
        self.defaultPlacement = defaultPlacement
        let scale = CatSettings.shared.scale
        let size = CGSize(
            width: CatPhysics.canvasSize.width * scale,
            height: CatPhysics.canvasSize.height * scale
        )
        let origin = ScreenPlacement.origin(candidates: [OverlayWindow.savedOrigin(key: positionKey)], size: size,
                                            screens: NSScreen.screens.map(\.frame),
                                            fallback: defaultPlacement?(size) ?? OverlayWindow.defaultOrigin(for: size, shiftX: defaultShiftX))

        super.init(
            contentRect: CGRect(origin: origin, size: size),
            styleMask: [.borderless, .nonactivatingPanel],
            backing: .buffered,
            defer: false
        )

        isOpaque = false
        backgroundColor = .clear
        hasShadow = false
        isMovable = false
        hidesOnDeactivate = false
        becomesKeyOnlyIfNeeded = true
        acceptsMouseMovedEvents = true
        ignoresMouseEvents = true

        applyWindowLevelAndBehavior()

        catView.frame = CGRect(origin: .zero, size: size)
        catView.autoresizingMask = [.width, .height]
        catView.positionKey = positionKey
        contentView = catView

        screenObserver = NotificationCenter.default.addObserver(
            forName: NSApplication.didChangeScreenParametersNotification, object: nil, queue: .main
        ) { [weak self] _ in
            self?.placeOnScreens()
            // The list of screens can settle a moment later (a screen waking up, mirroring): check once more.
            DispatchQueue.main.asyncAfter(deadline: .now() + 1) { [weak self] in self?.placeOnScreens() }
        }
    }

    private var screenObserver: NSObjectProtocol?

    deinit {
        if let screenObserver { NotificationCenter.default.removeObserver(screenObserver) }
    }

    /// Screens changed (one unplugged or plugged back in, a new resolution or arrangement). macOS doesn't move
    /// the cat's window, so it could stay on a screen that's gone. Put the cat at its saved spot if that's on a
    /// screen, else where it is now, else at its default spot. Nothing is saved, so the cat goes back to its
    /// spot when that screen comes back (as on Windows).
    func placeOnScreens() {
        guard !catView.isDragging else { return }
        let origin = ScreenPlacement.origin(candidates: [Self.savedOrigin(key: positionKey), frame.origin], size: frame.size,
                                            screens: NSScreen.screens.map(\.frame),
                                            fallback: defaultPlacement?(frame.size) ?? Self.defaultOrigin(for: frame.size, shiftX: defaultShiftX))
        if origin != frame.origin { setFrameOrigin(origin) }
    }

    /// Canvas points above the cat's ears: empty room for bubbles (alerts, key bubbles, the break reminder).
    static let headroom: CGFloat = 66

    /// macOS keeps a window's top edge below the menu bar. The top of the cat's window is empty (room for
    /// bubbles), so that stopped the cat itself well below the menu bar. Let the empty part slide under the
    /// menu bar so the ears can reach it, and no further, so the cat never hides behind it.
    override func constrainFrameRect(_ frameRect: NSRect, to screen: NSScreen?) -> NSRect {
        guard let screen = screen ?? NSScreen.screens.first(where: { $0.frame.intersects(frameRect) }) else { return frameRect }
        let scale = frameRect.height / CatPhysics.canvasSize.height
        let highestTop = screen.visibleFrame.maxY + Self.headroom * scale
        var rect = frameRect
        if rect.maxY > highestTop { rect.origin.y = highestTop - rect.height }
        return rect
    }

    func applyWindowLevelAndBehavior() {
        if CatSettings.shared.fullScreenOverlay {
            level = .statusBar
            collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .stationary, .ignoresCycle]
        } else {
            level = .floating
            collectionBehavior = [.canJoinAllSpaces, .stationary, .ignoresCycle]
        }
    }

    func applyScale(_ newScale: CGFloat) {
        CatSettings.shared.scale = newScale
        let oldFrame = frame
        let newSize = CGSize(
            width: CatPhysics.canvasSize.width * newScale,
            height: CatPhysics.canvasSize.height * newScale
        )
        // Anchor bottom-center so scaling feels grounded
        let newOrigin = CGPoint(
            x: oldFrame.midX - newSize.width * 0.5,
            y: oldFrame.minY
        )
        setFrame(CGRect(origin: newOrigin, size: newSize), display: true)
        // Where it really is (macOS may have kept it below the menu bar), so a screen change puts it back here.
        UserDefaults.standard.set(Double(frame.origin.x), forKey: positionKey + "X")
        UserDefaults.standard.set(Double(frame.origin.y), forKey: positionKey + "Y")
    }

    func resetPosition() {
        let origin = defaultPlacement?(frame.size) ?? OverlayWindow.defaultOrigin(for: frame.size, shiftX: defaultShiftX)
        setFrameOrigin(origin)
        UserDefaults.standard.set(Double(origin.x), forKey: positionKey + "X")
        UserDefaults.standard.set(Double(origin.y), forKey: positionKey + "Y")
    }

    /// Where the user last put this cat (a drag, a size change or "Move to corner"), if anywhere.
    private static func savedOrigin(key: String) -> CGPoint? {
        let d = UserDefaults.standard
        guard d.object(forKey: key + "X") != nil, d.object(forKey: key + "Y") != nil else { return nil }
        return CGPoint(x: d.double(forKey: key + "X"), y: d.double(forKey: key + "Y"))
    }

    private static func defaultOrigin(for size: CGSize, shiftX: CGFloat = 0) -> CGPoint {
        let screen = NSScreen.main?.visibleFrame ?? CGRect(x: 0, y: 0, width: 1440, height: 900)
        return CGPoint(
            x: screen.maxX - size.width - 28 + shiftX,
            y: screen.minY + 18
        )
    }
}

/// Where a cat's window goes, from plain rectangles (so it can be tested without real screens).
/// The same rule is in windows/src/ScreenPlacement.hpp.
enum ScreenPlacement {
    /// How much of the cat, across and up, must be on one screen for the cat to count as on it.
    static let minVisible: CGFloat = 40

    /// Where on the 360 × 320 canvas the cat, its keyboard and its mouse are drawn (x 71–288, y 74–300 from the
    /// top), a few points bigger. The rest of the window is empty (room for bubbles at the top, margins), so it
    /// doesn't count as the cat being seen.
    static let catBox = CGRect(x: 64, y: OverlayWindow.headroom, width: 232, height: 240)

    /// `catBox` in screen points, for a window at `origin` (bottom left) of `size`.
    static func body(origin: CGPoint, size: CGSize) -> CGRect {
        let sx = size.width / CatPhysics.canvasSize.width, sy = size.height / CatPhysics.canvasSize.height
        return CGRect(x: origin.x + catBox.minX * sx, y: origin.y + (CatPhysics.canvasSize.height - catBox.maxY) * sy,
                      width: catBox.width * sx, height: catBox.height * sy)
    }

    static func isOnScreen(origin: CGPoint, size: CGSize, screens: [CGRect]) -> Bool {
        let cat = body(origin: origin, size: size)
        return screens.contains { screen in
            let part = screen.intersection(cat)
            return !part.isNull && part.width >= min(minVisible, cat.width) && part.height >= min(minVisible, cat.height)
        }
    }

    /// The first candidate the cat would be seen at, else `fallback`. With no screens at all (for a moment,
    /// while they change), the cat stays at the first candidate.
    static func origin(candidates: [CGPoint?], size: CGSize, screens: [CGRect], fallback: CGPoint) -> CGPoint {
        let spots = candidates.compactMap { $0 }
        if screens.isEmpty { return spots.first ?? fallback }
        return spots.first { isOnScreen(origin: $0, size: size, screens: screens) } ?? fallback
    }

    /// `Whisku --placement-selftest`: fake screens, unplugged and plugged back in.
    static func runSelfTest() -> Never {
        var failures = 0
        func check(_ ok: Bool, _ what: String) {
            print(ok ? "PASS  \(what)" : "FAIL  \(what)")
            if !ok { failures += 1 }
        }
        let builtIn = CGRect(x: 0, y: 0, width: 1440, height: 900)
        let external = CGRect(x: 1440, y: 0, width: 1920, height: 1080)
        let size = CatPhysics.canvasSize                      // 360 × 320 at size 100%
        let corner = CGPoint(x: 1052, y: 18)                   // the default spot on the built-in screen
        let onExternal = CGPoint(x: 2400, y: 300)
        let onBuiltIn = CGPoint(x: 200, y: 200)
        func place(_ candidates: [CGPoint?], _ screens: [CGRect], size: CGSize = size) -> CGPoint {
            origin(candidates: candidates, size: size, screens: screens, fallback: corner)
        }

        check(place([onExternal, onExternal], [builtIn, external]) == onExternal, "saved spot on the external screen: the cat stays there")
        check(place([onExternal, onExternal], [builtIn]) == corner, "external screen unplugged: the cat moves to the default spot")
        check(place([onExternal, corner], [builtIn, external]) == onExternal, "plugged back in: the cat goes back to its saved spot")
        check(place([onBuiltIn, onBuiltIn], [builtIn]) == onBuiltIn, "saved spot on the built-in screen: the cat stays there")
        check(place([nil, onBuiltIn], [builtIn]) == onBuiltIn, "never moved: the cat stays where it is")
        check(place([onExternal, onBuiltIn], [builtIn]) == onBuiltIn, "saved spot gone, the cat still on a screen: it stays where it is")
        check(place([nil, onExternal], [builtIn]) == corner, "never moved, its screen gone: the default spot")
        check(place([onExternal, onExternal], []) == onExternal, "no screens for a moment: the cat isn't moved")

        // Only the empty room for bubbles (the top 66 of 320) on a screen: the cat itself can't be seen.
        let below = CGPoint(x: 200, y: -(size.height - 66))
        check(place([below, below], [builtIn]) == corner, "only the empty room above the cat on a screen: the default spot")
        check(place([CGPoint(x: 200, y: -(size.height - 66) + 40), nil], [builtIn]) != corner, "40 points of the cat on a screen: it stays")
        check(place([CGPoint(x: 200, y: -(size.height - 66) + 39), nil], [builtIn]) == corner, "39 points of the cat on a screen: the default spot")
        // The window's sides and bottom are empty too (the cat is drawn from x 64 to 296 and down to 306 of 320).
        check(place([CGPoint(x: 1440 - 64, y: 200), nil], [builtIn]) == corner, "only the empty side of the window on a screen: the default spot")
        check(place([CGPoint(x: 1440 - 64 - 40, y: 200), nil], [builtIn]) != corner, "40 points of the cat across on a screen's edge: it stays")
        check(place([CGPoint(x: 1440 - 64 - 39, y: 200), nil], [builtIn]) == corner, "39 points of the cat across on a screen's edge: the default spot")
        check(place([CGPoint(x: -(360 - 64) + 40, y: 200), nil], [builtIn]) != corner, "40 points of the cat on the left edge: it stays")
        check(place([CGPoint(x: -(360 - 64) + 39, y: 200), nil], [builtIn]) == corner, "39 points of the cat on the left edge: the default spot")
        check(place([CGPoint(x: 200, y: 900 - 14), nil], [builtIn]) == corner, "only the empty strip under the cat on a screen: the default spot")
        let small = CGSize(width: size.width / 2, height: size.height / 2)   // size 50%: 33 points of room at the top
        check(place([CGPoint(x: 200, y: -(small.height - 33) + 40), nil], [builtIn], size: small) != corner, "size 50%: 40 points of the cat on a screen: it stays")
        check(place([CGPoint(x: 200, y: -(small.height - 33) + 39), nil], [builtIn], size: small) == corner, "size 50%: the room above the cat isn't counted")

        print(failures == 0 ? "ALL PASS" : "\(failures) FAILED")
        exit(failures == 0 ? 0 : 1)
    }
}
