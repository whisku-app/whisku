import AppKit
import CoreGraphics

// MARK: - A look, ready to draw
//
// Every shape is cut into points once, when the look is loaded, exactly as `LookCheck.drawnPoints` counts them
// (pieces of at most 3 cat units for smooth curves and every edge on the legs and the tail, 5 on the head). Drawing then
// only moves points: the belly and ears with one affine transform each, the head point by point as a ball that turns
// (HeadBall), legs and the tail point by point along their bent shape. No pictures are cached (the architecture agent
// measured vectors as cheaper on the Mac).
// windows/src/LookPaint.hpp does the same for the Windows app; docs/look-format.md has the rules.

final class LookPaint {
    struct Piece {
        var rings: [[CGPoint]]     // a fill's outline and holes (closed), or a stroke's one line (open)
        var isStroke: Bool
        var width: CGFloat         // strokes: cat units
        var color: CGColor
        var path: CGPath?          // belly, back and ears: the whole piece, in the part's rest cat units
        var ball: [[HeadBall.Point]] = []   // the head: every point on the head ball, head-local
        var ballEnds: [(own0: Bool, own1: Bool)] = []   // head lines: whether each piece's ends are the line's own
        var whole = false          // the whole part: one fill of the part's own outline (LookCheck.wholeFill)
    }

    let look: Look
    /// The color drawn around each eye at rest (the head paint there, else the face's own color), for closed eyes that
    /// would blend into it (CatRenderer.closedEyeColor). Worked out once, the first time it's asked for.
    private(set) lazy var aroundEyes: (left: LookColor, right: LookColor) = (aroundEye(isLeft: true), aroundEye(isLeft: false))
    /// The cat drawn: the base's own, or the black cat for the Shorthair and Orange & white (their pattern is paint).
    let coat: CatCoatTheme
    /// The cat the look starts from (the Shorthair or the Orange & white for their built-in looks).
    let baseCoat: CatCoatTheme
    /// The look's shapes by part, the base cat's own pattern first.
    private let shapesByPart: [LookPart: [LookShape]]
    /// Belly, back, ears: points in the part's rest cat units (see `restPoint`). Head, legs and tail: grid units.
    /// For Core Graphics drawing only, so made the first time it's needed (the GPU draws from pictures instead).
    var pieces: [LookPart: [Piece]] { builtPieces().pieces }
    /// The belly pieces that reach the tucked hind paws (sitting), which show the belly's paint.
    var pawPieces: [Piece] { builtPieces().paws }
    private var built: (pieces: [LookPart: [Piece]], paws: [Piece])?
    private let buildLock = NSLock()
    /// Legs and tail: true when some paint could fall outside the drawn part, so it has to be clipped.
    let needsClip: [LookPart: Bool]
    /// Whether some belly paint reaches the tucked hind paws.
    let hasPawPaint: Bool
    /// The paint as pictures for the GPU (LookPictures), made the first time the GPU draws this look.
    var gpuPictures: AnyObject?
    /// The paint as CPU pictures for the fallback without a GPU (LookFallbackPictures; prototype).
    var cpuPictures: AnyObject?
    /// How many times pictures (GPU or CPU) were made on the main thread. Making them there freezes the cat for a
    /// moment, so the GPU fallback self-test expects none. Touched only on the main thread.
    static var picturesMadeOnMainThread = 0
    static func countIfMainThread() { if Thread.isMainThread { picturesMadeOnMainThread += 1 } }
    /// The look's colors (fur, nose, mouth, whiskers, outline, pads, eyes), over its base's own (`baseColors`).
    let colors: [LookColorKey: NSColor]
    /// The look's eye color, if it sets one (else the cat has its base cat's own).
    let eyes: LookColor?
    /// A base cat's own colors where it has some besides its coat's: Blank is the black cat in white, with gray whiskers,
    /// leg lines and outline. A look's own colors replace them.
    static let baseColors: [LookBase: [LookColorKey: LookColor]] = [
        .blank: [.fur: LookColor(r: 0xFF, g: 0xFF, b: 0xFF, a: 255), .whiskers: LookColor(r: 0x8A, g: 0x8F, b: 0x96, a: 255),
                 .outline: LookColor(r: 0xB4, g: 0xB9, b: 0xBF, a: 255), .bodyOutline: LookColor(r: 0x9A, g: 0xA0, b: 0xA6, a: 255)],
    ]

    /// The eye's middle on the head (CatRenderer.drawEye3D's), as a head grid point.
    static func eyeGrid(isLeft: Bool) -> CGPoint { HeadBall.grid(of: ((isLeft ? -1 : 1) * 17.2, -2.0, 27.5)) }

    /// The color at an eye's middle: the last head shape drawn over it (paint is solid), else the face's own color (the
    /// Siamese's mask as drawn at the eye, a gradient there, else the fur).
    private func aroundEye(isLeft: Bool) -> LookColor {
        let g = Self.eyeGrid(isLeft: isLeft)
        // The Siamese mask measured at the eye (#42332B), else the fur (CatRenderer.catBlack when the look sets none).
        var color = coat == .siamese ? LookColor(r: 0x42, g: 0x33, b: 0x2B, a: 255)
            : colors[.fur].flatMap { LookColor($0) } ?? LookColor(r: 22, g: 22, b: 24, a: 255)
        let size = LookPart.head.restSize, unit = CGFloat(size.u) / 100   // grid units to cat units
        for shape in shapesByPart[.head] ?? [] {
            let rings = ([shape.points] + shape.holes).map {   // the points the head is drawn with (its edges are all cut)
                LookPaint.flatten($0, closed: shape.paint == .fill, smooth: shape.smooth, split: true, size: size, head: true)
                    .map { CGPoint(x: $0.u, y: $0.v) }
            }
            let covers: Bool
            switch shape.paint {
            case .fill:
                covers = rings.reduce(false) { $0 != HeadBall.inside($1, g.x, g.y) }   // even-odd over the outline and holes
            case .stroke(let width):
                let reach = CGFloat(width) / 2 / unit
                covers = zip(rings[0], rings[0].dropFirst()).contains { a, b in
                    let dx = b.x - a.x, dy = b.y - a.y, len2 = dx * dx + dy * dy
                    let t = len2 == 0 ? 0 : max(0, min(1, ((g.x - a.x) * dx + (g.y - a.y) * dy) / len2))
                    return hypot(a.x + t * dx - g.x, a.y + t * dy - g.y) <= reach
                }
            }
            if covers { color = shape.color }
        }
        return color
    }

