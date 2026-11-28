#pragma once
// Claude Code alerts, same behaviour as macOS (Sources/ClaudeCodeAlerts.swift).
//
// Claude Code hooks run `Whisku.exe --claude-hook`. That short-lived process reads the hook's JSON
// from stdin and hands the running Whisku a tiny WM_COPYDATA message; the cat then shows a bubble:
// "done" when a session finishes (Stop), "needs you" when Claude waits for an approval
// (Notification / PermissionRequest). Later events of that session tell it you answered, so it closes
// the bubble: the approved tool call finished (PostToolUse / PostToolUseFailure), or you typed a new
// prompt or ended the session (UserPromptSubmit / SessionEnd). Everything stays on this computer:
// nothing is sent over Cat Link.

#include <windows.h>
#include <tlhelp32.h>
#include <gdiplus.h>
#include <optional>
#include <string>
#include <vector>
#include <cwctype>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include "CatLink.hpp"
#include "CatPhysics.hpp"

namespace claude {

constexpr ULONG_PTR COPYDATA_ID = 0x4B43434C;   // 'KCCL'

/// Done and NeedsYou show bubbles. ToolDone (the tool call it waited for has run) and Resumed (a new
/// prompt, or the session ended) only close them.
enum class Kind { Done, NeedsYou, ToolDone, Resumed };

/// Every event Whisku's hook runs for. The first three show bubbles; the rest only close them.
/// (Before 1.3.0 only the first three were set up.)
constexpr const char* HOOK_EVENTS[] = { "Stop", "Notification", "PermissionRequest",
                                        "PostToolUse", "PostToolUseFailure", "UserPromptSubmit", "SessionEnd" };

/// The coding agents whose hooks can tell Whisku a session is done or needs you. Codex uses the same hook
/// events and JSON as Claude Code (plus Interrupt), in its own hooks.json, run through a shell.
enum class Agent { Claude, Codex };

// PreToolUse only for request_permissions: that's how the ChatGPT app's Codex asks for approval (it sends no
// PermissionRequest; the CLI does).
constexpr const char* CODEX_HOOK_EVENTS[] = { "Stop", "PermissionRequest", "PreToolUse", "PostToolUse", "UserPromptSubmit", "Interrupt" };

/// The tool an event's hook is limited to (a regex on the tool name), or nullptr.
inline const char* hookMatcher(Agent agent, const std::string& event) {
    return agent == Agent::Codex && event == "PreToolUse" ? "^request_permissions$" : nullptr;
}

inline std::vector<const char*> hookEvents(Agent agent) {
    if (agent == Agent::Codex) return { std::begin(CODEX_HOOK_EVENTS), std::end(CODEX_HOOK_EVENTS) };
    return { std::begin(HOOK_EVENTS), std::end(HOOK_EVENTS) };
}
inline const wchar_t* agentName(Agent agent) { return agent == Agent::Codex ? L"Codex" : L"Claude Code"; }
/// Shown before the project on bubbles ("Codex · web done"); Claude Code's have none.
inline const wchar_t* bubblePrefix(Agent agent) { return agent == Agent::Codex ? L"Codex \u00B7 " : L""; }
/// What marks Whisku's own hook in the agent's file.
inline const char* hookMarker(Agent agent) { return agent == Agent::Codex ? "--agent-hook codex" : "--claude-hook"; }

/// The command Codex runs (through a shell): the exe's short 8.3 path when it has one without spaces (no
/// quoting to get wrong between shells), else the quoted path.
inline std::wstring codexCommand(const std::wstring& exePath) {
    std::wstring path = exePath;
    wchar_t shortPath[MAX_PATH * 2] = {};
    DWORD n = GetShortPathNameW(exePath.c_str(), shortPath, MAX_PATH * 2);
    if (n > 0 && n < MAX_PATH * 2 && !wcschr(shortPath, L' ')) path = shortPath;
    return (path.find(L' ') != std::wstring::npos ? L"\"" + path + L"\"" : path) + L" --agent-hook codex";
}

struct HookEvent {
    Agent agent = Agent::Claude;
    Kind kind = Kind::Done;
    std::wstring project;
    std::wstring session;
    std::wstring tool;   // toolKey, "" when the event names no tool
};

/// Which tool call an event is about: the tool's name and its text inputs, hashed (64-bit FNV-1a).
/// PermissionRequest and the PostToolUse that follows an approval carry the same input, so their keys
/// match, while other tools finishing in the meantime don't. "" when there's no tool.
inline std::wstring toolKey(const catlink::JsonReader::Value& v) {
    using V = catlink::JsonReader::Value;
    const V* name = v.get("tool_name");
    if (!name || name->type != V::String || name->str.empty()) return L"";
    std::string text = name->str;
    const V* input = v.get("tool_input");
    if (input && input->type == V::Object) {
        std::vector<size_t> order;
        for (size_t i = 0; i < input->keys.size(); ++i) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return input->keys[a] < input->keys[b]; });
        for (size_t i : order) {
            if (input->items[i].type == V::String) text += "\n" + input->keys[i] + "=" + input->items[i].str;
        }
    }
    unsigned long long hash = 0xcbf29ce484222325ULL;
    for (unsigned char b : text) { hash ^= b; hash *= 0x100000001b3ULL; }
    wchar_t buf[20];
    swprintf(buf, 20, L"%llx", hash);
    return buf;
}

