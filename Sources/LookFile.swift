import AppKit

// MARK: - Look files (.whiskulook)
//
// A look is paint on top of one of the four built-in cats, made on whisku.app or by an AI agent. The file rules
// are in docs/look-format.md. windows/src/LookFile.hpp has the same reader and the same checks, line for line;
// `--look-selftest tests/looks` runs the same test files in both apps (CI), so the two can't drift apart.

struct LookColor: Hashable {
    var r: UInt8, g: UInt8, b: UInt8, a: UInt8

    var nsColor: NSColor {
        NSColor(srgbRed: CGFloat(r) / 255, green: CGFloat(g) / 255, blue: CGFloat(b) / 255, alpha: CGFloat(a) / 255)
    }
    /// A color picked in the Colors panel, in sRGB (opaque).
    init?(_ color: NSColor) {
        guard let c = color.usingColorSpace(.sRGB) else { return nil }
        func byte(_ x: CGFloat) -> UInt8 { UInt8(max(0, min(255, (x * 255).rounded()))) }
        self.init(r: byte(c.redComponent), g: byte(c.greenComponent), b: byte(c.blueComponent), a: 255)
    }
    init(r: UInt8, g: UInt8, b: UInt8, a: UInt8) { self.r = r; self.g = g; self.b = b; self.a = a }

    /// "#RRGGBB", or "#RRGGBBAA" when it's see-through.
    var hex: String {
        String(format: "#%02X%02X%02X", r, g, b) + (a == 255 ? "" : String(format: "%02X", a))
    }

    /// "#RRGGBB" or "#RRGGBBAA" (hex, either case).
    static func parse(_ text: String) -> LookColor? {
        let bytes = Array(text.utf8)
        guard bytes.count == 7 || bytes.count == 9, bytes[0] == UInt8(ascii: "#") else { return nil }
        var values: [UInt8] = []
        var i = 1
        while i < bytes.count {
            guard let hi = LookJSON.hexValue(bytes[i]), let lo = LookJSON.hexValue(bytes[i + 1]) else { return nil }
            values.append(UInt8(hi << 4 | lo))
            i += 2
        }
        return LookColor(r: values[0], g: values[1], b: values[2], a: values.count == 4 ? values[3] : 255)
    }
}

/// `blank`: the black cat's shape with its own colors (white fur, gray whiskers, leg lines and outline), a cat to
/// paint from scratch. See `LookPaint.baseColors`.
enum LookBase: String, CaseIterable {
    case black, siamese, shorthair, orangeWhite, blank
}

enum LookColorKey: String, CaseIterable {
    case fur, nose, mouth, whiskers, outline, bodyOutline, pads, eyes
}

/// Left and right as you look at the cat; Front = fur side, Back = pad side.
enum LookPart: String, CaseIterable {
    case head, leftEar, rightEar, belly, back
    case leftArmFront, leftArmBack, rightArmFront, rightArmBack
    case leftHindFront, leftHindBack, rightHindFront, rightHindBack
    case tail

    /// No pose shows these yet; files may paint them for later poses. (The tucked hind paws show the belly's paint.)
    var shownToday: Bool { self != .back && self != .leftHindFront && self != .leftHindBack && self != .rightHindBack }

    /// Surfaces (head, belly, back) and ears move as a whole; legs and the tail bend.
    enum Kind { case surface, ear, bending }
    var kind: Kind {
        switch self {
        case .head, .belly, .back: return .surface
        case .leftEar, .rightEar: return .ear
        default: return .bending
        }
    }

    /// No limit on shapes (colors), but Windows pays per filled shape: more than this many gets a note (the speed
    /// checks' numbers, M1 and Windows CI). One shape may hold many spots of its color.
    var suggestedShapes: Int { kind == .surface ? 6 : 3 }
    /// Legs and the tail bend, and head paint wraps around the head: every edge is drawn in short pieces.
    var cutsEveryEdge: Bool { kind == .bending || self == .head }
    var maxDrawnPoints: Int { self == .head ? 1000 : kind == .surface ? 500 : kind == .ear ? 60 : 150 }

    /// The part's size at rest in cat units, for the whole 0–100 grid (u, v). Used to count drawn points, so it
    /// must be the same in every checker: legs and the tail run along u and across v.
    var restSize: (u: Int64, v: Int64) {
        switch self {
        case .head: return (166, 93)       // the head ball laid out flat (LookPaint's HeadBall): 200° round, 165° top to bottom
        case .belly, .back: return (104, 76)
        case .leftEar, .rightEar: return (28, 45)
        case .tail: return (70, 11)
        default: return (60, 16)
        }
    }
}

struct LookPoint: Equatable {
    var u: Double, v: Double
}

struct LookShape {
    enum Paint: Equatable {
        case fill
        case stroke(width: Double)   // cat units, at the part's rest size
    }
    var paint: Paint
    var color: LookColor
    var points: [LookPoint]
    var holes: [[LookPoint]]          // fills only; even-odd
    var smooth: Bool
}

struct Look {
    var name: String
    var base: LookBase
    var colors: [LookColorKey: LookColor]
    var parts: [LookPart: [LookShape]]
}

struct LookProblem {
    enum Level: String { case error, warning, note }
    let level: Level
    let code: String
    let path: String
    let detail: String

    var line: String { "\(level.rawValue) [\(code)] " + (path.isEmpty ? "" : path + ": ") + detail }
}

// MARK: - Strict JSON reader

/// JSON exactly as RFC 8259 has it, plus the look rules: no duplicate keys, nesting at most 16 deep.
/// (JSONSerialization keeps the first of two equal keys, browsers keep the last; looks refuse both.)
enum LookJSON {
    indirect enum Value {
        case null
        case bool(Bool)
        case number(Double)
        case string(String)
        case array([Value])
        case object([(key: String, value: Value)])
    }

    struct Failure: Error {
        let code: String     // "json" or "utf8"
        let offset: Int      // byte offset in the file
        let detail: String
    }

    static let maxDepth = 16

