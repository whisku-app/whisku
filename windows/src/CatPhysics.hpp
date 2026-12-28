#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "Localization.hpp"
#include <windows.h>
#include <cmath>
#include <vector>
#include <unordered_map>
#include <random>
#include <algorithm>
#include "KeyMap.hpp"
#include "InputEngine.hpp"
#include "Grooming.hpp"

enum class CatCoatTheme : int {
    ClassicBlack = 0,
    Siamese = 1,
    Shorthair = 2,
    OrangeWhite = 3
};

enum class KeyboardTheme : int {
    ClassicMilk = 0,
    MidnightHacker = 1,
    RetroCream = 2
};

enum class EyeColorTheme : int {
    NeonChartreuse = 0,
    SiameseBlue = 1,
    WarmAmber = 2,
    IceCyan = 3,
    SoftAmber = 4,
    ReferenceHazel = 5
};

/// The eye color a coat comes with (picking a coat picks it; it can be changed afterwards).
inline EyeColorTheme defaultEyeFor(CatCoatTheme coat) {
    switch (coat) {
        case CatCoatTheme::Siamese: return EyeColorTheme::SiameseBlue;
        case CatCoatTheme::Shorthair: return EyeColorTheme::SoftAmber;
        default: return EyeColorTheme::NeonChartreuse;   // classic black, orange & white
    }
}

struct CatSettings {
    bool showKeyBadges = true;
    bool showMouseBadges = true;
    bool showKeyLegends = true;
    bool footEasterEgg = true;
    bool petInteraction = true;
    bool fullClickThrough = false;
    bool alwaysOnTop = true;
    bool fullScreenOverlay = false; // show over full-screen apps (videos, games); off: hide while one is in front
    bool runAsAdmin = false; // relaunch elevated so keys typed into admin-level games are visible (UIPI)
    bool earbudAnimation = true; // put on AirPods when the sound output switches to headphones
    bool mosquitoVisits = true;  // a mosquito now and then visits while you're away
    float scale = 1.0f;
    CatCoatTheme coatTheme = CatCoatTheme::ClassicBlack;
    KeyboardTheme keyboardTheme = KeyboardTheme::ClassicMilk;
    EyeColorTheme eyeTheme = EyeColorTheme::NeonChartreuse;
    int posX = -99999;
    int posY = -99999;
    bool isFirstStart = false;   // nothing of Whisku's is saved on this PC yet: someone new to it

    void loadFromRegistry() {
        HKEY hKey = nullptr;
        const LSTATUS opened = RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Whisku", 0, KEY_READ, &hKey);
        isFirstStart = opened == ERROR_FILE_NOT_FOUND;
        if (opened != ERROR_SUCCESS) return;
        auto readDword = [&](const wchar_t* name, DWORD defVal) -> DWORD {
            DWORD val = defVal, sz = sizeof(val);
            if (RegQueryValueExW(hKey, name, nullptr, nullptr, (LPBYTE)&val, &sz) == ERROR_SUCCESS) return val;
            return defVal;
        };
        showKeyBadges    = readDword(L"ShowKeyBadges", 1) != 0;
        showMouseBadges  = readDword(L"ShowMouseBadges", 1) != 0;
        showKeyLegends   = readDword(L"ShowKeyLegends", 1) != 0;
        // The cat's habits are always on: Settings › Fun shows each with a Demo button, no switch.
        footEasterEgg    = true;
        petInteraction   = true;
        fullClickThrough = readDword(L"FullClickThrough", 0) != 0;
        alwaysOnTop      = readDword(L"AlwaysOnTop", 1) != 0;
        fullScreenOverlay = readDword(L"FullScreenOverlay", 0) != 0;
        runAsAdmin       = readDword(L"RunAsAdmin", 0) != 0;
        earbudAnimation  = true;
        mosquitoVisits   = true;
        scale            = std::clamp((float)readDword(L"ScalePct", 100) / 100.0f, 0.5f, 2.0f);
        coatTheme        = (CatCoatTheme)std::clamp((int)readDword(L"CoatTheme", 0), 0, 3);
        keyboardTheme    = (KeyboardTheme)std::clamp((int)readDword(L"KeyboardTheme", 0), 0, 2);
        eyeTheme         = (EyeColorTheme)std::clamp((int)readDword(L"EyeTheme", 0), 0, 5);
        DWORD hasPos     = readDword(L"HasPos", 0);
        if (hasPos) {
            posX = (int)readDword(L"PosX", 0);
            posY = (int)readDword(L"PosY", 0);
        }
        RegCloseKey(hKey);
    }

    void saveToRegistry() const {
        HKEY hKey = nullptr;
        if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Whisku", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) return;
        auto writeDword = [&](const wchar_t* name, DWORD val) {
            RegSetValueExW(hKey, name, 0, REG_DWORD, (const BYTE*)&val, sizeof(val));
        };
        writeDword(L"ShowKeyBadges", showKeyBadges ? 1 : 0);
        writeDword(L"ShowMouseBadges", showMouseBadges ? 1 : 0);
        writeDword(L"ShowKeyLegends", showKeyLegends ? 1 : 0);
        writeDword(L"FootEasterEgg", footEasterEgg ? 1 : 0);
        writeDword(L"PetInteraction", petInteraction ? 1 : 0);
        writeDword(L"FullClickThrough", fullClickThrough ? 1 : 0);
        writeDword(L"AlwaysOnTop", alwaysOnTop ? 1 : 0);
        writeDword(L"FullScreenOverlay", fullScreenOverlay ? 1 : 0);
        writeDword(L"RunAsAdmin", runAsAdmin ? 1 : 0);
        writeDword(L"EarbudAnimation", earbudAnimation ? 1 : 0);
        writeDword(L"MosquitoVisits", mosquitoVisits ? 1 : 0);
        writeDword(L"ScalePct", (DWORD)(scale * 100.0f + 0.5f));
        writeDword(L"CoatTheme", (DWORD)coatTheme);
        writeDword(L"KeyboardTheme", (DWORD)keyboardTheme);
        writeDword(L"EyeTheme", (DWORD)eyeTheme);
        if (posX != -99999 && posY != -99999) {
            writeDword(L"HasPos", 1);
            writeDword(L"PosX", (DWORD)posX);
            writeDword(L"PosY", (DWORD)posY);
        }
        RegCloseKey(hKey);
    }
};

/// How often a cat needs drawing (CatPhysics::framePace; the frame loop draws at the fastest pace wanted, see
/// FrameScheduler.hpp).
enum class FramePace { Hidden, Asleep, Gentle, Full };

struct Spring1D {
    float value = 0.0f;
    float velocity = 0.0f;
    float target = 0.0f;

    explicit Spring1D(float v = 0.0f) : value(v), velocity(0.0f), target(v) {}

    void step(float dt, float stiffness = 260.0f, float damping = 22.0f) {
        float force = (target - value) * stiffness;
        float damp = velocity * damping;
        velocity += (force - damp) * dt;
        value += velocity * dt;
    }
};

struct Spring2D {
    Spring1D x;
    Spring1D y;

    explicit Spring2D(Pt p = {0.0f, 0.0f}) : x(p.x), y(p.y) {}
    Pt point() const { return { x.value, y.value }; }
    void setTarget(Pt p) { x.target = p.x; y.target = p.y; }
    void step(float dt, float stiffness = 340.0f, float damping = 25.0f) {
        x.step(dt, stiffness, damping);
        y.step(dt, stiffness, damping);
    }
};

struct FloatingKeycap {
    std::wstring label;
    Pt position;
    Pt velocity;
    float age = 0.0f;
    float lifetime = 1.25f;
    float rotation = 0.0f;
};

struct PurrSparkle {
    Pt position;
    Pt velocity;
    float age = 0.0f;
    float lifetime = 0.9f;
    bool isSleepZ = false;
    std::wstring note;   // drawn as text when set: ♪ ♫ while wearing AirPods, ♥ when a friend pets this cat
};

class CatPhysics {
public:
    static constexpr float CanvasWidth  = 360.0f;
    static constexpr float CanvasHeight = 320.0f;
    static constexpr Pt SeatAnchor      = { 184.0f, 226.0f };
    static constexpr Pt LeftPawRest     = { 164.0f, 235.0f };
    static constexpr Pt RightPawRest    = { 204.0f, 235.0f };
    static constexpr Pt HindFootRest    = { 214.0f, 234.0f };
    static constexpr Pt MouseBaseCenter = { 86.0f, 238.0f };   // close to the cat, so the arm on it stays short

    Spring2D leftPaw{LeftPawRest};
    Spring2D rightPaw{RightPawRest};
    Spring2D hindFoot{HindFootRest};
    Spring1D hindFootActive{0.0f};

    Spring1D bodyShiftX{0.0f};
    Spring1D bodyTilt{0.0f};
    Spring1D bodySquash{1.0f};
    Spring1D headTilt{0.0f};
    Spring1D headYaw{0.0f};
    Spring1D headPitch{0.0f};
    Spring1D headOffsetY{0.0f};
    Spring1D earFold{0.0f};
    Spring1D earTwitch{0.0f};

    Spring2D eyeGaze{{0.0f, 0.0f}};
    Spring1D pupilScale{1.0f};
    Spring1D huntIntensity{0.0f};
    Spring2D mouseOffset{{0.0f, 0.0f}};
    Spring1D mousePressLeft{0.0f};
    Spring1D mousePressRight{0.0f};

    bool leftPawOnMouse = false;
    bool leftPawTyping = false;
    bool rightPawTyping = false;

    std::unordered_map<PhysicalKey, float> keyGlow;
    std::vector<FloatingKeycap> floatingKeycaps;
    std::vector<PurrSparkle> sparkles;

    float time = 0.0f;
    float tailPhase = 0.0f;

    float petHeadIntensity = 0.0f;
    float petBodyIntensity = 0.0f;
    int totalPetSessions = 0;
    float sleepiness = 0.0f;

    // Grumpy tail (same as macOS): keep touching the tail for 3 s and the cat gets grumpy. First the tail
    // flicks faster (a warning), from 1.5 s the ears flatten, the eyes narrow and a 💢 appears, from 2 s the
    // tail lashes even faster (the last warning), and at 3 s the tail tucks out of sight for 6 s. While
    // grumpy, petting doesn't make it close its eyes, but calms it down faster.
    static constexpr double GrumpyAnnoyedAfter = 1.5;
    static constexpr double GrumpyLastWarningAfter = 2.0;
    static constexpr double GrumpyAfter = 3.0;
    static constexpr double GrumpyDuration = 6.0;
    /// Seconds of grumpiness each second of petting takes away (on top of time passing).
    static constexpr double GrumpyPetCalming = 2.0;
    /// 0…1: how hard the tail lashes (about half for the warning, all of it for the last warning).
    float tailLash = 0.0f;
    /// 0…1: flattened ears, narrowed eyes and the 💢.
    float angerLevel = 0.0f;
    /// 0 = tail out, 1 = tucked out of sight.
    float tailTuck = 0.0f;
    bool isGrumpy() const { return nowSeconds() < grumpyUntil_; }

    // Idle life (same as macOS). While you're away, each pause gets one roll 15–28 s in: a ball of yarn (10%), a
    // mosquito (5%) or one of the five ways it grooms itself (15% together, 3% each), never two of them. 5–15 s before
    // the cat dozes off it may yawn: the longer you've worked since your last break, the more likely (yawnChance). It
    // dozes off 60 s after your last input (or the game of yarn). After 30–40 minutes asleep it wakes up: a stretch and a
    // big yawn, then it looks around for a minute (the same rolls again) and dozes off again. Any key, mouse move or
    // petting ends all of it at once.
    static constexpr double NapWakeMin = 1800.0, NapWakeMax = 2400.0;
    static constexpr double WakeUpDuration = 3.5;       // stretch, then yawn, then eyes open
    static constexpr double LookAroundDuration = 60.0;
    static constexpr float YarnChanceWhenIdle = 0.1f, MosquitoChanceWhenIdle = 0.05f, GroomChanceWhenIdle = 0.15f;
    static constexpr float YawnBeforeDozeMin = 5.0f, YawnBeforeDozeMax = 15.0f;   // how long before dozing off
    static constexpr float IdleYawnDuration = 1.9f;
    /// After a yawn, none for this long: a tired cat doesn't yawn in every pause.
    static constexpr double YawnRest = 20.0 * 60.0;
    /// The cat dozes off this long after your last input (or the last game of yarn).
    static constexpr double DozeDelay = 60.0;
    static constexpr float YarnRadius = 10.5f, YarnY = 230.0f, YarnOffstageX = 378.0f, YarnPlayDuration = 7.7f;
    struct YarnBall {
        bool active = false;
        float x = YarnOffstageX;
        float spin = 0.0f;          // radians, from rolling
        float age = 0.0f;
        bool escaping = false;      // you came back: it rolls away
        float escapeFrom = 0.0f, escapeAge = 0.0f;
        bool demo = false;
    };
    YarnBall yarn;
    /// 0…1 poses of the wake-up, and of playing (the tail lifts out of the batting paw's way).
    float stretchLevel = 0.0f, yawnLevel = 0.0f, playLevel = 0.0f;
    bool isYawning() const { return yawnLevel > 0.3f; }
    bool isPlayingYarn() const { return yarn.active && !yarn.escaping; }
    /// Set by the app: a Claude Code or break bubble is on screen (no yarn then).
    bool bubblesShowing = false;
    /// Set by the app: how long you've worked since your last break (the break reminder's clock).
    double workedHours = 0.0;
    /// 10% when you've just started, 20% more for each hour of work, 50% at most.
    float yawnChance() const { return (float)std::min(0.5, 0.1 + 0.2 * workedHours); }

