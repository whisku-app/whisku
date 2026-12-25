import Foundation
import AppKit
import Metal
import QuartzCore
import simd
import MetalPerformanceShaders

/// Draws the cat with the GPU (Metal), taking the same calls as a Core Graphics context (Canvas).
///
/// How shapes are filled: each path is flattened into polygons on the CPU (in device pixels) and drawn twice. First
/// as a fan of triangles that only counts, in the stencil buffer, how often each sample is wound round (or flips one
/// bit, for even-odd). Then one rectangle over the path's box paints every sample the count says is inside, and sets
/// the count back to 0. Edges are smoothed by 4× multisampling. Strokes are turned into their outline by Core Graphics
/// and filled the same way.
///
/// Clips: the stencil's top bit says "inside the clip". When the clip changes, it's set everywhere and then cut by
/// each clip path in turn (the same counting, then clearing it where the count is 0).
///
/// Transparency layers draw into a second picture, laid on when the layer ends.
final class GPUCanvas: Canvas {
    // MARK: Shared GPU objects

    final class GPU {
        static let shared: GPU? = GPU()

        let device: MTLDevice
        let queue: MTLCommandQueue
        let samples: Int
        let library: MTLLibrary
        let stencilOnly: MTLRenderPipelineState
        let color: [Blend: MTLRenderPipelineState]
        let linear: [Blend: MTLRenderPipelineState]
        let radial: [Blend: MTLRenderPipelineState]
        let image: [Blend: MTLRenderPipelineState]
        let headBall: [Blend: MTLRenderPipelineState]
        let windNonZero: MTLDepthStencilState, windEvenOdd: MTLDepthStencilState, windAny: MTLDepthStencilState
        let cover: MTLDepthStencilState, inClip: MTLDepthStencilState
        let clipSetAll: MTLDepthStencilState, clipCut: MTLDepthStencilState, clearCount: MTLDepthStencilState
        let clipClearBit: MTLDepthStencilState
        let nearest: MTLSamplerState, smooth: MTLSamplerState

        enum Blend: Hashable { case normal, destinationIn, copy }

        static let source = """
        #include <metal_stdlib>
        using namespace metal;
        struct VOut { float4 pos [[position]]; float2 dev; float2 uv; };
        // box: the pass's own area in frame pixels (origin xy, size zw): a layer covers only its box.
        vertex VOut vPos(uint vid [[vertex_id]], const device float2 *v [[buffer(0)]], constant float4 &box [[buffer(1)]]) {
            float2 p = v[vid], q = (p - box.xy) / box.zw;
            VOut o; o.pos = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1); o.dev = p; o.uv = 0; return o;
        }
        vertex VOut vPosUV(uint vid [[vertex_id]], const device float4 *v [[buffer(0)]], constant float4 &box [[buffer(1)]]) {
            float4 r = v[vid]; float2 q = (r.xy - box.xy) / box.zw;
            VOut o; o.pos = float4(q.x * 2 - 1, 1 - q.y * 2, 0, 1); o.dev = r.xy; o.uv = r.zw; return o;
        }
        fragment float4 fColor(constant float4 &c [[buffer(0)]]) { return c; }
        struct Grad { float4 inv0; float4 inv1; float4 a; float4 b; };   // inv: device → user (a b tx / c d ty);
        // linear: a.xy start, a.zw end; radial: a.xy center, a.z r0, a.w r1. b: x before, y after, z alpha
        fragment float4 fLinear(VOut in [[stage_in]], constant Grad &g [[buffer(0)]], texture2d<float> lut [[texture(0)]]) {
            float2 u = float2(dot(g.inv0.xyz, float3(in.dev, 1)), dot(g.inv1.xyz, float3(in.dev, 1)));
            float2 d = g.a.zw - g.a.xy;
            float t = dot(u - g.a.xy, d) / max(dot(d, d), 1e-12);
            if ((t < 0 && g.b.x == 0) || (t > 1 && g.b.y == 0)) discard_fragment();
            constexpr sampler s(filter::linear, address::clamp_to_edge);
            return lut.sample(s, float2((clamp(t, 0.0, 1.0) * 255 + 0.5) / 256, 0.5)) * g.b.z;
        }
        fragment float4 fRadial(VOut in [[stage_in]], constant Grad &g [[buffer(0)]], texture2d<float> lut [[texture(0)]]) {
            float2 u = float2(dot(g.inv0.xyz, float3(in.dev, 1)), dot(g.inv1.xyz, float3(in.dev, 1)));
            float t = (length(u - g.a.xy) - g.a.z) / max(g.a.w - g.a.z, 1e-6);
            if ((t < 0 && g.b.x == 0) || (t > 1 && g.b.y == 0)) discard_fragment();
            constexpr sampler s(filter::linear, address::clamp_to_edge);
            return lut.sample(s, float2((clamp(t, 0.0, 1.0) * 255 + 0.5) / 256, 0.5)) * g.b.z;
        }
        struct HeadU { float4 r0; float4 r1; float4 r2; float4 alpha; };
        constant float SIDE = 47.5, UP = 40, DOWN = 30, DEEP = 29.6;
        constant float SPAN = 1.7, REACH = 1.72;   // HeadBall.span, .reach
        // The head paint: uv is the head-local point (cat units, before the tilt); find it on the head ball (the
        // nearer of the egg's two halves), then its spot on the face map. z = 0 where the ball or the map isn't.
        float3 headMap(float2 l, constant HeadU &u) {
            float3 a = u.r0.xyz * l.x + u.r1.xyz * l.y, c = u.r2.xyz;
            float bestZ = -1e9; float3 bestP = 0; float bestB = UP; bool found = false;
            for (int h = 0; h < 2; h++) {
                float b = h == 0 ? UP : DOWN;
                float3 d = float3(1 / (SIDE * SIDE), 1 / (b * b), 1 / (DEEP * DEEP));
                float A = dot(c * c, d), B = 2 * dot(a * c, d), C = dot(a * a, d) - 1;
                float disc = B * B - 4 * A * C;
                if (disc < 0) continue;
                float z = (-B + sqrt(disc)) / (2 * A);
                float3 p = a + z * c;
                bool own = h == 0 ? p.y <= 0 : p.y >= 0;
                if (own && z > bestZ) { bestZ = z; bestP = p; bestB = b; found = true; }
            }
            if (!found) return float3(0);
            // The face map: the point on the unit ball, laid flat by the equal-area map centred on the face (HeadBall).
            float3 q = float3(bestP.x / SIDE, bestP.y / bestB, bestP.z / DEEP);
            float2 f = q.xy * sqrt(2 / max(1e-6, 1 + q.z));
            if (length(f) > REACH) return float3(0);
            float uu = f.x / (2 * SPAN) + 0.5, vv = f.y / (2 * SPAN) + 0.5;
            // Fade over the last sliver seen edge-on (facing the viewer under about 7°).
            float3 n = normalize(float3(bestP.x / (SIDE * SIDE), bestP.y / (bestB * bestB), bestP.z / (DEEP * DEEP)));
            return float3(uu, vv, smoothstep(0.0, 0.12, dot(n, normalize(c))));
        }
        // Four samples per pixel (a rotated grid), each found on the ball on its own: where the map is squeezed hard
        // (near its bottom point, at the edge) one sample per pixel would pick stray lines and show dots.
        fragment float4 fHead(VOut in [[stage_in]], constant HeadU &u [[buffer(0)]], texture2d<float> map [[texture(0)]],
                              sampler s [[sampler(0)]]) {
            float2 dx = dfdx(in.uv), dy = dfdy(in.uv);
            const float2 offs[4] = { float2(-0.125, -0.375), float2(0.375, -0.125), float2(0.125, 0.375), float2(-0.375, 0.125) };
            float4 sum = 0;
            for (int k = 0; k < 4; k++) {
                float2 l = in.uv + dx * offs[k].x + dy * offs[k].y;
                float3 m = headMap(l, u);
                if (m.z > 0) {
                    // Each sample covers a quarter of the pixel: gradients from its neighbours at half the step.
                    float3 mx = headMap(l + dx * 0.5, u), my = headMap(l + dy * 0.5, u);
                    float2 gx = (mx.z > 0 ? mx.xy - m.xy : float2(0)), gy = (my.z > 0 ? my.xy - m.xy : float2(0));
                    sum += map.sample(s, m.xy, gradient2d(gx, gy)) * m.z;
                }
            }
            return sum * 0.25 * u.alpha.x;
        }
        fragment float4 fImage(VOut in [[stage_in]], constant float &alpha [[buffer(0)]], texture2d<float> t [[texture(0)]],
                               sampler s [[sampler(0)]]) {
            return t.sample(s, in.uv) * alpha;
        }
        """

