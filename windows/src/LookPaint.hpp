// A look, ready to draw (Windows). Every shape is cut into points once (look::flattenShape, exactly as the limits
// count them); drawing then only moves points: the belly and ears under one transform each, the head point by point
// as a ball that turns (HeadBall), legs and the tail point by point along their bent shape. Sources/LookPaint.swift does the same on the Mac; the rules are in
// docs/look-format.md.
#pragma once

#include "GpuGraphics.hpp"
#include "CpuPictures.hpp"
#include <functional>
#include <type_traits>
#include "LookFile.hpp"

namespace look {

/// The head paint's ball (see Sources/LookPaint.swift HeadBall: part of the look format).
namespace HeadBall {
struct Point { float x, y, z; };
constexpr float side = 47.5f, up = 40, down = 30, deep = 29.6f;
constexpr float span = 1.7f, reach = 1.72f;   // the face map (Sources/LookPaint.swift HeadBall)
constexpr float pi = 3.14159265f;

/// A head grid point on the ball, head-local (y down, z toward the viewer): the face map.
inline Point point(float u, float v) {
    float X = (u / 50 - 1) * span, Y = (v / 50 - 1) * span;
    const float r = std::sqrt(X * X + Y * Y);
    if (r > reach) { X = X * reach / r; Y = Y * reach / r; }
    const float r2 = X * X + Y * Y, s = std::sqrt(1 - r2 / 4), uy = Y * s;
    return { side * X * s, (uy < 0 ? up : down) * uy, deep * (1 - r2 / 2) };
}

/// The head grid point of a point on (or near) the ball: the inverse of point, the same sums as the website's
/// headGridPoint (lookfile.js) and the Mac's HeadBall.grid.
inline Gdiplus::PointF grid(Point p) {
    float ux = p.x / side, uy = p.y / (p.y < 0 ? up : down), uz = p.z / deep;
    const float l = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (l > 0) { ux /= l; uy /= l; uz /= l; }
    const float k = std::sqrt(2 / std::max(1e-12f, 1 + uz));
    return Gdiplus::PointF(50 + ux * k / span * 50, 50 + uy * k / span * 50);
}

/// The face map's rim in grid units (`reach` from the middle): the ball takes a point past it as on it.
constexpr float rim = 50 * reach / span;

/// A grid point as the ball takes it: past the rim, on the rim in its direction from the middle (50, 50).
inline Gdiplus::PointF onDisk(Gdiplus::PointF p) {
    const float r = std::sqrt((p.X - 50) * (p.X - 50) + (p.Y - 50) * (p.Y - 50));
    return r <= rim ? p : Gdiplus::PointF(50 + (p.X - 50) * rim / r, 50 + (p.Y - 50) * rim / r);
}

/// Whether grid point (x, y) is inside a ring of grid points (even-odd).
inline bool inside(const std::vector<Gdiplus::PointF>& ring, float x, float y) {
    bool hit = false;
    for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
        const auto& a = ring[i]; const auto& b = ring[j];
        if ((a.Y > y) != (b.Y > y) && x < (b.X - a.X) * (y - a.Y) / (b.Y - a.Y) + a.X) hit = !hit;
    }
    return hit;
}

struct LineRun { std::vector<Gdiplus::PointF> points; bool own0, own1; };

/// A line (grid points) cut to the map's square: the pieces inside, each with whether its ends are the line's own.
inline std::vector<LineRun> cutToMap(const std::vector<Gdiplus::PointF>& line) {
    std::vector<LineRun> runs;
    std::vector<Gdiplus::PointF> run;
    bool own0 = true;
    for (size_t i = 0; i + 1 < line.size(); ++i) {
        const Gdiplus::PointF a = line[i], b = line[i + 1];
        const float dx = b.X - a.X, dy = b.Y - a.Y;
        float t0 = 0, t1 = 1;
        bool seen = true;
        const float ps[4] = { -dx, dx, -dy, dy }, qs[4] = { a.X, 100 - a.X, a.Y, 100 - a.Y };
        for (int k = 0; k < 4; ++k) {
            if (ps[k] == 0) { if (qs[k] < 0) seen = false; }
            else if (ps[k] < 0) t0 = std::max(t0, qs[k] / ps[k]);
            else t1 = std::min(t1, qs[k] / ps[k]);
        }
        if (!seen || t0 > t1) {
            if (!run.empty()) { runs.push_back({ std::move(run), own0, false }); run.clear(); }
            continue;
        }
        if (run.empty()) { run.emplace_back(a.X + dx * t0, a.Y + dy * t0); own0 = i == 0 && t0 == 0; }
        run.emplace_back(a.X + dx * t1, a.Y + dy * t1);
        if (t1 < 1) { runs.push_back({ std::move(run), own0, false }); run.clear(); }
    }
    if (!run.empty()) runs.push_back({ std::move(run), own0, true });
    return runs;
}


/// The ball turned as the head is (the same turn as projectHead3D).
struct View {
    float r0[3], r1[3], r2[3];   // the turn's rows
    struct Half { float b, b20, b21, s00, s01, s11; } halves[2];   // each half of the egg as seen (see the Swift)

    View(float yaw, float pitch) {
        const float cy = std::cos(yaw), sy = std::sin(yaw), cp = std::cos(pitch), sp = std::sin(pitch);
        r0[0] = cy; r0[1] = 0; r0[2] = sy;
        r1[0] = -sy * sp; r1[1] = cp; r1[2] = cy * sp;
        r2[0] = -sy * cp; r2[1] = -sp; r2[2] = cy * cp;
        const float bs[2] = { up, down };
        for (int k = 0; k < 2; ++k) {
            const float d[3] = { side * side, bs[k] * bs[k], deep * deep };
            auto dot = [&](const float* p, const float* q) { return p[0] * q[0] * d[0] + p[1] * q[1] * d[1] + p[2] * q[2] * d[2]; };
            const float b00 = dot(r0, r0), b01 = dot(r0, r1), b11 = dot(r1, r1), det = b00 * b11 - b01 * b01;
            halves[k] = { bs[k], dot(r2, r0), dot(r2, r1), b11 / det, -b01 / det, b00 / det };
        }
    }

    Point turn(const Point& p) const {
        return { r0[0] * p.x + r0[1] * p.y + r0[2] * p.z, r1[0] * p.x + r1[1] * p.y + r1[2] * p.z,
                 r2[0] * p.x + r2[1] * p.y + r2[2] * p.z };
    }

    /// How much a point of the ball faces the viewer now (its turned normal toward the viewer): seen when 0 or more.
    float facing(const Point& p) const {
        const float b = p.y < 0 ? up : down;
        return r2[0] * p.x / (side * side) + r2[1] * p.y / (b * b) + r2[2] * p.z / (deep * deep);
    }

    /// The ball's outline as seen now, in the direction `angle` from its center.
    Gdiplus::PointF edge(float angle) const {
        const float dx = std::cos(angle), dy = std::sin(angle);
        float bestR = 0;
        bool bestOwn = false;
        for (const Half& h : halves) {
            const float r = 1 / std::sqrt(h.s00 * dx * dx + 2 * h.s01 * dx * dy + h.s11 * dy * dy);
            const float sx = r * (h.s00 * dx + h.s01 * dy), sy = r * (h.s01 * dx + h.s11 * dy), pz = h.b20 * sx + h.b21 * sy;
            const float y = r0[1] * r * dx + r1[1] * r * dy + r2[1] * pz;   // that outline point, head-local y
            const bool own = h.b == up ? y <= 0 : y >= 0;
            if ((own && !bestOwn) || (own == bestOwn && r > bestR)) { bestR = r; bestOwn = own; }
        }
        return Gdiplus::PointF(bestR * dx, bestR * dy);
    }

    static float wrap(float a) {
        float d = std::fmod(a, 2 * pi);
        if (d > pi) d -= 2 * pi;
        if (d < -pi) d += 2 * pi;
        return d;
    }

    /// A closed ring as seen: the part facing the viewer, and the ball's outline where it goes round the back.
    std::vector<Gdiplus::PointF> visibleRing(const std::vector<Point>& ring) const {
        const size_t n = ring.size();
        std::vector<Point> p;
        std::vector<float> f;
        p.reserve(n); f.reserve(n);
        for (const auto& q : ring) { p.push_back(turn(q)); f.push_back(facing(q)); }
        std::vector<Gdiplus::PointF> out;
        size_t start = n;
        bool anyHidden = false;
        for (size_t i = 0; i < n; ++i) { if (f[i] >= 0 && start == n) start = i; if (f[i] < 0) anyHidden = true; }
        if (start == n) return out;
        if (!anyHidden) { for (const auto& q : p) out.emplace_back(q.x, q.y); return out; }
        float exitAngle = 0, sweep = 0, last = 0;
        for (size_t k = 0; k < n; ++k) {
            const size_t i = (start + k) % n, j = (start + k + 1) % n;
            const Point& a = p[i];
            const Point& b = p[j];
            if (f[i] >= 0) out.emplace_back(a.x, a.y);
            if ((f[i] >= 0) == (f[j] >= 0)) {
                if (f[j] < 0) { const float ang = std::atan2(b.y, b.x); sweep += wrap(ang - last); last = ang; }
                continue;
            }
            const float t = f[i] / (f[i] - f[j]);
            const Gdiplus::PointF c(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
            if (f[i] >= 0) {
                out.push_back(c);
                exitAngle = std::atan2(c.Y, c.X); last = exitAngle; sweep = 0;
                const float ang = std::atan2(b.y, b.x); sweep += wrap(ang - last); last = ang;
            } else {
                sweep += wrap(std::atan2(c.Y, c.X) - last);
                const int steps = std::max(1, (int)(std::fabs(sweep) / (5 * pi / 180)));
                for (int s = 1; s < steps; ++s) out.push_back(edge(exitAngle + sweep * (float)s / (float)steps));
                out.push_back(c);
            }
        }
        return out;
    }

    struct Run { std::vector<Gdiplus::PointF> points; bool ownStart, ownEnd; };

    /// A line as seen: its pieces facing the viewer, each with whether its ends are the line's own (not cut).
    std::vector<Run> visibleRuns(const std::vector<Point>& line) const {
        std::vector<Run> runs;
        std::vector<Gdiplus::PointF> run;
        bool ownStart = true;
        for (size_t i = 0; i < line.size(); ++i) {
            const Point a = turn(line[i]);
            const float fa = facing(line[i]);
            if (fa >= 0) run.emplace_back(a.x, a.y);
            if (i + 1 >= line.size()) break;
            const Point b = turn(line[i + 1]);
            const float fb = facing(line[i + 1]);
            if ((fa >= 0) != (fb >= 0)) {
                const float t = fa / (fa - fb);
                run.emplace_back(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
                if (fa >= 0) { runs.push_back({ std::move(run), ownStart, false }); run.clear(); } else ownStart = false;
            }
        }
        if (!run.empty()) runs.push_back({ std::move(run), ownStart, true });
        return runs;
    }

    /// The ball's outline as seen now: a point every 5 degrees.
    std::vector<Gdiplus::PointF> outline() const {
        std::vector<Gdiplus::PointF> out;
        for (int i = 0; i < 72; ++i) out.push_back(edge(i * 5 * pi / 180));
        return out;
    }

    /// Where the head can show paint now: the ball's whole outline (the face map reaches past every side any turn
    /// shows), pulled in a little so belly paint goes under its rim.
    std::vector<Gdiplus::PointF> covered() const {
        auto ring = outline();
        for (auto& q : ring) q = Gdiplus::PointF(q.X * 0.985f, q.Y * 0.985f);
        return ring;
    }
};
}  // namespace HeadBall

/// Where a leg's or the tail's grid sits this frame. u runs along the center line by length, from the shoulder, hip
/// or tail base (0) to the very tip of the paw or tail (100); v runs across, from the inner edge (0) to the outer edge
/// (100) (the tail: its upper edge at rest to its lower edge). Past either end, the grid goes on straight.
class LimbGrid {
public:
    /// Grid u at each sample along the limb (the grid is straight between them).
    std::vector<float> columns() const { std::vector<float> c; for (float l : lengths_) c.push_back(l / total_ * 100); return c; }

