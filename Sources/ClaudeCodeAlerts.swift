import Foundation
import AppKit

// Coding agent alerts (Claude Code, Codex): the agent's hooks run `Whisku --claude-hook` (Claude Code) or
// `Whisku --agent-hook codex`, which reads the hook's JSON
// from stdin and tells the running Whisku through a local distributed notification. The cat then
// shows a bubble: "done" when a session finishes (Stop), "needs you" when Claude waits for an
// approval (Notification / PermissionRequest). Later events of that session tell it you answered,
// so it closes the bubble: the approved tool call finished (PostToolUse / PostToolUseFailure), or
// you typed a new prompt or ended the session (UserPromptSubmit / SessionEnd). Nothing leaves this
// computer and nothing goes over Cat Link; only the session's name (see SessionNames) or project folder
// name, the event kind, a hash of the tool call and the app to bring back are passed.

enum ClaudeAlertKind: String { case done, needsYou }

/// A coding agent whose hooks can tell Whisku when a session is done or needs you. Claude Code and Codex
/// share the same hook events and JSON (hook_event_name, session_id, cwd, tool_name, tool_input).
enum CodingAgent: String, CaseIterable {
    case claude, codex

    var name: String { self == .claude ? "Claude Code" : "Codex" }
    /// Shown before the project on bubbles ("Codex · Whisku done"); Claude Code's bubbles have none.
    var bubblePrefix: String { self == .claude ? "" : "Codex · " }

    /// The events Whisku's hook runs for. The first ones show bubbles; the rest only close them.
    var hookEvents: [String] {
        switch self {
        case .claude: return ["Stop", "Notification", "PermissionRequest", "PostToolUse", "PostToolUseFailure", "UserPromptSubmit", "SessionEnd"]
        // PreToolUse only for request_permissions: that's how the ChatGPT app's Codex asks for approval
        // (checked on 2026-11-28: it sends no PermissionRequest; the CLI does).
        case .codex: return ["Stop", "PermissionRequest", "PreToolUse", "PostToolUse", "UserPromptSubmit", "Interrupt"]
        }
    }

    /// The file Whisku adds its hooks to: ~/.claude/settings.json, or Codex's hooks.json (in $CODEX_HOME,
    /// else ~/.codex).
    var settingsURL: URL {
        switch self {
        case .claude:
            return KuroCatMigration.claudeSettingsURL
        case .codex:
            let home = ProcessInfo.processInfo.environment["CODEX_HOME"].map { URL(fileURLWithPath: $0) }
                ?? FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent(".codex")
            return home.appendingPathComponent("hooks.json")
        }
    }

    /// How the file is shown to people ("~/.codex/hooks.json").
    var settingsPath: String { self == .claude ? "~/.claude/settings.json" : "~/.codex/hooks.json" }

    /// What follows Whisku's path in the hook command.
    var hookArguments: String { self == .claude ? "--claude-hook" : "--agent-hook codex" }

    /// The hook command (shell form: both agents run it with a shell).
    var hookCommand: String {
        let exe = Bundle.main.executableURL?.path ?? "/Applications/Whisku.app/Contents/MacOS/Whisku"
        return "'\(exe.replacingOccurrences(of: "'", with: "'\\''"))' \(hookArguments)"
    }

    var firstRunKey: String { self == .claude ? "Whisku.SetUpClaudeHooks" : "Whisku.SetUpCodexHooks" }

    /// The tool an event's hook is limited to (a regex on the tool name), if any.
    func matcher(for event: String) -> String? { self == .codex && event == "PreToolUse" ? "^request_permissions$" : nil }
}

enum ClaudeHook {
    static let notificationName = Notification.Name("app.whisku.ClaudeCodeEvent")
    static let whiskerkeyNotificationName = Notification.Name("com.whiskerkey.ClaudeCodeEvent")
    /// Sent by KuroCat's hook, in case Claude Code still starts the old app.
    static let kuroCatNotificationName = Notification.Name("com.kurocat.ClaudeCodeEvent")

    /// Claude Code's events (the defaults below are Claude Code's; Codex passes `agent: .codex`).
    static var hookEvents: [String] { CodingAgent.claude.hookEvents }
    /// Event kinds that close bubbles instead of showing one.
    static let toolDoneKind = "toolDone", resumedKind = "resumed"

    static var hookCommand: String { CodingAgent.claude.hookCommand }