    /// The grooming session going on (groom::Plan), and how far into it the cat is.
    struct Grooming {
        bool active = false;
        groom::Plan plan;
        float age = 0.0f;
    };
    Grooming grooming;
    groom::Pose groomPose;
    /// 0…1: how far the eyes are closed for grooming.
    float groomEyeClosure() const { return std::clamp(groomEyes_.value, 0.0f, 1.0f); }
    /// 0…1: how far a paw is raised to groom.
    float groomRaise(bool isLeft) const { return (groomPose.side < 0.0f) == isLeft ? groomPose.raise : 0.0f; }
    /// How much more an ear is folded, under the paw that wipes over it.
    float groomEarPress(bool isLeft) const { return (groomPose.side < 0.0f) == isLeft ? groomEar_.value : 0.0f; }

    /// If the cat is still grooming, it gets out of that pose first (updateGrooming).
    void startGrooming(groom::Plan plan) { grooming = { true, std::move(plan), 0.0f }; }

    /// The tip of the tongue: it lies on the fur it licks (the paw, or a spot on the chest) and is drawn along it, while
    /// the head moves up ahead of it.
    Pt groomTongueTip() const {
        const Pt mouth = mouthCanvasPoint();
        const float side = groomPose.side;
        Pt fur;
        if (groomPose.raise > 0.0f) {
            const Pt paw = side < 0.0f ? leftPaw.point() : rightPaw.point();
            fur = { paw.x - side * 3.0f, paw.y - 5.5f - groomPose.stroke * 2.0f };
        } else {
            fur = { SeatAnchor.x + bodyShiftX.value + side * (11.0f + groomPose.spot * 3.0f), 192.0f - groomPose.stroke * 9.0f };
        }
        const float dx = fur.x - mouth.x, dy = fur.y - mouth.y, length = std::max(0.001f, std::hypot(dx, dy));
        const float reach = std::min(12.0f, length) / length * groomPose.tongue;
        return { mouth.x + dx * reach, mouth.y + dy * reach };
    }

    /// The cat at one moment of a grooming session, for a still picture.
    void setGroomingPicture(const groom::Plan& plan, float age) {
        const groom::Pose g = plan.pose(age);
        groomPose = g;
        groomEyes_.value = g.eyes; groomEar_.value = g.ear;
        headYaw.value = g.side * g.yaw; headPitch.value = g.pitch; headTilt.value = g.side * g.tilt; headOffsetY.value = g.drop;
        bodyShiftX.value = g.side * g.lean; bodyTilt.value = g.side * g.lean * 0.005f; bodySquash.value = 1.0f - 0.055f * g.hunch;
        earFold.value = 0.25f;
        if (g.raise <= 0.0f) return;
        const Pt paw = groomPawPoint();
        Spring2D& raised = g.side < 0.0f ? leftPaw : rightPaw;
        raised.x.value = paw.x; raised.y.value = paw.y;
    }

    float effectiveEyeClosure() const {
        float petClose = std::max(petHeadIntensity, petBodyIntensity * 0.62f);
        float sleepClose = sleepiness * 0.92f;
        return std::min(1.0f, std::max(std::max(blinkProgress_, coverLevel), std::max(petClose, std::max(std::max(sleepClose, wakeDrowsy_ * 0.92f), angerLevel * 0.42f))));
    }

    bool isHappyClosedEyes() const { return petHeadIntensity > 0.45f || isCheering(); }

    // Claude Code reactions (same as macOS): a "done" cheer, and waving while a session waits for you.
    bool wantsAttention = false;
    bool isCheering() const { return cheerClock_ - cheerStart_ < 1.15; }

    // Mosquito (same as macOS): buzzes in from the left, circles the head, dodges two swats, leaves right.
    struct Mosquito {
        bool active = false;
        float age = 0.0f;
        Pt position = { 0.0f, 0.0f };
        Pt anchor = { 0.0f, 0.0f };       // head centre when it arrived
        Pt dodge = { 0.0f, 0.0f };
        Pt dodgeVelocity = { 0.0f, 0.0f };
        bool fleeing = false;              // the owner woke up: it zips away early
        float fleeAge = 0.0f;
        Pt fleeFrom = { 0.0f, 0.0f };
        bool facingLeft = false;
        float tilt = 0.0f;
    };
    Mosquito mosquito;
    float mosquitoDisturb = 0.0f;          // 0 = not bothered, 1 = fully bothered (the head follows it)
    /// The paw striking at the mosquito right now, for the renderer (that paw shows its palm): -1 = none,
    /// 0 = right, 1 = left.
    int swattingPaw() const { return swatStart_ >= 0.0f && mosquito.active ? (swatIsLeft_ ? 1 : 0) : -1; }
    static constexpr float MosquitoFlight = 6.6f;
    static constexpr float MosquitoSwatAges[2] = { 2.88f, 3.88f };
    static constexpr float MosquitoSwatDuration = 0.42f;

    // Demos (Settings › Fun): show a habit on demand. Each one ends the demo before it (endDemo).

    /// Ten quick keys, one after the other.
    void demoTyping(double at = -1.0) {
        demoTypingStart_ = at >= 0.0 ? at : nowSeconds();
        endDemo(demoTypingStart_);
        demoTyped_ = 0;
    }

    /// Three keys held at once for a moment: one under each paw, and the hind foot on the third.
    void demoFoot(const CatSettings& settings, double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        endDemo(now);
        demoKeys_ = { PhysicalKey::A, PhysicalKey::D, PhysicalKey::J };
        demoActiveKeys_ = std::unordered_set<PhysicalKey>(demoKeys_.begin(), demoKeys_.end());
        for (PhysicalKey k : demoKeys_) triggerKeyDown(k, settings, now);
        demoKeysUntil_ = now + 1.6;
    }

    /// About 2.5 seconds of stroking the cat's head, so it closes its eyes.
    void demoPetting(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        endDemo(now);
        demoPetStart_ = now;
    }

    /// Headphones "connected" and music playing for a moment: the AirPods go in, stay for 3 seconds, and
    /// come out again (unless real headphones are connected).
    void demoEarbuds(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        if (now < demoEarbudsUntil_ || isEarbudGesture()) return;   // already on
        endDemo(now);
        demoEarbudsUntil_ = now + EarbudPutOnDuration + 3.0;
    }

    /// A ball of yarn rolls in now.
    void demoYarn(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        if (isPlayingYarn()) return;   // already on: starting over would make the ball jump
        endDemo(now);
        startYarn(now, true);
    }

    /// Each press shows the next of the five ways it grooms itself.
    void demoGrooming(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        endDemo(now);
        startGrooming(groom::Plan::random((groom::Move)groomDemo_, rng()));
        groomDemo_ = (groomDemo_ + 1) % groom::MoveCount;
        idleDemoUntil_ = now + 1.0 + grooming.plan.duration();   // 1: it waits for the habit before it to fade
    }

    /// The yawn before dozing off. It doesn't count for YawnRest, so a real one can still come.
    void demoYawn(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        if (now < idleYawnStart_ + IdleYawnDuration) return;   // already on
        endDemo(now);
        idleYawnStart_ = now;
        idleDemoUntil_ = now + IdleYawnDuration;
    }

    /// A quick nap, then the cat wakes up (stretch and yawn) and looks around for a few seconds.
    void demoWakeUp(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        if (now < demoNapUntil_ || now < wakeStart_ + WakeUpDuration) return;   // already on
        endDemo(now);
        demoNapUntil_ = now + 1.8;
        idleDemoUntil_ = demoNapUntil_ + WakeUpDuration + 5.0;
    }

    /// As if the tail were touched for 3 seconds: warning, last warning, then grumpy.
    void demoGrumpyTail(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        endDemo(now);
        tailTouchStart_ = now;
        lastTailTouch_ = now;
        demoTailUntil_ = now + GrumpyAfter + 0.1;
    }

    /// The pointer moved over the tail. A pause longer than a stroke gap starts the 3 seconds over.
    void registerTailTouch(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        if (now < grumpyUntil_) return;
        if (now - lastTailTouch_ > PetStrokeGap) tailTouchStart_ = now;
        lastTailTouch_ = now;
        sleepiness = 0.0f;
    }

    /// How long the tail has been touched without a break, or -1 while it isn't (or the cat is already grumpy).
    double tailTouchHeld(double at = -1.0) const {
        double now = at >= 0.0 ? at : nowSeconds();
        if (tailTouchStart_ <= 0.0 || now < grumpyUntil_ || now - lastTailTouch_ > PetStrokeGap) return -1.0;
        return now - tailTouchStart_;
    }

    /// A friend is touching this cat's tail from their screen (Cat Link), `held` seconds so far. The count follows
    /// theirs, so a network pause only delays the grumpy moment and never starts it over.
    void registerRemoteTailTouch(double held, double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        if (now < grumpyUntil_) return;
        double start = now - std::max(0.0, held);
        if (tailTouchStart_ <= 0.0 || now - lastTailTouch_ > PetStrokeGap || start < tailTouchStart_) tailTouchStart_ = start;
        lastTailTouch_ = now;
        sleepiness = 0.0f;
    }

    /// Settings demo: a mosquito visits now (moving the mouse doesn't send it away).
    void summonMosquito(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        if (mosquito.active && !mosquito.fleeing) return;   // already on: starting over would make it jump
        endDemo(now);
        startMosquito();
        idleDemoUntil_ = now + MosquitoFlight + 0.5;
    }

    static Pt mosquitoPath(float t, Pt hc) {
        const float pi = 3.14159265f;
        Pt start = { -14.0f, hc.y - 58.0f }, exit = { 374.0f, hc.y - 82.0f };
        Pt c = { hc.x, hc.y - 24.0f };
        auto orbit = [&](float a) { return Pt{ c.x + std::cos(a) * 80.0f, c.y + std::sin(a) * 34.0f }; };
        auto lerp = [](Pt p, Pt q, float u) { return Pt{ p.x + (q.x - p.x) * u, p.y + (q.y - p.y) * u }; };
        float a0 = pi, a1 = pi + 2.0f * pi * 1.4f;
        Pt base;
        if (t < 2.0f) base = lerp(start, orbit(a0), smoothstep(0.0f, 1.0f, t / 2.0f));
        else if (t < 4.8f) base = orbit(a0 + (a1 - a0) * (t - 2.0f) / 2.8f);
        else { float u = std::min(1.0f, (t - 4.8f) / 1.8f); base = lerp(orbit(a1), exit, u * u); }
        return { base.x + std::sin(t * 13.0f) * 2.2f, base.y + std::sin(t * 9.3f) * 3.4f };
    }

    /// A Claude Code session finished: two happy hops with ^^ eyes and two sparkles.
    void cheer() {
        cheerStart_ = cheerClock_;
        cheerHopsDone_ = 0;
        sleepiness = 0.0f;
        Pt hc = headCenter();
        for (float dx : { -34.0f, 30.0f }) {
            PurrSparkle sp;
            sp.position = { hc.x + dx, hc.y - 40.0f };
            sp.velocity = { dx * 0.5f, -26.0f };
            sp.lifetime = 1.2f;
            sparkles.push_back(sp);
        }
    }
    bool isBlissfulSquint() const { return petBodyIntensity > 0.35f && !isHappyClosedEyes(); }

