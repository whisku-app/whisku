import AppKit

/// Speed measurements; nothing here runs in normal use.
///
/// - `Whisku --bench-render [--frames N] [--paced] [--scale 1|2]` draws fixed scenes offscreen through the cat
///   window's own drawing code (at 2x unless asked), and prints the time per frame. Frames run back to back (the steadiest numbers for
///   comparing versions); `--paced` spaces them 1/60 s apart like the app, where macOS often uses slower cores
///   for such light work, so each frame costs more.
/// - `Whisku --bench-present [--seconds N]` shows a test cat window for a few seconds and prints how much CPU
///   this process and the window server use, and how many frames really reach the screen.
///
/// Both use fixed settings held in memory, so the numbers don't depend on this Mac's choices, and neither one
/// saves anything.
enum RenderBenchmark {
    static let frameDt: CGFloat = 1.0 / 60.0

    /// Fixed settings, read in place of the saved ones (they live in the argument domain, which is never saved).
    static func useFixedSettings() {
        let d = UserDefaults.standard
        let day = DateFormatter()
        day.dateFormat = "yyyy-MM-dd"   // as InputEngine writes it: today's date means it has nothing to save
        var args = d.volatileDomain(forName: UserDefaults.argumentDomain)
        args.merge([
            "Whisku.ShowKeyBadges": true, "Whisku.ShowMouseBadges": true, "Whisku.ShowKeyLegends": true,
            "Whisku.FullClickThrough": false, "Whisku.FullScreenOverlay": false, "Whisku.Scale": 1.0,
            "Whisku.CoatTheme": CatCoatTheme.classicBlack.rawValue,
            "Whisku.KeyboardTheme": KeyboardTheme.classicMilk.rawValue,
            "Whisku.EyeTheme": EyeColorTheme.neonChartreuse.rawValue,
            "Whisku.ClaudeAlerts": true, "Whisku.ClaudeAlertSound": false,
            "Whisku.StatsDay": day.string(from: Date()), "Whisku.TodayKeys": 0,
        ]) { _, fixed in fixed }
        d.setVolatileDomain(args, forName: UserDefaults.argumentDomain)
        L10n.setForRendering(language: "en")
        ClaudeAlertCenter.shared.isCatVisible = { false }   // no sounds
    }

    static func intArgument(_ name: String, default value: Int) -> Int {
        let args = CommandLine.arguments
        guard let i = args.firstIndex(of: name), i + 1 < args.count, let n = Int(args[i + 1]), n > 0 else { return value }
        return n
    }

    // MARK: Scenes

    /// Scripted input for one scene; `now` is the scene's own clock, one frame per step.
    final class Script {
        var input = ScriptedFrameInput(
            now: 1000, activeKeys: [], orderedKeys: [], mouseScreenPos: CGPoint(x: -500, y: -500),
            mouseVelocity: .zero, leftMouseDown: false, rightMouseDown: false,
            lastMouseMoveTime: 0, lastMouseClickTime: 0, lastKeyActivityTime: 0)
        var frame = 0
    }

    struct Scene {
        let name: String
        var warmUpFrames = 120
        var remote = false
        var claudeBubbles = false
        /// Sets this frame's input (and anything else the app would do before stepping).
        let drive: (Script, CatCanvasView) -> Void
    }

    /// Awake, nobody typing: the last input was 5 s ago, so the cat stays awake.
    static func awakeIdle(_ s: Script, _ view: CatCanvasView) {
        s.input.activeKeys = []
        s.input.orderedKeys = []
        s.input.lastKeyActivityTime = s.input.now - 5
    }

    static let typedKeys: [PhysicalKey] = [.t, .h, .e, .space, .q, .u, .i, .c, .k, .space, .b, .r, .o, .w, .n, .space,
                                           .f, .o, .x, .enter]

