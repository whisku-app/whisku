import AppKit

/// `Whisku --look-preview <file> <out.png>`: the look in eight poses on one picture, drawn by the real renderer, so
/// whoever made the look (an AI agent, or someone editing the file) can see it without installing it. Changes no
/// settings. Windows: `runLookPreview` in windows/src/main.cpp draws the same sheet.
enum LookPreview {
    static func run(arguments: [String]) -> Never {
        guard let idx = arguments.firstIndex(of: "--look-preview"), idx + 2 < arguments.count else {
            print("usage: Whisku --look-preview <file.whiskulook> <out.png>")
            exit(2)
        }
        let (look, problems) = LookCheck.read(path: arguments[idx + 1])
        guard let look else {
            LookCheck.printProblems(problems)
            if problems.contains(where: { $0.code == "file" }) { exit(2) }
            print("REFUSED: the look has errors, so there is no picture")
            exit(1)
        }
        LookCheck.printProblems(problems)
        let out = arguments[idx + 2]
        if render(LookPaint(look), to: out) {
            print("wrote \(out)")
            exit(0)
        }
        print("error [file] can't write \(out)")
        exit(2)
    }

    typealias Pose = (name: String, set: (CatPhysics) -> Void)

    static let poses: [Pose] = {
        func rest(_ p: CatPhysics) {
            p.leftPaw.x.value = CatPhysics.leftPawRest.x; p.leftPaw.y.value = CatPhysics.leftPawRest.y
            p.rightPaw.x.value = CatPhysics.rightPawRest.x; p.rightPaw.y.value = CatPhysics.rightPawRest.y
        }
        return [
            ("Sitting", { p in rest(p) }),
            ("Typing, head turned", { p in
                let l = KeyboardLayout.canvasPoint(for: .o), r = KeyboardLayout.canvasPoint(for: .f)
                p.leftPaw.x.value = l.x; p.leftPaw.y.value = l.y; p.rightPaw.x.value = r.x; p.rightPaw.y.value = r.y
                p.setPictureState(leftTyping: true, rightTyping: true)
                p.headYaw.value = 0.72; p.headPitch.value = 0.6; p.headTilt.value = 0.09
                p.eyeGaze.x.value = 0.65; p.eyeGaze.y.value = 0.6
            }),
            ("Using the mouse", { p in
                rest(p)
                p.leftPaw.x.value = CatPhysics.mouseBaseCenter.x + 2; p.leftPaw.y.value = CatPhysics.mouseBaseCenter.y - 3
                p.setPictureState(leftOnMouse: true)
                p.bodyShiftX.value = -9; p.bodyTilt.value = -0.07
                p.headYaw.value = -0.88; p.headPitch.value = -0.5; p.headTilt.value = -0.11
                p.eyeGaze.x.value = -0.78; p.eyeGaze.y.value = -0.5
            }),
            ("Waving (pad side)", { p in
                rest(p)
                p.rightPaw.x.value = 214; p.rightPaw.y.value = 146
                p.setPictureState(rightTyping: true)
                p.wantsAttention = true
            }),
            ("Covering its eyes", { p in
                p.setPictureState(cover: 1, leftTyping: true, rightTyping: true)
                let l = p.coverPawPoint(isLeft: true), r = p.coverPawPoint(isLeft: false)
                p.leftPaw.x.value = l.x; p.leftPaw.y.value = l.y; p.rightPaw.x.value = r.x; p.rightPaw.y.value = r.y
                p.headPitch.value = 0.22
            }),
            ("Grumpy, tail tucking", { p in
                rest(p)
                p.setPictureState(anger: 1, tailTuck: 0.45)
                p.earFold.value = 0.6
            }),
            ("Hind foot on a key", { p in
                let l = KeyboardLayout.canvasPoint(for: .space), r = KeyboardLayout.canvasPoint(for: .w)
                let f = KeyboardLayout.canvasPoint(for: .leftShift)
                p.leftPaw.x.value = l.x; p.leftPaw.y.value = l.y; p.rightPaw.x.value = r.x; p.rightPaw.y.value = r.y
                p.setPictureState(leftTyping: true, rightTyping: true)
                p.hindFoot.x.value = f.x; p.hindFoot.y.value = f.y; p.hindFootActive.value = 1
                p.headPitch.value = 0.5
            }),
            ("Asleep", { p in
                rest(p)
                p.setPictureState(sleepiness: 1)
                p.headPitch.value = 0.35
            }),
        ]
    }()