    // Password fields: covering its eyes (same as macOS).
    /// Set by the app while a password field has focus (UI Automation). The cat then ignores every key (no
    /// paw on the key, no glow, no bubble), so nothing on screen hints at what's typed, and it covers its
    /// eyes with both paws.
    bool passwordFocused = false;
    /// 0..1: both paws over the eyes.
    float coverLevel = 0.0f;
    /// The paws come down after this long (keys stay hidden for as long as the field has focus).
    static constexpr double CoverEyesMaxDuration = 60.0;
    bool hidesKeys() const { return passwordFocused; }

    /// The cat covers its eyes for a few seconds.
    void demoCoverEyes(double at = -1.0) {
        double now = at >= 0.0 ? at : nowSeconds();
        endDemo(now);
        coverDemoUntil_ = now + 3.5;
        earTwitch.velocity += 14.0f;
    }

    /// Where a paw rests while covering: on the inner half of its eye, so the closed eye peeks out beside it.
    Pt coverPawPoint(bool isLeft) const {
        Pt e = eyeCanvasPoint(isLeft);
        return { e.x + (isLeft ? 2.0f : -2.0f), e.y + 1.5f };
    }

    /// Canvas point at the middle of an eye, as CatRenderer::drawEye3D places it.
    Pt eyeCanvasPoint(bool isLeft) const { return headCanvasPoint(isLeft ? -17.2f : 17.2f, -2.0f, 27.5f); }

    /// Canvas point just under the mouth, where the tongue comes out.
    Pt mouthCanvasPoint() const { return headCanvasPoint(0.0f, 13.0f, 29.0f); }

    /// Canvas point of a spot on the head (head-local 3D), following its turn, nod and tilt.
    Pt headCanvasPoint(float x, float y, float z) const {
        const Pt p = project3D(x, y, z, headYaw.value * 0.50f, headPitch.value * 0.36f), hc = headCenter();
        const float c = std::cos(headTilt.value), s = std::sin(headTilt.value);
        return { hc.x + p.x * c - p.y * s, hc.y + p.x * s + p.y * c };
    }

    // Petting must be deliberate: ~1 s of stroking (and some distance) before the cat reacts.
    static constexpr double PetEngageDuration = 1.0;
    static constexpr float PetEngageDistance = 60.0f;
    static constexpr double PetStrokeGap = 0.6;      // a longer pause starts a new stroke
    // Hunting eyes only after sustained fast movement (brief slowdowns don't reset the timer).
    static constexpr double HuntArmDuration = 0.8;
    static constexpr double HuntGap = 0.25;
    static constexpr double ScrollHoldDuration = 0.35;

    // Scroll wheel paw
    Spring1D scrollReach{0.0f};
    float wheelPhase = 0.0f;

    // AirPods: the sound output switched to headphones -> both paws put AirPods in the ears.
    enum class EarbudPhase { Off, PuttingOn, On, TakingOff };
    struct EarbudPose { float inEar; float scale; float alpha; };   // inEar: 0 = held in the paw, 1 = in the ear
    struct EarPoint { float x, y, z; };
    struct EarCorners { EarPoint inner, outer, tip; float angle; };
    static constexpr double EarbudPutOnDuration = 1.3;
    static constexpr double EarbudTakeOffDuration = 1.15;
    static constexpr float EarbudStemAngle = 0.75f;
    EarbudPhase earbudPhase = EarbudPhase::Off;
    float earbudProgress = 0.0f;
    bool headphonesPlaying = false;

    void triggerScroll(float delta, const CatSettings& settings) {
        if (delta == 0.0f) return;
        sleepiness = 0.0f;
        double now = nowSeconds();
        if (now - lastScrollTime_ > 0.6 && settings.showMouseBadges) {
            Pt pt = { MouseBaseCenter.x + mouseOffset.point().x, MouseBaseCenter.y + mouseOffset.point().y - 6.0f };
            spawnFloatingKeycap(Loc::wheel(), pt, now);   // 滚轮
        }
        lastScrollTime_ = now;
        wheelPhase += std::clamp(delta * 0.25f, -1.1f, 1.1f);
        float step = std::min(0.55f, 0.12f + std::fabs(delta) * 0.05f);
        scrollStrokePhase_ += delta > 0.0f ? step : -step;
    }

    /// The sound output switched to headphones (true) or back to speakers. `animated` = false at launch.
    void setHeadphonesConnected(bool connected, bool animated, const CatSettings& settings) {
        headphonesConnected_ = connected;
        if (!animated) {
            earbudPhase = connected && settings.earbudAnimation ? EarbudPhase::On : EarbudPhase::Off;
            earbudProgress = 0.0f;
        }
    }

    bool isEarbudGesture() const { return earbudPhase == EarbudPhase::PuttingOn || earbudPhase == EarbudPhase::TakingOff; }

    /// Where the AirPods are drawn, or false when the cat has none.
    bool earbudPose(EarbudPose& out) const {
        float u = earbudProgress;
        switch (earbudPhase) {
            case EarbudPhase::Off: return false;
            case EarbudPhase::On: out = { 1.0f, 1.0f, 1.0f }; return true;
            case EarbudPhase::PuttingOn: {
                float pop = u < 0.16f ? easeOutBack(u / 0.16f) : 1.0f;
                out = { smoothstep(0.40f, 0.52f, u), pop, std::min(1.0f, u / 0.06f) };
                return true;
            }
            case EarbudPhase::TakingOff: {
                float away = 1.0f - smoothstep(0.62f, 0.88f, u);
                out = { 1.0f - smoothstep(0.34f, 0.46f, u), 0.35f + away * 0.65f, away };
                return true;
            }
        }
        return false;
    }

    Pt headCenter() const {
        float breath = std::sin(time * 2.1f) * 1.6f;
        return { SeatAnchor.x + bodyShiftX.value + bodyTilt.value * 36.0f + headYaw.value * 7.5f,
                 126.0f + headOffsetY.value + headPitch.value * 4.8f + breath * 1.1f };
    }

    /// Head-local 3D ear corners before projection, plus the ear's lean (shared with the renderer).
    /// `flat` (0…1): grumpy "airplane ears", turned back and out, so from the front they look shorter and
    /// point sideways.
    static EarCorners earCorners(bool isLeft, float fold, float twitch, float flat = 0.0f) {
        float sign = isLeft ? -1.0f : 1.0f;
        float angle = sign * (0.06f + fold * 0.34f + flat * 0.62f) + twitch;
        float length = 32.0f * (1.0f - 0.42f * flat);
        return { { sign * 9.0f, -16.0f + flat * 2.0f, 0.0f }, { sign * 35.0f, -5.0f + flat * 1.5f, -2.0f },
                 { sign * 24.5f + std::sin(angle) * length, -20.0f - std::cos(angle) * length, -3.0f - flat * 10.0f }, angle };
    }

    EarCorners earCornersNow(bool isLeft) const {
        float twitch = earTwitch.value * 0.045f;
        const float press = groomEarPress(isLeft);   // the paw washing over this ear
        return earCorners(isLeft, earFold.value + press * 0.8f, isLeft ? twitch : -twitch,
                          std::clamp(std::max(angerLevel, press * 0.4f), 0.0f, 1.0f));
    }

    /// 2.5D projection on the head sphere (same as the renderer), also returning depth.
    static Pt project3D(float x, float y, float z, float yawRad, float pitchRad, float* depth = nullptr) {
        float cy = std::cos(yawRad), sy = std::sin(yawRad);
        float x1 = x * cy + z * sy;
        float z1 = -x * sy + z * cy;
        float cp = std::cos(pitchRad), sp = std::sin(pitchRad);
        if (depth) *depth = -y * sp + z1 * cp;
        return { x1, y * cp + z1 * sp };
    }

    /// Canvas point of an AirPod: a fixed blend of the ear's corners, so it stays in the ear as it folds.
    Pt earbudAnchor(bool isLeft, float* depth = nullptr) const {
        EarCorners e = earCornersNow(isLeft);
        const float wi = 0.30f, wo = 0.216f, wt = 0.484f;
        Pt p = project3D(wi * e.inner.x + wo * e.outer.x + wt * e.tip.x,
                         wi * e.inner.y + wo * e.outer.y + wt * e.tip.y,
                         wi * e.inner.z + wo * e.outer.z + wt * e.tip.z,
                         headYaw.value * 0.50f, headPitch.value * 0.36f, depth);
        float c = std::cos(headTilt.value), s = std::sin(headTilt.value);
        Pt hc = headCenter();
        return { hc.x + p.x * c - p.y * s, hc.y + p.x * s + p.y * c };
    }

    float earbudLean(bool isLeft) const { return earCornersNow(isLeft).angle - (isLeft ? -0.06f : 0.06f); }

    /// An AirPod held in a paw sits at the paw's inner top (the arm stays clear of the eyes).
    static Pt earbudHoldOffset(bool isLeft) { return { isLeft ? 8.0f : -8.0f, -5.0f }; }

    /// A small floating symbol above the head (♥ when a friend pets this cat from afar).
    void spawnFloatingNote(const std::wstring& note) {
        Pt hc = headCenter();
        PurrSparkle sp;
        sp.position = { hc.x + randRange(-30.0f, 22.0f), hc.y - 58.0f };
        sp.velocity = { randRange(-8.0f, 8.0f), -22.0f };
        sp.lifetime = 1.6f;
        sp.note = note;
        sparkles.push_back(sp);
    }

