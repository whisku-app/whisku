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
        case General: return Loc::general();
        case Cat: return Loc::cat();
        case Fun: return Loc::fun();
        case Alerts: return Loc::alerts();
        case CatLink: return Loc::catLink();
        default: return Loc::about();
    }
}

// Control IDs (WM_COMMAND). Labels and notes have none.
enum Id : int {
    IdTabs = 5000,
    IdRestartAdmin, IdRunAsAdmin, IdLanguage, IdStartWithWindows, IdAlwaysOnTop, IdFullScreenOverlay, IdClickThrough, IdMoveToCorner,
    IdCoat, IdImportLook, IdDeleteLook, IdMakeLook, IdEyesColor, IdOutlineColor, IdNoseColor, IdMouthColor, IdOutlineOff, IdNoseOff, IdMouthOff, IdResetColors, IdSaveColors, IdReturnToDefault,
    IdKeyboard, IdSize,
    IdKeyBubbles, IdMouseBubbles, IdKeyLabels, IdHabit, IdHabitDemo,
    IdClaudeOn, IdClaudeSound, IdTryDone, IdTryNeeds, IdSetUpHooks, IdCopyHooks, IdSetUpCodex, IdCopyCodex,
    IdBreakMinutes, IdBreakPreview,
    IdCreateCode, IdJoinCode, IdJoin, IdReconnect, IdCopyCode, IdDisconnect, IdPause, IdShowFriend, IdNickname,
    IdLinkDemo, IdLinkExplain,
    IdCheckUpdate, IdLinks, IdReportBug, IdEmailBug, IdSupportAddress, IdDonate, IdCredit, IdLicenses,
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
    std::vector<HWND> warnings;         // orange text
    int habit = 0;                      // Settings > Fun: the habit picked in the list (Habits)
    HWND habitWhen = nullptr;           // the note under it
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

/// Settings > Cat's color row (LookPalette on the Mac): eye color, outline, nose and mouth. Each opens the Color dialog
/// with its six colors as the custom colors (any other color can be picked too); × takes off a color the look's file
/// sets (not the eyes).
struct ColorRowItem { int id, offId; look::ColorKey key; };
constexpr ColorRowItem ColorRow[] = {
    { IdEyesColor, 0, look::ColorKey::Eyes }, { IdOutlineColor, IdOutlineOff, look::ColorKey::BodyOutline },
    { IdNoseColor, IdNoseOff, look::ColorKey::Nose }, { IdMouthColor, IdMouthOff, look::ColorKey::Mouth } };

inline const wchar_t* colorLabel(look::ColorKey key) {
    return key == look::ColorKey::Eyes ? Loc::eyeColor() : key == look::ColorKey::BodyOutline ? Loc::lookOutline()
         : key == look::ColorKey::Nose ? Loc::lookNose() : Loc::lookMouth();
}

inline std::vector<look::Color> palette(look::ColorKey key) {
    if (key == look::ColorKey::Eyes) {   // five: not the pale gold-green, which looks the same as the soft amber
        std::vector<look::Color> five;
        for (int t = 0; t < 6; ++t) if ((EyeColorTheme)t != EyeColorTheme::ReferenceHazel) five.push_back(eyeLookColor((EyeColorTheme)t));
        return five;
    }
    if (key == look::ColorKey::BodyOutline)
        return { { 0x9A, 0xA0, 0xA6, 255 }, { 0x5C, 0x5F, 0x66, 255 }, { 0x2A, 0x25, 0x22, 255 },
                 { 0xF4, 0xF1, 0xEA, 255 }, { 0x6B, 0x44, 0x26, 255 }, { 0xB8, 0x74, 0x3C, 255 } };
    return { { 0xE8, 0xA0, 0xA8, 255 }, { 0xF4, 0xC6, 0xC6, 255 }, { 0xC9, 0x7C, 0x7C, 255 },
             { 0x7A, 0x5A, 0x50, 255 }, { 0x4A, 0x33, 0x2C, 255 }, { 0x2A, 0x25, 0x22, 255 } };
}

/// What the cat shows for `key` (or will, once the look being got ready is on it): the worn look's color (over its
/// base's own), or for the eyes its base cat's own eye color. None: no color.
inline std::optional<look::Color> shownColor(AppState& app, look::ColorKey key) {
    const look::Look* worn = app.wearing ? &*app.wearing : app.lookPaint ? &app.lookPaint->look() : nullptr;
    if (!worn) return key == look::ColorKey::Eyes ? std::optional<look::Color>(eyeLookColor(app.settings.eyeTheme)) : std::nullopt;
    look::Look colorsOnly;   // its base and colors, not its paint
    colorsOnly.base = worn->base;
    colorsOnly.colors = worn->colors;
    // A worn look has the colors picked but not saved on it already; one being got ready gets them when it's ready.
    if (app.wearing && app.draftFile == looks::selected()) colorsOnly = drafted(app, colorsOnly);
    const auto colors = look::Paint::colorsOf(colorsOnly);
    if (auto it = colors.find(key); it != colors.end()) return it->second;
    if (key == look::ColorKey::Eyes) return eyeLookColor(defaultEyeFor(look::Paint::baseCoatOf(worn->base)));
    return std::nullopt;
}

/// Whether the worn look sets `key` (then × can take it off), with the colors not saved yet.
inline bool lookSets(AppState& app, look::ColorKey key) {
    const look::Look* l = looks::find(looks::selected());
    if (!l) return false;
    if (app.draftFile == looks::selected())   // a color picked but not saved yet (or taken off)
        if (auto it = app.draft.find(key); it != app.draft.end()) return it->second.has_value();
    return l->colors.count(key) > 0;
}

/// The Color dialog, opened in full, with `key`'s colors (six; five for the eyes) as the first custom colors. None if it
/// was cancelled.
inline std::optional<look::Color> pickColor(HWND owner, look::ColorKey key, std::optional<look::Color> current) {
    static COLORREF custom[16] = { RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255),
                                   RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255),
                                   RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255),
                                   RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255), RGB(255, 255, 255) };
    const std::vector<look::Color> colors = palette(key);
    for (size_t i = 0; i < 6; ++i) custom[i] = i < colors.size() ? RGB(colors[i].r, colors[i].g, colors[i].b) : RGB(255, 255, 255);
    const look::Color start = current ? *current : colors[0];
    CHOOSECOLORW cc{};
    cc.lStructSize = sizeof(cc);
    cc.hwndOwner = owner;
    cc.lpCustColors = custom;
    cc.rgbResult = RGB(start.r, start.g, start.b);
    cc.Flags = CC_FULLOPEN | CC_RGBINIT | CC_ANYCOLOR;
    if (!ChooseColorW(&cc)) return std::nullopt;
    return look::Color{ GetRValue(cc.rgbResult), GetGValue(cc.rgbResult), GetBValue(cc.rgbResult), 255 };
}