    LimbGrid(std::vector<Gdiplus::PointF> inner, std::vector<Gdiplus::PointF> outer, float tipLength)
        : inner_(std::move(inner)), outer_(std::move(outer)) {
        float sum = 0;
        std::vector<Gdiplus::PointF> centers;
        for (size_t i = 0; i < inner_.size(); ++i) {
            Gdiplus::PointF c((inner_[i].X + outer_[i].X) / 2, (inner_[i].Y + outer_[i].Y) / 2);
            if (!centers.empty()) sum += std::hypot(c.X - centers.back().X, c.Y - centers.back().Y);
            centers.push_back(c);
            lengths_.push_back(sum);
        }
        total_ = std::max(0.001f, sum + tipLength);
        auto unit = [](Gdiplus::PointF a, Gdiplus::PointF b) {
            float l = std::max(0.001f, std::hypot(b.X - a.X, b.Y - a.Y));
            return Gdiplus::PointF((b.X - a.X) / l, (b.Y - a.Y) / l);
        };
        if (centers.size() >= 2) {
            startDir_ = unit(centers[0], centers[1]);
            endDir_ = unit(centers[centers.size() - 2], centers[centers.size() - 1]);
        }
    }

    Gdiplus::PointF map(double gu, double gv) const {
        const float s = (float)(gu / 100.0) * total_, w = (float)(gv / 100.0);
        auto across = [&](size_t i) {
            return Gdiplus::PointF(inner_[i].X + (outer_[i].X - inner_[i].X) * w, inner_[i].Y + (outer_[i].Y - inner_[i].Y) * w);
        };
        const size_t last = inner_.size() - 1;
        if (s <= 0) {
            Gdiplus::PointF b = across(0);
            return Gdiplus::PointF(b.X + startDir_.X * s, b.Y + startDir_.Y * s);
        }
        if (s >= lengths_[last]) {
            Gdiplus::PointF b = across(last);
            const float extra = s - lengths_[last];
            return Gdiplus::PointF(b.X + endDir_.X * extra, b.Y + endDir_.Y * extra);
        }
        size_t lo = 0, hi = last;
        while (hi - lo > 1) {
            size_t mid = (lo + hi) / 2;
            if (lengths_[mid] <= s) lo = mid; else hi = mid;
        }
        const float f = (s - lengths_[lo]) / std::max(0.001f, lengths_[hi] - lengths_[lo]);
        Gdiplus::PointF a = across(lo), b = across(hi);
        return Gdiplus::PointF(a.X + (b.X - a.X) * f, a.Y + (b.Y - a.Y) * f);
    }

private:
    std::vector<Gdiplus::PointF> inner_, outer_;
    std::vector<float> lengths_;
    float total_ = 1;
    Gdiplus::PointF startDir_{ 0, 1 }, endDir_{ 0, 1 };
};

/// How a picture's units stretch near a point: a step (dx, dy) there is as long on the part as the step
/// (a·dx + b·dy, c·dy) (the lower-triangular factor of the map's metric). Flat parts: 1, 0, 1. The Mac's
/// LookPictures.Stretch.
struct Stretch {
    float a = 1, b = 0, c = 1;
    /// A step on the map → that step on the part (cat units).
    Gdiplus::PointF toPart(float dx, float dy) const { return Gdiplus::PointF(a * dx + b * dy, c * dy); }
    /// A step on the part → that step on the map.
    Gdiplus::PointF toMap(float tx, float ty) const { const float y = ty / c; return Gdiplus::PointF((tx - b * y) / a, y); }
    Stretch mean(const Stretch& o) const { return { (a + o.a) / 2, (b + o.b) / 2, (c + o.c) / 2 }; }
};

/// How the face map stretches near grid point (x, y), from head ball points a short step away: half a grid unit, or
/// less near the map's rim so the steps stay inside it (past the rim the map holds still, and its stretch would read
/// as nothing: a pen there would grow without end). a and c are kept above 0.05 just in case. In double precision (the
/// steps near the rim are tiny), as the Mac's LookPictures.headStretch and the website: the same numbers.
inline Stretch headStretch(float x, float y) {
    const double r = std::sqrt((x - 50.0) * (x - 50.0) + (y - 50.0) * (y - 50.0));
    const double rim = 50.0 * 1.72 / 1.7;   // HeadBall::rim
    const double h = std::max(1e-3, std::min(0.5, (rim - r) / 2));
    double p[3], q[3], ju[3], jv[3];
    headBallPoint(x + h, y, p); headBallPoint(x - h, y, q);
    for (int k = 0; k < 3; ++k) ju[k] = (p[k] - q[k]) / (2 * h);
    headBallPoint(x, y + h, p); headBallPoint(x, y - h, q);
    for (int k = 0; k < 3; ++k) jv[k] = (p[k] - q[k]) / (2 * h);
    const double g11 = ju[0] * ju[0] + ju[1] * ju[1] + ju[2] * ju[2], g12 = ju[0] * jv[0] + ju[1] * jv[1] + ju[2] * jv[2];
    const double g22 = jv[0] * jv[0] + jv[1] * jv[1] + jv[2] * jv[2];
    const double a = std::max(0.05, std::sqrt(g11)), b = g12 / a, c = std::max(0.05, std::sqrt(std::max(0.0, g22 - b * b)));
    return { (float)a, (float)b, (float)c };
}

/// A line with round ends and joins as triangles (picture units, in threes), handed to `send` in batches of about
/// `batch` points; `send` returns false to stop, and then so does this (the Mac's LookPictures.lineTriangles). The work
/// grows with the line's points, not its length: a quad per piece, a fan over only the outside of each turn (one triangle
/// for a tiny one), a disc at each end. `pxX`, `pxY`: picture pixels per unit. `onHead`: the line is on the head's face
/// map, which stretches (not always along x and y), so its pen is a circle of the line's width on the head ball (an
/// ellipse on the map, headStretch); its points are taken onto the map's rim first, as the ball takes them, and its
/// pieces are cut every 5 cat units on the ball. Otherwise straight stretches are drawn as one piece.
template <class Send>
inline bool lineTriangles(std::vector<Gdiplus::PointF> line, float half, float pxX, float pxY, bool onHead, Send send,
                          size_t batch = 1 << 16) {
    if (line.empty() || half <= 0) return true;
    using P = Gdiplus::PointF;
    if (onHead) for (auto& q : line) q = HeadBall::onDisk(q);
    std::vector<P> out;
    out.reserve(batch + 128);
    bool going = true;
    const float twoPi = 6.28318531f;
    auto st = [&](P p) { return onHead ? headStretch(p.X, p.Y) : Stretch{}; };
    auto flushIfFull = [&] {
        if (out.size() < batch) return;
        if (going) going = send(out);
        out.clear();
    };
    auto sides = [&](const Stretch& s) {   // of a whole disc, by its size in pixels
        const P ex = s.toMap(half, 0), ey = s.toMap(0, half);
        const float r = std::max(std::sqrt(ex.X * pxX * ex.X * pxX + ex.Y * pxY * ex.Y * pxY),
                                 std::sqrt(ey.X * pxX * ey.X * pxX + ey.Y * pxY * ey.Y * pxY));
        return std::max(8, std::min(40, (int)std::ceil(r * 1.2f)));
    };
    // The pen: a circle of radius `half` on the part, taken onto the map, gone round by turning one vector.
    auto fan = [&](P p, const Stretch& s, float a0, float sweep, int steps) {
        const int n = std::max(1, steps);
        const float step = sweep / n, cs = std::cos(step), sn = std::sin(step);
        float ux = std::cos(a0), uy = std::sin(a0);
        P e = s.toMap(ux * half, uy * half), last(p.X + e.X, p.Y + e.Y);
        for (int j = 0; j < n; ++j) {
            const float tx = ux * cs - uy * sn, ty = ux * sn + uy * cs;
            ux = tx; uy = ty;
            e = s.toMap(ux * half, uy * half);
            const P q(p.X + e.X, p.Y + e.Y);
            out.push_back(p); out.push_back(last); out.push_back(q);
            last = q;
        }
        flushIfFull();
    };
    P prev = line[0];
    Stretch sPrev = st(prev);
    bool haveDir = false;
    float d0x = 0, d0y = 0;
    fan(prev, sPrev, 0, twoPi, sides(sPrev));   // the round start
    auto visit = [&](P p) {
        const Stretch s1 = st(p);
        const P t = sPrev.mean(s1).toPart(p.X - prev.X, p.Y - prev.Y);   // the piece on the part (cat units)
        const float len = std::sqrt(t.X * t.X + t.Y * t.Y);
        if (len < 1e-6f) return;
        const float ex = t.X / len, ey = t.Y / len;
        if (haveDir) {
            // Turning toward +n (the direction turned +90 degrees) leaves the gap on the -n side, and the other way round.
            // Every gap gets a fan, even a tiny one (one triangle): an unfilled sliver shows as a faint seam.
            const float turn = std::atan2(d0x * ey - d0y * ex, d0x * ex + d0y * ey);
            if (std::fabs(turn) > 1e-6f) {
                const float n0 = std::atan2(d0x, -d0y);
                const int steps = std::max(1, (int)std::ceil(std::fabs(turn) / twoPi * sides(sPrev)));
                fan(prev, sPrev, turn > 0 ? n0 + twoPi / 2 : n0, turn, steps);
            }
        }
        const P nA = sPrev.toMap(-ey * half, ex * half), nB = s1.toMap(-ey * half, ex * half);
        const P a1(prev.X + nA.X, prev.Y + nA.Y), a2(prev.X - nA.X, prev.Y - nA.Y);
        const P b1(p.X + nB.X, p.Y + nB.Y), b2(p.X - nB.X, p.Y - nB.Y);
        out.push_back(a1); out.push_back(b1); out.push_back(b2); out.push_back(a1); out.push_back(b2); out.push_back(a2);
        flushIfFull();
        d0x = ex; d0y = ey; haveDir = true; prev = p; sPrev = s1;
    };
    for (size_t i = 1; i < line.size() && going; ++i) {
        const P a = line[i - 1], b = line[i];
        if (!onHead) {
            if (i + 1 < line.size()) {   // a point on a straight stretch needs no quad or turn of its own
                const P c = line[i + 1];
                const float ax = b.X - prev.X, ay = b.Y - prev.Y, bx = c.X - b.X, by = c.Y - b.Y;
                const float la = std::sqrt(ax * ax + ay * ay), lb = std::sqrt(bx * bx + by * by);
                if (la > 1e-9f && lb > 1e-9f && std::fabs(ax * by - ay * bx) < 1e-4f * la * lb && ax * bx + ay * by > 0) continue;
            }
            visit(b);
            continue;
        }
        const P t = st(P((a.X + b.X) / 2, (a.Y + b.Y) / 2)).toPart(b.X - a.X, b.Y - a.Y);
        const int pieces = std::max(1, (int)std::ceil(std::sqrt(t.X * t.X + t.Y * t.Y) / 5));
        for (int k = 1; k <= pieces; ++k) {
            const float f = (float)k / pieces;
            visit(k == pieces ? b : P(a.X + (b.X - a.X) * f, a.Y + (b.Y - a.Y) * f));
        }
    }
    if (going && line.size() > 1) fan(prev, sPrev, 0, twoPi, sides(sPrev));   // the round end
    if (going && !out.empty()) going = send(out);
    return going;
}

class Paint {
public:
    struct Piece {
        std::vector<std::vector<Gdiplus::PointF>> rings;   // belly, back, ears: rest cat units; head, legs, tail: grid units
        bool stroke = false;
        float width = 0;                                    // strokes: cat units
        Gdiplus::Color color;
        // Made on first use (GDI+ is running by then) and kept: the belly's and ears' whole path, and every
        // piece's brush or pen. Freed with the Paint, which the app drops before GDI+ shuts down.
        mutable std::unique_ptr<Gdiplus::GraphicsPath> path;
        mutable std::unique_ptr<Gdiplus::SolidBrush> brush;
        mutable std::unique_ptr<Gdiplus::Pen> pen;
        std::vector<std::vector<HeadBall::Point>> ball;     // the head: every point on the head ball, head-local
        std::vector<std::pair<bool, bool>> ballEnds;         // head lines: whether each piece's ends are the line's own
        bool whole = false;                                  // the whole part: one fill of the part's own outline (wholeFill)
    };

