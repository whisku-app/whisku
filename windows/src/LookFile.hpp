// Look files (.whiskulook): paint on top of one of the four built-in cats, made on whisku.app or by an AI agent.
// The file rules are in docs/look-format.md. Sources/LookFile.swift has the same reader and the same checks, line
// for line; `--look-selftest tests/looks` runs the same test files in both apps (CI), so the two can't drift apart.
// Plain C++17 (no Windows headers), so it can also be compiled and tested on a Mac.
#pragma once

#include "../../shared/BuiltinLooks.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace look {

struct Color { uint8_t r = 0, g = 0, b = 0, a = 255; };

enum class Base { Black, Siamese, Shorthair, OrangeWhite, Blank };   // Blank: see Paint::baseColors

/// Left and right as you look at the cat; Front = fur side, Back = pad side.
enum class Part {
    Head, LeftEar, RightEar, Belly, Back,
    LeftArmFront, LeftArmBack, RightArmFront, RightArmBack,
    LeftHindFront, LeftHindBack, RightHindFront, RightHindBack,
    Tail, Count
};

inline const char* partName(Part p) {
    static const char* names[] = { "head", "leftEar", "rightEar", "belly", "back",
        "leftArmFront", "leftArmBack", "rightArmFront", "rightArmBack",
        "leftHindFront", "leftHindBack", "rightHindFront", "rightHindBack", "tail" };
    return names[(int)p];
}

/// No pose shows these yet; files may paint them for later poses.
inline bool shownToday(Part p) {   // the tucked hind paws show the belly's paint
    return p != Part::Back && p != Part::LeftHindFront && p != Part::LeftHindBack && p != Part::RightHindBack;
}

/// Surfaces (head, belly, back) and ears move as a whole; legs and the tail bend.
enum class Kind { Surface, Ear, Bending };
inline Kind kind(Part p) {
    if (p == Part::Head || p == Part::Belly || p == Part::Back) return Kind::Surface;
    if (p == Part::LeftEar || p == Part::RightEar) return Kind::Ear;
    return Kind::Bending;
}

/// No limit on shapes (colors), but Windows pays per filled shape: more than this many gets a note (the speed
/// checks' numbers, M1 and Windows CI). One shape may hold many spots of its color. Points and area are limits.
inline size_t suggestedShapes(Part p) { return kind(p) == Kind::Surface ? 6 : 3; }
inline size_t maxDrawnPoints(Part p) { return p == Part::Head ? 1000 : kind(p) == Kind::Surface ? 500 : kind(p) == Kind::Ear ? 60 : 150; }

/// The part's size at rest in cat units, for the whole 0-100 grid (u, v). Used to count drawn points, so it
/// must be the same in every checker: legs and the tail run along u and across v.
struct RestSize { int64_t u, v; };
inline RestSize restSize(Part p) {
    switch (p) {
        case Part::Head: return { 166, 93 };   // the head ball laid out flat (see Sources/LookPaint.swift HeadBall)
        case Part::Belly: case Part::Back: return { 104, 76 };
        case Part::LeftEar: case Part::RightEar: return { 28, 45 };
        case Part::Tail: return { 70, 11 };
        default: return { 60, 16 };
    }
}

inline const char* baseName(Base b) {
    static const char* names[] = { "black", "siamese", "shorthair", "orangeWhite", "blank" };
    return names[(int)b];
}

enum class ColorKey { Fur, Nose, Mouth, Whiskers, Outline, BodyOutline, Pads, Eyes, Count };

inline const char* colorKeyName(ColorKey k) {
    static const char* names[] = { "fur", "nose", "mouth", "whiskers", "outline", "bodyOutline", "pads", "eyes" };
    return names[(int)k];
}

struct Point { double u = 0, v = 0; };

struct Shape {
    bool stroke = false;
    double width = 0;                     // strokes: cat units, at the part's rest size
    Color color;
    std::vector<Point> points;
    std::vector<std::vector<Point>> holes;   // fills only; even-odd
    bool smooth = true;
};

struct Look {
    std::string name;                     // UTF-8, cleaned
    Base base = Base::Black;
    std::map<ColorKey, Color> colors;
    std::map<Part, std::vector<Shape>> parts;
};

struct Problem {
    enum Level { Error, Warning, Note } level = Error;
    std::string code, path, detail;

    std::string line() const {
        static const char* levels[] = { "error", "warning", "note" };
        return std::string(levels[level]) + " [" + code + "] " + (path.empty() ? "" : path + ": ") + detail;
    }
};

struct Result {
    std::optional<Look> look;             // only when there are no errors
    std::vector<Problem> problems;
};

constexpr size_t MaxFileBytes = 512 * 1024;   // room for every limit even pretty-printed (a number per line)
constexpr size_t MaxNameLength = 40;
constexpr int64_t MaxAreaPerPart = 15000;           // grid units², 1.5 times the part's 100 x 100 grid
constexpr size_t StrokeWeight = 6;                  // a stroke's drawn points count 6 times (strokes draw slowly)
constexpr size_t ShapePoints = 7;                   // and each shape counts 7 more (each one costs a fill or a line)
constexpr size_t HeadStrokeWeight = 12;             // on the head (twice the room): a line's drawn points count 12 times,
constexpr size_t HeadShapePoints = 15;              // each shape 15 more, and a fill only its corners
constexpr size_t HeadLength = 750;                  // the head's outline: 5-unit pieces, fills and lines (fill time follows it)
constexpr double MinCoordinate = -50.0;
constexpr double MaxCoordinate = 150.0;
constexpr double MaxStrokeWidth = 12.0;