    static float smoothstep(float a, float b, float x) {
        float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
    static float easeOutBack(float x) {
        float t = std::clamp(x, 0.0f, 1.0f) - 1.0f;
        return 1.0f + 2.4f * t * t * t + 1.4f * t * t;
    }

    void triggerKeyDown(PhysicalKey key, const CatSettings& settings, double at = -1.0) {
        if (hidesKeys()) return;   // a password field: the cat doesn't see which key
        double now = at >= 0.0 ? at : nowSeconds();
        PhysicalKey vk = visualKeyOf(key);
        keyGlow[vk] = 1.0f;

        Pt pt = KeyboardLayout::canvasPointForKey(vk);
        hasLastTypedPoint_ = true;
        lastTypedPoint_ = pt;

        if (prefersViewerLeftPaw(key)) {
            recentLeftKey_ = vk;
            recentLeftTime_ = now;
            leftPaw.y.velocity -= 180.0f;
        } else {
            recentRightKey_ = vk;
            recentRightTime_ = now;
            rightPaw.y.velocity -= 180.0f;
        }

        bodySquash.velocity -= 1.3f;
        earTwitch.velocity += (prefersViewerLeftPaw(key) ? -3.8f : 3.8f);
        headTilt.velocity += (prefersViewerLeftPaw(key) ? -1.4f : 1.4f);
        pupilScale.target = 1.16f;
        sleepiness = 0.0f;

        if (settings.showKeyBadges) {
            spawnFloatingKeycap(keyBadgeLabel(key), pt, now);
        }
    }

    void triggerMouseClick(int button, bool isDown, const CatSettings& settings) {
        sleepiness = 0.0f;
        if (isDown) {
            double now = nowSeconds();
            if (button == 0) {
                mousePressLeft.target = 1.0f;
                leftPaw.y.velocity += 130.0f;
            } else {
                mousePressRight.target = 1.0f;
                leftPaw.y.velocity += 110.0f;
            }
            pupilScale.target = 1.12f;
            earTwitch.velocity -= 2.2f;
            if (settings.showMouseBadges) {
                std::wstring lbl = (button == 0) ? Loc::left() : (button == 1 ? Loc::right() : Loc::middle());
                Pt pt = { MouseBaseCenter.x + mouseOffset.point().x, MouseBaseCenter.y + mouseOffset.point().y - 6.0f };
                spawnFloatingKeycap(lbl, pt, now);
            }
        } else {
            if (button == 0) mousePressLeft.target = 0.0f;
            else mousePressRight.target = 0.0f;
        }
    }

    void registerPetStroke(Pt canvasPoint, float delta, bool isHead, const CatSettings& settings, double at = -1.0) {
        if (!settings.petInteraction) return;
        double now = at >= 0.0 ? at : nowSeconds();
        if (now < grumpyUntil_) {
            // Grumpy: no happy eyes, but petting calms it down faster (~280 points of stroking a second).
            grumpyUntil_ -= (double)delta / 280.0 * GrumpyPetCalming;
            return;
        }

        // Petting must be deliberate: a cursor just passing over the cat shouldn't count.
        // A pause longer than the stroke gap starts a new stroke.
        if (now - lastStrokeTime_ > PetStrokeGap) {
            petStrokeStartTime_ = now;
            if (!isCurrentlyPetting_) petStrokeAccum_ = 0.0f;
        }
        lastStrokeTime_ = now;
        petStrokeAccum_ += delta;
        if (!isCurrentlyPetting_) {
            if (now - petStrokeStartTime_ < PetEngageDuration || petStrokeAccum_ < PetEngageDistance) return;
            isCurrentlyPetting_ = true;
            totalPetSessions++;
        }

        lastPetTime_ = now;
        sleepiness = 0.0f;

        float energy = std::min(delta / 26.0f, 0.35f);
        if (isHead) {
            petHeadIntensity = std::min(1.0f, petHeadIntensity + energy + 0.08f);
            petBodyIntensity = std::max(petBodyIntensity, petHeadIntensity * 0.6f);
        } else {
            petBodyIntensity = std::min(1.0f, petBodyIntensity + energy + 0.07f);
        }

        float dx = (canvasPoint.x - SeatAnchor.x) / 60.0f;
        headTilt.target = std::clamp(dx * 0.16f, -0.18f, 0.18f);
        headOffsetY.velocity += 18.0f;
    }

    // ---- How often to draw ----

    /// How often the cat needs drawing now: Full while you use the computer or anything moves quickly, Asleep while
    /// it sleeps, Gentle for the slow idle life (breathing, tail sway, an idle glance).
    FramePace framePace(double now) const {
        if (inputHeld_ || now - lastInputTime_ < 1.0 || now - lastScrollTime_ < 1.0) return FramePace::Full;
        // Sleep Zs and music notes drift slowly (about 20 points a second), so they don't need full rate: music
        // in headphones would otherwise keep it up as long as it plays.
        if (!keyGlow.empty() || !floatingKeycaps.empty()) return FramePace::Full;
        for (const auto& s : sparkles) if (!s.isSleepZ && s.note.empty()) return FramePace::Full;
        if (isBlinking_ || yarn.active || mosquito.active || grooming.active || groomPose.level > 0.01f || groomEyeClosure() > 0.01f || isCheering() || isEarbudGesture() || tailTouchStart_ > 0.0
            || now < grumpyUntil_ || angerLevel > 0.01f || tailWarning_ > 0
            || petHeadIntensity > 0.01f || petBodyIntensity > 0.01f) return FramePace::Full;
        if (fastestMotion() > GentleMotion) return FramePace::Full;
        return sleepiness > 0.9f ? FramePace::Asleep : FramePace::Gentle;
    }

    /// One movement step. It reads `engine`, which the caller polls once per drawn frame; `clock` is this step's
    /// moment when a frame takes several steps (default: now).
    void step(float rawDt, const RECT& windowRect, InputEngine& engine, const CatSettings& settings, double clock = -1.0) {
        float dt = std::min(rawDt, 1.0f / 25.0f);
        time += dt;

        double now = clock >= 0.0 ? clock : nowSeconds();
        while (demoTyped_ < std::size(DemoTypingKeys) && now >= demoTypingStart_ + demoTyped_ * 0.13)   // the typing demo
            triggerKeyDown(DemoTypingKeys[demoTyped_++], settings, now);
        const bool demoKeysHeld = now < demoKeysUntil_;   // the foot's demo is "holding" keys
        const auto& activeKeys = hidesKeys() ? noKeys_ : (demoKeysHeld ? demoActiveKeys_ : engine.activeKeys);
        const auto& orderedKeys = hidesKeys() ? noKeyOrder_ : (demoKeysHeld ? demoKeys_ : engine.pressedOrder);
        if (demoPetStart_ > 0.0) {   // the petting demo strokes the head back and forth for 2.5 s
            double t = now - demoPetStart_;
            if (t > 2.5) demoPetStart_ = 0.0;
            else registerPetStroke({ 184.0f + 26.0f * (float)std::sin(t * 9.0), 118.0f }, 280.0f * dt, true, settings, now);
        }

        // 1. Petting decay & sparkles
        if (now - lastPetTime_ > 0.28) {
            petHeadIntensity = std::max(0.0f, petHeadIntensity - dt * 1.4f);
            petBodyIntensity = std::max(0.0f, petBodyIntensity - dt * 1.2f);
            if (petHeadIntensity < 0.05f && petBodyIntensity < 0.05f) {
                // Progress toward the next session is reset in registerPetStroke (after a pause),
                // not here: this runs every frame before petting engages.
                isCurrentlyPetting_ = false;
            }
        } else if (petHeadIntensity > 0.55f || petBodyIntensity > 0.55f) {
            petSparkleCooldown_ -= dt;
            if (petSparkleCooldown_ <= 0.0f) {
                petSparkleCooldown_ = 0.42f;
                sparkles.push_back({
                    { SeatAnchor.x + randRange(-44.0f, 44.0f), 88.0f + randRange(-14.0f, 18.0f) },
                    { randRange(-10.0f, 10.0f), -24.0f },
                    0.0f, 0.9f, false
                });
            }
        }

        // 2. Sleepy idle detection
        double lastAny = std::max(engine.lastKeyActivityTime, std::max(engine.lastMouseMoveTime, lastPetTime_));
        lastInputTime_ = lastAny;
        inputHeld_ = !activeKeys.empty() || engine.leftMouseDown || engine.rightMouseDown;
        updateIdleLife(now, dt, lastAny, !activeKeys.empty(), settings.mosquitoVisits);
        bool demoSleep = now < demoNapUntil_;
        // Dozing starts 60 s after the last input or the last game of yarn (playing resets the clock), not while a
        // mosquito is around or it grooms itself, and not before the cat is done waking up.
        double dozeFrom = std::max(lastAny + DozeDelay, std::max(awakeUntil_, std::max(yarnEnd_ > 0.0 ? yarnEnd_ + DozeDelay : 0.0,
                                                                                  yarn.active || mosquito.active || grooming.active ? now + 1.0 : 0.0)));
        // A yawn of its own a little before dozing off (if this stretch rolled one, and nothing else is going on).
        if (yawnLead_ >= 0.0f && activeKeys.empty() && lastAny > 0.0 && now >= dozeFrom - yawnLead_) {
            yawnLead_ = -1.0f;
            if (!idleMomentBlocked() && now >= yawnAgainAt_) {
                idleYawnStart_ = now;
                yawnAgainAt_ = now + YawnRest;
            }
        }
        if ((activeKeys.empty() && lastAny > 0.0 && now > dozeFrom) || demoSleep) {
            float targetSleep = demoSleep ? 1.0f : std::min(1.0f, (float)((now - dozeFrom) / 35.0));
            sleepiness += (targetSleep - sleepiness) * dt * (demoSleep ? 3.0f : 1.5f);
            if (sleepiness > 0.8f) {
                sleepZCooldown_ -= dt;
                if (sleepZCooldown_ <= 0.0f) {
                    sleepZCooldown_ = 2.6f;
                    sparkles.push_back({ { SeatAnchor.x + 42.0f, 100.0f }, { 12.0f, -18.0f }, 0.0f, 1.1f, true });
                }
            }
        } else {
            sleepiness = std::max(0.0f, sleepiness - dt * 5.0f);
        }
        updateMosquito(dt);

        updateEarbudPhase(now, dt, settings);
        updateCoverEyes(now, dt);

        // 2b. Fast Mouse Movement -> Hunting Mode (big round boba pupils + low crouch!)
        float mouseSpeed = std::hypot(engine.mouseVelocity.x, engine.mouseVelocity.y);
        bool isFastMove = mouseSpeed > 460.0f && petHeadIntensity < 0.25f && petBodyIntensity < 0.25f;
        // Ordinary cursor moves across the screen easily exceed 460 px/s, so only sustained
        // fast waving counts: brief slowdowns (direction reversals) don't reset the timer.
        if (isFastMove) {
            if (now - lastFastMoveTime_ > HuntGap) fastMoveStartTime_ = now;
            lastFastMoveTime_ = now;
        }
        if (isFastMove && now - fastMoveStartTime_ >= HuntArmDuration) {
            float boost = std::min(1.0f, (mouseSpeed - 460.0f) / 1100.0f);
            huntIntensity.target = std::min(1.0f, huntIntensity.target + (0.45f + boost * 1.15f) * dt);
            sleepiness = 0.0f;
        } else {
            huntIntensity.target = std::max(0.0f, huntIntensity.target - dt * 0.65f);
        }
        // No hunting eyes while its tail is being touched or it's grumpy (the pointer moving over the tail is
        // fast, but it's being teased, not hunting).
        if (tailTouchStart_ > 0.0 || angerLevel > 0.05f || now < grumpyUntil_) {
            huntIntensity.target = 0.0f;
            huntIntensity.value = std::min(huntIntensity.value, std::max(0.0f, huntIntensity.value - dt * 4.0f));
        }
        huntIntensity.step(dt, 85.0f, 16.0f);
        float hunt = std::clamp(huntIntensity.value, 0.0f, 1.0f);

        // 3. Limb assignment (Left Paw, Right Paw, 3-Key Hind Foot!)
        constexpr double tapHoldWindow = 0.14;
        bool mouseRecent = (now - engine.lastMouseMoveTime < 2.2) || engine.leftMouseDown || engine.rightMouseDown;
        bool mouseActivelyUsed = (now - engine.lastMouseMoveTime < 0.75) || engine.leftMouseDown || engine.rightMouseDown;

        std::vector<PhysicalKey> leftCands, rightCands;
        for (PhysicalKey k : orderedKeys) {
            if (prefersViewerLeftPaw(k)) leftCands.push_back(k);
            else rightCands.push_back(k);
        }

        PhysicalKey leftKey = leftCands.empty() ? PhysicalKey::None : leftCands.back();
        PhysicalKey rightKey = rightCands.empty() ? PhysicalKey::None : rightCands.back();
        PhysicalKey footKey = PhysicalKey::None;

        if (leftKey == PhysicalKey::None && rightCands.size() >= 2 && !mouseActivelyUsed) {
            auto sorted = rightCands;
            std::sort(sorted.begin(), sorted.end(), [](PhysicalKey a, PhysicalKey b) {
                return KeyboardLayout::canvasPointForKey(a).x < KeyboardLayout::canvasPointForKey(b).x;
            });
            leftKey = sorted.front();
            rightKey = sorted.back();
        } else if (rightKey == PhysicalKey::None && leftCands.size() >= 2) {
            auto sorted = leftCands;
            std::sort(sorted.begin(), sorted.end(), [](PhysicalKey a, PhysicalKey b) {
                return KeyboardLayout::canvasPointForKey(a).x < KeyboardLayout::canvasPointForKey(b).x;
            });
            leftKey = sorted.front();
            rightKey = sorted.back();
        }

        if (settings.footEasterEgg) {
            if (orderedKeys.size() >= 3) {
                for (PhysicalKey k : orderedKeys) {
                    if (k != leftKey && k != rightKey) { footKey = k; break; }
                }
            } else if (mouseActivelyUsed && leftKey == PhysicalKey::None && rightCands.size() >= 2) {
                for (PhysicalKey k : rightCands) {
                    if (k != rightKey) { footKey = k; break; }
                }
            }
        }

        if (leftKey == PhysicalKey::None && recentLeftKey_ != PhysicalKey::None && now - recentLeftTime_ < tapHoldWindow) {
            leftKey = recentLeftKey_;
        }
        if (rightKey == PhysicalKey::None && recentRightKey_ != PhysicalKey::None && now - recentRightTime_ < tapHoldWindow) {
            rightKey = recentRightKey_;
        }

        // Subtle mini-mouse movement
        mouseOffset.setTarget({
            std::clamp(engine.mouseVelocity.x * 0.0045f, -5.5f, 5.5f),
            std::clamp(engine.mouseVelocity.y * 0.0045f, -4.5f, 4.5f)
        });
        mouseOffset.step(dt, 120.0f, 16.0f);
        mousePressLeft.step(dt, 400.0f, 24.0f);
        mousePressRight.step(dt, 400.0f, 24.0f);
        scrollReach.target = (now - lastScrollTime_ < ScrollHoldDuration) ? 1.0f : 0.0f;
        scrollReach.step(dt, 220.0f, 22.0f);

        Pt liveMouse = { MouseBaseCenter.x + mouseOffset.point().x, MouseBaseCenter.y + mouseOffset.point().y };

        if (leftKey != PhysicalKey::None) {
            leftPaw.setTarget(KeyboardLayout::canvasPointForKey(leftKey));
            leftPawTyping = true;
            leftPawOnMouse = false;
        } else if (mouseRecent && sleepiness < 0.3f) {
            // While scrolling, slide from the palm rest (+2, -3) forward onto the wheel and rub
            // back and forth along it. The wheel axis is the mouse's 0.22 rad tilt: (-0.22, 0.98).
            float reach = std::clamp(scrollReach.value, 0.0f, 1.0f);
            float stroke = std::sin(scrollStrokePhase_) * 3.2f * reach;
            leftPaw.setTarget({ liveMouse.x + 2.0f - reach * 3.0f - stroke * 0.22f,
                                liveMouse.y - 3.0f + reach * 5.0f + stroke * 0.98f });
            leftPawTyping = false;
            leftPawOnMouse = true;
        } else {
            leftPaw.setTarget(LeftPawRest);
            leftPawTyping = false;
            leftPawOnMouse = false;
        }

        if (rightKey != PhysicalKey::None) {
            rightPaw.setTarget(KeyboardLayout::canvasPointForKey(rightKey));
            rightPawTyping = true;
        } else {
            rightPaw.setTarget(RightPawRest);
            rightPawTyping = false;
        }

        // AirPods gesture: both paws rise beside the head, press the buds in (or pull them out), return.
        if (isEarbudGesture()) {
            float u = earbudProgress;
            bool putting = earbudPhase == EarbudPhase::PuttingOn;
            bool up = u < 0.56f;
            bool atEar = putting ? u >= 0.36f : u < 0.34f;
            for (int side = 0; side < 2; ++side) {
                bool isLeft = side == 0;
                float sign = isLeft ? -1.0f : 1.0f;
                Pt ear = earbudAnchor(isLeft);
                Pt off = earbudHoldOffset(isLeft);
                Pt hold = { ear.x - off.x, ear.y - off.y };
                Pt target = !up ? (isLeft ? LeftPawRest : RightPawRest)
                          : atEar ? hold : Pt{ hold.x + sign * 13.0f, hold.y + 9.0f };
                (isLeft ? leftPaw : rightPaw).setTarget(target);
            }
            leftPawTyping = rightPawTyping = leftPawOnMouse = false;
        }

        updateClaudeReactions(now, dt);
        applyMosquitoSwat();
        applyIdleLifePaws();
        applyGroomingPaw();
        applyCoverEyesPaws();

        if (footKey != PhysicalKey::None) {
            hindFoot.setTarget(KeyboardLayout::canvasPointForKey(footKey));
            hindFootActive.target = 1.0f;
        } else {
            hindFoot.setTarget(HindFootRest);
            hindFootActive.target = 0.0f;
        }

        leftPaw.step(dt, 360.0f, 24.0f);
        rightPaw.step(dt, 360.0f, 24.0f);
        hindFoot.step(dt, 320.0f, 22.0f);
        hindFootActive.step(dt, 260.0f, 22.0f);

        // 4. Body lean, squash & ear motion
        float targetShiftX = 0.0f, targetBodyTilt = 0.0f;
        if (leftPawOnMouse && !rightPawTyping) {
            targetShiftX = -10.0f;
            targetBodyTilt = -0.075f;
        } else if (leftPawOnMouse && rightPawTyping) {
            targetShiftX = -3.0f;
            targetBodyTilt = (rightPaw.point().x - 196.0f) * 0.0008f;
        } else if (leftPawTyping || rightPawTyping) {
            float avgX = ((leftPawTyping ? leftPaw.point().x : 184.0f) + (rightPawTyping ? rightPaw.point().x : 184.0f)) * 0.5f;
            targetShiftX = (avgX - 184.0f) * 0.14f;
            targetBodyTilt = (avgX - 184.0f) * 0.0011f;
        }
        bodyShiftX.target = std::clamp(targetShiftX, -16.0f, 16.0f);
        bodyTilt.target = std::clamp(targetBodyTilt, -0.12f, 0.12f);
        bodySquash.target = 1.0f - hunt * 0.11f;
        updateGrumpyTail(now, dt);
        headOffsetY.target = (leftPawTyping || rightPawTyping) ? 3.5f : (sleepiness * 5.0f + hunt * 10.5f);
        earFold.target = std::max(petHeadIntensity * 0.7f, petBodyIntensity * 0.45f) + sleepiness * 0.25f - hunt * 0.18f;
        earTwitch.target = 0.0f;
        if (stretchLevel > 0.001f || yawnLevel > 0.001f) {   // waking up: stretch low, then sit up for the yawn
            bodySquash.target -= 0.08f * stretchLevel;
            headOffsetY.target += 10.0f * stretchLevel - 4.0f * yawnLevel;
            earFold.target += 0.12f * stretchLevel + 0.3f * yawnLevel;
        }
        if (groomPose.level > 0.0f) {   // grooming: the head goes to the fur, the weight to the other leg, the shoulders round
            const groom::Pose& g = groomPose;
            headOffsetY.target += (g.drop - headOffsetY.target) * g.level;
            earFold.target += (0.25f - earFold.target) * g.level;
            bodyShiftX.target += (g.side * g.lean - bodyShiftX.target) * g.level;
            bodyTilt.target += (g.side * g.lean * 0.005f - bodyTilt.target) * g.level;
            bodySquash.target -= 0.055f * g.hunch * g.level;
        }
        if (isPlayingYarn()) {   // lean toward the ball, ears forward
            bodyShiftX.target = 7.0f;
            bodyTilt.target = 0.05f;
            earFold.target -= 0.12f;
        }

        bodyShiftX.step(dt, 140.0f, 18.0f);
        bodyTilt.step(dt, 140.0f, 18.0f);
        bodySquash.step(dt, 280.0f, 18.0f);
        headOffsetY.step(dt, 180.0f, 19.0f);
        earFold.step(dt, 120.0f, 16.0f);
        earTwitch.step(dt, 320.0f, 16.0f);

        // 5. 2.5D Head Turning (Yaw + Pitch) & Eye Tracking (Windows screen Y is top-down!)
        bool typingRecently = !activeKeys.empty() || (now - engine.lastKeyActivityTime < 0.65);
        bool mouseMovedRecently = (now - engine.lastMouseMoveTime < 1.2);
        Pt eyeOrigin = { SeatAnchor.x + bodyShiftX.value, 124.0f + headOffsetY.value };

        float winW = std::max(1.0f, (float)(windowRect.right - windowRect.left));
        float winScale = std::max(0.2f, winW / CanvasWidth);
        float headScreenX = (float)windowRect.left + eyeOrigin.x * winScale;
        float headScreenY = (float)windowRect.top  + eyeOrigin.y * winScale;

        float curDx = ((float)engine.lastCursorPos.x - headScreenX) / 290.0f;
        float curDy = ((float)engine.lastCursorPos.y - headScreenY) / 260.0f;
        float curMag = std::hypot(curDx, curDy);
        float clampedCur = std::min(1.0f, curMag);
        float cursorNX = curMag > 0.001f ? (curDx / curMag) * clampedCur : 0.0f;
        float cursorNY = curMag > 0.001f ? (curDy / curMag) * clampedCur : 0.0f;

        float lookX = cursorNX, lookY = cursorNY;
        if (typingRecently && !mouseMovedRecently && hasLastTypedPoint_) {
            lookX = std::clamp((lastTypedPoint_.x - eyeOrigin.x) / 95.0f, -0.85f, 0.85f);
            lookY = std::clamp((lastTypedPoint_.y - eyeOrigin.y) / 125.0f, -0.3f, 0.92f);
        } else if (typingRecently && mouseMovedRecently && hasLastTypedPoint_) {
            float kdx = std::clamp((lastTypedPoint_.x - eyeOrigin.x) / 95.0f, -0.85f, 0.85f);
            lookX = cursorNX * 0.72f + kdx * 0.28f;
            lookY = cursorNY * 0.72f + 0.25f;
        }

        if (sleepiness > 0.45f) {
            headYaw.target = 0.0f;
            headPitch.target = 0.45f * sleepiness;
        } else {
            headYaw.target = std::clamp(lookX, -1.0f, 1.0f);
            headPitch.target = std::clamp(lookY, -1.0f, 1.0f);
        }
        // Waiting on an approval: face the viewer when they aren't busy with the mouse or keys.
        bool facesViewer = wantsAttention && !typingRecently && !mouseMovedRecently;
        if (facesViewer) {
            headYaw.target = 0.0f;
            headPitch.target = -0.1f;
        }
        // Bothered by a mosquito: the head follows it.
        bool followsMosquito = mosquito.active && mosquitoDisturb > 0.25f;
        Pt mosquitoLook = { 0.0f, 0.0f };
        if (followsMosquito) {
            mosquitoLook = { std::clamp((mosquito.position.x - eyeOrigin.x) / 95.0f, -1.0f, 1.0f),
                             std::clamp((mosquito.position.y - eyeOrigin.y) / 110.0f, -1.0f, 1.0f) };
            headYaw.target = mosquitoLook.x;
            headPitch.target = mosquitoLook.y;
        }
        // Idle life: watching the ball of yarn, or looking around after a nap.
        Pt idleLookTarget = { 0.0f, 0.0f };
        bool hasIdleLook = !followsMosquito && !facesViewer && idleLook(now, eyeOrigin, idleLookTarget);
        if (hasIdleLook) {
            headYaw.target = idleLookTarget.x;
            headPitch.target = idleLookTarget.y;
        }
        if (stretchLevel > 0.001f || yawnLevel > 0.001f || wakeDrowsy_ > 0.001f) {
            // Waking up: head low for the stretch, thrown back for the yawn.
            headYaw.target = 0.0f;
            headPitch.target = 0.4f * stretchLevel - 0.45f * yawnLevel + 0.25f * wakeDrowsy_ * (1.0f - stretchLevel) * (1.0f - yawnLevel);
        }
        if (coverLevel > 0.001f) {
            // Covering its eyes: face forward, head bowed a little.
            headYaw.target *= 1.0f - coverLevel;
            headPitch.target += (0.22f - headPitch.target) * coverLevel;
        }
        headYaw.target += (groomPose.side * groomPose.yaw - headYaw.target) * groomPose.level;
        headPitch.target += (groomPose.pitch - headPitch.target) * groomPose.level;
        float headStiff = 88.0f + hunt * 75.0f + groomPose.level * 130.0f;   // quick enough to follow each lick
        float headDamp  = 14.5f + hunt * 4.5f + groomPose.level * 9.5f;
        headYaw.step(dt, headStiff, headDamp);
        headPitch.step(dt, headStiff, headDamp);

        if (now - lastPetTime_ > 0.28) {
            headTilt.target = bodyTilt.target * 0.45f + headYaw.value * (0.11f + hunt * 0.05f) - headYaw.value * headPitch.value * 0.04f;
        }
        headTilt.target += (groomPose.side * groomPose.tilt - headTilt.target) * groomPose.level;
        headTilt.step(dt, 130.0f, 16.0f);

        eyeGaze.setTarget(followsMosquito ? mosquitoLook : facesViewer ? Pt{ 0.0f, -0.05f }
                          : hasIdleLook ? Pt{ idleLookTarget.x * 0.9f, idleLookTarget.y * 0.85f } : Pt{ lookX * 0.88f, lookY * 0.85f });
        eyeGaze.step(dt, 210.0f + hunt * 80.0f, 21.0f);

        if (hindFootActive.value > 0.3f) {
            pupilScale.target = 1.24f;
        } else if (now - engine.lastKeyActivityTime > 0.45 && now - engine.lastMouseClickTime > 0.45) {
            pupilScale.target = 1.0f;
        }
        if (facesViewer) pupilScale.target = 1.18f;   // big hopeful eyes
        if (isPlayingYarn()) pupilScale.target = 1.28f;  // playful
        pupilScale.step(dt, 150.0f, 18.0f);

        // 6. Blinking (no blinking during locked-on hunting!)
        if (isBlinking_) {
            blinkTimer_ += dt;
            constexpr float blinkDur = 0.14f;
            if (blinkTimer_ >= blinkDur) {
                isBlinking_ = false;
                blinkProgress_ = 0.0f;
                nextBlinkTime_ = time + randRange(2.6f, 5.6f);
            } else {
                blinkProgress_ = std::sin((blinkTimer_ / blinkDur) * 3.14159265f);
            }
        } else if (time >= nextBlinkTime_ && sleepiness < 0.5f && petHeadIntensity < 0.3f && hunt < 0.35f) {
            isBlinking_ = true;
            blinkTimer_ = 0.0f;
        }

        // 7. Tail wag speed
        float kpmBoost = std::min(2.4f, (float)engine.currentKPM() / 160.0f);
        float petBoost = std::max(petHeadIntensity, petBodyIntensity) * 1.4f;
        float warningBoost = tailWarning_ == 2 ? 14.0f : tailWarning_ == 1 ? 6.5f : 0.0f;   // stop touching my tail!
        float playBoost = isPlayingYarn() ? 2.2f : 0.0f;
        float tailSpeed = 1.85f + kpmBoost + petBoost + hunt * 2.8f + warningBoost + playBoost - sleepiness * 1.1f;
        tailPhase += dt * tailSpeed;

        // 8. Keycap glow decay
        std::unordered_set<PhysicalKey> visualActive;
        for (PhysicalKey k : activeKeys) visualActive.insert(visualKeyOf(k));
        for (auto it = keyGlow.begin(); it != keyGlow.end(); ) {
            if (visualActive.count(it->first)) {
                it->second = 1.0f;
                ++it;
            } else {
                it->second -= dt * 4.5f;
                if (it->second <= 0.01f) it = keyGlow.erase(it);
                else ++it;
            }
        }
        for (PhysicalKey vk : visualActive) keyGlow[vk] = 1.0f;

        // 9. Floating keycaps
        for (int i = (int)floatingKeycaps.size() - 1; i >= 0; --i) {
            auto& b = floatingKeycaps[i];
            b.age += dt;
            b.position.x += b.velocity.x * dt;
            b.position.y += b.velocity.y * dt;
            b.velocity.x *= (1.0f - dt * 2.4f);
            b.velocity.y *= (1.0f - dt * 1.6f);
            if (b.age >= b.lifetime) floatingKeycaps.erase(floatingKeycaps.begin() + i);
        }

        // 10. Sparkles / Sleep Z
        for (int i = (int)sparkles.size() - 1; i >= 0; --i) {
            auto& sp = sparkles[i];
            sp.age += dt;
            sp.position.x += sp.velocity.x * dt;
            sp.position.y += sp.velocity.y * dt;
            if (sp.age >= sp.lifetime) sparkles.erase(sparkles.begin() + i);
        }
    }

private:
    float nextBlinkTime_ = 3.2f;
    float blinkProgress_ = 0.0f;
    bool isBlinking_ = false;
    // For framePace: when input last arrived, and whether a key or button is held (kept by step).
    double lastInputTime_ = 0.0;
    bool inputHeld_ = false;
    /// Movement slower than this (canvas points a second) still looks smooth at the gentle rate.
    static constexpr float GentleMotion = 10.0f;

    /// How fast the fastest part of the pose moves, roughly in canvas points a second (angles and other values are
    /// weighted by how far they move the drawing).
    float fastestMotion() const {
        float fastest = 0.0f;
        for (const Spring2D* s : { &leftPaw, &rightPaw, &hindFoot, &mouseOffset })
            fastest = std::max(fastest, std::hypot(s->x.velocity, s->y.velocity));
        fastest = std::max(fastest, std::hypot(eyeGaze.x.velocity, eyeGaze.y.velocity) * 6.0f);
        const std::pair<const Spring1D*, float> weighted[] = {
            { &bodyShiftX, 1.0f }, { &headOffsetY, 1.0f }, { &bodyTilt, 60.0f }, { &headTilt, 60.0f },
            { &bodySquash, 80.0f }, { &headYaw, 20.0f }, { &headPitch, 20.0f }, { &earFold, 15.0f },
            { &earTwitch, 15.0f }, { &pupilScale, 10.0f }, { &huntIntensity, 20.0f }, { &hindFootActive, 20.0f },
            { &mousePressLeft, 4.0f }, { &mousePressRight, 4.0f }, { &scrollReach, 6.0f }, { &coverSpring_, 40.0f },
        };
        for (const auto& w : weighted) fastest = std::max(fastest, std::fabs(w.first->velocity) * w.second);
        return fastest;
    }
    float blinkTimer_ = 0.0f;

    float petStrokeAccum_ = 0.0f;
    double lastStrokeTime_ = 0.0;
    double petStrokeStartTime_ = 0.0;
    double fastMoveStartTime_ = 0.0;
    double lastFastMoveTime_ = 0.0;
    double lastScrollTime_ = 0.0;
    float scrollStrokePhase_ = 0.0f;
    bool headphonesConnected_ = false;
    std::vector<PhysicalKey> demoKeys_;
    std::unordered_set<PhysicalKey> demoActiveKeys_;
    static inline const std::unordered_set<PhysicalKey> noKeys_{};
    static inline const std::vector<PhysicalKey> noKeyOrder_{};
    Spring1D coverSpring_{0.0f};
    double passwordSince_ = 0.0;
    double coverDemoUntil_ = 0.0;
    double demoKeysUntil_ = 0.0;
    static constexpr PhysicalKey DemoTypingKeys[] = {
        PhysicalKey::W, PhysicalKey::A, PhysicalKey::S, PhysicalKey::D, PhysicalKey::F,
        PhysicalKey::J, PhysicalKey::O, PhysicalKey::E, PhysicalKey::Space, PhysicalKey::LeftShift
    };
    double demoTypingStart_ = 0.0;
    size_t demoTyped_ = std::size(DemoTypingKeys);   // how many of them it has pressed
    double demoPetStart_ = 0.0;
    double demoEarbudsUntil_ = 0.0;
    double tailTouchStart_ = 0.0;   // 0 = not being touched
    double lastTailTouch_ = 0.0;
    double demoTailUntil_ = 0.0;
    double grumpyUntil_ = 0.0;
    int tailWarning_ = 0;           // 0 calm, 1 warning (faster flicks), 2 last warning (even faster, wider)
    float wakeDrowsy_ = 0.0f;       // eyes still shut while waking up
    double idleSince_ = -1.0;       // the last activity time of this idle stretch
    double napSince_ = 0.0;         // fully asleep since (0 = not asleep)
    double napWakeAt_ = 0.0;
    double wakeStart_ = -100.0;
    double awakeUntil_ = 0.0;       // idle but awake (waking up, looking around) until
    double yarnAt_ = 0.0;           // when the yarn rolls in this stretch (0 = not this time)
    double mosquitoAt_ = 0.0;       // when a mosquito comes this stretch (0 = not this time)
    float yawnLead_ = -1.0f;        // yawn this long before dozing off (-1 = not this time)
    bool keysHeld_ = false;         // a key is down (held keys aren't a pause)
    double idleYawnStart_ = -100.0;
    double yawnAgainAt_ = 0.0;      // no yawn of its own before this
    double yarnEnd_ = 0.0;
    double groomAt_ = 0.0;          // when the cat grooms itself this stretch (0 = not this time)
    int groomDemo_ = 0;             // the next one the demo shows
    /// The eyes closing to a round arc, and the ear under the paw: springs, so they never jump.
    Spring1D groomEyes_{0.0f}, groomEar_{0.0f};
    double idleDemoUntil_ = 0.0;    // a Settings demo: moving the mouse doesn't end it
    double demoNapUntil_ = 0.0;
    double demoStart_ = -100.0;   // when the last Settings demo began
    Pt lookAroundTarget_ = { 0.0f, 0.0f };
    double nextLookChange_ = 0.0;
    double earbudPhaseStart_ = 0.0;
    float musicNoteCooldown_ = 0.6f;
    double lastPetTime_ = 0.0;
    bool isCurrentlyPetting_ = false;
    float petSparkleCooldown_ = 0.0f;
    float sleepZCooldown_ = 0.0f;

    PhysicalKey recentLeftKey_ = PhysicalKey::None;
    double recentLeftTime_ = 0.0;
    PhysicalKey recentRightKey_ = PhysicalKey::None;
    double recentRightTime_ = 0.0;
    bool hasLastTypedPoint_ = false;
    Pt lastTypedPoint_ = { 184.0f, 260.0f };

    int badgeCascade_ = 0;
    double lastBadgeTime_ = 0.0;

    double cheerStart_ = -100.0;
    double cheerClock_ = 0.0;
    int cheerHopsDone_ = 2;
    float attentionClock_ = 0.0f;

    float swatStart_ = -1.0f;              // mosquito age when the current swat started, -1 = none
    bool swatIsLeft_ = false;
    Pt swatTarget_ = { 0.0f, 0.0f };
    int swatsDone_ = 0;
    float mosquitoEarCooldown_ = 0.0f;

    void startMosquito() {
        Pt hc = headCenter();
        mosquito = Mosquito();
        mosquito.active = true;
        mosquito.anchor = hc;
        mosquito.position = { -14.0f, hc.y - 58.0f };
        swatsDone_ = 0;
        swatStart_ = -1.0f;
    }

    void startYarn(double now, bool demo) {
        yarn = YarnBall();
        yarn.active = true;
        yarn.demo = demo;
        yarnEnd_ = now + YarnPlayDuration;
        if (demo) idleDemoUntil_ = std::max(idleDemoUntil_, yarnEnd_);
    }

    void startWakeUp(double now, double lookAround) {
        wakeStart_ = now;
        yawnAgainAt_ = now + YawnRest;
        awakeUntil_ = now + WakeUpDuration + lookAround;
        napSince_ = 0.0;
        nextLookChange_ = now + WakeUpDuration;
        earTwitch.velocity += 20.0f;
        if (lookAround > 20.0) rollIdleMoments(now + WakeUpDuration + randRange(10.0f, (float)std::min(40.0, lookAround - 10.0)));
    }

    /// One roll for this stretch: the yarn, a mosquito or grooming at `time` (or nothing), and whether the cat yawns
    /// before it dozes off.
    void rollIdleMoments(double time) {
        float roll = randRange(0.0f, 1.0f);
        const float yarnEnds = YarnChanceWhenIdle, mosquitoEnds = yarnEnds + MosquitoChanceWhenIdle;
        yarnAt_ = roll < yarnEnds ? time : 0.0;
        mosquitoAt_ = roll >= yarnEnds && roll < mosquitoEnds ? time : 0.0;
        groomAt_ = roll >= mosquitoEnds && roll < mosquitoEnds + GroomChanceWhenIdle ? time : 0.0;
        yawnLead_ = randRange(0.0f, 1.0f) < yawnChance() ? randRange(YawnBeforeDozeMin, YawnBeforeDozeMax) : -1.0f;
    }

    /// Any input: the idle habit ends, a new idle stretch starts and the nap clock starts over.
    void resetIdleLife(double lastActivity) {
        idleSince_ = lastActivity;
        napSince_ = 0.0;
        endIdleHabits();
        if (lastActivity > 0.0) rollIdleMoments(lastActivity + randRange(15.0f, 28.0f));
        else { yarnAt_ = mosquitoAt_ = groomAt_ = 0.0; yawnLead_ = -1.0f; }   // no input yet (just launched): nothing to wait from
    }

    /// Every demo in Settings › Fun does this first, so the cat shows one habit at a time.
    void endDemo(double now) {
        endIdleHabits();
        demoStart_ = now;
        sleepiness = 0.0f;
        idleDemoUntil_ = 0.0;
        demoTyped_ = std::size(DemoTypingKeys);
        demoKeysUntil_ = 0.0;
        demoPetStart_ = 0.0;
        coverDemoUntil_ = 0.0;
        demoTailUntil_ = 0.0;
        tailTouchStart_ = 0.0;
        grumpyUntil_ = 0.0;
        if (demoEarbudsUntil_ > 0.0 && !headphonesConnected_) {   // gone at once: taking them out needs both paws for a second
            earbudPhase = EarbudPhase::Off;
            earbudProgress = 0.0f;
        }
        demoEarbudsUntil_ = 0.0;
    }

    /// The yarn rolls away, a mosquito zips off, and grooming, a yawn, a demo nap and waking up stop.
    void endIdleHabits() {
        demoNapUntil_ = 0.0;
        awakeUntil_ = 0.0;
        wakeStart_ = -100.0;
        idleYawnStart_ = -100.0;
        yarnEnd_ = 0.0;
        grooming.active = false;
        if (yarn.active && !yarn.escaping) {
            yarn.escaping = true;
            yarn.escapeFrom = yarn.x;
            yarn.escapeAge = 0.0f;
        }
        if (mosquito.active && !mosquito.fleeing) {
            mosquito.fleeing = true;
            mosquito.fleeFrom = mosquito.position;
            swatStart_ = -1.0f;
        }
    }

    /// Something else is going on: no yarn, mosquito, grooming or yawn starts now.
    bool idleMomentBlocked() const {
        return keysHeld_ || wantsAttention || bubblesShowing || isCheering() || isGrumpy() || isEarbudGesture() || mosquito.active || yarn.active
            || grooming.active || sleepiness > 0.3f || angerLevel > 0.05f || coverLevel > 0.01f || stretchLevel > 0.001f || wakeDrowsy_ > 0.001f;
    }

    void updateCoverEyes(double now, float dt) {
        if (passwordFocused) {
            if (passwordSince_ == 0.0) {
                passwordSince_ = now;
                sleepiness = 0.0f;
                earTwitch.velocity += 14.0f;
            }
        } else {
            passwordSince_ = 0.0;
        }
        bool covering = (passwordFocused && now - passwordSince_ < CoverEyesMaxDuration) || now < coverDemoUntil_;
        coverSpring_.target = covering ? 1.0f : 0.0f;
        coverSpring_.step(dt, 150.0f, 19.0f);
        coverLevel = std::clamp(coverSpring_.value, 0.0f, 1.0f);
    }

    /// Both paws rise to the eyes (after every other paw target, so it wins).
    void applyCoverEyesPaws() {
        float c = coverLevel;
        if (c <= 0.001f) return;
        Pt l = coverPawPoint(true), r = coverPawPoint(false);
        Pt lt{ leftPaw.x.target, leftPaw.y.target }, rt{ rightPaw.x.target, rightPaw.y.target };
        leftPaw.setTarget({ lt.x + (l.x - lt.x) * c, lt.y + (l.y - lt.y) * c });
        rightPaw.setTarget({ rt.x + (r.x - rt.x) * c, rt.y + (r.y - rt.y) * c });
        leftPawTyping = leftPawOnMouse = rightPawTyping = false;
    }

    /// Sleep, waking up, the yarn, a mosquito, grooming and a yawn.
    void updateIdleLife(double now, float dt, double lastActivity, bool keysDown, bool mosquitoVisits) {
        // A key ends a demo, but not the key that picked it in Settings: that one may still be down.
        bool keyEndsDemo = keysDown && now >= demoStart_ + 0.3;
        bool demo = now < idleDemoUntil_ && !keyEndsDemo;
        keysHeld_ = keysDown;
        if (lastActivity != idleSince_ && !demo) resetIdleLife(lastActivity);
        if (keyEndsDemo) { idleDemoUntil_ = 0.0; demoNapUntil_ = 0.0; }

        // The demo nap ends with a wake-up.
        if (demoNapUntil_ > 0.0 && now >= demoNapUntil_) {
            demoNapUntil_ = 0.0;
            startWakeUp(now, 5.0);
        }
        // A long nap ends with a wake-up.
        if (sleepiness > 0.9f && demoNapUntil_ == 0.0) {
            if (napSince_ == 0.0) {
                napSince_ = now;
                napWakeAt_ = now + (double)randRange((float)NapWakeMin, (float)NapWakeMax);
            } else if (now >= napWakeAt_) {
                startWakeUp(now, LookAroundDuration);
            }
        }
        // Time for the yarn, a mosquito or grooming?
        if (yarnAt_ > 0.0 && now >= yarnAt_) {
            yarnAt_ = 0.0;
            if (!idleMomentBlocked()) startYarn(now, false);
        }
        if (mosquitoAt_ > 0.0 && now >= mosquitoAt_) {
            mosquitoAt_ = 0.0;
            if (!idleMomentBlocked() && mosquitoVisits) startMosquito();
        }
        if (groomAt_ > 0.0 && now >= groomAt_) {
            groomAt_ = 0.0;
            const int move = std::uniform_int_distribution<int>(0, groom::MoveCount - 1)(rng());
            if (!idleMomentBlocked()) startGrooming(groom::Plan::random((groom::Move)move, rng()));
        }

        // Wake-up poses, and a yawn of its own before dozing off.
        float wt = (float)(now - wakeStart_);
        if (wt >= 0.0f && wt < (float)WakeUpDuration + 0.5f) {
            stretchLevel = smoothstep(0.2f, 0.75f, wt) * (1.0f - smoothstep(1.35f, 1.9f, wt));
            yawnLevel = smoothstep(1.45f, 1.95f, wt) * (1.0f - smoothstep(2.75f, 3.25f, wt));
            wakeDrowsy_ = 1.0f - smoothstep(3.0f, 3.5f, wt);
        } else {
            stretchLevel = yawnLevel = wakeDrowsy_ = 0.0f;
        }
        float yt = (float)(now - idleYawnStart_);
        if (yt >= 0.0f && yt < IdleYawnDuration)
            yawnLevel = std::max(yawnLevel, smoothstep(0.0f, 0.5f, yt) * (1.0f - smoothstep(IdleYawnDuration - 0.5f, IdleYawnDuration, yt)));

        // The ball rolls along its script, or away when you're back.
        if (yarn.active) {
            yarn.age += dt;
            float oldX = yarn.x;
            if (yarn.escaping) {
                yarn.escapeAge += dt;
                float u = std::min(1.0f, yarn.escapeAge / 0.8f);
                yarn.x = yarn.escapeFrom + (YarnOffstageX + 4.0f - yarn.escapeFrom) * u * u;
            } else {
                yarn.x = yarnScriptX(yarn.age);
            }
            yarn.spin += (yarn.x - oldX) / YarnRadius;
            bool done = yarn.escaping ? yarn.escapeAge >= 0.8f : yarn.age >= YarnPlayDuration;
            if (done) { yarn.active = false; yarnEnd_ = std::min(yarnEnd_, now); }
        }
        playLevel += ((isPlayingYarn() ? 1.0f : 0.0f) - playLevel) * std::min(1.0f, dt * 4.0f);
        updateGrooming(now, dt);
    }

    void updateGrooming(double now, float dt) {
        // These start without a key or a mouse move, or during the demo. A demo that hasn't begun waits for them
        // to fade, but not longer than the demo would take.
        const bool busy = wantsAttention || isCheering() || isEarbudGesture() || angerLevel > 0.05f || coverLevel > 0.01f
            || petHeadIntensity > 0.2f || petBodyIntensity > 0.2f;
        if (busy && (grooming.age > 0.0f || now >= idleDemoUntil_)) grooming.active = false;
        if (grooming.active && (grooming.age > 0.0f || (!busy && groomPose.level == 0.0f && groomPose.raise == 0.0f))) {
            grooming.age += dt;
            grooming.active = grooming.age < grooming.plan.duration();
        }
        if (grooming.active && grooming.age > 0.0f) {
            groomPose = grooming.plan.pose(grooming.age);
        } else {   // stopped, or the next one is waiting: out of the pose in a moment
            groomPose.level = std::max(0.0f, groomPose.level - dt * 7.0f);
            groomPose.raise = std::max(0.0f, groomPose.raise - dt * 7.0f);
            groomPose.tongue = std::max(0.0f, groomPose.tongue - dt * 14.0f);
            groomPose.eyes = groomPose.ear = 0.0f;
        }
        groomEyes_.target = groomPose.eyes;
        groomEyes_.step(dt, 340.0f, 36.0f);   // open again within 0.3 s; any stiffer is unstable at 25 fps
        groomEar_.target = groomPose.ear;
        groomEar_.step(dt, 300.0f, 17.0f);    // springs back with a small wobble
    }

    /// Where the raised paw goes. It waits still by the mouth for the head to lick it; then it goes up past the cheek to
    /// the foot of the ear, and comes down another way, close over the eye.
    Pt groomPawPoint() const {
        const float side = groomPose.side;
        const bool isLeft = side < 0.0f;
        const float seat = SeatAnchor.x + bodyShiftX.value;
        const Pt mouth{ seat + side * (13.0f + groomPose.spot), 161.0f - groomPose.spot * 1.5f };
        if (groomPose.reach <= 0.0f) return mouth;
        const Pt foot = earFootPoint(isLeft), eye = eyeCanvasPoint(isLeft);
        const Pt ear{ foot.x + side * 3.0f, foot.y };
        auto curve = [](Pt a, Pt b, Pt c, float t) {
            const float u = 1.0f - t;
            return Pt{ u * u * a.x + 2.0f * u * t * b.x + t * t * c.x, u * u * a.y + 2.0f * u * t * b.y + t * t * c.y };
        };
        return groomPose.wipe > 0.0f
            ? curve(ear, { eye.x - side * 5.0f, eye.y + 2.0f }, mouth, groomPose.wipe)
            : curve(mouth, { ear.x + side * 12.0f, 148.0f }, ear, groomPose.reach);
    }

    /// The middle of an ear's base, a little up the ear.
    Pt earFootPoint(bool isLeft) const {
        const EarCorners e = earCornersNow(isLeft);
        auto at = [](float inner, float outer, float tip) { return inner * 0.4f + outer * 0.45f + tip * 0.15f; };
        return headCanvasPoint(at(e.inner.x, e.outer.x, e.tip.x), at(e.inner.y, e.outer.y, e.tip.y), at(e.inner.z, e.outer.z, e.tip.z));
    }

    void applyGroomingPaw() {
        if (!grooming.active) return;
        if (leftPawOnMouse) {   // only in a demo, which a mouse move doesn't end: the paw stays off the mouse
            leftPaw.setTarget(LeftPawRest);
            leftPawOnMouse = false;
        }
        if (groomPose.raise <= 0.001f) return;
        const bool isLeft = groomPose.side < 0.0f;
        if (isLeft ? leftPawTyping : rightPawTyping) return;
        const Pt rest = isLeft ? LeftPawRest : RightPawRest, p = groomPawPoint();
        (isLeft ? leftPaw : rightPaw).setTarget({ rest.x + (p.x - rest.x) * groomPose.raise, rest.y + (p.y - rest.y) * groomPose.raise });
    }

public:
    /// The ball's script: rolls in, bat, hooked back, bat, hooked back, one big bat and it rolls away.
    static float yarnScriptX(float age) {
        struct Move { float from, to, x0, x1; };
        static const Move moves[] = {
            { 0.0f, 1.0f, YarnOffstageX, 268.0f }, { 1.6f, 2.2f, 268.0f, 290.0f }, { 3.0f, 3.4f, 290.0f, 268.0f },
            { 4.2f, 4.8f, 268.0f, 288.0f }, { 5.6f, 6.0f, 288.0f, 268.0f }, { 6.6f, 7.6f, 268.0f, YarnOffstageX + 4.0f },
        };
        float x = YarnOffstageX;
        for (const Move& m : moves) {
            if (age < m.from) break;
            float u = std::min(1.0f, (age - m.from) / (m.to - m.from));
            bool last = m.x1 > YarnOffstageX;
            float eased = last ? u * u * (3.0f - 2.0f * u) : 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);   // the last roll speeds up and away
            x = m.x0 + (m.x1 - m.x0) * eased;
        }
        return x;
    }

private:
    /// Where the right paw should be while playing (false = its usual place).
    bool yarnPawTarget(Pt& out) const {
        if (!isPlayingYarn()) return false;
        struct Key { float t; bool rest; Pt p; };
        static const Key keys[] = {
            { 0.0f, true, {} }, { 1.44f, true, {} }, { 1.6f, false, { 254.0f, 229.0f } }, { 1.9f, true, {} },
            { 2.75f, true, {} }, { 3.0f, false, { 293.0f, 221.0f } }, { 3.4f, false, { 271.0f, 222.0f } }, { 3.7f, true, {} },
            { 4.04f, true, {} }, { 4.2f, false, { 254.0f, 229.0f } }, { 4.5f, true, {} },
            { 5.35f, true, {} }, { 5.6f, false, { 291.0f, 221.0f } }, { 6.0f, false, { 271.0f, 222.0f } }, { 6.3f, true, {} },
            { 6.44f, true, {} }, { 6.6f, false, { 254.0f, 228.0f } }, { 6.95f, true, {} },
        };
        const int n = (int)(sizeof(keys) / sizeof(keys[0]));
        float t = yarn.age;
        int i = -1;
        for (int k = 0; k < n; ++k) if (keys[k].t <= t) i = k;
        if (i < 0 || i + 1 >= n) return false;
        const Key& a = keys[i];
        const Key& b = keys[i + 1];
        if (a.rest && b.rest) return false;
        Pt pa = a.rest ? RightPawRest : a.p, pb = b.rest ? RightPawRest : b.p;
        float u = smoothstep(0.0f, 1.0f, (t - a.t) / (b.t - a.t));
        out = { pa.x + (pb.x - pa.x) * u, pa.y + (pb.y - pa.y) * u };
        return true;
    }

