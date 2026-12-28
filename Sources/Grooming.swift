import Foundation

/// Where everything is at one moment of a grooming session (GroomingPlan.pose). CatPhysics turns it into spring targets.
struct GroomPose {
    /// 0…1: into the pose; 0 leaves the cat as it was.
    var level: CGFloat = 0
    /// 0…1: how far the eyes are closed.
    var eyes: CGFloat = 0
    var yaw: CGFloat = 0, pitch: CGFloat = 0, tilt: CGFloat = 0, drop: CGFloat = 0
    /// Weight shifted sideways (canvas points), and 0…1 how rounded the shoulders are.
    var lean: CGFloat = 0, hunch: CGFloat = 0
    /// 0…1: the paw raised from the desk to the mouth; then up past the cheek to the ear, and down over the eye.
    var raise: CGFloat = 0, reach: CGFloat = 0, wipe: CGFloat = 0
    /// The paw turned at the wrist (radians), and 0…1 how hard it presses the ear.
    var wrist: CGFloat = 0, ear: CGFloat = 0
    /// 0…1: the tongue out, and how far this lick has come along the fur.
    var tongue: CGFloat = 0, stroke: CGFloat = 0
    /// Each lick lands on a slightly different spot (-1…1).
    var spot: CGFloat = 0
    /// -1 = the viewer's left, 1 = right: the raised paw, or the side of the chest.
    var side: CGFloat = 1
}

/// What the cat does in one grooming session, and when. It's drawn up once, as the session starts, so each one is a
/// little different but nothing jitters while it runs.
struct GroomingPlan {
    /// The five things it does, one at a time. Left and right are the viewer's.
    enum Move: CaseIterable { case lickLeftPaw, lickRightPaw, washLeft, washRight, lickChest }
    enum Action: Equatable {
        case raisePaw, reachEar, wipe, lowerPaw   // a paw: lick it, or wipe it over the face
        case bendDown, sitUp                      // the chest
        case lick(spot: CGFloat)
        case pause(peek: Bool)                    // peek: the eyes open a little
    }
    struct Step { let action: Action, duration: CGFloat, side: CGFloat }

    let move: Move
    let steps: [Step]
    var duration: CGFloat { steps.reduce(0) { $0 + $1.duration } }

    static func random(_ move: Move) -> GroomingPlan {
        var generator = SystemRandomNumberGenerator()
        return random(move, using: &generator)
    }

    static func random<G: RandomNumberGenerator>(_ move: Move, using g: inout G) -> GroomingPlan {
        let pace = CGFloat.random(in: 0.92...1.1, using: &g)   // a quicker or a slower cat today
        var steps: [Step] = []
        func add(_ action: Action, _ duration: CGFloat, side: CGFloat) {
            steps.append(Step(action: action, duration: duration * pace, side: side))
        }
        func chance(_ p: Double) -> Bool { Double.random(in: 0..<1, using: &g) < p }
        var spot: CGFloat = chance(0.5) ? 0.6 : -0.6
        func lick(_ duration: ClosedRange<CGFloat>, side: CGFloat) {
            add(.lick(spot: spot), .random(in: duration, using: &g), side: side)
            spot = -spot * .random(in: 0.6...1.2, using: &g)
            spot = max(-1, min(1, spot))
        }
        switch move {
        case .lickLeftPaw, .lickRightPaw:
            let side: CGFloat = move == .lickLeftPaw ? -1 : 1
            add(.raisePaw, 0.6, side: side)
            for i in 0..<Int.random(in: 3...5, using: &g) {
                if i == 2 { add(.pause(peek: chance(0.4)), 0.24, side: side) }
                lick(0.38...0.54, side: side)
            }
            add(.lowerPaw, 0.55, side: side)
        case .washLeft, .washRight:
            let side: CGFloat = move == .washLeft ? -1 : 1
            add(.raisePaw, 0.6, side: side)
            for i in 0..<Int.random(in: 2...3, using: &g) {
                if i > 0 { add(.pause(peek: chance(0.2)), 0.2, side: side) }
                add(.reachEar, 0.52, side: side)
                add(.wipe, .random(in: 0.68...0.8, using: &g) * (i > 0 ? 1.12 : 1), side: side)
            }
            add(.lowerPaw, 0.55, side: side)
        case .lickChest:
            let first: CGFloat = chance(0.5) ? -1 : 1
            let licks = Int.random(in: 2...5, using: &g), before = (licks + 1) / 2
            add(.bendDown, 0.6, side: first)
            for _ in 0..<before { lick(0.6...0.76, side: first) }
            add(.pause(peek: chance(0.4)), 0.42, side: -first)
            for _ in before..<licks { lick(0.6...0.76, side: -first) }
            add(.sitUp, 0.6, side: -first)
        }
        return GroomingPlan(move: move, steps: steps)
    }

