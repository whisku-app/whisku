#pragma once

// Decides when the next frame runs: 60 a second while the cat is busy, fewer while it idles or sleeps (see
// CatPhysics::framePace). Movement still runs in 1/60 s steps (`steps`), so the cat moves the same at any rate.
// The same rules as the Mac's Sources/FrameScheduler.swift.

#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <vector>
#include "CatPhysics.hpp"

namespace frames {

constexpr double FullRate = 60.0;
/// Full rate lasts at least this long, so a movement that has just ended can settle smoothly.
constexpr double HoldFull = 0.4;
/// Movement steps per second: a frame takes the nearest whole number of steps, so frames at 60, 30, 20 or 10 fps
/// all move in the same 1/60 s steps (a late 60 fps frame stays one step, at most 1/40 s).
constexpr double StepsPerSecond = 60.0;
/// After a long pause (sleep, a stalled frame), catch up at most this much movement.
constexpr double MaxCatchUp = 0.25;

/// `-name value` from the command line, if it's a rate from 1 to 60.
inline double commandLineRate(const wchar_t* name, double standard) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    double rate = standard;
    for (int i = 1; argv && i + 1 < argc; ++i) {
        if (std::wcscmp(argv[i], name) != 0) continue;
        double v = _wtof(argv[i + 1]);
        if (v >= 1.0 && v <= 60.0) rate = v;
    }
    if (argv) LocalFree(argv);
    return rate;
}

/// Frames a second. To tune the slower rates by eye, start Whisku.exe with e.g.
/// `-gentleFrameRate 30 -asleepFrameRate 30` (nothing is saved). Asleep is as smooth as idle: at 10 the sleep Zs
/// looked choppy. Hidden draws nothing, so 10 is plenty for the mouse speed Cat Link sends.
inline double framesPerSecond(FramePace pace) {
    static const double gentle = commandLineRate(L"-gentleFrameRate", 20.0);
    static const double asleep = commandLineRate(L"-asleepFrameRate", 20.0);
    switch (pace) {
        case FramePace::Full: return FullRate;
        case FramePace::Gentle: return gentle;
        case FramePace::Asleep: return asleep;
        default: return 10.0;
    }
}

struct Step { double clock; float dt; };

/// The movement steps for a frame `dt` after the last one: equal steps of about 1/60 s, each with its own moment,
/// the last one at `now`.
inline std::vector<Step> steps(double now, double dt) {
    double total = std::min(std::max(dt, 0.0), MaxCatchUp);
    int count = std::max(1, (int)std::lround(total * StepsPerSecond));
    double step = total / count;
    std::vector<Step> out;
    out.reserve(count);
    for (int i = 0; i < count; ++i) out.push_back({ now - (count - 1 - i) * step, (float)step });
    return out;
}

/// When the next frame is due.
struct Scheduler {
    double nextFrame = 0.0;
    double fullUntil = 0.0;
    bool wakeRequested = false;
    FramePace pace = FramePace::Full;

    /// Input arrived (a key, a click, the wheel, the friend's cat, a bubble): full rate, and a frame at once if
    /// the next one is further away than a full-rate frame, so the cat never reacts late.
    void wake(double now) {
        wakeRequested = true;
        fullUntil = std::max(fullUntil, now + HoldFull);
    }

    /// Whether a frame runs now; `woken` says whether input started it early.
    bool due(double now, bool& woken) {
        woken = false;
        if (wakeRequested) {
            wakeRequested = false;
            if (nextFrame - now > 1.0 / FullRate) { woken = true; return true; }
        }
        return now >= nextFrame;
    }

    /// After a frame at `now` that wants `wanted`: when the next one is due.
    void frameDone(double now, FramePace wanted) {
        if (wanted == FramePace::Full) fullUntil = std::max(fullUntil, now + HoldFull);
        else if (now < fullUntil) wanted = FramePace::Full;
        pace = wanted;
        double interval = 1.0 / framesPerSecond(wanted);
        // Keep a steady beat at an unchanged rate; after a slow frame or a change of rate, count from now.
        double next = nextFrame + interval;
        if (next <= now || next > now + interval) next = now + interval;
        nextFrame = next;
    }
};

}  // namespace frames