/// Hook JSON -> event, or nothing for events the cat ignores.
inline std::optional<HookEvent> parseHook(const std::string& json, Agent agent = Agent::Claude) {
    auto v = catlink::JsonReader::parse(json);
    if (!v || v->type != catlink::JsonReader::Value::Object) return std::nullopt;
    auto str = [&](const char* k) -> std::string {
        const auto* x = v->get(k);
        return x && x->type == catlink::JsonReader::Value::String ? x->str : std::string();
    };
    std::string event = str("hook_event_name");
    HookEvent e;
    if (event == "Stop") {
        e.kind = Kind::Done;
    } else if (event == "PermissionRequest") {
        e.kind = Kind::NeedsYou;
    } else if (event == "PreToolUse") {
        // Only Codex's request_permissions (its approval prompt in the ChatGPT app) needs you.
        if (str("tool_name") != "request_permissions") return std::nullopt;
        e.kind = Kind::NeedsYou;
    } else if (event == "Notification") {
        std::string type = str("notification_type"), msg = str("message");
        for (auto& c : msg) c = (char)tolower((unsigned char)c);
        // "Waiting for your input" repeats a finished turn; auth notices aren't requests.
        if (type == "idle_prompt" || type == "auth_success" || msg.find("waiting for your input") != std::string::npos) return std::nullopt;
        e.kind = Kind::NeedsYou;
    } else if (event == "PostToolUse" || event == "PostToolUseFailure") {
        e.kind = Kind::ToolDone;
    } else if (event == "UserPromptSubmit" || event == "SessionEnd" || event == "Interrupt") {
        e.kind = Kind::Resumed;   // a new prompt, the session ended, or (Codex) you stopped the turn
    } else {
        return std::nullopt;
    }
    e.tool = toolKey(*v);
    std::wstring cwd = catlink::widen(str("cwd"));
    while (!cwd.empty() && (cwd.back() == L'\\' || cwd.back() == L'/')) cwd.pop_back();
    size_t slash = cwd.find_last_of(L"\\/");
    std::wstring folder = slash == std::wstring::npos ? cwd : cwd.substr(slash + 1);
    if (folder.empty() || (folder.size() == 2 && folder[1] == L':')) folder = agentName(agent);
    e.project = folder;
    e.agent = agent;
    e.session = catlink::widen(str("session_id"));
    return e;
}

/// The window the session runs in (VS Code, Windows Terminal, ...): the first ancestor process of
/// this hook process that owns a visible top-level window.
inline HWND findSessionWindow() {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return nullptr;
    std::vector<std::pair<DWORD, DWORD>> procs;   // pid, parent pid
    PROCESSENTRY32W pe = { sizeof(pe) };
    for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) procs.push_back({ pe.th32ProcessID, pe.th32ParentProcessID });
    CloseHandle(snap);

    struct Find { DWORD pid; HWND hwnd; } find = { 0, nullptr };
    DWORD pid = GetCurrentProcessId();
    for (int depth = 0; depth < 12; ++depth) {
        DWORD parent = 0;
        for (auto& p : procs) if (p.first == pid) { parent = p.second; break; }
        if (!parent || parent == pid) break;
        pid = parent;
        find = { pid, nullptr };
        EnumWindows([](HWND w, LPARAM lp) -> BOOL {
            auto* f = reinterpret_cast<Find*>(lp);
            DWORD owner = 0;
            GetWindowThreadProcessId(w, &owner);
            if (owner == f->pid && IsWindowVisible(w) && !GetWindow(w, GW_OWNER) && GetWindowTextLengthW(w) > 0) {
                f->hwnd = w;
                return FALSE;
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&find));
        if (find.hwnd) return find.hwnd;
    }
    return nullptr;
}

