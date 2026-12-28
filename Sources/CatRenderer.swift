import Foundation
import CoreGraphics
import AppKit

enum CatHitZone {
    case none
    case head
    case body
    case keyboard   // draggable, but hovering it is not petting
    case tail       // touching it for 3 s makes the cat grumpy
    case permissionPill
}

enum CatRenderer {
    private static func rgb(_ hex: Int, _ alpha: CGFloat = 1) -> NSColor {
        NSColor(calibratedRed: CGFloat((hex >> 16) & 255)/255,
                green: CGFloat((hex >> 8) & 255)/255, blue: CGFloat(hex & 255)/255, alpha: alpha)
    }
    /// A look's color for this part of the cat, if it sets one (only while drawing the user's own cat).
    private static func lookColor(_ key: LookColorKey) -> NSColor? { drawingLook?.colors[key] }
    /// The user's look's own eye color, while drawing, when it's none of the six eye colors (they keep their own glow).
    private static var drawingEyes: NSColor?
    private static func glowColor(_ theme: EyeColorTheme) -> NSColor {
        drawingEyes.map { $0.withAlphaComponent($0.alphaComponent * 0.85) } ?? theme.glowColor
    }
    /// A look's outline: a line round the head and body, the ears, the tail and the tucked hind paws (the legs have
    /// their own lines), as wide as the Siamese's line round its body, which the outline replaces on a Siamese.
    private static let edgeWidth: CGFloat = 1.5
    private static func strokeEdge(_ color: NSColor, _ path: CGPath, in ctx: Canvas) {
        ctx.saveGState()
        ctx.setStrokeColor(color.cgColor); ctx.setLineWidth(edgeWidth)
        ctx.addPath(path); ctx.strokePath()
        ctx.restoreGState()
    }
    /// The Shorthair and the Orange & white are drawn as looks on the black cat's shape (LookPaint.builtin), so only the
    /// black cat and the Siamese have colors of their own here.
    private static func bodyColor(_ coat: CatCoatTheme) -> NSColor {
        lookColor(.fur) ?? catBlack
    }
    /// The Siamese body's cream (a look's fur color replaces it).
    private static func siameseBody() -> NSColor { lookColor(.fur) ?? siameseCream }
    /// The Siamese outline at the given opacity (a look's outline color replaces it, keeping the same fade).
    private static func siameseLine(_ alpha: CGFloat = 0.88) -> NSColor {
        if let c = lookColor(.outline) { return c.withAlphaComponent(c.alphaComponent * alpha / 0.88) }
        return siameseOutline.withAlphaComponent(alpha)
    }
    private static func limbColor(_ coat: CatCoatTheme) -> NSColor { bodyColor(coat) }
    private static func pawColor(_ coat: CatCoatTheme) -> NSColor {
        coat == .siamese ? siamesePoint : bodyColor(coat)
    }
    private static func earTailColor(_ coat: CatCoatTheme) -> NSColor {
        coat == .siamese ? siamesePoint : limbColor(coat)
    }
    private static func creaseColor(_ coat: CatCoatTheme) -> NSColor {
        lookColor(.outline) ?? legLineGray
    }
    /// Whether the cat may be waving now (the break reminder, or an AI agent waiting). The paw's height says how far.
    private static func mayWave(_ physics: CatPhysics) -> Bool { physics.wantsAttention }
    /// The outline and toe lines on the front of a paw, as on the sitting paw.
    private static func pawLineColor(_ coat: CatCoatTheme) -> NSColor {
        coat == .siamese ? siameseLine(0.62) : creaseColor(coat)
    }
    /// The pad on the back of a paw: brown, or a look's (the Shorthair's and Orange & white's are pink).
    private static func padColor(_ coat: CatCoatTheme) -> NSColor {
        lookColor(.pads) ?? rgb(0x8F6352)
    }
    private static func padEdgeColor(_ coat: CatCoatTheme) -> NSColor {
        if let pads = lookColor(.pads) { return blendColor(pads, .black, t: 0.3).withAlphaComponent(0.6) }
        return rgb(0x5E3E33, 0.6)
    }

    static let catBlack = NSColor(calibratedRed: 0.085, green: 0.085, blue: 0.095, alpha: 1.0)
    /// Classic black's leg lines.
    static let legLineGray = NSColor(calibratedRed: 154.0 / 255, green: 160.0 / 255, blue: 166.0 / 255, alpha: 1)
    static let whiskerColor = NSColor(calibratedRed: 0.88, green: 0.90, blue: 0.92, alpha: 0.72)

    // Siamese Seal-Point Palette (挖煤小暹罗: 暖燕麦奶白躯干 + 浓郁可可焦糖重点色)
    static let siameseCream   = NSColor(calibratedRed: 0.945, green: 0.905, blue: 0.835, alpha: 1.0) // #F1E7D5
    static let siameseLatte   = NSColor(calibratedRed: 0.865, green: 0.795, blue: 0.695, alpha: 1.0) // #DDCBB1
    static let siameseMocha   = NSColor(calibratedRed: 0.45,  green: 0.34,  blue: 0.27,  alpha: 1.0) // #735745
    static let siamesePoint   = NSColor(calibratedRed: 0.175, green: 0.128, blue: 0.105, alpha: 1.0) // #2D211B
    static let siameseOutline = NSColor(calibratedRed: 0.26,  green: 0.19,  blue: 0.155, alpha: 0.88)
    static let siameseWhisker = NSColor(calibratedRed: 0.36,  green: 0.27,  blue: 0.22,  alpha: 0.68)

    static let permissionPillRect = CGRect(x: 92, y: 294, width: 176, height: 22)

    /// The look the user's own cat wears (a friend's cat over Cat Link never wears it).
    static var activeLook: LookPaint?
    /// The look being drawn right now (set for the length of one `draw` call): the user's own, or the Shorthair's or
    /// Orange & white's built-in one.
    private static var drawingLook: LookPaint?
    /// Pictures made from the command line (`--look-preview`) use these instead of this Mac's settings.
    static var pictureThemes: (keyboard: KeyboardTheme, eye: EyeColorTheme)?

    /// Hit test in 360x320 logical canvas coordinates for smart click-through & petting.
    static func hitTest(point p: CGPoint, physics: CatPhysics, showPermissionPill: Bool) -> CatHitZone {
        if showPermissionPill && permissionPillRect.insetBy(dx: -4, dy: -4).contains(p) {
            return .permissionPill
        }

        let cx = CatPhysics.seatAnchor.x + physics.bodyShiftX.value
        let breath = sin(physics.time * 2.1) * 1.6
        let headCenter = CGPoint(x: cx + physics.bodyTilt.value * 42, y: 124 + physics.headOffsetY.value + breath)

        // Head hit ellipse (generous for cozy petting)
        let hdx = (p.x - headCenter.x) / 48.0
        let hdy = (p.y - headCenter.y) / 42.0
        if hdx * hdx + hdy * hdy <= 1.0 {
            return .head
        }

        // The tail's visible part (not while it's tucked away).
        if physics.tailTuck < 0.3 {
            let c = tailCurve(physics: physics)
            for i in 8...24 {   // t from 0.33 to 1: the part that sticks out from behind the body
                let point = bezierPoint(c, t: CGFloat(i) / 24)
                if hypot(p.x - point.x, p.y - point.y) <= 10 { return .tail }
            }
        }

        // Mini keyboard & mouse area (allows dragging by grabbing keyboard too).
        // Checked before the torso because the torso ellipse overlaps the keyboard's top edge.
        let kbRect = CGRect(x: 58, y: 232, width: 236, height: 64)
        if kbRect.contains(p) {
            return .keyboard
        }

        // Torso hit check
        let bdx = (p.x - cx) / 58.0
        let bdy = (p.y - 196.0) / 56.0
        if bdx * bdx + bdy * bdy <= 1.0 {
            return .body
        }

        return .none
    }

    /// Main 60fps draw routine in flipped 360x320 logical coordinate space.
    static func draw(in ctx: Canvas, physics: CatPhysics, showPermissionPill: Bool) {
        ctx.saveGState()
        ctx.setAllowsAntialiasing(true)
        ctx.setShouldAntialias(true)

        let settings = CatSettings.shared
        let ownCoat = physics.appearance?.coat ?? settings.coatTheme
        let look = (physics.appearance == nil ? activeLook : nil) ?? LookPaint.builtin(for: ownCoat)
        drawingLook = look
        defer { drawingLook = nil }
        let coat = look?.coat ?? ownCoat
        let keyboardTheme = physics.appearance?.keyboard ?? pictureThemes?.keyboard ?? settings.keyboardTheme
        var eyeTheme = physics.appearance?.eye ?? pictureThemes?.eye ?? settings.eyeTheme
        // The user's look sets its own eye color: one of the six is drawn as that eye color, any other as it is.
        drawingEyes = nil
        defer { drawingEyes = nil }
        if physics.appearance == nil, let eyes = look?.eyes {
            if let theme = EyeColorTheme.exact(eyes) { eyeTheme = theme } else { drawingEyes = eyes.nsColor }
        }
        let breath = sin(physics.time * 2.1) * 1.6
        let seatX = CatPhysics.seatAnchor.x + physics.bodyShiftX.value
        let seatY = CatPhysics.seatAnchor.y

        // 1. Mini White Mouse (left of keyboard)
        drawMouse(in: ctx, physics: physics, theme: keyboardTheme)

        // 2. Mini Angled 65% Mechanical Keyboard + Dynamic Keycap Glow
        drawKeyboard(in: ctx, physics: physics, theme: keyboardTheme, eyeTheme: eyeTheme, showLegends: settings.showKeyLegends)

        // 3. Cat Tail (behind body)
        drawTail(in: ctx, seatX: seatX, seatY: seatY, physics: physics, coat: coat)

        // 4. 3D-Projected Ears (behind crown silhouette so Siamese seal-point ears emerge cleanly from cream skull!)
        let headCenter = physics.headCenter
        drawEarsLayer(in: ctx, center: headCenter, physics: physics, coat: coat)
        // AirPods on the far side of a turned head show only where they stick out past the silhouette.
        if let pose = physics.earbudPose {
            drawEarbuds(in: ctx, physics: physics, pose: pose, behindHead: true)
        }

        // 5. Unified C1-Continuous Head + Neck + Pear Torso Silhouette + Siamese 2.5D Face Mask
        drawUnifiedSilhouette(
            in: ctx,
            seatX: seatX,
            seatY: seatY,
            headCenter: headCenter,
            breath: breath,
            physics: physics,
            coat: coat
        )

        // 6. Hind Foot (3rd simultaneous key easter egg!)
        if physics.hindFootActive.value > 0.03 {
            drawHindFoot(in: ctx, seatX: seatX, seatY: seatY, physics: physics, coat: coat)
        }

        // 6b. The ball of yarn beside the cat (under the batting paw)
        if let ball = physics.yarn {
            drawYarnBall(in: ctx, center: CGPoint(x: ball.x, y: ball.y), spin: ball.spin)
        }

        // 7. 2.5D Turning Head Features: Luminous Eyes & Whiskers
        drawHeadFeatures(in: ctx, center: headCenter, physics: physics, eyeTheme: eyeTheme, coat: coat)

        // 8. Front Arms / Paws (over torso & keyboard/mouse with crisp separation outlines / Siamese chocolate socks!)
        drawFrontPaws(in: ctx, seatX: seatX, seatY: seatY, breath: breath, physics: physics, coat: coat)

        // 8a. Grooming: the tongue, over the paw or the chest it licks
        if physics.groomPose.tongue > 0.02 {
            drawGroomTongue(in: ctx, from: physics.mouthCanvasPoint, to: physics.groomTongueTip,
                            bend: -physics.groomPose.side * physics.groomPose.stroke * 1.2)
        }

        // 8b. AirPods (in the ears, or held on top of the paws while putting them on / taking them off)
        if let pose = physics.earbudPose {
            drawEarbuds(in: ctx, physics: physics, pose: pose, behindHead: false)
        }

        // 8. Floating Mechanical Keycap Badges (keyboard + mouse clicks)
        if !physics.floatingKeycaps.isEmpty {
            drawFloatingKeycaps(in: ctx, physics: physics)
        }

        // 9. Subtle Petting Sparkles / Sleep Z
        drawSparkles(in: ctx, physics: physics, eyeTheme: eyeTheme)

        // 9a. Grumpy: a red 💢 by the head
        if physics.angerLevel > 0.02 {
            drawAngerMark(in: ctx, at: CGPoint(x: physics.headCenter.x + 41, y: physics.headCenter.y - 39),
                          size: 15 * (1 + 0.08 * sin(physics.time * 9)), alpha: physics.angerLevel)
        }

        // 9b. A mosquito visiting while you're away
        if let m = physics.mosquito {
            drawMosquito(in: ctx, mosquito: m, time: physics.time)
        }

        // 10. Optional non-intrusive Permission Pill if global monitoring not yet granted
        if showPermissionPill {
            drawPermissionPill(in: ctx)
        }

        ctx.restoreGState()
    }

    // MARK: - Mini White Mouse

    private static func drawMouse(in ctx: Canvas, physics: CatPhysics, theme: KeyboardTheme) {
        let center = CGPoint(
            x: CatPhysics.mouseBaseCenter.x + physics.mouseOffset.point.x,
            y: CatPhysics.mouseBaseCenter.y + physics.mouseOffset.point.y
        )
        let pressShift = max(physics.mousePressLeft.value, physics.mousePressRight.value) * 1.6

        ctx.saveGState()
        ctx.translateBy(x: center.x, y: center.y + pressShift)
        ctx.rotate(by: 0.22) // angled naturally for the cat's right paw (facing the cat!)

        // Soft underside shadow
        ctx.saveGState()
        ctx.setFillColor(NSColor(calibratedWhite: 0.0, alpha: 0.24).cgColor)
        ctx.fillEllipse(in: CGRect(x: -13.5, y: -13.5 + 4.0, width: 27, height: 31))
        ctx.restoreGState()

        let bodyRect = CGRect(x: -13.5, y: -16.5, width: 27, height: 33)
        let bodyColor: NSColor
        let borderColor: NSColor
        let wheelColor: NSColor
        switch theme {
        case .classicMilk:
            bodyColor = NSColor(calibratedRed: 0.955, green: 0.950, blue: 0.925, alpha: 1.0)
            borderColor = NSColor(calibratedRed: 0.14, green: 0.14, blue: 0.16, alpha: 1.0)
            wheelColor = NSColor(calibratedRed: 0.96, green: 0.69, blue: 0.16, alpha: 1.0)
        case .midnightHacker:
            bodyColor = NSColor(calibratedRed: 0.20, green: 0.21, blue: 0.24, alpha: 1.0)
            borderColor = NSColor(calibratedRed: 0.08, green: 0.08, blue: 0.10, alpha: 1.0)
            wheelColor = NSColor(calibratedRed: 0.78, green: 0.95, blue: 0.25, alpha: 1.0)
        case .retroCream:
            bodyColor = NSColor(calibratedRed: 0.89, green: 0.87, blue: 0.82, alpha: 1.0)
            borderColor = NSColor(calibratedRed: 0.20, green: 0.19, blue: 0.18, alpha: 1.0)
            wheelColor = NSColor(calibratedRed: 0.88, green: 0.42, blue: 0.24, alpha: 1.0)
        }

        // Mouse body (palm-rest dome toward cat at top, click buttons & scroll wheel away from cat at bottom!)
        ctx.setFillColor(bodyColor.cgColor)
        ctx.fillEllipse(in: bodyRect)

        // Subtle click flash highlight (cat-facing: left button = inner right side, right button = outer left side!)
        if physics.mousePressLeft.value > 0.05 {
            ctx.saveGState()
            ctx.addEllipse(in: bodyRect)
            ctx.clip()
            ctx.setFillColor(NSColor(calibratedRed: 0.79, green: 0.95, blue: 0.25, alpha: 0.38 * physics.mousePressLeft.value).cgColor)
            ctx.fill(CGRect(x: 0, y: 0, width: 14, height: 17))
            ctx.restoreGState()
        }
        if physics.mousePressRight.value > 0.05 {
            ctx.saveGState()
            ctx.addEllipse(in: bodyRect)
            ctx.clip()
            ctx.setFillColor(NSColor(calibratedRed: 0.79, green: 0.95, blue: 0.25, alpha: 0.38 * physics.mousePressRight.value).cgColor)
            ctx.fill(CGRect(x: -14, y: 0, width: 14, height: 17))
            ctx.restoreGState()
        }

        // Button split seam pointing forward (bottom, away from cat!)
        ctx.setStrokeColor(borderColor.withAlphaComponent(0.32).cgColor)
        ctx.setLineWidth(1.05)
        ctx.move(to: CGPoint(x: 0, y: 16))
        ctx.addLine(to: CGPoint(x: 0, y: 1.5))
        ctx.strokePath()

        // Signature amber scroll wheel on the front (bottom) half facing away from cat
        let wheelRect = CGRect(x: -1.9, y: 2.5, width: 3.8, height: 8.5)
        let wheelPath = CGPath(roundedRect: wheelRect, cornerWidth: 1.9, cornerHeight: 1.9, transform: nil)
        ctx.setFillColor(wheelColor.cgColor)
        ctx.addPath(wheelPath)
        ctx.fillPath()

        // Wheel grip stripes that roll as you scroll
        ctx.saveGState()
        ctx.addPath(wheelPath)
        ctx.clip()
        ctx.setStrokeColor(borderColor.withAlphaComponent(0.38).cgColor)
        ctx.setLineWidth(0.8)
        let spacing: CGFloat = 2.8
        let offset = physics.wheelPhase.truncatingRemainder(dividingBy: spacing)
        var y = wheelRect.minY - spacing + (offset < 0 ? offset + spacing : offset)
        while y < wheelRect.maxY + spacing {
            ctx.move(to: CGPoint(x: wheelRect.minX, y: y))
            ctx.addLine(to: CGPoint(x: wheelRect.maxX, y: y))
            y += spacing
        }
        ctx.strokePath()
        ctx.restoreGState()

        // Outer crisp outline
        ctx.setStrokeColor(borderColor.cgColor)
        ctx.setLineWidth(1.7)
        ctx.strokeEllipse(in: bodyRect)

        ctx.restoreGState()
    }

    // MARK: - Mini Angled 65% Mechanical Keyboard (facing the cat!)