    /// Looking at the ball, or around the room after waking up (false = the usual cursor/key look).
    bool idleLook(double now, Pt eyeOrigin, Pt& out) {
        if (isPlayingYarn() && yarn.x < YarnOffstageX - 6.0f) {
            out = { std::clamp((yarn.x - eyeOrigin.x) / 95.0f, -1.0f, 1.0f), std::clamp((YarnY - eyeOrigin.y) / 110.0f, -1.0f, 1.0f) };
            return true;
        }
        bool lookingAround = now >= wakeStart_ + WakeUpDuration - 0.2 && now < awakeUntil_;
        if (!lookingAround) return false;
        if (now >= nextLookChange_) {
            lookAroundTarget_ = { randRange(-0.8f, 0.8f), randRange(-0.35f, 0.25f) };
            nextLookChange_ = now + randRange(2.2f, 4.5f);
            earTwitch.velocity += randRange(-14.0f, 14.0f);
        }
        out = lookAroundTarget_;
        return true;
    }

    /// Stretching paws reach forward over the keys; while playing, the right paw bats the ball.
    void applyIdleLifePaws() {
        if (isEarbudGesture()) return;
        if (stretchLevel > 0.001f && !leftPawTyping && !rightPawTyping) {
            auto reach = [&](Pt rest, Pt stretched) {   // (not "far": windows.h defines it as a macro)
                return Pt{ rest.x + (stretched.x - rest.x) * stretchLevel, rest.y + (stretched.y - rest.y) * stretchLevel };
            };
            leftPaw.setTarget(reach(LeftPawRest, { 147.0f, 262.0f }));
            rightPaw.setTarget(reach(RightPawRest, { 221.0f, 262.0f }));
            leftPawOnMouse = false;
        }
        Pt p;
        if (!rightPawTyping && !wantsAttention && yarnPawTarget(p)) rightPaw.setTarget(p);
    }

