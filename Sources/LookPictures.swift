import Foundation
import AppKit
import Metal

/// A look's paint as pictures, for the GPU: each part's paint is drawn once (by the GPU) into a picture of the part
/// laid out flat, and every frame the GPU lays the picture onto the part as it is posed. So a frame costs the same
/// however much paint there is.
///
/// Each picture covers the whole area paint may use: grid −50…150 (the file's coordinate limits), in the part's rest
/// cat units at `density` pixels per cat unit; the head, its face map 0…100 (paint past the map's edges never shows),
/// square, at about `density` pixels per cat unit (the face map is equal-area).
/// Lines are drawn into the picture, so they bend and stretch with the part, like paint on a body.
final class LookPictures {
    struct Picture {
        let tex: MTLTexture
        /// What the picture covers: rest cat units (head: grid units of the map). Its first row is `rect.minY`.
        let rect: CGRect
    }

    static let density: CGFloat = 4
    private(set) var parts: [LookPart: Picture] = [:]
    /// Time to build them all (ms), for the bench.
    private(set) var buildMs: Double = 0
    /// False if `isCancelled` stopped the building part way (then these pictures mustn't be kept).
    private(set) var complete = true

    /// No pictures (a frame that already failed draws nothing more).
    static let none = LookPictures()
    private init() {}

    /// Made by the GPU (fast for any amount of paint). Can run off the main thread: it uses its own canvas.
    /// `isCancelled` is asked between pieces and batches; once it says yes, building stops and `complete` is false.
    init(_ paint: LookPaint, gpu: GPUCanvas.GPU, isCancelled: () -> Bool = { false }) {
        LookPaint.countIfMainThread()
        let t0 = DispatchTime.now().uptimeNanoseconds
        if let canvas = GPUCanvas() {
            canvas.flushLimit = 16 << 20   // send the work in pieces of about 16 MB, so huge lines don't pile up
            for (part, list) in LookPictures.pictureShapes(paint) {
                if isCancelled() { complete = false; break }
                guard let p = LookPictures.buildGPU(part, list, canvas: canvas, isCancelled: isCancelled) else {
                    if isCancelled() || canvas.failed { complete = false; break }   // not kept: made again when needed
                    continue
                }
                parts[part] = p
            }
        } else {
            complete = false
        }
        buildMs = Double(DispatchTime.now().uptimeNanoseconds - t0) / 1e6
    }

    /// What to draw into a part's picture, straight from the look's shapes (the base cat's pattern first), in the
    /// picture's own units (`rect(for:)`): straight edges stay one edge (a picture needs no cutting into pieces); smooth
    /// curves are cut as the drawing cuts them.
    static func pictureShapes(_ paint: LookPaint) -> [LookPart: [LookPaint.Piece]] {
        let look = paint.look
        var all = LookCheck.builtinLooks[look.base]?.parts ?? [:]
        for (part, shapes) in look.parts { all[part, default: []] += shapes }
        var out: [LookPart: [LookPaint.Piece]] = [:]
        for (part, shapes) in all where !shapes.isEmpty {
            let scale = restScale(part)
            func place(_ g: LookPoint) -> CGPoint {
                if part == .head { return CGPoint(x: g.u, y: g.v) }
                if part.kind == .bending { return CGPoint(x: g.u * scale.width, y: g.v * scale.height) }
                return LookPaint.restPoint(part, CGPoint(x: g.u, y: g.v))
            }
            var list: [LookPaint.Piece] = []
            for shape in shapes {
                let color = LookPaint.cgColor(shape.color)
                if LookCheck.wholeFill(shape, in: part) {
                    var piece = LookPaint.Piece(rings: [], isStroke: false, width: 0, color: color, path: nil)
                    piece.whole = true
                    list.append(piece); continue
                }
                let isFill = shape.paint == .fill
                func ring(_ pts: [LookPoint], closed: Bool) -> [CGPoint] {
                    let flat = shape.smooth
                        ? LookPaint.flatten(pts, closed: closed, smooth: true, split: true, size: part.restSize, head: part == .head) : pts
                    return flat.map(place)
                }
                var rings = [ring(shape.points, closed: isFill)]
                if isFill { rings += shape.holes.map { ring($0, closed: true) } }
                // A head line stops at the map's edges (cut there, as the Core Graphics drawing does): no dabs outside
                // the map, where the map's stretch means nothing.
                if part == .head && !isFill { rings = HeadBall.cutToMap(rings[0]).map(\.points).filter { !$0.isEmpty } }
                var width: CGFloat = 0
                if case .stroke(let w) = shape.paint { width = CGFloat(w) }
                list.append(LookPaint.Piece(rings: rings, isStroke: !isFill, width: width, color: color, path: nil))
            }
            out[part] = list
        }
        return out
    }

