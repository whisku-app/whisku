import Foundation
import AppKit
import Carbon   // IsSecureEventInputEnabled
import Security
import CryptoKit
import UniformTypeIdentifiers

final class AppDelegate: NSObject, NSApplicationDelegate, NSMenuDelegate {
    private var statusItem: NSStatusItem!
    private(set) var overlayWindow: OverlayWindow!
    /// Runs the frames: 60 a second while the cats are busy, fewer while they idle or sleep.
    private let frames = FrameScheduler()
    private var lastMousePoll: CFTimeInterval = CACurrentMediaTime()
    private var lastSecureInputCheck: CFTimeInterval = 0
    /// Since when Secure Input has been on (0 = off). After a while, the menu says which app has it.
    private var secureInputSince: CFTimeInterval = 0
    static let secureInputNoticeDelay: CFTimeInterval = 15
    private(set) var isPetVisible = true
    private(set) var availableUpdateVersion: String?
    private var availableUpdateURL: URL?
    private var availableAssetURL: URL?
    private(set) var isUpdating = false
    private var isHandingOverToNewerCopy = false
    let catLink = CatLinkController()
    /// Hides the cats while a full-screen app is in front (unless "Show over full-screen games and apps" is on).
    private let fullScreen = FullScreenWatcher()

    /// Whisku's version, e.g. "1.0.0" (Info.plist CFBundleShortVersionString); release tags are "v" + it.
    var currentAppVersion: String {
        Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "1.0.0"
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        NSApp.setActivationPolicy(.accessory)
        if resolveDuplicateRunningCopies() { return }
        NSApp.mainMenu = SettingsWindow.makeMainMenu()   // never shown: ⌘C/⌘V/⌘W in the settings window
        SettingsWindow.shared.startDevHooks(app: self)   // test copies only
        // Whisku replaces KuroCat and Whiskerkey (earlier app IDs): two cats would both react to the keyboard.
        // (A test copy runs next to the real Whisku on purpose, so it leaves other apps alone.)
        if !DevBuild.isDev { KuroCatMigration.quitRunningKuroCat() }

        // The look the cat wore last time (its file must still be there and still be a valid look). Only that file is read
        // now; the rest of the folder (up to 200 looks) is read in the background, and then the choice is checked again
        // (the same look isn't got ready twice). At the first start the built-in looks are written first, as before.
        // If the cat window gives up the GPU, the worn look is got ready again for Core Graphics (off the main thread).
        NotificationCenter.default.addObserver(forName: CatCanvasView.gpuStoppedNotification, object: nil, queue: .main) { [weak self] _ in
            guard let self, let w = self.wearing else { return }
            self.wearing = nil
            self.worn = nil
            if let file = w.file, LookLibrary.shared.selected == file { self.wear(w.look, notifyFriend: false) }
        }
        let library = LookLibrary.shared
        if library.builtinsMade, let file = library.selected, let look = library.readLook(file) {
            wear(look, notifyFriend: false)
            library.reloadInBackground { [weak self] in self?.applySelectedLook() }
        } else {
            library.reload()
            applySelectedLook()
        }
        overlayWindow = OverlayWindow(defaultPlacement: DevBuild.isDev ? DevBuild.startOrigin : nil)
        DevBuild.addTag(to: overlayWindow.catView)
        overlayWindow.orderFrontRegardless()

        let catView = overlayWindow.catView
        catView.onRequestPermission = { [weak self] in
            self?.openInputMonitoringSettings()
        }
        catView.onRightClickMenu = { [weak self] event in
            guard let self else { return }
            let menu = self.buildMenu()
            NSMenu.popUpContextMenu(menu, with: event, for: self.overlayWindow.catView)
        }

        // Wire dual-layer InputEngine -> CatPhysics
        let engine = InputEngine.shared
        engine.onKeyDown = { [weak self] key in
            DispatchQueue.main.async {
                self?.overlayWindow.catView.physics.triggerKeyDown(key)
                self?.catLink.noteKeyDown(key)
                BreakReminderCenter.shared.noteInput()
                self?.frames.wake()
            }
        }
        engine.onKeyUp = { [weak self] key in
            DispatchQueue.main.async {
                self?.catLink.noteKeyUp(key)
                self?.frames.wake()
            }
        }
        engine.onMouseClick = { [weak self] button, isDown in
            DispatchQueue.main.async {
                self?.overlayWindow.catView.physics.triggerMouseClick(button: button, isDown: isDown)
                self?.catLink.noteClick(button: button, isDown: isDown)
                if isDown { BreakReminderCenter.shared.noteInput() }
                self?.frames.wake()
            }
        }
        engine.onMouseMove = { [weak self] in
            DispatchQueue.main.async { self?.frames.wake() }
        }
        engine.onScroll = { [weak self] delta in
            DispatchQueue.main.async {
                self?.overlayWindow.catView.physics.triggerScroll(delta: delta)
                self?.catLink.noteScroll(delta)
                BreakReminderCenter.shared.noteInput()
                self?.frames.wake()
            }
        }
        engine.start()

        // Sound output -> AirPods on (headphones) / off (speakers)
        let audio = AudioOutputMonitor.shared
        audio.onHeadphonesChange = { [weak self] isHeadphones, animated in
            self?.overlayWindow.catView.physics.setHeadphonesConnected(isHeadphones, animated: animated)
            self?.catLink.profileChanged()
        }
        audio.onPlayingChange = { [weak self] playing in
            self?.overlayWindow.catView.physics.headphonesPlaying = playing
            self?.catLink.profileChanged()
        }
        audio.start()

        // Claude Code: bubbles when a session finishes or waits for an approval (local only)
        catView.showsClaudeAlerts = true
        let claude = ClaudeAlertCenter.shared
        claude.isCatVisible = { [weak self] in self?.isPetVisible ?? false }
        claude.onAlert = { [weak self] alert in
            if alert.kind == .done { self?.overlayWindow.catView.physics.cheer() }
            self?.frames.wake()
        }
        claude.start()

        // Break reminder: the cat suggests a break after a long stretch of work (local only)
        catView.showsBreakReminder = true
        BreakReminderCenter.shared.start()

        // Cat Link: show a friend's cat, and ours on their screen
        catLink.menuProvider = { [weak self] in self?.buildMenu() ?? NSMenu() }
        catLink.onIndicatorChange = { [weak self] linked in self?.updateLinkIndicator(linked) }
        catLink.onFriendActivity = { [weak self] in self?.frames.wake() }
        catLink.setup(mainWindow: overlayWindow)

        setupStatusItem()
        if !DevBuild.isDev && KuroCatMigration.removeKuroCatLoginItem() {
            // KuroCat or Whiskerkey (earlier app IDs) started at login: Whisku does now.
            _ = setAutoStartEnabled(true)
        }
        if isAutoStartEnabled() {
            // Keep LaunchAgent path updated if user moved Whisku.app into /Applications
            _ = setAutoStartEnabled(true)
        }
        startRenderLoop()

        fullScreen.screen = { [weak self] in
            guard let frame = self?.overlayWindow.frame else { return NSScreen.main }
            return NSScreen.screens.first { $0.frame.intersects(frame) } ?? NSScreen.main
        }
        fullScreen.onChange = { [weak self] hide in
            guard let self else { return }
            if hide { self.overlayWindow.orderOut(nil) } else if self.isPetVisible { self.overlayWindow.orderFrontRegardless() }
            self.catLink.hiddenForFullScreen = hide
        }
        fullScreen.start()

        // Check this fork's GitHub Releases shortly after launch, then every few hours
        startUpdateChecks()
        guard !DevBuild.isDev else { return }   // a test copy never changes Claude Code's settings
        KuroCatMigration.repointRenamedClaudeHooks()
        DispatchQueue.main.asyncAfter(deadline: .now() + 4) {
            KuroCatMigration.offerCleanup()
            // After the cleanup question, never on top of it; one agent at a time.
            for agent in CodingAgent.allCases { ClaudeHook.setUpHooksOnFirstRun(agent: agent) }
        }
    }