    /// JSON text for an object (a look file): each member on a line, and each member of an object inside it too (the
    /// colors, each part); everything deeper on one line. Settings writes a look back this way after changing a color,
    /// with every other key (notes, keys a newer Whisku knows) kept as it was.
    static func write(_ members: [(key: String, value: Value)]) -> String {
        func lines(_ m: [(key: String, value: Value)], _ indent: String, deep: Bool) -> String {
            m.map { member -> String in
                if deep, case .object(let inner) = member.value, !inner.isEmpty {
                    return indent + quote(member.key) + ": {\n" + lines(inner, indent + "  ", deep: false) + "\n" + indent + "}"
                }
                return indent + quote(member.key) + ": " + compact(member.value)
            }.joined(separator: ",\n")
        }
        return "{\n" + lines(members, "  ", deep: true) + "\n}\n"
    }
    static func compact(_ value: Value) -> String {
        switch value {
        case .null: return "null"
        case .bool(let b): return b ? "true" : "false"
        case .number(let d): return d == d.rounded() && abs(d) < 1e15 ? String(Int64(d)) : "\(d)"
        case .string(let s): return quote(s)
        case .array(let items): return "[" + items.map(compact).joined(separator: ",") + "]"
        case .object(let m): return "{" + m.map { quote($0.key) + ":" + compact($0.value) }.joined(separator: ",") + "}"
        }
    }
    static func quote(_ s: String) -> String {
        var out = "\""
        for u in s.unicodeScalars {
            switch u {
            case "\"": out += "\\\""
            case "\\": out += "\\\\"
            case "\n": out += "\\n"
            case "\r": out += "\\r"
            case "\t": out += "\\t"
            default:
                if u.value < 0x20 { out += String(format: "\\u%04X", u.value) } else { out.unicodeScalars.append(u) }
            }
        }
        return out + "\""
    }

    static func hexValue(_ c: UInt8) -> Int? {
        switch c {
        case 0x30...0x39: return Int(c - 0x30)
        case 0x41...0x46: return Int(c - 0x41 + 10)
        case 0x61...0x66: return Int(c - 0x61 + 10)
        default: return nil
        }
    }