    /// The picture's size in pixels. The head's is square: `density` pixels a cat unit across the middle of the face
    /// (the face map is equal-area, so about as many everywhere): 4 × 47.5 × 2 × 1.7 = 646, as on the website.
    static func pixelSize(_ part: LookPart, _ r: CGRect) -> (Int, Int) {
        if part == .head {
            let n = Int((density * HeadBall.side * 2 * HeadBall.span).rounded(.up))
            return (n, n)
        }
        return (max(1, Int((r.width * density).rounded(.up))), max(1, Int((r.height * density).rounded(.up))))
    }

    private static func buildGPU(_ part: LookPart, _ list: [LookPaint.Piece], canvas: GPUCanvas, isCancelled: () -> Bool) -> Picture? {
        let gpu = canvas.gpu
        let r = rect(for: part)
        let (w, h) = pixelSize(part, r)
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: true)
        d.usage = [.renderTarget, .shaderRead]; d.storageMode = .private
        guard let tex = gpu.device.makeTexture(descriptor: d), let cb = gpu.queue.makeCommandBuffer() else { return nil }
        canvas.begin(into: tex, scale: 1, commandBuffer: cb)
        canvas.scaleBy(x: CGFloat(w) / r.width, y: CGFloat(h) / r.height)
        canvas.translateBy(x: -r.minX, y: -r.minY)
        let m = canvas.userSpaceToDeviceSpaceTransform
        var stopped = false
        for piece in list {
            if isCancelled() { stopped = true; break }
            canvas.setFillColor(piece.color)
            if piece.whole { canvas.fill(r.insetBy(dx: -1, dy: -1)); continue }
            let rings = piece.rings   // already in the picture's units (pictureShapes; head lines cut at the map's edges)
            if piece.isStroke {
                canvas.fillUnion(color: piece.color) { send in
                    for ring in rings where !stopped {
                        let ok = lineTriangles(ring, half: piece.width / 2, m: m, onHead: part == .head) { tris in
                            send(tris)
                            return !isCancelled()
                        }
                        if !ok { stopped = true }
                    }
                }
                if stopped { break }
            } else {
                let p = CGMutablePath()
                for ring in rings { p.addLines(between: ring); p.closeSubpath() }
                canvas.addPath(p); canvas.fillPath(using: .evenOdd)
            }
        }
        let last = canvas.end() ?? cb
        if stopped || canvas.failed { last.commit(); return nil }   // what was sent is finished off and dropped
        if let bl = last.makeBlitCommandEncoder() { bl.generateMipmaps(for: tex); bl.endEncoding() }
        last.commit()
        last.waitUntilCompleted()
        return Picture(tex: tex, rect: r)
    }

    /// How a picture's units stretch near a point: a step (dx, dy) there is as long on the part as the step
    /// (a·dx + b·dy, c·dy) (the lower-triangular factor of the map's metric). Flat parts: 1, 0, 1.
    struct Stretch {
        var a: CGFloat, b: CGFloat, c: CGFloat
        static let none = Stretch(a: 1, b: 0, c: 1)
        /// A step on the map → that step on the part (cat units).
        func toPart(_ dx: CGFloat, _ dy: CGFloat) -> CGVector { CGVector(dx: a * dx + b * dy, dy: c * dy) }
        /// A step on the part → that step on the map.
        func toMap(_ tx: CGFloat, _ ty: CGFloat) -> CGVector { let y = ty / c; return CGVector(dx: (tx - b * y) / a, dy: y) }
        func mean(_ o: Stretch) -> Stretch { Stretch(a: (a + o.a) / 2, b: (b + o.b) / 2, c: (c + o.c) / 2) }
    }

    /// A line with round ends and joins, as triangles (device pixels), handed to `send` in batches of about `batch`
    /// points; `send` returns false to stop, and then so does this. The work grows with the line's points, not its
    /// length: a quad per piece, a fan over only the outside of each turn (one triangle for a tiny one), and a disc
    /// at each end. `onHead`: the line is on the head's face map, which stretches (not always along x and y), so its pen
    /// is a circle of the line's width on the head ball (an ellipse on the map, headStretch); its points are taken onto
    /// the map's rim first, as the ball takes them, and its pieces are cut every 5 cat units on the ball (as the Core
    /// Graphics drawing cuts them) so the width follows the stretch. As headLineTriangles on the website.
    @discardableResult
    static func lineTriangles(_ line: [CGPoint], half: CGFloat, m: CGAffineTransform, onHead: Bool = false,
                              batch: Int = 1 << 16, send: ([SIMD2<Float>]) -> Bool) -> Bool {
        guard !line.isEmpty, half > 0 else { return true }
        let line = onHead ? line.map(HeadBall.onDisk) : line
        var out: [SIMD2<Float>] = []
        out.reserveCapacity(batch + 128)
        var going = true
        let pxX = (m.a * m.a + m.b * m.b).squareRoot(), pxY = (m.c * m.c + m.d * m.d).squareRoot()   // pixels per unit
        func v(_ p: CGPoint) -> SIMD2<Float> { let q = p.applying(m); return SIMD2(Float(q.x), Float(q.y)) }
        func v(_ p: CGPoint, _ e: CGVector, _ sign: CGFloat) -> SIMD2<Float> { v(CGPoint(x: p.x + sign * e.dx, y: p.y + sign * e.dy)) }
        func st(_ p: CGPoint) -> Stretch { onHead ? headStretch(p) : .none }
        func flushIfFull() {
            guard out.count >= batch else { return }
            if going { going = send(out) }
            out.removeAll(keepingCapacity: true)
        }
        func sides(_ s: Stretch) -> Int {   // of a whole disc, by its size in pixels
            let ex = s.toMap(half, 0), ey = s.toMap(0, half)
            let r = max(((ex.dx * pxX) * (ex.dx * pxX) + (ex.dy * pxY) * (ex.dy * pxY)).squareRoot(),
                        ((ey.dx * pxX) * (ey.dx * pxX) + (ey.dy * pxY) * (ey.dy * pxY)).squareRoot())
            return max(8, min(40, Int((r * 1.2).rounded(.up))))
        }
        // The pen: a circle of radius `half` on the part, taken onto the map. A fan's points go round it by turning one
        // vector a fixed step at a time (no sine or cosine per point).
        func fan(_ p: CGPoint, _ s: Stretch, from a0: CGFloat, sweep: CGFloat, steps: Int) {
            let n = max(1, steps)
            let c = v(p)
            let step = sweep / CGFloat(n), cs = cos(step), sn = sin(step)
            var ux = cos(a0), uy = sin(a0)
            var last = v(p, s.toMap(ux * half, uy * half), 1)
            for _ in 0..<n {
                (ux, uy) = (ux * cs - uy * sn, ux * sn + uy * cs)
                let q = v(p, s.toMap(ux * half, uy * half), 1)
                out.append(c); out.append(last); out.append(q)
                last = q
            }
            flushIfFull()
        }
        var prev = line[0], sPrev = st(prev), prevDir: CGVector? = nil
        fan(prev, sPrev, from: 0, sweep: 2 * .pi, steps: sides(sPrev))   // the round start
        func visit(_ p: CGPoint) {
            let s1 = st(p)
            let t = sPrev.mean(s1).toPart(p.x - prev.x, p.y - prev.y)   // the piece on the part (cat units)
            let len = (t.dx * t.dx + t.dy * t.dy).squareRoot()
            guard len > 1e-6 else { return }
            let d = CGVector(dx: t.dx / len, dy: t.dy / len)
            if let d0 = prevDir {
                // The turn at prev. The normal n is the direction turned +90 degrees: turning toward +n leaves the gap
                // on the -n side, and the other way round. Only the gap gets a fan, even a tiny one (one triangle): on a
                // stretched map a straight line turns a little at every joint, and an unfilled sliver opens multisamples
                // as a faint seam across a thick line (found by the feature agent on the website).
                let turn = atan2(d0.dx * d.dy - d0.dy * d.dx, d0.dx * d.dx + d0.dy * d.dy)
                if abs(turn) > 1e-6 {
                    let n0 = atan2(d0.dx, -d0.dy)
                    let steps = max(1, Int((abs(turn) / (2 * .pi) * CGFloat(sides(sPrev))).rounded(.up)))
                    fan(prev, sPrev, from: turn > 0 ? n0 + .pi : n0, sweep: turn, steps: steps)
                }
            }
            let nA = sPrev.toMap(-d.dy * half, d.dx * half), nB = s1.toMap(-d.dy * half, d.dx * half)
            let a1 = v(prev, nA, 1), a2 = v(prev, nA, -1), b1 = v(p, nB, 1), b2 = v(p, nB, -1)
            out.append(a1); out.append(b1); out.append(b2); out.append(a1); out.append(b2); out.append(a2)
            flushIfFull()
            prevDir = d; prev = p; sPrev = s1
        }
        var i = 1
        while i < line.count && going {
            let a = line[i - 1], b = line[i]
            if !onHead {
                // A point on a straight stretch (smooth curves between two points can be straight, cut into many
                // pieces) needs no quad or turn of its own: the stretch is drawn as one quad.
                if i + 1 < line.count {
                    let c = line[i + 1]
                    let ax = b.x - prev.x, ay = b.y - prev.y, bx = c.x - b.x, by = c.y - b.y
                    let la = (ax * ax + ay * ay).squareRoot(), lb = (bx * bx + by * by).squareRoot()
                    if la > 1e-9 && lb > 1e-9 && abs(ax * by - ay * bx) < 1e-4 * la * lb && ax * bx + ay * by > 0 { i += 1; continue }
                }
                visit(b)
                i += 1
                continue
            }
            let t = st(CGPoint(x: (a.x + b.x) / 2, y: (a.y + b.y) / 2)).toPart(b.x - a.x, b.y - a.y)
            let pieces = max(1, Int(((t.dx * t.dx + t.dy * t.dy).squareRoot() / 5).rounded(.up)))
            for k in 1...pieces {
                let f = CGFloat(k) / CGFloat(pieces)
                visit(k == pieces ? b : CGPoint(x: a.x + (b.x - a.x) * f, y: a.y + (b.y - a.y) * f))
            }
            i += 1
        }
        if going && line.count > 1 { fan(prev, sPrev, from: 0, sweep: 2 * .pi, steps: sides(sPrev)) }   // the round end
        if going && !out.isEmpty { going = send(out) }
        return going
    }

    /// How the face map stretches near grid point p, from head ball points a short step away: half a grid unit, or
    /// less near the map's rim so the steps stay inside it (past the rim the map holds still, and its stretch would
    /// read as nothing: a pen there would grow without end). a and c are kept above 0.05 just in case. As headMetric
    /// on the website.
    static func headStretch(_ p: CGPoint) -> Stretch {
        let r = ((p.x - 50) * (p.x - 50) + (p.y - 50) * (p.y - 50)).squareRoot()
        let h = max(1e-3, min(0.5, (HeadBall.rim - r) / 2))
        func step(_ q: HeadBall.Point, _ o: HeadBall.Point) -> (CGFloat, CGFloat, CGFloat) {
            ((q.x - o.x) / (2 * h), (q.y - o.y) / (2 * h), (q.z - o.z) / (2 * h))
        }
        let ju = step(HeadBall.point(u: p.x + h, v: p.y), HeadBall.point(u: p.x - h, v: p.y))
        let jv = step(HeadBall.point(u: p.x, v: p.y + h), HeadBall.point(u: p.x, v: p.y - h))
        let g11 = ju.0 * ju.0 + ju.1 * ju.1 + ju.2 * ju.2, g12 = ju.0 * jv.0 + ju.1 * jv.1 + ju.2 * jv.2
        let g22 = jv.0 * jv.0 + jv.1 * jv.1 + jv.2 * jv.2
        let a = max(0.05, g11.squareRoot()), b = g12 / a, c = max(0.05, max(0, g22 - b * b).squareRoot())
        return Stretch(a: a, b: b, c: c)
    }

    /// A bending part's rest cat units: grid u, v times its rest size over 100.
    static func restScale(_ part: LookPart) -> CGSize {
        CGSize(width: CGFloat(part.restSize.u) / 100, height: CGFloat(part.restSize.v) / 100)
    }

    static func rect(for part: LookPart) -> CGRect {
        switch part.kind {
        case _ where part == .head:
            return CGRect(x: 0, y: 0, width: 100, height: 100)
        case .surface, .ear:
            let corners = [CGPoint(x: -50, y: -50), CGPoint(x: 150, y: -50), CGPoint(x: -50, y: 150), CGPoint(x: 150, y: 150)]
                .map { LookPaint.restPoint(part, $0) }
            let xs = corners.map(\.x), ys = corners.map(\.y)
            return CGRect(x: xs.min()!, y: ys.min()!, width: xs.max()! - xs.min()!, height: ys.max()! - ys.min()!)
        case .bending:
            let s = restScale(part)
            return CGRect(x: -50 * s.width, y: -50 * s.height, width: 200 * s.width, height: 200 * s.height)
        }
    }
}