inline int hexValue(unsigned char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

/// "#RRGGBB" or "#RRGGBBAA" (hex, either case).
inline std::optional<Color> parseColor(const std::string& s) {
    if ((s.size() != 7 && s.size() != 9) || s[0] != '#') return std::nullopt;
    uint8_t v[4] = { 0, 0, 0, 255 };
    for (size_t i = 1, k = 0; i < s.size(); i += 2, ++k) {
        int hi = hexValue((unsigned char)s[i]), lo = hexValue((unsigned char)s[i + 1]);
        if (hi < 0 || lo < 0) return std::nullopt;
        v[k] = (uint8_t)(hi << 4 | lo);
    }
    return Color{ v[0], v[1], v[2], v[3] };
}

inline std::string number(double x) {
    char buf[64];
    snprintf(buf, sizeof buf, "%g", x);
    return buf;
}

// MARK: - Drawn points and area (exact integers, so every checker counts the same)

/// A coordinate in hundredths of a grid unit, rounded half away from zero.
inline int64_t centi(double x) { return (int64_t)std::round(x * 100); }

/// How many pieces a segment is drawn with: each at most 3 cat units long (`step`, in 1/10,000 cat units), at least 1.
inline int64_t pieces(int64_t du, int64_t dv, RestSize size, int64_t step = 30000) {
    const int64_t a = du * size.u, b = dv * size.v;      // 1/10,000 cat units
    const int64_t d = a * a + b * b;
    int64_t k = (int64_t)std::ceil(std::sqrt((double)d) / (double)step);
    if (k < 1) k = 1;
    while (step * k * step * k < d) ++k;
    while (k > 1 && step * (k - 1) * step * (k - 1) >= d) --k;
    return k;
}

/// Legs and the tail bend, and head paint wraps around the head: every edge is drawn in short pieces.
inline bool cutsEveryEdge(Part p) { return kind(p) == Kind::Bending || p == Part::Head; }

/// A head grid point on the head ball, head-local (the same ball as LookPaint.hpp's HeadBall, in double precision so every
/// checker counts alike): an egg 47.5 to each side, 40 up, 30 down, 29.6 deep; u round it ±100°, v from 75° up to under the chin.
inline void headBallPoint(double u, double v, double out[3]) {
    const double pi = 3.141592653589793;
    u = std::min(100.0, std::max(0.0, u)); v = std::min(100.0, std::max(0.0, v));
    const double th = (u / 100 - 0.5) * 2 * 100.0 * pi / 180, ph = (-75.0 + v / 100 * (90.0 - -75.0)) * pi / 180;
    out[0] = 47.5 * std::sin(th) * std::cos(ph); out[1] = (ph < 0 ? 40.0 : 30.0) * std::sin(ph); out[2] = 29.6 * std::cos(th) * std::cos(ph);
}

/// How many pieces a head edge from p to q is drawn with: its true length on the head ball, in pieces of at most 5 cat
/// units, at least 1 (the flat map is stretched near the top of the head, so it would cut more than needed there). Every
/// checker measures it the same way: the edge in 1-unit steps of the flat map (as `pieces` cuts), the straight distances
/// between their ends on the ball added up.
inline int64_t headPieces(const Point& p, const Point& q) {
    const int64_t pu = centi(p.u), pv = centi(p.v), qu = centi(q.u), qv = centi(q.v);
    const int64_t m = pieces(qu - pu, qv - pv, restSize(Part::Head), 10000);
    double len = 0, a[3], b[3];
    headBallPoint((double)pu / 100, (double)pv / 100, a);
    for (int64_t j = 1; j <= m; ++j) {
        headBallPoint(((double)pu + (double)(qu - pu) * (double)j / (double)m) / 100,
                      ((double)pv + (double)(qv - pv) * (double)j / (double)m) / 100, b);
        const double dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
        len += std::sqrt(dx * dx + dy * dy + dz * dz);
        a[0] = b[0]; a[1] = b[1]; a[2] = b[2];
    }
    return std::max<int64_t>(1, (int64_t)std::ceil(len / 5 - 1e-9));
}

/// Whether a fill paints a whole part: on the head, a leg or the tail, a four-cornered rectangle (no holes) that covers
/// the part's whole 0–100 grid. It's drawn as one fill of the part's own outline (on the head, where head paint shows),
/// so it counts as its 4 points.
inline bool wholeFill(const Shape& shape, Part part) {
    if (shape.stroke || !cutsEveryEdge(part) || !shape.holes.empty() || shape.points.size() != 4) return false;
    std::vector<int64_t> us, vs;
    std::vector<std::pair<int64_t, int64_t>> corners;
    for (const auto& q : shape.points) { us.push_back(centi(q.u)); vs.push_back(centi(q.v)); corners.push_back({ centi(q.u), centi(q.v) }); }
    auto unique = [](std::vector<int64_t> x) { std::sort(x.begin(), x.end()); x.erase(std::unique(x.begin(), x.end()), x.end()); return x; };
    std::sort(corners.begin(), corners.end());
    const bool distinct = std::unique(corners.begin(), corners.end()) == corners.end();
    const auto u = unique(us), v = unique(vs);
    // Corners in order round the rectangle: each one shares u or v with the next (not a bow tie).
    bool inOrder = true;
    for (size_t i = 0; i < 4; ++i) {
        const Point& a = shape.points[i];
        const Point& b = shape.points[(i + 1) % 4];
        if (centi(a.u) != centi(b.u) && centi(a.v) != centi(b.v)) inOrder = false;
    }
    return distinct && inOrder && u.size() == 2 && v.size() == 2 && u[0] <= 0 && u[1] >= 10000 && v[0] <= 0 && v[1] >= 10000;
}

/// Points a ring or line is drawn with. Smooth curves, every stroke, and every edge on the legs and the tail are split
/// into pieces of at most 3 cat units, and every edge on the head into pieces of at most 5, by its length on the ball;
/// straight edges of fills on the belly, back and ears stay one piece (a stroke costs by its length, a fill doesn't).
inline size_t drawnPoints(const std::vector<Point>& ring, bool closed, bool split, RestSize size, bool head = false) {
    const size_t n = ring.size();
    if (!split || n < 2) return n;
    int64_t total = 0;
    for (size_t i = 0; i < (closed ? n : n - 1); ++i) {
        const Point& p = ring[i];
        const Point& q = ring[(i + 1) % n];
        total += head ? headPieces(p, q) : pieces(centi(q.u) - centi(p.u), centi(q.v) - centi(p.v), size);
    }
    return (size_t)total + (closed ? 0 : 1);
}

inline size_t drawnPoints(const Shape& shape, Part part) {
    if (wholeFill(shape, part)) return 4;
    const bool split = shape.smooth || cutsEveryEdge(part) || shape.stroke;
    const bool head = part == Part::Head;
    size_t n = drawnPoints(shape.points, !shape.stroke, split, restSize(part), head);
    for (const auto& h : shape.holes) n += drawnPoints(h, true, split, restSize(part), head);
    return n;
}

/// The points a ring or line is drawn with: smooth curves (uniform Catmull-Rom) and, where `split`, straight edges
/// are cut into `pieces` pieces each; other straight edges keep their points. The count is always `drawnPoints`.
/// (Sources/LookPaint.swift's flatten does exactly the same.)
inline std::vector<Point> flatten(const std::vector<Point>& ring, bool closed, bool smooth, bool split, RestSize size, bool head = false) {
    const long n = (long)ring.size();
    if (!split || n < 2) return ring;
    auto at = [&](long i) -> const Point& {
        return closed ? ring[(size_t)(((i % n) + n) % n)] : ring[(size_t)std::max(0L, std::min(n - 1, i))];
    };
    std::vector<Point> out;
    for (long i = 0; i < (closed ? n : n - 1); ++i) {
        const Point &p0 = at(i - 1), &p1 = at(i), &p2 = at(i + 1), &p3 = at(i + 2);
        const int64_t k = head ? headPieces(p1, p2) : pieces(centi(p2.u) - centi(p1.u), centi(p2.v) - centi(p1.v), size);
        for (int64_t j = 0; j < k; ++j) {
            const double t = (double)j / (double)k;
            if (smooth) {
                const double t2 = t * t, t3 = t2 * t;
                auto cr = [&](double a, double b, double c, double d) {
                    return 0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t2 + (3 * b - a - 3 * c + d) * t3);
                };
                out.push_back({ cr(p0.u, p1.u, p2.u, p3.u), cr(p0.v, p1.v, p2.v, p3.v) });
            } else {
                out.push_back({ p1.u + (p2.u - p1.u) * t, p1.v + (p2.v - p1.v) * t });
            }
        }
    }
    if (!closed) out.push_back(ring[(size_t)n - 1]);
    return out;
}

