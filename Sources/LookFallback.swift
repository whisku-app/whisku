import Foundation
import CoreGraphics

/// The fallback where there's no usable GPU (prototype, phase 1B): the cat is drawn by Core Graphics as always, and a
/// look's paint comes from pictures laid on by the CPU, so even a huge look costs a fixed amount per frame.
///
/// Pictures are made once by Core Graphics at 2 pixels per cat unit (the screen's own density at 2×). Each frame, a
/// part's picture is laid onto it: the head by working out each pixel's spot on the head ball (on a 4-pixel grid,
/// filled in between), everything else as small textured triangles, all by `Raster` below, into one small picture
/// per part that Core Graphics then pastes in place (inside the caller's clip).
final class LookFallbackPictures {
    struct Picture { let raster: Raster; let rect: CGRect }
    private(set) var parts: [LookPart: Picture] = [:]
    private(set) var buildMs: Double = 0
    /// False if `isCancelled` stopped the building part way (then these pictures mustn't be kept).
    private(set) var complete = true
    static let density: CGFloat = 2

    init(_ paint: LookPaint, isCancelled: () -> Bool = { false }) {
        LookPaint.countIfMainThread()
        let t0 = DispatchTime.now().uptimeNanoseconds
        for (part, list) in LookPictures.pictureShapes(paint) {
            if isCancelled() { complete = false; break }
            let r = LookPictures.rect(for: part)
            let k = LookFallbackPictures.density / LookPictures.density
            var (w, h) = LookPictures.pixelSize(part, r)
            w = max(1, Int((CGFloat(w) * k).rounded(.up))); h = max(1, Int((CGFloat(h) * k).rounded(.up)))
            guard let raster = LookFallbackPictures.draw(part, list, rect: r, w: w, h: h, isCancelled: isCancelled) else {
                if isCancelled() { complete = false; break }
                continue
            }
            parts[part] = Picture(raster: raster, rect: r)
        }
        buildMs = Double(DispatchTime.now().uptimeNanoseconds - t0) / 1e6
    }

    /// The part's paint into a picture: CoverageFill, not Core Graphics (fast for any amount of paint).
    private static func draw(_ part: LookPart, _ list: [LookPaint.Piece], rect r: CGRect, w: Int, h: Int,
                             isCancelled: () -> Bool) -> Raster? {
        var raster = Raster(w: w, h: h)
        // Picture units → pixels, row 0 = r.minY.
        let m = CGAffineTransform(a: CGFloat(w) / r.width, b: 0, c: 0, d: CGFloat(h) / r.height,
                                  tx: -r.minX * CGFloat(w) / r.width, ty: -r.minY * CGFloat(h) / r.height)
        func px(_ p: CGPoint) -> SIMD2<Float> { let q = p.applying(m); return SIMD2(Float(q.x), Float(q.y)) }
        for piece in list {
            if isCancelled() { return nil }
            let c = GPUCanvas.rgba(piece.color)
            let a = c.w
            func ch(_ v: Float) -> UInt32 { UInt32((v * a * 255).rounded()) & 0xFF }
            let color = ch(c.z) | ch(c.y) << 8 | ch(c.x) << 16 | (UInt32((a * 255).rounded()) & 0xFF) << 24
            if piece.whole {
                let W = Float(w), H = Float(h)
                CoverageFill.fill([[SIMD2(0, 0), SIMD2(W, 0), SIMD2(W, H), SIMD2(0, H)]], evenOdd: false, color: color, into: &raster)
                continue
            }
            if piece.isStroke {
                // In batches into one mask, laid on once: overlaps count once even across batches.
                var mask = UnionMask(w: w, h: h)
                for ring in piece.rings {
                    let ok = LookPictures.lineTriangles(ring, half: piece.width / 2, m: m, onHead: part == .head) { tris in
                        mask.add(tris)
                        return !isCancelled()
                    }
                    if !ok { return nil }
                }
                mask.lay(color: color, into: &raster)
            } else {
                CoverageFill.fill(piece.rings.map { $0.map(px) }, evenOdd: true, color: color, into: &raster)
            }
        }
        return raster
    }
}

