import Foundation
import CoreGraphics
import AppKit

// MARK: - Themes & Settings

enum KeyboardTheme: String, CaseIterable {
    case classicMilk = "经典奶白暖黄 (原版)"
    case midnightHacker = "暗夜极客黑"
    case retroCream = "复古奶油灰"

    /// Menu name in the UI language (rawValue is the saved setting and must not change).
    var displayName: String {
        switch self {
        case .classicMilk: return Loc.classicCreamWarmYellow
        case .midnightHacker: return Loc.midnightHackerBlack
        case .retroCream: return Loc.retroCreamGrey
        }
    }
}

enum CatCoatTheme: String, CaseIterable {
    case classicBlack = "经典小黑猫 (原版)"
    case siamese = "挖煤暹罗猫"
    case shorthair = "美短（银虎斑加白）"
    case orangeWhite = "橘白猫"

    var displayName: String {
        switch self {
        case .classicBlack: return Loc.classicBlackCatOriginal
        case .siamese: return Loc.sealPointSiamese
        case .shorthair: return Loc.americanShorthairSilverTabby
        case .orangeWhite: return Loc.orangeWhite
        }
    }

    /// The eye color a coat comes with (picking a coat picks it; it can be changed afterwards).
    var defaultEye: EyeColorTheme {
        switch self {
        case .classicBlack, .orangeWhite: return .neonChartreuse
        case .siamese: return .siameseBlue
        case .shorthair: return .softAmber
        }
    }
}

enum EyeColorTheme: String, CaseIterable {
    case neonChartreuse = "经典荧光黄绿 (原版)"
    case siameseBlue = "暹罗宝石蓝 (暹罗标配)"
    case warmAmber = "琥珀金瞳"
    case iceCyan = "冰晶浅蓝"
    case softAmber = "柔和琥珀"
    case referenceHazel = "淡金青绿"

    var displayName: String {
        switch self {
        case .neonChartreuse: return Loc.classicNeonChartreuseOriginal
        case .siameseBlue: return Loc.eyeSiameseBlue
        case .warmAmber: return Loc.amberGold
        case .iceCyan: return Loc.iceBlue
        case .softAmber: return Loc.softAmber
        case .referenceHazel: return Loc.paleGoldGreen
        }
    }

    static func saved(_ raw: String) -> Self {
        raw == "淡金青绿（参考图）" ? .referenceHazel : (Self(rawValue: raw) ?? .neonChartreuse)
    }

    /// The color as a look file writes it (the same six on Windows). A look whose eyes are exactly one of these is
    /// drawn with that eye color's glow (and the pale gold-green's ring); any other color is drawn as it is.
    var lookColor: LookColor {
        switch self {
        case .neonChartreuse: return LookColor(r: 0xC9, g: 0xF2, b: 0x40, a: 255)
        case .siameseBlue: return LookColor(r: 0x5E, g: 0xC7, b: 0xFA, a: 255)
        case .warmAmber: return LookColor(r: 0xFA, g: 0xC2, b: 0x38, a: 255)
        case .iceCyan: return LookColor(r: 0x73, g: 0xEB, b: 0xF5, a: 255)
        case .softAmber: return LookColor(r: 0xD9, g: 0xAD, b: 0x55, a: 255)
        case .referenceHazel: return LookColor(r: 0xDA, g: 0xB2, b: 0x57, a: 255)
        }
    }
    static func exact(_ color: LookColor) -> Self? { allCases.first { $0.lookColor == color } }
    /// The closest of the six: what a friend sees over Cat Link, which sends one of them.
    static func nearest(_ color: LookColor) -> Self {
        func distance(_ theme: Self) -> Int {
            let c = theme.lookColor
            let r = Int(c.r) - Int(color.r), g = Int(c.g) - Int(color.g), b = Int(c.b) - Int(color.b)
            return r * r + g * g + b * b
        }
        return allCases.min { distance($0) < distance($1) } ?? .neonChartreuse
    }

    var primaryColor: NSColor {
        switch self {
        case .neonChartreuse: return NSColor(calibratedRed: 0.79, green: 0.95, blue: 0.25, alpha: 1.0) // #C9F240
        case .siameseBlue:    return NSColor(calibratedRed: 0.37, green: 0.78, blue: 0.98, alpha: 1.0) // #5EC7FA
        case .warmAmber:      return NSColor(calibratedRed: 0.98, green: 0.76, blue: 0.22, alpha: 1.0)
        case .iceCyan:        return NSColor(calibratedRed: 0.45, green: 0.92, blue: 0.96, alpha: 1.0)
        case .referenceHazel: return NSColor(calibratedRed: 218.0/255, green: 178.0/255, blue: 87.0/255, alpha: 1)
        case .softAmber: return NSColor(calibratedRed: 217.0/255, green: 173.0/255, blue: 85.0/255, alpha: 1)
        }
    }

    var glowColor: NSColor {
        switch self {
        case .neonChartreuse: return NSColor(calibratedRed: 0.77, green: 0.95, blue: 0.24, alpha: 0.85)
        case .siameseBlue:    return NSColor(calibratedRed: 0.38, green: 0.80, blue: 0.99, alpha: 0.85)
        case .warmAmber:      return NSColor(calibratedRed: 0.98, green: 0.74, blue: 0.20, alpha: 0.85)
        case .iceCyan:        return NSColor(calibratedRed: 0.42, green: 0.90, blue: 0.98, alpha: 0.85)
        case .referenceHazel: return NSColor(calibratedRed: 218.0/255, green: 178.0/255, blue: 87.0/255, alpha: 0.85)
        case .softAmber: return NSColor(calibratedRed: 217.0/255, green: 173.0/255, blue: 85.0/255, alpha: 0.85)
        }
    }
}

final class CatSettings {
    static let shared = CatSettings()

    /// Whisku has never run on this Mac before: every version saves the day's count as it starts (InputEngine). At
    /// launch the settings are read before that.
    let isFirstStart: Bool

    var showKeyBadges: Bool {
        didSet { UserDefaults.standard.set(showKeyBadges, forKey: "Whisku.ShowKeyBadges") }
    }
    var showMouseBadges: Bool {
        didSet { UserDefaults.standard.set(showMouseBadges, forKey: "Whisku.ShowMouseBadges") }
    }
    var showKeyLegends: Bool {
        didSet { UserDefaults.standard.set(showKeyLegends, forKey: "Whisku.ShowKeyLegends") }
    }
    var footEasterEgg: Bool {
        didSet { UserDefaults.standard.set(footEasterEgg, forKey: "Whisku.FootEasterEgg") }
    }
    var petInteraction: Bool {
        didSet { UserDefaults.standard.set(petInteraction, forKey: "Whisku.PetInteraction") }
    }
    var earbudAnimation: Bool {
        didSet { UserDefaults.standard.set(earbudAnimation, forKey: "Whisku.EarbudAnimation") }
    }
    var mosquitoVisits: Bool {
        didSet { UserDefaults.standard.set(mosquitoVisits, forKey: "Whisku.MosquitoVisits") }
    }
    var fullClickThrough: Bool {
        didSet { UserDefaults.standard.set(fullClickThrough, forKey: "Whisku.FullClickThrough") }
    }
    var fullScreenOverlay: Bool {
        didSet { UserDefaults.standard.set(fullScreenOverlay, forKey: "Whisku.FullScreenOverlay") }
    }
    var scale: CGFloat {
        didSet { UserDefaults.standard.set(Double(scale), forKey: "Whisku.Scale") }
    }
    var coatTheme: CatCoatTheme {
        didSet { UserDefaults.standard.set(coatTheme.rawValue, forKey: "Whisku.CoatTheme") }
    }
    var keyboardTheme: KeyboardTheme {
        didSet { UserDefaults.standard.set(keyboardTheme.rawValue, forKey: "Whisku.KeyboardTheme") }
    }
    var eyeTheme: EyeColorTheme {
        didSet { UserDefaults.standard.set(eyeTheme.rawValue, forKey: "Whisku.EyeTheme") }
    }

    private init() {
        let d = UserDefaults.standard
        isFirstStart = d.object(forKey: "Whisku.StatsDay") == nil
        showKeyBadges = d.object(forKey: "Whisku.ShowKeyBadges") as? Bool ?? true
        showMouseBadges = d.object(forKey: "Whisku.ShowMouseBadges") as? Bool ?? true
        showKeyLegends = d.object(forKey: "Whisku.ShowKeyLegends") as? Bool ?? true
        // The cat's habits are always on: Settings › Fun shows each one with a Demo button, no switch.
        footEasterEgg = true
        petInteraction = true
        earbudAnimation = true
        mosquitoVisits = true
        fullClickThrough = d.object(forKey: "Whisku.FullClickThrough") as? Bool ?? false
        // Off unless chosen: the cats stay out of full-screen videos and apps (since 1.4.1).
        fullScreenOverlay = d.object(forKey: "Whisku.FullScreenOverlay") as? Bool ?? false
        let savedScale = d.double(forKey: "Whisku.Scale")
        scale = savedScale > 0.3 ? CGFloat(savedScale) : 1.0
        coatTheme = CatCoatTheme(rawValue: d.string(forKey: "Whisku.CoatTheme") ?? "") ?? .classicBlack
        keyboardTheme = KeyboardTheme(rawValue: d.string(forKey: "Whisku.KeyboardTheme") ?? "") ?? .classicMilk
        let savedEye = d.string(forKey: "Whisku.EyeTheme") ?? ""
        eyeTheme = EyeColorTheme.saved(savedEye)
    }
}

// MARK: - Spring Primitives

struct Spring1D {
    var value: CGFloat
    var velocity: CGFloat = 0
    var target: CGFloat

    init(_ initial: CGFloat) {
        self.value = initial
        self.target = initial
    }

    mutating func step(dt: CGFloat, stiffness: CGFloat = 260, damping: CGFloat = 22) {
        let force = (target - value) * stiffness
        let damp = velocity * damping
        velocity += (force - damp) * dt
        value += velocity * dt
    }
}

struct Spring2D {
    var x: Spring1D
    var y: Spring1D

    init(_ pt: CGPoint) {
        self.x = Spring1D(pt.x)
        self.y = Spring1D(pt.y)
    }

    var point: CGPoint { CGPoint(x: x.value, y: y.value) }
    var target: CGPoint {
        get { CGPoint(x: x.target, y: y.target) }
        set { x.target = newValue.x; y.target = newValue.y }
    }

    mutating func step(dt: CGFloat, stiffness: CGFloat = 340, damping: CGFloat = 25) {
        x.step(dt: dt, stiffness: stiffness, damping: damping)
        y.step(dt: dt, stiffness: stiffness, damping: damping)
    }
}

// MARK: - Particles

struct FloatingKeycap {
    let id: Int
    let label: String
    var position: CGPoint
    var velocity: CGPoint
    var age: CGFloat = 0
    let lifetime: CGFloat = 1.25
    var rotation: CGFloat
}

struct PurrSparkle {
    var position: CGPoint
    var velocity: CGPoint
    var age: CGFloat = 0
    var lifetime: CGFloat = 0.9
    let isSleepZ: Bool
    var note: String? = nil   // music note drawn as text while the cat wears its AirPods
}

struct ScriptedFrameInput {
    var now: CFTimeInterval
    var activeKeys: Set<PhysicalKey>
    var orderedKeys: [PhysicalKey]
    var mouseScreenPos: CGPoint
    var mouseVelocity: CGVector
    var leftMouseDown: Bool
    var rightMouseDown: Bool
    var lastMouseMoveTime: CFTimeInterval
    var lastMouseClickTime: CFTimeInterval
    var lastKeyActivityTime: CFTimeInterval
}

/// How often a cat needs drawing (CatPhysics.framePace; FrameScheduler draws at the fastest pace wanted).
enum FramePace: Int, Comparable {
    case hidden, asleep, gentle, full

    /// Frames a second. To tune the slower rates by eye, start the app with e.g.
    /// `--args -gentleFrameRate 30 -asleepFrameRate 30` (nothing is saved). Asleep is as smooth as idle: at 10 the
    /// sleep Zs looked choppy. Hidden draws nothing, so 10 is plenty for the mouse speed Cat Link sends.
    var framesPerSecond: Double {
        switch self {
        case .full: return 60
        case .gentle: return Self.gentleRate
        case .asleep: return Self.asleepRate
        case .hidden: return 10
        }
    }

    private static let gentleRate = rate("gentleFrameRate", standard: 20)
    private static let asleepRate = rate("asleepFrameRate", standard: 20)
    private static func rate(_ key: String, standard: Double) -> Double {
        let r = UserDefaults.standard.double(forKey: key)
        return r >= 1 && r <= 60 ? r : standard
    }

    static func < (a: FramePace, b: FramePace) -> Bool { a.rawValue < b.rawValue }
}

// MARK: - Cat Physics & Procedural Animation State

final class CatPhysics {
    // Logical canvas dimensions
    static let canvasSize = CGSize(width: 360, height: 320)

    // Rest positions
    static let seatAnchor = CGPoint(x: 184, y: 226)
    static let leftPawRest = CGPoint(x: 164, y: 235)
    static let rightPawRest = CGPoint(x: 204, y: 235)
    static let hindFootRest = CGPoint(x: 214, y: 234)
    static let mouseBaseCenter = CGPoint(x: 86, y: 238)

    // Springs
    var leftPaw = Spring2D(leftPawRest)
    var rightPaw = Spring2D(rightPawRest)
    var hindFoot = Spring2D(hindFootRest)
    var hindFootActive = Spring1D(0) // 0 = tucked, 1 = kicking 3rd key