    /// Draws the sheet: 4 poses across, 2 down, at twice the cat's size.
    static func render(_ paint: LookPaint, to path: String) -> Bool {
        let cellW: CGFloat = 360, cellH: CGFloat = 300, labelH: CGFloat = 24, top: CGFloat = 40, cols = 4
        let rows = (poses.count + cols - 1) / cols
        let width = cellW * CGFloat(cols), height = top + (cellH + labelH) * CGFloat(rows)
        let scale: CGFloat = 2
        guard let ctx = CGContext(data: nil, width: Int(width * scale), height: Int(height * scale), bitsPerComponent: 8,
                                  bytesPerRow: 0, space: CGColorSpace(name: CGColorSpace.sRGB) ?? CGColorSpaceCreateDeviceRGB(),
                                  bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue) else { return false }
        ctx.translateBy(x: 0, y: height * scale)
        ctx.scaleBy(x: scale, y: -scale)
        ctx.setFillColor(CGColor(srgbRed: 0.80, green: 0.82, blue: 0.80, alpha: 1))
        ctx.fill(CGRect(x: 0, y: 0, width: width, height: height))

        let graphics = NSGraphicsContext(cgContext: ctx, flipped: true)
        func text(_ s: String, _ x: CGFloat, _ y: CGFloat, size: CGFloat, bold: Bool) {
            NSGraphicsContext.current = graphics
            (s as NSString).draw(at: CGPoint(x: x, y: y), withAttributes: [
                .font: bold ? NSFont.boldSystemFont(ofSize: size) : NSFont.systemFont(ofSize: size),
                .foregroundColor: NSColor(white: 0.12, alpha: 1)])
        }
        let look = paint.look
        text("Look \"\(look.name)\" (base \(look.base.rawValue))", 14, 10, size: 17, bold: true)

        let eye: EyeColorTheme
        switch paint.baseCoat {
        case .siamese: eye = .siameseBlue
        case .shorthair: eye = .referenceHazel
        case .orangeWhite: eye = .warmAmber
        default: eye = .neonChartreuse
        }
        let previousLook = CatRenderer.activeLook, previousThemes = CatRenderer.pictureThemes
        CatRenderer.activeLook = paint
        CatRenderer.pictureThemes = (keyboard: .classicMilk, eye: eye)
        defer {
            CatRenderer.activeLook = previousLook
            CatRenderer.pictureThemes = previousThemes
        }
        for (i, pose) in poses.enumerated() {
            let x = CGFloat(i % cols) * cellW, y = top + CGFloat(i / cols) * (cellH + labelH)
            let physics = CatPhysics()
            pose.set(physics)
            ctx.saveGState()
            ctx.translateBy(x: x, y: y - 20)   // the canvas's top 20 is empty room for bubbles
            ctx.clip(to: CGRect(x: 0, y: 20, width: cellW, height: cellH))
            CatRenderer.draw(in: ctx, physics: physics, showPermissionPill: false)
            ctx.restoreGState()
            text(pose.name, x + 14, y + cellH, size: 13, bold: true)
        }
        guard let image = ctx.makeImage(),
              let png = NSBitmapImageRep(cgImage: image).representation(using: .png, properties: [:]) else { return false }
        return (try? png.write(to: URL(fileURLWithPath: path))) != nil
    }
}