/// A color square (an owner-drawn button): the color, or for none a dashed white square with a red line.
inline bool drawColorSquare(AppState& app, const DRAWITEMSTRUCT* d) {
    const ColorRowItem* item = nullptr;
    for (const auto& c : ColorRow) if ((int)d->CtlID == c.id) item = &c;
    if (!item) return false;
    HDC dc = d->hDC;
    RECT r = d->rcItem;
    FillRect(dc, &r, state().background);
    const int inset = px(2), round = px(6);
    RECT sq = { r.left + inset, r.top + inset, r.right - inset, r.bottom - inset };
    const auto color = shownColor(app, item->key);
    const bool disabled = (d->itemState & ODS_DISABLED) != 0;
    HBRUSH fill = CreateSolidBrush(color ? RGB(color->r, color->g, color->b) : RGB(255, 255, 255));
    LOGBRUSH lb = { BS_SOLID, color ? RGB(140, 140, 140) : RGB(150, 150, 150), 0 };
    HPEN border = ExtCreatePen(PS_GEOMETRIC | (color ? PS_SOLID : PS_DOT), 1, &lb, 0, nullptr);
    HGDIOBJ oldBrush = SelectObject(dc, fill), oldPen = SelectObject(dc, border);
    RoundRect(dc, sq.left, sq.top, sq.right, sq.bottom, round, round);
    if (!color) {
        HPEN red = CreatePen(PS_SOLID, std::max(1, px(2) * 3 / 4), disabled ? RGB(200, 160, 160) : RGB(221, 51, 51));
        SelectObject(dc, red);
        MoveToEx(dc, sq.left + px(4), sq.bottom - px(4), nullptr);
        LineTo(dc, sq.right - px(4), sq.top + px(4));
        SelectObject(dc, border);
        DeleteObject(red);
    }
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(fill);
    DeleteObject(border);
    if (d->itemState & ODS_FOCUS) {
        RECT f = r;
        DrawFocusRect(dc, &f);
    }
    return true;
}