    /// The `hooks` block to merge into the agent's file by hand.
    static func snippet(for agent: CodingAgent) -> String {
        let cmd = agent.hookCommand.replacingOccurrences(of: "\\", with: "\\\\").replacingOccurrences(of: "\"", with: "\\\"")
        let entry = "[{ \"hooks\": [{ \"type\": \"command\", \"command\": \"\(cmd)\", \"async\": true, \"timeout\": 5 }] }]"
        let lines = agent.hookEvents.map { event -> String in
            guard let matcher = agent.matcher(for: event) else { return "    \"\(event)\": \(entry)" }
            return "    \"\(event)\": " + entry.replacingOccurrences(of: "[{ \"hooks\"", with: "[{ \"matcher\": \"\(matcher)\", \"hooks\"")
        }.joined(separator: ",\n")
        return "{\n  \"hooks\": {\n\(lines)\n  }\n}"
    }
    static var settingsSnippet: String { snippet(for: .claude) }

    // MARK: Setting up the hooks in the agent's file

    /// True for a hook entry that runs Whisku for this agent (or Whiskerkey/KuroCat before it).
    static func isWhiskuHook(_ hook: [String: Any], agent: CodingAgent = .claude) -> Bool {
        let flag = agent.hookArguments
        return (hook["command"] as? String ?? "").contains(flag) || (hook["args"] as? [String] ?? []).joined(separator: " ").contains(flag)
    }

    /// The events in `settings` (the agent's hooks file) that don't run Whisku's hook yet, or nil if the
    /// hooks section isn't shaped the way the agent writes it.
    static func missingHookEvents(_ settings: [String: Any], agent: CodingAgent = .claude) -> [String]? {
        guard let hooks = settings["hooks"].map({ $0 as? [String: Any] }) ?? [:] else { return nil }
        var missing: [String] = []
        for event in agent.hookEvents {
            guard let groups = hooks[event].map({ $0 as? [[String: Any]] }) ?? [] else { return nil }
            let ours = groups.contains { ($0["hooks"] as? [[String: Any]] ?? []).contains { isWhiskuHook($0, agent: agent) } }
            if !ours { missing.append(event) }
        }
        return missing
    }

    /// `settings` with Whisku's hook added to each of `events`; everything else is kept.
    static func addingHooks(_ events: [String], to settings: [String: Any], agent: CodingAgent = .claude) -> [String: Any] {
        var settings = settings
        var hooks = settings["hooks"] as? [String: Any] ?? [:]
        let entry: [String: Any] = ["type": "command", "command": agent.hookCommand, "async": true, "timeout": 5]
        for event in events {
            var group: [String: Any] = ["hooks": [entry]]
            if let matcher = agent.matcher(for: event) { group["matcher"] = matcher }
            hooks[event] = (hooks[event] as? [[String: Any]] ?? []) + [group]
        }
        settings["hooks"] = hooks
        return settings
    }

    enum SetupResult: Equatable { case added([String]), alreadySetUp, unreadable }

    /// Adds Whisku's missing hooks to the agent's file (creating it if needed). The old file is kept next to it
    /// as <name>.before-whisku-hooks.
    static func installHooks(agent: CodingAgent = .claude, settingsURL: URL? = nil) -> SetupResult {
        let settingsURL = settingsURL ?? agent.settingsURL
        let fm = FileManager.default
        var settings: [String: Any] = [:]
        if fm.fileExists(atPath: settingsURL.path) {
            guard let data = try? Data(contentsOf: settingsURL),
                  let object = (data.isEmpty ? [:] : try? JSONSerialization.jsonObject(with: data)) as? [String: Any]
            else { return .unreadable }
            settings = object
        }
        guard let missing = missingHookEvents(settings, agent: agent) else { return .unreadable }
        if missing.isEmpty { return .alreadySetUp }
        guard let data = try? JSONSerialization.data(withJSONObject: addingHooks(missing, to: settings, agent: agent),
                                                     options: [.prettyPrinted, .sortedKeys, .withoutEscapingSlashes])
        else { return .unreadable }
        do {
            try fm.createDirectory(at: settingsURL.deletingLastPathComponent(), withIntermediateDirectories: true)
            if fm.fileExists(atPath: settingsURL.path) {
                let backup = settingsURL.deletingLastPathComponent().appendingPathComponent(settingsURL.lastPathComponent + ".before-whisku-hooks")
                if fm.fileExists(atPath: backup.path) { try fm.removeItem(at: backup) }
                try fm.copyItem(at: settingsURL, to: backup)
            }
            try (data + Data("\n".utf8)).write(to: settingsURL, options: .atomic)
            return .added(missing)
        } catch { return .unreadable }
    }