// MARK: Laying the pictures on, for the GPU

extension LookPaint {
    /// Makes the pictures now if the GPU draws the cat (LookLoader calls this off the main thread). Stopped part way by
    /// `isCancelled`, nothing is kept.
    func preparePictures(isCancelled: () -> Bool = { false }) {
        guard gpuPictures == nil, GPUCanvas.drawsWithGPU, let gpu = GPUCanvas.GPU.shared else { return }
        let p = LookPictures(self, gpu: gpu, isCancelled: isCancelled)
        if p.complete { gpuPictures = p }
    }

    /// This look's pictures for `gpu` (made the first time, if LookLoader hasn't already). If they can't all be made
    /// (something on the GPU failed), they aren't kept: the frame is marked failed, so it isn't shown and counts toward
    /// the window giving up the GPU (OverlayWindow), and the rest of the frame doesn't try again.
    func pictures(for gpu: GPUCanvas) -> LookPictures {
        if let p = gpuPictures as? LookPictures { return p }
        if gpu.failed { return LookPictures.none }
        let p = LookPictures(self, gpu: gpu.gpu)
        if p.complete { gpuPictures = p } else { gpu.markFailed() }
        return p
    }

    /// Belly, back or an ear, under one transform (rest cat units → canvas).
    func gpuDrawRigid(_ part: LookPart, in g: GPUCanvas, transform: CGAffineTransform) {
        guard let pic = pictures(for: g).parts[part] else { return }
        let m = transform.concatenating(g.userSpaceToDeviceSpaceTransform), r = pic.rect
        g.drawTexture(pic.tex, corners: [CGPoint(x: r.minX, y: r.minY).applying(m), CGPoint(x: r.maxX, y: r.minY).applying(m),
                                         CGPoint(x: r.minX, y: r.maxY).applying(m), CGPoint(x: r.maxX, y: r.maxY).applying(m)], smooth: true)
    }