    /// Offset of the first byte that isn't valid UTF-8 (no overlong forms, no surrogates, at most U+10FFFF).
    static func firstInvalidUTF8(_ b: [UInt8]) -> Int? {
        var i = 0
        while i < b.count {
            let c = b[i]
            if c < 0x80 { i += 1; continue }
            var need = 0
            var min: UInt32 = 0
            var cp: UInt32 = 0
            if c >= 0xC2 && c <= 0xDF { need = 1; min = 0x80; cp = UInt32(c & 0x1F) }
            else if c >= 0xE0 && c <= 0xEF { need = 2; min = 0x800; cp = UInt32(c & 0x0F) }
            else if c >= 0xF0 && c <= 0xF4 { need = 3; min = 0x10000; cp = UInt32(c & 0x07) }
            else { return i }
            if i + need >= b.count { return i }
            for k in 1...need {
                let d = b[i + k]
                if d & 0xC0 != 0x80 { return i }
                cp = cp << 6 | UInt32(d & 0x3F)
            }
            if cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF) { return i }
            i += need + 1
        }
        return nil
    }

    /// The whole file: optional UTF-8 BOM, then one JSON object.
    static func parse(_ bytes: [UInt8]) -> Result<[(key: String, value: Value)], Failure> {
        if let bad = firstInvalidUTF8(bytes) {
            return .failure(Failure(code: "utf8", offset: bad, detail: "not valid UTF-8"))
        }
        var r = Reader(b: bytes)
        if bytes.count >= 3 && bytes[0] == 0xEF && bytes[1] == 0xBB && bytes[2] == 0xBF { r.i = 3 }
        do {
            r.ws()
            if r.i >= bytes.count { throw r.fail("the file is empty") }
            if bytes[r.i] != UInt8(ascii: "{") { throw r.fail("the file must be one JSON object { ... }") }
            let root = try r.value(depth: 0)
            r.ws()
            if r.i < bytes.count { throw r.fail("extra text after the JSON object") }
            guard case .object(let members) = root else { throw r.fail("the file must be one JSON object { ... }") }
            return .success(members)
        } catch let f as Failure {
            return .failure(f)
        } catch {
            return .failure(Failure(code: "json", offset: r.i, detail: "unreadable"))
        }
    }

    private struct Reader {
        let b: [UInt8]
        var i = 0

        init(b: [UInt8]) { self.b = b }

        func fail(_ detail: String) -> Failure { Failure(code: "json", offset: i, detail: detail) }

        mutating func ws() {
            while i < b.count && (b[i] == 0x20 || b[i] == 0x09 || b[i] == 0x0A || b[i] == 0x0D) { i += 1 }
        }

        mutating func literal(_ word: String, _ value: Value) throws -> Value {
            let w = Array(word.utf8)
            if i + w.count <= b.count && Array(b[i..<(i + w.count)]) == w {
                i += w.count
                return value
            }
            throw fail("unexpected character")
        }

        mutating func value(depth: Int) throws -> Value {
            ws()
            if i >= b.count { throw fail("unexpected end of file") }
            switch b[i] {
            case UInt8(ascii: "{"):
                if depth >= LookJSON.maxDepth { throw fail("nested more than 16 levels deep") }
                i += 1
                var members: [(key: String, value: Value)] = []
                var seen = Set<[UInt8]>()   // bytes, not String: Swift treats "é" and "e\u{301}" as equal
                ws()
                if i < b.count && b[i] == UInt8(ascii: "}") { i += 1; return .object(members) }
                while true {
                    ws()
                    if i >= b.count || b[i] != UInt8(ascii: "\"") { throw fail("expected a key in double quotes") }
                    let keyStart = i
                    let keyBytes = try stringBytes()
                    let key = String(decoding: keyBytes, as: UTF8.self)
                    if !seen.insert(keyBytes).inserted {
                        i = keyStart
                        throw fail("the key \"\(LookCheck.shown(key))\" appears twice in the same object")
                    }
                    ws()
                    if i >= b.count || b[i] != UInt8(ascii: ":") { throw fail("expected ':' after the key") }
                    i += 1
                    let item = try value(depth: depth + 1)
                    members.append((key: key, value: item))
                    ws()
                    if i >= b.count { throw fail("unexpected end of file") }
                    if b[i] == UInt8(ascii: ",") { i += 1; continue }
                    if b[i] == UInt8(ascii: "}") { i += 1; return .object(members) }
                    throw fail("expected ',' or '}'")
                }
            case UInt8(ascii: "["):
                if depth >= LookJSON.maxDepth { throw fail("nested more than 16 levels deep") }
                i += 1
                var items: [Value] = []
                ws()
                if i < b.count && b[i] == UInt8(ascii: "]") { i += 1; return .array(items) }
                while true {
                    items.append(try value(depth: depth + 1))
                    ws()
                    if i >= b.count { throw fail("unexpected end of file") }
                    if b[i] == UInt8(ascii: ",") { i += 1; continue }
                    if b[i] == UInt8(ascii: "]") { i += 1; return .array(items) }
                    throw fail("expected ',' or ']'")
                }
            case UInt8(ascii: "\""):
                return .string(String(decoding: try stringBytes(), as: UTF8.self))
            case UInt8(ascii: "t"): return try literal("true", .bool(true))
            case UInt8(ascii: "f"): return try literal("false", .bool(false))
            case UInt8(ascii: "n"): return try literal("null", .null)
            case UInt8(ascii: "-"), 0x30...0x39:
                return .number(try number())
            default:
                throw fail("unexpected character")
            }
        }

        mutating func digits() -> Bool {
            let start = i
            while i < b.count && b[i] >= 0x30 && b[i] <= 0x39 { i += 1 }
            return i > start
        }

        mutating func number() throws -> Double {
            let start = i
            if b[i] == UInt8(ascii: "-") { i += 1 }
            if i >= b.count || b[i] < 0x30 || b[i] > 0x39 { throw fail("invalid number") }
            if b[i] == 0x30 { i += 1 } else { _ = digits() }
            if i < b.count && b[i] == UInt8(ascii: ".") {
                i += 1
                if !digits() { throw fail("invalid number") }
            }
            if i < b.count && (b[i] == UInt8(ascii: "e") || b[i] == UInt8(ascii: "E")) {
                i += 1
                if i < b.count && (b[i] == UInt8(ascii: "+") || b[i] == UInt8(ascii: "-")) { i += 1 }
                if !digits() { throw fail("invalid number") }
            }
            return Double(String(decoding: b[start..<i], as: UTF8.self)) ?? .nan   // too big: inf (refused later)
        }

        mutating func hex4() throws -> UInt32 {
            if i + 4 > b.count { throw fail("bad \\u escape") }
            var v: UInt32 = 0
            for _ in 0..<4 {
                guard let h = LookJSON.hexValue(b[i]) else { throw fail("bad \\u escape") }
                v = v << 4 | UInt32(h)
                i += 1
            }
            return v
        }

        mutating func stringBytes() throws -> [UInt8] {
            i += 1   // the opening quote
            var out: [UInt8] = []
            while true {
                if i >= b.count { throw fail("unterminated string") }
                let c = b[i]
                if c == UInt8(ascii: "\"") { i += 1; return out }
                if c < 0x20 { throw fail("control character in a string (write it as \\n, \\t or \\u00XX)") }
                if c != UInt8(ascii: "\\") { out.append(c); i += 1; continue }
                i += 1
                if i >= b.count { throw fail("unterminated string") }
                let e = b[i]
                i += 1
                switch e {
                case UInt8(ascii: "\""): out.append(0x22)
                case UInt8(ascii: "\\"): out.append(0x5C)
                case UInt8(ascii: "/"): out.append(0x2F)
                case UInt8(ascii: "b"): out.append(0x08)
                case UInt8(ascii: "f"): out.append(0x0C)
                case UInt8(ascii: "n"): out.append(0x0A)
                case UInt8(ascii: "r"): out.append(0x0D)
                case UInt8(ascii: "t"): out.append(0x09)
                case UInt8(ascii: "u"):
                    var cp = try hex4()
                    if cp >= 0xD800 && cp <= 0xDBFF {
                        if i + 1 >= b.count || b[i] != UInt8(ascii: "\\") || b[i + 1] != UInt8(ascii: "u") {
                            throw fail("lone surrogate in a \\u escape")
                        }
                        i += 2
                        let lo = try hex4()
                        if lo < 0xDC00 || lo > 0xDFFF { throw fail("lone surrogate in a \\u escape") }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00)
                    } else if cp >= 0xDC00 && cp <= 0xDFFF {
                        throw fail("lone surrogate in a \\u escape")
                    }
                    LookJSON.appendUTF8(&out, cp)
                default:
                    i -= 1
                    throw fail("unknown escape in a string")
                }
            }
        }
    }

    static func appendUTF8(_ out: inout [UInt8], _ cp: UInt32) {
        if cp < 0x80 {
            out.append(UInt8(cp))
        } else if cp < 0x800 {
            out.append(UInt8(0xC0 | (cp >> 6)))
            out.append(UInt8(0x80 | (cp & 0x3F)))
        } else if cp < 0x10000 {
            out.append(UInt8(0xE0 | (cp >> 12)))
            out.append(UInt8(0x80 | ((cp >> 6) & 0x3F)))
            out.append(UInt8(0x80 | (cp & 0x3F)))
        } else {
            out.append(UInt8(0xF0 | (cp >> 18)))
            out.append(UInt8(0x80 | ((cp >> 12) & 0x3F)))
            out.append(UInt8(0x80 | ((cp >> 6) & 0x3F)))
            out.append(UInt8(0x80 | (cp & 0x3F)))
        }
    }
}

// MARK: - Checks

enum LookCheck {
    static let maxFileBytes = 512 * 1024   // room for every limit even pretty-printed (a number per line)
    static let maxNameLength = 40
    static let maxAreaPerPart: Int64 = 15000          // grid units², 1.5 times the part's 100 × 100 grid
    /// The built-in Shorthair and Orange & white as looks (fur + paint, base black; BuiltinLooks), read once. A look on
    /// either base gets their paint under its own, and the two count together toward the limits.
    static let builtinLooks: [LookBase: Look] = {
        var out: [LookBase: Look] = [:]
        for (base, text) in [(LookBase.shorthair, BuiltinLooks.shorthair), (.orangeWhite, BuiltinLooks.orangeWhite)] {
            out[base] = check(Array(text.utf8)).look
        }
        return out
    }()
    static let strokeWeight = 6                       // a stroke's drawn points count 6 times (strokes draw slowly)
    static let shapePoints = 7                        // and each shape counts 7 more (each one costs a fill or a line)
    static let headStrokeWeight = 12                  // on the head (twice the room): a line's drawn points count 12 times,
    static let headShapePoints = 15                   // each shape 15 more, and a fill only its corners (cut when drawn)
    static let headCutPieces = 1500                   // the most pieces a head is drawn with (headCutStep)
    static let minCoordinate = -50.0
    static let maxCoordinate = 150.0
    static let maxStrokeWidth = 12.0