    var bodyShiftX = Spring1D(0)
    var bodyTilt = Spring1D(0)       // radians
    var bodySquash = Spring1D(1.0)
    var headTilt = Spring1D(0)       // radians (roll)
    var headYaw = Spring1D(0)        // -1 (turn left) ... +1 (turn right)
    var headPitch = Spring1D(0)      // -1 (look up)   ... +1 (look down)
    var headOffsetY = Spring1D(0)
    var earFold = Spring1D(0)        // 0 = alert, 1 = relaxed petting ears
    var earTwitch = Spring1D(0)

    var eyeGaze = Spring2D(.zero)    // normalized [-1..1, -1..1]
    var pupilScale = Spring1D(1.0)
    var huntIntensity = Spring1D(0)  // 0 = normal slit pupils, 1 = full hunting crouch + big round boba pupils!
    var mouseOffset = Spring2D(.zero)
    var mousePressLeft = Spring1D(0)
    var mousePressRight = Spring1D(0)

    // Paw mode flags (for crisp outline & posture rendering)
    private(set) var leftPawOnMouse = false
    /// 0 = paw resting on the mouse's palm, 1 = toes on the scroll wheel.
    var scrollReach = Spring1D(0)
    /// Accumulated wheel roll in canvas points, drives the wheel stripes.
    private(set) var wheelPhase: CGFloat = 0
    private var lastScrollTime: CFTimeInterval = 0
    /// Phase (radians) of the paw rubbing back and forth along the wheel while scrolling.
    private var scrollStrokePhase: CGFloat = 0
    /// How long the paw stays on the wheel after the last scroll event.
    static let scrollHoldDuration: CFTimeInterval = 0.35

    // Cat Link: a second cat driven by a friend's events instead of this Mac's input.
    struct Appearance { var coat: CatCoatTheme; var keyboard: KeyboardTheme; var eye: EyeColorTheme }
    /// Draw with these themes instead of this Mac's settings (the friend's own choices).
    var appearance: Appearance?
    /// Keys the friend is holding (anonymized); used instead of this Mac's keyboard.
    var externalActiveKeys: Set<PhysicalKey>?
    /// Typing speed for the tail wag; nil = this Mac's own KPM.
    var kpmOverride: Int?
    /// No key badges: a remote cat's keys are random stand-ins, so their letters mean nothing.
    var showsKeyBadges = true

    // AirPods: when the sound output switches to headphones, both paws lift two AirPods into the
    // ears; when it switches back to speakers, the paws take them out and tuck them away.
    enum EarbudPhase { case off, puttingOn, on, takingOff }
    struct EarbudPose {
        var inEar: CGFloat   // 0 = held in the paw, 1 = sitting in the ear
        var scale: CGFloat
        var alpha: CGFloat
    }
    private(set) var earbudPhase: EarbudPhase = .off
    private(set) var earbudProgress: CGFloat = 0   // 0...1 through the current gesture
    private var earbudPhaseStart: CFTimeInterval = 0
    private var headphonesConnected = false
    var headphonesPlaying = false
    private var musicNoteCooldown: CGFloat = 0.6
    static let earbudPutOnDuration: CFTimeInterval = 1.3
    static let earbudTakeOffDuration: CFTimeInterval = 1.15
    private(set) var leftPawTyping = false
    private(set) var rightPawTyping = false

    // Keycap glow & press depths
    var keyGlow: [PhysicalKey: CGFloat] = [:]
    var floatingKeycaps: [FloatingKeycap] = []
    var sparkles: [PurrSparkle] = []
    private var nextBadgeID = 1
    private var badgeCascadeIndex = 0
    private var lastBadgeTime: CFTimeInterval = 0

    // Time & blink
    private(set) var time: CGFloat = 0
    private(set) var tailPhase: CGFloat = 0
    private var nextBlinkTime: CGFloat = 3.2
    private var blinkProgress: CGFloat = 0 // 0 = open, 1 = closed
    private var isBlinking = false
    private var blinkTimer: CGFloat = 0

    // Petting state
    private(set) var petHeadIntensity: CGFloat = 0  // 0..1 -> happy closed lime lines
    private(set) var petBodyIntensity: CGFloat = 0  // 0..1 -> blissful half-squint
    private(set) var totalPetSessions: Int = UserDefaults.standard.integer(forKey: "Whisku.PetCount")
    private var petStrokeAccumulator: CGFloat = 0
    private var lastPetTime: CFTimeInterval = 0
    private var lastStrokeTime: CFTimeInterval = 0
    private var petStrokeStartTime: CFTimeInterval = 0
    /// The cat only starts reacting after this long of petting...
    static let petEngageDuration: CFTimeInterval = 1.0
    /// ...with at least this much cursor travel (canvas points; the head is ~96 wide),
    /// so a cursor that merely drifts onto the head doesn't count.
    static let petEngageDistance: CGFloat = 60
    /// Pauses up to this long (changing direction, lifting a finger off the trackpad)
    /// keep the petting progress; a longer pause starts over.
    static let petStrokeGap: CFTimeInterval = 0.6
    private var fastMoveStartTime: CFTimeInterval = 0
    private var lastFastMoveTime: CFTimeInterval = 0
    /// Seconds of continuous fast mouse movement before the pupils start turning round.
    static let huntArmDuration: CFTimeInterval = 0.8
    /// Slowdowns shorter than this (e.g. reversing direction while waving) keep the timer going.
    static let huntGap: CFTimeInterval = 0.25
    private var isCurrentlyPetting = false
    private var petCursorCanvasPos: CGPoint = .zero
    private var petSparkleCooldown: CGFloat = 0

    // Sleepy idle state
    private(set) var sleepiness: CGFloat = 0 // 0 = awake, 1 = napping

    // Grumpy tail: keep touching the tail for 3 s and the cat gets grumpy. First the tail flicks faster (a
    // warning), from 1.5 s the ears flatten, the eyes narrow and a 💢 appears, and at 3 s the tail tucks out
    // of sight for 6 s. While grumpy, petting doesn't make it close its eyes, but calms it down faster.
    static let grumpyAnnoyedAfter: CFTimeInterval = 1.5
    /// From here the tail lashes even faster and wider: the last warning.
    static let grumpyLastWarningAfter: CFTimeInterval = 2
    static let grumpyAfter: CFTimeInterval = 3
    static let grumpyDuration: CFTimeInterval = 6
    /// Seconds of grumpiness each second of petting takes away (on top of time passing).
    static let grumpyPetCalming: Double = 2
    private var tailTouchStart: CFTimeInterval = 0   // 0 = not being touched
    private var lastTailTouch: CFTimeInterval = 0
    private var demoTailUntil: CFTimeInterval = 0
    private(set) var grumpyUntil: CFTimeInterval = 0
    /// 0 = calm, 1 = warning (faster flicks), 2 = last warning (even faster, wider).
    private var tailWarning = 0
    /// 0…1: how hard the tail lashes (about half for the warning, all of it for the last warning).
    private(set) var tailLash: CGFloat = 0
    /// 0…1: flattened ears, narrowed eyes and the 💢.
    private(set) var angerLevel: CGFloat = 0
    /// 0 = tail out, 1 = tucked out of sight.
    private(set) var tailTuck: CGFloat = 0
    var isGrumpy: Bool { CACurrentMediaTime() < grumpyUntil }
    private var sleepZCooldown: CGFloat = 0

    // Recent key memory so fast single taps linger visibly (~140ms)
    private var recentLeftKey: (key: PhysicalKey, time: CFTimeInterval)?
    private var recentRightKey: (key: PhysicalKey, time: CFTimeInterval)?
    private var lastTypedPoint: CGPoint?

    // Computed eye closure (0 = wide open, 0.55 = half squint, 1 = fully closed)
    var effectiveEyeClosure: CGFloat {
        let petClose = max(petHeadIntensity * 1.0, petBodyIntensity * 0.62)
        let sleepClose = sleepiness * 0.92
        return min(1.0, max(max(blinkProgress, coverLevel), max(petClose, max(max(sleepClose, wakeDrowsy * 0.92), angerLevel * 0.42))))
    }

    /// True when eyes should draw the signature glowing lime horizontal closed-eye lines
    var isHappyClosedEyes: Bool {
        petHeadIntensity > 0.45 || isCheering
    }

    // MARK: - Mosquito (a visit while you're away: the cat watches it and swats twice)

    /// A mosquito that buzzes in from the left, circles the head, dodges two swats and leaves right.
    struct Mosquito {
        var age: CGFloat = 0
        var position: CGPoint
        let anchor: CGPoint          // head centre when it arrived
        var dodge: CGPoint = .zero
        var dodgeVelocity: CGPoint = .zero
        var fleeing = false          // you're back: it zips away early
        var fleeAge: CGFloat = 0
        var fleeFrom: CGPoint = .zero
        var facingLeft = false
        var tilt: CGFloat = 0
    }
    private(set) var mosquito: Mosquito?
    static let mosquitoFlight: CGFloat = 6.6
    /// Mosquito ages at which the cat swats: just before it passes the right, then the left side of
    /// the head (outside the silhouette, so a black paw stays visible).
    static let mosquitoSwatAges: [CGFloat] = [2.88, 3.88]
    static let mosquitoSwatDuration: CGFloat = 0.42
    /// 0 = not bothered, 1 = fully bothered (the head follows the mosquito).
    private(set) var mosquitoDisturb: CGFloat = 0
    private var swatStart: CGFloat?
    private var swatIsLeft = false
    /// The paw striking at the mosquito right now (true = left), for the renderer: that paw shows its palm.
    var swattingLeftPaw: Bool? { swatStart != nil && mosquito != nil ? swatIsLeft : nil }
    private var swatTarget: CGPoint = .zero
    private var swatsDone = 0
    private var mosquitoEarCooldown: CGFloat = 0

    // MARK: Grumpy tail

    /// The pointer moved over the tail. A pause longer than a stroke gap starts the 3 seconds over.
    func registerTailTouch(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        guard now >= grumpyUntil else { return }
        if now - lastTailTouch > CatPhysics.petStrokeGap { tailTouchStart = now }
        lastTailTouch = now
        sleepiness = 0
    }

    /// How long the tail has been touched without a break, or nil while it isn't (or the cat is already grumpy).
    func tailTouchHeld(at timestamp: CFTimeInterval? = nil) -> CFTimeInterval? {
        let now = timestamp ?? CACurrentMediaTime()
        guard tailTouchStart > 0, now >= grumpyUntil, now - lastTailTouch <= CatPhysics.petStrokeGap else { return nil }
        return now - tailTouchStart
    }

    /// A friend is touching this cat's tail from their screen (Cat Link), `held` seconds so far. The count follows
    /// theirs, so a network pause only delays the grumpy moment and never starts it over.
    func registerRemoteTailTouch(held: CFTimeInterval, at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        guard now >= grumpyUntil else { return }
        let start = now - max(0, held)
        if tailTouchStart == 0 || now - lastTailTouch > CatPhysics.petStrokeGap || start < tailTouchStart { tailTouchStart = start }
        lastTailTouch = now
        sleepiness = 0
    }

    /// Demo: as if the tail were touched for 3 seconds.
    func demoGrumpyTail(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        endDemo(now: now)
        tailTouchStart = now
        lastTailTouch = now
        demoTailUntil = now + Self.grumpyAfter + 0.1
    }

    private func updateGrumpyTail(now: CFTimeInterval, dt: CGFloat) {
        if now < demoTailUntil { lastTailTouch = now }
        let touching = tailTouchStart > 0 && now - lastTailTouch <= CatPhysics.petStrokeGap
        if !touching { tailTouchStart = 0 }
        let held = touching ? now - tailTouchStart : 0
        if held >= Self.grumpyAfter && now >= grumpyUntil {
            grumpyUntil = now + Self.grumpyDuration
            tailTouchStart = 0
            demoTailUntil = 0
            headOffsetY.velocity -= 30   // a little jolt
        }
        let grumpy = now < grumpyUntil
        tailWarning = touching && !grumpy ? (held >= Self.grumpyLastWarningAfter ? 2 : 1) : 0
        tailLash += ((tailWarning == 2 ? 1 : tailWarning == 1 ? 0.45 : 0) - tailLash) * min(1, dt * 6)
        let annoyed: CGFloat = grumpy ? 1 : max(0, min(1, CGFloat((held - Self.grumpyAnnoyedAfter) / 0.4)))
        angerLevel += (annoyed - angerLevel) * min(1, dt * 8)
        tailTuck = grumpy ? min(1, tailTuck + dt * 2.5) : max(0, tailTuck - dt * 2.0)
    }

    // MARK: Idle life: a ball of yarn, a mosquito, grooming, a yawn, and waking up from a long nap

    // While you're away, each pause gets one roll 15–28 s in: a ball of yarn (10%), a mosquito (5%) or one of the
    // five ways it grooms itself (15% together, 3% each), never two of them.
    // 5–15 s before the cat dozes off it may yawn: the longer you've worked since your last break, the more likely
    // (yawnChance). It dozes off 60 s after your last input (or the game of yarn). After 30–40 minutes asleep it wakes
    // up: a stretch and a big yawn, then it looks around for a minute (the same rolls again) and dozes off again. Any
    // key, mouse move or petting ends all of it at once.
    static let napWakeAfter: ClosedRange<Double> = 1800...2400
    static let wakeUpDuration: Double = 3.5        // stretch, then yawn, then eyes open
    static let lookAroundDuration: Double = 60
    static let yarnChanceWhenIdle = 0.1
    static let mosquitoChanceWhenIdle = 0.05
    static let groomChanceWhenIdle = 0.15
    static let yawnBeforeDoze: ClosedRange<Double> = 5...15   // how long before dozing off
    /// After a yawn, none for this long: a tired cat doesn't yawn in every pause.
    static let yawnRest: CFTimeInterval = 20 * 60
    static let idleYawnDuration: CGFloat = 1.9
    /// The cat dozes off this long after your last input (or the last game of yarn).
    static let dozeDelay: CFTimeInterval = 60