/// `Whisku.exe --claude-hook`: read the hook input, tell the running Whisku, exit 0 (never block
/// Claude Code). From a terminal, `--claude-hook done` / `needs` / `answered` sends a test event.
inline int runHook(const wchar_t* ownerClass, const std::wstring& manualKind, Agent agent = Agent::Claude) {
    std::string json;
    HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
    if (in && in != INVALID_HANDLE_VALUE && GetFileType(in) != FILE_TYPE_CHAR && GetFileType(in) != FILE_TYPE_UNKNOWN) {
        char buf[4096];
        DWORD got = 0;
        while (json.size() < (1u << 20) && ReadFile(in, buf, sizeof(buf), &got, nullptr) && got > 0) json.append(buf, got);
    }
    if (json.empty() && !manualKind.empty()) {
        json = manualKind == L"needs"    ? R"({"hook_event_name":"PermissionRequest","cwd":"manual-test","session_id":"manual-test"})"
             : manualKind == L"answered" ? R"({"hook_event_name":"UserPromptSubmit","cwd":"manual-test","session_id":"manual-test"})"
                                         : R"({"hook_event_name":"Stop","cwd":"manual-test","session_id":"manual-test"})";
    }
    auto e = parseHook(json, agent);
    if (!e) return 0;
    HWND owner = FindWindowW(ownerClass, nullptr);
    if (!owner) return 0;
    // Only bubbles need the session's window; PostToolUse runs after every tool call, so stay quick.
    bool bubble = e->kind == Kind::Done || e->kind == Kind::NeedsYou;
    HWND target = bubble ? findSessionWindow() : nullptr;
    const wchar_t* kind = e->kind == Kind::Done ? L"done" : e->kind == Kind::NeedsYou ? L"needs"
                        : e->kind == Kind::ToolDone ? L"tooldone" : L"resumed";
    std::wstring payload = std::wstring(kind) + L"\n" + e->project + L"\n" + e->session
                         + L"\n" + std::to_wstring((unsigned long long)(uintptr_t)target) + L"\n" + e->tool
                         + L"\n" + (agent == Agent::Codex ? L"codex" : L"claude");
    COPYDATASTRUCT cds = {};
    cds.dwData = COPYDATA_ID;
    cds.cbData = (DWORD)((payload.size() + 1) * sizeof(wchar_t));
    cds.lpData = (void*)payload.c_str();
    DWORD_PTR result = 0;
    SendMessageTimeoutW(owner, WM_COPYDATA, 0, (LPARAM)&cds, SMTO_ABORTIFHUNG, 2000, &result);
    return 0;
}

struct Alert {
    int id = 0;
    Agent agent = Agent::Claude;
    Kind kind = Kind::Done;
    std::wstring project, session;
    std::wstring tool;   // toolKey of the tool call waiting for approval ("" if unknown)
    HWND app = nullptr;
    double start = 0;
    float width = 0;   // measured once
    float y = 46.0f;   // shown top edge (canvas y); slides toward its slot when bubbles come and go

    double lifetime() const { return kind == Kind::Done ? 45.0 : 600.0; }
    std::wstring text() const {
        std::wstring name = bubblePrefix(agent) + (project.size() > 18 ? project.substr(0, 17) + L"…" : project);
        return kind == Kind::Done ? name + tr(L" 完成了", L" done") : name + tr(L" 等你确认", L" needs you");
    }
};

class Center {
public:
    std::vector<Alert> alerts;
    bool enabled = true;
    bool sound = true;

    bool needsAttention() const {
        for (auto& a : alerts) if (a.kind == Kind::NeedsYou) return true;
        return false;
    }