    static let partList = LookPart.allCases.map(\.rawValue).joined(separator: ", ")

    /// Characters a name never keeps: controls and bidi overrides (they could make a name read backwards).
    static func isRemovedFromNames(_ v: UInt32) -> Bool {
        v <= 0x1F || (v >= 0x7F && v <= 0x9F) || (v >= 0x202A && v <= 0x202E) || (v >= 0x2066 && v <= 0x2069)
    }

    static func isTrimmedSpace(_ v: UInt32) -> Bool {
        v == 0x20 || v == 0xA0 || v == 0x1680 || (v >= 0x2000 && v <= 0x200A) || v == 0x2028 || v == 0x2029
            || v == 0x202F || v == 0x205F || v == 0x3000
    }

    /// The name as shown: removed characters dropped, spaces trimmed at both ends.
    static func cleanName(_ raw: String) -> [Unicode.Scalar] {
        var scalars = Array(raw.unicodeScalars.filter { !isRemovedFromNames($0.value) })
        while let f = scalars.first, isTrimmedSpace(f.value) { scalars.removeFirst() }
        while let l = scalars.last, isTrimmedSpace(l.value) { scalars.removeLast() }
        return scalars
    }

    /// A string from the file, safe to print in a message: removed characters become "?", at most 40 characters.
    static func shown(_ raw: String) -> String {
        var out = String.UnicodeScalarView()
        var count = 0
        for s in raw.unicodeScalars {
            if count == maxNameLength { out.append("…"); break }
            out.append(isRemovedFromNames(s.value) ? "?" : s)
            count += 1
        }
        return String(out)
    }

    static func number(_ x: Double) -> String { String(format: "%g", x) }

    /// Keys starting with "_" are comments. Checked on the first byte: Swift's hasPrefix compares whole characters,
    /// so "_" followed by a combining mark wouldn't count (it does on Windows).
    static func isComment(_ key: String) -> Bool { key.utf8.first == UInt8(ascii: "_") }

    // MARK: Drawn points and area (exact integers, so every checker counts the same)

    /// A coordinate in hundredths of a grid unit, rounded half away from zero.
    static func centi(_ x: Double) -> Int64 { Int64((x * 100).rounded()) }

    /// How many pieces a segment is drawn with: each at most 3 cat units long (`step`, in 1/10,000 cat units), at
    /// least 1.
    static func pieces(_ du: Int64, _ dv: Int64, _ size: (u: Int64, v: Int64), step: Int64 = 30000) -> Int64 {
        let a = du * size.u, b = dv * size.v               // 1/10,000 cat units
        let d = a * a + b * b
        var k = max(1, Int64((Double(d).squareRoot() / Double(step)).rounded(.up)))
        while step * k * step * k < d { k += 1 }
        while k > 1 && step * (k - 1) * step * (k - 1) >= d { k -= 1 }
        return k
    }

    /// Points a ring or line is drawn with. Smooth curves, every stroke, and every edge on the legs and the tail are
    /// split into pieces of at most 3 cat units, and every edge on the head into pieces of at most 5, by its length on
    /// the head ball (headPieces); straight edges of fills on the belly, back and ears stay one piece (a stroke costs
    /// by its length, a fill doesn't).
    static func drawnPoints(_ ring: [LookPoint], closed: Bool, split: Bool, size: (u: Int64, v: Int64), head: Bool = false,
                            step: Double = 5) -> Int {
        let n = ring.count
        if !split || n < 2 { return n }
        var total: Int64 = 0
        for i in 0..<(closed ? n : n - 1) {
            let p = ring[i], q = ring[(i + 1) % n]
            total += head ? headPieces(p, q, step: step) : pieces(centi(q.u) - centi(p.u), centi(q.v) - centi(p.v), size)
        }
        return Int(total) + (closed ? 0 : 1)
    }

    /// How many pieces a head edge from p to q is drawn with: its true length on the head ball, in pieces of at most
    /// `step` cat units (5, or more past headCutPieces), at least 1 (the flat map is stretched near the top of the head,
    /// so it would cut more than needed there). Every checker measures it the same way: the edge in 1-unit steps of the
    /// flat map (as `pieces` cuts), the straight distances between their ends on the ball added up.
    static func headPieces(_ p: LookPoint, _ q: LookPoint, step: Double = 5) -> Int64 {
        let pu = centi(p.u), pv = centi(p.v), qu = centi(q.u), qv = centi(q.v)
        let m = pieces(qu - pu, qv - pv, LookPart.head.restSize, step: 10000)
        var len = 0.0
        var a = HeadBall.point(u: Double(pu) / 100, v: Double(pv) / 100)
        for j in 1...m {
            let b = HeadBall.point(u: (Double(pu) + Double(qu - pu) * Double(j) / Double(m)) / 100,
                                   v: (Double(pv) + Double(qv - pv) * Double(j) / Double(m)) / 100)
            let dx = Double(b.x - a.x), dy = Double(b.y - a.y), dz = Double(b.z - a.z)
            len += (dx * dx + dy * dy + dz * dz).squareRoot()
            a = b
        }
        return max(1, Int64((len / step - 1e-9).rounded(.up)))
    }

    /// How long the pieces of a head's edges are when drawn (cat units): 5, unless that gives the head (all its
    /// shapes, the base cat's pattern too) more than headCutPieces pieces; then just long enough to stay within it.
    static func headCutStep(_ shapes: [LookShape]) -> Double {
        func count(_ step: Double) -> Int {
            var n = 0
            for s in shapes {
                if wholeFill(s, in: .head) { n += 4; continue }
                let isFill = s.paint == .fill
                for r in [s.points] + (isFill ? s.holes : []) {
                    n += drawnPoints(r, closed: isFill, split: true, size: LookPart.head.restSize, head: true, step: step)
                }
            }
            return n
        }
        let total = count(5)
        if total <= headCutPieces { return 5 }
        var step = 5 * Double(total) / Double(headCutPieces)
        var tries = 0
        while tries < 60 && count(step) > headCutPieces { step *= 1.1; tries += 1 }
        return step
    }