    struct YarnBall {
        var x: CGFloat = yarnOffstageX
        var spin: CGFloat = 0              // radians, from rolling
        var age: CGFloat = 0
        var escapeFrom: CGFloat? = nil     // set when you came back: it rolls away
        var escapeAge: CGFloat = 0
        var demo = false
        var y: CGFloat { CatPhysics.yarnY }
    }
    static let yarnRadius: CGFloat = 10.5
    static let yarnY: CGFloat = 230
    static let yarnOffstageX: CGFloat = 378
    static let yarnPlayDuration: CGFloat = 7.7
    /// The ball's script: rolls in, bat, hooked back, bat, hooked back, one big bat and it rolls away.
    private static let yarnMoves: [(from: CGFloat, to: CGFloat, x0: CGFloat, x1: CGFloat)] = [
        (0.0, 1.0, yarnOffstageX, 268), (1.6, 2.2, 268, 290), (3.0, 3.4, 290, 268),
        (4.2, 4.8, 268, 288), (5.6, 6.0, 288, 268), (6.6, 7.6, 268, yarnOffstageX + 4),
    ]
    /// The right paw's script (canvas points, nil = resting) for the bats and hooks above.
    private static let yarnPaw: [(t: CGFloat, p: CGPoint?)] = [
        (0, nil), (1.44, nil), (1.6, CGPoint(x: 254, y: 229)), (1.9, nil),
        (2.75, nil), (3.0, CGPoint(x: 293, y: 221)), (3.4, CGPoint(x: 271, y: 222)), (3.7, nil),
        (4.04, nil), (4.2, CGPoint(x: 254, y: 229)), (4.5, nil),
        (5.35, nil), (5.6, CGPoint(x: 291, y: 221)), (6.0, CGPoint(x: 271, y: 222)), (6.3, nil),
        (6.44, nil), (6.6, CGPoint(x: 254, y: 228)), (6.95, nil),
    ]

    private(set) var yarn: YarnBall?
    /// 0…1 poses of the wake-up.
    private(set) var stretchLevel: CGFloat = 0
    private(set) var yawnLevel: CGFloat = 0
    private var wakeDrowsy: CGFloat = 0
    var isYawning: Bool { yawnLevel > 0.3 }
    /// 0…1: playing with the yarn (the tail lifts out of the way of the batting paw).
    private(set) var playLevel: CGFloat = 0
    /// Set by the app: a Claude Code or break bubble is on screen (no yarn then).
    var bubblesShowing = false
    /// Set by the app: how long you've worked since your last break (the break reminder's clock).
    var workedHours = 0.0
    /// 10% when you've just started, 20% more for each hour of work, 50% at most.
    private var yawnChance: Double { min(0.5, 0.1 + 0.2 * workedHours) }

    private var idleSince: CFTimeInterval = -1     // the last activity time of this idle stretch
    private var napSince: CFTimeInterval = 0       // fully asleep since (0 = not asleep)
    private var napWakeAt: CFTimeInterval = 0
    private var wakeStart: CFTimeInterval = -100
    private var awakeUntil: CFTimeInterval = 0     // idle but awake (waking up, looking around) until
    private var yarnAt: CFTimeInterval = 0         // when the yarn rolls in this stretch (0 = not this time)
    private var yarnEnd: CFTimeInterval = 0
    private var mosquitoAt: CFTimeInterval = 0     // when a mosquito comes this stretch (0 = not this time)
    private var groomAt: CFTimeInterval = 0        // when the cat grooms itself this stretch (0 = not this time)
    private var yawnLead: Double?                  // yawn this long before dozing off (nil = not this time)
    private var keysHeld = false                   // a key is down (held keys aren't a pause)
    private var idleYawnStart: CFTimeInterval = -100
    private var yawnAgainAt: CFTimeInterval = 0    // no yawn of its own before this
    private var idleDemoUntil: CFTimeInterval = 0  // a Settings demo: moving the mouse doesn't end it
    private var demoStart: CFTimeInterval = -100   // when the last Settings demo began
    private var demoNapUntil: CFTimeInterval = 0
    private var lookAroundTarget = CGPoint.zero
    private var nextLookChange: CFTimeInterval = 0

    /// Demo: a ball of yarn rolls in now.
    func demoYarn(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        if isPlayingYarn { return }   // already on: starting over would make the ball jump
        endDemo(now: now)
        startYarn(now: now, demo: true)
    }

    /// Demo: the yawn before dozing off. It doesn't count for yawnRest, so a real one can still come.
    func demoYawn(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        if now < idleYawnStart + Double(Self.idleYawnDuration) { return }   // already on
        endDemo(now: now)
        idleYawnStart = now
        idleDemoUntil = now + Double(Self.idleYawnDuration)
    }

    /// Demo: a quick nap, then the cat wakes up (stretch and yawn) and looks around for a few seconds.
    func demoWakeUp(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        if now < demoNapUntil || now < wakeStart + Self.wakeUpDuration { return }   // already on
        endDemo(now: now)
        demoNapUntil = now + 1.8
        idleDemoUntil = demoNapUntil + Self.wakeUpDuration + 5
    }

    private func startYarn(now: CFTimeInterval, demo: Bool) {
        var ball = YarnBall()
        ball.demo = demo
        yarn = ball
        yarnEnd = now + Double(Self.yarnPlayDuration)
        if demo { idleDemoUntil = max(idleDemoUntil, yarnEnd) }
    }

    private func startWakeUp(now: CFTimeInterval, lookAround: Double) {
        wakeStart = now
        yawnAgainAt = now + Self.yawnRest
        awakeUntil = now + Self.wakeUpDuration + lookAround
        napSince = 0
        nextLookChange = now + Self.wakeUpDuration
        earTwitch.velocity += 20
        if lookAround > 20 { rollIdleMoments(at: now + Self.wakeUpDuration + Double.random(in: 10...min(40, lookAround - 10))) }
    }

    /// One roll for this stretch: the yarn, a mosquito or grooming at `time` (or nothing), and whether the cat yawns
    /// before it dozes off.
    private func rollIdleMoments(at time: CFTimeInterval) {
        let roll = Double.random(in: 0..<1)
        let yarnEnds = Self.yarnChanceWhenIdle, mosquitoEnds = yarnEnds + Self.mosquitoChanceWhenIdle
        yarnAt = roll < yarnEnds ? time : 0
        mosquitoAt = roll >= yarnEnds && roll < mosquitoEnds ? time : 0
        groomAt = roll >= mosquitoEnds && roll < mosquitoEnds + Self.groomChanceWhenIdle ? time : 0
        yawnLead = Double.random(in: 0..<1) < yawnChance ? Double.random(in: Self.yawnBeforeDoze) : nil
    }

    /// Any input: the idle habit ends, a new idle stretch starts and the nap clock starts over.
    private func resetIdleLife(lastActivity: CFTimeInterval) {
        idleSince = lastActivity
        napSince = 0
        endIdleHabits()
        if lastActivity > 0 { rollIdleMoments(at: lastActivity + Double.random(in: 15...28)) }
        else { yarnAt = 0; mosquitoAt = 0; groomAt = 0; yawnLead = nil }   // no input yet (just launched): nothing to wait from
    }

    /// Every demo in Settings › Fun does this first, so the cat shows one habit at a time.
    private func endDemo(now: CFTimeInterval) {
        endIdleHabits()
        demoStart = now
        sleepiness = 0
        idleDemoUntil = 0
        demoTyped = Self.demoTypingKeys.count
        demoKeysUntil = 0
        demoPetStart = 0
        coverDemoUntil = 0
        demoTailUntil = 0
        tailTouchStart = 0
        grumpyUntil = 0
        if demoEarbudsUntil > 0 && !headphonesConnected {   // gone at once: taking them out needs both paws for a second
            earbudPhase = .off
            earbudProgress = 0
        }
        demoEarbudsUntil = 0
    }

    /// The yarn rolls away, a mosquito zips off, and grooming, a yawn, a demo nap and waking up stop.
    private func endIdleHabits() {
        demoNapUntil = 0
        awakeUntil = 0
        wakeStart = -100
        idleYawnStart = -100
        yarnEnd = 0
        stopGrooming()
        if var ball = yarn, ball.escapeFrom == nil {
            ball.escapeFrom = ball.x
            ball.escapeAge = 0
            yarn = ball
        }
        if var m = mosquito, !m.fleeing {
            m.fleeing = true
            m.fleeFrom = m.position
            mosquito = m
            swatStart = nil
        }
    }

    /// Something else is going on: no yarn, mosquito, grooming or yawn starts now.
    private var idleMomentBlocked: Bool {
        keysHeld || wantsAttention || bubblesShowing || isCheering || isGrumpy || isEarbudGesture || mosquito != nil || yarn != nil || grooming != nil
            || sleepiness > 0.3 || angerLevel > 0.05 || coverLevel > 0.01 || stretchLevel > 0.001 || wakeDrowsy > 0.001
    }

    /// Sleep, waking up and the yarn. Returns whether the cat should be dozing now, and from when.
    private func updateIdleLife(now: CFTimeInterval, dt: CGFloat, lastActivity: CFTimeInterval, keysDown: Bool) {
        // A key ends a demo, but not the key that picked it in Settings: that one may still be down.
        let keyEndsDemo = keysDown && now >= demoStart + 0.3
        let demo = now < idleDemoUntil && !keyEndsDemo
        keysHeld = keysDown
        if lastActivity != idleSince && !demo { resetIdleLife(lastActivity: lastActivity) }
        if keyEndsDemo { idleDemoUntil = 0; demoNapUntil = 0 }

        // The demo nap ends with a wake-up.
        if demoNapUntil > 0 && now >= demoNapUntil {
            demoNapUntil = 0
            startWakeUp(now: now, lookAround: 5)
        }
        // A long nap ends with a wake-up.
        if sleepiness > 0.9 && demoNapUntil == 0 {
            if napSince == 0 {
                napSince = now
                napWakeAt = now + Double.random(in: Self.napWakeAfter)
            } else if now >= napWakeAt {
                startWakeUp(now: now, lookAround: Self.lookAroundDuration)
            }
        }
        // Time for the yarn, a mosquito or grooming?
        if yarnAt > 0 && now >= yarnAt {
            yarnAt = 0
            if !idleMomentBlocked { startYarn(now: now, demo: false) }
        }
        if mosquitoAt > 0 && now >= mosquitoAt {
            mosquitoAt = 0
            if !idleMomentBlocked && CatSettings.shared.mosquitoVisits { startMosquito() }
        }
        if groomAt > 0 && now >= groomAt {
            groomAt = 0
            if !idleMomentBlocked { startGrooming(.random(GroomingPlan.Move.allCases.randomElement()!)) }
        }

        // Wake-up poses, and a yawn of its own before dozing off.
        let wt = CGFloat(now - wakeStart)
        if wt >= 0 && wt < CGFloat(Self.wakeUpDuration) + 0.5 {
            stretchLevel = Self.smoothstep(0.2, 0.75, wt) * (1 - Self.smoothstep(1.35, 1.9, wt))
            yawnLevel = Self.smoothstep(1.45, 1.95, wt) * (1 - Self.smoothstep(2.75, 3.25, wt))
            wakeDrowsy = 1 - Self.smoothstep(3.0, 3.5, wt)
        } else {
            stretchLevel = 0; yawnLevel = 0; wakeDrowsy = 0
        }
        let yt = CGFloat(now - idleYawnStart)
        if yt >= 0 && yt < Self.idleYawnDuration {
            yawnLevel = max(yawnLevel, Self.smoothstep(0, 0.5, yt) * (1 - Self.smoothstep(Self.idleYawnDuration - 0.5, Self.idleYawnDuration, yt)))
        }

        // The ball rolls along its script, or away when you're back.
        if var ball = yarn {
            ball.age += dt
            let oldX = ball.x
            if let from = ball.escapeFrom {
                ball.escapeAge += dt
                let u = min(1, ball.escapeAge / 0.8)
                ball.x = from + (Self.yarnOffstageX + 4 - from) * u * u
            } else {
                ball.x = Self.yarnScriptX(age: ball.age)
            }
            ball.spin += (ball.x - oldX) / Self.yarnRadius
            let done = ball.escapeFrom != nil ? ball.escapeAge >= 0.8 : ball.age >= Self.yarnPlayDuration
            yarn = done ? nil : ball
            if done { yarnEnd = min(yarnEnd, now) }
        }
        playLevel += ((isPlayingYarn ? 1 : 0) - playLevel) * min(1, dt * 4)
        updateGrooming(now: now, dt: dt)
    }

    static func yarnScriptX(age: CGFloat) -> CGFloat {
        var x = yarnOffstageX
        for m in yarnMoves {
            if age < m.from { break }
            let u = min(1, (age - m.from) / (m.to - m.from))
            let last = m.x1 > yarnOffstageX
            let eased = last ? u * u * (3 - 2 * u) : 1 - (1 - u) * (1 - u) * (1 - u)   // the last roll speeds up and away
            x = m.x0 + (m.x1 - m.x0) * eased
        }
        return x
    }