    /// A look's colors over its base's own and, on the Shorthair or Orange & white, their built-in look's.
    static func allColors(_ look: Look) -> [LookColorKey: LookColor] {
        var all = LookCheck.builtinLooks[look.base]?.colors ?? [:]
        for (key, c) in baseColors[look.base] ?? [:] { all[key] = c }
        for (key, c) in look.colors { all[key] = c }
        return all
    }

    private static let builtinPaints: [CatCoatTheme: LookPaint] = {
        var out: [CatCoatTheme: LookPaint] = [:]
        for (coat, base) in [(CatCoatTheme.shorthair, LookBase.shorthair), (.orangeWhite, .orangeWhite)] {
            if let look = LookCheck.builtinLooks[base] { out[coat] = LookPaint(look, baseCoat: coat) }
        }
        return out
    }()
    /// The Shorthair's or the Orange & white's built-in look, ready to draw (made once), or nil for the other cats.
    static func builtin(for coat: CatCoatTheme) -> LookPaint? { builtinPaints[coat] }

    convenience init(_ look: Look) {
        let base: CatCoatTheme
        switch look.base {
        case .black, .blank: base = .classicBlack
        case .siamese: base = .siamese
        case .shorthair: base = .shorthair
        case .orangeWhite: base = .orangeWhite
        }
        self.init(look, baseCoat: base)
    }

    /// The same paint with other cat colors (fur, eyes, nose, outline…): a color picked in Settings. Paint keeps its own
    /// colors, so the pieces and pictures are shared, not made again.
    func recolored(_ look: Look) -> LookPaint { LookPaint(recolor: self, look: look) }

    private init(recolor base: LookPaint, look: Look) {
        self.look = look
        baseCoat = base.baseCoat
        coat = base.coat
        let lookColors = LookPaint.allColors(look)
        colors = lookColors.mapValues(\.nsColor)
        eyes = lookColors[.eyes]
        shapesByPart = base.shapesByPart
        needsClip = base.needsClip
        hasPawPaint = base.hasPawPaint
        built = base.built
        gpuPictures = base.gpuPictures
        cpuPictures = base.cpuPictures
        turned = base.turned
    }

    private init(_ look: Look, baseCoat: CatCoatTheme) {
        self.look = look
        // On a Shorthair or Orange & white base, the built-in look's colors and paint come first (their pattern is
        // paint), and the cat is drawn as the black cat's shape in those colors.
        let builtin = LookCheck.builtinLooks[look.base]
        self.baseCoat = baseCoat
        coat = builtin != nil || baseCoat == .shorthair || baseCoat == .orangeWhite ? .classicBlack : baseCoat
        let lookColors = LookPaint.allColors(look)
        colors = lookColors.mapValues(\.nsColor)
        eyes = lookColors[.eyes]
        var allParts = builtin?.parts ?? [:]
        for (part, shapes) in look.parts { allParts[part, default: []] += shapes }
        allParts = allParts.filter { !$0.value.isEmpty }
        shapesByPart = allParts
        // Worked out from the shapes, so nothing has to be cut into pieces to know them.
        var clips: [LookPart: Bool] = [:]
        for (part, shapes) in allParts where part.kind == .bending {
            // Paint that stays inside the grid stays inside the leg (u up to 70: past that, a short arm's round paw
            // begins), so it needs no clip. Straight edges cut into pieces stay between their corners.
            let uMax: CGFloat = part == .tail ? 90 : 70   // the tail's round tip begins past about 90
            clips[part] = shapes.contains { shape in
                if shape.paint != .fill || LookCheck.wholeFill(shape, in: part) { return true }
                return ([shape.points] + shape.holes).contains { ring in
                    let pts = shape.smooth ? LookPaint.flatten(ring, closed: true, smooth: true, split: true, size: part.restSize) : ring
                    return pts.contains { $0.u < 0 || $0.u > Double(uMax) || $0.v < 0 || $0.v > 100 }
                }
            }
        }
        for part in allParts.keys where clips[part] == nil { clips[part] = false }
        needsClip = clips
        let paws = [LookPaint.tuckedPaws.left, LookPaint.tuckedPaws.right]
        hasPawPaint = (allParts[.belly] ?? []).contains { shape in
            var width: CGFloat = 0
            if case .stroke(let w) = shape.paint { width = CGFloat(w) }
            let pts = ([shape.points] + shape.holes).flatMap { ring in
                shape.smooth ? LookPaint.flatten(ring, closed: shape.paint == .fill, smooth: true, split: true, size: LookPart.belly.restSize) : ring
            }.map { LookPaint.restPoint(.belly, CGPoint(x: $0.u, y: $0.v)) }
            guard let x0 = pts.map(\.x).min(), let x1 = pts.map(\.x).max(), let y0 = pts.map(\.y).min(), let y1 = pts.map(\.y).max()
            else { return false }
            let box = CGRect(x: x0, y: y0, width: x1 - x0, height: y1 - y0).insetBy(dx: -width / 2, dy: -width / 2)
            return paws.contains { $0.intersects(box) }
        }
    }

