import Foundation
import AppKit

// Claude Code alerts: Claude Code hooks run `Whisku --claude-hook`, which reads the hook's JSON
// from stdin and tells the running Whisku through a local distributed notification. The cat then
// shows a bubble: "done" when a session finishes (Stop), "needs you" when Claude waits for an
// approval (Notification / PermissionRequest). Later events of that session tell it you answered,
// so it closes the bubble: the approved tool call finished (PostToolUse / PostToolUseFailure), or
// you typed a new prompt or ended the session (UserPromptSubmit / SessionEnd). Nothing leaves this
// computer and nothing goes over Cat Link; only the project folder name, the event kind, a hash of
// the tool call and the app to bring back are passed.

enum ClaudeAlertKind: String { case done, needsYou }

enum ClaudeHook {
    static let notificationName = Notification.Name("app.whisku.ClaudeCodeEvent")
    static let whiskerkeyNotificationName = Notification.Name("com.whiskerkey.ClaudeCodeEvent")
    /// Sent by KuroCat's hook, in case Claude Code still starts the old app.
    static let kuroCatNotificationName = Notification.Name("com.kurocat.ClaudeCodeEvent")

    /// Every event Whisku's hook runs for. The first three show bubbles; the rest only close them.
    /// (Before 1.3.0 only the first three were set up.)
    static let hookEvents = ["Stop", "Notification", "PermissionRequest",
                             "PostToolUse", "PostToolUseFailure", "UserPromptSubmit", "SessionEnd"]
    /// Event kinds that close bubbles instead of showing one.
    static let toolDoneKind = "toolDone", resumedKind = "resumed"

    /// The command Claude Code runs (shell form, works with every Claude Code version).
    static var hookCommand: String {
        let exe = Bundle.main.executableURL?.path ?? "/Applications/Whisku.app/Contents/MacOS/Whisku"
        return "'\(exe.replacingOccurrences(of: "'", with: "'\\''"))' --claude-hook"
    }

    /// The `hooks` block to merge into ~/.claude/settings.json.
    static var settingsSnippet: String {
        let cmd = hookCommand.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
        let entry = "[{ \"hooks\": [{ \"type\": \"command\", \"command\": \"\(cmd)\", \"async\": true, \"timeout\": 5 }] }]"
        let lines = hookEvents.map { "    \"\($0)\": \(entry)" }.joined(separator: ",\n")
        return "{\n  \"hooks\": {\n\(lines)\n  }\n}"
    }

    // MARK: Setting up the hooks in ~/.claude/settings.json

    /// True for a hook entry that runs Whisku (or Whiskerkey/KuroCat before it).
    static func isWhiskuHook(_ hook: [String: Any]) -> Bool {
        (hook["command"] as? String ?? "").contains("--claude-hook") || (hook["args"] as? [String] ?? []).contains("--claude-hook")
    }

    /// The events in `settings` (Claude Code's settings.json) that don't run Whisku's hook yet, or nil if
    /// the hooks section isn't shaped the way Claude Code writes it.
    static func missingHookEvents(_ settings: [String: Any]) -> [String]? {
        guard let hooks = settings["hooks"].map({ $0 as? [String: Any] }) ?? [:] else { return nil }
        var missing: [String] = []
        for event in hookEvents {
            guard let groups = hooks[event].map({ $0 as? [[String: Any]] }) ?? [] else { return nil }
            let ours = groups.contains { ($0["hooks"] as? [[String: Any]] ?? []).contains(where: isWhiskuHook) }
            if !ours { missing.append(event) }
        }
        return missing
    }

    /// `settings` with Whisku's hook added to each of `events`; everything else is kept.
    static func addingHooks(_ events: [String], to settings: [String: Any]) -> [String: Any] {
        var settings = settings
        var hooks = settings["hooks"] as? [String: Any] ?? [:]
        let entry: [String: Any] = ["type": "command", "command": hookCommand, "async": true, "timeout": 5]
        for event in events {
            hooks[event] = (hooks[event] as? [[String: Any]] ?? []) + [["hooks": [entry]]]
        }
        settings["hooks"] = hooks
        return settings
    }

    enum SetupResult: Equatable { case added([String]), alreadySetUp, unreadable }