    /// Where the right paw should be while playing (nil = its usual place).
    private func yarnPawTarget() -> CGPoint? {
        guard let ball = yarn, ball.escapeFrom == nil else { return nil }
        let t = ball.age
        let keys = Self.yarnPaw
        guard let i = keys.lastIndex(where: { $0.t <= t }), i + 1 < keys.count else { return nil }
        let a = keys[i], b = keys[i + 1]
        if a.p == nil && b.p == nil { return nil }
        let rest = CatPhysics.rightPawRest
        let pa = a.p ?? rest, pb = b.p ?? rest
        let u = Self.smoothstep(0, 1, (t - a.t) / (b.t - a.t))
        return CGPoint(x: pa.x + (pb.x - pa.x) * u, y: pa.y + (pb.y - pa.y) * u)
    }

    /// Looking at the ball, or around the room after waking up (nil = the usual cursor/key look).
    private func idleLook(now: CFTimeInterval, eyeOrigin: CGPoint) -> CGPoint? {
        if let ball = yarn, ball.escapeFrom == nil, ball.x < Self.yarnOffstageX - 6 {
            return CGPoint(x: max(-1, min(1, (ball.x - eyeOrigin.x) / 95)),
                           y: max(-1, min(1, (ball.y - eyeOrigin.y) / 110)))
        }
        let lookingAround = now >= wakeStart + Self.wakeUpDuration - 0.2 && now < awakeUntil
        guard lookingAround else { return nil }
        if now >= nextLookChange {
            lookAroundTarget = CGPoint(x: CGFloat.random(in: -0.8...0.8), y: CGFloat.random(in: -0.35...0.25))
            nextLookChange = now + Double.random(in: 2.2...4.5)
            earTwitch.velocity += CGFloat.random(in: -14...14)
        }
        return lookAroundTarget
    }

    var isPlayingYarn: Bool { yarn != nil && yarn?.escapeFrom == nil }

    /// Stretching paws reach forward over the keys; while playing, the right paw bats the ball.
    private func applyIdleLifePaws() {
        guard !isEarbudGesture else { return }
        if stretchLevel > 0.001 && !leftPawTyping && !rightPawTyping {
            func reach(_ rest: CGPoint, _ far: CGPoint) -> CGPoint {
                CGPoint(x: rest.x + (far.x - rest.x) * stretchLevel, y: rest.y + (far.y - rest.y) * stretchLevel)
            }
            leftPaw.target = reach(CatPhysics.leftPawRest, CGPoint(x: 147, y: 262))
            rightPaw.target = reach(CatPhysics.rightPawRest, CGPoint(x: 221, y: 262))
            leftPawOnMouse = false
        }
        if !rightPawTyping && !wantsAttention, let p = yarnPawTarget() {
            rightPaw.target = p
        }
    }

    // MARK: Grooming

    /// The session going on: its plan (GroomingPlan) and how far into it the cat is.
    private(set) var grooming: (plan: GroomingPlan, age: CGFloat)?
    private(set) var groomPose = GroomPose()
    /// The eyes closing to a round arc, and the ear under the paw: springs, so they never jump.
    private var groomEyes = Spring1D(0), groomEar = Spring1D(0)

    /// 0…1: how far the eyes are closed for grooming.
    var groomEyeClosure: CGFloat { max(0, min(1, groomEyes.value)) }
    /// 0…1: how far a paw is raised to groom.
    func groomRaise(isLeft: Bool) -> CGFloat { (groomPose.side < 0) == isLeft ? groomPose.raise : 0 }
    /// How much more an ear is folded, under the paw that wipes over it.
    func groomEarPress(isLeft: Bool) -> CGFloat { (groomPose.side < 0) == isLeft ? groomEar.value : 0 }

    /// If the cat is still grooming, it gets out of that pose first (updateGrooming).
    func startGrooming(_ plan: GroomingPlan) { grooming = (plan, 0) }

    private func stopGrooming() { grooming = nil }

    private var groomDemo = 0

    /// Demo: each press shows the next of the five.
    func demoGrooming(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        let moves = GroomingPlan.Move.allCases, plan = GroomingPlan.random(moves[groomDemo % moves.count])
        groomDemo += 1
        endDemo(now: now)
        startGrooming(plan)
        idleDemoUntil = now + 1 + Double(plan.duration)   // 1: it waits for the habit before it to fade
    }

    private func updateGrooming(now: CFTimeInterval, dt: CGFloat) {
        // These start without a key or a mouse move, or during the demo. A demo that hasn't begun waits for them
        // to fade, but not longer than the demo would take.
        let busy = wantsAttention || isCheering || isEarbudGesture || angerLevel > 0.05 || coverLevel > 0.01
            || petHeadIntensity > 0.2 || petBodyIntensity > 0.2
        if busy, let g = grooming, g.age > 0 || now >= idleDemoUntil { stopGrooming() }
        if let g = grooming, g.age > 0 || (!busy && groomPose.level == 0 && groomPose.raise == 0) {
            let age = g.age + dt
            grooming = age < g.plan.duration ? (g.plan, age) : nil
        }
        if let g = grooming, g.age > 0 {
            groomPose = g.plan.pose(at: g.age)
        } else {   // stopped, or the next one is waiting: out of the pose in a moment
            groomPose.level = max(0, groomPose.level - dt * 7)
            groomPose.raise = max(0, groomPose.raise - dt * 7)
            groomPose.tongue = max(0, groomPose.tongue - dt * 14)
            groomPose.eyes = 0; groomPose.ear = 0
        }
        groomEyes.target = groomPose.eyes
        groomEyes.step(dt: dt, stiffness: 340, damping: 36)   // open again within 0.3 s; any stiffer is unstable at 25 fps
        groomEar.target = groomPose.ear
        groomEar.step(dt: dt, stiffness: 300, damping: 17)   // springs back with a small wobble
    }

    /// Where the raised paw goes. It waits still by the mouth for the head to lick it; then it goes up past the cheek to
    /// the foot of the ear, and comes down another way, close over the eye.
    private var groomPawPoint: CGPoint {
        let side = groomPose.side, isLeft = side < 0
        let seat = CatPhysics.seatAnchor.x + bodyShiftX.value
        let mouth = CGPoint(x: seat + side * (13 + groomPose.spot), y: 161 - groomPose.spot * 1.5)
        guard groomPose.reach > 0 else { return mouth }
        let foot = earFootPoint(isLeft: isLeft), eye = eyeCanvasPoint(isLeft: isLeft)
        let ear = CGPoint(x: foot.x + side * 3, y: foot.y)
        func curve(_ a: CGPoint, _ b: CGPoint, _ c: CGPoint, _ t: CGFloat) -> CGPoint {
            let u = 1 - t
            return CGPoint(x: u * u * a.x + 2 * u * t * b.x + t * t * c.x, y: u * u * a.y + 2 * u * t * b.y + t * t * c.y)
        }
        return groomPose.wipe > 0
            ? curve(ear, CGPoint(x: eye.x - side * 5, y: eye.y + 2), mouth, groomPose.wipe)
            : curve(mouth, CGPoint(x: ear.x + side * 12, y: 148), ear, groomPose.reach)
    }

    /// The middle of an ear's base, a little up the ear.
    private func earFootPoint(isLeft: Bool) -> CGPoint {
        let e = earCornersNow(isLeft: isLeft)
        func at(_ inner: CGFloat, _ outer: CGFloat, _ tip: CGFloat) -> CGFloat { inner * 0.4 + outer * 0.45 + tip * 0.15 }
        return headCanvasPoint(x: at(e.inner.x, e.outer.x, e.tip.x), y: at(e.inner.y, e.outer.y, e.tip.y), z: at(e.inner.z, e.outer.z, e.tip.z))
    }

    /// The tip of the tongue: it lies on the fur it licks (the paw, or a spot on the chest) and is drawn along it, while
    /// the head moves up ahead of it.
    var groomTongueTip: CGPoint {
        let mouth = mouthCanvasPoint, side = groomPose.side, isLeft = side < 0
        let fur: CGPoint
        if groomPose.raise > 0 {
            let paw = isLeft ? leftPaw.point : rightPaw.point
            fur = CGPoint(x: paw.x - side * 3, y: paw.y - 5.5 - groomPose.stroke * 2)
        } else {
            fur = CGPoint(x: CatPhysics.seatAnchor.x + bodyShiftX.value + side * (11 + groomPose.spot * 3),
                          y: 192 - groomPose.stroke * 9)
        }
        let dx = fur.x - mouth.x, dy = fur.y - mouth.y, length = max(0.001, hypot(dx, dy))
        let reach = min(12, length) / length * groomPose.tongue
        return CGPoint(x: mouth.x + dx * reach, y: mouth.y + dy * reach)
    }

    private func applyGroomingPaw() {
        guard grooming != nil else { return }
        if leftPawOnMouse {   // only in a demo, which a mouse move doesn't end: the paw stays off the mouse
            leftPaw.target = CatPhysics.leftPawRest
            leftPawOnMouse = false
        }
        guard groomPose.raise > 0.001 else { return }
        let isLeft = groomPose.side < 0
        guard !(isLeft ? leftPawTyping : rightPawTyping) else { return }
        let rest = isLeft ? CatPhysics.leftPawRest : CatPhysics.rightPawRest, p = groomPawPoint
        let target = CGPoint(x: rest.x + (p.x - rest.x) * groomPose.raise, y: rest.y + (p.y - rest.y) * groomPose.raise)
        if isLeft { leftPaw.target = target; leftPawOnMouse = false } else { rightPaw.target = target }
    }

    // MARK: Demos (Settings › Fun): show a habit on demand

    private var demoKeys: [PhysicalKey] = []
    private var demoKeysUntil: CFTimeInterval = 0

    /// Three keys held at once for a moment: one under each paw, and the hind foot on the third.
    func demoFoot(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        endDemo(now: now)
        let keys: [PhysicalKey] = [.a, .d, .j]
        for key in keys { triggerKeyDown(key, at: now) }
        demoKeys = keys
        demoKeysUntil = now + 1.6
    }

    /// Ten quick keys, one after the other.
    func demoTyping(at timestamp: CFTimeInterval? = nil) {
        demoTypingStart = timestamp ?? CACurrentMediaTime()
        endDemo(now: demoTypingStart)
        demoTyped = 0
    }
    private static let demoTypingKeys: [PhysicalKey] = [.w, .a, .s, .d, .f, .j, .o, .e, .space, .leftShift]
    private var demoTypingStart: CFTimeInterval = 0
    private var demoTyped = demoTypingKeys.count   // how many of them it has pressed

    /// About 2.5 seconds of stroking the cat's head, so it closes its eyes.
    func demoPetting(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        endDemo(now: now)
        demoPetStart = now
    }
    private var demoPetStart: CFTimeInterval = 0

    /// Headphones "connected" and music playing for a moment: the cat puts its AirPods in, wears them for
    /// 3 seconds, then takes them out again (or keeps them, if real headphones are connected).
    /// The demo has its own clock and never touches the real headphone state: it used to save and restore
    /// that state, so clicking the demo again within 4 seconds "restored" the demo's pretend headphones, and
    /// the cat kept its AirPods on for good.
    func demoEarbuds(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        if now < demoEarbudsUntil || isEarbudGesture { return }   // already on
        endDemo(now: now)
        demoEarbudsUntil = now + CatPhysics.earbudPutOnDuration + 3
    }
    private var demoEarbudsUntil: CFTimeInterval = 0

    /// Settings demo: a mosquito visits now (moving the mouse doesn't send it away).
    func summonMosquito(now: CFTimeInterval = CACurrentMediaTime()) {
        if let m = mosquito, !m.fleeing { return }   // already on: starting over would make it jump
        endDemo(now: now)
        startMosquito()
        idleDemoUntil = now + Double(Self.mosquitoFlight) + 0.5
    }

    private func startMosquito() {
        mosquito = Mosquito(position: CGPoint(x: -14, y: headCenter.y - 58), anchor: headCenter)
    }

    static func mosquitoPath(age t: CGFloat, anchor hc: CGPoint) -> CGPoint {
        let start = CGPoint(x: -14, y: hc.y - 58)
        let exit = CGPoint(x: 374, y: hc.y - 82)
        let c = CGPoint(x: hc.x, y: hc.y - 24)
        func orbit(_ a: CGFloat) -> CGPoint { CGPoint(x: c.x + cos(a) * 80, y: c.y + sin(a) * 34) }
        let a0 = CGFloat.pi, a1 = CGFloat.pi + 2 * .pi * 1.4   // left of the head, over the top, 1.4 turns
        func lerp(_ p: CGPoint, _ q: CGPoint, _ u: CGFloat) -> CGPoint { CGPoint(x: p.x + (q.x - p.x) * u, y: p.y + (q.y - p.y) * u) }
        let base: CGPoint
        if t < 2.0 {
            base = lerp(start, orbit(a0), smoothstep(0, 1, t / 2.0))
        } else if t < 4.8 {
            base = orbit(a0 + (a1 - a0) * (t - 2.0) / 2.8)
        } else {
            let u = min(1, (t - 4.8) / 1.8)
            base = lerp(orbit(a1), exit, u * u)
        }
        return CGPoint(x: base.x + sin(t * 13) * 2.2, y: base.y + sin(t * 9.3) * 3.4)
    }