    /// Cuts the shapes into pieces for Core Graphics now, if not yet (LookLoader does it off the main thread). Stopped
    /// part way by `isCancelled` (asked between shapes), nothing is kept.
    func preparePieces(isCancelled: () -> Bool = { false }) { _ = builtPieces(isCancelled: isCancelled) }

    @discardableResult
    private func builtPieces(isCancelled: () -> Bool = { false }) -> (pieces: [LookPart: [Piece]], paws: [Piece]) {
        buildLock.lock(); defer { buildLock.unlock() }
        if let built { return built }
        var pieces: [LookPart: [Piece]] = [:]
        for (part, shapes) in shapesByPart {
            var list: [Piece] = []
            for shape in shapes {
                if isCancelled() { return ([:], []) }   // not kept: a later call builds them all
                if LookCheck.wholeFill(shape, in: part) {
                    // The whole part: drawn as one fill of the part's own outline (on the head, where head paint shows).
                    // Its 4 corners are all it keeps; the caller's clip (legs, tail) or the head's cover gives the outline.
                    var piece = Piece(rings: [shape.points.map { CGPoint(x: $0.u, y: $0.v) }], isStroke: false, width: 0,
                                      color: LookPaint.cgColor(shape.color), path: nil)
                    piece.whole = true
                    list.append(piece)
                    continue
                }
                let isFill = shape.paint == .fill
                let split = shape.smooth || part.cutsEveryEdge || !isFill   // as LookCheck.drawnPoints counts
                let head = part == .head
                var rings = [LookPaint.flatten(shape.points, closed: isFill, smooth: shape.smooth, split: split, size: part.restSize, head: head)]
                for hole in shape.holes {
                    rings.append(LookPaint.flatten(hole, closed: true, smooth: shape.smooth, split: split, size: part.restSize, head: head))
                }
                var width: CGFloat = 0
                if case .stroke(let w) = shape.paint { width = CGFloat(w) }
                var piece = Piece(rings: rings.map { $0.map { CGPoint(x: $0.u, y: $0.v) } }, isStroke: !isFill, width: width,
                                  color: LookPaint.cgColor(shape.color), path: nil)
                if part.kind == .bending {
                    // grid units, moved onto the bent limb when drawn
                } else if part == .head && isFill {
                    piece.ball = piece.rings.map { $0.map { HeadBall.point(u: $0.x, v: $0.y) } }
                } else if part == .head {   // a line stops at the map's edges (cut there, not moved onto them)
                    for run in HeadBall.cutToMap(piece.rings[0]) {
                        piece.ball.append(run.points.map { HeadBall.point(u: $0.x, v: $0.y) })
                        piece.ballEnds.append((run.own0, run.own1))
                    }
                } else {
                    piece.rings = piece.rings.map { $0.map { LookPaint.restPoint(part, $0) } }
                    let path = CGMutablePath()
                    for ring in piece.rings {
                        path.addLines(between: ring)
                        if isFill { path.closeSubpath() }
                    }
                    piece.path = path
                }
                list.append(piece)
            }
            pieces[part] = list
        }
        let paws = [LookPaint.tuckedPaws.left, LookPaint.tuckedPaws.right]
        let pawPieces = (pieces[.belly] ?? []).filter { piece in
            guard let box = piece.path?.boundingBoxOfPath.insetBy(dx: -piece.width / 2, dy: -piece.width / 2) else { return false }
            return paws.contains { $0.intersects(box) }
        }
        built = (pieces, pawPieces)
        return (pieces, pawPieces)
    }

    /// The tucked hind paws' paint, body-local: the paw (CatRenderer draws it at y 3–14) down to the curved line under
    /// it (at y 16), so painted toes have no gap above that line. Part of the look format: they show the belly's paint.
    static let tuckedPaws = (left: CGRect(x: -35, y: 1, width: 17, height: 15), right: CGRect(x: 18, y: 1, width: 17, height: 15))

    func has(_ part: LookPart) -> Bool { shapesByPart[part] != nil }

    static func cgColor(_ c: LookColor) -> CGColor {
        CGColor(srgbRed: CGFloat(c.r) / 255, green: CGFloat(c.g) / 255, blue: CGFloat(c.b) / 255, alpha: CGFloat(c.a) / 255)
    }

    // MARK: Cutting shapes into points