    /// Adds Whisku's missing hooks to Claude Code's settings.json (creating it if needed). The old file is
    /// kept as settings.json.before-whisku-hooks.
    static func installHooks(settingsURL: URL = KuroCatMigration.claudeSettingsURL) -> SetupResult {
        let fm = FileManager.default
        var settings: [String: Any] = [:]
        if fm.fileExists(atPath: settingsURL.path) {
            guard let data = try? Data(contentsOf: settingsURL),
                  let object = (data.isEmpty ? [:] : try? JSONSerialization.jsonObject(with: data)) as? [String: Any]
            else { return .unreadable }
            settings = object
        }
        guard let missing = missingHookEvents(settings) else { return .unreadable }
        if missing.isEmpty { return .alreadySetUp }
        guard let data = try? JSONSerialization.data(withJSONObject: addingHooks(missing, to: settings),
                                                     options: [.prettyPrinted, .sortedKeys, .withoutEscapingSlashes])
        else { return .unreadable }
        do {
            try fm.createDirectory(at: settingsURL.deletingLastPathComponent(), withIntermediateDirectories: true)
            if fm.fileExists(atPath: settingsURL.path) {
                let backup = settingsURL.deletingLastPathComponent().appendingPathComponent("settings.json.before-whisku-hooks")
                if fm.fileExists(atPath: backup.path) { try fm.removeItem(at: backup) }
                try fm.copyItem(at: settingsURL, to: backup)
            }
            try (data + Data("\n".utf8)).write(to: settingsURL, options: .atomic)
            return .added(missing)
        } catch { return .unreadable }
    }

    private static let setUpOnFirstRunKey = "Whisku.SetUpClaudeHooks"

    /// At launch, until it has happened once: if Claude Code is on this Mac (~/.claude exists), add
    /// Whisku's missing hooks and say so. After that it never runs again, so hooks you remove on purpose
    /// stay removed. Without Claude Code it looks again at the next launch. nil if it didn't run.
    @discardableResult
    static func setUpHooksOnFirstRun(settingsURL: URL = KuroCatMigration.claudeSettingsURL, showNote: Bool = true) -> SetupResult? {
        let defaults = UserDefaults.standard
        var isFolder: ObjCBool = false
        guard !defaults.bool(forKey: setUpOnFirstRunKey),
              FileManager.default.fileExists(atPath: settingsURL.deletingLastPathComponent().path, isDirectory: &isFolder),
              isFolder.boolValue else { return nil }
        defaults.set(true, forKey: setUpOnFirstRunKey)
        let result = installHooks(settingsURL: settingsURL)
        guard showNote, case .added = result else { return result }
        let alert = NSAlert()
        alert.messageText = tr("Whisku 已连上 Claude Code", "Whisku is now connected to Claude Code")
        alert.informativeText = tr("Whisku 在 ~/.claude/settings.json 里加了它的钩子：会话完成或等你确认时，小猫会提醒你；你回应后，气泡就会消失。已经打开的 Claude Code 如果没有反应，重新打开一次。\n\n原文件保留为 settings.json.before-whisku-hooks。不想要提醒的话，在菜单「Claude Code 提醒 🤖」里关掉。",
                                   "Whisku added its hooks to ~/.claude/settings.json: the cat tells you when a session finishes or needs your OK, and closes the bubble once you answer. If a Claude Code session that's already open doesn't show them, reopen it.\n\nYour old file is kept as settings.json.before-whisku-hooks. To turn the alerts off, use Claude Code alerts 🤖 in the menu.")
        NSApp.activate(ignoringOtherApps: true)
        alert.runModal()
        return result
    }

    /// Hook mode: read the hook input, post it to the running Whisku, exit 0 (never block Claude Code).
    static func runFromCommandLine(arguments: [String]) -> Never {
        var input = Data()
        if isatty(STDIN_FILENO) == 0 {
            input = FileHandle.standardInput.readDataToEndOfFile()
        } else if let i = arguments.firstIndex(of: "--claude-hook"), i + 1 < arguments.count {
            // Manual test from a terminal: `Whisku --claude-hook done`, `needs` or `answered`
            let event = ["needs": "PermissionRequest", "answered": "UserPromptSubmit"][arguments[i + 1]] ?? "Stop"
            input = (try? JSONSerialization.data(withJSONObject: ["hook_event_name": event,
                                                                 "cwd": FileManager.default.currentDirectoryPath,
                                                                 "session_id": "manual-test"])) ?? Data()
        }
        let env = ProcessInfo.processInfo.environment
        if var info = parse(input) {
            if let app = env["__CFBundleIdentifier"] ?? terminalBundleID(env["TERM_PROGRAM"]) { info["app"] = app }
            DistributedNotificationCenter.default().postNotificationName(notificationName, object: nil,
                                                                         userInfo: info, deliverImmediately: true)
            RunLoop.current.run(until: Date().addingTimeInterval(0.05))
        }
        exit(0)
    }