    /// Whether a fill paints a whole part: on the head, a leg or the tail, a four-cornered rectangle (no holes) that
    /// covers the part's whole 0–100 grid. It's drawn as one fill of the part's own outline (on the head, where head
    /// paint shows), so it counts as its 4 points.
    static func wholeFill(_ shape: LookShape, in part: LookPart) -> Bool {
        guard shape.paint == .fill, part.cutsEveryEdge, shape.holes.isEmpty, shape.points.count == 4 else { return false }
        let us = Set(shape.points.map { centi($0.u) }).sorted(), vs = Set(shape.points.map { centi($0.v) }).sorted()
        let corners = Set(shape.points.map { "\(centi($0.u)),\(centi($0.v))" })
        // Corners in order round the rectangle: each one shares u or v with the next (not a bow tie).
        let inOrder = (0..<4).allSatisfy { i in
            let a = shape.points[i], b = shape.points[(i + 1) % 4]
            return centi(a.u) == centi(b.u) || centi(a.v) == centi(b.v)
        }
        return us.count == 2 && vs.count == 2 && corners.count == 4 && inOrder
            && us[0] <= 0 && us[1] >= 10000 && vs[0] <= 0 && vs[1] >= 10000
    }

    static func drawnPoints(_ shape: LookShape, in part: LookPart, headStep: Double = 5) -> Int {
        if wholeFill(shape, in: part) { return 4 }
        let isFill = shape.paint == .fill
        let split = shape.smooth || part.cutsEveryEdge || !isFill
        let head = part == .head
        return drawnPoints(shape.points, closed: isFill, split: split, size: part.restSize, head: head, step: headStep)
            + shape.holes.reduce(0) { $0 + drawnPoints($1, closed: true, split: split, size: part.restSize, head: head, step: headStep) }
    }

    /// What a shape counts toward its part's point limit: its drawn points, 6 times for a stroke, and 7 more. On the
    /// head, a fill counts its corners (4 for a whole-head fill), a line its drawn points 12 times, and each shape 15 more.
    static func cost(_ shape: LookShape, in part: LookPart) -> Int {
        if part == .head {
            guard shape.paint == .fill else { return drawnPoints(shape, in: part) * headStrokeWeight + headShapePoints }
            let corners = wholeFill(shape, in: part) ? 4 : shape.points.count + shape.holes.reduce(0) { $0 + $1.count }
            return corners + headShapePoints
        }
        return drawnPoints(shape, in: part) * (shape.paint == .fill ? 1 : strokeWeight) + shapePoints
    }

    /// Twice a ring's area, in 1/10,000 grid units² (the shoelace formula; exact).
    static func doubleArea(_ ring: [LookPoint]) -> Int64 {
        var sum: Int64 = 0
        for i in 0..<ring.count {
            let p = ring[i], q = ring[(i + 1) % ring.count]
            sum += centi(p.u) * centi(q.v) - centi(q.u) * centi(p.v)
        }
        return abs(sum)
    }

    /// Twice the painted area of a part's fills: every ring counts, holes too (in 1/10,000 grid units²).
    static func doubleArea(_ shapes: [LookShape]) -> Int64 {
        shapes.filter { $0.paint == .fill }.reduce(0) { sum, s in
            sum + doubleArea(s.points) + s.holes.reduce(0) { $0 + doubleArea($1) }
        }
    }

    /// An area for messages, with one decimal: twice-area in 1/10,000 units → "512.3".
    static func areaText(_ doubled: Int64) -> String {
        let tenths = (doubled + 1000) / 2000
        return "\(tenths / 10).\(tenths % 10)"
    }

    // MARK: Reading

    /// Reads and checks a file. The size of the opened file (a link's target) is checked before reading, so a huge
    /// file is never loaded; only regular files are read (not folders or pipes).
    static func read(path: String) -> (look: Look?, problems: [LookProblem]) {
        let (bytes, problem) = readBytes(path: path)
        guard let bytes else { return (nil, problem.map { [$0] } ?? []) }
        return check(bytes)
    }

    /// A look file's bytes, read once (Import copies these same bytes): regular files only, the size of the opened file
    /// (a link's target) checked first, at most `maxFileBytes`. Either the bytes or the problem.
    static func readBytes(path: String) -> (bytes: [UInt8]?, problem: LookProblem?) {
        let cantRead: ([UInt8]?, LookProblem?) = (nil, LookProblem(level: .error, code: "file", path: "", detail: "can't read the file"))
        let fd = open(path, O_RDONLY | O_NONBLOCK)
        guard fd >= 0 else { return cantRead }
        defer { close(fd) }
        var info = stat()
        guard fstat(fd, &info) == 0, (info.st_mode & S_IFMT) == S_IFREG else { return cantRead }
        let size = Int(info.st_size)
        if size > maxFileBytes { return (nil, tooBig(size)) }
        var bytes = [UInt8](repeating: 0, count: maxFileBytes + 1)   // one more, in case it grew since fstat
        var count = 0
        while count < bytes.count {
            let n = bytes.withUnsafeMutableBytes { Darwin.read(fd, $0.baseAddress! + count, $0.count - count) }
            if n < 0 { return cantRead }
            if n == 0 { break }
            count += n
        }
        if count > maxFileBytes { return (nil, tooBig(max(size, count))) }   // it grew while being read
        return (Array(bytes[0..<count]), nil)
    }

    static func tooBig(_ size: Int) -> LookProblem {
        LookProblem(level: .error, code: "too-big", path: "", detail: "the file is \(size) bytes (at most \(maxFileBytes))")
    }

