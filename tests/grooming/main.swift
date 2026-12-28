import AppKit

// Grooming sessions played through CatPhysics.step, as the app does. The GPU check compares still poses; this one checks
// what happens between them. Then many idle pauses, to count the yawns.

let window = CGRect(x: 600, y: 300, width: 360, height: 320)
var failures: [String] = []
func check(_ ok: Bool, _ what: @autoclosure () -> String) { if !ok { failures.append(what()) } }

/// A cat whose mouse just stopped: its own idle habits start 15 s later at the earliest, after any session here.
final class Cat {
    let physics = CatPhysics()
    let dt: Double
    private(set) var now = 1000.0
    private var lastMove = 1000.0, lastKey = 0.0
    private var keys: Set<PhysicalKey> = []

    init(framesPerSecond: Double = 60) {
        dt = 1 / framesPerSecond
        physics.appearance = .init(coat: .classicBlack, keyboard: .classicMilk, eye: .neonChartreuse)
        run(1)
    }

    func step() {
        now += dt
        physics.step(dt: CGFloat(dt), windowFrameInScreen: window, scripted: ScriptedFrameInput(
            now: now, activeKeys: keys, orderedKeys: Array(keys), mouseScreenPos: CGPoint(x: 780, y: 430), mouseVelocity: .zero,
            leftMouseDown: false, rightMouseDown: false, lastMouseMoveTime: lastMove, lastMouseClickTime: 0, lastKeyActivityTime: lastKey))
    }

    func run(_ seconds: Double) { for _ in 0..<Int((seconds / dt).rounded()) { step() } }
    func moveMouse() { lastMove = now + dt }
    func skip(_ seconds: Double) { now += seconds }
    func releaseKey() { keys = [] }
    func pressKey() { lastKey = now + dt; keys = [PhysicalKey.allCases[0]] }
}

/// What a viewer sees in one frame.
struct Frame {
    let eyes: CGFloat, mouth: CGPoint, paw: CGPoint, ear: CGFloat, tongue: CGFloat, tip: CGPoint, eye: CGPoint
    let level: CGFloat, raise: CGFloat
    init(_ p: CatPhysics, left: Bool) {
        eyes = p.groomEyeClosure
        mouth = p.mouthCanvasPoint
        paw = left ? p.leftPaw.point : p.rightPaw.point
        ear = p.groomEarPress(isLeft: left)
        tongue = p.groomPose.tongue
        tip = p.groomTongueTip
        eye = p.eyeCanvasPoint(isLeft: left)
        level = p.groomPose.level
        raise = p.groomRaise(isLeft: left)
    }
}

func distance(_ a: CGPoint, _ b: CGPoint) -> CGFloat { hypot(a.x - b.x, a.y - b.y) }

/// The biggest change from one frame to the next. A jump would be the whole way at once: 1 for the eyes, 80 points for
/// the paw.
var biggest = (eyes: CGFloat(0), head: CGFloat(0), paw: CGFloat(0))
func checkNoJump(_ a: Frame, _ b: Frame, _ name: String, pawLimit: CGFloat = 14) {
    let eyes = abs(b.eyes - a.eyes), head = distance(a.mouth, b.mouth), paw = distance(a.paw, b.paw)
    biggest = (max(biggest.eyes, eyes), max(biggest.head, head), max(biggest.paw, paw))
    check(eyes < 0.2, "\(name): the eyes jump by \(eyes)")
    check(head < 4, "\(name): the head jumps by \(head) points")
    check(paw < pawLimit, "\(name): the paw jumps by \(paw) points")
    let pose = max(abs(b.level - a.level), abs(b.raise - a.raise)), tongue = abs(b.tongue - a.tongue)
    check(pose < 0.2, "\(name): the pose jumps by \(pose)")
    check(tongue < 0.4, "\(name): the tongue jumps by \(tongue)")
}