/// The things that change which controls a page has; the window is rebuilt when one of them changes.
inline std::wstring shapeOf(AppState& app) {
    std::wstring s;
    s += Loc::languages[Loc::current()]; s += L";";
    s += app.isElevated ? L"admin;" : L"user;";
    s += app.link.status() != catlink::Status::Off ? L"linkOn;" : L"linkOff;";
    s += app.savedLinkCode.empty() ? L"" : L"saved;";
    s += app.link.paused() ? L"paused;" : L"";
    s += state().codeError ? L"codeError;" : L"";
    s += app.breaks.minutes > 0 ? L"break;" : L"";
    s += app.link.status() == catlink::Status::Reconnecting && !app.link.lastError().empty() ? L"reason;" : L"";
    s += !app.availableUpdateVersion.empty() ? L"update;" : L"";
    s += app.isUpdating ? L"updating;" : L"";
    for (const auto& e : looks::entries()) { s += L"look:"; s += e.file; s += L";"; }   // the Look list
    for (const auto& c : ColorRow) if (c.offId && lookSets(app, c.key)) { s += L"off:"; s += std::to_wstring(c.id); s += L";"; }   // the × buttons
    s += app.lookPaint ? L"worn;" : L"";
    s += hasUnsavedColors(app) ? L"unsaved;" : L"";   // Reset and Save
    s += canReturnLookToDefault(app) ? L"default;" : L"";   // Return to default
    s += looks::isBuiltin(looks::selected()) ? L"builtin;" : L"";   // no Delete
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
        return choiceAt(label, id, items, selected, valueLeft(), valueWidth());
    }

    HWND choiceAt(const std::wstring& label, int id, const std::vector<std::wstring>& items, int selected, int x, int w) {
        make(L"STATIC", label, SS_LEFT | SS_CENTERIMAGE, left(), y_, x - px(8) - left(), px(24));
        HWND c = make(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP | WS_VSCROLL, x, y_, w, px(200), id);
        for (auto& item : items) SendMessageW(c, CB_ADDSTRING, 0, (LPARAM)item.c_str());
        SendMessageW(c, CB_SETCURSEL, selected, 0);
        y_ += px(32);
        return c;
    }

    /// A label on the left and a drop-down list on the right, with a button just left of the list if `button` isn't empty
    /// (the Look list's Return to default).
    HWND choiceWithButton(const std::wstring& label, int id, const std::vector<std::wstring>& items, int selected,
                          const std::wstring& button, int buttonId) {
        HWND c = choice(label, id, items, selected);
        if (!button.empty()) {
            const int bw = buttonWidth(button);
            make(L"BUTTON", button, BS_PUSHBUTTON | WS_TABSTOP, valueLeft() - px(8) - bw, y_ - px(32) - px(1), bw, px(26), buttonId);
        }
        return c;
    }

    /// A label on the left, a drop-down list on the right and a button after it (the habits and Demo). The list is wide
    /// enough for its longest item.
    HWND choiceThenButton(const std::wstring& label, int id, const std::vector<std::wstring>& items, int selected,
                          const std::wstring& button, int buttonId) {
        const int bw = buttonWidth(button), top = y_, right = left() + width() - bw - px(8);
        int w = right - valueLeft();
        for (const std::wstring& item : items) w = std::max(w, textWidth(item) + px(34));   // 34: the arrow and the margins
        HWND c = choiceAt(label, id, items, selected, right - w, w);
        make(L"BUTTON", button, BS_PUSHBUTTON | WS_TABSTOP, right + px(8), top - px(1), bw, px(26), buttonId);
        return c;
    }

    /// A label on the left and a text on the right (returned, for live updates).
    HWND value(const std::wstring& label, const std::wstring& text) {
        make(L"STATIC", label, SS_LEFT | SS_CENTERIMAGE, left(), y_, labelWidth(), px(24));
        HWND v = make(L"STATIC", text, SS_RIGHT | SS_CENTERIMAGE | SS_ENDELLIPSIS | SS_NOPREFIX, valueLeft(), y_, valueWidth(), px(24));
        y_ += px(28);
        return v;
    }

    /// A label on the left and a button on the right.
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

    /// Settings > Cat's color row: each item a label, a color square (an owner-drawn button) and, if `off`, a × after it.
    /// Wraps onto a second line if the row doesn't fit.
    void colorRow(AppState& app) {
        const int square = px(26), gap = px(6), after = px(18), h = px(28);
        int x = left();
        for (const auto& c : ColorRow) {
            const std::wstring label = colorLabel(c.key);
            const bool off = c.offId && lookSets(app, c.key);
            const int lw = textWidth(label), xw = px(22);
            const int w = lw + gap + square + (off ? px(2) + xw : 0);
            if (x > left() && x + w > left() + width()) { x = left(); y_ += h + px(6); }
            make(L"STATIC", label, SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, x, y_, lw, h);
            HWND b = make(L"BUTTON", label, BS_OWNERDRAW | WS_TABSTOP, x + lw + gap, y_ + (h - square) / 2, square, square, c.id);
            EnableWindow(b, app.lookPaint != nullptr);
            int next = x + lw + gap + square;
            if (off) {
                make(L"BUTTON", L"\u00D7", BS_PUSHBUTTON | BS_FLAT | WS_TABSTOP, next + px(2), y_ + (h - px(22)) / 2, xw, px(22), c.offId);
                next += px(2) + xw;
            }
            x = next + after;
        }
        if (hasUnsavedColors(app)) {   // colors picked but not saved: Reset (a link) throws them away, Save writes them
            const std::wstring text = std::wstring(L"<a>") + Loc::resetColors() + L"</a>";
            const int lw = textWidth(Loc::resetColors()) + px(6), bw = buttonWidth(Loc::save());
            if (x > left() && x + lw + px(12) + bw > left() + width()) { x = left(); y_ += h + px(6); }
            make(WC_LINK, text, WS_TABSTOP, x, y_ + (h - px(20)) / 2, lw, px(20), IdResetColors);
            make(L"BUTTON", Loc::save(), BS_DEFPUSHBUTTON | WS_TABSTOP, x + lw + px(12), y_ + (h - px(26)) / 2, bw, px(26), IdSaveColors);
        }
        y_ += h + px(6);
    }

    /// Grey text that wraps, at least `height` high.
    HWND note(const std::wstring& text, int height = 0) {
        int h = std::max(height, textHeight(text, width()));
        HWND n = make(L"STATIC", text, SS_LEFT | SS_NOPREFIX, left(), y_, width(), h);
        st_.notes.push_back(n);
        y_ += h + px(8);
        return n;
    }

    /// Orange text that wraps (a look that may make the cat stutter).
    HWND warning(const std::wstring& text) {
        int h = textHeight(text, width());
        HWND n = make(L"STATIC", text, SS_LEFT | SS_NOPREFIX, left(), y_, width(), h);
        st_.warnings.push_back(n);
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
    std::wstring friendW = fname.empty() ? Loc::yourFriend() : catlink::widen(fname);
    switch (app.link.status()) {
        case catlink::Status::Off: return Loc::notLinked();
        case catlink::Status::Connecting: return Loc::connectingToTheServer();
        case catlink::Status::WaitingForFriend: return Loc::connectedWaitingForYour();
        case catlink::Status::Linked: return Loc::linkedWithDot(friendW);
        case catlink::Status::FriendOffline: return Loc::isOfflineWaitingFor(friendW);
        case catlink::Status::Reconnecting: return Loc::networkLostReconnecting();
        case catlink::Status::FriendPaused: return Loc::pausedSharingSoTheir(friendW);
    }
    return L"";
}