/// A shape's rings (a fill's outline and holes, or a stroke's line) cut into the points they're drawn with.
inline std::vector<std::vector<Point>> flattenShape(const Shape& shape, Part part) {
    if (wholeFill(shape, part)) return { shape.points };   // drawn as one fill of the part's outline: its 4 corners
    const bool split = shape.smooth || cutsEveryEdge(part) || shape.stroke;
    std::vector<std::vector<Point>> rings;
    const bool head = part == Part::Head;
    rings.push_back(flatten(shape.points, !shape.stroke, shape.smooth, split, restSize(part), head));
    for (const auto& h : shape.holes) rings.push_back(flatten(h, true, shape.smooth, split, restSize(part), head));
    return rings;
}

/// What a shape counts toward its part's point limit: its drawn points, 6 times for a stroke, and 7 more. On the head,
/// a fill counts its corners (4 for a whole-head fill), a line its drawn points 12 times, and each shape 15 more.
inline size_t cost(const Shape& shape, Part part) {
    if (part == Part::Head) {
        if (shape.stroke) return drawnPoints(shape, part) * HeadStrokeWeight + HeadShapePoints;
        size_t corners = shape.points.size();
        for (const auto& h : shape.holes) corners += h.size();
        return (wholeFill(shape, part) ? 4 : corners) + HeadShapePoints;
    }
    return drawnPoints(shape, part) * (shape.stroke ? StrokeWeight : 1) + ShapePoints;
}

/// Twice a ring's area, in 1/10,000 grid units² (the shoelace formula; exact).
inline int64_t doubleArea(const std::vector<Point>& ring) {
    int64_t sum = 0;
    for (size_t i = 0; i < ring.size(); ++i) {
        const Point& p = ring[i];
        const Point& q = ring[(i + 1) % ring.size()];
        sum += centi(p.u) * centi(q.v) - centi(q.u) * centi(p.v);
    }
    return sum < 0 ? -sum : sum;
}

/// Twice the painted area of a part's fills: every ring counts, holes too (in 1/10,000 grid units²).
inline int64_t doubleArea(const std::vector<Shape>& shapes) {
    int64_t sum = 0;
    for (const auto& s : shapes) {
        if (s.stroke) continue;
        sum += doubleArea(s.points);
        for (const auto& h : s.holes) sum += doubleArea(h);
    }
    return sum;
}

/// An area for messages, with one decimal: twice-area in 1/10,000 units -> "512.3".
inline std::string areaText(int64_t doubled) {
    const int64_t tenths = (doubled + 1000) / 2000;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10);
}

/// The base cat's own paint on a part: the built-in Shorthair's or Orange & white's (builtinLook), else none.
inline const std::vector<Shape>& builtinPart(Base base, Part part);

inline void appendUtf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out += (char)cp;
    } else if (cp < 0x800) {
        out += (char)(0xC0 | (cp >> 6));
        out += (char)(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += (char)(0xE0 | (cp >> 12));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    } else {
        out += (char)(0xF0 | (cp >> 18));
        out += (char)(0x80 | ((cp >> 12) & 0x3F));
        out += (char)(0x80 | ((cp >> 6) & 0x3F));
        out += (char)(0x80 | (cp & 0x3F));
    }
}

/// Offset of the first byte that isn't valid UTF-8 (no overlong forms, no surrogates, at most U+10FFFF), or -1.
inline long firstInvalidUtf8(const std::string& s) {
    const unsigned char* b = (const unsigned char*)s.data();
    const size_t n = s.size();
    size_t i = 0;
    while (i < n) {
        unsigned char c = b[i];
        if (c < 0x80) { ++i; continue; }
        size_t need = 0;
        uint32_t min = 0, cp = 0;
        if (c >= 0xC2 && c <= 0xDF) { need = 1; min = 0x80; cp = c & 0x1F; }
        else if (c >= 0xE0 && c <= 0xEF) { need = 2; min = 0x800; cp = c & 0x0F; }
        else if (c >= 0xF0 && c <= 0xF4) { need = 3; min = 0x10000; cp = c & 0x07; }
        else return (long)i;
        if (i + need >= n) return (long)i;
        for (size_t k = 1; k <= need; ++k) {
            unsigned char d = b[i + k];
            if ((d & 0xC0) != 0x80) return (long)i;
            cp = cp << 6 | (d & 0x3F);
        }
        if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return (long)i;
        i += need + 1;
    }
    return -1;
}

/// Code points of valid UTF-8.
inline std::vector<uint32_t> codePoints(const std::string& s) {
    std::vector<uint32_t> out;
    const unsigned char* b = (const unsigned char*)s.data();
    size_t i = 0;
    while (i < s.size()) {
        unsigned char c = b[i];
        if (c < 0x80) { out.push_back(c); i += 1; }
        else if (c < 0xE0) { out.push_back((uint32_t)(c & 0x1F) << 6 | (b[i + 1] & 0x3F)); i += 2; }
        else if (c < 0xF0) { out.push_back((uint32_t)(c & 0x0F) << 12 | (uint32_t)(b[i + 1] & 0x3F) << 6 | (b[i + 2] & 0x3F)); i += 3; }
        else { out.push_back((uint32_t)(c & 0x07) << 18 | (uint32_t)(b[i + 1] & 0x3F) << 12 | (uint32_t)(b[i + 2] & 0x3F) << 6 | (b[i + 3] & 0x3F)); i += 4; }
    }
    return out;
}

/// Characters a name never keeps: controls and bidi overrides (they could make a name read backwards).
inline bool isRemovedFromNames(uint32_t v) {
    return v <= 0x1F || (v >= 0x7F && v <= 0x9F) || (v >= 0x202A && v <= 0x202E) || (v >= 0x2066 && v <= 0x2069);
}

inline bool isTrimmedSpace(uint32_t v) {
    return v == 0x20 || v == 0xA0 || v == 0x1680 || (v >= 0x2000 && v <= 0x200A) || v == 0x2028 || v == 0x2029
        || v == 0x202F || v == 0x205F || v == 0x3000;
}

/// The name as shown: removed characters dropped, spaces trimmed at both ends.
inline std::vector<uint32_t> cleanName(const std::string& raw) {
    std::vector<uint32_t> cps;
    for (uint32_t c : codePoints(raw)) if (!isRemovedFromNames(c)) cps.push_back(c);
    size_t start = 0, end = cps.size();
    while (start < end && isTrimmedSpace(cps[start])) ++start;
    while (end > start && isTrimmedSpace(cps[end - 1])) --end;
    return std::vector<uint32_t>(cps.begin() + start, cps.begin() + end);
}