    /// The points a ring or line is drawn with: smooth curves (uniform Catmull-Rom) and, where `split`, straight
    /// edges are cut into `LookCheck.pieces` pieces each; other straight edges keep their points. The count is always
    /// `LookCheck.drawnPoints`.
    static func flatten(_ ring: [LookPoint], closed: Bool, smooth: Bool, split: Bool, size: (u: Int64, v: Int64), head: Bool = false) -> [LookPoint] {
        let n = ring.count
        guard split, n >= 2 else { return ring }
        func at(_ i: Int) -> LookPoint { closed ? ring[(i % n + n) % n] : ring[max(0, min(n - 1, i))] }
        var out: [LookPoint] = []
        for i in 0..<(closed ? n : n - 1) {
            let p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2)
            let k = Int(head ? LookCheck.headPieces(p1, p2)
                             : LookCheck.pieces(LookCheck.centi(p2.u) - LookCheck.centi(p1.u), LookCheck.centi(p2.v) - LookCheck.centi(p1.v), size))
            for j in 0..<k {
                let t = Double(j) / Double(k)
                if smooth {
                    let t2 = t * t, t3 = t2 * t
                    func cr(_ a: Double, _ b: Double, _ c: Double, _ d: Double) -> Double {
                        0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3)
                    }
                    out.append(LookPoint(u: cr(p0.u, p1.u, p2.u, p3.u), v: cr(p0.v, p1.v, p2.v, p3.v)))
                } else {
                    out.append(LookPoint(u: p1.u + (p2.u - p1.u) * t, v: p1.v + (p2.v - p1.v) * t))
                }
            }
        }
        if !closed { out.append(ring[n - 1]) }
        return out
    }

    // MARK: Where the grids sit

    /// Head, belly, back and ears: a grid point in the part's rest cat units. Head and body: the part's own local
    /// space (head center, or the seat); ears: head-local at rest (no turn, fold or twitch).
    static func restPoint(_ part: LookPart, _ g: CGPoint) -> CGPoint {
        switch part {
        case .head: return CGPoint(x: -52 + g.x * 1.04, y: -46 + g.y * 0.86)
        case .belly, .back: return CGPoint(x: -52 + g.x * 1.04, y: -62 + g.y * 0.76)
        case .leftEar, .rightEar:
            let (inner, outer, tip) = restEar(isLeft: part == .leftEar)
            let mid = CGPoint(x: (inner.x + outer.x) / 2, y: (inner.y + outer.y) / 2)
            let u = g.x / 100, v = g.y / 100 * 1.08
            return CGPoint(x: inner.x + (outer.x - inner.x) * u + (tip.x - mid.x) * v,
                           y: inner.y + (outer.y - inner.y) * u + (tip.y - mid.y) * v)
        default: return g
        }
    }

    /// An ear's corners at rest, head-local: inner base, outer base, tip (the right ear; the left one is mirrored).
    /// Part of the file format, so fixed here: the renderer's ears (CatRenderer.earCorners with no fold, twitch or
    /// turn) start out the same, and paint follows them from these corners to wherever they are.
    static func restEar(isLeft: Bool) -> (CGPoint, CGPoint, CGPoint) {
        let s: CGFloat = isLeft ? -1 : 1
        return (CGPoint(x: s * 9, y: -16), CGPoint(x: s * 35, y: -5), CGPoint(x: s * 26.4189, y: -51.9424))
    }

    /// The affine transform that takes three points to three others (exact for the head, body and ears, whose
    /// movement is affine).
    static func transform(from a: (CGPoint, CGPoint, CGPoint), to b: (CGPoint, CGPoint, CGPoint)) -> CGAffineTransform {
        let ma = CGAffineTransform(a: a.1.x - a.0.x, b: a.1.y - a.0.y, c: a.2.x - a.0.x, d: a.2.y - a.0.y, tx: a.0.x, ty: a.0.y)
        let mb = CGAffineTransform(a: b.1.x - b.0.x, b: b.1.y - b.0.y, c: b.2.x - b.0.x, d: b.2.y - b.0.y, tx: b.0.x, ty: b.0.y)
        return ma.inverted().concatenating(mb)
    }

    // MARK: Drawing

    /// Belly, back or an ear: the prepared paths under one transform (rest cat units → canvas).
    func drawRigid(_ part: LookPart, in ctx: Canvas, transform: CGAffineTransform) {
        guard has(part) else { return }
        if let g = ctx as? GPUCanvas { gpuDrawRigid(part, in: g, transform: transform); return }
        if LookPaint.fallbackPictures, let cg = ctx.cgContext { fallbackDrawRigid(part, in: cg, transform: transform); return }
        guard let list = pieces[part] else { return }
        ctx.saveGState()
        ctx.concatenate(transform)
        for piece in list { if let path = piece.path { paint(piece, path: path, in: ctx) } }
        ctx.restoreGState()
    }

    private func paint(_ piece: Piece, path: CGPath, in ctx: Canvas) {
        ctx.addPath(path)
        if piece.isStroke {
            ctx.setStrokeColor(piece.color)
            ctx.setLineWidth(piece.width)
            ctx.setLineCap(.round)
            ctx.setLineJoin(.round)
            ctx.strokePath()
        } else {
            ctx.setFillColor(piece.color)
            ctx.fillPath(using: .evenOdd)
        }
    }

    /// The belly under one transform, like drawRigid, with every point first moved sideways by `shift` times its
    /// `weight(y)` (rest units), so its lines keep drawRigid's widths. Edges are cut where the weight changes along them,
    /// so a long edge bends with the move (see turnCut); the cut points and their weights are worked out once.
    func drawShifted(_ part: LookPart, in ctx: Canvas, transform: CGAffineTransform, shift: CGFloat,
                     weight: (CGFloat) -> CGFloat) {
        guard has(part) else { return }
        if let g = ctx as? GPUCanvas { gpuDrawShifted(part, in: g, transform: transform, shift: shift, weight: weight); return }
        if LookPaint.fallbackPictures, let cg = ctx.cgContext {
            fallbackDrawShifted(part, in: cg, transform: transform, shift: shift, weight: weight); return
        }
        guard let list = pieces[part] else { return }
        if turned[part] == nil { turned[part] = LookPaint.turnCut(list, weight: weight) }
        guard let cut = turned[part] else { return }
        ctx.saveGState()
        ctx.concatenate(transform)
        for (n, piece) in list.enumerated() {
            let path = CGMutablePath()
            for ring in cut[n] {   // x, y, weight for every point
                var i = 0
                while i + 2 < ring.count {
                    let q = CGPoint(x: ring[i] + shift * ring[i + 2], y: ring[i + 1])
                    if i == 0 { path.move(to: q) } else { path.addLine(to: q) }
                    i += 3
                }
                if !piece.isStroke { path.closeSubpath() }
            }
            paint(piece, path: path, in: ctx)
        }
        ctx.restoreGState()
    }
    private var turned: [LookPart: [[[CGFloat]]]] = [:]

    /// Cutting edges for drawShifted: each edge into pieces over which the weight changes at most turnStep; if a part
    /// would get more than turnBudget extra points that way, every cut is made coarser by the same factor, so its drawing
    /// stays within the points the checker counted plus turnBudget. The same in lookpaint.js and LookPaint.hpp.
    static let turnStep: CGFloat = 0.04, turnBudget: CGFloat = 300
    static func turnCut(_ list: [Piece], weight: (CGFloat) -> CGFloat) -> [[[CGFloat]]] {
        let rings = list.map { piece in piece.rings.map { ring in (ring: ring, closed: !piece.isStroke, w: ring.map { weight($0.y) }) } }
        func edges(_ r: (ring: [CGPoint], closed: Bool, w: [CGFloat])) -> Int { r.closed ? r.ring.count : max(0, r.ring.count - 1) }
        var need: CGFloat = 0
        for piece in rings { for r in piece { for i in 0..<edges(r) { need += (abs(r.w[(i + 1) % r.ring.count] - r.w[i]) / turnStep).rounded(.up) } } }
        let step = need > turnBudget ? turnStep * need / turnBudget : turnStep
        return rings.map { piece in piece.map { r in
            var out: [CGFloat] = []
            let n = r.ring.count
            for i in 0..<edges(r) {
                let a = r.ring[i], b = r.ring[(i + 1) % n]
                let k = max(1, Int((abs(r.w[(i + 1) % n] - r.w[i]) / step).rounded(.up)))
                for j in 0..<k {
                    let f = CGFloat(j) / CGFloat(k), y = a.y + (b.y - a.y) * f
                    out += [a.x + (b.x - a.x) * f, y, j == 0 ? r.w[i] : weight(y)]
                }
            }
            if !r.closed, let end = r.ring.last { out += [end.x, end.y, r.w[n - 1]] }
            return out
        } }
    }

    /// A leg or the tail: every point moved onto the bent shape. The caller clips when `needsClip` says so.
    func drawBending(_ part: LookPart, in ctx: Canvas, grid: LimbGrid) {
        if let g = ctx as? GPUCanvas { gpuDrawBending(part, in: g, grid: grid); return }
        if LookPaint.fallbackPictures, let cg = ctx.cgContext { fallbackDrawBending(part, in: cg, grid: grid); return }
        drawMapped(part, in: ctx) { grid.map($0) }
    }

    /// The belly's paint on the tucked hind paws (the caller has moved to body-local space and clipped to the paws).
    func drawPawPaint(in ctx: Canvas) {
        if let g = ctx as? GPUCanvas { gpuDrawPawPaint(in: g); return }
        if LookPaint.fallbackPictures, let cg = ctx.cgContext { fallbackDrawPawPaint(in: cg); return }
        for piece in pawPieces { if let path = piece.path { paint(piece, path: path, in: ctx) } }
    }

    /// The head paint on the head ball, turned as the head is this frame (yaw and pitch as for the eyes), tilted and
    /// moved to the head center. Paint turned behind the ball is cut off along its edge.
    /// `cover`: the head's cover (headCover) if the caller has built it this frame already.
    func drawHead(in ctx: Canvas, center: CGPoint, yaw: CGFloat, pitch: CGFloat, tilt: CGFloat, cover: CGPath? = nil) {
        guard has(.head) else { return }
        if let g = ctx as? GPUCanvas {
            gpuDrawHead(in: g, center: center, yaw: yaw, pitch: pitch, tilt: tilt,
                        cover: cover ?? LookPaint.headCover(center: center, yaw: yaw, pitch: pitch, tilt: tilt))
            return
        }
        if LookPaint.fallbackPictures, let cg = ctx.cgContext {
            fallbackDrawHead(in: cg, center: center, yaw: yaw, pitch: pitch, tilt: tilt,
                             cover: cover ?? LookPaint.headCover(center: center, yaw: yaw, pitch: pitch, tilt: tilt))
            return
        }
        guard let list = pieces[.head] else { return }
        let view = HeadBall.View(yaw: yaw, pitch: pitch)
        let c = cos(tilt), s = sin(tilt)
        func place(_ p: CGPoint) -> CGPoint { CGPoint(x: center.x + p.x * c - p.y * s, y: center.y + p.x * s + p.y * c) }
        // A whole-head fill: the head's paint is drawn as one group, cut once to where head paint shows, so no hairline
        // is left where the paint meets that edge.
        let whole = list.contains { $0.whole }
        if whole {
            ctx.saveGState()
            ctx.addPath(cover ?? LookPaint.headCover(center: center, yaw: yaw, pitch: pitch, tilt: tilt)); ctx.clip()
            ctx.beginTransparencyLayer(auxiliaryInfo: nil)
        }
        defer { if whole { ctx.endTransparencyLayer(); ctx.restoreGState() } }
        for piece in list {
            if piece.whole { ctx.setFillColor(piece.color); ctx.fill(ctx.boundingBoxOfClipPath); continue }
            let path = CGMutablePath()
            if !piece.isStroke {
                for (k, ring) in piece.ball.enumerated() {
                    var seen = view.visibleRing(ring)
                    // A ring wholly out of sight that goes round the face (the face map's middle, always in sight):
                    // everything in sight is inside it, so it shows as the ball's outline.
                    if seen.isEmpty && HeadBall.inside(piece.rings[k], 50, 50) { seen = view.outline() }
                    if seen.count >= 2 { path.addLines(between: seen.map(place)); path.closeSubpath() }
                }
                paint(piece, path: path, in: ctx)
                continue
            }
            // A line cut where it goes out of sight or off the map ends flat there; its own ends stay round.
            var dots: [CGPoint] = []
            for (k, ring) in piece.ball.enumerated() {
                let ends = piece.ballEnds[k]
                for run in view.visibleRuns(ring) where run.points.count >= 2 {
                    path.addLines(between: run.points.map(place))
                    if run.ownStart && ends.own0 { dots.append(place(run.points[0])) }
                    if run.ownEnd && ends.own1 { dots.append(place(run.points[run.points.count - 1])) }
                }
            }
            // A see-through line is drawn solid in a layer that's laid on at its alpha.
            let alpha = piece.color.alpha, solid = alpha < 1 ? (piece.color.copy(alpha: 1) ?? piece.color) : piece.color
            ctx.saveGState()
            if alpha < 1 {
                // The layer only as big as the line: with no clip it's the whole canvas (about 0.3 ms each).
                var box = path.boundingBoxOfPath
                for d in dots { box = box.union(CGRect(x: d.x, y: d.y, width: 0, height: 0)) }
                if box.isNull { ctx.restoreGState(); continue }
                ctx.clip(to: box.insetBy(dx: -(piece.width / 2 + 2), dy: -(piece.width / 2 + 2)))
                ctx.setAlpha(alpha); ctx.beginTransparencyLayer(auxiliaryInfo: nil)
            }
            ctx.addPath(path)
            ctx.setStrokeColor(solid); ctx.setLineWidth(piece.width); ctx.setLineCap(.butt); ctx.setLineJoin(.round)
            ctx.strokePath()
            ctx.setFillColor(solid)
            for d in dots { ctx.fillEllipse(in: CGRect(x: d.x - piece.width / 2, y: d.y - piece.width / 2, width: piece.width, height: piece.width)) }
            if alpha < 1 { ctx.endTransparencyLayer() }
            ctx.restoreGState()
        }
    }

    /// Where the head can show paint this frame (canvas points): belly paint goes round it, as the head covers the body.
    static func headCover(center: CGPoint, yaw: CGFloat, pitch: CGFloat, tilt: CGFloat) -> CGPath {
        let c = cos(tilt), s = sin(tilt), path = CGMutablePath()
        let ring = HeadBall.View(yaw: yaw, pitch: pitch).covered()
        path.addLines(between: ring.map { CGPoint(x: center.x + $0.x * c - $0.y * s, y: center.y + $0.x * s + $0.y * c) })
        path.closeSubpath()
        return path
    }

    /// A leg or the tail: every grid point moved by `map` (canvas points), this frame.
    func drawMapped(_ part: LookPart, in ctx: Canvas, map: (CGPoint) -> CGPoint) {
        guard let list = pieces[part] else { return }
        for piece in list {
            if piece.whole { ctx.setFillColor(piece.color); ctx.fill(ctx.boundingBoxOfClipPath); continue }   // inside the caller's clip
            let path = CGMutablePath()
            for ring in piece.rings {
                path.addLines(between: ring.map(map))
                if !piece.isStroke { path.closeSubpath() }
            }
            paint(piece, path: path, in: ctx)
        }
    }
}

