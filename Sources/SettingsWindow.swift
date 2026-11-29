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
        case .general: return tr("通用", "General")
        case .cat: return tr("猫咪", "Cat")
        case .fun: return tr("趣味", "Fun")
        case .alerts: return tr("提醒", "Alerts")
        case .catLink: return tr("猫咪连线", "Cat Link")
        case .about: return tr("关于", "About")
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
        return previewLinked ? tr("已和 Mia 连线 🟢", "Linked with Mia 🟢") : tr("未连线", "Not linked")
    }
    var linkReason: String? { catLink?.reasonText }
    var linkCode: String? { catLink?.currentCode ?? (previewLinked ? "WK-C-7KQ2-M9XA-P3TD-W8RF-Z5HN" : nil) }
    var savedLinkCode: String? { catLink?.savedCodeDisplay }
    var linkPaused: Bool { catLink?.isSharingPaused ?? false }
    var showFriendCat: Bool { catLink?.showFriendCat ?? true }
    var linkNickname: String { catLink?.currentNickname ?? "" }
    var linkServer: CatLinkCode.Server { catLink?.server ?? .global }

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

    static var title: String { tr("Whisku 设置", "Whisku Settings") }

    /// Opens the window (on `tab`, or the tab it showed last), or switches tabs if it's already open.
    func show(app: AppDelegate, tab: SettingsTab? = nil) {
        let model = self.model ?? SettingsModel(app: app)
        self.model = model
        if let tab { model.tab = tab }   // an open window fits itself to the new tab
        if !(window?.isVisible ?? false) {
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

    /// The language changed: retitle the window (the views redraw themselves) and fit the new text.
    func languageChanged() {
        window?.title = Self.title
        if let tabBar, let model { tabBar.rootView = SettingsTabBarArea(model: model, selected: model.tab) }   // new tab names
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
        let window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 540, height: 400),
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

    func windowWillClose(_ notification: Notification) {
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

    // MARK: Whisku Dev only: open/close the window from a script and log its size, to debug layout

    private static var devLog: FileHandle?
    private static let devStart = CACurrentMediaTime()

    static func devLog(_ text: String) {
        guard DevBuild.isDev else { return }
        if devLog == nil {
            let url = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Library/Logs/Whisku Dev settings.log")
            FileManager.default.createFile(atPath: url.path, contents: nil)
            devLog = try? FileHandle(forWritingTo: url)
        }
        devLog?.write(Data(String(format: "%8.3f  %@\n", CACurrentMediaTime() - devStart, text).utf8))
    }

    /// Whisku Dev listens for "app.whisku.dev.settings" with ["tab": 0…5] (open on that tab) or ["close": 1].
    func startDevHooks(app: AppDelegate) {
        guard DevBuild.isDev else { return }
        DistributedNotificationCenter.default().addObserver(forName: Notification.Name("app.whisku.dev.settings"), object: nil, queue: .main) { [weak self, weak app] note in
            guard let self, let app else { return }
            let info = note.userInfo ?? [:]
            if info["close"] != nil { Self.devLog("-- close"); self.window?.performClose(nil); return }
            if info["menu"] != nil { Self.devLog("menu: " + app.buildMenu().items.map { $0.isSeparatorItem ? "—" : $0.title }.joined(separator: " | ")); return }
            if let demo = info["demo"] as? String, let physics = app.overlayWindow?.catView.physics {
                // Run a habit's demo and take pictures of the cat (its own window) every 0.2 s for 3 s.
                switch demo {
                case "typing": app.runDemoBurst()
                case "foot": physics.demoFoot()
                case "pet": physics.demoPetting()
                case "earbuds": physics.demoEarbuds()
                case "grumpy": physics.demoGrumpyTail()
                case "yarn": physics.demoYarn()
                case "wake": physics.demoWakeUp()
                case "password": physics.demoCoverEyes()
                default: app.runMosquitoDemo()
                }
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
        appMenu.addItem(NSMenuItem(title: tr("关闭窗口", "Close Window"), action: #selector(NSWindow.performClose(_:)), keyEquivalent: "w"))
        appMenu.addItem(NSMenuItem(title: tr("退出 Whisku", "Quit Whisku"), action: #selector(NSApplication.terminate(_:)), keyEquivalent: "q"))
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

    /// Saves every tab as `<tab>-en.png` / `<tab>-zh.png` (Cat Link also linked: `catlink-linked-…`).
    static func renderAll(to folder: String) {
        _ = NSApplication.shared
        NSApp.setActivationPolicy(.prohibited)
        try? FileManager.default.createDirectory(atPath: folder, withIntermediateDirectories: true)
        for (chinese, suffix) in [(false, "en"), (true, "zh")] {
            L10n.setForRendering(chinese: chinese)
            for tab in SettingsTab.allCases {
                for linked in tab == .catLink ? [false, true] : [false] {
                    let model = SettingsModel(app: nil)
                    model.previewLinked = linked
                    model.tab = tab
                    let name = (linked ? "catlink-linked" : tab.fileName) + "-\(suffix).png"
                    render(SettingsRootView(model: model), to: (folder as NSString).appendingPathComponent(name))
                }
            }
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

    var body: some View {
        VStack(spacing: 0) {
            SettingsTabBar(model: model, selected: selected)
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
        .formStyle(.grouped)
        .scrollDisabled(true)
        .frame(width: 540)
        .fixedSize(horizontal: false, vertical: true)
    }
}

/// Small grey text under a setting.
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
                LabeledContent(tr("键盘监听", "Keyboard")) {
                    Text((model.needsPermission ? "⚠️ " : "🟢 ") + model.keyboardStatus)
                }
                if model.needsPermission {
                    HStack {
                        Button(tr("打开系统设置…", "Open System Settings…")) { model.app?.openInputMonitoringSettings() }
                        Button(tr("重启 Whisku", "Restart Whisku")) { model.app?.relaunchApp() }
                    }
                    Note(tr("在「隐私与安全性 → 输入监控」里打开 Whisku，然后重启 Whisku。",
                            "Turn on Whisku in Privacy & Security → Input Monitoring, then restart Whisku."))
                }
            }
            Section {
                Picker(tr("语言", "Language"), selection: model.binding({ L10n.setting }, { model.app?.setLanguage($0) })) {
                    Text("跟随系统 / System").tag(AppLanguage.system)
                    Text("中文").tag(AppLanguage.chinese)
                    Text("English").tag(AppLanguage.english)
                }
                Toggle(tr("开机自动启动", "Start at login"),
                       isOn: model.binding({ model.startsAtLogin }, { model.app?.setAutoStartEnabled($0) }))
                Toggle(tr("在全屏游戏和应用上方显示", "Show over full-screen games and apps"),
                       isOn: model.binding({ model.settings.fullScreenOverlay }, { model.app?.setFullScreenOverlay($0) }))
                VStack(alignment: .leading, spacing: 4) {
                    Toggle(tr("完全鼠标穿透", "Full click-through"),
                           isOn: model.binding({ model.settings.fullClickThrough }, { model.settings.fullClickThrough = $0 }))
                    Note(tr("点击会穿过小猫。按住 ⌥ Option 仍可右键或拖动它。", "Clicks go through the cat. Hold ⌥ Option to right-click or drag it anyway."))
                }
            }
            Section {
                HStack {
                    Button(tr("移回右下角", "Move to the bottom-right corner")) { model.app?.resetPosition() }
                    Spacer()
                    Button(tr("重启 Whisku", "Restart Whisku")) { model.app?.relaunchApp() }
                }
            }
        }
    }
}

private struct CatTab: View {
    @ObservedObject var model: SettingsModel
    static let sizes: [(String, String, CGFloat)] = [
        ("迷你", "Mini", 0.65), ("偏小", "Small", 0.85), ("标准", "Standard", 1.0), ("偏大", "Large", 1.25), ("超大", "Extra large", 1.5),
    ]

    var body: some View {
        Form {
            Section {
                VStack(alignment: .leading, spacing: 4) {
                    Picker(tr("皮肤", "Coat"), selection: model.binding({ model.settings.coatTheme }, { model.app?.setCoat($0) })) {
                        ForEach(CatCoatTheme.allCases, id: \.self) { Text($0.displayName).tag($0) }
                    }
                    Note(tr("换皮肤时会换上它自己的瞳色，之后还可以再改。", "A new coat comes with its own eye color, which you can change afterwards."))
                }
                Picker(tr("瞳色", "Eye color"), selection: model.binding({ model.settings.eyeTheme }, { model.app?.setEyeTheme($0) })) {
                    ForEach(EyeColorTheme.allCases, id: \.self) { Text($0.displayName).tag($0) }
                }
                Picker(tr("键盘配色", "Keyboard colors"), selection: model.binding({ model.settings.keyboardTheme }, { model.app?.setKeyboardTheme($0) })) {
                    ForEach(KeyboardTheme.allCases, id: \.self) { Text($0.displayName).tag($0) }
                }
            }
            Section {
                Picker(tr("尺寸", "Size"), selection: model.binding({ Self.nearestSize(model.settings.scale) }, { model.app?.setScale($0) })) {
                    ForEach(Self.sizes.indices, id: \.self) { i in
                        let size = Self.sizes[i]
                        Text("\(tr(size.0, size.1)) (\(String(format: "%g", Double(size.2)))x)").tag(size.2)
                    }
                }
            }
        }
    }

    static func nearestSize(_ scale: CGFloat) -> CGFloat {
        sizes.map(\.2).min { abs($0 - scale) < abs($1 - scale) } ?? 1
    }
}

private struct FunTab: View {
    @ObservedObject var model: SettingsModel
    private var physics: CatPhysics? { model.app?.overlayWindow?.catView.physics }

    private func toggle(_ title: String, _ key: ReferenceWritableKeyPath<CatSettings, Bool>) -> some View {
        Toggle(title, isOn: model.binding({ model.settings[keyPath: key] }, { model.settings[keyPath: key] = $0 }))
    }

    /// A habit the cat always has, with a button that shows it.
    private func habit(_ title: String, demo: @escaping () -> Void) -> some View {
        LabeledContent(title) { Button(tr("演示", "Demo"), action: demo) }
    }

    var body: some View {
        Form {
            Section(tr("气泡和键盘", "Bubbles and keyboard")) {
                toggle(tr("显示按键气泡 ([S] [W] [⇧])", "Show key bubbles ([S] [W] [⇧])"), \.showKeyBadges)
                toggle(tr("显示鼠标点击气泡 ([左键] [右键])", "Show mouse click bubbles ([Left] [Right])"), \.showMouseBadges)
                toggle(tr("显示键盘字符", "Show key labels"), \.showKeyLegends)
            }
            Section(tr("小猫的小动作", "The cat's habits")) {
                habit(tr("你按键时，它跟着打字", "Types when you press keys")) { model.app?.runDemoBurst() }
                habit(tr("3 键同时按时，用脚按其中一个 🐾", "3 keys at once: presses one with a foot 🐾")) { physics?.demoFoot() }
                habit(tr("摸头、摸背时闭眼", "Closes its eyes when petted")) { physics?.demoPetting() }
                habit(tr("连接耳机时戴上 AirPods 🎧", "Wears AirPods with headphones 🎧")) { physics?.demoEarbuds() }
                habit(tr("睡着时会有蚊子来捣乱 🦟", "A mosquito visits while it sleeps 🦟")) { model.app?.runMosquitoDemo() }
                habit(tr("一直摸它的尾巴会生气 💢", "Gets grumpy if you keep touching its tail 💢")) { physics?.demoGrumpyTail() }
                habit(tr("你不在时，偶尔玩毛线球 🧶", "Plays with a ball of yarn while you're away 🧶")) { physics?.demoYarn() }
                habit(tr("睡 30–40 分钟后醒来，伸懒腰、打哈欠", "Wakes up after a 30–40 minute nap: stretches and yawns")) { physics?.demoWakeUp() }
                habit(tr("你输入密码时，它捂住眼睛 🙈", "Covers its eyes while you type a password 🙈")) { physics?.demoCoverEyes() }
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
            Section(tr("AI 助手提醒 🤖", "AI agent alerts 🤖")) {
                Toggle(tr("会话完成或等你确认时提醒", "Alert when a session is done or needs you"),
                       isOn: model.binding({ claude.enabled }, { claude.enabled = $0 }))
                Toggle(tr("提示音", "Sound"), isOn: model.binding({ claude.soundEnabled }, { claude.soundEnabled = $0 }))
                    .disabled(!claude.enabled)
                HStack {
                    Button(tr("试一下「完成了」", "Try “done”")) { ClaudeAlertMenuActions.shared.testDone() }
                    Button(tr("试一下「等你确认」", "Try “needs you”")) { ClaudeAlertMenuActions.shared.testNeeds() }
                }
                .disabled(!claude.enabled)
                ForEach(CodingAgent.allCases, id: \.self) { agent in
                    VStack(alignment: .leading, spacing: 4) {
                        LabeledContent(agent.name) {
                            HStack {
                                Button(tr("设置钩子", "Set up hooks")) { ClaudeAlertMenuActions.shared.setUpHooks(agent) }
                                Button(tr("复制钩子设置", "Copy hook settings")) { ClaudeAlertMenuActions.shared.copySettings(agent) }
                            }
                        }
                        if agent == .codex {
                            Note(tr("Codex 要你先信任一次新钩子才会运行：ChatGPT 应用的「设置 → Hooks」，或 Codex 命令行的 /hooks。",
                                    "Codex runs a new hook only after you trust it once: Settings → Hooks in the ChatGPT app, or /hooks in the Codex CLI."))
                        }
                    }
                }
                Note(tr("AI 助手提醒只在本机显示，不会通过猫咪连线发给朋友。", "AI agent alerts stay on this computer and never go over Cat Link."))
            }
            Section(tr("休息提醒 ☕", "Break reminder ☕")) {
                Picker(tr("工作多久后提醒", "Remind me after working"),
                       selection: model.binding({ breaks.minutes }, { breaks.minutes = $0 })) {
                    ForEach(BreakReminderCenter.choices, id: \.self) { m in
                        Text(m == 0 ? tr("关闭", "Off") : BreakReminderCenter.duration(Double(m) * 60)).tag(m)
                    }
                }
                if let status = breaks.statusText {
                    LabeledContent(tr("现在", "Now"), value: status)
                }
                if let next = breaks.nextBreakText {
                    LabeledContent(tr("下次提醒", "Next reminder"), value: next)
                }
                HStack {
                    Button(tr("预览提醒", "Preview the reminder")) { breaks.showPreview() }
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
                LabeledContent(tr("状态", "Status"), value: model.linkStatus)
                if let reason = model.linkReason { LabeledContent(tr("原因", "Reason"), value: reason) }
                if model.linkIsOn {
                    LabeledContent(tr("配对码", "Pairing code")) {
                        HStack {
                            Text(model.linkCode ?? "").font(.system(.body, design: .monospaced)).textSelection(.enabled)
                            Button(tr("复制", "Copy")) { model.catLink?.copyCode() }
                        }
                    }
                    Button(tr("断开连线", "Disconnect")) { model.catLink?.disconnect(); model.changed() }
                } else {
                    Button(tr("创建配对码，邀请朋友…", "Create a pairing code to invite a friend…")) { model.catLink?.createCode(); model.changed() }
                    HStack {
                        TextField(tr("朋友的配对码", "Friend's pairing code"), text: $codeText, prompt: Text("WK-C-XXXX-XXXX-XXXX-XXXX-XXXX"))
                            .onSubmit(join)
                        Button(tr("连线", "Link"), action: join).disabled(codeText.isEmpty)
                    }
                    if codeError {
                        Note(tr("配对码不对：请检查是否完整复制（WK- 开头，共 5 组 4 个字符）。",
                                "That code isn't right: check that you copied all of it (it starts with WK- and has 5 groups of 4 characters)."))
                    }
                    if let saved = model.savedLinkCode {
                        Button(tr("重新连线（\(saved)）", "Reconnect (\(saved))")) { model.catLink?.reconnect(); model.changed() }
                    }
                }
            }
            Section {
                VStack(alignment: .leading, spacing: 4) {
                    Toggle(tr("⏸ 暂停分享我的猫", "⏸ Pause sharing my cat"),
                           isOn: model.binding({ model.linkPaused }, { model.catLink?.setSharingPaused($0) }))
                    if model.linkPaused {
                        Note(tr("朋友看不到你的猫，也收不到你的任何动作。", "Your friend can't see your cat or any of your activity."))
                    }
                }
                Toggle(tr("显示朋友的猫", "Show my friend's cat"),
                       isOn: model.binding({ model.showFriendCat }, { model.catLink?.showFriendCat = $0 }))
            }
            Section {
                TextField(tr("我的昵称", "My nickname"), text: $nickname, prompt: Text(tr("未设置", "Not set")))
                    .onSubmit { model.catLink?.saveNickname(nickname) }
                    .onChange(of: nickname) { value in
                        if value.count > 16 { nickname = String(value.prefix(16)) }
                    }
                Picker(tr("新配对码使用的服务器", "Server for new pairing codes"),
                       selection: model.binding({ model.linkServer }, { model.catLink?.server = $0 })) {
                    ForEach(CatLinkCode.Server.allCases, id: \.self) { Text($0.title).tag($0) }
                }
                Note(tr("昵称会显示在朋友屏幕上你的猫的上方，最多 16 个字。", "Your nickname shows above your cat on your friend's screen (up to 16 characters)."))
            }
            Section {
                HStack {
                    Button(tr("🎬 演示：模拟一位朋友", "🎬 Demo: pretend friend")) { model.catLink?.runDemo() }
                    Button(tr("对方能看到什么？", "What does my friend see?")) { model.catLink?.explain() }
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

    var body: some View {
        Form {
            Section {
                HStack(spacing: 14) {
                    Image(nsImage: NSApp.applicationIconImage ?? NSImage()).resizable().frame(width: 64, height: 64)
                    VStack(alignment: .leading, spacing: 3) {
                        Text(DevBuild.isDev ? "Whisku Dev" : "Whisku").font(.title2.bold())
                        Text(tr("版本 \(model.version)", "Version \(model.version)") + (DevBuild.isDev ? tr("（测试版，不检查更新）", " (test build, no updates)") : ""))
                            .foregroundStyle(.secondary)
                    }
                }
                if !DevBuild.isDev {
                    if let update = model.availableUpdate {
                        Button(model.isUpdating ? tr("⏳ 正在下载 \(update)…", "⏳ Downloading \(update)…")
                                                : tr("🆕 更新到 \(update)", "🆕 Update to \(update)")) { model.app?.openUpdateDownload() }
                            .disabled(model.isUpdating)
                    } else {
                        Button(tr("检查更新", "Check for updates")) { model.app?.manualCheckForUpdates() }
                    }
                }
            }
            Section {
                Link(tr("更新记录", "What's new"), destination: URL(string: "https://github.com/whisku-app/whisku/releases")!)
                Link(tr("GitHub 上的 Whisku", "Whisku on GitHub"), destination: URL(string: "https://github.com/whisku-app/whisku")!)
            }
            Section {
                LabeledContent(tr("请猫咪吃个小鱼干", "Buy the cat a treat")) {
                    Button(tr("赞助", "Donate")) {
                        NSWorkspace.shared.open(URL(string: tr("https://whisku.app/zh/donate/", "https://whisku.app/donate/"))!)
                    }
                }
                Note(tr("Whisku 是免费的。喜欢的话，可以在网站上用微信、支付宝或 Ko-fi 支持一下。捐不捐，它都一样好用。",
                        "Whisku is free. If you enjoy it, you can chip in on the website by card, PayPal, WeChat Pay or Alipay. It works the same either way."))
            }
            Section {
                Note(tr("Whisku 基于 chanke17 的 KuroCat v1.3.3，美短和橘白猫两款皮肤由 andyforfun168 制作。",
                        "Whisku started from KuroCat v1.3.3 by chanke17, with the Shorthair and Orange & white coats by andyforfun168."))
            }
        }
    }
}
