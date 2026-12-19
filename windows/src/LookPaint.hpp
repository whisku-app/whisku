// A look, ready to draw (Windows). Every shape is cut into points once (look::flattenShape, exactly as the limits
// count them); drawing then only moves points: the belly and ears under one transform each, the head point by point
// as a ball that turns (HeadBall), legs and the tail point by point along their bent shape. Sources/LookPaint.swift does the same on the Mac; the rules are in
// docs/look-format.md.
#pragma once

#include "LookFile.hpp"

namespace look {

/// The head paint's ball (see Sources/LookPaint.swift HeadBall: part of the look format).
namespace HeadBall {
struct Point { float x, y, z; };
constexpr float side = 46, up = 40, down = 30, deep = 29.6f;
constexpr float round = 100, top = -75, bottom = 90;   // degrees

inline Point point(float u, float v) {
    const float th = (u / 100 - 0.5f) * 2 * round * 3.14159265f / 180;
    const float ph = (top + v / 100 * (bottom - top)) * 3.14159265f / 180;
    return { side * std::sin(th) * std::cos(ph), (ph < 0 ? up : down) * std::sin(ph), deep * std::cos(th) * std::cos(ph) };
}

/// The ball turned as the head is (the same turn as projectHead3D).
struct View {
    float cy, sy, cp, sp;
    View(float yaw, float pitch) : cy(std::cos(yaw)), sy(std::sin(yaw)), cp(std::cos(pitch)), sp(std::sin(pitch)) {}

    Point turn(const Point& p) const {
        const float x1 = p.x * cy + p.z * sy, z1 = -p.x * sy + p.z * cy;
        return { x1, p.y * cp + z1 * sp, -p.y * sp + z1 * cp };
    }

    /// The ball's edge as seen now, in the direction `angle` from the center.
    Gdiplus::PointF edge(float angle) const {
        const float ca = std::cos(angle), sa = std::sin(angle);
        const float x = ca * cy - sa * sp * sy, y = sa * cp, z = ca * sy + sa * sp * cy;
        const float b = y < 0 ? up : down;
        const float r = 1 / std::sqrt((x / side) * (x / side) + (y / b) * (y / b) + (z / deep) * (z / deep));
        return Gdiplus::PointF(r * ca, r * sa);
    }

    static float wrap(float a) {
        float d = std::fmod(a, 2 * 3.14159265f);
        if (d > 3.14159265f) d -= 2 * 3.14159265f;
        if (d < -3.14159265f) d += 2 * 3.14159265f;
        return d;
    }