/// Where a leg's or the tail's grid sits this frame. u runs along the center line by length, from the shoulder,
/// hip or tail base (0) to the very tip of the paw or tail (100); v runs across, from the inner edge (0) to the
/// outer edge (100) (the tail: its upper edge at rest to its lower edge). Past either end, the grid goes on straight.
struct LimbGrid {
    var inner: [CGPoint]           // samples along the edges, base first
    var outer: [CGPoint]
    private var lengths: [CGFloat] = []   // center-line length at each sample
    private var total: CGFloat = 1        // to the tip: the samples plus `tipLength`
    private var startDir = CGPoint(x: 0, y: 1)
    private var endDir = CGPoint(x: 0, y: 1)

    /// Grid u at each sample along the limb (the grid is straight between them).
    var columns: [CGFloat] { lengths.map { $0 / total * 100 } }

    init(inner: [CGPoint], outer: [CGPoint], tipLength: CGFloat) {
        self.inner = inner
        self.outer = outer
        var sum: CGFloat = 0
        var centers: [CGPoint] = []
        for i in 0..<inner.count {
            let c = CGPoint(x: (inner[i].x + outer[i].x) / 2, y: (inner[i].y + outer[i].y) / 2)
            if let last = centers.last { sum += hypot(c.x - last.x, c.y - last.y) }
            centers.append(c)
            lengths.append(sum)
        }
        total = max(0.001, sum + tipLength)
        func unit(_ a: CGPoint, _ b: CGPoint) -> CGPoint {
            let l = max(0.001, hypot(b.x - a.x, b.y - a.y))
            return CGPoint(x: (b.x - a.x) / l, y: (b.y - a.y) / l)
        }
        if centers.count >= 2 {
            startDir = unit(centers[0], centers[1])
            endDir = unit(centers[centers.count - 2], centers[centers.count - 1])
        }
    }