    static let scenes: [Scene] = [
        Scene(name: "awake, idle", drive: awakeIdle),
        Scene(name: "typing", drive: { s, view in
            // About 400 keys a minute: a new key every 9 frames, held for 6.
            let key = typedKeys[(s.frame / 9) % typedKeys.count]
            let held = s.frame % 9 < 6
            if s.frame % 9 == 0 {
                view.physics.triggerKeyDown(key, at: s.input.now)
                s.input.lastKeyActivityTime = s.input.now
            }
            s.input.activeKeys = held ? [key] : []
            s.input.orderedKeys = held ? [key] : []
        }),
        Scene(name: "Claude bubbles", claudeBubbles: true, drive: { s, view in
            awakeIdle(s, view)
            let alerts = ClaudeAlertCenter.shared
            alerts.step(now: CACurrentMediaTime())
            view.physics.wantsAttention = alerts.needsAttention
            view.physics.bubblesShowing = !alerts.alerts.isEmpty
        }),
        Scene(name: "friend's cat", remote: true, drive: awakeIdle),
        Scene(name: "asleep", warmUpFrames: 360, drive: { s, _ in
            // No input for over 15 minutes: the cat has dozed off.
            s.input.activeKeys = []
            s.input.orderedKeys = []
            s.input.lastKeyActivityTime = 1
            s.input.lastMouseMoveTime = 1
        }),
    ]

    static func makeView(for scene: Scene) -> CatCanvasView {
        let view = CatCanvasView(frame: CGRect(origin: .zero, size: CatPhysics.canvasSize))
        if scene.remote {
            view.isRemote = true
            view.nameLabel = "Mochi · online"
            view.physics.appearance = .init(coat: .siamese, keyboard: .midnightHacker, eye: .siameseBlue)
            view.physics.showsKeyBadges = false
        }
        view.showsClaudeAlerts = scene.claudeBubbles
        return view
    }

    static func showBenchBubbles() {
        let alerts = ClaudeAlertCenter.shared
        alerts.receive(["kind": ClaudeAlertKind.done.rawValue, "project": "whisku-site", "session": "bench-1"])
        alerts.receive(["kind": ClaudeAlertKind.needsYou.rawValue, "project": "x_project", "session": "bench-2"])
    }

    // MARK: --bench-render

    struct Result {
        var drawMs: [Double] = []
        var stepMs: [Double] = []
        var cpuMs: [Double] = []
    }

    static func nanos(_ clock: clockid_t) -> UInt64 { clock_gettime_nsec_np(clock) }

    static func runDrawing() -> Never {
        useFixedSettings()
        let frames = intArgument("--frames", default: 600)
        let paced = CommandLine.arguments.contains("--paced")
        let pixelScale = CGFloat(min(2, intArgument("--scale", default: 2)))
        let w = Int(CatPhysics.canvasSize.width * pixelScale), h = Int(CatPhysics.canvasSize.height * pixelScale)
        // The same pixel format as a window's backing store.
        guard let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: 0,
                                  space: CGColorSpace(name: CGColorSpace.sRGB)!,
                                  bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
        else { print("Could not make a drawing context"); exit(1) }
        ctx.translateBy(x: 0, y: CGFloat(h))
        ctx.scaleBy(x: pixelScale, y: -pixelScale)   // flipped, like the cat view
        let graphics = NSGraphicsContext(cgContext: ctx, flipped: true)
        let winFrame = CGRect(origin: .zero, size: CatPhysics.canvasSize)

        // `--look <file>`: the cat wears this look (for measuring what a look costs).
        if let i = CommandLine.arguments.firstIndex(of: "--look"), i + 1 < CommandLine.arguments.count {
            let (look, problems) = LookCheck.read(path: CommandLine.arguments[i + 1])
            guard let look else { LookCheck.printProblems(problems); exit(1) }
            CatRenderer.activeLook = LookPaint(look)
            print("Wearing the look \"\(look.name)\" (base \(look.base.rawValue))")
        }
        print("Whisku render benchmark: macOS, \(w)x\(h) px (\(Int(pixelScale))x), \(frames) frames per scene, "
              + (paced ? "paced at 60 fps" : "back to back"))
        print(pad("scene", 16) + pad("draw ms median", 16) + pad("p95", 8) + pad("mean", 8) + pad("step ms", 9) + "CPU at 60 fps")
        for scene in scenes {
            let view = makeView(for: scene)
            let script = Script()
            if scene.claudeBubbles { showBenchBubbles() }
            var result = Result()
            var due = nanos(CLOCK_UPTIME_RAW)
            for i in 0..<(scene.warmUpFrames + frames) {
                autoreleasepool {
                    script.frame = i
                    script.input.now += Double(frameDt)
                    let c0 = nanos(CLOCK_THREAD_CPUTIME_ID), t0 = nanos(CLOCK_UPTIME_RAW)
                    scene.drive(script, view)
                    view.physics.step(dt: frameDt, windowFrameInScreen: winFrame, scripted: script.input)
                    let t1 = nanos(CLOCK_UPTIME_RAW)
                    NSGraphicsContext.saveGraphicsState()
                    NSGraphicsContext.current = graphics
                    view.drawContents(in: ctx, showPermissionPill: false)
                    NSGraphicsContext.restoreGraphicsState()
                    let t2 = nanos(CLOCK_UPTIME_RAW), c1 = nanos(CLOCK_THREAD_CPUTIME_ID)
                    if paced {   // wait for the next 1/60 s (not counted: only the work above is timed)
                        due += 1_000_000_000 / 60
                        let now = nanos(CLOCK_UPTIME_RAW)
                        if due > now { usleep(useconds_t((due - now) / 1000)) }
                        else if now - due > 250_000_000 { due = now }   // after a stall, start again from now
                    }
                    if i >= scene.warmUpFrames {
                        result.stepMs.append(Double(t1 - t0) / 1e6)
                        result.drawMs.append(Double(t2 - t1) / 1e6)
                        result.cpuMs.append(Double(c1 - c0) / 1e6)
                    }
                }
            }
            if scene.claudeBubbles { ClaudeAlertCenter.shared.dismissAll() }
            let draw = result.drawMs.sorted()
            let cpuPercent = mean(result.cpuMs) * 60 / 1000 * 100
            print(pad(scene.name, 16) + pad(fmt(percentile(draw, 0.5)), 16) + pad(fmt(percentile(draw, 0.95)), 8)
                  + pad(fmt(mean(draw)), 8) + pad(fmt(mean(result.stepMs)), 9) + String(format: "%.1f%%", cpuPercent))
        }
        print("CPU at 60 fps = this thread's CPU time per frame (moving + drawing) x 60, as a share of one core.")
        print("Sending frames to the screen is extra: see --bench-present.")
        exit(0)
    }

