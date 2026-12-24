// Look paint as pictures laid on by the CPU, for GDI+ (the Mac's LookFallback.swift): each part's paint is made into a
// small picture once (CoverageFill, not GDI+: fast for any amount of paint), and each frame the pictures are laid onto
// the moving cat as textured triangles into a small device-pixel picture that GDI+ pastes in place. So a frame costs
// about the same whatever the paint.
#pragma once

#include <windows.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace look {
namespace cpu {

/// A small premultiplied BGRA picture (GDI+'s PixelFormat32bppPARGB), rows top first.
struct Raster {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    Raster() = default;
    Raster(int w_, int h_) : w(w_), h(h_), px((size_t)std::max(0, w_) * std::max(0, h_), 0) {}

    /// Source over destination, premultiplied, per channel.
    static uint32_t over(uint32_t s, uint32_t d) {
        const uint32_t k = 255 - (s >> 24);
        uint32_t out = 0;
        for (int shift = 0; shift < 32; shift += 8) {
            const uint32_t sc = (s >> shift) & 0xFF, dc = (d >> shift) & 0xFF;
            out |= std::min<uint32_t>(255, sc + (dc * k + 127) / 255) << shift;
        }
        return out;
    }

    /// Lays `tex` on through textured triangles: x, y in this picture's pixels, u, v 0…1, in threes. Each pixel takes
    /// the nearest texel, laid over what's there.
    void drawTriangles(const std::vector<float>& xyuv, const Raster& tex) {
        const float tw = (float)tex.w, th = (float)tex.h;
        for (size_t t = 0; t + 11 < xyuv.size(); t += 12) {
            const float ax = xyuv[t], ay = xyuv[t + 1], au = xyuv[t + 2], av = xyuv[t + 3];
            const float bx = xyuv[t + 4], by = xyuv[t + 5], bu = xyuv[t + 6], bv = xyuv[t + 7];
            const float cx = xyuv[t + 8], cy = xyuv[t + 9], cu = xyuv[t + 10], cv = xyuv[t + 11];
            const float area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
            if (std::fabs(area) < 1e-6f) continue;
            const float inv = 1 / area;
            const int x0 = std::max(0, (int)std::floor(std::min({ ax, bx, cx }))), x1 = std::min(w - 1, (int)std::ceil(std::max({ ax, bx, cx })));
            const int y0 = std::max(0, (int)std::floor(std::min({ ay, by, cy }))), y1 = std::min(h - 1, (int)std::ceil(std::max({ ay, by, cy })));
            for (int y = y0; y <= y1; ++y) {
                const float py = y + 0.5f;
                for (int x = x0; x <= x1; ++x) {
                    const float pxf = x + 0.5f;
                    const float w0 = ((bx - pxf) * (cy - py) - (cx - pxf) * (by - py)) * inv;
                    const float w1 = ((cx - pxf) * (ay - py) - (ax - pxf) * (cy - py)) * inv;
                    const float w2 = 1 - w0 - w1;
                    if (w0 < 0 || w1 < 0 || w2 <= 0) continue;   // shared edges counted once
                    const float u = w0 * au + w1 * bu + w2 * cu, v = w0 * av + w1 * bv + w2 * cv;
                    const int tx = std::min(tex.w - 1, std::max(0, (int)(u * tw))), ty = std::min(tex.h - 1, std::max(0, (int)(v * th)));
                    const uint32_t s = tex.px[(size_t)ty * tex.w + tx];
                    if ((s >> 24) == 0) continue;
                    uint32_t& d = px[(size_t)y * w + x];
                    d = (s >> 24) == 255 ? s : over(s, d);
                }
            }
        }
    }
};

/// Fills shapes into a Raster with smooth edges (4 × 4 samples a pixel), fast with many edges.
struct Edge { float x0, y0, x1, y1; int dir; };

/// The color laid over pixel i, scaled by how many of its 16 samples it covers.
inline void lay(uint32_t k, uint32_t color, uint32_t& d) {
    if (k >= 16 && (color >> 24) == 255) { d = color; return; }
    const uint32_t scaled = (((color & 0xFF) * k / 16) & 0xFF) | ((((color >> 8) & 0xFF) * k / 16) << 8)
        | ((((color >> 16) & 0xFF) * k / 16) << 16) | ((((color >> 24) & 0xFF) * k / 16) << 24);
    d = Raster::over(scaled, d);
}

inline int bits(uint16_t b) { int n = 0; while (b) { b &= (uint16_t)(b - 1); ++n; } return n; }

/// The scan behind every fill: for each pixel row, which of each pixel's 16 samples are inside, as bits, handed to
/// `row(y, bits, lo, hi)` with the columns touched; the row's bits are cleared after.
template <class Row>
inline void scan(const std::vector<Edge>& all, bool evenOdd, int w, int h, Row row) {
    if (all.empty() || w <= 0 || h <= 0) return;
    const int sub = 4, cells = w * sub;
    std::vector<std::vector<int>> starts((size_t)h * sub + 1);
    for (size_t k = 0; k < all.size(); ++k) {
        const Edge& e = all[k];
        const int first = std::max(0, (int)std::ceil(e.y0 * sub - 0.5f));
        const int last = std::min(h * sub - 1, (int)std::ceil(e.y1 * sub - 0.5f) - 1);
        if (first <= last) starts[first].push_back((int)k);
    }
    std::vector<float> ax, adx, aEnd;
    std::vector<int> aDir;
    std::vector<int> delta((size_t)cells + 1, 0);
    std::vector<uint16_t> rowBits((size_t)w, 0);
    for (int y = 0; y < h; ++y) {
        int rowLo = w, rowHi = 0;
        for (int s = 0; s < sub; ++s) {
            const int line = y * sub + s;
            const float sy = (line + 0.5f) / sub;
            size_t n = 0;
            for (size_t i = 0; i < ax.size(); ++i) {
                if (sy < aEnd[i]) { ax[n] = ax[i] + adx[i]; adx[n] = adx[i]; aEnd[n] = aEnd[i]; aDir[n] = aDir[i]; ++n; }
            }
            ax.resize(n); adx.resize(n); aEnd.resize(n); aDir.resize(n);
            for (int k : starts[line]) {
                const Edge& e = all[k];
                const float slope = (e.x1 - e.x0) / (e.y1 - e.y0);
                ax.push_back(e.x0 + (sy - e.y0) * slope); adx.push_back(slope / sub); aEnd.push_back(e.y1); aDir.push_back(e.dir);
            }
            if (ax.empty()) continue;
            int lo = cells, hi = 0;
            for (size_t i = 0; i < ax.size(); ++i) {
                const int q = std::min(cells, std::max(0, (int)std::ceil(ax[i] * sub - 0.5f)));
                delta[q] += aDir[i];
                lo = std::min(lo, q); hi = std::max(hi, q);
            }
            int wind = 0;
            for (int q = lo; q < std::max(lo, hi); ++q) {
                wind += delta[q]; delta[q] = 0;
                if (evenOdd ? (wind & 1) != 0 : wind != 0) {
                    const int x = q / sub;
                    rowBits[x] |= (uint16_t)(1u << (s * sub + q % sub));
                    rowLo = std::min(rowLo, x); rowHi = std::max(rowHi, x + 1);
                }
            }
            delta[hi] = 0;
        }
        if (rowLo >= rowHi) continue;
        row(y, rowBits.data(), rowLo, rowHi);
        for (int x = rowLo; x < rowHi; ++x) rowBits[x] = 0;
    }
}

/// Fills `rings` (pixels, y down, x y pairs) with `color` (premultiplied BGRA), even-odd or non-zero.
inline void fill(const std::vector<std::vector<Gdiplus::PointF>>& rings, bool evenOdd, uint32_t color, Raster& r) {
    std::vector<Edge> edges;
    for (const auto& ring : rings) {
        if (ring.size() < 3) continue;
        for (size_t i = 0; i < ring.size(); ++i) {
            const Gdiplus::PointF a = ring[i], b = ring[(i + 1) % ring.size()];
            if (a.Y == b.Y) continue;
            edges.push_back(a.Y < b.Y ? Edge{ a.X, a.Y, b.X, b.Y, 1 } : Edge{ b.X, b.Y, a.X, a.Y, -1 });
        }
    }
    scan(edges, evenOdd, r.w, r.h, [&](int y, const uint16_t* b, int lo, int hi) {
        for (int x = lo; x < hi; ++x) if (b[x]) lay((uint32_t)bits(b[x]), color, r.px[(size_t)y * r.w + x]);
    });
}

/// Triangles (pixels, in threes) as edges, all wound the same way, so non-zero counts every cover and nothing cancels.
inline std::vector<Edge> unionEdges(const std::vector<Gdiplus::PointF>& tris) {
    std::vector<Edge> edges;
    edges.reserve(tris.size());
    for (size_t i = 0; i + 2 < tris.size(); i += 3) {
        Gdiplus::PointF a = tris[i], b = tris[i + 1], c = tris[i + 2];
        if ((b.X - a.X) * (c.Y - a.Y) - (c.X - a.X) * (b.Y - a.Y) < 0) std::swap(b, c);
        const Gdiplus::PointF e[3][2] = { { a, b }, { b, c }, { c, a } };
        for (const auto& pq : e) {
            const Gdiplus::PointF p = pq[0], q = pq[1];
            if (p.Y == q.Y) continue;
            edges.push_back(p.Y < q.Y ? Edge{ p.X, p.Y, q.X, q.Y, 1 } : Edge{ q.X, q.Y, p.X, p.Y, -1 });
        }
    }
    return edges;
}

/// The union of triangles handed over in batches: each pixel's 16 samples as bits, so what two batches both cover
/// counts once; laid on once at the end.
struct UnionMask {
    int w, h;
    std::vector<uint16_t> b;
    UnionMask(int w_, int h_) : w(w_), h(h_), b((size_t)std::max(0, w_) * std::max(0, h_), 0) {}
    void add(const std::vector<Gdiplus::PointF>& tris) {
        scan(unionEdges(tris), false, w, h, [&](int y, const uint16_t* row, int lo, int hi) {
            for (int x = lo; x < hi; ++x) b[(size_t)y * w + x] |= row[x];
        });
    }
    void lay(uint32_t color, Raster& r) const {
        for (size_t i = 0; i < b.size(); ++i) if (b[i]) cpu::lay((uint32_t)bits(b[i]), color, r.px[i]);
    }
};

/// Premultiplied BGRA from a GDI+ color.
inline uint32_t premultiplied(Gdiplus::Color c) {
    const uint32_t a = c.GetA();
    auto ch = [&](uint32_t v) { return (v * a + 127) / 255; };
    return ch(c.GetB()) | ch(c.GetG()) << 8 | ch(c.GetR()) << 16 | a << 24;
}

/// Set by the bench (--three-ways) and the check for the frames they draw one way or the other (true: pictures,
/// false: vectors); unset, the app's own way.
inline std::optional<bool>& forced() { static std::optional<bool> f; return f; }

/// Whether GDI+ draws look paint from CPU pictures: yes, unless WHISKU_CPU_PICTURES=0 (paint as vectors every frame,
/// the old way, kept for comparisons).
inline bool enabled() {
    if (forced()) return *forced();
    static const bool on = [] {
        wchar_t v[8] = {};
        return !(GetEnvironmentVariableW(L"WHISKU_CPU_PICTURES", v, 8) && v[0] == L'0');
    }();
    return on;
}

}  // namespace cpu
}  // namespace look