func checkAtRest(_ cat: Cat, _ name: String) {
    let p = cat.physics
    check(p.grooming == nil, "\(name): still grooming")
    check(p.groomPose.level == 0 && p.groomPose.raise == 0 && p.groomPose.tongue == 0, "\(name): still in the pose")
    check(p.groomEyeClosure < 0.05, "\(name): the eyes are still \(p.groomEyeClosure) closed")
}

/// A whole session: its frames, step by step.
func play(_ plan: GroomingPlan, _ name: String) {
    let cat = Cat(), p = cat.physics, left = plan.steps[0].side < 0
    var steps = plan.steps.map { _ in [Frame]() }, last = Frame(p, left: left)
    p.startGrooming(plan)
    while let g = p.grooming {
        var i = 0, end = plan.steps[0].duration
        while g.age >= end, i < plan.steps.count - 1 { i += 1; end += plan.steps[i].duration }
        let frame = Frame(p, left: left)
        checkNoJump(last, frame, name)
        steps[i].append(frame)
        last = frame
        cat.step()
    }
    for _ in 0..<30 {
        let frame = Frame(p, left: left)
        checkNoJump(last, frame, name)
        last = frame
        cat.step()
    }
    checkAtRest(cat, "\(name), after the session")
    let rest = left ? CatPhysics.leftPawRest : CatPhysics.rightPawRest
    check(distance(last.paw, rest) < 3, "\(name): the paw ends \(distance(last.paw, rest)) points from the desk")

    for (i, step) in plan.steps.enumerated() {
        let frames = steps[i]
        guard let first = frames.first, let end = frames.last else { check(false, "\(name): step \(i) never ran"); continue }
        switch step.action {
        case .lick:
            check(frames.map(\.tongue).max()! > 0.95, "\(name): lick \(i) without a tongue")
            check(end.tongue < 0.05, "\(name): the tongue stays out after lick \(i)")
            check(first.eyes > 0.6, "\(name): lick \(i) with open eyes")
            let mouthMoves = frames.map(\.mouth.y).max()! - frames.map(\.mouth.y).min()!
            check(mouthMoves > 2, "\(name): the head moves only \(mouthMoves) points in lick \(i)")
            if plan.move != .lickChest && i > 1 {   // the paw has arrived: only the head moves
                let pawMoves = frames.map { distance($0.paw, first.paw) }.max()!
                check(pawMoves < 3.5, "\(name): the paw moves \(pawMoves) points while the head licks it")
            }
        case .reachEar:
            check(end.paw.y < end.eye.y - 6, "\(name): the paw stops below the ear")
            check(end.ear > 0.7, "\(name): the ear doesn't fold under the paw")
        case .wipe:
            check(end.paw.y > end.eye.y + 8, "\(name): the wipe stops at the eye")
            check(end.ear < 0.25, "\(name): the ear stays folded")
            // Up past the cheek, down over the eye: at the eye's height the paw is closer to the nose on the way down.
            let up = steps[i - 1].min { abs($0.paw.y - $0.eye.y) < abs($1.paw.y - $1.eye.y) }!
            let down = frames.min { abs($0.paw.y - $0.eye.y) < abs($1.paw.y - $1.eye.y) }!
            let closer = abs(up.paw.x - up.mouth.x) - abs(down.paw.x - down.mouth.x)
            check(closer > 3, "\(name): the paw comes down the way it went up (\(closer) points closer)")
        default: break
        }
    }
}

func isWipe(_ action: GroomingPlan.Action) -> Bool { action == .wipe }
func isLick(_ action: GroomingPlan.Action) -> Bool { if case .lick = action { return true } else { return false } }

/// A mouse move or a key press at `time`: grooming stops at once, and the cat is out of the pose within 0.3 s without a
/// jump.
func interrupt(_ plan: GroomingPlan, at time: Double, byKey: Bool, _ name: String) {
    let cat = Cat(), left = plan.steps[0].side < 0, name = "\(name), \(byKey ? "a key press" : "a mouse move") at \(time) s"
    cat.physics.startGrooming(plan)
    cat.run(time)
    var last = Frame(cat.physics, left: left)
    if byKey { cat.pressKey() } else { cat.moveMouse() }
    cat.step()
    check(cat.physics.grooming == nil, "\(name): it doesn't stop")
    for _ in 0..<18 {
        let frame = Frame(cat.physics, left: left)
        checkNoJump(last, frame, name, pawLimit: byKey ? 35 : 25)   // to the desk, or on to the key, at typing speed
        last = frame
        cat.step()
    }
    checkAtRest(cat, name)
}