    func applicationWillTerminate(_ notification: Notification) {
        // Quitting during launch because a newer copy is running: leave its stats alone.
        if isHandingOverToNewerCopy { return }
        frames.stop()
        catLink.shutdown()
        InputEngine.shared.flushStats()
        InputEngine.shared.stop()
    }

    // MARK: - One Whisku at a time (newest copy wins)

    /// Users often download a new Whisku.app while an older copy is still running (or is started
    /// by the login item from another folder). That old process kept running and kept announcing
    /// "new version available" even though they had already updated. Keep only the newest copy:
    /// quit older ones, or hand over to an already-running newer one. Returns true if THIS process quits.
    private func resolveDuplicateRunningCopies() -> Bool {
        guard let bundleID = Bundle.main.bundleIdentifier else { return false }
        let myPID = ProcessInfo.processInfo.processIdentifier
        let myURL = Bundle.main.bundleURL.standardizedFileURL
        let others = NSRunningApplication.runningApplications(withBundleIdentifier: bundleID)
            .filter { $0.processIdentifier != myPID }
        if others.isEmpty { return false }

        for other in others {
            guard let otherURL = other.bundleURL?.standardizedFileURL, otherURL != myURL,
                  let otherVersion = Self.shortVersion(ofAppAt: otherURL) else { continue }
            if isVersion(otherVersion, newerThan: currentAppVersion) {
                isHandingOverToNewerCopy = true
                _ = other.activate(options: [])
                NSApp.terminate(nil)
                return true
            }
        }
        for other in others {
            // Same path (replaced in place by an update) or an older/equal copy elsewhere.
            if !other.terminate() { _ = other.forceTerminate() }
            DispatchQueue.main.asyncAfter(deadline: .now() + 3.0) {
                if !other.isTerminated { _ = other.forceTerminate() }
            }
        }
        return false
    }

    /// Reads CFBundleShortVersionString straight from disk (Bundle(url:) may return cached info).
    private static func shortVersion(ofAppAt url: URL) -> String? {
        let plistURL = url.appendingPathComponent("Contents/Info.plist")
        guard let dict = NSDictionary(contentsOf: plistURL) as? [String: Any] else { return nil }
        return dict["CFBundleShortVersionString"] as? String
    }

    /// A newer Whisku.app that is already on disk (e.g. downloaded to ~/Downloads but never
    /// launched because LaunchServices just re-activated this running copy).
    private func newestDownloadedCopy() -> (url: URL, version: String)? {
        guard let bundleID = Bundle.main.bundleIdentifier else { return nil }
        let myURL = Bundle.main.bundleURL.standardizedFileURL
        var best: (url: URL, version: String)?
        for url in NSWorkspace.shared.urlsForApplications(withBundleIdentifier: bundleID) {
            let std = url.standardizedFileURL
            guard std != myURL, !std.path.contains("/.Trash/"),
                  let v = Self.shortVersion(ofAppAt: std),
                  isVersion(v, newerThan: best?.version ?? currentAppVersion) else { continue }
            best = (std, v)
        }
        return best
    }

    private func switchToDownloadedCopy(_ url: URL) {
        let config = NSWorkspace.OpenConfiguration()
        config.createsNewApplicationInstance = true
        NSWorkspace.shared.openApplication(at: url, configuration: config) { _, error in
            DispatchQueue.main.async {
                if error == nil { NSApp.terminate(nil) }
            }
        }
    }

    // MARK: - Frames (FrameScheduler: 60 a second while busy, fewer while idle or asleep)

    private func startRenderLoop() {
        frames.onFrame = { [weak self] now, dt in self?.frame(now: now, dt: dt) ?? .full }
        frames.start()
    }

    /// Moves and draws both cats; returns the pace they want next.
    private func frame(now: CFTimeInterval, dt: CFTimeInterval) -> FramePace {
        let claude = ClaudeAlertCenter.shared
        claude.step(now: now)
        let breaks = BreakReminderCenter.shared
        breaks.step()
        overlayWindow.catView.physics.wantsAttention = claude.needsAttention || breaks.isWaving
        overlayWindow.catView.physics.bubblesShowing = !claude.alerts.isEmpty || breaks.isShowingBubble
        overlayWindow.catView.physics.workedHours = breaks.workedHours
        // A password field turns on Secure Input: the cat hides every key and covers its eyes.
        if now - lastSecureInputCheck > 0.25 {
            lastSecureInputCheck = now
            let secure = IsSecureEventInputEnabled()
            overlayWindow.catView.physics.passwordFocused = secure
            if !secure { secureInputSince = 0 } else if secureInputSince == 0 { secureInputSince = now }
        }
        // Mouse speed is measured once per frame, over the real time since the last one (Cat Link needs it even
        // while our cat is hidden).
        InputEngine.shared.pollMouse(dt: CGFloat(min(now - lastMousePoll, FrameScheduler.maxCatchUp)))
        lastMousePoll = now
        var pace = FramePace.hidden
        if isPetVisible {
            let view = overlayWindow.catView
            for step in FrameScheduler.steps(now: now, dt: dt) {
                view.physics.step(dt: step.dt, windowFrameInScreen: overlayWindow.frame, clock: step.clock)
            }
            view.updateHoverAndClickThrough()
            view.needsDisplay = true
            pace = view.isDragging || claude.isAppearing(now: now) ? .full : view.physics.framePace(now: now)
        }
        return max(pace, catLink.step(now: now, dt: dt))
    }

    // MARK: - Menu Bar Icon & Menu

    private func setupStatusItem() {
        statusItem = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
        if let button = statusItem.button {
            button.image = makeMenuBarCatIcon()
            button.toolTip = Loc.whiskuKeyboardCat
        }
        updateLinkIndicator(false)   // a test copy shows its label (DEV, ARCH, TEST, PROMO) next to its cat
        let menu = NSMenu()
        menu.delegate = self
        statusItem.menu = menu
    }

    /// A small 🔗 next to the menu bar cat while linked with an online friend (and DEV, ARCH, … in a test copy).
    private func updateLinkIndicator(_ linked: Bool) {
        guard let statusItem, let button = statusItem.button else { return }
        let title = (DevBuild.isDev ? DevBuild.label : "") + (linked ? "🔗" : "")
        statusItem.length = title.isEmpty ? NSStatusItem.squareLength : NSStatusItem.variableLength
        button.title = title
        button.imagePosition = title.isEmpty ? .imageOnly : .imageLeft
        button.toolTip = !linked ? Loc.whiskuKeyboardCat
            : catLink.isSharingPaused ? Loc.whiskuKeyboardCatCat
            : Loc.whiskuKeyboardCatCatLink
    }

    func menuNeedsUpdate(_ menu: NSMenu) {
        menu.removeAllItems()
        for item in buildMenu().items {
            item.menu?.removeItem(item)
            menu.addItem(item)
        }
    }

