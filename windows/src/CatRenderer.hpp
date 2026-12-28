#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>
#include <cmath>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <cstring>
#include <functional>
#include <memory>
#include "CatPhysics.hpp"
#include "TextCache.hpp"
#include "LookPaint.hpp"
#include "GpuGraphics.hpp"
#include <type_traits>

enum class CatHitZone {
    None,
    Head,
    Body,
    Keyboard,  // drag-only: moving the cursor over the keyboard is not petting
    Tail       // touching it for 3 s makes the cat grumpy
};

class CatRenderer {
public:
    static constexpr float RadToDeg = 57.2957795f;
    /// Off for reference frames (`--keyboard-selftest`) and the benchmark's "before" frames: then the keyboard is drawn in
    /// full every frame.
    static inline bool useSavedKeyboard = true;
    /// How many frames were drawn from saved pictures, and how many of them with lit keys (for the self-test).
    static inline long long savedFrames = 0, litFrames = 0;

    static CatHitZone hitTest(Pt p, const CatPhysics& physics) {
        float cx = CatPhysics::SeatAnchor.x + physics.bodyShiftX.value;
        float breath = std::sin(physics.time * 2.1f) * 1.6f;
        Pt headCenter = { cx + physics.bodyTilt.value * 36.0f + physics.headYaw.value * 7.5f,
                          126.0f + physics.headOffsetY.value + physics.headPitch.value * 4.8f + breath * 1.1f };

        float hdx = (p.x - headCenter.x) / 48.0f;
        float hdy = (p.y - headCenter.y) / 42.0f;
        if (hdx * hdx + hdy * hdy <= 1.0f) return CatHitZone::Head;

        // The tail's visible part (not while it's tucked away).
        if (physics.tailTuck < 0.3f) {
            TailCurve c = tailCurve(physics);
            for (int i = 8; i <= 24; i++) {   // t from 0.33 to 1: the part that sticks out from behind the body
                Gdiplus::PointF q = bezierPoint(c, i / 24.0f);
                if (std::hypot(p.x - q.X, p.y - q.Y) <= 10.0f) return CatHitZone::Tail;
            }
        }

        // Checked before the torso: the lower torso overlaps the keyboard.
        if (p.x >= 58.0f && p.x <= 294.0f && p.y >= 232.0f && p.y <= 296.0f) return CatHitZone::Keyboard;

        float bdx = (p.x - cx) / 58.0f;
        float bdy = (p.y - 196.0f) / 56.0f;
        if (bdx * bdx + bdy * bdy <= 1.0f) return CatHitZone::Body;
        return CatHitZone::None;
    }

    /// `lookPaint`: the look the user's own cat wears (never passed for a friend's cat). The Shorthair and the Orange &
    /// white are looks too (look::Paint::builtin).
    template <class G> static void draw(G& g, const CatPhysics& physics, const CatSettings& settings, const look::Paint* lookPaint = nullptr) {
        using namespace Gdiplus;
        const look::Paint* paint = lookPaint ? lookPaint : look::Paint::builtin(settings.coatTheme);
        drawingLook = paint;
        drawingEyes.reset();
        struct Reset { ~Reset() { drawingLook = nullptr; drawingEyes.reset(); } } reset;
        // The user's look sets its own eye color: one of the six is drawn as that eye color, any other as it is.
        EyeColorTheme eyeTheme = settings.eyeTheme;
        if (lookPaint) if (auto eyes = lookPaint->color(look::ColorKey::Eyes)) {
            drawingEyes = *eyes;
            for (int t = 0; t < 6; ++t) {
                if (eyePrimary((EyeColorTheme)t).GetValue() == eyes->GetValue()) { eyeTheme = (EyeColorTheme)t; drawingEyes.reset(); break; }
            }
        }
        const CatCoatTheme coat = paint ? paint->coat : settings.coatTheme;
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHighQuality);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

        float breath = std::sin(physics.time * 2.1f) * 1.6f;
        float seatX = CatPhysics::SeatAnchor.x + physics.bodyShiftX.value;
        float seatY = CatPhysics::SeatAnchor.y;

        Pt headCenter = {
            seatX + physics.bodyTilt.value * 36.0f + physics.headYaw.value * 7.5f,
            126.0f + physics.headOffsetY.value + physics.headPitch.value * 4.8f + breath * 1.1f
        };

        // 1. Mini White Mouse (facing cat)
        drawMouse(g, physics, settings.keyboardTheme);

        // 2. Mini 65% Mechanical Keyboard (facing cat) + Backlit Glow
        drawKeyboard(g, physics, settings.keyboardTheme, eyeTheme, settings.showKeyLegends);

        // 3. Tail
        drawTail(g, seatX, seatY, physics, coat);

        // 4. 3D-Projected Ears (behind crown silhouette)
        drawEarsLayer(g, headCenter, physics, coat);
        // AirPods on the far side of a turned head show only where they stick out past the silhouette.
        CatPhysics::EarbudPose earbudPose;
        bool hasEarbuds = physics.earbudPose(earbudPose);
        if (hasEarbuds) drawEarbuds(g, physics, earbudPose, true);

        // 5. Unified C1-Continuous Silhouette (+ 2.5D Siamese Mask)
        drawUnifiedSilhouette(g, seatX, seatY, headCenter, breath, physics, coat);

        // 6. Hind Foot (3rd simultaneous key easter egg!)
        if (physics.hindFootActive.value > 0.03f) {
            drawHindFoot(g, seatX, seatY, physics, coat);
        }

        // 6b. The ball of yarn beside the cat (under the batting paw)
        if (physics.yarn.active) drawYarnBall(g, { physics.yarn.x, CatPhysics::YarnY }, physics.yarn.spin);

        // 7. 2.5D Eyes & Whiskers
        drawHeadFeatures(g, headCenter, physics, eyeTheme, coat);

        // 8. Front Paws (Idle Sitting & Dynamic Reaching)
        drawFrontPaws(g, seatX, seatY, breath, physics, coat);

        // 8a. Grooming: the tongue, over the paw or the chest it licks
        if (physics.groomPose.tongue > 0.02f) {
            drawGroomTongue(g, physics.mouthCanvasPoint(), physics.groomTongueTip(),
                            -physics.groomPose.side * physics.groomPose.stroke * 1.2f);
        }

        // 8b. AirPods (in the ears, or held on top of the paws while putting them on / taking them off)
        if (hasEarbuds) drawEarbuds(g, physics, earbudPose, false);

        // 9. Floating Keycap Badges (keyboard + mouse clicks)
        if (!physics.floatingKeycaps.empty()) {
            drawFloatingKeycaps(g, physics);
        }

        // 10. Subtle Petting Sparkles & Sleep Z
        drawSparkles(g, physics, eyeTheme);
        if (physics.angerLevel > 0.02f) {   // grumpy: a red 💢 by the head
            drawAngerMark(g, { headCenter.x + 41.0f, headCenter.y - 39.0f },
                          15.0f * (1.0f + 0.08f * std::sin(physics.time * 9.0f)), physics.angerLevel);
        }
        if (physics.mosquito.active) drawMosquito(g, physics.mosquito, physics.time);   // a visit while you're away
    }