    private func updateMosquito(dt: CGFloat) {
        if var m = mosquito {
            let previous = m.position
            m.age += dt
            if m.fleeing {
                m.fleeAge += dt
                m.position = CGPoint(x: m.fleeFrom.x + m.fleeAge * 230, y: m.fleeFrom.y - m.fleeAge * 95 + sin(m.age * 11) * 2)
            } else {
                m.dodge.x += m.dodgeVelocity.x * dt
                m.dodge.y += m.dodgeVelocity.y * dt
                m.dodgeVelocity.x *= max(0, 1 - dt * 3)
                m.dodgeVelocity.y *= max(0, 1 - dt * 3)
                m.dodge.x *= max(0, 1 - dt * 0.9)
                m.dodge.y *= max(0, 1 - dt * 0.9)
                let path = CatPhysics.mosquitoPath(age: m.age, anchor: m.anchor)
                m.position = CGPoint(x: path.x + m.dodge.x, y: path.y + m.dodge.y)
            }
            let vx = (m.position.x - previous.x) / max(dt, 0.001), vy = (m.position.y - previous.y) / max(dt, 0.001)
            if abs(vx) > 8 { m.facingLeft = vx < 0 }
            m.tilt += (max(-0.5, min(0.5, vy / 160)) - m.tilt) * min(1, dt * 8)

            if !m.fleeing {
                // Swat at it when it is beside the head; it dodges up and away at the last moment.
                if swatsDone < CatPhysics.mosquitoSwatAges.count, m.age >= CatPhysics.mosquitoSwatAges[swatsDone], swatStart == nil {
                    swatStart = m.age
                    swatIsLeft = m.position.x < headCenter.x
                    let hc = headCenter
                    swatTarget = CGPoint(x: max(hc.x - 82, min(hc.x + 82, m.position.x + (swatIsLeft ? -6 : 6))), y: max(hc.y - 50, m.position.y))
                    swatsDone += 1
                }
                if let st = swatStart {
                    let p = (m.age - st) / CatPhysics.mosquitoSwatDuration
                    if p >= 0.42 && p - dt / CatPhysics.mosquitoSwatDuration < 0.42 {
                        m.dodgeVelocity = CGPoint(x: (swatIsLeft ? -1 : 1) * 55, y: -120)
                        earTwitch.velocity += 30
                    }
                    if p >= 1 { swatStart = nil }
                }
            }
            let nearHead = hypot(m.position.x - headCenter.x, m.position.y - headCenter.y) < 110
            if nearHead && !m.fleeing {
                mosquitoEarCooldown -= dt
                if mosquitoEarCooldown <= 0 {
                    mosquitoEarCooldown = .random(in: 0.22...0.55)
                    earTwitch.velocity += .random(in: -34...34)
                }
            }
            let gone = m.position.x > 380 || m.position.y < -30 || (!m.fleeing && m.age >= CatPhysics.mosquitoFlight)
            mosquito = gone ? nil : m
            if gone {
                swatsDone = 0
                swatStart = nil
            }
            // Bothered from the moment it gets close until a little after it leaves.
            if !m.fleeing && m.age > 1.1 { mosquitoDisturb = min(1, mosquitoDisturb + dt * 2.2) }
        } else {
            mosquitoDisturb = max(0, mosquitoDisturb - dt * 0.4)
        }
        if mosquito?.fleeing == true { mosquitoDisturb = max(0, mosquitoDisturb - dt * 2) }
    }

    /// The paw on the mosquito's side strikes at where it was, then returns.
    private func applyMosquitoSwat() {
        guard let st = swatStart, let m = mosquito, !isEarbudGesture else { return }
        let p = (m.age - st) / CatPhysics.mosquitoSwatDuration
        let target = p < 0.55 ? swatTarget : (swatIsLeft ? CatPhysics.leftPawRest : CatPhysics.rightPawRest)
        if swatIsLeft {
            leftPaw.target = target
            leftPawTyping = false
            leftPawOnMouse = false
        } else {
            rightPaw.target = target
            rightPawTyping = false
        }
    }

    // MARK: - Claude Code reactions

    /// When the last "done" cheer started (two happy hops with ^^ eyes).
    private var cheerStart: CFTimeInterval = -100
    private var cheerHopsDone = 2
    private var cheerClock: CFTimeInterval = 0
    var isCheering: Bool { cheerClock - cheerStart < 1.15 }
    /// A Claude Code session is waiting for an approval: look at the viewer and tap the screen.
    var wantsAttention = false
    private var attentionClock: CGFloat = 0

    /// A Claude Code session finished.
    func cheer() {
        cheerStart = cheerClock
        cheerHopsDone = 0
        sleepiness = 0
        let hc = headCenter
        for dx in [-34, 30] as [CGFloat] {
            sparkles.append(PurrSparkle(position: CGPoint(x: hc.x + dx, y: hc.y - 40),
                                        velocity: CGPoint(x: dx * 0.5, y: -26), lifetime: 1.2, isSleepZ: false))
        }
    }

    /// Hops (head bounce + squash), then the attention paw tap. Runs after the normal limb targets.
    private func updateClaudeReactions(now: CFTimeInterval, dt: CGFloat) {
        cheerClock = now
        let ct = now - cheerStart
        if cheerHopsDone < 2 && ct >= Double(cheerHopsDone) * 0.42 {
            cheerHopsDone += 1
            headOffsetY.velocity -= 300
            bodySquash.velocity += 2.2
            earTwitch.velocity += 28
        }

        guard wantsAttention else { attentionClock = 0; return }
        attentionClock += dt
        sleepiness = 0
        // Every 2.4 s: raise the viewer's-right paw out beside the body and wave it ("hey, over here!").
        let cycle = attentionClock.truncatingRemainder(dividingBy: 2.4)
        if cycle < 1.2 && !rightPawTyping && !isEarbudGesture {
            let lift = CatPhysics.smoothstep(0, 0.22, cycle) * (1 - CatPhysics.smoothstep(0.98, 1.2, cycle))
            let wave = sin(max(0, cycle - 0.22) * 2 * .pi / 0.38) * (cycle > 0.22 && cycle < 0.98 ? 1 : 0)
            let rest = CatPhysics.rightPawRest
            let raised = CGPoint(x: headCenter.x + 60 + wave * 7, y: 146 - abs(wave) * 5)
            rightPaw.target = CGPoint(x: rest.x + (raised.x - rest.x) * lift, y: rest.y + (raised.y - rest.y) * lift)
            if cycle < 0.05 { earTwitch.velocity += 18 }
        }
    }

    var isBlissfulSquint: Bool {
        petBodyIntensity > 0.35 && !isHappyClosedEyes
    }

    // MARK: - Password fields: covering its eyes

    /// Set by the app while a password field has focus (macOS Secure Input, Windows UI Automation). The cat
    /// then ignores every key (no paw on the key, no glow, no bubble), so nothing on screen hints at what's
    /// typed, and it covers its eyes with both paws.
    var passwordFocused = false
    /// 0…1: both paws over the eyes.
    private(set) var coverLevel: CGFloat = 0
    private var coverSpring = Spring1D(0)
    private var passwordSince: CFTimeInterval = 0
    private var coverDemoUntil: CFTimeInterval = 0
    /// Some apps leave Secure Input on (Terminal's Secure Keyboard Entry, a stuck password manager), so
    /// the paws come down after this long. Keys stay hidden for as long as the field has focus.
    static let coverEyesMaxDuration: CFTimeInterval = 60
    /// Keys are hidden from the cat right now.
    var hidesKeys: Bool { passwordFocused }

    /// Demo: the cat covers its eyes for a few seconds.
    func demoCoverEyes(at timestamp: CFTimeInterval? = nil) {
        let now = timestamp ?? CACurrentMediaTime()
        endDemo(now: now)
        coverDemoUntil = now + 3.5
        earTwitch.velocity += 14
    }

    private func updateCoverEyes(now: CFTimeInterval, dt: CGFloat) {
        if passwordFocused {
            if passwordSince == 0 {
                passwordSince = now
                sleepiness = 0
                earTwitch.velocity += 14
            }
        } else {
            passwordSince = 0
        }
        let covering = (passwordFocused && now - passwordSince < Self.coverEyesMaxDuration) || now < coverDemoUntil
        coverSpring.target = covering ? 1 : 0
        coverSpring.step(dt: dt, stiffness: 150, damping: 19)
        coverLevel = max(0, min(1, coverSpring.value))
    }

    /// Both paws rise to the eyes (after every other paw target, so it wins).
    private func applyCoverEyesPaws() {
        let c = coverLevel
        guard c > 0.001 else { return }
        let l = coverPawPoint(isLeft: true), r = coverPawPoint(isLeft: false)
        let lt = leftPaw.target, rt = rightPaw.target
        leftPaw.target = CGPoint(x: lt.x + (l.x - lt.x) * c, y: lt.y + (l.y - lt.y) * c)
        rightPaw.target = CGPoint(x: rt.x + (r.x - rt.x) * c, y: rt.y + (r.y - rt.y) * c)
        leftPawTyping = false
        leftPawOnMouse = false
        rightPawTyping = false
    }

    /// Where a paw rests while covering: on the inner half of its eye, so the closed eye peeks out beside it.
    func coverPawPoint(isLeft: Bool) -> CGPoint {
        let e = eyeCanvasPoint(isLeft: isLeft)
        return CGPoint(x: e.x + (isLeft ? 2 : -2), y: e.y + 1.5)
    }

    /// Canvas point at the middle of an eye, as CatRenderer.drawEye3D places it.
    func eyeCanvasPoint(isLeft: Bool) -> CGPoint { headCanvasPoint(x: isLeft ? -17.2 : 17.2, y: -2, z: 27.5) }

    /// Canvas point just under the mouth, where the tongue comes out.
    var mouthCanvasPoint: CGPoint { headCanvasPoint(x: 0, y: 13, z: 29) }

    /// Canvas point of a spot on the head (head-local 3D), following its turn, nod and tilt.
    private func headCanvasPoint(x: CGFloat, y: CGFloat, z: CGFloat) -> CGPoint {
        let p = CatRenderer.projectHead3D(x: x, y: y, z: z, yawRad: headYaw.value * 0.5, pitchRad: headPitch.value * 0.36).pt
        let a = headTilt.value, hc = headCenter
        return CGPoint(x: hc.x + p.x * cos(a) - p.y * sin(a), y: hc.y + p.x * sin(a) + p.y * cos(a))
    }

    // MARK: - Input Hooks

    func triggerKeyDown(_ key: PhysicalKey, at timestamp: CFTimeInterval? = nil) {
        guard !hidesKeys else { return }   // a password field: the cat doesn't see which key
        let now = timestamp ?? CACurrentMediaTime()
        let vk = key.visualKey
        keyGlow[vk] = 1.0

        let pt = KeyboardLayout.canvasPoint(for: vk)
        lastTypedPoint = pt

        // Snap memory to the appropriate paw with lively bounce velocity
        let active = externalActiveKeys ?? InputEngine.shared.activeKeys
        let leftHeld = active.contains { $0.prefersLeftPaw }
        let rightHeld = active.contains { !$0.prefersLeftPaw }

        if key.prefersLeftPaw {
            recentLeftKey = (vk, now)
            leftPaw.y.velocity -= 180
        } else if !rightHeld || !leftHeld {
            recentRightKey = (vk, now)
            rightPaw.y.velocity -= 180
        } else {
            recentRightKey = (vk, now)
            rightPaw.y.velocity -= 180
        }

        // Expressive micro-reactions
        bodySquash.velocity -= 1.3
        earTwitch.velocity += (key.prefersLeftPaw ? -3.8 : 3.8)
        headTilt.velocity += (key.prefersLeftPaw ? -1.4 : 1.4)
        pupilScale.target = 1.16

        // Wake up immediately
        sleepiness = 0

        // Spawn floating keycap badge
        if showsKeyBadges && CatSettings.shared.showKeyBadges {
            spawnFloatingKeycap(label: key.badgeLabel, near: pt, now: now)
        }
    }

    func triggerMouseClick(button: Int, isDown: Bool) {
        sleepiness = 0
        if isDown {
            let now = CACurrentMediaTime()
            if button == 0 {
                mousePressLeft.target = 1.0
                leftPaw.y.velocity += 130
            } else {
                mousePressRight.target = 1.0
                leftPaw.y.velocity += 110
            }
            pupilScale.target = 1.12
            earTwitch.velocity -= 2.2
            if CatSettings.shared.showMouseBadges {
                let label = button == 0 ? Loc.left : (button == 1 ? Loc.right : Loc.middle)
                let pt = CGPoint(
                    x: CatPhysics.mouseBaseCenter.x + mouseOffset.point.x,
                    y: CatPhysics.mouseBaseCenter.y + mouseOffset.point.y - 6
                )
                spawnFloatingKeycap(label: label, near: pt, now: now)
            }
        } else {
            if button == 0 { mousePressLeft.target = 0 }
            else { mousePressRight.target = 0 }
        }
    }

    /// Scrolling: the paw on the mini mouse reaches onto the wheel and flicks it a little.
    func triggerScroll(delta: CGFloat, at timestamp: CFTimeInterval? = nil) {
        guard delta != 0 else { return }
        sleepiness = 0
        let now = timestamp ?? CACurrentMediaTime()
        // A new scroll gesture pops a Loc.wheel badge, like clicks pop Loc.left/Loc.right.
        if now - lastScrollTime > 0.6 && CatSettings.shared.showMouseBadges {
            let pt = CGPoint(x: CatPhysics.mouseBaseCenter.x + mouseOffset.point.x,
                             y: CatPhysics.mouseBaseCenter.y + mouseOffset.point.y - 6)
            spawnFloatingKeycap(label: Loc.wheel, near: pt, now: now)
        }
        lastScrollTime = now
        // Roll the wheel's stripes. Each step stays under half the stripe spacing (2.8),
        // otherwise fast scrolling makes the stripes appear to crawl backward.
        wheelPhase += max(-1.1, min(1.1, delta * 0.25))
        // Advance the paw's rubbing stroke along the wheel (direction follows the scroll).
        let step = min(0.55, 0.12 + abs(delta) * 0.05)
        scrollStrokePhase += delta > 0 ? step : -step
    }

