import AppKit
import Combine
import SwiftUI

// The settings window: everything that isn't in the short menu, in six tabs (General, Cat, Fun, Alerts,
// Cat Link, About). A plain native window: a row of tabs, grouped forms, and changes apply at once
// (there's no Save button). It reads and writes the same settings the menu used to, through AppDelegate,
// CatSettings, the Cat Link controller and the alert centers, so nothing had to move.
// `Whisku --render-settings <folder>` saves each tab as a picture, in English and Chinese.

enum SettingsTab: Int, CaseIterable {
    case general, cat, fun, alerts, catLink, about

    var title: String {
        switch self {
        case .general: return Loc.general
        case .cat: return Loc.cat
        case .fun: return Loc.fun
        case .alerts: return Loc.alerts
        case .catLink: return Loc.catLink
        case .about: return Loc.about
        }
    }

    var symbol: String {
        switch self {
        case .general: return "gearshape"
        case .cat: return "pawprint"
        case .fun: return "sparkles"
        case .alerts: return "bell"
        case .catLink: return "link"
        case .about: return "info.circle"
        }
    }

    var fileName: String { ["general", "cat", "fun", "alerts", "catlink", "about"][rawValue] }
}

/// What the window shows. Values are read live from where they're stored, and the view refreshes every
/// second while the window is open (Cat Link status, the break timer, update state).
final class SettingsModel: ObservableObject {
    weak var app: AppDelegate?
    /// The tab shown (the window fits itself when it changes).
    @Published var tab: SettingsTab = .general
    /// Pictures only (`--render-settings`, no running app): show Cat Link as linked, with a sample code.
    var previewLinked = false
    private var timer: Timer?

    init(app: AppDelegate?) { self.app = app }

    var isPreview: Bool { app == nil }
    var settings: CatSettings { .shared }
    var catLink: CatLinkController? { app?.catLink }

    func startRefreshing() {
        guard timer == nil else { return }
        let timer = Timer(timeInterval: 1, repeats: true) { [weak self] _ in self?.changed() }
        RunLoop.main.add(timer, forMode: .common)
        self.timer = timer
        objectWillChange.send()
    }

    func stopRefreshing() {
        timer?.invalidate()
        timer = nil
    }

    /// Called after each change and refresh, so the window can fit content that changed height.
    var onChange: (() -> Void)?

    func changed() {
        objectWillChange.send()
        onChange?()
    }

    /// A binding that reads with `get`, writes with `set`, then refreshes the window.
    func binding<T>(_ get: @escaping () -> T, _ set: @escaping (T) -> Void) -> Binding<T> {
        Binding(get: get, set: { [weak self] value in
            set(value)
            self?.changed()
        })
    }

    // MARK: Values that need the running app (fixed sample values in pictures)

    var keyboardStatus: String {
        isPreview ? InputEngineStatus.hidOnly.displayName : InputEngine.shared.status.displayName
    }
    var needsPermission: Bool { !isPreview && InputEngine.shared.status == .needsPermission }
    var startsAtLogin: Bool { app?.isAutoStartEnabled() ?? true }

    var linkIsOn: Bool { catLink?.isOn ?? previewLinked }
    var linkStatus: String {
        if let catLink { return catLink.statusText }
        return previewLinked ? Loc.linkedWithMia : Loc.notLinked
    }
    var linkReason: String? { catLink?.reasonText }
    var linkCode: String? { catLink?.currentCode ?? (previewLinked ? "WK-G-7KQ2-M9XA-P3TD-W8RF-Z5HN" : nil) }
    var savedLinkCode: String? { catLink?.savedCodeDisplay }
    var linkPaused: Bool { catLink?.isSharingPaused ?? false }
    var showFriendCat: Bool { catLink?.showFriendCat ?? true }
    var linkNickname: String { catLink?.currentNickname ?? "" }

    var version: String { app?.currentAppVersion ?? (Bundle.main.infoDictionary?["CFBundleShortVersionString"] as? String ?? "") }
    var availableUpdate: String? { app?.availableUpdateVersion }
    var isUpdating: Bool { app?.isUpdating ?? false }
}

// MARK: - Window

final class SettingsWindow: NSObject, NSWindowDelegate {
    static let shared = SettingsWindow()

    private var window: NSWindow?
    private var model: SettingsModel?
    /// The tab row at the top, and each tab's page below it. A page is built once and kept while the window
    /// is open, so switching tabs only swaps views (rebuilding a page took ~90 ms, a visible lag).
    private var tabBar: NSHostingView<SettingsTabBarArea>?
    private var pages: [SettingsTab: NSHostingView<SettingsTabView>] = [:]
    private weak var shownPage: NSView?
    private var tabWatch: AnyCancellable?
    private let topLeftKey = "Whisku.SettingsTopLeft"

    /// Test copies add their tag ("Whisku Settings · ARCH"), so their windows can be told apart.
    static var title: String { DevBuild.isDev ? Loc.whiskuSettings + " · " + DevBuild.label : Loc.whiskuSettings }

    /// Opens the window (on `tab`, or the tab it showed last), or switches tabs if it's already open.
    func show(app: AppDelegate, tab: SettingsTab? = nil) {
        let model = self.model ?? SettingsModel(app: app)
        self.model = model
        if let tab { model.tab = tab }   // an open window fits itself to the new tab
        if !(window?.isVisible ?? false) {
            // Looks saved into the folder since (by an AI agent, say) show up, and the worn look as its file is now:
            // read off the main thread, so a folder with huge looks doesn't hold the window up.
            LookLibrary.shared.reloadInBackground {
                app.applySelectedLook(notifyFriend: true)
                SettingsWindow.shared.looksChanged()
            }
            // A fresh window each time, sized for its tab before it appears (resizing while it appears
            // makes it shake).
            build(model: model)
        }
        model.startRefreshing()
        NSApp.activate(ignoringOtherApps: true)
        guard let window else { return }
        let opening = !window.isVisible
        window.makeKeyAndOrderFront(nil)
        // Don't start typing in the first text field (Cat Link's pairing code): the cursor would blink there
        // and the form would nudge itself to keep that field in view. Clicking a field still selects it.
        if opening { window.makeFirstResponder(nil) }
    }

    /// A look was imported or deleted: show the new list.
    func looksChanged() { model?.changed() }

    /// The window, for sheets (Import…, Delete).
    var visibleWindow: NSWindow? { window?.isVisible == true ? window : nil }

    /// The language changed: retitle the window (the views redraw themselves) and fit the new text.
    func languageChanged() {
        window?.title = Self.title
        if let tabBar, let model {   // new tab names, drawn now (as a tab click does)
            tabBar.rootView = SettingsTabBarArea(model: model, selected: model.tab)
            tabBar.layoutSubtreeIfNeeded()
            tabBar.display()
        }
        model?.changed()
    }

    /// Fits the window to the shown tab after its content changed (another tab, Cat Link connected, a
    /// note appeared, …). Runs on the next pass, once SwiftUI has updated the view. No animation: a tab
    /// switch is instant, like clicking tabs in a native window.
    func fitShownTab() {
        DispatchQueue.main.async { [weak self] in self?.fitWindow(animate: false) }
    }

    /// Sizes the window to the shown tab's content, keeping its top-left corner where it is.
    func fitWindow(animate: Bool) {
        guard let window, let content = window.contentView, let tabBar, let page = shownPage else { return }
        let size = NSSize(width: 540, height: tabBar.fittingSize.height + page.fittingSize.height)
        let dw = size.width - content.frame.width, dh = size.height - content.frame.height
        guard abs(dw) > 0.5 || abs(dh) > 0.5 else { return }
        var frame = window.frame
        frame.size.width += dw
        frame.size.height += dh
        frame.origin.y -= dh   // keep the top edge in place
        Self.devLog("fit \(model.map { "\($0.tab)" } ?? "?") to \(NSStringFromSize(size))\(animate ? " (animated)" : "")")
        window.setFrame(frame, display: true, animate: animate && window.isVisible)
    }