    func map(_ g: CGPoint) -> CGPoint {
        let s = g.x / 100 * total, w = g.y / 100
        func across(_ i: Int) -> CGPoint {
            CGPoint(x: inner[i].x + (outer[i].x - inner[i].x) * w, y: inner[i].y + (outer[i].y - inner[i].y) * w)
        }
        let last = inner.count - 1
        if s <= 0 {
            let b = across(0)
            return CGPoint(x: b.x + startDir.x * s, y: b.y + startDir.y * s)
        }
        if s >= lengths[last] {
            let b = across(last), extra = s - lengths[last]
            return CGPoint(x: b.x + endDir.x * extra, y: b.y + endDir.y * extra)
        }
        var lo = 0, hi = last
        while hi - lo > 1 {
            let mid = (lo + hi) / 2
            if lengths[mid] <= s { lo = mid } else { hi = mid }
        }
        let f = (s - lengths[lo]) / max(0.001, lengths[hi] - lengths[lo])
        let a = across(lo), b = across(hi)
        return CGPoint(x: a.x + (b.x - a.x) * f, y: a.y + (b.y - a.y) * f)
    }
}

/// The head paint's ball: an egg shape round the head center, 47.5 to each side, 40 up to the top of the head, 30 down
/// to under the chin and 29.6 deep (the eyes sit on it, as the renderer draws them; at the cat's biggest turn its outline
/// still reaches the drawn face's edge). Its map is the face map: the egg taken as a unit ball (x / 47.5, y / 40 above
/// the middle or / 30 below, z / 29.6) and laid flat by an equal-area map centred on the face (Lambert azimuthal): the
/// middle of the face at grid (50, 50), x to the right, y down. The grid's 0–100 square spans `span` of the map's units
/// each way; a point farther than `reach` from the middle (past what any turn shows, before the back of the head) is
/// taken at `reach` in its direction. Part of the look format (docs/look-format.md).
enum HeadBall {
    typealias Point = (x: CGFloat, y: CGFloat, z: CGFloat)
    static let side: CGFloat = 47.5, up: CGFloat = 40, down: CGFloat = 30, deep: CGFloat = 29.6
    static let span: CGFloat = 1.7, reach: CGFloat = 1.72