    /// A base cat's own colors where it has some besides its coat's: Blank is the black cat in white, with gray
    /// whiskers, leg lines and outline. A look's own colors replace them. Same as LookPaint.baseColors on the Mac.
    static std::map<ColorKey, look::Color> baseColors(Base b) {
        if (b != Base::Blank) return {};
        return { { ColorKey::Fur, { 0xFF, 0xFF, 0xFF, 255 } }, { ColorKey::Whiskers, { 0x8A, 0x8F, 0x96, 255 } },
                 { ColorKey::Outline, { 0xB4, 0xB9, 0xBF, 255 } }, { ColorKey::BodyOutline, { 0x9A, 0xA0, 0xA6, 255 } } };
    }

    /// The Shorthair's or the Orange & white's built-in look, ready to draw (made once), or null for the other cats.
    /// Never freed: its brushes would otherwise be freed after GDI+ shuts down.
    static const Paint* builtin(CatCoatTheme coat) {
        static const Paint* shorthair = builtinLook(Base::Shorthair) ? new Paint(*builtinLook(Base::Shorthair), CatCoatTheme::Shorthair) : nullptr;
        static const Paint* orangeWhite = builtinLook(Base::OrangeWhite) ? new Paint(*builtinLook(Base::OrangeWhite), CatCoatTheme::OrangeWhite) : nullptr;
        return coat == CatCoatTheme::Shorthair ? shorthair : coat == CatCoatTheme::OrangeWhite ? orangeWhite : nullptr;
    }

    explicit Paint(const Look& look) : Paint(look, baseCoatOf(look.base)) {}

    /// Makes the CPU pictures now, unless they're made already (the look loader calls it off the UI thread, before
    /// the look is drawn). False if `isCancelled` stopped it part way: then nothing is kept.
    bool prepareCpuPictures(const std::function<bool()>& isCancelled) const {
        if (shaped_->cpuMade) return true;
        std::map<Part, CpuPic> made;
        if (!makeCpuPictures(made, isCancelled)) return false;
        shaped_->cpuPictures = std::move(made);
        shaped_->cpuMade = true;
        return true;
    }

    /// A look's own colors with its base's under them (what setColors uses), without cutting its shapes.
    static std::map<ColorKey, look::Color> colorsOf(const Look& look) {
        const Look* builtinBase = look.base == Base::Black ? nullptr : builtinLook(look.base);
        std::map<ColorKey, look::Color> all;
        if (builtinBase) all = builtinBase->colors;
        for (const auto& [key, c] : baseColors(look.base)) all[key] = c;
        for (const auto& [key, c] : look.colors) all[key] = c;
        return all;
    }

    /// The same look with other colors (the color row's picks): the pieces and pictures, which come from the shapes
    /// alone, are shared, so nothing is cut or made again. Only for a look with the same base and shapes (sameShapes).
    std::unique_ptr<Paint> recolored(const Look& look) const {
        return std::unique_ptr<Paint>(new Paint(look, baseCoatOf(look.base), shaped_));
    }

    Paint(const Look& look, CatCoatTheme base) : look_(look) {
        const Look* builtinBase = look.base == Base::Black ? nullptr : builtinLook(look.base);
        setColors(look, base);
        std::map<Part, std::vector<Shape>> allParts;
        if (builtinBase) allParts = builtinBase->parts;
        for (const auto& [part, shapes] : look.parts) allParts[part].insert(allParts[part].end(), shapes.begin(), shapes.end());
        for (const auto& [part, shapes] : allParts) {
            if (shapes.empty()) continue;
            std::vector<Piece> list;
            bool clip = false;
            for (const auto& shape : shapes) {
                Piece piece;
                piece.stroke = shape.stroke;
                piece.width = (float)shape.width;
                piece.color = Gdiplus::Color(shape.color.a, shape.color.r, shape.color.g, shape.color.b);
                if (wholeFill(shape, part)) {
                    // The whole part: drawn as one fill of the part's own outline (on the head, where head paint shows).
                    // Its 4 corners are all it keeps; the caller's clip (legs, tail) or the head's cover gives the outline.
                    piece.whole = true;
                    std::vector<Gdiplus::PointF> corners;
                    for (const auto& q : shape.points) corners.emplace_back((float)q.u, (float)q.v);
                    piece.rings.push_back(std::move(corners));
                    if (kind(part) == Kind::Bending) clip = true;
                    list.push_back(std::move(piece));
                    continue;
                }
                if (shape.stroke) clip = true;
                const double uMax = part == Part::Tail ? 90 : 70;   // see Sources/LookPaint.swift
                for (const auto& ring : flattenShape(shape, part)) {
                    std::vector<Gdiplus::PointF> pts;
                    pts.reserve(ring.size());
                    for (const auto& p : ring) {
                        if (kind(part) == Kind::Bending) {
                            if (p.u < 0 || p.u > uMax || p.v < 0 || p.v > 100) clip = true;
                            pts.emplace_back((float)p.u, (float)p.v);
                        } else if (part == Part::Head) {   // on the head ball, turned each frame (drawHead)
                            pts.emplace_back((float)p.u, (float)p.v);
                        } else {
                            pts.push_back(restPoint(part, p.u, p.v));
                        }
                    }
                    piece.rings.push_back(std::move(pts));
                }
                if (part == Part::Head && !piece.stroke) {
                    for (const auto& ring : piece.rings) {
                        std::vector<HeadBall::Point> b;
                        b.reserve(ring.size());
                        for (const auto& g : ring) b.push_back(HeadBall::point(g.X, g.Y));
                        piece.ball.push_back(std::move(b));
                    }
                } else if (part == Part::Head && !piece.rings.empty()) {   // a line stops at the map's edges (cut there)
                    for (auto& run : HeadBall::cutToMap(piece.rings[0])) {
                        std::vector<HeadBall::Point> b;
                        for (const auto& g : run.points) b.push_back(HeadBall::point(g.X, g.Y));
                        piece.ball.push_back(std::move(b));
                        piece.ballEnds.emplace_back(run.own0, run.own1);
                    }
                }
                list.push_back(std::move(piece));
            }
            pieces_[part] = std::move(list);
            needsClip_[part] = clip;
        }
        // The belly pieces that reach the tucked hind paws, which show the belly's paint.
        auto belly = pieces_.find(Part::Belly);
        if (belly != pieces_.end()) {
            for (size_t i = 0; i < belly->second.size(); ++i) {
                const Piece& piece = belly->second[i];
                float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
                for (const auto& ring : piece.rings) for (const auto& p : ring) {
                    x0 = std::min(x0, p.X); y0 = std::min(y0, p.Y); x1 = std::max(x1, p.X); y1 = std::max(y1, p.Y);
                }
                const float h = piece.width / 2;
                for (const Gdiplus::RectF& paw : { tuckedPawLeft(), tuckedPawRight() }) {
                    // Only touching doesn't count, as with CGRect.intersects on the Mac.
                    if (x1 + h > paw.X && x0 - h < paw.X + paw.Width && y1 + h > paw.Y && y0 - h < paw.Y + paw.Height) {
                        pawPieces_.push_back(i);
                        break;
                    }
                }
            }
        }
    }

