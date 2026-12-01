import AppKit

/// The Cat Link UI: the friend's cat window, the 猫咪连线 menu, pairing dialogs and a local demo.
final class CatLinkController: NSObject {
    private let link = CatLinkSession.shared
    private weak var mainWindow: OverlayWindow?
    private var remoteWindow: OverlayWindow?
    private var driver: RemoteCatDriver?
    private var lastHeart: CFTimeInterval = 0
    private var demoUntil: CFTimeInterval = 0

    /// The app's context menu, shown on right-click over the friend's cat too.
    var menuProvider: (() -> NSMenu)?
    /// True while linked with an online friend (for the menu bar indicator).
    var onIndicatorChange: ((Bool) -> Void)?
    /// The friend did something (a key, the mouse, petting): draw at once and at full rate.
    var onFriendActivity: (() -> Void)?
    var isLinkIndicatorOn: Bool { link.status == .linked || link.status == .friendPaused }
    /// Our sharing is paused (saved, so it survives a restart).
    var isSharingPaused: Bool { link.isPaused }

    private let defaults = UserDefaults.standard
    private var savedCode: CatLinkCode? { defaults.string(forKey: "Whisku.LinkCode").flatMap { CatLinkCode(parsing: $0) } }
    private var nickname: String { defaults.string(forKey: "Whisku.LinkNickname") ?? "" }
    /// Whether the friend's cat is shown (independent of our own cat).
    var showFriendCat: Bool {
        get { defaults.object(forKey: "Whisku.LinkShowFriend") as? Bool ?? true }
        set {
            defaults.set(newValue, forKey: "Whisku.LinkShowFriend")
            if shouldShowRemote { remoteWindow?.orderFrontRegardless() } else { remoteWindow?.orderOut(nil) }
        }
    }
    private var isDemo: Bool { CACurrentMediaTime() < demoUntil }

    static var whatIsShared: String { Loc.catLinkWhatIsShared }

    /// What pausing and disconnecting do (shown in "What does my friend see?").
    static var pauseAndDisconnect: String { "\n\n" + Loc.catLinkPauseAndDisconnect }

    // MARK: Setup & per-frame

    func setup(mainWindow: OverlayWindow) {
        self.mainWindow = mainWindow
        link.profile = { [weak self] in self?.profile() ?? CatLinkEvent(k: "hello") }
        link.onStatusChange = { [weak self] in self?.statusChanged() }
        link.onFriendEvent = { [weak self] event, at in
            DispatchQueue.main.asyncAfter(deadline: .now() + max(0, at - CACurrentMediaTime())) {
                self?.applyFriend(event)
            }
        }
        link.setPaused(defaults.bool(forKey: "Whisku.LinkPaused"))
        if defaults.bool(forKey: "Whisku.LinkEnabled"), let code = savedCode {
            link.start(code: code)
        }
    }

    /// Moves and draws the friend's cat; returns the pace it wants next (`.hidden` when it isn't shown).
    func step(now: CFTimeInterval, dt: CFTimeInterval) -> FramePace {
        guard let window = remoteWindow, window.isVisible, let driver else { return .hidden }
        let screen = NSScreen.main?.frame ?? window.frame
        var input = driver.frameInput(now: now, dt: dt, screen: screen)
        for step in FrameScheduler.steps(now: now, dt: dt) {
            input.now = step.clock
            window.catView.physics.step(dt: step.dt, windowFrameInScreen: window.frame, scripted: input)
        }
        window.catView.updateHoverAndClickThrough()
        window.catView.needsDisplay = true
        return window.catView.isDragging ? .full : window.catView.physics.framePace(now: now)
    }

    func applyScale(_ scale: CGFloat) { remoteWindow?.applyScale(scale) }
    func applyWindowLevel() { remoteWindow?.applyWindowLevelAndBehavior() }
    func resetPosition() { remoteWindow?.resetPosition() }
    func shutdown() { link.stop() }

    // MARK: Our side → friend