private:
    /// The look being drawn right now (set for the length of one `draw` call): the user's own, or the Shorthair's or
    /// Orange & white's built-in one.
    static inline const look::Paint* drawingLook = nullptr;
    /// A look's color for this part of the cat, if it sets one (only while drawing the user's own cat).
    static std::optional<Gdiplus::Color> lookColor(look::ColorKey k) { return drawingLook ? drawingLook->color(k) : std::nullopt; }
    /// The user's look's own eye color, while drawing, when it's none of the six eye colors (they keep their own glow).
    static inline std::optional<Gdiplus::Color> drawingEyes;
    static Gdiplus::Color eyeColor(EyeColorTheme t, BYTE a = 255) {
        return drawingEyes ? withAlpha(*drawingEyes, drawingEyes->GetA() * a / 255) : eyePrimary(t, a);
    }
    // A look's outline: a line round the head and body, the ears, the tail and the tucked hind paws (the legs have their
    // own lines), as wide as the Siamese's line round its body, which the outline replaces on a Siamese.
    static constexpr float edgeWidth = 1.5f;
    template <class G> static void strokeEdge(G& g, Gdiplus::Color c, const Gdiplus::GraphicsPath& path) {
        Gdiplus::Pen pen(c, edgeWidth);
        g.DrawPath(&pen, &path);
    }
    static Gdiplus::Color withAlpha(Gdiplus::Color c, int a) { return Gdiplus::Color((BYTE)std::clamp(a, 0, 255), c.GetR(), c.GetG(), c.GetB()); }

    static Gdiplus::Color catBlack(BYTE a = 255)      { return Gdiplus::Color(a, 22, 22, 24); }
    static Gdiplus::Color legLineGray(BYTE a = 255)   { return Gdiplus::Color(a, 154, 160, 166); }   // Classic black's leg lines
    static Gdiplus::Color whiskerWhite(BYTE a = 174)  { return Gdiplus::Color(a, 224, 230, 235); }
    // A look's fur color replaces the Siamese cream (and its latte shading), its outline color the outline.
    static Gdiplus::Color siameseCream(BYTE a = 255)  {
        if (auto f = lookColor(look::ColorKey::Fur)) return withAlpha(*f, f->GetA() * a / 255);
        return Gdiplus::Color(a, 241, 231, 213);
    }
    static Gdiplus::Color siameseLatte(BYTE a = 255)  {
        if (auto f = lookColor(look::ColorKey::Fur)) return withAlpha(blendColor(*f, Gdiplus::Color(255, 115, 87, 69), 0.2f), f->GetA() * a / 255);
        return Gdiplus::Color(a, 221, 203, 177);
    }
    static Gdiplus::Color siameseMocha(BYTE a = 255)  { return Gdiplus::Color(a, 115, 87, 69); }
    static Gdiplus::Color siamesePoint(BYTE a = 255)  { return Gdiplus::Color(a, 45, 33, 27); }
    static Gdiplus::Color siameseOutline(BYTE a = 224){
        if (auto o = lookColor(look::ColorKey::Outline)) return withAlpha(*o, o->GetA() * a / 224);
        return Gdiplus::Color(a, 66, 48, 40);
    }
    static Gdiplus::Color siameseWhisker(BYTE a = 174){ return Gdiplus::Color(a, 92, 69, 56); }

    static Gdiplus::Color rgb(unsigned int hex, BYTE a = 255) { return Gdiplus::Color(a, (hex >> 16) & 255, (hex >> 8) & 255, hex & 255); }
    /// The Shorthair and the Orange & white are drawn as looks on the black cat's shape (look::Paint::builtin), so only
    /// the black cat and the Siamese have colors of their own here.
    static Gdiplus::Color bodyColor(CatCoatTheme) {
        if (auto f = lookColor(look::ColorKey::Fur)) return *f;
        return catBlack();
    }
    static Gdiplus::Color limbColor(CatCoatTheme c) { return bodyColor(c); }
    static Gdiplus::Color pawColor(CatCoatTheme c) { return c == CatCoatTheme::Siamese ? siamesePoint() : bodyColor(c); }
    static Gdiplus::Color earTailColor(CatCoatTheme c) { return c == CatCoatTheme::Siamese ? siamesePoint() : limbColor(c); }
    /// The leg lines' color: with no alpha, its own, as on the Mac; an alpha given replaces it (the Mac's
    /// withAlphaComponent).
    static Gdiplus::Color creaseColor(CatCoatTheme, int a = -1) {
        if (auto o = lookColor(look::ColorKey::Outline)) return a < 0 ? *o : withAlpha(*o, a);
        if (a < 0) return legLineGray();
        return legLineGray((BYTE)a);
    }
    /// Whether the cat may be waving now (the break reminder, or an AI agent waiting). The paw's height says how far.
    static bool mayWave(const CatPhysics& physics) { return physics.wantsAttention; }
    /// The outline and toe lines on the front of a paw, as on the sitting paw.
    static Gdiplus::Color pawLineColor(CatCoatTheme c) { return c == CatCoatTheme::Siamese ? siameseOutline(158) : creaseColor(c); }
    /// The pad on the back of a paw: brown, or a look's (the Shorthair's and Orange & white's are pink).
    static Gdiplus::Color padColor(CatCoatTheme, BYTE a = 255) {
        if (auto p = lookColor(look::ColorKey::Pads)) return withAlpha(*p, p->GetA() * a / 255);
        return rgb(0x8F6352, a);
    }
    static Gdiplus::Color padEdgeColor(CatCoatTheme, BYTE a = 255) {
        if (auto p = lookColor(look::ColorKey::Pads)) return withAlpha(blendColor(*p, Gdiplus::Color(255, 0, 0, 0), 0.3f), (int)(a * 0.6f));
        return rgb(0x5E3E33, (BYTE)(a*0.6f));
    }
    // The chest turns a little with the head. When the head turns, the outline beside the neck moves with it (the head's
    // center 7.5 points all the way round, its cheeks 1.2 more), so the body's colors there move along by the same amount:
    // all of it at the cheeks, none at the hips, the way the cat looks. A look's belly paint does.
    static constexpr float chestTurnDistance = 8.7f;
    // How much of the cheeks' sideways move a body point at height y (body-local, at rest) makes: the cheek-to-hip curve's
    // first two points move with the head and its last two with the body, so at its parameter t it moves 1 - 3t^2 + 2t^3.
    static float chestTurn(float y) {
        constexpr float neckY[4] = {-95.0f, -76.0f, -48.0f, -14.0f};   // cheek, its two control points, hip (at rest)
        if (y <= neckY[0]) return 1.0f;
        if (y >= neckY[3]) return 0.0f;
        float lo = 0.0f, hi = 1.0f;
        for (int i = 0; i < 18; ++i) {
            float t = (lo + hi) / 2, u = 1 - t;
            float yt = u * u * u * neckY[0] + 3 * u * u * t * neckY[1] + 3 * u * t * t * neckY[2] + t * t * t * neckY[3];
            if (yt < y) lo = t; else hi = t;
        }
        float t = (lo + hi) / 2;
        return 1 - 3 * t * t + 2 * t * t * t;
    }
    static Gdiplus::Color eyePrimary(EyeColorTheme t, BYTE a = 255) {
        switch (t) {
            case EyeColorTheme::NeonChartreuse: return Gdiplus::Color(a, 201, 242, 64);
            case EyeColorTheme::SiameseBlue:    return Gdiplus::Color(a, 94, 199, 250);
            case EyeColorTheme::WarmAmber:      return Gdiplus::Color(a, 250, 194, 56);
            case EyeColorTheme::IceCyan:        return Gdiplus::Color(a, 115, 235, 245);
            case EyeColorTheme::ReferenceHazel: return Gdiplus::Color(a, 218, 178, 87);
            case EyeColorTheme::SoftAmber: return Gdiplus::Color(a, 217, 173, 85);
        }
        return Gdiplus::Color(a, 201, 242, 64);
    }

    static Gdiplus::Color blendColor(Gdiplus::Color a, Gdiplus::Color b, float t) {
        t = std::clamp(t, 0.0f, 1.0f);
        auto lerp = [t](BYTE x, BYTE y) -> BYTE { return (BYTE)std::clamp((int)(x + (y - x) * t + 0.5f), 0, 255); };
        return Gdiplus::Color(lerp(a.GetA(), b.GetA()), lerp(a.GetR(), b.GetR()), lerp(a.GetG(), b.GetG()), lerp(a.GetB(), b.GetB()));
    }

    static void addRoundedRect(Gdiplus::GraphicsPath& p, float x, float y, float w, float h, float r) {
        float d = std::min(r * 2.0f, std::min(w, h));
        if (d <= 0.5f) {
            p.AddRectangle(Gdiplus::RectF(x, y, w, h));
            return;
        }
        p.AddArc(x, y, d, d, 180.0f, 90.0f);
        p.AddArc(x + w - d, y, d, d, 270.0f, 90.0f);
        p.AddArc(x + w - d, y + h - d, d, d, 0.0f, 90.0f);
        p.AddArc(x, y + h - d, d, d, 90.0f, 90.0f);
        p.CloseFigure();
    }

    static void addQuadPoly(Gdiplus::GraphicsPath& p, Pt tl, Pt tr, Pt br, Pt bl) {
        Gdiplus::PointF pts[4] = { {tl.x, tl.y}, {tr.x, tr.y}, {br.x, br.y}, {bl.x, bl.y} };
        p.AddPolygon(pts, 4);
    }

    static void addQuadBezier(Gdiplus::GraphicsPath& p, Pt p0, Pt ctrl, Pt p2) {
        // Convert quadratic Bezier (p0, ctrl, p2) -> exact cubic Bezier for GDI+
        Gdiplus::PointF c1(p0.x + (2.0f / 3.0f) * (ctrl.x - p0.x), p0.y + (2.0f / 3.0f) * (ctrl.y - p0.y));
        Gdiplus::PointF c2(p2.x + (2.0f / 3.0f) * (ctrl.x - p2.x), p2.y + (2.0f / 3.0f) * (ctrl.y - p2.y));
        p.AddBezier(Gdiplus::PointF(p0.x, p0.y), c1, c2, Gdiplus::PointF(p2.x, p2.y));
    }

    static Pt projectHead3D(float x, float y, float z, float yawRad, float pitchRad) {
        float cy = std::cos(yawRad), sy = std::sin(yawRad);
        float x1 = x * cy + z * sy;
        float z1 = -x * sy + z * cy;
        float cp = std::cos(pitchRad), sp = std::sin(pitchRad);
        float y2 = y * cp + z1 * sp;
        return { x1, y2 };
    }

    static Pt quadPoint(Pt p0, Pt p1, Pt p2, float t) {
        float mt = 1.0f - t;
        return { mt * mt * p0.x + 2.0f * mt * t * p1.x + t * t * p2.x,
                 mt * mt * p0.y + 2.0f * mt * t * p1.y + t * t * p2.y };
    }

    static Pt quadTangent(Pt p0, Pt p1, Pt p2, float t) {
        float mt = 1.0f - t;
        return { 2.0f * mt * (p1.x - p0.x) + 2.0f * t * (p2.x - p1.x),
                 2.0f * mt * (p1.y - p0.y) + 2.0f * t * (p2.y - p1.y) };
    }

    // MARK: - Mini White Mouse (180° facing the cat)

    template <class G> static void drawMouse(G& g, const CatPhysics& physics, KeyboardTheme theme) {
        using namespace Gdiplus;
        Pt center = { CatPhysics::MouseBaseCenter.x + physics.mouseOffset.point().x,
                      CatPhysics::MouseBaseCenter.y + physics.mouseOffset.point().y };
        float pressShift = std::max(physics.mousePressLeft.value, physics.mousePressRight.value) * 1.6f;

        GraphicsState st = g.Save();
        g.TranslateTransform(center.x, center.y + pressShift);
        g.RotateTransform(0.22f * RadToDeg);

        SolidBrush shadowBrush(Color(60, 0, 0, 0));
        g.FillEllipse(&shadowBrush, -13.5f, -9.5f, 27.0f, 31.0f);

        Color bodyCol, borderCol, wheelCol;
        if (theme == KeyboardTheme::MidnightHacker) {
            bodyCol = Color(255, 51, 54, 61); borderCol = Color(255, 20, 20, 26); wheelCol = Color(255, 199, 242, 64);
        } else if (theme == KeyboardTheme::RetroCream) {
            bodyCol = Color(255, 227, 222, 209); borderCol = Color(255, 51, 48, 46); wheelCol = Color(255, 224, 107, 61);
        } else {
            bodyCol = Color(255, 244, 242, 236); borderCol = Color(255, 36, 36, 41); wheelCol = Color(255, 245, 176, 41);
        }

        SolidBrush bodyBrush(bodyCol);
        g.FillEllipse(&bodyBrush, -13.5f, -16.5f, 27.0f, 33.0f);

        if (physics.mousePressLeft.value > 0.05f || physics.mousePressRight.value > 0.05f) {
            GraphicsPath clipPath;
            clipPath.AddEllipse(-13.5f, -16.5f, 27.0f, 33.0f);
            GraphicsState cs = g.Save();
            g.SetClip(&clipPath);
            if (physics.mousePressLeft.value > 0.05f) {
                SolidBrush hb(Color((BYTE)(96 * physics.mousePressLeft.value), 201, 242, 64));
                g.FillRectangle(&hb, 0.0f, 0.0f, 14.0f, 17.0f);
            }
            if (physics.mousePressRight.value > 0.05f) {
                SolidBrush hb(Color((BYTE)(96 * physics.mousePressRight.value), 201, 242, 64));
                g.FillRectangle(&hb, -14.0f, 0.0f, 14.0f, 17.0f);
            }
            g.Restore(cs);
        }

        // Front button split seam pointing away from cat (bottom)
        Pen seamPen(Color(82, borderCol.GetR(), borderCol.GetG(), borderCol.GetB()), 1.05f);
        g.DrawLine(&seamPen, 0.0f, 16.0f, 0.0f, 1.5f);

        // Amber scroll wheel on front (bottom) half
        GraphicsPath wheelPath;
        addRoundedRect(wheelPath, -1.9f, 2.5f, 3.8f, 8.5f, 1.9f);
        SolidBrush wheelBrush(wheelCol);
        g.FillPath(&wheelBrush, &wheelPath);

        // Wheel grip stripes that roll as you scroll
        {
            GraphicsState ws = g.Save();
            g.SetClip(&wheelPath, CombineModeIntersect);
            Pen stripe(Color(97, borderCol.GetR(), borderCol.GetG(), borderCol.GetB()), 0.8f);
            const float spacing = 2.8f;
            float offset = std::fmod(physics.wheelPhase, spacing);
            if (offset < 0.0f) offset += spacing;
            for (float y = 2.5f - spacing + offset; y < 11.0f + spacing; y += spacing) g.DrawLine(&stripe, -1.9f, y, 1.9f, y);
            g.Restore(ws);
        }

        Pen borderPen(borderCol, 1.7f);
        g.DrawEllipse(&borderPen, -13.5f, -16.5f, 27.0f, 33.0f);
        g.Restore(st);
    }

    // MARK: - Mini 65% Mechanical Keyboard (180° facing the cat)

    static std::wstring keycapLegend(PhysicalKey k) {
        switch (k) {
            case PhysicalKey::Escape: return L"ESC";
            case PhysicalKey::Tab: return L"\u21E5";
            case PhysicalKey::CapsLock: return L"\u21EA";
            case PhysicalKey::LeftShift:
            case PhysicalKey::RightShift: return L"\u21E7";
            case PhysicalKey::LeftControl:
            case PhysicalKey::RightControl: return L"Ctrl";
            case PhysicalKey::LeftOption:
            case PhysicalKey::RightOption: return L"Alt";
            case PhysicalKey::LeftCommand:
            case PhysicalKey::RightCommand: return L"Win";
            case PhysicalKey::Backspace: return L"\u232B";
            case PhysicalKey::Enter: return L"\u21B5";
            case PhysicalKey::Space: return L"";
            default: return keyBadgeLabel(k);
        }
    }

    // MARK: - Keyboard
    //
    // The keyboard rarely changes, so a saved picture of it is pasted. With no key lit (most frames: awake and
    // asleep), that is all. While keys are lit, small areas around them are drawn as usual into a second picture
    // and pasted over the first, so the result is the same as drawing everything (`--keyboard-selftest` checks).
    // Pictures are plain pixel memory, not GDI+ objects, so they stay valid if GDI+ is restarted.

    /// Device pixels (whole pixels).
    struct PixelRect {
        int x = 0, y = 0, w = 0, h = 0;
        bool empty() const { return w <= 0 || h <= 0; }
        bool intersects(const PixelRect& o) const { return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h; }
        PixelRect united(const PixelRect& o) const {
            int x0 = std::min(x, o.x), y0 = std::min(y, o.y);
            return { x0, y0, std::max(x + w, o.x + o.w) - x0, std::max(y + h, o.y + o.h) - y0 };
        }
    };

    /// How the destination turns canvas points into pixels (a scale and an offset).
    struct PixelGrid {
        float sx = 1, sy = 1, dx = 0, dy = 0;
        bool operator==(const PixelGrid& o) const { return sx == o.sx && sy == o.sy && dx == o.dx && dy == o.dy; }
        /// The whole pixels a canvas rectangle touches, plus one (GDI+ smooths edges into the next pixel).
        PixelRect cover(float x0, float y0, float x1, float y1) const {
            int px0 = (int)std::floor(x0 * sx + dx) - 1, py0 = (int)std::floor(y0 * sy + dy) - 1;
            int px1 = (int)std::ceil(x1 * sx + dx) + 1, py1 = (int)std::ceil(y1 * sy + dy) + 1;
            return { px0, py0, px1 - px0, py1 - py0 };
        }
    };

    struct Picture {
        PixelRect rect;
        std::vector<BYTE> pixels;   // 32-bit premultiplied ARGB, top row first
    };

    struct SavedKeyboard {
        KeyboardTheme theme;
        bool showLegends;
        PixelGrid grid;
        Picture picture;
        Picture body;                      // the keyboard's body without its keys, the same size
        mutable std::vector<BYTE> lit;     // where lit keys are drawn over a copy of `body`, kept between frames
    };


    /// The newest first. Two cats (Cat Link) each use their own; a few more cover a style or size change.
    static std::vector<SavedKeyboard>& savedKeyboards() {
        static std::vector<SavedKeyboard> saved;
        return saved;
    }

    template <class G> static void drawKeyboard(G& g, const CatPhysics& physics, KeyboardTheme theme, EyeColorTheme eyeTheme, bool showLegends) {
        using namespace Gdiplus;
        const auto& keyGlow = physics.keyGlow;
        Matrix m;
        g.GetTransform(&m);
        REAL e[6];
        m.GetElements(e);
        // Only for an upright, unrotated drawing.
        if (!useSavedKeyboard || e[1] != 0.0f || e[2] != 0.0f || e[0] <= 0.0f || e[3] <= 0.0f) {
            drawKeyboardLive(g, keyGlow, theme, eyeTheme, showLegends);
            return;
        }
        const PixelGrid grid = { e[0], e[3], e[4], e[5] };
        const SavedKeyboard* saved = savedKeyboard(g, grid, theme, showLegends);
        if (!saved) { drawKeyboardLive(g, keyGlow, theme, eyeTheme, showLegends); return; }

        std::vector<PixelRect> areas;
        for (const auto& cap : KeyboardLayout::keycaps()) {
            auto it = keyGlow.find(cap.key);
            if (it != keyGlow.end()) areas.push_back(deviceArea(cap, it->second, grid));
        }
        areas = disjoint(areas);
        ++savedFrames;
        if (areas.empty()) {
            paste(g, saved->picture, nullptr, nullptr);
            // Glow for keys with no key on this small keyboard (fn, `, right Control).
            if (!keyGlow.empty()) drawKeyHalos(g, keyGlow, eyeTheme);
            return;
        }

        // The lit keys, drawn as usual on a picture exactly like the saved one (same pixels, same size): a clip,
        // or a picture's own border, changes how edges near it are smoothed. They are drawn over a fresh copy of
        // the keyboard's body (every pixel replaced, so nothing of the last frame is left), which gives the same
        // pixels as drawing the whole keyboard again. Keys that can't reach the areas are skipped.
        ++litFrames;
        Picture lit;
        lit.rect = saved->body.rect;
        lit.pixels.swap(saved->lit);
        lit.pixels.assign(saved->body.pixels.begin(), saved->body.pixels.end());
        drawOnto(g, grid, lit, [&](Graphics& pg) {
            drawKeyboardLive(pg, keyGlow, theme, eyeTheme, showLegends, &areas, &grid, false, false);
        });
        paste(g, saved->picture, nullptr, &areas);   // everywhere but the areas
        paste(g, lit, &areas, nullptr);              // only the areas
        lit.pixels.swap(saved->lit);                  // keep the memory for the next frame
        drawKeyHalos(g, keyGlow, eyeTheme);
    }

    /// The saved picture of the resting keyboard on `grid` (made first if needed); null if it can't be made.
    template <class G> static const SavedKeyboard* savedKeyboard(G& g, const PixelGrid& grid, KeyboardTheme theme, bool showLegends) {
        auto& saved = savedKeyboards();
        for (size_t i = 0; i < saved.size(); ++i) {
            if (saved[i].theme == theme && saved[i].showLegends == showLegends && saved[i].grid == grid) {
                if (i > 0) std::rotate(saved.begin(), saved.begin() + i, saved.begin() + i + 1);
                return &saved[0];
            }
        }
        // The keyboard, its case and shadow, with 2 points to spare.
        Pt tl = KeyboardLayout::screenQuadPoint(-0.016f, -0.04f), tr = KeyboardLayout::screenQuadPoint(1.016f, -0.04f);
        Pt bl = KeyboardLayout::screenQuadPoint(-0.016f, 1.04f), br = KeyboardLayout::screenQuadPoint(1.016f, 1.04f);
        float x0 = std::min({ tl.x, tr.x, bl.x, br.x }) - 2, x1 = std::max({ tl.x, tr.x, bl.x, br.x }) + 2;
        float y0 = std::min({ tl.y, tr.y, bl.y, br.y }) - 2, y1 = std::max({ tl.y, tr.y, bl.y, br.y }) + 4.5f + 3.0f + 4.0f;
        const PixelRect rect = grid.cover(x0, y0, x1, y1);
        Picture picture = makePicture(g, grid, rect, [&](Gdiplus::Graphics& pg) {
            drawKeyboardLive(pg, {}, theme, EyeColorTheme::NeonChartreuse, showLegends);
        });
        const std::vector<PixelRect> noArea;   // no key can reach it, so only the body is drawn
        Picture body = makePicture(g, grid, rect, [&](Gdiplus::Graphics& pg) {
            drawKeyboardLive(pg, {}, theme, EyeColorTheme::NeonChartreuse, false, &noArea, &grid, false);
        });
        if (picture.pixels.empty() || body.pixels.empty()) return nullptr;
        saved.insert(saved.begin(), SavedKeyboard{ theme, showLegends, grid, std::move(picture), std::move(body), {} });
        if (saved.size() > 4) saved.pop_back();
        return &saved[0];
    }

    /// Draws into a new picture covering `rect` (device pixels) with the destination's pixel grid and settings.
        template <class G, typename Draw> static Picture makePicture(G& g, const PixelGrid& grid, PixelRect rect, Draw draw) {
        Picture p;
        if (rect.empty() || (long long)rect.w * rect.h > 4096LL * 4096LL) return p;
        p.rect = rect;
        p.pixels.assign((size_t)rect.w * rect.h * 4, 0);
        drawOnto(g, grid, p, draw);
        return p;
    }

    /// Draws over a picture's pixels with the destination's pixel grid and settings.
        template <class G, typename Draw> static void drawOnto(G& g, const PixelGrid& grid, Picture& p, Draw draw) {
        using namespace Gdiplus;
        Bitmap bmp(p.rect.w, p.rect.h, p.rect.w * 4, PixelFormat32bppPARGB, p.pixels.data());
        Graphics pg(&bmp);
        pg.SetSmoothingMode(g.GetSmoothingMode());
        pg.SetPixelOffsetMode(g.GetPixelOffsetMode());
        pg.SetTextRenderingHint(g.GetTextRenderingHint());
        pg.SetCompositingQuality(g.GetCompositingQuality());
        pg.SetInterpolationMode(g.GetInterpolationMode());
        Matrix m(grid.sx, 0.0f, 0.0f, grid.sy, grid.dx - p.rect.x, grid.dy - p.rect.y);
        pg.SetTransform(&m);
        draw(pg);
        pg.Flush(FlushIntentionSync);
    }

    /// Pastes a picture pixel for pixel: only inside `only`, or everywhere but `except` (device pixels).
    template <class G> static void paste(G& g, const Picture& p, const std::vector<PixelRect>* only, const std::vector<PixelRect>* except) {
        using namespace Gdiplus;
        GraphicsState s = g.Save();
        g.ResetTransform();
        g.SetInterpolationMode(InterpolationModeNearestNeighbor);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        if (only) {
            Region r;
            r.MakeEmpty();
            for (const auto& a : *only) r.Union(Rect(a.x, a.y, a.w, a.h));
            g.SetClip(&r, CombineModeIntersect);
        } else if (except) {
            Region r(Rect(p.rect.x, p.rect.y, p.rect.w, p.rect.h));
            for (const auto& a : *except) r.Exclude(Rect(a.x, a.y, a.w, a.h));
            g.SetClip(&r, CombineModeIntersect);
        }
        Bitmap bmp(p.rect.w, p.rect.h, p.rect.w * 4, PixelFormat32bppPARGB, const_cast<BYTE*>(p.pixels.data()));
        g.DrawImage(&bmp, Rect(p.rect.x, p.rect.y, p.rect.w, p.rect.h), 0, 0, p.rect.w, p.rect.h, UnitPixel);
        g.Restore(s);
    }

    /// A key's corners, pressed down by `glow` (fully lit keys sink 1.9 points).
    static void keyQuad(const VisualKeycap& cap, float glow, Pt& kTL, Pt& kTR, Pt& kBR, Pt& kBL) {
        constexpr float padU = 0.0028f;
        constexpr float padV = 0.014f;
        // 180° rotated to face the cat
        float su0 = (1.0f - (cap.xUnits + cap.widthUnits)) + padU;
        float su1 = (1.0f - cap.xUnits) - padU;
        float sv0 = (1.0f - (cap.row + 1) / 5.0f) + padV;
        float sv1 = (1.0f - cap.row / 5.0f) - padV;
        float dy = glow * 1.9f;
        kTL = KeyboardLayout::screenQuadPoint(su0, sv0); kTL.y += dy;
        kTR = KeyboardLayout::screenQuadPoint(su1, sv0); kTR.y += dy;
        kBR = KeyboardLayout::screenQuadPoint(su1, sv1); kBR.y += dy;
        kBL = KeyboardLayout::screenQuadPoint(su0, sv1); kBL.y += dy;
    }

    /// The device pixels a key can touch, resting or pressed by `glow`: its corners, its border and smoothing.
    static PixelRect deviceArea(const VisualKeycap& cap, float glow, const PixelGrid& grid) {
        Pt q[8];
        keyQuad(cap, 0.0f, q[0], q[1], q[2], q[3]);
        keyQuad(cap, glow, q[4], q[5], q[6], q[7]);
        float x0 = q[0].x, x1 = q[0].x, y0 = q[0].y, y1 = q[0].y;
        for (const Pt& p : q) { x0 = std::min(x0, p.x); x1 = std::max(x1, p.x); y0 = std::min(y0, p.y); y1 = std::max(y1, p.y); }
        return grid.cover(x0 - 1.5f, y0 - 1.5f, x1 + 1.5f, y1 + 1.5f);
    }

    /// The same pixels as `rects`, as rectangles that don't overlap (overlapping ones are joined).
    static std::vector<PixelRect> disjoint(const std::vector<PixelRect>& rects) {
        std::vector<PixelRect> result;
        for (PixelRect r : rects) {
            for (size_t i = 0; i < result.size(); ) {
                if (result[i].intersects(r)) { r = r.united(result[i]); result.erase(result.begin() + i); i = 0; }
                else ++i;
            }
            result.push_back(r);
        }
        return result;
    }

    /// Draws the whole keyboard, with `keyGlow` lighting (and pressing down) keys. With `onlyNear`, keys that can't
    /// reach those areas (device pixels) are left out.
    template <class G> static void drawKeyboardLive(G& g, const std::unordered_map<PhysicalKey, float>& keyGlow, KeyboardTheme theme,
                                 EyeColorTheme eyeTheme, bool showLegends, const std::vector<PixelRect>* onlyNear = nullptr,
                                 const PixelGrid* grid = nullptr, bool halos = true, bool body = true) {
        using namespace Gdiplus;
        Pt tl = KeyboardLayout::screenQuadPoint(-0.012f, -0.04f);
        Pt tr = KeyboardLayout::screenQuadPoint(1.012f, -0.04f);
        Pt bl = KeyboardLayout::screenQuadPoint(-0.016f, 1.04f);
        Pt br = KeyboardLayout::screenQuadPoint(1.016f, 1.04f);
        constexpr float depth = 4.5f;

        // Shadow (with `body` false, the body is already there: see drawKeyboard)
        if (body) {
            GraphicsPath sp;
            addQuadPoly(sp, {tl.x, tl.y + depth + 2}, {tr.x, tr.y + depth + 2},
                            {br.x, br.y + depth + 3}, {bl.x, bl.y + depth + 3});
            SolidBrush sb(Color(56, 0, 0, 0));
            g.FillPath(&sb, &sp);
        }

        Color baseCol, deckCol, keyCol, borderCol, accentCol;
        if (theme == KeyboardTheme::MidnightHacker) {
            baseCol = Color(255, 15, 15, 20); deckCol = Color(255, 26, 28, 33);
            keyCol = Color(255, 54, 56, 64); borderCol = Color(242, 28, 28, 33); accentCol = Color(255, 196, 240, 64);
        } else if (theme == KeyboardTheme::RetroCream) {
            baseCol = Color(255, 64, 61, 56); deckCol = Color(255, 97, 92, 84);
            keyCol = Color(255, 230, 224, 209); borderCol = Color(216, 173, 166, 153); accentCol = Color(255, 224, 107, 61);
        } else {
            baseCol = Color(255, 26, 26, 31); deckCol = Color(255, 36, 36, 41);
            keyCol = Color(255, 247, 246, 240); borderCol = Color(190, 199, 196, 189); accentCol = Color(255, 247, 179, 41);
        }

        if (body) {
            GraphicsPath lp;
            addQuadPoly(lp, {tl.x, tl.y + depth}, {tr.x, tr.y + depth}, {br.x, br.y + depth}, {bl.x, bl.y + depth});
            SolidBrush bb(baseCol);
            Pen bp(baseCol, 2.5f); bp.SetLineJoin(LineJoinRound);
            g.FillPath(&bb, &lp);
            g.DrawPath(&bp, &lp);
        }
        if (body) {
            GraphicsPath tp;
            addQuadPoly(tp, tl, tr, br, bl);
            SolidBrush db(deckCol);
            Pen dp(deckCol, 2.0f); dp.SetLineJoin(LineJoinRound);
            g.FillPath(&db, &tp);
            g.DrawPath(&dp, &tp);
        }

        constexpr float padU = 0.0028f;
        constexpr float padV = 0.014f;
        Pen keyBorderPen(borderCol, 0.65f);

        for (const auto& cap : KeyboardLayout::keycaps()) {
            float glow = 0.0f;
            auto it = keyGlow.find(cap.key);
            if (it != keyGlow.end()) glow = it->second;
            if (onlyNear && grid) {
                PixelRect area = deviceArea(cap, glow, *grid);
                bool reaches = false;
                for (const auto& a : *onlyNear) reaches = reaches || a.intersects(area);
                if (!reaches) continue;
            }

            // 180° rotated to face the cat
            float su0 = (1.0f - (cap.xUnits + cap.widthUnits)) + padU;
            float su1 = (1.0f - cap.xUnits) - padU;
            float sv0 = (1.0f - (cap.row + 1) / 5.0f) + padV;
            float sv1 = (1.0f - cap.row / 5.0f) - padV;

            float dy = glow * 1.9f;
            Pt kTL = KeyboardLayout::screenQuadPoint(su0, sv0); kTL.y += dy;
            Pt kTR = KeyboardLayout::screenQuadPoint(su1, sv0); kTR.y += dy;
            Pt kBR = KeyboardLayout::screenQuadPoint(su1, sv1); kBR.y += dy;
            Pt kBL = KeyboardLayout::screenQuadPoint(su0, sv1); kBL.y += dy;

            GraphicsPath kp;
            addQuadPoly(kp, kTL, kTR, kBR, kBL);
            Color fill = cap.isAmberAccent ? accentCol : keyCol;
            if (glow > 0.02f) fill = blendColor(fill, eyeColor(eyeTheme, 215), glow * 0.55f);

            SolidBrush kb(fill);
            g.FillPath(&kb, &kp);
            g.DrawPath(&keyBorderPen, &kp);

            if (showLegends) {
                bool isSpace = (cap.key == PhysicalKey::Space);
                std::wstring legend = isSpace ? std::wstring(L"space") : keycapLegend(cap.key);
                if (!legend.empty()) {
                    float cx = (kTL.x + kTR.x + kBR.x + kBL.x) * 0.25f;
                    float cy = (kTL.y + kTR.y + kBR.y + kBL.y) * 0.25f;
                    if (isSpace) {
                        // The spacebar sits right under the cat: its legs hide the middle, and an
                        // unlabeled visible end looked like an odd blank patch beside the cat.
                        // Label the end that stays visible instead.
                        Pt sp = KeyboardLayout::screenQuadPoint(su0 + (su1 - su0) * 0.82f, (sv0 + sv1) * 0.5f);
                        cx = sp.x;
                        cy = sp.y + dy;
                    }
                    Color txtCol = (cap.isAmberAccent || theme != KeyboardTheme::MidnightHacker)
                        ? Color(198, 36, 36, 41)
                        : Color(210, 224, 230, 235);
                    SolidBrush tb(txtCol);
                    const Font* kf = textcache::font(L"Segoe UI", legend.size() <= 1 ? 5.2f : 3.9f, FontStyleBold, false);
                    GraphicsState ks = g.Save();
                    g.TranslateTransform(cx, cy);
                    // The keyboard is laid out 180° to face the cat, so the legends must be too
                    // (upside-down to the viewer, upright from the cat's seat). +3° follows the deck slope.
                    g.RotateTransform(180.0f + 3.0f);
                    g.DrawString(legend.c_str(), -1, kf, RectF(-14.0f, -7.0f, 28.0f, 14.0f), textcache::centered(false), &tb);
                    g.Restore(ks);
                }
            }
        }

        if (halos) drawKeyHalos(g, keyGlow, eyeTheme);
    }


    /// Radiant backlit glow halos over pressed keys.
    template <class G> static void drawKeyHalos(G& g, const std::unordered_map<PhysicalKey, float>& keyGlow, EyeColorTheme eyeTheme) {
        using namespace Gdiplus;
        Color glowCol = eyeColor(eyeTheme, 215);
        for (const auto& kv : keyGlow) {
            if (kv.second <= 0.05f) continue;
            Pt c = KeyboardLayout::canvasPointForKey(kv.first);
            float r = 17.0f + kv.second * 6.0f;
            GraphicsPath gp;
            gp.AddEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);
            PathGradientBrush pgb(&gp);
            pgb.SetCenterColor(Color((BYTE)(92 * kv.second), glowCol.GetR(), glowCol.GetG(), glowCol.GetB()));
            Color surr[1] = { Color(0, glowCol.GetR(), glowCol.GetG(), glowCol.GetB()) };
            INT cnt = 1;
            pgb.SetSurroundColors(surr, &cnt);
            g.FillPath(&pgb, &gp);
        }
    }

    // MARK: - Tail