    /// The belly with its chest turned: each row moved sideways by `shift` times its weight, as drawShifted does.
    func gpuDrawShifted(_ part: LookPart, in g: GPUCanvas, transform: CGAffineTransform, shift: CGFloat, weight: (CGFloat) -> CGFloat) {
        guard let pic = pictures(for: g).parts[part] else { return }
        let m = transform.concatenating(g.userSpaceToDeviceSpaceTransform), r = pic.rect
        let rows = max(2, Int((r.height / 3).rounded(.up)))
        var verts: [SIMD4<Float>] = []
        verts.reserveCapacity(rows * 6)
        func vert(_ x: CGFloat, _ y: CGFloat, _ u: Float, _ v: Float) -> SIMD4<Float> {
            let p = CGPoint(x: x + shift * weight(y), y: y).applying(m)
            return SIMD4(Float(p.x), Float(p.y), u, v)
        }
        var y0 = r.minY
        for k in 1...rows {
            let y1 = r.minY + r.height * CGFloat(k) / CGFloat(rows)
            let v0 = Float((y0 - r.minY) / r.height), v1 = Float((y1 - r.minY) / r.height)
            let a = vert(r.minX, y0, 0, v0), b = vert(r.maxX, y0, 1, v0), c = vert(r.minX, y1, 0, v1), d = vert(r.maxX, y1, 1, v1)
            verts += [a, b, c, b, d, c]
            y0 = y1
        }
        g.drawMesh(pic.tex, verts: verts)
    }