    /// At launch, until it has happened once per agent: if the agent is on this Mac (its folder exists, e.g.
    /// ~/.claude), add Whisku's missing hooks and say so. After that it never runs again, so hooks you remove
    /// on purpose stay removed. Without the agent it looks again at the next launch. nil if it didn't run.
    @discardableResult
    static func setUpHooksOnFirstRun(agent: CodingAgent = .claude, settingsURL: URL? = nil, showNote: Bool = true) -> SetupResult? {
        let settingsURL = settingsURL ?? agent.settingsURL
        let defaults = UserDefaults.standard
        var isFolder: ObjCBool = false
        guard !defaults.bool(forKey: agent.firstRunKey),
              FileManager.default.fileExists(atPath: settingsURL.deletingLastPathComponent().path, isDirectory: &isFolder),
              isFolder.boolValue else { return nil }
        defaults.set(true, forKey: agent.firstRunKey)
        let result = installHooks(agent: agent, settingsURL: settingsURL)
        guard showNote, case .added = result else { return result }
        let alert = NSAlert()
        alert.messageText = Loc.whiskuIsNowConnected(agent.name)
        alert.informativeText = Loc.whiskuAddedItsHooks(agent.settingsPath)
            + "\n\n" + ClaudeAlertMenuActions.afterSetupNote(agent)
        NSApp.activate(ignoringOtherApps: true)
        alert.runModal()
        return result
    }

    /// Hook mode: read the hook input, post it to the running Whisku, exit 0 (never block the agent).
    /// `--claude-hook` (Claude Code) or `--agent-hook codex`.
    static func runFromCommandLine(arguments: [String]) -> Never {
        var agent = CodingAgent.claude
        var flagIndex = arguments.firstIndex(of: "--claude-hook")
        if let i = arguments.firstIndex(of: "--agent-hook"), i + 1 < arguments.count, let named = CodingAgent(rawValue: arguments[i + 1]) {
            agent = named
            flagIndex = i + 1
        }
        var input = Data()
        if isatty(STDIN_FILENO) == 0 {
            input = FileHandle.standardInput.readDataToEndOfFile()
        } else if let i = flagIndex, i + 1 < arguments.count {
            // Manual test from a terminal: `Whisku --claude-hook done` (or `--agent-hook codex done`); also `needs`, `answered`
            let event = ["needs": "PermissionRequest", "answered": "UserPromptSubmit"][arguments[i + 1]] ?? "Stop"
            input = (try? JSONSerialization.data(withJSONObject: ["hook_event_name": event,
                                                                 "cwd": FileManager.default.currentDirectoryPath,
                                                                 "session_id": "manual-test"])) ?? Data()
        }
        let env = ProcessInfo.processInfo.environment
        if DevBuild.isDev { devLogFields(input, agent: agent) }
        if var info = parse(input, agent: agent) {
            if let app = env["__CFBundleIdentifier"] ?? terminalBundleID(env["TERM_PROGRAM"]) { info["app"] = app }
            DistributedNotificationCenter.default().postNotificationName(notificationName, object: nil,
                                                                         userInfo: info, deliverImmediately: true)
            RunLoop.current.run(until: Date().addingTimeInterval(0.05))
        }
        exit(0)
    }