    // MARK: --bench-present

    /// A view that clears itself and draws one dot: what it costs to send a frame when drawing is almost free.
    final class BlankView: NSView {
        var tick = 0
        var draws = 0
        override var isFlipped: Bool { true }
        override var isOpaque: Bool { false }
        override func draw(_ dirtyRect: NSRect) {
            guard let ctx = NSGraphicsContext.current?.cgContext else { return }
            draws += 1
            ctx.clear(bounds)
            ctx.setFillColor(NSColor.black.withAlphaComponent(0.5).cgColor)
            ctx.fill(CGRect(x: 180 + CGFloat(tick % 20), y: 300, width: 2, height: 2))
        }
    }

    /// Draws a cat view through its own `drawContents` and counts the frames that really reach the screen.
    final class CountingCatView: NSView {
        let cat = CatCanvasView(frame: CGRect(origin: .zero, size: CatPhysics.canvasSize))
        var draws = 0
        override var isFlipped: Bool { true }
        override var isOpaque: Bool { false }
        override func draw(_ dirtyRect: NSRect) {
            guard let ctx = NSGraphicsContext.current?.cgContext else { return }
            draws += 1
            cat.frame = bounds
            cat.drawContents(in: ctx, showPermissionPill: false)
        }
    }

    final class Presenter {
        let window = OverlayWindow(positionKey: "Whisku.BenchPos", defaultShiftX: -840)
        let blank = BlankView()
        let catView = CountingCatView()
        let script = Script()
        let seconds: Double
        let phases: [(name: String, draws: Bool, cat: Bool)] = [
            ("timer only, nothing drawn", false, false),
            ("blank frame each tick", true, false),
            ("cat (awake, idle)", true, true),
        ]
        var phase = -1
        var phaseStart: CFTimeInterval = 0
        var measuring = false
        var cpuAtStart: Double = 0
        var serverAtStart: Double?
        var drawsAtStart = 0
        var ticks = 0
        var lastTick: CFTimeInterval = 0

        init(seconds: Double) { self.seconds = seconds }

        static func processCPUSeconds() -> Double {
            var usage = rusage()
            getrusage(RUSAGE_SELF, &usage)
            func s(_ t: timeval) -> Double { Double(t.tv_sec) + Double(t.tv_usec) / 1e6 }
            return s(usage.ru_utime) + s(usage.ru_stime)
        }