    void updateGrumpyTail(double now, float dt) {
        if (now < demoTailUntil_) lastTailTouch_ = now;
        bool touching = tailTouchStart_ > 0.0 && now - lastTailTouch_ <= PetStrokeGap;
        if (!touching) tailTouchStart_ = 0.0;
        double held = touching ? now - tailTouchStart_ : 0.0;
        if (held >= GrumpyAfter && now >= grumpyUntil_) {
            grumpyUntil_ = now + GrumpyDuration;
            tailTouchStart_ = 0.0;
            demoTailUntil_ = 0.0;
            headOffsetY.velocity -= 30.0f;   // a little jolt
        }
        bool grumpy = now < grumpyUntil_;
        tailWarning_ = touching && !grumpy ? (held >= GrumpyLastWarningAfter ? 2 : 1) : 0;
        tailLash += ((tailWarning_ == 2 ? 1.0f : tailWarning_ == 1 ? 0.45f : 0.0f) - tailLash) * std::min(1.0f, dt * 6.0f);
        float annoyed = grumpy ? 1.0f : std::clamp((float)((held - GrumpyAnnoyedAfter) / 0.4), 0.0f, 1.0f);
        angerLevel += (annoyed - angerLevel) * std::min(1.0f, dt * 8.0f);
        tailTuck = grumpy ? std::min(1.0f, tailTuck + dt * 2.5f) : std::max(0.0f, tailTuck - dt * 2.0f);
    }