    /// Hook JSON -> ["kind", "project", "session", "tool", "agent"], or nil for events the cat ignores. "kind"
    /// is a ClaudeAlertKind, or toolDoneKind / resumedKind. Claude Code and Codex use the same events; Codex
    /// also has Interrupt (you stopped the turn, for example by declining a request).
    static func parse(_ data: Data, agent: CodingAgent = .claude) -> [String: String]? {
        guard let obj = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any],
              let event = obj["hook_event_name"] as? String else { return nil }
        let kind: String
        switch event {
        case "Stop":
            kind = ClaudeAlertKind.done.rawValue
        case "PermissionRequest":
            // Codex sends this before it decides who approves. With its automatic review ("auto review"),
            // nobody is asked, so there's no bubble.
            if agent == .codex, let transcript = obj["transcript_path"] as? String, !transcript.isEmpty,
               SessionNames.codexReviewer(transcript: transcript) == "auto_review" { return nil }
            kind = ClaudeAlertKind.needsYou.rawValue
        case "PreToolUse":
            // Only Codex's request_permissions (its approval prompt in the ChatGPT app) needs you.
            guard obj["tool_name"] as? String == "request_permissions" else { return nil }
            kind = ClaudeAlertKind.needsYou.rawValue
        case "Notification":
            let type = obj["notification_type"] as? String ?? ""
            let message = (obj["message"] as? String ?? "").lowercased()
            // "Waiting for your input" repeats a finished turn; auth notices aren't requests.
            if type == "idle_prompt" || type == "auth_success" || message.contains("waiting for your input") { return nil }
            kind = ClaudeAlertKind.needsYou.rawValue
        case "PostToolUse", "PostToolUseFailure":
            kind = toolDoneKind
        case "UserPromptSubmit", "SessionEnd", "Interrupt":
            kind = resumedKind
        default:
            return nil
        }
        let cwd = obj["cwd"] as? String ?? ""
        let folder = URL(fileURLWithPath: cwd).lastPathComponent
        var project = folder.isEmpty || folder == "/" ? agent.name : folder
        // Claude Code bubbles show the session's name, else the folder it started in (Codex sessions have no
        // names). Only for events that show a bubble: the others run after every tool call, so stay quick.
        if agent == .claude, ClaudeAlertKind(rawValue: kind) != nil,
           let transcript = obj["transcript_path"] as? String, !transcript.isEmpty {
            project = SessionNames.name(transcript: transcript) ?? SessionNames.startFolder(transcript: transcript) ?? project
        }
        return ["kind": kind,
                "project": project,
                "session": obj["session_id"] as? String ?? "",
                "tool": toolKey(obj, agent: agent),
                "agent": agent.rawValue]
    }

    /// Test copies only: the event's name and its field names (never their values) in
    /// ~/Library/Logs/"<copy> hooks.log" (e.g. Whisku Dev hooks.log), to check what an agent really sends.
    private static func devLogFields(_ data: Data, agent: CodingAgent) {
        guard let obj = (try? JSONSerialization.jsonObject(with: data)) as? [String: Any] else { return }
        var line = "\(Date()) \(agent.rawValue) \(obj["hook_event_name"] as? String ?? "?"): \(obj.keys.sorted().joined(separator: ", "))"
        if let input = obj["tool_input"] as? [String: Any] { line += " | tool_input: \(input.keys.sorted().joined(separator: ", "))" }
        if let tool = obj["tool_name"] as? String { line += " | tool_name=\(tool)" }
        let url = DevBuild.logURL("hooks")
        if !FileManager.default.fileExists(atPath: url.path) { FileManager.default.createFile(atPath: url.path, contents: nil) }
        if let handle = try? FileHandle(forWritingTo: url) {
            handle.seekToEndOfFile()
            handle.write(Data((line + "\n").utf8))
            try? handle.close()
        }
    }

    /// Which tool call an event is about: the tool's name and its text inputs, hashed (64-bit FNV-1a).
    /// PermissionRequest and the PostToolUse that follows an approval carry the same input, so their
    /// keys match, while other tools finishing in the meantime don't. "" when there's no tool. Codex adds the
    /// model's reason for asking ("description") to PermissionRequest only, so it's left out for Codex.
    static func toolKey(_ obj: [String: Any], agent: CodingAgent = .claude) -> String {
        guard let name = obj["tool_name"] as? String, !name.isEmpty else { return "" }
        var text = name
        if let input = obj["tool_input"] as? [String: Any] {
            for key in input.keys.sorted() where !(agent == .codex && key == "description") {
                if let value = input[key] as? String { text += "\n\(key)=\(value)" }
            }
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
    var agent = CodingAgent.claude
    /// ClaudeHook.toolKey of the tool call waiting for approval ("" if unknown).
    var tool = ""
    /// Shown top edge (canvas y). It slides toward its slot when bubbles are added or closed.
    var y: CGFloat = ClaudeAlertCenter.newestBubbleY

    var lifetime: CFTimeInterval { kind == .done ? 45 : 600 }

    var text: String {
        let name = agent.bubblePrefix + SessionNames.shortened(project)
        return kind == .done ? Loc.done2(name) : Loc.needsYou(name)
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
    /// A bubble is still fading in (drawn at full rate so it appears smoothly).
    func isAppearing(now: CFTimeInterval) -> Bool { alerts.contains { now - $0.start < 0.3 } }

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

    /// Codex also sends PermissionRequest when it then approves by itself (an approval kept for the session),
    /// so its "needs you" waits this long and is dropped if that tool call runs meanwhile.
    static let codexHold: CFTimeInterval = 1.5
    private var held: [(info: [String: String], until: CFTimeInterval)] = []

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
            held.removeAll { $0.info["session"] == session && !tool.isEmpty && $0.info["tool"] == tool }
            return
        case ClaudeHook.resumedKind?:
            // You typed a new prompt in that session, or ended it: you've seen its bubbles.
            if !session.isEmpty {
                alerts.removeAll { $0.session == session }
                held.removeAll { $0.info["session"] == session }
            }
            return
        default:
            break
        }
        guard let kind = ClaudeAlertKind(rawValue: info["kind"] ?? "") else { return }
        let agent = CodingAgent(rawValue: info["agent"] ?? "") ?? .claude
        if kind == .needsYou && agent == .codex && info["held"] == nil {
            held.append((info, now + Self.codexHold))   // shown by step(now:) unless its call runs first
            return
        }
        // The session finished: a request still waiting to show is over too.
        if kind == .done && !session.isEmpty { held.removeAll { $0.info["session"] == session } }
        let alert = ClaudeAlert(kind: kind, project: info["project"] ?? "Claude Code", session: session,
                                app: info["app"], start: now, agent: agent, tool: kind == .needsYou ? tool : "")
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
        while let i = held.firstIndex(where: { now >= $0.until }) {
            var info = held.remove(at: i).info
            info["held"] = "1"
            receive(info, now: now)
        }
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
        alerts.map { alert in
            let w = Self.textLine(alert).size.width + 22 + (alert.kind == .needsYou ? 14 : 0)
            let rect = CGRect(x: CatPhysics.seatAnchor.x - w / 2, y: alert.y, width: w, height: 21)
            let age = now - alert.start
            let fadeIn = min(1, CGFloat(age / 0.25))
            let fadeOut = min(1, CGFloat((alert.lifetime - age) / 4))
            return (alert, rect, max(0, min(fadeIn, fadeOut)))
        }
    }

    static let font = NSFont.systemFont(ofSize: 11.5, weight: .semibold)
    private static let needsYouInk = NSColor(calibratedRed: 0.25, green: 0.1, blue: 0.0, alpha: 1)
    private static let doneInk = NSColor(calibratedRed: 0.62, green: 0.95, blue: 0.45, alpha: 1)

    private static func textLine(_ alert: ClaudeAlert) -> CatRenderer.TextLine {
        CatRenderer.TextLine.cached(alert.text, font: font, color: alert.kind == .needsYou ? needsYouInk : doneInk)
    }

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
            let text = Self.textLine(item.alert)
            text.draw(at: CGPoint(x: textX, y: r.minY + (r.height - text.size.height) / 2), in: ctx)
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

}

