import AppKit

/// Speed measurements; nothing here runs in normal use.
///
/// - `Whisku --bench-render [--frames N]` draws fixed scenes offscreen through the cat window's own drawing
///   code, at 2x, and prints the time per frame.
/// - `Whisku --bench-present [--seconds N]` shows a test cat window for a few seconds and prints how much CPU
///   this process uses to send frames to the screen (the window server's own work isn't included).
///
/// Both use fixed settings held in memory, so the numbers don't depend on this Mac's choices, and neither one
/// saves anything.
enum RenderBenchmark {
    static let pixelScale: CGFloat = 2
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

        print("Whisku render benchmark: macOS, \(w)x\(h) px (\(Int(pixelScale))x), \(frames) frames per scene")
        print(pad("scene", 16) + pad("draw ms median", 16) + pad("p95", 8) + pad("mean", 8) + pad("step ms", 9) + "CPU at 60 fps")
        for scene in scenes {
            let view = makeView(for: scene)
            let script = Script()
            if scene.claudeBubbles { showBenchBubbles() }
            var result = Result()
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
        override var isFlipped: Bool { true }
        override var isOpaque: Bool { false }
        override func draw(_ dirtyRect: NSRect) {
            guard let ctx = NSGraphicsContext.current?.cgContext else { return }
            ctx.clear(bounds)
            ctx.setFillColor(NSColor.black.withAlphaComponent(0.5).cgColor)
            ctx.fill(CGRect(x: 180 + CGFloat(tick % 20), y: 300, width: 2, height: 2))
        }
    }

    final class Presenter {
        let window = OverlayWindow(positionKey: "Whisku.BenchPos", defaultShiftX: -840)
        let blank = BlankView()
        let script = Script()
        let seconds: Double
        var phases: [(name: String, draws: Bool, cat: Bool)] = [
            ("timer only, nothing drawn", false, false),
            ("blank frame each tick", true, false),
            ("cat (awake, idle)", true, true),
        ]
        var phase = -1
        var phaseStart: CFTimeInterval = 0
        var measuring = false
        var cpuAtStart: Double = 0
        var framesDrawn = 0
        var lastTick: CFTimeInterval = 0

        init(seconds: Double) { self.seconds = seconds }

        static func processCPUSeconds() -> Double {
            var usage = rusage()
            getrusage(RUSAGE_SELF, &usage)
            func s(_ t: timeval) -> Double { Double(t.tv_sec) + Double(t.tv_usec) / 1e6 }
            return s(usage.ru_utime) + s(usage.ru_stime)
        }

        func start() {
            window.orderFrontRegardless()
            print("Whisku frame-sending benchmark: macOS, a \(Int(window.frame.width))x\(Int(window.frame.height)) pt window, 60 fps, \(Int(seconds)) s per phase")
            print("(Only this process: the window server's work to put frames on screen isn't counted.)")
            nextPhase()
            let timer = Timer(timeInterval: 1.0 / 60.0, repeats: true) { [weak self] _ in self?.tick() }
            RunLoop.main.add(timer, forMode: .common)
        }

        func nextPhase() {
            phase += 1
            guard phase < phases.count else { exit(0) }
            let p = phases[phase]
            window.contentView = p.cat ? window.catView : blank
            phaseStart = CACurrentMediaTime()
            measuring = false
        }

        func tick() {
            let now = CACurrentMediaTime()
            let dt = lastTick == 0 ? RenderBenchmark.frameDt : CGFloat(now - lastTick)
            lastTick = now
            let p = phases[phase]
            if p.cat {
                script.input.now = now
                RenderBenchmark.awakeIdle(script, window.catView)
                window.catView.physics.step(dt: dt, windowFrameInScreen: window.frame, scripted: script.input)
                window.catView.needsDisplay = true
            } else if p.draws {
                blank.tick += 1
                blank.needsDisplay = true
            }
            if p.draws { framesDrawn += 1 }
            let elapsed = now - phaseStart
            if !measuring && elapsed >= 1 {   // one second to settle, then measure
                measuring = true
                cpuAtStart = Self.processCPUSeconds()
                framesDrawn = 0
                phaseStart = now
            } else if measuring && elapsed >= seconds {
                let cpu = Self.processCPUSeconds() - cpuAtStart
                let perFrame = framesDrawn > 0 ? String(format: ", %.2f ms per frame", cpu * 1000 / Double(framesDrawn)) : ""
                print(String(format: "%@: %.1f%% of one core%@ (%d frames)", p.name as NSString, cpu / elapsed * 100, perFrame, framesDrawn))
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
