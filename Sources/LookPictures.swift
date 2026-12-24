import Foundation
import AppKit
import Metal

/// A look's paint as pictures, for the GPU: each part's paint is drawn once (by Core Graphics) into a picture of the
/// part laid out flat, and every frame the GPU lays the picture onto the part as it is posed. So a frame costs the same
/// however much paint there is.
///
/// Each picture covers the whole area paint may use: grid −50…150 (the file's coordinate limits), in the part's rest
/// cat units at `density` pixels per cat unit; the head, its map 0…100 (paint past the map's edges never shows).
/// Lines are drawn into the picture, so they bend and stretch with the part, like paint on a body.
final class LookPictures {
    struct Picture {
        let tex: MTLTexture
        /// What the picture covers: rest cat units (head: grid units of the map). Its first row is `rect.minY`.
        let rect: CGRect
    }

    static let density: CGFloat = 4
    /// For comparison only (WHISKU_CPU_PICTURES=1): pictures made by Core Graphics.
    static let cpuForComparison = ProcessInfo.processInfo.environment["WHISKU_CPU_PICTURES"] == "1"
    private(set) var parts: [LookPart: Picture] = [:]
    /// Time to build them all (ms), for the bench.
    private(set) var buildMs: Double = 0
    /// False if `isCancelled` stopped the building part way (then these pictures mustn't be kept).
    private(set) var complete = true