    /// Called by the overlay window when cursor strokes across the cat's head or body.
    /// A small floating symbol above the head (e.g. ♥ when a friend pets this cat from afar).
    func spawnFloatingNote(_ note: String) {
        let hc = headCenter
        sparkles.append(PurrSparkle(position: CGPoint(x: hc.x + CGFloat.random(in: -30...22), y: hc.y - 58),
                                    velocity: CGPoint(x: CGFloat.random(in: -8...8), y: -22),
                                    lifetime: 1.6, isSleepZ: false, note: note))
    }

    /// The sound output switched to headphones (true) or back to speakers (false).
    /// `animated: false` (at launch) just shows the final state without the paw gesture.
    func setHeadphonesConnected(_ connected: Bool, animated: Bool = true) {
        headphonesConnected = connected
        if !animated {
            earbudPhase = connected && CatSettings.shared.earbudAnimation ? .on : .off
            earbudProgress = 0
        }
    }

    var isEarbudGesture: Bool { earbudPhase == .puttingOn || earbudPhase == .takingOff }

    /// Where each AirPod should be drawn, or nil when the cat has none.
    var earbudPose: EarbudPose? {
        let u = earbudProgress
        switch earbudPhase {
        case .off:
            return nil
        case .on:
            return EarbudPose(inEar: 1, scale: 1, alpha: 1)
        case .puttingOn:
            // Pop into the paws, carried up, pressed into the ears around u = 0.40...0.52.
            let pop = u < 0.16 ? CatPhysics.easeOutBack(u / 0.16) : 1
            return EarbudPose(inEar: CatPhysics.smoothstep(0.40, 0.52, u), scale: pop, alpha: min(1, u / 0.06))
        case .takingOff:
            // Grabbed around u = 0.34...0.46, pulled out, then shrink away as the paws go back down.
            let away = 1 - CatPhysics.smoothstep(0.62, 0.88, u)
            return EarbudPose(inEar: 1 - CatPhysics.smoothstep(0.34, 0.46, u), scale: 0.35 + away * 0.65, alpha: away)
        }
    }

    /// Head center in canvas space (shared with the renderer so paws and AirPods track the head).
    var headCenter: CGPoint {
        let breath = sin(time * 2.1) * 1.6
        return CGPoint(
            x: CatPhysics.seatAnchor.x + bodyShiftX.value + bodyTilt.value * 36 + headYaw.value * 7.5,
            y: 126 + headOffsetY.value + headPitch.value * 4.8 + breath * 1.1
        )
    }

    /// Canvas point where an AirPod sits: in the ear opening (the lower middle of the ear triangle,
    /// just above where it meets the head), following the 2.5D head turn.
    func earbudAnchor(isLeft: Bool) -> CGPoint { earbudAnchor3D(isLeft: isLeft).pt }

    /// Same, plus depth: z < 0 means the bud has turned to the far side of the head.
    /// The bud is a fixed blend of the ear's corners (inner base, outer base, tip), so it stays inside
    /// the ear as it folds back during petting or twitches.
    func earbudAnchor3D(isLeft: Bool) -> (pt: CGPoint, z: CGFloat) {
        let e = earCornersNow(isLeft: isLeft)
        let (wi, wo, wt): (CGFloat, CGFloat, CGFloat) = (0.30, 0.216, 0.484)   // = (±23, -31) at rest
        let p = CatRenderer.projectHead3D(x: wi * e.inner.x + wo * e.outer.x + wt * e.tip.x,
                                          y: wi * e.inner.y + wo * e.outer.y + wt * e.tip.y,
                                          z: wi * e.inner.z + wo * e.outer.z + wt * e.tip.z,
                                          yawRad: headYaw.value * 0.50, pitchRad: headPitch.value * 0.36)
        let c = cos(headTilt.value), s = sin(headTilt.value)
        let hc = headCenter
        return (CGPoint(x: hc.x + p.pt.x * c - p.pt.y * s, y: hc.y + p.pt.x * s + p.pt.y * c), p.z)
    }

    /// How far the ear leans away from its resting angle; the in-ear bud tilts with it.
    func earbudLean(isLeft: Bool) -> CGFloat {
        earCornersNow(isLeft: isLeft).angle - (isLeft ? -0.06 : 0.06)
    }

    /// Same inputs as the renderer's ear drawing (see CatRenderer.drawEarsLayer).
    private func earCornersNow(isLeft: Bool) -> (inner: CatRenderer.EarPoint, outer: CatRenderer.EarPoint, tip: CatRenderer.EarPoint, angle: CGFloat) {
        let twitch = earTwitch.value * 0.045
        return CatRenderer.earCorners(isLeft: isLeft, fold: earFold.value + groomEarPress(isLeft: isLeft) * 0.8, twitch: isLeft ? twitch : -twitch,
                                       flat: max(angerLevel, groomEarPress(isLeft: isLeft) * 0.4))
    }

    /// An AirPod held in a paw sits at the paw's inner top, so the paw stays outside the bud
    /// (and the raised arm stays clear of the eyes).
    static func earbudHoldOffset(isLeft: Bool) -> CGPoint { CGPoint(x: isLeft ? 8 : -8, y: -5) }

    static func smoothstep(_ a: CGFloat, _ b: CGFloat, _ x: CGFloat) -> CGFloat {
        let t = max(0, min(1, (x - a) / (b - a)))
        return t * t * (3 - 2 * t)
    }

    static func easeOutBack(_ x: CGFloat) -> CGFloat {
        let t = max(0, min(1, x)) - 1
        return 1 + 2.4 * t * t * t + 1.4 * t * t
    }

    private func updateEarbudPhase(now: CFTimeInterval, dt: CGFloat) {
        let demo = now < demoEarbudsUntil
        let wants = (headphonesConnected || demo) && CatSettings.shared.earbudAnimation
        switch earbudPhase {
        case .off where wants, .on where !wants:
            earbudPhase = wants ? .puttingOn : .takingOff
            earbudPhaseStart = now
            sleepiness = 0
        case .puttingOn, .takingOff:
            let duration = earbudPhase == .puttingOn ? CatPhysics.earbudPutOnDuration : CatPhysics.earbudTakeOffDuration
            let previous = earbudProgress
            earbudProgress = CGFloat(min(1, (now - earbudPhaseStart) / duration))
            if earbudPhase == .puttingOn && previous < 0.5 && earbudProgress >= 0.5 {
                earTwitch.velocity += 34   // ears flick as the buds go in
            }
            if earbudPhase == .takingOff && previous < 0.4 && earbudProgress >= 0.4 {
                earTwitch.velocity -= 26
            }
            if earbudProgress >= 1 {
                earbudPhase = earbudPhase == .puttingOn ? .on : .off
                earbudProgress = 0
                if earbudPhase == .off {
                    for paw in [leftPaw.point, rightPaw.point] {   // little poof where they were tucked away
                        sparkles.append(PurrSparkle(position: CGPoint(x: paw.x, y: paw.y - 8),
                                                    velocity: CGPoint(x: 0, y: -20), isSleepZ: false))
                    }
                }
            }
        default:
            break
        }

        // Music notes drift out of the ears while something is playing through the headphones.
        if earbudPhase == .on && (headphonesPlaying || demo) && sleepiness < 0.5 {
            musicNoteCooldown -= dt
            if musicNoteCooldown <= 0 {
                musicNoteCooldown = CGFloat.random(in: 1.5...2.6)
                let isLeft = Bool.random()
                let sign: CGFloat = isLeft ? -1 : 1
                let ear = earbudAnchor(isLeft: isLeft)
                sparkles.append(PurrSparkle(position: CGPoint(x: ear.x + sign * 8 - 4, y: ear.y - 16),
                                            velocity: CGPoint(x: sign * 13, y: -20),
                                            lifetime: 1.7, isSleepZ: false, note: Bool.random() ? "♪" : "♫"))
            }
        }
    }

    func registerPetStroke(canvasPoint: CGPoint, delta: CGFloat, isHead: Bool, at timestamp: CFTimeInterval? = nil) {
        guard CatSettings.shared.petInteraction else { return }
        let now = timestamp ?? CACurrentMediaTime()
        if now < grumpyUntil {
            // Grumpy: no happy eyes, but petting calms it down faster (~280 points of stroking a second).
            grumpyUntil -= Double(delta) / 280 * Self.grumpyPetCalming
            return
        }

        // Petting must be deliberate: a cursor just passing over the cat shouldn't count.
        // A pause longer than the stroke gap starts a new stroke.
        if now - lastStrokeTime > CatPhysics.petStrokeGap {
            petStrokeStartTime = now
            if !isCurrentlyPetting { petStrokeAccumulator = 0 }
        }
        lastStrokeTime = now
        petStrokeAccumulator += delta
        if !isCurrentlyPetting {
            guard now - petStrokeStartTime >= CatPhysics.petEngageDuration,
                  petStrokeAccumulator >= CatPhysics.petEngageDistance else { return }
            isCurrentlyPetting = true
            totalPetSessions += 1
            UserDefaults.standard.set(totalPetSessions, forKey: "Whisku.PetCount")
        }

        lastPetTime = now
        petCursorCanvasPos = canvasPoint
        sleepiness = 0

        let energy = min(delta / 26.0, 0.35)
        if isHead {
            petHeadIntensity = min(1.0, petHeadIntensity + energy + 0.08)
            petBodyIntensity = max(petBodyIntensity, petHeadIntensity * 0.6)
        } else {
            petBodyIntensity = min(1.0, petBodyIntensity + energy + 0.07)
        }

        // Gentle nuzzle toward cursor
        let dx = (canvasPoint.x - CatPhysics.seatAnchor.x) / 60.0
        headTilt.target = max(-0.18, min(0.18, dx * 0.16))
        headOffsetY.velocity += 18
    }

    private func spawnFloatingKeycap(label: String, near pt: CGPoint, now: CFTimeInterval) {
        if now - lastBadgeTime < 0.38 {
            badgeCascadeIndex = (badgeCascadeIndex + 1) % 6
        } else {
            badgeCascadeIndex = 0
        }
        lastBadgeTime = now

        // Spread fast bursts gracefully so they stay readable like "F O J F E A"
        let spreadOffsets: [CGFloat] = [-10, 14, -22, 26, 2, 36]
        let dx = spreadOffsets[badgeCascadeIndex] + CGFloat.random(in: -3...3)
        let startX = max(55, min(315, pt.x + dx * 0.45))
        let startY = pt.y - 26 - CGFloat(badgeCascadeIndex % 2) * 8

        let badge = FloatingKeycap(
            id: nextBadgeID,
            label: label,
            position: CGPoint(x: startX, y: startY),
            velocity: CGPoint(x: dx * 0.65, y: -36 - CGFloat.random(in: 0...14)),
            rotation: CGFloat.random(in: -0.07...0.07)
        )
        nextBadgeID += 1
        floatingKeycaps.append(badge)
        if floatingKeycaps.count > 16 {
            floatingKeycaps.removeFirst(floatingKeycaps.count - 16)
        }
    }

    // MARK: - How often to draw

    /// When input last arrived and whether a key or button is held (kept by `step` for `framePace`).
    private var lastInputTime: CFTimeInterval = 0
    private var inputHeld = false

    /// How often the cat needs drawing now: `.full` while you use the computer or anything moves quickly,
    /// `.asleep` while it sleeps, `.gentle` for the slow idle life (breathing, tail sway, an idle glance).
    func framePace(now: CFTimeInterval) -> FramePace {
        if inputHeld || now - lastInputTime < 1.0 || now - lastScrollTime < 1.0 { return .full }
        // Sleep Zs and music notes drift slowly (about 20 points a second), so they don't need full rate: music
        // in headphones would otherwise keep it up as long as it plays.
        if !keyGlow.isEmpty || !floatingKeycaps.isEmpty || sparkles.contains(where: { !$0.isSleepZ && $0.note == nil }) {
            return .full
        }
        if isBlinking || yarn != nil || mosquito != nil || grooming != nil || groomPose.level > 0.01 || groomEyeClosure > 0.01 || isCheering || isEarbudGesture || tailTouchStart > 0
            || now < grumpyUntil || angerLevel > 0.01 || tailWarning > 0
            || petHeadIntensity > 0.01 || petBodyIntensity > 0.01 { return .full }
        if fastestMotion() > Self.gentleMotion { return .full }
        return sleepiness > 0.9 ? .asleep : .gentle
    }

    /// Movement slower than this (canvas points a second) still looks smooth at the gentle rate.
    private static let gentleMotion: CGFloat = 10

    /// How fast the fastest part of the pose moves, roughly in canvas points a second (angles and other
    /// values are weighted by how far they move the drawing).
    private func fastestMotion() -> CGFloat {
        let points = [leftPaw, rightPaw, hindFoot, mouseOffset].map { hypot($0.x.velocity, $0.y.velocity) }
        let gaze = hypot(eyeGaze.x.velocity, eyeGaze.y.velocity) * 6
        let weighted: [(Spring1D, CGFloat)] = [
            (bodyShiftX, 1), (headOffsetY, 1), (bodyTilt, 60), (headTilt, 60), (bodySquash, 80),
            (headYaw, 20), (headPitch, 20), (earFold, 15), (earTwitch, 15), (pupilScale, 10),
            (huntIntensity, 20), (hindFootActive, 20), (mousePressLeft, 4), (mousePressRight, 4),
            (scrollReach, 6), (coverSpring, 40),
        ]
        let springs = weighted.map { abs($0.0.velocity) * $0.1 }
        return max(gaze, max(points.max() ?? 0, springs.max() ?? 0))
    }

    // MARK: - Simulation step