    void updateMosquito(float dt) {
        if (mosquito.active) {
            Mosquito& m = mosquito;
            Pt previous = m.position;
            m.age += dt;
            if (m.fleeing) {
                m.fleeAge += dt;
                m.position = { m.fleeFrom.x + m.fleeAge * 230.0f, m.fleeFrom.y - m.fleeAge * 95.0f + std::sin(m.age * 11.0f) * 2.0f };
            } else {
                float k = std::max(0.0f, 1.0f - dt * 3.0f), back = std::max(0.0f, 1.0f - dt * 0.9f);
                m.dodge.x += m.dodgeVelocity.x * dt;  m.dodge.y += m.dodgeVelocity.y * dt;
                m.dodgeVelocity.x *= k;               m.dodgeVelocity.y *= k;
                m.dodge.x *= back;                    m.dodge.y *= back;
                Pt path = mosquitoPath(m.age, m.anchor);
                m.position = { path.x + m.dodge.x, path.y + m.dodge.y };
            }
            float vx = (m.position.x - previous.x) / std::max(dt, 0.001f), vy = (m.position.y - previous.y) / std::max(dt, 0.001f);
            if (std::fabs(vx) > 8.0f) m.facingLeft = vx < 0.0f;
            m.tilt += (std::clamp(vy / 160.0f, -0.5f, 0.5f) - m.tilt) * std::min(1.0f, dt * 8.0f);

            Pt hc = headCenter();
            if (!m.fleeing) {
                // Swat at it when it is beside the head; it dodges up and away at the last moment.
                if (swatsDone_ < 2 && m.age >= MosquitoSwatAges[swatsDone_] && swatStart_ < 0.0f) {
                    swatStart_ = m.age;
                    swatIsLeft_ = m.position.x < hc.x;
                    swatTarget_ = { std::clamp(m.position.x + (swatIsLeft_ ? -6.0f : 6.0f), hc.x - 82.0f, hc.x + 82.0f),
                                    std::max(hc.y - 50.0f, m.position.y) };
                    swatsDone_ += 1;
                }
                if (swatStart_ >= 0.0f) {
                    float p = (m.age - swatStart_) / MosquitoSwatDuration;
                    if (p >= 0.42f && p - dt / MosquitoSwatDuration < 0.42f) {
                        m.dodgeVelocity = { (swatIsLeft_ ? -1.0f : 1.0f) * 55.0f, -120.0f };
                        earTwitch.velocity += 30.0f;
                    }
                    if (p >= 1.0f) swatStart_ = -1.0f;
                }
                if (std::hypot(m.position.x - hc.x, m.position.y - hc.y) < 110.0f) {
                    mosquitoEarCooldown_ -= dt;
                    if (mosquitoEarCooldown_ <= 0.0f) {
                        mosquitoEarCooldown_ = randRange(0.22f, 0.55f);
                        earTwitch.velocity += randRange(-34.0f, 34.0f);
                    }
                }
                if (m.age > 1.1f) mosquitoDisturb = std::min(1.0f, mosquitoDisturb + dt * 2.2f);
            }
            bool gone = m.position.x > 380.0f || m.position.y < -30.0f || (!m.fleeing && m.age >= MosquitoFlight);
            if (m.fleeing) mosquitoDisturb = std::max(0.0f, mosquitoDisturb - dt * 2.0f);
            if (gone) {
                m.active = false;
                swatsDone_ = 0;
                swatStart_ = -1.0f;
            }
        } else {
            mosquitoDisturb = std::max(0.0f, mosquitoDisturb - dt * 0.4f);
        }
    }

