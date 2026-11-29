// Keyboard pixel check: the current keyboard drawing against a reference version's (see scripts/check-keyboard.sh),
// on every keyboard style, with key labels on and off, at 1x and 2x, with no key lit and with keys lit at several
// glow levels and in every glow color, and in a Cat Link friend's keyboard style and glow color between this
// Mac's own. Only the keyboard is drawn (and compared), so changes to the rest of the cat don't matter here.
// Then every key is lit on its own, so a renderer that redraws only around lit keys is checked for each key. Last,
// typing across the keyboard (each key lit while the two before it fade), so a picture kept between frames is checked.
// Every frame is drawn by one renderer in a row, changing one thing at a time and then in a shuffled order,
// so a saved picture that isn't rebuilt when it should be shows up as a difference.
// Limit: at most 1 per color channel. Prints the largest difference and how many pixels differ.
//   check <output folder> [reference name]
import AppKit
import CoreGraphics

final class RenderSettings {
    static let shared = RenderSettings()
    var coatTheme = CatCoatTheme.classicBlack
    var eyeTheme = EyeColorTheme.neonChartreuse
    var keyboardTheme = KeyboardTheme.classicMilk
    var showKeyBadges = false
    var showKeyLegends = false
}

struct Scene: CustomStringConvertible {
    var scale: Int
    var theme: KeyboardTheme
    var legends: Bool
    var eye = EyeColorTheme.neonChartreuse
    var lit: [PhysicalKey: CGFloat] = [:]
    var name = "no key lit"
    /// The friend's cat (Cat Link): its keyboard is drawn in the friend's style and glow color, not this Mac's.
    var friend: (keyboard: KeyboardTheme, eye: EyeColorTheme)? = nil
    var description: String {
        let whose = friend.map { "friend's keyboard (\($0.keyboard), \($0.eye))" } ?? "own keyboard"
        return "\(scale)x \(theme) labels \(legends ? "on" : "off") \(eye), \(whose), \(name)"
    }
}

let pointWidth = 360, pointHeight = 320
let output = URL(fileURLWithPath: CommandLine.arguments.count > 1 ? CommandLine.arguments[1] : NSTemporaryDirectory())
let referenceName = CommandLine.arguments.count > 2 ? CommandLine.arguments[2] : "the reference"
try? FileManager.default.createDirectory(at: output, withIntermediateDirectories: true)

func render(_ scene: Scene, reference: Bool) -> CGContext {
    let p = CatPhysics()
    p.keyGlow = scene.lit
    let keyboard = scene.friend?.keyboard ?? scene.theme, eye = scene.friend?.eye ?? scene.eye
    let s = RenderSettings.shared
    s.keyboardTheme = scene.theme; s.showKeyLegends = scene.legends; s.eyeTheme = scene.eye
    let w = pointWidth * scene.scale, h = pointHeight * scene.scale
    let ctx = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w * 4,
                        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    ctx.translateBy(x: 0, y: CGFloat(h))
    ctx.scaleBy(x: CGFloat(scene.scale), y: -CGFloat(scene.scale))
    // What the app has already drawn under the keyboard: half-transparent on the left half, nothing on the right,
    // so a picture pasted over the frame is checked on both.
    ctx.setFillColor(CGColor(srgbRed: 0.85, green: 0.35, blue: 0.2, alpha: 0.5))
    ctx.fill(CGRect(x: 0, y: 0, width: CGFloat(pointWidth) / 2, height: CGFloat(pointHeight)))
    if reference {
        ReferenceRenderer.drawKeyboard(in: ctx, physics: p, theme: keyboard, eyeTheme: eye, showLegends: scene.legends)
    } else {
        CurrentRenderer.drawKeyboard(in: ctx, physics: p, theme: keyboard, eyeTheme: eye, showLegends: scene.legends)
    }
    return ctx
}

func bytes(_ ctx: CGContext) -> UnsafeBufferPointer<UInt8> {
    UnsafeBufferPointer(start: ctx.data!.assumingMemoryBound(to: UInt8.self), count: ctx.bytesPerRow * ctx.height)
}