/// The next one asked for `time` seconds into this one (Demo pressed twice): the cat gets out of this pose without a jump,
/// then plays the next one to its end.
func startNext(_ next: GroomingPlan, after plan: GroomingPlan, at time: Double, _ name: String) {
    let cat = Cat(), p = cat.physics, name = "\(name), the next one at \(time) s"
    func frames() -> [Frame] { [Frame(p, left: true), Frame(p, left: false)] }
    p.startGrooming(plan)
    cat.run(time)
    p.startGrooming(next)
    var last = frames(), played: CGFloat = 0
    for _ in 0..<Int((Double(next.duration) + 0.7) * 60) {
        cat.step()
        let now = frames()
        for (a, b) in zip(last, now) { checkNoJump(a, b, name, pawLimit: 25) }
        last = now
        played = max(played, p.grooming?.age ?? 0)
    }
    check(played > next.duration - 0.05, "\(name): it plays only \(played) of \(next.duration) s")
    checkAtRest(cat, name)
}

/// The same at the fewest frames a second the motion ever takes: a spring that's too stiff would never settle.
func playSlowly(_ plan: GroomingPlan, _ name: String) {
    let cat = Cat(framesPerSecond: 25)
    cat.physics.startGrooming(plan)
    cat.run(Double(plan.duration) + 0.5)
    checkAtRest(cat, "\(name), at 25 fps")
}

/// The Settings demo: a mouse move doesn't end it, and the other paw stays off the mouse. A key press does end it.
func demo(_ name: String, _ cat: Cat) {
    let p = cat.physics
    p.demoGrooming(at: cat.now)
    cat.run(0.8)
    cat.moveMouse()
    cat.run(0.5)
    check(p.grooming != nil && !p.leftPawOnMouse, "\(name): the mouse gets in the way")
    cat.pressKey()
    cat.step()
    check(p.grooming == nil, "\(name): a key press doesn't stop it")
    cat.releaseKey()
    cat.run(1)
}

var dice = SeededRandom(seed: 7)
let rounds = 16
/// How many licks or wipes each of the five had, over all rounds.
var counts: [GroomingPlan.Move: Set<Int>] = [:]
for i in 0..<rounds {
    for move in GroomingPlan.Move.allCases {
        let plan = GroomingPlan.random(move, using: &dice), name = "\(move) \(i)"
        play(plan, name)
        playSlowly(plan, name)
        for byKey in [false, true] {
            interrupt(plan, at: .random(in: 0.1...Double(plan.duration) - 0.1, using: &dice), byKey: byKey, name)
        }
        let next = GroomingPlan.random(GroomingPlan.Move.allCases.randomElement(using: &dice)!, using: &dice)
        startNext(next, after: plan, at: .random(in: 0.1...Double(plan.duration) - 0.1, using: &dice), "\(name), then \(next.move)")
        let licks = plan.steps.filter { isLick($0.action) }.count, wipes = plan.steps.filter { isWipe($0.action) }.count
        check(licks == 0 || wipes == 0, "\(name): licks and washes in one go")
        counts[move, default: []].insert(licks + wipes)
        let side: CGFloat? = [.lickLeftPaw: -1, .washLeft: -1, .lickRightPaw: 1, .washRight: 1][move]
        check(side == nil || plan.steps.allSatisfy { $0.side == side }, "\(name): the wrong side")
    }
}
let demoCat = Cat()
for move in GroomingPlan.Move.allCases { demo("demo of \(move)", demoCat) }

