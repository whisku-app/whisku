#pragma once

// Fonts and text measurements for the cat window, made once and reused. GDI+ looks a font family up by name and lays
// text out again on every call; the drawing calls themselves are unchanged, so every pixel stays the same.
// GDI+ objects can't outlive GdiplusShutdown, so shut GDI+ down with textcache::shutdownGdiplus.

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <array>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

namespace textcache {

/// Off: fonts are made and text is measured afresh on every call, as before (the self-test's reference).
inline bool useCache = true;

/// How often the cache answered (the self-test checks that it did).
struct Hits { long long fonts = 0, sizes = 0; };
inline Hits hits;

namespace detail {

struct SizeKey {
    std::wstring text;
    const Gdiplus::Font* font;
    const Gdiplus::StringFormat* format;
    int hint, pageUnit;
    float pageScale, dpiX, dpiY;
    std::array<float, 6> transform;
    bool operator<(const SizeKey& o) const {
        return std::tie(text, font, format, hint, pageUnit, pageScale, dpiX, dpiY, transform)
             < std::tie(o.text, o.font, o.format, o.hint, o.pageUnit, o.pageScale, o.dpiX, o.dpiY, o.transform);
    }
};

struct Store {
    std::map<std::wstring, std::unique_ptr<Gdiplus::FontFamily>> families;
    std::map<std::tuple<std::wstring, float, int, bool>, std::unique_ptr<Gdiplus::Font>> fonts;
    std::map<bool, std::unique_ptr<Gdiplus::StringFormat>> formats;
    std::map<SizeKey, Gdiplus::RectF> sizes;
    // Made while the cache is off; kept until dropLoose() so the pointers handed out stay valid.
    std::vector<std::unique_ptr<Gdiplus::FontFamily>> looseFamilies;
    std::vector<std::unique_ptr<Gdiplus::Font>> looseFonts;
    std::vector<std::unique_ptr<Gdiplus::StringFormat>> looseFormats;
};

/// Never destroyed: at exit, GDI+ may already be shut down.
inline Store& store() { static Store* s = new Store(); return *s; }

}  // namespace detail

/// The font family `name`. With `orGeneric`, GDI+'s generic sans serif when that family isn't installed.
inline const Gdiplus::FontFamily* family(const std::wstring& name, bool orGeneric) {
    auto& s = detail::store();
    Gdiplus::FontFamily* f = nullptr;
    if (useCache) {
        auto& slot = s.families[name];
        if (!slot) slot = std::make_unique<Gdiplus::FontFamily>(name.c_str());
        f = slot.get();
    } else {
        s.looseFamilies.push_back(std::make_unique<Gdiplus::FontFamily>(name.c_str()));
        f = s.looseFamilies.back().get();
    }
    return orGeneric && !f->IsAvailable() ? Gdiplus::FontFamily::GenericSansSerif() : f;
}

/// A font of `familyName` (see `family`), sized in pixels.
inline const Gdiplus::Font* font(const std::wstring& familyName, float size, INT style, bool orGeneric) {
    auto& s = detail::store();
    if (!useCache) {
        s.looseFonts.push_back(std::make_unique<Gdiplus::Font>(family(familyName, orGeneric), size, style, Gdiplus::UnitPixel));
        return s.looseFonts.back().get();
    }
    auto& slot = s.fonts[{ familyName, size, (int)style, orGeneric }];
    if (slot) { ++hits.fonts; return slot.get(); }
    slot = std::make_unique<Gdiplus::Font>(family(familyName, orGeneric), size, style, Gdiplus::UnitPixel);
    return slot.get();
}

/// Text centered both ways in its box; with `noWrap`, a long text stays on one line.
inline const Gdiplus::StringFormat* centered(bool noWrap) {
    auto make = [noWrap] {
        auto f = std::make_unique<Gdiplus::StringFormat>();
        f->SetAlignment(Gdiplus::StringAlignmentCenter);
        f->SetLineAlignment(Gdiplus::StringAlignmentCenter);
        if (noWrap) f->SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
        return f;
    };
    auto& s = detail::store();
    if (!useCache) { s.looseFormats.push_back(make()); return s.looseFormats.back().get(); }
    auto& slot = s.formats[noWrap];
    if (!slot) slot = make();
    return slot.get();
}

/// What `g.MeasureString(text, -1, font, PointF(0, 0)[, format], &box)` gives, measured once for each text, font,
/// format, text hint, page unit and scale, resolution and transform.
/// `font` and `format` must come from textcache::font and textcache::centered: they are remembered by address, so a
/// font made elsewhere and freed could be mistaken for a later one at the same address.
template <class G> inline Gdiplus::RectF measure(G& g, const std::wstring& text, const Gdiplus::Font* font,
                              const Gdiplus::StringFormat* format = nullptr) {
    auto measureNow = [&] {
        Gdiplus::RectF box;
        if (format) g.MeasureString(text.c_str(), -1, font, Gdiplus::PointF(0.0f, 0.0f), format, &box);
        else g.MeasureString(text.c_str(), -1, font, Gdiplus::PointF(0.0f, 0.0f), &box);
        return box;
    };
    if (!useCache) return measureNow();
    detail::SizeKey key{ text, font, format, (int)g.GetTextRenderingHint(), (int)g.GetPageUnit(), g.GetPageScale(),
                         g.GetDpiX(), g.GetDpiY(), {} };
    Gdiplus::Matrix m;
    g.GetTransform(&m);
    m.GetElements(key.transform.data());
    auto& s = detail::store();
    auto it = s.sizes.find(key);
    if (it != s.sizes.end()) { ++hits.sizes; return it->second; }
    if (s.sizes.size() >= 4096) s.sizes.clear();
    Gdiplus::RectF box = measureNow();
    s.sizes.emplace(std::move(key), box);
    return box;
}

/// Frees what was made while the cache was off.
inline void dropLoose() {
    auto& s = detail::store();
    s.looseFonts.clear();
    s.looseFamilies.clear();
    s.looseFormats.clear();
}

/// Empties the cache (fonts before their families), then shuts GDI+ down.
/// Run just before GDI+ shuts down: for things kept for the whole run that hold GDI+ objects (the GPU canvas).
inline std::vector<void (*)()>& beforeShutdown() { static std::vector<void (*)()> list; return list; }

inline void shutdownGdiplus(ULONG_PTR token) {
    for (auto f : beforeShutdown()) f();
    beforeShutdown().clear();
    auto& s = detail::store();
    s.sizes.clear();
    s.fonts.clear();
    s.formats.clear();
    s.families.clear();
    dropLoose();
    Gdiplus::GdiplusShutdown(token);
}

}  // namespace textcache