    /// A "needs you" bubble that doesn't know its tool call ignores finished tools this long, so a tool
    /// that runs alongside can't close it before PermissionRequest tells it which call it waits for.
    static constexpr double UnknownToolGrace = 3.0;

    /// Returns the new alert, or nullptr if none was shown (disabled, a duplicate, or an event that
    /// only closes bubbles).
    const Alert* receive(Kind kind, const std::wstring& project, const std::wstring& session, HWND app, double now,
                         const std::wstring& tool = L"", Agent agent = Agent::Claude) {
        if (!enabled) return nullptr;
        if (kind == Kind::ToolDone) {
            // You answered: the tool call it was waiting for has run (or failed).
            if (session.empty()) return nullptr;
            eraseIf([&](const Alert& a) {
                return a.kind == Kind::NeedsYou && a.session == session
                    && (a.tool.empty() ? now - a.start >= UnknownToolGrace : a.tool == tool);
            });
            return nullptr;
        }
        if (kind == Kind::Resumed) {
            // You typed a new prompt in that session, or ended it: you've seen its bubbles.
            if (!session.empty()) eraseIf([&](const Alert& a) { return a.session == session; });
            return nullptr;
        }
        // Notification and PermissionRequest often both fire for one approval; keep the first bubble,
        // and learn its tool call from whichever of them names one.
        if (kind == Kind::NeedsYou) {
            for (auto it = alerts.rbegin(); it != alerts.rend(); ++it) {
                if (it->session != session || it->kind != Kind::NeedsYou) continue;
                if (now - it->start >= 3.0) break;
                if (it->tool.empty()) it->tool = tool;
                return nullptr;
            }
        }
        // A newer event for a session replaces its older bubble.
        if (!session.empty()) {
            alerts.erase(std::remove_if(alerts.begin(), alerts.end(), [&](const Alert& a) { return a.session == session; }), alerts.end());
        }
        Alert a;
        a.id = nextId_++;
        a.kind = kind;
        a.project = project.empty() ? L"Claude Code" : project;
        a.session = session;
        a.agent = agent;
        if (kind == Kind::NeedsYou) a.tool = tool;
        a.app = app;
        a.start = now;
        a.y = NewestBubbleY;
        a.width = measure(a.text()) + 22.0f + 13.0f;
        alerts.push_back(a);
        if (alerts.size() > 3) alerts.erase(alerts.begin(), alerts.end() - 3);
        return &alerts.back();
    }

    /// The `kind\nproject\nsession\nhwnd\ntool` message from the hook process (kind: done, needs,
    /// tooldone or resumed; before 1.3.0 there was no tool part).
    const Alert* receivePayload(const std::wstring& payload, double now) {
        std::vector<std::wstring> parts;
        size_t pos = 0;
        while (parts.size() < 6) {
            size_t nl = payload.find(L'\n', pos);
            parts.push_back(payload.substr(pos, nl == std::wstring::npos ? std::wstring::npos : nl - pos));
            if (nl == std::wstring::npos) break;
            pos = nl + 1;
        }
        if (parts.size() < 3) return nullptr;
        Kind kind;
        if (parts[0] == L"done") kind = Kind::Done;
        else if (parts[0] == L"needs") kind = Kind::NeedsYou;
        else if (parts[0] == L"tooldone") kind = Kind::ToolDone;
        else if (parts[0] == L"resumed") kind = Kind::Resumed;
        else return nullptr;
        HWND app = parts.size() > 3 ? (HWND)(uintptr_t)wcstoull(parts[3].c_str(), nullptr, 10) : nullptr;
        std::wstring tool = parts.size() > 4 ? parts[4].substr(0, 40) : L"";
        Agent agent = parts.size() > 5 && parts[5] == L"codex" ? Agent::Codex : Agent::Claude;
        return receive(kind, parts[1].substr(0, 200), parts[2].substr(0, 200), app, now, tool, agent);
    }

    /// The newest bubble sits just above the ears; older ones stack upward (same as macOS).
    static constexpr float NewestBubbleY = 46.0f;
    static constexpr float BubbleSpacing = 23.0f;