    /// The cat drawn: the base's own, or the black cat for the Shorthair and Orange & white (their pattern is paint).
    CatCoatTheme coat = CatCoatTheme::ClassicBlack;
    /// The cat the look starts from (the Shorthair or the Orange & white for their built-in looks).
    CatCoatTheme baseCoat = CatCoatTheme::ClassicBlack;
    static CatCoatTheme baseCoatOf(Base b) {
        switch (b) {
            case Base::Siamese: return CatCoatTheme::Siamese;
            case Base::Shorthair: return CatCoatTheme::Shorthair;
            case Base::OrangeWhite: return CatCoatTheme::OrangeWhite;
            default: return CatCoatTheme::ClassicBlack;
        }
    }

    /// The tucked hind paws' paint, body-local: the paw down to the curved line under it (see Sources/LookPaint.swift).
    static Gdiplus::RectF tuckedPawLeft() { return Gdiplus::RectF(-35.0f, 1.0f, 17.0f, 15.0f); }
    static Gdiplus::RectF tuckedPawRight() { return Gdiplus::RectF(18.0f, 1.0f, 17.0f, 15.0f); }
    bool hasPawPaint() const { return !pawPieces_.empty(); }


    const Look& look() const { return look_; }
    bool has(Part p) const { return pieces_.count(p) > 0; }
    /// The points a part is drawn with (for the self-test: the same as the checker counts).
    size_t drawnPoints(Part p) const {
        size_t n = 0;
        auto it = pieces_.find(p);
        if (it != pieces_.end()) for (const auto& piece : it->second) for (const auto& ring : piece.rings) n += ring.size();
        return n;
    }
    bool needsClip(Part p) const { auto it = needsClip_.find(p); return it != needsClip_.end() && it->second; }
    std::optional<Gdiplus::Color> color(ColorKey k) const {
        auto it = colors_.find(k);
        if (it == colors_.end()) return std::nullopt;
        return it->second;
    }

    /// The color drawn around each eye at rest (the head paint there, over the face's own color), for closed eyes that
    /// would blend into it (CatRenderer::closedEyeColor). Worked out once, the first time it's asked for.
    Gdiplus::Color aroundEye(bool isLeft) const {
        if (!aroundEyes_) aroundEyes_ = std::make_pair(colorAtEye(true), colorAtEye(false));
        return isLeft ? aroundEyes_->first : aroundEyes_->second;
    }

    /// Belly, back and ears (and the head's grid): a grid point in the part's rest cat units (see Sources/LookPaint.swift).
    static Gdiplus::PointF restPoint(Part part, double gu, double gv) {
        switch (part) {
            case Part::Head: return Gdiplus::PointF((float)(-52 + gu * 1.04), (float)(-46 + gv * 0.86));
            case Part::Belly: case Part::Back: return Gdiplus::PointF((float)(-52 + gu * 1.04), (float)(-62 + gv * 0.76));
            case Part::LeftEar: case Part::RightEar: {
                Gdiplus::PointF c[3];
                restEar(part == Part::LeftEar, c);
                const float mx = (c[0].X + c[1].X) / 2, my = (c[0].Y + c[1].Y) / 2;
                const float u = (float)(gu / 100.0), v = (float)(gv / 100.0 * 1.08);
                return Gdiplus::PointF(c[0].X + (c[1].X - c[0].X) * u + (c[2].X - mx) * v,
                                       c[0].Y + (c[1].Y - c[0].Y) * u + (c[2].Y - my) * v);
            }
            default: return Gdiplus::PointF((float)gu, (float)gv);
        }
    }

    /// An ear's corners at rest, head-local: inner base, outer base, tip (fixed by the file format; the left ear is
    /// the right one mirrored).
    static void restEar(bool isLeft, Gdiplus::PointF out[3]) {
        const float s = isLeft ? -1.0f : 1.0f;
        out[0] = Gdiplus::PointF(s * 9.0f, -16.0f);
        out[1] = Gdiplus::PointF(s * 35.0f, -5.0f);
        out[2] = Gdiplus::PointF(s * 26.4189f, -51.9424f);
    }

    /// The affine transform that takes three points to three others.
    static void transform(const Gdiplus::PointF a[3], const Gdiplus::PointF b[3], Gdiplus::Matrix& out) {
        Gdiplus::Matrix ma(a[1].X - a[0].X, a[1].Y - a[0].Y, a[2].X - a[0].X, a[2].Y - a[0].Y, a[0].X, a[0].Y);
        Gdiplus::Matrix mb(b[1].X - b[0].X, b[1].Y - b[0].Y, b[2].X - b[0].X, b[2].Y - b[0].Y, b[0].X, b[0].Y);
        ma.Invert();
        ma.Multiply(&mb, Gdiplus::MatrixOrderAppend);
        Gdiplus::REAL m[6];
        ma.GetElements(m);
        out.SetElements(m[0], m[1], m[2], m[3], m[4], m[5]);
    }

    /// Belly, back or an ear: the pieces under one transform (rest cat units → canvas).
    template <class G> void drawRigid(G& g, Part part, const Gdiplus::Matrix& m) const {
        auto it = pieces_.find(part);
        if (it == pieces_.end()) return;
        if constexpr (std::is_same_v<G, GpuGraphics>) { gpuRigid(g, part, &m); return; }
        else if (cpu::enabled()) { cpuRigid(g, part, &m); return; }
        Gdiplus::GraphicsState st = g.Save();
        g.MultiplyTransform(&m, Gdiplus::MatrixOrderPrepend);
        for (const auto& piece : it->second) {
            if (!piece.path) piece.path = makePath(piece, piece.rings);
            paint(g, piece, *piece.path);
        }
        g.Restore(st);
    }

    /// The belly under one transform, like drawRigid, with every point first moved sideways by `shift` times its
    /// `weight(y)` (rest units), so its lines keep drawRigid's widths. Edges are cut where the weight changes along them,
    /// so a long edge bends with the move (see turnCut); the cut points and their weights are worked out once.
        template <class G, class Weight> void drawShifted(G& g, Part part, const Gdiplus::Matrix& m, float shift, Weight weight) const {
        auto it = pieces_.find(part);
        if (it == pieces_.end()) return;
        if constexpr (std::is_same_v<G, GpuGraphics>) {
            // The belly's picture on rows (every 3 rest units), each moved sideways by shift × its weight.
            const Pic* pic = picture(g, part);
            if (!pic) return;
            const Gdiplus::RectF r = pic->rect;
            const int rows = std::max(2, (int)std::ceil(r.Height / 3));
            std::vector<float> v;
            v.reserve(rows * 24);
            auto vert = [&](float x, float y, float uu, float vv) { v.insert(v.end(), { x + shift * weight(y), y, uu, vv }); };
            for (int k = 0; k < rows; ++k) {
                const float y0 = r.Y + r.Height * k / rows, y1 = r.Y + r.Height * (k + 1) / rows;
                const float v0 = (float)k / rows, v1 = (float)(k + 1) / rows;
                vert(r.X, y0, 0, v0); vert(r.GetRight(), y0, 1, v0); vert(r.X, y1, 0, v1);
                vert(r.GetRight(), y0, 1, v0); vert(r.GetRight(), y1, 1, v1); vert(r.X, y1, 0, v1);
            }
            Gdiplus::GraphicsState st = g.Save();
            g.MultiplyTransform(&m, Gdiplus::MatrixOrderPrepend);
            g.drawMesh(pic->tex.srv, v);
            g.Restore(st);
            return;
        } else if (cpu::enabled()) {
            const CpuPic* pic = cpuPicture(part);
            if (!pic) return;
            const Gdiplus::RectF r = pic->rect;
            const int rows = std::max(2, (int)std::ceil(r.Height / 3));
            std::vector<float> v;
            auto vert = [&](float x, float y, float uu, float vv) { v.insert(v.end(), { x + shift * weight(y), y, uu, vv }); };
            for (int k = 0; k < rows; ++k) {
                const float y0 = r.Y + r.Height * k / rows, y1 = r.Y + r.Height * (k + 1) / rows;
                const float v0 = (float)k / rows, v1 = (float)(k + 1) / rows;
                vert(r.X, y0, 0, v0); vert(r.GetRight(), y0, 1, v0); vert(r.X, y1, 0, v1);
                vert(r.GetRight(), y0, 1, v0); vert(r.GetRight(), y1, 1, v1); vert(r.X, y1, 0, v1);
            }
            cpuMesh(g, *pic, v, &m);
            return;
        }
        auto cached = turned_.find(part);
        if (cached == turned_.end()) cached = turned_.emplace(part, turnCut(it->second, weight)).first;
        Gdiplus::GraphicsState st = g.Save();
        g.MultiplyTransform(&m, Gdiplus::MatrixOrderPrepend);
        for (size_t n = 0; n < it->second.size(); ++n) {
            std::vector<std::vector<Gdiplus::PointF>> rings;
            for (const auto& ring : cached->second[n]) {   // x, y, weight for every point
                std::vector<Gdiplus::PointF> pts;
                pts.reserve(ring.size() / 3);
                for (size_t i = 0; i + 2 < ring.size(); i += 3) pts.push_back(Gdiplus::PointF(ring[i] + shift * ring[i + 2], ring[i + 1]));
                rings.push_back(std::move(pts));
            }
            paint(g, it->second[n], *makePath(it->second[n], rings));
        }
        g.Restore(st);
    }