/// Demos of two habits, one soon after the other (picking one in Settings shows it at once): the first ends, and a moment
/// later the cat shows only the second.
let demos: [(name: String, show: (Cat) -> Void)] = [
    ("typing", { $0.physics.demoTyping(at: $0.now) }), ("foot", { $0.physics.demoFoot(at: $0.now) }),
    ("covered eyes", { $0.physics.demoCoverEyes(at: $0.now) }), ("petting", { $0.physics.demoPetting(at: $0.now) }),
    ("grumpy", { $0.physics.demoGrumpyTail(at: $0.now) }), ("AirPods", { $0.physics.demoEarbuds(at: $0.now) }),
    ("yarn", { $0.physics.demoYarn(at: $0.now) }), ("grooming", { $0.physics.demoGrooming(at: $0.now) }),
    ("mosquito", { $0.physics.summonMosquito(now: $0.now) }), ("yawn", { $0.physics.demoYawn(at: $0.now) }),
    ("waking up", { $0.physics.demoWakeUp(at: $0.now) }),
]
func habits(_ p: CatPhysics) -> Set<String> {
    var habits: Set<String> = []
    if p.keyGlow.values.contains(where: { $0 > 0.3 }) { habits.insert("typing") }
    if p.hindFootActive.value > 0.3 { habits.insert("foot") }
    if p.coverLevel > 0.3 { habits.insert("covered eyes") }
    if p.petHeadIntensity > 0.3 { habits.insert("petting") }
    if p.angerLevel > 0.3 || p.tailLash > 0.3 { habits.insert("grumpy") }
    if p.earbudPhase != .off { habits.insert("AirPods") }
    if p.isPlayingYarn { habits.insert("yarn") }
    if p.groomPose.level > 0.3 { habits.insert("grooming") }
    if let m = p.mosquito, !m.fleeing { habits.insert("mosquito") }
    if p.isYawning { habits.insert("yawn") }
    if p.sleepiness > 0.5 || p.stretchLevel > 0.2 { habits.insert("waking up") }
    return habits
}
let partOf = ["foot": "typing", "waking up": "yawn"]   // the foot presses keys, waking up has a yawn
for first in demos {
    for second in demos where second.name != first.name {
        for wait in [0.4, 1.2, 3.0, 5.0] {
            let cat = Cat()
            first.show(cat)
            cat.run(wait)
            second.show(cat)
            var early: Set<String> = [], seen: Set<String> = []
            for i in 0..<360 {
                cat.step()
                if i < 54 { early.formUnion(habits(cat.physics)) } else { seen.formUnion(habits(cat.physics)) }
            }
            let name = "demo of \(second.name), \(wait) s after \(first.name)"
            check(early.union(seen).contains(second.name), "\(name): the cat doesn't show it")
            seen.subtract([second.name, partOf[second.name] ?? ""])
            check(seen.isEmpty, "\(name): the cat still shows \(seen.sorted())")
        }
    }
}

/// The same demo again while it's on: the ball and the mosquito go on from where they are.
do {
    let yarnCat = Cat(), mosquitoCat = Cat()
    for _ in 0..<2 {
        yarnCat.physics.demoYarn(at: yarnCat.now)
        mosquitoCat.physics.summonMosquito(now: mosquitoCat.now)
        yarnCat.run(1.5)
        mosquitoCat.run(1.5)
    }
    check((yarnCat.physics.yarn?.age ?? 0) > 2.9, "demo of the yarn, twice: the ball starts over")
    check((mosquitoCat.physics.mosquito?.age ?? 0) > 2.9, "demo of the mosquito, twice: it starts over")
}

/// A grooming demo during a long alert: it doesn't wait for the alert to end and groom then.
do {
    let cat = Cat()
    cat.physics.wantsAttention = true
    cat.physics.demoGrooming(at: cat.now)
    cat.run(10)
    check(cat.physics.grooming == nil, "demo of the grooming during an alert: it still waits after 10 s")
}

