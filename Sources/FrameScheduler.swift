import Foundation
import QuartzCore

/// Decides when the next frame runs: 60 a second while the cat is busy, fewer while it idles or sleeps (see
/// FramePace). Movement still runs in 1/60 s steps (`steps`), so the cat moves the same at any rate.
final class FrameScheduler {
    /// Runs one frame (move, then draw) and returns the pace the cats want next. Gets now and the movement time
    /// to step: the time since the last frame, except in a frame that input starts (see `frame`).
    var onFrame: ((_ now: CFTimeInterval, _ dt: CFTimeInterval) -> FramePace)?

    /// Full rate lasts at least this long, so a movement that has just ended can settle smoothly.
    static let holdFull: CFTimeInterval = 0.4

    private var timer: Timer?
    private var lastFrame: CFTimeInterval = 0
    private var nextFrame: CFTimeInterval = 0
    private var fullUntil: CFTimeInterval = 0
    private var inFrame = false

    func start() {
        lastFrame = CACurrentMediaTime()
        fullUntil = lastFrame + Self.holdFull
        schedule(at: lastFrame + 1 / FramePace.full.framesPerSecond, tolerance: 0)
    }

    func stop() {
        timer?.invalidate()
        timer = nil
    }

    /// Input arrived (a key, a click, the friend's cat): go to full rate, and draw at once if the next frame is
    /// further away than a full-rate frame, so the cat never reacts late.
    func wake() {
        let now = CACurrentMediaTime()
        fullUntil = max(fullUntil, now + Self.holdFull)
        guard timer != nil, !inFrame, nextFrame - now > 1 / FramePace.full.framesPerSecond else { return }
        frame(woken: true)
    }

    private func frame(woken: Bool = false) {
        inFrame = true
        defer { inFrame = false }
        let now = CACurrentMediaTime()
        // Input is already applied, so a frame it starts moves one full-rate step, as at 60 fps: stepping the
        // whole slow-rate wait with the new input would make a paw jump. The slow idle or sleeping movement
        // skipped (under 0.1 s) doesn't show.
        let dt = woken ? min(now - lastFrame, 1 / FramePace.full.framesPerSecond) : now - lastFrame
        lastFrame = now
        var wanted = onFrame?(now, dt) ?? .full
        if wanted == .full { fullUntil = max(fullUntil, now + Self.holdFull) } else if now < fullUntil { wanted = .full }
        let interval = 1 / wanted.framesPerSecond
        // Keep a steady beat at an unchanged rate; after a slow frame or a change of rate, count from now.
        var next = nextFrame + interval
        if next <= now || next > now + interval { next = now + interval }
        // Slower frames may come a little late, so macOS can group wakeups (battery).
        schedule(at: next, tolerance: wanted == .full ? 0 : interval * 0.1)
    }

    private func schedule(at time: CFTimeInterval, tolerance: TimeInterval) {
        nextFrame = time
        let date = Date(timeIntervalSinceNow: time - CACurrentMediaTime())
        if let timer {
            timer.fireDate = date
            timer.tolerance = tolerance
            return
        }
        // One timer, moved to each next frame (its own interval is never reached).
        let t = Timer(fire: date, interval: 3600, repeats: true) { [weak self] _ in self?.frame() }
        t.tolerance = tolerance
        RunLoop.main.add(t, forMode: .common)
        timer = t
    }

    // MARK: - Movement steps

    /// Movement steps per second: a frame takes the nearest whole number of steps, so frames at 60, 30, 20 or
    /// 10 fps all move in the same 1/60 s steps (a late 60 fps frame stays one step, at most 1/40 s).
    static let stepsPerSecond: Double = 60
    /// After a long pause (sleep, a stalled frame), catch up at most this much movement.
    static let maxCatchUp: CFTimeInterval = 0.25

    /// The movement steps for a frame `dt` after the last one: equal steps of about 1/60 s, each with its own
    /// moment, the last one at `now`.
    static func steps(now: CFTimeInterval, dt: CFTimeInterval) -> [(clock: CFTimeInterval, dt: CGFloat)] {
        let total = min(max(dt, 0), maxCatchUp)
        let count = max(1, Int((total * stepsPerSecond).rounded()))
        let step = total / Double(count)
        return (0..<count).map { i in (now - Double(count - 1 - i) * step, CGFloat(step)) }
    }
}

// MARK: - Self-test (`Whisku --frame-pace-selftest`)