    void step(double now) {
        alerts.erase(std::remove_if(alerts.begin(), alerts.end(), [&](const Alert& a) { return now - a.start > a.lifetime(); }), alerts.end());
        float dt = (float)std::clamp(now - lastStep_, 0.0, 0.1);
        lastStep_ = now;
        float follow = std::min(1.0f, dt * 11.0f);
        for (size_t i = 0; i < alerts.size(); ++i) {
            float slot = NewestBubbleY - (float)(alerts.size() - 1 - i) * BubbleSpacing;
            alerts[i].y += (slot - alerts[i].y) * follow;
        }
    }

    /// Clicking a bubble closes it and brings back the window the session runs in.
    void activate(int id) {
        for (size_t i = 0; i < alerts.size(); ++i) {
            if (alerts[i].id != id) continue;
            HWND w = alerts[i].app;
            alerts.erase(alerts.begin() + i);
            if (w && IsWindow(w)) {
                if (IsIconic(w)) ShowWindow(w, SW_RESTORE);
                SetForegroundWindow(w);
            }
            return;
        }
    }

    struct Placed { const Alert* alert; Gdiplus::RectF rect; float alpha; };

    /// Bubbles stack above the cat's head (canvas coordinates); the newest is nearest the cat (bottom).
    std::vector<Placed> layout(double now) const {
        std::vector<Placed> out;
        for (auto& a : alerts) {
            Gdiplus::RectF r(CatPhysics::SeatAnchor.x - a.width / 2.0f, a.y, a.width, 21.0f);
            double age = now - a.start;
            float fadeIn = (float)std::min(1.0, age / 0.25), fadeOut = (float)std::min(1.0, (a.lifetime() - age) / 4.0);
            out.push_back({ &a, r, std::clamp(std::min(fadeIn, fadeOut), 0.0f, 1.0f) });
        }
        return out;
    }

    int hit(Pt canvas, double now) const {
        auto items = layout(now);
        for (auto it = items.rbegin(); it != items.rend(); ++it) {
            Gdiplus::RectF r = it->rect;
            if (canvas.x >= r.X - 3 && canvas.x <= r.X + r.Width + 3 && canvas.y >= r.Y - 3 && canvas.y <= r.Y + r.Height + 3) return it->alert->id;
        }
        return 0;
    }

    void draw(Gdiplus::Graphics& g, double now) const {
        auto items = layout(now);
        if (items.empty()) return;
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        Gdiplus::FontFamily yahei(L"Microsoft YaHei UI");
        const Gdiplus::FontFamily* family = yahei.IsAvailable() ? &yahei : Gdiplus::FontFamily::GenericSansSerif();
        Gdiplus::Font font(family, 11.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        for (size_t i = 0; i < items.size(); ++i) {
            const Alert& a = *items[i].alert;
            Gdiplus::RectF r = items[i].rect;
            bool needs = a.kind == Kind::NeedsYou;
            BYTE al = (BYTE)(items[i].alpha * 255.0f);
            auto alpha = [&](float f) { return (BYTE)(items[i].alpha * f * 255.0f); };

            Gdiplus::GraphicsState state = g.Save();
            float pop = popScale(now - a.start);
            g.TranslateTransform(r.X + r.Width / 2, r.Y + r.Height / 2);
            g.ScaleTransform(pop, pop);
            g.TranslateTransform(-(r.X + r.Width / 2), -(r.Y + r.Height / 2));

            Gdiplus::GraphicsPath pill;
            addPill(pill, r);
            Gdiplus::GraphicsPath shadow;
            addPill(shadow, Gdiplus::RectF(r.X, r.Y + 1.5f, r.Width, r.Height));
            Gdiplus::SolidBrush shadowBrush(Gdiplus::Color(alpha(0.22f), 0, 0, 0));
            g.FillPath(&shadowBrush, &shadow);
            Gdiplus::SolidBrush fill(needs ? Gdiplus::Color(alpha(0.96f), 255, 168, 41) : Gdiplus::Color(alpha(0.9f), 28, 28, 28));
            g.FillPath(&fill, &pill);
            if (i + 1 == items.size()) {   // speech-bubble tail toward the cat
                Gdiplus::PointF tail[3] = { { r.X + r.Width / 2 - 5, r.Y + r.Height - 0.5f },
                                            { r.X + r.Width / 2 + 5, r.Y + r.Height - 0.5f },
                                            { r.X + r.Width / 2 + 1, r.Y + r.Height + 6 } };
                g.FillPolygon(&fill, tail, 3);
            }

            float textX = r.X + 11;
            if (needs) {   // pulsing dot: "waiting for you"
                float pulse = 0.55f + 0.45f * (float)(std::sin((now - a.start) * 5.0) * 0.5 + 0.5);
                Gdiplus::SolidBrush dot(Gdiplus::Color(alpha(pulse), 140, 31, 5));
                g.FillEllipse(&dot, textX, r.Y + r.Height / 2 - 3.5f, 7.0f, 7.0f);
            } else {       // check mark (drawn: GDI+ has no font fallback for ✓)
                Gdiplus::Pen pen(Gdiplus::Color(al, 158, 242, 115), 1.8f);
                pen.SetStartCap(Gdiplus::LineCapRound);
                pen.SetEndCap(Gdiplus::LineCapRound);
                pen.SetLineJoin(Gdiplus::LineJoinRound);
                Gdiplus::PointF check[3] = { { textX + 0.5f, r.Y + 10.5f }, { textX + 3.2f, r.Y + 13.5f }, { textX + 8.0f, r.Y + 7.0f } };
                g.DrawLines(&pen, check, 3);
            }
            textX += 13;
            Gdiplus::SolidBrush ink(needs ? Gdiplus::Color(al, 64, 26, 0) : Gdiplus::Color(al, 158, 242, 115));
            Gdiplus::RectF box;
            std::wstring text = a.text();
            g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &box);
            g.DrawString(text.c_str(), -1, &font, Gdiplus::PointF(textX - 2, r.Y + (r.Height - box.Height) / 2 + 0.5f), &ink);
            g.Restore(state);
        }
    }

private:
    int nextId_ = 1;
    double lastStep_ = 0.0;