    /// A leg or the tail, bent: a mesh over the grid, its corners moved by `grid` exactly as drawMapped moves points.
    func gpuDrawBending(_ part: LookPart, in g: GPUCanvas, grid: LimbGrid) {
        guard let pic = pictures(for: g).parts[part] else { return }
        let m = g.userSpaceToDeviceSpaceTransform, r = pic.rect, s = LookPictures.restScale(part)
        var us: [CGFloat] = [-50]
        for u in grid.columns where u > -50 && u < 150 { if u - us.last! > 0.5 { us.append(u) } }
        // Between the samples the grid is straight; extra columns keep each triangle's picture close to that.
        var dense: [CGFloat] = []
        for (i, u) in us.enumerated() {
            dense.append(u)
            let next = i + 1 < us.count ? us[i + 1] : 150
            let n = max(1, Int(((next - u) / 4).rounded(.up)))
            for k in 1..<n { dense.append(u + (next - u) * CGFloat(k) / CGFloat(n)) }
        }
        dense.append(150)
        let vs: [CGFloat] = [-50, -15, 0, 25, 50, 75, 100, 115, 150]
        func vert(_ u: CGFloat, _ v: CGFloat) -> SIMD4<Float> {
            let p = grid.map(CGPoint(x: u, y: v)).applying(m)
            return SIMD4(Float(p.x), Float(p.y), Float((u * s.width - r.minX) / r.width), Float((v * s.height - r.minY) / r.height))
        }
        var verts: [SIMD4<Float>] = []
        verts.reserveCapacity(dense.count * vs.count * 6)
        var prev = vs.map { vert(dense[0], $0) }
        for i in 1..<dense.count {
            let cur = vs.map { vert(dense[i], $0) }
            for j in 1..<vs.count {
                let a = prev[j - 1], b = cur[j - 1], c = prev[j], d = cur[j]
                verts += [a, b, c, b, d, c]
            }
            prev = cur
        }
        g.drawMesh(pic.tex, verts: verts)
    }