/// A habit picked with the keyboard: that key doesn't end the demo, nor does the mouse after it.
do {
    let cat = Cat()
    cat.pressKey()
    cat.step()
    cat.physics.demoGrooming(at: cat.now)
    cat.run(0.15)
    cat.releaseKey()
    cat.moveMouse()
    cat.run(1)
    check(cat.physics.groomPose.level > 0.3, "demo picked with a key: the key ends it")
}

/// The yawn's demo: a mouse move doesn't end it, a key does.
for byKey in [false, true] {
    demoCat.physics.demoYawn(at: demoCat.now)
    demoCat.run(0.7)
    if byKey { demoCat.pressKey() } else { demoCat.moveMouse() }
    demoCat.run(0.3)
    let name = "demo of the yawn, \(byKey ? "a key press" : "a mouse move")"
    check(demoCat.physics.isYawning != byKey, "\(name): \(byKey ? "it doesn't stop" : "it stops")")
    demoCat.releaseKey()
    demoCat.run(1.5)
    check(!demoCat.physics.isYawning, "\(name): it goes on too long")
    checkAtRest(demoCat, name)
}

/// A two-minute pause after a mouse move. Returns when the cat yawned in it, if it did.
func yawnInPause(_ cat: Cat) -> Double? {
    let p = cat.physics, end = cat.now + 120
    cat.moveMouse()
    var yawnedAt: Double?
    while cat.now < end {
        if p.grooming == nil && p.yarn == nil && p.mosquito == nil { cat.skip(0.5) }   // nothing to watch: be quick
        cat.step()
        if p.isYawning && yawnedAt == nil { yawnedAt = cat.now }
    }
    return yawnedAt
}

/// The longer you've worked, the likelier a yawn in a pause (each of these comes long after the last yawn).
var yawns: [String] = []
for (hours, expected) in [(0.0, 0.1), (1, 0.3), (2, 0.5), (5, 0.5)] {
    let cat = Cat(framesPerSecond: 25), pauses = 400
    cat.physics.workedHours = hours
    var count = 0
    for _ in 0..<pauses {
        if yawnInPause(cat) != nil { count += 1 }
        cat.skip(CatPhysics.yawnRest)
    }
    let share = Double(count) / Double(pauses)
    check(abs(share - expected) < 0.11, "a yawn in \(share) of the pauses after \(hours) h of work, not \(expected)")
    yawns.append(String(format: "%.0f%% after %.0f h", share * 100, hours))
}

/// Eight hours with a pause every three minutes, tired all along: never two yawns within the rest.
let tiredCat = Cat(framesPerSecond: 25)
tiredCat.physics.workedHours = 5
var yawnTimes: [Double] = []
for _ in 0..<160 {
    if let at = yawnInPause(tiredCat) { yawnTimes.append(at) }
    tiredCat.skip(60)
}
let closest = zip(yawnTimes, yawnTimes.dropFirst()).map { $1 - $0 }.min() ?? 0
check(closest >= CatPhysics.yawnRest - 1, "two yawns \(closest) s apart")
check(yawnTimes.count >= 10, "only \(yawnTimes.count) yawns in eight tired hours")

let planned: [GroomingPlan.Move: Set<Int>] = [.lickLeftPaw: [3, 4, 5], .lickRightPaw: [3, 4, 5], .washLeft: [2, 3],
                                              .washRight: [2, 3], .lickChest: [2, 3, 4, 5]]
check(counts == planned, "the sessions don't vary as planned: \(counts)")

let steps = String(format: "eyes %.2f, head %.1f points, paw %.1f points", biggest.eyes, biggest.head, biggest.paw)
guard failures.isEmpty else {
    for failure in failures.prefix(20) { print("FAIL: \(failure)") }
    print("\(failures.count) failures in \(rounds * 5) sessions. Biggest change between two frames: \(steps)")
    exit(1)
}
print("PASS: \(rounds * 5) grooming sessions (five kinds), each also stopped by a mouse move, by a key press and by the next one. Biggest change between two frames: \(steps)")
print("PASS: a yawn in \(yawns.joined(separator: ", ")) of work; \(yawnTimes.count) in eight tired hours with 160 pauses, at least \(Int(closest / 60)) minutes apart")