    /// Checks the bytes of a look file. A look comes back only when there are no errors.
    static func check(_ bytes: [UInt8]) -> (look: Look?, problems: [LookProblem]) {
        if bytes.count > maxFileBytes { return (nil, [tooBig(bytes.count)]) }
        let members: [(key: String, value: LookJSON.Value)]
        switch LookJSON.parse(bytes) {
        case .failure(let f):
            return (nil, [LookProblem(level: .error, code: f.code, path: "", detail: "\(f.detail) (at byte \(f.offset))")])
        case .success(let m):
            members = m
        }
        var c = Checker()
        let look = c.run(members)
        return (c.problems.contains { $0.level == .error } ? nil : look, c.problems)
    }

    private struct Checker {
        var problems: [LookProblem] = []

        mutating func error(_ code: String, _ path: String, _ detail: String) {
            problems.append(LookProblem(level: .error, code: code, path: path, detail: detail))
        }
        mutating func warning(_ code: String, _ path: String, _ detail: String) {
            problems.append(LookProblem(level: .warning, code: code, path: path, detail: detail))
        }
        mutating func note(_ code: String, _ path: String, _ detail: String) {
            problems.append(LookProblem(level: .note, code: code, path: path, detail: detail))
        }

        func member(_ members: [(key: String, value: LookJSON.Value)], _ key: String) -> LookJSON.Value? {
            members.first { $0.key == key }?.value
        }

        mutating func run(_ root: [(key: String, value: LookJSON.Value)]) -> Look? {
            // whiskuLook
            if let v = member(root, "whiskuLook") {
                if case .number(let n) = v, n.isFinite, n == n.rounded(), n >= 1 {
                    if n > 1 {
                        problems = [LookProblem(level: .error, code: "version-newer", path: "whiskuLook",
                                                detail: "this look needs a newer Whisku (file version \(number(n)), this Whisku reads 1)")]
                        return nil
                    }
                } else {
                    error("type", "whiskuLook", "must be the whole number 1")
                }
            } else {
                error("version-missing", "whiskuLook", "missing: a look file has \"whiskuLook\": 1")
            }

            // name
            var name = ""
            if let v = member(root, "name") {
                if case .string(let s) = v {
                    let cleaned = cleanName(s)
                    if cleaned.isEmpty {
                        error("name", "name", "is empty")
                    } else if cleaned.count > maxNameLength {
                        error("name", "name", "has \(cleaned.count) characters (at most \(maxNameLength))")
                    } else {
                        var view = String.UnicodeScalarView()
                        view.append(contentsOf: cleaned)
                        name = String(view)
                    }
                } else {
                    error("type", "name", "must be a string")
                }
            } else {
                error("name", "name", "missing")
            }

            // base
            var base = LookBase.black
            if let v = member(root, "base") {
                if case .string(let s) = v {
                    if let b = LookBase(rawValue: s) { base = b } else {
                        error("base", "base", "\"\(shown(s))\" isn't a base cat: use black, siamese, shorthair, orangeWhite or blank")
                    }
                } else {
                    error("type", "base", "must be a string")
                }
            } else {
                error("base", "base", "missing: use black, siamese, shorthair, orangeWhite or blank")
            }

            // colors
            var colors: [LookColorKey: LookColor] = [:]
            if let v = member(root, "colors") {
                if case .object(let items) = v {
                    for (key, value) in items where !isComment(key) {
                        let path = "colors." + shown(key)
                        guard let k = LookColorKey(rawValue: key) else {
                            warning("unknown-key", path, "not a color, ignored (colors are fur, nose, mouth, whiskers, outline, bodyOutline, pads, eyes)")
                            continue
                        }
                        if let col = color(value, path) { colors[k] = col }
                    }
                } else {
                    error("type", "colors", "must be an object { }")
                }
            }

            // parts
            var parts: [LookPart: [LookShape]] = [:]
            if let v = member(root, "parts") {
                if case .object(let items) = v {
                    for (key, value) in items where !isComment(key) {
                        let path = "parts." + shown(key)
                        guard let part = LookPart(rawValue: key) else {
                            warning("unknown-part", path, "not a part, ignored (parts are \(partList))")
                            continue
                        }
                        guard case .array(let list) = value else {
                            error("type", path, "must be a list [ ] of shapes")
                            continue
                        }
                        if list.count > part.suggestedShapes {
                            note("many-shapes", path, "has \(list.count) shapes (more than \(part.suggestedShapes) can make Whisku use a "
                                 + "little more CPU and battery)")
                        }
                        var shapes: [LookShape] = []
                        for (index, item) in list.enumerated() {
                            if let shape = self.shape(item, "\(path)[\(index)]") { shapes.append(shape) }
                        }
                        // Counted on the shapes without errors (the others are refused anyway), with the base cat's own
                        // paint (the Shorthair's, the Orange & white's) drawn under them.
                        let underneath = (base == .black ? nil : builtinLooks[base]?.parts[part]) ?? []
                        let drawn = shapes.reduce(0) { $0 + cost($1, in: part) }
                        let baseDrawn = underneath.reduce(0) { $0 + cost($1, in: part) }
                        let withBase = baseDrawn > 0 ? ", \(baseDrawn) of them the base cat's own pattern" : ""
                        if drawn + baseDrawn > part.maxDrawnPoints {
                            error("limit-points", path, "counts \(drawn + baseDrawn) points\(withBase) (at most \(part.maxDrawnPoints); "
                                  + (part == .head
                                     ? "on the head a fill counts its corners, a line a point per 5 cat units 12 times, and each shape counts 15 more)"
                                     : "smooth curves, strokes, and every edge on the legs and the tail take a point per 3 cat units, a stroke's points count 6 times, "
                                       + "and each shape counts 7 more)"))
                        }
                        let baseArea = doubleArea(underneath)
                        let area = doubleArea(shapes) + baseArea
                        if area > maxAreaPerPart * 2 * 10000 {
                            let areaWithBase = baseArea > 0 ? ", \(areaText(baseArea)) of it the base cat's own pattern" : ""
                            error("limit-area", path, "paints an area of \(areaText(area))\(areaWithBase) (at most \(maxAreaPerPart), "
                                  + "1.5 times the part's grid; holes count too)")
                        }
                        if !list.isEmpty && !part.shownToday {
                            note("hidden-part", path, "no pose shows this part yet; it's kept for later poses")
                        }
                        parts[part] = shapes
                    }
                } else {
                    error("type", "parts", "must be an object { }")
                }
            }

            // anything else
            let known: Set<String> = ["whiskuLook", "name", "base", "colors", "parts", "shape"]
            for (key, _) in root where !isComment(key) && !known.contains(key) {
                warning("unknown-key", shown(key), "not a look key, ignored (keys are whiskuLook, name, base, colors, parts)")
            }

            return Look(name: name, base: base, colors: colors, parts: parts)
        }