    func noteKeyDown(_ key: PhysicalKey) { link.noteKeyDown(key) }
    func noteKeyUp(_ key: PhysicalKey) { link.noteKeyUp(key) }
    func noteClick(button: Int, isDown: Bool) { link.noteClick(button: button, isDown: isDown) }
    func noteScroll(_ delta: CGFloat) { link.noteScroll(delta) }
    func profileChanged() { link.profileChanged() }

    private func profile() -> CatLinkEvent {
        let s = CatSettings.shared
        let audio = AudioOutputMonitor.shared
        return CatLinkEvent(k: "hello", n: nickname.isEmpty ? nil : nickname,
                            coat: CatLinkEvent.themeName(s.coatTheme), kb: CatLinkEvent.themeName(s.keyboardTheme),
                            eye: CatLinkEvent.themeName(s.eyeTheme), hp: audio.isHeadphones, pl: audio.isPlaying)
    }

    // MARK: Friend → our screen

    private func applyFriend(_ event: CatLinkEvent) {
        // Events that were still on their way when the friend paused sharing.
        if link.status == .friendPaused && !isDemo { return }
        defer { onFriendActivity?() }   // after the event is applied, so the frame at once shows it
        if event.k == "pet" {
            // The friend is petting OUR cat from their screen.
            guard let physics = mainWindow?.catView.physics else { return }
            physics.registerPetStroke(canvasPoint: CGPoint(x: event.x ?? 184, y: event.y ?? 100),
                                      delta: CGFloat(event.d ?? 6), isHead: event.h ?? true)
            let now = CACurrentMediaTime()
            if now - lastHeart > 1.1 { lastHeart = now; physics.spawnFloatingNote("♥") }
            return
        }
        if event.k == "tail" {
            // The friend is touching OUR cat's tail from their screen, `d` ms so far.
            mainWindow?.catView.physics.registerRemoteTailTouch(held: (event.d ?? 0) / 1000)
            return
        }
        ensureRemoteWindow()
        driver?.apply(event, now: CACurrentMediaTime())
        if event.k == "hello" { updateLabel() }
    }

    private var shouldShowRemote: Bool {
        showFriendCat && !hiddenForFullScreen && (isDemo || (link.status != .off && link.status != .friendPaused)) && driver?.hasProfile == true
    }

    /// A full-screen app is in front (and Whisku shouldn't show over it): keep the friend's cat off screen.
    var hiddenForFullScreen = false {
        didSet {
            guard hiddenForFullScreen != oldValue else { return }
            if shouldShowRemote { remoteWindow?.orderFrontRegardless() } else { remoteWindow?.orderOut(nil) }
        }
    }

    private func ensureRemoteWindow() {
        if remoteWindow == nil, let main = mainWindow {
            let window = OverlayWindow(positionKey: "Whisku.FriendPos", defaultShiftX: -(main.frame.width + 12))
            window.catView.isRemote = true
            window.catView.onPetStroke = { [weak self] pt, delta, isHead in
                guard let self, !self.isDemo else { return }
                self.link.notePetFriendCat(canvasPoint: pt, delta: delta, isHead: isHead)
            }
            window.catView.onTailTouch = { [weak self, weak window] in
                guard let self, !self.isDemo, let held = window?.catView.physics.tailTouchHeld() else { return }
                self.link.noteTailFriendCat(held: held)
            }
            window.catView.onRightClickMenu = { [weak self, weak window] event in
                guard let self, let window, let menu = self.menuProvider?() else { return }
                NSMenu.popUpContextMenu(menu, with: event, for: window.catView)
            }
            remoteWindow = window
            driver = RemoteCatDriver(physics: window.catView.physics)
        }
        if let window = remoteWindow, !window.isVisible, showFriendCat, !hiddenForFullScreen {
            window.orderFrontRegardless()
        }
    }

    /// The UI language changed: refresh the friend's name tag.
    func languageChanged() { updateLabel() }