    private static func drawKeyboard(
        in ctx: Canvas,
        physics: CatPhysics,
        theme: KeyboardTheme,
        eyeTheme: EyeColorTheme,
        showLegends: Bool
    ) {
        // The keyboard rarely changes, so a saved picture of it is pasted. With no key lit (most frames: awake and
        // asleep), that is all. While keys are lit, the keys near them are drawn as usual over a saved picture of
        // the keyboard's body, and small areas around them are pasted over the first picture, so the result is the
        // same as drawing everything.
        let keyGlow = physics.keyGlow
        guard let grid = PixelGrid(of: ctx), let saved = savedKeyboard(on: grid, theme: theme, showLegends: showLegends) else {
            drawKeyboardLive(in: ctx, keyGlow: keyGlow, theme: theme, eyeTheme: eyeTheme, showLegends: showLegends)
            return
        }
        var areas: [CGRect] = []   // device pixels
        for cap in KeyboardLayout.keycaps {
            if let glow = keyGlow[cap.key] { areas.append(deviceArea(of: cap, glow: glow, toDevice: grid.toDevice)) }
        }
        areas = disjoint(areas)
        if ctx.cgContext == nil {
            // The GPU: the saved keyboard (kept as a texture) without the lit areas, then the keys there drawn as usual,
            // straight onto the frame. No new picture per frame, so typing costs little.
            paste(saved.image, at: saved.deviceRect, in: ctx, toDevice: grid.toDevice) { device in
                if !areas.isEmpty {
                    device.addRect(saved.deviceRect)
                    for area in areas { device.addRect(area) }
                    device.clip(using: .evenOdd)
                }
            }
            if !areas.isEmpty {
                ctx.saveGState()
                ctx.concatenate(grid.toDevice.inverted())   // the areas are device pixels
                ctx.clip(to: areas)
                ctx.concatenate(grid.toDevice)
                drawKeyboardLive(in: ctx, keyGlow: keyGlow, theme: theme, eyeTheme: eyeTheme, showLegends: showLegends,
                                 onlyNear: areas, toDevice: grid.toDevice, halos: false, body: true)
                ctx.restoreGState()
            }
            if !keyGlow.isEmpty { drawKeyHalos(in: ctx, keyGlow: keyGlow, color: glowColor(eyeTheme)) }
            return
        }
        // The lit keys, drawn as usual on a picture exactly like the saved one (same pixels, same size): a clip, or a
        // picture's own border, changes how edges near it are smoothed. Keys that can't reach the areas are skipped.
        let litKeys = areas.isEmpty ? nil : litKeysPicture(over: saved) { picture in
            drawKeyboardLive(in: picture, keyGlow: keyGlow, theme: theme, eyeTheme: eyeTheme, showLegends: showLegends,
                             onlyNear: areas, toDevice: grid.toDevice, halos: false, body: false)
        }
        if !areas.isEmpty && litKeys == nil {
            drawKeyboardLive(in: ctx, keyGlow: keyGlow, theme: theme, eyeTheme: eyeTheme, showLegends: showLegends)
            return
        }
        paste(saved.image, at: saved.deviceRect, in: ctx, toDevice: grid.toDevice) { device in
            if !areas.isEmpty {
                device.addRect(saved.deviceRect)
                for area in areas { device.addRect(area) }
                device.clip(using: .evenOdd)
            }
        }
        if let litKeys {
            paste(litKeys, at: saved.deviceRect, in: ctx, toDevice: grid.toDevice) { $0.clip(to: areas) }
        }
        // Glow for every lit key, also the few that have no key on this small keyboard (fn, `, right Control).
        if !keyGlow.isEmpty { drawKeyHalos(in: ctx, keyGlow: keyGlow, color: glowColor(eyeTheme)) }
    }

    /// A key's corners, pressed down by `glow` (fully lit keys sink 1.9 points).
    private static func keyQuad(_ cap: VisualKeycap, glow: CGFloat) -> (tl: CGPoint, tr: CGPoint, br: CGPoint, bl: CGPoint) {
        let padU: CGFloat = 0.0028
        let padV: CGFloat = 0.014
        // 180° rotated to face the cat: su = 1 - u, sv = 1 - v
        let su0 = (1.0 - (cap.xUnits + cap.widthUnits)) + padU
        let su1 = (1.0 - cap.xUnits) - padU
        let sv0 = (1.0 - CGFloat(cap.row + 1) / 5.0) + padV
        let sv1 = (1.0 - CGFloat(cap.row) / 5.0) - padV
        let pressDy = glow * 1.9
        return (offsetY(KeyboardLayout.screenQuadPoint(su: su0, sv: sv0), pressDy),
                offsetY(KeyboardLayout.screenQuadPoint(su: su1, sv: sv0), pressDy),
                offsetY(KeyboardLayout.screenQuadPoint(su: su1, sv: sv1), pressDy),
                offsetY(KeyboardLayout.screenQuadPoint(su: su0, sv: sv1), pressDy))
    }

    /// The device pixels a key can touch, resting or pressed by `glow`: its corners, its border and smoothing.
    private static func deviceArea(of cap: VisualKeycap, glow: CGFloat, toDevice: CGAffineTransform) -> CGRect {
        let up = keyQuad(cap, glow: 0), down = keyQuad(cap, glow: glow)
        let xs = [up.tl.x, up.tr.x, up.br.x, up.bl.x, down.tl.x, down.tr.x, down.br.x, down.bl.x]
        let ys = [up.tl.y, up.tr.y, up.br.y, up.bl.y, down.tl.y, down.tr.y, down.br.y, down.bl.y]
        let points = CGRect(x: xs.min()!, y: ys.min()!, width: xs.max()! - xs.min()!, height: ys.max()! - ys.min()!)
        return points.insetBy(dx: -1.5, dy: -1.5).applying(toDevice).integral
    }

    /// The same pixels as `rects`, as rectangles that don't overlap (overlapping ones are joined).
    private static func disjoint(_ rects: [CGRect]) -> [CGRect] {
        var result: [CGRect] = []
        for var r in rects {
            var i = 0
            while i < result.count {
                if result[i].intersects(r) { r = r.union(result.remove(at: i)); i = 0 } else { i += 1 }
            }
            result.append(r)
        }
        return result
    }

    /// The keyboard and its shadow, in canvas points (lit keys' halos reach further, but they're never saved).
    private static let keyboardBounds: CGRect = {
        let tl = KeyboardLayout.screenQuadPoint(su: -0.016, sv: -0.04)
        let tr = KeyboardLayout.screenQuadPoint(su: 1.016, sv: -0.04)
        let bl = KeyboardLayout.screenQuadPoint(su: -0.016, sv: 1.04)
        let br = KeyboardLayout.screenQuadPoint(su: 1.016, sv: 1.04)
        let xs = [tl.x, tr.x, bl.x, br.x], ys = [tl.y, tr.y, bl.y, br.y]
        // The case's lower lip and the shadow under it reach 4.5 + 3 points below the deck; 2 more for smoothing.
        return CGRect(x: xs.min()! - 2, y: ys.min()! - 2, width: xs.max()! - xs.min()! + 4,
                      height: ys.max()! - ys.min()! + 4.5 + 3 + 4)
    }()

    /// How a context turns drawing into pixels: pictures made the same way paste back pixel for pixel.
    private struct PixelGrid: Equatable {
        let toDevice: CGAffineTransform
        let space: CGColorSpace
        let bitmapInfo: UInt32
        let bitsPerComponent: Int

        /// Nil when the drawing is rotated or skewed (then nothing is saved).
        init?(of ctx: Canvas) {
            toDevice = ctx.userSpaceToDeviceSpaceTransform
            guard toDevice.b == 0, toDevice.c == 0, toDevice.a != 0, toDevice.d != 0 else { return nil }
            // Drawn into a window or the GPU (no color space here), pictures are sRGB; into a bitmap, exactly its format.
            let cg = ctx.cgContext
            let isBitmap = cg?.colorSpace != nil && (cg?.bitmapInfo.rawValue ?? 0) != 0
            space = cg?.colorSpace ?? CGColorSpace(name: CGColorSpace.sRGB)!
            bitmapInfo = isBitmap ? cg!.bitmapInfo.rawValue
                                  : CGImageAlphaInfo.premultipliedFirst.rawValue | CGBitmapInfo.byteOrder32Little.rawValue
            bitsPerComponent = isBitmap ? cg!.bitsPerComponent : 8
        }
    }

    /// A saved picture of the resting keyboard: valid for one style, label setting and pixel grid.
    private final class SavedKeyboard {
        let theme: KeyboardTheme
        let showLegends: Bool
        let grid: PixelGrid
        let image: CGImage
        let deviceRect: CGRect
        /// The keyboard's body without its keys, the same size: lit keys are drawn over a copy of it.
        let body: CGImage
        /// Where lit keys are drawn, kept between frames (made when a key is first lit).
        var litCanvas: CGContext?

        init(theme: KeyboardTheme, showLegends: Bool, grid: PixelGrid, image: CGImage, deviceRect: CGRect, body: CGImage) {
            self.theme = theme
            self.showLegends = showLegends
            self.grid = grid
            self.image = image
            self.deviceRect = deviceRect
            self.body = body
        }
    }

    /// The newest first. Two cats (Cat Link) each use their own; a few more cover a style or size change.
    private static var savedKeyboards: [SavedKeyboard] = []

    /// The saved picture of the resting keyboard on `grid` (made first if needed); nil if it can't be made.
    private static func savedKeyboard(on grid: PixelGrid, theme: KeyboardTheme, showLegends: Bool) -> SavedKeyboard? {
        let saved: SavedKeyboard
        if let i = savedKeyboards.firstIndex(where: { $0.theme == theme && $0.showLegends == showLegends && $0.grid == grid }) {
            saved = savedKeyboards.remove(at: i)
        } else {
            let deviceRect = keyboardBounds.applying(grid.toDevice).integral
            guard let image = picture(on: grid, covering: deviceRect, draw: { picture in
                drawKeyboardLive(in: picture, keyGlow: [:], theme: theme, eyeTheme: .neonChartreuse, showLegends: showLegends)
            }), let body = picture(on: grid, covering: deviceRect, draw: { picture in
                drawKeyboardLive(in: picture, keyGlow: [:], theme: theme, eyeTheme: .neonChartreuse, showLegends: false,
                                 onlyNear: [], toDevice: grid.toDevice, halos: false)   // no area, so no key
            }) else { return nil }
            saved = SavedKeyboard(theme: theme, showLegends: showLegends, grid: grid, image: image, deviceRect: deviceRect, body: body)
        }
        savedKeyboards.insert(saved, at: 0)
        if savedKeyboards.count > 4 { savedKeyboards.removeLast() }
        return saved
    }

    /// Draws into a new picture of `deviceRect` (device pixels) on `grid`, the right way up, so every edge is
    /// smoothed exactly as when drawn straight into the destination.
    private static func picture(on grid: PixelGrid, covering deviceRect: CGRect, draw: (CGContext) -> Void) -> CGImage? {
        guard let picture = canvas(on: grid, covering: deviceRect) else { return nil }
        drawRightWayUp(in: picture, on: grid, covering: deviceRect, draw: draw)
        return picture.makeImage()
    }

    private static func canvas(on grid: PixelGrid, covering deviceRect: CGRect) -> CGContext? {
        guard !deviceRect.isEmpty, deviceRect.width * deviceRect.height <= 4096 * 4096 else { return nil }
        return CGContext(data: nil, width: Int(deviceRect.width), height: Int(deviceRect.height),
                         bitsPerComponent: grid.bitsPerComponent, bytesPerRow: 0, space: grid.space, bitmapInfo: grid.bitmapInfo)
    }

    private static func drawRightWayUp(in canvas: CGContext, on grid: PixelGrid, covering deviceRect: CGRect,
                                       draw: (CGContext) -> Void) {
        canvas.saveGState()
        let wanted = grid.toDevice.concatenating(CGAffineTransform(translationX: -deviceRect.minX, y: -deviceRect.minY))
        canvas.concatenate(wanted.concatenating(canvas.userSpaceToDeviceSpaceTransform.inverted()))
        canvas.setAllowsAntialiasing(true)
        canvas.setShouldAntialias(true)
        draw(canvas)
        canvas.restoreGState()
    }

    /// The keys near the lit ones, drawn over a fresh copy of the keyboard's body in `saved`'s lit-keys canvas:
    /// the same pixels as drawing the whole keyboard into a new picture, without drawing the body again.
    private static func litKeysPicture(over saved: SavedKeyboard, draw: (CGContext) -> Void) -> CGImage? {
        if saved.litCanvas == nil { saved.litCanvas = canvas(on: saved.grid, covering: saved.deviceRect) }
        guard let canvas = saved.litCanvas else { return nil }
        canvas.saveGState()
        canvas.setBlendMode(.copy)   // replaces every pixel, so nothing of the last frame is left
        canvas.interpolationQuality = .none
        canvas.draw(saved.body, in: CGRect(x: 0, y: 0, width: canvas.width, height: canvas.height))
        canvas.restoreGState()
        drawRightWayUp(in: canvas, on: saved.grid, covering: saved.deviceRect, draw: draw)
        return canvas.makeImage()
    }

    /// Pastes a picture pixel for pixel at `deviceRect`; `clip` may limit it (in device pixels).
    private static func paste(_ image: CGImage, at deviceRect: CGRect, in ctx: Canvas, toDevice: CGAffineTransform,
                              clip: (Canvas) -> Void) {
        ctx.saveGState()
        ctx.concatenate(toDevice.inverted())   // device pixels
        clip(ctx)
        // A picture's first row is its device row 0, but an image is drawn with its first row at the rectangle's
        // top (largest y), so flip it to keep each row where it was drawn.
        ctx.concatenate(CGAffineTransform(a: 1, b: 0, c: 0, d: -1, tx: 0, ty: deviceRect.minY + deviceRect.maxY))
        ctx.interpolationQuality = .none
        ctx.draw(image, in: deviceRect)
        ctx.restoreGState()
    }

    // MARK: - Text laid out once

    /// One line of text, laid out once and then drawn as often as needed. It draws exactly what
    /// `NSAttributedString.draw(at:)` draws into a flipped context (the same Core Text line, with the baseline at
    /// the font's ascender rounded to a whole point and subpixel glyph positions on), and `size` equals `size()`.
    final class TextLine {
        let size: CGSize
        private let line: CTLine
        private let baseline: CGFloat
        private let string: NSAttributedString
        /// Color emoji are small pictures, and `NSAttributedString.draw` places them slightly differently from
        /// `CTLineDraw` between whole pixels, so lines with them are still drawn the AppKit way.
        private let hasColorGlyphs: Bool

        private init(_ text: String, font: NSFont, color: NSColor) {
            string = NSAttributedString(string: text, attributes: [.font: font, .foregroundColor: color])
            size = string.size()
            line = CTLineCreateWithAttributedString(string)
            // AppKit puts the baseline at the given font's ascender, rounded, even where a fallback font with
            // other metrics draws the text (Korean, Thai, ...).
            baseline = font.ascender.rounded()
            hasColorGlyphs = (CTLineGetGlyphRuns(line) as? [CTRun] ?? []).contains { run in
                let attributes = CTRunGetAttributes(run) as NSDictionary
                guard let runFont = attributes[kCTFontAttributeName] else { return false }
                return CTFontGetSymbolicTraits(runFont as! CTFont).contains(.traitColorGlyphs)
            }
        }

        private struct Key: Hashable { let text: String; let font: NSFont; let color: NSColor }
        private static var cache: [Key: TextLine] = [:]

        /// The laid-out line for this text, font and color. Up to 1024 are kept; then the cache starts over.
        static func cached(_ text: String, font: NSFont, color: NSColor) -> TextLine {
            let key = Key(text: text, font: font, color: color)
            if let line = cache[key] { return line }
            if cache.count >= 1024 { cache.removeAll() }
            let line = TextLine(text, font: font, color: color)
            cache[key] = line
            return line
        }

        /// Draws the line with its top-left corner at `origin`, in a context whose y axis points down.
        func draw(at origin: CGPoint, in canvas: Canvas) {
            guard let ctx = canvas.cgContext else {
                canvas.drawPicture(of: self, size: size, at: origin) { self.draw(at: .zero, in: $0) }
                return
            }
            if hasColorGlyphs {
                NSGraphicsContext.saveGraphicsState()
                NSGraphicsContext.current = NSGraphicsContext(cgContext: ctx, flipped: true)
                string.draw(at: origin)
                NSGraphicsContext.restoreGraphicsState()
                return
            }
            ctx.saveGState()
            ctx.setShouldSubpixelPositionFonts(true)
            ctx.setShouldSubpixelQuantizeFonts(true)
            let textMatrix = ctx.textMatrix   // not part of the graphics state
            ctx.textMatrix = CGAffineTransform(scaleX: 1, y: -1)
            ctx.textPosition = CGPoint(x: origin.x, y: origin.y + baseline)
            CTLineDraw(line, ctx)
            ctx.textMatrix = textMatrix
            ctx.restoreGState()
        }
    }

    private static let legendFont = NSFont.systemFont(ofSize: 5.2, weight: .semibold)
    private static let longLegendFont = NSFont.systemFont(ofSize: 4.2, weight: .semibold)
    private static let darkLegendColor = NSColor(calibratedRed: 0.14, green: 0.14, blue: 0.16, alpha: 0.78)
    private static let lightLegendColor = NSColor(calibratedRed: 0.88, green: 0.90, blue: 0.92, alpha: 0.82)

    /// Key labels never change (they don't follow the input source or the language).
    private static func keyLegend(_ legend: String, darkText: Bool) -> TextLine {
        TextLine.cached(legend, font: legend.count <= 1 ? legendFont : longLegendFont,
                        color: darkText ? darkLegendColor : lightLegendColor)
    }