    /// One movement step. Without `scripted`, it reads InputEngine, which the caller polls once per drawn frame;
    /// `clock` is this step's moment when a frame takes several steps (default: now).
    func step(dt rawDt: CGFloat, windowFrameInScreen: CGRect, scripted: ScriptedFrameInput? = nil,
              clock: CFTimeInterval? = nil) {
        let dt = min(rawDt, 1.0 / 25.0)
        time += dt

        let engine = InputEngine.shared
        let now = scripted?.now ?? clock ?? CACurrentMediaTime()
        while demoTyped < Self.demoTypingKeys.count && now >= demoTypingStart + Double(demoTyped) * 0.13 {   // the typing demo
            triggerKeyDown(Self.demoTypingKeys[demoTyped], at: now)
            demoTyped += 1
        }
        if demoPetStart > 0 {   // the petting demo strokes the head back and forth for 2.5 s
            let t = now - demoPetStart
            if t > 2.5 { demoPetStart = 0 }
            else { registerPetStroke(canvasPoint: CGPoint(x: 184 + 26 * sin(t * 9), y: 118), delta: 280 * dt, isHead: true, at: now) }
        }
        let demoKeysHeld = now < demoKeysUntil   // the foot's demo is "holding" keys
        let activeKeys = hidesKeys ? [] : (demoKeysHeld ? Set(demoKeys) : scripted?.activeKeys ?? engine.activeKeys)
        let orderedKeys = hidesKeys ? [] : (demoKeysHeld ? demoKeys : scripted?.orderedKeys ?? engine.pressedOrder)
        let curMouseVel = scripted?.mouseVelocity ?? engine.mouseVelocity
        let curMouseLoc = scripted?.mouseScreenPos ?? engine.lastMouseLocation
        let curLeftMouse = scripted?.leftMouseDown ?? engine.leftMouseDown
        let curRightMouse = scripted?.rightMouseDown ?? engine.rightMouseDown
        let curLastMouseMove = scripted?.lastMouseMoveTime ?? engine.lastMouseMoveTime
        let curLastMouseClick = scripted?.lastMouseClickTime ?? engine.lastMouseClickTime
        let curLastKeyTime = demoKeysHeld ? now : scripted?.lastKeyActivityTime ?? engine.lastKeyActivityTime

        // 1. Decay petting intensity gracefully when hand stops moving
        if now - lastPetTime > 0.28 {
            petHeadIntensity = max(0, petHeadIntensity - dt * 1.4)
            petBodyIntensity = max(0, petBodyIntensity - dt * 1.2)
            if petHeadIntensity < 0.05 && petBodyIntensity < 0.05 {
                // Progress toward the next petting session is reset in registerPetStroke
                // (after a pause), not here: this runs every frame before petting engages.
                isCurrentlyPetting = false
            }
        } else if (petHeadIntensity > 0.55 || petBodyIntensity > 0.55) {
            petSparkleCooldown -= dt
            if petSparkleCooldown <= 0 {
                petSparkleCooldown = 0.42
                let sx = CatPhysics.seatAnchor.x + CGFloat.random(in: -44...44)
                let sy = 88 + CGFloat.random(in: -14...18)
                sparkles.append(PurrSparkle(
                    position: CGPoint(x: sx, y: sy),
                    velocity: CGPoint(x: CGFloat.random(in: -10...10), y: -24),
                    isSleepZ: false
                ))
            }
        }

        // 2. Sleepy idle detection
        let lastAnyActivity = max(curLastKeyTime, max(curLastMouseMove, lastPetTime))
        lastInputTime = lastAnyActivity
        inputHeld = !activeKeys.isEmpty || curLeftMouse || curRightMouse
        updateIdleLife(now: now, dt: dt, lastActivity: lastAnyActivity, keysDown: !activeKeys.isEmpty)
        let demoSleep = now < demoNapUntil
        // Dozing starts 60 s after the last input or the last game of yarn (playing resets the clock), not while a
        // mosquito is around or it grooms itself, and not before the cat is done waking up.
        let dozeFrom = max(lastAnyActivity + Self.dozeDelay, max(awakeUntil, max(yarnEnd > 0 ? yarnEnd + Self.dozeDelay : 0, yarn != nil || mosquito != nil || grooming != nil ? now + 1 : 0)))
        // A yawn of its own a little before dozing off (if this stretch rolled one, and nothing else is going on).
        if let lead = yawnLead, activeKeys.isEmpty, lastAnyActivity > 0, now >= dozeFrom - lead {
            yawnLead = nil
            if !idleMomentBlocked && now >= yawnAgainAt {
                idleYawnStart = now
                yawnAgainAt = now + Self.yawnRest
            }
        }
        if (activeKeys.isEmpty && lastAnyActivity > 0 && now > dozeFrom) || demoSleep {
            let targetSleep = demoSleep ? 1.0 : min(1.0, CGFloat((now - dozeFrom) / 35.0))
            sleepiness += (targetSleep - sleepiness) * dt * (demoSleep ? 3.0 : 1.5)
            if sleepiness > 0.8 {
                sleepZCooldown -= dt
                if sleepZCooldown <= 0 {
                    sleepZCooldown = 2.6
                    sparkles.append(PurrSparkle(
                        position: CGPoint(x: CatPhysics.seatAnchor.x + 42, y: 100),
                        velocity: CGPoint(x: 12, y: -18),
                        isSleepZ: true
                    ))
                }
            }
        } else {
            sleepiness = max(0, sleepiness - dt * 5.0)
        }
        updateMosquito(dt: dt)

        updateEarbudPhase(now: now, dt: dt)
        updateCoverEyes(now: now, dt: dt)

        // 2b. Fast Mouse Movement -> Hunting / Stalking Mode (dilated round boba pupils + low crouch!)
        let mouseSpeed = hypot(curMouseVel.dx, curMouseVel.dy)
        let isFastMove = mouseSpeed > 460 && petHeadIntensity < 0.25 && petBodyIntensity < 0.25
        // Ordinary cursor moves across the screen easily exceed 460 pt/s, so only sustained
        // fast waving counts: brief slowdowns (direction reversals) don't reset the timer.
        if isFastMove {
            if now - lastFastMoveTime > CatPhysics.huntGap { fastMoveStartTime = now }
            lastFastMoveTime = now
        }
        if isFastMove && now - fastMoveStartTime >= CatPhysics.huntArmDuration {
            // Build up smoothly & responsively with fast mouse waving (laser-pointer effect!)
            let boost = min(1.0, (mouseSpeed - 460) / 1100.0)
            huntIntensity.target = min(1.0, huntIntensity.target + (0.45 + boost * 1.15) * dt)
            sleepiness = 0
        } else {
            // Calm down gently once cursor stops darting
            huntIntensity.target = max(0.0, huntIntensity.target - dt * 0.65)
        }
        // No hunting eyes while its tail is being touched or it's grumpy (the pointer moving over the tail is
        // fast, but it's being teased, not hunting).
        if tailTouchStart > 0 || angerLevel > 0.05 || now < grumpyUntil {
            huntIntensity.target = 0
            huntIntensity.value = min(huntIntensity.value, max(0, huntIntensity.value - dt * 4))
        }
        huntIntensity.step(dt: dt, stiffness: 85, damping: 16)
        let hunt = max(0, min(1, huntIntensity.value))

        // 3. Determine limb targets (Left Paw, Right Paw, 3rd-Key Hind Foot!)
        let tapHoldWindow: CFTimeInterval = 0.14
        let mouseRecent = (now - curLastMouseMove < 2.2) || curLeftMouse || curRightMouse
        let mouseActivelyUsed = (now - curLastMouseMove < 0.75) || curLeftMouse || curRightMouse

        // Partition active keys
        var leftCandidates: [PhysicalKey] = []
        var rightCandidates: [PhysicalKey] = []
        for k in orderedKeys {
            if k.prefersLeftPaw { leftCandidates.append(k) }
            else { rightCandidates.append(k) }
        }

        var leftKey: PhysicalKey? = leftCandidates.last
        var rightKey: PhysicalKey? = rightCandidates.last
        var footKey: PhysicalKey? = nil

        // If 2+ keys are pressed on the same side, let the free paw help —
        // UNLESS viewer-left paw (cat's right hand) is actively driving the mouse!
        if leftKey == nil && rightCandidates.count >= 2 && !mouseActivelyUsed {
            let sorted = rightCandidates.sorted {
                KeyboardLayout.canvasPoint(for: $0).x < KeyboardLayout.canvasPoint(for: $1).x
            }
            leftKey = sorted.first
            rightKey = sorted.last
        } else if rightKey == nil && leftCandidates.count >= 2 {
            let sorted = leftCandidates.sorted {
                KeyboardLayout.canvasPoint(for: $0).x < KeyboardLayout.canvasPoint(for: $1).x
            }
            leftKey = sorted.first
            rightKey = sorted.last
        }

        // 3+ simultaneous keys (or 2+ keys while other hand is busy on the mouse!) -> HIND FOOT EASTER EGG!!
        if CatSettings.shared.footEasterEgg {
            if orderedKeys.count >= 3 {
                footKey = orderedKeys.first { $0 != leftKey && $0 != rightKey }
            } else if mouseActivelyUsed && leftKey == nil && rightCandidates.count >= 2 {
                footKey = rightCandidates.first { $0 != rightKey }
            }
        }

        // Keep quick taps visible for a tiny snappy window
        if leftKey == nil, let rec = recentLeftKey, now - rec.time < tapHoldWindow {
            leftKey = rec.key
        }
        if rightKey == nil, let rec = recentRightKey, now - rec.time < tapHoldWindow {
            rightKey = rec.key
        }

        // Subtle mini-mouse movement driven by global cursor velocity
        let targetMouseDx = max(-5.5, min(5.5, curMouseVel.dx * 0.0045))
        let targetMouseDy = max(-4.5, min(4.5, -curMouseVel.dy * 0.0045))
        mouseOffset.target = CGPoint(x: targetMouseDx, y: targetMouseDy)
        mouseOffset.step(dt: dt, stiffness: 120, damping: 16)
        mousePressLeft.step(dt: dt, stiffness: 400, damping: 24)
        mousePressRight.step(dt: dt, stiffness: 400, damping: 24)
        scrollReach.target = (now - lastScrollTime < CatPhysics.scrollHoldDuration) ? 1 : 0
        scrollReach.step(dt: dt, stiffness: 220, damping: 22)

        let liveMouseCenter = CGPoint(
            x: CatPhysics.mouseBaseCenter.x + mouseOffset.point.x,
            y: CatPhysics.mouseBaseCenter.y + mouseOffset.point.y
        )

        // Left paw target
        if let lk = leftKey {
            leftPaw.target = KeyboardLayout.canvasPoint(for: lk)
            leftPawTyping = true
            leftPawOnMouse = false
        } else if mouseRecent && sleepiness < 0.3 {
            // While scrolling, slide from the palm rest (+2, -3) forward onto the wheel and rub
            // back and forth along it. The wheel axis is the mouse's 0.22 rad tilt: (-0.22, 0.98).
            let reach = max(0, min(1, scrollReach.value))
            let stroke = sin(scrollStrokePhase) * 3.2 * reach
            leftPaw.target = CGPoint(x: liveMouseCenter.x + 2 - reach * 3.0 - stroke * 0.22,
                                     y: liveMouseCenter.y - 3 + reach * 5.0 + stroke * 0.98)
            leftPawTyping = false
            leftPawOnMouse = true
        } else {
            leftPaw.target = CatPhysics.leftPawRest
            leftPawTyping = false
            leftPawOnMouse = false
        }

        // Right paw target
        if let rk = rightKey {
            rightPaw.target = KeyboardLayout.canvasPoint(for: rk)
            rightPawTyping = true
        } else {
            rightPaw.target = CatPhysics.rightPawRest
            rightPawTyping = false
        }

        // AirPods gesture: both paws leave the keyboard/mouse, rise beside the head, press the buds
        // into the ears (or pull them out), then return. Paw targets keep the held bud on the ear.
        if isEarbudGesture {
            let u = earbudProgress
            let putting = earbudPhase == .puttingOn
            let (up, atEar) = putting ? (u < 0.56, u >= 0.36) : (u < 0.56, u < 0.34)
            for isLeft in [true, false] {
                let sign: CGFloat = isLeft ? -1 : 1
                let ear = earbudAnchor(isLeft: isLeft)
                let offset = CatPhysics.earbudHoldOffset(isLeft: isLeft)
                let hold = CGPoint(x: ear.x - offset.x, y: ear.y - offset.y)
                let target: CGPoint
                if !up {
                    target = isLeft ? CatPhysics.leftPawRest : CatPhysics.rightPawRest
                } else if atEar {
                    target = hold
                } else {
                    target = CGPoint(x: hold.x + sign * 13, y: hold.y + 9)   // just outside the ear
                }
                if isLeft { leftPaw.target = target } else { rightPaw.target = target }
            }
            leftPawTyping = false
            rightPawTyping = false
            leftPawOnMouse = false
        }

        updateClaudeReactions(now: now, dt: dt)
        applyMosquitoSwat()
        applyIdleLifePaws()
        applyGroomingPaw()
        applyCoverEyesPaws()

        // Hind foot target (3rd simultaneous key!)
        if let fk = footKey {
            hindFoot.target = KeyboardLayout.canvasPoint(for: fk)
            hindFootActive.target = 1.0
        } else {
            hindFoot.target = CatPhysics.hindFootRest
            hindFootActive.target = 0.0
        }

        leftPaw.step(dt: dt, stiffness: 360, damping: 24)
        rightPaw.step(dt: dt, stiffness: 360, damping: 24)
        hindFoot.step(dt: dt, stiffness: 320, damping: 22)
        hindFootActive.step(dt: dt, stiffness: 260, damping: 22)

        // 4. Expressive body lean, squash, head & ears
        var targetShiftX: CGFloat = 0
        var targetBodyTilt: CGFloat = 0
        if leftPawOnMouse && !rightPawTyping {
            targetShiftX = -10
            targetBodyTilt = -0.075
        } else if leftPawOnMouse && rightPawTyping {
            targetShiftX = -3
            targetBodyTilt = (rightPaw.point.x - 196) * 0.0008
        } else if leftPawTyping || rightPawTyping {
            let avgX = ((leftPawTyping ? leftPaw.point.x : 184) + (rightPawTyping ? rightPaw.point.x : 184)) * 0.5
            targetShiftX = (avgX - 184) * 0.14
            targetBodyTilt = (avgX - 184) * 0.0011
        }
        bodyShiftX.target = max(-16, min(16, targetShiftX))
        bodyTilt.target = max(-0.12, min(0.12, targetBodyTilt))
        // Coiled low hunting crouch when chasing a fast-moving mouse!
        bodySquash.target = 1.0 - hunt * 0.11

        updateGrumpyTail(now: now, dt: dt)
        headOffsetY.target = (leftPawTyping || rightPawTyping) ? 3.5 : (sleepiness * 5.0 + hunt * 10.5)
        earFold.target = max(petHeadIntensity * 0.7, petBodyIntensity * 0.45) + sleepiness * 0.25 - hunt * 0.18
        earTwitch.target = 0
        if stretchLevel > 0.001 || yawnLevel > 0.001 {   // waking up: stretch low, then sit up for the yawn
            bodySquash.target -= 0.08 * stretchLevel
            headOffsetY.target += 10 * stretchLevel - 4 * yawnLevel
            earFold.target += 0.12 * stretchLevel + 0.3 * yawnLevel
        }
        if groomPose.level > 0 {   // grooming: the head goes to the fur, the weight to the other leg, the shoulders round
            let g = groomPose
            headOffsetY.target += (g.drop - headOffsetY.target) * g.level
            earFold.target += (0.25 - earFold.target) * g.level
            bodyShiftX.target += (g.side * g.lean - bodyShiftX.target) * g.level
            bodyTilt.target += (g.side * g.lean * 0.005 - bodyTilt.target) * g.level
            bodySquash.target -= 0.055 * g.hunch * g.level
        }
        if isPlayingYarn {   // lean toward the ball, ears forward
            bodyShiftX.target = 7
            bodyTilt.target = 0.05
            earFold.target -= 0.12
        }

        bodyShiftX.step(dt: dt, stiffness: 140, damping: 18)
        bodyTilt.step(dt: dt, stiffness: 140, damping: 18)
        bodySquash.step(dt: dt, stiffness: 280, damping: 18)
        headOffsetY.step(dt: dt, stiffness: 180, damping: 19)
        earFold.step(dt: dt, stiffness: 120, damping: 16)
        earTwitch.step(dt: dt, stiffness: 320, damping: 16)

        // 5. 2.5D Head Turning (Yaw + Pitch) + Eye Tracking!
        // Head smoothly turns in pseudo-3D toward the mouse cursor (or subtly nods down toward keys while typing).
        let typingRecently = !activeKeys.isEmpty || (now - curLastKeyTime < 0.65)
        let mouseMovedRecently = (now - curLastMouseMove < 1.2)
        let eyeOriginCanvas = CGPoint(x: CatPhysics.seatAnchor.x + bodyShiftX.value, y: 124 + headOffsetY.value)

        // Compute normalized vector from cat head to real macOS screen cursor
        let scale = max(0.2, windowFrameInScreen.width / CatPhysics.canvasSize.width)
        let headScreenX = windowFrameInScreen.minX + eyeOriginCanvas.x * scale
        let headScreenY = windowFrameInScreen.maxY - eyeOriginCanvas.y * scale
        let cursor = curMouseLoc
        let curDx = (cursor.x - headScreenX) / 290.0
        let curDy = -(cursor.y - headScreenY) / 260.0
        let curMag = hypot(curDx, curDy)
        let clampedCur = min(1.0, curMag)
        let cursorNX = curMag > 0.001 ? (curDx / curMag) * clampedCur : 0
        let cursorNY = curMag > 0.001 ? (curDy / curMag) * clampedCur : 0

        let lookTargetX: CGFloat
        let lookTargetY: CGFloat
        if typingRecently && !mouseMovedRecently, let keyPt = lastTypedPoint {
            let kdx = max(-0.85, min(0.85, (keyPt.x - eyeOriginCanvas.x) / 95.0))
            let kdy = max(-0.3, min(0.92, (keyPt.y - eyeOriginCanvas.y) / 125.0))
            lookTargetX = kdx
            lookTargetY = kdy
        } else if typingRecently && mouseMovedRecently, let keyPt = lastTypedPoint {
            // Blend mouse & typing naturally when gaming with mouse + keyboard!
            let kdx = max(-0.85, min(0.85, (keyPt.x - eyeOriginCanvas.x) / 95.0))
            lookTargetX = cursorNX * 0.72 + kdx * 0.28
            lookTargetY = cursorNY * 0.72 + 0.25
        } else {
            lookTargetX = cursorNX
            lookTargetY = cursorNY
        }

        // Head turns smoothly in 2.5D (yaw & pitch) — locks on faster during hunting mode!
        if sleepiness > 0.45 {
            headYaw.target = 0
            headPitch.target = 0.45 * sleepiness
        } else {
            headYaw.target = max(-1.0, min(1.0, lookTargetX))
            headPitch.target = max(-1.0, min(1.0, lookTargetY))
        }
        // Waiting on an approval: face the viewer when they aren't busy with the mouse or keys.
        let facesViewer = wantsAttention && !typingRecently && !mouseMovedRecently
        if facesViewer {
            headYaw.target = 0
            headPitch.target = -0.1
        }
        // Bothered by a mosquito: the head follows it.
        var mosquitoLook: CGPoint?
        if let m = mosquito, mosquitoDisturb > 0.25 {
            mosquitoLook = CGPoint(x: max(-1, min(1, (m.position.x - eyeOriginCanvas.x) / 95)),
                                   y: max(-1, min(1, (m.position.y - eyeOriginCanvas.y) / 110)))
            headYaw.target = mosquitoLook!.x
            headPitch.target = mosquitoLook!.y
        }
        // Idle life: watching the ball of yarn, or looking around after a nap.
        let idleLookTarget = (mosquitoLook == nil && !facesViewer) ? idleLook(now: now, eyeOrigin: eyeOriginCanvas) : nil
        if let look = idleLookTarget {
            headYaw.target = look.x
            headPitch.target = look.y
        }
        if stretchLevel > 0.001 || yawnLevel > 0.001 || wakeDrowsy > 0.001 {
            // Waking up: head low for the stretch, thrown back for the yawn.
            headYaw.target = 0
            headPitch.target = 0.4 * stretchLevel - 0.45 * yawnLevel + 0.25 * wakeDrowsy * (1 - stretchLevel) * (1 - yawnLevel)
        }
        if coverLevel > 0.001 {
            // Covering its eyes: face forward, head bowed a little.
            headYaw.target *= 1 - coverLevel
            headPitch.target += (0.22 - headPitch.target) * coverLevel
        }
        headYaw.target += (groomPose.side * groomPose.yaw - headYaw.target) * groomPose.level
        headPitch.target += (groomPose.pitch - headPitch.target) * groomPose.level
        let headStiff: CGFloat = 88 + hunt * 75 + groomPose.level * 130   // quick enough to follow each lick
        let headDamp: CGFloat = 14.5 + hunt * 4.5 + groomPose.level * 9.5
        headYaw.step(dt: dt, stiffness: headStiff, damping: headDamp)
        headPitch.step(dt: dt, stiffness: headStiff, damping: headDamp)

        // Subtle natural head roll coupled to head turning (curious tilt / locked-on hunt!)
        if now - lastPetTime > 0.28 {
            headTilt.target = bodyTilt.target * 0.45 + headYaw.value * (0.11 + hunt * 0.05) - headYaw.value * headPitch.value * 0.04
        }
        headTilt.target += (groomPose.side * groomPose.tilt - headTilt.target) * groomPose.level
        headTilt.step(dt: dt, stiffness: 130, damping: 16)

        // Eyes lead slightly ahead of the 2.5D head turn
        eyeGaze.target = mosquitoLook ?? (facesViewer ? CGPoint(x: 0, y: -0.05)
            : idleLookTarget.map { CGPoint(x: $0.x * 0.9, y: $0.y * 0.85) } ?? CGPoint(x: lookTargetX * 0.88, y: lookTargetY * 0.85))
        eyeGaze.step(dt: dt, stiffness: 210 + hunt * 80, damping: 21)

        // Pupil dilation
        if hindFootActive.value > 0.3 {
            pupilScale.target = 1.24
        } else if now - curLastKeyTime > 0.45 && now - curLastMouseClick > 0.45 {
            pupilScale.target = 1.0
        }
        if facesViewer { pupilScale.target = 1.18 }   // big hopeful eyes
        if isPlayingYarn { pupilScale.target = 1.28 }  // playful
        pupilScale.step(dt: dt, stiffness: 150, damping: 18)

        // 6. Blinking (cats lock eyes without blinking during hunting mode!)
        if isBlinking {
            blinkTimer += dt
            let blinkDuration: CGFloat = 0.14
            if blinkTimer >= blinkDuration {
                isBlinking = false
                blinkProgress = 0
                nextBlinkTime = time + CGFloat.random(in: 2.6...5.6)
            } else {
                let p = blinkTimer / blinkDuration
                blinkProgress = sin(p * .pi)
            }
        } else if time >= nextBlinkTime && sleepiness < 0.5 && petHeadIntensity < 0.3 && hunt < 0.35 {
            isBlinking = true
            blinkTimer = 0
        }

        // 7. Tail wag speed reacts organically to energy / petting / hunting tension!
        let kpmBoost = min(2.4, CGFloat(kpmOverride ?? engine.currentKPM) / 160.0)
        let petBoost = max(petHeadIntensity, petBodyIntensity) * 1.4
        let huntBoost = hunt * 2.8
        let warningBoost: CGFloat = tailWarning == 2 ? 14 : tailWarning == 1 ? 6.5 : 0   // stop touching my tail!
        let playBoost: CGFloat = isPlayingYarn ? 2.2 : 0
        let tailSpeed: CGFloat = 1.85 + kpmBoost + petBoost + huntBoost + warningBoost + playBoost - sleepiness * 1.1
        tailPhase += dt * tailSpeed

        // 8. Update per-keycap glows
        let visualActive = Set(activeKeys.map { $0.visualKey })
        for (k, v) in keyGlow {
            if visualActive.contains(k) {
                keyGlow[k] = 1.0
            } else {
                let next = v - dt * 4.5
                if next <= 0.01 { keyGlow.removeValue(forKey: k) }
                else { keyGlow[k] = next }
            }
        }
        for vk in visualActive {
            keyGlow[vk] = 1.0
        }

        // 9. Update floating keycaps
        for i in floatingKeycaps.indices.reversed() {
            floatingKeycaps[i].age += dt
            floatingKeycaps[i].position.x += floatingKeycaps[i].velocity.x * dt
            floatingKeycaps[i].position.y += floatingKeycaps[i].velocity.y * dt
            floatingKeycaps[i].velocity.x *= (1.0 - dt * 2.4)
            floatingKeycaps[i].velocity.y *= (1.0 - dt * 1.6)
            if floatingKeycaps[i].age >= floatingKeycaps[i].lifetime {
                floatingKeycaps.remove(at: i)
            }
        }

        // 10. Update purr / sleep particles
        for i in sparkles.indices.reversed() {
            sparkles[i].age += dt
            sparkles[i].position.x += sparkles[i].velocity.x * dt
            sparkles[i].position.y += sparkles[i].velocity.y * dt
            if sparkles[i].age >= sparkles[i].lifetime {
                sparkles.remove(at: i)
            }
        }
    }
}

