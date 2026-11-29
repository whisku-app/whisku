// The settings window, same as macOS (Sources/SettingsWindow.swift): everything that isn't in the short
// menu, in six tabs (General, Cat, Fun, Alerts, Cat Link, About). A plain native window: a tab strip,
// group boxes, check boxes, drop-down lists and buttons, scaled for the screen's DPI. Changes apply at
// once (there's no OK button). Every page is built once and only shown or hidden, so switching tabs is
// instant; the window fits each page, keeping its top edge in place.
//
// Included by main.cpp inside its anonymous namespace, after the helpers it uses (AppState, regWrite,
// startLink, applyWindowScaleAndPosition, …).

namespace settingsui {

enum Tab { General, Cat, Fun, Alerts, CatLink, About, TabCount };

inline const wchar_t* tabTitle(int tab) {
    switch (tab) {
        case General: return tr(L"通用", L"General");
        case Cat: return tr(L"猫咪", L"Cat");
        case Fun: return tr(L"趣味", L"Fun");
        case Alerts: return tr(L"提醒", L"Alerts");
        case CatLink: return tr(L"猫咪连线", L"Cat Link");
        default: return tr(L"关于", L"About");
    }
}

// Control IDs (WM_COMMAND). Labels and notes have none.
enum Id : int {
    IdTabs = 5000,
    IdRestartAdmin, IdRunAsAdmin, IdLanguage, IdStartWithWindows, IdAlwaysOnTop, IdFullScreenOverlay, IdClickThrough, IdMoveToCorner,
    IdCoat, IdEye, IdKeyboard, IdSize,
    IdKeyBubbles, IdMouseBubbles, IdKeyLabels, IdDemoTyping, IdDemoFoot, IdDemoPet, IdDemoEarbuds, IdDemoMosquito, IdDemoGrumpy, IdDemoYarn, IdDemoWake, IdDemoCover,
    IdClaudeOn, IdClaudeSound, IdTryDone, IdTryNeeds, IdSetUpHooks, IdCopyHooks, IdSetUpCodex, IdCopyCodex,
    IdBreakMinutes, IdBreakPreview,
    IdCreateCode, IdJoinCode, IdJoin, IdReconnect, IdCopyCode, IdDisconnect, IdPause, IdShowFriend, IdNickname,
    IdServer, IdLinkDemo, IdLinkExplain,
    IdCheckUpdate, IdLinks, IdDonate,
};

constexpr UINT_PTR RefreshTimer = 1;
constexpr int ClientWidth = 500;        // DIPs
constexpr const wchar_t* WindowClass = L"WhiskuSettingsWindow";

inline const float Sizes[] = { 0.65f, 0.85f, 1.00f, 1.25f, 1.50f };

struct State {
    HWND hwnd = nullptr;
    HWND tabs = nullptr;
    int tab = General;
    UINT dpi = 96;
    HFONT font = nullptr, titleFont = nullptr;
    HBRUSH background = nullptr;
    std::vector<HWND> pages[TabCount];
    int pageHeight[TabCount] = {};      // pixels below the tab strip
    int stripHeight = 0;                // pixels: the tab strip
    std::vector<HWND> notes;            // grey text
    // Live texts, updated every second.
    HWND keyboardStatus = nullptr, breakNow = nullptr, breakNext = nullptr, linkStatus = nullptr, linkReason = nullptr;
    // Typed text kept across a rebuild.
    std::wstring joinText, nicknameText;
    bool nicknameLoaded = false;
    bool codeError = false;
    std::wstring shape;                 // what the layout was built for (see shapeOf)
    POINT lastTopLeft = { LONG_MIN, LONG_MIN };
};

inline State& state() { static State s; return s; }

inline int px(int dip) { return MulDiv(dip, (int)state().dpi, 96); }

/// The things that change which controls a page has; the window is rebuilt when one of them changes.
inline std::wstring shapeOf(AppState& app) {
    std::wstring s;
    s += l10n::isChinese() ? L"zh;" : L"en;";
    s += app.isElevated ? L"admin;" : L"user;";
    s += app.link.status() != catlink::Status::Off ? L"linkOn;" : L"linkOff;";
    s += app.savedLinkCode.empty() ? L"" : L"saved;";
    s += app.link.paused() ? L"paused;" : L"";
    s += state().codeError ? L"codeError;" : L"";
    s += app.breaks.minutes > 0 ? L"break;" : L"";
    s += app.link.status() == catlink::Status::Reconnecting && !app.link.lastError().empty() ? L"reason;" : L"";
    s += !app.availableUpdateVersion.empty() ? L"update;" : L"";
    s += app.isUpdating ? L"updating;" : L"";
    return s;
}

// ---- Building the pages ----

class Builder {
public:
    Builder(State& st, int tab) : st_(st), tab_(tab), y_(st.stripHeight + px(14)) {}

    int bottom() const { return y_; }