@objc final class ClaudeAlertMenuActions: NSObject {
    static let shared = ClaudeAlertMenuActions()
    private var center: ClaudeAlertCenter { .shared }

    @objc func toggleEnabled() { center.enabled.toggle() }
    @objc func toggleSound() { center.soundEnabled.toggle() }
    @objc func testDone() { center.receive(["kind": "done", "project": "Whisku", "session": "menu-test-done"]) }
    @objc func testNeeds() { center.receive(["kind": "needsYou", "project": "Whisku", "session": "menu-test-needs"]) }
    @objc func setUpHooks() { setUpHooks(.claude) }
    func setUpHooks(_ agent: CodingAgent) { reportSetup(ClaudeHook.installHooks(agent: agent), agent: agent) }

    /// What to do after the hooks were added: reopen Claude Code, or trust the hook once in Codex.
    static func afterSetupNote(_ agent: CodingAgent) -> String {
        let backup = agent.settingsURL.lastPathComponent + ".before-whisku-hooks"
        switch agent {
        case .claude:
            return Loc.ifAClaudeCode(backup)
        case .codex:
            return Loc.codexRunsANew(backup)
        }
    }

    func reportSetup(_ result: ClaudeHook.SetupResult, agent: CodingAgent = .claude) {
        let alert = NSAlert()
        switch result {
        case .added:
            alert.messageText = Loc.hooksAreSetUp(agent.name)
            alert.informativeText = Loc.theCatTellsYou
                + "\n\n" + Self.afterSetupNote(agent)
        case .alreadySetUp:
            alert.messageText = Loc.hooksAreAlreadySet(agent.name)
            alert.informativeText = Loc.alreadyHasEveryHook(agent.settingsPath)
                + (agent == .codex ? "\n\n" + Self.afterSetupNote(agent) : "")
        case .unreadable:
            alert.messageText = Loc.couldnTChange(agent.settingsPath)
            alert.informativeText = Loc.itIsnTJSON
        }
        NSApp.activate(ignoringOtherApps: true)
        alert.runModal()
    }

    @objc func copySettings() { copySettings(.claude) }

    func copySettings(_ agent: CodingAgent) {
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString(ClaudeHook.snippet(for: agent), forType: .string)
        let alert = NSAlert()
        alert.messageText = Loc.hookSettingsCopied(agent.name)
        alert.informativeText = Loc.mergeItIntoThe(agent.settingsPath)
            + "\n\n" + Self.afterSetupNote(agent)
        NSApp.activate(ignoringOtherApps: true)
        alert.runModal()
    }
}