/// A small premultiplied BGRA picture (as Core Graphics' byteOrder32Little + premultipliedFirst), and the CPU
/// routines that lay one onto another.
struct Raster {
    var w: Int, h: Int
    var px: [UInt32]
    init(w: Int, h: Int) { self.w = w; self.h = h; px = [UInt32](repeating: 0, count: w * h) }

    /// Lays `tex` onto this picture through textured triangles: `tris` are (x, y in this picture's pixels, u, v 0…1)
    /// in threes. Each pixel takes the nearest texel, laid over what's there.
    mutating func drawTriangles(_ tris: [SIMD4<Float>], from tex: Raster) {
        let tw = Float(tex.w), th = Float(tex.h)
        tex.px.withUnsafeBufferPointer { src in
            px.withUnsafeMutableBufferPointer { dst in
                var t = 0
                while t + 2 < tris.count {
                    let a = tris[t], b = tris[t + 1], c = tris[t + 2]
                    t += 3
                    let area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y)
                    if abs(area) < 1e-6 { continue }
                    let inv = 1 / area
                    let x0 = max(0, Int(min(a.x, b.x, c.x).rounded(.down))), x1 = min(w - 1, Int(max(a.x, b.x, c.x).rounded(.up)))
                    let y0 = max(0, Int(min(a.y, b.y, c.y).rounded(.down))), y1 = min(h - 1, Int(max(a.y, b.y, c.y).rounded(.up)))
                    if x0 > x1 || y0 > y1 { continue }
                    for y in y0...y1 {
                        let py = Float(y) + 0.5
                        for x in x0...x1 {
                            let pxf = Float(x) + 0.5
                            let w0 = ((b.x - pxf) * (c.y - py) - (c.x - pxf) * (b.y - py)) * inv
                            let w1 = ((c.x - pxf) * (a.y - py) - (a.x - pxf) * (c.y - py)) * inv
                            let w2 = 1 - w0 - w1
                            // Inside, with shared edges counted once (half-open on one side).
                            if w0 < 0 || w1 < 0 || w2 <= 0 { continue }
                            let u = w0 * a.z + w1 * b.z + w2 * c.z, v = w0 * a.w + w1 * b.w + w2 * c.w
                            let tx = min(tex.w - 1, max(0, Int(u * tw))), ty = min(tex.h - 1, max(0, Int(v * th)))
                            let s = src[ty * tex.w + tx]
                            let sa = s >> 24
                            if sa == 0 { continue }
                            let i = y * w + x
                            if sa == 255 { dst[i] = s; continue }
                            dst[i] = Raster.over(s, dst[i])
                        }
                    }
                }
            }
        }
    }

    /// Source over destination, premultiplied, per channel.
    @inline(__always) static func over(_ s: UInt32, _ d: UInt32) -> UInt32 {
        let k = 255 - (s >> 24)
        func ch(_ shift: UInt32) -> UInt32 {
            let sc = (s >> shift) & 0xFF, dc = (d >> shift) & 0xFF
            return min(255, sc + (dc * k + 127) / 255) << shift
        }
        return ch(0) | ch(8) | ch(16) | ch(24)
    }

    func image() -> CGImage? {
        let data = px.withUnsafeBufferPointer { Data(buffer: $0) }
        guard let provider = CGDataProvider(data: data as CFData) else { return nil }
        return CGImage(width: w, height: h, bitsPerComponent: 8, bitsPerPixel: 32, bytesPerRow: w * 4,
                       space: CGColorSpace(name: CGColorSpace.sRGB)!,
                       bitmapInfo: CGBitmapInfo(rawValue: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue),
                       provider: provider, decode: nil, shouldInterpolate: false, intent: .defaultIntent)
    }
}

// MARK: Laying the pictures on, with the CPU