/// A string from the file, safe to print in a message: removed characters become "?", at most 40 characters.
inline std::string shown(const std::string& raw) {
    std::string out;
    size_t count = 0;
    for (uint32_t c : codePoints(raw)) {
        if (count == MaxNameLength) { out += "\xE2\x80\xA6"; break; }
        appendUtf8(out, isRemovedFromNames(c) ? (uint32_t)'?' : c);
        ++count;
    }
    return out;
}

// MARK: - Strict JSON reader

/// JSON exactly as RFC 8259 has it, plus the look rules: no duplicate keys, nesting at most 16 deep.
struct Value {
    enum Type { Null, Bool, Number, String, Array, Object } type = Null;
    bool boolean = false;
    double number = 0;
    std::string str;
    std::vector<Value> items;             // array items, or object values (names in `keys`)
    std::vector<std::string> keys;

    const Value* get(const char* name) const {
        for (size_t i = 0; i < keys.size(); ++i) if (keys[i] == name) return &items[i];
        return nullptr;
    }
};

struct Failure {
    std::string code;                     // "json" or "utf8"
    size_t offset = 0;                    // byte offset in the file
    std::string detail;
};

constexpr int MaxDepth = 16;

class Reader {
public:
    explicit Reader(const std::string& b) : b_(b) {}

    /// The whole file: optional UTF-8 BOM, then one JSON object.
    bool parse(Value& root, Failure& failure) {
        long bad = firstInvalidUtf8(b_);
        if (bad >= 0) { failure = { "utf8", (size_t)bad, "not valid UTF-8" }; return false; }
        if (b_.size() >= 3 && (unsigned char)b_[0] == 0xEF && (unsigned char)b_[1] == 0xBB && (unsigned char)b_[2] == 0xBF) i_ = 3;
        ws();
        if (i_ >= b_.size()) return fail("the file is empty", failure);
        if (b_[i_] != '{') return fail("the file must be one JSON object { ... }", failure);
        if (!value(root, 0)) { failure = failure_; return false; }
        ws();
        if (i_ < b_.size()) return fail("extra text after the JSON object", failure);
        return true;
    }

private:
    const std::string& b_;
    size_t i_ = 0;
    Failure failure_;

    bool fail(const char* detail, Failure& out) { out = { "json", i_, detail }; return false; }
    bool fail(const std::string& detail) { failure_ = { "json", i_, detail }; return false; }

    void ws() { while (i_ < b_.size() && (b_[i_] == ' ' || b_[i_] == '\t' || b_[i_] == '\n' || b_[i_] == '\r')) ++i_; }

    bool literal(const char* word, Value& v, Value::Type type, bool boolean) {
        std::string w(word);
        if (i_ + w.size() <= b_.size() && b_.compare(i_, w.size(), w) == 0) {
            i_ += w.size();
            v.type = type;
            v.boolean = boolean;
            return true;
        }
        return fail("unexpected character");
    }

    bool value(Value& v, int depth) {
        ws();
        if (i_ >= b_.size()) return fail("unexpected end of file");
        char c = b_[i_];
        if (c == '{') {
            if (depth >= MaxDepth) return fail("nested more than 16 levels deep");
            ++i_;
            v.type = Value::Object;
            std::set<std::string> seen;   // bytes, like the Mac reader
            ws();
            if (i_ < b_.size() && b_[i_] == '}') { ++i_; return true; }
            while (true) {
                ws();
                if (i_ >= b_.size() || b_[i_] != '"') return fail("expected a key in double quotes");
                size_t keyStart = i_;
                std::string key;
                if (!string(key)) return false;
                if (!seen.insert(key).second) {
                    i_ = keyStart;
                    return fail("the key \"" + shown(key) + "\" appears twice in the same object");
                }
                ws();
                if (i_ >= b_.size() || b_[i_] != ':') return fail("expected ':' after the key");
                ++i_;
                Value item;
                if (!value(item, depth + 1)) return false;
                v.keys.push_back(std::move(key));
                v.items.push_back(std::move(item));
                ws();
                if (i_ >= b_.size()) return fail("unexpected end of file");
                if (b_[i_] == ',') { ++i_; continue; }
                if (b_[i_] == '}') { ++i_; return true; }
                return fail("expected ',' or '}'");
            }
        }
        if (c == '[') {
            if (depth >= MaxDepth) return fail("nested more than 16 levels deep");
            ++i_;
            v.type = Value::Array;
            ws();
            if (i_ < b_.size() && b_[i_] == ']') { ++i_; return true; }
            while (true) {
                Value item;
                if (!value(item, depth + 1)) return false;
                v.items.push_back(std::move(item));
                ws();
                if (i_ >= b_.size()) return fail("unexpected end of file");
                if (b_[i_] == ',') { ++i_; continue; }
                if (b_[i_] == ']') { ++i_; return true; }
                return fail("expected ',' or ']'");
            }
        }
        if (c == '"') { v.type = Value::String; return string(v.str); }
        if (c == 't') return literal("true", v, Value::Bool, true);
        if (c == 'f') return literal("false", v, Value::Bool, false);
        if (c == 'n') return literal("null", v, Value::Null, false);
        if (c == '-' || (c >= '0' && c <= '9')) { v.type = Value::Number; return numberValue(v.number); }
        return fail("unexpected character");
    }

    bool digits() {
        size_t start = i_;
        while (i_ < b_.size() && b_[i_] >= '0' && b_[i_] <= '9') ++i_;
        return i_ > start;
    }

    bool numberValue(double& out) {
        size_t start = i_;
        if (b_[i_] == '-') ++i_;
        if (i_ >= b_.size() || b_[i_] < '0' || b_[i_] > '9') return fail("invalid number");
        if (b_[i_] == '0') ++i_; else digits();
        if (i_ < b_.size() && b_[i_] == '.') {
            ++i_;
            if (!digits()) return fail("invalid number");
        }
        if (i_ < b_.size() && (b_[i_] == 'e' || b_[i_] == 'E')) {
            ++i_;
            if (i_ < b_.size() && (b_[i_] == '+' || b_[i_] == '-')) ++i_;
            if (!digits()) return fail("invalid number");
        }
        std::string text = b_.substr(start, i_ - start);
        out = strtod(text.c_str(), nullptr);   // too big: inf (refused later)
        return true;
    }

    bool hex4(uint32_t& v) {
        if (i_ + 4 > b_.size()) return fail("bad \\u escape");
        v = 0;
        for (int k = 0; k < 4; ++k) {
            int h = hexValue((unsigned char)b_[i_]);
            if (h < 0) return fail("bad \\u escape");
            v = v << 4 | (uint32_t)h;
            ++i_;
        }
        return true;
    }

