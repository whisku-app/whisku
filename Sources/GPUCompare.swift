import Foundation
import AppKit
import Metal

/// The same "random" numbers on every run (SplitMix64), so a check can be repeated.
struct SeededRandom: RandomNumberGenerator {
    private var state: UInt64
    init(seed: UInt64) { state = seed }
    mutating func next() -> UInt64 {
        state &+= 0x9E3779B97F4A7C15
        var z = state
        z = (z ^ (z >> 30)) &* 0xBF58476D1CE4E5B9
        z = (z ^ (z >> 27)) &* 0x94D049BB133111EB
        return z ^ (z >> 31)
    }
}

/// `Whisku --gpu-compare [--look <file>] [--out <folder>] [--frames N] [--scenes "a|b"]`: draws the bench scenes
/// with Core Graphics and with the GPU, frame by frame, times both, and saves one frame of each scene both ways plus
/// their differences (PNG). For checking the GPU drawing; saves nothing else.
enum GPUCompare {
    /// The preview's poses, and grooming (the raised paw, the tongue, and the head bent further than anywhere else).
    private static let poses: [LookPreview.Pose] = LookPreview.poses + [
        ("Licking its paw", { p in rest(p); p.setGroomingPicture(paw, at: paw.time(0.5, into: isLick)!) }),
        ("Washing its ear", { p in rest(p); p.setGroomingPicture(face, at: face.time(0.9, into: { $0 == .reachEar })!) }),
        ("Wiping over its eye", { p in rest(p); p.setGroomingPicture(face, at: face.time(0.5, into: { $0 == .wipe })!) }),
        ("Licking its chest", { p in rest(p); p.setGroomingPicture(chest, at: chest.time(0.3, into: isLick)!) }),
    ]
    private static let paw = plan(.lickRightPaw), face = plan(.washLeft), chest = plan(.lickChest)
    private static func plan(_ move: GroomingPlan.Move) -> GroomingPlan {
        var dice = SeededRandom(seed: 1)
        return .random(move, using: &dice)
    }
    private static func isLick(_ action: GroomingPlan.Action) -> Bool { if case .lick = action { return true } else { return false } }
    private static func rest(_ p: CatPhysics) {
        p.leftPaw.x.value = CatPhysics.leftPawRest.x; p.leftPaw.y.value = CatPhysics.leftPawRest.y
        p.rightPaw.x.value = CatPhysics.rightPawRest.x; p.rightPaw.y.value = CatPhysics.rightPawRest.y
    }