    /// Hook JSON -> ["kind", "project", "session", "tool"], or nil for events the cat ignores. "kind" is a
    /// ClaudeAlertKind, or toolDoneKind / resumedKind.
    static func parse(_ data: Data) -> [String: String]? {
        guard let obj = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any],
              let event = obj["hook_event_name"] as? String else { return nil }
        let kind: String
        switch event {
        case "Stop":
            kind = ClaudeAlertKind.done.rawValue
        case "PermissionRequest":
            kind = ClaudeAlertKind.needsYou.rawValue
        case "Notification":
            let type = obj["notification_type"] as? String ?? ""
            let message = (obj["message"] as? String ?? "").lowercased()
            // "Waiting for your input" repeats a finished turn; auth notices aren't requests.
            if type == "idle_prompt" || type == "auth_success" || message.contains("waiting for your input") { return nil }
            kind = ClaudeAlertKind.needsYou.rawValue
        case "PostToolUse", "PostToolUseFailure":
            kind = toolDoneKind
        case "UserPromptSubmit", "SessionEnd":
            kind = resumedKind
        default:
            return nil
        }
        let cwd = obj["cwd"] as? String ?? ""
        let folder = URL(fileURLWithPath: cwd).lastPathComponent
        return ["kind": kind,
                "project": folder.isEmpty || folder == "/" ? "Claude Code" : folder,
                "session": obj["session_id"] as? String ?? "",
                "tool": toolKey(obj)]
    }

    /// Which tool call an event is about: the tool's name and its text inputs, hashed (64-bit FNV-1a).
    /// PermissionRequest and the PostToolUse that follows an approval carry the same input, so their
    /// keys match, while other tools finishing in the meantime don't. "" when there's no tool.
    static func toolKey(_ obj: [String: Any]) -> String {
        guard let name = obj["tool_name"] as? String, !name.isEmpty else { return "" }
        var text = name
        if let input = obj["tool_input"] as? [String: Any] {
            for key in input.keys.sorted() { if let value = input[key] as? String { text += "\n\(key)=\(value)" } }
        }
        var hash: UInt64 = 0xcbf2_9ce4_8422_2325
        for byte in text.utf8 { hash = (hash ^ UInt64(byte)) &* 0x100_0000_01b3 }
        return String(hash, radix: 16)
    }

    private static func terminalBundleID(_ termProgram: String?) -> String? {
        switch termProgram {
        case "vscode": return "com.microsoft.VSCode"
        case "Apple_Terminal": return "com.apple.Terminal"
        case "iTerm.app": return "com.googlecode.iterm2"
        case "WarpTerminal": return "dev.warp.Warp-Stable"
        case "ghostty": return "com.mitchellh.ghostty"
        default: return nil
        }
    }
}

struct ClaudeAlert {
    let id = UUID()
    let kind: ClaudeAlertKind
    let project: String
    let session: String
    let app: String?
    let start: CFTimeInterval
    /// ClaudeHook.toolKey of the tool call waiting for approval ("" if unknown).
    var tool = ""
    /// Shown top edge (canvas y). It slides toward its slot when bubbles are added or closed.
    var y: CGFloat = ClaudeAlertCenter.newestBubbleY

    var lifetime: CFTimeInterval { kind == .done ? 45 : 600 }

    var text: String {
        let name = project.count > 18 ? String(project.prefix(17)) + "…" : project
        return kind == .done ? tr("✓ \(name) 完成了", "✓ \(name) done") : tr("\(name) 等你确认", "\(name) needs you")
    }
}

final class ClaudeAlertCenter {
    static let shared = ClaudeAlertCenter()

    private(set) var alerts: [ClaudeAlert] = []
    /// A new alert arrived (the app makes the cat react).
    var onAlert: ((ClaudeAlert) -> Void)?
    /// Whether our cat is on screen (sounds play only then).
    var isCatVisible: () -> Bool = { true }