    /// The paw on the mosquito's side strikes at where it was, then returns.
    void applyMosquitoSwat() {
        if (swatStart_ < 0.0f || !mosquito.active || isEarbudGesture()) return;
        float p = (mosquito.age - swatStart_) / MosquitoSwatDuration;
        Pt target = p < 0.55f ? swatTarget_ : (swatIsLeft_ ? LeftPawRest : RightPawRest);
        if (swatIsLeft_) { leftPaw.setTarget(target); leftPawTyping = false; leftPawOnMouse = false; }
        else { rightPaw.setTarget(target); rightPawTyping = false; }
    }

    /// Hops (head bounce + squash), then the attention wave. Runs after the normal limb targets.
    void updateClaudeReactions(double now, float dt) {
        cheerClock_ = now;
        double ct = now - cheerStart_;
        if (cheerHopsDone_ < 2 && ct >= cheerHopsDone_ * 0.42) {
            cheerHopsDone_ += 1;
            headOffsetY.velocity -= 300.0f;
            bodySquash.velocity += 2.2f;
            earTwitch.velocity += 28.0f;
        }
        if (!wantsAttention) { attentionClock_ = 0.0f; return; }
        attentionClock_ += dt;
        sleepiness = 0.0f;
        // Every 2.4 s: raise the viewer's-right paw out beside the body and wave it ("hey, over here!").
        float cycle = std::fmod(attentionClock_, 2.4f);
        if (cycle < 1.2f && !rightPawTyping && !isEarbudGesture()) {
            float lift = smoothstep(0.0f, 0.22f, cycle) * (1.0f - smoothstep(0.98f, 1.2f, cycle));
            float wave = (cycle > 0.22f && cycle < 0.98f) ? std::sin((cycle - 0.22f) * 2.0f * 3.14159265f / 0.38f) : 0.0f;
            Pt hc = headCenter();
            Pt raised = { hc.x + 60.0f + wave * 7.0f, 146.0f - std::fabs(wave) * 5.0f };
            rightPaw.setTarget({ RightPawRest.x + (raised.x - RightPawRest.x) * lift,
                                 RightPawRest.y + (raised.y - RightPawRest.y) * lift });
            if (cycle < 0.05f) earTwitch.velocity += 18.0f;
        }
    }

    void updateEarbudPhase(double now, float dt, const CatSettings& settings) {
        const bool demo = now < demoEarbudsUntil_;   // Settings › Fun › AirPods demo
        bool wants = (headphonesConnected_ || demo) && settings.earbudAnimation;
        if ((earbudPhase == EarbudPhase::Off && wants) || (earbudPhase == EarbudPhase::On && !wants)) {
            earbudPhase = wants ? EarbudPhase::PuttingOn : EarbudPhase::TakingOff;
            earbudPhaseStart_ = now;
            sleepiness = 0.0f;
        } else if (isEarbudGesture()) {
            double duration = earbudPhase == EarbudPhase::PuttingOn ? EarbudPutOnDuration : EarbudTakeOffDuration;
            float previous = earbudProgress;
            earbudProgress = (float)std::min(1.0, (now - earbudPhaseStart_) / duration);
            if (earbudPhase == EarbudPhase::PuttingOn && previous < 0.5f && earbudProgress >= 0.5f) earTwitch.velocity += 34.0f;
            if (earbudPhase == EarbudPhase::TakingOff && previous < 0.4f && earbudProgress >= 0.4f) earTwitch.velocity -= 26.0f;
            if (earbudProgress >= 1.0f) {
                earbudPhase = earbudPhase == EarbudPhase::PuttingOn ? EarbudPhase::On : EarbudPhase::Off;
                earbudProgress = 0.0f;
                if (earbudPhase == EarbudPhase::Off) {   // little poof where they were tucked away
                    for (Pt paw : { leftPaw.point(), rightPaw.point() }) {
                        PurrSparkle sp;
                        sp.position = { paw.x, paw.y - 8.0f };
                        sp.velocity = { 0.0f, -20.0f };
                        sparkles.push_back(sp);
                    }
                }
            }
        }
        // Music notes drift out of the ears while something is playing through the headphones.
        if (earbudPhase == EarbudPhase::On && (headphonesPlaying || demo) && sleepiness < 0.5f) {
            musicNoteCooldown_ -= dt;
            if (musicNoteCooldown_ <= 0.0f) {
                musicNoteCooldown_ = randRange(1.5f, 2.6f);
                bool isLeft = randRange(0.0f, 1.0f) < 0.5f;
                float sign = isLeft ? -1.0f : 1.0f;
                Pt ear = earbudAnchor(isLeft);
                PurrSparkle sp;
                sp.position = { ear.x + sign * 8.0f - 4.0f, ear.y - 16.0f };
                sp.velocity = { sign * 13.0f, -20.0f };
                sp.lifetime = 1.7f;
                sp.note = randRange(0.0f, 1.0f) < 0.5f ? L"\u266A" : L"\u266B";   // ♪ ♫
                sparkles.push_back(sp);
            }
        }
    }

    static std::mt19937& rng() {
        static thread_local std::mt19937 generator{ std::random_device{}() };
        return generator;
    }
    static float randRange(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng()); }

    void spawnFloatingKeycap(const std::wstring& label, Pt pt, double now) {
        if (label.empty()) return;
        if (now - lastBadgeTime_ < 0.38) badgeCascade_ = (badgeCascade_ + 1) % 6;
        else badgeCascade_ = 0;
        lastBadgeTime_ = now;

        static const float spread[6] = { -10.0f, 14.0f, -22.0f, 26.0f, 2.0f, 36.0f };
        float dx = spread[badgeCascade_] + randRange(-3.0f, 3.0f);
        float startX = std::clamp(pt.x + dx * 0.45f, 55.0f, 315.0f);
        float startY = pt.y - 26.0f - (float)(badgeCascade_ % 2) * 8.0f;

        floatingKeycaps.push_back({
            label,
            { startX, startY },
            { dx * 0.65f, -36.0f - randRange(0.0f, 14.0f) },
            0.0f, 1.25f, randRange(-0.07f, 0.07f)
        });
        if (floatingKeycaps.size() > 16) {
            floatingKeycaps.erase(floatingKeycaps.begin(), floatingKeycaps.begin() + (floatingKeycaps.size() - 16));
        }
    }
};