        /// The window server's CPU time so far, from `ps` (its TIME column, to 1/100 s). It includes its work for
        /// every app on screen, so only the difference between phases says much.
        static func windowServerCPUSeconds() -> Double? {
            let ps = Process()
            ps.executableURL = URL(fileURLWithPath: "/bin/ps")
            ps.arguments = ["-axo", "time=,comm="]
            let pipe = Pipe()
            ps.standardOutput = pipe
            guard (try? ps.run()) != nil else { return nil }
            let out = String(decoding: pipe.fileHandleForReading.readDataToEndOfFile(), as: UTF8.self)
            ps.waitUntilExit()
            guard let line = out.split(separator: "\n").first(where: { $0.hasSuffix("/WindowServer") }),
                  let time = line.split(separator: " ").first else { return nil }
            // [[days-]hours:]minutes:seconds.hundredths
            return time.split(separator: "-").last!.split(separator: ":").reversed().enumerated()
                .reduce(0.0) { $0 + (Double($1.element) ?? 0) * pow(60, Double($1.offset)) }
        }

        func start() {
            window.orderFrontRegardless()
            print("Whisku frame-sending benchmark: macOS, a \(Int(window.frame.width))x\(Int(window.frame.height)) pt window (\(Int(window.backingScaleFactor))x), timer at 60 Hz, \(Int(seconds)) s per phase")
            print("CPU of this process, plus the window server's (all apps on screen, so compare phases).")
            nextPhase()
            let timer = Timer(timeInterval: 1.0 / 60.0, repeats: true) { [weak self] _ in self?.tick() }
            RunLoop.main.add(timer, forMode: .common)
        }

        var draws: Int { blank.draws + catView.draws }

        func nextPhase() {
            phase += 1
            guard phase < phases.count else { exit(0) }
            let p = phases[phase]
            window.contentView = p.cat ? catView : blank
            phaseStart = CACurrentMediaTime()
            measuring = false
        }

        func tick() {
            let now = CACurrentMediaTime()
            let dt = lastTick == 0 ? RenderBenchmark.frameDt : CGFloat(now - lastTick)
            lastTick = now
            ticks += 1
            let p = phases[phase]
            if p.cat {
                script.input.now = now
                RenderBenchmark.awakeIdle(script, catView.cat)
                catView.cat.physics.step(dt: dt, windowFrameInScreen: window.frame, scripted: script.input)
                catView.needsDisplay = true
            } else if p.draws {
                blank.tick += 1
                blank.needsDisplay = true
            }
            let elapsed = now - phaseStart
            if !measuring && elapsed >= 1 {   // one second to settle, then measure
                measuring = true
                serverAtStart = Self.windowServerCPUSeconds()   // first: running ps takes a moment
                cpuAtStart = Self.processCPUSeconds()
                drawsAtStart = draws
                ticks = 0
                phaseStart = now
            } else if measuring && elapsed >= seconds {
                let cpu = Self.processCPUSeconds() - cpuAtStart
                let frames = draws - drawsAtStart
                var text = String(format: "%@: %.1f%% of one core", p.name as NSString, cpu / elapsed * 100)
                if frames > 0 {
                    text += String(format: ", %.2f ms per frame, %.0f fps (%d frames drawn, %d ticks)",
                                   cpu * 1000 / Double(frames), Double(frames) / elapsed, frames, ticks)
                }
                if let start = serverAtStart, let end = Self.windowServerCPUSeconds() {
                    text += String(format: "; window server %.1f%%", (end - start) / elapsed * 100)
                }
                print(text)
                nextPhase()
            }
        }
    }

    static func runSending() -> Never {
        useFixedSettings()
        let seconds = Double(intArgument("--seconds", default: 10))
        let app = NSApplication.shared
        app.setActivationPolicy(.accessory)
        let presenter = Presenter(seconds: seconds)
        DispatchQueue.main.async { presenter.start() }
        app.run()
        exit(0)
    }

    // MARK: Helpers

    static func mean(_ v: [Double]) -> Double { v.isEmpty ? 0 : v.reduce(0, +) / Double(v.count) }
    static func percentile(_ sorted: [Double], _ p: Double) -> Double {
        sorted.isEmpty ? 0 : sorted[min(sorted.count - 1, Int(Double(sorted.count - 1) * p + 0.5))]
    }
    static func fmt(_ v: Double) -> String { String(format: "%.2f", v) }
    static func pad(_ s: String, _ n: Int) -> String { s.count >= n ? s + " " : s + String(repeating: " ", count: n - s.count) }
}