extension LookPaint {
    /// Paint from CPU pictures in Core Graphics (the fallback): where the GPU was asked for but there's none, or the cat
    /// window gave it up (GPUCanvas.stopped); WHISKU_FALLBACK_PICTURES=1 for the bench. Cheap: the drawing checks it for
    /// every painted part, every frame.
    static var fallbackPictures: Bool { fallbackByEnvironment || GPUCanvas.stopped || (preferredAtLaunch && GPUCanvas.GPU.shared == nil) }
    private static let fallbackByEnvironment = ProcessInfo.processInfo.environment["WHISKU_FALLBACK_PICTURES"] == "1"
    private static let preferredAtLaunch = GPUCanvas.preferred
    /// The CG limb mesh instead of the CPU routine, to compare (WHISKU_FALLBACK_CGMESH=1).
    static let fallbackCGMesh = ProcessInfo.processInfo.environment["WHISKU_FALLBACK_CGMESH"] == "1"

    /// The CPU pictures if they're made already; after the GPU stopped, not made here on the main thread (the look is got
    /// ready again off it: AppDelegate), so the cat keeps moving meanwhile, without paint for a moment.
    func readyFallbackPictures() -> LookFallbackPictures? {
        if let p = cpuPictures as? LookFallbackPictures { return p }
        return GPUCanvas.stopped ? nil : fallbackPictures()
    }

    /// The built-in Shorthair's and Orange & white's CPU pictures (drawn for the cat with no look and for a friend's
    /// cat), made off the main thread and handed over on it: after the GPU stopped, readyFallbackPictures doesn't make
    /// them, and nothing else gets these shared paints ready.
    static func prepareBuiltinFallbackPictures() {
        let paints = [CatCoatTheme.shorthair, .orangeWhite].compactMap { LookPaint.builtin(for: $0) }.filter { $0.cpuPictures == nil }
        guard !paints.isEmpty else { return }
        DispatchQueue.global(qos: .userInitiated).async {
            let made = paints.map { (paint: $0, pictures: LookFallbackPictures($0)) }   // reads only each paint's look
            DispatchQueue.main.async {
                for m in made where m.pictures.complete && m.paint.cpuPictures == nil { m.paint.cpuPictures = m.pictures }
            }
        }
    }

    func fallbackPictures(isCancelled: () -> Bool = { false }) -> LookFallbackPictures {
        if let p = cpuPictures as? LookFallbackPictures { return p }
        let p = LookFallbackPictures(self, isCancelled: isCancelled)
        if p.complete { cpuPictures = p }   // stopped part way: not kept
        return p
    }

    /// Lays out a device-pixel area (`box`, in whatever device space the context has now: a transparency layer has
    /// its own), has `fill` paint into it (its row 0 is the box's top, device y = box.maxY), and pastes it in place,
    /// inside the current clip.
    private func pasteDevice(_ ctx: CGContext, box: CGRect, fill: (inout Raster, CGRect) -> Void) {
        let clip = ctx.boundingBoxOfClipPath.applying(ctx.userSpaceToDeviceSpaceTransform)
        let b = box.integral.intersection(clip.integral)
        guard !b.isNull, b.width >= 1, b.height >= 1, b.width * b.height <= 4096 * 4096 else { return }
        var out = Raster(w: Int(b.width), h: Int(b.height))
        fill(&out, b)
        guard let img = out.image() else { return }
        ctx.saveGState()
        ctx.concatenate(ctx.userSpaceToDeviceSpaceTransform.inverted())
        ctx.interpolationQuality = .none
        ctx.draw(img, in: b)   // first row at b.maxY: the top
        ctx.restoreGState()
    }

    /// Device pixels for a user-space point.
    private func device(_ ctx: CGContext, _ p: CGPoint) -> SIMD2<Float> {
        let q = p.applying(ctx.userSpaceToDeviceSpaceTransform)
        return SIMD2(Float(q.x), Float(q.y))
    }

    private func drawMesh(_ ctx: CGContext, _ pic: LookFallbackPictures.Picture, verts: [SIMD4<Float>]) {
        var minX = Float.infinity, minY = Float.infinity, maxX = -Float.infinity, maxY = -Float.infinity
        for v in verts { minX = min(minX, v.x); maxX = max(maxX, v.x); minY = min(minY, v.y); maxY = max(maxY, v.y) }
        pasteDevice(ctx, box: CGRect(x: CGFloat(minX), y: CGFloat(minY), width: CGFloat(maxX - minX), height: CGFloat(maxY - minY))) { out, b in
            // Into the box's rows: x from its left, y down from its top.
            let local = verts.map { SIMD4($0.x - Float(b.minX), Float(b.maxY) - $0.y, $0.z, $0.w) }
            out.drawTriangles(local, from: pic.raster)
        }
    }