    /// The belly's paint on the tucked hind paws: the caller is in body-local space and clipped to the paws.
    func gpuDrawPawPaint(in g: GPUCanvas) {
        guard pictures(for: g).parts[.belly] != nil else { return }
        gpuDrawRigid(.belly, in: g, transform: .identity)
    }

    /// The head paint: each pixel of the head finds its spot on the head ball (GPUCanvas.drawHeadBall), cut to `cover`.
    func gpuDrawHead(in g: GPUCanvas, center: CGPoint, yaw: CGFloat, pitch: CGFloat, tilt: CGFloat, cover: CGPath) {
        guard let pic = pictures(for: g).parts[.head] else { return }
        g.saveGState()
        g.addPath(cover); g.clip()
        g.drawHeadBall(pic.tex, center: center, yaw: yaw, pitch: pitch, tilt: tilt)
        g.restoreGState()
    }
}

extension HeadBall {
    /// The face map's rim in grid units (`reach` from the middle): the ball takes a point past it as on it.
    static let rim: CGFloat = 50 * reach / span

    /// A grid point as the ball takes it: past the rim, on the rim in its direction from the middle (50, 50).
    static func onDisk(_ p: CGPoint) -> CGPoint {
        let r = ((p.x - 50) * (p.x - 50) + (p.y - 50) * (p.y - 50)).squareRoot()
        return r <= rim ? p : CGPoint(x: 50 + (p.x - 50) * rim / r, y: 50 + (p.y - 50) * rim / r)
    }
}