    /// `--gpu-check <look|none>…`: every look-preview pose drawn both ways; fails if a GPU frame is blank, or if more
    /// than 1.5% of its pixels differ from Core Graphics by over 32 of 255 (edge smoothing and head lines that behave
    /// like paint on the head differ a little; a missing or misplaced part differs a lot).
    static func runCheck() -> Never {
        RenderBenchmark.useFixedSettings()
        let args = CommandLine.arguments
        guard let i = args.firstIndex(of: "--gpu-check"), i + 1 < args.count else { print("usage: --gpu-check <look|none>…"); exit(2) }
        guard let canvas = GPUCanvas() else { print("SKIP: no Metal here"); exit(0) }
        let scale: CGFloat = 2
        let w = Int(CatPhysics.canvasSize.width * scale), h = Int(CatPhysics.canvasSize.height * scale)
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        let info = CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue
        guard let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: space, bitmapInfo: info)
        else { exit(1) }
        ctx.translateBy(x: 0, y: CGFloat(h)); ctx.scaleBy(x: scale, y: -scale)
        let graphics = NSGraphicsContext(cgContext: ctx, flipped: true)
        let td = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false)
        td.usage = [.renderTarget, .shaderRead]; td.storageMode = .shared
        let target = canvas.gpu.device.makeTexture(descriptor: td)!
        var failures = 0, frames = 0, worst = 0.0
        /// One pose drawn both ways: (Core Graphics bytes, GPU bytes), both w × h BGRA, rows top first.
        func drawBoth(_ physics: CatPhysics) -> ([UInt8], [UInt8]) {
            ctx.clear(CGRect(x: 0, y: 0, width: 360, height: 320))
            NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = graphics
            CatRenderer.draw(in: ctx, physics: physics, showPermissionPill: false)
            NSGraphicsContext.restoreGraphicsState()
            let cb = canvas.gpu.queue.makeCommandBuffer()!
            canvas.begin(into: target, scale: scale, commandBuffer: cb)
            NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = nil
            CatRenderer.draw(in: canvas, physics: physics, showPermissionPill: false)
            NSGraphicsContext.restoreGraphicsState()
            canvas.end(); cb.commit(); cb.waitUntilCompleted()
            var gpuBytes = [UInt8](repeating: 0, count: w * h * 4)
            target.getBytes(&gpuBytes, bytesPerRow: w * 4, from: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0)
            var cgBytes = [UInt8](repeating: 0, count: w * h * 4)
            let cg = ctx.data!.bindMemory(to: UInt8.self, capacity: ctx.bytesPerRow * h)
            for y in 0..<h { for x in 0..<(w * 4) { cgBytes[y * w * 4 + x] = cg[y * ctx.bytesPerRow + x] } }
            return (cgBytes, gpuBytes)
        }
        func differs(_ a: [UInt8], _ b: [UInt8], _ p: Int, by limit: Int) -> Bool {
            for k in 0..<4 where abs(Int(a[p + k]) - Int(b[p + k])) > limit { return true }
            return false
        }

        // 1. Each body part on its own: where its paint shows (a frame with the look against one without) must be the
        // same place on the GPU as in Core Graphics, so even a small part that's missing or misplaced fails.
        let red = LookColor(r: 0xD0, g: 0x30, b: 0x30, a: 255)
        func blob(_ u0: Double, _ v0: Double, _ u1: Double, _ v1: Double) -> [LookPoint] {
            [LookPoint(u: u0, v: v0), LookPoint(u: u1, v: v0), LookPoint(u: u1, v: v1), LookPoint(u: u0, v: v1)]
        }
        var partLooks: [(String, Look)] = []
        for part in LookPart.allCases where part.shownToday {
            let pts = part == .head ? blob(15, 20, 85, 75) : part.kind == .bending ? blob(5, -10, 95, 110) : blob(10, 10, 90, 70)
            partLooks.append((part.rawValue, Look(name: part.rawValue, base: .black, colors: [:],
                                                  parts: [part: [LookShape(paint: .fill, color: red, points: pts, holes: [], smooth: false)]])))
        }
        // Head lines just past the map's edges: Core Graphics draws nothing there, so the GPU mustn't either (they once
        // drew big blobs).
        func line(_ pts: [(Double, Double)], _ width: Double) -> LookShape {
            LookShape(paint: .stroke(width: width), color: red, points: pts.map { LookPoint(u: $0.0, v: $0.1) }, holes: [], smooth: false)
        }
        partLooks.append(("head lines past the map", Look(name: "edges", base: .black, colors: [:], parts: [.head: [
            line([(10, -3), (90, -3)], 3), line([(10, 103), (90, 103)], 3), line([(-3, 10), (-3, 90)], 3), line([(103, 10), (103, 90)], 3),
            line([(20, -50), (80, -48)], 12)]])))
        // The tucked hind paws show the belly's paint: a band low on the belly, mostly over the paws.
        partLooks.append(("tucked paws", Look(name: "paws", base: .black, colors: [:],
                                              parts: [.belly: [LookShape(paint: .fill, color: red, points: blob(14, 86, 86, 106), holes: [], smooth: false)]])))
        var worstPart = 0.0
        var mostShown: [String: Int] = [:]   // the most paint pixels each part shows in any pose (Core Graphics)
        for pose in poses {
            CatRenderer.activeLook = nil
            CatRenderer.pictureThemes = (keyboard: .classicMilk, eye: CatCoatTheme.classicBlack.defaultEye)
            let physics0 = CatPhysics(); pose.set(physics0)
            let (cg0, gpu0) = drawBoth(physics0)
            for (name, look) in partLooks {
                CatRenderer.activeLook = LookPaint(look)
                let physics = CatPhysics(); pose.set(physics)
                let (cg1, gpu1) = drawBoth(physics)
                var a = 0, b = 0, x = 0
                for p in stride(from: 0, to: w * h * 4, by: 4) {
                    let inCG = differs(cg0, cg1, p, by: 24), inGPU = differs(gpu0, gpu1, p, by: 24)
                    if inCG { a += 1 }; if inGPU { b += 1 }; if inCG != inGPU { x += 1 }
                }
                frames += 1
                mostShown[name] = max(mostShown[name] ?? 0, a)
                // Shown in this pose (at least 40 pixels of paint in Core Graphics): at most 30% may differ in place
                // (edges); not shown: the GPU mustn't paint anything either.
                let share = a >= 40 ? Double(x) / Double(a) : 0
                worstPart = max(worstPart, share)
                // Barely shown (10–39 pixels, like the hind legs mostly behind the body): the GPU must show at least a
                // third as much, so a part that's dropped still fails.
                let small = a >= 10 && a < 40 && b * 3 < a
                if (a >= 40 && share > 0.3) || (a < 40 && b >= 40) || small {
                    failures += 1
                    print(String(format: "FAIL: %@ paint, %@: Core Graphics %d pixels, GPU %d, %.0f%% in different places",
                                 name as NSString, pose.name as NSString, a, b, share * 100))
                }
            }
        }
        print(String(format: "  parts: %d looks × %d poses, at most %.0f%% of a part's paint in different places", partLooks.count,
                     poses.count, worstPart * 100))
        // Parts no preview pose shows (under 10 pixels everywhere) can't be checked here; nobody sees them today either.
        let unseen = partLooks.map(\.0).filter { ($0 != "head lines past the map") && (mostShown[$0] ?? 0) < 10 }
        if !unseen.isEmpty { print("  not shown by any preview pose (so not checked): " + unseen.joined(separator: ", ")) }

        // 2. Whole looks: the frames must match apart from edge smoothing and head lines.
        for path in args[(i + 1)...] {
            var paint: LookPaint?
            if path != "none" {
                let (look, problems) = LookCheck.read(path: path)
                guard let look else { LookCheck.printProblems(problems); failures += 1; continue }
                paint = LookPaint(look)
            }
            CatRenderer.activeLook = paint
            CatRenderer.pictureThemes = paint.map { (keyboard: .classicMilk, eye: $0.baseCoat.defaultEye) }
            for pose in poses {
                let physics = CatPhysics()
                pose.set(physics)
                ctx.clear(CGRect(x: 0, y: 0, width: 360, height: 320))
                NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = graphics
                CatRenderer.draw(in: ctx, physics: physics, showPermissionPill: false)
                NSGraphicsContext.restoreGraphicsState()
                let cb = canvas.gpu.queue.makeCommandBuffer()!
                canvas.begin(into: target, scale: scale, commandBuffer: cb)
                NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = nil
                CatRenderer.draw(in: canvas, physics: physics, showPermissionPill: false)
                NSGraphicsContext.restoreGraphicsState()
                canvas.end(); cb.commit(); cb.waitUntilCompleted()
                var gpuBytes = [UInt8](repeating: 0, count: w * h * 4)
                target.getBytes(&gpuBytes, bytesPerRow: w * 4, from: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0)
                let cg = ctx.data!.bindMemory(to: UInt8.self, capacity: ctx.bytesPerRow * h)
                var over32 = 0, painted = 0
                for y in 0..<h { for x in 0..<w {
                    let g = (y * w + x) * 4, c = y * ctx.bytesPerRow + x * 4
                    if gpuBytes[g + 3] > 0 { painted += 1 }
                    var m = 0
                    for k in 0..<4 { m = max(m, abs(Int(gpuBytes[g + k]) - Int(cg[c + k]))) }
                    if m > 32 { over32 += 1 }
                } }
                frames += 1
                let share = Double(over32) / Double(w * h) * 100
                worst = max(worst, share)
                if painted < w * h / 50 || share > 1.5 {
                    failures += 1
                    print(String(format: "FAIL: %@, %@: %.2f%% of pixels differ by over 32%@", ((path as NSString).lastPathComponent) as NSString,
                                 pose.name as NSString, share, painted < w * h / 50 ? " (GPU frame almost blank)" : ""))
                }
            }
        }
        print(failures == 0 ? String(format: "PASS: %d frames, the GPU matches Core Graphics (at most %.2f%% of pixels differ by over 32)", frames, worst)
                            : "\(failures) FAILED of \(frames) frames")
        exit(failures == 0 ? 0 : 1)
    }

    /// `--gpu-poses <look> <folder>`: the look-preview poses drawn both ways (720×640 each), with their differences.
    static func runPoses() -> Never {
        RenderBenchmark.useFixedSettings()
        let args = CommandLine.arguments
        guard let i = args.firstIndex(of: "--gpu-poses"), i + 2 < args.count else { print("usage: --gpu-poses <look|none> <folder>"); exit(2) }
        let out = URL(fileURLWithPath: args[i + 2], isDirectory: true)
        try? FileManager.default.createDirectory(at: out, withIntermediateDirectories: true)
        var paint: LookPaint?
        if args[i + 1] != "none" {
            let (look, problems) = LookCheck.read(path: args[i + 1])
            guard let look else { LookCheck.printProblems(problems); exit(1) }
            paint = LookPaint(look)
        }
        let scale: CGFloat = 2
        let w = Int(CatPhysics.canvasSize.width * scale), h = Int(CatPhysics.canvasSize.height * scale)
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        let info = CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue
        guard let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: space, bitmapInfo: info),
              let canvas = GPUCanvas() else { print("No Metal"); exit(1) }
        ctx.translateBy(x: 0, y: CGFloat(h)); ctx.scaleBy(x: scale, y: -scale)
        let graphics = NSGraphicsContext(cgContext: ctx, flipped: true)
        let td = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false)
        td.usage = [.renderTarget, .shaderRead]; td.storageMode = .shared
        let target = canvas.gpu.device.makeTexture(descriptor: td)!
        if let paint {
            CatRenderer.activeLook = paint
            CatRenderer.pictureThemes = (keyboard: .classicMilk, eye: paint.baseCoat.defaultEye)
        }
        for (n, pose) in poses.enumerated() {
            let physics = CatPhysics()
            pose.set(physics)
            ctx.clear(CGRect(x: 0, y: 0, width: 360, height: 320))
            NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = graphics
            CatRenderer.draw(in: ctx, physics: physics, showPermissionPill: false)
            NSGraphicsContext.restoreGraphicsState()
            let cb = canvas.gpu.queue.makeCommandBuffer()!
            canvas.begin(into: target, scale: scale, commandBuffer: cb)
            NSGraphicsContext.saveGraphicsState(); NSGraphicsContext.current = nil
            CatRenderer.draw(in: canvas, physics: physics, showPermissionPill: false)
            NSGraphicsContext.restoreGraphicsState()
            canvas.end(); cb.commit(); cb.waitUntilCompleted()
            let name = "\(n)-" + pose.name.lowercased().replacingOccurrences(of: " ", with: "-")
                .replacingOccurrences(of: ",", with: "").replacingOccurrences(of: "(", with: "").replacingOccurrences(of: ")", with: "")
            print("\(name): differing pixels (>8 / >32) " + save(cg: ctx, gpu: target, to: out, name: name))
        }
        exit(0)
    }

    /// `--gpu-window [--seconds N] [--fps F] [--scene name]`: a real cat window (Core Graphics, or the GPU with
    /// WHISKU_GPU=1) driven by a bench scene, then this process's CPU, the window server's, and frames shown.
    /// `Whisku --gpu-fallback-selftest <look>` with WHISKU_GPU=1 and WHISKU_GPU_FAIL set (startup | texture | command |
    /// drawable | none): a real cat window wearing the look, animated for 3 seconds while the failure is simulated. The
    /// GPU must be given up only where it keeps failing, Core Graphics must keep drawing after that, the look must get
    /// its CPU pictures back, and no pictures may be made on the main thread (that froze the cat before 1.6.0).
    static func runFallbackSelfTest() -> Never {
        RenderBenchmark.useFixedSettings()
        let args = CommandLine.arguments
        guard let i = args.firstIndex(of: "--gpu-fallback-selftest"), i + 1 < args.count, let look = LookCheck.read(path: args[i + 1]).look
        else { print("usage: --gpu-fallback-selftest <look>  (with WHISKU_GPU=1 and WHISKU_GPU_FAIL=startup|texture|command|drawable|none)"); exit(2) }
        let mode = GPUCanvas.simulatedFailure.isEmpty ? "none" : GPUCanvas.simulatedFailure
        let app = NSApplication.shared
        app.setActivationPolicy(.accessory)
        let window = OverlayWindow(positionKey: "Whisku.GPUFallbackTestPos", defaultShiftX: -840)
        let view = window.catView
        let other = CatCanvasView(frame: NSRect(x: 0, y: 0, width: 100, height: 100))   // a second cat (a friend's), never shown
        let script = RenderBenchmark.Script()
        guard let scene = RenderBenchmark.scenes.first(where: { $0.name == "typing" }) ?? RenderBenchmark.scenes.first else { exit(2) }
        // As the app: the look is got ready off the main thread, and again for Core Graphics if the window gives up the GPU.
        func wear() { LookLoader.shared.prepare(look) { CatRenderer.activeLook = $0 } }
        NotificationCenter.default.addObserver(forName: CatCanvasView.gpuStoppedNotification, object: nil, queue: .main) { _ in wear() }
        wear()
        // Freezes: the main run loop's longest busy turn after the first second (the window settling in). Only a backstop:
        // on a busy or slow machine a turn also holds time that isn't ours (up to 155 ms seen on GitHub's Mac).
        var busyStart: CFAbsoluteTime = 0, longest = 0.0, watching = false, longestAt = 0.0, testStart: CFAbsoluteTime = 0
        let observer = CFRunLoopObserverCreateWithHandler(nil, CFRunLoopActivity.afterWaiting.rawValue | CFRunLoopActivity.beforeWaiting.rawValue,
                                                          true, 0) { _, activity in
            let now = CFAbsoluteTimeGetCurrent()
            if activity == .afterWaiting { busyStart = now }
            else if busyStart > 0 {
                let ms = (now - busyStart) * 1000
                if watching && ms > longest { longest = ms; longestAt = busyStart - testStart }
                busyStart = 0
            }
        }
        CFRunLoopAddObserver(CFRunLoopGetMain(), observer, .commonModes)
        var last: CFTimeInterval = 0, start: CFTimeInterval = 0, cgAtStop: Int?
        DispatchQueue.main.async {
            window.orderFrontRegardless()
            start = CACurrentMediaTime()
            testStart = CFAbsoluteTimeGetCurrent()
            var stoppedAt = -1.0
            let timer = Timer(timeInterval: 1.0 / 60, repeats: true) { _ in
                let now = CACurrentMediaTime()
                let dt = last == 0 ? CGFloat(1.0 / 60) : CGFloat(now - last)
                last = now
                script.frame += 1
                script.input.now = now
                scene.drive(script, view)
                view.physics.step(dt: dt, windowFrameInScreen: window.frame, scripted: script.input)
                view.needsDisplay = true
                if view.gpuStopped && cgAtStop == nil { cgAtStop = view.cgFramesDrawn; stoppedAt = now - start }
                if now - start >= 1 { watching = true }
                guard now - start >= 3 else { return }
                var failures = 0
                func expect(_ ok: Bool, _ what: String) { print((ok ? "PASS  " : "FAIL  ") + what); if !ok { failures += 1 } }
                let paint = CatRenderer.activeLook
                let cgAfter = view.cgFramesDrawn - (cgAtStop ?? view.cgFramesDrawn)
                // "Keeps drawing" means at least 10 frames a second: a slow machine (GitHub's Mac, a virtual machine,
                // ticks about 24 a second) passes, a window that froze doesn't.
                let cgAfterNeeded = Int(10 * (now - start - max(stoppedAt, 0)))
                // Frames handed to the screen. GitHub's Mac (a virtual machine) gives every one back without a presented
                // time, so there "shown" can't be told apart from "dropped"; anywhere else most must be shown.
                let sent = view.gpuFramesShown + view.gpuFramesNotShown
                let untimed = view.gpuFramesShown == 0 && sent > 0 && ProcessInfo.processInfo.environment["GITHUB_ACTIONS"] == "true"
                let mostShown = untimed || view.gpuFramesShown * 2 >= sent
                switch mode {
                case "startup":
                    expect(view.gpuCanvas == nil && view.cgFramesDrawn >= cgAfterNeeded, "no GPU at all: Core Graphics draws (\(view.cgFramesDrawn) frames)")
                    expect(LookPaint.fallbackPictures && paint?.cpuPictures != nil, "no GPU at all: paint comes from CPU pictures")
                case "texture", "command":
                    expect(view.gpuStopped, "\(mode) failures: the window gives up the GPU")
                    expect(other.gpuStopped, "\(mode) failures: every other cat window gives it up too")
                    expect(CatCanvasView(frame: NSRect(x: 0, y: 0, width: 100, height: 100)).gpuCanvas == nil,
                           "\(mode) failures: a cat window made afterwards (a friend joining) starts without the GPU")
                    expect(LookPaint.builtin(for: .shorthair)?.cpuPictures != nil && LookPaint.builtin(for: .orangeWhite)?.cpuPictures != nil,
                           "\(mode) failures: the built-in Shorthair and Orange & white get CPU pictures (their patterns)")
                    expect(cgAfter >= cgAfterNeeded, "\(mode) failures: Core Graphics keeps drawing after that (\(cgAfter) frames)")
                    expect(LookPaint.fallbackPictures && paint?.cpuPictures != nil, "\(mode) failures: the look keeps its paint (CPU pictures)")
                case "drawable":
                    expect(!view.gpuStopped && sent >= 15 && mostShown,
                           "missing drawables now and then: the GPU is kept (\(sent) frames sent, \(view.gpuFramesShown) shown)")
                default:
                    expect(!view.gpuStopped && sent >= 30 && mostShown, "no failures: the GPU draws (\(sent) frames sent, \(view.gpuFramesShown) shown)")
                }
                if untimed { print("NOTE  GitHub's Mac gives frames back without a presented time: \"shown\" isn't checked there") }
                expect(LookPaint.picturesMadeOnMainThread == 0,
                       "pictures are made off the main thread (\(LookPaint.picturesMadeOnMainThread) made on it)")
                expect(longest < 250, String(format: "the main thread never freezes (longest %.0f ms, at %.2f s; GPU given up at %.2f s)",
                                             longest, longestAt, stoppedAt))
                print(String(format: "      GPU ticks %d: shown %d, not shown %d, no drawable %d, longest wait for a drawable %.0f ms",
                             view.gpuTicks, view.gpuFramesShown, view.gpuFramesNotShown, view.drawablesMissing, view.drawableWaitLongestMs))
                print(failures == 0 ? "ALL PASS (\(mode))" : "\(failures) FAILED (\(mode))")
                exit(failures == 0 ? 0 : 1)
            }
            RunLoop.main.add(timer, forMode: .common)
        }
        app.run()
        exit(0)
    }

    static func runWindow() -> Never {
        RenderBenchmark.useFixedSettings()
        let args = CommandLine.arguments
        func arg(_ name: String) -> String? {
            guard let i = args.firstIndex(of: name), i + 1 < args.count else { return nil }
            return args[i + 1]
        }
        let seconds = Double(arg("--seconds") ?? "") ?? 10, fps = Double(arg("--fps") ?? "") ?? 60
        let sceneName = arg("--scene") ?? "awake, idle"
        guard let scene = RenderBenchmark.scenes.first(where: { $0.name == sceneName }) else { print("no scene \(sceneName)"); exit(2) }
        if let path = arg("--look"), let look = LookCheck.read(path: path).look { CatRenderer.activeLook = LookPaint(look) }
        let app = NSApplication.shared
        app.setActivationPolicy(.accessory)
        CatCanvasView.recordFrames = true
        let window = OverlayWindow(positionKey: "Whisku.GPUBenchPos", defaultShiftX: -840)
        let view = window.catView
        let script = RenderBenchmark.Script()
        let gpu = view.gpuCanvas != nil
        var start: CFTimeInterval = 0, measuring = false, cpu0 = 0.0, server0: Double? = nil, ticks = 0, shown0 = 0, last: CFTimeInterval = 0
        DispatchQueue.main.async {
            window.orderFrontRegardless()
            start = CACurrentMediaTime()
            let timer = Timer(timeInterval: 1 / fps, repeats: true) { _ in
                let now = CACurrentMediaTime()
                let dt = last == 0 ? CGFloat(1 / fps) : CGFloat(now - last)
                last = now
                script.frame += 1
                script.input.now = now
                scene.drive(script, view)
                view.physics.step(dt: dt, windowFrameInScreen: window.frame, scripted: script.input)
                view.needsDisplay = true
                ticks += 1
                let elapsed = now - start
                if !measuring && elapsed >= 2 {
                    measuring = true
                    server0 = RenderBenchmark.Presenter.windowServerCPUSeconds()
                    cpu0 = RenderBenchmark.Presenter.processCPUSeconds()
                    ticks = 0; shown0 = view.gpuFramesShown; start = now
                    view.clearFrameRecord()
                } else if measuring && elapsed >= seconds {
                    let cpu = RenderBenchmark.Presenter.processCPUSeconds() - cpu0
                    var text = String(format: "%@, %@ at %.0f fps: process %.1f%% of one core (%.3f ms a tick, %.1f ticks a second)",
                                      gpu ? "GPU" : "Core Graphics", sceneName as NSString, fps, cpu / elapsed * 100, cpu * 1000 / Double(max(ticks, 1)),
                                      Double(ticks) / elapsed)
                    if let a = server0, let b = RenderBenchmark.Presenter.windowServerCPUSeconds() {
                        text += String(format: "; window server %.1f%%", (b - a) / elapsed * 100)
                    }
                    if gpu {
                        text += String(format: "; frames shown %.1f a second", Double(view.gpuFramesShown - shown0) / elapsed)
                        let t = view.shownTimes
                        if t.count > 2 {
                            let gaps = zip(t.dropFirst(), t).map { ($0 - $1) * 1000 }.sorted()
                            let missed = gaps.filter { $0 > 1.5 * 1000 / fps }.count
                            text += String(format: "; gap between frames median %.1f ms, p99 %.1f ms, missed %.1f%%",
                                           gaps[gaps.count / 2], gaps[min(gaps.count - 1, Int(Double(gaps.count) * 0.99))],
                                           Double(missed) / Double(gaps.count) * 100)
                        }
                        let g = view.gpuMs.sorted()
                        if !g.isEmpty { text += String(format: "; GPU median %.3f ms, p95 %.3f ms", g[g.count / 2], g[Int(Double(g.count) * 0.95)]) }
                    }
                    print(text)
                    exit(0)
                }
            }
            RunLoop.main.add(timer, forMode: .common)
        }
        app.run()
        exit(0)
    }

    static func run() -> Never {
        RenderBenchmark.useFixedSettings()
        let args = CommandLine.arguments
        func arg(_ name: String) -> String? {
            guard let i = args.firstIndex(of: name), i + 1 < args.count else { return nil }
            return args[i + 1]
        }
        let out = URL(fileURLWithPath: arg("--out") ?? "gpu-compare", isDirectory: true)
        try? FileManager.default.createDirectory(at: out, withIntermediateDirectories: true)
        let frames = Int(arg("--frames") ?? "") ?? 300
        let only = arg("--scenes").map { Set($0.split(separator: "|").map(String.init)) }
        let gpuOnly = args.contains("--gpu-only")   // looks too slow for Core Graphics to time
        let scale: CGFloat = 2
        let w = Int(CatPhysics.canvasSize.width * scale), h = Int(CatPhysics.canvasSize.height * scale)
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        let info = CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue
        guard let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: space, bitmapInfo: info),
              let canvas = GPUCanvas() else { print("No Metal or no drawing context"); exit(1) }
        ctx.translateBy(x: 0, y: CGFloat(h))
        ctx.scaleBy(x: scale, y: -scale)
        let graphics = NSGraphicsContext(cgContext: ctx, flipped: true)
        let winFrame = CGRect(origin: .zero, size: CatPhysics.canvasSize)
        if let path = arg("--look") {
            let t0 = RenderBenchmark.nanos(CLOCK_UPTIME_RAW)
            let (look, problems) = LookCheck.read(path: path)
            guard let look else { LookCheck.printProblems(problems); exit(1) }
            let t1 = RenderBenchmark.nanos(CLOCK_UPTIME_RAW)
            let paint = LookPaint(look)
            let t2 = RenderBenchmark.nanos(CLOCK_UPTIME_RAW)
            CatRenderer.activeLook = paint
            let pics = paint.pictures(for: canvas)
            print(String(format: "Wearing the look \"%@\" (base %@): read and checked %.0f ms, cut into pieces %.0f ms, pictures made %.0f ms",
                         look.name, look.base.rawValue, Double(t1 - t0) / 1e6, Double(t2 - t1) / 1e6, pics.buildMs))
        }
        let td = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false)
        td.usage = [.renderTarget, .shaderRead]
        td.storageMode = .shared
        let target = canvas.gpu.device.makeTexture(descriptor: td)!
        print("GPU compare: \(w)x\(h) px (2x), \(frames) frames per scene, \(canvas.gpu.samples)x multisampling")
        print("scene           CG cpu ms   GPU cpu ms  GPU time ms  draws  vertices  pixels differing (>8 / >32 of 255)")
        func med(_ a: [Double]) -> Double { let s = a.sorted(); return s.isEmpty ? 0 : s[s.count / 2] }
        for scene in RenderBenchmark.scenes where only == nil || only!.contains(scene.name) {
            let view = RenderBenchmark.makeView(for: scene)
            let script = RenderBenchmark.Script()
            if scene.claudeBubbles { RenderBenchmark.showBenchBubbles() }
            var cgCPU: [Double] = [], gpuCPU: [Double] = [], gpuTime: [Double] = []
            var draws = 0, verts = 0, diffText = ""
            let capture = scene.warmUpFrames + frames / 2
            for i in 0..<(scene.warmUpFrames + frames) {
                autoreleasepool {
                    script.frame = i
                    script.input.now += Double(RenderBenchmark.frameDt)
                    scene.drive(script, view)
                    view.physics.step(dt: RenderBenchmark.frameDt, windowFrameInScreen: winFrame, scripted: script.input)
                    let c0 = RenderBenchmark.nanos(CLOCK_THREAD_CPUTIME_ID)
                    if !gpuOnly {
                        NSGraphicsContext.saveGraphicsState()
                        NSGraphicsContext.current = graphics
                        view.drawContents(in: ctx, showPermissionPill: false)
                        NSGraphicsContext.restoreGraphicsState()
                    }
                    let c1 = RenderBenchmark.nanos(CLOCK_THREAD_CPUTIME_ID)
                    let cb = canvas.gpu.queue.makeCommandBuffer()!
                    canvas.begin(into: target, scale: scale, commandBuffer: cb)
                    NSGraphicsContext.saveGraphicsState()
                    NSGraphicsContext.current = nil
                    view.drawContents(in: canvas, showPermissionPill: false)
                    NSGraphicsContext.restoreGraphicsState()
                    canvas.end()
                    cb.commit()
                    let c2 = RenderBenchmark.nanos(CLOCK_THREAD_CPUTIME_ID)
                    cb.waitUntilCompleted()
                    if i >= scene.warmUpFrames {
                        cgCPU.append(Double(c1 - c0) / 1e6)
                        gpuCPU.append(Double(c2 - c1) / 1e6)
                        gpuTime.append((cb.gpuEndTime - cb.gpuStartTime) * 1000)
                        draws = canvas.drawCalls; verts = canvas.vertexCount
                    }
                    if i == capture {
                        let name = scene.name.replacingOccurrences(of: " ", with: "-").replacingOccurrences(of: ",", with: "")
                            .replacingOccurrences(of: "'", with: "")
                        diffText = gpuOnly ? "(GPU only)" : save(cg: ctx, gpu: target, to: out, name: name)
                        if gpuOnly { saveGPU(target, to: out.appendingPathComponent("\(name)-gpu.png")) }
                    }
                }
            }
            if scene.claudeBubbles { ClaudeAlertCenter.shared.dismissAll() }
            func pad(_ s: String, _ n: Int) -> String { s.count >= n ? s + " " : s + String(repeating: " ", count: n - s.count) }
            print(pad(scene.name, 16) + pad(String(format: "%.3f", med(cgCPU)), 12) + pad(String(format: "%.3f", med(gpuCPU)), 12)
                  + pad(String(format: "%.3f", med(gpuTime)), 13) + pad("\(draws)", 7) + pad("\(verts)", 10) + diffText)
        }
        print("Spare layer and shadow textures kept: \(canvas.keptTextures)")
        if LookPaint.fallbackPictures, let p = CatRenderer.activeLook?.cpuPictures as? LookFallbackPictures {
            print(String(format: "Fallback CPU pictures made in %.0f ms", p.buildMs))
        }
        print("Pictures in \(out.path)")
        exit(0)
    }

    /// Saves both frames and a picture of their differences; returns how many pixels differ.
    static func save(cg ctx: CGContext, gpu tex: MTLTexture, to dir: URL, name: String) -> String {
        let w = tex.width, h = tex.height
        var gpuBytes = [UInt8](repeating: 0, count: w * h * 4)
        tex.getBytes(&gpuBytes, bytesPerRow: w * 4, from: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0)
        guard let cgData = ctx.data else { return "" }
        let cgBytes = cgData.bindMemory(to: UInt8.self, capacity: ctx.bytesPerRow * h)
        var diff = [UInt8](repeating: 0, count: w * h * 4)
        var over8 = 0, over32 = 0
        for y in 0..<h {
            for x in 0..<w {
                let g = (y * w + x) * 4, c = y * ctx.bytesPerRow + x * 4
                var m = 0
                for k in 0..<4 { m = max(m, abs(Int(gpuBytes[g + k]) - Int(cgBytes[c + k]))) }
                if m > 8 { over8 += 1 }
                if m > 32 { over32 += 1 }
                let v = UInt8(min(255, m * 4))
                diff[g] = 0; diff[g + 1] = 0; diff[g + 2] = v; diff[g + 3] = v   // red, as BGRA premultiplied
            }
        }
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        let info = CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue
        func png(_ bytes: [UInt8], _ file: String) {
            var b = bytes
            b.withUnsafeMutableBytes { raw in
                guard let c = CGContext(data: raw.baseAddress, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                                        space: space, bitmapInfo: info), let img = c.makeImage() else { return }
                writePNG(img, dir.appendingPathComponent(file))
            }
        }
        if let img = ctx.makeImage() { writePNG(img, dir.appendingPathComponent("\(name)-cg.png")) }
        png(gpuBytes, "\(name)-gpu.png")
        png(diff, "\(name)-diff.png")
        return "\(over8) / \(over32) of \(w * h)"
    }

    static func saveGPU(_ tex: MTLTexture, to url: URL) {
        let w = tex.width, h = tex.height
        var bytes = [UInt8](repeating: 0, count: w * h * 4)
        tex.getBytes(&bytes, bytesPerRow: w * 4, from: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0)
        bytes.withUnsafeMutableBytes { raw in
            guard let c = CGContext(data: raw.baseAddress, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                                    space: CGColorSpace(name: CGColorSpace.sRGB)!,
                                    bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue),
                  let img = c.makeImage() else { return }
            writePNG(img, url)
        }
    }

    static func writePNG(_ img: CGImage, _ url: URL) {
        guard let d = CGImageDestinationCreateWithURL(url as CFURL, "public.png" as CFString, 1, nil) else { return }
        CGImageDestinationAddImage(d, img, nil)
        CGImageDestinationFinalize(d)
    }
}