    func fallbackDrawRigid(_ part: LookPart, in ctx: CGContext, transform: CGAffineTransform) {
        guard let pic = readyFallbackPictures()?.parts[part] else { return }
        let r = pic.rect
        func v(_ x: CGFloat, _ y: CGFloat, _ u: Float, _ w: Float) -> SIMD4<Float> {
            let d = device(ctx, CGPoint(x: x, y: y).applying(transform)); return SIMD4(d.x, d.y, u, w)
        }
        let a = v(r.minX, r.minY, 0, 0), b = v(r.maxX, r.minY, 1, 0), c = v(r.minX, r.maxY, 0, 1), d = v(r.maxX, r.maxY, 1, 1)
        drawMesh(ctx, pic, verts: [a, b, c, b, d, c])
    }

    func fallbackDrawShifted(_ part: LookPart, in ctx: CGContext, transform: CGAffineTransform, shift: CGFloat, weight: (CGFloat) -> CGFloat) {
        guard let pic = readyFallbackPictures()?.parts[part] else { return }
        let r = pic.rect
        let rows = max(2, Int((r.height / 3).rounded(.up)))
        var verts: [SIMD4<Float>] = []
        func v(_ x: CGFloat, _ y: CGFloat, _ u: Float, _ w: Float) -> SIMD4<Float> {
            let d = device(ctx, CGPoint(x: x + shift * weight(y), y: y).applying(transform)); return SIMD4(d.x, d.y, u, w)
        }
        var y0 = r.minY
        for k in 1...rows {
            let y1 = r.minY + r.height * CGFloat(k) / CGFloat(rows)
            let v0 = Float((y0 - r.minY) / r.height), v1 = Float((y1 - r.minY) / r.height)
            let a = v(r.minX, y0, 0, v0), b = v(r.maxX, y0, 1, v0), c = v(r.minX, y1, 0, v1), d = v(r.maxX, y1, 1, v1)
            verts += [a, b, c, b, d, c]
            y0 = y1
        }
        drawMesh(ctx, pic, verts: verts)
    }