    HWND make(const wchar_t* cls, const std::wstring& text, DWORD style, int x, int y, int w, int h, int id = 0, DWORD exStyle = 0) {
        HWND c = CreateWindowExW(exStyle, cls, text.c_str(), WS_CHILD | style, x, y, w, h, st_.hwnd,
                                 (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
        SendMessageW(c, WM_SETFONT, (WPARAM)st_.font, FALSE);
        st_.pages[tab_].push_back(c);
        return c;
    }

    /// A titled group box around the rows added by `body`.
    template <class F> void group(const std::wstring& title, F body) {
        int top = y_;
        HWND box = make(L"BUTTON", title, BS_GROUPBOX, left(), top, width(), 10);
        y_ += px(24);
        indent_ += px(12);
        body();
        indent_ -= px(12);
        y_ += px(8);
        SetWindowPos(box, nullptr, 0, 0, width(), y_ - top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        y_ += px(10);
    }

    HWND check(const std::wstring& text, int id, bool on) {
        HWND c = make(L"BUTTON", text, BS_AUTOCHECKBOX | WS_TABSTOP, left(), y_, width(), px(22), id);
        SendMessageW(c, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
        y_ += px(28);
        return c;
    }

    /// A label on the left and a drop-down list on the right.
    HWND choice(const std::wstring& label, int id, const std::vector<std::wstring>& items, int selected) {
        make(L"STATIC", label, SS_LEFT | SS_CENTERIMAGE, left(), y_, labelWidth(), px(24));
        HWND c = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, valueLeft(), y_, valueWidth(), px(200), id);
        for (auto& item : items) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)item.c_str());
        SendMessageW(c, CB_SETCURSEL, selected, 0);
        y_ += px(32);
        return c;
    }

    /// A label on the left and a text on the right (returned, for live updates).
    HWND value(const std::wstring& label, const std::wstring& text) {
        make(L"STATIC", label, SS_LEFT | SS_CENTERIMAGE, left(), y_, labelWidth(), px(24));
        HWND v = make(L"STATIC", text, SS_RIGHT | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX, valueLeft(), y_, valueWidth(), px(24));
        y_ += px(28);
        return v;
    }

    /// A label on the left and a button on the right (the habits' Demo buttons).
    HWND labelButton(const std::wstring& label, const std::wstring& button, int id) {
        int bw = buttonWidth(button);
        make(L"STATIC", label, SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, left(), y_, width() - bw - px(8), px(26));
        HWND b = make(L"BUTTON", button, BS_PUSHBUTTON | WS_TABSTOP, left() + width() - bw, y_, bw, px(26), id);
        y_ += px(32);
        return b;
    }

    /// A label on the left and buttons on the right (an agent's Set up / Copy).
    void labelButtons(const std::wstring& label, std::initializer_list<std::pair<std::wstring, int>> list) {
        int total = 0;
        for (auto& [text, id] : list) total += buttonWidth(text) + px(8);
        total -= px(8);
        make(L"STATIC", label, SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, left(), y_, width() - total - px(8), px(26));
        int x = left() + width() - total;
        for (auto& [text, id] : list) {
            int bw = buttonWidth(text);
            make(L"BUTTON", text, BS_PUSHBUTTON | WS_TABSTOP, x, y_, bw, px(26), id);
            x += bw + px(8);
        }
        y_ += px(32);
    }

    /// Up to three buttons in a row.
    void buttons(std::initializer_list<std::pair<std::wstring, int>> list, std::vector<HWND>* out = nullptr) {
        int x = left();
        for (auto& [text, id] : list) {
            int bw = buttonWidth(text);
            HWND b = make(L"BUTTON", text, BS_PUSHBUTTON | WS_TABSTOP, x, y_, bw, px(26), id);
            if (out) out->push_back(b);
            x += bw + px(8);
        }
        y_ += px(34);
    }

    /// Grey text that wraps.
    HWND note(const std::wstring& text) {
        int h = textHeight(text, width());
        HWND n = make(L"STATIC", text, SS_LEFT | SS_NOPREFIX, left(), y_, width(), h);
        st_.notes.push_back(n);
        y_ += h + px(8);
        return n;
    }

    /// A text field with a label on the left and an optional button on the right.
    HWND field(const std::wstring& label, const std::wstring& text, const wchar_t* cue, int id, int limit,
               const std::wstring& button = L"", int buttonId = 0) {
        make(L"STATIC", label, SS_LEFT | SS_CENTERIMAGE, left(), y_, labelWidth(), px(24));
        int bw = button.empty() ? 0 : buttonWidth(button);
        int fw = valueWidth() - (bw ? bw + px(8) : 0);
        HWND e = make(L"EDIT", text, ES_AUTOHSCROLL | WS_TABSTOP, valueLeft(), y_, fw, px(24), id, WS_EX_CLIENTEDGE);
        SendMessageW(e, EM_SETLIMITTEXT, limit, 0);
        if (cue) SendMessageW(e, EM_SETCUEBANNER, TRUE, (LPARAM)cue);
        if (bw) make(L"BUTTON", button, BS_PUSHBUTTON | WS_TABSTOP, valueLeft() + fw + px(8), y_ - px(1), bw, px(26), buttonId);
        y_ += px(32);
        return e;
    }

    /// A label on its own line, then a full-width text field with a button (the pairing code: too long
    /// to fit beside its label).
    HWND wideField(const std::wstring& label, const std::wstring& text, const wchar_t* cue, int id, int limit,
                   const std::wstring& button, int buttonId) {
        make(L"STATIC", label, SS_LEFT | SS_NOPREFIX, left(), y_, width(), px(20));
        y_ += px(22);
        int bw = buttonWidth(button);
        int fw = width() - bw - px(8);
        HWND e = make(L"EDIT", text, ES_AUTOHSCROLL | WS_TABSTOP, left(), y_, fw, px(24), id, WS_EX_CLIENTEDGE);
        SendMessageW(e, EM_SETLIMITTEXT, limit, 0);
        if (cue) SendMessageW(e, EM_SETCUEBANNER, TRUE, (LPARAM)cue);
        make(L"BUTTON", button, BS_PUSHBUTTON | WS_TABSTOP, left() + fw + px(8), y_ - px(1), bw, px(26), buttonId);
        y_ += px(32);
        return e;
    }

    void space(int dip) { y_ += px(dip); }
    void addRaw(HWND c) { st_.pages[tab_].push_back(c); }
    int left() const { return px(20) + indent_; }
    int width() const { return px(ClientWidth - 40) - 2 * indent_; }
    int labelWidth() const { return width() * 9 / 20; }
    int valueLeft() const { return left() + labelWidth() + px(8); }
    int valueWidth() const { return width() - labelWidth() - px(8); }
    int y() const { return y_; }
    void setY(int y) { y_ = y; }

    int buttonWidth(const std::wstring& text) const {
        return std::max(px(76), textWidth(text) + px(24));
    }

    int textWidth(const std::wstring& text) const {
        HDC dc = GetDC(st_.hwnd);
        HGDIOBJ old = SelectObject(dc, st_.font);
        SIZE sz = {};
        GetTextExtentPoint32W(dc, text.c_str(), (int)text.size(), &sz);
        SelectObject(dc, old);
        ReleaseDC(st_.hwnd, dc);
        return sz.cx;
    }

    int textHeight(const std::wstring& text, int width) const {
        HDC dc = GetDC(st_.hwnd);
        HGDIOBJ old = SelectObject(dc, st_.font);
        RECT r = { 0, 0, width, 0 };
        DrawTextW(dc, text.c_str(), -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
        SelectObject(dc, old);
        ReleaseDC(st_.hwnd, dc);
        return r.bottom - r.top;
    }

private:
    State& st_;
    int tab_;
    int y_;
    int indent_ = 0;
};

inline std::wstring linkStatusText(AppState& app) {
    std::string fname = app.link.friendName();
    std::wstring friendW = fname.empty() ? tr(L"朋友", L"your friend") : catlink::widen(fname);
    switch (app.link.status()) {
        case catlink::Status::Off: return tr(L"未连线", L"Not linked");
        case catlink::Status::Connecting: return tr(L"正在连接服务器…", L"Connecting to the server…");
        case catlink::Status::WaitingForFriend: return tr(L"已连接，等待朋友输入配对码", L"Connected, waiting for your friend to enter the code");
        case catlink::Status::Linked: return tr(L"已和 ", L"Linked with ") + friendW + tr(L" 连线 ●", L" ●");
        case catlink::Status::FriendOffline: return friendW + tr(L" 已离线，等待对方回来", L" is offline, waiting for them to come back");
        case catlink::Status::Reconnecting: return tr(L"网络中断，正在重新连接…", L"Network lost, reconnecting…");
        case catlink::Status::FriendPaused: return friendW + tr(L" 暂停了分享，暂时看不到 TA 的猫", L" paused sharing, so their cat is hidden");
    }
    return L"";
}

inline std::wstring keyboardStatusText(AppState& app) {
    return app.input.isRawInputRegistered
        ? tr(L"● 硬件级全状态监听中 (Raw Input 游戏/打字)", L"● Hardware-level listening (Raw Input, typing and games)")
        : tr(L"⚠ Raw Input 未启动", L"⚠ Raw Input not running");
}

inline int sizeIndex(float scale) {
    int best = 2;
    for (int i = 0; i < 5; ++i) if (std::fabs(Sizes[i] - scale) < std::fabs(Sizes[best] - scale)) best = i;
    return best;
}

inline int breakIndex(int minutes) {
    for (int i = 0; i < 5; ++i) if (breaks::Center::Choices[i] == minutes) return i;
    return 2;
}

inline void buildGeneral(AppState& app, Builder& b) {
    State& st = state();
    b.group(tr(L"键盘", L"Keyboard"), [&] {
        st.keyboardStatus = b.value(tr(L"键盘监听", L"Listening"), keyboardStatusText(app));
        if (app.isElevated) {
            b.value(tr(L"管理员权限", L"Administrator"), tr(L"✓ 已以管理员身份运行", L"✓ Running as administrator"));
        } else {
            b.labelButton(tr(L"游戏里键盘没反应时", L"If keys don't show in a game"), tr(L"以管理员身份重新启动", L"Restart as administrator"), IdRestartAdmin);
        }
        b.check(tr(L"每次启动都以管理员身份运行", L"Always run as administrator"), IdRunAsAdmin, app.settings.runAsAdmin);
    });
    b.group(tr(L"窗口", L"Window"), [&] {
        int lang = (int)l10n::current();
        b.choice(L"语言 / Language", IdLanguage, { L"跟随系统 / System", L"中文", L"English" }, lang);
        b.check(tr(L"开机自动启动", L"Start with Windows"), IdStartWithWindows, isAutoStartEnabled());
        b.check(tr(L"窗口置顶显示", L"Always on top"), IdAlwaysOnTop, app.settings.alwaysOnTop);
        b.check(tr(L"在全屏游戏和应用上方显示", L"Show over full-screen games and apps"), IdFullScreenOverlay, app.settings.fullScreenOverlay);
        b.check(tr(L"完全鼠标穿透", L"Full click-through"), IdClickThrough, app.settings.fullClickThrough);
        b.note(tr(L"点击会穿过小猫。按 Ctrl+Alt+Shift+P 开关它；按住 Alt 仍可右键或拖动小猫。",
                  L"Clicks go through the cat. Ctrl+Alt+Shift+P turns it on or off; hold Alt to right-click or drag the cat anyway."));
        b.buttons({ { tr(L"移回右下角", L"Move to the bottom-right corner"), IdMoveToCorner } });
    });
}

inline void buildCat(AppState& app, Builder& b) {
    b.group(tr(L"外观", L"Look"), [&] {
        b.choice(tr(L"皮肤", L"Coat"), IdCoat, {
            tr(L"经典小黑猫 (原版)", L"Classic black cat (original)"), tr(L"挖煤暹罗猫", L"Seal-point Siamese"),
            tr(L"美短（银虎斑加白）", L"American Shorthair (silver tabby & white)"), tr(L"橘白猫", L"Orange & white") },
            (int)app.settings.coatTheme);
        b.note(tr(L"换皮肤时会换上它自己的瞳色，之后还可以再改。", L"A new coat comes with its own eye color, which you can change afterwards."));
        b.choice(tr(L"瞳色", L"Eye color"), IdEye, {
            tr(L"经典荧光黄绿 (原版)", L"Classic neon chartreuse (original)"), tr(L"暹罗宝石蓝", L"Siamese sapphire blue"),
            tr(L"琥珀金瞳", L"Amber gold"), tr(L"冰晶浅蓝", L"Ice blue"), tr(L"柔和琥珀", L"Soft amber"), tr(L"淡金青绿", L"Pale gold-green") },
            (int)app.settings.eyeTheme);
        b.choice(tr(L"键盘配色", L"Keyboard colors"), IdKeyboard, {
            tr(L"经典奶白暖黄 (原版)", L"Classic cream & warm yellow (original)"), tr(L"暗夜极客黑", L"Midnight hacker black"),
            tr(L"复古奶油灰", L"Retro cream grey") },
            (int)app.settings.keyboardTheme);
    });
    b.group(tr(L"大小", L"Size"), [&] {
        b.choice(tr(L"尺寸", L"Size"), IdSize, {
            tr(L"迷你 (0.65x)", L"Mini (0.65x)"), tr(L"偏小 (0.85x)", L"Small (0.85x)"), tr(L"标准 (1x)", L"Standard (1x)"),
            tr(L"偏大 (1.25x)", L"Large (1.25x)"), tr(L"超大 (1.5x)", L"Extra large (1.5x)") },
            sizeIndex(app.settings.scale));
    });
}

inline void buildFun(AppState& app, Builder& b) {
    b.group(tr(L"气泡和键盘", L"Bubbles and keyboard"), [&] {
        b.check(tr(L"显示按键气泡 ([S] [W] [⇧])", L"Show key bubbles ([S] [W] [⇧])"), IdKeyBubbles, app.settings.showKeyBadges);
        b.check(tr(L"显示鼠标点击气泡 ([左键] [右键])", L"Show mouse click bubbles ([Left] [Right])"), IdMouseBubbles, app.settings.showMouseBadges);
        b.check(tr(L"显示键盘字符", L"Show key labels"), IdKeyLabels, app.settings.showKeyLegends);
    });
    b.group(tr(L"小猫的小动作", L"The cat's habits"), [&] {
        const wchar_t* demo = tr(L"演示", L"Demo");
        b.labelButton(tr(L"你按键时，它跟着打字", L"Types when you press keys"), demo, IdDemoTyping);
        b.labelButton(tr(L"3 键同时按时，用脚按其中一个", L"3 keys at once: presses one with a foot"), demo, IdDemoFoot);
        b.labelButton(tr(L"摸头、摸背时闭眼", L"Closes its eyes when petted"), demo, IdDemoPet);
        b.labelButton(tr(L"连接耳机时戴上 AirPods", L"Wears AirPods with headphones"), demo, IdDemoEarbuds);
        b.labelButton(tr(L"睡着时会有蚊子来捣乱", L"A mosquito visits while it sleeps"), demo, IdDemoMosquito);
        b.labelButton(tr(L"一直摸它的尾巴会生气", L"Gets grumpy if you keep touching its tail"), demo, IdDemoGrumpy);
        b.labelButton(tr(L"你不在时，偶尔玩毛线球", L"Plays with a ball of yarn while you're away"), demo, IdDemoYarn);
        b.labelButton(tr(L"睡 30–40 分钟后醒来，伸懒腰、打哈欠", L"Wakes up after a 30–40 minute nap: stretches and yawns"), demo, IdDemoWake);
        b.labelButton(tr(L"你输入密码时，它捂住眼睛", L"Covers its eyes while you type a password"), demo, IdDemoCover);
    });
}

inline void buildAlerts(AppState& app, Builder& b) {
    State& st = state();
    b.group(tr(L"AI 助手提醒", L"AI agent alerts"), [&] {
        b.check(tr(L"会话完成或等你确认时提醒", L"Alert when a session is done or needs you"), IdClaudeOn, app.claude.enabled);
        b.check(tr(L"提示音", L"Sound"), IdClaudeSound, app.claude.sound);
        b.buttons({ { tr(L"试一下「完成了」", L"Try “done”"), IdTryDone }, { tr(L"试一下「等你确认」", L"Try “needs you”"), IdTryNeeds } });
        b.labelButtons(L"Claude Code", { { tr(L"设置钩子", L"Set up hooks"), IdSetUpHooks }, { tr(L"复制钩子设置", L"Copy hook settings"), IdCopyHooks } });
        b.labelButtons(L"Codex", { { tr(L"设置钩子", L"Set up hooks"), IdSetUpCodex }, { tr(L"复制钩子设置", L"Copy hook settings"), IdCopyCodex } });
        b.note(tr(L"Codex 要你先信任一次新钩子才会运行：ChatGPT 应用的「设置 → Hooks」，或 Codex 命令行的 /hooks。",
                  L"Codex runs a new hook only after you trust it once: Settings \u2192 Hooks in the ChatGPT app, or /hooks in the Codex CLI."));
        b.note(tr(L"AI 助手提醒只在本机显示，不会通过猫咪连线发给朋友。", L"AI agent alerts stay on this computer and never go over Cat Link."));
    });
    b.group(tr(L"休息提醒", L"Break reminder"), [&] {
        std::vector<std::wstring> items;
        for (int m : breaks::Center::Choices) items.push_back(m == 0 ? std::wstring(tr(L"关闭", L"Off")) : breaks::duration(m * 60.0));
        b.choice(tr(L"工作多久后提醒", L"Remind me after working"), IdBreakMinutes, items, breakIndex(app.breaks.minutes));
        if (app.breaks.minutes > 0) {
            double now = breaks::clock();
            st.breakNow = b.value(tr(L"现在", L"Now"), app.breaks.statusText(now));
            st.breakNext = b.value(tr(L"下次提醒", L"Next reminder"), app.breaks.nextBreakText(now));
        }
        b.buttons({ { tr(L"预览提醒", L"Preview the reminder"), IdBreakPreview } });
        b.note(tr(L"离开 15 分钟、点「好的」后离开 2 分钟，或锁屏 2 分钟，都算休息。",
                  L"A break is 15 minutes without the mouse or keyboard, 2 minutes away after you click OK, or 2 minutes with the screen locked."));
    });
}

inline void buildCatLink(AppState& app, Builder& b) {
    State& st = state();
    bool on = app.link.status() != catlink::Status::Off;
    b.group(tr(L"连线", L"Link"), [&] {
        st.linkStatus = b.value(tr(L"状态", L"Status"), linkStatusText(app));
        if (app.link.status() == catlink::Status::Reconnecting && !app.link.lastError().empty()) {
            st.linkReason = b.value(tr(L"原因", L"Reason"), app.link.lastError());
        }
        if (on) {
            std::wstring code = app.link.code() ? app.link.code()->display() : L"";
            b.value(tr(L"配对码", L"Pairing code"), code);
            b.buttons({ { tr(L"复制配对码", L"Copy code"), IdCopyCode }, { tr(L"断开连线", L"Disconnect"), IdDisconnect } });
        } else {
            b.buttons({ { tr(L"创建配对码，邀请朋友…", L"Create a pairing code to invite a friend…"), IdCreateCode } });
            b.wideField(tr(L"或者输入朋友的配对码：", L"Or enter a friend's pairing code:"), st.joinText,
                        L"WK-C-XXXX-XXXX-XXXX-XXXX-XXXX", IdJoinCode, 40, tr(L"连线", L"Link"), IdJoin);
            if (st.codeError) {
                b.note(tr(L"配对码不对：请检查是否完整复制（WK- 开头，共 5 组 4 个字符）。",
                          L"That code isn't right: check that you copied all of it (it starts with WK- and has 5 groups of 4 characters)."));
            }
            if (!app.savedLinkCode.empty()) {
                b.buttons({ { tr(L"重新连线（", L"Reconnect (") + app.savedLinkCode + tr(L"）", L")"), IdReconnect } });
            }
        }
    });
    b.group(tr(L"分享", L"Sharing"), [&] {
        b.check(tr(L"暂停分享我的猫", L"Pause sharing my cat"), IdPause, app.link.paused());
        if (app.link.paused()) b.note(tr(L"朋友看不到你的猫，也收不到你的任何动作。", L"Your friend can't see your cat or any of your activity."));
        b.check(tr(L"显示朋友的猫", L"Show my friend's cat"), IdShowFriend, app.showFriendCat);
    });
    b.group(tr(L"我的猫", L"My cat"), [&] {
        if (!st.nicknameLoaded) { st.nicknameText = app.nickname; st.nicknameLoaded = true; }
        b.field(tr(L"我的昵称", L"My nickname"), st.nicknameText, tr(L"未设置", L"Not set"), IdNickname, 16);
        b.choice(tr(L"新配对码使用的服务器", L"Server for new pairing codes"), IdServer,
                 { tr(L"EMQX 国际（美国）", L"EMQX global (US)"), tr(L"EMQX 中国（上海）", L"EMQX China (Shanghai)") },
                 app.linkServer == 'C' ? 1 : 0);
        b.note(tr(L"昵称会显示在朋友屏幕上你的猫的上方，最多 16 个字。", L"Your nickname shows above your cat on your friend's screen (up to 16 characters)."));
    });
    b.buttons({ { tr(L"演示：模拟一位朋友", L"Demo: pretend friend"), IdLinkDemo }, { tr(L"对方能看到什么？", L"What does my friend see?"), IdLinkExplain } });
}

inline void buildAbout(AppState& app, Builder& b) {
    State& st = state();
    int top = b.y();
    HWND icon = b.make(L"STATIC", L"", SS_ICON | SS_REALSIZECONTROL, b.left(), top, px(56), px(56));
    HICON big = (HICON)LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, px(56), px(56), LR_DEFAULTCOLOR);
    if (big) SendMessageW(icon, STM_SETICON, (WPARAM)big, 0);
    int x = b.left() + px(72);
    HWND name = b.make(L"STATIC", L"Whisku", SS_LEFT | SS_NOPREFIX, x, top + px(4), px(300), px(30));
    SendMessageW(name, WM_SETFONT, (WPARAM)st.titleFont, FALSE);
    std::wstring version = tr(L"版本 ", L"Version ") + std::wstring(APP_VERSION);
    HWND ver = b.make(L"STATIC", version, SS_LEFT | SS_NOPREFIX, x, top + px(34), px(300), px(20));
    st.notes.push_back(ver);
    b.setY(top + px(68));
    if (!app.availableUpdateVersion.empty()) {
        std::wstring text = app.isUpdating ? tr(L"⏳ 正在下载 ", L"⏳ Downloading ") + app.availableUpdateVersion + L"…"
                                           : tr(L"\U0001F195 更新到 ", L"\U0001F195 Update to ") + app.availableUpdateVersion;
        std::vector<HWND> made;
        b.buttons({ { text, IdCheckUpdate } }, &made);
        if (app.isUpdating && !made.empty()) EnableWindow(made[0], FALSE);
    } else {
        b.buttons({ { tr(L"检查更新", L"Check for updates"), IdCheckUpdate } });
    }
    std::wstring links = std::wstring(L"<a href=\"https://github.com/whisku-app/whisku/releases\">") + tr(L"更新记录", L"What's new")
                       + L"</a>      <a href=\"https://github.com/whisku-app/whisku\">" + tr(L"GitHub 上的 Whisku", L"Whisku on GitHub") + L"</a>";
    b.make(WC_LINK, links, WS_TABSTOP, b.left(), b.y(), b.width(), px(22), IdLinks);
    b.space(30);
    b.labelButton(tr(L"请猫咪吃个小鱼干", L"Buy the cat a treat"), tr(L"赞助", L"Donate"), IdDonate);
    b.note(tr(L"Whisku 是免费的。喜欢的话，可以在网站上用微信、支付宝或 Ko-fi 支持一下。捐不捐，它都一样好用。",
              L"Whisku is free. If you enjoy it, you can chip in on the website by card, PayPal, WeChat Pay or Alipay. It works the same either way."));
    b.space(14);
    b.note(tr(L"Whisku 基于 chanke17 的 KuroCat v1.3.3，美短和橘白猫两款皮肤由 andyforfun168 制作。",
              L"Whisku started from KuroCat v1.3.3 by chanke17, with the Shorthair and Orange & white coats by andyforfun168."));
}

/// Destroys and rebuilds every page (after a language, DPI or layout change), keeping the shown tab.
inline void rebuild(AppState& app) {
    State& st = state();
    HWND hwnd = st.hwnd;
    SendMessageW(hwnd, WM_SETREDRAW, FALSE, 0);
    // Keep what was typed.
    if (HWND e = GetDlgItem(hwnd, IdJoinCode)) { wchar_t buf[64] = {}; GetWindowTextW(e, buf, 64); st.joinText = buf; }
    if (HWND e = GetDlgItem(hwnd, IdNickname)) { wchar_t buf[64] = {}; GetWindowTextW(e, buf, 64); st.nicknameText = buf; }
    for (auto& page : st.pages) { for (HWND c : page) DestroyWindow(c); page.clear(); }
    if (st.tabs) DestroyWindow(st.tabs);
    st.notes.clear();
    st.keyboardStatus = st.breakNow = st.breakNext = st.linkStatus = st.linkReason = nullptr;
    if (st.font) DeleteObject(st.font);
    if (st.titleFont) DeleteObject(st.titleFont);

    st.dpi = GetDpiForWindow(hwnd);
    NONCLIENTMETRICSW ncm = { sizeof(ncm) };
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0, st.dpi);
    st.font = CreateFontIndirectW(&ncm.lfMessageFont);
    LOGFONTW title = ncm.lfMessageFont;
    title.lfHeight = title.lfHeight * 17 / 10;
    title.lfWeight = FW_SEMIBOLD;
    st.titleFont = CreateFontIndirectW(&title);