    template <class Pred> void eraseIf(Pred pred) {
        alerts.erase(std::remove_if(alerts.begin(), alerts.end(), pred), alerts.end());
    }

    static float popScale(double age) {
        float t = (float)std::min(1.0, age / 0.35);
        return 0.6f + 0.4f * CatPhysics::easeOutBack(t);
    }

    static void addPill(Gdiplus::GraphicsPath& p, const Gdiplus::RectF& r) {
        float d = r.Height;
        p.AddArc(r.X, r.Y, d, d, 90, 180);
        p.AddArc(r.X + r.Width - d, r.Y, d, d, 270, 180);
        p.CloseFigure();
    }

    static float measure(const std::wstring& text) {
        Gdiplus::Bitmap bmp(1, 1, PixelFormat32bppARGB);
        Gdiplus::Graphics g(&bmp);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        Gdiplus::FontFamily yahei(L"Microsoft YaHei UI");
        const Gdiplus::FontFamily* family = yahei.IsAvailable() ? &yahei : Gdiplus::FontFamily::GenericSansSerif();
        Gdiplus::Font font(family, 11.5f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::RectF box;
        g.MeasureString(text.c_str(), -1, &font, Gdiplus::PointF(0, 0), &box);
        return box.Width - 4.0f;
    }
};

/// The `hooks` block for ~/.claude/settings.json (exec form: no shell quoting on Windows).
inline std::wstring settingsSnippet(const std::wstring& exePath, Agent agent = Agent::Claude) {
    std::wstring entry;
    if (agent == Agent::Codex) {
        std::wstring cmd;
        for (wchar_t c : codexCommand(exePath)) {
            if (c == L'\\') cmd += L"\\\\";
            else if (c == L'"') cmd += L"\\\"";
            else cmd += c;
        }
        entry = L"[{ \"hooks\": [{ \"type\": \"command\", \"command\": \"" + cmd + L"\", \"async\": true, \"timeout\": 5 }] }]";
    } else {
        std::wstring path;
        for (wchar_t c : exePath) {
            if (c == L'\\') path += L'/';
            else if (c == L'"') path += L"\\\"";
            else path += c;
        }
        entry = L"[{ \"hooks\": [{ \"type\": \"command\", \"command\": \"" + path +
                L"\", \"args\": [\"--claude-hook\"], \"async\": true, \"timeout\": 5 }] }]";
    }
    std::wstring out = L"{\r\n  \"hooks\": {";
    auto events = hookEvents(agent);
    for (size_t i = 0; i < events.size(); ++i) {
        std::wstring e = entry;
        if (const char* m = hookMatcher(agent, events[i])) e = L"[{ \"matcher\": \"" + catlink::widen(m) + L"\", " + entry.substr(3);
        out += std::wstring(i ? L"," : L"") + L"\r\n    \"" + catlink::widen(events[i]) + L"\": " + e;
    }
    return out + L"\r\n  }\r\n}\r\n";
}

// ---- Setting up the hooks in %USERPROFILE%\.claude\settings.json ----

using JsonValue = catlink::JsonReader::Value;

inline void writeJsonString(std::string& out, const std::string& s) {
    out += '"';
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            default:
                if (c < 0x20) { char buf[8]; snprintf(buf, sizeof(buf), "\\u%04x", c); out += buf; }
                else out += (char)c;
        }
    }
    out += '"';
}