    func pose(at time: CGFloat) -> GroomPose {
        var t = max(0, time)
        for step in steps {
            if t < step.duration { return Self.pose(move, step, t / step.duration) }
            t -= step.duration
        }
        return GroomPose()
    }

    /// The moment `u` (0…1) of the way through the first step like `action` (for pictures and tests).
    func time(_ u: CGFloat, into matches: (Action) -> Bool) -> CGFloat? {
        var t: CGFloat = 0
        for step in steps {
            if matches(step.action) { return t + step.duration * u }
            t += step.duration
        }
        return nil
    }

    private static func pose(_ move: Move, _ step: Step, _ u: CGFloat) -> GroomPose {
        func ease(_ a: CGFloat, _ b: CGFloat) -> CGFloat { CatPhysics.smoothstep(a, b, u) }
        func mix(_ a: CGFloat, _ b: CGFloat, _ t: CGFloat) -> CGFloat { a + (b - a) * t }
        var p = GroomPose(level: 1, eyes: 1)
        p.side = step.side
        if move != .lickChest {
            p.raise = 1; p.yaw = 0.28; p.pitch = 0.4; p.tilt = 0.16; p.drop = 3; p.lean = -3
        } else {
            p.yaw = 0.42; p.pitch = 1.75; p.tilt = 0.05; p.drop = 13; p.lean = 3; p.hunch = 1
        }
        switch step.action {
        case .raisePaw:   // the paw first, then the head comes to it
            p.raise = ease(0, 0.62)
            p.level = ease(0.35, 1); p.eyes = ease(0.3, 0.9)
        case .lowerPaw:
            p.raise = 1 - ease(0, 0.8)
            p.level = 1 - ease(0.15, 0.9); p.eyes = 1 - ease(0.3, 0.9)
        case .bendDown:
            p.level = ease(0, 0.75); p.eyes = ease(0.1, 0.7)
        case .sitUp:
            p.level = 1 - ease(0, 0.85); p.eyes = 1 - ease(0.35, 0.95)
        case .pause(let peek):
            if move != .lickChest { p.pitch = 0.25; p.drop = 1 }
            p.eyes = peek ? 1 - 0.55 * ease(0, 0.35) * (1 - ease(0.7, 1)) : 1
        case .lick(let spot):   // the tongue comes out, the head draws it slowly along the fur, then it's back quickly
            p.stroke = ease(0.18, 0.7) * (1 - ease(0.74, 1))
            p.tongue = ease(0, 0.2) * (1 - ease(0.68, 0.88))
            p.spot = spot
            if move != .lickChest {
                p.pitch = mix(0.6, 0.15, p.stroke); p.drop = mix(4, -1, p.stroke)
                p.tilt = 0.16 + 0.03 * spot
                p.wrist = 0.22 * spot
            } else {
                p.pitch = mix(2.1, 1.4, p.stroke); p.drop = mix(17, 8, p.stroke)
                p.yaw = 0.42 + 0.1 * spot; p.tilt = mix(0.09, 0.0, p.stroke)
            }
        case .reachEar:   // up past the cheek, a short stop at the ear; the head leans into the paw
            p.reach = ease(0, 0.66)
            p.ear = ease(0.5, 0.75)
            p.yaw = mix(0.28, 0.36, p.reach); p.pitch = mix(0.4, 0.1, p.reach); p.tilt = mix(0.16, 0.3, p.reach)
            p.drop = mix(3, 2, p.reach); p.lean = mix(-3, 1, p.reach)
        case .wipe:   // slowly down over the eye to the mouth; the ear springs back once the paw is past it
            p.reach = 1
            p.wipe = ease(0, 0.92)
            p.ear = 1 - ease(0.18, 0.4)
            p.wrist = -0.35 * sin(p.wipe * .pi)
            p.yaw = mix(0.36, 0.2, p.wipe); p.pitch = mix(0.1, 0.55, p.wipe); p.tilt = mix(0.3, 0.13, p.wipe)
            p.drop = mix(2, 5, p.wipe); p.lean = mix(1, -3, p.wipe)
        }
        return p
    }
}