    /// The menu: the same from the cat (right-click), the friend's cat and the menu bar icon. Kept short:
    /// everything else is in Settings. Lines that only matter sometimes appear only then.
    func buildMenu() -> NSMenu {
        let menu = NSMenu()
        let engine = InputEngine.shared

        if DevBuild.isDev {
            menu.addItem(disabledItem(Loc.whiskuDevTestBuild(DevBuild.name)))
            // Test copies only: compare the GPU drawing with Core Graphics (English only: never in a release).
            let gpu = NSMenuItem(title: "Draw with the GPU (restarts)", action: #selector(toggleGPUDrawing), keyEquivalent: "")
            gpu.target = self
            gpu.state = GPUCanvas.preferred ? .on : .off
            menu.addItem(gpu)
        }

        // Only while the keyboard permission is missing: how to fix it, then a restart to pick it up.
        if engine.status == .needsPermission {
            menu.addItem(actionItem(Loc.openSystemSettingsTo,
                                    #selector(openInputMonitoringSettings)))
            menu.addItem(actionItem(Loc.restartWhiskuAfterAllowing, #selector(relaunchApp)))
            menu.addItem(.separator())
        }

        // An app has kept Secure Input on for a while: macOS hides all typing from the cat until it lets go.
        if let holder = secureInputHolderName {
            menu.addItem(actionItem(Loc.isHidingYourTyping(holder),
                                    #selector(explainSecureInput)))
            menu.addItem(.separator())
        }

        let keys = NumberFormatter.localizedString(from: NSNumber(value: engine.totalKeystrokesToday), number: .decimal)
        menu.addItem(disabledItem(Loc.keysToday(keys)))
        if let text = BreakReminderCenter.shared.menuText {
            // One item, two lines: the working time and, under it, the next break.
            let item = actionItem("", #selector(openAlertsSettings))
            item.attributedTitle = NSAttributedString(string: text, attributes: [.font: NSFont.menuFont(ofSize: 0)])
            menu.addItem(item)
        }
        if let line = catLink.menuStatusLine { menu.addItem(actionItem(line, #selector(openCatLinkSettings))) }
        menu.addItem(.separator())

        // Which cats to show. Without Cat Link there's only ours; with it, ours and the friend's
        // independently, or both at once.
        if catLink.isOn {
            let showMenu = NSMenu()
            showMenu.addItem(actionItem(Loc.myCat, #selector(toggleVisibility), on: isPetVisible))
            showMenu.addItem(actionItem(Loc.friendSCat, #selector(toggleFriendVisibility), on: catLink.showFriendCat))
            showMenu.addItem(.separator())
            showMenu.addItem(actionItem(Loc.showAll, #selector(showAllCats)))
            showMenu.addItem(actionItem(Loc.hideAll, #selector(hideAllCats)))
            let showParent = NSMenuItem(title: Loc.catsToShow, action: nil, keyEquivalent: "")
            showParent.submenu = showMenu
            menu.addItem(showParent)
        } else {
            menu.addItem(actionItem(Loc.showMyCat, #selector(toggleVisibility), on: isPetVisible))
        }
        menu.addItem(actionItem(Loc.catLook, #selector(openCatSettings)))   // look, eyes, keyboard, size
        menu.addItem(actionItem(Loc.showKeyBubbles, #selector(toggleKeyBubbles), on: CatSettings.shared.showKeyBadges))
        if catLink.isOn {
            menu.addItem(actionItem(Loc.pauseSharingMyCat, #selector(toggleSharingPaused), on: catLink.isSharingPaused))
        }
        menu.addItem(actionItem(Loc.moveToCorner, #selector(resetPosition)))
        menu.addItem(.separator())

        if let ver = availableUpdateVersion {
            let item = actionItem(isUpdating ? Loc.downloadingUpdate(ver)
                                             : Loc.newVersionClickTo(ver),
                                  #selector(openUpdateDownload))
            item.isEnabled = !isUpdating
            menu.addItem(item)
        }
        // No ⌘ shortcuts shown: they'd widen the menu, and a pop-up menu can't use them anyway.
        menu.addItem(actionItem(Loc.aboutWhisku, #selector(openAboutSettings)))
        menu.addItem(actionItem(Loc.settingsCatLinkAnd, #selector(openSettings)))
        menu.addItem(actionItem(Loc.quitWhisku, #selector(quitApp)))
        return menu
    }

    /// The app that has kept Secure Input on for a while (nil while it's off, or only briefly on, as when
    /// you type a password). macOS reports the app that owns the process that turned it on.
    var secureInputHolderName: String? {
        guard secureInputSince > 0, CACurrentMediaTime() - secureInputSince >= Self.secureInputNoticeDelay,
              IsSecureEventInputEnabled() else { return nil }
        let pid = (CGSessionCopyCurrentDictionary() as? [String: Any])?["kCGSSessionSecureInputPID"] as? Int
        if let pid, pid_t(pid) == ProcessInfo.processInfo.processIdentifier { return nil }
        // Whisku never turns Secure Input on; a command-line tool that does gets credited to some other app.
        guard let app = pid.flatMap({ NSRunningApplication(processIdentifier: pid_t($0)) }), let name = app.localizedName,
              !(app.bundleIdentifier ?? "").hasPrefix("app.whisku") else { return Loc.anotherApp }
        return name
    }

    @objc func explainSecureInput() {
        let name = secureInputHolderName ?? Loc.anotherApp
        let alert = NSAlert()
        alert.messageText = Loc.hasSecureInputOn(name)
        alert.informativeText = Loc.whileSecureInputIs(name)
        alert.addButton(withTitle: Loc.ok)
        NSApp.activate(ignoringOtherApps: true)
        alert.runModal()
    }

    private func actionItem(_ title: String, _ action: Selector, on: Bool? = nil) -> NSMenuItem {
        let item = NSMenuItem(title: title, action: action, keyEquivalent: "")
        item.target = self
        if let on { item.state = on ? .on : .off }
        return item
    }

    private func disabledItem(_ title: String) -> NSMenuItem {
        let item = NSMenuItem(title: title, action: nil, keyEquivalent: "")
        item.isEnabled = false
        return item
    }

    // MARK: - Actions

    @objc func openInputMonitoringSettings() {
        InputEngine.shared.requestPermissionsAndOpenSettings()
    }

    @objc private func toggleVisibility() {
        isPetVisible.toggle()
        if isPetVisible {
            if !fullScreen.isHiding { overlayWindow.orderFrontRegardless() }   // else: once the full-screen app is gone
        } else {
            overlayWindow.orderOut(nil)
        }
    }

    @objc private func toggleFriendVisibility() {
        catLink.showFriendCat.toggle()
    }

    /// The same switch as Settings › Fun › Show key bubbles (an open Settings window shows it within a second).
    @objc private func toggleKeyBubbles() { CatSettings.shared.showKeyBadges.toggle() }

    @objc private func showAllCats() {
        if !isPetVisible { toggleVisibility() }
        catLink.showFriendCat = true
    }

    @objc private func hideAllCats() {
        if isPetVisible { toggleVisibility() }
        catLink.showFriendCat = false
    }

    func setFullScreenOverlay(_ on: Bool) {
        CatSettings.shared.fullScreenOverlay = on
        overlayWindow.applyWindowLevelAndBehavior()
        catLink.applyWindowLevel()
        fullScreen.check()   // takes effect at once, not only after a restart
    }

    @objc private func toggleSharingPaused() { catLink.togglePause() }

    @objc func openSettings() { SettingsWindow.shared.show(app: self) }

    @objc private func openCatLinkSettings() { SettingsWindow.shared.show(app: self, tab: .catLink) }

    @objc private func openAlertsSettings() { SettingsWindow.shared.show(app: self, tab: .alerts) }

    @objc private func openCatSettings() { SettingsWindow.shared.show(app: self, tab: .cat) }

    @objc private func openAboutSettings() { SettingsWindow.shared.show(app: self, tab: .about) }

    // MARK: - Launch at Login (macOS LaunchAgent — works reliably for signed & ad-hoc builds)

    private var launchAgentURL: URL {
        let dir = FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Library/LaunchAgents", isDirectory: true)
        return dir.appendingPathComponent("\(Self.launchAgentLabel).plist")
    }

    static let launchAgentLabel = DevBuild.isDev ? (Bundle.main.bundleIdentifier ?? "app.whisku.dev") : "app.whisku"

    func isAutoStartEnabled() -> Bool {
        FileManager.default.fileExists(atPath: launchAgentURL.path)
    }

    @discardableResult
    func setAutoStartEnabled(_ enable: Bool) -> Bool {
        let fm = FileManager.default
        let url = launchAgentURL
        if enable {
            do {
                try fm.createDirectory(at: url.deletingLastPathComponent(), withIntermediateDirectories: true)
                let appPath = Bundle.main.bundlePath
                let plist: [String: Any] = [
                    "Label": Self.launchAgentLabel,
                    "ProgramArguments": ["/usr/bin/open", "-a", appPath],
                    "RunAtLoad": true,
                    "KeepAlive": false
                ]
                let data = try PropertyListSerialization.data(fromPropertyList: plist, format: .xml, options: 0)
                try data.write(to: url, options: .atomic)
                return true
            } catch {
                return false
            }
        } else {
            do {
                if fm.fileExists(atPath: url.path) {
                    try fm.removeItem(at: url)
                }
                return true
            } catch {
                return false
            }
        }
    }

    func setLanguage(_ language: AppLanguage) {
        L10n.setting = language
        // Menus are rebuilt each time they open; refresh what is already on screen.
        updateLinkIndicator(catLink.isLinkIndicatorOn)
        catLink.languageChanged()
        overlayWindow.catView.needsDisplay = true
        SettingsWindow.shared.languageChanged()
    }

    func runMosquitoDemo() {
        overlayWindow.catView.physics.summonMosquito()
    }

    func setScale(_ scale: CGFloat) {
        overlayWindow.applyScale(scale)
        catLink.applyScale(scale)
    }

    // MARK: Looks

    /// Every cat is a look file (the four built-in cats too). Puts on the look in `file` (after asking about colors not
    /// saved yet): the coat setting becomes the look's base cat, and the eye color setting the closest of the six to the
    /// look's (what Cat Link sends).
    func setLook(_ file: String) {
        guard LookLibrary.shared.look(file) != nil, file != LookLibrary.shared.selected else { return }
        confirmUnsavedColors { [weak self] in
            guard let self, let look = LookLibrary.shared.look(file) else { return }
            LookColorPanel.shared.close()
            LookLibrary.shared.selected = file
            self.wear(look, notifyFriend: true)
            SettingsWindow.shared.looksChanged()
        }
    }

    /// Puts a look on. It's got ready off the main thread (LookLoader: a huge look takes a while to cut into pieces and
    /// make into pictures); the cat keeps what it wears until then. Colors picked but not saved for this look stay on.
    private func wear(_ look: Look, notifyFriend: Bool) {
        let file = LookLibrary.shared.selected
        wearing = (file, look)
        LookLoader.shared.prepare(look) { [weak self] paint in
            guard let self else { return }
            self.worn = file.map { (file: $0, paint: paint) }
            if let file, ColorDraft.shared.touches(file) {
                CatRenderer.activeLook = paint.recolored(ColorDraft.shared.applied(to: look, file: file))
            } else {
                CatRenderer.activeLook = paint
            }
            self.wearSettings(paint, notifyFriend: notifyFriend)
        }
    }

    /// The look ready on the cat, without colors picked but not saved: those are laid on it (recolored).
    private var worn: (file: String, paint: LookPaint)?
    /// The look last asked for (ready or still being got ready), so the same file with the same look isn't got ready again.
    private var wearing: (file: String?, look: Look)?

    private func wearSettings(_ paint: LookPaint, notifyFriend: Bool) {
        let settings = CatSettings.shared
        let eye = paint.eyes.map(EyeColorTheme.nearest) ?? paint.baseCoat.defaultEye
        guard settings.coatTheme != paint.baseCoat || settings.eyeTheme != eye else { return }
        settings.coatTheme = paint.baseCoat   // the Shorthair, not the black cat its look is drawn on
        settings.eyeTheme = eye
        if notifyFriend { catLink.profileChanged() }
    }

    // MARK: The color row: unsaved colors, Save, Reset, Return to default

    var hasUnsavedColors: Bool { !ColorDraft.shared.isEmpty }

    /// Settings › Cat's color row: a picked color (nil: taken off) shows on the cat at once; the file changes only on Save.
    func draftColor(_ key: LookColorKey, _ color: LookColor?) {
        let library = LookLibrary.shared
        guard let file = library.selected, let look = library.look(file) else { return }
        ColorDraft.shared.set(key, color, file: file, look: look)
        // Only the cat's colors change: the paint, its pieces and pictures stay (made again only if not ready yet).
        if let worn, worn.file == file {
            CatRenderer.activeLook = worn.paint.recolored(ColorDraft.shared.applied(to: look, file: file))
        } else {
            wear(look, notifyFriend: false)
        }
        SettingsWindow.shared.looksChanged()
    }

    /// Save: the picked colors go into the look's file. If it can't be written, Whisku says so and the cat goes back to
    /// the file as it is.
    /// Save: the picked colors go into the look's file, off the main thread. `then` (switching looks, closing Settings)
    /// runs once the file is written and listed. A color picked again meanwhile stays picked (it's newer than the file).
    /// If the file can't be written, Whisku says so and the cat goes back to the file as it is.
    func saveColors(then: (() -> Void)? = nil) {
        let draft = ColorDraft.shared
        // The colors leave the draft at once (Settings hides Save and Reset; nothing asks about them again), and stay on
        // the cat while they're written.
        guard let started = draft.startSaving() else { then?(); return }
        let file = started.file
        // In the row's order, so the same changes always give the same file (new keys go at the end in this order).
        let changes = LookPalette.keys.compactMap { key in started.changes[key].map { (key, $0) } }
        SettingsWindow.shared.looksChanged()
        LookLibrary.shared.setColorsInBackground(changes, in: file) { [weak self] saved in
            guard let self else { return }
            draft.finishSaving(started.changes, file: file, ok: saved)
            self.applySelectedLook(notifyFriend: true)
            SettingsWindow.shared.looksChanged()
            if !saved { self.showCantSaveLook() }
            then?()
        }
    }

    /// Reset: the picked colors are thrown away; the cat goes back to the file (which never changed).
    func discardColors() {
        LookColorPanel.shared.close()
        ColorDraft.shared.clear()
        applySelectedLook()
        SettingsWindow.shared.looksChanged()
    }

    /// Before leaving the worn look (another look, Import…, closing Settings) with colors not saved: Save, Don't Save
    /// or Cancel. `then` runs unless it's Cancel.
    func confirmUnsavedColors(_ then: @escaping () -> Void) {
        let draft = ColorDraft.shared
        guard let file = draft.file, !draft.isEmpty else { then(); return }
        let alert = NSAlert()
        alert.messageText = Loc.saveColorChanges(LookLibrary.shared.look(file)?.name ?? file)
        alert.addButton(withTitle: Loc.save)
        alert.addButton(withTitle: Loc.dontSave)
        alert.addButton(withTitle: Loc.cancel).keyEquivalent = "\u{1b}"
        let finish: (NSApplication.ModalResponse) -> Void = { [weak self] response in
            guard let self else { return }
            switch response {
            case .alertFirstButtonReturn: self.saveColors(then: then)
            case .alertSecondButtonReturn: self.discardColors(); then()
            default: SettingsWindow.shared.looksChanged()   // the Look list shows the worn look again
            }
        }
        if let window = SettingsWindow.shared.visibleWindow { alert.beginSheetModal(for: window, completionHandler: finish) } else { finish(alert.runModal()) }
    }

    /// Settings › Cat's Return to default (a built-in cat's look that was changed, in its file or with colors not saved
    /// yet): after asking, the colors not saved go and its default goes back into its file.
    func returnLookToDefault(asking: Bool = true) {
        let library = LookLibrary.shared
        guard let file = library.selected, let look = library.look(file),
              library.canReturnToDefault(file, shown: ColorDraft.shared.applied(to: look, file: file)) else { return }
        let goBack = { [weak self] in
            guard let self else { return }
            // The file is written unless it's as it came and no Save is still being written into it.
            let write = library.canReturnToDefault(file) || ColorDraft.shared.savingFile == file
            LookColorPanel.shared.close()
            ColorDraft.shared.dropAll()
            let finish = { [weak self] (written: Bool) in
                guard let self else { return }
                self.applySelectedLook(notifyFriend: true)
                SettingsWindow.shared.looksChanged()
                if !written { self.showCantSaveLook() }
            }
            if write { library.returnToDefault(file, done: finish) } else { finish(true) }
        }
        guard asking else { goBack(); return }
        let alert = NSAlert()
        alert.messageText = Loc.returnToDefaultQuestion(look.name)
        alert.addButton(withTitle: Loc.returnToDefault)
        alert.addButton(withTitle: Loc.cancel).keyEquivalent = "\u{1b}"
        let finish: (NSApplication.ModalResponse) -> Void = { response in if response == .alertFirstButtonReturn { goBack() } }
        if let window = SettingsWindow.shared.visibleWindow { alert.beginSheetModal(for: window, completionHandler: finish) } else { finish(alert.runModal()) }
    }

    private func showCantSaveLook() {
        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = Loc.cantSaveLook
        alert.informativeText = Loc.cantSaveLookDetail
        alert.addButton(withTitle: Loc.ok)
        if let window = SettingsWindow.shared.visibleWindow { alert.beginSheetModal(for: window) } else { alert.runModal() }
    }

    /// At launch, and each time Settings opens (after the folder is read again): wear the chosen look as its file is now
    /// (an AI agent may have changed it), or another if it's gone or no longer valid (LookLibrary.preferred). The four
    /// built-in cats are saved as looks at the first start (an update from 1.5 keeps the cat and eye color worn so far),
    /// and again whenever the folder has no looks.
    /// `notifyFriend`: tell Cat Link if the base cat or eye color changed (from Settings; at launch Cat Link sends them
    /// when it starts).
    func applySelectedLook(notifyFriend: Bool = false) {
        let library = LookLibrary.shared, settings = CatSettings.shared
        let worn = library.selected.flatMap { library.look($0) } != nil
        let wasEmpty = library.entries.isEmpty
        if !library.builtinsMade || wasEmpty {
            let keep: CatCoatTheme? = !library.builtinsMade && !worn ? settings.coatTheme : nil
            let eye = settings.eyeTheme
            library.makeBuiltinLooks { $0 == keep ? eye : $0.defaultEye }
        }
        library.makeExtraLooks(again: wasEmpty)   // TenMillion and Huahua, once (again if the folder was empty)
        library.findBuiltinLooks()
        if library.selected.flatMap({ library.look($0) }) == nil { library.selected = library.preferred(for: settings.coatTheme) }
        if let file = library.selected, let look = library.look(file) {
            // Colors picked but not saved stay on the cat (only for this look; wear lays them on).
            if ColorDraft.shared.file != nil && ColorDraft.shared.file != file { ColorDraft.shared.clear() }
            // Already worn (or being got ready) as the file is now: only the picked colors may have changed.
            if let w = wearing, w.file == file, w.look == look {
                if let ready = self.worn, ready.file == file {
                    CatRenderer.activeLook = ColorDraft.shared.touches(file)
                        ? ready.paint.recolored(ColorDraft.shared.applied(to: look, file: file)) : ready.paint
                }
                return
            }
            // Only the file's colors changed (a save): the worn look's pieces and pictures are kept. Only when nothing else is
            // being got ready (the ready paint is the one last asked for): otherwise wear() below replaces that request.
            if let w = wearing, w.file == file, let ready = self.worn, ready.file == file, ready.paint.look == w.look,
               ready.paint.look.base == look.base, ready.paint.look.parts == look.parts {
                let paint = ready.paint.recolored(look)
                wearing = (file, look)
                self.worn = (file, paint)
                CatRenderer.activeLook = ColorDraft.shared.touches(file) ? paint.recolored(ColorDraft.shared.applied(to: look, file: file)) : paint
                wearSettings(paint, notifyFriend: notifyFriend)
                return
            }
            wear(look, notifyFriend: notifyFriend)
        } else {   // nothing to wear (the folder can't be written): the coat setting's cat
            library.selected = nil
            LookLoader.shared.cancel()   // a look still being got ready mustn't land on top of this
            wearing = nil
            CatRenderer.activeLook = nil
        }
    }

    /// Settings › Cat › Import…: pick a look file, check it, copy it into the looks folder and put it on (after asking
    /// about colors not saved yet).
    func importLook(from window: NSWindow?) {
        confirmUnsavedColors { [weak self] in self?.pickLookFile(from: window) }
    }

    private func pickLookFile(from window: NSWindow?) {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [UTType(filenameExtension: "whiskulook"), .json].compactMap { $0 }
        panel.allowsMultipleSelection = false
        panel.canChooseDirectories = false
        let finish: (NSApplication.ModalResponse) -> Void = { [weak self] response in
            guard response == .OK, let url = panel.url, let self else { return }
            LookLibrary.shared.importFileInBackground(url) { [weak self] result in
            guard let self else { return }
            switch result {
            case .added(let entry):
                self.setLook(entry.file)
            case .refused(let problems):
                let alert = NSAlert()
                alert.alertStyle = .warning
                alert.messageText = Loc.lookCantBeUsed
                let lines = problems.prefix(8).map(\.line) + (problems.count > 8 ? ["… \(problems.count - 8) more"] : [])
                alert.informativeText = lines.joined(separator: "\n")
                alert.addButton(withTitle: Loc.ok)
                alert.addButton(withTitle: Loc.copyProblems)
                // Every problem goes on the clipboard, to send back to the AI that made the file (whisku.app/look).
                let all = problems.map(\.line).joined(separator: "\n")
                let copy: (NSApplication.ModalResponse) -> Void = { response in
                    guard response == .alertSecondButtonReturn else { return }
                    NSPasteboard.general.clearContents()
                    NSPasteboard.general.setString(all, forType: .string)
                }
                if let window { alert.beginSheetModal(for: window, completionHandler: copy) } else { copy(alert.runModal()) }
            }
            SettingsWindow.shared.looksChanged()
            }
        }
        if let window { panel.beginSheetModal(for: window, completionHandler: finish) } else { finish(panel.runModal()) }
    }

    /// Settings › Cat › Delete: after asking, moves the worn look's file to the Trash; the cat then wears another.
    func deleteLook(_ file: String, from window: NSWindow?) {
        guard !LookLibrary.shared.isBuiltin(file), let entry = LookLibrary.shared.entries.first(where: { $0.file == file }) else { return }
        let alert = NSAlert()
        alert.messageText = Loc.deleteLookQuestion(entry.name)
        alert.informativeText = Loc.lookGoesToTrash
        alert.addButton(withTitle: Loc.deleteLook)
        alert.addButton(withTitle: Loc.cancel)
        let finish: (NSApplication.ModalResponse) -> Void = { [weak self] response in
            guard response == .alertFirstButtonReturn, let self else { return }
            LookColorPanel.shared.close()
            ColorDraft.shared.clear()   // colors not saved go with the look
            LookLibrary.shared.delete(file)
            self.applySelectedLook(notifyFriend: true)   // another look (the four built-in cats come back if none is left)
            SettingsWindow.shared.looksChanged()
        }
        if let window { alert.beginSheetModal(for: window, completionHandler: finish) } else { finish(alert.runModal()) }
    }

    func setKeyboardTheme(_ theme: KeyboardTheme) {
        CatSettings.shared.keyboardTheme = theme
        catLink.profileChanged()
    }

    @objc func resetPosition() {
        overlayWindow.resetPosition()
        catLink.resetPosition()
    }

    func runDemoBurst() {
        let keys: [PhysicalKey] = [.w, .a, .s, .d, .f, .j, .o, .e, .space, .leftShift]
        for (idx, k) in keys.enumerated() {
            DispatchQueue.main.asyncAfter(deadline: .now() + Double(idx) * 0.13) { [weak self] in
                self?.overlayWindow.catView.physics.triggerKeyDown(k)
            }
        }
    }

    @objc func relaunchApp() {
        let bundleURL = Bundle.main.bundleURL
        let config = NSWorkspace.OpenConfiguration()
        config.createsNewApplicationInstance = true
        NSWorkspace.shared.openApplication(at: bundleURL, configuration: config) { _, _ in
            DispatchQueue.main.async {
                NSApp.terminate(nil)
            }
        }
    }

    @objc private func quitApp() {
        NSApp.terminate(nil)
    }

    /// Test copies: switch between the GPU drawing and Core Graphics (the view picks one when it's made), then restart.
    @objc private func toggleGPUDrawing() {
        UserDefaults.standard.set(!GPUCanvas.preferred, forKey: "Whisku.GPU")
        relaunchApp()
    }

    // MARK: - Auto Update Checker & In-App Self-Updater

    /// Off in this fork: the endpoints below serve the upstream app, and "updating" would
    /// replace this fork with upstream's build. Kept as a switch so upstream merges stay simple.
    // MARK: - Updates (only from this fork's own GitHub Releases, never from upstream)

    private static let updateChecksEnabled = !DevBuild.isDev   // a test copy never updates itself
    private static let updateRepo = "whisku-app/whisku"
    private static let latestReleaseAPI = "https://api.github.com/repos/\(updateRepo)/releases/latest"
    private static let updatePageURLString = "https://github.com/\(updateRepo)/releases/latest"
    /// The update's file, the app inside it, and the app ID it must be signed with (by this app's certificate).
    /// Whiskerkey became Whisku in 1.1.0: both names are accepted (1.0.2 was the first to know Whisku.app).
    static let macAssetNames = ["Whisku-macOS-universal.zip", "Whiskerkey-macOS-universal.zip"]
    static let updateAppNames = ["Whisku", "Whiskerkey"]
    static let updateIdentifiers = ["app.whisku"]
    /// Certificates trusted for updates besides the running app's own (SHA-1 of the certificate). 1.1.0
    /// trusted "Whisku Code Signing" (9c5de642…) this way so it could update to 1.2.0, which is signed with it.
    static let nextCertificates: [String] = []

    /// KuroCat's releases (v1.3.3-mmccqq.N) are never updates for Whisku, even though their numbers
    /// are higher than 1.x.
    static func isWhiskerkeyRelease(_ tag: String) -> Bool { !tag.contains("mmccqq") }
    private static let updateCheckInterval: TimeInterval = 6 * 3600
    /// The newest version we already showed the "new version" prompt for (later checks only update the menu).
    private static let promptedTagKey = "Whisku.UpdatePromptedTag"
    private var availableAssetSize: Int?
    private var updateTimer: Timer?

    struct UpdateInfo {
        let tag: String
        let pageURL: URL?
        let assetURL: URL?
        let assetSize: Int?
    }

    @objc func manualCheckForUpdates() {
        checkForUpdates(manual: true)
    }

    @objc func openUpdateDownload() {
        performInAppUpdate()
    }

    private func startUpdateChecks() {
        guard Self.updateChecksEnabled else { return }
        DispatchQueue.main.asyncAfter(deadline: .now() + 2.5) { [weak self] in
            self?.checkForUpdates(manual: false)
        }
        updateTimer = Timer.scheduledTimer(withTimeInterval: Self.updateCheckInterval, repeats: true) { [weak self] _ in
            self?.checkForUpdates(manual: false)
        }
    }

    /// GitHub's "latest release" JSON -> tag, release page, and the macOS zip (URL + exact size).
    static func parseUpdateInfo(from data: Data) -> UpdateInfo? {
        guard let json = try? JSONSerialization.jsonObject(with: data) as? [String: Any],
              let tag = json["tag_name"] as? String, !tag.isEmpty else { return nil }
        let page = (json["html_url"] as? String).flatMap(URL.init(string:))
        let assets = json["assets"] as? [[String: Any]] ?? []
        let asset = Self.macAssetNames.lazy.compactMap { name in assets.first { ($0["name"] as? String) == name } }.first
        let assetURL = (asset?["browser_download_url"] as? String).flatMap(URL.init(string:))
        return UpdateInfo(tag: tag, pageURL: page, assetURL: assetURL, assetSize: asset?["size"] as? Int)
    }

    private enum UpdateCheckOutcome { case found(UpdateInfo), noRelease, failed }

    private func fetchLatestRelease(completion: @escaping (UpdateCheckOutcome) -> Void) {
        var req = URLRequest(url: URL(string: Self.latestReleaseAPI)!, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 15)
        req.setValue("Whisku/\(currentAppVersion)", forHTTPHeaderField: "User-Agent")
        req.setValue("application/vnd.github+json", forHTTPHeaderField: "Accept")
        URLSession.shared.dataTask(with: req) { data, response, error in
            let status = (response as? HTTPURLResponse)?.statusCode ?? 0
            let outcome: UpdateCheckOutcome
            if status == 404 {
                outcome = .noRelease
            } else if error == nil, status == 200, let data, let info = Self.parseUpdateInfo(from: data) {
                outcome = .found(info)
            } else {
                outcome = .failed
            }
            DispatchQueue.main.async { completion(outcome) }
        }.resume()
    }

    private func checkForUpdates(manual: Bool) {
        guard Self.updateChecksEnabled, !isUpdating else { return }
        fetchLatestRelease { [weak self] outcome in
            guard let self else { return }
            switch outcome {
            case .found(let info):
                self.handleUpdateResult(info, manual: manual)
            case .noRelease:
                if manual { self.showInfoAlert(title: Loc.upToDate, message: Loc.youHaveVNo(self.currentAppVersion)) }
            case .failed:
                if manual { self.showInfoAlert(title: Loc.couldnTCheckFor, message: Loc.couldnTReachGitHub) }
            }
        }
    }

    private func handleUpdateResult(_ info: UpdateInfo, manual: Bool) {
        guard Self.isWhiskerkeyRelease(info.tag) else {
            availableUpdateVersion = nil
            if manual {
                showInfoAlert(title: Loc.upToDate, message: Loc.vIsTheLatest(currentAppVersion))
            }
            return
        }
        if isVersion(info.tag, newerThan: currentAppVersion),
           let local = newestDownloadedCopy(), !isVersion(info.tag, newerThan: local.version) {
            // The user already downloaded the latest version; they are just still running the old copy.
            NSApp.activate(ignoringOtherApps: true)
            let alert = NSAlert()
            alert.alertStyle = .informational
            alert.messageText = Loc.youVeAlreadyDownloaded(local.version)
            alert.informativeText = Loc.butTheOldV(currentAppVersion, Bundle.main.bundlePath, local.url.path)
            alert.addButton(withTitle: Loc.switchToTheNew)
            alert.addButton(withTitle: Loc.later)
            if alert.runModal() == .alertFirstButtonReturn {
                switchToDownloadedCopy(local.url)
            }
            return
        }
        if isVersion(info.tag, newerThan: currentAppVersion) {
            availableUpdateVersion = info.tag
            availableUpdateURL = info.pageURL
            availableAssetURL = info.assetURL
            availableAssetSize = info.assetSize
            // Ask once per new version; after "later" the menu keeps offering it.
            let defaults = UserDefaults.standard
            if manual || defaults.string(forKey: Self.promptedTagKey) != info.tag {
                defaults.set(info.tag, forKey: Self.promptedTagKey)
                promptUpdateAvailable(latestTag: info.tag)
            }
        } else {
            availableUpdateVersion = nil
            if manual {
                showInfoAlert(title: Loc.upToDate, message: Loc.vIsTheLatest(currentAppVersion))
            }
        }
    }

    /// True if the app at `url` is signed with the same certificate as this one (it satisfies this
    /// app's designated requirement). Only such builds may replace this app: a tampered download is
    /// refused, and macOS keeps the Input Monitoring permission across the update.
    static func isSignedLikeThisApp(_ url: URL) -> Bool {
        var me: SecCode?
        guard SecCodeCopySelf([], &me) == errSecSuccess, let me else { return false }
        var myStatic: SecStaticCode?
        guard SecCodeCopyStaticCode(me, [], &myStatic) == errSecSuccess, let myStatic else { return false }
        return isSigned(url, likeApp: myStatic)
    }

    /// True if `url` is a valid app signed with the same certificate as `reference`, under one of
    /// `updateIdentifiers`. An ad-hoc signed reference accepts nothing.
    static func isSigned(_ url: URL, likeApp reference: SecStaticCode) -> Bool {
        guard let requirement = updateRequirement(likeApp: reference) else { return false }
        var newCode: SecStaticCode?
        guard SecStaticCodeCreateWithPath(url as CFURL, [], &newCode) == errSecSuccess, let newCode else { return false }
        let flags = SecCSFlags(rawValue: SecCSFlags.RawValue(kSecCSCheckAllArchitectures | kSecCSStrictValidate | kSecCSCheckNestedCode))
        return SecStaticCodeCheckValidity(newCode, flags, requirement) == errSecSuccess
    }

    /// `(certificate leaf = H"<the reference's leaf>" or <nextCertificates>) and (identifier "…" or …)`.
    /// An ad-hoc signed reference has no certificate, so it accepts nothing.
    static func updateRequirement(likeApp reference: SecStaticCode) -> SecRequirement? {
        var info: CFDictionary?
        guard SecCodeCopySigningInformation(reference, SecCSFlags(rawValue: kSecCSSigningInformation), &info) == errSecSuccess,
              let dict = info as? [String: Any],
              let certificates = dict[kSecCodeInfoCertificates as String] as? [SecCertificate],
              let leaf = certificates.first else { return nil }
        let hash = Insecure.SHA1.hash(data: SecCertificateCopyData(leaf) as Data).map { String(format: "%02x", $0) }.joined()
        let identifiers = updateIdentifiers.map { "identifier \"\($0)\"" }.joined(separator: " or ")
        let trusted = ([hash] + nextCertificates.filter { $0 != hash }).map { "certificate leaf = H\"\($0)\"" }.joined(separator: " or ")
        var requirement: SecRequirement?
        guard SecRequirementCreateWithString("(\(trusted)) and (\(identifiers))" as CFString, [], &requirement) == errSecSuccess else { return nil }
        return requirement
    }

    /// The app inside an extracted update (Whisku.app).
    static func updatedApp(in folder: URL) -> URL? {
        for name in updateAppNames {
            let app = folder.appendingPathComponent("\(name).app")
            if FileManager.default.isExecutableFile(atPath: app.appendingPathComponent("Contents/MacOS/\(name)").path) { return app }
        }
        return nil
    }

    /// The shell script that replaces the running app once it has quit. The update keeps its own name
    /// (if it differs, the new app goes next to the old one, which is removed). On failure the old app is put back.
    /// `open` is the command that starts an app (tests pass `true`).
    static func installScript(pid: Int32, currentApp: URL, newApp: URL, workDir: URL, open: String = "open -n") -> String {
        func q(_ s: String) -> String { "'" + s.replacingOccurrences(of: "'", with: "'\\''") + "'" }
        let old = q(currentApp.path)
        let dstURL = currentApp.deletingLastPathComponent().appendingPathComponent(newApp.lastPathComponent)
        let dst = q(dstURL.path)
        let renamed = dstURL.standardizedFileURL != currentApp.standardizedFileURL
        return """
        while kill -0 \(pid) 2>/dev/null; do sleep 0.2; done
        rm -rf \(old).bak \(dst).bak
        if mv \(old) \(old).bak && { \(renamed ? "[ ! -e \(dst) ] || mv \(dst) \(dst).bak; " : "")/usr/bin/ditto \(q(newApp.path)) \(dst); }; then
            rm -rf \(old).bak \(dst).bak
            \(open) \(dst)
        else
            \(renamed ? "rm -rf \(dst); mv \(dst).bak \(dst) 2>/dev/null; " : "")mv \(old).bak \(old) 2>/dev/null
            \(open) \(old)
        fi
        rm -rf \(q(workDir.path))
        """
    }

    /// Compares the numbers in two versions: "v1.3.3-mmccqq.5" is [1, 3, 3, 5], newer than "1.3.3".
    static func isVersion(_ lhs: String, newerThan rhs: String) -> Bool {
        func parse(_ v: String) -> [Int] {
            v.split(whereSeparator: { !$0.isNumber }).map { Int($0) ?? 0 }
        }
        let a = parse(lhs)
        let b = parse(rhs)
        let count = max(a.count, b.count)
        for i in 0..<count {
            let va = i < a.count ? a[i] : 0
            let vb = i < b.count ? b[i] : 0
            if va != vb { return va > vb }
        }
        return false
    }

    private func isVersion(_ lhs: String, newerThan rhs: String) -> Bool { Self.isVersion(lhs, newerThan: rhs) }

    private func promptUpdateAvailable(latestTag: String) {
        NSApp.activate(ignoringOtherApps: true)
        let alert = NSAlert()
        alert.alertStyle = .informational
        alert.messageText = Loc.whiskuIsAvailable(latestTag)
        alert.informativeText = Loc.currentVersionVLatest(currentAppVersion, latestTag, Bundle.main.bundlePath)
        alert.addButton(withTitle: Loc.updateNow)
        alert.addButton(withTitle: Loc.openDownloadPage)
        alert.addButton(withTitle: Loc.later)
        let resp = alert.runModal()
        if resp == .alertFirstButtonReturn {
            performInAppUpdate()
        } else if resp == .alertSecondButtonReturn {
            let fallback = URL(string: Self.updatePageURLString)!
            NSWorkspace.shared.open(availableUpdateURL ?? fallback)
        }
    }

    private func showSignatureMismatchAlert() {
        NSApp.activate(ignoringOtherApps: true)
        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = Loc.thisUpdateWasnT
        alert.informativeText = Loc.theDownloadedVersionIsn
        alert.addButton(withTitle: Loc.openDownloadPage)
        alert.addButton(withTitle: Loc.cancel)
        if alert.runModal() == .alertFirstButtonReturn {
            NSWorkspace.shared.open(availableUpdateURL ?? URL(string: Self.updatePageURLString)!)
        }
    }

    private func performInAppUpdate() {
        guard !isUpdating else { return }
        guard let assetURL = availableAssetURL else {
            // This release has no macOS download (yet): show the release page instead.
            NSWorkspace.shared.open(availableUpdateURL ?? URL(string: Self.updatePageURLString)!)
            return
        }
        let expectedSize = availableAssetSize
        isUpdating = true

        var req = URLRequest(url: assetURL, cachePolicy: .reloadIgnoringLocalCacheData, timeoutInterval: 60)
        req.setValue("Whisku/\(currentAppVersion)", forHTTPHeaderField: "User-Agent")

        URLSession.shared.downloadTask(with: req) { [weak self] tempURL, response, error in
            guard let self else { return }
            let httpStatus = (response as? HTTPURLResponse)?.statusCode ?? 0
            guard error == nil, let tempURL, httpStatus == 200 || httpStatus == 0 else {
                DispatchQueue.main.async {
                    self.isUpdating = false
                    self.handleUpdateDownloadFailure()
                }
                return
            }

            let fm = FileManager.default
            let workDir = fm.temporaryDirectory.appendingPathComponent("WhiskuUpdate-\(UUID().uuidString)")
            let zipURL = workDir.appendingPathComponent("update.zip")
            let extractDir = workDir.appendingPathComponent("extracted")
            do {
                try fm.createDirectory(at: extractDir, withIntermediateDirectories: true)
                try fm.copyItem(at: tempURL, to: zipURL)
                let attrs = try fm.attributesOfItem(atPath: zipURL.path)
                let fileSize = (attrs[.size] as? NSNumber)?.intValue ?? 0
                // Must be complete: exactly the size GitHub lists for this file.
                guard fileSize > 50_000, expectedSize == nil || fileSize == expectedSize else {
                    throw NSError(domain: "WhiskuUpdate", code: 1)
                }

                let unzip = Process()
                unzip.executableURL = URL(fileURLWithPath: "/usr/bin/ditto")
                unzip.arguments = ["-x", "-k", zipURL.path, extractDir.path]
                try unzip.run()
                unzip.waitUntilExit()
                guard unzip.terminationStatus == 0 else {
                    throw NSError(domain: "WhiskuUpdate", code: 2)
                }

                guard let newAppURL = Self.updatedApp(in: extractDir) else {
                    throw NSError(domain: "WhiskuUpdate", code: 3)
                }
                guard Self.isSignedLikeThisApp(newAppURL) else {
                    throw NSError(domain: "WhiskuUpdate", code: 4)
                }

                let currentAppURL = Bundle.main.bundleURL
                let parentWritable = fm.isWritableFile(atPath: currentAppURL.deletingLastPathComponent().path)

                DispatchQueue.main.async {
                    self.installDownloadedApp(newAppURL: newAppURL, currentAppURL: currentAppURL, workDir: workDir, needsAdmin: !parentWritable)
                }
            } catch {
                try? fm.removeItem(at: workDir)
                let signatureMismatch = (error as NSError).code == 4
                DispatchQueue.main.async {
                    self.isUpdating = false
                    if signatureMismatch { self.showSignatureMismatchAlert() } else { self.handleUpdateDownloadFailure() }
                }
            }
        }.resume()
    }

    private func installDownloadedApp(newAppURL: URL, currentAppURL: URL, workDir: URL, needsAdmin: Bool) {
        func shQuote(_ s: String) -> String {
            "'" + s.replacingOccurrences(of: "'", with: "'\\''") + "'"
        }
        let pid = ProcessInfo.processInfo.processIdentifier
        let dst = shQuote(currentAppURL.path)
        let src = shQuote(newAppURL.path)
        let tmp = shQuote(workDir.path)

        let installed = currentAppURL.deletingLastPathComponent().appendingPathComponent(newAppURL.lastPathComponent)
        if needsAdmin {
            // An update with another name goes next to this app, which is moved aside, then removed.
            let newDst = shQuote(installed.path)
            let clearNew = installed.standardizedFileURL == currentAppURL.standardizedFileURL ? "" : "rm -rf \(newDst) && "
            let cmd = "rm -rf \(dst).bak && mv \(dst) \(dst).bak && \(clearNew)/usr/bin/ditto \(src) \(newDst) && rm -rf \(dst).bak \(tmp)"
            let escaped = cmd.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
            let osa = Process()
            osa.executableURL = URL(fileURLWithPath: "/usr/bin/osascript")
            osa.arguments = ["-e", "do shell script \"\(escaped)\" with administrator privileges"]
            do {
                try osa.run()
                osa.waitUntilExit()
                if osa.terminationStatus == 0 {
                    let relaunch = Process()
                    relaunch.executableURL = URL(fileURLWithPath: "/usr/bin/open")
                    relaunch.arguments = ["-n", installed.path]
                    try? relaunch.run()
                    NSApp.terminate(nil)
                    return
                }
            } catch {}
            try? FileManager.default.removeItem(at: workDir)
            isUpdating = false
            handleUpdateDownloadFailure()
            return
        }

        let script = Self.installScript(pid: pid, currentApp: currentAppURL, newApp: newAppURL, workDir: workDir)
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/bin/sh")
        proc.arguments = ["-c", script]
        do {
            try proc.run()
            NSApp.terminate(nil)
        } catch {
            try? FileManager.default.removeItem(at: workDir)
            isUpdating = false
            handleUpdateDownloadFailure()
        }
    }

    private func handleUpdateDownloadFailure() {
        NSApp.activate(ignoringOtherApps: true)
        let alert = NSAlert()
        alert.alertStyle = .warning
        alert.messageText = Loc.updateFailed
        alert.informativeText = Loc.somethingWentWrongWhile
        alert.addButton(withTitle: Loc.openDownloadPage)
        alert.addButton(withTitle: Loc.cancel)
        if alert.runModal() == .alertFirstButtonReturn {
            let fallback = URL(string: Self.updatePageURLString)!
            NSWorkspace.shared.open(availableUpdateURL ?? fallback)
        }
    }

    private func showInfoAlert(title: String, message: String) {
        NSApp.activate(ignoringOtherApps: true)
        let alert = NSAlert()
        alert.alertStyle = .informational
        alert.messageText = title
        alert.informativeText = message
        alert.addButton(withTitle: Loc.ok)
        alert.runModal()
    }

    // MARK: - Crisp Vector Menu Bar Cat Silhouette Icon

    private func makeMenuBarCatIcon() -> NSImage {
        let size = NSSize(width: 18, height: 18)
        let img = NSImage(size: size, flipped: true) { _ in
            guard let ctx = NSGraphicsContext.current?.cgContext else { return false }
            ctx.setFillColor(NSColor.black.cgColor)

            // On a 1× screen the pupils and the bottom edge sit on whole pixels, so they stay sharp (the
            // Windows tray icon does the same); Retina screens get the drawing as designed.
            let oneX = abs(ctx.userSpaceToDeviceSpaceTransform.a) < 1.5
            let bottom: CGFloat = oneX ? 18 : 17.6
            let pupil: CGFloat = oneX ? 1 : 1.05
            let leftEye: CGFloat = oneX ? 6.5 : 6.3

            // Whisku as in the app icon: head and shoulders, cut off at the bottom, tall ears with soft tips.
            let path = CGMutablePath()
            path.move(to: CGPoint(x: 1.8, y: bottom))
            path.addCurve(to: CGPoint(x: 3.4, y: 8.0), control1: CGPoint(x: 1.8, y: 13.5), control2: CGPoint(x: 2.4, y: 10.4))
            path.addLine(to: CGPoint(x: 4.4, y: 2.0))
            path.addQuadCurve(to: CGPoint(x: 5.4, y: 1.8), control: CGPoint(x: 4.9, y: 1.1))
            path.addLine(to: CGPoint(x: 7.6, y: 5.0))
            path.addQuadCurve(to: CGPoint(x: 10.4, y: 5.0), control: CGPoint(x: 9.0, y: 4.6))
            path.addLine(to: CGPoint(x: 12.6, y: 1.8))
            path.addQuadCurve(to: CGPoint(x: 13.6, y: 2.0), control: CGPoint(x: 13.1, y: 1.1))
            path.addLine(to: CGPoint(x: 14.6, y: 8.0))
            path.addCurve(to: CGPoint(x: 16.2, y: bottom), control1: CGPoint(x: 15.6, y: 10.4), control2: CGPoint(x: 16.2, y: 13.5))
            path.closeSubpath()

            // Big round eyes cut out, with the slit pupils left standing (even-odd fill).
            for x in [leftEye, 18 - leftEye] {
                path.addEllipse(in: CGRect(x: x - 1.85, y: 10.0 - 1.85, width: 3.7, height: 3.7))
                path.addEllipse(in: CGRect(x: x - pupil / 2, y: 10.0 - 1.4, width: pupil, height: 2.8))
            }

            ctx.addPath(path)
            ctx.fillPath(using: .evenOdd)
            return true
        }
        img.isTemplate = true
        return img
    }
}
