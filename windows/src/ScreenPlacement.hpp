#pragma once
// Where a cat's window goes, from plain rectangles (so it can be tested without real monitors).
// The same rule as ScreenPlacement in Sources/OverlayWindow.swift.

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace placement {

/// The canvas the cat's window shows (CatPhysics::CanvasWidth × CanvasHeight).
constexpr double CanvasWidth = 360.0, CanvasHeight = 320.0;
/// Where on the canvas the cat, its keyboard and its mouse are drawn (x 71–288, y 74–300 from the top), a few
/// points bigger. The rest of the window is empty (room for bubbles at the top, margins), so it doesn't count
/// as the cat being seen.
constexpr double BoxLeft = 64.0, BoxTop = 66.0, BoxRight = 296.0, BoxBottom = 306.0;
/// How much of the cat, across and down, must be on one monitor for the cat to count as on it.
constexpr int MinVisible = 40;

/// The cat's box in screen pixels, for a window at `origin` (top left) of w × h.
inline RECT body(POINT origin, int w, int h) {
    double sx = w / CanvasWidth, sy = h / CanvasHeight;
    return RECT{ origin.x + (LONG)std::lround(BoxLeft * sx), origin.y + (LONG)std::lround(BoxTop * sy),
                 origin.x + (LONG)std::lround(BoxRight * sx), origin.y + (LONG)std::lround(BoxBottom * sy) };
}

inline bool isOnScreen(POINT origin, int w, int h, const std::vector<RECT>& screens) {
    RECT cat = body(origin, w, h);
    int catW = cat.right - cat.left, catH = cat.bottom - cat.top;
    for (const RECT& s : screens) {
        int across = std::min(cat.right, s.right) - std::max(cat.left, s.left);
        int down = std::min(cat.bottom, s.bottom) - std::max(cat.top, s.top);
        if (across > 0 && down > 0 && across >= std::min(MinVisible, catW) && down >= std::min(MinVisible, catH)) return true;
    }
    return false;
}

/// The first candidate the cat would be seen at, else `fallback`. With no monitors at all (for a moment,
/// while they change), the cat stays at the first candidate.
inline POINT choose(const std::vector<std::optional<POINT>>& candidates, int w, int h,
                    const std::vector<RECT>& screens, POINT fallback, bool* usedFallback = nullptr) {
    if (usedFallback) *usedFallback = false;
    for (const auto& c : candidates) {
        if (c && (screens.empty() || isOnScreen(*c, w, h, screens))) return *c;
    }
    if (usedFallback) *usedFallback = true;
    return fallback;
}

/// Every monitor's rectangle, in the same coordinates as window rectangles.
inline std::vector<RECT> monitors() {
    std::vector<RECT> out;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR, HDC, LPRECT r, LPARAM p) -> BOOL {
        reinterpret_cast<std::vector<RECT>*>(p)->push_back(*r);
        return TRUE;
    }, reinterpret_cast<LPARAM>(&out));
    return out;
}

}  // namespace placement