    private func updateLabel() {
        guard let view = remoteWindow?.catView else { return }
        if isDemo {
            view.nameLabel = Loc.demoPretendFriend
            view.nameLabelDimmed = false
            return
        }
        let name = link.friendName.map { Loc.sCat($0) } ?? Loc.friendSCat
        switch link.status {
        case .linked: view.nameLabel = Loc.friendLabelOnline(name); view.nameLabelDimmed = false
        case .friendOffline: view.nameLabel = Loc.friendLabelOffline(name); view.nameLabelDimmed = true
        case .connecting, .reconnecting: view.nameLabel = Loc.friendLabelReconnecting(name); view.nameLabelDimmed = true
        case .waitingForFriend, .off, .friendPaused: view.nameLabel = name; view.nameLabelDimmed = true
        }
        view.needsDisplay = true
    }

    private func statusChanged() {
        if [.friendOffline, .off, .friendPaused].contains(link.status) { driver?.releaseAll() }
        if (link.status == .off || link.status == .friendPaused) && !isDemo { remoteWindow?.orderOut(nil) }
        updateLabel()
        onIndicatorChange?(isLinkIndicatorOn)
    }

    // MARK: State and actions for the settings window and the short menu

    var status: CatLinkSession.Status { link.status }
    var isOn: Bool { link.status != .off }

    /// The full status ("linked with Mia 🟢"), for Settings › Cat Link.
    var statusText: String {
        let friend = link.friendName ?? Loc.yourFriend
        switch link.status {
        case .off: return Loc.notLinked
        case .connecting: return Loc.connectingToTheServer
        case .waitingForFriend: return Loc.connectedWaitingForYour
        case .linked: return Loc.linkedWith(friend)
        case .friendOffline: return Loc.isOfflineWaitingFor(friend)
        case .friendPaused: return Loc.pausedSharingSoTheir(friend)
        case .reconnecting: return Loc.networkLostReconnecting
        }
    }

    /// Why it's reconnecting, if known.
    var reasonText: String? { link.status == .reconnecting ? link.lastError : nil }

    /// The short menu's line while Cat Link is on ("🔗 Linked with Mia"), nil while it's off.
    var menuStatusLine: String? {
        let friend = link.friendName ?? Loc.yourFriend
        switch link.status {
        case .off: return nil
        case .connecting, .reconnecting: return Loc.catLinkConnecting
        case .waitingForFriend: return Loc.catLinkWaitingFor
        case .linked: return Loc.linkedWith2(friend)
        case .friendOffline: return Loc.isOffline(friend)
        case .friendPaused: return Loc.pausedSharing(friend)
        }
    }

    /// The code in use while on, e.g. "WK-G-7KQ2-…".
    var currentCode: String? { link.code?.display }
    /// The last code, offered for reconnecting while off.
    var savedCodeDisplay: String? { savedCode?.display }
    var currentNickname: String { nickname }

    func setSharingPaused(_ paused: Bool) {
        if paused != link.isPaused { togglePause() }
    }

    /// Links with the code in `text`. False (nothing changes) if it isn't a valid code.
    @discardableResult
    func join(_ text: String) -> Bool {
        guard let code = CatLinkCode(parsing: text) else { return false }
        start(code)
        return true
    }

    func saveNickname(_ text: String) {
        let name = String(text.trimmingCharacters(in: .whitespaces).prefix(16))
        guard name != nickname else { return }
        defaults.set(name, forKey: "Whisku.LinkNickname")
        link.profileChanged()
    }

    // MARK: Actions

    private func start(_ code: CatLinkCode) {
        defaults.set(code.display, forKey: "Whisku.LinkCode")
        defaults.set(true, forKey: "Whisku.LinkEnabled")
        link.start(code: code)
    }

    @objc func createCode() {
        let code = CatLinkCode.generate(server: .global)
        start(code)
        let alert = NSAlert()
        alert.messageText = Loc.sendThisPairingCode
        alert.informativeText = Loc.yourFriendPastesIt + Self.whatIsShared
        alert.accessoryView = selectableField(code.display)
        alert.addButton(withTitle: Loc.copyCode)
        alert.addButton(withTitle: Loc.done)
        NSApp.activate(ignoringOtherApps: true)
        if alert.runModal() == .alertFirstButtonReturn { copy(code.display) }
    }

    @objc func reconnect() {
        guard let code = savedCode else { return }
        start(code)
    }