    private func build(model: SettingsModel) {
        model.onChange = { [weak self] in self?.fitShownTab() }
        // Everything hangs from the top of the window (top-down coordinates): while the window catches up
        // with a taller page, the page extends past the bottom edge instead of pushing the tab row up.
        let container = TopAnchoredView()
        let tabBar = NSHostingView(rootView: SettingsTabBarArea(model: model, selected: model.tab))
        tabBar.sizingOptions = [.intrinsicContentSize]
        tabBar.translatesAutoresizingMaskIntoConstraints = false
        container.addSubview(tabBar)
        NSLayoutConstraint.activate([
            tabBar.topAnchor.constraint(equalTo: container.topAnchor),
            tabBar.leadingAnchor.constraint(equalTo: container.leadingAnchor),
            tabBar.trailingAnchor.constraint(equalTo: container.trailingAnchor),
        ])
        let window = SettingsPanelWindow(contentRect: NSRect(x: 0, y: 0, width: 540, height: 400),
                                         styleMask: [.titled, .closable], backing: .buffered, defer: false)
        window.contentView = container
        window.title = Self.title
        window.isReleasedWhenClosed = false
        window.delegate = self
        self.window = window
        self.tabBar = tabBar
        pages = [:]
        showPage(model.tab)   // also sizes the window, before it appears
        tabWatch = model.$tab.dropFirst().sink { [weak self] tab in self?.showPage(tab) }
        // Same place as last time (only the position: the size always fits the tab), else centered.
        if let saved = UserDefaults.standard.string(forKey: topLeftKey) {
            window.setFrameTopLeftPoint(NSPointFromString(saved))
        } else {
            window.center()
        }
        // Build the other pages quietly, one at a time, so even the first click on a tab is instant.
        for (i, tab) in SettingsTab.allCases.filter({ $0 != model.tab }).enumerated() {
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.25 + Double(i) * 0.06) { [weak self] in
                guard let self, self.window === window, self.pages[tab] == nil else { return }
                _ = self.page(tab)
            }
        }
        watchForDevLog(window)
        Self.devLog("built window on \(model.tab), frame \(NSStringFromRect(window.frame))")
    }

    /// A tab's page, built on first use. It lives in the window, hidden until shown: built outside the window
    /// it measured up to 32 points taller, and the window then shrank again a moment after a switch.
    private func page(_ tab: SettingsTab) -> NSHostingView<SettingsTabView>? {
        if let page = pages[tab] { return page }
        guard let container = window?.contentView, let tabBar, let model else { return nil }
        let page = NSHostingView(rootView: SettingsTabView(model: model, tab: tab))
        page.sizingOptions = [.intrinsicContentSize]
        page.translatesAutoresizingMaskIntoConstraints = false
        page.isHidden = true
        container.addSubview(page)
        NSLayoutConstraint.activate([
            page.topAnchor.constraint(equalTo: tabBar.bottomAnchor),
            page.leadingAnchor.constraint(equalTo: container.leadingAnchor),
            page.trailingAnchor.constraint(equalTo: container.trailingAnchor),
        ])
        container.layoutSubtreeIfNeeded()   // lay it out now, not when it's first shown
        pages[tab] = page
        return page
    }

    /// Shows a tab's page under the tab row, highlights its tab and fits the window, all in the same step.
    /// (Left to SwiftUI's own schedule, the highlight could lag the page by ~0.3 s after the window was idle.)
    private func showPage(_ tab: SettingsTab) {
        guard let page = page(tab), let tabBar, let model else { return }
        if page !== shownPage {
            page.isHidden = false
            shownPage?.isHidden = true
            shownPage = page
        }
        if tabBar.rootView.selected != tab {
            tabBar.rootView = SettingsTabBarArea(model: model, selected: tab)
            tabBar.layoutSubtreeIfNeeded()
            tabBar.display()
        }
        Self.devLog("show page \(tab)")
        fitWindow(animate: false)
    }

    /// Colors picked but not saved: Save, Don't Save or Cancel first.
    func windowShouldClose(_ sender: NSWindow) -> Bool {
        guard let app = model?.app, app.hasUnsavedColors else { return true }
        app.confirmUnsavedColors { sender.close() }
        return false
    }

    func windowWillClose(_ notification: Notification) {
        LookColorPanel.shared.close()
        model?.stopRefreshing()
        guard let window else { return }
        UserDefaults.standard.set(NSStringFromPoint(NSPoint(x: window.frame.minX, y: window.frame.maxY)), forKey: topLeftKey)
        // Let it finish closing, then drop it: the next open builds a fresh one.
        DispatchQueue.main.async { [weak self] in
            guard self?.window === window else { return }
            self?.window = nil
            self?.tabBar = nil
            self?.pages = [:]
            self?.tabWatch = nil
        }
    }

    // MARK: Test copies only: open/close the window from a script and log its size, to debug layout

    private static var devLog: FileHandle?
    private static let devStart = CACurrentMediaTime()

    static func devLog(_ text: String) {
        guard DevBuild.isDev else { return }
        if devLog == nil {
            let url = DevBuild.logURL("settings")   // e.g. "Whisku Dev settings.log"
            FileManager.default.createFile(atPath: url.path, contents: nil)
            devLog = try? FileHandle(forWritingTo: url)
        }
        devLog?.write(Data(String(format: "%8.3f  %@\n", CACurrentMediaTime() - devStart, text).utf8))
    }

    /// A test copy listens for "<its app ID>.settings" (e.g. "app.whisku.dev.settings") with ["tab": 0…5] (open on that tab) or ["close": 1].
    func startDevHooks(app: AppDelegate) {
        guard DevBuild.isDev else { return }
        DistributedNotificationCenter.default().addObserver(forName: DevBuild.settingsNotification, object: nil, queue: .main) { [weak self, weak app] note in
            guard let self, let app else { return }
            let info = note.userInfo ?? [:]
            if info["close"] != nil { Self.devLog("-- close"); self.window?.performClose(nil); return }
            if info["menu"] != nil { Self.devLog("menu: " + app.buildMenu().items.map { $0.isSeparatorItem ? "—" : $0.title }.joined(separator: " | ")); return }
            if let demo = info["demo"] as? String, let physics = app.overlayWindow?.catView.physics {
                // Run a habit's demo and take pictures of the cat (its own window) every 0.2 s for 3 s.
                Habit(rawValue: demo)?.show(physics)
                if let folder = info["snap"] as? String, let number = app.overlayWindow?.windowNumber {
                    try? FileManager.default.createDirectory(atPath: folder, withIntermediateDirectories: true)
                    for i in 0..<15 {
                        DispatchQueue.main.asyncAfter(deadline: .now() + Double(i) * 0.2) {
                            guard let image = CGWindowListCreateImage(.null, .optionIncludingWindow, CGWindowID(number), [.boundsIgnoreFraming]) else { return }
                            let path = (folder as NSString).appendingPathComponent(String(format: "cat-%02d.png", i))
                            try? NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
                        }
                    }
                }
                return
            }
            // Looks: wear one, set a color in it, or open the Colors panel, pick in it and take pictures of it.
            if let file = info["wear"] as? String { app.setLook(file); self.looksChanged(); return }
            if let spec = info["lookColor"] as? String, let at = spec.firstIndex(of: "="),
               let key = LookColorKey(rawValue: String(spec[..<at])) {
                app.draftColor(key, LookColor.parse(String(spec[spec.index(after: at)...])))
                return
            }
            if let name = info["colorPanel"] as? String, let key = LookColorKey(rawValue: name) {
                LookColorPanel.shared.open(key, current: LookPalette.presets(key)[0].color, app: app)
                return
            }
            if let hex = info["pick"] as? String, let color = LookColor.parse(hex) { LookColorPanel.shared.devPick(color); return }
            if let text = info["typeCode"] as? String { LookColorPanel.shared.devTypeCode(text); return }
            if info["closePanel"] != nil { LookColorPanel.shared.close(); return }
            if info["reset"] != nil { app.discardColors(); return }
            if info["save"] != nil { app.saveColors(); return }
            if let n = (info["answer"] as? String).flatMap(Int.init), let window = self.window, let sheet = window.attachedSheet {
                window.endSheet(sheet, returnCode: NSApplication.ModalResponse(rawValue: 999 + n))   // 1 = the first button
                return
            }
            if info["returnToDefault"] != nil { app.returnLookToDefault(asking: false); return }
            if let folder = info["windows"] as? String {   // the cat, Settings and the Colors panel, once each
                try? FileManager.default.createDirectory(atPath: folder, withIntermediateDirectories: true)
                let windows: [(String, Int?)] = [("cat", app.overlayWindow?.windowNumber), ("settings", self.window?.windowNumber),
                                                 ("sheet", self.window?.attachedSheet?.windowNumber),
                                                 ("colors", NSColorPanel.sharedColorPanelExists ? NSColorPanel.shared.windowNumber : nil)]
                for (name, number) in windows {
                    guard let number, number > 0,
                          let image = CGWindowListCreateImage(.null, .optionIncludingWindow, CGWindowID(number), [.boundsIgnoreFraming]) else { continue }
                    let path = (folder as NSString).appendingPathComponent(name + ".png")
                    try? NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
                }
                return
            }
            if let clickTab = (info["click"] as? String).flatMap(Int.init) {
                if let folder = info["snap"] as? String { self.recordWindow(to: folder) }
                self.devClick(tab: clickTab)
                return
            }
            let tab = (info["tab"] as? String).flatMap(Int.init).flatMap(SettingsTab.init(rawValue:))
            Self.devLog("-- show tab \(tab.map { "\($0)" } ?? "nil") (window \(self.window == nil ? "new" : self.window!.isVisible ? "visible" : "hidden"))")
            self.show(app: app, tab: tab)
            if let folder = info["snap"] as? String { self.recordWindow(to: folder) }
        }
    }

    /// The window as the screen shows it (from the window server, so animations and glass effects are
    /// included), every 30 ms for 1.2 s. An app may capture its own windows without screen-recording permission.
    private func recordWindow(to folder: String) {
        try? FileManager.default.createDirectory(atPath: folder, withIntermediateDirectories: true)
        guard let number = window?.windowNumber, number > 0 else { return }
        // From a background thread, so pictures can land in the middle of the main thread's work.
        DispatchQueue.global(qos: .userInteractive).async {
            var images: [CGImage] = []
            let end = CACurrentMediaTime() + 0.6
            while CACurrentMediaTime() < end {
                if let image = CGWindowListCreateImage(.null, .optionIncludingWindow, CGWindowID(number), [.boundsIgnoreFraming, .nominalResolution]) {
                    images.append(image)
                }
                usleep(4000)
            }
            for (i, image) in images.enumerated() {
                let path = (folder as NSString).appendingPathComponent(String(format: "frame-%02d.png", i))
                try? NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
            }
        }
    }

    /// Clicks a tab button with real mouse events sent through the window, like a user's click.
    private func devClick(tab index: Int) {
        guard let window, let content = window.contentView else { return }
        // The tab row: 6 buttons 72 wide, 2 apart, centered, 8 below the top; their middle is 33 down.
        let rowWidth = CGFloat(6 * 72 + 5 * 2)
        let x = (content.frame.width - rowWidth) / 2 + CGFloat(index) * 74 + 36
        let point = NSPoint(x: x, y: content.frame.height - 33)   // window coordinates (from the bottom)
        func event(_ type: NSEvent.EventType) -> NSEvent? {
            NSEvent.mouseEvent(with: type, location: point, modifierFlags: [], timestamp: ProcessInfo.processInfo.systemUptime,
                               windowNumber: window.windowNumber, context: nil, eventNumber: 0, clickCount: 1, pressure: 1)
        }
        Self.devLog("-- mouse down on tab \(index)")
        if let down = event(.leftMouseDown) { window.sendEvent(down) }
        DispatchQueue.main.asyncAfter(deadline: .now() + 0.06) {
            Self.devLog("-- mouse up on tab \(index)")
            if let up = event(.leftMouseUp) { window.sendEvent(up) }
        }
    }

    private func watchForDevLog(_ window: NSWindow) {
        guard DevBuild.isDev else { return }
        for name in [NSWindow.didResizeNotification, NSWindow.didMoveNotification] {
            NotificationCenter.default.addObserver(forName: name, object: window, queue: nil) { note in
                Self.devLog("\(note.name.rawValue.replacingOccurrences(of: "NSWindowDid", with: "")) frame \(NSStringFromRect(window.frame))")
            }
        }
    }

    /// Whisku has no Dock icon or menu bar of its own, but text fields still need ⌘C / ⌘V / ⌘A and the
    /// window ⌘W: these work through a main menu that's never shown.
    static func makeMainMenu() -> NSMenu {
        let main = NSMenu()
        let appItem = NSMenuItem()
        let appMenu = NSMenu()
        appMenu.addItem(NSMenuItem(title: Loc.closeWindow, action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w"))
        appMenu.addItem(NSMenuItem(title: Loc.quitWhisku, action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q"))
        appItem.submenu = appMenu
        main.addItem(appItem)
        let editItem = NSMenuItem()
        let edit = NSMenu(title: "Edit")
        edit.addItem(NSMenuItem(title: "Undo", action: Selector(("undo:")), keyEquivalent: "z"))
        let redo = NSMenuItem(title: "Redo", action: Selector(("redo:")), keyEquivalent: "z")
        redo.keyEquivalentModifierMask = [.command, .shift]
        edit.addItem(redo)
        edit.addItem(NSMenuItem(title: "Cut", action: #selector(NSText.cut(_:)), keyEquivalent: "x"))
        edit.addItem(NSMenuItem(title: "Copy", action: #selector(NSText.copy(_:)), keyEquivalent: "c"))
        edit.addItem(NSMenuItem(title: "Paste", action: #selector(NSText.paste(_:)), keyEquivalent: "v"))
        edit.addItem(NSMenuItem(title: "Select All", action: #selector(NSText.selectAll(_:)), keyEquivalent: "a"))
        editItem.submenu = edit
        main.addItem(editItem)
        return main
    }

    // MARK: Pictures for checking the layout

    /// Saves every tab as `<tab>-<language>.png` (en, zh = Simplified Chinese, zh-Hant, ja, ko, fr, es; Cat Link also
    /// linked: `catlink-linked-…`).
    static func renderAll(to folder: String) {
        _ = NSApplication.shared
        NSApp.setActivationPolicy(.prohibited)
        try? FileManager.default.createDirectory(atPath: folder, withIntermediateDirectories: true)
        // The Cat tab shows the four built-in looks (in a scratch folder, never the real one), wearing Classic black
        // with an outline and nose saved and a mouth not saved yet (the row at its widest: every ×, Reset and Save).
        let library = LookLibrary.shared
        let scratch = FileManager.default.temporaryDirectory.appendingPathComponent("whisku-render-settings-\(getpid())")
        library.testFolder = scratch
        defer {
            try? FileManager.default.removeItem(at: scratch)
            ColorDraft.shared.clear()
            library.testFolder = nil
            library.reload()
        }
        for code in Loc.languages {   // every language with text ("zh" = Simplified Chinese, as before)
            let suffix = code == "zh-Hans" ? "zh" : code
            L10n.setForRendering(language: code)
            try? FileManager.default.removeItem(at: scratch)
            library.reload()
            library.makeBuiltinLooks { $0.defaultEye }
            if let file = library.preferred(for: .classicBlack) {
                library.selected = file
                library.setColors([(.bodyOutline, LookPalette.presets(.bodyOutline)[1].color), (.nose, LookPalette.presets(.nose)[1].color)], in: file)
                if let look = library.look(file) { ColorDraft.shared.set(.mouth, LookPalette.presets(.mouth)[1].color, file: file, look: look) }
            }
            for tab in SettingsTab.allCases {
                for linked in tab == .catLink ? [false, true] : [false] {
                    let model = SettingsModel(app: nil)
                    model.previewLinked = linked
                    model.tab = tab
                    let name = (linked ? "catlink-linked" : tab.fileName) + "-\(suffix).png"
                    render(SettingsRootView(model: model), to: (folder as NSString).appendingPathComponent(name))
                }
            }
            // The Cat tab again with nothing unsaved: the changed Classic black offers Return to default.
            ColorDraft.shared.clear()
            let saved = SettingsModel(app: nil)
            saved.tab = .cat
            render(SettingsRootView(model: saved), to: (folder as NSString).appendingPathComponent("cat-saved-\(suffix).png"))
        }
        // Settings › About › Licenses (English only: the license texts aren't translated).
        let licenses = LicensesWindow.makeContent()
        let window = NSWindow(contentRect: licenses.frame, styleMask: [.titled], backing: .buffered, defer: false)
        window.appearance = NSAppearance(named: .aqua)
        window.contentView = licenses
        licenses.layoutSubtreeIfNeeded()
        RunLoop.main.run(until: Date().addingTimeInterval(0.3))
        if let rep = licenses.bitmapImageRepForCachingDisplay(in: licenses.bounds) {
            licenses.cacheDisplay(in: licenses.bounds, to: rep)
            let path = (folder as NSString).appendingPathComponent("licenses.png")
            try? rep.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
            print(path)
        }
    }

    private static func render<V: View>(_ view: V, to path: String) {
        let host = NSHostingView(rootView: view)
        let size = host.fittingSize
        let window = NSWindow(contentRect: CGRect(origin: .zero, size: size), styleMask: [.titled], backing: .buffered, defer: false)
        window.appearance = NSAppearance(named: .aqua)
        window.contentView = host
        host.frame = CGRect(origin: .zero, size: size)
        host.layoutSubtreeIfNeeded()
        RunLoop.main.run(until: Date().addingTimeInterval(0.3))
        guard let rep = host.bitmapImageRepForCachingDisplay(in: host.bounds) else { return }
        host.cacheDisplay(in: host.bounds, to: rep)
        try? rep.representation(using: .png, properties: [:])?.write(to: URL(fileURLWithPath: path))
        print("\(path)  \(Int(size.width))×\(Int(size.height))")
    }
}

/// The window's content view: top-down coordinates, so the settings hang from the top edge.
final class TopAnchoredView: NSView {
    override var isFlipped: Bool { true }
}

/// The whole window: a row of tabs (drawn here rather than by macOS: on macOS 26 its toolbar tabs flash a
/// black outline and jump by 2 points when the window opens on some tabs), then the chosen tab.
struct SettingsRootView: View {
    @ObservedObject var model: SettingsModel

    var body: some View {
        VStack(spacing: 0) {
            SettingsTabBarArea(model: model, selected: model.tab)
            SettingsTabView(model: model, tab: model.tab)
        }
        .frame(width: 540)
        .fixedSize(horizontal: false, vertical: true)
    }
}

/// The tab row and the line under it. `selected` is passed in (not read from the model) so the window can
/// redraw the highlight at the same moment it shows the page.
struct SettingsTabBarArea: View {
    let model: SettingsModel
    let selected: SettingsTab
    /// The language it was made in: a new one makes SwiftUI redraw the tab names (with the same model and
    /// selected tab it would keep the old ones until a tab is clicked).
    var language = Loc.current

    var body: some View {
        VStack(spacing: 0) {
            SettingsTabBar(model: model, selected: selected)
                .id(language)
            Divider()
        }
        .frame(width: 540)
        .fixedSize(horizontal: false, vertical: true)
    }
}

private struct SettingsTabBar: View {
    let model: SettingsModel
    let selected: SettingsTab

    var body: some View {
        HStack(spacing: 2) {
            ForEach(SettingsTab.allCases, id: \.self) { tab in
                let selected = self.selected == tab
                Button {
                    SettingsWindow.devLog("button action: \(tab)")
                    model.tab = tab
                } label: {
                    VStack(spacing: 3) {
                        Image(systemName: tab.symbol).font(.system(size: 17)).frame(height: 21)
                        Text(tab.title).font(.system(size: 11, weight: selected ? .medium : .regular))
                    }
                    .frame(width: 72, height: 50)
                    .foregroundStyle(selected ? Color.accentColor : Color.secondary)
                    .background(RoundedRectangle(cornerRadius: 8, style: .continuous)
                        .fill(selected ? Color.primary.opacity(0.07) : Color.clear))
                    .contentShape(Rectangle())
                }
                .buttonStyle(.plain)
            }
        }
        .padding(.vertical, 8)
        .frame(maxWidth: .infinity)
    }
}

// MARK: - Tabs

struct SettingsTabView: View {
    @ObservedObject var model: SettingsModel
    let tab: SettingsTab

    var body: some View {
        Group {
            switch tab {
            case .general: GeneralTab(model: model)
            case .cat: CatTab(model: model)
            case .fun: FunTab(model: model)
            case .alerts: AlertsTab(model: model)
            case .catLink: CatLinkTab(model: model)
            case .about: AboutTab(model: model)
            }
        }
        // A new language rebuilds the page: SwiftUI otherwise keeps parts it thinks unchanged (pop-up menu
        // items, the selected value, rows that don't watch the settings) in the old language.
        .id(Loc.current)
        .formStyle(.grouped)
        .scrollDisabled(true)
        .frame(width: 540)
        .fixedSize(horizontal: false, vertical: true)
    }
}

/// Small grey text under a setting.
/// Its items left to right, wrapping onto another line when they don't fit (the color row in long languages); each line's
/// items centred on it.
private struct FlowRow: Layout {
    var spacing: CGFloat
    var lineSpacing: CGFloat

    private func lines(_ subviews: Subviews, width: CGFloat) -> [[(index: Int, size: CGSize)]] {
        var lines: [[(index: Int, size: CGSize)]] = [[]]
        var x: CGFloat = 0
        for (i, view) in subviews.enumerated() {
            let size = view.sizeThatFits(.unspecified)
            if !lines[lines.count - 1].isEmpty && x + size.width > width {
                lines.append([])
                x = 0
            }
            lines[lines.count - 1].append((i, size))
            x += size.width + spacing
        }
        return lines
    }

    // Plain loops: the same sums as map/reduce chains took a compiler on CI too long to type-check.
    func sizeThatFits(proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) -> CGSize {
        var height: CGFloat = 0, widest: CGFloat = 0
        for (n, line) in lines(subviews, width: proposal.width ?? .infinity).enumerated() {
            var lineWidth: CGFloat = 0, lineHeight: CGFloat = 0
            for item in line {
                lineWidth += item.size.width
                lineHeight = max(lineHeight, item.size.height)
            }
            lineWidth += spacing * CGFloat(max(0, line.count - 1))
            widest = max(widest, lineWidth)
            height += lineHeight + (n > 0 ? lineSpacing : 0)
        }
        return CGSize(width: proposal.width ?? widest, height: height)
    }

    func placeSubviews(in bounds: CGRect, proposal: ProposedViewSize, subviews: Subviews, cache: inout ()) {
        var y = bounds.minY
        for line in lines(subviews, width: bounds.width) {
            var height: CGFloat = 0
            for item in line { height = max(height, item.size.height) }
            var x = bounds.minX
            for item in line {
                subviews[item.index].place(at: CGPoint(x: x, y: y + (height - item.size.height) / 2), proposal: ProposedViewSize(item.size))
                x += item.size.width + spacing
            }
            y += height + lineSpacing
        }
    }
}

/// A color in the color row (none: a dashed square with a red line), ringed while the Colors panel picks it.
private struct ColorSquare: View {
    let color: LookColor?
    let picking: Bool
    var body: some View {
        ZStack {
            if let color {
                RoundedRectangle(cornerRadius: 5).fill(Color(nsColor: color.nsColor))
                RoundedRectangle(cornerRadius: 5).strokeBorder(Color.black.opacity(0.25), lineWidth: 1)
            } else {
                RoundedRectangle(cornerRadius: 5).fill(Color.white)
                RoundedRectangle(cornerRadius: 5).strokeBorder(Color.gray, style: StrokeStyle(lineWidth: 1, dash: [3, 2]))
                Path { p in
                    p.move(to: CGPoint(x: 5, y: 17))
                    p.addLine(to: CGPoint(x: 17, y: 5))
                }
                .stroke(Color.red, lineWidth: 1.5)
            }
        }
        .frame(width: 22, height: 22)
        .padding(3)
        .overlay(RoundedRectangle(cornerRadius: 7).strokeBorder(Color.accentColor, lineWidth: 2).opacity(picking ? 1 : 0))
        .contentShape(Rectangle())
    }
}

/// Settings › Cat's color row: the system Colors panel, with that color's starting colors under the picker (its
/// accessory view: the panel's own palettes can't be opened on a list of ours). The cat shows a color as it's picked;
/// the file changes only on Save (ColorDraft). Windows uses its Color dialog, with the colors as its custom colors.
final class LookColorPanel: NSObject {
    static let shared = LookColorPanel()
    /// The color being picked, and the look it's picked for (the worn one when the panel opened).
    private(set) var key: LookColorKey?
    private(set) var file: String?
    private weak var app: AppDelegate?
    private var closing: NSObjectProtocol?
    /// The color's code (RRGGBB) under the palette: it follows the color being picked, on every tab of the panel.
    private weak var codeField: NSTextField?

    func open(_ key: LookColorKey, current: LookColor, app: AppDelegate?) {
        self.key = key
        self.file = LookLibrary.shared.selected
        self.app = app
        let panel = NSColorPanel.shared
        panel.setTarget(nil)
        panel.setAction(nil)
        panel.accessoryView = paletteView(LookPalette.presets(key))
        panel.showsAlpha = false
        panel.isContinuous = true
        panel.color = current.nsColor
        showCode(current)
        panel.title = LookPalette.label(key)
        panel.setTarget(self)
        panel.setAction(#selector(changed(_:)))
        if closing == nil {
            closing = NotificationCenter.default.addObserver(forName: NSWindow.willCloseNotification, object: panel, queue: .main) { [weak self] _ in
                self?.closed()
            }
        }
        // macOS opens the panel where it was last left (at first, the screen's lower left): put it beside Settings. Once
        // open, it stays where it's moved.
        if !panel.isVisible, let window = SettingsWindow.shared.visibleWindow { place(panel, beside: window) }
        panel.makeKeyAndOrderFront(nil)
        SettingsWindow.shared.looksChanged()
    }

    /// Puts `panel` right of `window`, or left of it when the right has no room, their tops level, on the window's screen.
    private func place(_ panel: NSPanel, beside window: NSWindow) {
        guard let screen = (window.screen ?? NSScreen.main)?.visibleFrame else { return }
        let gap: CGFloat = 8
        var frame = panel.frame
        let right = window.frame.maxX + gap, left = window.frame.minX - gap - frame.width
        frame.origin.x = right + frame.width <= screen.maxX ? right : left >= screen.minX ? left : screen.maxX - frame.width
        frame.origin.y = min(max(window.frame.maxY - frame.height, screen.minY), screen.maxY - frame.height)
        panel.setFrameOrigin(frame.origin)
    }

    /// "Whisku", a row of the six colors, and the color's code ("#" and a box to read or type it in).
    private func paletteView(_ presets: [(name: String, color: LookColor)]) -> NSView {
        let squares = presets.map { preset -> NSView in
            let square = PaletteSquare(color: preset.color, name: preset.name)
            square.target = self
            square.action = #selector(picked(_:))
            return square
        }
        let row = NSStackView(views: squares)
        row.spacing = 6
        let label = NSTextField(labelWithString: "Whisku")
        label.font = .systemFont(ofSize: NSFont.smallSystemFontSize)
        label.textColor = .secondaryLabelColor
        let mono = NSFont.monospacedSystemFont(ofSize: NSFont.smallSystemFontSize, weight: .regular)
        let hash = NSTextField(labelWithString: "#")
        hash.font = mono
        hash.textColor = .secondaryLabelColor
        let field = NSTextField(string: "")
        field.font = mono
        field.controlSize = .small
        field.target = self
        field.action = #selector(typedCode(_:))
        field.widthAnchor.constraint(equalToConstant: 64).isActive = true
        codeField = field
        let code = NSStackView(views: [hash, field])
        code.spacing = 2
        let box = NSStackView(views: [label, row, code])
        box.orientation = .vertical
        box.alignment = .leading
        box.spacing = 4
        box.edgeInsets = NSEdgeInsets(top: 6, left: 10, bottom: 8, right: 10)
        box.frame = NSRect(x: 0, y: 0, width: 230, height: 84)
        return box
    }

    private func showCode(_ color: LookColor) {
        codeField?.stringValue = String(color.hex.dropFirst().prefix(6))
    }

    /// A code typed in the box (Return, or leaving it) picks that color; anything but six hex digits puts the code back.
    @objc private func typedCode(_ sender: NSTextField) {
        let text = sender.stringValue.trimmingCharacters(in: .whitespaces)
        let digits = text.hasPrefix("#") ? String(text.dropFirst()) : text
        guard digits.count == 6, let color = LookColor.parse("#" + digits) else {
            if let shown = LookColor(NSColorPanel.shared.color) { showCode(shown) }
            return
        }
        NSColorPanel.shared.color = color.nsColor
        changed(NSColorPanel.shared)
    }

    @objc private func picked(_ sender: PaletteSquare) {
        NSColorPanel.shared.color = sender.color.nsColor
        changed(NSColorPanel.shared)
    }

    @objc private func changed(_ sender: NSColorPanel) {
        guard let color = LookColor(sender.color) else { return }
        showCode(color)
        guard let key, let file, file == LookLibrary.shared.selected else { return }
        app?.draftColor(key, color)
    }

    /// Test copies (SettingsWindow.startDevHooks): a pick in the panel, as if clicked.
    func devPick(_ color: LookColor) {
        NSColorPanel.shared.color = color.nsColor
        changed(NSColorPanel.shared)
    }

    /// Test copies: a code typed in the box, then Return.
    func devTypeCode(_ text: String) {
        guard let field = codeField else { return }
        field.stringValue = text
        typedCode(field)
    }

    /// Closes the panel, e.g. when another look is put on or Settings closes (what was picked stays until Save or Reset).
    func close() {
        if key != nil, NSColorPanel.sharedColorPanelExists, NSColorPanel.shared.isVisible { NSColorPanel.shared.close() } else { closed() }
    }

    private func closed() {
        guard key != nil else { return }
        key = nil
        file = nil
        let panel = NSColorPanel.shared
        panel.setTarget(nil)
        panel.setAction(nil)
        panel.accessoryView = nil
        SettingsWindow.shared.looksChanged()
    }
}

/// One of the six colors under the Colors panel's picker.
private final class PaletteSquare: NSControl {
    let color: LookColor
    init(color: LookColor, name: String) {
        self.color = color
        super.init(frame: NSRect(x: 0, y: 0, width: 26, height: 26))
        toolTip = name
        setAccessibilityRole(.button)
        setAccessibilityLabel(name)
        widthAnchor.constraint(equalToConstant: 26).isActive = true
        heightAnchor.constraint(equalToConstant: 26).isActive = true
    }
    required init?(coder: NSCoder) { nil }
    override func draw(_ dirtyRect: NSRect) {
        let square = NSBezierPath(roundedRect: bounds.insetBy(dx: 2, dy: 2), xRadius: 5, yRadius: 5)
        color.nsColor.setFill()
        square.fill()
        NSColor.black.withAlphaComponent(0.25).setStroke()
        square.lineWidth = 1
        square.stroke()
    }
    override func mouseDown(with event: NSEvent) { sendAction(action, to: target) }
    override func accessibilityPerformPress() -> Bool { sendAction(action, to: target) }
}

private struct Note: View {
    let text: String
    init(_ text: String) { self.text = text }
    var body: some View {
        Text(text).font(.callout).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
    }
}

private struct GeneralTab: View {
    @ObservedObject var model: SettingsModel
    var body: some View {
        Form {
            Section {
                LabeledContent(Loc.keyboard) {
                    Text((model.needsPermission ? "⚠️ " : "🟢 ") + model.keyboardStatus)
                }
                if model.needsPermission {
                    HStack {
                        Button(Loc.openSystemSettings) { model.app?.openInputMonitoringSettings() }
                        Button(Loc.restartWhisku) { model.app?.relaunchApp() }
                    }
                    Note(Loc.turnOnWhiskuIn)
                }
            }
            Section {
                Picker(Loc.language, selection: model.binding({ L10n.setting }, { model.app?.setLanguage($0) })) {
                    ForEach(AppLanguage.available, id: \.self) { Text($0.nativeName).tag($0) }
                }
                Toggle(Loc.startAtLogin,
                       isOn: model.binding({ model.startsAtLogin }, { model.app?.setAutoStartEnabled($0) }))
                Toggle(Loc.showOverFullScreen,
                       isOn: model.binding({ model.settings.fullScreenOverlay }, { model.app?.setFullScreenOverlay($0) }))
                VStack(alignment: .leading, spacing: 4) {
                    Toggle(Loc.fullClickThrough,
                           isOn: model.binding({ model.settings.fullClickThrough }, { model.settings.fullClickThrough = $0 }))
                    Note(Loc.clicksGoThroughThe)
                }
            }
            Section {
                HStack {
                    Button(Loc.moveToTheBottom) { model.app?.resetPosition() }
                    Spacer()
                    Button(Loc.restartWhisku) { model.app?.relaunchApp() }
                }
            }
        }
    }
}


private struct CatTab: View {
    @ObservedObject var model: SettingsModel
    private var library: LookLibrary { .shared }
    private var panel: LookColorPanel { .shared }

    private var worn: Look? { library.selected.flatMap { library.look($0) } }
    /// The worn look with the colors picked but not saved yet.
    private var shown: Look? {
        guard let file = library.selected, let worn else { return nil }
        return ColorDraft.shared.applied(to: worn, file: file)
    }

    /// What the cat shows for `key`: the shown look's color (over its base's own), or for the eyes its base cat's own eye
    /// color. Nil: none.
    private func shownColor(_ key: LookColorKey) -> LookColor? {
        guard let shown else { return key == .eyes ? model.settings.eyeTheme.lookColor : nil }
        return LookPaint.allColors(shown)[key] ?? (key == .eyes ? shown.base.coat.defaultEye.lookColor : nil)
    }

    /// A label and a color square that opens the Colors panel; × takes off a color the look's file sets (not the eyes).
    private func colorItem(_ key: LookColorKey) -> some View {
        let color = shownColor(key)
        return HStack(spacing: 6) {
            Text(LookPalette.label(key))
            Button {
                LookColorPanel.shared.open(key, current: color ?? LookPalette.presets(key)[0].color, app: model.app)
            } label: {
                ColorSquare(color: color, picking: panel.key == key)
            }
            .buttonStyle(.plain)
            .disabled(worn == nil)
            .help(LookPalette.label(key))
            .accessibilityLabel(LookPalette.label(key))
            if key != .eyes, shown?.colors[key] != nil {
                Button { model.app?.draftColor(key, nil) } label: { Text("×").foregroundStyle(.secondary) }
                    .buttonStyle(.plain)
                    .help(Loc.takeItOff)
                    .accessibilityLabel(Loc.takeItOff + " " + LookPalette.label(key))
            }
        }
    }

    static var sizes: [(String, CGFloat)] {
        [(Loc.sizeMini, 0.65), (Loc.sizeSmall, 0.85), (Loc.sizeStandard, 1.0), (Loc.sizeLarge, 1.25), (Loc.sizeExtraLarge, 1.5)]
    }

    var body: some View {
        Form {
            Section {
                VStack(alignment: .leading, spacing: 4) {
                    LabeledContent(Loc.look) {
                        HStack(spacing: 8) {
                            // A built-in cat that was changed, in its file or with colors not saved yet.
                            if let file = library.selected, library.canReturnToDefault(file, shown: shown) {
                                Button(Loc.returnToDefault) { model.app?.returnLookToDefault() }
                            }
                            Picker(Loc.look, selection: model.binding({ library.selected ?? "" }, { if !$0.isEmpty { model.app?.setLook($0) } })) {
                                ForEach(library.entries, id: \.self) { Text($0.name).tag($0.file) }
                            }
                            .labelsHidden()
                            .fixedSize()
                        }
                    }
                    HStack(spacing: 8) {
                        Button(Loc.importLook) { model.app?.importLook(from: SettingsWindow.shared.visibleWindow) }
                        if !(library.selected.map(library.isBuiltin) ?? false) {   // the looks that come with Whisku stay
                            Button(Loc.deleteLook) {
                                if let file = library.selected { model.app?.deleteLook(file, from: SettingsWindow.shared.visibleWindow) }
                            }
                            .disabled(worn == nil)
                        }
                        Spacer()
                        Link(Loc.makeYourOwnCat, destination: URL(string: "https://whisku.app/look/")!)
                    }
                }
                FlowRow(spacing: 18, lineSpacing: 8) {
                    ForEach(LookPalette.keys, id: \.self) { colorItem($0) }
                    if !ColorDraft.shared.isEmpty {   // colors picked but not saved: throw them away, or write them
                        HStack(spacing: 12) {
                            Button(Loc.resetColors) { model.app?.discardColors() }
                                .buttonStyle(.link)
                            Button(Loc.save) { model.app?.saveColors() }
                                .keyboardShortcut(.defaultAction)   // blue, and still readable while the Colors panel is the active window
                        }
                    }
                }
                Picker(Loc.keyboardColors, selection: model.binding({ model.settings.keyboardTheme }, { model.app?.setKeyboardTheme($0) })) {
                    ForEach(KeyboardTheme.allCases, id: \.self) { Text($0.displayName).tag($0) }
                }
            }
            Section {
                Picker(Loc.size, selection: model.binding({ Self.nearestSize(model.settings.scale) }, { model.app?.setScale($0) })) {
                    ForEach(Self.sizes.indices, id: \.self) { i in
                        let size = Self.sizes[i]
                        Text("\(size.0) (\(String(format: "%g", Double(size.1)))x)").tag(size.1)
                    }
                }
            }
        }
    }

    static func nearestSize(_ scale: CGFloat) -> CGFloat {
        sizes.map(\.1).min { abs($0 - scale) < abs($1 - scale) } ?? 1
    }
}

/// What the cat does by itself, for the list in Settings › Fun: its name, when it happens, and how to show it now.
private enum Habit: String, CaseIterable {
    case typing, foot, password, pet, grumpy, earbuds, yarn, groom, mosquito, yawn, wake

    var name: String {
        switch self {
        case .typing: return Loc.habitTyping
        case .foot: return Loc.habitFoot + " 🐾"
        case .password: return Loc.habitPassword + " 🙈"
        case .pet: return Loc.habitPet
        case .grumpy: return Loc.habitGrumpy + " 💢"
        case .earbuds: return Loc.habitEarbuds + " 🎧"
        case .yarn: return Loc.habitYarn + " 🧶"
        case .groom: return Loc.habitGroom
        case .mosquito: return Loc.habitMosquito + " 🦟"
        case .yawn: return Loc.habitYawn + " 🥱"
        case .wake: return Loc.habitWake
        }
    }

    var when: String {
        func idle(_ chance: Double) -> String { Loc.habitIdleWhen(Int((1 / chance).rounded())) }
        switch self {
        case .typing: return Loc.habitTypingWhen
        case .foot: return Loc.habitFootWhen
        case .password: return Loc.habitPasswordWhen
        case .pet: return Loc.habitPetWhen
        case .grumpy: return Loc.habitGrumpyWhen
        case .earbuds: return Loc.habitEarbudsWhen
        case .yarn: return idle(CatPhysics.yarnChanceWhenIdle)
        case .groom: return idle(CatPhysics.groomChanceWhenIdle)
        case .mosquito: return idle(CatPhysics.mosquitoChanceWhenIdle)
        case .yawn: return Loc.habitYawnWhen
        case .wake: return Loc.habitWakeWhen
        }
    }

    func show(_ physics: CatPhysics) {
        switch self {
        case .typing: physics.demoTyping()
        case .foot: physics.demoFoot()
        case .password: physics.demoCoverEyes()
        case .pet: physics.demoPetting()
        case .grumpy: physics.demoGrumpyTail()
        case .earbuds: physics.demoEarbuds()
        case .yarn: physics.demoYarn()
        case .groom: physics.demoGrooming()
        case .mosquito: physics.summonMosquito()
        case .yawn: physics.demoYawn()
        case .wake: physics.demoWakeUp()
        }
    }
}

private struct FunTab: View {
    @ObservedObject var model: SettingsModel
    @State private var habit = Habit.typing

    private func toggle(_ title: String, _ key: ReferenceWritableKeyPath<CatSettings, Bool>) -> some View {
        Toggle(title, isOn: model.binding({ model.settings[keyPath: key] }, { model.settings[keyPath: key] = $0 }))
    }

    private func show(_ habit: Habit) {
        if let physics = model.app?.overlayWindow?.catView.physics { habit.show(physics) }
    }

    var body: some View {
        Form {
            Section(Loc.bubblesAndKeyboard) {
                toggle(Loc.showKeyBubblesS, \.showKeyBadges)
                toggle(Loc.showMouseClickBubbles, \.showMouseBadges)
                toggle(Loc.showKeyLabels, \.showKeyLegends)
            }
            Section {
                LabeledContent(Loc.pickAHabit) {
                    HStack {
                        Picker(Loc.pickAHabit, selection: $habit) {
                            ForEach(Habit.allCases, id: \.self) { Text($0.name) }
                        }
                        .labelsHidden()
                        .fixedSize()
                        .onChange(of: habit) { show($0) }   // picking one shows it once; Demo shows it again
                        Button(Loc.demo) { show(habit) }
                    }
                }
            } header: {
                Text(Loc.theCatSHabits)
            } footer: {   // always as high as two lines, so the window keeps its size from one habit to the next
                Text(habit.when).frame(maxWidth: .infinity, minHeight: 30, alignment: .topLeading)
            }
        }
    }
}

private struct AlertsTab: View {
    @ObservedObject var model: SettingsModel
    private var claude: ClaudeAlertCenter { .shared }
    private var breaks: BreakReminderCenter { .shared }

    var body: some View {
        Form {
            Section(Loc.aiAgentAlerts) {
                Toggle(Loc.alertWhenASession,
                       isOn: model.binding({ claude.enabled }, { claude.enabled = $0 }))
                Toggle(Loc.sound, isOn: model.binding({ claude.soundEnabled }, { claude.soundEnabled = $0 }))
                    .disabled(!claude.enabled)
                HStack {
                    Button(Loc.tryDone) { ClaudeAlertMenuActions.shared.testDone() }
                    Button(Loc.tryNeedsYou) { ClaudeAlertMenuActions.shared.testNeeds() }
                }
                .disabled(!claude.enabled)
                ForEach(CodingAgent.allCases, id: \.self) { agent in
                    VStack(alignment: .leading, spacing: 4) {
                        LabeledContent(agent.name) {
                            HStack {
                                Button(Loc.setUpHooks) { ClaudeAlertMenuActions.shared.setUpHooks(agent) }
                                Button(Loc.copyHookSettings) { ClaudeAlertMenuActions.shared.copySettings(agent) }
                            }
                        }
                        if agent == .codex {
                            Note(Loc.codexRunsANewHook)
                        }
                    }
                }
                Note(Loc.aiAgentAlertsStay)
            }
            Section(Loc.breakReminder) {
                Picker(Loc.remindMeAfterWorking,
                       selection: model.binding({ breaks.minutes }, { breaks.minutes = $0 })) {
                    ForEach(BreakReminderCenter.choices, id: \.self) { m in
                        Text(m == 0 ? Loc.off : BreakReminderCenter.duration(Double(m) * 60)).tag(m)
                    }
                }
                if let status = breaks.statusText {
                    LabeledContent(Loc.now2, value: status)
                }
                if let next = breaks.nextBreakText {
                    LabeledContent(Loc.nextReminder, value: next)
                }
                HStack {
                    Button(Loc.previewTheReminder) { breaks.showPreview() }
                }
                Note(BreakReminderCenter.whatCountsAsBreak)
            }
        }
    }
}

private struct CatLinkTab: View {
    @ObservedObject var model: SettingsModel
    @State private var codeText = ""
    @State private var codeError = false
    @State private var nickname = ""
    @State private var nicknameLoaded = false

    var body: some View {
        Form {
            Section {
                LabeledContent(Loc.status, value: model.linkStatus)
                if let reason = model.linkReason { LabeledContent(Loc.reason, value: reason) }
                if model.linkIsOn {
                    LabeledContent(Loc.pairingCode) {
                        HStack {
                            Text(CatLinkCode.masked(model.linkCode ?? "")).font(.system(.body, design: .monospaced))
                            Button(Loc.copy) { model.catLink?.copyCode() }
                        }
                    }
                    Button(Loc.disconnect) { model.catLink?.disconnect(); model.changed() }
                } else {
                    LabeledContent(Loc.createAndInviteA) {
                        Button(Loc.newPairingCode) { model.catLink?.createCode(); model.changed() }
                    }
                    // A visible box with the hint on the left (a Settings form's own field has no border and
                    // right-aligned text, so it looks like a value rather than a place to paste).
                    LabeledContent(Loc.friendSPairingCode) {
                        HStack {
                            TextField("", text: $codeText, prompt: Text(Loc.pasteHereWkG))
                                .labelsHidden()
                                .accessibilityLabel(Loc.friendSPairingCode)   // the row's label, for VoiceOver
                                .textFieldStyle(.roundedBorder)
                                .multilineTextAlignment(.leading)
                                .frame(minWidth: 210)
                                .onSubmit(join)
                            Button(Loc.link, action: join).disabled(codeText.isEmpty)
                        }
                    }
                    if codeError {
                        Note(Loc.thatCodeIsnT)
                    }
                    if let saved = model.savedLinkCode {
                        Button(Loc.reconnect(CatLinkCode.masked(saved))) { model.catLink?.reconnect(); model.changed() }
                    }
                }
            }
            Section {
                VStack(alignment: .leading, spacing: 4) {
                    Toggle(Loc.pauseSharingMyCat,
                           isOn: model.binding({ model.linkPaused }, { model.catLink?.setSharingPaused($0) }))
                    if model.linkPaused {
                        Note(Loc.yourFriendCanT)
                    }
                }
                Toggle(Loc.showMyFriendS,
                       isOn: model.binding({ model.showFriendCat }, { model.catLink?.showFriendCat = $0 }))
            }
            Section {
                TextField(Loc.myNickname, text: $nickname, prompt: Text(Loc.notSet))
                    .onSubmit { model.catLink?.saveNickname(nickname) }
                    .onChange(of: nickname) { value in
                        if value.count > 16 { nickname = String(value.prefix(16)) }
                    }
                LabeledContent(Loc.serverForNewPairing, value: Loc.emqxGlobal)   // the only server now
                Note(Loc.yourNicknameShowsAbove)
            }
            Section {
                HStack {
                    Button(Loc.demoPretendFriend2) { model.catLink?.runDemo() }
                    Button(Loc.whatDoesMyFriend) { model.catLink?.explain() }
                }
            }
        }
        .onAppear {
            if !nicknameLoaded { nickname = model.linkNickname; nicknameLoaded = true }
        }
        .onDisappear { model.catLink?.saveNickname(nickname) }
    }

    private func join() {
        guard let catLink = model.catLink else { return }
        codeError = !catLink.join(codeText)
        if !codeError { codeText = "" }
        model.changed()
    }
}

private struct AboutTab: View {
    @ObservedObject var model: SettingsModel

    /// "Whisku started from KuroCat v1.3.3.", with KuroCat v1.3.3 linking to its release page.
    static var credit: AttributedString {
        var text = AttributedString(Loc.whiskuStartedFrom(KuroCat.name))
        if let range = text.range(of: KuroCat.name) { text[range].link = KuroCat.url }
        return text
    }

    var body: some View {
        Form {
            Section {
                HStack(spacing: 14) {
                    Image(nsImage: NSApp.applicationIconImage ?? NSImage()).resizable().frame(width: 64, height: 64)
                    VStack(alignment: .leading, spacing: 3) {
                        Text(DevBuild.isDev ? DevBuild.name : "Whisku").font(.title2.bold())
                        HStack(alignment: .firstTextBaseline) {
                            Text(Loc.version(model.version) + (DevBuild.isDev ? Loc.testBuildNoUpdates : ""))
                            Spacer(minLength: 12)
                            // The address to copy, for people without a mail app.
                            Text(Loc.emailAddress(BugReport.address)).textSelection(.enabled)
                                .fixedSize().layoutPriority(1)
                        }
                        .foregroundStyle(.secondary)
                        if DevBuild.isDev && !DevBuild.source.isEmpty {
                            Text(DevBuild.source).font(.caption.monospaced()).foregroundStyle(.secondary)   // branch + commit
                        }
                    }
                }
                if !DevBuild.isDev {
                    if let update = model.availableUpdate {
                        Button(model.isUpdating ? Loc.downloading(update)
                                                : Loc.updateTo(update)) { model.app?.openUpdateDownload() }
                            .disabled(model.isUpdating)
                    } else {
                        Button(Loc.checkForUpdates) { model.app?.manualCheckForUpdates() }
                    }
                }
            }
            Section {
                Link(Loc.whatSNew, destination: URL(string: "https://github.com/whisku-app/whisku/releases")!)
                Link(Loc.whiskuOnGitHub, destination: URL(string: "https://github.com/whisku-app/whisku")!)
            }
            Section {
                LabeledContent(Loc.foundABug) {
                    HStack {
                        Button(Loc.reportOnGitHub) { NSWorkspace.shared.open(BugReport.formURL(version: model.version)) }
                        Button(Loc.emailUs) { NSWorkspace.shared.open(BugReport.mailURL(version: model.version)) }
                    }
                }
            }
            Section {
                LabeledContent(Loc.buyTheCatA) {
                    Button(Loc.donate) {
                        NSWorkspace.shared.open(URL(string: Loc.httpsWhiskuAppDonate)!)
                    }
                }
                Note(Loc.whiskuIsFreeIf)
            }
            Section {
                HStack(alignment: .firstTextBaseline) {
                    Text(Self.credit).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                    Spacer(minLength: 12)
                    Button(Loc.licenses) { LicensesWindow.shared.show() }.buttonStyle(.link)
                }
                .font(.callout)
            }
        }
    }
}

/// Settings › About › Licenses: LICENSE-MIT (where Whisku started, and KuroCat's MIT License) and LICENSE (the
/// GPL-3.0), which build.sh puts inside the app, one after the other in a read-only window.
final class LicensesWindow {
    static let shared = LicensesWindow()
    private var window: NSWindow?

    /// Both files in one text, the short one first.
    static var text: String {
        ["LICENSE-MIT", "LICENSE"].map { name in
            guard let url = Bundle.main.url(forResource: name, withExtension: nil),
                  let text = try? String(contentsOf: url, encoding: .utf8) else {
                return "https://github.com/whisku-app/whisku/blob/main/\(name)"
            }
            return text.trimmingCharacters(in: .newlines)
        }.joined(separator: "\n\n" + String(repeating: "─", count: 77) + "\n\n") + "\n"
    }

    /// The scrolling text, as wide as its longest line, so no line wraps (the GPL centers its headings with
    /// spaces).
    static func makeContent() -> NSScrollView {
        let font = NSFont.monospacedSystemFont(ofSize: 11, weight: .regular)
        let text = Self.text
        let longest = text.components(separatedBy: "\n")
            .map { ($0 as NSString).size(withAttributes: [.font: font]).width }.max() ?? 500
        let scroll = NSTextView.scrollableTextView()
        let view = scroll.documentView as! NSTextView
        view.isEditable = false
        view.isSelectable = true
        view.font = font
        view.textContainerInset = NSSize(width: 10, height: 10)
        view.string = text
        let width = ceil(longest) + 2 * (10 + view.textContainer!.lineFragmentPadding) + NSScroller.scrollerWidth(for: .regular, scrollerStyle: .legacy) + 2
        scroll.frame = NSRect(x: 0, y: 0, width: width, height: 560)
        return scroll
    }

    func show() {
        if window == nil {
            let content = Self.makeContent()
            let w = NSWindow(contentRect: content.frame,
                             styleMask: [.titled, .closable, .miniaturizable, .resizable], backing: .buffered, defer: false)
            w.isReleasedWhenClosed = false
            w.minSize = NSSize(width: 360, height: 240)
            w.contentView = content
            w.center()
            window = w
        }
        window?.title = Loc.whiskuLicenses
        NSApp.activate(ignoringOtherApps: true)
        window?.makeKeyAndOrderFront(nil)
    }
}

/// The app Whisku started from (credited in Settings › About).
enum KuroCat {
    static let name = "KuroCat v1.3.3"
    static let url = URL(string: "https://github.com/chanke17/KuroCat/releases/tag/v1.3.3")!
}

/// Settings › About: a bug report as GitHub's form (.github/ISSUE_TEMPLATE/bug.yml) in the browser, or as an email
/// in the mail app, with the Whisku version and the system filled in. People see both and can change them; the
/// app itself sends nothing.
enum BugReport {
    static let address = "support@whisku.app"

    static func formURL(version: String) -> URL {
        URL(string: "https://github.com/whisku-app/whisku/issues/new?template=bug.yml&version=" + encoded(shown(version))
            + "&system=" + encoded(system))!
    }

    /// Room to write at the top, the versions under a line.
    static func mailURL(version: String) -> URL {
        URL(string: "mailto:\(address)?subject=" + encoded("Whisku bug report")
            + "&body=" + encoded("\r\n\r\n\r\n--\r\nWhisku \(shown(version))\r\n\(system)\r\n"))!
    }

    private static func shown(_ version: String) -> String {
        DevBuild.isDev ? "\(version) (\(DevBuild.name) \(DevBuild.source))" : version
    }

    /// "macOS 26.4.1 (Apple silicon), language zh-Hans"
    private static var system: String {
        let os = ProcessInfo.processInfo.operatingSystemVersion
        var text = "macOS \(os.majorVersion).\(os.minorVersion)" + (os.patchVersion > 0 ? ".\(os.patchVersion)" : "")
        #if arch(arm64)
        text += " (Apple silicon)"
        #else
        text += " (Intel)"
        #endif
        return text + ", language " + Loc.languages[Loc.current]
    }

    /// Everything but ASCII letters, digits and -._~ as %XX (UTF-8), the same in a web link and a mail link.
    private static func encoded(_ text: String) -> String {
        let plain = CharacterSet(charactersIn: "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~")
        return text.addingPercentEncoding(withAllowedCharacters: plain) ?? ""
    }
}

/// The Settings window. A click anywhere but in a text field ends typing in a field, so its focus ring goes away
/// (AppKit keeps the field focused otherwise). Buttons, switches and pickers work as before.
private final class SettingsPanelWindow: NSWindow {
    override func sendEvent(_ event: NSEvent) {
        if event.type == .leftMouseDown, let content = contentView, !Self.isTextInput(content.hitTest(event.locationInWindow)) {
            makeFirstResponder(nil)
        }
        super.sendEvent(event)
    }

    private static func isTextInput(_ view: NSView?) -> Bool {
        var v = view
        while let current = v {
            if current is NSTextView { return true }
            if let field = current as? NSTextField, field.isEditable { return true }
            v = current.superview
        }
        return false
    }
}