inline std::wstring keyboardStatusText(AppState& app) {
    return app.input.isRawInputRegistered
        ? Loc::hardwareLevelListeningRaw()
        : Loc::rawInputNotRunning();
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
    b.group(Loc::keyboard2(), [&] {
        st.keyboardStatus = b.value(Loc::listening(), keyboardStatusText(app));
        if (app.isElevated) {
            b.value(Loc::administrator(), Loc::runningAsAdministrator());
        } else {
            b.labelButton(Loc::ifKeysDonT(), Loc::restartAsAdministrator(), IdRestartAdmin);
        }
        b.check(Loc::alwaysRunAsAdministrator(), IdRunAsAdmin, app.settings.runAsAdmin);
    });
    b.group(Loc::window(), [&] {
        auto langs = l10n::choices();
        std::vector<std::wstring> names;
        int lang = 0;
        for (size_t i = 0; i < langs.size(); ++i) {
            names.push_back(langs[i].name);
            if (langs[i].language == l10n::current()) lang = (int)i;
        }
        b.choice(Loc::language(), IdLanguage, names, lang);
        b.check(Loc::startWithWindows(), IdStartWithWindows, isAutoStartEnabled());
        b.check(Loc::alwaysOnTop(), IdAlwaysOnTop, app.settings.alwaysOnTop);
        b.check(Loc::showOverFullScreen(), IdFullScreenOverlay, app.settings.fullScreenOverlay);
        b.check(Loc::fullClickThrough(), IdClickThrough, app.settings.fullClickThrough);
        b.note(Loc::clicksGoThroughTheCat());
        b.buttons({ { Loc::moveToTheBottom(), IdMoveToCorner } });
    });
}

/// The Look list's row: the four coats, then the looks from the looks folder.
inline int lookChoice(AppState& app) {
    const std::wstring file = looks::selected();
    const auto& list = looks::entries();
    for (size_t i = 0; i < list.size(); ++i) if (list[i].file == file) return (int)i;
    return -1;
}

inline void buildCat(AppState& app, Builder& b) {
    b.group(Loc::catAndKeyboard(), [&] {
        std::vector<std::wstring> items;   // every cat is a look file, the four built-in cats too
        for (const auto& e : looks::entries()) items.push_back(utf8ToWide(e.name));
        // Return to default: a built-in cat that was changed, in its file or with colors not saved yet.
        b.choiceWithButton(Loc::look(), IdCoat, items, lookChoice(app), canReturnLookToDefault(app) ? Loc::returnToDefault() : L"", IdReturnToDefault);
        std::vector<HWND> row;
        if (looks::isBuiltin(looks::selected())) {   // the looks that come with Whisku stay: no Delete
            b.buttons({ { Loc::importLook(), IdImportLook }, { Loc::makeYourOwnCat(), IdMakeLook } }, &row);
        } else {
            b.buttons({ { Loc::importLook(), IdImportLook }, { Loc::deleteLook(), IdDeleteLook }, { Loc::makeYourOwnCat(), IdMakeLook } }, &row);
            if (row.size() > 1) EnableWindow(row[1], app.lookPaint != nullptr);
        }
        b.colorRow(app);
        b.choice(Loc::keyboardColors(), IdKeyboard, {
            Loc::classicCreamWarmYellow(), Loc::midnightHackerBlack(),
            Loc::retroCreamGrey() },
            (int)app.settings.keyboardTheme);
    });
    b.group(Loc::size2(), [&] {
        b.choice(Loc::size(), IdSize, {
            Loc::mini065x(), Loc::small085x(), Loc::standard1x(),
            Loc::large125x(), Loc::extraLarge15x() },
            sizeIndex(app.settings.scale));
    });
}

/// What the cat does by itself, for the list in Settings > Fun: its name, when it happens, and how to show it now.
struct Habit {
    const wchar_t* (*name)();
    std::wstring (*when)();
    void (*show)(AppState&);
};

inline std::wstring whenIdle(float chance) { return Loc::habitIdleWhen(std::to_wstring((int)std::lround(1.0f / chance))); }

inline const Habit Habits[] = {
    { Loc::habitTyping, [] { return std::wstring(Loc::habitTypingWhen()); }, [](AppState& app) { app.physics.demoTyping(); } },
    { Loc::habitFoot, [] { return std::wstring(Loc::habitFootWhen()); }, [](AppState& app) { app.physics.demoFoot(app.settings); } },
    { Loc::habitPassword, [] { return std::wstring(Loc::habitPasswordWhen()); }, [](AppState& app) { app.physics.demoCoverEyes(); } },
    { Loc::habitPet, [] { return std::wstring(Loc::habitPetWhen()); }, [](AppState& app) { app.physics.demoPetting(); } },
    { Loc::habitGrumpy, [] { return std::wstring(Loc::habitGrumpyWhen()); }, [](AppState& app) { app.physics.demoGrumpyTail(); } },
    { Loc::habitEarbuds, [] { return std::wstring(Loc::habitEarbudsWhen()); }, [](AppState& app) { app.physics.demoEarbuds(); } },
    { Loc::habitYarn, [] { return whenIdle(CatPhysics::YarnChanceWhenIdle); }, [](AppState& app) { app.physics.demoYarn(); } },
    { Loc::habitGroom, [] { return whenIdle(CatPhysics::GroomChanceWhenIdle); }, [](AppState& app) { app.physics.demoGrooming(); } },
    { Loc::habitMosquito, [] { return whenIdle(CatPhysics::MosquitoChanceWhenIdle); }, [](AppState& app) { app.physics.summonMosquito(); } },
    { Loc::habitYawn, [] { return std::wstring(Loc::habitYawnWhen()); }, [](AppState& app) { app.physics.demoYawn(); } },
    { Loc::habitWake, [] { return std::wstring(Loc::habitWakeWhen()); }, [](AppState& app) { app.physics.demoWakeUp(); } },
};