        mutating func color(_ value: LookJSON.Value, _ path: String) -> LookColor? {
            guard case .string(let s) = value else {
                error("type", path, "must be a string like \"#E8A0A8\"")
                return nil
            }
            guard let col = LookColor.parse(s) else {
                error("color", path, "\"\(shown(s))\" isn't a color: use \"#RRGGBB\" or \"#RRGGBBAA\"")
                return nil
            }
            return col
        }

        /// One [u, v] point. Nil (and a problem) if it's wrong.
        mutating func point(_ value: LookJSON.Value, _ path: String) -> LookPoint? {
            guard case .array(let pair) = value, pair.count == 2,
                  case .number(let u) = pair[0], case .number(let v) = pair[1] else {
                error("points", path, "must be [u, v]: two numbers")
                return nil
            }
            for x in [u, v] where !(x.isFinite && x >= minCoordinate && x <= maxCoordinate) {
                error("number", path, "\(number(x)) is outside -50 to 150")
                return nil
            }
            return LookPoint(u: u, v: v)
        }

        /// A list of points; nil if any of them is wrong.
        mutating func points(_ value: LookJSON.Value, _ path: String) -> [LookPoint]? {
            guard case .array(let list) = value else { return nil }
            var out: [LookPoint] = []
            var ok = true
            for (i, item) in list.enumerated() {
                if let p = point(item, "\(path)[\(i)]") { out.append(p) } else { ok = false }
            }
            return ok ? out : nil
        }

        /// One shape; nil (and problems) if anything in it is wrong.
        mutating func shape(_ value: LookJSON.Value, _ path: String) -> LookShape? {
            guard case .object(let members) = value else {
                error("type", path, "must be an object { }")
                return nil
            }
            var ok = true
            let fillValue = member(members, "fill"), strokeValue = member(members, "stroke")
            let isStroke = fillValue == nil && strokeValue != nil
            var col: LookColor? = nil
            if fillValue != nil && strokeValue != nil {
                error("shape-kind", path, "has both \"fill\" and \"stroke\": use one")
                ok = false
            } else if let colorValue = fillValue ?? strokeValue {
                col = color(colorValue, path + (isStroke ? ".stroke" : ".fill"))
                if col == nil { ok = false }
            } else {
                error("shape-kind", path, "needs \"fill\" (a filled shape) or \"stroke\" (a line)")
                ok = false
            }

            var pts: [LookPoint] = []
            if let pv = member(members, "points") {
                if case .array = pv {
                    if let p = points(pv, path + ".points") {
                        pts = p
                        let need = isStroke ? 2 : 3
                        if p.count < need {
                            error("points", path + ".points", "a \(isStroke ? "stroke" : "fill") needs at least \(need) points (has \(p.count))")
                            ok = false
                        }
                    } else { ok = false }
                } else {
                    error("type", path + ".points", "must be a list of [u, v] points")
                    ok = false
                }
            } else {
                error("points", path, "needs \"points\"")
                ok = false
            }

            var holes: [[LookPoint]] = []
            if let hv = member(members, "holes") {
                if isStroke {
                    warning("stroke-ignores", path + ".holes", "a stroke has no holes, ignored")
                } else if case .array(let rings) = hv {
                    for (i, ring) in rings.enumerated() {
                        let ringPath = "\(path).holes[\(i)]"
                        guard case .array = ring else {
                            error("type", ringPath, "must be a list of [u, v] points")
                            ok = false
                            continue
                        }
                        if let p = points(ring, ringPath) {
                            if p.count < 3 {
                                error("holes", ringPath, "a hole needs at least 3 points (has \(p.count))")
                                ok = false
                            } else {
                                holes.append(p)
                            }
                        } else { ok = false }
                    }
                } else {
                    error("type", path + ".holes", "must be a list of rings (each a list of [u, v] points)")
                    ok = false
                }
            }

            var width = 0.0
            if let wv = member(members, "width") {
                if !isStroke {
                    warning("stroke-ignores", path + ".width", "a fill has no width, ignored")
                } else if case .number(let w) = wv {
                    if w.isFinite && w > 0 && w <= maxStrokeWidth { width = w } else {
                        error("width", path + ".width", "\(number(w)) is out of range: more than 0, at most 12")
                        ok = false
                    }
                } else {
                    error("type", path + ".width", "must be a number")
                    ok = false
                }
            } else if isStroke {
                error("width", path, "a stroke needs \"width\" (more than 0, at most 12)")
                ok = false
            }

            var smooth = true
            if let sv = member(members, "smooth") {
                if case .bool(let s) = sv { smooth = s } else {
                    error("type", path + ".smooth", "must be true or false")
                    ok = false
                }
            }

            let shapeKeys: Set<String> = ["fill", "stroke", "width", "points", "holes", "smooth"]
            for (key, _) in members where !isComment(key) && !shapeKeys.contains(key) {
                warning("unknown-key", path + "." + shown(key),
                        "not a shape key, ignored (shape keys are fill, stroke, width, points, holes, smooth)")
            }

            guard ok, let col else { return nil }
            return LookShape(paint: isStroke ? .stroke(width: width) : .fill, color: col, points: pts,
                             holes: holes, smooth: smooth)
        }
    }

    // MARK: - Command line

    static func printProblems(_ problems: [LookProblem]) {
        let ordered = problems.filter { $0.level == .error } + problems.filter { $0.level == .warning }
            + problems.filter { $0.level == .note }
        for p in ordered.prefix(100) { print(p.line) }
        if ordered.count > 100 { print("... and \(ordered.count - 100) more") }
    }