        /// Apple silicon only (the arm64 build). On an Intel Mac the default device can be the discrete GPU, which would
        /// then stay on while Whisku runs, and its frame textures can't be memoryless: there Core Graphics draws, with CPU
        /// pictures. (Not a GPU-family check: a Mac virtual machine on Apple silicon, as GitHub's, reports no Apple family
        /// but draws fine, memoryless textures included.)
        static let appleSilicon: Bool = {
            #if arch(arm64)
            return true
            #else
            return false
            #endif
        }()

        init?() {
            guard GPU.appleSilicon, GPUCanvas.simulatedFailure != "startup",
                  let device = MTLCreateSystemDefaultDevice(), let queue = device.makeCommandQueue(),
                  let library = try? device.makeLibrary(source: GPU.source, options: nil) else { return nil }
            self.device = device; self.queue = queue; self.library = library
            let sampleCount = device.supportsTextureSampleCount(4) ? 4 : 1
            samples = sampleCount
            func pipe(_ v: String, _ f: String, blend: Blend?, writes: Bool = true) -> MTLRenderPipelineState? {
                let d = MTLRenderPipelineDescriptor()
                d.vertexFunction = library.makeFunction(name: v)
                d.fragmentFunction = library.makeFunction(name: f)
                d.rasterSampleCount = sampleCount
                d.stencilAttachmentPixelFormat = .stencil8
                let a = d.colorAttachments[0]!
                a.pixelFormat = .bgra8Unorm
                a.writeMask = writes ? .all : []
                if let blend {
                    a.isBlendingEnabled = true
                    switch blend {
                    case .normal:
                        a.sourceRGBBlendFactor = .one; a.sourceAlphaBlendFactor = .one
                        a.destinationRGBBlendFactor = .oneMinusSourceAlpha; a.destinationAlphaBlendFactor = .oneMinusSourceAlpha
                    case .destinationIn:
                        a.sourceRGBBlendFactor = .zero; a.sourceAlphaBlendFactor = .zero
                        a.destinationRGBBlendFactor = .sourceAlpha; a.destinationAlphaBlendFactor = .sourceAlpha
                    case .copy:
                        a.sourceRGBBlendFactor = .one; a.sourceAlphaBlendFactor = .one
                        a.destinationRGBBlendFactor = .zero; a.destinationAlphaBlendFactor = .zero
                    }
                }
                return try? device.makeRenderPipelineState(descriptor: d)
            }
            let blends: [Blend] = [.normal, .destinationIn, .copy]
            func table(_ v: String, _ f: String) -> [Blend: MTLRenderPipelineState]? {
                var t: [Blend: MTLRenderPipelineState] = [:]
                for b in blends { guard let p = pipe(v, f, blend: b) else { return nil }; t[b] = p }
                return t
            }
            guard let stencilOnly = pipe("vPos", "fColor", blend: nil, writes: false),
                  let color = table("vPos", "fColor"), let linear = table("vPos", "fLinear"),
                  let radial = table("vPos", "fRadial"), let image = table("vPosUV", "fImage"),
                  let headBall = table("vPosUV", "fHead") else { return nil }
            self.stencilOnly = stencilOnly; self.color = color; self.linear = linear; self.radial = radial; self.image = image
            self.headBall = headBall

            var madeAll = true
            func ds(front: MTLStencilDescriptor, back: MTLStencilDescriptor? = nil) -> MTLDepthStencilState? {
                let d = MTLDepthStencilDescriptor()
                d.frontFaceStencil = front; d.backFaceStencil = back ?? front
                let made = device.makeDepthStencilState(descriptor: d)
                if made == nil { madeAll = false }
                return made
            }
            func st(_ compare: MTLCompareFunction, read: UInt32, write: UInt32, pass: MTLStencilOperation,
                    fail: MTLStencilOperation = .keep) -> MTLStencilDescriptor {
                let s = MTLStencilDescriptor()
                s.stencilCompareFunction = compare; s.readMask = read; s.writeMask = write
                s.depthStencilPassOperation = pass; s.stencilFailureOperation = fail
                return s
            }
            // Counting (only samples inside the clip): +1 front, −1 back, in the low 7 bits; even-odd flips bit 0.
            let windNonZero = ds(front: st(.equal, read: 0x80, write: 0x7F, pass: .incrementWrap),
                             back: st(.equal, read: 0x80, write: 0x7F, pass: .decrementWrap))
            let windEvenOdd = ds(front: st(.equal, read: 0x80, write: 0x01, pass: .invert))
            // Covered at all (any number of triangles, either way round): count set to 1 (reference 0x81).
            let windAny = ds(front: st(.equal, read: 0x80, write: 0x7F, pass: .replace))
            // Painting where the count isn't 0, and setting it back to 0 there.
            let cover = ds(front: st(.notEqual, read: 0x7F, write: 0x7F, pass: .zero))
            let inClip = ds(front: st(.equal, read: 0x80, write: 0, pass: .keep))
            let clipSetAll = ds(front: st(.always, read: 0, write: 0x80, pass: .replace))
            let clipClearBit = ds(front: st(.always, read: 0, write: 0x80, pass: .zero))
            let clipCut = ds(front: st(.equal, read: 0x7F, write: 0x80, pass: .zero))
            let clearCount = ds(front: st(.always, read: 0, write: 0x7F, pass: .zero))
            let sd = MTLSamplerDescriptor()
            sd.minFilter = .nearest; sd.magFilter = .nearest; sd.sAddressMode = .clampToEdge; sd.tAddressMode = .clampToEdge
            let nearestMade = device.makeSamplerState(descriptor: sd)
            sd.minFilter = .linear; sd.magFilter = .linear; sd.mipFilter = .linear
            sd.maxAnisotropy = 16   // pictures squeezed one way (a head turning away) stay sharp the other way
            let smoothMade = device.makeSamplerState(descriptor: sd)
            // Stand-ins recorded into a frame whose own textures couldn't be made (that frame isn't drawn: see failed).
            func tiny(_ format: MTLPixelFormat, msaa: Bool) -> MTLTexture? {
                let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: 1, height: 1, mipmapped: false)
                d.storageMode = .private
                d.usage = msaa ? [.renderTarget] : [.renderTarget, .shaderRead]
                if msaa && sampleCount > 1 { d.textureType = .type2DMultisample; d.sampleCount = sampleCount }
                return device.makeTexture(descriptor: d)
            }
            guard madeAll, let windNonZero, let windEvenOdd, let windAny, let cover, let inClip, let clipSetAll, let clipClearBit,
                  let clipCut, let clearCount, let nearestMade, let smoothMade, let c1 = tiny(.bgra8Unorm, msaa: false),
                  let c4 = tiny(.bgra8Unorm, msaa: true), let s4 = tiny(.stencil8, msaa: true) else { return nil }
            self.windNonZero = windNonZero; self.windEvenOdd = windEvenOdd; self.windAny = windAny; self.cover = cover
            self.inClip = inClip; self.clipSetAll = clipSetAll; self.clipClearBit = clipClearBit; self.clipCut = clipCut
            self.clearCount = clearCount; nearest = nearestMade; smooth = smoothMade
            standIn = (color: c1, colorMS: c4, stencilMS: s4)
        }
        /// Tiny textures standing in for ones that couldn't be made (never drawn with).
        let standIn: (color: MTLTexture, colorMS: MTLTexture, stencilMS: MTLTexture)
    }

    // MARK: Graphics state

    struct ClipEntry { let path: CGPath; let rule: CGPathFillRule; let bounds: CGRect }

    struct GState {
        var ctm: CGAffineTransform
        var fill = SIMD4<Float>(0, 0, 0, 1)
        var stroke = SIMD4<Float>(0, 0, 0, 1)
        var lineWidth: CGFloat = 1
        var cap: CGLineCap = .butt
        var join: CGLineJoin = .miter
        var alpha: Float = 1
        var blend: GPU.Blend = .normal
        var clips: [ClipEntry] = []
        var clipID = 0
        var interpolation: CGInterpolationQuality = .default
        /// A shadow under fills: offset and blur in device pixels, its color (not premultiplied).
        var shadow: (dx: CGFloat, dy: CGFloat, blur: CGFloat, color: SIMD4<Float>)?
    }

    /// A frame's drawing commands, recorded as they come and played into a render pass at the end, so layers can be
    /// drawn first and the frame's own pass is never interrupted (its multisampled pixels then never leave the GPU's
    /// tile memory: no saving and reloading them around each layer).
    final class Recorder {
        enum Op {
            case pipeline(MTLRenderPipelineState), depth(MTLDepthStencilState), ref(UInt32), vbuf(MTLBuffer, Int)
            case fbytes([UInt8]), ftex(MTLTexture), fsampler(MTLSamplerState), draw(Int)
        }
        private(set) var ops: [Op] = []
        func setRenderPipelineState(_ p: MTLRenderPipelineState) { ops.append(.pipeline(p)) }
        func setDepthStencilState(_ d: MTLDepthStencilState?) { if let d { ops.append(.depth(d)) } }
        func setStencilReferenceValue(_ v: UInt32) { ops.append(.ref(v)) }
        func setVertexBuffer(_ b: MTLBuffer?, offset: Int, index: Int) { if let b { ops.append(.vbuf(b, offset)) } }
        func setFragmentBytes(_ bytes: UnsafeRawPointer, length: Int, index: Int) {
            ops.append(.fbytes(Array(UnsafeRawBufferPointer(start: bytes, count: length))))
        }
        func setFragmentTexture(_ t: MTLTexture?, index: Int) { if let t { ops.append(.ftex(t)) } }
        func setFragmentSamplerState(_ s: MTLSamplerState?, index: Int) { if let s { ops.append(.fsampler(s)) } }
        func drawPrimitives(type: MTLPrimitiveType, vertexStart: Int, vertexCount: Int) { ops.append(.draw(vertexCount)) }
        func clear() { ops.removeAll(keepingCapacity: true) }
        func play(into e: MTLRenderCommandEncoder) {
            for op in ops {
                switch op {
                case .pipeline(let p): e.setRenderPipelineState(p)
                case .depth(let d): e.setDepthStencilState(d)
                case .ref(let v): e.setStencilReferenceValue(v)
                case .vbuf(let b, let o): e.setVertexBuffer(b, offset: o, index: 0)
                case .fbytes(let bytes): bytes.withUnsafeBytes { e.setFragmentBytes($0.baseAddress!, length: bytes.count, index: 0) }
                case .ftex(let t): e.setFragmentTexture(t, index: 0)
                case .fsampler(let s): e.setFragmentSamplerState(s, index: 0)
                case .draw(let n): e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: n)
                }
            }
        }
    }

    /// One place drawing goes: the frame, or a transparency layer (its own small texture, its box in frame pixels).
    final class Target {
        let msaa: MTLTexture?, stencil: MTLTexture, resolve: MTLTexture
        let box: CGRect
        let rec = Recorder()
        var appliedClip = -1
        var appliedClipBox: CGRect?
        var loaded = false   // making pictures: a pass already ran, so the next one carries on from it
        // The layer's own state to lay it on with.
        var alpha: Float = 1
        var blend: GPU.Blend = .normal
        init(msaa: MTLTexture?, stencil: MTLTexture, resolve: MTLTexture, box: CGRect) {
            self.msaa = msaa; self.stencil = stencil; self.resolve = resolve; self.box = box
        }
    }

    /// Work that must run before the frame's own pass, in order: a layer's pass, or blurring a shadow layer.
    private enum PrePass { case layer(Target), blur(MPSImageGaussianBlur, MTLTexture, MTLTexture) }
    private var prePasses: [PrePass] = []

    /// Whether the cat is drawn by the GPU: yes, unless turned off for a comparison (`defaults write <app id> Whisku.GPU
    /// -bool false`, a test copy's menu, or WHISKU_GPU=0; WHISKU_GPU=1 turns it on whatever the setting says). Where
    /// Metal can't start, or the window gives it up, Core Graphics draws with CPU pictures (LookPaint.fallbackPictures).
    static var preferred: Bool { preferredByEnvironment ?? (UserDefaults.standard.object(forKey: "Whisku.GPU") as? Bool ?? true) }
    private static let preferredByEnvironment: Bool? = ProcessInfo.processInfo.environment["WHISKU_GPU"].map { $0 == "1" }
    /// Set once the cat window has given up the GPU (it kept failing): from then on Core Graphics draws, with paint from
    /// CPU pictures (LookPaint.fallbackPictures).
    static var stopped = false
    /// Whether looks should be got ready for the GPU (pictures) rather than for Core Graphics.
    static var drawsWithGPU: Bool { preferred && !stopped && GPU.shared != nil }
    /// For the checks only (WHISKU_GPU_FAIL, or the Whisku.GPUFail setting in a test copy): "startup" (no GPU at all),
    /// "texture" (no texture can be made after 30 frames), "command" (every frame fails on the GPU after 30), "drawable"
    /// (every other frame gets no drawable after 30: brief, so the GPU is kept).
    static let simulatedFailure = ProcessInfo.processInfo.environment["WHISKU_GPU_FAIL"]
        ?? (Bundle.main.bundleIdentifier?.hasPrefix("app.whisku.dev.") == true ? UserDefaults.standard.string(forKey: "Whisku.GPUFail") : nil) ?? ""
    /// Frames begun by any canvas (for the simulated failures).
    static var framesBegun = 0
    /// True when something this frame needed couldn't be made: the frame is recorded but not drawn (end() sends
    /// nothing), and the caller shouldn't show it.
    private(set) var failed = false
    private var lastFrameFailed = false
    /// Something this frame needs, made outside the canvas, couldn't be made (a look's pictures): as `failed`.
    func markFailed() { failed = true }

    let gpu: GPU
    private(set) var width = 0, height = 0
    private var states: [GState] = []
    private var gs: GState
    private var currentPath = CGMutablePath()
    private var targets: [Target] = []
    private var commandBuffer: MTLCommandBuffer?
    private var nextClipID = 1
    private var baseScale: CGFloat = 1
    private var drawingShadow = false
    private var shadowFree: [Int: [MTLTexture]] = [:]   // blur textures by size; one per shadow each frame
    private var shadowsInUse: [(Int, MTLTexture)] = []
    private var blurs: [Int: MPSImageGaussianBlur] = [:]

    // Per-frame vertex memory
    private var arenas: [MTLBuffer] = []
    private var arena: MTLBuffer?
    private var arenaOffset = 0
    private var frameArenas: [[MTLBuffer]] = [[], [], []]
    private var frameSlot = 0
    let inFlight = DispatchSemaphore(value: 3)

    // Pools
    private var framePool: (msaa: MTLTexture?, stencil: MTLTexture, memoryless: Bool)?
    private var layerFree: [Int: [Target]] = [:]   // by size
    private var layersInUse: [Target] = []

    /// Counts for the bench: draws and vertices this frame.
    private(set) var drawCalls = 0, vertexCount = 0

    init?() {
        guard let gpu = GPU.shared else { return nil }
        self.gpu = gpu
        gs = GState(ctm: .identity)
    }

    var cgContext: CGContext? { nil }

    // MARK: Frames

    /// Starts a frame drawn into `target` (bgra8Unorm, its size in pixels); user space starts as device pixels
    /// scaled by `scale`, y down.
    func begin(into target: MTLTexture, scale: CGFloat, commandBuffer cb: MTLCommandBuffer) {
        width = target.width; height = target.height
        commandBuffer = cb
        drawCalls = 0; vertexCount = 0
        GPUCanvas.framesBegun += 1
        if failed || lastFrameFailed {   // the pools may hold stand-ins: start them again
            framePool = nil; layerFree = [:]; layersInUse = []; shadowFree = [:]; shadowsInUse = []
        }
        lastFrameFailed = failed
        failed = false
        // Frames: multisampled pixels only in tile memory (memoryless). Pictures sent in pieces (flushLimit) carry on
        // from one pass to the next, so theirs are kept in memory.
        let memoryless = flushLimit == nil
        if framePool == nil || framePool!.stencil.width != width || framePool!.stencil.height != height || framePool!.memoryless != memoryless {
            framePool = (gpu.samples > 1 ? makeTexture(.bgra8Unorm, width, height, msaa: true, memoryless: memoryless) : nil,
                         makeTexture(.stencil8, width, height, msaa: true, memoryless: memoryless), memoryless)
            layerFree = [:]; layersInUse = []
        }
        for l in layersInUse { layerFree[sizeKey(l.box), default: []].append(l) }   // free again: last frame is done with them
        layersInUse = []
        for (k, t) in shadowsInUse { shadowFree[k, default: []].append(t) }
        shadowsInUse = []
        // Sizes come in 32-pixel steps (padded), so only a few are ever kept; past that, start again.
        if layerFree.values.reduce(0, { $0 + $1.count }) > 24 { layerFree = [:] }
        if shadowFree.values.reduce(0, { $0 + $1.count }) > 16 { shadowFree = [:] }
        let t = Target(msaa: framePool!.msaa, stencil: framePool!.stencil, resolve: target, box: CGRect(x: 0, y: 0, width: width, height: height))
        targets = [t]
        prePasses = []
        gs = GState(ctm: CGAffineTransform(scaleX: scale, y: scale))
        baseScale = scale
        states = []
        currentPath = CGMutablePath()
        frameSlot = (frameSlot + 1) % 3
        arenas.append(contentsOf: frameArenas[frameSlot])
        frameArenas[frameSlot] = []
        arena = nil; arenaOffset = 0
        bytesThisBuffer = 0
    }

    /// Making pictures (not frames): when this frame's vertex memory passes this many bytes, the work so far is sent
    /// to the GPU and the memory reused, so a huge look never needs it all at once.
    var flushLimit: Int?
    private var bytesThisBuffer = 0

    /// Sends the work so far and waits for it, then carries on in a new command buffer (only with flushLimit set).
    private func flushIfNeeded() {
        guard let limit = flushLimit, bytesThisBuffer > limit, let cb = commandBuffer, targets.count == 1, let t = targets.first else { return }
        if failed { prePasses = []; t.rec.clear(); bytesThisBuffer = 0; return }   // nothing of a failed frame is sent
        runPrePasses(cb)
        encodePass(t, in: cb, final: false)
        t.rec.clear()
        cb.commit()
        cb.waitUntilCompleted()
        // Everything that buffer used is free again.
        if let a = arena { arenas.append(a); arena = nil }
        arenas.append(contentsOf: frameArenas[frameSlot])
        frameArenas[frameSlot] = []
        arenaOffset = 0
        bytesThisBuffer = 0
        commandBuffer = gpu.queue.makeCommandBuffer()
    }

    /// Ends the frame: the layers are drawn, then the frame in one pass, resolved into the target. The caller commits
    /// (and presents) the command buffer it gets back (a new one if work was sent on the way: see flushLimit).
    @discardableResult
    func end() -> MTLCommandBuffer? {
        while targets.count > 1 { endTransparencyLayer() }
        guard let cb = commandBuffer, let t = targets.first else { return commandBuffer }
        if failed {   // something couldn't be made: nothing is sent (the caller commits the empty buffer, shows nothing)
            prePasses = []
            t.rec.clear()
        } else {
            runPrePasses(cb)
            encodePass(t, in: cb, final: true)
        }
        if let a = arena { frameArenas[frameSlot].append(a); arena = nil }
        commandBuffer = nil
        return cb
    }

    private func runPrePasses(_ cb: MTLCommandBuffer) {
        for p in prePasses {
            switch p {
            case .layer(let l): encodePass(l, in: cb, final: true)
            case .blur(let k, let src, let dst): k.encode(commandBuffer: cb, sourceTexture: src, destinationTexture: dst)
            }
        }
        prePasses = []
    }

    /// One render pass for a target, playing its recorded commands. `final`: resolve it (the frame and layers); else
    /// keep its pixels for the next pass (making pictures in pieces).
    private func encodePass(_ t: Target, in cb: MTLCommandBuffer, final: Bool) {
        let rp = MTLRenderPassDescriptor()
        let c = rp.colorAttachments[0]!
        let msaa = t.msaa != nil
        if let m = t.msaa { c.texture = m; c.resolveTexture = t.resolve } else { c.texture = t.resolve }
        c.loadAction = t.loaded ? .load : .clear
        c.clearColor = MTLClearColor(red: 0, green: 0, blue: 0, alpha: 0)
        c.storeAction = final ? (msaa ? .multisampleResolve : .store) : (msaa ? .storeAndMultisampleResolve : .store)
        rp.stencilAttachment.texture = t.stencil
        rp.stencilAttachment.loadAction = t.loaded ? .load : .clear
        rp.stencilAttachment.clearStencil = 0
        rp.stencilAttachment.storeAction = final ? .dontCare : .store
        guard let e = cb.makeRenderCommandEncoder(descriptor: rp) else { return }
        var box = SIMD4<Float>(Float(t.box.minX), Float(t.box.minY), Float(t.box.width), Float(t.box.height))
        e.setVertexBytes(&box, length: 16, index: 1)
        t.rec.play(into: e)
        e.endEncoding()
        t.loaded = !final
    }

    private func makeTexture(_ format: MTLPixelFormat, _ w: Int, _ h: Int, msaa: Bool, memoryless: Bool = false) -> MTLTexture {
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: format, width: max(1, w), height: max(1, h), mipmapped: false)
        d.storageMode = memoryless ? .memoryless : .private
        d.usage = msaa ? [.renderTarget] : [.renderTarget, .shaderRead]
        if msaa && gpu.samples > 1 { d.textureType = .type2DMultisample; d.sampleCount = gpu.samples }
        let simulated = GPUCanvas.simulatedFailure == "texture" && GPUCanvas.framesBegun > 30
        guard !simulated, let made = gpu.device.makeTexture(descriptor: d) else {
            failed = true
            return format == .stencil8 ? gpu.standIn.stencilMS : msaa && gpu.samples > 1 ? gpu.standIn.colorMS : gpu.standIn.color
        }
        return made
    }

    private func sizeKey(_ r: CGRect) -> Int { Int(r.width) << 16 | Int(r.height) }

    /// Spare textures by size, for the bench: how many are kept.
    var keptTextures: Int { layerFree.values.reduce(0, { $0 + $1.count }) + shadowFree.values.reduce(0, { $0 + $1.count }) }

    /// A box grown to 32-pixel steps (from its top left): a moving arm or a popping bubble then reuses a few texture
    /// sizes instead of a new one every frame. The padding is clear.
    private func padded(_ box: CGRect) -> CGRect {
        CGRect(x: box.minX, y: box.minY, width: (box.width / 32).rounded(.up) * 32, height: (box.height / 32).rounded(.up) * 32)
    }

    /// A layer target covering `box` (frame pixels, padded to 32-pixel steps): its own small textures (multisampled
    /// ones memoryless).
    private func layerTarget(_ unpadded: CGRect) -> Target {
        let box = padded(unpadded)
        let key = sizeKey(box)
        let t: Target
        if var free = layerFree[key], let reuse = free.popLast() {
            layerFree[key] = free
            t = Target(msaa: reuse.msaa, stencil: reuse.stencil, resolve: reuse.resolve, box: box)
        } else {
            let w = Int(box.width), h = Int(box.height)
            t = Target(msaa: gpu.samples > 1 ? makeTexture(.bgra8Unorm, w, h, msaa: true, memoryless: true) : nil,
                       stencil: makeTexture(.stencil8, w, h, msaa: true, memoryless: true),
                       resolve: makeTexture(.bgra8Unorm, w, h, msaa: false), box: box)
        }
        layersInUse.append(t)
        return t
    }

    private var target: Target { targets[targets.count - 1] }
    private var enc: Recorder { target.rec }

    // MARK: Vertex memory

    /// Room for `bytes` in this frame's vertex memory: the buffer and the offset to write at.
    private func reserve(_ bytes: Int) -> (MTLBuffer, Int)? {
        let need = (bytes + 255) & ~255
        bytesThisBuffer += need
        if let a = arena, arenaOffset + need <= a.length {
            let o = arenaOffset; arenaOffset += need; return (a, o)
        }
        if let a = arena { frameArenas[frameSlot].append(a) }
        let length = max(4 << 20, need)
        if let i = arenas.firstIndex(where: { $0.length >= length }) { arena = arenas.remove(at: i) }
        else { arena = gpu.device.makeBuffer(length: length, options: .storageModeShared) }
        guard let made = arena else { failed = true; bytesThisBuffer -= need; return nil }
        arenaOffset = need
        return (made, 0)
    }

    // MARK: State

    func saveGState() { states.append(gs) }
    func restoreGState() { if let s = states.popLast() { gs = s } }
    func translateBy(x: CGFloat, y: CGFloat) { gs.ctm = CGAffineTransform(translationX: x, y: y).concatenating(gs.ctm) }
    func scaleBy(x: CGFloat, y: CGFloat) { gs.ctm = CGAffineTransform(scaleX: x, y: y).concatenating(gs.ctm) }
    func rotate(by angle: CGFloat) { gs.ctm = CGAffineTransform(rotationAngle: angle).concatenating(gs.ctm) }
    func concatenate(_ transform: CGAffineTransform) { gs.ctm = transform.concatenating(gs.ctm) }
    var userSpaceToDeviceSpaceTransform: CGAffineTransform { gs.ctm }
    func setAlpha(_ alpha: CGFloat) { gs.alpha = Float(alpha) }
    func setBlendMode(_ mode: CGBlendMode) {
        switch mode {
        case .destinationIn: gs.blend = .destinationIn
        case .copy: gs.blend = .copy
        default: gs.blend = .normal
        }
    }
    /// As Core Graphics in a window: the offset and blur are in points, the window's own space (y up), not changed by
    /// the drawing's moves and turns.
    func setShadow(offset: CGSize, blur: CGFloat, color: CGColor?) {
        guard let color, color.alpha > 0, blur > 0 || offset != .zero else { gs.shadow = nil; return }
        gs.shadow = (offset.width * baseScale, -offset.height * baseScale, blur * baseScale, GPUCanvas.rgba(color))
    }
    var interpolationQuality: CGInterpolationQuality {
        get { gs.interpolation }
        set { gs.interpolation = newValue }
    }
    func setShouldAntialias(_ shouldAntialias: Bool) {}
    func setAllowsAntialiasing(_ allowsAntialiasing: Bool) {}

    // MARK: Path

    func beginPath() { currentPath = CGMutablePath() }
    func move(to point: CGPoint) { currentPath.move(to: point, transform: gs.ctm) }
    func addLine(to point: CGPoint) { currentPath.addLine(to: point, transform: gs.ctm) }
    func addQuadCurve(to end: CGPoint, control: CGPoint) { currentPath.addQuadCurve(to: end, control: control, transform: gs.ctm) }
    func addCurve(to end: CGPoint, control1: CGPoint, control2: CGPoint) {
        currentPath.addCurve(to: end, control1: control1, control2: control2, transform: gs.ctm)
    }
    func addArc(center: CGPoint, radius: CGFloat, startAngle: CGFloat, endAngle: CGFloat, clockwise: Bool) {
        currentPath.addArc(center: center, radius: radius, startAngle: startAngle, endAngle: endAngle, clockwise: clockwise, transform: gs.ctm)
    }
    func addEllipse(in rect: CGRect) { currentPath.addEllipse(in: rect, transform: gs.ctm) }
    func addRect(_ rect: CGRect) { currentPath.addRect(rect, transform: gs.ctm) }
    func addPath(_ path: CGPath) { currentPath.addPath(path, transform: gs.ctm) }
    func closePath() { currentPath.closeSubpath() }
    var path: CGPath? {
        guard !currentPath.isEmpty else { return nil }
        var inv = gs.ctm.inverted()
        return currentPath.copy(using: &inv)
    }

    private func takePath() -> CGPath { let p = currentPath; currentPath = CGMutablePath(); return p }

    // MARK: Colors

    private struct ColorKey: Hashable { let space: String; let c: [CGFloat] }
    private static var colorCache: [ColorKey: SIMD4<Float>] = [:]
    private static let sRGB = CGColorSpace(name: CGColorSpace.sRGB)!

    static func rgba(_ color: CGColor) -> SIMD4<Float> {
        let comps = color.components ?? []
        if let space = color.colorSpace, space.name == CGColorSpace.sRGB, comps.count == 4 {
            return SIMD4(Float(comps[0]), Float(comps[1]), Float(comps[2]), Float(comps[3]))
        }
        let key = ColorKey(space: (color.colorSpace?.name as String?) ?? "?", c: comps)
        if let v = colorCache[key] { return v }
        var v = SIMD4<Float>(0, 0, 0, Float(color.alpha))
        if let c = color.converted(to: sRGB, intent: .defaultIntent, options: nil)?.components, c.count == 4 {
            v = SIMD4(Float(c[0]), Float(c[1]), Float(c[2]), Float(c[3]))
        }
        if colorCache.count > 4096 { colorCache.removeAll() }
        colorCache[key] = v
        return v
    }

    func setFillColor(_ color: CGColor) { gs.fill = GPUCanvas.rgba(color) }
    func setStrokeColor(_ color: CGColor) { gs.stroke = GPUCanvas.rgba(color) }
    func setLineWidth(_ width: CGFloat) { gs.lineWidth = width }
    func setLineCap(_ cap: CGLineCap) { gs.cap = cap }
    func setLineJoin(_ join: CGLineJoin) { gs.join = join }

    private func premultiplied(_ c: SIMD4<Float>) -> SIMD4<Float> {
        let a = c.w * gs.alpha
        return SIMD4(c.x * a, c.y * a, c.z * a, a)
    }

    // MARK: Flattening

    /// The path (device pixels) as triangle fans, written into this frame's vertex memory, and its box.
    private func fans(_ path: CGPath) -> (buffer: MTLBuffer, offset: Int, count: Int, box: CGRect)? {
        var pts: [SIMD2<Float>] = []
        pts.reserveCapacity(256)
        var tri: [SIMD2<Float>] = []
        tri.reserveCapacity(768)
        var minX = CGFloat.infinity, minY = CGFloat.infinity, maxX = -CGFloat.infinity, maxY = -CGFloat.infinity
        var cur = CGPoint.zero
        func flush() {
            if pts.count >= 3 {
                let p0 = pts[0]
                for i in 1..<(pts.count - 1) { tri.append(p0); tri.append(pts[i]); tri.append(pts[i + 1]) }
            }
            pts.removeAll(keepingCapacity: true)
        }
        func add(_ p: CGPoint) {
            pts.append(SIMD2(Float(p.x), Float(p.y)))
            if p.x < minX { minX = p.x }; if p.x > maxX { maxX = p.x }
            if p.y < minY { minY = p.y }; if p.y > maxY { maxY = p.y }
            cur = p
        }
        let tol: CGFloat = 0.2
        func quadTo(_ c: CGPoint, _ p1: CGPoint) {
            let p0 = cur
            let ddx: CGFloat = p0.x - 2 * c.x + p1.x, ddy: CGFloat = p0.y - 2 * c.y + p1.y
            let dd: CGFloat = (ddx * ddx + ddy * ddy).squareRoot()
            let n = max(1, min(64, Int((dd / (4 * tol)).squareRoot().rounded(.up))))
            for i in 1...n {
                let t = CGFloat(i) / CGFloat(n), u: CGFloat = 1 - t
                let a: CGFloat = u * u, b: CGFloat = 2 * u * t, d: CGFloat = t * t
                add(CGPoint(x: a * p0.x + b * c.x + d * p1.x, y: a * p0.y + b * c.y + d * p1.y))
            }
        }
        func cubicTo(_ c1: CGPoint, _ c2: CGPoint, _ p1: CGPoint) {
            let p0 = cur
            let ax: CGFloat = p0.x - 2 * c1.x + c2.x, ay: CGFloat = p0.y - 2 * c1.y + c2.y
            let bx: CGFloat = c1.x - 2 * c2.x + p1.x, by: CGFloat = c1.y - 2 * c2.y + p1.y
            let dd: CGFloat = max((ax * ax + ay * ay).squareRoot(), (bx * bx + by * by).squareRoot())
            let n = max(1, min(96, Int((3 * dd / (4 * tol)).squareRoot().rounded(.up))))
            for i in 1...n {
                let t = CGFloat(i) / CGFloat(n), u: CGFloat = 1 - t
                let a: CGFloat = u * u * u, b: CGFloat = 3 * u * u * t, c: CGFloat = 3 * u * t * t, d: CGFloat = t * t * t
                let x: CGFloat = a * p0.x + b * c1.x + c * c2.x + d * p1.x
                let y: CGFloat = a * p0.y + b * c1.y + c * c2.y + d * p1.y
                add(CGPoint(x: x, y: y))
            }
        }
        path.applyWithBlock { e in
            let el = e.pointee
            switch el.type {
            case .moveToPoint: flush(); add(el.points[0])
            case .addLineToPoint: add(el.points[0])
            case .addQuadCurveToPoint: quadTo(el.points[0], el.points[1])
            case .addCurveToPoint: cubicTo(el.points[0], el.points[1], el.points[2])
            case .closeSubpath:
                if let f = pts.first { cur = CGPoint(x: CGFloat(f.x), y: CGFloat(f.y)) }
                flush()
            @unknown default: break
            }
        }
        flush()
        guard !tri.isEmpty else { return nil }
        let bytes = tri.count * 8
        guard case let (buf, off)? = reserve(bytes) else { return nil }
        tri.withUnsafeBytes { src in (buf.contents() + off).copyMemory(from: src.baseAddress!, byteCount: bytes) }
        vertexCount += tri.count
        return (buf, off, tri.count, CGRect(x: minX, y: minY, width: maxX - minX, height: maxY - minY))
    }

    /// A rectangle (device pixels) as two triangles, clamped to the target.
    private func quad(_ r: CGRect) -> (MTLBuffer, Int)? {
        let c = r.intersection(target.box)
        guard !c.isNull, c.width > 0, c.height > 0 else { return nil }
        let x0 = Float(c.minX), y0 = Float(c.minY), x1 = Float(c.maxX), y1 = Float(c.maxY)
        let v: [SIMD2<Float>] = [[x0, y0], [x1, y0], [x0, y1], [x1, y0], [x1, y1], [x0, y1]]
        guard case let (buf, off)? = reserve(48) else { return nil }
        v.withUnsafeBytes { (buf.contents() + off).copyMemory(from: $0.baseAddress!, byteCount: 48) }
        return (buf, off)
    }

    // MARK: Clip in the stencil

    private var clipBoundsDevice: CGRect {
        var r = CGRect(x: 0, y: 0, width: width, height: height)
        for c in gs.clips { r = r.intersection(c.bounds) }
        return r.isNull ? .zero : r
    }

    /// Makes the stencil's clip bit match the current clip, if it doesn't yet.
    private func applyClip() {
        let t = target
        guard t.appliedClip != gs.clipID else { return }
        t.appliedClip = gs.clipID
        let e = enc
        e.setRenderPipelineState(gpu.stencilOnly)
        // Only the clip's own box is touched: first the old clip's box is cleared (outside the boxes the bit is
        // already clear), then the new box is set and cut by each clip path.
        if let old = t.appliedClipBox, let q = quad(old) {
            e.setStencilReferenceValue(0)
            e.setDepthStencilState(gpu.clipClearBit)
            e.setVertexBuffer(q.0, offset: q.1, index: 0)
            e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
            drawCalls += 1
        }
        let box = clipBoundsDevice.intersection(t.box).integral
        guard !box.isNull, box.width >= 1, box.height >= 1, let all = quad(box) else { t.appliedClipBox = nil; return }
        t.appliedClipBox = box
        e.setStencilReferenceValue(0x80)
        e.setDepthStencilState(gpu.clipSetAll)
        e.setVertexBuffer(all.0, offset: all.1, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
        drawCalls += 1
        for c in gs.clips {
            e.setStencilReferenceValue(0x80)
            if let f = fans(c.path) {
                e.setDepthStencilState(c.rule == .evenOdd ? gpu.windEvenOdd : gpu.windNonZero)
                e.setVertexBuffer(f.buffer, offset: f.offset, index: 0)
                e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: f.count)
                drawCalls += 1
            }
            // Outside this path (count 0): out of the clip. Then every count back to 0.
            e.setStencilReferenceValue(0)
            e.setDepthStencilState(gpu.clipCut)
            e.setVertexBuffer(all.0, offset: all.1, index: 0)
            e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
            e.setDepthStencilState(gpu.clearCount)
            e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
            drawCalls += 2
        }
    }

    private func pushClip(_ path: CGPath, rule: CGPathFillRule) {
        let box = path.boundingBoxOfPath
        gs.clips.append(ClipEntry(path: path, rule: rule, bounds: box.isNull ? .zero : box))
        gs.clipID = nextClipID; nextClipID += 1
    }

    func clip(using rule: CGPathFillRule) { pushClip(takePath(), rule: rule) }
    func clip(to rect: CGRect) {
        let p = CGMutablePath(); p.addRect(rect, transform: gs.ctm)
        pushClip(p, rule: .winding)
    }
    func clip(to rects: [CGRect]) {
        let p = CGMutablePath(); for r in rects { p.addRect(r, transform: gs.ctm) }
        pushClip(p, rule: .winding)
    }
    func resetClip() { gs.clips = []; gs.clipID = 0 }
    var boundingBoxOfClipPath: CGRect { clipBoundsDevice.applying(gs.ctm.inverted()) }

    // MARK: Fills and strokes

    private func fillDevicePath(_ path: CGPath, rule: CGPathFillRule, color: SIMD4<Float>) {
        if let shadow = gs.shadow, !drawingShadow { drawShadow(of: path, rule: rule, shadow) }
        guard let f = fans(path) else { return }
        applyClip()
        let e = enc
        e.setRenderPipelineState(gpu.stencilOnly)
        e.setStencilReferenceValue(0x80)
        e.setDepthStencilState(rule == .evenOdd ? gpu.windEvenOdd : gpu.windNonZero)
        e.setVertexBuffer(f.buffer, offset: f.offset, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: f.count)
        guard let q = quad(f.box.insetBy(dx: -1, dy: -1).intersection(clipBoundsDevice.insetBy(dx: -1, dy: -1))) else {
            // Nothing to paint, but the counts must go back to 0.
            if let q2 = quad(f.box.insetBy(dx: -1, dy: -1)) {
                e.setDepthStencilState(gpu.clearCount)
                e.setVertexBuffer(q2.0, offset: q2.1, index: 0)
                e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
            }
            drawCalls += 2
            return
        }
        var c = premultiplied(color)
        e.setRenderPipelineState(gpu.color[gs.blend]!)
        e.setStencilReferenceValue(0)
        e.setDepthStencilState(gpu.cover)
        e.setFragmentBytes(&c, length: 16, index: 0)
        e.setVertexBuffer(q.0, offset: q.1, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
        drawCalls += 2
    }

    func fillPath(using rule: CGPathFillRule) { fillDevicePath(takePath(), rule: rule, color: gs.fill) }

    /// A shadow under a fill: the shape, moved by the offset, drawn in the shadow's color into a spare layer, blurred
    /// there (Metal Performance Shaders' Gaussian blur, only over the shadow's box), and laid on inside the clip.
    private func drawShadow(of path: CGPath, rule: CGPathFillRule, _ sh: (dx: CGFloat, dy: CGFloat, blur: CGFloat, color: SIMD4<Float>)) {
        var move = CGAffineTransform(translationX: sh.dx, y: sh.dy)
        guard let moved = path.copy(using: &move) else { return }
        let box = moved.boundingBoxOfPath.insetBy(dx: -sh.blur * 1.5 - 2, dy: -sh.blur * 1.5 - 2).intersection(target.box).integral
        guard !box.isNull, box.width >= 1, box.height >= 1 else { return }
        drawingShadow = true
        // The shape, moved, in the shadow's color, in a layer of its own (not clipped: the clip applies when it's laid on).
        let layer = layerTarget(box)   // padded: its box is a little bigger, the padding clear
        targets.append(layer)
        saveGState()
        gs.alpha = 1; gs.blend = .normal; gs.clips = []; gs.clipID = 0
        fillDevicePath(moved, rule: rule, color: sh.color)
        restoreGState()
        targets.removeLast()
        prePasses.append(.layer(layer))
        // Blurred into a texture the same size (Metal Performance Shaders' Gaussian blur; outside counts as clear).
        // Its own texture this frame: blurs all run before the frame's pass, so two shadows can't share one.
        let lbox = layer.box
        let key = sizeKey(lbox)
        var dstTex: MTLTexture?
        if var free = shadowFree[key], let t = free.popLast() { shadowFree[key] = free; dstTex = t } else {
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: Int(lbox.width), height: Int(lbox.height), mipmapped: false)
            d.usage = [.shaderRead, .shaderWrite]; d.storageMode = .private
            dstTex = gpu.device.makeTexture(descriptor: d)
        }
        if let t = dstTex { shadowsInUse.append((key, t)) }
        let sigmaKey = Int((sh.blur / 2 * 10).rounded())
        let blur = blurs[sigmaKey] ?? MPSImageGaussianBlur(device: gpu.device, sigma: max(0.3, Float(sigmaKey) / 10))
        blur.edgeMode = .zero
        blurs[sigmaKey] = blur
        if let dst = dstTex {
            prePasses.append(.blur(blur, layer.resolve, dst))
            drawTextureRegion(dst, box: lbox, uv: (0, 0, 1, 1), alpha: gs.alpha)
        }
        drawingShadow = false
    }

    /// Part of a texture (uv box) laid on a device-pixel box, inside the clip.
    private func drawTextureRegion(_ tex: MTLTexture, box: CGRect, uv: (Float, Float, Float, Float), alpha: Float) {
        applyClip()
        let x0 = Float(box.minX), y0 = Float(box.minY), x1 = Float(box.maxX), y1 = Float(box.maxY)
        let verts: [SIMD4<Float>] = [[x0, y0, uv.0, uv.1], [x1, y0, uv.2, uv.1], [x0, y1, uv.0, uv.3],
                                     [x1, y0, uv.2, uv.1], [x1, y1, uv.2, uv.3], [x0, y1, uv.0, uv.3]]
        guard case let (buf, off)? = reserve(96) else { return }
        verts.withUnsafeBytes { (buf.contents() + off).copyMemory(from: $0.baseAddress!, byteCount: 96) }
        var a = alpha
        let e = enc
        e.setRenderPipelineState(gpu.image[gs.blend]!)
        e.setStencilReferenceValue(0x80)
        e.setDepthStencilState(gpu.inClip)
        e.setFragmentBytes(&a, length: 4, index: 0)
        e.setFragmentTexture(tex, index: 0)
        e.setFragmentSamplerState(gpu.nearest, index: 0)
        e.setVertexBuffer(buf, offset: off, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
        drawCalls += 1
    }

    /// Paints everything any of the triangles (device pixels) covers, in one color: overlaps count once. For lines made
    /// of pieces (segments and round dabs) when look paint is made into pictures. `make` hands over the triangles in
    /// batches (call `send` as often as needed), so a huge line never needs all its triangles at once.
    func fillUnion(color: CGColor, _ make: (_ send: ([SIMD2<Float>]) -> Void) -> Void) {
        var minX = Float.infinity, minY = Float.infinity, maxX = -Float.infinity, maxY = -Float.infinity
        var any = false
        applyClip()
        enc.setRenderPipelineState(gpu.stencilOnly)
        enc.setStencilReferenceValue(0x81)
        enc.setDepthStencilState(gpu.windAny)
        make { triangles in
            guard triangles.count >= 3 else { return }
            for p in triangles { minX = min(minX, p.x); maxX = max(maxX, p.x); minY = min(minY, p.y); maxY = max(maxY, p.y) }
            let bytes = triangles.count * 8
            guard case let (buf, off)? = reserve(bytes) else { return }
            triangles.withUnsafeBytes { (buf.contents() + off).copyMemory(from: $0.baseAddress!, byteCount: bytes) }
            vertexCount += triangles.count
            enc.setVertexBuffer(buf, offset: off, index: 0)
            enc.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: triangles.count)
            drawCalls += 1
            any = true
            flushIfNeeded()   // the counts so far stay in the stencil
            enc.setRenderPipelineState(gpu.stencilOnly)
            enc.setStencilReferenceValue(0x81)
            enc.setDepthStencilState(gpu.windAny)
        }
        guard any else { return }
        let box = CGRect(x: CGFloat(minX), y: CGFloat(minY), width: CGFloat(maxX - minX), height: CGFloat(maxY - minY)).insetBy(dx: -1, dy: -1)
        guard let q = quad(box) else { return }
        var c = premultiplied(GPUCanvas.rgba(color))
        let e = enc
        e.setRenderPipelineState(gpu.color[gs.blend]!)
        e.setStencilReferenceValue(0)
        e.setDepthStencilState(gpu.cover)
        e.setFragmentBytes(&c, length: 16, index: 0)
        e.setVertexBuffer(q.0, offset: q.1, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
        drawCalls += 1
    }

    private func strokeDevicePath(_ path: CGPath) {
        guard !path.isEmpty else { return }
        var inv = gs.ctm.inverted()
        guard let user = path.copy(using: &inv) else { return }
        let outline = user.copy(strokingWithWidth: max(gs.lineWidth, 0.01), lineCap: gs.cap, lineJoin: gs.join, miterLimit: 10,
                                transform: gs.ctm)
        fillDevicePath(outline, rule: .winding, color: gs.stroke)
    }

    func strokePath() { strokeDevicePath(takePath()) }

    func drawPath(using mode: CGPathDrawingMode) {
        let p = takePath()
        switch mode {
        case .fill: fillDevicePath(p, rule: .winding, color: gs.fill)
        case .eoFill: fillDevicePath(p, rule: .evenOdd, color: gs.fill)
        case .stroke: strokeDevicePath(p)
        case .fillStroke: fillDevicePath(p, rule: .winding, color: gs.fill); strokeDevicePath(p)
        case .eoFillStroke: fillDevicePath(p, rule: .evenOdd, color: gs.fill); strokeDevicePath(p)
        @unknown default: fillDevicePath(p, rule: .winding, color: gs.fill)
        }
    }

    func fill(_ rect: CGRect) {
        let p = CGMutablePath(); p.addRect(rect, transform: gs.ctm)
        currentPath = CGMutablePath()
        fillDevicePath(p, rule: .winding, color: gs.fill)
    }
    func fillEllipse(in rect: CGRect) {
        let p = CGMutablePath(); p.addEllipse(in: rect, transform: gs.ctm)
        currentPath = CGMutablePath()
        fillDevicePath(p, rule: .winding, color: gs.fill)
    }
    func strokeEllipse(in rect: CGRect) {
        let p = CGMutablePath(); p.addEllipse(in: rect, transform: gs.ctm)
        currentPath = CGMutablePath()
        strokeDevicePath(p)
    }
    func clear(_ rect: CGRect) {
        let r = rect.applying(gs.ctm).intersection(clipBoundsDevice)
        guard let q = quad(r) else { return }
        applyClip()
        var c = SIMD4<Float>(0, 0, 0, 0)
        let e = enc
        e.setRenderPipelineState(gpu.color[.copy]!)
        e.setStencilReferenceValue(0x80)
        e.setDepthStencilState(gpu.inClip)
        e.setFragmentBytes(&c, length: 16, index: 0)
        e.setVertexBuffer(q.0, offset: q.1, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
        drawCalls += 1
    }

    // MARK: Gradients

    private final class GradientEntry { let gradient: CGGradient; let lut: MTLTexture; init(_ g: CGGradient, _ t: MTLTexture) { gradient = g; lut = t } }
    private var gradients: [ObjectIdentifier: GradientEntry] = [:]
    private var gradientOrder: [ObjectIdentifier] = []

    /// The gradient's colors from 0 to 1 in 256 steps, drawn by Core Graphics (it has no other way to read them).
    private func lut(_ g: CGGradient) -> MTLTexture? {
        let id = ObjectIdentifier(g)
        if let e = gradients[id], e.gradient === g { return e.lut }
        guard let ctx = CGContext(data: nil, width: 256, height: 1, bitsPerComponent: 8, bytesPerRow: 1024, space: GPUCanvas.sRGB,
                                  bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
        else { return nil }
        ctx.drawLinearGradient(g, start: CGPoint(x: 0.5, y: 0), end: CGPoint(x: 255.5, y: 0),
                               options: [.drawsBeforeStartLocation, .drawsAfterEndLocation])
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: 256, height: 1, mipmapped: false)
        d.usage = [.shaderRead]
        guard let tex = gpu.device.makeTexture(descriptor: d) else { return nil }
        tex.replace(region: MTLRegionMake2D(0, 0, 256, 1), mipmapLevel: 0, withBytes: ctx.data!, bytesPerRow: 1024)
        gradients[id] = GradientEntry(g, tex)
        gradientOrder.append(id)
        if gradientOrder.count > 64 { gradients[gradientOrder.removeFirst()] = nil }
        return tex
    }

    private struct Grad { var inv0: SIMD4<Float>; var inv1: SIMD4<Float>; var a: SIMD4<Float>; var b: SIMD4<Float> }

    private func drawGradient(_ g: CGGradient, radial: Bool, a: SIMD4<Float>, options: CGGradientDrawingOptions) {
        guard let tex = lut(g), let q = quad(clipBoundsDevice) else { return }
        applyClip()
        let inv = gs.ctm.inverted()
        var u = Grad(inv0: [Float(inv.a), Float(inv.c), Float(inv.tx), 0], inv1: [Float(inv.b), Float(inv.d), Float(inv.ty), 0], a: a,
                     b: [options.contains(.drawsBeforeStartLocation) ? 1 : 0, options.contains(.drawsAfterEndLocation) ? 1 : 0, gs.alpha, 0])
        let e = enc
        e.setRenderPipelineState((radial ? gpu.radial : gpu.linear)[gs.blend]!)
        e.setStencilReferenceValue(0x80)
        e.setDepthStencilState(gpu.inClip)
        e.setFragmentBytes(&u, length: MemoryLayout<Grad>.stride, index: 0)
        e.setFragmentTexture(tex, index: 0)
        e.setVertexBuffer(q.0, offset: q.1, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
        drawCalls += 1
    }

    func drawLinearGradient(_ gradient: CGGradient, start: CGPoint, end: CGPoint, options: CGGradientDrawingOptions) {
        drawGradient(gradient, radial: false, a: [Float(start.x), Float(start.y), Float(end.x), Float(end.y)], options: options)
    }

    func drawRadialGradient(_ gradient: CGGradient, startCenter: CGPoint, startRadius: CGFloat, endCenter: CGPoint,
                            endRadius: CGFloat, options: CGGradientDrawingOptions) {
        // Whisku's radial gradients share one center.
        drawGradient(gradient, radial: true, a: [Float(endCenter.x), Float(endCenter.y), Float(startRadius), Float(endRadius)], options: options)
    }

    // MARK: Pictures

    private final class ImageEntry { let image: CGImage; let tex: MTLTexture; init(_ i: CGImage, _ t: MTLTexture) { image = i; tex = t } }
    private var images: [ObjectIdentifier: ImageEntry] = [:]
    private var imageOrder: [ObjectIdentifier] = []

    func texture(for image: CGImage) -> MTLTexture? {
        let id = ObjectIdentifier(image)
        if let e = images[id], e.image === image { return e.tex }
        let w = image.width, h = image.height
        guard w > 0, h > 0, let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: GPUCanvas.sRGB,
                                               bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
        else { return nil }
        ctx.setBlendMode(.copy)
        ctx.draw(image, in: CGRect(x: 0, y: 0, width: w, height: h))
        let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false)
        d.usage = [.shaderRead]
        guard let tex = gpu.device.makeTexture(descriptor: d) else { return nil }
        tex.replace(region: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0, withBytes: ctx.data!, bytesPerRow: w * 4)
        images[id] = ImageEntry(image, tex)
        imageOrder.append(id)
        if imageOrder.count > 24 { images[imageOrder.removeFirst()] = nil }
        return tex
    }

    /// Lays a texture on the quad with corners `p` (device pixels: top-left, top-right, bottom-left, bottom-right of
    /// the texture), inside the clip.
    func drawTexture(_ tex: MTLTexture, corners p: [CGPoint], smooth: Bool, alpha: Float? = nil) {
        applyClip()
        let uv: [SIMD2<Float>] = [[0, 0], [1, 0], [0, 1], [1, 1]]
        func v(_ i: Int) -> SIMD4<Float> { SIMD4(Float(p[i].x), Float(p[i].y), uv[i].x, uv[i].y) }
        let verts = [v(0), v(1), v(2), v(1), v(3), v(2)]
        guard case let (buf, off)? = reserve(96) else { return }
        verts.withUnsafeBytes { (buf.contents() + off).copyMemory(from: $0.baseAddress!, byteCount: 96) }
        var a = alpha ?? gs.alpha
        let e = enc
        e.setRenderPipelineState(gpu.image[gs.blend]!)
        e.setStencilReferenceValue(0x80)
        e.setDepthStencilState(gpu.inClip)
        e.setFragmentBytes(&a, length: 4, index: 0)
        e.setFragmentTexture(tex, index: 0)
        e.setFragmentSamplerState(smooth ? gpu.smooth : gpu.nearest, index: 0)
        e.setVertexBuffer(buf, offset: off, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
        drawCalls += 1
    }

    /// A textured triangle mesh: `verts` are (device x, device y, u, v) in threes, inside the clip.
    func drawMesh(_ tex: MTLTexture, verts: [SIMD4<Float>], smooth: Bool = true) {
        guard !verts.isEmpty else { return }
        applyClip()
        let bytes = verts.count * 16
        guard case let (buf, off)? = reserve(bytes) else { return }
        verts.withUnsafeBytes { (buf.contents() + off).copyMemory(from: $0.baseAddress!, byteCount: bytes) }
        var a = gs.alpha
        let e = enc
        e.setRenderPipelineState(gpu.image[gs.blend]!)
        e.setStencilReferenceValue(0x80)
        e.setDepthStencilState(gpu.inClip)
        e.setFragmentBytes(&a, length: 4, index: 0)
        e.setFragmentTexture(tex, index: 0)
        e.setFragmentSamplerState(smooth ? gpu.smooth : gpu.nearest, index: 0)
        e.setVertexBuffer(buf, offset: off, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: verts.count)
        drawCalls += 1
        vertexCount += verts.count
    }

    /// The head's paint map laid on the head ball turned by yaw and pitch, tilted and moved to `center` (canvas
    /// points), inside the clip: each pixel works out which spot of the map it shows (LookPaint's HeadBall).
    func drawHeadBall(_ map: MTLTexture, center: CGPoint, yaw: CGFloat, pitch: CGFloat, tilt: CGFloat) {
        applyClip()
        let c = cos(tilt), s = sin(tilt), m = gs.ctm
        let local: [CGPoint] = [CGPoint(x: -52, y: -52), CGPoint(x: 52, y: -52), CGPoint(x: -52, y: 52), CGPoint(x: 52, y: 52)]
        let v = local.map { l -> SIMD4<Float> in
            let p = CGPoint(x: center.x + l.x * c - l.y * s, y: center.y + l.x * s + l.y * c).applying(m)
            return SIMD4(Float(p.x), Float(p.y), Float(l.x), Float(l.y))
        }
        let verts = [v[0], v[1], v[2], v[1], v[3], v[2]]
        guard case let (buf, off)? = reserve(96) else { return }
        verts.withUnsafeBytes { (buf.contents() + off).copyMemory(from: $0.baseAddress!, byteCount: 96) }
        let view = HeadBall.View(yaw: yaw, pitch: pitch)
        func row(_ r: (CGFloat, CGFloat, CGFloat)) -> SIMD4<Float> { SIMD4(Float(r.0), Float(r.1), Float(r.2), 0) }
        var u: [SIMD4<Float>] = [row(view.r0), row(view.r1), row(view.r2), SIMD4(gs.alpha, 0, 0, 0)]
        let e = enc
        e.setRenderPipelineState(gpu.headBall[gs.blend]!)
        e.setStencilReferenceValue(0x80)
        e.setDepthStencilState(gpu.inClip)
        e.setFragmentBytes(&u, length: 64, index: 0)
        e.setFragmentTexture(map, index: 0)
        e.setFragmentSamplerState(gpu.smooth, index: 0)
        e.setVertexBuffer(buf, offset: off, index: 0)
        e.drawPrimitives(type: .triangle, vertexStart: 0, vertexCount: 6)
        drawCalls += 1
    }

    func draw(_ image: CGImage, in rect: CGRect, byTiling: Bool) {
        guard let tex = texture(for: image) else { return }
        // As Core Graphics: the picture's first row at the rectangle's largest y.
        let m = gs.ctm
        drawTexture(tex, corners: [CGPoint(x: rect.minX, y: rect.maxY).applying(m), CGPoint(x: rect.maxX, y: rect.maxY).applying(m),
                                   CGPoint(x: rect.minX, y: rect.minY).applying(m), CGPoint(x: rect.maxX, y: rect.minY).applying(m)],
                    smooth: gs.interpolation != .none)
    }

    // MARK: Text (from pictures)

    private final class PictureEntry { weak var key: AnyObject?; let tex: MTLTexture; let pad: CGFloat
        init(_ k: AnyObject, _ t: MTLTexture, _ p: CGFloat) { key = k; tex = t; pad = p } }
    private var pictures: [String: PictureEntry] = [:]

    /// Something only Core Graphics can draw (text): drawn once into a picture at this scale, then laid on.
    func drawPicture(of key: AnyObject, size: CGSize, at origin: CGPoint, draw: (CGContext) -> Void) {
        let m = gs.ctm
        // Made at the next half step up (laid on smoothly, a little smaller), so a bubble popping in reuses a few
        // pictures instead of making one each frame.
        let s = max(0.5, ((m.a * m.a + m.b * m.b).squareRoot() * 2).rounded(.up) / 2)
        let name = "\(ObjectIdentifier(key).hashValue)@\(Int((s * 100).rounded()))"
        var entry = pictures[name]
        if entry == nil || entry!.key !== key {
            let pad: CGFloat = 2
            let w = Int((size.width * s).rounded(.up) + 2 * pad), h = Int((size.height * s).rounded(.up) + 2 * pad)
            guard w > 0, h > 0, let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                                                   space: GPUCanvas.sRGB,
                                                   bitmapInfo: CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue)
            else { return }
            ctx.translateBy(x: 0, y: CGFloat(h)); ctx.scaleBy(x: 1, y: -1)   // y down
            ctx.translateBy(x: pad, y: pad); ctx.scaleBy(x: s, y: s)
            draw(ctx)
            let d = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false)
            d.usage = [.shaderRead]
            guard let tex = gpu.device.makeTexture(descriptor: d) else { return }
            tex.replace(region: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0, withBytes: ctx.data!, bytesPerRow: w * 4)
            if pictures.count > 256 { pictures.removeAll() }
            entry = PictureEntry(key, tex, pad)
            pictures[name] = entry
        }
        guard let e = entry else { return }
        let pw = CGFloat(e.tex.width) / s, ph = CGFloat(e.tex.height) / s, p = e.pad / s
        let r = CGRect(x: origin.x - p, y: origin.y - p, width: pw, height: ph)
        // The picture's first row is its top (smallest y, as y points down).
        drawTexture(e.tex, corners: [CGPoint(x: r.minX, y: r.minY).applying(m), CGPoint(x: r.maxX, y: r.minY).applying(m),
                                     CGPoint(x: r.minX, y: r.maxY).applying(m), CGPoint(x: r.maxX, y: r.maxY).applying(m)], smooth: true)
    }

    // MARK: Transparency layers

    func beginTransparencyLayer(auxiliaryInfo: CFDictionary?) {
        // A layer only as big as the clip (Whisku clips to the part first): its own small texture, drawn before the frame.
        let box = clipBoundsDevice.intersection(target.box).integral
        let layer = layerTarget(box.isNull || box.width < 1 || box.height < 1 ? CGRect(x: 0, y: 0, width: 1, height: 1) : box)
        layer.alpha = gs.alpha; layer.blend = gs.blend
        targets.append(layer)
        // Inside a layer: full alpha, normal blending (as Core Graphics); the layer is laid on with them at the end.
        saveGState()
        gs.alpha = 1; gs.blend = .normal
    }

    func endTransparencyLayer() {
        guard targets.count > 1 else { return }
        restoreGState()
        let layer = targets.removeLast()
        prePasses.append(.layer(layer))
        // Lay the layer on, inside the clip as it was when it began.
        let saved = gs.blend
        gs.blend = layer.blend
        let b = layer.box
        drawTexture(layer.resolve, corners: [CGPoint(x: b.minX, y: b.minY), CGPoint(x: b.maxX, y: b.minY),
                                             CGPoint(x: b.minX, y: b.maxY), CGPoint(x: b.maxX, y: b.maxY)], smooth: false, alpha: layer.alpha)
        gs.blend = saved
    }
}