inline void buildFun(AppState& app, Builder& b) {
    b.group(Loc::bubblesAndKeyboard(), [&] {
        b.check(Loc::showKeyBubblesS(), IdKeyBubbles, app.settings.showKeyBadges);
        b.check(Loc::showMouseClickBubbles(), IdMouseBubbles, app.settings.showMouseBadges);
        b.check(Loc::showKeyLabels(), IdKeyLabels, app.settings.showKeyLegends);
    });
    b.group(Loc::theCatSHabits(), [&] {
        std::vector<std::wstring> names;
        int tallest = 0;   // the note is as high as the longest one, so the window keeps its size from one habit to the next
        for (const Habit& h : Habits) {
            names.push_back(h.name());
            tallest = std::max(tallest, b.textHeight(h.when(), b.width()));
        }
        b.choiceThenButton(Loc::pickAHabit(), IdHabit, names, state().habit, Loc::demo(), IdHabitDemo);
        state().habitWhen = b.note(Habits[state().habit].when(), tallest);
    });
}

inline void buildAlerts(AppState& app, Builder& b) {
    State& st = state();
    b.group(Loc::aiAgentAlerts2(), [&] {
        b.check(Loc::alertWhenASession(), IdClaudeOn, app.claude.enabled);
        b.check(Loc::sound(), IdClaudeSound, app.claude.sound);
        b.buttons({ { Loc::tryDone(), IdTryDone }, { Loc::tryNeedsYou(), IdTryNeeds } });
        b.labelButtons(L"Claude Code", { { Loc::setUpHooks(), IdSetUpHooks }, { Loc::copyHookSettings(), IdCopyHooks } });
        b.labelButtons(L"Codex", { { Loc::setUpHooks(), IdSetUpCodex }, { Loc::copyHookSettings(), IdCopyCodex } });
        b.note(Loc::codexRunsANewHook());
        b.note(Loc::aiAgentAlertsStay());
    });
    b.group(Loc::breakReminder2(), [&] {
        std::vector<std::wstring> items;
        for (int m : breaks::Center::Choices) items.push_back(m == 0 ? std::wstring(Loc::off()) : breaks::duration(m * 60.0));
        b.choice(Loc::remindMeAfterWorking(), IdBreakMinutes, items, breakIndex(app.breaks.minutes));
        if (app.breaks.minutes > 0) {
            double now = breaks::clock();
            st.breakNow = b.value(Loc::now2(), app.breaks.statusText(now));
            st.breakNext = b.value(Loc::nextReminder(), app.breaks.nextBreakText(now));
        }
        b.buttons({ { Loc::previewTheReminder(), IdBreakPreview } });
        b.note(Loc::aBreakIs15());
    });
}

inline void buildCatLink(AppState& app, Builder& b) {
    State& st = state();
    bool on = app.link.status() != catlink::Status::Off;
    b.group(Loc::link(), [&] {
        st.linkStatus = b.value(Loc::status(), linkStatusText(app));
        if (app.link.status() == catlink::Status::Reconnecting && !app.link.lastError().empty()) {
            st.linkReason = b.value(Loc::reason(), app.link.lastError());
        }
        if (on) {
            std::wstring code = app.link.code() ? app.link.code()->display() : L"";
            b.value(Loc::pairingCode(), catlink::Code::masked(code));
            b.buttons({ { Loc::copyCode(), IdCopyCode }, { Loc::disconnect(), IdDisconnect } });
        } else {
            b.labelButtons(Loc::createAndInviteA(), { { Loc::newPairingCode(), IdCreateCode } });
            b.wideField(Loc::orEnterAFriend(), st.joinText,
                        Loc::pasteHereWkG(), IdJoinCode, 40, Loc::link(), IdJoin);
            if (st.codeError) {
                b.note(Loc::thatCodeIsnT());
            }
            if (!app.savedLinkCode.empty()) {
                b.buttons({ { Loc::reconnectCode(catlink::Code::masked(app.savedLinkCode)), IdReconnect } });
            }
        }
    });
    b.group(Loc::sharing(), [&] {
        b.check(Loc::pauseSharingMyCat2(), IdPause, app.link.paused());
        if (app.link.paused()) b.note(Loc::yourFriendCanT());
        b.check(Loc::showMyFriendS(), IdShowFriend, app.showFriendCat);
    });
    b.group(Loc::myCat(), [&] {
        if (!st.nicknameLoaded) { st.nicknameText = app.nickname; st.nicknameLoaded = true; }
        b.field(Loc::myNickname(), st.nicknameText, Loc::notSet(), IdNickname, 16);
        b.value(Loc::serverForNewPairing(), Loc::emqxGlobal());   // the only server now
        b.note(Loc::yourNicknameShowsAbove());
    });
    b.buttons({ { Loc::demoPretendFriend3(), IdLinkDemo }, { Loc::whatDoesMyFriend(), IdLinkExplain } });
}

/// "Windows 11 (build 26100, x64)": the real version (GetVersionEx answers what the app's manifest names),
/// and ARM64 when this x64 app runs emulated on an ARM PC.
inline std::wstring systemDescription() {
    std::wstring text = L"Windows";
    OSVERSIONINFOW info = {};
    info.dwOSVersionInfoSize = sizeof(info);
    using RtlGetVersionFn = LONG (WINAPI*)(OSVERSIONINFOW*);
    auto rtlGetVersion = (RtlGetVersionFn)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    std::wstring build;
    if (rtlGetVersion && rtlGetVersion(&info) == 0) {
        bool eleven = info.dwMajorVersion == 10 && info.dwBuildNumber >= 22000;
        text += L" " + (eleven ? std::wstring(L"11") : std::to_wstring(info.dwMajorVersion));
        build = L"build " + std::to_wstring(info.dwBuildNumber) + L", ";
    }
    using IsWow64Process2Fn = BOOL (WINAPI*)(HANDLE, USHORT*, USHORT*);
    auto isWow64Process2 = (IsWow64Process2Fn)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process2");
    USHORT process = 0, native = 0;
    bool arm = isWow64Process2 && isWow64Process2(GetCurrentProcess(), &process, &native) && native == 0xAA64;   // IMAGE_FILE_MACHINE_ARM64
    text += L" (" + build + (arm ? L"ARM64)" : L"x64)");
    return text;
}