    private let enabledKey = "Whisku.ClaudeAlerts"
    private let soundKey = "Whisku.ClaudeAlertSound"
    var enabled: Bool {
        get { UserDefaults.standard.object(forKey: enabledKey) as? Bool ?? true }
        set { UserDefaults.standard.set(newValue, forKey: enabledKey); if !newValue { alerts.removeAll() } }
    }
    var soundEnabled: Bool {
        get { UserDefaults.standard.object(forKey: soundKey) as? Bool ?? true }
        set { UserDefaults.standard.set(newValue, forKey: soundKey) }
    }

    var needsAttention: Bool { alerts.contains { $0.kind == .needsYou } }

    func start() {
        for name in [ClaudeHook.notificationName, ClaudeHook.whiskerkeyNotificationName, ClaudeHook.kuroCatNotificationName] {
            DistributedNotificationCenter.default().addObserver(forName: name, object: nil, queue: .main) { [weak self] note in
                guard let info = note.userInfo as? [String: String] else { return }
                self?.receive(info)
            }
        }
    }

    /// A "needs you" bubble that doesn't know its tool call ignores finished tools this long, so a tool
    /// that runs alongside can't close it before PermissionRequest tells it which call it waits for.
    static let unknownToolGrace: CFTimeInterval = 3

    func receive(_ info: [String: String], now: CFTimeInterval = CACurrentMediaTime()) {
        guard enabled else { return }
        let session = info["session"] ?? "", tool = info["tool"] ?? ""
        switch info["kind"] {
        case ClaudeHook.toolDoneKind?:
            // You answered: the tool call it was waiting for has run (or failed).
            guard !session.isEmpty else { return }
            alerts.removeAll {
                $0.kind == .needsYou && $0.session == session
                    && ($0.tool.isEmpty ? now - $0.start >= Self.unknownToolGrace : $0.tool == tool)
            }
            return
        case ClaudeHook.resumedKind?:
            // You typed a new prompt in that session, or ended it: you've seen its bubbles.
            if !session.isEmpty { alerts.removeAll { $0.session == session } }
            return
        default:
            break
        }
        guard let kind = ClaudeAlertKind(rawValue: info["kind"] ?? "") else { return }
        let alert = ClaudeAlert(kind: kind, project: info["project"] ?? "Claude Code", session: session,
                                app: info["app"], start: now, tool: kind == .needsYou ? tool : "")
        // Notification and PermissionRequest often both fire for one approval; keep the first bubble,
        // and learn its tool call from whichever of them names one.
        if kind == .needsYou, let i = alerts.lastIndex(where: { $0.session == session && $0.kind == .needsYou }),
           now - alerts[i].start < 3 {
            if alerts[i].tool.isEmpty { alerts[i].tool = tool }
            return
        }
        // A newer event for a session replaces its older bubble.
        alerts.removeAll { !alert.session.isEmpty && $0.session == alert.session }
        alerts.append(alert)
        if alerts.count > 3 { alerts.removeFirst(alerts.count - 3) }
        if soundEnabled && isCatVisible() {
            NSSound(named: kind == .done ? "Glass" : "Purr")?.play()
        }
        onAlert?(alert)
    }

    private var lastStep: CFTimeInterval = 0

    func step(now: CFTimeInterval) {
        alerts.removeAll { now - $0.start > $0.lifetime }
        let dt = CGFloat(min(0.1, max(0, now - lastStep)))
        lastStep = now
        let follow = min(1, dt * 11)
        for i in alerts.indices {
            alerts[i].y += (slotY(i) - alerts[i].y) * follow
        }
    }

    /// The newest bubble sits just above the ears; older ones stack upward.
    static let newestBubbleY: CGFloat = 46
    static let bubbleSpacing: CGFloat = 23

    private func slotY(_ index: Int) -> CGFloat {
        ClaudeAlertCenter.newestBubbleY - CGFloat(alerts.count - 1 - index) * ClaudeAlertCenter.bubbleSpacing
    }

    /// Clicking a bubble closes it and brings back the app the session runs in.
    func activate(_ id: UUID) {
        guard let alert = alerts.first(where: { $0.id == id }) else { return }
        alerts.removeAll { $0.id == id }
        if let bundle = alert.app,
           let app = NSRunningApplication.runningApplications(withBundleIdentifier: bundle).first {
            app.activate(options: [])
        }
    }

    func dismissAll() { alerts.removeAll() }

    // MARK: Drawing (canvas coordinates, flipped, 360 x 320)