    /// Draws the whole keyboard, with `keyGlow` lighting (and pressing down) keys. With `onlyNear` (device pixels,
    /// clipped by the caller), keys that can't reach those areas are left out.
    private static func drawKeyboardLive(
        in ctx: Canvas,
        keyGlow: [PhysicalKey: CGFloat],
        theme: KeyboardTheme,
        eyeTheme: EyeColorTheme,
        showLegends: Bool,
        onlyNear areas: [CGRect]? = nil,
        toDevice: CGAffineTransform = .identity,
        halos: Bool = true,
        body: Bool = true
    ) {
        let tl = KeyboardLayout.screenQuadPoint(su: -0.012, sv: -0.04)
        let tr = KeyboardLayout.screenQuadPoint(su: 1.012, sv: -0.04)
        let bl = KeyboardLayout.screenQuadPoint(su: -0.016, sv: 1.04)
        let br = KeyboardLayout.screenQuadPoint(su: 1.016, sv: 1.04)

        let caseDepth: CGFloat = 4.5

        // Soft ambient drop shadow beneath keyboard (with `body` false, the body is already there: see drawKeyboard)
        if body {
            ctx.saveGState()
            let shadowPath = roundedQuadPath(
                tl: CGPoint(x: tl.x, y: tl.y + caseDepth + 2),
                tr: CGPoint(x: tr.x, y: tr.y + caseDepth + 2),
                br: CGPoint(x: br.x, y: br.y + caseDepth + 3),
                bl: CGPoint(x: bl.x, y: bl.y + caseDepth + 3),
                radius: 6
            )
            ctx.setFillColor(NSColor(calibratedWhite: 0, alpha: 0.22).cgColor)
            ctx.addPath(shadowPath)
            ctx.fillPath()
            ctx.restoreGState()
        }

        // Dark 3D chassis lower lip
        let baseColor: NSColor
        let deckColor: NSColor
        let keyColor: NSColor
        let keyBorderColor: NSColor
        let accentColor: NSColor

        switch theme {
        case .classicMilk:
            baseColor = NSColor(calibratedRed: 0.10, green: 0.10, blue: 0.12, alpha: 1.0)
            deckColor = NSColor(calibratedRed: 0.14, green: 0.14, blue: 0.16, alpha: 1.0)
            keyColor = NSColor(calibratedRed: 0.968, green: 0.964, blue: 0.942, alpha: 1.0)
            keyBorderColor = NSColor(calibratedRed: 0.78, green: 0.77, blue: 0.74, alpha: 0.75)
            accentColor = NSColor(calibratedRed: 0.97, green: 0.70, blue: 0.16, alpha: 1.0)
        case .midnightHacker:
            baseColor = NSColor(calibratedRed: 0.06, green: 0.06, blue: 0.08, alpha: 1.0)
            deckColor = NSColor(calibratedRed: 0.10, green: 0.11, blue: 0.13, alpha: 1.0)
            keyColor = NSColor(calibratedRed: 0.21, green: 0.22, blue: 0.25, alpha: 1.0)
            keyBorderColor = NSColor(calibratedRed: 0.11, green: 0.11, blue: 0.13, alpha: 0.95)
            accentColor = NSColor(calibratedRed: 0.77, green: 0.94, blue: 0.25, alpha: 1.0)
        case .retroCream:
            baseColor = NSColor(calibratedRed: 0.25, green: 0.24, blue: 0.22, alpha: 1.0)
            deckColor = NSColor(calibratedRed: 0.38, green: 0.36, blue: 0.33, alpha: 1.0)
            keyColor = NSColor(calibratedRed: 0.90, green: 0.88, blue: 0.82, alpha: 1.0)
            keyBorderColor = NSColor(calibratedRed: 0.68, green: 0.65, blue: 0.60, alpha: 0.85)
            accentColor = NSColor(calibratedRed: 0.88, green: 0.42, blue: 0.24, alpha: 1.0)
        }

        if body {
            let lowerChassis = roundedQuadPath(
                tl: CGPoint(x: tl.x, y: tl.y + caseDepth),
                tr: CGPoint(x: tr.x, y: tr.y + caseDepth),
                br: CGPoint(x: br.x, y: br.y + caseDepth),
                bl: CGPoint(x: bl.x, y: bl.y + caseDepth),
                radius: 5.5
            )
            ctx.setFillColor(baseColor.cgColor)
            ctx.addPath(lowerChassis)
            ctx.fillPath()

            let topChassis = roundedQuadPath(tl: tl, tr: tr, br: br, bl: bl, radius: 5.0)
            ctx.setFillColor(deckColor.cgColor)
            ctx.addPath(topChassis)
            ctx.fillPath()
        }

        // Individual keycaps — tight clean mechanical spacing matching the reference video
        let glowBaseColor = glowColor(eyeTheme)

        for cap in KeyboardLayout.keycaps {
            let glow = keyGlow[cap.key] ?? 0
            if let areas, !areas.contains(where: { $0.intersects(deviceArea(of: cap, glow: glow, toDevice: toDevice)) }) {
                continue
            }
            let (kTL, kTR, kBR, kBL) = keyQuad(cap, glow: glow)
            let pressDy = glow * 1.9

            let kPath = roundedQuadPath(tl: kTL, tr: kTR, br: kBR, bl: kBL, radius: 1.6)

            var fill = cap.isAmberAccent ? accentColor : keyColor
            if glow > 0.02 {
                fill = blendColor(fill, glowBaseColor, t: glow * 0.55)
            }

            ctx.setFillColor(fill.cgColor)
            ctx.addPath(kPath)
            ctx.fillPath()

            ctx.setStrokeColor(keyBorderColor.cgColor)
            ctx.setLineWidth(0.65)
            ctx.addPath(kPath)
            ctx.strokePath()

            if showLegends {
                let isSpace = cap.key == .space
                let legend = isSpace ? "space" : keycapLegend(cap.key)
                if !legend.isEmpty {
                    var cx = (kTL.x + kTR.x + kBR.x + kBL.x) * 0.25
                    var cy = (kTL.y + kTR.y + kBR.y + kBL.y) * 0.25
                    if isSpace {
                        // The spacebar sits right under the cat: its legs hide the middle, and an
                        // unlabeled visible end looked like an odd blank patch beside the cat.
                        // Label the end that stays visible instead.
                        let su0 = (1.0 - (cap.xUnits + cap.widthUnits)) + 0.0028
                        let su1 = (1.0 - cap.xUnits) - 0.0028
                        let sv0 = (1.0 - CGFloat(cap.row + 1) / 5.0) + 0.014
                        let sv1 = (1.0 - CGFloat(cap.row) / 5.0) - 0.014
                        let sp = KeyboardLayout.screenQuadPoint(su: su0 + (su1 - su0) * 0.82, sv: (sv0 + sv1) * 0.5)
                        cx = sp.x
                        cy = sp.y + pressDy
                    }
                    let text = keyLegend(legend, darkText: cap.isAmberAccent || theme != .midnightHacker)
                    ctx.saveGState()
                    ctx.translateBy(x: cx, y: cy)
                    // Keyboard faces the cat (180°), so legends read upright from the cat's seat.
                    ctx.rotate(by: .pi + 0.052)
                    text.draw(at: CGPoint(x: -text.size.width * 0.5, y: -text.size.height * 0.5), in: ctx)
                    ctx.restoreGState()
                }
            }
        }

        if halos { drawKeyHalos(in: ctx, keyGlow: keyGlow, color: glowBaseColor) }
    }

    /// Signature soft chartreuse backlit glow halos on active keys!
    private static func drawKeyHalos(in ctx: Canvas, keyGlow: [PhysicalKey: CGFloat], color glowBaseColor: NSColor) {
        for (key, glow) in keyGlow where glow > 0.05 {
            let center = KeyboardLayout.canvasPoint(for: key)
            drawRadialGlow(
                in: ctx,
                center: center,
                radius: 17.0 + glow * 6.0,
                color: glowBaseColor.withAlphaComponent(0.36 * glow)
            )
        }
    }

    // MARK: - Tail

    typealias Curve = (root: CGPoint, c1: CGPoint, c2: CGPoint, tip: CGPoint)

    /// The tail's curve: a low sweep out to the right, then a playful upward curl at the tip.
    static func tailCurve(physics: CatPhysics) -> Curve {
        let seatX = CatPhysics.seatAnchor.x + physics.bodyShiftX.value
        let seatY = CatPhysics.seatAnchor.y
        let p = physics.tailPhase
        let hunt = max(0, min(1, physics.huntIntensity.value))
        let wag1 = sin(p) * (8.0 + hunt * 5.5)
        let wag2 = cos(p * 1.3) * (6.0 + hunt * 4.5)
        // Its tail touched: lashing. The movement starts at the base and runs out to the tip (each part a
        // little later and wider), so the tail bends a little instead of swinging stiffly. The same motion for
        // both warnings: about half as hard at first, faster and wider for the last warning.
        let lash = physics.tailLash
        let lash1 = sin(p) * lash * 3.0
        let lash2 = sin(p - 0.6) * lash * 7.0, lash2x = cos(p - 0.6) * lash * 2.5
        let lash3 = sin(p - 1.2) * lash * 10.0, lash3x = cos(p - 1.2) * lash * 4.0
        // Tail drops lower & swishes tautly when stalking/hunting!
        let huntDrop = hunt * 14.0
        let lift = physics.playLevel * 18   // playing with the yarn: the tail goes up, out of the paw's way
        return (CGPoint(x: seatX + 34, y: seatY - 6),
                CGPoint(x: seatX + 64, y: seatY + 2 + wag1 * 0.35 + huntDrop * 0.4 - lift + lash1),
                CGPoint(x: seatX + 66 + wag2 * 0.4 + lash2x, y: seatY - 26 + wag1 * 0.7 + huntDrop - lift + lash2),
                CGPoint(x: seatX + 91 + wag2 * 0.5 + lash3x, y: seatY - 30 + wag1 * 0.85 + huntDrop - lift * 0.8 + lash3))
    }

    static func bezierPoint(_ c: Curve, t: CGFloat) -> CGPoint {
        let u = 1 - t
        return CGPoint(x: u*u*u*c.root.x + 3*u*u*t*c.c1.x + 3*u*t*t*c.c2.x + t*t*t*c.tip.x,
                       y: u*u*u*c.root.y + 3*u*u*t*c.c1.y + 3*u*t*t*c.c2.y + t*t*t*c.tip.y)
    }

    /// The part of a curve from its start to `t` (de Casteljau), for the tail tucking away.
    static func bezierPrefix(_ c: Curve, t: CGFloat) -> Curve {
        func lerp(_ a: CGPoint, _ b: CGPoint) -> CGPoint { CGPoint(x: a.x + (b.x - a.x) * t, y: a.y + (b.y - a.y) * t) }
        let p01 = lerp(c.root, c.c1), p12 = lerp(c.c1, c.c2), p23 = lerp(c.c2, c.tip)
        let p012 = lerp(p01, p12), p123 = lerp(p12, p23)
        return (c.root, p01, p012, lerp(p012, p123))
    }

    private static func drawTail(in ctx: Canvas, seatX: CGFloat, seatY: CGFloat, physics: CatPhysics, coat: CatCoatTheme) {
        // Grumpy: the tail slides back behind the body (out of sight at tuck 1).
        let shown = 1 - physics.tailTuck * 0.97
        guard shown > 0.05 else { return }
        let full = tailCurve(physics: physics)
        let (root, c1, c2, tip) = shown < 1 ? bezierPrefix(full, t: shown) : full

        ctx.saveGState()
        // A look's outline: under the tail, a little wider (cheaper), unless the tail is see-through and would show it;
        // then round its edge, after it. Either way the body, drawn later, covers its root.
        let edge = lookColor(.bodyOutline), edgeUnder = earTailColor(coat).alphaComponent >= 1
        if let edge, edgeUnder {
            ctx.setStrokeColor(edge.cgColor); ctx.setLineWidth(11 + 2 * edgeWidth)
            ctx.setLineCap(.round); ctx.setLineJoin(.round)
            ctx.move(to: root); ctx.addCurve(to: tip, control1: c1, control2: c2); ctx.strokePath()
        }
        let tailColor = earTailColor(coat)
        ctx.setStrokeColor(tailColor.cgColor)
        ctx.setLineWidth(11.0)
        ctx.setLineCap(.round)
        ctx.setLineJoin(.round)
        ctx.move(to: root)
        ctx.addCurve(to: tip, control1: c1, control2: c2)
        let tailLine = ctx.path
        ctx.strokePath()
        // A look's tail paint sits on the whole tail, so it slides out of sight as the tail tucks away.
        if let look = drawingLook, look.has(.tail), let line = tailLine {
            ctx.saveGState()
            if look.needsClip[.tail] == true || shown < 1 {
                ctx.addPath(line.copy(strokingWithWidth: 11, lineCap: .round, lineJoin: .round, miterLimit: 10))
                ctx.clip()
            }
            var upper: [CGPoint] = [], lower: [CGPoint] = []
            for i in 0...16 {
                let t = CGFloat(i) / 16, p = bezierPoint(full, t: t), d = bezierTangent(full, t: t)
                let len = max(0.001, hypot(d.x, d.y)), nx = -d.y / len * 5.5, ny = d.x / len * 5.5
                upper.append(CGPoint(x: p.x - nx, y: p.y - ny))
                lower.append(CGPoint(x: p.x + nx, y: p.y + ny))
            }
            look.drawBending(.tail, in: ctx, grid: LimbGrid(inner: upper, outer: lower, tipLength: 5.5))
            ctx.restoreGState()
        }
        if let edge, !edgeUnder, let line = tailLine {
            strokeEdge(edge, line.copy(strokingWithWidth: 11, lineCap: .round, lineJoin: .round, miterLimit: 10), in: ctx)
        }
        ctx.restoreGState()
    }

    static func bezierTangent(_ c: Curve, t: CGFloat) -> CGPoint {
        let u = 1 - t
        return CGPoint(x: 3*u*u*(c.c1.x-c.root.x) + 6*u*t*(c.c2.x-c.c1.x) + 3*t*t*(c.tip.x-c.c2.x),
                       y: 3*u*u*(c.c1.y-c.root.y) + 6*u*t*(c.c2.y-c.c1.y) + 3*t*t*(c.tip.y-c.c2.y))
    }

    // MARK: - Unified C1-Continuous Cat Silhouette (Crown -> Cheeks -> Plush Neck -> Pear Hips)

    private static func drawUnifiedSilhouette(
        in ctx: Canvas,
        seatX: CGFloat,
        seatY: CGFloat,
        headCenter: CGPoint,
        breath: CGFloat,
        physics: CatPhysics,
        coat: CatCoatTheme
    ) {
        let yaw = physics.headYaw.value
        let pitch = physics.headPitch.value
        let hTilt = physics.headTilt.value
        let bTilt = physics.bodyTilt.value

        let cH = cos(hTilt), sH = sin(hTilt)
        func H(_ lx: CGFloat, _ ly: CGFloat) -> CGPoint {
            CGPoint(
                x: headCenter.x + lx * cH - ly * sH,
                y: headCenter.y + lx * sH + ly * cH
            )
        }

        let cB = cos(bTilt), sB = sin(bTilt)
        let sy = physics.bodySquash.value
        let sx = 1.0 + (1.0 - sy) * 0.55
        func B(_ lx: CGFloat, _ ly: CGFloat) -> CGPoint {
            let rx = lx * sx
            let ry = ly * sy
            return CGPoint(
                x: seatX + rx * cB - ry * sB,
                y: seatY + rx * sB + ry * cB
            )
        }

        let cheekShift = yaw * 3.0
        let crownDrop = pitch * 2.0
        let leftCheekX: CGFloat = -42.5 + cheekShift * 0.4
        let rightCheekX: CGFloat = 42.5 + cheekShift * 0.4

        // ONE single tangent-continuous closed cubic Bezier path — mathematically impossible to form any ledge or protrusion!
        let crown  = H(cheekShift * 0.2, -30 + crownDrop)
        let rCheek = H(rightCheekX, 5)
        let rHip   = B(49.0, -14)
        let rBot   = B(24.0, 12)
        let lBot   = B(-24.0, 12)
        let lHip   = B(-49.0, -14)
        let lCheek = H(leftCheekX, 5)

        let path = CGMutablePath()
        path.move(to: crown)
        path.addCurve(to: rCheek, control1: H(26 + cheekShift * 0.3, -30 + crownDrop), control2: H(rightCheekX + 1.5, -14))
        path.addCurve(to: rHip,   control1: H(rightCheekX - 2.5, 24), control2: B(51.5, -48 + breath * 0.5))
        path.addCurve(to: rBot,   control1: B(47.0, 5), control2: B(36.0, 12))
        path.addLine(to: lBot)
        path.addCurve(to: lHip,   control1: B(-36.0, 12), control2: B(-47.0, 5))
        path.addCurve(to: lCheek, control1: B(-51.5, -48 + breath * 0.5), control2: H(leftCheekX + 2.5, 24))
        path.addCurve(to: crown,  control1: H(leftCheekX - 1.5, -14), control2: H(-26 + cheekShift * 0.3, -30 + crownDrop))
        path.closeSubpath()

        // A look's outline round the tucked paws, drawn first (twice as wide): the body and the paws, drawn over it, leave
        // only the part outside them. If either is see-through it would show, so then it goes round them after, outside the body.
        let pawEdge = lookColor(.bodyOutline)
        let pawsUnder = pawColor(coat).alphaComponent >= 1 && (coat == .siamese ? siameseBody() : bodyColor(coat)).alphaComponent >= 1
        if let edge = pawEdge, pawsUnder {
            ctx.saveGState()
            ctx.translateBy(x: seatX, y: seatY); ctx.rotate(by: bTilt); ctx.scaleBy(x: sx, y: sy)
            ctx.setStrokeColor(edge.cgColor); ctx.setLineWidth(2 * edgeWidth)
            for x: CGFloat in physics.hindFootActive.value < 0.35 ? [-35, 18] : [-35] {
                ctx.addEllipse(in: CGRect(x: x, y: 3, width: 17, height: 11)); ctx.strokePath()
            }
            ctx.restoreGState()
        }
        // A look's head and belly paint goes inside the silhouette.
        let bodyLook = drawingLook.flatMap { $0.has(.head) || $0.has(.belly) ? $0 : nil }
        ctx.saveGState()
        if coat != .siamese {
            ctx.setFillColor(bodyColor(coat).cgColor)
            ctx.addPath(path)
            ctx.fillPath()
            if let bodyLook {
                ctx.saveGState(); ctx.addPath(path); ctx.clip()
                drawLookBody(bodyLook, in: ctx, seatX: seatX, seatY: seatY, head: headCenter, physics: physics)
                ctx.restoreGState()
            }
        } else {
            // Siamese warm oat-milk cream gradient + soft toasted back shading + 2.5D rotating seal-point face mask!
            ctx.addPath(path)
            ctx.clip()

            let cs = CGColorSpaceCreateDeviceRGB()
            let latte = lookColor(.fur).map { blendColor($0, siameseMocha, t: 0.2) } ?? siameseLatte
            let bodyColors = [siameseBody().cgColor, latte.cgColor] as CFArray
            if let grad = CGGradient(colorsSpace: cs, colors: bodyColors, locations: [0.15, 1.0]) {
                ctx.drawLinearGradient(
                    grad,
                    start: CGPoint(x: seatX, y: headCenter.y - 34),
                    end: CGPoint(x: seatX, y: seatY + 18),
                    options: [.drawsBeforeStartLocation, .drawsAfterEndLocation]
                )
            }

            // Soft toasted ear-base blend at top crown so espresso ears melt organically into cream head
            let yawRad = yaw * 0.50
            let pitchRad = pitch * 0.36
            ctx.saveGState()
            ctx.addPath(LookPaint.headCover(center: headCenter, yaw: yawRad, pitch: pitchRad, tilt: hTilt))   // ends where the head ends
            ctx.clip()
            ctx.translateBy(x: headCenter.x, y: headCenter.y)
            ctx.rotate(by: hTilt)

            // 2.5D Rotating Seal-Point "挖煤" Face Mask (moves naturally across cheeks as head turns!)
            let maskCenter = projectHead3D(x: 0, y: 2.5, z: 27.0, yawRad: yawRad, pitchRad: pitchRad).pt
            let maskScaleX = max(0.76, cos(yawRad * 0.7))
            let maskScaleY = max(0.82, cos(pitchRad * 0.7))
            ctx.saveGState()
            ctx.translateBy(x: maskCenter.x, y: maskCenter.y)
            ctx.scaleBy(x: maskScaleX * 1.18, y: maskScaleY * 0.88)
            let maskColors = [
                siamesePoint.cgColor,
                siamesePoint.withAlphaComponent(0.96).cgColor,
                siameseMocha.withAlphaComponent(0.70).cgColor,
                siameseMocha.withAlphaComponent(0.0).cgColor
            ] as CFArray
            if let maskGrad = CGGradient(colorsSpace: cs, colors: maskColors, locations: [0.0, 0.44, 0.74, 1.0]) {
                ctx.drawRadialGradient(
                    maskGrad,
                    startCenter: .zero, startRadius: 2,
                    endCenter: .zero, endRadius: 31,
                    options: []
                )
                // The gradient starts 2 out: its middle in its first color, so the cream doesn't show through as a dot (as
                // on Windows and the website, whose gradients fill it). Out to 3, past the two soft edges (the gradient is
                // still its first color there), so no lighter ring is left.
                ctx.setFillColor(siamesePoint.cgColor)
                ctx.fillEllipse(in: CGRect(x: -3, y: -3, width: 6, height: 6))
            }
            ctx.restoreGState()
            ctx.restoreGState()
            if let bodyLook { drawLookBody(bodyLook, in: ctx, seatX: seatX, seatY: seatY, head: headCenter, physics: physics) }
        }
        ctx.restoreGState()

        // The line round the head and body: a look's outline, or the Siamese's own warm-cocoa line, so the cream body
        // pops on light and dark wallpapers.
        if let edge = lookColor(.bodyOutline) ?? (coat == .siamese ? siameseLine() : nil) { strokeEdge(edge, path, in: ctx) }

        // Tucked hind paws peeking softly along bottom edge
        ctx.saveGState()
        ctx.translateBy(x: seatX, y: seatY)
        ctx.rotate(by: bTilt)
        ctx.scaleBy(x: sx, y: sy)
        let paws = LookPaint.tuckedPaws, rightPawTucked = physics.hindFootActive.value < 0.35
        ctx.setFillColor(pawColor(coat).cgColor)
        ctx.fillEllipse(in: CGRect(x: -35, y: 3, width: 17, height: 11))
        if rightPawTucked { ctx.fillEllipse(in: CGRect(x: 18, y: 3, width: 17, height: 11)) }
        // A look's belly paint goes on over the toes too (this space is the belly's own).
        if let look = drawingLook, look.hasPawPaint {
            ctx.saveGState()
            ctx.addEllipse(in: paws.left)
            if rightPawTucked { ctx.addEllipse(in: paws.right) }
            ctx.clip()
            look.drawPawPaint(in: ctx)
            ctx.restoreGState()
        }

        // Subtle bottom rim highlights on tucked haunches
        let rimColor = (coat == .siamese) ? siameseBody().withAlphaComponent(0.55) : creaseColor(coat).withAlphaComponent(0.58)
        ctx.setStrokeColor(rimColor.cgColor)
        ctx.setLineWidth(1.3)
        ctx.setLineCap(.round)
        ctx.addArc(center: CGPoint(x: -26.5, y: 8.5), radius: 7.5, startAngle: 0.25, endAngle: .pi - 0.25, clockwise: false)
        ctx.strokePath()
        if physics.hindFootActive.value < 0.35 {
            ctx.addArc(center: CGPoint(x: 26.5, y: 8.5), radius: 7.5, startAngle: 0.25, endAngle: .pi - 0.25, clockwise: false)
            ctx.strokePath()
        }
        // Two toe lines in each tucked paw's curve, placed like the front paws' (in the curve's color).
        ctx.setLineWidth(1.2)
        for x: CGFloat in physics.hindFootActive.value < 0.35 ? [-26.5, 26.5] : [-26.5] {
            for k: CGFloat in [-1, 1] {
                ctx.move(to: CGPoint(x: x + k * 2.55, y: 11.65)); ctx.addLine(to: CGPoint(x: x + k * 2.55, y: 14.5))
            }
        }
        ctx.strokePath()
        ctx.restoreGState()
        if let edge = pawEdge, !pawsUnder {
            ctx.saveGState()
            ctx.addRect(CGRect(x: -1000, y: -1000, width: 3000, height: 3000)); ctx.addPath(path); ctx.clip(using: .evenOdd)
            ctx.translateBy(x: seatX, y: seatY); ctx.rotate(by: bTilt); ctx.scaleBy(x: sx, y: sy)
            for x: CGFloat in rightPawTucked ? [-35, 18] : [-35] {
                strokeEdge(edge, CGPath(ellipseIn: CGRect(x: x, y: 3, width: 17, height: 11), transform: nil), in: ctx)
            }
            ctx.restoreGState()
        }
    }