constexpr const wchar_t* SupportAddress = L"support@whisku.app";
/// The app Whisku started from (credited in Settings › About).
constexpr const wchar_t* KuroCatName = L"KuroCat v1.3.3";
constexpr const wchar_t* KuroCatUrl = L"https://github.com/chanke17/KuroCat/releases/tag/v1.3.3";

/// Everything but ASCII letters, digits and -._~ as %XX (UTF-8), the same in a web link and a mail link.
inline std::wstring urlEncoded(const std::wstring& text) {
    const wchar_t* hex = L"0123456789ABCDEF";
    std::wstring out;
    for (unsigned char c : catlink::narrow(text)) {
        bool plain = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '-' || c == '_' || c == '.' || c == '~';
        if (plain) { out += (wchar_t)c; continue; }
        out += L'%';
        out += hex[c >> 4];
        out += hex[c & 15];
    }
    return out;
}

/// "Windows 11 (build 26100, x64), language en"
inline std::wstring bugReportSystem() { return systemDescription() + L", language " + Loc::languages[Loc::current()]; }

/// Settings › About: a bug report as GitHub's form (.github/ISSUE_TEMPLATE/bug.yml) in the browser, or as an email
/// in the mail app, with the Whisku version and the system filled in. People see both and can change them; the
/// app itself sends nothing.
inline std::wstring bugReportUrl() {
    return L"https://github.com/whisku-app/whisku/issues/new?template=bug.yml&version=" + urlEncoded(APP_VERSION)
         + L"&system=" + urlEncoded(bugReportSystem());
}

