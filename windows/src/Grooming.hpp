#pragma once
#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

/// The cat grooming itself (the same as the Mac's Grooming.swift).
namespace groom {

/// Where everything is at one moment of a grooming session (Plan::pose). CatPhysics turns it into spring targets.
struct Pose {
    /// 0…1: into the pose; 0 leaves the cat as it was.
    float level = 0.0f;
    /// 0…1: how far the eyes are closed.
    float eyes = 0.0f;
    float yaw = 0.0f, pitch = 0.0f, tilt = 0.0f, drop = 0.0f;
    /// Weight shifted sideways (canvas points), and 0…1 how rounded the shoulders are.
    float lean = 0.0f, hunch = 0.0f;
    /// 0…1: the paw raised from the desk to the mouth; then up past the cheek to the ear, and down over the eye.
    float raise = 0.0f, reach = 0.0f, wipe = 0.0f;
    /// The paw turned at the wrist (radians), and 0…1 how hard it presses the ear.
    float wrist = 0.0f, ear = 0.0f;
    /// 0…1: the tongue out, and how far this lick has come along the fur.
    float tongue = 0.0f, stroke = 0.0f;
    /// Each lick lands on a slightly different spot (-1…1).
    float spot = 0.0f;
    /// -1 = the viewer's left, 1 = right: the raised paw, or the side of the chest.
    float side = 1.0f;
};

/// The five things it does, one at a time. Left and right are the viewer's.
enum class Move { LickLeftPaw, LickRightPaw, WashLeft, WashRight, LickChest };
constexpr int MoveCount = 5;

enum class Action {
    RaisePaw, ReachEar, Wipe, LowerPaw,   // a paw: lick it, or wipe it over the face
    BendDown, SitUp,                      // the chest
    Lick, Pause
};

struct Step {
    Action action = Action::Pause;
    float duration = 0.0f, side = 1.0f;
    float spot = 0.0f;      // Lick: where it lands
    bool peek = false;      // Pause: the eyes open a little
};

inline float ease(float from, float to, float x) {
    float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline float mix(float a, float b, float t) { return a + (b - a) * t; }

/// What the cat does in one grooming session, and when. It's drawn up once, as the session starts, so each one is a
/// little different but nothing jitters while it runs.
struct Plan {
    Move move = Move::LickLeftPaw;
    std::vector<Step> steps;

    float duration() const {
        float total = 0.0f;
        for (const Step& s : steps) total += s.duration;
        return total;
    }

    template <class Rng> static Plan random(Move move, Rng& rng) {
        auto between = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
        auto count = [&](int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); };
        auto chance = [&](float p) { return between(0.0f, 1.0f) < p; };
        const float pace = between(0.92f, 1.1f);   // a quicker or a slower cat today
        Plan plan;
        plan.move = move;
        auto add = [&](Action action, float duration, float side) -> Step& {
            plan.steps.push_back({ action, duration * pace, side });
            return plan.steps.back();
        };
        auto pause = [&](float duration, float side, float peekChance) {
            const bool peek = chance(peekChance);
            add(Action::Pause, duration, side).peek = peek;
        };
        float spot = chance(0.5f) ? 0.6f : -0.6f;
        auto lick = [&](float shortest, float longest, float side) {
            add(Action::Lick, between(shortest, longest), side).spot = spot;
            spot = std::clamp(-spot * between(0.6f, 1.2f), -1.0f, 1.0f);
        };
        switch (move) {
        case Move::LickLeftPaw: case Move::LickRightPaw: {
            const float side = move == Move::LickLeftPaw ? -1.0f : 1.0f;
            add(Action::RaisePaw, 0.6f, side);
            for (int i = 0, licks = count(3, 5); i < licks; ++i) {
                if (i == 2) pause(0.24f, side, 0.4f);
                lick(0.38f, 0.54f, side);
            }
            add(Action::LowerPaw, 0.55f, side);
            break;
        }
        case Move::WashLeft: case Move::WashRight: {
            const float side = move == Move::WashLeft ? -1.0f : 1.0f;
            add(Action::RaisePaw, 0.6f, side);
            for (int i = 0, wipes = count(2, 3); i < wipes; ++i) {
                if (i > 0) pause(0.2f, side, 0.2f);
                add(Action::ReachEar, 0.52f, side);
                add(Action::Wipe, between(0.68f, 0.8f) * (i > 0 ? 1.12f : 1.0f), side);
            }
            add(Action::LowerPaw, 0.55f, side);
            break;
        }
        case Move::LickChest: {
            const float first = chance(0.5f) ? -1.0f : 1.0f;
            const int licks = count(2, 5), before = (licks + 1) / 2;
            add(Action::BendDown, 0.6f, first);
            for (int i = 0; i < before; ++i) lick(0.6f, 0.76f, first);
            pause(0.42f, -first, 0.4f);
            for (int i = before; i < licks; ++i) lick(0.6f, 0.76f, -first);
            add(Action::SitUp, 0.6f, -first);
            break;
        }
        }
        return plan;
    }

    Pose pose(float time) const {
        float t = std::max(0.0f, time);
        for (const Step& s : steps) {
            if (t < s.duration) return poseIn(s, t / s.duration);
            t -= s.duration;
        }
        return {};
    }

    /// The moment `u` (0…1) of the way through the first such step (for pictures and tests); 0 without one.
    float timeInto(Action action, float u) const {
        float t = 0.0f;
        for (const Step& s : steps) {
            if (s.action == action) return t + s.duration * u;
            t += s.duration;
        }
        return 0.0f;
    }

private:
    Pose poseIn(const Step& step, float u) const {
        const bool paw = move != Move::LickChest;
        Pose p;
        p.level = p.eyes = 1.0f;
        p.side = step.side;
        if (paw) {
            p.raise = 1.0f; p.yaw = 0.28f; p.pitch = 0.4f; p.tilt = 0.16f; p.drop = 3.0f; p.lean = -3.0f;
        } else {
            p.yaw = 0.42f; p.pitch = 1.75f; p.tilt = 0.05f; p.drop = 13.0f; p.lean = 3.0f; p.hunch = 1.0f;
        }
        switch (step.action) {
        case Action::RaisePaw:   // the paw first, then the head comes to it
            p.raise = ease(0.0f, 0.62f, u);
            p.level = ease(0.35f, 1.0f, u); p.eyes = ease(0.3f, 0.9f, u);
            break;
        case Action::LowerPaw:
            p.raise = 1.0f - ease(0.0f, 0.8f, u);
            p.level = 1.0f - ease(0.15f, 0.9f, u); p.eyes = 1.0f - ease(0.3f, 0.9f, u);
            break;
        case Action::BendDown:
            p.level = ease(0.0f, 0.75f, u); p.eyes = ease(0.1f, 0.7f, u);
            break;
        case Action::SitUp:
            p.level = 1.0f - ease(0.0f, 0.85f, u); p.eyes = 1.0f - ease(0.35f, 0.95f, u);
            break;
        case Action::Pause:
            if (paw) { p.pitch = 0.25f; p.drop = 1.0f; }
            if (step.peek) p.eyes = 1.0f - 0.55f * ease(0.0f, 0.35f, u) * (1.0f - ease(0.7f, 1.0f, u));
            break;
        case Action::Lick:   // the tongue comes out, the head draws it slowly along the fur, then it's back quickly
            p.stroke = ease(0.18f, 0.7f, u) * (1.0f - ease(0.74f, 1.0f, u));
            p.tongue = ease(0.0f, 0.2f, u) * (1.0f - ease(0.68f, 0.88f, u));
            p.spot = step.spot;
            if (paw) {
                p.pitch = mix(0.6f, 0.15f, p.stroke); p.drop = mix(4.0f, -1.0f, p.stroke);
                p.tilt = 0.16f + 0.03f * p.spot;
                p.wrist = 0.22f * p.spot;
            } else {
                p.pitch = mix(2.1f, 1.4f, p.stroke); p.drop = mix(17.0f, 8.0f, p.stroke);
                p.yaw = 0.42f + 0.1f * p.spot; p.tilt = mix(0.09f, 0.0f, p.stroke);
            }
            break;
        case Action::ReachEar:   // up past the cheek, a short stop at the ear; the head leans into the paw
            p.reach = ease(0.0f, 0.66f, u);
            p.ear = ease(0.5f, 0.75f, u);
            p.yaw = mix(0.28f, 0.36f, p.reach); p.pitch = mix(0.4f, 0.1f, p.reach); p.tilt = mix(0.16f, 0.3f, p.reach);
            p.drop = mix(3.0f, 2.0f, p.reach); p.lean = mix(-3.0f, 1.0f, p.reach);
            break;
        case Action::Wipe:   // slowly down over the eye to the mouth; the ear springs back once the paw is past it
            p.reach = 1.0f;
            p.wipe = ease(0.0f, 0.92f, u);
            p.ear = 1.0f - ease(0.18f, 0.4f, u);
            p.wrist = -0.35f * std::sin(p.wipe * 3.14159265f);
            p.yaw = mix(0.36f, 0.2f, p.wipe); p.pitch = mix(0.1f, 0.55f, p.wipe); p.tilt = mix(0.3f, 0.13f, p.wipe);
            p.drop = mix(2.0f, 5.0f, p.wipe); p.lean = mix(1.0f, -3.0f, p.wipe);
            break;
        }
        return p;
    }
};

}   // namespace groom