    // The tab strip across the top (only the tabs: each page sits below it on the window's background).
    st.tabs = CreateWindowExW(0, WC_TABCONTROLW, L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_CLIPSIBLINGS | TCS_FOCUSNEVER,
                              px(12), px(10), px(ClientWidth - 24), px(30), hwnd, (HMENU)(INT_PTR)IdTabs,
                              GetModuleHandleW(nullptr), nullptr);
    SendMessageW(st.tabs, WM_SETFONT, (WPARAM)st.font, FALSE);
    for (int t = 0; t < TabCount; ++t) {
        TCITEMW item = {};
        item.mask = TCIF_TEXT;
        item.pszText = const_cast<wchar_t*>(tabTitle(t));
        SendMessageW(st.tabs, TCM_INSERTITEMW, t, (LPARAM)&item);
    }
    RECT itemRect = {};
    SendMessageW(st.tabs, TCM_GETITEMRECT, 0, (LPARAM)&itemRect);
    int stripH = (itemRect.bottom - itemRect.top) + px(4);
    SetWindowPos(st.tabs, nullptr, 0, 0, px(ClientWidth - 24), stripH, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    st.stripHeight = px(10) + stripH;

    void (*builders[TabCount])(AppState&, Builder&) = { buildGeneral, buildCat, buildFun, buildAlerts, buildCatLink, buildAbout };
    for (int t = 0; t < TabCount; ++t) {
        Builder b(st, t);
        builders[t](app, b);
        st.pageHeight[t] = b.bottom() + px(10);
    }
    st.shape = shapeOf(app);
    SendMessageW(hwnd, WM_SETREDRAW, TRUE, 0);
}

/// Shows a tab's page, hides the others, and fits the window to it (top edge fixed), all at once.
inline void showTab(int tab) {
    State& st = state();
    if (tab < 0 || tab >= TabCount) tab = General;
    st.tab = tab;
    SendMessageW(st.hwnd, WM_SETREDRAW, FALSE, 0);
    SendMessageW(st.tabs, TCM_SETCURSEL, tab, 0);
    for (int t = 0; t < TabCount; ++t) for (HWND c : st.pages[t]) ShowWindow(c, t == tab ? SW_SHOWNA : SW_HIDE);
    RECT r = { 0, 0, px(ClientWidth), st.pageHeight[tab] };
    DWORD style = (DWORD)GetWindowLongPtrW(st.hwnd, GWL_STYLE), exStyle = (DWORD)GetWindowLongPtrW(st.hwnd, GWL_EXSTYLE);
    AdjustWindowRectExForDpi(&r, style, FALSE, exStyle, st.dpi);
    SetWindowPos(st.hwnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    SendMessageW(st.hwnd, WM_SETREDRAW, TRUE, 0);
    RedrawWindow(st.hwnd, nullptr, nullptr, RDW_ERASE | RDW_FRAME | RDW_INVALIDATE | RDW_ALLCHILDREN);
}

// ---- Keeping the controls in step with the app (every second, and after each change) ----

inline void setCheck(int id, bool on) {
    if (HWND c = GetDlgItem(state().hwnd, id)) {
        if ((SendMessageW(c, BM_GETCHECK, 0, 0) == BST_CHECKED) != on) SendMessageW(c, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}

inline void setChoice(int id, int index) {
    if (HWND c = GetDlgItem(state().hwnd, id)) {
        if ((int)SendMessageW(c, CB_GETCURSEL, 0, 0) != index && !SendMessageW(c, CB_GETDROPPEDSTATE, 0, 0)) SendMessageW(c, CB_SETCURSEL, index, 0);
    }
}

inline void setText(HWND c, const std::wstring& text) {
    if (!c) return;
    wchar_t buf[512] = {};
    GetWindowTextW(c, buf, 512);
    if (text != buf) SetWindowTextW(c, text.c_str());
}

inline void enable(int id, bool on) {
    if (HWND c = GetDlgItem(state().hwnd, id)) EnableWindow(c, on);
}

inline void refresh(AppState& app) {
    State& st = state();
    if (!st.hwnd) return;
    if (shapeOf(app) != st.shape) {
        rebuild(app);
        showTab(st.tab);
        return;
    }
    setText(st.keyboardStatus, keyboardStatusText(app));
    double now = breaks::clock();
    setText(st.breakNow, app.breaks.statusText(now));
    setText(st.breakNext, app.breaks.nextBreakText(now));
    setText(st.linkStatus, linkStatusText(app));
    setText(st.linkReason, app.link.lastError());
    setCheck(IdRunAsAdmin, app.settings.runAsAdmin);
    setCheck(IdStartWithWindows, isAutoStartEnabled());
    setCheck(IdAlwaysOnTop, app.settings.alwaysOnTop);
    setCheck(IdFullScreenOverlay, app.settings.fullScreenOverlay);
    setCheck(IdClickThrough, app.settings.fullClickThrough);
    setChoice(IdCoat, (int)app.settings.coatTheme);
    setChoice(IdEye, (int)app.settings.eyeTheme);
    setChoice(IdKeyboard, (int)app.settings.keyboardTheme);
    setChoice(IdSize, sizeIndex(app.settings.scale));
    setCheck(IdKeyBubbles, app.settings.showKeyBadges);
    setCheck(IdMouseBubbles, app.settings.showMouseBadges);
    setCheck(IdKeyLabels, app.settings.showKeyLegends);
    setCheck(IdClaudeOn, app.claude.enabled);
    setCheck(IdClaudeSound, app.claude.sound);
    enable(IdClaudeSound, app.claude.enabled);
    enable(IdTryDone, app.claude.enabled);
    enable(IdTryNeeds, app.claude.enabled);
    setChoice(IdBreakMinutes, breakIndex(app.breaks.minutes));
    setCheck(IdPause, app.link.paused());
    setCheck(IdShowFriend, app.showFriendCat);
    setChoice(IdServer, app.linkServer == 'C' ? 1 : 0);
}

// ---- Acting on the controls ----

inline void saveNickname(AppState& app) {
    State& st = state();
    HWND e = GetDlgItem(st.hwnd, IdNickname);
    if (!e) return;
    wchar_t buf[64] = {};
    GetWindowTextW(e, buf, 64);
    std::wstring name = buf;
    while (!name.empty() && iswspace(name.back())) name.pop_back();
    while (!name.empty() && iswspace(name.front())) name.erase(name.begin());
    if (name.size() > 16) name.resize(16);
    st.nicknameText = name;
    if (name == app.nickname) return;
    app.nickname = name;
    regWrite(L"LinkNickname", &app.nickname, 0);
    app.link.profileChanged();
}

inline void joinFromField(AppState& app) {
    State& st = state();
    wchar_t buf[64] = {};
    GetWindowTextW(GetDlgItem(st.hwnd, IdJoinCode), buf, 64);
    auto code = catlink::Code::parse(buf);
    st.codeError = !code;
    if (code) { st.joinText.clear(); startLink(app, *code); }
    else st.joinText = buf;
}

inline void languageChosen(AppState& app, int index);

inline void onCommand(AppState& app, int id, int notification) {
    State& st = state();
    auto checked = [&](int i) { return SendMessageW(GetDlgItem(st.hwnd, i), BM_GETCHECK, 0, 0) == BST_CHECKED; };
    auto chosen = [&](int i) { return (int)SendMessageW(GetDlgItem(st.hwnd, i), CB_GETCURSEL, 0, 0); };
    bool isChoice = id == IdLanguage || id == IdCoat || id == IdEye || id == IdKeyboard || id == IdSize || id == IdBreakMinutes || id == IdServer;
    if (isChoice && notification != CBN_SELCHANGE) return;
    if (id == IdNickname) { if (notification == EN_KILLFOCUS) saveNickname(app); return; }
    if (id == IdJoinCode) return;
    switch (id) {
        case IdRestartAdmin:
            if (relaunchSelfElevated(L"--takeover --no-elevate")) quitApp(app);
            return;
        case IdRunAsAdmin:
            app.settings.runAsAdmin = checked(id);
            app.settings.saveToRegistry();
            if (app.settings.runAsAdmin && !app.isElevated && relaunchSelfElevated(L"--takeover --no-elevate")) quitApp(app);
            break;
        case IdLanguage: languageChosen(app, chosen(id)); return;
        case IdStartWithWindows: setAutoStartEnabled(checked(id)); break;
        case IdAlwaysOnTop:
            app.settings.alwaysOnTop = checked(id);
            applyWindowScaleAndPosition(app, false);
            break;
        case IdFullScreenOverlay:
            app.settings.fullScreenOverlay = checked(id);
            app.settings.saveToRegistry();
            updateFullScreenHiding(app, isForegroundFullscreen());   // takes effect at once
            break;
        case IdClickThrough:
            app.settings.fullClickThrough = checked(id);
            app.settings.saveToRegistry();
            break;
        case IdMoveToCorner:
            app.settings.posX = -99999;
            app.settings.posY = -99999;
            applyWindowScaleAndPosition(app, false);
            break;
        case IdCoat: {
            auto coat = (CatCoatTheme)std::clamp(chosen(id), 0, 3);
            app.settings.coatTheme = coat;   // a new coat comes with its own eye color
            app.settings.eyeTheme = defaultEyeFor(coat);
            app.settings.saveToRegistry();
            app.link.profileChanged();
            break;
        }
        case IdEye:
            app.settings.eyeTheme = (EyeColorTheme)std::clamp(chosen(id), 0, 5);
            app.settings.saveToRegistry();
            app.link.profileChanged();
            break;
        case IdKeyboard:
            app.settings.keyboardTheme = (KeyboardTheme)std::clamp(chosen(id), 0, 2);
            app.settings.saveToRegistry();
            app.link.profileChanged();
            break;
        case IdSize:
            app.settings.scale = Sizes[std::clamp(chosen(id), 0, 4)];
            applyWindowScaleAndPosition(app, true);
            break;
        case IdKeyBubbles: app.settings.showKeyBadges = checked(id); app.settings.saveToRegistry(); break;
        case IdMouseBubbles: app.settings.showMouseBadges = checked(id); app.settings.saveToRegistry(); break;
        case IdKeyLabels: app.settings.showKeyLegends = checked(id); app.settings.saveToRegistry(); break;
        case IdDemoTyping:
            app.demoActive = true;
            app.demoStartTime = nowSeconds();
            app.demoStepIdx = 0;
            break;
        case IdDemoFoot: app.physics.demoFoot(app.settings); break;
        case IdDemoPet: app.physics.demoPetting(); break;
        case IdDemoEarbuds: app.physics.demoEarbuds(); break;
        case IdDemoMosquito: app.physics.summonMosquito(); break;
        case IdDemoGrumpy: app.physics.demoGrumpyTail(); break;
        case IdDemoYarn: app.physics.demoYarn(); break;
        case IdDemoWake: app.physics.demoWakeUp(); break;
        case IdDemoCover: app.physics.demoCoverEyes(); break;
        case IdClaudeOn:
            app.claude.enabled = checked(id);
            if (!app.claude.enabled) app.claude.alerts.clear();
            regWrite(L"ClaudeAlerts", nullptr, app.claude.enabled ? 1 : 0);
            break;
        case IdClaudeSound:
            app.claude.sound = checked(id);
            regWrite(L"ClaudeAlertSound", nullptr, app.claude.sound ? 1 : 0);
            break;
        case IdTryDone: onClaudeAlert(app, app.claude.receive(claude::Kind::Done, L"Whisku", L"menu-test-done", nullptr, nowSeconds())); break;
        case IdTryNeeds: onClaudeAlert(app, app.claude.receive(claude::Kind::NeedsYou, L"Whisku", L"menu-test-needs", nullptr, nowSeconds())); break;
        case IdSetUpHooks:
        case IdSetUpCodex: {
            claude::Agent agent = id == IdSetUpCodex ? claude::Agent::Codex : claude::Agent::Claude;
            reportHookSetup(st.hwnd, installAgentHooks(agent), agent);
            break;
        }
        case IdCopyHooks:
        case IdCopyCodex: {
            claude::Agent agent = id == IdCopyCodex ? claude::Agent::Codex : claude::Agent::Claude;
            writeClipboardText(st.hwnd, claude::settingsSnippet(currentExePath(), agent));
            std::wstring where = agentHooksShownPath(agent);
            MessageBoxW(st.hwnd,
                (tr(L"把它合并到 ", L"Merge it into the \"hooks\" section of ") + where
                 + tr(L" 的 \"hooks\" 里。之后每当一个会话完成，或者等你确认时，小猫都会提醒你；你回应后，气泡就会消失。\n\n",
                      L". From then on, the cat tells you whenever a session finishes or needs your OK, and closes the bubble once you answer.\n\n")
                 + afterHookSetupNote(agent)).c_str(),
                (tr(L"已复制 ", L"") + std::wstring(claude::agentName(agent)) + tr(L" 钩子设置", L" hook settings copied")).c_str(), MB_OK | MB_ICONINFORMATION);
            break;
        }
        case IdBreakMinutes: {
            int m = breaks::Center::Choices[std::clamp(chosen(id), 0, 4)];
            app.breaks.setMinutes(m, breaks::clock());
            regWrite(L"BreakReminderMinutes", nullptr, (DWORD)m);
            break;
        }
        case IdBreakPreview: app.breaks.showPreview(breaks::clock()); break;
        case IdCreateCode: handleLinkCommand(app, CMD_LINK_CREATE); break;
        case IdJoin: joinFromField(app); break;
        case IdReconnect: handleLinkCommand(app, CMD_LINK_RECONNECT); break;
        case IdCopyCode: handleLinkCommand(app, CMD_LINK_COPY); break;
        case IdDisconnect: handleLinkCommand(app, CMD_LINK_DISCONNECT); break;
        case IdPause: if (checked(id) != app.link.paused()) handleLinkCommand(app, CMD_LINK_PAUSE); break;
        case IdShowFriend: if (checked(id) != app.showFriendCat) handleLinkCommand(app, CMD_LINK_SHOW_FRIEND); break;
        case IdServer: handleLinkCommand(app, chosen(id) == 1 ? CMD_LINK_SERVER_CN : CMD_LINK_SERVER_GLOBAL); break;
        case IdLinkDemo: handleLinkCommand(app, CMD_LINK_DEMO); break;
        case IdLinkExplain: handleLinkCommand(app, CMD_LINK_EXPLAIN); break;
        case IdCheckUpdate:
            if (!app.availableUpdateVersion.empty()) startInAppUpdate(app);
            else if (app.menuOwnerHwnd) startAsyncUpdateCheck(app.menuOwnerHwnd, true, 0);
            break;
        case IdDonate:
            ShellExecuteW(st.hwnd, L"open", tr(L"https://whisku.app/zh/donate/", L"https://whisku.app/donate/"), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        default:
            return;
    }
    refresh(app);
}

LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    State& st = state();
    AppState* app = g_app;
    switch (msg) {
        case WM_COMMAND:
            if (app && lParam) onCommand(*app, LOWORD(wParam), HIWORD(wParam));
            return 0;
        case WM_NOTIFY: {
            auto* hdr = reinterpret_cast<NMHDR*>(lParam);
            if (hdr->idFrom == IdTabs && hdr->code == TCN_SELCHANGE) {
                showTab((int)SendMessageW(st.tabs, TCM_GETCURSEL, 0, 0));
            } else if (hdr->idFrom == IdLinks && (hdr->code == NM_CLICK || hdr->code == NM_RETURN)) {
                auto* link = reinterpret_cast<NMLINK*>(lParam);
                ShellExecuteW(hwnd, L"open", link->item.szUrl, nullptr, nullptr, SW_SHOWNORMAL);
            }
            return 0;
        }
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC dc = (HDC)wParam;
            SetBkMode(dc, TRANSPARENT);
            bool note = std::find(st.notes.begin(), st.notes.end(), (HWND)lParam) != st.notes.end();
            SetTextColor(dc, GetSysColor(note ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT));
            return (LRESULT)st.background;
        }
        case WM_ERASEBKGND: {
            RECT r;
            GetClientRect(hwnd, &r);
            FillRect((HDC)wParam, &r, st.background);
            return 1;
        }
        case WM_TIMER:
            if (wParam == RefreshTimer && app) refresh(*app);
            return 0;
        case WM_DPICHANGED: {
            auto* r = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            if (app) { rebuild(*app); showTab(st.tab); }
            return 0;
        }
        case WM_CLOSE:
            if (app) saveNickname(*app);
            DestroyWindow(hwnd);
            return 0;
        case WM_DESTROY: {
            KillTimer(hwnd, RefreshTimer);
            RECT r;
            GetWindowRect(hwnd, &r);
            st.lastTopLeft = { r.left, r.top };
            for (auto& page : st.pages) page.clear();
            st.notes.clear();
            st.tabs = nullptr;
            st.hwnd = nullptr;
            st.codeError = false;
            st.nicknameLoaded = false;
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/// Opens the window on `tab` (or the tab it showed last), or brings it forward and switches tabs.
inline void open(AppState& app, int tab = -1) {
    State& st = state();
    if (tab < 0) tab = st.tab;
    if (st.hwnd) {
        showTab(tab);
        ShowWindow(st.hwnd, SW_SHOWNORMAL);
        SetForegroundWindow(st.hwnd);
        return;
    }
    static bool registered = false;
    if (!registered) {
        INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_TAB_CLASSES | ICC_LINK_CLASS | ICC_STANDARD_CLASSES };
        InitCommonControlsEx(&icc);
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = windowProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = WindowClass;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(wc.hInstance, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        st.background = GetSysColorBrush(COLOR_WINDOW);
        registered = true;
    }
    // Where: the same place as last time, else the middle of the screen with the pointer.
    POINT cursor;
    GetCursorPos(&cursor);
    HMONITOR mon = MonitorFromPoint(st.lastTopLeft.x != LONG_MIN ? st.lastTopLeft : cursor, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoW(mon, &mi);
    st.hwnd = CreateWindowExW(WS_EX_CONTROLPARENT, WindowClass, tr(L"Whisku 设置", L"Whisku Settings"),
                              // No WS_CLIPCHILDREN: group boxes don't paint their inside, so the window must (and
                              // must repaint where a hidden page's controls were).
                              WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
                              mi.rcWork.left, mi.rcWork.top, 100, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    rebuild(app);
    showTab(tab);
    RECT r;
    GetWindowRect(st.hwnd, &r);
    int w = r.right - r.left;
    int x = st.lastTopLeft.x != LONG_MIN ? st.lastTopLeft.x : (mi.rcWork.left + mi.rcWork.right - w) / 2;
    int y = st.lastTopLeft.y != LONG_MIN ? st.lastTopLeft.y : mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top) / 6;
    SetWindowPos(st.hwnd, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    SetTimer(st.hwnd, RefreshTimer, 1000, nullptr);
    ShowWindow(st.hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(st.hwnd);
}

inline void languageChosen(AppState& app, int index) {
    l10n::set(index == 1 ? l10n::Language::Chinese : index == 2 ? l10n::Language::English : l10n::Language::System);
    setTrayTip(app, linkTrayTip(app));
    updateFriendLabel(app);
    State& st = state();
    SetWindowTextW(st.hwnd, tr(L"Whisku 设置", L"Whisku Settings"));
    rebuild(app);
    showTab(st.tab);
}

/// Keyboard navigation (Tab, arrows, Enter) inside the window; called from the main message loop.
inline bool handleKeyboard(MSG* msg) {
    State& st = state();
    if (!st.hwnd || !IsWindow(st.hwnd)) return false;
    if (msg->message == WM_KEYDOWN && msg->wParam == VK_RETURN && g_app) {
        HWND focus = GetFocus();
        if (focus == GetDlgItem(st.hwnd, IdJoinCode)) { onCommand(*g_app, IdJoin, BN_CLICKED); return true; }
        if (focus == GetDlgItem(st.hwnd, IdNickname)) { saveNickname(*g_app); return true; }
    }
    return IsDialogMessageW(st.hwnd, msg) != FALSE;
}

/// The page heights, for the self-test: every tab must fit on a small screen.
inline int tallestPage() {
    int h = 0;
    for (int t = 0; t < TabCount; ++t) h = std::max(h, state().pageHeight[t]);
    return h;
}

}  // namespace settingsui