    /// Bubbles stack above the cat's head; the newest is nearest the cat (at the bottom).
    func layout(now: CFTimeInterval) -> [(alert: ClaudeAlert, rect: CGRect, alpha: CGFloat)] {
        let font = Self.font
        return alerts.map { alert in
            let w = (alert.text as NSString).size(withAttributes: [.font: font]).width + 22 + (alert.kind == .needsYou ? 14 : 0)
            let rect = CGRect(x: CatPhysics.seatAnchor.x - w / 2, y: alert.y, width: w, height: 21)
            let age = now - alert.start
            let fadeIn = min(1, CGFloat(age / 0.25))
            let fadeOut = min(1, CGFloat((alert.lifetime - age) / 4))
            return (alert, rect, max(0, min(fadeIn, fadeOut)))
        }
    }

    static let font = NSFont.systemFont(ofSize: 11.5, weight: .semibold)

    func draw(in ctx: CGContext, now: CFTimeInterval) {
        let items = layout(now: now)
        for (i, item) in items.enumerated() {
            let r = item.rect
            let isNeeds = item.alert.kind == .needsYou
            let pop = Self.popScale(age: now - item.alert.start)
            ctx.saveGState()
            ctx.setAlpha(item.alpha)
            ctx.translateBy(x: r.midX, y: r.midY)
            ctx.scaleBy(x: pop, y: pop)
            ctx.translateBy(x: -r.midX, y: -r.midY)

            let fill = isNeeds ? NSColor(calibratedRed: 1.0, green: 0.66, blue: 0.16, alpha: 0.96)
                               : NSColor(calibratedWhite: 0.11, alpha: 0.9)
            ctx.setShadow(offset: CGSize(width: 0, height: 1.5), blur: 4, color: NSColor.black.withAlphaComponent(0.3).cgColor)
            ctx.setFillColor(fill.cgColor)
            ctx.addPath(CGPath(roundedRect: r, cornerWidth: r.height / 2, cornerHeight: r.height / 2, transform: nil))
            ctx.fillPath()
            // Speech-bubble tail toward the cat under the bubble nearest the head.
            if i == items.count - 1 {
                ctx.move(to: CGPoint(x: r.midX - 5, y: r.maxY - 0.5))
                ctx.addLine(to: CGPoint(x: r.midX + 5, y: r.maxY - 0.5))
                ctx.addLine(to: CGPoint(x: r.midX + 1, y: r.maxY + 6))
                ctx.closePath()
                ctx.fillPath()
            }
            ctx.setShadow(offset: .zero, blur: 0, color: nil)

            var textX = r.minX + 11
            if isNeeds {
                // Pulsing dot: "waiting for you"
                let pulse = 0.55 + 0.45 * CGFloat(sin((now - item.alert.start) * 5.0) * 0.5 + 0.5)
                ctx.setFillColor(NSColor(calibratedRed: 0.55, green: 0.12, blue: 0.02, alpha: pulse).cgColor)
                ctx.fillEllipse(in: CGRect(x: textX, y: r.midY - 3.5, width: 7, height: 7))
                textX += 13
            }
            let color = isNeeds ? NSColor(calibratedRed: 0.25, green: 0.1, blue: 0.0, alpha: 1)
                                : NSColor(calibratedRed: 0.62, green: 0.95, blue: 0.45, alpha: 1)
            let text = NSAttributedString(string: item.alert.text, attributes: [.font: Self.font, .foregroundColor: color])
            NSGraphicsContext.saveGraphicsState()
            NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: true)
            text.draw(at: CGPoint(x: textX, y: r.minY + (r.height - text.size().height) / 2))
            NSGraphicsContext.restoreGraphicsState()
            ctx.restoreGState()
        }
    }

    /// Bubbles pop in with a small overshoot.
    static func popScale(age: CFTimeInterval) -> CGFloat {
        let t = CGFloat(min(1, age / 0.35))
        return 0.6 + 0.4 * CatPhysics.easeOutBack(t)
    }

    func alertID(at canvasPoint: CGPoint, now: CFTimeInterval) -> UUID? {
        layout(now: now).last { $0.rect.insetBy(dx: -3, dy: -3).contains(canvasPoint) }?.alert.id
    }

    // MARK: Menu

    func menuItem() -> NSMenuItem {
        let parent = NSMenuItem(title: tr("Claude Code 提醒 🤖", "Claude Code alerts 🤖"), action: nil, keyEquivalent: "")
        let menu = NSMenu()
        let items: [(String, Selector, Bool?)] = [
            (tr("完成或等你确认时提醒", "Alert when a session is done or needs you"), #selector(ClaudeAlertMenuActions.toggleEnabled), enabled),
            (tr("提示音", "Sound"), #selector(ClaudeAlertMenuActions.toggleSound), soundEnabled),
            (tr("试一下「完成了」", "Try “done”"), #selector(ClaudeAlertMenuActions.testDone), nil),
            (tr("试一下「等你确认」", "Try “needs you”"), #selector(ClaudeAlertMenuActions.testNeeds), nil),
            (tr("设置 Claude Code 钩子", "Set up Claude Code hooks"), #selector(ClaudeAlertMenuActions.setUpHooks), nil),
            (tr("复制钩子设置（自己添加）", "Copy hook settings (to add yourself)"), #selector(ClaudeAlertMenuActions.copySettings), nil),
        ]
        for (i, (title, action, state)) in items.enumerated() {
            if i == 2 || i == 4 { menu.addItem(.separator()) }
            let item = NSMenuItem(title: title, action: action, keyEquivalent: "")
            item.target = ClaudeAlertMenuActions.shared
            if let state { item.state = state ? .on : .off }
            if i >= 2 && i <= 3 { item.isEnabled = enabled }
            menu.addItem(item)
        }
        parent.submenu = menu
        return parent
    }
}

@objc final class ClaudeAlertMenuActions: NSObject {
    static let shared = ClaudeAlertMenuActions()
    private var center: ClaudeAlertCenter { .shared }

    @objc func toggleEnabled() { center.enabled.toggle() }
    @objc func toggleSound() { center.soundEnabled.toggle() }
    @objc func testDone() { center.receive(["kind": "done", "project": "Whisku", "session": "menu-test-done"]) }
    @objc func testNeeds() { center.receive(["kind": "needsYou", "project": "Whisku", "session": "menu-test-needs"]) }
    @objc func setUpHooks() { reportSetup(ClaudeHook.installHooks()) }

    func reportSetup(_ result: ClaudeHook.SetupResult) {
        let alert = NSAlert()
        switch result {
        case .added:
            alert.messageText = tr("Claude Code 钩子设置好了", "Claude Code hooks are set up")
            alert.informativeText = tr("重新打开 Claude Code 后生效：会话完成或等你确认时，小猫会提醒你；你回应后，气泡就会消失。原来的 ~/.claude/settings.json 保留为 settings.json.before-whisku-hooks。只在本机，不会通过猫咪连线发给朋友。",
                                       "Reopen Claude Code to start: the cat tells you when a session finishes or needs your OK, and closes the bubble once you answer. Your old ~/.claude/settings.json is kept as settings.json.before-whisku-hooks. It stays on this computer and never goes over Cat Link.")
        case .alreadySetUp:
            alert.messageText = tr("Claude Code 钩子已经设置好了", "Claude Code hooks are already set up")
            alert.informativeText = tr("~/.claude/settings.json 里已经有 Whisku 需要的全部钩子。", "~/.claude/settings.json already has every hook Whisku needs.")
        case .unreadable:
            alert.messageText = tr("没能修改 ~/.claude/settings.json", "Couldn't change ~/.claude/settings.json")
            alert.informativeText = tr("这个文件不是 Whisku 能读懂的 JSON，所以没有改动它。可以用「复制钩子设置」，自己把钩子合并进去。",
                                       "It isn't JSON that Whisku can read, so it was left as it is. Use “Copy hook settings” to add the hooks yourself.")
        }
        NSApp.activate(ignoringOtherApps: true)
        alert.runModal()
    }

    @objc func copySettings() {
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(ClaudeHook.settingsSnippet, forType: .string)
        let alert = NSAlert()
        alert.messageText = tr("已复制 Claude Code 钩子设置", "Claude Code hook settings copied")
        alert.informativeText = tr("把它合并到 ~/.claude/settings.json 的 \"hooks\" 里，然后重新打开 Claude Code。之后每当一个会话完成，或者 Claude 等你确认时，小猫都会提醒你；你回应后，气泡就会消失。只在本机，不会通过猫咪连线发给朋友。", "Merge it into the \"hooks\" section of ~/.claude/settings.json, then reopen Claude Code. From then on, the cat tells you whenever a session finishes or Claude needs your OK, and closes the bubble once you answer. It stays on this computer and never goes over Cat Link.")
        NSApp.activate(ignoringOtherApps: true)
        alert.runModal()
    }
}