/// JSON text for `v`, keys in their original order, indented by two spaces like Claude Code writes it.
inline void writeJson(std::string& out, const JsonValue& v, int depth = 0) {
    switch (v.type) {
        case JsonValue::Null: out += "null"; break;
        case JsonValue::Bool: out += v.boolean ? "true" : "false"; break;
        case JsonValue::Number: {
            char buf[40];
            if (std::isfinite(v.number) && v.number == std::floor(v.number) && std::fabs(v.number) < 1e15) {
                snprintf(buf, sizeof(buf), "%lld", (long long)v.number);
            } else {   // shortest text that reads back as the same number
                for (int precision = 15; precision <= 17; ++precision) {
                    snprintf(buf, sizeof(buf), "%.*g", precision, v.number);
                    if (strtod(buf, nullptr) == v.number) break;
                }
            }
            out += buf;
            break;
        }
        case JsonValue::String: writeJsonString(out, v.str); break;
        case JsonValue::Array: case JsonValue::Object: {
            bool object = v.type == JsonValue::Object;
            out += object ? '{' : '[';
            for (size_t i = 0; i < v.items.size(); ++i) {
                out += i ? ",\n" : "\n";
                out.append((size_t)(depth + 1) * 2, ' ');
                if (object) { writeJsonString(out, v.keys[i]); out += ": "; }
                writeJson(out, v.items[i], depth + 1);
            }
            if (!v.items.empty()) { out += '\n'; out.append((size_t)depth * 2, ' '); }
            out += object ? '}' : ']';
            break;
        }
    }
}

/// True for a hook entry that runs Whisku for this agent (or Whiskerkey/KuroCat before it).
inline bool isWhiskuHook(const JsonValue& hook, Agent agent = Agent::Claude) {
    if (hook.type != JsonValue::Object) return false;
    const JsonValue* command = hook.get("command");
    if (command && command->type == JsonValue::String && command->str.find(hookMarker(agent)) != std::string::npos) return true;
    const JsonValue* args = hook.get("args");
    if (agent == Agent::Claude && args && args->type == JsonValue::Array) {
        for (auto& a : args->items) if (a.type == JsonValue::String && a.str == "--claude-hook") return true;
    }
    return false;
}

/// The events in `settings` that don't run Whisku's hook yet, or nothing if the hooks section isn't
/// shaped the way Claude Code writes it.
inline std::optional<std::vector<std::string>> missingHookEvents(const JsonValue& settings, Agent agent = Agent::Claude) {
    if (settings.type != JsonValue::Object) return std::nullopt;
    const JsonValue* hooks = settings.get("hooks");
    if (hooks && hooks->type != JsonValue::Object) return std::nullopt;
    std::vector<std::string> missing;
    for (const char* event : hookEvents(agent)) {
        const JsonValue* groups = hooks ? hooks->get(event) : nullptr;
        if (groups && groups->type != JsonValue::Array) return std::nullopt;
        bool ours = false;
        for (size_t i = 0; groups && i < groups->items.size() && !ours; ++i) {
            const JsonValue* list = groups->items[i].type == JsonValue::Object ? groups->items[i].get("hooks") : nullptr;
            for (size_t j = 0; list && list->type == JsonValue::Array && j < list->items.size() && !ours; ++j) ours = isWhiskuHook(list->items[j], agent);
        }
        if (!ours) missing.push_back(event);
    }
    return missing;
}