    bool string(std::string& out) {
        ++i_;   // the opening quote
        while (true) {
            if (i_ >= b_.size()) return fail("unterminated string");
            unsigned char c = (unsigned char)b_[i_];
            if (c == '"') { ++i_; return true; }
            if (c < 0x20) return fail("control character in a string (write it as \\n, \\t or \\u00XX)");
            if (c != '\\') { out += (char)c; ++i_; continue; }
            ++i_;
            if (i_ >= b_.size()) return fail("unterminated string");
            char e = b_[i_];
            ++i_;
            switch (e) {
                case '"': out += '"'; break;
                case '\\': out += '\\'; break;
                case '/': out += '/'; break;
                case 'b': out += '\b'; break;
                case 'f': out += '\f'; break;
                case 'n': out += '\n'; break;
                case 'r': out += '\r'; break;
                case 't': out += '\t'; break;
                case 'u': {
                    uint32_t cp = 0;
                    if (!hex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (i_ + 1 >= b_.size() || b_[i_] != '\\' || b_[i_ + 1] != 'u') return fail("lone surrogate in a \\u escape");
                        i_ += 2;
                        uint32_t lo = 0;
                        if (!hex4(lo)) return false;
                        if (lo < 0xDC00 || lo > 0xDFFF) return fail("lone surrogate in a \\u escape");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        return fail("lone surrogate in a \\u escape");
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default:
                    --i_;
                    return fail("unknown escape in a string");
            }
        }
    }
};

// MARK: - JSON writer (LookJSON.write on the Mac)

/// The shortest text that reads back as the same number; whole numbers without a point.
inline std::string jsonNumber(double d) {
    char b[40];
    if (d == std::floor(d) && std::fabs(d) < 1e15) { snprintf(b, sizeof b, "%lld", (long long)d); return b; }
    for (int p = 1; p <= 17; ++p) {
        snprintf(b, sizeof b, "%.*g", p, d);
        if (strtod(b, nullptr) == d) break;
    }
    return b;
}

inline std::string jsonQuote(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04X", c); out += b; }
                else out += (char)c;
        }
    }
    return out + "\"";
}

inline std::string jsonCompact(const Value& v) {
    std::string o;
    switch (v.type) {
        case Value::Null: return "null";
        case Value::Bool: return v.boolean ? "true" : "false";
        case Value::Number: return jsonNumber(v.number);
        case Value::String: return jsonQuote(v.str);
        case Value::Array:
            o = "[";
            for (size_t i = 0; i < v.items.size(); ++i) { if (i) o += ","; o += jsonCompact(v.items[i]); }
            return o + "]";
        case Value::Object:
            o = "{";
            for (size_t i = 0; i < v.items.size(); ++i) { if (i) o += ","; o += jsonQuote(v.keys[i]) + ":" + jsonCompact(v.items[i]); }
            return o + "}";
    }
    return "null";
}

/// JSON text for an object (a look file): each member on a line, and each member of an object inside it too (the
/// colors, each part); everything deeper on one line. Settings writes a look back this way after changing a color,
/// with every other key (notes, keys a newer Whisku knows) kept as it was.
inline std::string jsonWrite(const Value& root) {
    std::string out = "{\n";
    for (size_t i = 0; i < root.items.size(); ++i) {
        if (i) out += ",\n";
        const Value& m = root.items[i];
        out += "  " + jsonQuote(root.keys[i]) + ": ";
        if (m.type == Value::Object && !m.items.empty()) {
            out += "{\n";
            for (size_t k = 0; k < m.items.size(); ++k) {
                if (k) out += ",\n";
                out += "    " + jsonQuote(m.keys[k]) + ": " + jsonCompact(m.items[k]);
            }
            out += "\n  }";
        } else {
            out += jsonCompact(m);
        }
    }
    return out + "\n}\n";
}

/// "#RRGGBB", or "#RRGGBBAA" when it isn't opaque.
inline std::string colorHex(Color c) {
    char b[12];
    if (c.a == 255) snprintf(b, sizeof b, "#%02X%02X%02X", c.r, c.g, c.b);
    else snprintf(b, sizeof b, "#%02X%02X%02X%02X", c.r, c.g, c.b, c.a);
    return b;
}

// MARK: - Checks

inline std::string partList() {
    std::string s;
    for (int p = 0; p < (int)Part::Count; ++p) { if (p) s += ", "; s += partName((Part)p); }
    return s;
}

inline Problem tooBig(uint64_t size) {
    return { Problem::Error, "too-big", "", "the file is " + std::to_string(size) + " bytes (at most " + std::to_string(MaxFileBytes) + ")" };
}

class Checker {
public:
    std::vector<Problem> problems;