    /// `Whisku --look-check <file>`: exit 0 = the look loads (warnings allowed), 1 = refused, 2 = can't read.
    static func runCheck(arguments: [String]) -> Never {
        guard let idx = arguments.firstIndex(of: "--look-check"), idx + 1 < arguments.count else {
            print("usage: Whisku --look-check <file.whiskulook>")
            exit(2)
        }
        let (look, problems) = read(path: arguments[idx + 1])
        if problems.contains(where: { $0.code == "file" }) {
            printProblems(problems)
            exit(2)
        }
        if let look {
            print("OK \"\(look.name)\" (base \(look.base.rawValue))")
            for part in LookPart.allCases {
                guard let shapes = look.parts[part], !shapes.isEmpty else { continue }
                // With the base cat's own pattern drawn under it (the Shorthair's, the Orange & white's), as checked.
                let underneath = builtinLooks[look.base]?.parts[part] ?? []
                let baseDrawn = underneath.reduce(0) { $0 + cost($1, in: part) }, baseArea = doubleArea(underneath)
                let drawn = shapes.reduce(0) { $0 + cost($1, in: part) } + baseDrawn
                let withBase = underneath.isEmpty ? "" : " (the base cat's own pattern: \(baseDrawn) points, area \(areaText(baseArea)))"
                print("  \(part.rawValue): \(shapes.count) \(shapes.count == 1 ? "shape" : "shapes"), \(drawn) of \(part.maxDrawnPoints) "
                      + "points, area \(areaText(doubleArea(shapes) + baseArea)) of \(maxAreaPerPart)\(withBase)")
            }
            printProblems(problems)
            exit(0)
        }
        printProblems(problems)
        let errors = problems.filter { $0.level == .error }.count
        print("REFUSED: \(errors) error\(errors == 1 ? "" : "s")")
        exit(1)
    }

    /// `Whisku --look-selftest <folder>`: every file listed in <folder>/expected.txt must give the listed result.
    static func runSelfTest(arguments: [String]) -> Never {
        guard let idx = arguments.firstIndex(of: "--look-selftest"), idx + 1 < arguments.count else {
            print("usage: Whisku --look-selftest <folder>")
            exit(2)
        }
        let folder = arguments[idx + 1]
        var failures = 0
        func expect(_ ok: Bool, _ what: String) {
            print((ok ? "PASS  " : "FAIL  ") + what)
            if !ok { failures += 1 }
        }

        guard let manifest = try? String(contentsOfFile: folder + "/expected.txt", encoding: .utf8) else {
            print("FAIL  can't read \(folder)/expected.txt")
            exit(1)
        }
        var listed = Set<String>()
        for raw in manifest.split(separator: "\n", omittingEmptySubsequences: false) {
            let line = raw.trimmingCharacters(in: .whitespaces)
            if line.isEmpty || line.hasPrefix("#") { continue }
            let fields = line.split(whereSeparator: { $0 == " " || $0 == "\t" }).map(String.init)
            guard fields.count == 3 else { expect(false, "expected.txt line: \(line)"); continue }
            let (file, kind) = (fields[0], fields[1])
            let expected = Set(fields[2] == "-" ? [] : fields[2].split(separator: ",").map(String.init))
            listed.insert(file)
            let (look, problems) = read(path: folder + "/" + file)
            let errors = Set(problems.filter { $0.level == .error }.map(\.code))
            let warnings = Set(problems.filter { $0.level == .warning }.map(\.code))
            let got = "errors [\(errors.sorted().joined(separator: ","))] warnings [\(warnings.sorted().joined(separator: ","))]"
            // The drawing code cuts shapes into exactly as many points as counted here (a head past headCutPieces
            // with longer pieces).
            if let look {
                let paint = LookPaint(look)
                let underneath = builtinLooks[look.base]?.parts ?? [:]   // the base cat's own paint is drawn too
                for part in Set(look.parts.keys).union(underneath.keys) {
                    let shapes = (underneath[part] ?? []) + (look.parts[part] ?? [])
                    let step = part == .head ? headCutStep(shapes) : 5
                    let counted = shapes.reduce(0) { $0 + drawnPoints($1, in: part, headStep: step) }
                    let cut = paint.pieces[part]?.reduce(0) { $0 + $1.rings.reduce(0) { $0 + $1.count } } ?? 0
                    if cut != counted { expect(false, "\(file): \(part.rawValue) is drawn with \(cut) points, the check counts \(counted)") }
                }
            }
            switch kind {
            case "ok": expect(look != nil && errors.isEmpty && warnings.isEmpty, "\(file): loads cleanly (\(got))")
            case "bad": expect(look == nil && errors == expected, "\(file): refused with \(fields[2]) (\(got))")
            case "warn": expect(look != nil && errors.isEmpty && warnings == expected, "\(file): loads with \(fields[2]) (\(got))")
            default: expect(false, "expected.txt: unknown kind \(kind)")
            }
        }
        let files = (try? FileManager.default.contentsOfDirectory(atPath: folder)) ?? []
        for file in files.sorted() where file.hasSuffix(".whiskulook") && !listed.contains(file) {
            expect(false, "\(file) isn't listed in expected.txt")
        }

        // A file that isn't there, or a folder: "can't read" (exit 2), never a crash.
        expect(read(path: folder + "/no-such-look.whiskulook").problems.map(\.code) == ["file"], "a missing file can't be read (file)")
        expect(read(path: folder).problems.map(\.code) == ["file"], "a folder can't be read (file)")

        // The size limit, without a file that big in the repo: a valid look padded with spaces to exactly the
        // limit loads; one byte more is refused before it's read.
        let small = Array(#"{"whiskuLook":1,"name":"Pad","base":"black"}"#.utf8)
        var padded = small + [UInt8](repeating: 0x20, count: maxFileBytes - small.count)
        expect(LookCheck.check(padded).look != nil, "a file of exactly \(maxFileBytes) bytes loads")
        padded.append(0x20)
        expect(LookCheck.check(padded).problems.map(\.code) == ["too-big"], "a file of \(maxFileBytes + 1) bytes is refused (too-big)")

        // The built-in Shorthair and Orange & white are looks too, inside the same limits.
        for (name, text) in [("Shorthair", BuiltinLooks.shorthair), ("Orange & white", BuiltinLooks.orangeWhite)] {
            expect(LookCheck.check(Array(text.utf8)).look != nil, "the built-in \(name) look loads, inside the limits")
        }

        print(failures == 0 ? "ALL PASS" : "\(failures) FAILED")
        exit(failures == 0 ? 0 : 1)
    }
}