    /// A head grid point on the ball, head-local (y down, z toward the viewer). Only square roots and arithmetic, in the
    /// same order as every app (lookfile.js, LookPaint.hpp): the same numbers everywhere.
    static func point(u: CGFloat, v: CGFloat) -> Point {
        var X = (u / 50 - 1) * span, Y = (v / 50 - 1) * span
        let r = (X * X + Y * Y).squareRoot()
        if r > reach { X = X * reach / r; Y = Y * reach / r }
        let r2 = X * X + Y * Y, s = (1 - r2 / 4).squareRoot(), uy = Y * s
        return (side * X * s, (uy < 0 ? up : down) * uy, deep * (1 - r2 / 2))
    }

    /// The head grid point of a point on (or near) the ball: the inverse of point(u:v:), the same sums as the website's
    /// headGridPoint (lookfile.js) and LookPaint.hpp.
    static func grid(of p: Point) -> CGPoint {
        var ux = p.x / side, uy = p.y / (p.y < 0 ? up : down), uz = p.z / deep
        let l = (ux * ux + uy * uy + uz * uz).squareRoot()
        if l > 0 { ux /= l; uy /= l; uz /= l }
        let k = (2 / max(1e-12, 1 + uz)).squareRoot()
        return CGPoint(x: 50 + ux * k / span * 50, y: 50 + uy * k / span * 50)
    }

    /// A line (grid points) cut to the map's square: the pieces inside, each with whether its ends are the line's own.
    static func cutToMap(_ line: [CGPoint]) -> [(points: [CGPoint], own0: Bool, own1: Bool)] {
        var runs: [(points: [CGPoint], own0: Bool, own1: Bool)] = [], run: [CGPoint] = [], own0 = true
        guard line.count >= 2 else { return [] }
        for i in 0..<(line.count - 1) {
            let a = line[i], b = line[i + 1], dx = b.x - a.x, dy = b.y - a.y
            var t0: CGFloat = 0, t1: CGFloat = 1, seen = true
            for (p, q) in [(-dx, a.x), (dx, 100 - a.x), (-dy, a.y), (dy, 100 - a.y)] {
                if p == 0 { if q < 0 { seen = false } } else if p < 0 { t0 = max(t0, q / p) } else { t1 = min(t1, q / p) }
            }
            if !seen || t0 > t1 {
                if !run.isEmpty { runs.append((run, own0, false)); run = [] }
                continue
            }
            if run.isEmpty { run = [CGPoint(x: a.x + dx * t0, y: a.y + dy * t0)]; own0 = i == 0 && t0 == 0 }
            run.append(CGPoint(x: a.x + dx * t1, y: a.y + dy * t1))
            if t1 < 1 { runs.append((run, own0, false)); run = [] }
        }
        if !run.isEmpty { runs.append((run, own0, true)) }
        return runs
    }