    std::optional<Look> run(const Value& root) {
        Look look;
        // whiskuLook
        if (const Value* v = root.get("whiskuLook")) {
            if (v->type == Value::Number && std::isfinite(v->number) && std::floor(v->number) == v->number && v->number >= 1) {
                if (v->number > 1) {
                    problems = { { Problem::Error, "version-newer", "whiskuLook",
                        "this look needs a newer Whisku (file version " + number(v->number) + ", this Whisku reads 1)" } };
                    return std::nullopt;
                }
            } else {
                error("type", "whiskuLook", "must be the whole number 1");
            }
        } else {
            error("version-missing", "whiskuLook", "missing: a look file has \"whiskuLook\": 1");
        }

        // name
        if (const Value* v = root.get("name")) {
            if (v->type == Value::String) {
                std::vector<uint32_t> cleaned = cleanName(v->str);
                if (cleaned.empty()) {
                    error("name", "name", "is empty");
                } else if (cleaned.size() > MaxNameLength) {
                    error("name", "name", "has " + std::to_string(cleaned.size()) + " characters (at most " + std::to_string(MaxNameLength) + ")");
                } else {
                    for (uint32_t c : cleaned) appendUtf8(look.name, c);
                }
            } else {
                error("type", "name", "must be a string");
            }
        } else {
            error("name", "name", "missing");
        }

        // base
        if (const Value* v = root.get("base")) {
            if (v->type == Value::String) {
                bool found = false;
                for (int b = 0; b < 5; ++b) if (v->str == baseName((Base)b)) { look.base = (Base)b; found = true; }
                if (!found) error("base", "base", "\"" + shown(v->str) + "\" isn't a base cat: use black, siamese, shorthair, orangeWhite or blank");
            } else {
                error("type", "base", "must be a string");
            }
        } else {
            error("base", "base", "missing: use black, siamese, shorthair, orangeWhite or blank");
        }

        // colors
        if (const Value* v = root.get("colors")) {
            if (v->type == Value::Object) {
                for (size_t i = 0; i < v->keys.size(); ++i) {
                    const std::string& key = v->keys[i];
                    if (!key.empty() && key[0] == '_') continue;
                    std::string path = "colors." + shown(key);
                    int found = -1;
                    for (int k = 0; k < (int)ColorKey::Count; ++k) if (key == colorKeyName((ColorKey)k)) found = k;
                    if (found < 0) {
                        warning("unknown-key", path, "not a color, ignored (colors are fur, nose, mouth, whiskers, outline, bodyOutline, pads, eyes)");
                        continue;
                    }
                    if (auto col = color(v->items[i], path)) look.colors[(ColorKey)found] = *col;
                }
            } else {
                error("type", "colors", "must be an object { }");
            }
        }

        // parts
        if (const Value* v = root.get("parts")) {
            if (v->type == Value::Object) {
                for (size_t i = 0; i < v->keys.size(); ++i) {
                    const std::string& key = v->keys[i];
                    if (!key.empty() && key[0] == '_') continue;
                    std::string path = "parts." + shown(key);
                    int found = -1;
                    for (int p = 0; p < (int)Part::Count; ++p) if (key == partName((Part)p)) found = p;
                    if (found < 0) {
                        warning("unknown-part", path, "not a part, ignored (parts are " + partList() + ")");
                        continue;
                    }
                    const Value& list = v->items[i];
                    if (list.type != Value::Array) {
                        error("type", path, "must be a list [ ] of shapes");
                        continue;
                    }
                    const Part part = (Part)found;
                    if (list.items.size() > suggestedShapes(part)) {
                        note("many-shapes", path, "has " + std::to_string(list.items.size()) + " shapes (more than "
                             + std::to_string(suggestedShapes(part)) + " can make Whisku use a little more CPU and battery)");
                    }
                    std::vector<Shape> shapes;
                    for (size_t s = 0; s < list.items.size(); ++s) {
                        if (auto sh = shape(list.items[s], path + "[" + std::to_string(s) + "]")) shapes.push_back(std::move(*sh));
                    }
                    // Counted on the shapes without errors (the others are refused anyway), with the base cat's own
                    // paint (the Shorthair's, the Orange & white's) drawn under them.
                    static const std::vector<Shape> none;
                    const std::vector<Shape>& underneath = look.base == Base::Black ? none : builtinPart(look.base, part);
                    size_t drawn = 0, baseDrawn = 0;
                    for (const auto& sh : shapes) drawn += cost(sh, part);
                    for (const auto& sh : underneath) baseDrawn += cost(sh, part);
                    // Over a budget, the look still loads, but the cat may stutter when it moves.
                    if (drawn + baseDrawn > maxDrawnPoints(part)) {
                        const std::string withBase = baseDrawn > 0 ? ", " + std::to_string(baseDrawn) + " of them the base cat's own pattern" : "";
                        warning("limit-points", path, "counts " + std::to_string(drawn + baseDrawn) + " points" + withBase + " (more than " + std::to_string(maxDrawnPoints(part))
                            + ", so the cat may stutter when it moves; " + (part == Part::Head
                               ? "on the head a fill counts its corners, a line a point per 5 cat units 12 times, and each shape counts 15 more)"
                               : "smooth curves, strokes, and every edge on the legs and the tail take a point per 3 cat units, a stroke's points count 6 times, and each shape counts 7 more)"));
                    }
                    if (part == Part::Head) {
                        size_t length = 0, baseLength = 0;
                        for (const auto& sh : shapes) length += drawnPoints(sh, part);
                        for (const auto& sh : underneath) baseLength += drawnPoints(sh, part);
                        if (length + baseLength > HeadLength) {
                            const std::string withBase = baseLength > 0 ? ", " + std::to_string(baseLength) + " of them the base cat's own pattern" : "";
                            warning("limit-length", path, "has an outline " + std::to_string(length + baseLength) + " pieces long" + withBase + " (more than "
                                + std::to_string(HeadLength) + ", so the cat may stutter when it moves; every edge counts a piece per 5 cat units of its length on the head ball, at least 1)");
                        }
                    }
                    const int64_t baseArea = doubleArea(underneath), area = doubleArea(shapes) + baseArea;
                    if (area > MaxAreaPerPart * 2 * 10000) {
                        const std::string withBase = baseArea > 0 ? ", " + areaText(baseArea) + " of it the base cat's own pattern" : "";
                        warning("limit-area", path, "paints an area of " + areaText(area) + withBase + " (more than " + std::to_string(MaxAreaPerPart)
                            + ", so the cat may stutter when it moves; 1.5 times the part's grid; holes count too)");
                    }
                    if (!list.items.empty() && !shownToday((Part)found)) {
                        note("hidden-part", path, "no pose shows this part yet; it's kept for later poses");
                    }
                    look.parts[(Part)found] = std::move(shapes);
                }
            } else {
                error("type", "parts", "must be an object { }");
            }
        }

        // anything else
        static const char* known[] = { "whiskuLook", "name", "base", "colors", "parts", "shape" };
        for (const std::string& key : root.keys) {
            if (!key.empty() && key[0] == '_') continue;
            bool isKnown = false;
            for (const char* k : known) if (key == k) isKnown = true;
            if (!isKnown) warning("unknown-key", shown(key), "not a look key, ignored (keys are whiskuLook, name, base, colors, parts)");
        }
        return look;
    }

private:
    void error(const std::string& code, const std::string& path, const std::string& detail) { problems.push_back({ Problem::Error, code, path, detail }); }
    void warning(const std::string& code, const std::string& path, const std::string& detail) { problems.push_back({ Problem::Warning, code, path, detail }); }
    void note(const std::string& code, const std::string& path, const std::string& detail) { problems.push_back({ Problem::Note, code, path, detail }); }

    std::optional<Color> color(const Value& value, const std::string& path) {
        if (value.type != Value::String) {
            error("type", path, "must be a string like \"#E8A0A8\"");
            return std::nullopt;
        }
        auto col = parseColor(value.str);
        if (!col) error("color", path, "\"" + shown(value.str) + "\" isn't a color: use \"#RRGGBB\" or \"#RRGGBBAA\"");
        return col;
    }

    /// One [u, v] point. Nullopt (and a problem) if it's wrong.
    std::optional<Point> point(const Value& value, const std::string& path) {
        if (value.type != Value::Array || value.items.size() != 2
            || value.items[0].type != Value::Number || value.items[1].type != Value::Number) {
            error("points", path, "must be [u, v]: two numbers");
            return std::nullopt;
        }
        double u = value.items[0].number, v = value.items[1].number;
        for (double x : { u, v }) {
            if (!(std::isfinite(x) && x >= MinCoordinate && x <= MaxCoordinate)) {
                error("number", path, number(x) + " is outside -50 to 150");
                return std::nullopt;
            }
        }
        return Point{ u, v };
    }

    /// A list of points (false if any is wrong).
    bool points(const Value& value, const std::string& path, std::vector<Point>& out) {
        bool ok = true;
        for (size_t i = 0; i < value.items.size(); ++i) {
            if (auto p = point(value.items[i], path + "[" + std::to_string(i) + "]")) out.push_back(*p); else ok = false;
        }
        return ok;
    }