public:
    struct TailCurve { Gdiplus::PointF root, c1, c2, tip; };

    /// The tail's curve: a low sweep out to the right, then a playful upward curl at the tip.
    static TailCurve tailCurve(const CatPhysics& physics) {
        using namespace Gdiplus;
        float seatX = CatPhysics::SeatAnchor.x + physics.bodyShiftX.value;
        float seatY = CatPhysics::SeatAnchor.y;
        float p = physics.tailPhase;
        float hunt = std::clamp(physics.huntIntensity.value, 0.0f, 1.0f);
        float wag1 = std::sin(p) * (8.0f + hunt * 5.5f);
        float wag2 = std::cos(p * 1.3f) * (6.0f + hunt * 4.5f);
        // Its tail touched: lashing. The movement starts at the base and runs out to the tip (each part a
        // little later and wider), so the tail bends a little instead of swinging stiffly. The same motion for
        // both warnings: about half as hard at first, faster and wider for the last warning.
        float lash = physics.tailLash;
        float lash1 = std::sin(p) * lash * 3.0f;
        float lash2 = std::sin(p - 0.6f) * lash * 7.0f, lash2x = std::cos(p - 0.6f) * lash * 2.5f;
        float lash3 = std::sin(p - 1.2f) * lash * 10.0f, lash3x = std::cos(p - 1.2f) * lash * 4.0f;
        float huntDrop = hunt * 14.0f;   // the tail drops lower and swishes tautly when hunting
        float lift = physics.playLevel * 18.0f;   // playing with the yarn: the tail goes up, out of the paw's way
        return { PointF(seatX + 34.0f, seatY - 6.0f),
                 PointF(seatX + 64.0f, seatY + 2.0f + wag1 * 0.35f + huntDrop * 0.4f - lift + lash1),
                 PointF(seatX + 66.0f + wag2 * 0.4f + lash2x, seatY - 26.0f + wag1 * 0.7f + huntDrop - lift + lash2),
                 PointF(seatX + 91.0f + wag2 * 0.5f + lash3x, seatY - 30.0f + wag1 * 0.85f + huntDrop - lift * 0.8f + lash3) };
    }

    static Gdiplus::PointF bezierPoint(const TailCurve& c, float t) {
        float u = 1.0f - t;
        return Gdiplus::PointF(u*u*u*c.root.X + 3*u*u*t*c.c1.X + 3*u*t*t*c.c2.X + t*t*t*c.tip.X,
                               u*u*u*c.root.Y + 3*u*u*t*c.c1.Y + 3*u*t*t*c.c2.Y + t*t*t*c.tip.Y);
    }

    /// The part of a curve from its start to `t` (de Casteljau), for the tail tucking away.
    static TailCurve bezierPrefix(const TailCurve& c, float t) {
        auto lerp = [t](Gdiplus::PointF a, Gdiplus::PointF b) { return Gdiplus::PointF(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t); };
        Gdiplus::PointF p01 = lerp(c.root, c.c1), p12 = lerp(c.c1, c.c2), p23 = lerp(c.c2, c.tip);
        Gdiplus::PointF p012 = lerp(p01, p12), p123 = lerp(p12, p23);
        return { c.root, p01, p012, lerp(p012, p123) };
    }

    /// A ball of rose yarn: wound strands that turn as it rolls, a loose end on the desk, a soft shadow.
    template <class G> static void drawYarnBall(G& g, Pt c, float spin) {
        using namespace Gdiplus;
        float r = CatPhysics::YarnRadius;
        SolidBrush shadow(Color(33, 0, 0, 0));
        g.FillEllipse(&shadow, c.x - r * 0.95f, c.y + r - 2.2f, r * 1.9f, 4.4f);
        Pen strand(rgb(0xD9506C), 1.6f);   // the loose end trailing on the desk
        strand.SetStartCap(LineCapRound); strand.SetEndCap(LineCapRound);
        g.DrawBezier(&strand, PointF(c.x + r * 0.55f, c.y + r * 0.8f), PointF(c.x + r * 1.0f, c.y + r * 1.35f),
                     PointF(c.x + r * 1.7f, c.y + r * 1.15f), PointF(c.x + r * 2.1f, c.y + r * 0.7f));
        SolidBrush fill(rgb(0xEE6F86));
        g.FillEllipse(&fill, c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        GraphicsState st = g.Save();
        GraphicsPath clip;
        clip.AddEllipse(c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        g.SetClip(&clip, CombineModeIntersect);
        Pen wound(rgb(0xC2415E), 1.25f);
        const float angles[2] = { spin, spin + 1.25f };
        const int counts[2] = { 4, 3 };
        for (int k = 0; k < 2; ++k) {
            GraphicsState inner = g.Save();
            g.TranslateTransform(c.x, c.y);
            g.RotateTransform(angles[k] * RadToDeg);
            for (int i = 0; i < counts[k]; ++i) {   // wound strands: arcs across the ball
                float off = (i - (counts[k] - 1) / 2.0f) * r * 0.48f;
                GraphicsPath arc;
                addQuadBezier(arc, { -r * 1.1f, off }, { 0.0f, off - r * 0.55f }, { r * 1.1f, off });
                g.DrawPath(&wound, &arc);
            }
            g.Restore(inner);
        }
        g.Restore(st);
        Pen outline(rgb(0xB23A55), 1.2f);
        g.DrawEllipse(&outline, c.x - r, c.y - r, r * 2.0f, r * 2.0f);
        Pen shine(Color(115, 255, 255, 255), 1.6f);   // a soft highlight
        float hr = r * 0.68f;
        g.DrawArc(&shine, c.x - hr, c.y - hr, hr * 2.0f, hr * 2.0f, 194.4f, 61.2f);
    }

    /// The open mouth of a yawn: a rounded dark-rose opening with a pink tongue and two little fangs.
    template <class G> static void drawYawnMouth(G& g, float yawRad, float pitchRad, float open) {
        using namespace Gdiplus;
        Pt top = projectHead3D(0.0f, 13.0f, 29.0f, yawRad, pitchRad);
        float w = (8.0f + 9.0f * open) * std::max(0.7f, std::cos(yawRad));
        float h = (2.0f + 19.0f * open) * std::max(0.75f, std::cos(pitchRad));
        RectF mouth(top.x - w / 2.0f, top.y, w, h);
        SolidBrush dark(rgb(0x7A2436));
        g.FillEllipse(&dark, mouth);
        GraphicsState st = g.Save();
        GraphicsPath clip;
        clip.AddEllipse(mouth);
        g.SetClip(&clip, CombineModeIntersect);
        SolidBrush tongue(rgb(0xF08FA4));
        g.FillEllipse(&tongue, mouth.X + w / 2.0f - w * 0.36f, mouth.Y + h - h * 0.42f, w * 0.72f, h * 0.6f);
        if (open > 0.4f) {   // fangs
            SolidBrush white(Color(255, 255, 255, 255));
            for (float side : { -1.0f, 1.0f }) {
                float fx = mouth.X + w / 2.0f + side * w * 0.27f;
                PointF fang[3] = { PointF(fx - 1.6f, mouth.Y), PointF(fx + 1.6f, mouth.Y), PointF(fx, mouth.Y + 3.6f * open) };
                g.FillPolygon(&white, fang, 3);
            }
        }
        g.Restore(st);
    }

    /// A small pink tongue from the mouth to the fur it licks: a rounded tip with a crease down the middle. `bend` (canvas
    /// points) bows it as it drags along the fur.
    template <class G> static void drawGroomTongue(G& g, Pt mouth, Pt tip, float bend) {
        using namespace Gdiplus;
        const float dx = tip.x - mouth.x, dy = tip.y - mouth.y, length = std::hypot(dx, dy) + 2.0f;
        const float half = std::min(3.9f, 1.6f + length * 0.35f), bow = bend * std::min(1.0f, length / 10.0f);
        GraphicsState st = g.Save();
        g.TranslateTransform(mouth.x, mouth.y);
        g.RotateTransform(std::atan2(dy, dx) * RadToDeg - 90.0f);
        GraphicsPath path;   // narrow at the lips, widest near the tip
        path.AddBezier(PointF(-half * 0.55f, 0.0f), PointF(-half * 1.25f + bow, length * 0.45f), PointF(-half * 1.1f, length), PointF(0.0f, length));
        path.AddBezier(PointF(0.0f, length), PointF(half * 1.1f, length), PointF(half * 1.25f + bow, length * 0.45f), PointF(half * 0.55f, 0.0f));
        addQuadBezier(path, { half * 0.55f, 0.0f }, { 0.0f, -1.4f }, { -half * 0.55f, 0.0f });
        path.CloseFigure();
        SolidBrush pink(rgb(0xF08FA4));
        g.FillPath(&pink, &path);
        GraphicsPath crease;
        addQuadBezier(crease, { 0.0f, 0.8f }, { bow * 0.3f, length * 0.35f }, { bow * 0.6f, length * 0.6f });
        Pen pen(rgb(0xD4677F), 0.9f);
        pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
        g.DrawPath(&pen, &crease);
        g.Restore(st);
    }

    /// The 💢 anger mark, drawn as four small red curved strokes (no emoji font needed).
    template <class G> static void drawAngerMark(G& g, Pt center, float size, float alpha) {
        using namespace Gdiplus;
        Pen pen(Color((BYTE)std::clamp(alpha * 255.0f, 0.0f, 255.0f), 227, 43, 41), size * 0.17f);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        float a = size * 0.16f, b = size * 0.62f;
        const float signs[4][2] = { { 1, 1 }, { -1, 1 }, { 1, -1 }, { -1, -1 } };
        for (const auto& sg : signs) {
            float sx = sg[0], sy = sg[1];
            GraphicsPath stroke;
            addQuadBezier(stroke, { center.x + sx * a, center.y + sy * b },
                          { center.x + sx * a * 1.2f, center.y + sy * a * 1.2f },
                          { center.x + sx * b, center.y + sy * a });
            g.DrawPath(&pen, &stroke);
        }
    }

private:
    template <class G> static void drawTail(G& g, float seatX, float seatY, const CatPhysics& physics, CatCoatTheme coat) {
        using namespace Gdiplus;
        (void)seatX; (void)seatY;
        // Grumpy: the tail slides back behind the body (out of sight at tuck 1).
        float shown = 1.0f - physics.tailTuck * 0.97f;
        if (shown <= 0.05f) return;
        TailCurve full = tailCurve(physics);
        TailCurve c = shown < 1.0f ? bezierPrefix(full, shown) : full;
        PointF root = c.root, c1 = c.c1, c2 = c.c2, tip = c.tip;

        // A look's outline: under the tail, a little wider (cheaper), unless the tail is see-through and would show it;
        // then round its edge, after it. Either way the body, drawn later, covers its root.
        const auto edge = lookColor(look::ColorKey::BodyOutline);
        const bool edgeUnder = earTailColor(coat).GetA() == 255;
        if (edge && edgeUnder) {
            Pen edgePen(*edge, 11.0f + 2 * edgeWidth);
            edgePen.SetStartCap(LineCapRound); edgePen.SetEndCap(LineCapRound); edgePen.SetLineJoin(LineJoinRound);
            g.DrawBezier(&edgePen, root, c1, c2, tip);
        }
        Pen tailPen(earTailColor(coat), 11.0f);
        tailPen.SetStartCap(LineCapRound);
        tailPen.SetEndCap(LineCapRound);
        tailPen.SetLineJoin(LineJoinRound);
        g.DrawBezier(&tailPen, root, c1, c2, tip);
        // A look's tail paint sits on the whole tail, so it slides out of sight as the tail tucks away.
        if (drawingLook && drawingLook->has(look::Part::Tail)) {
            GraphicsState state = g.Save();
            if (drawingLook->needsClip(look::Part::Tail) || shown < 1.0f) {
                GraphicsPath outline; outline.AddBezier(root, c1, c2, tip); outline.Widen(&tailPen);
                g.SetClip(&outline, CombineModeIntersect);
            }
            std::vector<PointF> upper, lower;
            for (int i = 0; i <= 16; ++i) {
                float t = i / 16.0f, u = 1 - t;
                PointF p = bezierPoint(full, t);
                float dx = 3*u*u*(full.c1.X-full.root.X) + 6*u*t*(full.c2.X-full.c1.X) + 3*t*t*(full.tip.X-full.c2.X);
                float dy = 3*u*u*(full.c1.Y-full.root.Y) + 6*u*t*(full.c2.Y-full.c1.Y) + 3*t*t*(full.tip.Y-full.c2.Y);
                float len = std::max(0.001f, std::hypot(dx, dy)), nx = -dy / len * 5.5f, ny = dx / len * 5.5f;
                upper.push_back(PointF(p.X - nx, p.Y - ny));
                lower.push_back(PointF(p.X + nx, p.Y + ny));
            }
            drawingLook->drawBending(g, look::Part::Tail, look::LimbGrid(upper, lower, 5.5f));
            g.Restore(state);
        }
        if (edge && !edgeUnder) {
            GraphicsPath outline; outline.AddBezier(root, c1, c2, tip); outline.Widen(&tailPen);
            strokeEdge(g, *edge, outline);
        }
    }

    // MARK: - 3D-Projected Ears

    template <class G> static void drawEarsLayer(G& g, Pt center, const CatPhysics& physics, CatCoatTheme coat) {
        using namespace Gdiplus;
        GraphicsState st = g.Save();
        g.TranslateTransform(center.x, center.y);
        g.RotateTransform(physics.headTilt.value * RadToDeg);

        float yawRad = physics.headYaw.value * 0.50f;
        float pitchRad = physics.headPitch.value * 0.36f;
        float fold = physics.earFold.value;
        float twitch = physics.earTwitch.value * 0.045f;

        for (bool isLeft : { true, false }) {
            const float press = physics.groomEarPress(isLeft);   // the paw washing over this ear
            const float flat = std::clamp(std::max(physics.angerLevel, press * 0.4f), 0.0f, 1.0f);   // grumpy airplane ears
            drawEar3D(g, isLeft, yawRad, pitchRad, fold + press * 0.8f, isLeft ? twitch : -twitch, flat, coat);
        }
        g.Restore(st);
    }

    template <class G> static void drawEar3D(G& g, bool isLeft, float yawRad, float pitchRad, float fold, float twitch, float flat, CatCoatTheme coat) {
        using namespace Gdiplus;
        float sign = isLeft ? -1.0f : 1.0f;
        CatPhysics::EarCorners e = CatPhysics::earCorners(isLeft, fold, twitch, flat);   // shared with the AirPods
        Pt innerBase = projectHead3D(e.inner.x, e.inner.y, e.inner.z, yawRad, pitchRad);
        Pt outerBase = projectHead3D(e.outer.x, e.outer.y, e.outer.z, yawRad, pitchRad);
        Pt tip3D     = projectHead3D(e.tip.x, e.tip.y, e.tip.z, yawRad, pitchRad);

        Pt tipL = { tip3D.x - sign * 3.8f, tip3D.y + 2.8f };
        Pt tipR = { tip3D.x + sign * 3.8f, tip3D.y + 3.2f };

        GraphicsPath ear;
        addQuadBezier(ear, innerBase, { (innerBase.x + tipL.x) * 0.5f - sign * 1.5f, (innerBase.y + tipL.y) * 0.5f - 2.0f }, tipL);
        addQuadBezier(ear, tipL, { tip3D.x, tip3D.y - 2.2f }, tipR);
        addQuadBezier(ear, tipR, { (outerBase.x + tipR.x) * 0.5f + sign * 2.5f, (outerBase.y + tipR.y) * 0.5f - 2.0f }, outerBase);
        ear.CloseFigure();

        SolidBrush b(earTailColor(coat));
        g.FillPath(&b, &ear);
        const look::Part part = isLeft ? look::Part::LeftEar : look::Part::RightEar;
        if (drawingLook && drawingLook->has(part)) {
            GraphicsState st = g.Save();
            g.SetClip(&ear, CombineModeIntersect);
            PointF rest[3], now[3] = { PointF(innerBase.x, innerBase.y), PointF(outerBase.x, outerBase.y), PointF(tip3D.x, tip3D.y) };
            look::Paint::restEar(isLeft, rest);
            Matrix m;
            look::Paint::transform(rest, now, m);
            drawingLook->drawRigid(g, part, m);
            g.Restore(st);
        }
        if (auto edge = lookColor(look::ColorKey::BodyOutline)) strokeEdge(g, *edge, ear);   // the head, drawn next, covers its base
    }

    // MARK: - Unified C1-Continuous Cat Silhouette (+ Siamese 2.5D Face Mask)

    template <class G> static void drawUnifiedSilhouette(G& g, float seatX, float seatY, Pt headCenter, float breath, const CatPhysics& physics, CatCoatTheme coat) {
        using namespace Gdiplus;
        float yaw = physics.headYaw.value;
        float pitch = physics.headPitch.value;
        float hTilt = physics.headTilt.value;
        float bTilt = physics.bodyTilt.value;

        float cH = std::cos(hTilt), sH = std::sin(hTilt);
        auto H = [&](float lx, float ly) -> PointF {
            return PointF(headCenter.x + lx * cH - ly * sH, headCenter.y + lx * sH + ly * cH);
        };

        float cB = std::cos(bTilt), sB = std::sin(bTilt);
        float sy = physics.bodySquash.value;
        float sx = 1.0f + (1.0f - sy) * 0.55f;
        auto B = [&](float lx, float ly) -> PointF {
            float rx = lx * sx, ry = ly * sy;
            return PointF(seatX + rx * cB - ry * sB, seatY + rx * sB + ry * cB);
        };

        float cheekShift = yaw * 3.0f;
        float crownDrop = pitch * 2.0f;
        float leftCheekX = -42.5f + cheekShift * 0.4f;
        float rightCheekX = 42.5f + cheekShift * 0.4f;

        PointF crown  = H(cheekShift * 0.2f, -30.0f + crownDrop);
        PointF rCheek = H(rightCheekX, 5.0f);
        PointF rHip   = B(49.0f, -14.0f);
        PointF rBot   = B(24.0f, 12.0f);
        PointF lBot   = B(-24.0f, 12.0f);
        PointF lHip   = B(-49.0f, -14.0f);
        PointF lCheek = H(leftCheekX, 5.0f);

        GraphicsPath path;
        path.AddBezier(crown, H(26.0f + cheekShift * 0.3f, -30.0f + crownDrop), H(rightCheekX + 1.5f, -14.0f), rCheek);
        path.AddBezier(rCheek, H(rightCheekX - 2.5f, 24.0f), B(51.5f, -48.0f + breath * 0.5f), rHip);
        path.AddBezier(rHip, B(47.0f, 5.0f), B(36.0f, 12.0f), rBot);
        path.AddLine(rBot, lBot);
        path.AddBezier(lBot, B(-36.0f, 12.0f), B(-47.0f, 5.0f), lHip);
        path.AddBezier(lHip, B(-51.5f, -48.0f + breath * 0.5f), H(leftCheekX + 2.5f, 24.0f), lCheek);
        path.AddBezier(lCheek, H(leftCheekX - 1.5f, -14.0f), H(-26.0f + cheekShift * 0.3f, -30.0f + crownDrop), crown);
        path.CloseFigure();

        // A look's outline round the tucked paws, drawn first (twice as wide): the body and the paws, drawn over it, leave
        // only the part outside them. If either is see-through it would show, so then it goes round them after, outside the body.
        const auto pawEdge = lookColor(look::ColorKey::BodyOutline);
        const bool pawsUnder = pawColor(coat).GetA() == 255 && (coat == CatCoatTheme::Siamese ? siameseCream() : bodyColor(coat)).GetA() == 255;
        if (pawEdge && pawsUnder) {
            const Gdiplus::Color edge = *pawEdge;
            GraphicsState es = g.Save();
            g.TranslateTransform(seatX, seatY); g.RotateTransform(bTilt * RadToDeg); g.ScaleTransform(sx, sy);
            Pen pen(edge, 2 * edgeWidth);
            g.DrawEllipse(&pen, -35.0f, 3.0f, 17.0f, 11.0f);
            if (physics.hindFootActive.value < 0.35f) g.DrawEllipse(&pen, 18.0f, 3.0f, 17.0f, 11.0f);
            g.Restore(es);
        }
        // A look's head and belly paint goes inside the silhouette.
        const bool bodyLook = drawingLook && (drawingLook->has(look::Part::Head) || drawingLook->has(look::Part::Belly));
        if (coat != CatCoatTheme::Siamese) {
            SolidBrush b(bodyColor(coat));
            g.FillPath(&b, &path);
            if (bodyLook) {
                GraphicsState cs = g.Save(); g.SetClip(&path, CombineModeIntersect);
                drawLookBody(g, seatX, seatY, headCenter, physics);
                g.Restore(cs);
            }
        } else {
            GraphicsState cs = g.Save();
            g.SetClip(&path);

            LinearGradientBrush bodyGrad(
                PointF(seatX, headCenter.y - 54.0f),
                PointF(seatX, seatY + 38.0f),
                siameseCream(),
                siameseLatte()
            );
            bodyGrad.SetWrapMode(WrapModeTileFlipXY);
            Color bodyCols[4] = { siameseCream(), siameseCream(), siameseLatte(), siameseLatte() };
            REAL bodyPos[4] = { 0.0f, 0.22f, 0.80f, 1.0f };
            bodyGrad.SetInterpolationColors(bodyCols, bodyPos, 4);
            g.FillPath(&bodyGrad, &path);

            // 2.5D Rotating Seal-Point "挖煤" Face Mask!
            float yawRad = yaw * 0.50f;
            float pitchRad = pitch * 0.36f;
            Pt maskC = projectHead3D(0.0f, 2.5f, 27.0f, yawRad, pitchRad);
            float maskSX = std::max(0.76f, std::cos(yawRad * 0.7f)) * 1.18f;
            float maskSY = std::max(0.82f, std::cos(pitchRad * 0.7f)) * 0.88f;

            GraphicsState ms = g.Save();
            GraphicsPath face;   // the mask ends where the head ends
            look::Paint::headCover(face, PointF(headCenter.x, headCenter.y), yawRad, pitchRad, hTilt);
            g.SetClip(&face, CombineModeIntersect);
            g.TranslateTransform(headCenter.x, headCenter.y);
            g.RotateTransform(hTilt * RadToDeg);
            g.TranslateTransform(maskC.x, maskC.y);
            g.ScaleTransform(maskSX, maskSY);

            GraphicsPath maskEllipse;
            maskEllipse.AddEllipse(-31.0f, -31.0f, 62.0f, 62.0f);
            PathGradientBrush maskBrush(&maskEllipse);
            Color cols[4] = { Color(0, 115, 87, 69), Color(178, 115, 87, 69), siamesePoint(245), siamesePoint(255) };
            REAL pos[4] = { 0.0f, 0.26f, 0.56f, 1.0f };
            maskBrush.SetInterpolationColors(cols, pos, 4);
            g.FillPath(&maskBrush, &maskEllipse);

            g.Restore(ms);
            if (bodyLook) drawLookBody(g, seatX, seatY, headCenter, physics);
            g.Restore(cs);

        }
        // The line round the head and body: a look's outline, or the Siamese's own warm-cocoa line, so it pops on white
        // and dark wallpapers.
        if (auto edge = lookColor(look::ColorKey::BodyOutline)) strokeEdge(g, *edge, path);
        else if (coat == CatCoatTheme::Siamese) { Pen outPen(siameseOutline(), 1.5f); g.DrawPath(&outPen, &path); }

        // Tucked hind paws at bottom
        GraphicsState ps = g.Save();
        g.TranslateTransform(seatX, seatY);
        g.RotateTransform(bTilt * RadToDeg);
        g.ScaleTransform(sx, sy);

        const RectF pawL = look::Paint::tuckedPawLeft(), pawR = look::Paint::tuckedPawRight();
        const bool rightPawTucked = physics.hindFootActive.value < 0.35f;
        SolidBrush pawBrush(pawColor(coat));
        g.FillEllipse(&pawBrush, -35.0f, 3.0f, 17.0f, 11.0f);
        if (rightPawTucked) g.FillEllipse(&pawBrush, 18.0f, 3.0f, 17.0f, 11.0f);
        // A look's belly paint goes on over the toes too (this space is the belly's own).
        if (drawingLook && drawingLook->hasPawPaint()) {
            GraphicsPath toes;
            toes.AddEllipse(pawL);
            if (rightPawTucked) toes.AddEllipse(pawR);
            GraphicsState ts = g.Save();
            g.SetClip(&toes, CombineModeIntersect);
            drawingLook->drawPawPaint(g);
            g.Restore(ts);
        }

        Pen rimPen(coat == CatCoatTheme::Siamese ? siameseCream(140) : creaseColor(coat,148), 1.3f);
        rimPen.SetStartCap(LineCapRound); rimPen.SetEndCap(LineCapRound);
        g.DrawArc(&rimPen, -34.0f, 1.0f, 15.0f, 15.0f, 15.0f, 150.0f);
        if (physics.hindFootActive.value < 0.35f) {
            g.DrawArc(&rimPen, 19.0f, 1.0f, 15.0f, 15.0f, 15.0f, 150.0f);
        }
        // Two toe lines in each tucked paw's curve, placed like the front paws' (in the curve's color): one path, one
        // call (each GDI+ call has a fixed cost, and this is every cat, every frame).
        Pen toePen(coat == CatCoatTheme::Siamese ? siameseCream(140) : creaseColor(coat,148), 1.2f);
        toePen.SetStartCap(LineCapRound); toePen.SetEndCap(LineCapRound);
        GraphicsPath toeLines;
        for (float x : { -26.5f, 26.5f }) {
            if (x > 0 && physics.hindFootActive.value >= 0.35f) continue;
            for (float k : { -1.0f, 1.0f }) { toeLines.StartFigure(); toeLines.AddLine(x + k * 2.55f, 11.65f, x + k * 2.55f, 14.5f); }
        }
        g.DrawPath(&toePen, &toeLines);
        g.Restore(ps);
        if (pawEdge && !pawsUnder) {   // outside the body: clipped before the paws' transform (GDI+ moves a clip path by it)
            GraphicsState es = g.Save();
            g.SetClip(&path, CombineModeExclude);
            g.TranslateTransform(seatX, seatY); g.RotateTransform(bTilt * RadToDeg); g.ScaleTransform(sx, sy);
            for (float x : rightPawTucked ? std::vector<float>{-35.0f, 18.0f} : std::vector<float>{-35.0f}) {
                GraphicsPath paw; paw.AddEllipse(x, 3.0f, 17.0f, 11.0f);
                strokeEdge(g, *pawEdge, paw);
            }
            g.Restore(es);
        }
    }

    /// A look's belly and head paint (the caller has clipped to the silhouette). The belly moves with the body, and its
    /// chest turns a little with the head (chestTurn);
    /// the head paint lies on the head ball (look::HeadBall), which turns with the head like the eyes, and tilts with it.
    template <class G> static void drawLookBody(G& g, float seatX, float seatY, Pt head, const CatPhysics& physics) {
        using namespace Gdiplus;
        // Where head paint shows, built once this frame: belly paint goes round it, and a whole-head fill is cut to it.
        GraphicsPath ball;
        const bool hasBelly = drawingLook->has(look::Part::Belly);
        if (hasBelly) {
            float sy = physics.bodySquash.value, sx = 1.0f + (1.0f - sy) * 0.55f;
            float c = std::cos(physics.bodyTilt.value), s = std::sin(physics.bodyTilt.value);
            Matrix m(sx * c, sx * s, -sy * s, sy * c, seatX, seatY);
            // The head covers the body: belly paint goes round the head ball, not over it.
            look::Paint::headCover(ball, PointF(head.x, head.y), physics.headYaw.value * 0.50f, physics.headPitch.value * 0.36f,
                                  physics.headTilt.value);
            GraphicsState bs = g.Save();
            g.SetClip(&ball, CombineModeExclude);
            float shift = physics.headYaw.value * chestTurnDistance;
            if (shift == 0.0f) drawingLook->drawRigid(g, look::Part::Belly, m);
            else drawingLook->drawShifted(g, look::Part::Belly, m, shift, [](float y) { return chestTurn(y); });
            g.Restore(bs);
        }
        if (drawingLook->has(look::Part::Head)) {
            drawingLook->drawHead(g, PointF(head.x, head.y), physics.headYaw.value * 0.50f, physics.headPitch.value * 0.36f,
                                  physics.headTilt.value, hasBelly ? &ball : nullptr);
        }
    }

    /// Paint on a leg: clipped to the leg and its paw together.
    template <class G> static void clipToLimb(G& g, const Gdiplus::GraphicsPath& outline, const Gdiplus::RectF& paw) {
        Gdiplus::Region region(&outline);
        Gdiplus::GraphicsPath ellipse;
        ellipse.AddEllipse(paw);
        region.Union(&ellipse);
        g.SetClip(&region, Gdiplus::CombineModeIntersect);
    }

    /// Which parts a leg paints: its fur side, its pad side, and which edge (relative to the way it points) is inner.
    struct LimbLook { look::Part front, back; bool innerIsLeftEdge; };

    // MARK: - 3rd Key Hind Foot

    template <class G> static void drawHindFoot(G& g, float seatX, float seatY, const CatPhysics& physics, CatCoatTheme coat) {
        Pt hip = { seatX + 26.0f, seatY + 2.0f };
        Pt target = physics.hindFoot.point();
        Pt mid = { (hip.x + target.x) * 0.5f + 10.0f, (hip.y + target.y) * 0.5f - 8.0f };
        drawLimb(g, hip, mid, target, 15.0f, 12.0f, true, 0.85f * physics.hindFootActive.value, coat, 0.0f, 0.0f,
                 LimbLook{ look::Part::RightHindFront, look::Part::RightHindBack, true });
    }

    // MARK: - 2.5D Eyes & Whiskers

    template <class G> static void drawHeadFeatures(G& g, Pt center, const CatPhysics& physics, EyeColorTheme eyeTheme, CatCoatTheme coat) {
        using namespace Gdiplus;
        GraphicsState st = g.Save();
        g.TranslateTransform(center.x, center.y);
        g.RotateTransform(physics.headTilt.value * RadToDeg);

        float yawRad = physics.headYaw.value * 0.50f;
        float pitchRad = physics.headPitch.value * 0.36f;

        drawEye3D(g, true, yawRad, pitchRad, physics, eyeTheme, coat);
        drawEye3D(g, false, yawRad, pitchRad, physics, eyeTheme, coat);
        if (physics.yawnLevel > 0.02f) drawYawnMouth(g, yawRad, pitchRad, physics.yawnLevel);   // a big yawn after a nap
        // A look's nose and mouth (drawn only when the look gives them a color)
        if (lookColor(look::ColorKey::Nose) || lookColor(look::ColorKey::Mouth)) drawLookNoseAndMouth(g, yawRad, pitchRad, physics.yawnLevel > 0.15f, physics.angerLevel);
        drawWhiskers3D(g, yawRad, pitchRad, physics, coat);
        g.Restore(st);
    }

    /// A small nose on the face below the eyes, and an "ω" mouth under it (hidden while yawning; it fades out as the
    /// cat gets grumpy, `anger` 0-1). Head-local.
    template <class G> static void drawLookNoseAndMouth(G& g, float yawRad, float pitchRad, bool yawning, float anger) {
        using namespace Gdiplus;
        if (auto nose = lookColor(look::ColorKey::Nose)) {
            Pt n = projectHead3D(0.0f, 8.2f, 29.0f, yawRad, pitchRad);
            GraphicsPath path;
            addQuadBezier(path, { n.x - 2.6f, n.y - 1.2f }, { n.x, n.y - 1.8f }, { n.x + 2.6f, n.y - 1.2f });
            addQuadBezier(path, { n.x + 2.6f, n.y - 1.2f }, { n.x + 2.0f, n.y + 0.7f }, { n.x, n.y + 1.7f });
            addQuadBezier(path, { n.x, n.y + 1.7f }, { n.x - 2.0f, n.y + 0.7f }, { n.x - 2.6f, n.y - 1.2f });
            path.CloseFigure();
            SolidBrush b(*nose);
            g.FillPath(&b, &path);
        }
        const float shown = 1.0f - std::clamp(anger, 0.0f, 1.0f);
        if (auto mouth = lookColor(look::ColorKey::Mouth); mouth && !yawning && shown > 0.01f) {
            Pt l = projectHead3D(-4.4f, 12.4f, 28.4f, yawRad, pitchRad), m = projectHead3D(0.0f, 11.2f, 28.8f, yawRad, pitchRad);
            Pt r = projectHead3D(4.4f, 12.4f, 28.4f, yawRad, pitchRad);
            GraphicsPath path;
            addQuadBezier(path, l, { (l.x + m.x) * 0.5f, l.y + 1.7f }, m);
            addQuadBezier(path, m, { (m.x + r.x) * 0.5f, r.y + 1.7f }, r);
            Pen pen(withAlpha(*mouth, (int)(mouth->GetA() * shown + 0.5f)), 1.1f);
            pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound); pen.SetLineJoin(LineJoinRound);
            g.DrawPath(&pen, &path);
        }
    }

    /// Closed eyes' color: the eye color, unless it would blend into the face around the eye (a color difference, CIE76
    /// ΔE, under 25: the Orange & white with soft amber or pale gold-green eyes). Then it's the eye color at 40%
    /// brightness, or lightened on a dark face. Same as the Mac and the website.
    static Gdiplus::Color closedEyeColor(Gdiplus::Color eye, Gdiplus::Color around) {
        auto lab = [](Gdiplus::Color c) {
            auto lin = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
            const float r = lin(c.GetR() / 255.0f), gr = lin(c.GetG() / 255.0f), b = lin(c.GetB() / 255.0f);
            const float x = (0.4124f * r + 0.3576f * gr + 0.1805f * b) / 0.95047f, y = 0.2126f * r + 0.7152f * gr + 0.0722f * b;
            const float z = (0.0193f * r + 0.1192f * gr + 0.9505f * b) / 1.08883f;
            auto f = [](float t) { return t > 0.008856f ? std::cbrt(t) : 7.787f * t + 16.0f / 116.0f; };
            return std::array<float, 3>{ 116 * f(y) - 16, 500 * (f(x) - f(y)), 200 * (f(y) - f(z)) };
        };
        const auto p = lab(eye), q = lab(around);
        const float d = std::sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
        if (d >= 25) return eye;
        if (q[0] > 50)   // a light face (its L* over 50, about 18% of white's light): darker lines
            return Gdiplus::Color(eye.GetA(), (BYTE)std::lround(eye.GetR() * 0.4f), (BYTE)std::lround(eye.GetG() * 0.4f), (BYTE)std::lround(eye.GetB() * 0.4f));
        return blendColor(eye, Gdiplus::Color(eye.GetA(), 255, 255, 255), 0.6f);   // a dark face: lighter lines
    }

    template <class G> static void drawEye3D(G& g, bool isLeft, float yawRad, float pitchRad, const CatPhysics& physics, EyeColorTheme eyeTheme, CatCoatTheme coat) {
        using namespace Gdiplus;
        float sign = isLeft ? -1.0f : 1.0f;
        Color eyeCol = eyeColor(eyeTheme);
        // Closed eyes are lines in the eye color (the user, 12-20), dark where that color would blend into the face (12-25).
        const Color closedCol = drawingLook ? closedEyeColor(eyeCol, drawingLook->aroundEye(isLeft)) : eyeCol;
        Pt proj = projectHead3D(sign * 17.2f, -2.0f, 27.5f, yawRad, pitchRad);

        float eyeNormal = yawRad + sign * 0.34f;
        float foreX = std::clamp(std::cos(eyeNormal) / std::cos(0.34f), 0.64f, 1.06f);
        float foreY = std::clamp(std::cos(pitchRad * 0.85f), 0.78f, 1.03f);

        GraphicsState st = g.Save();
        g.TranslateTransform(proj.x, proj.y);
        g.ScaleTransform(foreX, foreY);

        // Mode 0: squeezed shut for a big yawn: > <
        if (physics.isYawning()) {
            float inward = -sign;   // toward the nose
            Pen p(closedCol, 2.6f);
            p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); p.SetLineJoin(LineJoinRound);
            PointF pts[3] = { PointF(-inward * 8.5f, -5.0f), PointF(inward * 6.5f, 0.5f), PointF(-inward * 8.5f, 5.5f) };
            g.DrawLines(&p, pts, 3);
            g.Restore(st);
            return;
        }

        // Mode 0b: closed while the paws cover them (a password field); the line peeks out beside the paw.
        if (physics.coverLevel > 0.55f) {
            GraphicsPath cp;
            addQuadBezier(cp, {-10.5f, 0.5f}, {0.0f, 3.0f}, {10.5f, 0.5f});
            Pen p(closedCol, 2.6f);
            p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
            g.DrawPath(&p, &cp);
            g.Restore(st);
            return;
        }

        // Mode 1: Happy closed glowing curved line eyes (petting head!)
        if (physics.isHappyClosedEyes()) {
            GraphicsPath hp;
            addQuadBezier(hp, {-11.5f, 1.0f}, {sign * 1.5f, 3.4f}, {11.5f, 1.0f});
            Pen p(closedCol, 2.6f);
            p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
            g.DrawPath(&p, &hp);
            g.Restore(st);
            return;
        }

        // Mode 2: Blissful half-squint glowing slits (petting body!)
        if (physics.isBlissfulSquint()) {
            GraphicsPath sp;
            addQuadBezier(sp, {-11.5f, -0.5f}, {0.0f, 0.6f}, {11.5f, -0.5f});
            addQuadBezier(sp, {11.5f, -0.5f}, {0.0f, 4.8f}, {-11.5f, -0.5f});
            sp.CloseFigure();
            SolidBrush sb(closedCol);
            g.FillPath(&sb, &sp);
            g.Restore(st);
            return;
        }

        float hunt = std::clamp(physics.huntIntensity.value, 0.0f, 1.0f);
        const float washing = physics.groomEyeClosure();   // grooming: closing to a short round arc (0…1)
        g.RotateTransform(sign * (0.06f * (1.0f - hunt * 0.6f) * (1.0f - washing)) * RadToDeg);
        if (washing > 0.97f) {
            drawGroomingArc(g, closedCol, 1.0f);
            g.Restore(st);
            return;
        }

        float rx = 12.0f + hunt * 1.1f;
        float ry = 10.8f + hunt * 1.8f;

        GraphicsPath eyeClip;
        eyeClip.AddEllipse(-rx, -ry, rx * 2.0f, ry * 2.0f);
        GraphicsState cs = g.Save();
        g.SetClip(&eyeClip, CombineModeIntersect);
        // Leave covered pixels untouched so the underlying face remains seamless.
        float closure = std::clamp(physics.effectiveEyeClosure(), 0.0f, 1.0f);
        if (closure >= 1.0f) {
            g.Restore(cs);
            g.Restore(st);
            return;
        }
        float anger = std::clamp(physics.angerLevel, 0.0f, 1.0f);
        if (anger > 0.02f) {
            // Grumpy: the lid slopes down toward the nose (inner corner low, outer corner high), not flat.
            float lidY = -ry + 2.0f * ry * closure;
            float inward = -sign;            // local x direction toward the nose
            float slope = 0.62f * anger;     // y per x: lower toward the nose
            auto lid = [&](float x) { return lidY + slope * x * inward; };
            PointF pts[4] = { PointF(-rx - 2.0f, lid(-rx - 2.0f)), PointF(rx + 2.0f, lid(rx + 2.0f)),
                              PointF(rx + 2.0f, ry + 2.0f), PointF(-rx - 2.0f, ry + 2.0f) };
            GraphicsPath opening;
            opening.AddPolygon(pts, 4);
            g.SetClip(&opening, CombineModeIntersect);
        } else if (closure > 0.0f) {
            RectF opening(-rx - 2.0f, -ry + 2.0f * ry * closure,
                          2.0f * rx + 4.0f, 2.0f * ry * (1.0f - closure));
            g.SetClip(opening, CombineModeIntersect);
        }

        if (washing > 0.0f) {   // the whole outline shrinks onto the arc, so it's never a jump from open to closed
            PointF outline[48];
            for (int i = 0; i < 48; ++i) {   // around the eye
                const float a = i * 3.14159265f / 24.0f, x = 9.0f * std::cos(a);
                const float ex = rx * std::cos(a), ey = ry * std::sin(a);
                outline[i] = PointF(ex + (x - ex) * washing, ey + (groomingArcY(x) - ey) * washing);
            }
            GraphicsPath opening;
            opening.AddPolygon(outline, 48);
            g.SetClip(&opening, CombineModeIntersect);
        }

        // As the lid closes (asleep) the sliver left turns to the closed eyes' color.
        const float shutT = std::clamp((closure - 0.75f) / 0.2f, 0.0f, 1.0f), shut = shutT * shutT * (3 - 2 * shutT);
        const bool closedDiffers = closedCol.GetValue() != eyeCol.GetValue();   // else every color stays as it was
        auto irisColor = [&](Color c) { return shut > 0 && closedDiffers ? blendColor(c, closedCol, shut) : c; };
        SolidBrush irisBrush(irisColor(eyeCol));
        g.FillRectangle(&irisBrush, -rx - 1.0f, -ry - 1.0f, rx * 2.0f + 2.0f, ry * 2.0f + 2.0f);

        // Pupil morphs smoothly from vertical slit -> HUGE round black boba pupil!
        Pt gaze = physics.eyeGaze.point();
        float px = gaze.x * (4.2f - hunt * 1.2f);
        float py = gaze.y * (3.6f - hunt * 1.0f);
        float pScale = physics.pupilScale.value;
        float normalW = 5.0f * pScale;
        float normalH = 13.5f * std::min(1.12f, pScale);
        float huntDiam = 18.8f;
        // Gone just before grooming eyes shut, so it never cuts their line in two.
        float pupilW = (normalW + (huntDiam - normalW) * hunt) * (1.0f - CatPhysics::smoothstep(0.45f, 0.78f, washing));
        float pupilH = normalH + (huntDiam - normalH) * hunt;

        // Reference iris colors, blended only in a narrow ring around the moving pupil.
        if (eyeTheme == EyeColorTheme::ReferenceHazel && !drawingEyes) {
            for (int i = 0; i <= 24; ++i) {
                float t = i / 24.0f, mix = t*t*(3-2*t), rim = (1-t)*2.2f;
                SolidBrush ring(irisColor(Color(255, (BYTE)std::lround(218-77*mix),
                    (BYTE)std::lround(178-33*mix), (BYTE)std::lround(87+41*mix))));
                g.FillEllipse(&ring, px-pupilW*0.5f-rim, py-pupilH*0.5f-rim,
                    pupilW+2*rim, pupilH+2*rim);
            }
        }
        SolidBrush pupilBrush(catBlack());
        g.FillEllipse(&pupilBrush, px - pupilW * 0.5f, py - pupilH * 0.5f, pupilW, pupilH);

        // Tiny crisp white sparkle glint as boba hunting pupils dilate!
        if (hunt > 0.25f) {
            BYTE ga = (BYTE)(std::min(1.0f, (hunt - 0.25f) / 0.55f) * 235.0f);
            float gr = 2.1f + hunt * 0.9f;
            SolidBrush gb(Color(ga, 255, 255, 255));
            g.FillEllipse(&gb, px - pupilW * 0.22f - gr * 0.5f, py - pupilH * 0.22f - gr * 0.5f, gr * 2.0f, gr * 2.0f);
        }

        g.Restore(cs);
        drawGroomingArc(g, closedCol, CatPhysics::smoothstep(0.75f, 0.97f, washing));
        g.Restore(st);
    }

    /// The closed eye of a grooming cat, eye-local: a round arc, 18 wide and 5 deep.
    static float groomingArcY(float x) { return 3.5f - 5.0f * (x / 9.0f) * (x / 9.0f); }
    /// `shown` 0…1: the line growing to its full width as the lids meet.
    template <class G> static void drawGroomingArc(G& g, Gdiplus::Color color, float shown) {
        using namespace Gdiplus;
        if (shown <= 0.01f) return;
        GraphicsPath arc;
        addQuadBezier(arc, { -9.0f, groomingArcY(-9.0f) }, { 0.0f, 8.5f }, { 9.0f, groomingArcY(9.0f) });
        Pen pen(color, 2.6f * shown);
        pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);
        g.DrawPath(&pen, &arc);
    }

    template <class G> static void drawWhiskers3D(G& g, float yawRad, float pitchRad, const CatPhysics& physics, CatCoatTheme coat) {
        using namespace Gdiplus;
        float wiggle = std::sin(physics.time * 4.5f) * (std::max(physics.petHeadIntensity, physics.petBodyIntensity) * 1.2f);
        Pen pen(lookColor(look::ColorKey::Whiskers).value_or(
            coat == CatCoatTheme::Siamese ? siameseWhisker() : whiskerWhite()), 1.05f);
        pen.SetStartCap(LineCapRound); pen.SetEndCap(LineCapRound);

        const float rows[3][3] = {
            { 10.5f, 36.5f, 8.8f + wiggle },
            { 14.2f, 37.8f, 14.2f + wiggle * 0.5f },
            { 18.0f, 35.5f, 19.6f - wiggle * 0.4f }
        };

        for (float sign : {-1.0f, 1.0f}) {
            for (int i = 0; i < 3; ++i) {
                Pt p0 = projectHead3D(sign * 24.0f, rows[i][0], 23.0f, yawRad, pitchRad);
                Pt p2 = projectHead3D(sign * rows[i][1], rows[i][2], 14.0f, yawRad, pitchRad);
                Pt ctrl = { (p0.x + p2.x) * 0.5f, (p0.y + p2.y) * 0.5f - 0.8f };
                GraphicsPath wp;
                addQuadBezier(wp, p0, ctrl, p2);
                g.DrawPath(&pen, &wp);
            }
        }
    }

    // MARK: - Front Paws

    template <class G> static void drawFrontPaws(G& g, float seatX, float seatY, float breath, const CatPhysics& physics, CatCoatTheme coat) {
        Pt lPos = physics.leftPaw.point();
        Pt rPos = physics.rightPaw.point();

        float lDist = std::hypot(lPos.x - CatPhysics::LeftPawRest.x, lPos.y - CatPhysics::LeftPawRest.y);
        float rDist = std::hypot(rPos.x - CatPhysics::RightPawRest.x, rPos.y - CatPhysics::RightPawRest.y);

        auto shoulder = [&](float x) -> Pt {
            float sy=physics.bodySquash.value, sx=1+(1-sy)*0.55f;
            float c=std::cos(physics.bodyTilt.value), s=std::sin(physics.bodyTilt.value);
            float floor=126+physics.headOffsetY.value+physics.headPitch.value*4.8f+breath*1.1f+52;
            return {seatX+x*sx*c+43*sy*s, std::max(seatY+x*sx*s-43*sy*c,floor)};
        };
        Pt leftShoulder=shoulder(-20), rightShoulder=shoulder(20);
        // Covering its eyes (a password field): slim arms, elbows a little out, normal-sized paws over the
        // closed eyes (the eyes may peek out around them).
        float cover = physics.coverLevel;
        auto coverElbow = [&](Pt mid, Pt sh, Pt paw, float sign) -> Pt {
            if (cover <= 0.001f) return mid;
            Pt elbow{ sign < 0 ? std::min(sh.x, paw.x) - 14.0f : std::max(sh.x, paw.x) + 14.0f, (sh.y + paw.y) * 0.5f + 6.0f };
            return { mid.x + (elbow.x - mid.x) * cover, mid.y + (elbow.y - mid.y) * cover };
        };
        float pawWidth = 13.5f, armWidth = 19.0f - 4.5f * cover;
        // A raised arm starts partway up from the chest (so the forearm stays short) and out toward the side
        // (so the two arms don't crowd the face).
        auto coverRoot = [&](Pt sh, Pt paw, float sign) -> Pt {
            float k = 0.32f * cover;
            return { sh.x + (paw.x - sh.x) * k + sign * 12.0f * cover, sh.y + (paw.y - sh.y) * k };
        };
        // Grooming: one paw rises to the mouth and the ear on a slim arm too. It starts at the side of the chest and bends
        // little: with the elbow out, as when covering, an arm this short folds over itself.
        const float groomLeft = physics.groomRaise(true), groomRight = physics.groomRaise(false);
        auto groomElbow = [](Pt mid, Pt root, Pt paw, float sign, float raise) -> Pt {
            const Pt elbow{ (sign < 0 ? std::min(root.x, paw.x) : std::max(root.x, paw.x)) - sign * 6.0f, (root.y + paw.y) * 0.5f + 6.0f };
            return { mid.x + (elbow.x - mid.x) * raise, mid.y + (elbow.y - mid.y) * raise };
        };
        Pt leftRoot = coverRoot(leftShoulder, lPos, -1.0f), rightRoot = coverRoot(rightShoulder, rPos, 1.0f);
        leftRoot.x -= 16.0f * groomLeft;
        rightRoot.x += 16.0f * groomRight;

        const auto sits = frontLegsSitting(physics);
        if (sits.first) {
            drawIdleFrontLeg(g, idleLegTop(seatX, seatY, -1.0f), idleLegBottom(seatX, seatY, -1.0f), true, coat);
        } else {
            Pt mid = physics.isEarbudGesture()
                ? Pt{ std::min(leftShoulder.x, lPos.x) - 22.0f, (leftShoulder.y + lPos.y) * 0.5f }
                : Pt{ (leftShoulder.x + lPos.x) * 0.5f - (physics.leftPawOnMouse ? 8.0f : 4.0f),
                      (leftShoulder.y + lPos.y) * 0.5f - 6.0f };
            mid = groomElbow(coverElbow(mid, leftRoot, lPos, -1.0f), leftRoot, lPos, -1.0f, groomLeft);
            drawLimb(g, leftRoot, mid, lPos, armWidth - 4.5f * groomLeft * (1.0f - cover), pawWidth, false, 0.78f, coat, std::max(cover, groomLeft),
                     physics.swattingPaw() == 1 ? CatPhysics::smoothstep(8.0f, 30.0f, lDist) : 0.0f,
                     LimbLook{ look::Part::LeftArmFront, look::Part::LeftArmBack, false }, true, groomLeft * -physics.groomPose.wrist);
        }

        if (sits.second) {
            drawIdleFrontLeg(g, idleLegTop(seatX, seatY, 1.0f), idleLegBottom(seatX, seatY, 1.0f), false, coat);
        } else {
            Pt mid = physics.isEarbudGesture()
                ? Pt{ std::max(rightShoulder.x, rPos.x) + 22.0f, (rightShoulder.y + rPos.y) * 0.5f }
                : Pt{ (rightShoulder.x + rPos.x) * 0.5f + 4.0f, (rightShoulder.y + rPos.y) * 0.5f - 6.0f };
            // Waving: the palm turns to the viewer as the paw rises (0 at rest, 1 raised; CatPhysics's wave raises
            // the paw to y = 146).
            Pt rest = CatPhysics::RightPawRest;
            float raised = mayWave(physics) && cover < 0.01f && !physics.isEarbudGesture()
                ? std::max(0.0f, std::min(1.0f, (rest.y - rPos.y) / (rest.y - 146.0f))) : 0.0f;
            float palm = std::max(CatPhysics::smoothstep(0.35f, 0.85f, raised),
                                  physics.swattingPaw() == 0 ? CatPhysics::smoothstep(8.0f, 30.0f, rDist) : 0.0f);
            mid = groomElbow(coverElbow(mid, rightRoot, rPos, 1.0f), rightRoot, rPos, 1.0f, groomRight);
            drawLimb(g, rightRoot, mid, rPos, armWidth - 4.5f * groomRight * (1.0f - cover), pawWidth, true, 0.78f, coat, std::max(cover, groomRight), palm,
                     LimbLook{ look::Part::RightArmFront, look::Part::RightArmBack, true }, true, groomRight * physics.groomPose.wrist);
        }
    }

    // ---- Sitting front legs (as on the Mac) ----
    /// drawFrontPaws draws a front leg sitting (drawIdleFrontLeg) while its paw rests and isn't typing or on the mouse;
    /// otherwise it's a moving arm (drawLimb).
    static std::pair<bool, bool> frontLegsSitting(const CatPhysics& physics) {
        const Pt l = physics.leftPaw.point(), r = physics.rightPaw.point();
        return { std::hypot(l.x - CatPhysics::LeftPawRest.x, l.y - CatPhysics::LeftPawRest.y) < 6.0f && !physics.leftPawOnMouse && !physics.leftPawTyping,
                 std::hypot(r.x - CatPhysics::RightPawRest.x, r.y - CatPhysics::RightPawRest.y) < 6.0f && !physics.rightPawTyping };
    }
    static Pt idleLegTop(float seatX, float seatY, float sign) { return { seatX + sign * 18.0f, seatY - 33.5f }; }
    static Pt idleLegBottom(float seatX, float seatY, float sign) { return { seatX + sign * 16.0f, seatY + 12.0f }; }
    /// A sitting leg's two lines (drawIdleFrontLeg strokes them) lean from the shoulder to the paw and aren't centered
    /// on it: sampled, they bound the leg's own colors and a look's paint on the leg.
    struct IdleLegEdges { std::vector<Gdiplus::PointF> inner, outer; };
    static IdleLegEdges idleLegEdges(Pt top, Pt bottom, float sign) {
        IdleLegEdges e;
        const float midY = (top.y + bottom.y) * 0.5f;
        for (int i = 0; i <= 8; ++i) {
            const float t = i / 8.0f;
            Pt o = quadPoint({ top.x + sign * 8.5f, top.y }, { top.x + sign * 9.5f, midY }, { bottom.x + sign * 7.5f, bottom.y - 1.0f }, t);
            Pt n = quadPoint({ top.x - sign * 7.0f, top.y + 4.0f }, { top.x - sign * 6.5f, midY }, { bottom.x - sign * 6.0f, bottom.y - 1.0f }, t);
            e.outer.emplace_back(o.x, o.y); e.inner.emplace_back(n.x, n.y);
        }
        return e;
    }
    /// The space between a sitting leg's lines, running on straight down to `downTo`.
    static void addIdleLegOutline(Gdiplus::GraphicsPath& path, const IdleLegEdges& e, float downTo) {
        std::vector<Gdiplus::PointF> pts(e.outer);
        pts.emplace_back(e.outer[8].X, downTo); pts.emplace_back(e.inner[8].X, downTo);
        pts.insert(pts.end(), e.inner.rbegin(), e.inner.rend());
        path.AddPolygon(pts.data(), (INT)pts.size());
    }
    /// A sitting leg fades at right angles to its slanted top edge (the inner line starts lower), so the whole edge
    /// starts see-through; from the edge's middle, over the leg's length.
    static std::pair<Pt, Pt> sittingFadeLine(Pt top, Pt bottom, const IdleLegEdges& e) {
        const Gdiplus::PointF o = e.outer[0], i = e.inner[0];
        const float ex = i.X - o.X, ey = i.Y - o.Y, l = std::hypot(ex, ey);
        float nx = -ey / l, ny = ex / l;
        if (ny < 0) { nx = -nx; ny = -ny; }
        const float len = bottom.y + 2.0f - top.y;
        const Pt m{ (o.X + i.X) * 0.5f, (o.Y + i.Y) * 0.5f };
        return { m, Pt{ m.x + nx * len, m.y + ny * len } };
    }
    /// A sitting leg's line from p0 to p2 (control p1), its first `trim` units left out: the rest is the same curve.
    static void addTrimmedQuad(Gdiplus::GraphicsPath& path, Pt p0, Pt p1, Pt p2, float trim) {
        float t0 = 0.0f, len = 0.0f;
        Pt prev = p0;
        for (int i = 1; i <= 128; ++i) {
            const float t = i / 128.0f;
            const Pt q = quadPoint(p0, p1, p2, t);
            len += std::hypot(q.x - prev.x, q.y - prev.y); prev = q;
            if (len >= trim) { t0 = t; break; }
        }
        addQuadBezier(path, quadPoint(p0, p1, p2, t0), { (1 - t0) * p1.x + t0 * p2.x, (1 - t0) * p1.y + t0 * p2.y }, p2);
    }

    // ---- The front arms' colors (as on the Mac) ----
    /// A fade from see-through, as shares of the arm from the chest down; a soft fade is 0.9 of the way at 57% of it.
    struct ArmFade { float start, end; bool soft; };
    struct ArmFades { ArmFade chest; float siameseStart, siameseEnd; };
    /// An arm grows out of the chest, fading in from see-through: the chest's own color (it covers a look's belly paint
    /// behind the arm), or, on an arm with a look's paint, the arm and its paint together (ArmLayer); one fade for every
    /// cat. The Siamese's mocha fades in over its latte chest, darkening to its point by the paw. Moving arms fade
    /// sooner, so an arm reaching for the mouse is solid where it leaves the chest. (Tuned by the user on a test page,
    /// 2026-12-20.)
    static constexpr ArmFades sittingArmFades{ { 0.0f, 0.40f, true }, 0.05f, 0.52f };
    static constexpr ArmFades movingArmFades{ { 0.0f, 0.20f, false }, 0.16f, 0.49f };
    /// The chest's color behind the arms: the Siamese body's latte, the others' fur.
    static Gdiplus::Color chestColor(CatCoatTheme c) {
        if (c == CatCoatTheme::Siamese) return siameseLatte();
        return bodyColor(c);
    }
    /// What fillArm draws: the arm's colors fading in; only the chest's (under an ArmLayer); or the arm's own colors,
    /// solid (in an ArmLayer).
    enum class ArmFill { Fading, ChestOnly, Solid };
    /// An arm's colors, filling `path` and fading from `from` to `to`. GDI+ repeats a gradient past its ends, so the
    /// gradient's line runs `pad` further each way in its end colors.
    template <class G> static void fillArm(G& g, Gdiplus::GraphicsPath& path, CatCoatTheme coat, const ArmFades& f, Pt from, Pt to,
                        ArmFill fill = ArmFill::Fading) {
        using namespace Gdiplus;
        const float d = std::hypot(to.x - from.x, to.y - from.y);
        const float ux = d > 1.0f ? (to.x - from.x) / d : 0.0f, uy = d > 1.0f ? (to.y - from.y) / d : 1.0f;
        const float len = std::max(1.0f, d), pad = 30.0f, total = len + 2.0f * pad;
        // Under an ArmLayer, only the Siamese has a chest of its own to draw (its latte); the others' is their fur.
        if (fill == ArmFill::ChestOnly && coat != CatCoatTheme::Siamese) return;
        // A plain cat (not the Siamese, opaque fur, no paint on its belly), or an arm in its own layer: the chest layer
        // is the fur over the same fur, so a plain fill draws the same picture without a gradient (GDI+ gradients aren't
        // cheap).
        const bool solid = fill == ArmFill::Solid;
        const Color chest = solid ? limbColor(coat) : chestColor(coat);
        if (coat != CatCoatTheme::Siamese && (solid || (chest.GetA() == 255 && !(drawingLook && drawingLook->has(look::Part::Belly))))) {
            SolidBrush plain(chest);
            g.FillPath(&plain, &path);
            return;
        }
        auto at = [&](float share) { return (REAL)((pad + share * len) / total); };
        // At most 5 stops and the closing one; fixed arrays, nothing allocated per frame.
        Color cols[6]; REAL pos[6]; int n = 0;
        auto stop = [&](Color c, REAL p) { cols[n] = c; pos[n] = p; ++n; };
        auto layer = [&] {
            stop(cols[n - 1], 1.0f);
            LinearGradientBrush brush(PointF(from.x - ux * pad, from.y - uy * pad), PointF(from.x + ux * (len + pad), from.y + uy * (len + pad)),
                                      cols[0], cols[n - 1]);
            brush.SetWrapMode(WrapModeTileFlipXY);
            brush.SetInterpolationColors(cols, pos, n);
            g.FillPath(&brush, &path);
            n = 0;
        };
        auto fadeIn = [&](Color c, const ArmFade& a) {
            stop(withAlpha(c, 0), 0.0f); stop(withAlpha(c, 0), at(a.start));
            if (a.soft) stop(withAlpha(c, c.GetA() * 230 / 255), at(a.start + (a.end - a.start) * (0.37f / 0.65f)));
            stop(c, at(a.end));
            layer();
        };
        if (!solid) fadeIn(chest, f.chest);
        if (coat == CatCoatTheme::Siamese && fill != ArmFill::ChestOnly) {
            const BYTE from0 = solid ? 255 : 0;
            stop(siameseMocha(from0), 0.0f); stop(siameseMocha(from0), at(f.siameseStart)); stop(siameseMocha(), at(f.siameseEnd)); stop(siamesePoint(), at(1.0f));
            layer();
        }
    }

    /// An arm layer's fade: how far it has come at share t of the arm, as the gradients draw it (0 up to `start`, a soft
    /// fade `midAlpha` at `mid`, 1 from `end`).
    struct LayerFade {
        float start, end, mid, midAlpha;
        bool soft;
        float operator()(float t) const {
            if (t <= start) return 0.0f;
            if (t >= end) return 1.0f;
            if (soft) return t < mid ? midAlpha * (t - start) / (mid - start) : midAlpha + (1.0f - midAlpha) * (t - mid) / (end - mid);
            return (t - start) / (end - start);
        }
    };
    /// The fade an arm's layer gets (see ArmLayer): the chest fade; the Siamese's mocha fade.
    static LayerFade armLayerFade(CatCoatTheme coat, const ArmFades& f) {
        if (coat == CatCoatTheme::Siamese) return { f.siameseStart, f.siameseEnd, 0.0f, 0.0f, false };
        const ArmFade& c = f.chest;
        return { c.start, c.end, c.start + (c.end - c.start) * (0.37f / 0.65f), 230.0f / 255.0f, c.soft };
    }

    /// An arm with a look's paint on it: one layer, as on the Mac and the website. The arm's own colors (solid), its paw
    /// and its paint are drawn on a picture of their own, then faded in from the chest together and laid on, so the
    /// paint fades in like the arm: the chest fade; the Siamese its mocha fade, over its latte chest drawn first. GDI+
    /// has no layers, so the fade is put on the picture's pixels (each one's alpha times the fade at its middle), like
    /// the keyboard's saved pictures (drawOnto, paste).
    template <class G> class ArmLayer {   // GDI+ below; the GPU canvas has its own (GpuGraphics.hpp)
    public:
        /// `box`: the arm and its paw (cat units); the picture is only that big.
        ArmLayer(G& target, const Gdiplus::RectF& box) : target_(target) {
            using namespace Gdiplus;
            Matrix m;
            target.GetTransform(&m);
            PointF c[4] = { PointF(box.X, box.Y), PointF(box.GetRight(), box.Y), PointF(box.X, box.GetBottom()), PointF(box.GetRight(), box.GetBottom()) };
            m.TransformPoints(c, 4);
            float x0 = c[0].X, y0 = c[0].Y, x1 = c[0].X, y1 = c[0].Y;
            for (const auto& q : c) { x0 = std::min(x0, q.X); y0 = std::min(y0, q.Y); x1 = std::max(x1, q.X); y1 = std::max(y1, q.Y); }
            x_ = (int)std::floor(x0) - 2; y_ = (int)std::floor(y0) - 2;
            w_ = (int)std::ceil(x1) + 2 - x_; h_ = (int)std::ceil(y1) + 2 - y_;
            if (w_ <= 0 || h_ <= 0 || w_ > 2048 || h_ > 2048) return;   // then it's drawn straight on, without the fade
            if constexpr (std::is_same_v<G, GpuGraphics>) {
                // The GPU: a layer of its own, faded by a shader at the end (GpuGraphics::popLayer).
                target.pushLayer(RECT{ x_, y_, x_ + w_, y_ + h_ });
                gpuLayer_ = true;
                return;
            } else {
            pixels().assign((size_t)w_ * h_ * 4, 0);   // the arms take turns with the same memory
            bitmap_ = std::make_unique<Bitmap>(w_, h_, w_ * 4, PixelFormat32bppPARGB, pixels().data());
            inner_ = std::make_unique<Graphics>(bitmap_.get());
            inner_->SetSmoothingMode(target.GetSmoothingMode());
            inner_->SetPixelOffsetMode(target.GetPixelOffsetMode());
            inner_->SetCompositingQuality(target.GetCompositingQuality());
            m.Translate((REAL)-x_, (REAL)-y_, MatrixOrderAppend);
            inner_->SetTransform(&m);
            }
        }
        G& graphics() {
            if constexpr (std::is_same_v<G, GpuGraphics>) return target_;
            else return inner_ ? *inner_ : target_;
        }
        /// Fades the picture in along `from` → `to` (`fade(t)`: how far at share t of the way) and lays it on.
        template <typename Fade> void end(Pt from, Pt to, const Fade& fade) {
            using namespace Gdiplus;
            if constexpr (std::is_same_v<G, GpuGraphics>) {
                if (!gpuLayer_) return;
                Matrix m;
                target_.GetTransform(&m);
                PointF ends[2] = { PointF(from.x, from.y), PointF(to.x, to.y) };
                m.TransformPoints(ends, 2);
                const float f[5] = { fade.start, fade.end, fade.mid, fade.midAlpha, fade.soft ? 1.0f : 0.0f };
                target_.popLayer(ends[0], ends[1], f);
                return;
            } else {
            if (!inner_) return;
            inner_->Flush(FlushIntentionSync);
            inner_.reset();
            bitmap_.reset();
            // t at a pixel's middle: the point back in cat units, along the fade line. It's linear in the pixel.
            Matrix m;
            target_.GetTransform(&m);
            m.Translate((REAL)-x_, (REAL)-y_, MatrixOrderAppend);
            if (m.Invert() != Ok) return;
            PointF q[3] = { PointF(0.5f, 0.5f), PointF(1.5f, 0.5f), PointF(0.5f, 1.5f) };
            m.TransformPoints(q, 3);
            const float dx = to.x - from.x, dy = to.y - from.y, ll = std::max(1e-6f, dx * dx + dy * dy);
            auto share = [&](const PointF& p) { return ((p.X - from.x) * dx + (p.Y - from.y) * dy) / ll; };
            const float t0 = share(q[0]), ti = share(q[1]) - t0, tj = share(q[2]) - t0;
            BYTE* data = pixels().data();
            for (int j = 0; j < h_; ++j) {
                BYTE* row = data + (size_t)j * w_ * 4;
                const float rt = t0 + tj * j;
                // Only the band between the fade's ends needs each pixel's fade: before it every pixel goes, past it
                // every pixel stays as it is (most of the arm).
                int zeroLo = 0, zeroHi = 0, bandLo = 0, bandHi = 0;
                if (std::fabs(ti) < 1e-9f) {
                    if (rt <= fade.start) zeroHi = w_;
                    else if (rt < fade.end) bandHi = w_;
                } else {
                    const float iStart = (fade.start - rt) / ti, iEnd = (fade.end - rt) / ti;   // where t is start, end
                    auto clampI = [&](float v) { return (int)std::clamp(v, 0.0f, (float)w_); };
                    if (ti > 0) { zeroHi = clampI(std::floor(iStart)); bandLo = zeroHi; bandHi = clampI(std::ceil(iEnd) + 1); }
                    else { bandLo = clampI(std::floor(iEnd)); bandHi = clampI(std::ceil(iStart) + 1); zeroLo = bandHi; zeroHi = w_; }
                }
                if (zeroHi > zeroLo) std::memset(row + zeroLo * 4, 0, (size_t)(zeroHi - zeroLo) * 4);
                for (int i = bandLo; i < bandHi; ++i) {
                    BYTE* px = row + i * 4;
                    if (px[3] == 0) continue;
                    const float a = fade(rt + ti * i);
                    if (a >= 1.0f) continue;
                    const int k = (int)(std::max(0.0f, a) * 256.0f + 0.5f);   // premultiplied: every channel scales
                    for (int ch = 0; ch < 4; ++ch) px[ch] = (BYTE)((px[ch] * k) >> 8);
                }
            }
            // Pasted pixel for pixel, as paste() does.
            GraphicsState st = target_.Save();
            target_.ResetTransform();
            target_.SetInterpolationMode(InterpolationModeNearestNeighbor);
            target_.SetPixelOffsetMode(PixelOffsetModeHalf);
            Bitmap picture(w_, h_, w_ * 4, PixelFormat32bppPARGB, data);
            target_.DrawImage(&picture, Rect(x_, y_, w_, h_), 0, 0, w_, h_, UnitPixel);
            target_.Restore(st);
            }
        }
    private:
        G& target_;
        bool gpuLayer_ = false;
        std::unique_ptr<Gdiplus::Bitmap> bitmap_;
        std::unique_ptr<Gdiplus::Graphics> inner_;
        int x_ = 0, y_ = 0, w_ = 0, h_ = 0;
        static std::vector<BYTE>& pixels() { static std::vector<BYTE> p; return p; }
    };

    template <class G> static void drawIdleFrontLeg(G& g, Pt top, Pt bottom, bool isLeft, CatCoatTheme coat) {
        using namespace Gdiplus;
        float sign = isLeft ? -1.0f : 1.0f;
        // The leg's own colors and a look's paint lie between its two lines (drawn last), running on down into the paw.
        const IdleLegEdges edges = idleLegEdges(top, bottom, sign);
        const std::vector<PointF>& inner = edges.inner;
        const std::vector<PointF>& outer = edges.outer;
        auto between = [&](GraphicsPath& path, float downTo) { addIdleLegOutline(path, edges, downTo); };

        RectF pawRect(bottom.x - 9.5f, bottom.y - 5.0f, 19.0f, 12.0f);
        const look::Part part = isLeft ? look::Part::LeftArmFront : look::Part::RightArmFront;
        const bool painted = drawingLook && drawingLook->has(part);
        const auto fade = sittingFadeLine(top, bottom, edges);
        GraphicsPath lp;
        between(lp, bottom.y + 6.0f);
        // The leg's colors fading in from the chest (see fillArm). With a look's paint on it, the leg's own colors, its
        // paw and the paint fade in together, as one layer (ArmLayer).
        std::unique_ptr<ArmLayer<G>> layer;
        if (painted) {
            fillArm(g, lp, coat, sittingArmFades, fade.first, fade.second, ArmFill::ChestOnly);   // the Siamese's latte
            GraphicsPath legPath;
            between(legPath, pawRect.GetBottom());
            RectF box;
            legPath.GetBounds(&box);
            RectF::Union(box, box, pawRect);
            layer = std::make_unique<ArmLayer<G>>(g, box);
        }
        G& lg = layer ? layer->graphics() : g;
        fillArm(lg, lp, coat, sittingArmFades, fade.first, fade.second, painted ? ArmFill::Solid : ArmFill::Fading);
        Pen p(coat == CatCoatTheme::Siamese ? siameseOutline(158) : creaseColor(coat), 1.45f);
        p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound);
        auto creases = [&] {   // they start 8 units down, where the leg has faded in
            GraphicsPath p1;
            addTrimmedQuad(p1, { top.x + sign * 8.5f, top.y }, { top.x + sign * 9.5f, (top.y + bottom.y) * 0.5f }, { bottom.x + sign * 7.5f, bottom.y - 1.0f }, 8.0f);
            g.DrawPath(&p, &p1);

            GraphicsPath p2;
            addTrimmedQuad(p2, { top.x - sign * 7.0f, top.y + 4.0f }, { top.x - sign * 6.5f, (top.y + bottom.y) * 0.5f }, { bottom.x - sign * 6.0f, bottom.y - 1.0f }, 8.0f);
            g.DrawPath(&p, &p2);
        };
        // A look's paint on the sitting leg (its fur side) goes over the paw and under the lines, as on the Mac.
        if (!painted) creases();

        // Plump paw resting on the keyboard's top edge, so the idle cat visibly has front paws.
        SolidBrush pawFill(coat == CatCoatTheme::Siamese ? siamesePoint() : limbColor(coat));
        lg.FillEllipse(&pawFill, pawRect);
        if (painted) {
            // The grid runs from the top of the leg to the bottom of the paw, across from the inner line (toward the
            // cat's middle) to the outer one.
            const float tipY = pawRect.GetBottom();
            std::vector<PointF> gridInner(inner), gridOuter(outer);
            gridInner.emplace_back(inner[8].X, tipY); gridOuter.emplace_back(outer[8].X, tipY);
            look::LimbGrid grid(gridInner, gridOuter, 0.0f);
            GraphicsState st = lg.Save();
            GraphicsPath legPath;
            between(legPath, tipY);
            clipToLimb(lg, legPath, pawRect);
            drawingLook->drawBending(lg, part, grid);
            lg.Restore(st);
            if (layer) layer->end(fade.first, fade.second, armLayerFade(coat, sittingArmFades));
            creases();
        }
        Pen line(coat == CatCoatTheme::Siamese ? siameseOutline(158) : creaseColor(coat), 1.3f);
        line.SetStartCap(LineCapRound); line.SetEndCap(LineCapRound);
        {   // outline only on the lower half, so no line cuts across the leg
            GraphicsState cs = g.Save();
            g.SetClip(RectF(pawRect.X - 2.0f, bottom.y - 1.0f, pawRect.Width + 4.0f, pawRect.Height), CombineModeIntersect);
            g.DrawEllipse(&line, pawRect);
            g.Restore(cs);
        }
        Pen toe(coat == CatCoatTheme::Siamese ? siameseOutline(158) : creaseColor(coat), 1.2f);
        toe.SetStartCap(LineCapRound); toe.SetEndCap(LineCapRound);
        for (float dx : { -3.3f, 3.3f }) {
            g.DrawLine(&toe, bottom.x + dx, pawRect.GetBottom() - 4.2f, bottom.x + dx, pawRect.GetBottom() - 1.4f);
        }
    }

    /// Turns local "up" (-y) to where the paw points (`dir`) and moves the origin to the paw's centre.
    static void pawMatrix(Gdiplus::Matrix& m, Pt end, Pt dir) {
        m.Translate(end.x, end.y);
        m.Rotate((std::atan2(dir.y, dir.x) + 3.14159265f / 2.0f) * 180.0f / 3.14159265f);
    }
    /// The paw's outline, only the half toward the toes, so no line crosses the wrist.
    template <class G> static void strokeToeEnd(G& g, const Gdiplus::Pen& pen, const Gdiplus::RectF& pawRect, Pt end, Pt dir, float pawR) {
        using namespace Gdiplus;
        Matrix m;
        pawMatrix(m, end, dir);
        GraphicsPath half;
        half.AddRectangle(RectF(-3.0f * pawR, -3.0f * pawR, 6.0f * pawR, 3.1f * pawR));
        half.Transform(&m);
        GraphicsState s = g.Save();
        g.SetClip(&half, CombineModeIntersect);
        g.DrawEllipse(&pen, pawRect);
        g.Restore(s);
    }

    /// `frontArm`: a front arm (fillArm's two layers, the sitting legs' lines); otherwise the hind leg, as it was.
    /// `wrist`: the paw turned from where the forearm points (radians).
    template <class G> static void drawLimb(G& g, Pt start, Pt ctrl, Pt end, float startW, float endW, bool outlineOnLeft, float outlineAlpha, CatCoatTheme coat, float coverOutline = 0.0f, float palm = 0.0f,
                         std::optional<LimbLook> limbLook = std::nullopt, bool frontArm = false, float wrist = 0.0f) {
        using namespace Gdiplus;
        constexpr int steps = 14;
        std::vector<PointF> leftEdge, rightEdge;
        leftEdge.reserve(steps + 1);
        rightEdge.reserve(steps + 1);

        for (int i = 0; i <= steps; ++i) {
            float t = (float)i / (float)steps;
            Pt p = quadPoint(start, ctrl, end, t);
            Pt tan = quadTangent(start, ctrl, end, t);
            float len = std::max(0.001f, std::hypot(tan.x, tan.y));
            float nx = -tan.y / len, ny = tan.x / len;
            float hw = (startW + (endW - startW) * t) * 0.5f;
            leftEdge.push_back(PointF(p.x + nx * hw, p.y + ny * hw));
            rightEdge.push_back(PointF(p.x - nx * hw, p.y - ny * hw));
        }

        std::vector<PointF> poly = leftEdge;
        for (int i = steps; i >= 0; --i) poly.push_back(rightEdge[i]);

        GraphicsPath limbPath;
        limbPath.AddLines(poly.data(), (INT)poly.size());
        Pt tangent=quadTangent(start,ctrl,end,0);
        float length=std::max(0.001f,std::hypot(tangent.x,tangent.y));
        addQuadBezier(limbPath, {rightEdge[0].X,rightEdge[0].Y},
            {start.x-tangent.x/length*startW*0.5f,start.y-tangent.y/length*startW*0.5f},
            {leftEdge[0].X,leftEdge[0].Y});
        limbPath.CloseFigure();

        float pawR = endW * 0.58f;
        RectF pawRect(end.x - pawR, end.y - pawR * 0.85f, pawR * 2.0f, pawR * 1.7f);

        // A look's paint on this leg: the fur side, or the pad side while it waves or swats.
        auto paintLook = [&](auto& pg) {
            if (!limbLook || !drawingLook) return;
            const look::Part part = palm > 0.5f ? limbLook->back : limbLook->front;
            if (!drawingLook->has(part)) return;
            look::LimbGrid grid(limbLook->innerIsLeftEdge ? leftEdge : rightEdge, limbLook->innerIsLeftEdge ? rightEdge : leftEdge, pawR);
            GraphicsState st = pg.Save();
            if (drawingLook->needsClip(part)) clipToLimb(pg, limbPath, pawRect);
            drawingLook->drawBending(pg, part, grid);
            pg.Restore(st);
        };

        // A front arm's colors fade in from the chest (see fillArm). With a look's paint on it, the arm's own colors and
        // the paint fade in together, as one layer (ArmLayer): the paint fades in from the chest too.
        const bool grouped = frontArm && limbLook && drawingLook && drawingLook->has(palm > 0.5f ? limbLook->back : limbLook->front);
        std::unique_ptr<ArmLayer<G>> layer;
        if (grouped) {
            fillArm(g, limbPath, coat, movingArmFades, start, end, ArmFill::ChestOnly);   // the Siamese's latte
            RectF box;
            limbPath.GetBounds(&box);
            RectF::Union(box, box, pawRect);
            layer = std::make_unique<ArmLayer<G>>(g, box);
        }
        G& lg = layer ? layer->graphics() : g;
        if (frontArm) fillArm(lg, limbPath, coat, movingArmFades, start, end, grouped ? ArmFill::Solid : ArmFill::Fading);
        auto endLayer = [&] { if (layer) layer->end(start, end, armLayerFade(coat, movingArmFades)); };
        if (coat != CatCoatTheme::Siamese) {
            SolidBrush b(limbColor(coat));
            if (!frontArm) lg.FillPath(&b, &limbPath);
            lg.FillEllipse(&b, pawRect);
            paintLook(lg);
            endLayer();
        } else {
            if (!frontArm) {
                // Pad gradient endpoints beyond limb geometry + use WrapModeTileFlipXY so GDI+
                // NEVER wraps t < 0 shoulder corners around to t = 1.0 dark espresso!
                float dx = end.x - start.x;
                float dy = end.y - start.y;
                float dist = std::hypot(dx, dy);
                float ux = (dist > 1.0f) ? (dx / dist) : 0.0f;
                float uy = (dist > 1.0f) ? (dy / dist) : 1.0f;
                dist = std::max(1.0f, dist);
                float padStart = startW + 18.0f;
                float padEnd = endW + 18.0f;
                float totalLen = padStart + dist + padEnd;

                PointF gStart(start.x - ux * padStart, start.y - uy * padStart);
                PointF gEnd(end.x + ux * padEnd, end.y + uy * padEnd);

                LinearGradientBrush grad(gStart, gEnd, siameseCream(0), siamesePoint(255));
                grad.SetWrapMode(WrapModeTileFlipXY);
                Color cols[6] = {
                    siameseCream(0),
                    siameseCream(0),
                    siameseCream(255),
                    siameseMocha(255),
                    siamesePoint(255),
                    siamesePoint(255)
                };
                REAL pos[6] = {
                    0.0f,
                    padStart / totalLen,
                    (padStart + dist * 0.16f) / totalLen,
                    (padStart + dist * 0.48f) / totalLen,
                    (padStart + dist * 0.78f) / totalLen,
                    1.0f
                };
                grad.SetInterpolationColors(cols, pos, 6);
                g.FillPath(&grad, &limbPath);
            }

            SolidBrush pawBrush(siamesePoint());
            lg.FillEllipse(&pawBrush, pawRect);
            paintLook(lg);
            endLayer();

            const auto& outerEdge = outlineOnLeft ? rightEdge : leftEdge;
            Pen op(siameseOutline(frontArm ? 158 : 184), frontArm ? 1.45f : 1.25f);   // a front arm's lines are the sitting legs'
            op.SetStartCap(LineCapRound); op.SetEndCap(LineCapRound); op.SetLineJoin(LineJoinRound);
            g.DrawLines(&op, outerEdge.data() + 3, (INT)outerEdge.size() - 4);
        }

        // The arm's outer edge, as on the Siamese: the second line along the arm, like the first one.
        if (coat != CatCoatTheme::Siamese) {
            const auto& outerEdge = outlineOnLeft ? rightEdge : leftEdge;
            Pen op(frontArm ? creaseColor(coat) : creaseColor(coat, (BYTE)(outlineAlpha * 229)), frontArm ? 1.45f : 1.35f);
            op.SetStartCap(LineCapRound); op.SetEndCap(LineCapRound); op.SetLineJoin(LineJoinRound);
            g.DrawLines(&op, outerEdge.data() + 3, (INT)outerEdge.size() - 4);
        }

        auto pawDirection = [&] {
            const Pt tan = quadTangent(start, ctrl, end, 1.0f);
            const float angle = std::atan2(tan.y, tan.x) + wrist;
            return Pt{ std::cos(angle), std::sin(angle) };
        };

        // The paw, pointing the way the forearm ends: its front (outline + two toe lines, as when sitting) or,
        // while waving or swatting (`palm`), its back (one pad, its narrow tip toward the toes). While it covers
        // its eyes, the cover lines below take over, cross-fading with these.
        float notCovering = 1.0f - std::min(1.0f, coverOutline * 1.4f);
        if (notCovering > 0.001f) {
            const Pt dir = pawDirection(), perp{ -dir.y, dir.x };
            // Both sides have the outline round the toe end; only the front has the two toe lines.
            Color base = pawLineColor(coat);
            Pen outline(Color((BYTE)(base.GetA() * notCovering), base.GetR(), base.GetG(), base.GetB()), 1.3f);
            strokeToeEnd(g, outline, pawRect, end, dir, pawR);
            if (palm < 0.999f) {
                Color lc((BYTE)(base.GetA() * notCovering * (1.0f - palm)), base.GetR(), base.GetG(), base.GetB());
                Pen toe(lc, 1.2f);
                toe.SetStartCap(LineCapRound); toe.SetEndCap(LineCapRound);
                for (float k : { -1.0f, 1.0f }) {
                    PointF tip(end.x + dir.x * pawR * 0.80f + perp.x * k * pawR * 0.34f,
                               end.y + dir.y * pawR * 0.80f + perp.y * k * pawR * 0.34f);
                    g.DrawLine(&toe, tip, PointF(tip.X - dir.x * pawR * 0.38f, tip.Y - dir.y * pawR * 0.38f));
                }
            }
            if (palm > 0.001f) {
                float w = pawR, h = pawR * 0.80f, cy = pawR * 0.05f;
                GraphicsPath pad;
                pad.AddBezier(PointF(0, cy - h * 0.55f), PointF(w * 0.30f, cy - h * 0.55f), PointF(w * 0.55f, cy - h * 0.10f), PointF(w * 0.5f, cy + h * 0.25f));
                pad.AddBezier(PointF(w * 0.5f, cy + h * 0.25f), PointF(w * 0.45f, cy + h * 0.62f), PointF(w * 0.15f, cy + h * 0.62f), PointF(0, cy + h * 0.45f));
                pad.AddBezier(PointF(0, cy + h * 0.45f), PointF(-w * 0.15f, cy + h * 0.62f), PointF(-w * 0.45f, cy + h * 0.62f), PointF(-w * 0.5f, cy + h * 0.25f));
                pad.AddBezier(PointF(-w * 0.5f, cy + h * 0.25f), PointF(-w * 0.55f, cy - h * 0.10f), PointF(-w * 0.30f, cy - h * 0.55f), PointF(0, cy - h * 0.55f));
                pad.CloseFigure();
                Matrix m;
                pawMatrix(m, end, dir);
                pad.Transform(&m);
                BYTE a = (BYTE)(255 * palm * notCovering);
                SolidBrush fill(padColor(coat, a));
                g.FillPath(&fill, &pad);
                Pen edge(padEdgeColor(coat, a), 0.5f);
                g.DrawPath(&edge, &pad);
            }
        }

        const auto& hiEdge = outlineOnLeft ? leftEdge : rightEdge;
        int startIdx = 2;
        int endIdx = (int)((hiEdge.size() - 1) * 0.68f);
        if (endIdx > startIdx) {
            Color sc = frontArm ? (coat == CatCoatTheme::Siamese ? siameseOutline(158) : creaseColor(coat))
                : (coat == CatCoatTheme::Siamese ? siameseOutline((BYTE)(outlineAlpha * 199)) : creaseColor(coat, (BYTE)(outlineAlpha * 229)));
            Pen hp(sc, frontArm ? 1.45f : 1.35f);
            hp.SetStartCap(LineCapRound); hp.SetEndCap(LineCapRound); hp.SetLineJoin(LineJoinRound);
            g.DrawLines(&hp, hiEdge.data() + startIdx, endIdx - startIdx + 1);
        }

        // Covering its eyes: the raised forearm and paw are in front of the face, so outline them (in the
        // coat's leg-line color) and add two toe lines, or a black paw would vanish against a black face.
        if (coverOutline > 0.01f) {
            Color base = coat == CatCoatTheme::Siamese ? siameseOutline() : creaseColor(coat);
            Color lc((BYTE)(base.GetA() * std::min(1.0f, coverOutline * 1.4f)), base.GetR(), base.GetG(), base.GetB());
            Pen cp(lc, 1.4f);
            cp.SetStartCap(LineCapRound); cp.SetEndCap(LineCapRound); cp.SetLineJoin(LineJoinRound);
            int first = (int)(steps * 0.4f);
            for (const auto* edge : { &leftEdge, &rightEdge }) {
                for (int i = first; i + 1 < (int)edge->size(); ++i) {   // fades in over the first few segments
                    float fade = std::min(1.0f, (float)(i - first + 1) / 4.0f);
                    Pen sp(Color((BYTE)(lc.GetA() * fade), lc.GetR(), lc.GetG(), lc.GetB()), 1.4f);
                    sp.SetStartCap(LineCapRound); sp.SetEndCap(LineCapRound);
                    g.DrawLine(&sp, (*edge)[i], (*edge)[i + 1]);
                }
            }
            // The toes point the way the paw points (along the forearm), as on every other paw.
            const Pt dir = pawDirection(), perp{ -dir.y, dir.x };
            strokeToeEnd(g, cp, pawRect, end, dir, pawR);   // the outline goes round the toe end only, not across the wrist
            for (float k : { -1.0f, 1.0f }) {
                PointF tip(end.x + dir.x * pawR * 0.80f + perp.x * k * pawR * 0.34f,
                           end.y + dir.y * pawR * 0.80f + perp.y * k * pawR * 0.34f);
                g.DrawLine(&cp, tip, PointF(tip.X - dir.x * pawR * 0.42f, tip.Y - dir.y * pawR * 0.42f));
            }
        }
    }

    // MARK: - Floating Mechanical Keycaps

    // MARK: - AirPods

    /// Each bud is drawn twice at the same spot: behind the head silhouette and in front of it. The front
    /// copy fades as an in-ear bud turns to the far side, so it slips behind the head smoothly.
    template <class G> static void drawEarbuds(G& g, const CatPhysics& physics, const CatPhysics::EarbudPose& pose, bool behindHead) {
        for (int side = 0; side < 2; ++side) {
            bool isLeft = side == 0;
            float sign = isLeft ? -1.0f : 1.0f;
            float z = 0.0f;
            Pt ear = physics.earbudAnchor(isLeft, &z);
            float facing = CatPhysics::smoothstep(-16.0f, -4.0f, z);
            float alpha = behindHead ? pose.alpha * pose.inEar : pose.alpha * (1.0f - pose.inEar * (1.0f - facing));
            Pt paw = isLeft ? physics.leftPaw.point() : physics.rightPaw.point();
            Pt off = CatPhysics::earbudHoldOffset(isLeft);
            Pt held = { paw.x + off.x, paw.y + off.y };
            float t = pose.inEar;
            Pt pos = { held.x + (ear.x - held.x) * t, held.y + (ear.y - held.y) * t };
            // The stem points down and outward along the ear's outer edge, held the same way in the paw.
            float rotation = (physics.headTilt.value + physics.earbudLean(isLeft)) * t - sign * CatPhysics::EarbudStemAngle;
            drawAirPod(g, pos, isLeft, rotation, pose.scale, alpha);
        }
    }

    /// One white AirPod seen from outside, as it looks when worn: silicone tip mostly hidden (a sliver peeks
    /// out below the shell on the face side), shell flowing into the stem, black mesh, silver stem cap.
    template <class G> static void drawAirPod(G& g, Pt p, bool isLeft, float rotation, float scale, float alpha) {
        using namespace Gdiplus;
        if (alpha <= 0.01f || scale <= 0.01f) return;
        float sign = isLeft ? -1.0f : 1.0f;
        auto col = [alpha](unsigned int hex, float a = 1.0f) { return rgb(hex, (BYTE)std::clamp(alpha * a * 255.0f, 0.0f, 255.0f)); };
        GraphicsState st = g.Save();
        g.TranslateTransform(p.x, p.y);
        g.RotateTransform(rotation * RadToDeg);
        g.ScaleTransform(scale, scale);

        // Silicone ear tip
        RectF tip(-sign * 3.6f - 2.9f, 1.4f - 2.3f, 5.8f, 4.6f);
        SolidBrush tipEdge(col(0x7E8187));
        g.FillEllipse(&tipEdge, tip.X - 0.75f, tip.Y - 0.75f, tip.Width + 1.5f, tip.Height + 1.5f);
        SolidBrush tipFill(col(0xE4E6E9));
        g.FillEllipse(&tipFill, tip);

        // Shell + stem as one white shape with a single grey outline
        GraphicsPath shell;
        shell.AddEllipse(-5.0f, -4.8f, 10.0f, 9.4f);
        GraphicsPath stem;
        addRoundedRect(stem, -2.25f, 0.0f, 4.5f, 13.0f, 2.1f);
        Pen edge(col(0x7E8187), 1.5f);
        g.DrawPath(&edge, &shell);
        g.DrawPath(&edge, &stem);
        SolidBrush white(col(0xF9F9F7));
        g.FillPath(&white, &shell);
        g.FillPath(&white, &stem);

        // Soft shading on the side away from the light
        {
            GraphicsPath both;
            both.SetFillMode(FillModeWinding);
            both.AddEllipse(-5.0f, -4.8f, 10.0f, 9.4f);
            addRoundedRect(both, -2.25f, 0.0f, 4.5f, 13.0f, 2.1f);
            GraphicsState cs = g.Save();
            g.SetClip(&both, CombineModeIntersect);
            SolidBrush shade(col(0xDCDEE1));
            float x0 = sign > 0 ? 1.2f : -6.2f;
            g.FillRectangle(&shade, x0, -6.0f, 5.0f, 20.0f);
            g.Restore(cs);
        }

        // Silver cap at the end of the stem
        GraphicsPath cap;
        addRoundedRect(cap, -2.25f, 11.2f, 4.5f, 1.8f, 0.9f);
        SolidBrush capFill(col(0xB8BBC0));
        g.FillPath(&capFill, &cap);

        // Black oval mesh at the top of the stem
        GraphicsPath mesh;
        addRoundedRect(mesh, -1.05f, -1.4f, 2.1f, 4.4f, 1.05f);
        SolidBrush meshFill(col(0x1D1E21));
        g.FillPath(&meshFill, &mesh);

        // Highlight
        SolidBrush hi(col(0xFFFFFF));
        g.FillEllipse(&hi, -sign * 2.4f - 1.2f, -3.6f, 2.4f, 1.5f);
        g.Restore(st);
    }

    template <class G> static void drawFloatingKeycaps(G& g, const CatPhysics& physics) {
        using namespace Gdiplus;
        const StringFormat* sf = textcache::centered(true);

        for (const auto& b : physics.floatingKeycaps) {
            float prog = b.age / b.lifetime;
            float scale = 1.0f;
            if (b.age < 0.09f) {
                scale = 0.72f + 0.38f * std::sin((b.age / 0.09f) * 3.14159f * 0.65f);
            } else if (b.age < 0.18f) {
                scale = 1.10f - 0.10f * ((b.age - 0.09f) / 0.09f);
            }

            float alphaF = prog < 0.62f ? 1.0f : std::max(0.0f, 1.0f - (prog - 0.62f) / 0.38f);
            BYTE a = (BYTE)(alphaF * 255.0f);
            if (a < 4) continue;

            size_t len = b.label.size();
            bool hasWide = !b.label.empty() && b.label[0] > 0x7F;
            float w = (len <= 1) ? 23.0f : (len == 2 ? (hasWide ? 34.0f : 30.0f) : 38.0f);
            float h = 22.0f;
            const Font* font = textcache::font(l10n::badgeFont(), len <= 1 ? 11.0f : 9.2f, FontStyleBold, false);
            // A longer label ("Molette") gets a wider badge instead of wrapping.
            RectF need = textcache::measure(g, b.label, font, sf);
            w = std::max(w, need.Width + 6.0f);

            GraphicsState st = g.Save();
            g.TranslateTransform(b.position.x, b.position.y);
            g.RotateTransform(b.rotation * RadToDeg);
            g.ScaleTransform(scale, scale);

            GraphicsPath basePath;
            addRoundedRect(basePath, -w * 0.5f, -h * 0.5f + 2.5f, w, h, 5.5f);
            SolidBrush baseBrush(Color((BYTE)(alphaF * 242), 38, 38, 43));
            g.FillPath(&baseBrush, &basePath);

            GraphicsPath facePath;
            addRoundedRect(facePath, -w * 0.5f, -h * 0.5f, w, h, 5.2f);
            SolidBrush faceBrush(Color(a, 249, 248, 243));
            Pen facePen(Color(a, 41, 41, 46), 1.45f);
            g.FillPath(&faceBrush, &facePath);
            g.DrawPath(&facePen, &facePath);

            SolidBrush txtBrush(Color(a, 31, 31, 36));
            g.DrawString(b.label.c_str(), -1, font, RectF(-w * 0.5f, -h * 0.5f, w, h), sf, &txtBrush);

            g.Restore(st);
        }
    }

    // MARK: - Petting Sparkles & Sleep Z

    /// A cartoon mosquito (same as macOS): round grey striped body, a big head with one white eye, a
    /// long nose, two chunky flapping wings and three bent legs, with bold dark outlines.
    template <class G> static void drawMosquito(G& g, const CatPhysics::Mosquito& m, float time) {
        using namespace Gdiplus;
        GraphicsState state = g.Save();
        g.TranslateTransform(m.position.x, m.position.y);
        if (m.facingLeft) g.ScaleTransform(-1.0f, 1.0f);
        g.RotateTransform(m.tilt * 57.2957795f);
        g.ScaleTransform(1.15f, 1.15f);
        const Color outline(255, 31, 31, 41), bodyFill(255, 107, 107, 122);
        auto roundPen = [](Pen& p) { p.SetStartCap(LineCapRound); p.SetEndCap(LineCapRound); p.SetLineJoin(LineJoinRound); };

        Pen legPen(outline, 1.1f);   // legs: three bent lines under the body
        roundPen(legPen);
        for (int i = 0; i < 3; ++i) {
            float x = -2.5f + i * 2.6f;
            PointF leg[3] = { { x, 2.5f }, { x - 2.2f, 6.0f }, { x - 1.2f, 9.5f } };
            g.DrawLines(&legPen, leg, 3);
        }

        float flap = std::sin(time * 38.0f);
        auto wing = [&](float angle, float alpha) {
            GraphicsState ws = g.Save();
            g.TranslateTransform(-1.0f, -2.6f);
            g.RotateTransform(angle * 57.2957795f);
            RectF r(-1.0f, -3.2f, 10.5f, 6.4f);
            SolidBrush fill(Color((BYTE)(alpha * 255.0f), 219, 240, 255));
            g.FillEllipse(&fill, r);
            Pen edge(Color(191, 31, 31, 41), 0.9f);
            g.DrawEllipse(&edge, r);
            g.Restore(ws);
        };
        wing(-2.2f - flap * 0.35f, 0.55f);   // back wing, behind the body

        Pen nose(outline, 1.4f);
        roundPen(nose);
        g.DrawLine(&nose, 6.5f, 0.8f, 13.5f, 3.4f);

        {   // abdomen, tilted down at the back, with two stripes
            GraphicsState as = g.Save();
            g.TranslateTransform(-5.2f, 1.4f);
            g.RotateTransform(0.32f * 57.2957795f);
            RectF abdomen(-5.5f, -3.0f, 11.0f, 6.0f);
            SolidBrush fill(bodyFill);
            g.FillEllipse(&fill, abdomen);
            GraphicsPath clip;
            clip.AddEllipse(abdomen);
            g.SetClip(&clip, CombineModeIntersect);
            Pen stripe(Color(140, 31, 31, 41), 1.3f);
            for (float x : { -2.0f, 1.2f }) {
                PointF curve[3] = { { x, -3.2f }, { x + 0.9f, 0.0f }, { x, 3.2f } };
                g.DrawCurve(&stripe, curve, 3);
            }
            g.ResetClip();
            Pen edge(outline, 1.1f);
            g.DrawEllipse(&edge, abdomen);
            g.Restore(as);
        }

        RectF head(-0.6f, -4.2f, 8.0f, 7.6f);   // head with a big white eye
        SolidBrush headFill(bodyFill);
        g.FillEllipse(&headFill, head);
        Pen headEdge(outline, 1.1f);
        g.DrawEllipse(&headEdge, head);
        RectF eye(2.6f, -3.0f, 4.0f, 4.0f);
        SolidBrush white(Color(255, 255, 255, 255));
        g.FillEllipse(&white, eye);
        Pen eyeEdge(outline, 0.7f);
        g.DrawEllipse(&eyeEdge, eye);
        SolidBrush pupil(outline);
        g.FillEllipse(&pupil, 4.4f, -1.9f, 1.9f, 1.9f);

        wing(-2.6f + flap * 0.35f, 0.72f);   // front wing
        g.Restore(state);
    }

    template <class G> static void drawSparkles(G& g, const CatPhysics& physics, EyeColorTheme eyeTheme) {
        using namespace Gdiplus;
        Color baseCol = eyeColor(eyeTheme);
        const FontFamily* ff = textcache::family(L"Segoe UI", false);

        for (const auto& sp : physics.sparkles) {
            float p = std::min(1.0f, sp.age / sp.lifetime);
            BYTE a = (BYTE)(std::sin(p * 3.14159f) * 215.0f);
            if (a < 4) continue;

            Color c(a, baseCol.GetR(), baseCol.GetG(), baseCol.GetB());
            if (!sp.note.empty()) {
                const FontFamily* symbols = textcache::family(L"Segoe UI Symbol", false);
                Font f(symbols->IsAvailable() ? symbols : ff, 12.0f + p * 2.0f, FontStyleBold, UnitPixel);
                SolidBrush sb(c);
                g.DrawString(sp.note.c_str(), -1, &f, PointF(sp.position.x, sp.position.y), &sb);
            } else if (sp.isSleepZ) {
                Font f(ff, 11.0f + p * 3.0f, FontStyleBold, UnitPixel);
                SolidBrush sb(c);
                g.DrawString(L"z", -1, &f, PointF(sp.position.x, sp.position.y), &sb);
            } else {
                float r = 3.5f + p * 1.5f;
                GraphicsState st = g.Save();
                g.TranslateTransform(sp.position.x, sp.position.y);
                GraphicsPath star;
                addQuadBezier(star, {0, -r}, {0.8f, -0.8f}, {r, 0});
                addQuadBezier(star, {r, 0}, {0.8f, 0.8f}, {0, r});
                addQuadBezier(star, {0, r}, {-0.8f, 0.8f}, {-r, 0});
                addQuadBezier(star, {-r, 0}, {-0.8f, -0.8f}, {0, -r});
                star.CloseFigure();
                SolidBrush sb(c);
                g.FillPath(&sb, &star);
                g.Restore(st);
            }
        }
    }
};