    func fallbackDrawBending(_ part: LookPart, in ctx: CGContext, grid: LimbGrid) {
        guard let pic = readyFallbackPictures()?.parts[part] else { return }
        let r = pic.rect, s = LookPictures.restScale(part)
        var us: [CGFloat] = [-50]
        for u in grid.columns where u > -50 && u < 150 { if u - us.last! > 0.5 { us.append(u) } }
        us.append(150)
        if LookPaint.fallbackCGMesh {
            // Plain Core Graphics: each column strip (two triangles) as its own clip and picture draw.
            guard let img = pic.raster.image() else { return }
            for i in 1..<us.count {
                for (va, vb) in [(CGFloat(-50), CGFloat(150))] {
                    let p00 = grid.map(CGPoint(x: us[i - 1], y: va)), p10 = grid.map(CGPoint(x: us[i], y: va))
                    let p01 = grid.map(CGPoint(x: us[i - 1], y: vb)), p11 = grid.map(CGPoint(x: us[i], y: vb))
                    for (t0, t1, t2, g0, g1, g2) in [(p00, p10, p01, CGPoint(x: us[i - 1], y: va), CGPoint(x: us[i], y: va), CGPoint(x: us[i - 1], y: vb)),
                                                     (p10, p11, p01, CGPoint(x: us[i], y: va), CGPoint(x: us[i], y: vb), CGPoint(x: us[i - 1], y: vb))] {
                        // The affine map from the picture (rest units) to canvas for this triangle.
                        func rest(_ g: CGPoint) -> CGPoint { CGPoint(x: g.x * s.width, y: g.y * s.height) }
                        let m = LookPaint.transform(from: (rest(g0), rest(g1), rest(g2)), to: (t0, t1, t2))
                        ctx.saveGState()
                        let tri = CGMutablePath(); tri.addLines(between: [t0, t1, t2]); tri.closeSubpath()
                        ctx.addPath(tri); ctx.clip()
                        ctx.concatenate(m)
                        ctx.translateBy(x: 0, y: r.minY + r.maxY); ctx.scaleBy(x: 1, y: -1)   // first row at r.minY
                        ctx.draw(img, in: r)
                        ctx.restoreGState()
                    }
                }
            }
            return
        }
        var dense: [CGFloat] = []
        for (i, u) in us.enumerated() where i + 1 < us.count {
            dense.append(u)
            let n = max(1, Int(((us[i + 1] - u) / 4).rounded(.up)))
            for k in 1..<n { dense.append(u + (us[i + 1] - u) * CGFloat(k) / CGFloat(n)) }
        }
        dense.append(150)
        let vs: [CGFloat] = [-50, -15, 0, 50, 100, 115, 150]
        func vert(_ u: CGFloat, _ v: CGFloat) -> SIMD4<Float> {
            let d = device(ctx, grid.map(CGPoint(x: u, y: v)))
            return SIMD4(d.x, d.y, Float((u * s.width - r.minX) / r.width), Float((v * s.height - r.minY) / r.height))
        }
        var verts: [SIMD4<Float>] = []
        var prev = vs.map { vert(dense[0], $0) }
        for i in 1..<dense.count {
            let cur = vs.map { vert(dense[i], $0) }
            for j in 1..<vs.count { verts += [prev[j - 1], cur[j - 1], prev[j], cur[j - 1], cur[j], prev[j]] }
            prev = cur
        }
        drawMesh(ctx, pic, verts: verts)
    }

    func fallbackDrawPawPaint(in ctx: CGContext) {
        guard readyFallbackPictures()?.parts[.belly] != nil else { return }
        fallbackDrawRigid(.belly, in: ctx, transform: .identity)
    }