    @objc func copyCode() {
        if let code = link.code { copy(code.display) }
    }

    @objc func disconnect() {
        defaults.set(false, forKey: "Whisku.LinkEnabled")
        link.stop()
    }

    @objc func togglePause() {
        let paused = !link.isPaused
        defaults.set(paused, forKey: "Whisku.LinkPaused")
        link.setPaused(paused)
        onIndicatorChange?(isLinkIndicatorOn)
    }

    @objc func explain() {
        let alert = NSAlert()
        alert.messageText = Loc.whatDoesCatLink
        alert.informativeText = Self.whatIsShared + Self.pauseAndDisconnect
        NSApp.activate(ignoringOtherApps: true)
        alert.runModal()
    }

    private func copy(_ text: String) {
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(text, forType: .string)
    }

    private func selectableField(_ text: String) -> NSTextField {
        let field = NSTextField(labelWithString: text)
        field.isSelectable = true
        field.font = .monospacedSystemFont(ofSize: 15, weight: .semibold)
        field.sizeToFit()
        return field
    }

    // MARK: Demo — a pretend friend, entirely local (nothing is sent)

    @objc func runDemo() {
        let duration: CFTimeInterval = 24
        demoUntil = CACurrentMediaTime() + duration
        var script: [(CFTimeInterval, CatLinkEvent)] = []
        let others = CatCoatTheme.allCases.filter { $0 != CatSettings.shared.coatTheme }
        let coat = others.randomElement() ?? .siamese
        script.append((0, CatLinkEvent(k: "hello", coat: CatLinkEvent.themeName(coat), kb: "classicMilk",
                                       eye: CatLinkEvent.themeName(coat.defaultEye), hp: false, pl: false)))
        // 0.5–5 s: typing bursts with both paws
        var t: CFTimeInterval = 0.5, id = 1
        while t < 5 {
            let side = Bool.random() ? "l" : "r"
            script.append((t, CatLinkEvent(k: "kd", id: id, s: side)))
            script.append((t + 0.07, CatLinkEvent(k: "ku", id: id)))
            id += 1
            t += Double.random(in: 0.1...0.22)
            if Int.random(in: 0..<9) == 0 { t += 0.6 }
        }
        // 6–8.5 s: waving the mouse fast (hunting eyes), 9–10.5 s: scrolling, 11 s: a click
        for i in 0..<25 {
            let phase = Double(i) * 0.6
            script.append((6 + Double(i) * 0.1, CatLinkEvent(k: "m", x: 0.5 + 0.3 * sin(phase), y: 0.5,
                                                             vx: 1.6 * cos(phase), vy: 0)))
        }
        script.append((8.6, CatLinkEvent(k: "m", x: 0.6, y: 0.5, vx: 0, vy: 0)))
        for i in 0..<15 { script.append((9 + Double(i) * 0.1, CatLinkEvent(k: "w", d: 5))) }
        script.append((11, CatLinkEvent(k: "c", b: 0, d: 1)))
        script.append((11.12, CatLinkEvent(k: "c", b: 0, d: 0)))
        // 12.5 s: puts on headphones and plays music, 21 s: takes them off
        script.append((12.5, CatLinkEvent(k: "hello", coat: CatLinkEvent.themeName(coat), kb: "classicMilk",
                                          eye: CatLinkEvent.themeName(coat.defaultEye), hp: true, pl: true)))
        script.append((21, CatLinkEvent(k: "hello", coat: CatLinkEvent.themeName(coat), kb: "classicMilk",
                                        eye: CatLinkEvent.themeName(coat.defaultEye), hp: false, pl: false)))
        for (at, event) in script {
            DispatchQueue.main.asyncAfter(deadline: .now() + at) { [weak self] in self?.applyFriend(event) }
        }
        DispatchQueue.main.asyncAfter(deadline: .now() + duration + 0.1) { [weak self] in
            guard let self else { return }
            if self.link.status == .off || self.link.status == .friendPaused { self.remoteWindow?.orderOut(nil) }
            self.updateLabel()
        }
    }
}