func save(_ ctx: CGContext, _ name: String) {
    let rep = NSBitmapImageRep(cgImage: ctx.makeImage()!)
    try? rep.representation(using: .png, properties: [:])?.write(to: output.appendingPathComponent(name))
}

/// A picture of where two frames differ: black = same, red = differs by 1, white = more.
func diffImage(_ a: CGContext, _ b: CGContext) -> CGContext {
    let ctx = CGContext(data: nil, width: a.width, height: a.height, bitsPerComponent: 8, bytesPerRow: a.width * 4,
                        space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    let x = bytes(a), y = bytes(b)
    let out = ctx.data!.assumingMemoryBound(to: UInt8.self)
    for i in stride(from: 0, to: x.count, by: 4) {
        var d = 0
        for c in 0..<4 { d = max(d, abs(Int(x[i + c]) - Int(y[i + c]))) }
        out[i] = d == 0 ? 0 : 255; out[i + 1] = d > 1 ? 255 : 0; out[i + 2] = d > 1 ? 255 : 0; out[i + 3] = 255
    }
    return ctx
}

// ---- The scenes ----
let keys = PhysicalKey.allCases
let one = PhysicalKey(rawValue: "f") ?? keys[keys.count / 2]
let several: [PhysicalKey: CGFloat] = [keys[1]: 1, keys[16]: 0.75, keys[30]: 0.5, keys[45]: 0.2, (PhysicalKey(rawValue: "space") ?? keys.last!): 0.9]
var allLit: [PhysicalKey: CGFloat] = [:]
for k in keys { allLit[k] = 1 }

var scenes: [Scene] = []
for scale in [2, 1] {
    for legends in [false, true] {
        for theme in KeyboardTheme.allCases {
            let base = Scene(scale: scale, theme: theme, legends: legends)
            func with(_ change: (inout Scene) -> Void) -> Scene { var s = base; change(&s); return s }
            scenes.append(base)                                                          // first draw
            scenes.append(with { $0.name = "no key lit, again" })                        // drawn again
            for glow: CGFloat in [1, 0.5, 0.1, 0.04] {                                    // a key fading out
                scenes.append(with { $0.lit = [one: glow]; $0.name = "one key at \(glow)" })
            }
            scenes.append(with { $0.lit = several; $0.name = "several keys" })
            scenes.append(with { $0.lit = allLit; $0.name = "every key lit" })
            for eye in EyeColorTheme.allCases where eye != .neonChartreuse {             // the glow color
                scenes.append(with { $0.eye = eye; $0.lit = [one: 1]; $0.name = "one key at 1" })
            }
            scenes.append(with { $0.name = "no key lit, after typing" })                 // back to no key lit
            // With Cat Link the app draws two cats, one after the other, every frame: the friend's keyboard in the
            // friend's style (never this Mac's here) and glow color, then this Mac's own.
            let styles = KeyboardTheme.allCases
            let other = styles[(styles.firstIndex(of: theme)! + 1) % styles.count]
            let friend = (keyboard: other, eye: EyeColorTheme.iceCyan)
            scenes.append(with { $0.friend = friend })
            scenes.append(base)
            scenes.append(with { $0.friend = friend; $0.name = "no key lit, again" })
            scenes.append(with { $0.friend = friend; $0.lit = [one: 1]; $0.name = "one key at 1" })
            scenes.append(with { $0.lit = [one: 1]; $0.name = "one key at 1" })
            scenes.append(with { $0.friend = friend; $0.name = "no key lit, after typing" })
            scenes.append(base)
        }
    }
}
// Then the same scenes in a fixed shuffled order: every kind of change between two frames.
var seed: UInt64 = 0x5EED
func next() -> UInt64 { seed = seed &* 6364136223846793005 &+ 1442695040888963407; return seed >> 33 }
var shuffled = scenes
for i in stride(from: shuffled.count - 1, to: 0, by: -1) { shuffled.swapAt(i, Int(next() % UInt64(i + 1))) }
scenes += shuffled
// Then every key alone, fully pressed, with labels on (the geometry is the same in every style): a renderer that
// redraws only the area around a lit key must still draw every neighbor (and label) that reaches into it.
for scale in [2, 1] {
    for key in keys {
        scenes.append(Scene(scale: scale, theme: .classicMilk, legends: true, lit: [key: 1], name: "\(key) alone at 1"))
    }
}
// Then typing across the keyboard, along the rows and then down the columns: each key fully lit while the two before
// it fade, ending with no key lit. A renderer that keeps a picture from one frame to the next must not leave an
// earlier frame's keys or glow behind where the next lit keys' areas overlap.
let rowStarts: [PhysicalKey] = [.escape, .tab, .capsLock, .leftShift, .leftControl, .grave]
let rows: [[PhysicalKey]] = (0..<rowStarts.count - 1).map { r in
    Array(keys[keys.firstIndex(of: rowStarts[r])!..<keys.firstIndex(of: rowStarts[r + 1])!])
}
let columns: [PhysicalKey] = (0..<rows.map(\.count).max()!).flatMap { c in rows.compactMap { c < $0.count ? $0[c] : nil } }
for scale in [2, 1] {
    for (walk, name) in [(keys, "along the rows"), (columns, "down the columns")] {
        for (i, key) in walk.enumerated() {
            var lit: [PhysicalKey: CGFloat] = [key: 1]
            if i >= 1 { lit[walk[i - 1]] = 0.5 }
            if i >= 2 { lit[walk[i - 2]] = 0.1 }
            scenes.append(Scene(scale: scale, theme: .midnightHacker, legends: true, lit: lit, name: "typing \(name): \(key)"))
        }
        scenes.append(Scene(scale: scale, theme: .midnightHacker, legends: true, name: "no key lit, after typing \(name)"))
    }
}

// ---- Compare ----
var worst = (diff: 0, pixels: 0, index: -1)
var framesDiffering = 0, pixelsDiffering = 0, failures: [String] = []
for (index, scene) in scenes.enumerated() {
    let current = render(scene, reference: false)
    let reference = render(scene, reference: true)
    let a = bytes(current), b = bytes(reference)
    var maxDiff = 0, differ = 0
    for i in stride(from: 0, to: a.count, by: 4) {
        var d = 0
        for c in 0..<4 { d = max(d, abs(Int(a[i + c]) - Int(b[i + c]))) }
        if d > 0 { differ += 1; maxDiff = max(maxDiff, d) }
    }
    if differ > 0 { framesDiffering += 1; pixelsDiffering += differ }
    if maxDiff > worst.diff || (maxDiff == worst.diff && differ > worst.pixels) { worst = (maxDiff, differ, index) }
    if maxDiff > 1 {
        failures.append("frame \(index) (\(scene)): \(differ) pixels differ, up to \(maxDiff)")
        if failures.count == 1 {
            save(current, "keyboard-current.png"); save(reference, "keyboard-reference.png")
            save(diffImage(current, reference), "keyboard-diff.png")
        }
    }
}

let summary = "\(scenes.count) frames (\(KeyboardTheme.allCases.count) keyboard styles, labels on/off, 1x and 2x, "
    + "keys lit at several glow levels, all \(EyeColorTheme.allCases.count) glow colors, the friend's keyboard in its own style, "
    + "every key lit alone, typing across the keyboard)"
let detail = "\(framesDiffering) frames differ, \(pixelsDiffering) pixels in all; largest difference \(worst.diff)"
    + (worst.index >= 0 && worst.diff > 0 ? " (\(worst.pixels) pixels in frame \(worst.index): \(scenes[worst.index]))" : "")
if failures.isEmpty {
    print("PASS: the keyboard drawing matches \(referenceName)'s within 1 per channel: \(summary). \(detail)")
} else {
    print("FAIL: the keyboard drawing differs from \(referenceName)'s by more than 1 per channel in \(failures.count) frames. \(detail)")
    for f in failures.prefix(10) { print("  " + f) }
    print("  First failing frame saved in \(output.path): keyboard-current.png, keyboard-reference.png, keyboard-diff.png")
    print("  If the keyboard's look changed on purpose, see the top of scripts/check-keyboard.sh.")
    exit(1)
}