    /// The head: each pixel's spot on the head ball, worked out on a 4-pixel grid and filled in between.
    func fallbackDrawHead(in ctx: CGContext, center: CGPoint, yaw: CGFloat, pitch: CGFloat, tilt: CGFloat, cover: CGPath) {
        guard let pic = readyFallbackPictures()?.parts[.head] else { return }
        let view = HeadBall.View(yaw: yaw, pitch: pitch)
        let c = cos(tilt), s = sin(tilt)
        var minX = Float.infinity, minY = Float.infinity, maxX = -Float.infinity, maxY = -Float.infinity
        for (lx, ly) in [(CGFloat(-52), CGFloat(-52)), (52, -52), (-52, 52), (52, 52)] {
            let px: CGFloat = center.x + lx * c - ly * s
            let py: CGFloat = center.y + lx * s + ly * c
            let d = device(ctx, CGPoint(x: px, y: py))
            minX = min(minX, d.x); maxX = max(maxX, d.x); minY = min(minY, d.y); maxY = max(maxY, d.y)
        }
        // Device pixel → head-local point, before the tilt.
        let toCanvas = ctx.userSpaceToDeviceSpaceTransform.inverted()
        func local(_ x: CGFloat, _ y: CGFloat) -> (CGFloat, CGFloat) {
            let p = CGPoint(x: x, y: y).applying(toCanvas), dx = p.x - center.x, dy = p.y - center.y
            return (dx * c + dy * s, -dx * s + dy * c)
        }
        let r0 = view.r0, r1 = view.r1, r2 = view.r2
        func mapUV(_ lx: CGFloat, _ ly: CGFloat) -> (Float, Float)? {
            let a = (r0.0 * lx + r1.0 * ly, r0.1 * lx + r1.1 * ly, r0.2 * lx + r1.2 * ly), cc = r2
            var best: (z: CGFloat, p: (CGFloat, CGFloat, CGFloat), b: CGFloat)?
            for b in [HeadBall.up, HeadBall.down] {
                let d = (1 / (HeadBall.side * HeadBall.side), 1 / (b * b), 1 / (HeadBall.deep * HeadBall.deep))
                let A = cc.0 * cc.0 * d.0 + cc.1 * cc.1 * d.1 + cc.2 * cc.2 * d.2
                let B = 2 * (a.0 * cc.0 * d.0 + a.1 * cc.1 * d.1 + a.2 * cc.2 * d.2)
                let C = a.0 * a.0 * d.0 + a.1 * a.1 * d.1 + a.2 * a.2 * d.2 - 1
                let disc = B * B - 4 * A * C
                if disc < 0 { continue }
                let z = (-B + disc.squareRoot()) / (2 * A)
                let p = (a.0 + z * cc.0, a.1 + z * cc.1, a.2 + z * cc.2)
                let own = b == HeadBall.up ? p.1 <= 0 : p.1 >= 0
                if own && (best == nil || z > best!.z) { best = (z, p, b) }
            }
            guard let hit = best else { return nil }
            // The face map (as the GPU's fHead): the point on the unit ball, laid flat by the equal-area map. The rim
            // reaches a little past the picture's square; there the picture's edge is used, as the GPU's sampler does.
            let q = (hit.p.0 / HeadBall.side, hit.p.1 / hit.b, hit.p.2 / HeadBall.deep)
            let k = (2 / max(1e-6, 1 + q.2)).squareRoot(), fx = q.0 * k, fy = q.1 * k
            guard fx * fx + fy * fy <= HeadBall.reach * HeadBall.reach else { return nil }
            let u = fx / (2 * HeadBall.span) + 0.5, v = fy / (2 * HeadBall.span) + 0.5
            return (Float(min(1, max(0, u))), Float(min(1, max(0, v))))
        }
        ctx.saveGState()
        ctx.addPath(cover); ctx.clip()
        pasteDevice(ctx, box: CGRect(x: CGFloat(minX), y: CGFloat(minY), width: CGFloat(maxX - minX), height: CGFloat(maxY - minY))) { out, b in
            let step = 4, gw = out.w / step + 2, gh = out.h / step + 2
            var grid = [(Float, Float)?](repeating: nil, count: gw * gh)
            for gy in 0..<gh { for gx in 0..<gw {
                let (lx, ly) = local(b.minX + CGFloat(gx * step) + 0.5, b.maxY - CGFloat(gy * step) - 0.5)
                grid[gy * gw + gx] = mapUV(lx, ly)
            } }
            let tex = pic.raster, tw = Float(tex.w), th = Float(tex.h)
            tex.px.withUnsafeBufferPointer { src in
                out.px.withUnsafeMutableBufferPointer { dst in
                    for y in 0..<out.h {
                        let gy = y / step, fy = Float(y % step) / Float(step)
                        for x in 0..<out.w {
                            let gx = x / step, fx = Float(x % step) / Float(step)
                            guard let a = grid[gy * gw + gx], let b = grid[gy * gw + gx + 1],
                                  let c2 = grid[(gy + 1) * gw + gx], let d = grid[(gy + 1) * gw + gx + 1] else {
                                // Near the ball's edge: work the pixel out exactly.
                                let (lx, ly) = local(b.minX + CGFloat(x) + 0.5, b.maxY - CGFloat(y) - 0.5)
                                guard let uv = mapUV(lx, ly) else { continue }
                                let s = src[min(tex.h - 1, Int(uv.1 * th)) * tex.w + min(tex.w - 1, Int(uv.0 * tw))]
                                if s >> 24 != 0 { dst[y * out.w + x] = s }
                                continue
                            }
                            let u = (a.0 * (1 - fx) + b.0 * fx) * (1 - fy) + (c2.0 * (1 - fx) + d.0 * fx) * fy
                            let v = (a.1 * (1 - fx) + b.1 * fx) * (1 - fy) + (c2.1 * (1 - fx) + d.1 * fx) * fy
                            let s = src[min(tex.h - 1, max(0, Int(v * th))) * tex.w + min(tex.w - 1, max(0, Int(u * tw)))]
                            if s >> 24 != 0 { dst[y * out.w + x] = s }
                        }
                    }
                }
            }
        }
        ctx.restoreGState()
    }
}