    /// The chest turns a little with the head. When the head turns, the outline beside the neck moves with it (the head's
    /// center 7.5 points all the way round, its cheeks 1.2 more), so the body's colors there move along by the same amount:
    /// all of it at the cheeks, none at the hips, the way the cat looks. A look's belly paint does.
    static let chestTurnDistance: CGFloat = 8.7
    /// The outline from cheek to hip at rest (body-local heights): cheek, its two control points, hip.
    private static let neckY: [CGFloat] = [-95, -76, -48, -14]
    /// How much of the cheeks' sideways move a body point at height y (body-local, at rest) makes: the cheek-to-hip curve's
    /// first two points move with the head and its last two with the body, so at its parameter t it moves 1 − 3t² + 2t³.
    static func chestTurn(_ y: CGFloat) -> CGFloat {
        if y <= neckY[0] { return 1 }
        if y >= neckY[3] { return 0 }
        var lo: CGFloat = 0, hi: CGFloat = 1
        for _ in 0..<18 {
            let t = (lo + hi) / 2, u = 1 - t
            let yt = u * u * u * neckY[0] + 3 * u * u * t * neckY[1] + 3 * u * t * t * neckY[2] + t * t * t * neckY[3]
            if yt < y { lo = t } else { hi = t }
        }
        let t = (lo + hi) / 2
        return 1 - 3 * t * t + 2 * t * t * t
    }
    /// A look's belly and head paint (the caller has clipped to the silhouette). The belly moves with the body, its chest
    /// turns a little with the head (chestTurn), and it goes round the head; the head paint lies on the head ball (HeadBall), which turns with the head like the eyes,
    /// and tilts with it.
    private static func drawLookBody(_ look: LookPaint, in ctx: Canvas, seatX: CGFloat, seatY: CGFloat,
                                     head: CGPoint, physics: CatPhysics) {
        let yaw = physics.headYaw.value * 0.50, pitch = physics.headPitch.value * 0.36, tilt = physics.headTilt.value
        // Where head paint shows, built once this frame: belly paint goes round it, and a whole-head fill is cut to it.
        var cover: CGPath?
        if look.has(.belly) {
            let sy = physics.bodySquash.value, sx = 1 + (1 - sy) * 0.55
            let c = cos(physics.bodyTilt.value), s = sin(physics.bodyTilt.value)
            // The head covers the body: belly paint goes round the head ball, not over it.
            let headCover = LookPaint.headCover(center: head, yaw: yaw, pitch: pitch, tilt: tilt)
            cover = headCover
            ctx.saveGState()
            ctx.addRect(CGRect(x: -1000, y: -1000, width: 3000, height: 3000))
            ctx.addPath(headCover)
            ctx.clip(using: .evenOdd)
            let m = CGAffineTransform(a: sx * c, b: sx * s, c: -sy * s, d: sy * c, tx: seatX, ty: seatY)
            let shift = physics.headYaw.value * chestTurnDistance
            if shift == 0 { look.drawRigid(.belly, in: ctx, transform: m) }
            else { look.drawShifted(.belly, in: ctx, transform: m, shift: shift, weight: chestTurn) }
            ctx.restoreGState()
        }
        if look.has(.head) {
            look.drawHead(in: ctx, center: head, yaw: yaw, pitch: pitch, tilt: tilt, cover: cover)
        }
    }

    /// A clip for paint on a leg: the leg and its paw together. The paw ellipse is added turning the same way as the
    /// leg's outline, so the two add up instead of cancelling where they overlap.
    private static func clipToLimb(_ ctx: Canvas, outline: CGPath, paw: CGRect) {
        var area: CGFloat = 0, first: CGPoint?, last: CGPoint?
        outline.applyWithBlock { element in
            let e = element.pointee
            let n: Int
            switch e.type {
            case .moveToPoint, .addLineToPoint: n = 1
            case .addQuadCurveToPoint: n = 2
            case .addCurveToPoint: n = 3
            default: n = 0
            }
            guard n > 0 else { return }
            let p = e.points[n - 1]
            if e.type == .moveToPoint { first = p } else if let l = last { area += l.x * p.y - p.x * l.y }
            last = p
        }
        if let f = first, let l = last { area += l.x * f.y - f.x * l.y }
        let clip = CGMutablePath()
        clip.addPath(outline)
        let rx = paw.width / 2, ry = paw.height / 2
        for i in 0..<32 {
            let a = CGFloat(i) / 32 * 2 * .pi * (area >= 0 ? 1 : -1)
            let p = CGPoint(x: paw.midX + cos(a) * rx, y: paw.midY + sin(a) * ry)
            if i == 0 { clip.move(to: p) } else { clip.addLine(to: p) }
        }
        clip.closeSubpath()
        ctx.addPath(clip)
        ctx.clip()
    }

    // MARK: - 3rd Key Hind Foot Easter Egg

    private static func drawHindFoot(in ctx: Canvas, seatX: CGFloat, seatY: CGFloat, physics: CatPhysics, coat: CatCoatTheme) {
        let hip = CGPoint(x: seatX + 26, y: seatY + 2)
        let target = physics.hindFoot.point
        let mid = CGPoint(
            x: (hip.x + target.x) * 0.5 + 10,
            y: (hip.y + target.y) * 0.5 - 8
        )

        drawLimb(
            in: ctx,
            start: hip,
            control: mid,
            end: target,
            startWidth: 15.0,
            endWidth: 12.0,
            outlineOnLeftSide: true,
            outlineAlpha: 0.85 * physics.hindFootActive.value,
            coat: coat,
            look: (front: .rightHindFront, back: .rightHindBack, innerIsLeftEdge: true)
        )
    }

    // MARK: - 2.5D Spherical Head Projection Helper

    /// Projects a 3D point on the cat's head ellipsoid rotated by (yawRad, pitchRad)
    /// into 2D head-local coordinates — creating true Live2D-style 2.5D head turning!
    static func projectHead3D(
        x: CGFloat, y: CGFloat, z: CGFloat,
        yawRad: CGFloat, pitchRad: CGFloat
    ) -> (pt: CGPoint, z: CGFloat) {
        // 1. Yaw around Y axis (positive yaw = turning right toward viewer's right)
        let cy = cos(yawRad)
        let sy = sin(yawRad)
        let x1 = x * cy + z * sy
        let z1 = -x * sy + z * cy

        // 2. Pitch around X axis (positive pitch = nodding down)
        let cp = cos(pitchRad)
        let sp = sin(pitchRad)
        let y2 = y * cp + z1 * sp
        let z2 = -y * sp + z1 * cp

        return (CGPoint(x: x1, y: y2), z2)
    }

    // MARK: - 2.5D Ears Layer (drawn behind unified silhouette so Siamese seal-point ears emerge organically!)

    private static func drawEarsLayer(
        in ctx: Canvas,
        center: CGPoint,
        physics: CatPhysics,
        coat: CatCoatTheme
    ) {
        ctx.saveGState()
        ctx.translateBy(x: center.x, y: center.y)
        ctx.rotate(by: physics.headTilt.value)

        let yawRad = physics.headYaw.value * 0.50
        let pitchRad = physics.headPitch.value * 0.36
        let fold = physics.earFold.value
        let twitch = physics.earTwitch.value * 0.045

        for isLeft in [true, false] {
            let press = physics.groomEarPress(isLeft: isLeft)   // the paw washing over this ear
            drawEar3D(in: ctx, isLeft: isLeft, yawRad: yawRad, pitchRad: pitchRad, fold: fold + press * 0.8,
                      twitch: isLeft ? twitch : -twitch, flat: max(0, min(1, max(physics.angerLevel, press * 0.4))), coat: coat)
        }

        ctx.restoreGState()
    }

    // MARK: - 2.5D Head Features (Luminous Eyes & Whiskers)

    private static func drawHeadFeatures(
        in ctx: Canvas,
        center: CGPoint,
        physics: CatPhysics,
        eyeTheme: EyeColorTheme,
        coat: CatCoatTheme
    ) {
        ctx.saveGState()
        ctx.translateBy(x: center.x, y: center.y)
        ctx.rotate(by: physics.headTilt.value)

        let yaw = physics.headYaw.value      // -1 (left) .. +1 (right)
        let pitch = physics.headPitch.value  // -1 (up)   .. +1 (down)
        let yawRad = yaw * 0.50              // ~±28.5° authentic head turn
        let pitchRad = pitch * 0.36          // ~±20.5° authentic head nod

        // 1. 3D-Projected Eyes with authentic spherical foreshortening & parallax!
        drawEye3D(in: ctx, isLeft: true, yawRad: yawRad, pitchRad: pitchRad, physics: physics, eyeTheme: eyeTheme, coat: coat)
        drawEye3D(in: ctx, isLeft: false, yawRad: yawRad, pitchRad: pitchRad, physics: physics, eyeTheme: eyeTheme, coat: coat)

        // 1b. A big yawn when it wakes up from a long nap
        if physics.yawnLevel > 0.02 {
            drawYawnMouth(in: ctx, yawRad: yawRad, pitchRad: pitchRad, open: physics.yawnLevel)
        }

        // 1c. A look's nose and mouth (drawn only when the look gives them a color)
        if lookColor(.nose) != nil || lookColor(.mouth) != nil {
            drawLookNoseAndMouth(in: ctx, yawRad: yawRad, pitchRad: pitchRad, yawning: physics.yawnLevel > 0.15,
                                 anger: physics.angerLevel)
        }

        // 2. 3D-Projected Whiskers (outer-side whiskers poke out past silhouette when turning!)
        drawWhiskers3D(in: ctx, yawRad: yawRad, pitchRad: pitchRad, physics: physics, coat: coat)

        ctx.restoreGState()
    }

    /// A small nose on the face below the eyes, and an "ω" mouth under it (hidden while yawning; it fades out as the
    /// cat gets grumpy, `anger` 0–1). Head-local.
    private static func drawLookNoseAndMouth(in ctx: Canvas, yawRad: CGFloat, pitchRad: CGFloat, yawning: Bool, anger: CGFloat) {
        func at(_ x: CGFloat, _ y: CGFloat, _ z: CGFloat) -> CGPoint { projectHead3D(x: x, y: y, z: z, yawRad: yawRad, pitchRad: pitchRad).pt }
        ctx.saveGState()
        if let nose = lookColor(.nose) {
            let n = at(0, 8.2, 29)
            let path = CGMutablePath()
            path.move(to: CGPoint(x: n.x - 2.6, y: n.y - 1.2))
            path.addQuadCurve(to: CGPoint(x: n.x + 2.6, y: n.y - 1.2), control: CGPoint(x: n.x, y: n.y - 1.8))
            path.addQuadCurve(to: CGPoint(x: n.x, y: n.y + 1.7), control: CGPoint(x: n.x + 2.0, y: n.y + 0.7))
            path.addQuadCurve(to: CGPoint(x: n.x - 2.6, y: n.y - 1.2), control: CGPoint(x: n.x - 2.0, y: n.y + 0.7))
            path.closeSubpath()
            ctx.setFillColor(nose.cgColor)
            ctx.addPath(path)
            ctx.fillPath()
        }
        let shown = 1 - max(0, min(1, anger))
        if let mouth = lookColor(.mouth), !yawning, shown > 0.01 {
            let l = at(-4.4, 12.4, 28.4), m = at(0, 11.2, 28.8), r = at(4.4, 12.4, 28.4)
            ctx.setStrokeColor(mouth.withAlphaComponent(mouth.alphaComponent * shown).cgColor)
            ctx.setLineWidth(1.1)
            ctx.setLineCap(.round)
            ctx.move(to: l)
            ctx.addQuadCurve(to: m, control: CGPoint(x: (l.x + m.x) * 0.5, y: l.y + 1.7))
            ctx.addQuadCurve(to: r, control: CGPoint(x: (m.x + r.x) * 0.5, y: r.y + 1.7))
            ctx.strokePath()
        }
        ctx.restoreGState()
    }

    struct EarPoint { var x, y, z: CGFloat }

    /// Head-local 3D corners of an ear before the 2.5D projection, plus its lean angle (0 = upright).
    /// Shared with the physics so the AirPods stay in the ear as it folds and twitches.
    /// `flat` (0…1): grumpy "airplane ears", turned back and out, so from the front they look shorter and
    /// point sideways.
    static func earCorners(isLeft: Bool, fold: CGFloat, twitch: CGFloat, flat: CGFloat = 0) -> (inner: EarPoint, outer: EarPoint, tip: EarPoint, angle: CGFloat) {
        let sign: CGFloat = isLeft ? -1.0 : 1.0
        let foldAngle = sign * (0.06 + fold * 0.34 + flat * 0.62) + twitch
        let length = 32.0 * (1 - 0.42 * flat)
        // Bases anchored comfortably inside the upper skull contour so they merge seamlessly at every yaw/pitch!
        return (EarPoint(x: sign * 9.0, y: -16.0 + flat * 2.0, z: 0.0),
                EarPoint(x: sign * 35.0, y: -5.0 + flat * 1.5, z: -2.0),
                EarPoint(x: sign * 24.5 + sin(foldAngle) * length, y: -20.0 - cos(foldAngle) * length, z: -3.0 - flat * 10.0),
                foldAngle)
    }

    private static func drawEar3D(
        in ctx: Canvas,
        isLeft: Bool,
        yawRad: CGFloat,
        pitchRad: CGFloat,
        fold: CGFloat,
        twitch: CGFloat,
        flat: CGFloat,
        coat: CatCoatTheme
    ) {
        let sign: CGFloat = isLeft ? -1.0 : 1.0
        let corners = earCorners(isLeft: isLeft, fold: fold, twitch: twitch, flat: flat)
        func project(_ c: EarPoint) -> CGPoint { projectHead3D(x: c.x, y: c.y, z: c.z, yawRad: yawRad, pitchRad: pitchRad).pt }
        let innerBase3D = project(corners.inner)
        let outerBase3D = project(corners.outer)
        let tip3D       = project(corners.tip)

        // Soft plush rounded-tip feline ear
        let tipLeft  = CGPoint(x: tip3D.x - sign * 3.8, y: tip3D.y + 2.8)
        let tipRight = CGPoint(x: tip3D.x + sign * 3.8, y: tip3D.y + 3.2)

        let ear = CGMutablePath()
        ear.move(to: innerBase3D)
        ear.addQuadCurve(
            to: tipLeft,
            control: CGPoint(x: (innerBase3D.x + tipLeft.x) * 0.5 - sign * 1.5, y: (innerBase3D.y + tipLeft.y) * 0.5 - 2.0)
        )
        ear.addQuadCurve(to: tipRight, control: CGPoint(x: tip3D.x, y: tip3D.y - 2.2))
        ear.addQuadCurve(
            to: outerBase3D,
            control: CGPoint(x: (outerBase3D.x + tipRight.x) * 0.5 + sign * 2.5, y: (outerBase3D.y + tipRight.y) * 0.5 - 2.0)
        )
        ear.closeSubpath()

        ctx.saveGState()
        ctx.setFillColor(earTailColor(coat).cgColor)
        ctx.addPath(ear)
        ctx.fillPath()
        let part: LookPart = isLeft ? .leftEar : .rightEar
        if let look = drawingLook, look.has(part) {
            ctx.addPath(ear)
            ctx.clip()
            look.drawRigid(part, in: ctx, transform: LookPaint.transform(from: LookPaint.restEar(isLeft: isLeft),
                                                                         to: (innerBase3D, outerBase3D, tip3D)))
        }
        ctx.restoreGState()
        if let edge = lookColor(.bodyOutline) { strokeEdge(edge, ear, in: ctx) }   // the head, drawn next, covers its base
    }