    /// A closed ring as seen: the part in front, and the ball's edge where it goes behind.
    std::vector<Gdiplus::PointF> visibleRing(const std::vector<Point>& ring) const {
        std::vector<Point> p;
        p.reserve(ring.size());
        for (const auto& q : ring) p.push_back(turn(q));
        const size_t n = p.size();
        std::vector<Gdiplus::PointF> out;
        size_t start = n;
        bool anyHidden = false;
        for (size_t i = 0; i < n; ++i) { if (p[i].z >= 0 && start == n) start = i; if (p[i].z < 0) anyHidden = true; }
        if (start == n) return out;
        if (!anyHidden) { for (const auto& q : p) out.emplace_back(q.x, q.y); return out; }
        float exitAngle = 0, sweep = 0, last = 0;
        for (size_t k = 0; k < n; ++k) {
            const Point& a = p[(start + k) % n];
            const Point& b = p[(start + k + 1) % n];
            if (a.z >= 0) out.emplace_back(a.x, a.y);
            if ((a.z >= 0) == (b.z >= 0)) {
                if (b.z < 0) { const float ang = std::atan2(b.y, b.x); sweep += wrap(ang - last); last = ang; }
                continue;
            }
            const float t = a.z / (a.z - b.z);
            const Gdiplus::PointF c(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
            if (a.z >= 0) {
                out.push_back(c);
                exitAngle = std::atan2(c.Y, c.X); last = exitAngle; sweep = 0;
                const float ang = std::atan2(b.y, b.x); sweep += wrap(ang - last); last = ang;
            } else {
                const float entry = std::atan2(c.Y, c.X);
                sweep += wrap(entry - last);
                const int steps = std::max(1, (int)(std::fabs(sweep) / (5 * 3.14159265f / 180)));
                for (int j = 1; j < steps; ++j) out.push_back(edge(exitAngle + sweep * (float)j / (float)steps));
                out.push_back(c);
            }
        }
        return out;
    }

    /// A line as seen: its pieces in front of the ball.
    std::vector<std::vector<Gdiplus::PointF>> visibleRuns(const std::vector<Point>& line) const {
        std::vector<std::vector<Gdiplus::PointF>> runs;
        std::vector<Gdiplus::PointF> run;
        for (size_t i = 0; i < line.size(); ++i) {
            const Point a = turn(line[i]);
            if (a.z >= 0) run.emplace_back(a.x, a.y);
            if (i + 1 >= line.size()) break;
            const Point b = turn(line[i + 1]);
            if ((a.z >= 0) != (b.z >= 0)) {
                const float t = a.z / (a.z - b.z);
                run.emplace_back(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t);
                if (a.z >= 0) { runs.push_back(std::move(run)); run.clear(); }
            }
        }
        if (!run.empty()) runs.push_back(std::move(run));
        return runs;
    }
};
}  // namespace HeadBall

/// Where a leg's or the tail's grid sits this frame. u runs along the center line by length, from the shoulder, hip
/// or tail base (0) to the very tip of the paw or tail (100); v runs across, from the inner edge (0) to the outer edge
/// (100) (the tail: its upper edge at rest to its lower edge). Past either end, the grid goes on straight.
class LimbGrid {
public:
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
    };