struct HookSetup {
    enum Result { Added, AlreadySetUp, Unreadable } result = Unreadable;
    std::vector<std::string> added;   // events that got Whisku's hook
    std::string text;                 // the new settings.json (when Added)
};

/// `settings` (Claude Code's settings.json, UTF-8, "" if there's none yet) with Whisku's hook added to
/// every event that lacks it; everything else is kept. `exePath` is this exe.
inline HookSetup addHooks(std::string settings, const std::wstring& exePath, Agent agent = Agent::Claude) {
    if (settings.compare(0, 3, "\xEF\xBB\xBF") == 0) settings.erase(0, 3);   // UTF-8 byte order mark
    if (settings.find_first_not_of(" \t\r\n") == std::string::npos) settings = "{}";
    HookSetup setup;
    auto parsed = catlink::JsonReader::parse(settings);
    if (!parsed) return setup;
    JsonValue root = *parsed;
    auto missing = missingHookEvents(root, agent);
    if (!missing) return setup;
    if (missing->empty()) { setup.result = HookSetup::AlreadySetUp; return setup; }

    auto str = [](const std::string& s) { JsonValue v; v.type = JsonValue::String; v.str = s; return v; };
    auto member = [](JsonValue& object, const std::string& key, JsonValue::Type type) -> JsonValue& {
        for (size_t i = 0; i < object.keys.size(); ++i) if (object.keys[i] == key) return object.items[i];
        JsonValue v;
        v.type = type;
        object.keys.push_back(key);
        object.items.push_back(v);
        return object.items.back();
    };
    std::string path = catlink::narrow(exePath);
    std::replace(path.begin(), path.end(), '\\', '/');
    JsonValue entry;
    entry.type = JsonValue::Object;
    entry.keys = { "type", "command", "args", "async", "timeout" };
    JsonValue args; args.type = JsonValue::Array; args.items = { str("--claude-hook") };
    JsonValue yes; yes.type = JsonValue::Bool; yes.boolean = true;
    JsonValue five; five.type = JsonValue::Number; five.number = 5;
    entry.items = { str("command"), str(path), args, yes, five };
    if (agent == Agent::Codex) {   // Codex: a shell command, no args
        entry.keys = { "type", "command", "async", "timeout" };
        entry.items = { str("command"), str(catlink::narrow(codexCommand(exePath))), yes, five };
    }
    JsonValue group;
    group.type = JsonValue::Object;
    JsonValue list; list.type = JsonValue::Array; list.items = { entry };
    group.keys = { "hooks" };
    group.items = { list };

    JsonValue& hooks = member(root, "hooks", JsonValue::Object);
    for (auto& event : *missing) {
        JsonValue g = group;
        if (const char* m = hookMatcher(agent, event)) {   // e.g. Codex's PreToolUse: request_permissions only
            g.keys.insert(g.keys.begin(), "matcher");
            g.items.insert(g.items.begin(), str(m));
        }
        member(hooks, event, JsonValue::Array).items.push_back(g);
    }
    setup.result = HookSetup::Added;
    setup.added = *missing;
    writeJson(setup.text, root);
    setup.text += "\n";
    return setup;
}

/// `settings` (Claude Code's settings.json, UTF-8) with every hook that starts `oldExe` pointed at `newExe`
/// (both UTF-8 Windows paths). Paths are found as settingsSnippet writes them (forward slashes) or with
/// JSON-escaped backslashes, ignoring case, and replaced in the same form.
inline std::string pointHooks(const std::string& settings, const std::string& oldExe, const std::string& newExe) {
    auto form = [](const std::string& p, bool slashes) {
        std::string out;
        for (char c : p) {
            if (c == '\\') out += slashes ? "/" : "\\\\";
            else out += c;
        }
        return out;
    };
    auto lower = [](std::string s) { for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a'); return s; };
    std::string result = settings;
    for (bool slashes : { true, false }) {
        std::string from = form(oldExe, slashes), to = form(newExe, slashes);
        std::string hay = lower(result), needle = lower(from);
        std::string out;
        size_t pos = 0;
        for (size_t hit; !needle.empty() && (hit = hay.find(needle, pos)) != std::string::npos; pos = hit + needle.size())
            out += result.substr(pos, hit - pos) + to;
        result = out + result.substr(pos);
    }
    return result;
}

}  // namespace claude