extension FrameScheduler {
    /// Checks the movement steps, that the cat moves the same at any frame rate, and the paces it asks for.
    static func runSelfTest() -> Never {
        var failures = 0
        func check(_ ok: Bool, _ what: String) {
            print(ok ? "PASS  \(what)" : "FAIL  \(what)")
            if !ok { failures += 1 }
        }

        // 1. Steps: equal, 1/60 s at the usual rates, adding up to the frame (capped), the last one at `now`.
        var stepsOK = true
        for dt in [0, 0.001, 1.0 / 60, 0.0175, 1.0 / 45, 0.023, 1.0 / 30, 0.05, 0.1, 0.25, 1, 100] {
            let s = steps(now: 500, dt: dt)
            let total = s.reduce(0) { $0 + Double($1.dt) }
            let ascending = zip(s, s.dropFirst()).allSatisfy { $0.clock < $1.clock }
            let nominal = [1.0 / 60, 1.0 / 30, 0.05, 0.1].contains(dt)
            stepsOK = stepsOK && !s.isEmpty && s.allSatisfy { Double($0.dt) <= 1.0 / 40 + 1e-12 }
                && abs(total - min(dt, maxCatchUp)) < 1e-9 && s.last!.clock == 500 && (s.count == 1 || ascending)
                && (dt > 0.025 || s.count == 1) && (!nominal || s.allSatisfy { abs(Double($0.dt) - 1.0 / 60) < 1e-12 })
        }
        check(stepsOK, "movement steps: 1/60 s at 60, 30, 20 and 10 fps, never over 1/40 s, adding up to the frame (up to 0.25 s)")

        // 2. The same input, drawn at 60, 30, 20 and 10 frames a second: the cat must move the same.
        let start: CFTimeInterval = 1000
        func input(at t: Double) -> ScriptedFrameInput {
            var keys: [PhysicalKey] = []
            if t >= 0.5 && t < 1.5 { keys.append(.a) }
            if t >= 1.0 && t < 2.0 { keys.append(.j) }
            if t >= 2.5 && t < 3.0 { keys.append(.space) }
            // Input just before the start, so the cat isn't idle (idle life may start a game of yarn at random).
            let lastKey = t >= 2.5 ? 2.5 : t >= 1.0 ? 1.0 : t >= 0.5 ? 0.5 : -0.1
            // The mouse circles from 3.5 s to 5 s, then a click from 5.5 s to 5.8 s.
            let m = max(0, min(t, 5) - 3.5)
            let moving = t >= 3.5 && t < 5
            let pos = CGPoint(x: 300 + 160 * cos(m * 4), y: 400 + 160 * sin(m * 4))
            let vel = moving ? CGVector(dx: -640 * sin(m * 4), dy: 640 * cos(m * 4)) : .zero
            let click = t >= 5.5 && t < 5.8
            let lastMove = t >= 5.8 ? 5.8 : t >= 5.5 ? 5.5 : t >= 3.5 ? min(t, 5) : 0
            return ScriptedFrameInput(
                now: start + t, activeKeys: Set(keys), orderedKeys: keys, mouseScreenPos: pos, mouseVelocity: vel,
                leftMouseDown: click, rightMouseDown: false, lastMouseMoveTime: lastMove > 0 ? start + lastMove : 0,
                lastMouseClickTime: t >= 5.5 ? start + 5.5 : 0, lastKeyActivityTime: start + lastKey)
        }
        let window = CGRect(x: 0, y: 0, width: CatPhysics.canvasSize.width, height: CatPhysics.canvasSize.height)
        /// Runs `seconds` at `rate` frames a second; returns the pose every 0.5 s and the pace after every frame
        /// (with the scheduler's `holdFull`).
        func run(rate: Int, seconds: Int) -> (poses: [[CGFloat]], paces: [(t: Double, pace: FramePace, asleep: Bool)]) {
            let physics = CatPhysics()
            physics.kpmOverride = 0
            var poses: [[CGFloat]] = []
            var paces: [(Double, FramePace, Bool)] = []
            var lastFull = -Double.infinity
            for k in 0...(seconds * rate) {
                let t = Double(k) / Double(rate)
                for step in steps(now: start + t, dt: k == 0 ? 1.0 / 60 : 1.0 / Double(rate)) {
                    physics.step(dt: step.dt, windowFrameInScreen: window, scripted: input(at: step.clock - start))
                }
                let pace = physics.framePace(now: start + t)
                if pace == .full { lastFull = t }
                paces.append((t, t - lastFull < holdFull ? .full : pace, physics.sleepiness > 0.9))
                if k % (rate / 2) == 0 {
                    poses.append([physics.leftPaw.point.x, physics.leftPaw.point.y, physics.rightPaw.point.x,
                                  physics.rightPaw.point.y, physics.hindFoot.point.x, physics.hindFoot.point.y,
                                  physics.bodyShiftX.value, physics.headOffsetY.value, physics.bodySquash.value * 80,
                                  physics.mouseOffset.point.x, physics.mouseOffset.point.y, physics.tailPhase * 10])
                }
            }
            return (poses, paces)
        }
        let reference = run(rate: 60, seconds: 8)
        for (rate, tolerance) in [(30, 1e-6), (20, 1e-6), (10, 1e-6)] as [(Int, CGFloat)] {
            let other = run(rate: rate, seconds: 8).poses
            let worst = zip(reference.poses, other).map { zip($0, $1).map { abs($0 - $1) }.max() ?? 0 }.max() ?? .infinity
            check(other.count == reference.poses.count && worst <= tolerance,
                  "the cat moves the same at \(rate) fps as at 60 (largest difference \(String(format: "%.2g", worst)), allowed \(tolerance))")
        }

        // 3. Paces: full while typing and using the mouse, gentle once it settles, asleep once it sleeps.
        let long = run(rate: 60, seconds: 200).paces
        func share(_ pace: FramePace, from: Double, to: Double) -> Double {
            let span = long.filter { $0.t >= from && $0.t < to }
            return Double(span.filter { $0.pace == pace }.count) / Double(max(1, span.count))
        }
        check(share(.full, from: 0.5, to: 6.8) == 1, "full rate while typing, moving the mouse and clicking")
        let gentle = share(.gentle, from: 8, to: 20)   // before idle life may start a game of yarn (15 s on)
        check(gentle >= 0.6, "mostly gentle while awake and idle (\(Int(gentle * 100))% of frames)")
        // When it falls asleep depends on idle life (a game of yarn puts it off), so look at the frames it sleeps.
        let sleeping = long.filter { $0.asleep }
        let asleep = Double(sleeping.filter { $0.pace == .asleep }.count) / Double(max(1, sleeping.count))
        check(sleeping.count >= 600 && asleep >= 0.6,
              "mostly the sleeping rate while asleep (\(Int(asleep * 100))% of \(sleeping.count) sleeping frames)")

        print(failures == 0 ? "RESULT: all passed" : "RESULT: \(failures) failed")
        exit(failures == 0 ? 0 : 1)
    }
}