    /// One shape; nullopt (and problems) if anything in it is wrong.
    std::optional<Shape> shape(const Value& value, const std::string& path) {
        if (value.type != Value::Object) {
            error("type", path, "must be an object { }");
            return std::nullopt;
        }
        bool ok = true;
        const Value* fillValue = value.get("fill");
        const Value* strokeValue = value.get("stroke");
        const bool isStroke = !fillValue && strokeValue;
        std::optional<Color> col;
        if (fillValue && strokeValue) {
            error("shape-kind", path, "has both \"fill\" and \"stroke\": use one");
            ok = false;
        } else if (const Value* colorValue = fillValue ? fillValue : strokeValue) {
            col = color(*colorValue, path + (isStroke ? ".stroke" : ".fill"));
            if (!col) ok = false;
        } else {
            error("shape-kind", path, "needs \"fill\" (a filled shape) or \"stroke\" (a line)");
            ok = false;
        }

        Shape shape;
        if (const Value* pv = value.get("points")) {
            if (pv->type == Value::Array) {
                std::vector<Point> p;
                if (points(*pv, path + ".points", p)) {
                    shape.points = std::move(p);
                    size_t need = isStroke ? 2 : 3;
                    if (shape.points.size() < need) {
                        error("points", path + ".points", std::string("a ") + (isStroke ? "stroke" : "fill") + " needs at least "
                            + std::to_string(need) + " points (has " + std::to_string(shape.points.size()) + ")");
                        ok = false;
                    }
                } else ok = false;
            } else {
                error("type", path + ".points", "must be a list of [u, v] points");
                ok = false;
            }
        } else {
            error("points", path, "needs \"points\"");
            ok = false;
        }

        if (const Value* hv = value.get("holes")) {
            if (isStroke) {
                warning("stroke-ignores", path + ".holes", "a stroke has no holes, ignored");
            } else if (hv->type == Value::Array) {
                for (size_t i = 0; i < hv->items.size(); ++i) {
                    std::string ringPath = path + ".holes[" + std::to_string(i) + "]";
                    const Value& ring = hv->items[i];
                    if (ring.type != Value::Array) {
                        error("type", ringPath, "must be a list of [u, v] points");
                        ok = false;
                        continue;
                    }
                    std::vector<Point> p;
                    if (points(ring, ringPath, p)) {
                        if (p.size() < 3) {
                            error("holes", ringPath, "a hole needs at least 3 points (has " + std::to_string(p.size()) + ")");
                            ok = false;
                        } else {
                            shape.holes.push_back(std::move(p));
                        }
                    } else ok = false;
                }
            } else {
                error("type", path + ".holes", "must be a list of rings (each a list of [u, v] points)");
                ok = false;
            }
        }

        if (const Value* wv = value.get("width")) {
            if (!isStroke) {
                warning("stroke-ignores", path + ".width", "a fill has no width, ignored");
            } else if (wv->type == Value::Number) {
                double w = wv->number;
                if (std::isfinite(w) && w > 0 && w <= MaxStrokeWidth) shape.width = w; else {
                    error("width", path + ".width", number(w) + " is out of range: more than 0, at most 12");
                    ok = false;
                }
            } else {
                error("type", path + ".width", "must be a number");
                ok = false;
            }
        } else if (isStroke) {
            error("width", path, "a stroke needs \"width\" (more than 0, at most 12)");
            ok = false;
        }

        if (const Value* sv = value.get("smooth")) {
            if (sv->type == Value::Bool) shape.smooth = sv->boolean; else {
                error("type", path + ".smooth", "must be true or false");
                ok = false;
            }
        }

        static const char* shapeKeys[] = { "fill", "stroke", "width", "points", "holes", "smooth" };
        for (const std::string& key : value.keys) {
            if (!key.empty() && key[0] == '_') continue;
            bool isKnown = false;
            for (const char* k : shapeKeys) if (key == k) isKnown = true;
            if (!isKnown) warning("unknown-key", path + "." + shown(key), "not a shape key, ignored (shape keys are fill, stroke, width, points, holes, smooth)");
        }

        if (!ok || !col) return std::nullopt;
        shape.stroke = isStroke;
        shape.color = *col;
        return shape;
    }
};

/// Checks the bytes of a look file. A look comes back only when there are no errors.
inline Result check(const std::string& bytes) {
    Result result;
    if (bytes.size() > MaxFileBytes) { result.problems.push_back(tooBig(bytes.size())); return result; }
    Value root;
    Failure failure;
    Reader reader(bytes);
    if (!reader.parse(root, failure)) {
        result.problems.push_back({ Problem::Error, failure.code, "", failure.detail + " (at byte " + std::to_string(failure.offset) + ")" });
        return result;
    }
    Checker c;
    auto look = c.run(root);
    result.problems = std::move(c.problems);
    bool hasError = false;
    for (const auto& p : result.problems) if (p.level == Problem::Error) hasError = true;
    if (!hasError) result.look = std::move(look);
    return result;
}

/// The built-in Shorthair and Orange & white as looks (fur + paint, base black; shared/BuiltinLooks.hpp), read once. A
/// look on either base gets their paint under its own, and the two count together toward the limits.
inline const Look* builtinLook(Base base) {
    static const std::map<Base, Look> looks = [] {
        std::map<Base, Look> out;
        if (auto r = check(builtin_looks::shorthair); r.look) out[Base::Shorthair] = *r.look;
        if (auto r = check(builtin_looks::orangeWhite); r.look) out[Base::OrangeWhite] = *r.look;
        return out;
    }();
    auto it = looks.find(base);
    return it == looks.end() ? nullptr : &it->second;
}
inline const std::vector<Shape>& builtinPart(Base base, Part part) {
    static const std::vector<Shape> none;
    const Look* look = builtinLook(base);
    if (!look) return none;
    auto it = look->parts.find(part);
    return it == look->parts.end() ? none : it->second;
}

inline Result cantRead() {
    Result r;
    r.problems.push_back({ Problem::Error, "file", "", "can't read the file" });
    return r;
}

// MARK: - Command line (the Windows app adds the file reading and the output)

inline std::string problemLines(const std::vector<Problem>& problems) {
    std::vector<const Problem*> ordered;
    for (int level = 0; level < 3; ++level)
        for (const auto& p : problems) if ((int)p.level == level) ordered.push_back(&p);
    std::string out;
    for (size_t i = 0; i < ordered.size() && i < 100; ++i) out += ordered[i]->line() + "\n";
    if (ordered.size() > 100) out += "... and " + std::to_string(ordered.size() - 100) + " more\n";
    return out;
}