    /// Cutting edges for drawShifted: each edge into pieces over which the weight changes at most turnStep; if a part
    /// would get more than turnBudget extra points that way, every cut is made coarser by the same factor, so its drawing
    /// stays within the points the checker counted plus turnBudget. The same in lookpaint.js and LookPaint.swift.
    template <class Weight>
    static std::vector<std::vector<std::vector<float>>> turnCut(const std::vector<Piece>& list, Weight weight) {
        constexpr float turnStep = 0.04f, turnBudget = 300.0f;
        std::vector<std::vector<std::vector<float>>> ws;   // each ring's points' weights
        float need = 0;
        for (const auto& piece : list) {
            ws.emplace_back();
            for (const auto& ring : piece.rings) {
                std::vector<float> w;
                for (const auto& q : ring) w.push_back(weight(q.Y));
                size_t n = ring.size(), edges = piece.stroke ? (n ? n - 1 : 0) : n;
                for (size_t i = 0; i < edges; ++i) need += std::ceil(std::fabs(w[(i + 1) % n] - w[i]) / turnStep);
                ws.back().push_back(std::move(w));
            }
        }
        float step = need > turnBudget ? turnStep * need / turnBudget : turnStep;
        std::vector<std::vector<std::vector<float>>> out;
        for (size_t p = 0; p < list.size(); ++p) {
            out.emplace_back();
            for (size_t r = 0; r < list[p].rings.size(); ++r) {
                const auto& ring = list[p].rings[r]; const auto& w = ws[p][r];
                size_t n = ring.size(), edges = list[p].stroke ? (n ? n - 1 : 0) : n;
                std::vector<float> pts;
                for (size_t i = 0; i < edges; ++i) {
                    const auto& a = ring[i]; const auto& b = ring[(i + 1) % n];
                    int k = std::max(1, (int)std::ceil(std::fabs(w[(i + 1) % n] - w[i]) / step));
                    for (int j = 0; j < k; ++j) {
                        float f = (float)j / k, y = a.Y + (b.Y - a.Y) * f;
                        pts.insert(pts.end(), { a.X + (b.X - a.X) * f, y, j == 0 ? w[i] : (float)weight(y) });
                    }
                }
                if (list[p].stroke && n) pts.insert(pts.end(), { ring[n - 1].X, ring[n - 1].Y, w[n - 1] });
                out.back().push_back(std::move(pts));
            }
        }
        return out;
    }

    /// A leg or the tail: every point moved onto the bent shape. The caller clips when `needsClip` says so.
    /// A bending part's picture as a mesh: columns where the limb's samples are (straight between them, with a few more),
    /// rows across, every corner moved by the grid exactly as drawMapped moves points (x, y canvas; u, v 0…1).
    static std::vector<float> limbMesh(Part part, const LimbGrid& grid, Gdiplus::RectF r) {
        const RestSize rs = restSize(part);
        const float su = rs.u / 100.0f, sv = rs.v / 100.0f;
        std::vector<float> us = { -50 };
        for (float u : grid.columns()) if (u > -50 && u < 150 && u - us.back() > 0.5f) us.push_back(u);
        std::vector<float> dense;
        for (size_t i = 0; i < us.size(); ++i) {
            const float next = i + 1 < us.size() ? us[i + 1] : 150.0f;
            const int n = std::max(1, (int)std::ceil((next - us[i]) / 4));
            for (int k = 0; k < n; ++k) dense.push_back(us[i] + (next - us[i]) * k / n);
        }
        dense.push_back(150);
        const float vs[] = { -50, -15, 0, 25, 50, 75, 100, 115, 150 };
        auto corner = [&](float u, float vv, std::vector<float>& out) {
            Gdiplus::PointF p = grid.map(u, vv);
            out.insert(out.end(), { p.X, p.Y, (u * su - r.X) / r.Width, (vv * sv - r.Y) / r.Height });
        };
        std::vector<float> v;
        for (size_t i = 1; i < dense.size(); ++i) {
            for (size_t j = 1; j < sizeof vs / sizeof vs[0]; ++j) {
                corner(dense[i - 1], vs[j - 1], v); corner(dense[i], vs[j - 1], v); corner(dense[i - 1], vs[j], v);
                corner(dense[i], vs[j - 1], v); corner(dense[i], vs[j], v); corner(dense[i - 1], vs[j], v);
            }
        }
        return v;
    }

    template <class G> void drawBending(G& g, Part part, const LimbGrid& grid) const {
        if constexpr (std::is_same_v<G, GpuGraphics>) {
            // The picture on a mesh: columns where the limb's samples are (straight between them, with a few more),
            // rows across, every corner moved by the grid exactly as drawMapped moves points.
            const Pic* pic = picture(g, part);
            if (!pic) return;
            const Gdiplus::RectF r = pic->rect;
            const RestSize rs = restSize(part);
            const float su = rs.u / 100.0f, sv = rs.v / 100.0f;
            std::vector<float> us = { -50 };
            for (float u : grid.columns()) if (u > -50 && u < 150 && u - us.back() > 0.5f) us.push_back(u);
            std::vector<float> dense;
            for (size_t i = 0; i < us.size(); ++i) {
                const float next = i + 1 < us.size() ? us[i + 1] : 150.0f;
                const int n = std::max(1, (int)std::ceil((next - us[i]) / 4));
                for (int k = 0; k < n; ++k) dense.push_back(us[i] + (next - us[i]) * k / n);
            }
            dense.push_back(150);
            const float vs[] = { -50, -15, 0, 25, 50, 75, 100, 115, 150 };
            auto corner = [&](float u, float vv, std::vector<float>& out) {
                Gdiplus::PointF p = grid.map(u, vv);
                out.insert(out.end(), { p.X, p.Y, (u * su - r.X) / r.Width, (vv * sv - r.Y) / r.Height });
            };
            std::vector<float> v;
            for (size_t i = 1; i < dense.size(); ++i) {
                for (size_t j = 1; j < sizeof vs / sizeof vs[0]; ++j) {
                    corner(dense[i - 1], vs[j - 1], v); corner(dense[i], vs[j - 1], v); corner(dense[i - 1], vs[j], v);
                    corner(dense[i], vs[j - 1], v); corner(dense[i], vs[j], v); corner(dense[i - 1], vs[j], v);
                }
            }
            g.drawMesh(pic->tex.srv, v);
            return;
        } else if (cpu::enabled()) {
            const CpuPic* pic = cpuPicture(part);
            if (!pic) return;
            cpuMesh(g, *pic, limbMesh(part, grid, pic->rect), nullptr);
            return;
        }
        drawMapped(g, part, [&](float u, float v) { return grid.map(u, v); });
    }

    /// The head, a leg or the tail: every grid point moved by `map` (canvas points), this frame.
        template <class G, class Map> void drawMapped(G& g, Part part, Map map) const {
        auto it = pieces_.find(part);
        if (it == pieces_.end()) return;
        for (const auto& piece : it->second) {
            if (piece.whole) {   // inside the caller's clip
                Gdiplus::SolidBrush brush(piece.color);
                g.FillRectangle(&brush, -1000.0f, -1000.0f, 3000.0f, 3000.0f);
                continue;
            }
            std::vector<std::vector<Gdiplus::PointF>> rings;
            for (const auto& ring : piece.rings) {
                std::vector<Gdiplus::PointF> pts;
                pts.reserve(ring.size());
                for (const auto& p : ring) pts.push_back(map(p.X, p.Y));
                rings.push_back(std::move(pts));
            }
            paint(g, piece, *makePath(piece, rings));
        }
    }