    /// Whether grid point (x, y) is inside a ring of grid points (even-odd).
    static func inside(_ ring: [CGPoint], _ x: CGFloat, _ y: CGFloat) -> Bool {
        var hit = false
        var j = ring.count - 1
        for i in 0..<ring.count {
            let a = ring[i], b = ring[j]
            if (a.y > y) != (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x { hit.toggle() }
            j = i
        }
        return hit
    }

    /// The ball turned as the head is (the same turn as projectHead3D).
    struct View {
        // The turn's rows: x' = r0 · p, y' = r1 · p, z' = r2 · p.
        let r0: (CGFloat, CGFloat, CGFloat), r1: (CGFloat, CGFloat, CGFloat), r2: (CGFloat, CGFloat, CGFloat)
        // Each half of the egg (top: 40 up, bottom: 30 down) as seen: B = R·diag(side², b², deep²)·Rᵀ, and the
        // inverse of its top-left 2 × 2, whose ellipse is that half's outline on the screen.
        private let halves: [(b: CGFloat, b20: CGFloat, b21: CGFloat, s00: CGFloat, s01: CGFloat, s11: CGFloat)]

        init(yaw: CGFloat, pitch: CGFloat) {
            let cy = cos(yaw), sy = sin(yaw), cp = cos(pitch), sp = sin(pitch)
            r0 = (cy, 0, sy); r1 = (-sy * sp, cp, cy * sp); r2 = (-sy * cp, -sp, cy * cp)
            var h: [(b: CGFloat, b20: CGFloat, b21: CGFloat, s00: CGFloat, s01: CGFloat, s11: CGFloat)] = []
            for b in [HeadBall.up, HeadBall.down] {
                let d = (HeadBall.side * HeadBall.side, b * b, HeadBall.deep * HeadBall.deep)
                func dot(_ p: (CGFloat, CGFloat, CGFloat), _ q: (CGFloat, CGFloat, CGFloat)) -> CGFloat {
                    p.0 * q.0 * d.0 + p.1 * q.1 * d.1 + p.2 * q.2 * d.2
                }
                let b00 = dot(r0, r0), b01 = dot(r0, r1), b11 = dot(r1, r1), det = b00 * b11 - b01 * b01
                h.append((b, dot(r2, r0), dot(r2, r1), b11 / det, -b01 / det, b00 / det))
            }
            halves = h
        }

        func turn(_ p: Point) -> Point {
            (r0.0 * p.x + r0.1 * p.y + r0.2 * p.z, r1.0 * p.x + r1.1 * p.y + r1.2 * p.z, r2.0 * p.x + r2.1 * p.y + r2.2 * p.z)
        }

        /// How much a point of the ball faces the viewer now (its surface's turned normal, toward the viewer): seen
        /// when it's 0 or more.
        func facing(_ p: Point) -> CGFloat {
            let b = p.y < 0 ? HeadBall.up : HeadBall.down
            let n = (p.x / (HeadBall.side * HeadBall.side), p.y / (b * b), p.z / (HeadBall.deep * HeadBall.deep))
            return r2.0 * n.0 + r2.1 * n.1 + r2.2 * n.2
        }

        /// The ball's outline as seen now, in the direction `angle` from its center: the outline of the half of the egg
        /// that the outline point belongs to.
        func edge(_ angle: CGFloat) -> CGPoint {
            let dx = cos(angle), dy = sin(angle)
            var best: (r: CGFloat, own: Bool) = (0, false)
            for h in halves {
                let r = 1 / sqrt(h.s00 * dx * dx + 2 * h.s01 * dx * dy + h.s11 * dy * dy)
                let sx = r * (h.s00 * dx + h.s01 * dy), sy = r * (h.s01 * dx + h.s11 * dy)
                let pz = h.b20 * sx + h.b21 * sy
                let y = r0.1 * r * dx + r1.1 * r * dy + r2.1 * pz   // that outline point, head-local y
                let own = h.b == HeadBall.up ? y <= 0 : y >= 0
                if (own && !best.own) || (own == best.own && r > best.r) { best = (r, own) }
            }
            return CGPoint(x: best.r * dx, y: best.r * dy)
        }

        /// A closed ring as seen: the part facing the viewer, and where it goes round the back, the ball's outline from
        /// where it went out of sight to where it comes back (going the way the hidden part goes round).
        func visibleRing(_ ring: [Point]) -> [CGPoint] {
            let p = ring.map(turn), f = ring.map(facing), n = p.count
            guard let start = f.firstIndex(where: { $0 >= 0 }) else { return [] }
            if !f.contains(where: { $0 < 0 }) { return p.map { CGPoint(x: $0.x, y: $0.y) } }
            var out: [CGPoint] = []
            var exitAngle: CGFloat = 0, sweep: CGFloat = 0, last: CGFloat = 0
            func wrap(_ a: CGFloat) -> CGFloat { var d = a.truncatingRemainder(dividingBy: 2 * .pi); if d > .pi { d -= 2 * .pi }; if d < -.pi { d += 2 * .pi }; return d }
            for k in 0..<n {
                let i = (start + k) % n, j = (start + k + 1) % n
                let a = p[i], b = p[j]
                if f[i] >= 0 { out.append(CGPoint(x: a.x, y: a.y)) }
                if (f[i] >= 0) == (f[j] >= 0) {
                    if f[j] < 0 { let ang = atan2(b.y, b.x); sweep += wrap(ang - last); last = ang }
                    continue
                }
                let t = f[i] / (f[i] - f[j]), c = CGPoint(x: a.x + (b.x - a.x) * t, y: a.y + (b.y - a.y) * t)
                if f[i] >= 0 {   // goes out of sight
                    out.append(c)
                    exitAngle = atan2(c.y, c.x); last = exitAngle; sweep = 0
                    let ang = atan2(b.y, b.x); sweep += wrap(ang - last); last = ang
                } else {         // comes back
                    sweep += wrap(atan2(c.y, c.x) - last)
                    let steps = max(1, Int(abs(sweep) / (5 * .pi / 180)))
                    for s in 1..<steps { out.append(edge(exitAngle + sweep * CGFloat(s) / CGFloat(steps))) }
                    out.append(c)
                }
            }
            return out
        }

        /// A line as seen: its pieces facing the viewer, each with whether its ends are the line's own (not cut).
        func visibleRuns(_ line: [Point]) -> [(points: [CGPoint], ownStart: Bool, ownEnd: Bool)] {
            let p = line.map(turn), f = line.map(facing)
            var runs: [(points: [CGPoint], ownStart: Bool, ownEnd: Bool)] = []
            var run: [CGPoint] = [], ownStart = true
            for i in 0..<p.count {
                if f[i] >= 0 { run.append(CGPoint(x: p[i].x, y: p[i].y)) }
                guard i + 1 < p.count else { break }
                if (f[i] >= 0) != (f[i + 1] >= 0) {
                    let t = f[i] / (f[i] - f[i + 1])
                    run.append(CGPoint(x: p[i].x + (p[i + 1].x - p[i].x) * t, y: p[i].y + (p[i + 1].y - p[i].y) * t))
                    if f[i] >= 0 { runs.append((run, ownStart, false)); run = [] } else { ownStart = false }
                }
            }
            if !run.isEmpty { runs.append((run, ownStart, true)) }
            return runs
        }

        /// Where the head can show paint now: the map's edges as seen, pulled in a little, so belly paint goes under the
        /// head paint's rim instead of leaving a hairline between them.
        /// The ball's outline as seen now: a point every 5°.
        func outline() -> [CGPoint] { (0..<72).map { edge(CGFloat($0) * 5 * .pi / 180) } }

        /// Where the head can show paint now: the ball's whole outline (the face map reaches past every side any turn
        /// shows), pulled in a little so belly paint goes under its rim.
        func covered() -> [CGPoint] {
            outline().map { CGPoint(x: $0.x * 0.985, y: $0.y * 0.985) }
        }
    }
}