/// Room to write at the top, the versions under a line.
inline std::wstring bugReportMailUrl() {
    return std::wstring(L"mailto:") + SupportAddress + L"?subject=" + urlEncoded(L"Whisku bug report") + L"&body="
         + urlEncoded(std::wstring(L"\r\n\r\n\r\n--\r\nWhisku ") + APP_VERSION + L"\r\n" + bugReportSystem() + L"\r\n");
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
    std::wstring version = Loc::version(APP_VERSION);
    HWND ver = b.make(L"STATIC", version, SS_LEFT | SS_NOPREFIX, x, top + px(34), px(170), px(20));
    st.notes.push_back(ver);
    // The support address on the version's line, at the right: grey like a note, in a read-only field so it
    // can be copied (for people without a mail app).
    int right = b.left() + b.width(), ax = x + px(176);
    HWND address = b.make(L"EDIT", Loc::emailAddress(SupportAddress), ES_READONLY | ES_RIGHT | ES_AUTOHSCROLL,
                          ax, top + px(34), right - ax, px(20), IdSupportAddress);
    SendMessageW(address, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    st.notes.push_back(address);
    b.setY(top + px(68));
    if (!app.availableUpdateVersion.empty()) {
        std::wstring text = app.isUpdating ? Loc::downloading(app.availableUpdateVersion)
                                           : Loc::updateTo(app.availableUpdateVersion);
        std::vector<HWND> made;
        b.buttons({ { text, IdCheckUpdate } }, &made);
        if (app.isUpdating && !made.empty()) EnableWindow(made[0], FALSE);
    } else {
        b.buttons({ { Loc::checkForUpdates(), IdCheckUpdate } });
    }
    std::wstring links = std::wstring(L"<a href=\"https://github.com/whisku-app/whisku/releases\">") + Loc::whatSNew()
                       + L"</a>      <a href=\"https://github.com/whisku-app/whisku\">" + Loc::whiskuOnGitHub() + L"</a>";
    b.make(WC_LINK, links, WS_TABSTOP, b.left(), b.y(), b.width(), px(22), IdLinks);
    b.space(30);
    b.labelButtons(Loc::foundABug(), { { Loc::reportOnGitHub(), IdReportBug }, { Loc::emailUs(), IdEmailBug } });
    b.space(12);
    b.labelButton(Loc::buyTheCatA(), Loc::donate(), IdDonate);
    b.note(Loc::whiskuIsFreeIf());
    b.space(14);
    // "Whisku started from KuroCat v1.3.3.", with KuroCat v1.3.3 linking to its release page, and Licenses at the
    // right.
    std::wstring credit = Loc::whiskuStartedFrom(std::wstring(L"<a href=\"") + KuroCatUrl + L"\">" + KuroCatName + L"</a>");
    const int licensesWidth = px(130);
    st.notes.push_back(b.make(WC_LINK, credit, WS_TABSTOP, b.left(), b.y(), b.width() - licensesWidth - px(8), px(22), IdCredit));
    b.make(WC_LINK, std::wstring(L"<a>") + Loc::licenses() + L"</a>", WS_TABSTOP | LWS_RIGHT,
           b.left() + b.width() - licensesWidth, b.y(), licensesWidth, px(22), IdLicenses);
    b.space(22);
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
    st.warnings.clear();
    st.habitWhen = st.keyboardStatus = st.breakNow = st.breakNext = st.linkStatus = st.linkReason = nullptr;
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
    setChoice(IdCoat, lookChoice(app));
    enable(IdDeleteLook, app.lookPaint != nullptr);
    for (const auto& c : ColorRow) if (HWND sq = GetDlgItem(st.hwnd, c.id)) InvalidateRect(sq, nullptr, FALSE);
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
    bool isChoice = id == IdLanguage || id == IdCoat || id == IdKeyboard || id == IdSize || id == IdHabit || id == IdBreakMinutes;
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
        case IdCoat: {   // a look (every cat is one), after asking about colors not saved yet
            int i = chosen(id);
            const std::wstring file = i >= 0 && i < (int)looks::entries().size() ? looks::entries()[(size_t)i].file : L"";
            if (!file.empty() && file != looks::selected() && confirmUnsavedColors(app, st.hwnd)) setLook(app, file);
            break;   // after Cancel, refresh shows the worn look in the list again
        }
        case IdEyesColor: case IdOutlineColor: case IdNoseColor: case IdMouthColor: case IdOutlineOff: case IdNoseOff: case IdMouthOff: {
            for (const auto& c : ColorRow) {   // shown on the cat; written into the file only on Save
                if (id == c.offId) draftColor(app, c.key, std::nullopt);
                if (id != c.id) continue;
                if (auto picked = pickColor(st.hwnd, c.key, shownColor(app, c.key))) draftColor(app, c.key, picked);
            }
            break;
        }
        case IdSaveColors: saveColors(app, st.hwnd); break;
        case IdReturnToDefault: returnLookToDefault(app, st.hwnd); break;
        case IdImportLook:
            if (confirmUnsavedColors(app, st.hwnd) && importLook(app, st.hwnd)) { rebuild(app); showTab(st.tab); }
            break;
        case IdDeleteLook:
            if (deleteLook(app, st.hwnd)) { rebuild(app); showTab(st.tab); }
            break;
        case IdMakeLook:
            ShellExecuteW(nullptr, L"open", L"https://whisku.app/look/", nullptr, nullptr, SW_SHOWNORMAL);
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
        case IdHabit:
            st.habit = std::clamp(chosen(id), 0, (int)std::size(Habits) - 1);
            SetWindowTextW(st.habitWhen, Habits[st.habit].when().c_str());
            Habits[st.habit].show(app);   // picking one shows it once; Demo shows it again
            break;
        case IdHabitDemo: Habits[st.habit].show(app); break;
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
                (Loc::mergeItIntoThe(where) + L"\n\n" + afterHookSetupNote(agent)).c_str(),
                Loc::hookSettingsCopied(claude::agentName(agent)).c_str(), MB_OK | MB_ICONINFORMATION);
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
        case IdLinkDemo: handleLinkCommand(app, CMD_LINK_DEMO); break;
        case IdLinkExplain: handleLinkCommand(app, CMD_LINK_EXPLAIN); break;
        case IdCheckUpdate:
            if (!app.availableUpdateVersion.empty()) startInAppUpdate(app);
            else if (app.menuOwnerHwnd) startAsyncUpdateCheck(app.menuOwnerHwnd, true, 0);
            break;
        case IdReportBug:
            ShellExecuteW(st.hwnd, L"open", bugReportUrl().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        case IdEmailBug:
            ShellExecuteW(st.hwnd, L"open", bugReportMailUrl().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        case IdDonate:
            ShellExecuteW(st.hwnd, L"open", Loc::httpsWhiskuAppDonate(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        default:
            return;
    }
    refresh(app);
}

/// Settings › About › Licenses: LICENSE-MIT (where Whisku started, and KuroCat's MIT License) and LICENSE (the
/// GPL-3.0), built into the exe (app.rc), one after the other in a read-only window.
namespace licenses {
constexpr int MitResource = 2, GplResource = 3;   // app.rc
constexpr int IdText = 1;
constexpr const wchar_t* Class = L"WhiskuLicensesWindow";
inline HWND& window() { static HWND w = nullptr; return w; }
inline HFONT& font() { static HFONT f = nullptr; return f; }

/// Both files in one text, the short one first, with Windows line ends.
inline std::wstring text() {
    std::wstring all;
    for (int id : { MitResource, GplResource }) {
        HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), MAKEINTRESOURCEW(10));   // RT_RCDATA
        HGLOBAL data = res ? LoadResource(nullptr, res) : nullptr;
        const char* bytes = data ? static_cast<const char*>(LockResource(data)) : nullptr;
        int size = res ? (int)SizeofResource(nullptr, res) : 0;
        std::wstring part = id == MitResource ? L"https://github.com/whisku-app/whisku/blob/main/LICENSE-MIT"
                                              : L"https://github.com/whisku-app/whisku/blob/main/LICENSE";
        if (bytes && size > 0) {
            part.assign(MultiByteToWideChar(CP_UTF8, 0, bytes, size, nullptr, 0), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, bytes, size, part.data(), (int)part.size());
        }
        while (!part.empty() && (part.back() == L'\n' || part.back() == L'\r')) part.pop_back();
        if (!all.empty()) all += L"\n\n" + std::wstring(77, L'\u2500') + L"\n\n";
        all += part;
    }
    std::wstring out;
    out.reserve(all.size() + all.size() / 20);
    for (wchar_t c : all) {
        if (c == L'\n') out += L"\r\n";
        else if (c != L'\r') out += c;
    }
    return out + L"\r\n";
}

/// The fixed-width font (the GPL centers its headings with spaces), sized for `dpi`, and the window as wide as
/// the longest line, so no line wraps.
inline void fit(HWND w, UINT dpi, bool resize) {
    HWND edit = GetDlgItem(w, IdText);
    HFONT old = font();
    font() = CreateFontW(-MulDiv(10, (int)dpi, 72), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    SendMessageW(edit, WM_SETFONT, (WPARAM)font(), TRUE);
    if (old) DeleteObject(old);
    int margin = MulDiv(10, (int)dpi, 96);
    SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(margin, margin));
    if (!resize) return;
    std::wstring all = text();
    HDC dc = GetDC(edit);
    HGDIOBJ was = SelectObject(dc, font());
    int longest = 0;
    for (size_t start = 0; start < all.size();) {
        size_t end = all.find(L"\r\n", start);
        if (end == std::wstring::npos) end = all.size();
        SIZE sz = {};
        GetTextExtentPoint32W(dc, all.c_str() + start, (int)(end - start), &sz);
        longest = std::max(longest, (int)sz.cx);
        start = end + 2;
    }
    SelectObject(dc, was);
    ReleaseDC(edit, dc);
    RECT r = { 0, 0, longest + 2 * margin + GetSystemMetricsForDpi(SM_CXVSCROLL, dpi) + MulDiv(8, (int)dpi, 96),
               MulDiv(560, (int)dpi, 96) };
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &mi);
    int width = std::min((int)(r.right - r.left), (int)(mi.rcWork.right - mi.rcWork.left));
    int height = std::min((int)(r.bottom - r.top), (int)(mi.rcWork.bottom - mi.rcWork.top));
    SetWindowPos(w, nullptr, (mi.rcWork.left + mi.rcWork.right - width) / 2, mi.rcWork.top + (mi.rcWork.bottom - mi.rcWork.top - height) / 3,
                 width, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

inline LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            MoveWindow(GetDlgItem(hwnd, IdText), 0, 0, LOWORD(lParam), HIWORD(lParam), TRUE);
            return 0;
        case WM_CTLCOLORSTATIC: {   // read-only, but white like a document instead of grey
            HDC dc = (HDC)wParam;
            SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
            SetBkColor(dc, GetSysColor(COLOR_WINDOW));
            return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
        }
        case WM_DPICHANGED: {
            fit(hwnd, HIWORD(wParam), false);
            RECT* r = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_DESTROY:
            window() = nullptr;
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/// Opens the window (in front of `owner`, the settings window), or brings it forward.
inline void open(HWND owner) {
    if (window()) {
        ShowWindow(window(), SW_SHOWNORMAL);
        SetForegroundWindow(window());
        return;
    }
    static bool registered = false;
    HINSTANCE inst = GetModuleHandleW(nullptr);
    if (!registered) {
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = windowProc;
        wc.hInstance = inst;
        wc.lpszClassName = Class;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
        RegisterClassExW(&wc);
        registered = true;
    }
    RECT o = {};
    if (owner) GetWindowRect(owner, &o);
    HWND w = CreateWindowExW(0, Class, Loc::whiskuLicenses(), WS_OVERLAPPEDWINDOW, o.left, o.top, 100, 100,
                             owner, nullptr, inst, nullptr);
    if (!w) return;
    window() = w;
    HWND edit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_READONLY,
                                0, 0, 100, 100, w, (HMENU)(INT_PTR)IdText, inst, nullptr);
    SendMessageW(edit, EM_SETLIMITTEXT, 0, 0);   // the GPL is longer than an edit field's usual 32K
    SetWindowTextW(edit, text().c_str());
    fit(w, GetDpiForWindow(w), true);
    ShowWindow(w, SW_SHOWNORMAL);
    SetForegroundWindow(w);
}
}  // namespace licenses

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
            } else if (hdr->idFrom == IdResetColors && (hdr->code == NM_CLICK || hdr->code == NM_RETURN)) {
                if (app) { discardColors(*app); refresh(*app); }
            } else if ((hdr->idFrom == IdLinks || hdr->idFrom == IdCredit) && (hdr->code == NM_CLICK || hdr->code == NM_RETURN)) {
                auto* link = reinterpret_cast<NMLINK*>(lParam);
                ShellExecuteW(hwnd, L"open", link->item.szUrl, nullptr, nullptr, SW_SHOWNORMAL);
            } else if (hdr->idFrom == IdLicenses && (hdr->code == NM_CLICK || hdr->code == NM_RETURN)) {
                licenses::open(hwnd);
            }
            return 0;
        }
        case WM_DRAWITEM:
            if (app && drawColorSquare(*app, reinterpret_cast<const DRAWITEMSTRUCT*>(lParam))) return TRUE;
            break;
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLORBTN: {
            HDC dc = (HDC)wParam;
            SetBkMode(dc, TRANSPARENT);
            bool note = std::find(st.notes.begin(), st.notes.end(), (HWND)lParam) != st.notes.end();
            bool warn = std::find(st.warnings.begin(), st.warnings.end(), (HWND)lParam) != st.warnings.end();
            SetTextColor(dc, warn ? RGB(178, 92, 0) : GetSysColor(note ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT));
            if (GetDlgCtrlID((HWND)lParam) == IdSupportAddress) {   // a read-only field repaints its text: draw it solid
                SetBkMode(dc, OPAQUE);
                SetBkColor(dc, GetSysColor(COLOR_WINDOW));
            }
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
        case WM_LBUTTONDOWN:   // a click on the page (not a control): stop typing in a text box, like the Mac
            SetFocus(hwnd);
            return 0;
        case WM_DPICHANGED: {
            auto* r = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
            if (app) { rebuild(*app); showTab(st.tab); }
            return 0;
        }
        case WM_CLOSE:
            if (app && !confirmUnsavedColors(*app, hwnd)) return 0;   // colors not saved: Save, Don't Save or Cancel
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
            st.warnings.clear();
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
    applySelectedLook(app, true);   // the folder read again (new looks show up) and the worn look as its file is now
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
    st.hwnd = CreateWindowExW(WS_EX_CONTROLPARENT, WindowClass, Loc::whiskuSettings(),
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
    auto langs = l10n::choices();
    l10n::set(index >= 0 && index < (int)langs.size() ? langs[index].language : l10n::Language::System);
    setTrayTip(app, linkTrayTip(app));
    updateFriendLabel(app);
    State& st = state();
    SetWindowTextW(st.hwnd, Loc::whiskuSettings());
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