// MARK: - Still pictures (`--look-preview`)

extension CatPhysics {
    /// The cat at one moment of a grooming session.
    func setGroomingPicture(_ plan: GroomingPlan, at age: CGFloat) {
        let g = plan.pose(at: age)
        groomPose = g
        groomEyes.value = g.eyes; groomEar.value = g.ear
        headYaw.value = g.side * g.yaw; headPitch.value = g.pitch; headTilt.value = g.side * g.tilt; headOffsetY.value = g.drop
        bodyShiftX.value = g.side * g.lean; bodyTilt.value = g.side * g.lean * 0.005; bodySquash.value = 1 - 0.055 * g.hunch
        earFold.value = 0.25
        guard g.raise > 0 else { return }
        let paw = groomPawPoint
        if g.side < 0 { leftPaw.x.value = paw.x; leftPaw.y.value = paw.y } else { rightPaw.x.value = paw.x; rightPaw.y.value = paw.y }
    }

    /// Sets states the live cat only reaches over time (napping, grumpy, covering its eyes...) for one still picture.
    func setPictureState(sleepiness: CGFloat = 0, anger: CGFloat = 0, tailTuck: CGFloat = 0, cover: CGFloat = 0,
                         leftTyping: Bool = false, rightTyping: Bool = false, leftOnMouse: Bool = false) {
        self.sleepiness = sleepiness
        angerLevel = anger
        self.tailTuck = tailTuck
        coverLevel = cover
        leftPawTyping = leftTyping
        rightPawTyping = rightTyping
        leftPawOnMouse = leftOnMouse
    }
}
