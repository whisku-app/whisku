import Foundation
import AppKit
import Metal

/// `Whisku --gpu-compare [--look <file>] [--out <folder>] [--frames N] [--scenes "a|b"]`: draws the bench scenes
/// with Core Graphics and with the GPU, frame by frame, times both, and saves one frame of each scene both ways plus
/// their differences (PNG). For checking the GPU drawing; saves nothing else.
enum GPUCompare {
    static func run() -> Never {
        RenderBenchmark.useFixedSettings()
        let args = CommandLine.arguments
        func arg(_ name: String) -> String? {
            guard let i = args.firstIndex(of: name), i + 1 < args.count else { return nil }
            return args[i + 1]
        }
        let out = URL(fileURLWithPath: arg("--out") ?? "gpu-compare", isDirectory: true)
        try? FileManager.default.createDirectory(at: out, withIntermediateDirectories: true)
        let frames = Int(arg("--frames") ?? "") ?? 300
        let only = arg("--scenes").map { Set($0.split(separator: "|").map(String.init)) }
        let scale: CGFloat = 2
        let w = Int(CatPhysics.canvasSize.width * scale), h = Int(CatPhysics.canvasSize.height * scale)
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        let info = CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue
        guard let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4, space: space, bitmapInfo: info),
              let canvas = GPUCanvas() else { print("No Metal or no drawing context"); exit(1) }
        ctx.translateBy(x: 0, y: CGFloat(h))
        ctx.scaleBy(x: scale, y: -scale)
        let graphics = NSGraphicsContext(cgContext: ctx, flipped: true)
        let winFrame = CGRect(origin: .zero, size: CatPhysics.canvasSize)
        if let path = arg("--look") {
            let (look, problems) = LookCheck.read(path: path)
            guard let look else { LookCheck.printProblems(problems); exit(1) }
            CatRenderer.activeLook = LookPaint(look)
            print("Wearing the look \"\(look.name)\" (base \(look.base.rawValue))")
        }
        let td = MTLTextureDescriptor.texture2DDescriptor(pixelFormat: .bgra8Unorm, width: w, height: h, mipmapped: false)
        td.usage = [.renderTarget, .shaderRead]
        td.storageMode = .shared
        let target = canvas.gpu.device.makeTexture(descriptor: td)!
        print("GPU compare: \(w)x\(h) px (2x), \(frames) frames per scene, \(canvas.gpu.samples)x multisampling")
        print("scene           CG cpu ms   GPU cpu ms  GPU time ms  draws  vertices  pixels differing (>8 / >32 of 255)")
        func med(_ a: [Double]) -> Double { let s = a.sorted(); return s.isEmpty ? 0 : s[s.count / 2] }
        for scene in RenderBenchmark.scenes where only == nil || only!.contains(scene.name) {
            let view = RenderBenchmark.makeView(for: scene)
            let script = RenderBenchmark.Script()
            if scene.claudeBubbles { RenderBenchmark.showBenchBubbles() }
            var cgCPU: [Double] = [], gpuCPU: [Double] = [], gpuTime: [Double] = []
            var draws = 0, verts = 0, diffText = ""
            let capture = scene.warmUpFrames + frames / 2
            for i in 0..<(scene.warmUpFrames + frames) {
                autoreleasepool {
                    script.frame = i
                    script.input.now += Double(RenderBenchmark.frameDt)
                    scene.drive(script, view)
                    view.physics.step(dt: RenderBenchmark.frameDt, windowFrameInScreen: winFrame, scripted: script.input)
                    let c0 = RenderBenchmark.nanos(CLOCK_THREAD_CPUTIME_ID)
                    NSGraphicsContext.saveGraphicsState()
                    NSGraphicsContext.current = graphics
                    view.drawContents(in: ctx, showPermissionPill: false)
                    NSGraphicsContext.restoreGraphicsState()
                    let c1 = RenderBenchmark.nanos(CLOCK_THREAD_CPUTIME_ID)
                    let cb = canvas.gpu.queue.makeCommandBuffer()!
                    canvas.begin(into: target, scale: scale, commandBuffer: cb)
                    NSGraphicsContext.saveGraphicsState()
                    NSGraphicsContext.current = nil
                    view.drawContents(in: canvas, showPermissionPill: false)
                    NSGraphicsContext.restoreGraphicsState()
                    canvas.end()
                    cb.commit()
                    let c2 = RenderBenchmark.nanos(CLOCK_THREAD_CPUTIME_ID)
                    cb.waitUntilCompleted()
                    if i >= scene.warmUpFrames {
                        cgCPU.append(Double(c1 - c0) / 1e6)
                        gpuCPU.append(Double(c2 - c1) / 1e6)
                        gpuTime.append((cb.gpuEndTime - cb.gpuStartTime) * 1000)
                        draws = canvas.drawCalls; verts = canvas.vertexCount
                    }
                    if i == capture {
                        let name = scene.name.replacingOccurrences(of: " ", with: "-").replacingOccurrences(of: ",", with: "")
                            .replacingOccurrences(of: "'", with: "")
                        diffText = save(cg: ctx, gpu: target, to: out, name: name)
                    }
                }
            }
            if scene.claudeBubbles { ClaudeAlertCenter.shared.dismissAll() }
            func pad(_ s: String, _ n: Int) -> String { s.count >= n ? s + " " : s + String(repeating: " ", count: n - s.count) }
            print(pad(scene.name, 16) + pad(String(format: "%.3f", med(cgCPU)), 12) + pad(String(format: "%.3f", med(gpuCPU)), 12)
                  + pad(String(format: "%.3f", med(gpuTime)), 13) + pad("\(draws)", 7) + pad("\(verts)", 10) + diffText)
        }
        print("Pictures in \(out.path)")
        exit(0)
    }

    /// Saves both frames and a picture of their differences; returns how many pixels differ.
    static func save(cg ctx: CGContext, gpu tex: MTLTexture, to dir: URL, name: String) -> String {
        let w = tex.width, h = tex.height
        var gpuBytes = [UInt8](repeating: 0, count: w * h * 4)
        tex.getBytes(&gpuBytes, bytesPerRow: w * 4, from: MTLRegionMake2D(0, 0, w, h), mipmapLevel: 0)
        guard let cgData = ctx.data else { return "" }
        let cgBytes = cgData.bindMemory(to: UInt8.self, capacity: ctx.bytesPerRow * h)
        var diff = [UInt8](repeating: 0, count: w * h * 4)
        var over8 = 0, over32 = 0
        for y in 0..<h {
            for x in 0..<w {
                let g = (y * w + x) * 4, c = y * ctx.bytesPerRow + x * 4
                var m = 0
                for k in 0..<4 { m = max(m, abs(Int(gpuBytes[g + k]) - Int(cgBytes[c + k]))) }
                if m > 8 { over8 += 1 }
                if m > 32 { over32 += 1 }
                let v = UInt8(min(255, m * 4))
                diff[g] = 0; diff[g + 1] = 0; diff[g + 2] = v; diff[g + 3] = v   // red, as BGRA premultiplied
            }
        }
        let space = CGColorSpace(name: CGColorSpace.sRGB)!
        let info = CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue
        func png(_ bytes: [UInt8], _ file: String) {
            var b = bytes
            b.withUnsafeMutableBytes { raw in
                guard let c = CGContext(data: raw.baseAddress, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                                        space: space, bitmapInfo: info), let img = c.makeImage() else { return }
                writePNG(img, dir.appendingPathComponent(file))
            }
        }
        if let img = ctx.makeImage() { writePNG(img, dir.appendingPathComponent("\(name)-cg.png")) }
        png(gpuBytes, "\(name)-gpu.png")
        png(diff, "\(name)-diff.png")
        return "\(over8) / \(over32) of \(w * h)"
    }

    static func writePNG(_ img: CGImage, _ url: URL) {
        guard let d = CGImageDestinationCreateWithURL(url as CFURL, "public.png" as CFString, 1, nil) else { return }
        CGImageDestinationAddImage(d, img, nil)
        CGImageDestinationFinalize(d)
    }
}
