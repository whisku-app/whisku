// A look, ready to draw (Windows). Every shape is cut into points once (look::flattenShape, exactly as the limits
// count them); drawing then only moves points: the head, belly and ears under one transform each, legs and the
// tail point by point along their bent shape. Sources/LookPaint.swift does the same on the Mac; the rules are in
// docs/look-format.md.
#pragma once

#include "LookFile.hpp"

namespace look {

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
        std::vector<std::vector<Gdiplus::PointF>> rings;   // head, belly, back, ears: rest cat units; legs, tail: grid units
        bool stroke = false;
        float width = 0;                                    // strokes: cat units
        Gdiplus::Color color;
        // Made on first use (GDI+ is running by then) and kept: the head's, belly's and ears' whole path, and every
        // piece's brush or pen. Freed with the Paint, which the app drops before GDI+ shuts down.
        mutable std::unique_ptr<Gdiplus::GraphicsPath> path;
        mutable std::unique_ptr<Gdiplus::SolidBrush> brush;
        mutable std::unique_ptr<Gdiplus::Pen> pen;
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
                        } else {
                            pts.push_back(restPoint(part, p.u, p.v));
                        }
                    }
                    piece.rings.push_back(std::move(pts));
                }
                list.push_back(std::move(piece));
            }
            pieces_[part] = std::move(list);
            needsClip_[part] = clip;
        }
        hindPawLeft = paintColorAt(97, 50, Part::LeftHindFront);
        hindPawRight = paintColorAt(97, 50, Part::RightHindFront);
    }

    CatCoatTheme coat = CatCoatTheme::ClassicBlack;
    /// The tucked hind paws (sitting): the color painted at the tip of each hind leg's fur side, if any.
    std::optional<Gdiplus::Color> hindPawLeft, hindPawRight;

    const Look& look() const { return look_; }
    bool has(Part p) const { return pieces_.count(p) > 0; }
    bool needsClip(Part p) const { auto it = needsClip_.find(p); return it != needsClip_.end() && it->second; }
    std::optional<Gdiplus::Color> color(ColorKey k) const {
        auto it = colors_.find(k);
        if (it == colors_.end()) return std::nullopt;
        return it->second;
    }

    /// Head, belly, back and ears: a grid point in the part's rest cat units (see Sources/LookPaint.swift).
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

    /// Head, belly, back or an ear: the pieces under one transform (rest cat units → canvas).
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
        auto it = pieces_.find(part);
        if (it == pieces_.end()) return;
        for (const auto& piece : it->second) {
            std::vector<std::vector<Gdiplus::PointF>> rings;
            for (const auto& ring : piece.rings) {
                std::vector<Gdiplus::PointF> pts;
                pts.reserve(ring.size());
                for (const auto& p : ring) pts.push_back(grid.map(p.X, p.Y));
                rings.push_back(std::move(pts));
            }
            paint(g, piece, *makePath(piece, rings));
        }
    }

private:
    Look look_;
    std::map<Part, std::vector<Piece>> pieces_;
    std::map<Part, bool> needsClip_;
    std::map<ColorKey, Gdiplus::Color> colors_;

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

    /// The color of the topmost fill covering a point of a leg's grid (even-odd, holes included).
    std::optional<Gdiplus::Color> paintColorAt(float x, float y, Part part) const {
        auto it = pieces_.find(part);
        if (it == pieces_.end()) return std::nullopt;
        for (auto p = it->second.rbegin(); p != it->second.rend(); ++p) {
            if (p->stroke) continue;
            bool inside = false;
            for (const auto& ring : p->rings) {
                if (ring.size() < 3) continue;
                for (size_t i = 0, j = ring.size() - 1; i < ring.size(); j = i++) {
                    const auto &a = ring[i], &b = ring[j];
                    if ((a.Y > y) != (b.Y > y) && x < (b.X - a.X) * (y - a.Y) / (b.Y - a.Y) + a.X) inside = !inside;
                }
            }
            if (inside) return p->color;
        }
        return std::nullopt;
    }
};

}  // namespace look