    /// Closed eyes' color: the eye color, unless it would blend into the face around the eye (a color difference, CIE76
    /// ΔE, under 25: the Orange & white with soft amber or pale gold-green eyes). Then it's the eye color at 40%
    /// brightness, or lightened on a dark face. Same as the Windows app and the website.
    static func closedEyeColor(_ eye: NSColor, around: NSColor) -> NSColor {
        guard let e = eye.usingColorSpace(.sRGB), let a = around.usingColorSpace(.sRGB) else { return eye }
        func lab(_ c: NSColor) -> (CGFloat, CGFloat, CGFloat) {
            func lin(_ v: CGFloat) -> CGFloat { v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4) }
            let r = lin(c.redComponent), g = lin(c.greenComponent), b = lin(c.blueComponent)
            let x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047, y = 0.2126 * r + 0.7152 * g + 0.0722 * b
            let z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883
            func f(_ t: CGFloat) -> CGFloat { t > 0.008856 ? pow(t, 1 / 3) : 7.787 * t + 16 / 116 }
            return (116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z)))
        }
        let p = lab(e), q = lab(a)
        guard ((p.0 - q.0) * (p.0 - q.0) + (p.1 - q.1) * (p.1 - q.1) + (p.2 - q.2) * (p.2 - q.2)).squareRoot() < 25 else { return eye }
        if q.0 > 50 {   // a light face (its L* over 50, about 18% of white's light): darker lines
            return NSColor(srgbRed: e.redComponent * 0.4, green: e.greenComponent * 0.4, blue: e.blueComponent * 0.4, alpha: e.alphaComponent)
        }
        return e.blended(withFraction: 0.6, of: .white) ?? eye   // a dark face: lighter lines
    }

    private static func drawEye3D(
        in ctx: Canvas,
        isLeft: Bool,
        yawRad: CGFloat,
        pitchRad: CGFloat,
        physics: CatPhysics,
        eyeTheme: EyeColorTheme,
        coat: CatCoatTheme
    ) {
        let sign: CGFloat = isLeft ? -1.0 : 1.0
        let eyeColor = drawingEyes ?? eyeTheme.primaryColor
        // Closed eyes are lines in the eye color (the user, 12-20), dark where that color would blend into the face (12-25).
        let around = drawingLook.map { isLeft ? $0.aroundEyes.left : $0.aroundEyes.right }
        let closedColor = around.map { closedEyeColor(eyeColor, around: $0.nsColor) } ?? eyeColor

        // Eye sits on the front surface of the 3D head sphere at (±17.5, -2.0, +28.0)
        let proj = projectHead3D(x: sign * 17.2, y: -2.0, z: 27.5, yawRad: yawRad, pitchRad: pitchRad)

        // Authentic spherical foreshortening: the eye turning away toward the edge narrows horizontally!
        let eyeNormalAngle = yawRad + sign * 0.34
        let foreshortenX = max(0.64, min(1.06, cos(eyeNormalAngle) / cos(0.34)))
        let foreshortenY = max(0.78, min(1.03, cos(pitchRad * 0.85)))

        ctx.saveGState()
        ctx.translateBy(x: proj.pt.x, y: proj.pt.y)
        ctx.scaleBy(x: foreshortenX, y: foreshortenY)

        // Mode 0: squeezed shut for a big yawn: > <
        if physics.isYawning {
            let inward = -sign   // toward the nose
            ctx.setStrokeColor(closedColor.cgColor)
            ctx.setLineWidth(2.6)
            ctx.setLineCap(.round)
            ctx.setLineJoin(.round)
            ctx.move(to: CGPoint(x: -inward * 8.5, y: -5.0))
            ctx.addLine(to: CGPoint(x: inward * 6.5, y: 0.5))
            ctx.addLine(to: CGPoint(x: -inward * 8.5, y: 5.5))
            ctx.strokePath()
            ctx.restoreGState()
            return
        }

        // Mode 0b: closed while the paws cover them (a password field); the line peeks out beside the paw.
        if physics.coverLevel > 0.55 {
            ctx.setStrokeColor(closedColor.cgColor)
            ctx.setLineWidth(2.6)
            ctx.setLineCap(.round)
            ctx.move(to: CGPoint(x: -10.5, y: 0.5))
            ctx.addQuadCurve(to: CGPoint(x: 10.5, y: 0.5), control: CGPoint(x: 0, y: 3.0))
            ctx.strokePath()
            ctx.restoreGState()
            return
        }

        // Mode 1: Happy closed glowing lime-green curved line eyes (petting head!)
        if physics.isHappyClosedEyes {
            ctx.setStrokeColor(closedColor.cgColor)
            ctx.setLineWidth(2.6)
            ctx.setLineCap(.round)
            ctx.move(to: CGPoint(x: -11.5, y: 1.0))
            ctx.addQuadCurve(
                to: CGPoint(x: 11.5, y: 1.0),
                control: CGPoint(x: sign * 1.5, y: 3.4)
            )
            ctx.strokePath()
            ctx.restoreGState()
            return
        }

        // Mode 2: Blissful half-squint glowing lime slits (petting back/body!)
        if physics.isBlissfulSquint {
            ctx.setFillColor(closedColor.cgColor)
            let slit = CGMutablePath()
            slit.move(to: CGPoint(x: -11.5, y: -0.5))
            slit.addQuadCurve(to: CGPoint(x: 11.5, y: -0.5), control: CGPoint(x: 0, y: 0.6))
            slit.addQuadCurve(to: CGPoint(x: -11.5, y: -0.5), control: CGPoint(x: 0, y: 4.8))
            slit.closeSubpath()
            ctx.addPath(slit)
            ctx.fillPath()
            ctx.restoreGState()
            return
        }

        let hunt = max(0, min(1, physics.huntIntensity.value))

        // Subtle feline eye angle (straightens slightly when wide-eyed hunting!)
        let washing = physics.groomEyeClosure   // grooming: closing to a short round arc (0…1)
        ctx.rotate(by: sign * (0.06 * (1.0 - hunt * 0.6) * (1 - washing)))
        if washing > 0.97 {
            drawGroomingArc(in: ctx, color: closedColor, shown: 1)
            ctx.restoreGState()
            return
        }

        // Eyes grow rounder & slightly larger in full hunting focus!
        let rx: CGFloat = 12.0 + hunt * 1.1
        let ry: CGFloat = 10.8 + hunt * 1.8
        let eyeRect = CGRect(x: -rx, y: -ry, width: rx * 2, height: ry * 2)

        // Clip to the visible opening before painting any iris/pupil pixels.
        // Painting a lid over an antialiased oval leaves a colored fringe.
        ctx.saveGState()
        ctx.addEllipse(in: eyeRect)
        ctx.clip()

        let closure = max(0, min(1, physics.effectiveEyeClosure))
        if closure >= 1 {
            ctx.restoreGState()
            ctx.restoreGState()
            return
        }
        let anger = max(0, min(1, physics.angerLevel))
        if anger > 0.02 {
            // Grumpy: the lid slopes down toward the nose (inner corner low, outer corner high), not flat.
            let lidY = -ry + 2 * ry * closure
            let inward = -sign            // local x direction toward the nose
            let slope = 0.62 * anger      // y per x: lower toward the nose
            func lid(_ x: CGFloat) -> CGFloat { lidY + slope * x * inward }
            let opening = CGMutablePath()
            opening.move(to: CGPoint(x: -rx - 2, y: lid(-rx - 2)))
            opening.addLine(to: CGPoint(x: rx + 2, y: lid(rx + 2)))
            opening.addLine(to: CGPoint(x: rx + 2, y: ry + 2))
            opening.addLine(to: CGPoint(x: -rx - 2, y: ry + 2))
            opening.closeSubpath()
            ctx.addPath(opening)
            ctx.clip()
        } else if closure > 0 {
            ctx.clip(to: CGRect(x: -rx - 2, y: -ry + 2 * ry * closure,
                                width: 2 * rx + 4, height: 2 * ry * (1 - closure)))
        }

        if washing > 0 {   // the whole outline shrinks onto the arc, so it's never a jump from open to closed
            let opening = CGMutablePath(), turn = CGFloat.pi / 24
            func outline(_ a: CGFloat) -> CGPoint {   // a: around the eye, 0…2π
                let x = 9 * cos(a)
                return CGPoint(x: rx * cos(a) + (x - rx * cos(a)) * washing,
                               y: ry * sin(a) + (groomingArcY(x) - ry * sin(a)) * washing)
            }
            opening.addLines(between: (0..<48).map { outline(CGFloat($0) * turn) })
            opening.closeSubpath()
            ctx.addPath(opening)
            ctx.clip()
        }

        // Luminous chartreuse iris; as the lid closes (asleep) the sliver left turns to the closed eyes' color.
        let shut: CGFloat = { let t = max(0, min(1, (closure - 0.75) / 0.2)); return t * t * (3 - 2 * t) }()
        func irisColor(_ c: NSColor) -> NSColor {   // only where the closed color differs (else every color stays as it was)
            shut > 0 && closedColor !== eyeColor ? (c.blended(withFraction: shut, of: closedColor) ?? c) : c
        }
        ctx.setFillColor(irisColor(eyeColor).cgColor)
        ctx.fill(eyeRect)

        // Pupil morphs smoothly from vertical almond slit -> HUGE round black boba pupil when hunting!
        let gaze = physics.eyeGaze.point
        let px = gaze.x * (4.2 - hunt * 1.2)
        let py = gaze.y * (3.6 - hunt * 1.0)
        let pScale = physics.pupilScale.value
        let normalW: CGFloat = 5.0 * pScale
        let normalH: CGFloat = 13.5 * min(1.12, pScale)
        let huntDiameter: CGFloat = 18.8 // huge round boba pupil leaving an electric chartreuse ring!
        // Gone just before grooming eyes shut, so it never cuts their line in two.
        let pupilW = (normalW + (huntDiameter - normalW) * hunt) * (1 - CatPhysics.smoothstep(0.45, 0.78, washing))
        let pupilH = normalH + (huntDiameter - normalH) * hunt
        let pupilRect = CGRect(x: px - pupilW * 0.5, y: py - pupilH * 0.5, width: pupilW, height: pupilH)
        // Photo-sampled hazel: #DAB257 outside, a narrow #8D9180 ring by the pupil.
        // Paint inside the existing lid clip and follow the animated pupil position/size.
        if eyeTheme == .referenceHazel && drawingEyes == nil {
            for i in 0...24 {
                let t = CGFloat(i) / 24
                let mix = t * t * (3 - 2 * t)
                ctx.setFillColor(irisColor(NSColor(calibratedRed: (218 - 77 * mix)/255,
                    green: (178 - 33 * mix)/255, blue: (87 + 41 * mix)/255, alpha: 1)).cgColor)
                let rim = (1 - t) * 2.2
                ctx.fillEllipse(in: pupilRect.insetBy(dx: -rim, dy: -rim))
            }
        }
        ctx.setFillColor(catBlack.cgColor)
        ctx.fillEllipse(in: pupilRect)

        // Tiny crisp white specular sparkle dot as hunting boba pupils dilate!
        if hunt > 0.25 {
            let glintAlpha = min(1.0, (hunt - 0.25) / 0.55) * 0.92
            ctx.setFillColor(NSColor(calibratedWhite: 1.0, alpha: glintAlpha).cgColor)
            let glintR: CGFloat = 2.1 + hunt * 0.9
            ctx.fillEllipse(in: CGRect(
                x: px - pupilW * 0.22 - glintR * 0.5,
                y: py - pupilH * 0.22 - glintR * 0.5,
                width: glintR * 2,
                height: glintR * 2
            ))
        }

        ctx.restoreGState()
        drawGroomingArc(in: ctx, color: closedColor, shown: CatPhysics.smoothstep(0.75, 0.97, washing))
        ctx.restoreGState()
    }

    /// The closed eye of a grooming cat, eye-local: a round arc, 18 wide and 5 deep.
    private static func groomingArcY(_ x: CGFloat) -> CGFloat { 3.5 - 5 * (x / 9) * (x / 9) }
    /// `shown` 0…1: the line growing to its full width as the lids meet.
    private static func drawGroomingArc(in ctx: Canvas, color: NSColor, shown: CGFloat) {
        guard shown > 0.01 else { return }
        ctx.setStrokeColor(color.cgColor)
        ctx.setLineWidth(2.6 * shown)
        ctx.setLineCap(.round)
        ctx.move(to: CGPoint(x: -9, y: groomingArcY(-9)))
        ctx.addQuadCurve(to: CGPoint(x: 9, y: groomingArcY(9)), control: CGPoint(x: 0, y: 8.5))
        ctx.strokePath()
    }

    private static func drawWhiskers3D(
        in ctx: Canvas,
        yawRad: CGFloat,
        pitchRad: CGFloat,
        physics: CatPhysics,
        coat: CatCoatTheme
    ) {
        let wiggle = sin(physics.time * 4.5) * (max(physics.petHeadIntensity, physics.petBodyIntensity) * 1.2)
        ctx.saveGState()
        let wColor = lookColor(.whiskers)
            ?? ((coat == .siamese) ? siameseWhisker : whiskerColor.withAlphaComponent(0.68))
        ctx.setStrokeColor(wColor.cgColor)
        ctx.setLineWidth(1.0)
        ctx.setLineCap(.round)

        // 3D cheek whiskers — when turning left, left whiskers naturally poke past silhouette
        // while right whiskers sweep inward across the cheek (exact Xiaohongshu effect!)
        for sign in [-1.0, 1.0] as [CGFloat] {
            let rows: [(CGFloat, CGFloat, CGFloat)] = [
                (10.5, 36.5, 8.8 + wiggle),
                (14.2, 37.8, 14.2 + wiggle * 0.5),
                (18.0, 35.5, 19.6 - wiggle * 0.4)
            ]
            for (y0, xEnd, yEnd) in rows {
                let p0 = projectHead3D(x: sign * 24.0, y: y0, z: 23.0, yawRad: yawRad, pitchRad: pitchRad).pt
                let p2 = projectHead3D(x: sign * xEnd, y: yEnd, z: 14.0, yawRad: yawRad, pitchRad: pitchRad).pt
                let ctrl = CGPoint(x: (p0.x + p2.x) * 0.5, y: (p0.y + p2.y) * 0.5 - 0.8)
                ctx.move(to: p0)
                ctx.addQuadCurve(to: p2, control: ctrl)
            }
        }
        ctx.strokePath()
        ctx.restoreGState()
    }

    // MARK: - Front Paws (Idle Sitting & Dynamic Reaching with Signature Outlines / Siamese Socks)

    private static func drawFrontPaws(
        in ctx: Canvas,
        seatX: CGFloat,
        seatY: CGFloat,
        breath: CGFloat,
        physics: CatPhysics,
        coat: CatCoatTheme
    ) {
        let lPos = physics.leftPaw.point
        let rPos = physics.rightPaw.point

        let lDist = hypot(lPos.x - CatPhysics.leftPawRest.x, lPos.y - CatPhysics.leftPawRest.y)
        let rDist = hypot(rPos.x - CatPhysics.rightPawRest.x, rPos.y - CatPhysics.rightPawRest.y)

        // Attach to the transformed chest, below the moving face rather than its white blaze.
        func shoulder(_ x: CGFloat) -> CGPoint {
            let sy = physics.bodySquash.value, sx = 1 + (1 - sy) * 0.55
            let c = cos(physics.bodyTilt.value), s = sin(physics.bodyTilt.value)
            let faceBottom = 126 + physics.headOffsetY.value + physics.headPitch.value * 4.8 + breath * 1.1 + 52
            return CGPoint(x: seatX + x*sx*c + 43*sy*s,
                           y: max(seatY + x*sx*s - 43*sy*c, faceBottom))
        }
        let leftShoulder = shoulder(-20)
        let rightShoulder = shoulder(20)
        // Covering its eyes (a password field): slim arms, elbows a little out, normal-sized paws over the
        // closed eyes (the eyes may peek out around them).
        let cover = physics.coverLevel
        func coverElbow(_ mid: CGPoint, shoulder: CGPoint, paw: CGPoint, sign: CGFloat) -> CGPoint {
            guard cover > 0.001 else { return mid }
            let elbow = CGPoint(x: sign < 0 ? min(shoulder.x, paw.x) - 14 : max(shoulder.x, paw.x) + 14,
                                y: (shoulder.y + paw.y) * 0.5 + 6)
            return CGPoint(x: mid.x + (elbow.x - mid.x) * cover, y: mid.y + (elbow.y - mid.y) * cover)
        }
        let pawWidth: CGFloat = 13.5
        let armWidth = 19.0 - 4.5 * cover
        // A raised arm starts partway up from the chest (so the forearm stays short) and out toward the side
        // (so the two arms don't crowd the face).
        func coverRoot(_ shoulder: CGPoint, paw: CGPoint, sign: CGFloat) -> CGPoint {
            let k = 0.32 * cover
            return CGPoint(x: shoulder.x + (paw.x - shoulder.x) * k + sign * 12 * cover,
                           y: shoulder.y + (paw.y - shoulder.y) * k)
        }
        // Grooming: one paw rises to the mouth and the ear on a slim arm too. It starts at the side of the chest and bends
        // little: with the elbow out, as when covering, an arm this short folds over itself.
        let groomLeft = physics.groomRaise(isLeft: true), groomRight = physics.groomRaise(isLeft: false)
        func groomElbow(_ mid: CGPoint, root: CGPoint, paw: CGPoint, sign: CGFloat, _ raise: CGFloat) -> CGPoint {
            let elbow = CGPoint(x: (sign < 0 ? min(root.x, paw.x) : max(root.x, paw.x)) - sign * 6, y: (root.y + paw.y) * 0.5 + 6)
            return CGPoint(x: mid.x + (elbow.x - mid.x) * raise, y: mid.y + (elbow.y - mid.y) * raise)
        }
        var leftRoot = coverRoot(leftShoulder, paw: lPos, sign: -1), rightRoot = coverRoot(rightShoulder, paw: rPos, sign: 1)
        leftRoot.x -= 16 * groomLeft
        rightRoot.x += 16 * groomRight

        // Left arm
        let sits = frontLegsSitting(physics)
        if sits.left {
            drawIdleFrontLeg(in: ctx, top: idleLegTop(seatX: seatX, seatY: seatY, sign: -1), bottom: idleLegBottom(seatX: seatX, seatY: seatY, sign: -1),
                             isLeft: true, coat: coat)
        } else {
            let mid = groomElbow(coverElbow(physics.isEarbudGesture
                ? CGPoint(x: min(leftShoulder.x, lPos.x) - 22, y: (leftShoulder.y + lPos.y) * 0.5)
                : CGPoint(
                    x: (leftShoulder.x + lPos.x) * 0.5 - (physics.leftPawOnMouse ? 8 : 4),
                    y: (leftShoulder.y + lPos.y) * 0.5 - 6
                ), shoulder: leftRoot, paw: lPos, sign: -1), root: leftRoot, paw: lPos, sign: -1, groomLeft)
            drawLimb(
                in: ctx,
                start: leftRoot,
                control: mid,
                end: lPos,
                startWidth: armWidth - 4.5 * groomLeft * (1 - cover),
                endWidth: pawWidth,
                outlineOnLeftSide: false,
                outlineAlpha: 0.78,
                coat: coat,
                coverOutline: max(cover, groomLeft),
                wrist: groomLeft * -physics.groomPose.wrist,
                palm: physics.swattingLeftPaw == true ? CatPhysics.smoothstep(8, 30, lDist) : 0,
                look: (front: .leftArmFront, back: .leftArmBack, innerIsLeftEdge: false),
                frontArm: true
            )
        }

        // Right arm
        if sits.right {
            drawIdleFrontLeg(in: ctx, top: idleLegTop(seatX: seatX, seatY: seatY, sign: 1), bottom: idleLegBottom(seatX: seatX, seatY: seatY, sign: 1),
                             isLeft: false, coat: coat)
        } else {
            let mid = groomElbow(coverElbow(physics.isEarbudGesture
                ? CGPoint(x: max(rightShoulder.x, rPos.x) + 22, y: (rightShoulder.y + rPos.y) * 0.5)
                : CGPoint(
                    x: (rightShoulder.x + rPos.x) * 0.5 + 4,
                    y: (rightShoulder.y + rPos.y) * 0.5 - 6
                ), shoulder: rightRoot, paw: rPos, sign: 1), root: rightRoot, paw: rPos, sign: 1, groomRight)
            // Waving: the palm turns to the viewer as the paw rises (0 at rest, 1 raised; CatPhysics's wave raises
            // the paw to y = 146).
            let rest = CatPhysics.rightPawRest
            let raised = mayWave(physics) && cover < 0.01 && !physics.isEarbudGesture
                ? max(0, min(1, (rest.y - rPos.y) / (rest.y - 146))) : 0
            drawLimb(
                in: ctx,
                start: rightRoot,
                control: mid,
                end: rPos,
                startWidth: armWidth - 4.5 * groomRight * (1 - cover),
                endWidth: pawWidth,
                outlineOnLeftSide: true,
                outlineAlpha: 0.78,
                coat: coat,
                coverOutline: max(cover, groomRight),
                wrist: groomRight * physics.groomPose.wrist,
                palm: max(CatPhysics.smoothstep(0.35, 0.85, raised),
                          physics.swattingLeftPaw == false ? CatPhysics.smoothstep(8, 30, rDist) : 0),
                look: (front: .rightArmFront, back: .rightArmBack, innerIsLeftEdge: true),
                frontArm: true
            )
        }
    }

    // MARK: - Sitting front legs

    /// drawFrontPaws draws a front leg sitting (drawIdleFrontLeg) while its paw rests and isn't typing or on the mouse;
    /// otherwise it's a moving arm (drawLimb).
    private static func frontLegsSitting(_ physics: CatPhysics) -> (left: Bool, right: Bool) {
        let l = physics.leftPaw.point, r = physics.rightPaw.point
        return (hypot(l.x - CatPhysics.leftPawRest.x, l.y - CatPhysics.leftPawRest.y) < 6.0 && !physics.leftPawOnMouse && !physics.leftPawTyping,
                hypot(r.x - CatPhysics.rightPawRest.x, r.y - CatPhysics.rightPawRest.y) < 6.0 && !physics.rightPawTyping)
    }
    private static func idleLegTop(seatX: CGFloat, seatY: CGFloat, sign: CGFloat) -> CGPoint { CGPoint(x: seatX + sign * 18, y: seatY - 33.5) }
    private static func idleLegBottom(seatX: CGFloat, seatY: CGFloat, sign: CGFloat) -> CGPoint { CGPoint(x: seatX + sign * 16, y: seatY + 12) }
    /// A sitting leg's two lines (drawIdleFrontLeg strokes them) lean from the shoulder to the paw and aren't centered on
    /// it: sampled, they bound the leg's own colors and a look's paint on the leg.
    private static func idleLegEdges(top: CGPoint, bottom: CGPoint, sign: CGFloat) -> (inner: [CGPoint], outer: [CGPoint]) {
        let midY = (top.y + bottom.y) / 2
        var inner: [CGPoint] = [], outer: [CGPoint] = []
        for i in 0...8 {
            let t = CGFloat(i) / 8
            outer.append(quadPoint(CGPoint(x: top.x + sign * 8.5, y: top.y), CGPoint(x: top.x + sign * 9.5, y: midY),
                                   CGPoint(x: bottom.x + sign * 7.5, y: bottom.y - 1), t: t))
            inner.append(quadPoint(CGPoint(x: top.x - sign * 7.0, y: top.y + 4), CGPoint(x: top.x - sign * 6.5, y: midY),
                                   CGPoint(x: bottom.x - sign * 6.0, y: bottom.y - 1), t: t))
        }
        return (inner, outer)
    }
    /// The space between a sitting leg's lines, running on straight down to `downTo`.
    private static func idleLegOutline(_ edges: (inner: [CGPoint], outer: [CGPoint]), downTo y: CGFloat) -> CGPath {
        let path = CGMutablePath()
        path.addLines(between: edges.outer + [CGPoint(x: edges.outer[8].x, y: y), CGPoint(x: edges.inner[8].x, y: y)] + edges.inner.reversed())
        path.closeSubpath()
        return path
    }
    /// A sitting leg fades at right angles to its slanted top edge (the inner line starts lower), so the whole edge starts
    /// see-through; from the edge's middle, over the leg's length.
    private static func sittingFadeLine(top: CGPoint, bottom: CGPoint,
                                        edges: (inner: [CGPoint], outer: [CGPoint])) -> (from: CGPoint, to: CGPoint) {
        let o = edges.outer[0], i = edges.inner[0], ex = i.x - o.x, ey = i.y - o.y, l = hypot(ex, ey)
        var nx = -ey / l, ny = ex / l
        if ny < 0 { nx = -nx; ny = -ny }
        let len = bottom.y + 2 - top.y, m = CGPoint(x: (o.x + i.x) / 2, y: (o.y + i.y) / 2)
        return (m, CGPoint(x: m.x + nx * len, y: m.y + ny * len))
    }
    /// A sitting leg's line from p0 to p2 (control p1), its first `trim` units left out: the rest is the same curve.
    private static func addTrimmedQuad(_ ctx: Canvas, _ p0: CGPoint, _ p1: CGPoint, _ p2: CGPoint, trim: CGFloat) {
        var t0: CGFloat = 0, len: CGFloat = 0, prev = p0
        for i in 1...128 {
            let t = CGFloat(i) / 128, q = quadPoint(p0, p1, p2, t: t)
            len += hypot(q.x - prev.x, q.y - prev.y); prev = q
            if len >= trim { t0 = t; break }
        }
        ctx.move(to: quadPoint(p0, p1, p2, t: t0))
        ctx.addQuadCurve(to: p2, control: CGPoint(x: (1 - t0) * p1.x + t0 * p2.x, y: (1 - t0) * p1.y + t0 * p2.y))
    }

    // MARK: - The front arms' colors

    /// A fade from see-through, as shares of the arm from the chest down; a soft fade is 0.9 of the way at 57% of it.
    private struct ArmFade { let start: CGFloat, end: CGFloat, soft: Bool }
    private struct ArmFades { let chest: ArmFade, siamese: (start: CGFloat, end: CGFloat) }
    /// An arm grows out of the chest, fading in from see-through: the chest's own color (it covers a look's belly paint
    /// behind the arm), or, on an arm with a look's paint, the arm and its paint together (armLayer); one fade for every
    /// cat. The Siamese's mocha fades in over its latte chest, darkening to its point by the paw. Moving arms fade sooner,
    /// so an arm reaching for the mouse is solid where it leaves the chest. (Tuned by the user on a test page, 2026-12-20.)
    private static let sittingArmFades = ArmFades(chest: ArmFade(start: 0, end: 0.40, soft: true), siamese: (0.05, 0.52))
    private static let movingArmFades = ArmFades(chest: ArmFade(start: 0, end: 0.20, soft: false), siamese: (0.16, 0.49))
    /// The arms' gradients depend only on their colors and fades, not on an arm's points: each is made once and kept
    /// (making them for every arm on every frame cost every cat about 0.08 ms a frame). A handful per cat; emptied if
    /// it ever grows (a look's colors changing as it's edited).
    private struct ArmGradientKey: Hashable {
        let space: Int, components: [CGFloat], start: CGFloat, end: CGFloat, soft: Bool
    }
    private static var armGradients: [ArmGradientKey: CGGradient] = [:]
    private static func armGradient(_ key: ArmGradientKey, _ make: () -> CGGradient?) -> CGGradient? {
        if let gradient = armGradients[key] { return gradient }
        guard let gradient = make() else { return nil }
        if armGradients.count >= 32 { armGradients.removeAll() }
        armGradients[key] = gradient
        return gradient
    }
    private static func fadeIn(_ color: NSColor, _ f: ArmFade) -> CGGradient? {
        let c = color.cgColor
        let key = ArmGradientKey(space: c.colorSpace.map { Int(CFHash($0)) } ?? 0, components: c.components ?? [],
                                 start: f.start, end: f.end, soft: f.soft)
        return armGradient(key) {
            var colors = [color.withAlphaComponent(0).cgColor, color.withAlphaComponent(0).cgColor]
            var locations: [CGFloat] = [0, f.start]
            if f.soft {
                colors.append(color.withAlphaComponent(color.alphaComponent * 0.9).cgColor)
                locations.append(f.start + (f.end - f.start) * (0.37 / 0.65))
            }
            colors += [color.cgColor, color.cgColor]
            locations += [f.end, 1]
            return CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(), colors: colors as CFArray, locations: locations)
        }
    }
    /// The chest's color behind the arms: the Siamese body's latte, the others' fur.
    private static func chestColor(_ coat: CatCoatTheme) -> NSColor {
        if coat == .siamese { return lookColor(.fur).map { blendColor($0, siameseMocha, t: 0.2) } ?? siameseLatte }
        return bodyColor(coat)
    }
    private static func drawArmGradient(_ gradient: CGGradient?, in ctx: Canvas, from: CGPoint, to: CGPoint) {
        guard let gradient else { return }
        ctx.drawLinearGradient(gradient, start: from, end: to, options: [.drawsBeforeStartLocation, .drawsAfterEndLocation])
    }
    /// The Siamese arm's mocha, fading in and darkening to its point by the paw (`solid`: not fading in, for armLayer).
    private static func siameseArm(_ fades: ArmFades, solid: Bool) -> CGGradient? {
        armGradient(ArmGradientKey(space: solid ? -2 : -1, components: [], start: fades.siamese.start, end: fades.siamese.end, soft: false)) {
            let colors = [siameseMocha.withAlphaComponent(solid ? 1 : 0).cgColor, siameseMocha.withAlphaComponent(solid ? 1 : 0).cgColor,
                          siameseMocha.cgColor, siamesePoint.cgColor] as CFArray
            return CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(), colors: colors,
                              locations: [0, fades.siamese.start, fades.siamese.end, 1])
        }
    }
    /// An arm's colors (the caller has clipped to the arm), fading from `from` to `to`.
    private static func fillArm(in ctx: Canvas, coat: CatCoatTheme, fades: ArmFades, from: CGPoint, to: CGPoint) {
        // A plain cat (not the Siamese, opaque fur, no paint on its belly): the chest layer is the fur over the same fur,
        // so a plain fill draws the same picture without a gradient.
        let chest = chestColor(coat)
        if coat != .siamese && chest.alphaComponent >= 1 && !(drawingLook?.has(.belly) ?? false) {
            ctx.setFillColor(chest.cgColor)
            ctx.fill(ctx.boundingBoxOfClipPath)
            return
        }
        drawArmGradient(fadeIn(chest, fades.chest), in: ctx, from: from, to: to)
        if coat == .siamese { drawArmGradient(siameseArm(fades, solid: false), in: ctx, from: from, to: to) }
    }

    /// An arm with a look's paint on it: one layer. The arm's own colors (solid), its paw and its paint are drawn in a
    /// transparency layer, then faded in from the chest together (destination-in) and laid on, so the paint fades in
    /// like the arm: the chest fade; the Siamese its mocha fade, over its latte chest drawn first. `box`: the arm and its
    /// paw (the layer is only that big); `clip` clips to the arm. End it with endArmLayer.
    private static func beginArmLayer(in ctx: Canvas, coat: CatCoatTheme, fades: ArmFades, from: CGPoint, to: CGPoint,
                                      box: CGRect, clip: () -> Void) {
        if coat == .siamese {
            ctx.saveGState(); clip()
            drawArmGradient(fadeIn(chestColor(coat), fades.chest), in: ctx, from: from, to: to)
            ctx.restoreGState()
        }
        ctx.saveGState()
        ctx.clip(to: box.insetBy(dx: -2, dy: -2))
        ctx.beginTransparencyLayer(auxiliaryInfo: nil)
    }
    private static let armMaskColor = NSColor(srgbRed: 0, green: 0, blue: 0, alpha: 1)
    private static func endArmLayer(in ctx: Canvas, coat: CatCoatTheme, fades: ArmFades, from: CGPoint, to: CGPoint) {
        let mask: CGGradient?
        if coat == .siamese {
            mask = armGradient(ArmGradientKey(space: -3, components: [], start: fades.siamese.start, end: fades.siamese.end, soft: false)) {
                let colors = [armMaskColor.withAlphaComponent(0).cgColor, armMaskColor.withAlphaComponent(0).cgColor,
                              armMaskColor.cgColor, armMaskColor.cgColor] as CFArray
                return CGGradient(colorsSpace: CGColorSpaceCreateDeviceRGB(), colors: colors,
                                  locations: [0, fades.siamese.start, fades.siamese.end, 1])
            }
        } else {
            mask = fadeIn(armMaskColor, fades.chest)
        }
        ctx.saveGState()
        ctx.setBlendMode(.destinationIn)
        drawArmGradient(mask, in: ctx, from: from, to: to)
        ctx.restoreGState()
        ctx.endTransparencyLayer()
        ctx.restoreGState()
    }

    /// Signature tucked sitting front legs (black with mint lines OR Siamese cream-to-chocolate socks!)
    private static func drawIdleFrontLeg(in ctx: Canvas, top: CGPoint, bottom: CGPoint, isLeft: Bool, coat: CatCoatTheme) {
        let sign: CGFloat = isLeft ? -1.0 : 1.0
        // The leg's own colors and a look's paint lie between its two lines (drawn last), running on down into the paw.
        let edges = idleLegEdges(top: top, bottom: bottom, sign: sign), inner = edges.inner, outer = edges.outer
        func between(downTo y: CGFloat) -> CGPath { idleLegOutline(edges, downTo: y) }
        ctx.saveGState()

        let pawRect = CGRect(x: bottom.x - 9.5, y: bottom.y - 5, width: 19, height: 12)
        let part: LookPart = isLeft ? .leftArmFront : .rightArmFront
        let fade = sittingFadeLine(top: top, bottom: bottom, edges: edges)
        let legClip = between(downTo: bottom.y + 6)
        // The leg's colors fading in from the chest (see fillArm). With a look's paint on it, the leg's own colors, its
        // paw and the paint fade in together, as one layer (beginArmLayer).
        let group = drawingLook?.has(part) ?? false
        if group {
            beginArmLayer(in: ctx, coat: coat, fades: sittingArmFades, from: fade.from, to: fade.to,
                          box: between(downTo: pawRect.maxY).boundingBoxOfPath.union(pawRect)) { ctx.addPath(legClip); ctx.clip() }
        }
        ctx.saveGState()
        ctx.addPath(legClip)
        ctx.clip()
        if !group {
            fillArm(in: ctx, coat: coat, fades: sittingArmFades, from: fade.from, to: fade.to)
        } else if coat == .siamese {
            drawArmGradient(siameseArm(sittingArmFades, solid: true), in: ctx, from: fade.from, to: fade.to)
        } else {
            ctx.setFillColor(limbColor(coat).cgColor)
            ctx.fill(ctx.boundingBoxOfClipPath)
        }
        ctx.restoreGState()

        // Plump paw resting on the keyboard's top edge, so the idle cat visibly has front paws.
        ctx.setFillColor((coat == .siamese ? siamesePoint : limbColor(coat)).cgColor)
        ctx.fillEllipse(in: pawRect)

        // A look's paint on the sitting leg (its fur side): the grid runs from the top of the leg to the bottom of
        // the paw, across from the inner line (toward the cat's middle) to the outer one.
        if let look = drawingLook, look.has(part) {
            let grid = LimbGrid(inner: inner + [CGPoint(x: inner[8].x, y: pawRect.maxY)],
                                outer: outer + [CGPoint(x: outer[8].x, y: pawRect.maxY)], tipLength: 0)
            ctx.saveGState()
            clipToLimb(ctx, outline: between(downTo: pawRect.maxY), paw: pawRect)
            look.drawBending(part, in: ctx, grid: grid)
            ctx.restoreGState()
        }
        if group { endArmLayer(in: ctx, coat: coat, fades: sittingArmFades, from: fade.from, to: fade.to) }

        let lineColor = (coat == .siamese) ? siameseLine(0.62) : creaseColor(coat)
        ctx.setStrokeColor(lineColor.cgColor)
        ctx.setLineWidth(1.45)
        ctx.setLineCap(.round)

        // The outer and inner lines start 8 units down, where the leg has faded in.
        let midY = (top.y + bottom.y) * 0.5
        addTrimmedQuad(ctx, CGPoint(x: top.x + sign * 8.5, y: top.y), CGPoint(x: top.x + sign * 9.5, y: midY),
                       CGPoint(x: bottom.x + sign * 7.5, y: bottom.y - 1), trim: 8)
        addTrimmedQuad(ctx, CGPoint(x: top.x - sign * 7.0, y: top.y + 4), CGPoint(x: top.x - sign * 6.5, y: midY),
                       CGPoint(x: bottom.x - sign * 6.0, y: bottom.y - 1), trim: 8)
        ctx.strokePath()

        // Paw outline (lower half only, so no line cuts across the leg) + two toe creases.
        ctx.saveGState()
        ctx.clip(to: CGRect(x: pawRect.minX - 2, y: bottom.y - 1, width: pawRect.width + 4, height: pawRect.height))
        ctx.setLineWidth(1.3)
        ctx.strokeEllipse(in: pawRect)
        ctx.restoreGState()
        for dx: CGFloat in [-3.3, 3.3] {
            ctx.move(to: CGPoint(x: bottom.x + dx, y: pawRect.maxY - 4.2))
            ctx.addLine(to: CGPoint(x: bottom.x + dx, y: pawRect.maxY - 1.4))
        }
        ctx.setLineWidth(1.2)
        ctx.strokePath()
        ctx.restoreGState()
    }

    /// Smooth tapered limb + plump rounded paw (matte black OR Siamese cream-to-espresso chocolate socks!)
    /// `frontArm`: a front arm (fillArm's two layers, the sitting legs' lines); otherwise the hind leg, as it was.
    private static func drawLimb(
        in ctx: Canvas,
        start: CGPoint,
        control: CGPoint,
        end: CGPoint,
        startWidth: CGFloat,
        endWidth: CGFloat,
        outlineOnLeftSide: Bool,
        outlineAlpha: CGFloat,
        coat: CatCoatTheme,
        coverOutline: CGFloat = 0,
        wrist: CGFloat = 0,   // the paw turned from where the forearm points (radians)
        palm: CGFloat = 0,
        look lookParts: (front: LookPart, back: LookPart, innerIsLeftEdge: Bool)? = nil,
        frontArm: Bool = false
    ) {
        let steps = 14
        var leftEdge: [CGPoint] = []
        var rightEdge: [CGPoint] = []

        for i in 0...steps {
            let t = CGFloat(i) / CGFloat(steps)
            let p = quadPoint(start, control, end, t: t)
            let tan = quadTangent(start, control, end, t: t)
            let len = max(0.001, hypot(tan.x, tan.y))
            let nx = -tan.y / len
            let ny = tan.x / len
            let halfW = (startWidth + (endWidth - startWidth) * t) * 0.5
            leftEdge.append(CGPoint(x: p.x + nx * halfW, y: p.y + ny * halfW))
            rightEdge.append(CGPoint(x: p.x - nx * halfW, y: p.y - ny * halfW))
        }

        let limbPath = CGMutablePath()
        limbPath.move(to: leftEdge[0])
        for pt in leftEdge.dropFirst() { limbPath.addLine(to: pt) }
        for pt in rightEdge.reversed() { limbPath.addLine(to: pt) }
        let tangent = quadTangent(start, control, end, t: 0)
        let length = max(0.001, hypot(tangent.x, tangent.y))
        limbPath.addQuadCurve(to: leftEdge[0], control: CGPoint(
            x: start.x - tangent.x/length*startWidth*0.5,
            y: start.y - tangent.y/length*startWidth*0.5))
        limbPath.closeSubpath()

        let pawR = endWidth * 0.58
        let pawRect = CGRect(x: end.x - pawR, y: end.y - pawR * 0.85, width: pawR * 2, height: pawR * 1.7)

        // A look's paint on this leg: the fur side, or the pad side while it waves or swats.
        func paintLook() {
            guard let parts = lookParts, let look = drawingLook else { return }
            let part = palm > 0.5 ? parts.back : parts.front
            guard look.has(part) else { return }
            let grid = LimbGrid(inner: parts.innerIsLeftEdge ? leftEdge : rightEdge,
                                outer: parts.innerIsLeftEdge ? rightEdge : leftEdge, tipLength: pawR)
            ctx.saveGState()
            if look.needsClip[part] == true { clipToLimb(ctx, outline: limbPath, paw: pawRect) }
            look.drawBending(part, in: ctx, grid: grid)
            ctx.restoreGState()
        }

        ctx.saveGState()
        // A front arm's colors fade in from the chest (see fillArm). With a look's paint on it, the arm's own colors and
        // the paint fade in together, as one layer (beginArmLayer): the paint fades in from the chest too.
        let shownPart = lookParts.map { palm > 0.5 ? $0.back : $0.front }
        let group = frontArm && shownPart.map { drawingLook?.has($0) ?? false } == true
        if group {
            beginArmLayer(in: ctx, coat: coat, fades: movingArmFades, from: start, to: end,
                          box: limbPath.boundingBoxOfPath.union(pawRect)) { ctx.addPath(limbPath); ctx.clip() }
        } else if frontArm {
            ctx.saveGState(); ctx.addPath(limbPath); ctx.clip()
            fillArm(in: ctx, coat: coat, fades: movingArmFades, from: start, to: end)
            ctx.restoreGState()
        }
        if coat != .siamese {
            ctx.setFillColor(limbColor(coat).cgColor)
            if !frontArm || group { ctx.addPath(limbPath); ctx.fillPath() }
            ctx.fillEllipse(in: pawRect)
            paintLook()
            if group { endArmLayer(in: ctx, coat: coat, fades: movingArmFades, from: start, to: end) }
        } else {
            // Siamese chocolate-dipped socks gradient along the hind leg, starting see-through at the body.
            if !frontArm {
                ctx.saveGState()
                ctx.addPath(limbPath)
                ctx.clip()
                let cs = CGColorSpaceCreateDeviceRGB()
                let colors = [
                    siameseBody().withAlphaComponent(0.0).cgColor,
                    siameseBody().cgColor,
                    siameseMocha.cgColor,
                    siamesePoint.cgColor
                ] as CFArray
                if let grad = CGGradient(colorsSpace: cs, colors: colors, locations: [0.0, 0.16, 0.48, 0.78]) {
                    ctx.drawLinearGradient(grad, start: start, end: end, options: [.drawsAfterEndLocation])
                }
                ctx.restoreGState()
            } else if group {
                ctx.saveGState(); ctx.addPath(limbPath); ctx.clip()
                drawArmGradient(siameseArm(movingArmFades, solid: true), in: ctx, from: start, to: end)
                ctx.restoreGState()
            }

            // Solid rich espresso-chocolate rounded paw tip (no winding-rule overlap artifacts!)
            ctx.setFillColor(siamesePoint.cgColor)
            ctx.fillEllipse(in: pawRect)
            paintLook()
            if group { endArmLayer(in: ctx, coat: coat, fades: movingArmFades, from: start, to: end) }

            // Clean outer edge outline on Siamese arm (fading in below shoulder) so it reads crisply over light
            // backgrounds. A front arm's lines are the sitting legs'.
            ctx.setStrokeColor(siameseLine(frontArm ? 0.62 : 0.72).cgColor)
            ctx.setLineWidth(frontArm ? 1.45 : 1.25)
            ctx.setLineCap(.round)
            ctx.setLineJoin(.round)
            let outerEdge = outlineOnLeftSide ? rightEdge : leftEdge
            if outerEdge.count > 4 {
                ctx.move(to: outerEdge[3])
                for idx in 4..<(outerEdge.count - 1) { ctx.addLine(to: outerEdge[idx]) }
                ctx.strokePath()
            }
        }

        // The arm's outer edge, as on the Siamese: the second line along the arm.
        if coat != .siamese {
            let outerEdge = outlineOnLeftSide ? rightEdge : leftEdge
            let line = frontArm ? creaseColor(coat) : creaseColor(coat).withAlphaComponent(outlineAlpha * 0.9)   // as the first line
            ctx.setStrokeColor(line.cgColor)
            ctx.setLineWidth(frontArm ? 1.45 : 1.35)
            ctx.setLineCap(.round)
            ctx.setLineJoin(.round)
            ctx.move(to: outerEdge[3])
            for idx in 4..<(outerEdge.count - 1) { ctx.addLine(to: outerEdge[idx]) }
            ctx.strokePath()
        }

        // The paw, pointing the way the forearm ends: its front (outline + two toe lines, as when sitting) or,
        // while waving or swatting (`palm`), its back (one pad, its narrow tip toward the toes). While it covers
        // its eyes, the cover lines below take over, cross-fading with these.
        let notCovering = 1 - min(1, coverOutline * 1.4)
        if notCovering > 0.001 {
            let tan = quadTangent(start, control, end, t: 1)
            let len = max(0.001, hypot(tan.x, tan.y))
            let dir = CGPoint(x: tan.x / len, y: tan.y / len)
            let angle = atan2(dir.y, dir.x) + .pi / 2 + wrist   // turns local "up" (-y) to the paw's direction
            // Both sides have the outline round the toe end; only the front has the two toe lines.
            ctx.saveGState()
            ctx.setAlpha(notCovering)
            ctx.setStrokeColor(pawLineColor(coat).cgColor)
            ctx.setLineCap(.round)
            ctx.setLineWidth(1.3)
            strokeToeEnd(in: ctx, pawRect: pawRect, end: end, angle: angle, pawR: pawR)
            if palm < 0.999 {
                ctx.setAlpha(notCovering * (1 - palm))
                ctx.translateBy(x: end.x, y: end.y); ctx.rotate(by: angle)
                ctx.setLineWidth(1.2)
                for k in [-1.0, 1.0] as [CGFloat] {
                    ctx.move(to: CGPoint(x: k * pawR * 0.34, y: -pawR * 0.80))
                    ctx.addLine(to: CGPoint(x: k * pawR * 0.34, y: -pawR * 0.42))
                }
                ctx.strokePath()
            }
            ctx.restoreGState()
            if palm > 0.001 {
                ctx.saveGState()
                ctx.setAlpha(palm * notCovering)
                ctx.translateBy(x: end.x, y: end.y); ctx.rotate(by: angle)
                let w = pawR, h = pawR * 0.80, cy = pawR * 0.05
                let pad = CGMutablePath()
                pad.move(to: CGPoint(x: 0, y: cy - h * 0.55))
                pad.addCurve(to: CGPoint(x: w * 0.5, y: cy + h * 0.25), control1: CGPoint(x: w * 0.30, y: cy - h * 0.55), control2: CGPoint(x: w * 0.55, y: cy - h * 0.10))
                pad.addCurve(to: CGPoint(x: 0, y: cy + h * 0.45), control1: CGPoint(x: w * 0.45, y: cy + h * 0.62), control2: CGPoint(x: w * 0.15, y: cy + h * 0.62))
                pad.addCurve(to: CGPoint(x: -w * 0.5, y: cy + h * 0.25), control1: CGPoint(x: -w * 0.15, y: cy + h * 0.62), control2: CGPoint(x: -w * 0.45, y: cy + h * 0.62))
                pad.addCurve(to: CGPoint(x: 0, y: cy - h * 0.55), control1: CGPoint(x: -w * 0.55, y: cy - h * 0.10), control2: CGPoint(x: -w * 0.30, y: cy - h * 0.55))
                pad.closeSubpath()
                ctx.setFillColor(padColor(coat).cgColor)
                ctx.setStrokeColor(padEdgeColor(coat).cgColor)
                ctx.setLineWidth(0.5)
                ctx.addPath(pad)
                ctx.drawPath(using: .fillStroke)
                ctx.restoreGState()
            }
        }

        // Crisp separation stroke along upper-to-mid arm where it crosses the torso
        let highlightEdge = outlineOnLeftSide ? leftEdge : rightEdge
        if highlightEdge.count > 6 {
            let strokeColor = frontArm
                ? (coat == .siamese ? siameseLine(0.62) : creaseColor(coat))
                : (coat == .siamese ? siameseLine(outlineAlpha * 0.78) : creaseColor(coat).withAlphaComponent(outlineAlpha * 0.9))
            ctx.setStrokeColor(strokeColor.cgColor)
            ctx.setLineWidth(frontArm ? 1.45 : 1.35)
            ctx.setLineCap(.round)
            ctx.setLineJoin(.round)
            let startIdx = 2
            let endIdx = Int(CGFloat(highlightEdge.count - 1) * 0.68)
            ctx.move(to: highlightEdge[startIdx])
            for idx in (startIdx + 1)...endIdx {
                ctx.addLine(to: highlightEdge[idx])
            }
            ctx.strokePath()
        }

        // Covering its eyes: the raised forearm and paw are in front of the face, so outline them (in the
        // coat's leg-line color) and add two toe lines, or a black paw would vanish against a black face.
        if coverOutline > 0.01 {
            let line = (coat == .siamese ? siameseLine() : creaseColor(coat))
            ctx.setStrokeColor(line.withAlphaComponent(line.alphaComponent * min(1, coverOutline * 1.4)).cgColor)
            ctx.setLineWidth(1.4)
            ctx.setLineCap(.round)
            ctx.setLineJoin(.round)
            let first = Int(CGFloat(steps) * 0.4)
            let lineAlpha = line.alphaComponent * min(1, coverOutline * 1.4)
            for edge in [leftEdge, rightEdge] {
                for i in first..<(edge.count - 1) {   // fades in over the first few segments
                    let fade = min(1, CGFloat(i - first + 1) / 4)
                    ctx.setStrokeColor(line.withAlphaComponent(lineAlpha * fade).cgColor)
                    ctx.move(to: edge[i]); ctx.addLine(to: edge[i + 1])
                    ctx.strokePath()
                }
            }
            ctx.setStrokeColor(line.withAlphaComponent(lineAlpha).cgColor)
            // The toes point the way the paw points (along the forearm), as on every other paw.
            let tan = quadTangent(start, control, end, t: 1)
            let points = atan2(tan.y, tan.x) + wrist
            let dir = CGPoint(x: cos(points), y: sin(points)), perp = CGPoint(x: -dir.y, y: dir.x)
            // The outline goes round the toe end only (as on the sitting paw), not across the wrist.
            strokeToeEnd(in: ctx, pawRect: pawRect, end: end, angle: atan2(dir.y, dir.x) + .pi / 2, pawR: pawR)
            for k in [-1.0, 1.0] as [CGFloat] {
                let tip = CGPoint(x: end.x + dir.x * pawR * 0.80 + perp.x * k * pawR * 0.34,
                                  y: end.y + dir.y * pawR * 0.80 + perp.y * k * pawR * 0.34)
                ctx.move(to: tip)
                ctx.addLine(to: CGPoint(x: tip.x - dir.x * pawR * 0.42, y: tip.y - dir.y * pawR * 0.42))
                ctx.strokePath()
            }
        }
        ctx.restoreGState()
    }

    /// The paw's outline, only the half toward the toes (`angle` turns local "up" to where the paw points), so no
    /// line crosses the wrist.
    private static func strokeToeEnd(in ctx: Canvas, pawRect: CGRect, end: CGPoint, angle: CGFloat, pawR: CGFloat) {
        ctx.saveGState()
        ctx.translateBy(x: end.x, y: end.y); ctx.rotate(by: angle)
        ctx.clip(to: CGRect(x: -3 * pawR, y: -3 * pawR, width: 6 * pawR, height: 3.1 * pawR))
        ctx.rotate(by: -angle); ctx.translateBy(x: -end.x, y: -end.y)
        ctx.strokeEllipse(in: pawRect)
        ctx.restoreGState()
    }

    // MARK: - AirPods

    /// Each bud is drawn twice at the same spot: once behind the head silhouette and once in front.
    /// The front copy fades out as an in-ear bud turns to the far side, so it slips behind the head smoothly.
    private static func drawEarbuds(in ctx: Canvas, physics: CatPhysics, pose: CatPhysics.EarbudPose, behindHead: Bool) {
        for isLeft in [true, false] {
            let sign: CGFloat = isLeft ? -1 : 1
            let (ear, z) = physics.earbudAnchor3D(isLeft: isLeft)
            let facing = CatPhysics.smoothstep(-16, -4, z)
            let alpha = behindHead ? pose.alpha * pose.inEar : pose.alpha * (1 - pose.inEar * (1 - facing))
            let paw = isLeft ? physics.leftPaw.point : physics.rightPaw.point
            let offset = CatPhysics.earbudHoldOffset(isLeft: isLeft)
            let held = CGPoint(x: paw.x + offset.x, y: paw.y + offset.y)
            let t = pose.inEar
            let pos = CGPoint(x: held.x + (ear.x - held.x) * t, y: held.y + (ear.y - held.y) * t)
            // The stem points down and outward along the ear's outer edge (about 43°), held the same
            // way in the paw so the bud doesn't spin as it goes in; in the ear it also tilts with the head.
            let rotation = (physics.headTilt.value + physics.earbudLean(isLeft: isLeft)) * t - sign * CatRenderer.earbudStemAngle
            drawAirPod(in: ctx, at: pos, isLeft: isLeft, rotation: rotation, scale: pose.scale, alpha: alpha)
        }
    }

    static let earbudStemAngle: CGFloat = 0.75

    /// One white AirPod seen from outside, as it looks when worn: the silicone tip hidden in the ear
    /// (only a sliver peeks out toward the ear), a rounded shell flowing into the stem, the black oval
    /// mesh where shell meets stem, and a silver cap at the stem's end. Local +y runs down the stem.
    private static func drawAirPod(in ctx: Canvas, at p: CGPoint, isLeft: Bool, rotation: CGFloat, scale: CGFloat, alpha: CGFloat) {
        guard alpha > 0.01, scale > 0.01 else { return }
        let sign: CGFloat = isLeft ? -1 : 1
        let white = rgb(0xF9F9F7), shade = rgb(0xDCDEE1), edge = rgb(0x7E8187)
        ctx.saveGState()
        ctx.setAlpha(alpha)
        ctx.translateBy(x: p.x, y: p.y)
        ctx.rotate(by: rotation)
        ctx.scaleBy(x: scale, y: scale)
        ctx.beginTransparencyLayer(auxiliaryInfo: nil)   // so the overlapping parts fade out as one piece

        // Silicone ear tip: tucked behind the shell, peeking out below it on the face side.
        let tip = CGRect(x: -sign * 3.6 - 2.9, y: 1.4 - 2.3, width: 5.8, height: 4.6)
        ctx.setFillColor(edge.cgColor); ctx.fillEllipse(in: tip.insetBy(dx: -0.75, dy: -0.75))
        ctx.setFillColor(rgb(0xE4E6E9).cgColor); ctx.fillEllipse(in: tip)

        // Shell + stem as one white shape with a single grey outline.
        let shell = CGPath(ellipseIn: CGRect(x: -5.0, y: -4.8, width: 10.0, height: 9.4), transform: nil)
        let stem = CGPath(roundedRect: CGRect(x: -2.25, y: 0, width: 4.5, height: 13.0),
                          cornerWidth: 2.1, cornerHeight: 2.1, transform: nil)
        ctx.setStrokeColor(edge.cgColor); ctx.setLineWidth(1.5)
        ctx.addPath(shell); ctx.addPath(stem); ctx.strokePath()
        ctx.setFillColor(white.cgColor)
        ctx.addPath(shell); ctx.fillPath()
        ctx.addPath(stem); ctx.fillPath()

        // Soft shading on the side away from the light, clipped to the white shape.
        ctx.saveGState()
        ctx.addPath(shell); ctx.addPath(stem); ctx.clip()
        ctx.setFillColor(shade.cgColor)
        ctx.fill(CGRect(x: sign * 1.2, y: -6, width: sign * 5, height: 20).standardized)
        ctx.restoreGState()

        // Silver cap at the end of the stem.
        ctx.setFillColor(rgb(0xB8BBC0).cgColor)
        ctx.addPath(CGPath(roundedRect: CGRect(x: -2.25, y: 11.2, width: 4.5, height: 1.8),
                           cornerWidth: 0.9, cornerHeight: 0.9, transform: nil))
        ctx.fillPath()

        // Black oval mesh at the top of the stem, along its length.
        ctx.setFillColor(rgb(0x1D1E21).cgColor)
        ctx.addPath(CGPath(roundedRect: CGRect(x: -1.05, y: -1.4, width: 2.1, height: 4.4),
                           cornerWidth: 1.05, cornerHeight: 1.05, transform: nil))
        ctx.fillPath()

        // Highlight on the shell.
        ctx.setFillColor(NSColor.white.cgColor)
        ctx.fillEllipse(in: CGRect(x: -sign * 2.4 - 1.2, y: -3.6, width: 2.4, height: 1.5))

        ctx.endTransparencyLayer()
        ctx.restoreGState()
    }

    // MARK: - Floating Mechanical Keycap Popups

    private static let badgeFont = NSFont.systemFont(ofSize: 11.5, weight: .bold)
    private static let longBadgeFont = NSFont.systemFont(ofSize: 10.0, weight: .bold)
    private static let badgeInk = NSColor(calibratedRed: 0.12, green: 0.12, blue: 0.14, alpha: 1.0)
    private static let badgeEdge = NSColor(calibratedRed: 0.15, green: 0.15, blue: 0.17, alpha: 0.95).cgColor
    private static let badgeFace = NSColor(calibratedRed: 0.975, green: 0.972, blue: 0.952, alpha: 1.0).cgColor
    private static let badgeOutline = NSColor(calibratedRed: 0.16, green: 0.16, blue: 0.18, alpha: 1.0).cgColor

    private static func drawFloatingKeycaps(in ctx: Canvas, physics: CatPhysics) {
        for badge in physics.floatingKeycaps {
            let progress = badge.age / badge.lifetime
            // Spring pop-in scale (starts crisp and readable immediately!)
            let scale: CGFloat
            if badge.age < 0.09 {
                let t = badge.age / 0.09
                scale = 0.72 + 0.38 * sin(t * .pi * 0.65)
            } else if badge.age < 0.18 {
                let t = (badge.age - 0.09) / 0.09
                scale = 1.10 - 0.10 * t
            } else {
                scale = 1.0
            }

            let alpha: CGFloat = progress < 0.62 ? 1.0 : max(0, 1.0 - (progress - 0.62) / 0.38)

            let text = TextLine.cached(badge.label, font: badge.label.count <= 1 ? badgeFont : longBadgeFont, color: badgeInk)
            let strSize = text.size
            let w: CGFloat = max(23, ceil(strSize.width) + 12)
            let h: CGFloat = 22

            ctx.saveGState()
            ctx.setAlpha(alpha)
            ctx.translateBy(x: badge.position.x, y: badge.position.y)
            ctx.rotate(by: badge.rotation)
            ctx.scaleBy(x: scale, y: scale)

            // 3D bottom keycap edge / shadow
            let baseRect = CGRect(x: -w * 0.5, y: -h * 0.5 + 2.5, width: w, height: h)
            let basePath = CGPath(roundedRect: baseRect, cornerWidth: 5.5, cornerHeight: 5.5, transform: nil)
            ctx.setFillColor(badgeEdge)
            ctx.addPath(basePath)
            ctx.fillPath()

            // Crisp white mechanical keycap top face
            let faceRect = CGRect(x: -w * 0.5, y: -h * 0.5, width: w, height: h)
            let facePath = CGPath(roundedRect: faceRect, cornerWidth: 5.2, cornerHeight: 5.2, transform: nil)
            ctx.setFillColor(badgeFace)
            ctx.addPath(facePath)
            ctx.fillPath()

            ctx.setStrokeColor(badgeOutline)
            ctx.setLineWidth(1.45)
            ctx.addPath(facePath)
            ctx.strokePath()

            // Centered bold key label
            text.draw(at: CGPoint(x: -strSize.width * 0.5, y: -strSize.height * 0.5 - 0.5), in: ctx)

            ctx.restoreGState()
        }
    }

    // MARK: - Subtle Petting Sparkles & Sleep Z

    /// A cartoon mosquito (side view, facing right): round grey body with stripes, a big head with one
    /// white eye, a long nose, two chunky wings that flap, and three bent legs. Bold dark outlines keep it
    /// readable on any background, including a black coat.
    static func drawMosquito(in ctx: Canvas, mosquito m: CatPhysics.Mosquito, time: CGFloat) {
        ctx.saveGState()
        ctx.translateBy(x: m.position.x, y: m.position.y)
        if m.facingLeft { ctx.scaleBy(x: -1, y: 1) }
        ctx.rotate(by: m.tilt)
        ctx.scaleBy(x: 1.15, y: 1.15)
        let outline = CGColor(red: 0.12, green: 0.12, blue: 0.16, alpha: 1)
        let bodyFill = CGColor(red: 0.42, green: 0.42, blue: 0.48, alpha: 1)
        ctx.setLineCap(.round)
        ctx.setLineJoin(.round)

        // Legs: three bent lines hanging under the body
        ctx.setStrokeColor(outline)
        ctx.setLineWidth(1.1)
        for i in 0..<3 {
            let x = -2.5 + CGFloat(i) * 2.6
            ctx.move(to: CGPoint(x: x, y: 2.5))
            ctx.addLine(to: CGPoint(x: x - 2.2, y: 6.0))
            ctx.addLine(to: CGPoint(x: x - 1.2, y: 9.5))
        }
        ctx.strokePath()

        // Back wing (behind the body), flapping opposite to the front one
        let flap = sin(time * 38)
        func wing(_ angle: CGFloat, alpha: CGFloat) {
            ctx.saveGState()
            ctx.translateBy(x: -1.0, y: -2.6)
            ctx.rotate(by: angle)
            let r = CGRect(x: -1.0, y: -3.2, width: 10.5, height: 6.4)
            ctx.setFillColor(CGColor(red: 0.86, green: 0.94, blue: 1.0, alpha: alpha))
            ctx.fillEllipse(in: r)
            ctx.setStrokeColor(outline.copy(alpha: 0.75)!)
            ctx.setLineWidth(0.9)
            ctx.strokeEllipse(in: r)
            ctx.restoreGState()
        }
        wing(-2.2 - flap * 0.35, alpha: 0.55)

        // Long nose
        ctx.setStrokeColor(outline)
        ctx.setLineWidth(1.4)
        ctx.move(to: CGPoint(x: 6.5, y: 0.8))
        ctx.addLine(to: CGPoint(x: 13.5, y: 3.4))
        ctx.strokePath()

        // Abdomen (tilted down at the back) with two stripes
        ctx.saveGState()
        ctx.translateBy(x: -5.2, y: 1.4)
        ctx.rotate(by: 0.32)
        let abdomen = CGRect(x: -5.5, y: -3.0, width: 11, height: 6)
        ctx.setFillColor(bodyFill)
        ctx.fillEllipse(in: abdomen)
        ctx.addEllipse(in: abdomen)
        ctx.clip()
        ctx.setStrokeColor(outline.copy(alpha: 0.55)!)
        ctx.setLineWidth(1.3)
        for x in [-2.0, 1.2] as [CGFloat] {
            ctx.move(to: CGPoint(x: x, y: -3.2))
            ctx.addQuadCurve(to: CGPoint(x: x, y: 3.2), control: CGPoint(x: x + 1.4, y: 0))
        }
        ctx.strokePath()
        ctx.resetClip()
        ctx.setStrokeColor(outline)
        ctx.setLineWidth(1.1)
        ctx.strokeEllipse(in: abdomen)
        ctx.restoreGState()

        // Head with a big white eye
        let head = CGRect(x: -0.6, y: -4.2, width: 8.0, height: 7.6)
        ctx.setFillColor(bodyFill)
        ctx.fillEllipse(in: head)
        ctx.setStrokeColor(outline)
        ctx.setLineWidth(1.1)
        ctx.strokeEllipse(in: head)
        let eye = CGRect(x: 2.6, y: -3.0, width: 4.0, height: 4.0)
        ctx.setFillColor(CGColor(gray: 1, alpha: 1))
        ctx.fillEllipse(in: eye)
        ctx.setLineWidth(0.7)
        ctx.strokeEllipse(in: eye)
        ctx.setFillColor(outline)
        ctx.fillEllipse(in: CGRect(x: 4.4, y: -1.9, width: 1.9, height: 1.9))

        // Front wing
        wing(-2.6 + flap * 0.35, alpha: 0.72)
        ctx.restoreGState()
    }

    /// A small pink tongue from the mouth to the fur it licks: a rounded tip with a crease down the middle. `bend` (canvas
    /// points) bows it as it drags along the fur.
    private static func drawGroomTongue(in ctx: Canvas, from mouth: CGPoint, to tip: CGPoint, bend: CGFloat) {
        let dx = tip.x - mouth.x, dy = tip.y - mouth.y, length = hypot(dx, dy) + 2
        let half = min(3.9, 1.6 + length * 0.35)
        ctx.saveGState()
        ctx.translateBy(x: mouth.x, y: mouth.y)
        ctx.rotate(by: atan2(dy, dx) - .pi / 2)
        // Narrow at the lips, widest near the tip.
        let path = CGMutablePath(), bow = bend * min(1, length / 10)
        path.move(to: CGPoint(x: -half * 0.55, y: 0))
        path.addCurve(to: CGPoint(x: 0, y: length), control1: CGPoint(x: -half * 1.25 + bow, y: length * 0.45), control2: CGPoint(x: -half * 1.1, y: length))
        path.addCurve(to: CGPoint(x: half * 0.55, y: 0), control1: CGPoint(x: half * 1.1, y: length), control2: CGPoint(x: half * 1.25 + bow, y: length * 0.45))
        path.addQuadCurve(to: CGPoint(x: -half * 0.55, y: 0), control: CGPoint(x: 0, y: -1.4))
        path.closeSubpath()
        ctx.setFillColor(rgb(0xF08FA4).cgColor)
        ctx.addPath(path)
        ctx.fillPath()
        ctx.setStrokeColor(rgb(0xD4677F).cgColor)
        ctx.setLineWidth(0.9)
        ctx.setLineCap(.round)
        ctx.move(to: CGPoint(x: 0, y: 0.8))
        ctx.addQuadCurve(to: CGPoint(x: bow * 0.6, y: length * 0.6), control: CGPoint(x: bow * 0.3, y: length * 0.35))
        ctx.strokePath()
        ctx.restoreGState()
    }

    /// The open mouth of a yawn: a rounded dark-rose opening with a pink tongue and two little fangs.
    private static func drawYawnMouth(in ctx: Canvas, yawRad: CGFloat, pitchRad: CGFloat, open: CGFloat) {
        let top = projectHead3D(x: 0, y: 13, z: 29, yawRad: yawRad, pitchRad: pitchRad).pt
        let foreshortenX = max(0.7, cos(yawRad))
        let w = (8 + 9 * open) * foreshortenX
        let h = (2 + 19 * open) * max(0.75, cos(pitchRad))
        let mouth = CGRect(x: top.x - w / 2, y: top.y, width: w, height: h)
        ctx.saveGState()
        ctx.setFillColor(rgb(0x7A2436).cgColor)
        ctx.fillEllipse(in: mouth)
        ctx.addEllipse(in: mouth)
        ctx.clip()
        ctx.setFillColor(rgb(0xF08FA4).cgColor)   // tongue
        ctx.fillEllipse(in: CGRect(x: mouth.midX - w * 0.36, y: mouth.maxY - h * 0.42, width: w * 0.72, height: h * 0.6))
        ctx.setFillColor(NSColor.white.cgColor)   // fangs
        for side: CGFloat in [-1, 1] where open > 0.4 {
            let fx = mouth.midX + side * w * 0.27
            ctx.move(to: CGPoint(x: fx - 1.6, y: mouth.minY))
            ctx.addLine(to: CGPoint(x: fx + 1.6, y: mouth.minY))
            ctx.addLine(to: CGPoint(x: fx, y: mouth.minY + 3.6 * open))
            ctx.closePath()
            ctx.fillPath()
        }
        ctx.restoreGState()
    }

    /// A ball of rose yarn: wound strands that turn as it rolls, a loose end on the desk, a soft shadow.
    static func drawYarnBall(in ctx: Canvas, center c: CGPoint, spin: CGFloat) {
        let r = CatPhysics.yarnRadius
        ctx.saveGState()
        ctx.setFillColor(NSColor(white: 0, alpha: 0.13).cgColor)
        ctx.fillEllipse(in: CGRect(x: c.x - r * 0.95, y: c.y + r - 2.2, width: r * 1.9, height: 4.4))
        // The loose end trailing on the desk.
        ctx.setStrokeColor(rgb(0xD9506C).cgColor)
        ctx.setLineWidth(1.6)
        ctx.setLineCap(.round)
        ctx.move(to: CGPoint(x: c.x + r * 0.55, y: c.y + r * 0.8))
        ctx.addCurve(to: CGPoint(x: c.x + r * 2.1, y: c.y + r * 0.7),
                     control1: CGPoint(x: c.x + r * 1.0, y: c.y + r * 1.35),
                     control2: CGPoint(x: c.x + r * 1.7, y: c.y + r * 1.15))
        ctx.strokePath()
        // The ball.
        let ball = CGRect(x: c.x - r, y: c.y - r, width: r * 2, height: r * 2)
        ctx.setFillColor(rgb(0xEE6F86).cgColor)
        ctx.fillEllipse(in: ball)
        ctx.saveGState()
        ctx.addEllipse(in: ball)
        ctx.clip()
        ctx.setStrokeColor(rgb(0xC2415E).cgColor)
        ctx.setLineWidth(1.25)
        for (angle, count) in [(spin, 4), (spin + 1.25, 3)] as [(CGFloat, Int)] {
            ctx.saveGState()
            ctx.translateBy(x: c.x, y: c.y)
            ctx.rotate(by: angle)
            for i in 0..<count {   // wound strands: arcs across the ball
                let off = (CGFloat(i) - CGFloat(count - 1) / 2) * r * 0.48
                ctx.move(to: CGPoint(x: -r * 1.1, y: off))
                ctx.addQuadCurve(to: CGPoint(x: r * 1.1, y: off), control: CGPoint(x: 0, y: off - r * 0.55))
            }
            ctx.strokePath()
            ctx.restoreGState()
        }
        ctx.restoreGState()
        ctx.setStrokeColor(rgb(0xB23A55).cgColor)
        ctx.setLineWidth(1.2)
        ctx.strokeEllipse(in: ball)
        // A soft highlight.
        ctx.setStrokeColor(NSColor(white: 1, alpha: 0.45).cgColor)
        ctx.setLineWidth(1.6)
        ctx.addArc(center: c, radius: r * 0.68, startAngle: .pi * 1.08, endAngle: .pi * 1.42, clockwise: false)
        ctx.strokePath()
        ctx.restoreGState()
    }

    /// The 💢 anger mark, drawn as four small red curved strokes (no emoji font needed).
    static func drawAngerMark(in ctx: Canvas, at center: CGPoint, size: CGFloat, alpha: CGFloat) {
        ctx.saveGState()
        ctx.setStrokeColor(NSColor(calibratedRed: 0.89, green: 0.17, blue: 0.16, alpha: alpha).cgColor)
        ctx.setLineWidth(size * 0.17)
        ctx.setLineCap(.round)
        let a = size * 0.16, b = size * 0.62
        for (sx, sy) in [(1.0, 1.0), (-1.0, 1.0), (1.0, -1.0), (-1.0, -1.0)] as [(CGFloat, CGFloat)] {
            ctx.move(to: CGPoint(x: center.x + sx * a, y: center.y + sy * b))
            ctx.addQuadCurve(to: CGPoint(x: center.x + sx * b, y: center.y + sy * a),
                             control: CGPoint(x: center.x + sx * a * 1.2, y: center.y + sy * a * 1.2))
            ctx.strokePath()
        }
        ctx.restoreGState()
    }

    /// A floating music note or sleep "z", its font `size` points tall.
    private static func drawSparkleText(_ text: String, size: CGFloat, base: CGFloat, color: NSColor, at p: CGPoint, in ctx: Canvas) {
        if let cg = ctx.cgContext {
            let attrs: [NSAttributedString.Key: Any] = [.font: NSFont.systemFont(ofSize: size, weight: .bold), .foregroundColor: color]
            NSGraphicsContext.saveGraphicsState()
            NSGraphicsContext.current = NSGraphicsContext(cgContext: cg, flipped: true)
            NSAttributedString(string: text, attributes: attrs).draw(at: p)
            NSGraphicsContext.restoreGraphicsState()
        } else {
            // The GPU: one picture of the text at its base size, scaled as it grows while floating up.
            let line = TextLine.cached(text, font: NSFont.systemFont(ofSize: base, weight: .bold), color: color)
            ctx.saveGState()
            ctx.translateBy(x: p.x, y: p.y)
            ctx.scaleBy(x: size / base, y: size / base)
            line.draw(at: .zero, in: ctx)
            ctx.restoreGState()
        }
    }

    private static func drawSparkles(in ctx: Canvas, physics: CatPhysics, eyeTheme: EyeColorTheme) {
        for sp in physics.sparkles {
            let p = sp.age / sp.lifetime
            let alpha = sin(min(1.0, p) * .pi)
            ctx.saveGState()
            ctx.setAlpha(alpha * 0.85)
            if let note = sp.note {
                drawSparkleText(note, size: 12 + p * 2, base: 12, color: drawingEyes ?? eyeTheme.primaryColor, at: sp.position, in: ctx)
            } else if sp.isSleepZ {
                drawSparkleText("z", size: 11 + p * 3, base: 11, color: drawingEyes ?? eyeTheme.primaryColor, at: sp.position, in: ctx)
            } else {
                // Tiny glowing chartreuse 4-point star
                let r: CGFloat = 3.5 + p * 1.5
                ctx.translateBy(x: sp.position.x, y: sp.position.y)
                ctx.setFillColor((drawingEyes ?? eyeTheme.primaryColor).cgColor)
                let star = CGMutablePath()
                star.move(to: CGPoint(x: 0, y: -r))
                star.addQuadCurve(to: CGPoint(x: r, y: 0), control: CGPoint(x: 0.8, y: -0.8))
                star.addQuadCurve(to: CGPoint(x: 0, y: r), control: CGPoint(x: 0.8, y: 0.8))
                star.addQuadCurve(to: CGPoint(x: -r, y: 0), control: CGPoint(x: -0.8, y: 0.8))
                star.addQuadCurve(to: CGPoint(x: 0, y: -r), control: CGPoint(x: -0.8, y: -0.8))
                star.closeSubpath()
                ctx.addPath(star)
                ctx.fillPath()
            }
            ctx.restoreGState()
        }
    }

    // MARK: - Non-Intrusive Permission Pill

    private static let pillFont = NSFont.systemFont(ofSize: 10.5, weight: .semibold)
    private static let pillInk = NSColor(calibratedRed: 0.95, green: 0.97, blue: 0.90, alpha: 1.0)

    private static func drawPermissionPill(in ctx: Canvas) {
        let r = permissionPillRect
        let path = CGPath(roundedRect: r, cornerWidth: 11, cornerHeight: 11, transform: nil)

        ctx.saveGState()
        ctx.setFillColor(NSColor(calibratedRed: 0.11, green: 0.11, blue: 0.13, alpha: 0.90).cgColor)
        ctx.addPath(path)
        ctx.fillPath()

        ctx.setStrokeColor(NSColor(calibratedRed: 0.79, green: 0.95, blue: 0.25, alpha: 0.90).cgColor)
        ctx.setLineWidth(1.2)
        ctx.addPath(path)
        ctx.strokePath()

        let text = TextLine.cached(Loc.allowKeyboardAccess, font: pillFont, color: pillInk)
        text.draw(at: CGPoint(x: r.midX - text.size.width * 0.5, y: r.midY - text.size.height * 0.5 - 0.5), in: ctx)

        ctx.restoreGState()
    }

    // MARK: - Geometry & Color Helpers

    private static func keycapLegend(_ key: PhysicalKey) -> String {
        switch key {
        case .escape: return "ESC"
        case .tab: return "⇥"
        case .capsLock: return "⇪"
        case .leftShift, .rightShift: return "⇧"
        case .leftControl, .rightControl: return "⌃"
        case .leftOption, .rightOption: return "⌥"
        case .leftCommand, .rightCommand: return "⌘"
        case .backspace: return "⌫"
        case .enter: return "↵"
        case .space: return ""
        default: return key.badgeLabel
        }
    }

    private static func offsetY(_ pt: CGPoint, _ dy: CGFloat) -> CGPoint {
        CGPoint(x: pt.x, y: pt.y + dy)
    }

    private static func quadPoint(_ p0: CGPoint, _ p1: CGPoint, _ p2: CGPoint, t: CGFloat) -> CGPoint {
        let mt = 1 - t
        return CGPoint(
            x: mt * mt * p0.x + 2 * mt * t * p1.x + t * t * p2.x,
            y: mt * mt * p0.y + 2 * mt * t * p1.y + t * t * p2.y
        )
    }

    private static func quadTangent(_ p0: CGPoint, _ p1: CGPoint, _ p2: CGPoint, t: CGFloat) -> CGPoint {
        let mt = 1 - t
        return CGPoint(
            x: 2 * mt * (p1.x - p0.x) + 2 * t * (p2.x - p1.x),
            y: 2 * mt * (p1.y - p0.y) + 2 * t * (p2.y - p1.y)
        )
    }

    private static func roundedQuadPath(
        tl: CGPoint, tr: CGPoint, br: CGPoint, bl: CGPoint, radius: CGFloat
    ) -> CGPath {
        let p = CGMutablePath()
        let midTop = CGPoint(x: (tl.x + tr.x) * 0.5, y: (tl.y + tr.y) * 0.5)
        p.move(to: midTop)
        p.addArc(tangent1End: tr, tangent2End: br, radius: radius)
        p.addArc(tangent1End: br, tangent2End: bl, radius: radius)
        p.addArc(tangent1End: bl, tangent2End: tl, radius: radius)
        p.addArc(tangent1End: tl, tangent2End: tr, radius: radius)
        p.closeSubpath()
        return p
    }

    private static func blendColor(_ a: NSColor, _ b: NSColor, t: CGFloat) -> NSColor {
        let ca = a.usingColorSpace(.deviceRGB) ?? a
        let cb = b.usingColorSpace(.deviceRGB) ?? b
        let clamped = max(0, min(1, t))
        return NSColor(
            calibratedRed: ca.redComponent + (cb.redComponent - ca.redComponent) * clamped,
            green: ca.greenComponent + (cb.greenComponent - ca.greenComponent) * clamped,
            blue: ca.blueComponent + (cb.blueComponent - ca.blueComponent) * clamped,
            alpha: ca.alphaComponent + (cb.alphaComponent - ca.alphaComponent) * clamped
        )
    }

    private static func drawRadialGlow(in ctx: Canvas, center: CGPoint, radius: CGFloat, color: NSColor) {
        let cs = CGColorSpaceCreateDeviceRGB()
        let colors = [color.cgColor, color.withAlphaComponent(0.0).cgColor] as CFArray
        let locs: [CGFloat] = [0.0, 1.0]
        if let grad = CGGradient(colorsSpace: cs, colors: colors, locations: locs) {
            ctx.saveGState()
            ctx.drawRadialGradient(
                grad,
                startCenter: center, startRadius: 0,
                endCenter: center, endRadius: radius,
                options: []
            )
            ctx.restoreGState()
        }
    }
}