// MARK: Filling shapes on the CPU (the fallback's pictures)

/// Fills shapes into a Raster with smooth edges (4 × 4 samples a pixel), fast with many edges: each pixel row is cut
/// by 4 lines, and the edges crossing them are kept in x order from line to line (they rarely swap). Core Graphics
/// took 56 s for the worst 512 KB head file; this is meant for any look in well under a second.
enum CoverageFill {
    struct Edge { var x0, y0, x1, y1: Float; let dir: Int8; var slope: Float { (x1 - x0) / (y1 - y0) } }

    /// Fills `rings` (pixels, y down) with `color` (premultiplied BGRA), even-odd or non-zero.
    static func fill(_ rings: [[SIMD2<Float>]], evenOdd: Bool, color: UInt32, into r: inout Raster) {
        var edges: [Edge] = []
        for ring in rings where ring.count >= 3 {
            for i in 0..<ring.count {
                let a = ring[i], b = ring[(i + 1) % ring.count]
                if a.y == b.y { continue }
                edges.append(a.y < b.y ? Edge(x0: a.x, y0: a.y, x1: b.x, y1: b.y, dir: 1) : Edge(x0: b.x, y0: b.y, x1: a.x, y1: a.y, dir: -1))
            }
        }
        draw(edges, evenOdd: evenOdd, color: color, into: &r)
    }

    /// Fills everything any of the triangles covers (overlaps count once).
    static func fillUnion(_ tris: [SIMD2<Float>], color: UInt32, into r: inout Raster) {
        draw(unionEdges(tris), evenOdd: false, color: color, into: &r)
    }

    /// Triangles as edges, all wound the same way, so non-zero counts every cover and nothing cancels.
    static func unionEdges(_ tris: [SIMD2<Float>]) -> [Edge] {
        var edges: [Edge] = []
        edges.reserveCapacity(tris.count)
        var i = 0
        while i + 2 < tris.count {
            var a = tris[i], b = tris[i + 1], c = tris[i + 2]
            i += 3
            if (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y) < 0 { swap(&b, &c) }
            for (p, q) in [(a, b), (b, c), (c, a)] where p.y != q.y {
                edges.append(p.y < q.y ? Edge(x0: p.x, y0: p.y, x1: q.x, y1: q.y, dir: 1) : Edge(x0: q.x, y0: q.y, x1: p.x, y1: p.y, dir: -1))
            }
        }
        return edges
    }

    private static func draw(_ all: [Edge], evenOdd: Bool, color: UInt32, into r: inout Raster) {
        let w = r.w
        r.px.withUnsafeMutableBufferPointer { dst in
            scan(all, evenOdd: evenOdd, w: r.w, h: r.h) { y, bits, lo, hi in
                for x in lo..<hi where bits[x] != 0 { lay(UInt32(bits[x].nonzeroBitCount), color, at: y * w + x, dst) }
            }
        }
    }

    /// The color laid over pixel i, scaled by how many of its 16 samples it covers.
    @inline(__always) static func lay(_ k: UInt32, _ color: UInt32, at i: Int, _ dst: UnsafeMutableBufferPointer<UInt32>) {
        let total: UInt32 = 16
        if k >= total && color >> 24 == 255 { dst[i] = color; return }
        let scaled = (((color & 0xFF) * k / total) & 0xFF) | ((((color >> 8) & 0xFF) * k / total) << 8)
            | ((((color >> 16) & 0xFF) * k / total) << 16) | ((((color >> 24) & 0xFF) * k / total) << 24)
        dst[i] = Raster.over(scaled, dst[i])
    }

