import AppKit
import CoreGraphics

// MARK: - A look, ready to draw
//
// Every shape is cut into points once, when the look is loaded, exactly as `LookCheck.drawnPoints` counts them
// (pieces of at most 3 cat units for smooth curves, and for every edge on the head, legs and the tail). Drawing then
// only moves points: the belly and ears with one affine transform each, the head point by point around its rounded
// front, legs and the tail point by point along their bent shape. No pictures are cached (the architecture agent
// measured vectors as cheaper on the Mac).
// windows/src/LookPaint.hpp does the same for the Windows app; docs/look-format.md has the rules.

final class LookPaint {
    struct Piece {
        var rings: [[CGPoint]]     // a fill's outline and holes (closed), or a stroke's one line (open)
        var isStroke: Bool
        var width: CGFloat         // strokes: cat units
        var color: CGColor
        var path: CGPath?          // belly, back and ears: the whole piece, in the part's rest cat units
    }

    let look: Look
    let coat: CatCoatTheme
    /// Belly, back, ears: points in the part's rest cat units (see `restPoint`). Head, legs and tail: grid units.
    private(set) var pieces: [LookPart: [Piece]] = [:]
    /// Legs and tail: true when some paint could fall outside the drawn part, so it has to be clipped.
    private(set) var needsClip: [LookPart: Bool] = [:]
    /// The belly pieces that reach the tucked hind paws (sitting), which show the belly's paint.
    private(set) var pawPieces: [Piece] = []
    /// The look's colors (fur, nose, mouth, whiskers, outline, pads, eyes).
    let colors: [LookColorKey: NSColor]

    init(_ look: Look) {
        self.look = look
        colors = look.colors.mapValues {
            NSColor(srgbRed: CGFloat($0.r) / 255, green: CGFloat($0.g) / 255, blue: CGFloat($0.b) / 255, alpha: CGFloat($0.a) / 255)
        }
        switch look.base {
        case .black: coat = .classicBlack
        case .siamese: coat = .siamese
        case .shorthair: coat = .shorthair
        case .orangeWhite: coat = .orangeWhite
        }
        for (part, shapes) in look.parts where !shapes.isEmpty {
            var list: [Piece] = []
            var clip = false
            for shape in shapes {
                let isFill = shape.paint == .fill
                let split = shape.smooth || part.cutsEveryEdge || !isFill   // as LookCheck.drawnPoints counts
                var rings = [LookPaint.flatten(shape.points, closed: isFill, smooth: shape.smooth, split: split, size: part.restSize)]
                for hole in shape.holes {
                    rings.append(LookPaint.flatten(hole, closed: true, smooth: shape.smooth, split: split, size: part.restSize))
                }
                var width: CGFloat = 0
                if case .stroke(let w) = shape.paint { width = CGFloat(w); clip = true }
                var piece = Piece(rings: rings.map { $0.map { CGPoint(x: $0.u, y: $0.v) } }, isStroke: !isFill, width: width,
                                  color: LookPaint.cgColor(shape.color), path: nil)
                if part.kind == .bending {
                    // Paint that stays inside the grid stays inside the leg (u up to 70: past that, a short arm's
                    // round paw begins), so it needs no clip.
                    let uMax: CGFloat = part == .tail ? 90 : 70   // the tail's round tip begins past about 90
                    if piece.rings.joined().contains(where: { $0.x < 0 || $0.x > uMax || $0.y < 0 || $0.y > 100 }) { clip = true }
                } else if part != .head {   // the head's points move one by one (drawMapped)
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
            needsClip[part] = clip
        }
        let paws = [LookPaint.tuckedPaws.left, LookPaint.tuckedPaws.right]
        pawPieces = (pieces[.belly] ?? []).filter { piece in
            guard let box = piece.path?.boundingBoxOfPath.insetBy(dx: -piece.width / 2, dy: -piece.width / 2) else { return false }
            return paws.contains { $0.intersects(box) }
        }
    }

    /// The tucked hind paws, body-local (CatRenderer draws them here). Part of the look format: they show the belly's
    /// paint.
    static let tuckedPaws = (left: CGRect(x: -35, y: 3, width: 17, height: 11), right: CGRect(x: 18, y: 3, width: 17, height: 11))

    /// How much a head-local point of the head paint turns with the head: 1 in the middle of the face (it moves
    /// exactly like the eyes), easing to 0 at the edge, where the face's outline hardly moves as the head turns. So
    /// paint reaches the outline at every turn and follows the eyes, and nothing folds over itself (checked for every
    /// turn the cat makes).
    static func headTurn(_ x: CGFloat, _ y: CGFloat) -> CGFloat {
        let t = min(1, max(0, (1 - sqrt(pow(x / 46, 2) + pow(y / 40, 2))) / 0.45))
        return t * t * (3 - 2 * t)
    }

    func has(_ part: LookPart) -> Bool { pieces[part] != nil }

    static func cgColor(_ c: LookColor) -> CGColor {
        CGColor(srgbRed: CGFloat(c.r) / 255, green: CGFloat(c.g) / 255, blue: CGFloat(c.b) / 255, alpha: CGFloat(c.a) / 255)
    }

    // MARK: Cutting shapes into points

    /// The points a ring or line is drawn with: smooth curves (uniform Catmull-Rom) and, where `split`, straight
    /// edges are cut into `LookCheck.pieces` pieces each; other straight edges keep their points. The count is always
    /// `LookCheck.drawnPoints`.
    static func flatten(_ ring: [LookPoint], closed: Bool, smooth: Bool, split: Bool, size: (u: Int64, v: Int64)) -> [LookPoint] {
        let n = ring.count
        guard split, n >= 2 else { return ring }
        func at(_ i: Int) -> LookPoint { closed ? ring[(i % n + n) % n] : ring[max(0, min(n - 1, i))] }
        var out: [LookPoint] = []
        for i in 0..<(closed ? n : n - 1) {
            let p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2)
            let k = Int(LookCheck.pieces(LookCheck.centi(p2.u) - LookCheck.centi(p1.u),
                                         LookCheck.centi(p2.v) - LookCheck.centi(p1.v), size))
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
    func drawRigid(_ part: LookPart, in ctx: CGContext, transform: CGAffineTransform) {
        guard let list = pieces[part] else { return }
        ctx.saveGState()
        ctx.concatenate(transform)
        for piece in list { if let path = piece.path { paint(piece, path: path, in: ctx) } }
        ctx.restoreGState()
    }

    private func paint(_ piece: Piece, path: CGPath, in ctx: CGContext) {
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

    /// A leg or the tail: every point moved onto the bent shape. The caller clips when `needsClip` says so.
    func drawBending(_ part: LookPart, in ctx: CGContext, grid: LimbGrid) {
        drawMapped(part, in: ctx) { grid.map($0) }
    }

    /// The belly's paint on the tucked hind paws (the caller has moved to body-local space and clipped to the paws).
    func drawPawPaint(in ctx: CGContext) {
        for piece in pawPieces { if let path = piece.path { paint(piece, path: path, in: ctx) } }
    }

    /// The head, a leg or the tail: every grid point moved by `map` (canvas points), this frame.
    func drawMapped(_ part: LookPart, in ctx: CGContext, map: (CGPoint) -> CGPoint) {
        guard let list = pieces[part] else { return }
        for piece in list {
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