    /// Made by the GPU (fast for any amount of paint). Can run off the main thread: it uses its own canvas.
    /// `isCancelled` is asked between pieces and batches; once it says yes, building stops and `complete` is false.
    init(_ paint: LookPaint, gpu: GPUCanvas.GPU, isCancelled: () -> Bool = { false }) {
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

    /// Made by Core Graphics (for comparison, and the fallback's CPU pictures).
    init(cpu paint: LookPaint, device: MTLDevice, queue: MTLCommandQueue) {
        let t0 = DispatchTime.now().uptimeNanoseconds
        for (part, list) in paint.pieces {
            if let p = LookPictures.build(part, list, device: device, queue: queue) { parts[part] = p }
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

    /// The picture's size in pixels.
    static func pixelSize(_ part: LookPart, _ r: CGRect) -> (Int, Int) {
        let kx: CGFloat, ky: CGFloat
        if part == .head {
            kx = CGFloat(part.restSize.u) / 100 * density; ky = CGFloat(part.restSize.v) / 100 * density
        } else { kx = density; ky = density }
        return (max(1, Int((r.width * kx).rounded(.up))), max(1, Int((r.height * ky).rounded(.up))))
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
                let scales: ((CGPoint) -> (CGFloat, CGFloat))? = part == .head ? headScales : nil
                canvas.fillUnion(color: piece.color) { send in
                    for ring in rings where !stopped {
                        let ok = lineTriangles(ring, half: piece.width / 2, m: m, scales: scales) { tris in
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

    /// A line with round ends and joins, as triangles (device pixels), handed to `send` in batches of about `batch`
    /// points; `send` returns false to stop, and then so does this. The work grows with the line's points, not its
    /// length: a quad per piece, a fan over only the outside of each turn (one triangle for a tiny one), and a disc
    /// at each end. `scales`: cat units per picture unit across x and y at a point. The head's map is stretched, so a line
    /// there is as wide as it is on the head ball, and its pieces are cut every 5 cat units on the ball (as the Core
    /// Graphics drawing cuts them) so the width follows the stretch. Nil: 1, 1.
    @discardableResult
    static func lineTriangles(_ line: [CGPoint], half: CGFloat, m: CGAffineTransform,
                              scales: ((CGPoint) -> (CGFloat, CGFloat))? = nil, batch: Int = 1 << 16,
                              send: ([SIMD2<Float>]) -> Bool) -> Bool {
        guard !line.isEmpty, half > 0 else { return true }
        var out: [SIMD2<Float>] = []
        out.reserveCapacity(batch + 128)
        var going = true
        let pxX = (m.a * m.a + m.b * m.b).squareRoot(), pxY = (m.c * m.c + m.d * m.d).squareRoot()   // pixels per unit
        func v(_ p: CGPoint) -> SIMD2<Float> { let q = p.applying(m); return SIMD2(Float(q.x), Float(q.y)) }
        func sc(_ p: CGPoint) -> (CGFloat, CGFloat) { scales?(p) ?? (1, 1) }
        func flushIfFull() {
            guard out.count >= batch else { return }
            if going { going = send(out) }
            out.removeAll(keepingCapacity: true)
        }
        func sides(_ s: (CGFloat, CGFloat)) -> Int {   // of a whole disc, by its size in pixels
            max(8, min(40, Int((max(half / s.0 * pxX, half / s.1 * pxY) * 1.2).rounded(.up))))
        }
        // The pen: a circle of radius `half` on the ball, so an ellipse on a stretched map. A fan's points go round it
        // by turning one vector a fixed step at a time (no sine or cosine per point).
        func fan(_ p: CGPoint, _ s: (CGFloat, CGFloat), from a0: CGFloat, sweep: CGFloat, steps: Int) {
            let n = max(1, steps)
            let c = v(p), rx = half / s.0, ry = half / s.1
            let step = sweep / CGFloat(n), cs = cos(step), sn = sin(step)
            var ux = cos(a0), uy = sin(a0)
            var last = v(CGPoint(x: p.x + ux * rx, y: p.y + uy * ry))
            for _ in 0..<n {
                (ux, uy) = (ux * cs - uy * sn, ux * sn + uy * cs)
                let q = v(CGPoint(x: p.x + ux * rx, y: p.y + uy * ry))
                out.append(c); out.append(last); out.append(q)
                last = q
            }
            flushIfFull()
        }
        var prev = line[0], sPrev = sc(prev), prevDir: CGVector? = nil
        fan(prev, sPrev, from: 0, sweep: 2 * .pi, steps: sides(sPrev))   // the round start
        func visit(_ p: CGPoint) {
            let s1 = sc(p)
            let sm = ((sPrev.0 + s1.0) / 2, (sPrev.1 + s1.1) / 2)
            let dx = (p.x - prev.x) * sm.0, dy = (p.y - prev.y) * sm.1   // the piece on the ball (cat units)
            let len = (dx * dx + dy * dy).squareRoot()
            guard len > 1e-6 else { return }
            let d = CGVector(dx: dx / len, dy: dy / len)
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
            let nx = -d.dy * half, ny = d.dx * half
            let a1 = v(CGPoint(x: prev.x + nx / sPrev.0, y: prev.y + ny / sPrev.1))
            let a2 = v(CGPoint(x: prev.x - nx / sPrev.0, y: prev.y - ny / sPrev.1))
            let b1 = v(CGPoint(x: p.x + nx / s1.0, y: p.y + ny / s1.1)), b2 = v(CGPoint(x: p.x - nx / s1.0, y: p.y - ny / s1.1))
            out.append(a1); out.append(b1); out.append(b2); out.append(a1); out.append(b2); out.append(a2)
            flushIfFull()
            prevDir = d; prev = p; sPrev = s1
        }
        var i = 1
        while i < line.count && going {
            let a = line[i - 1], b = line[i]
            if scales == nil {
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
            var pieces = 1
            if scales != nil {
                let s = sc(CGPoint(x: (a.x + b.x) / 2, y: (a.y + b.y) / 2))
                let ball = (((b.x - a.x) * s.0) * ((b.x - a.x) * s.0) + ((b.y - a.y) * s.1) * ((b.y - a.y) * s.1)).squareRoot()
                pieces = max(1, Int((ball / 5).rounded(.up)))
            }
            for k in 1...pieces {
                let t = CGFloat(k) / CGFloat(pieces)
                visit(k == pieces ? b : CGPoint(x: a.x + (b.x - a.x) * t, y: a.y + (b.y - a.y) * t))
            }
            i += 1
        }
        if going && line.count > 1 { fan(prev, sPrev, from: 0, sweep: 2 * .pi, steps: sides(sPrev)) }   // the round end
        if going && !out.isEmpty { going = send(out) }
        return going
    }

    /// Cat units per grid unit across u and v, on the head ball at map point p.
    static func headScales(_ p: CGPoint) -> (CGFloat, CGFloat) {
        func d(_ a: HeadBall.Point, _ b: HeadBall.Point) -> CGFloat {
            let x = a.x - b.x, y = a.y - b.y, z = a.z - b.z
            return (x * x + y * y + z * z).squareRoot()
        }
        let su = d(HeadBall.point(u: p.x + 0.5, v: p.y), HeadBall.point(u: p.x - 0.5, v: p.y))
        let sv = d(HeadBall.point(u: p.x, v: p.y + 0.5), HeadBall.point(u: p.x, v: p.y - 0.5))
        return (max(su, 0.05), max(sv, 0.05))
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

    private static func build(_ part: LookPart, _ list: [LookPaint.Piece], device: MTLDevice, queue: MTLCommandQueue) -> Picture? {
        let r = rect(for: part)
        // Pixels per unit of `r`: the head's map in grid units is stretched to its rest size (166 × 93 cat units).
        let kx: CGFloat, ky: CGFloat
        if part == .head {
            kx = CGFloat(part.restSize.u) / 100 * density; ky = CGFloat(part.restSize.v) / 100 * density
        } else { kx = density; ky = density }
        let w = max(1, Int((r.width * kx).rounded(.up))), h = max(1, Int((r.height * ky).rounded(.up)))
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        guard let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: space,
                                  bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
        else { return nil }
        // Row 0 = r.minY (y down), then units of r.
        ctx.translateBy(x: 0, y: CGFloat(h)); ctx.scaleBy(x: 1, y: -1)
        ctx.scaleBy(x: CGFloat(w) / r.width, y: CGFloat(h) / r.height)
        ctx.translateBy(x: -r.minX, y: -r.minY)
        let scale = restScale(part)
        for piece in list {
            ctx.setFillColor(piece.color); ctx.setStrokeColor(piece.color)
            if piece.whole { ctx.fill(r.insetBy(dx: -1, dy: -1)); continue }
            if part == .head {
                if piece.isStroke { stampHeadLine(piece, in: ctx) } else {
                    let p = CGMutablePath()
                    for ring in piece.rings { p.addLines(between: ring); p.closeSubpath() }
                    ctx.addPath(p); ctx.fillPath(using: .evenOdd)
                }
                continue
            }
            let path: CGPath
            if part.kind == .bending {
                let p = CGMutablePath()
                for ring in piece.rings {
                    p.addLines(between: ring.map { CGPoint(x: $0.x * scale.width, y: $0.y * scale.height) })
                    if !piece.isStroke { p.closeSubpath() }
                }
                path = p
            } else {
                guard let p = piece.path else { continue }
                path = p
            }
            ctx.addPath(path)
            if piece.isStroke {
                ctx.setLineWidth(piece.width); ctx.setLineCap(.round); ctx.setLineJoin(.round); ctx.strokePath()
            } else {
                ctx.fillPath(using: .evenOdd)
            }
        }
        return Picture(tex: upload(ctx, w, h, device: device, queue: queue), rect: r)
    }

    /// A head line drawn on its map as round dabs as wide as the line on the head ball itself: the map is stretched
    /// (more toward the top), so each dab is narrowed or widened by the stretch where it sits.
    private static func stampHeadLine(_ piece: LookPaint.Piece, in ctx: CGContext) {
        guard let whole = piece.rings.first, !whole.isEmpty else { return }
        for run in HeadBall.cutToMap(whole) where !run.points.isEmpty { stampHeadRun(run.points, piece.width, in: ctx) }
    }

    private static func stampHeadRun(_ line: [CGPoint], _ width: CGFloat, in ctx: CGContext) {
        let piece = (width: width, rings: [line])
        let half = piece.width / 2
        func scales(_ p: CGPoint) -> (CGFloat, CGFloat) {   // cat units per grid unit across u and v, on the ball
            func d(_ a: HeadBall.Point, _ b: HeadBall.Point) -> CGFloat {
                let x = a.x - b.x, y = a.y - b.y, z = a.z - b.z
                return (x * x + y * y + z * z).squareRoot()
            }
            let su = d(HeadBall.point(u: p.x + 0.5, v: p.y), HeadBall.point(u: p.x - 0.5, v: p.y))
            let sv = d(HeadBall.point(u: p.x, v: p.y + 0.5), HeadBall.point(u: p.x, v: p.y - 0.5))
            return (max(su, 0.05), max(sv, 0.05))
        }
        func dab(_ p: CGPoint) {
            let (su, sv) = scales(p)
            ctx.fillEllipse(in: CGRect(x: p.x - half / su, y: p.y - half / sv, width: 2 * half / su, height: 2 * half / sv))
        }
        dab(line[0])
        for i in 1..<line.count {
            let a = line[i - 1], b = line[i]
            let (su, sv) = scales(CGPoint(x: (a.x + b.x) / 2, y: (a.y + b.y) / 2))
            let len = hypot((b.x - a.x) * su, (b.y - a.y) * sv)   // cat units on the ball
            let n = max(1, Int((len / max(0.2, half / 3)).rounded(.up)))
            for k in 1...n {
                let t = CGFloat(k) / CGFloat(n)
                dab(CGPoint(x: a.x + (b.x - a.x) * t, y: a.y + (b.y - a.y) * t))
            }
        }
    }

    private static func upload(_ ctx: CGContext, _ w: Int, _ h: Int, device: MTLDevice, queue: MTLCommandQueue) -> MTLTexture {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: true)
        d.usage = [.shaderRead]; d.storageMode = .private
        let tex = device.makeTexture(descriptor: d)!
        let sd = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false)
        sd.storageMode = .shared
        let staging = device.makeTexture(descriptor: sd)!
        staging.replace(region: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0, withBytes: ctx.data!, bytesPerRow: w * 4)
        let cb = queue.makeCommandBuffer()!, bl = cb.makeBlitCommandEncoder()!
        bl.copy(from: staging, sourceSlice: 0, sourceLevel: 0, sourceOrigin: MTLOrigin(), sourceSize: MTLSize(width: w, height: h, depth: 1),
                to: tex, destinationSlice: 0, destinationLevel: 0, destinationOrigin: MTLOrigin())
        bl.generateMipmaps(for: tex)
        bl.endEncoding(); cb.commit(); cb.waitUntilCompleted()
        return tex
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

    /// This look's pictures for `gpu` (made the first time, if LookLoader hasn't already).
    func pictures(for gpu: GPUCanvas) -> LookPictures {
        if let p = gpuPictures as? LookPictures { return p }
        let p = LookPictures.cpuForComparison
            ? LookPictures(cpu: self, device: gpu.gpu.device, queue: gpu.gpu.queue) : LookPictures(self, gpu: gpu.gpu)
        gpuPictures = p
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