    /// The scan behind every fill: for each pixel row, which of each pixel's 16 samples (4 × 4) are inside, as bits,
    /// handed to `row` with the columns touched (lo..<hi); the row's bits are cleared after.
    static func scan(_ all: [Edge], evenOdd: Bool, w: Int, h: Int,
                     row: (_ y: Int, _ bits: UnsafeMutablePointer<UInt16>, _ lo: Int, _ hi: Int) -> Void) {
        guard !all.isEmpty, w > 0, h > 0 else { return }
        let sub = 4, cells = w * sub
        // Edges by the first sub-line they cross.
        var starts = [[Int32]](repeating: [], count: h * sub + 1)
        for (k, e) in all.enumerated() {
            let first = max(0, Int((e.y0 * Float(sub) - 0.5).rounded(.up)))
            let last = min(h * sub - 1, Int((e.y1 * Float(sub) - 0.5).rounded(.up)) - 1)
            if first <= last { starts[first].append(Int32(k)) }
        }
        // Active edges: where they cross the current sub-line, how much that moves per sub-line, where they end.
        var ax: [Float] = [], adx: [Float] = [], aEnd: [Float] = [], aDir: [Int32] = []
        // Each crossing adds its direction at its quarter-pixel cell; a running sum along the line is the winding.
        var delta = [Int32](repeating: 0, count: cells + 1)
        let bits = UnsafeMutablePointer<UInt16>.allocate(capacity: w)
        bits.initialize(repeating: 0, count: w)
        defer { bits.deallocate() }
        for y in 0..<h {
            var rowLo = w, rowHi = 0
            for s in 0..<sub {
                let line = y * sub + s
                let sy = (Float(line) + 0.5) / Float(sub)
                var n = 0
                for i in 0..<ax.count where sy < aEnd[i] {
                    ax[n] = ax[i] + adx[i]; adx[n] = adx[i]; aEnd[n] = aEnd[i]; aDir[n] = aDir[i]; n += 1
                }
                ax.removeLast(ax.count - n); adx.removeLast(adx.count - n); aEnd.removeLast(aEnd.count - n); aDir.removeLast(aDir.count - n)
                for k in starts[line] {
                    let e = all[Int(k)], slope = (e.x1 - e.x0) / (e.y1 - e.y0)
                    ax.append(e.x0 + (sy - e.y0) * slope); adx.append(slope / Float(sub)); aEnd.append(e.y1); aDir.append(Int32(e.dir))
                }
                if ax.isEmpty { continue }
                var lo = cells, hi = 0
                for i in 0..<ax.count {
                    let q = min(cells, max(0, Int((ax[i] * Float(sub) - 0.5).rounded(.up))))
                    delta[q] += aDir[i]
                    lo = min(lo, q); hi = max(hi, q)
                }
                var wind: Int32 = 0
                for q in lo..<max(lo, hi) {
                    wind += delta[q]; delta[q] = 0
                    if evenOdd ? (wind & 1) != 0 : wind != 0 {
                        let x = q / sub
                        bits[x] |= UInt16(1) << UInt16(s * sub + q % sub)
                        rowLo = min(rowLo, x); rowHi = max(rowHi, x + 1)
                    }
                }
                delta[hi] = 0
            }
            guard rowLo < rowHi else { continue }
            row(y, bits, rowLo, rowHi)
            for x in rowLo..<rowHi { bits[x] = 0 }
        }
    }
}

/// The union of triangles handed over in batches: each pixel's 16 samples as bits, so what two batches both cover
/// counts once; laid on once at the end.
struct UnionMask {
    let w: Int, h: Int
    private var bits: [UInt16]
    init(w: Int, h: Int) { self.w = w; self.h = h; bits = [UInt16](repeating: 0, count: w * h) }

    mutating func add(_ tris: [SIMD2<Float>]) {
        let edges = CoverageFill.unionEdges(tris), w = self.w
        bits.withUnsafeMutableBufferPointer { all in
            CoverageFill.scan(edges, evenOdd: false, w: w, h: h) { y, row, lo, hi in
                for x in lo..<hi { all[y * w + x] |= row[x] }
            }
        }
    }

    func lay(color: UInt32, into r: inout Raster) {
        bits.withUnsafeBufferPointer { all in
            r.px.withUnsafeMutableBufferPointer { dst in
                for i in 0..<all.count where all[i] != 0 { CoverageFill.lay(UInt32(all[i].nonzeroBitCount), color, at: i, dst) }
            }
        }
    }
}