    /// The head paint on the head ball, turned as the head is this frame, tilted and moved to the head center.
    /// `cover`: the head's cover (headCover) if the caller has built it this frame already.
    template <class G> void drawHead(G& g, Gdiplus::PointF center, float yaw, float pitch, float tilt, const Gdiplus::GraphicsPath* cover = nullptr) const {
        auto it = pieces_.find(Part::Head);
        if (it == pieces_.end()) return;
        if constexpr (std::is_same_v<G, GpuGraphics>) {
            // Each pixel of the head finds its spot on the head ball (GpuGraphics::drawHeadBall), cut to the cover.
            const Pic* pic = picture(g, Part::Head);
            if (!pic) return;
            const HeadBall::View v(yaw, pitch);
            const float rows[9] = { v.r0[0], v.r0[1], v.r0[2], v.r1[0], v.r1[1], v.r1[2], v.r2[0], v.r2[1], v.r2[2] };
            Gdiplus::GraphicsState st = g.Save();
            Gdiplus::GraphicsPath own;
            if (!cover) headCover(own, center, yaw, pitch, tilt);
            g.SetClip(cover ? cover : &own, Gdiplus::CombineModeIntersect);
            g.drawHeadBall(pic->tex.srv, rows, center, tilt);
            g.Restore(st);
            return;
        } else if (cpu::enabled()) {
            cpuHead(g, center, yaw, pitch, tilt, cover);
            return;
        }
        const HeadBall::View view(yaw, pitch);
        const float c = std::cos(tilt), s = std::sin(tilt);
        auto place = [&](Gdiplus::PointF q) { return Gdiplus::PointF(center.X + q.X * c - q.Y * s, center.Y + q.X * s + q.Y * c); };
        // A whole-head fill: the head's paint is clipped to where head paint shows (GDI+ clips have hard edges, so no
        // hairline is left where the paint meets that edge).
        bool whole = false;
        for (const auto& piece : it->second) whole = whole || piece.whole;
        Gdiplus::GraphicsState state = 0;
        if (whole) {
            state = g.Save();
            Gdiplus::GraphicsPath own;
            if (!cover) headCover(own, center, yaw, pitch, tilt);
            g.SetClip(cover ? cover : &own, Gdiplus::CombineModeIntersect);
        }
        for (const auto& piece : it->second) {
            if (piece.whole) {
                Gdiplus::SolidBrush brush(piece.color);
                g.FillRectangle(&brush, center.X - 200.0f, center.Y - 200.0f, 400.0f, 400.0f);
                continue;
            }
            std::vector<std::vector<Gdiplus::PointF>> rings;
            if (!piece.stroke) {
                for (size_t k = 0; k < piece.ball.size(); ++k) {
                    auto seen = view.visibleRing(piece.ball[k]);
                    // A ring wholly out of sight that goes round the face (the face map's middle, always in sight):
                    // everything in sight is inside it, so it shows as the ball's outline.
                    if (seen.empty() && HeadBall::inside(piece.rings[k], 50, 50)) seen = view.outline();
                    if (seen.size() < 2) continue;
                    for (auto& q : seen) q = place(q);
                    rings.push_back(std::move(seen));
                }
                auto path = makePath(piece, rings);
                paint(g, piece, *path);
                // Over a whole-head fill, an opaque fill also gets a thin edge in its own color: where it meets the head's
                // edge, its soft edge would let the fill under it show through as a hairline (as on the website; the Mac's
                // clipped layer leaves none).
                if (whole && piece.color.GetA() == 255) {
                    Gdiplus::Pen edge(piece.color, 0.6f);
                    edge.SetLineJoin(Gdiplus::LineJoinRound);
                    g.DrawPath(&edge, path.get());
                }
                continue;
            }
            // A line cut where it goes out of sight or off the map ends flat there; its own ends stay round.
            std::vector<Gdiplus::PointF> dots;
            for (size_t k = 0; k < piece.ball.size(); ++k) {
                const auto ends = piece.ballEnds[k];
                for (auto& run : view.visibleRuns(piece.ball[k])) {
                    if (run.points.size() < 2) continue;
                    for (auto& q : run.points) q = place(q);
                    if (run.ownStart && ends.first) dots.push_back(run.points.front());
                    if (run.ownEnd && ends.second) dots.push_back(run.points.back());
                    rings.push_back(std::move(run.points));
                }
            }
            auto path = makePath(piece, rings);
            Gdiplus::SolidBrush brush(piece.color);
            if (piece.color.GetA() == 255) {   // solid: the line and its round ends, drawn one after the other
                Gdiplus::Pen pen(piece.color, piece.width);
                pen.SetLineJoin(Gdiplus::LineJoinRound);
                g.DrawPath(&pen, path.get());
                for (const auto& d : dots) g.FillEllipse(&brush, d.X - piece.width / 2, d.Y - piece.width / 2, piece.width, piece.width);
            } else {                           // see-through: one region (line and ends united), so overlaps aren't darker
                Gdiplus::Pen pen(piece.color, piece.width);
                pen.SetLineJoin(Gdiplus::LineJoinRound);
                path->Widen(&pen);
                Gdiplus::Region area(path.get());
                for (const auto& d : dots) {
                    Gdiplus::GraphicsPath dot;
                    dot.AddEllipse(d.X - piece.width / 2, d.Y - piece.width / 2, piece.width, piece.width);
                    area.Union(&dot);
                }
                g.FillRegion(&brush, &area);
            }
        }
        if (whole) g.Restore(state);
    }

    /// Where the head can show paint this frame (canvas points): belly paint goes round it, as the head covers the body.
    static void headCover(Gdiplus::GraphicsPath& out, Gdiplus::PointF center, float yaw, float pitch, float tilt) {
        const float c = std::cos(tilt), s = std::sin(tilt);
        auto ring = HeadBall::View(yaw, pitch).covered();
        if (ring.size() < 3) return;
        for (auto& q : ring) q = Gdiplus::PointF(center.X + q.X * c - q.Y * s, center.Y + q.X * s + q.Y * c);
        out.AddPolygon(ring.data(), (INT)ring.size());
    }

    /// The belly's paint on the tucked hind paws (the caller has moved to body-local space and clipped to the paws).
    template <class G> void drawPawPaint(G& g) const {
        auto it = pieces_.find(Part::Belly);
        if (it == pieces_.end()) return;
        if constexpr (std::is_same_v<G, GpuGraphics>) { gpuRigid(g, Part::Belly, nullptr); return; }   // body-local, inside the paws' clip
        else if (cpu::enabled()) { cpuRigid(g, Part::Belly, nullptr); return; }
        for (size_t i : pawPieces_) {
            const Piece& piece = it->second[i];
            if (!piece.path) piece.path = makePath(piece, piece.rings);
            paint(g, piece, *piece.path);
        }
    }

    // MARK: Paint as pictures for the GPU (as the Mac's LookPictures)

    struct Pic { GpuGraphics::Tex tex; Gdiplus::RectF rect; };
    struct CpuPic { cpu::Raster raster; Gdiplus::RectF rect; };

    /// What comes from the shapes alone, shared by a look and its recolored copies.
    struct Shaped {
        std::map<Part, std::vector<Piece>> pieces;
        std::map<Part, bool> needsClip;
        std::vector<size_t> pawPieces;   // belly pieces that reach the tucked hind paws
        std::map<Part, std::vector<std::vector<std::vector<float>>>> turned;   // drawShifted's cut belly, made once
        std::map<Part, Pic> pictures;
        bool picturesMade = false;
        std::map<Part, CpuPic> cpuPictures;   // GDI+ lays these on (unless WHISKU_CPU_PICTURES=0)
        bool cpuMade = false;
        ~Shaped() { for (auto& kv : pictures) kv.second.tex.release(); }
    };

    /// What a part's picture covers: grid −50…150 in the part's rest cat units (the head: its map 0…100).
    static Gdiplus::RectF pictureRect(Part part) {
        if (part == Part::Head) return Gdiplus::RectF(0, 0, 100, 100);
        if (kind(part) == Kind::Bending) {
            const RestSize rs = restSize(part);
            const float su = rs.u / 100.0f, sv = rs.v / 100.0f;
            return Gdiplus::RectF(-50 * su, -50 * sv, 200 * su, 200 * sv);
        }
        const Gdiplus::PointF c[4] = { restPoint(part, -50, -50), restPoint(part, 150, -50), restPoint(part, -50, 150), restPoint(part, 150, 150) };
        float x0 = c[0].X, y0 = c[0].Y, x1 = c[0].X, y1 = c[0].Y;
        for (const auto& q : c) { x0 = std::min(x0, q.X); y0 = std::min(y0, q.Y); x1 = std::max(x1, q.X); y1 = std::max(y1, q.Y); }
        return Gdiplus::RectF(x0, y0, x1 - x0, y1 - y0);
    }

private:
    std::shared_ptr<Shaped> shaped_ = std::make_shared<Shaped>();
    std::map<Part, Pic>& pictures_ = shaped_->pictures;
    bool& picturesMade_ = shaped_->picturesMade;

    /// A part's picture (all made the first time the GPU draws this look).
    const Pic* picture(GpuGraphics& g, Part part) const {
        if (!picturesMade_) { picturesMade_ = true; makePictures(g); }
        auto it = pictures_.find(part);
        return it == pictures_.end() || !it->second.tex.srv ? nullptr : &it->second;
    }

    // MARK: Paint as pictures laid on by the CPU (Windows' way unless WHISKU_CPU_PICTURES=0; the Mac's LookFallback)

    /// A part's CPU picture, 2 pixels a cat unit. Made off the UI thread for a look being put on (the look loader in
    /// main.cpp: prepareCpuPictures); otherwise all made the first time GDI+ draws this look with them.
    const CpuPic* cpuPicture(Part part) const {
        if (!shaped_->cpuMade) { shaped_->cpuMade = true; makeCpuPictures(shaped_->cpuPictures, nullptr); }
        auto it = shaped_->cpuPictures.find(part);
        return it == shaped_->cpuPictures.end() ? nullptr : &it->second;
    }

    /// Makes every part's picture into `out`. Stops part way (and returns false) once `isCancelled` says so: checked
    /// between shapes and between batches of a line.
    bool makeCpuPictures(std::map<Part, CpuPic>& out, const std::function<bool()>& isCancelled) const {
        auto cancelled = [&] { return isCancelled && isCancelled(); };
        for (const auto& [part, list] : pieces_) {
            const Gdiplus::RectF r = pictureRect(part);
            const RestSize rs = restSize(part);
            const float k = 2;
            const int w = part == Part::Head ? headPictureSide(k) : std::max(1, (int)std::ceil(r.Width * k));
            const int h = part == Part::Head ? headPictureSide(k) : std::max(1, (int)std::ceil(r.Height * k));
            const float kx = w / r.Width, ky = h / r.Height;
            const bool bending = kind(part) == Kind::Bending;
            const float su = rs.u / 100.0f, sv = rs.v / 100.0f;
            auto toPx = [&](Gdiplus::PointF p) { return Gdiplus::PointF((p.X - r.X) * kx, (p.Y - r.Y) * ky); };
            CpuPic pic;
            pic.rect = r;
            pic.raster = cpu::Raster(w, h);
            for (const Piece& piece : list) {
                if (cancelled()) return false;
                const uint32_t color = cpu::premultiplied(piece.color);
                if (piece.whole) {
                    cpu::fill({ { { 0, 0 }, { (float)w, 0 }, { (float)w, (float)h }, { 0, (float)h } } }, false, color, pic.raster);
                    continue;
                }
                std::vector<std::vector<Gdiplus::PointF>> rings;
                if (part == Part::Head && piece.stroke) {
                    if (!piece.rings.empty()) for (auto& run : HeadBall::cutToMap(piece.rings[0])) rings.push_back(std::move(run.points));
                } else if (bending) {
                    for (const auto& ring : piece.rings) {
                        std::vector<Gdiplus::PointF> pts;
                        for (const auto& q : ring) pts.emplace_back(q.X * su, q.Y * sv);
                        rings.push_back(std::move(pts));
                    }
                } else {
                    rings = piece.rings;
                }
                if (!piece.stroke) {
                    for (auto& ring : rings) for (auto& q : ring) q = toPx(q);
                    cpu::fill(rings, true, color, pic.raster);
                    continue;
                }
                cpu::UnionMask mask(w, h);
                auto send = [&](const std::vector<Gdiplus::PointF>& tris) {
                    std::vector<Gdiplus::PointF> px;
                    px.reserve(tris.size());
                    for (const auto& q : tris) px.push_back(toPx(q));
                    mask.add(px);
                    return !cancelled();
                };
                for (const auto& line : rings)
                    if (!lineTriangles(line, piece.width / 2, kx, ky, part == Part::Head, send))
                        return false;
                mask.lay(color, pic.raster);
            }
            out[part] = std::move(pic);
        }
        return true;
    }