    explicit Paint(const Look& look) : look_(look) {
        switch (look.base) {
            case Base::Black: coat = CatCoatTheme::ClassicBlack; break;
            case Base::Siamese: coat = CatCoatTheme::Siamese; break;
            case Base::Shorthair: coat = CatCoatTheme::Shorthair; break;
            case Base::OrangeWhite: coat = CatCoatTheme::OrangeWhite; break;
        }
        for (const auto& [key, c] : look.colors) colors_[key] = Gdiplus::Color(c.a, c.r, c.g, c.b);
        for (const auto& [part, shapes] : look.parts) {
            if (shapes.empty()) continue;
            std::vector<Piece> list;
            bool clip = false;
            for (const auto& shape : shapes) {
                Piece piece;
                piece.stroke = shape.stroke;
                piece.width = (float)shape.width;
                piece.color = Gdiplus::Color(shape.color.a, shape.color.r, shape.color.g, shape.color.b);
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
                if (part == Part::Head) {
                    for (const auto& ring : piece.rings) {
                        std::vector<HeadBall::Point> b;
                        b.reserve(ring.size());
                        for (const auto& g : ring) b.push_back(HeadBall::point(g.X, g.Y));
                        piece.ball.push_back(std::move(b));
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

    CatCoatTheme coat = CatCoatTheme::ClassicBlack;

    /// The tucked hind paws, body-local (the renderer draws them here). Part of the look format: they show the belly's
    /// paint.
    static Gdiplus::RectF tuckedPawLeft() { return Gdiplus::RectF(-35.0f, 3.0f, 17.0f, 11.0f); }
    static Gdiplus::RectF tuckedPawRight() { return Gdiplus::RectF(18.0f, 3.0f, 17.0f, 11.0f); }
    bool hasPawPaint() const { return !pawPieces_.empty(); }


    const Look& look() const { return look_; }
    bool has(Part p) const { return pieces_.count(p) > 0; }
    bool needsClip(Part p) const { auto it = needsClip_.find(p); return it != needsClip_.end() && it->second; }
    std::optional<Gdiplus::Color> color(ColorKey k) const {
        auto it = colors_.find(k);
        if (it == colors_.end()) return std::nullopt;
        return it->second;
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
    void drawRigid(Gdiplus::Graphics& g, Part part, const Gdiplus::Matrix& m) const {
        auto it = pieces_.find(part);
        if (it == pieces_.end()) return;
        Gdiplus::GraphicsState st = g.Save();
        g.MultiplyTransform(&m, Gdiplus::MatrixOrderPrepend);
        for (const auto& piece : it->second) {
            if (!piece.path) piece.path = makePath(piece, piece.rings);
            paint(g, piece, *piece.path);
        }
        g.Restore(st);
    }

    /// A leg or the tail: every point moved onto the bent shape. The caller clips when `needsClip` says so.
    void drawBending(Gdiplus::Graphics& g, Part part, const LimbGrid& grid) const {
        drawMapped(g, part, [&](float u, float v) { return grid.map(u, v); });
    }

    /// The head, a leg or the tail: every grid point moved by `map` (canvas points), this frame.
    template <class Map>
    void drawMapped(Gdiplus::Graphics& g, Part part, Map map) const {
        auto it = pieces_.find(part);
        if (it == pieces_.end()) return;
        for (const auto& piece : it->second) {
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
    void drawHead(Gdiplus::Graphics& g, Gdiplus::PointF center, float yaw, float pitch, float tilt) const {
        auto it = pieces_.find(Part::Head);
        if (it == pieces_.end()) return;
        const HeadBall::View view(yaw, pitch);
        const float c = std::cos(tilt), s = std::sin(tilt);
        for (const auto& piece : it->second) {
            std::vector<std::vector<Gdiplus::PointF>> rings;
            for (const auto& ring : piece.ball) {
                auto runs = piece.stroke ? view.visibleRuns(ring) : std::vector<std::vector<Gdiplus::PointF>>{ view.visibleRing(ring) };
                for (auto& run : runs) {
                    if (run.size() < 2) continue;
                    for (auto& q : run) q = Gdiplus::PointF(center.X + q.X * c - q.Y * s, center.Y + q.X * s + q.Y * c);
                    rings.push_back(std::move(run));
                }
            }
            paint(g, piece, *makePath(piece, rings));
        }
    }

    /// The head ball's edge as seen this frame (canvas points): belly paint goes round it, as the head covers the body.
    static void headEdge(Gdiplus::GraphicsPath& out, Gdiplus::PointF center, float yaw, float pitch, float tilt) {
        const HeadBall::View view(yaw, pitch);
        const float c = std::cos(tilt), s = std::sin(tilt);
        Gdiplus::PointF pts[72];
        for (int i = 0; i < 72; ++i) {
            const Gdiplus::PointF e = view.edge((float)i / 72 * 2 * 3.14159265f);
            pts[i] = Gdiplus::PointF(center.X + e.X * c - e.Y * s, center.Y + e.X * s + e.Y * c);
        }
        out.AddPolygon(pts, 72);
    }

    /// The belly's paint on the tucked hind paws (the caller has moved to body-local space and clipped to the paws).
    void drawPawPaint(Gdiplus::Graphics& g) const {
        auto it = pieces_.find(Part::Belly);
        if (it == pieces_.end()) return;
        for (size_t i : pawPieces_) {
            const Piece& piece = it->second[i];
            if (!piece.path) piece.path = makePath(piece, piece.rings);
            paint(g, piece, *piece.path);
        }
    }

private:
    Look look_;
    std::map<Part, std::vector<Piece>> pieces_;
    std::map<Part, bool> needsClip_;
    std::map<ColorKey, Gdiplus::Color> colors_;
    std::vector<size_t> pawPieces_;   // belly pieces that reach the tucked hind paws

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

    static void paint(Gdiplus::Graphics& g, const Piece& piece, Gdiplus::GraphicsPath& path) {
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