/// What `--look-check` prints; exit code 0 = the look loads (warnings allowed), 1 = refused, 2 = can't read.
inline std::string checkReport(const Result& r, int& exitCode) {
    for (const auto& p : r.problems) if (p.code == "file") { exitCode = 2; return problemLines(r.problems); }
    if (r.look) {
        std::string out = "OK \"" + r.look->name + "\" (base " + baseName(r.look->base) + ")\n";
        for (int p = 0; p < (int)Part::Count; ++p) {
            auto it = r.look->parts.find((Part)p);
            if (it == r.look->parts.end() || it->second.empty()) continue;
            // With the base cat's own pattern drawn under it (the Shorthair's, the Orange & white's), as checked.
            const auto& underneath = builtinPart(r.look->base, (Part)p);
            size_t drawn = 0, baseDrawn = 0;
            for (const auto& s : it->second) drawn += cost(s, (Part)p);
            for (const auto& s : underneath) baseDrawn += cost(s, (Part)p);
            const int64_t baseArea = doubleArea(underneath);
            const std::string withBase = underneath.empty() ? ""
                : " (the base cat's own pattern: " + std::to_string(baseDrawn) + " points, area " + areaText(baseArea) + ")";
            std::string outline;
            if ((Part)p == Part::Head) {
                size_t length = 0;
                for (const auto& s : underneath) length += drawnPoints(s, (Part)p);
                for (const auto& s : it->second) length += drawnPoints(s, (Part)p);
                outline = "outline " + std::to_string(length) + " of " + std::to_string(HeadLength) + ", ";
            }
            out += std::string("  ") + partName((Part)p) + ": " + std::to_string(it->second.size())
                + (it->second.size() == 1 ? " shape, " : " shapes, ") + std::to_string(drawn + baseDrawn) + " of " + std::to_string(maxDrawnPoints((Part)p)) + " points, "
                + outline + "area " + areaText(doubleArea(it->second) + baseArea) + " of " + std::to_string(MaxAreaPerPart) + withBase + "\n";
        }
        exitCode = 0;
        return out + problemLines(r.problems);
    }
    size_t errors = 0;
    for (const auto& p : r.problems) if (p.level == Problem::Error) ++errors;
    exitCode = 1;
    return problemLines(r.problems) + "REFUSED: " + std::to_string(errors) + " error" + (errors == 1 ? "" : "s") + "\n";
}

/// `--look-selftest <folder>`: every file listed in <folder>/expected.txt must give the listed result.
/// `readFile(name)` checks one file of the folder (size first); `files` lists the folder's .whiskulook files.
/// `drawn(look, part)`: the points the renderer cuts a part into (LookPaint.hpp), with the base cat's own pattern; without
/// it, each shape is cut here (flattenShape).
inline std::string selfTest(const std::optional<std::string>& manifest, const std::function<Result(const std::string&)>& readFile,
                            const std::vector<std::string>& files, int& failures,
                            const std::function<std::string(int&)>& more = nullptr,
                            const std::function<size_t(const Look&, Part)>& drawn = nullptr) {
    std::string log;
    failures = 0;
    auto expect = [&](bool ok, const std::string& what) {
        log += (ok ? "PASS  " : "FAIL  ") + what + "\n";
        if (!ok) ++failures;
    };
    if (!manifest) {
        expect(false, "can't read expected.txt");
        return log + "1 FAILED\n";
    }
    auto join = [](const std::set<std::string>& s) {
        std::string out;
        for (const auto& x : s) { if (!out.empty()) out += ","; out += x; }
        return out;
    };
    std::set<std::string> listed;
    size_t pos = 0;
    while (pos <= manifest->size()) {
        size_t end = manifest->find('\n', pos);
        if (end == std::string::npos) end = manifest->size();
        std::string line = manifest->substr(pos, end - pos);
        pos = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
        while (!line.empty() && (line.front() == ' ' || line.front() == '\t')) line.erase(0, 1);
        if (line.empty() || line[0] == '#') continue;
        std::vector<std::string> fields;
        std::string field;
        for (char c : line) {
            if (c == ' ' || c == '\t') { if (!field.empty()) fields.push_back(field); field.clear(); }
            else field += c;
        }
        if (!field.empty()) fields.push_back(field);
        if (fields.size() != 3) { expect(false, "expected.txt line: " + line); continue; }
        const std::string& file = fields[0];
        const std::string& kind = fields[1];
        std::set<std::string> expected;
        if (fields[2] != "-") {
            size_t p = 0;
            while (p <= fields[2].size()) {
                size_t comma = fields[2].find(',', p);
                if (comma == std::string::npos) comma = fields[2].size();
                expected.insert(fields[2].substr(p, comma - p));
                p = comma + 1;
            }
        }
        listed.insert(file);
        Result r = readFile(file);
        std::set<std::string> errors, warnings;
        for (const auto& p : r.problems) {
            if (p.level == Problem::Error) errors.insert(p.code);
            if (p.level == Problem::Warning) warnings.insert(p.code);
        }
        std::string got = "errors [" + join(errors) + "] warnings [" + join(warnings) + "]";
        // The drawing code cuts shapes into exactly as many points as the limits count, the base cat's own pattern too.
        if (r.look) {
            std::map<Part, std::vector<Shape>> all;
            if (const Look* base = builtinLook(r.look->base)) all = base->parts;
            for (const auto& [part, shapes] : r.look->parts) all[part].insert(all[part].end(), shapes.begin(), shapes.end());
            for (const auto& [part, shapes] : all) {
                size_t counted = 0, cut = 0;
                for (const auto& sh : shapes) {
                    counted += drawnPoints(sh, part);
                    if (!drawn) for (const auto& ring : flattenShape(sh, part)) cut += ring.size();
                }
                if (drawn) cut = drawn(*r.look, part);
                if (cut != counted) {
                    expect(false, file + ": " + partName(part) + " is drawn with " + std::to_string(cut) + " points, the check counts "
                        + std::to_string(counted));
                }
            }
        }
        if (kind == "ok") expect(r.look && errors.empty() && warnings.empty(), file + ": loads cleanly (" + got + ")");
        else if (kind == "bad") expect(!r.look && errors == expected, file + ": refused with " + fields[2] + " (" + got + ")");
        else if (kind == "warn") expect(r.look && errors.empty() && warnings == expected, file + ": loads with " + fields[2] + " (" + got + ")");
        else expect(false, "expected.txt: unknown kind " + kind);
    }
    for (const auto& f : files) {
        if (!listed.count(f)) expect(false, f + " isn't listed in expected.txt");
    }

    // A file that isn't there: "can't read", never a crash.
    Result missing = readFile("no-such-look.whiskulook");
    expect(missing.problems.size() == 1 && missing.problems[0].code == "file", "a missing file can't be read (file)");

    // The size limit, without a file that big in the repo: a valid look padded with spaces to exactly the limit
    // loads; one byte more is refused before it's read.
    std::string padded = "{\"whiskuLook\":1,\"name\":\"Pad\",\"base\":\"black\"}";
    padded.append(MaxFileBytes - padded.size(), ' ');
    expect(check(padded).look.has_value(), "a file of exactly " + std::to_string(MaxFileBytes) + " bytes loads");
    padded += ' ';
    Result big = check(padded);
    expect(big.problems.size() == 1 && big.problems[0].code == "too-big",
           "a file of " + std::to_string(MaxFileBytes + 1) + " bytes is refused (too-big)");

    // The built-in Shorthair and Orange & white are looks too, inside the same limits.
    expect(check(builtin_looks::shorthair).look.has_value(), "the built-in Shorthair look loads, inside the limits");
    expect(check(builtin_looks::orangeWhite).look.has_value(), "the built-in Orange & white look loads, inside the limits");

    if (more) log += more(failures);   // the app's own cases (the looks folder), before the summary
    log += failures == 0 ? "ALL PASS\n" : std::to_string(failures) + " FAILED\n";
    return log;
}

}  // namespace look