    /// Lays a small device-pixel picture over the box x0..x1, y0..y1 (made by `fill(out, left, top)`), inside the
    /// current clip.
    template <class G, class Fill> static void pasteDevice(G& g, float x0, float y0, float x1, float y1, Fill fill) {
        Gdiplus::RectF clip;
        g.GetClipBounds(&clip);
        Gdiplus::Matrix m;
        g.GetTransform(&m);
        Gdiplus::PointF c[4] = { { clip.X, clip.Y }, { clip.GetRight(), clip.Y }, { clip.X, clip.GetBottom() }, { clip.GetRight(), clip.GetBottom() } };
        m.TransformPoints(c, 4);
        float cx0 = c[0].X, cy0 = c[0].Y, cx1 = c[0].X, cy1 = c[0].Y;
        for (const auto& q : c) { cx0 = std::min(cx0, q.X); cy0 = std::min(cy0, q.Y); cx1 = std::max(cx1, q.X); cy1 = std::max(cy1, q.Y); }
        const int bx0 = (int)std::floor(std::max(x0, cx0)), by0 = (int)std::floor(std::max(y0, cy0));
        const int bx1 = (int)std::ceil(std::min(x1, cx1)), by1 = (int)std::ceil(std::min(y1, cy1));
        if (bx1 <= bx0 || by1 <= by0 || (long long)(bx1 - bx0) * (by1 - by0) > 4096LL * 4096LL) return;
        cpu::Raster out(bx1 - bx0, by1 - by0);
        fill(out, (float)bx0, (float)by0);
        Gdiplus::Bitmap bmp(out.w, out.h, out.w * 4, PixelFormat32bppPARGB, (BYTE*)out.px.data());
        const Gdiplus::GraphicsState st = g.Save();
        g.ResetTransform();
        g.SetInterpolationMode(Gdiplus::InterpolationModeNearestNeighbor);
        g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        g.DrawImage(&bmp, (Gdiplus::REAL)bx0, (Gdiplus::REAL)by0, (Gdiplus::REAL)out.w, (Gdiplus::REAL)out.h);
        g.Restore(st);
    }

    /// A picture on a mesh (x, y in user space, then `m` if given; u, v 0…1), through a device-pixel picture.
    template <class G> void cpuMesh(G& g, const CpuPic& pic, std::vector<float> v, const Gdiplus::Matrix* m) const {
        if (v.size() < 12) return;
        Gdiplus::Matrix world;
        g.GetTransform(&world);
        if (m) world.Multiply(m, Gdiplus::MatrixOrderPrepend);
        Gdiplus::REAL e[6];
        world.GetElements(e);
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (size_t i = 0; i + 3 < v.size(); i += 4) {
            const float x = v[i], y = v[i + 1];
            v[i] = e[0] * x + e[2] * y + e[4]; v[i + 1] = e[1] * x + e[3] * y + e[5];
            x0 = std::min(x0, v[i]); y0 = std::min(y0, v[i + 1]); x1 = std::max(x1, v[i]); y1 = std::max(y1, v[i + 1]);
        }
        pasteDevice(g, x0, y0, x1, y1, [&](cpu::Raster& out, float left, float top) {
            for (size_t i = 0; i + 3 < v.size(); i += 4) { v[i] -= left; v[i + 1] -= top; }
            out.drawTriangles(v, pic.raster);
        });
    }

    template <class G> void cpuRigid(G& g, Part part, const Gdiplus::Matrix* m) const {
        const CpuPic* pic = cpuPicture(part);
        if (!pic) return;
        const Gdiplus::RectF r = pic->rect;
        cpuMesh(g, *pic, { r.X, r.Y, 0, 0, r.GetRight(), r.Y, 1, 0, r.X, r.GetBottom(), 0, 1,
                           r.GetRight(), r.Y, 1, 0, r.GetRight(), r.GetBottom(), 1, 1, r.X, r.GetBottom(), 0, 1 }, m);
    }

    /// The head: each pixel's spot on the head ball (as the GPU's shader), worked out on a 4-pixel grid and filled in
    /// between, cut to the cover.
    template <class G> void cpuHead(G& g, Gdiplus::PointF center, float yaw, float pitch, float tilt, const Gdiplus::GraphicsPath* cover) const {
        const CpuPic* pic = cpuPicture(Part::Head);
        if (!pic) return;
        const HeadBall::View view(yaw, pitch);
        const float c = std::cos(tilt), s = std::sin(tilt);
        Gdiplus::Matrix world;
        g.GetTransform(&world);
        Gdiplus::PointF corners[4] = { { -52, -52 }, { 52, -52 }, { -52, 52 }, { 52, 52 } };
        for (auto& q : corners) q = Gdiplus::PointF(center.X + q.X * c - q.Y * s, center.Y + q.X * s + q.Y * c);
        world.TransformPoints(corners, 4);
        float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
        for (const auto& q : corners) { x0 = std::min(x0, q.X); y0 = std::min(y0, q.Y); x1 = std::max(x1, q.X); y1 = std::max(y1, q.Y); }
        Gdiplus::Matrix inv;
        g.GetTransform(&inv);
        inv.Invert();
        Gdiplus::REAL ie[6];
        inv.GetElements(ie);
        auto local = [&](float dx, float dy, float& lx, float& ly) {   // device pixel → head-local, before the tilt
            const float px = ie[0] * dx + ie[2] * dy + ie[4] - center.X, py = ie[1] * dx + ie[3] * dy + ie[5] - center.Y;
            lx = px * c + py * s; ly = -px * s + py * c;
        };
        auto mapUV = [&](float lx, float ly, float& u, float& v) {
            const float a0 = view.r0[0] * lx + view.r1[0] * ly, a1 = view.r0[1] * lx + view.r1[1] * ly, a2 = view.r0[2] * lx + view.r1[2] * ly;
            const float c0 = view.r2[0], c1 = view.r2[1], c2 = view.r2[2];
            bool found = false;
            float bestZ = -1e9f, p0 = 0, p1 = 0, p2 = 0, bestB = HeadBall::up;
            for (float b : { HeadBall::up, HeadBall::down }) {
                const float d0 = 1 / (HeadBall::side * HeadBall::side), d1 = 1 / (b * b), d2 = 1 / (HeadBall::deep * HeadBall::deep);
                const float A = c0 * c0 * d0 + c1 * c1 * d1 + c2 * c2 * d2, B = 2 * (a0 * c0 * d0 + a1 * c1 * d1 + a2 * c2 * d2);
                const float C = a0 * a0 * d0 + a1 * a1 * d1 + a2 * a2 * d2 - 1, disc = B * B - 4 * A * C;
                if (disc < 0) continue;
                const float z = (-B + std::sqrt(disc)) / (2 * A);
                const float q0 = a0 + z * c0, q1 = a1 + z * c1, q2 = a2 + z * c2;
                const bool own = b == HeadBall::up ? q1 <= 0 : q1 >= 0;
                if (own && z > bestZ) { bestZ = z; p0 = q0; p1 = q1; p2 = q2; bestB = b; found = true; }
            }
            if (!found) return false;
            // The face map (as the GPU's shader): the point on the unit ball, laid flat by the equal-area map. The rim
            // reaches a little past the picture's square; there the picture's edge is used, as the GPU's sampler does.
            const float q0 = p0 / HeadBall::side, q1 = p1 / bestB, q2 = p2 / HeadBall::deep;
            const float k = std::sqrt(2 / std::max(1e-6f, 1 + q2)), fx = q0 * k, fy = q1 * k;
            if (fx * fx + fy * fy > HeadBall::reach * HeadBall::reach) return false;
            u = std::min(1.0f, std::max(0.0f, fx / (2 * HeadBall::span) + 0.5f));
            v = std::min(1.0f, std::max(0.0f, fy / (2 * HeadBall::span) + 0.5f));
            return true;
        };
        const Gdiplus::GraphicsState st = g.Save();
        Gdiplus::GraphicsPath own;
        if (!cover) headCover(own, center, yaw, pitch, tilt);
        g.SetClip(cover ? cover : &own, Gdiplus::CombineModeIntersect);
        const cpu::Raster& tex = pic->raster;
        pasteDevice(g, x0, y0, x1, y1, [&](cpu::Raster& out, float left, float top) {
            const int step = 4, gw = out.w / step + 2, gh = out.h / step + 2;
            std::vector<float> gu((size_t)gw * gh), gv((size_t)gw * gh);
            std::vector<char> ok((size_t)gw * gh);
            for (int gy = 0; gy < gh; ++gy) for (int gx = 0; gx < gw; ++gx) {
                float lx, ly;
                local(left + gx * step + 0.5f, top + gy * step + 0.5f, lx, ly);
                const size_t i = (size_t)gy * gw + gx;
                ok[i] = mapUV(lx, ly, gu[i], gv[i]);
            }
            auto texel = [&](float u, float v) {
                return tex.px[(size_t)std::min(tex.h - 1, std::max(0, (int)(v * tex.h))) * tex.w + std::min(tex.w - 1, std::max(0, (int)(u * tex.w)))];
            };
            for (int y = 0; y < out.h; ++y) {
                const int gy = y / step;
                const float fy = (float)(y % step) / step;
                for (int x = 0; x < out.w; ++x) {
                    const int gx = x / step;
                    const float fx = (float)(x % step) / step;
                    const size_t a = (size_t)gy * gw + gx, b = a + 1, c2 = a + gw, d = c2 + 1;
                    uint32_t sample;
                    if (ok[a] && ok[b] && ok[c2] && ok[d]) {
                        const float u = (gu[a] * (1 - fx) + gu[b] * fx) * (1 - fy) + (gu[c2] * (1 - fx) + gu[d] * fx) * fy;
                        const float v = (gv[a] * (1 - fx) + gv[b] * fx) * (1 - fy) + (gv[c2] * (1 - fx) + gv[d] * fx) * fy;
                        sample = texel(u, v);
                    } else {   // near the ball's edge: the pixel worked out on its own
                        float lx, ly, u, v;
                        local(left + x + 0.5f, top + y + 0.5f, lx, ly);
                        if (!mapUV(lx, ly, u, v)) continue;
                        sample = texel(u, v);
                    }
                    if (sample >> 24) out.px[(size_t)y * out.w + x] = sample;
                }
            }
        });
        g.Restore(st);
    }

    template <class G> void gpuRigid(G& g, Part part, const Gdiplus::Matrix* m) const {
        const Pic* pic = picture(g, part);
        if (!pic) return;
        const Gdiplus::RectF r = pic->rect;
        const std::vector<float> v = { r.X, r.Y, 0, 0, r.GetRight(), r.Y, 1, 0, r.X, r.GetBottom(), 0, 1,
                                       r.GetRight(), r.Y, 1, 0, r.GetRight(), r.GetBottom(), 1, 1, r.X, r.GetBottom(), 0, 1 };
        Gdiplus::GraphicsState st = g.Save();
        if (m) g.MultiplyTransform(m, Gdiplus::MatrixOrderPrepend);
        g.drawMesh(pic->tex.srv, v);
        g.Restore(st);
    }

    /// The head picture's side in pixels: square, `k` pixels a cat unit across the middle of the face (the face map is
    /// equal-area, so about as many everywhere); k = 4 gives 646, as on the Mac and the website.
    static int headPictureSide(float k) { return (int)std::ceil(k * HeadBall::side * 2 * HeadBall::span); }

    /// Every part's paint drawn into its picture from its pieces (cut as the drawing cuts them): fills even-odd, lines
    /// with round ends and joins; head lines stop at the map's edges and are as wide as the line on the head ball (the
    /// face map stretches), as the Mac's LookPictures.
    void makePictures(GpuGraphics& g) const {
        for (const auto& [part, list] : pieces_) {
            const Gdiplus::RectF r = pictureRect(part);
            const RestSize rs = restSize(part);
            const float k = 4;   // pixels per cat unit
            const int w = part == Part::Head ? headPictureSide(k) : (int)std::ceil(r.Width * k);
            const int h = part == Part::Head ? headPictureSide(k) : (int)std::ceil(r.Height * k);
            const bool bending = kind(part) == Kind::Bending;
            const float su = rs.u / 100.0f, sv = rs.v / 100.0f;
            Pic pic;
            pic.rect = r;
            pic.tex = g.renderPicture(w, h, [&](GpuGraphics& pg) {
                pg.ScaleTransform(w / r.Width, h / r.Height);
                pg.TranslateTransform(-r.X, -r.Y);
                for (const Piece& piece : list) {
                    Gdiplus::SolidBrush brush(piece.color);
                    if (piece.whole) { pg.FillRectangle(&brush, r.X - 1, r.Y - 1, r.Width + 2, r.Height + 2); continue; }
                    std::vector<std::vector<Gdiplus::PointF>> rings;
                    if (part == Part::Head && piece.stroke) {   // a head line stops at the map's edges (cut there)
                        if (!piece.rings.empty()) for (auto& run : HeadBall::cutToMap(piece.rings[0])) rings.push_back(std::move(run.points));
                    } else if (bending) {   // legs and tail: grid → rest cat units
                        for (const auto& ring : piece.rings) {
                            std::vector<Gdiplus::PointF> pts;
                            pts.reserve(ring.size());
                            for (const auto& q : ring) pts.emplace_back(q.X * su, q.Y * sv);
                            rings.push_back(std::move(pts));
                        }
                    } else {
                        rings = piece.rings;
                    }
                    if (!piece.stroke) { paint(pg, piece, *makePath(piece, rings)); continue; }
                    // Lines: triangles in batches into one union, so overlaps count once and nothing piles up.
                    pg.beginUnion();
                    auto send = [&](const std::vector<Gdiplus::PointF>& tris) { pg.addUnion(tris); return true; };
                    const bool head = part == Part::Head;
                    for (const auto& line : rings)
                        lineTriangles(line, piece.width / 2, w / r.Width, h / r.Height, head, send);
                    pg.endUnion(piece.color);
                }
            });
            pictures_[part] = pic;
        }
    }

    Look look_;
    std::map<Part, std::vector<Piece>>& pieces_ = shaped_->pieces;
    std::map<Part, std::vector<std::vector<std::vector<float>>>>& turned_ = shaped_->turned;
    std::map<Part, bool>& needsClip_ = shaped_->needsClip;
    std::map<ColorKey, Gdiplus::Color> colors_;
    std::vector<size_t>& pawPieces_ = shaped_->pawPieces;

    Paint(const Look& look, CatCoatTheme base, std::shared_ptr<Shaped> shared) : shaped_(std::move(shared)), look_(look) {
        setColors(look, base);
    }

    /// The cat's own colors: on a Shorthair or Orange & white base, the built-in look's colors and paint come first
    /// (their pattern is paint), and the cat is drawn as the black cat's shape in those colors (as on the Mac).
    mutable std::optional<std::pair<Gdiplus::Color, Gdiplus::Color>> aroundEyes_;

    /// The color at an eye's middle (CatRenderer::drawEye3D's): the head pieces drawn there in order (a see-through one
    /// mixed over what's under it), over the face's own color (the Siamese's dark mask, else the fur). Same as the Mac.
    Gdiplus::Color colorAtEye(bool isLeft) const {
        const Gdiplus::PointF g = HeadBall::grid({ (isLeft ? -1.0f : 1.0f) * 17.2f, -2.0f, 27.5f });
        Gdiplus::Color c = coat == CatCoatTheme::Siamese ? Gdiplus::Color(255, 45, 33, 27)   // CatRenderer's siamesePoint
                         : color(ColorKey::Fur).value_or(Gdiplus::Color(255, 22, 22, 24));    // CatRenderer's catBlack
        const float unit = restSize(Part::Head).u / 100.0f;   // grid units to cat units
        auto it = pieces_.find(Part::Head);
        if (it == pieces_.end()) return c;
        for (const auto& piece : it->second) {
            bool covers = false;
            if (!piece.stroke) {
                for (const auto& ring : piece.rings) covers = covers != HeadBall::inside(ring, g.X, g.Y);   // even-odd
            } else if (!piece.rings.empty()) {
                const auto& line = piece.rings[0];
                const float reach = piece.width / 2 / unit;
                for (size_t i = 1; i < line.size() && !covers; ++i) {
                    const auto a = line[i - 1], b = line[i];
                    const float dx = b.X - a.X, dy = b.Y - a.Y, len2 = dx * dx + dy * dy;
                    const float t = len2 == 0 ? 0 : std::clamp(((g.X - a.X) * dx + (g.Y - a.Y) * dy) / len2, 0.0f, 1.0f);
                    covers = std::hypot(a.X + t * dx - g.X, a.Y + t * dy - g.Y) <= reach;
                }
            }
            if (covers) {
                const float k = piece.color.GetA() / 255.0f;
                auto mix = [&](BYTE x, BYTE y) { return (BYTE)std::lround(x * k + y * (1 - k)); };
                c = Gdiplus::Color(255, mix(piece.color.GetR(), c.GetR()), mix(piece.color.GetG(), c.GetG()), mix(piece.color.GetB(), c.GetB()));
            }
        }
        return c;
    }

    void setColors(const Look& look, CatCoatTheme base) {
        const Look* builtinBase = look.base == Base::Black ? nullptr : builtinLook(look.base);
        baseCoat = base;
        coat = builtinBase || base == CatCoatTheme::Shorthair || base == CatCoatTheme::OrangeWhite ? CatCoatTheme::ClassicBlack : base;
        colors_.clear();
        for (const auto& [key, c] : colorsOf(look)) colors_[key] = Gdiplus::Color(c.a, c.r, c.g, c.b);
        aroundEyes_.reset();   // the fur may have changed (recolored copies keep the pieces)
    }

    static std::unique_ptr<Gdiplus::GraphicsPath> makePath(const Piece& piece, const std::vector<std::vector<Gdiplus::PointF>>& rings) {
        auto path = std::make_unique<Gdiplus::GraphicsPath>(Gdiplus::FillModeAlternate);   // even-odd: holes and islands
        for (const auto& ring : rings) {
            if (ring.size() < 2) continue;
            if (piece.stroke) path->AddLines(ring.data(), (INT)ring.size());
            else path->AddPolygon(ring.data(), (INT)ring.size());
            path->StartFigure();
        }
        return path;
    }

    template <class G> static void paint(G& g, const Piece& piece, Gdiplus::GraphicsPath& path) {
        if (piece.stroke) {
            if (!piece.pen) {
                piece.pen = std::make_unique<Gdiplus::Pen>(piece.color, piece.width);
                piece.pen->SetStartCap(Gdiplus::LineCapRound);
                piece.pen->SetEndCap(Gdiplus::LineCapRound);
                piece.pen->SetLineJoin(Gdiplus::LineJoinRound);
            }
            g.DrawPath(piece.pen.get(), &path);
        } else {
            if (!piece.brush) piece.brush = std::make_unique<Gdiplus::SolidBrush>(piece.color);
            g.FillPath(piece.brush.get(), &path);
        }
    }
};

}  // namespace look
