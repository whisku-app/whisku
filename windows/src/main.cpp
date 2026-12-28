// The build scripts may define these already.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <psapi.h>
#include <shellapi.h>
#include <commdlg.h>
#include <commctrl.h>
#include <winhttp.h>
#include <objidl.h>
#include <gdiplus.h>
#include <wtsapi32.h>
#include <string>
#include <vector>
#include <atomic>
#include <cstdlib>
#include <thread>
#include <cmath>
#include <cwchar>
#include <algorithm>
#include <random>
#include <cstdarg>
#include <cstdio>
#include "KeyMap.hpp"
#include "InputEngine.hpp"
#include "CatPhysics.hpp"
#include "TextCache.hpp"
#include "FrameScheduler.hpp"
#include "CatRenderer.hpp"
#include "CatLink.hpp"
#include "ClaudeAlerts.hpp"
#include "BreakReminder.hpp"
#include "ScreenPlacement.hpp"
#include "LookFile.hpp"
static_assert(placement::CanvasWidth == CatPhysics::CanvasWidth && placement::CanvasHeight == CatPhysics::CanvasHeight);
#include <UIAutomation.h>
#include <mmdeviceapi.h>
#include <endpointvolume.h>

#if defined(__MINGW32__) && !defined(__IAudioMeterInformation_INTERFACE_DEFINED__)
// MinGW's endpointvolume.h names this interface but leaves it out, so define it as the Windows SDK does
// (it tells whether sound is playing). The MSVC build doesn't use this.
MIDL_INTERFACE("C02216F6-8C67-4B5B-9D00-D008E73E0064")
IAudioMeterInformation : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetPeakValue(float* pfPeak) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMeteringChannelCount(UINT* pnChannelCount) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetChannelsPeakValues(UINT32 u32ChannelCount, float* afPeakValues) = 0;
    virtual HRESULT STDMETHODCALLTYPE QueryHardwareSupport(DWORD* pdwHardwareSupportMask) = 0;
};
__CRT_UUID_DECL(IAudioMeterInformation, 0xc02216f6, 0x8c67, 0x4b5b, 0x9d, 0x00, 0xd0, 0x08, 0xe7, 0x3e, 0x00, 0x64)
#endif

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "comdlg32.lib")   // the Open dialog (Settings > Cat > Import...)
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "gdiplus.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "advapi32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "wtsapi32.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")

// Claude Code hook setup, defined after this anonymous namespace (so declared outside it).
claude::HookSetup installAgentHooks(claude::Agent agent);
const wchar_t* agentHooksShownPath(claude::Agent agent);
std::wstring afterHookSetupNote(claude::Agent agent);
void reportHookSetup(HWND owner, const claude::HookSetup& setup, claude::Agent agent);
void setUpHooksOnFirstRun(HWND owner);

namespace {

// Whisku's version; release tags are "v" + it (keep in step with Resources/Info.plist CFBundleShortVersionString).
constexpr const wchar_t* APP_VERSION = L"1.6.1";
constexpr const wchar_t* VERSION_PROP = L"WhiskuVersion"; // set on the tray owner window so newer builds can take over older ones
constexpr const wchar_t* TRAY_OWNER_CLASS = L"WhiskuTrayOwnerClass";
constexpr const wchar_t* OVERLAY_CLASS = L"WhiskuOverlayWindowClass";
constexpr const wchar_t* FRIEND_CLASS = L"WhiskuFriendWindowClass";
// Updates come only from this fork's own GitHub Releases, never from upstream.
constexpr bool UPDATE_CHECKS_ENABLED = true;
constexpr const wchar_t* UPDATE_API_URL = L"https://api.github.com/repos/whisku-app/whisku/releases/latest";
/// The Windows download, newest name first: Whiskerkey became Whisku in 1.1.0 (1.0.2 was the first to accept both).
constexpr const char* UPDATE_WIN_ASSET_NAMES[] = { "Whisku-Windows-x64.exe", "Whiskerkey-Windows-x64.exe" };
constexpr double UPDATE_CHECK_INTERVAL = 6.0 * 3600.0;
constexpr double FRAME_INTERVAL = 1.0 / 60.0;
constexpr const wchar_t* UPDATE_PAGE_URL = L"https://github.com/whisku-app/whisku/releases/latest";
constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT WM_WAKE_EXISTING = WM_APP + 2;
constexpr UINT WM_UPDATE_CHECK_DONE = WM_APP + 3;
constexpr UINT WM_UPDATE_DOWNLOAD_DONE = WM_APP + 4;
constexpr UINT WM_REQUEST_QUIT = WM_APP + 5; // posted by a newer / elevated instance that is taking over
constexpr UINT WM_LOOK_READY = WM_APP + 6;   // the look loader: a look got ready off the UI thread (lookLoader::Ready)
constexpr UINT_PTR TIMER_RENDER = 1;
constexpr UINT_PTR TIMER_OFFER_HOOKS = 2;   // once, a few seconds after launch
constexpr int HOTKEY_CLICKTHROUGH_ID = 101;
UINT g_msgTaskbarCreated = 0;

enum MenuCmd : UINT {
    CMD_TOGGLE_VISIBLE = 1001,
    CMD_TOGGLE_CLICKTHROUGH,
    CMD_TOGGLE_TOPMOST,
    CMD_TOGGLE_AUTOSTART,
    CMD_TOGGLE_BADGES,
    CMD_TOGGLE_MOUSE_BADGES,
    CMD_TOGGLE_KEY_LEGENDS,
    CMD_TOGGLE_FOOT,
    CMD_TOGGLE_PET,
    CMD_COAT_BLACK,
    CMD_COAT_SIAMESE,
    CMD_COAT_SHORTHAIR,
    CMD_COAT_ORANGE_WHITE,
    CMD_KB_MILK,
    CMD_KB_HACKER,
    CMD_KB_RETRO,
    CMD_EYE_LIME,
    CMD_EYE_BLUE,
    CMD_EYE_AMBER,
    CMD_EYE_CYAN,
    CMD_EYE_SOFT_AMBER,
    CMD_EYE_REFERENCE_HAZEL,
    CMD_SCALE_65,
    CMD_SCALE_85,
    CMD_SCALE_100,
    CMD_SCALE_125,
    CMD_SCALE_150,
    CMD_DEMO_BURST,
    CMD_RESET_POS,
    CMD_CHECK_UPDATE,
    CMD_OPEN_UPDATE,
    CMD_RELAUNCH_ADMIN,
    CMD_TOGGLE_RUN_AS_ADMIN,
    CMD_LINK_CREATE,
    CMD_LINK_JOIN,
    CMD_LINK_RECONNECT,
    CMD_LINK_COPY,
    CMD_LINK_DISCONNECT,
    CMD_LINK_SHOW_FRIEND,
    CMD_LINK_EXPLAIN,
    CMD_LINK_NICKNAME,
    CMD_LINK_DEMO,
    CMD_LINK_PAUSE,
    CMD_TOGGLE_KEY_BUBBLES,
    CMD_TOGGLE_EARBUDS,
    CMD_SHOW_ALL,
    CMD_HIDE_ALL,
    CMD_TOGGLE_MOSQUITO,
    CMD_MOSQUITO_DEMO,
    CMD_CLAUDE_TOGGLE,
    CMD_CLAUDE_SOUND,
    CMD_CLAUDE_TEST_DONE,
    CMD_CLAUDE_TEST_NEEDS,
    CMD_CLAUDE_COPY,
    CMD_CLAUDE_SETUP,
    CMD_BREAK_OFF,
    CMD_BREAK_30,
    CMD_BREAK_60,
    CMD_BREAK_120,
    CMD_BREAK_180,
    CMD_BREAK_PREVIEW,
    CMD_SETTINGS,            // Settings (on the tab it showed last)
    CMD_SETTINGS_GENERAL,
    CMD_SETTINGS_CAT,
    CMD_SETTINGS_ALERTS,
    CMD_SETTINGS_LINK,
    CMD_SETTINGS_ABOUT,
    CMD_QUIT
};

struct AppState {
    HWND hwnd = nullptr;
    HWND menuOwnerHwnd = nullptr; // Non-NOACTIVATE helper window so TrackPopupMenu from tray NEVER fails!
    HICON trayIcon = nullptr;
    bool trayIconLight = false;   // drawn for a light taskbar
    NOTIFYICONDATAW nid = {};

    CatSettings settings;
    InputEngine input;
    CatPhysics physics;
    std::unique_ptr<look::Paint> lookPaint;   // the look the cat wears (nil: none to wear, the coat setting's cat)
    /// The look being got ready off the UI thread (lookLoader), as its file is, without colors picked but not saved;
    /// none when the cat already wears what was last asked for.
    std::optional<look::Look> wearing;
    /// Settings > Cat's color row: colors picked but not saved yet (none: taken off), for the look in `draftFile`. The
    /// cat shows them; Save writes them into the file, Reset throws them away (ColorDraft on the Mac).
    std::wstring draftFile;
    std::map<look::ColorKey, std::optional<look::Color>> draft;

    bool isVisible = true;
    bool hiddenForFullScreen = false;   // a full-screen app is in front (see updateFullScreenHiding)
    bool isDragging = false;
    POINT dragStartCursor = {};
    POINT dragStartWinOrigin = {};
    bool hasLastHover = false;
    Pt lastHoverCanvas = {};

    // Reusable 32-bit premultiplied DIB backing buffer
    HDC memDC = nullptr;
    HBITMAP dibBmp = nullptr;
    HBITMAP oldBmp = nullptr;
    void* dibBits = nullptr;
    int bufW = 0;
    int bufH = 0;

    double lastTickTime = 0.0;

    std::wstring availableUpdateVersion;
    std::wstring availableUpdateUrl;
    std::wstring availableAssetUrl;   // the .exe on the release
    long long availableAssetSize = 0; // its exact size, as GitHub lists it
    std::wstring availableAssetName;  // Whisku-Windows-x64.exe
    double nextUpdateCheckTime = 0.0;
    bool isUpdating = false;

    // Frames: 60 a second while the cats are busy, fewer while they idle or sleep (FrameScheduler.hpp)
    frames::Scheduler frames;
    UINT renderTimerMs = 16;   // the WM_TIMER fallback (menus, message boxes) follows the frame rate

    // Robustness against games, Win+L, sleep and display changes
    double lastRenderTime = 0.0;
    double nextHousekeepingTime = 0.0;
    double pendingTopmostTime = 0.0;
    int ulwFailures = 0;
    bool isElevated = false;
    bool foregroundBlocksKeys = false;   // foreground app runs as admin -> Windows (UIPI) hides its keys from us
    double lastBlockedForegroundTime = 0.0;
    bool warnedElevatedForeground = false;
    HWINEVENTHOOK foregroundHook = nullptr;
    bool sessionNotifyRegistered = false;

    // Cat Link: our cat on a friend's screen, theirs on ours
    catlink::Session link;
    catlink::Status lastLinkStatus = catlink::Status::Off;
    bool showFriendCat = true;
    std::wstring savedLinkCode;
    std::wstring nickname;
    std::deque<catlink::Session::Due> demoQueue;   // a pretend friend (menu demo), never sent anywhere
    double demoUntil = 0.0;
    double lastHeart = 0.0;
    int lastHeadphones = -1;                        // -1 = not known yet

    // Claude Code alerts: bubbles when a session finishes or waits for an approval (local only)
    claude::Center claude;
    // Break reminder: the cat suggests a break after a long stretch of work (local only)
    breaks::Center breaks;
    struct FriendCat {
        HWND hwnd = nullptr;
        bool shown = false;
        CatSettings settings;
        catlink::RemoteDriver driver;
        CatPhysics physics;
        bool dragging = false;
        POINT dragStartCursor = {};
        POINT dragStartWinOrigin = {};
        bool hasLastHover = false;
        Pt lastHover = {};
        std::wstring label;
        bool labelDim = false;
        HDC memDC = nullptr;
        HBITMAP dibBmp = nullptr;
        HBITMAP oldBmp = nullptr;
        void* dibBits = nullptr;
        int bufW = 0, bufH = 0;

        void destroyBuffer() {
            if (memDC && oldBmp) SelectObject(memDC, oldBmp);
            if (dibBmp) DeleteObject(dibBmp);
            if (memDC) DeleteDC(memDC);
            memDC = nullptr; dibBmp = nullptr; oldBmp = nullptr; dibBits = nullptr; bufW = bufH = 0;
        }
        void ensureBuffer(int w, int h) {
            if (w == bufW && h == bufH && memDC && dibBits) return;
            destroyBuffer();
            HDC screenDC = GetDC(nullptr);
            memDC = CreateCompatibleDC(screenDC);
            ReleaseDC(nullptr, screenDC);
            BITMAPINFO bmi = {};
            bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
            bmi.bmiHeader.biWidth = w;
            bmi.bmiHeader.biHeight = -h;
            bmi.bmiHeader.biPlanes = 1;
            bmi.bmiHeader.biBitCount = 32;
            bmi.bmiHeader.biCompression = BI_RGB;
            dibBmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &dibBits, nullptr, 0);
            if (dibBmp) { oldBmp = (HBITMAP)SelectObject(memDC, dibBmp); bufW = w; bufH = h; }
        }
    } friendCat;

    void destroyBuffer() {
        if (memDC && oldBmp) SelectObject(memDC, oldBmp);
        if (dibBmp) DeleteObject(dibBmp);
        if (memDC) DeleteDC(memDC);
        memDC = nullptr; dibBmp = nullptr; oldBmp = nullptr; dibBits = nullptr;
        bufW = 0; bufH = 0;
    }

    void ensureBuffer(int w, int h) {
        if (w == bufW && h == bufH && memDC && dibBits) return;
        destroyBuffer();

        HDC screenDC = GetDC(nullptr);
        memDC = CreateCompatibleDC(screenDC);
        ReleaseDC(nullptr, screenDC);

        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h; // top-down 32bpp DIB
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;

        dibBmp = CreateDIBSection(memDC, &bmi, DIB_RGB_COLORS, &dibBits, nullptr, 0);
        if (dibBmp) {
            oldBmp = (HBITMAP)SelectObject(memDC, dibBmp);
            bufW = w;
            bufH = h;
        }
    }
};

AppState* g_app = nullptr;

HICON createCatTrayIcon(int size, bool lightTaskbar);

// MARK: - Windows Auto-Start (HKCU\Software\Microsoft\Windows\CurrentVersion\Run)

std::wstring getCurrentExeQuotedPath() {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0]) - 1));
    if (len == 0) return L"";
    return L"\"" + std::wstring(buf, len) + L"\"";
}

/// The "start with Windows" entry (HKCU\...\Run): "Whisku", or "Whiskerkey" from before the rename.
constexpr const wchar_t* AUTO_START_NAMES[] = { L"Whisku", L"Whiskerkey" };

bool isAutoStartEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    bool exists = false;
    for (const wchar_t* name : AUTO_START_NAMES) {
        DWORD type = 0, size = 0;
        exists = exists || (RegQueryValueExW(hKey, name, nullptr, &type, nullptr, &size) == ERROR_SUCCESS && size > 0);
    }
    RegCloseKey(hKey);
    return exists;
}

bool setAutoStartEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, nullptr, 0, KEY_WRITE, nullptr, &hKey, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    bool ok = false;
    if (enable) {
        std::wstring cmd = getCurrentExeQuotedPath();
        if (!cmd.empty()) {
            ok = (RegSetValueExW(hKey, AUTO_START_NAMES[0], 0, REG_SZ, (const BYTE*)cmd.c_str(), (DWORD)((cmd.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS);
            if (ok) RegDeleteValueW(hKey, AUTO_START_NAMES[1]);   // the entry from before the rename
        }
    } else {
        ok = true;
        for (const wchar_t* name : AUTO_START_NAMES) {
            LSTATUS st = RegDeleteValueW(hKey, name);
            ok = ok && (st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND);
        }
    }
    RegCloseKey(hKey);
    return ok;
}

void showTrayBalloon(AppState& app, const wchar_t* title, const wchar_t* body) {
    NOTIFYICONDATAW b = app.nid;
    b.uFlags = NIF_INFO;
    b.dwInfoFlags = NIIF_INFO | NIIF_NOSOUND;
    wcsncpy_s(b.szInfoTitle, title, _TRUNCATE);
    wcsncpy_s(b.szInfo, body, _TRUNCATE);
    Shell_NotifyIconW(NIM_MODIFY, &b);
}

// MARK: - Elevation (UIPI) helpers
//
// Many games (and launchers such as WeGame / anti-cheat clients) run as administrator. Windows'
// User Interface Privilege Isolation then refuses to deliver that window's keystrokes to normal
// programs — Raw Input, GetAsyncKeyState and low-level hooks all go silent — while mouse movement
// is still visible. That is exactly the "cat only sees the mouse in games" report. The only fix
// is for Whisku to run at the same level, so we detect it and offer an admin relaunch.

bool isCurrentProcessElevated() {
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
    TOKEN_ELEVATION te = {};
    DWORD sz = 0;
    bool elevated = GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &sz) && te.TokenIsElevated != 0;
    CloseHandle(tok);
    return elevated;
}

bool isProcessElevatedOrProtected(DWORD pid) {
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h) return GetLastError() == ERROR_ACCESS_DENIED; // protected / anti-cheat processes
    bool elevated = false;
    HANDLE tok = nullptr;
    if (OpenProcessToken(h, TOKEN_QUERY, &tok)) {
        TOKEN_ELEVATION te = {};
        DWORD sz = 0;
        if (GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &sz)) elevated = te.TokenIsElevated != 0;
        CloseHandle(tok);
    } else {
        elevated = (GetLastError() == ERROR_ACCESS_DENIED);
    }
    CloseHandle(h);
    return elevated;
}

bool commandLineHasFlag(const wchar_t* flag) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) return false;
    bool found = false;
    for (int i = 1; i < argc; ++i) {
        if (_wcsicmp(argv[i], flag) == 0) { found = true; break; }
    }
    LocalFree(argv);
    return found;
}

/// Starts a new elevated copy of this exe (UAC prompt). Returns false if the user declined.
bool relaunchSelfElevated(const wchar_t* params) {
    wchar_t exe[MAX_PATH * 2] = {};
    if (GetModuleFileNameW(nullptr, exe, (DWORD)(sizeof(exe) / sizeof(exe[0]) - 1)) == 0) return false;
    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOASYNC;
    sei.lpVerb = L"runas";
    sei.lpFile = exe;
    sei.lpParameters = params;
    sei.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&sei) != FALSE;
}

/// True when the foreground window covers its whole monitor (borderless / fullscreen games).
bool isForegroundFullscreen() {
    HWND fg = GetForegroundWindow();
    if (!fg || fg == GetDesktopWindow() || fg == GetShellWindow()) return false;
    wchar_t cls[64] = {};
    GetClassNameW(fg, cls, 63);
    if (wcscmp(cls, L"WorkerW") == 0 || wcscmp(cls, L"Progman") == 0) return false;
    RECT wr = {};
    if (!GetWindowRect(fg, &wr)) return false;
    MONITORINFO mi = {};
    mi.cbSize = sizeof(mi);
    if (!GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) return false;
    return wr.left <= mi.rcMonitor.left && wr.top <= mi.rcMonitor.top &&
           wr.right >= mi.rcMonitor.right && wr.bottom >= mi.rcMonitor.bottom;
}

// MARK: - Auto Update Checker (GitHub Releases via WinHTTP)

struct UpdateCheckResult {
    bool ok = false;
    bool manual = false;
    bool hasUpdate = false;
    bool noRelease = false;           // the fork has not published a release yet (HTTP 404)
    std::wstring latestTag;
    std::wstring releaseUrl;
    std::wstring assetUrl;
    long long assetSize = 0;
    std::wstring assetName;
};

std::wstring utf8ToWide(const std::string& s) {
    if (s.empty()) return L"";
    int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
    if (n <= 0) return L"";
    std::wstring w(n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
    return w;
}

/// Every number in a version, in order: "v1.3.3-mmccqq.5" -> {1, 3, 3, 5}.
std::vector<int> versionParts(const std::wstring& v) {
    std::vector<int> parts;
    int cur = 0;
    bool inNum = false;
    for (wchar_t c : v) {
        if (c >= L'0' && c <= L'9') { cur = cur * 10 + (c - L'0'); inNum = true; }
        else if (inNum) { parts.push_back(cur); cur = 0; inNum = false; }
    }
    if (inNum) parts.push_back(cur);
    return parts;
}

bool isSemVerNewer(const std::wstring& lhs, const std::wstring& rhs) {
    auto parse = versionParts;
    auto a = parse(lhs);
    auto b = parse(rhs);
    size_t n = std::max(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) {
        int va = i < a.size() ? a[i] : 0;
        int vb = i < b.size() ? b[i] : 0;
        if (va != vb) return va > vb;
    }
    return false;
}

/// "1.3.3-mmccqq.5" -> 1030305. Stored as a window property so a newly launched (newer) build can
/// tell which version is already running. Builds up to 1.3.2 never set it (reads back as 0); older
/// builds stored "1.3.3" as 10303, which is still smaller than every fork release.
int versionToNumber(const std::wstring& v) {
    std::vector<int> p = versionParts(v);
    p.resize(4, 0);
    return p[0] * 1000000 + p[1] * 10000 + p[2] * 100 + std::min(p[3], 99);
}

std::wstring currentExePath() {
    wchar_t buf[MAX_PATH * 2] = {};
    DWORD len = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0]) - 1));
    return std::wstring(buf, len);
}

/// HTTPS GET of a full URL (redirects followed, e.g. GitHub -> its download servers). Returns the body
/// for a 2xx answer; `status` gets the HTTP status (0 if there was no answer).
std::string httpsGet(const std::wstring& url, DWORD& status, DWORD receiveTimeoutMs, size_t maxBytes) {
    status = 0;
    std::string body;
    URL_COMPONENTS uc = { sizeof(uc) };
    wchar_t host[256] = {}, path[2048] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path;  uc.dwUrlPathLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) return body;
    std::wstring ua = std::wstring(L"Whisku/") + APP_VERSION;
    HINTERNET hSession = WinHttpOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) return body;
    WinHttpSetTimeouts(hSession, 10000, 10000, 15000, (int)receiveTimeoutMs);
    if (HINTERNET hConnect = WinHttpConnect(hSession, host, uc.nPort, 0)) {
        if (HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)) {
            const wchar_t* headers = L"Accept: application/vnd.github+json, application/octet-stream\r\n";
            if (WinHttpSendRequest(hRequest, headers, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                WinHttpReceiveResponse(hRequest, nullptr)) {
                DWORD size = sizeof(status);
                WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX);
                if (status >= 200 && status < 300) {
                    DWORD avail = 0;
                    while (WinHttpQueryDataAvailable(hRequest, &avail) && avail > 0 && body.size() < maxBytes) {
                        std::vector<char> buf(avail);
                        DWORD got = 0;
                        if (!WinHttpReadData(hRequest, buf.data(), avail, &got) || got == 0) break;
                        body.append(buf.data(), got);
                    }
                }
            }
            WinHttpCloseHandle(hRequest);
        }
        WinHttpCloseHandle(hConnect);
    }
    WinHttpCloseHandle(hSession);
    return body;
}

/// KuroCat's releases (v1.3.3-mmccqq.N) are never updates for Whisku, even though their numbers are
/// higher than 1.x.
bool isWhiskerkeyRelease(const std::wstring& tag) { return tag.find(L"mmccqq") == std::wstring::npos; }

/// GitHub's "latest release" JSON -> tag, release page and the Windows .exe (URL + exact size). The first
/// of UPDATE_WIN_ASSET_NAMES found wins; `assetName` (tests) looks for that one name only.
bool parseLatestRelease(const std::string& json, UpdateCheckResult& out, const char* assetName = nullptr) {
    auto v = catlink::JsonReader::parse(json);
    if (!v || v->type != catlink::JsonReader::Value::Object) return false;
    auto str = [](const catlink::JsonReader::Value* x) { return x && x->type == catlink::JsonReader::Value::String ? x->str : std::string(); };
    std::string tag = str(v->get("tag_name"));
    if (tag.empty()) return false;
    out.latestTag = utf8ToWide(tag);
    std::string page = str(v->get("html_url"));
    out.releaseUrl = page.empty() ? UPDATE_PAGE_URL : utf8ToWide(page);
    const auto* assets = v->get("assets");
    if (!assets || assets->type != catlink::JsonReader::Value::Array) return true;
    std::vector<const char*> names;
    if (assetName) names.push_back(assetName);
    else names.assign(std::begin(UPDATE_WIN_ASSET_NAMES), std::end(UPDATE_WIN_ASSET_NAMES));
    for (const char* name : names) {
        for (const auto& asset : assets->items) {
            if (str(asset.get("name")) != name) continue;
            out.assetName = utf8ToWide(name);
            out.assetUrl = utf8ToWide(str(asset.get("browser_download_url")));
            if (const auto* size = asset.get("size"); size && size->type == catlink::JsonReader::Value::Number) out.assetSize = (long long)size->number;
            return true;
        }
    }
    return true;
}

void startAsyncUpdateCheck(HWND notifyHwnd, bool manual, int delayMs = 0) {
    std::thread([notifyHwnd, manual, delayMs]() {
        if (delayMs > 0) Sleep((DWORD)delayMs);
        auto* res = new UpdateCheckResult();
        res->manual = manual;
        DWORD status = 0;
        std::string body = httpsGet(UPDATE_API_URL, status, 15000, 1u << 20);
        if (status == 404) {
            res->noRelease = true;
        } else if (status == 200 && parseLatestRelease(body, *res)) {
            res->ok = true;
            res->hasUpdate = isWhiskerkeyRelease(res->latestTag) && isSemVerNewer(res->latestTag, APP_VERSION);
        }
        if (!PostMessageW(notifyHwnd, WM_UPDATE_CHECK_DONE, 0, reinterpret_cast<LPARAM>(res))) {
            delete res;
        }
    }).detach();
}

struct UpdateDownloadResult {
    bool ok = false;
    std::wstring batPath;
};

/// Where a downloaded update goes: <name>.exe in the running exe's folder, where <name> is the
/// download's app name (Whisku-Windows-x64.exe -> Whisku.exe). If the running exe has another name (a
/// browser's "Whisku (1).exe", or the old Whisku.exe), that one is removed afterwards. If the folder
/// can't be written, the update goes to %LOCALAPPDATA%\Programs\<name> instead.
struct UpdateTarget { std::wstring exe; bool renamed = false; std::wstring fallbackDir; std::wstring fallbackExe; };
UpdateTarget updateTarget(const std::wstring& curExe, const std::wstring& assetName, const std::wstring& localAppData, const std::wstring& tempDir) {
    UpdateTarget t;
    size_t slash = curExe.find_last_of(L"\\/");
    std::wstring dir = slash == std::wstring::npos ? L"." : curExe.substr(0, slash);
    std::wstring file = slash == std::wstring::npos ? curExe : curExe.substr(slash + 1);
    std::wstring name = assetName.rfind(L"Whisku-", 0) == 0 ? L"Whisku" : L"Whiskerkey";
    bool known = assetName.rfind(L"Whisku-", 0) == 0 || assetName.rfind(L"Whiskerkey", 0) == 0;
    t.renamed = known && _wcsicmp(file.c_str(), (name + L".exe").c_str()) != 0;
    t.exe = t.renamed ? dir + L"\\" + name + L".exe" : curExe;
    t.fallbackDir = !localAppData.empty() ? localAppData + L"\\Programs\\" + name : tempDir + name;
    t.fallbackExe = t.fallbackDir + L"\\" + name + L".exe";
    return t;
}

/// The batch file that waits for this process to quit, moves the download into place (removing the old
/// exe if the update has a new name), and starts it. If the move keeps failing, the update is copied to the
/// per-user fallback folder instead; if even that fails, the old exe is started again. `launch` starts a
/// program (the self-test passes "rem" so nothing runs). Paths are in the local ANSI code page, for cmd.exe.
std::string updateBatch(DWORD pid, const std::string& src, const std::string& dst, const std::string& oldExe, bool renamed,
                        const std::string& fbDir, const std::string& fbExe, const std::string& launch = "start \"\"") {
    std::string bat = "@echo off\r\n:wait\r\n"
        "tasklist /FI \"PID eq " + std::to_string(pid) + "\" 2>nul | find \"" + std::to_string(pid) + "\" >nul\r\n"
        "if not errorlevel 1 (\r\n"
        "  ping -n 2 127.0.0.1 >nul\r\n"
        "  goto wait\r\n"
        ")\r\n"
        "set /a tries=0\r\n"
        ":retry\r\n"
        "move /y \"" + src + "\" \"" + dst + "\" >nul 2>&1\r\n"
        "if not errorlevel 1 goto moved\r\n"
        "set /a tries+=1\r\n"
        "if %tries% lss 15 (\r\n"
        "  ping -n 2 127.0.0.1 >nul\r\n"
        "  goto retry\r\n"
        ")\r\n"
        "if not exist \"" + fbDir + "\" mkdir \"" + fbDir + "\"\r\n"
        "copy /y \"" + src + "\" \"" + fbExe + "\" >nul 2>&1\r\n"
        "if errorlevel 1 goto launchold\r\n"
        "del /q \"" + src + "\" >nul 2>&1\r\n" +
        launch + " \"" + fbExe + "\"\r\n"
        "goto done\r\n"
        ":moved\r\n" +
        (renamed ? "del /q \"" + oldExe + "\" >nul 2>&1\r\n" : std::string()) +
        launch + " \"" + dst + "\"\r\n"
        "goto done\r\n"
        ":launchold\r\n" +
        launch + " \"" + oldExe + "\"\r\n"
        ":done\r\n"
        "del \"%~f0\"\r\n";
    return bat;
}

void startInAppUpdate(AppState& app) {
    if (app.isUpdating || !app.menuOwnerHwnd) return;
    app.isUpdating = true;
    HWND notifyHwnd = app.menuOwnerHwnd;

    std::wstring assetUrl = app.availableAssetUrl;
    long long expectedSize = app.availableAssetSize;
    std::wstring assetName = app.availableAssetName;
    std::thread([notifyHwnd, assetUrl, expectedSize, assetName]() {
        auto* res = new UpdateDownloadResult();
        DWORD status = 0;
        std::string exeBytes = assetUrl.empty() ? std::string() : httpsGet(assetUrl, status, 60000, 64u << 20);

        // Must be a complete Windows program: exactly the size GitHub lists, starting with "MZ".
        bool complete = expectedSize <= 0 || (long long)exeBytes.size() == expectedSize;
        if (complete && exeBytes.size() > 50000 && exeBytes[0] == 'M' && exeBytes[1] == 'Z') {
            wchar_t curExe[MAX_PATH] = {};
            GetModuleFileNameW(nullptr, curExe, MAX_PATH);
            wchar_t tempDir[MAX_PATH] = {};
            GetTempPathW(MAX_PATH, tempDir);

            // Keep a real .exe extension so the fallback below can launch it directly.
            std::wstring curExeStr(curExe);
            std::wstring newExePath = (curExeStr.size() > 4 && _wcsicmp(curExeStr.c_str() + curExeStr.size() - 4, L".exe") == 0)
                ? curExeStr.substr(0, curExeStr.size() - 4) + L".update.exe"
                : curExeStr + L".update.exe";
            HANDLE hNew = CreateFileW(newExePath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (hNew == INVALID_HANDLE_VALUE) {
                newExePath = std::wstring(tempDir) + L"Whisku_update.exe";
                hNew = CreateFileW(newExePath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            }
            if (hNew != INVALID_HANDLE_VALUE) {
                DWORD written = 0;
                BOOL okWrite = WriteFile(hNew, exeBytes.data(), (DWORD)exeBytes.size(), &written, nullptr);
                CloseHandle(hNew);
                if (okWrite && written == (DWORD)exeBytes.size()) {
                    std::wstring batPath = std::wstring(tempDir) + L"whisku_update.bat";
                    // Use local ANSI codepage for cmd.exe .bat compatibility
                    auto wideToAcp = [](const std::wstring& w) -> std::string {
                        if (w.empty()) return "";
                        int n = WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
                        std::string s(n, '\0');
                        WideCharToMultiByte(CP_ACP, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
                        return s;
                    };
                    // Per-user fallback location (no admin rights needed) for when the old exe cannot be
                    // overwritten (read-only folder, antivirus lock...). Previously the move failed silently,
                    // the OLD exe was restarted and users kept being told a new version was available.
                    wchar_t localAppData[MAX_PATH] = {};
                    GetEnvironmentVariableW(L"LOCALAPPDATA", localAppData, MAX_PATH);
                    UpdateTarget target = updateTarget(curExe, assetName, localAppData, tempDir);
                    std::string batUtf8 = updateBatch(GetCurrentProcessId(), wideToAcp(newExePath), wideToAcp(target.exe), wideToAcp(curExe),
                                                      target.renamed, wideToAcp(target.fallbackDir), wideToAcp(target.fallbackExe));

                    HANDLE hBat = CreateFileW(batPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                    if (hBat != INVALID_HANDLE_VALUE) {
                        DWORD bw = 0;
                        BOOL okBat = WriteFile(hBat, batUtf8.data(), (DWORD)batUtf8.size(), &bw, nullptr);
                        CloseHandle(hBat);
                        if (okBat && bw == (DWORD)batUtf8.size()) {
                            res->ok = true;
                            res->batPath = batPath;
                        }
                    }
                }
            }
        }

        if (!PostMessageW(notifyHwnd, WM_UPDATE_DOWNLOAD_DONE, 0, reinterpret_cast<LPARAM>(res))) {
            delete res;
        }
    }).detach();
}

/// Whether the taskbar is light (Settings › Personalization › Colors). The value is missing on Windows 10
/// before 1903, whose taskbar is always dark.
bool taskbarIsLight() {
    DWORD value = 0, size = sizeof(value);
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                        L"SystemUsesLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) == ERROR_SUCCESS && value != 0;
}

/// The tray's small icon size (16 px at 100 % scaling, 32 px at 200 %), so the icon is drawn at the size
/// it is shown at instead of being scaled down.
int trayIconSize() {
    int size = GetSystemMetricsForDpi(SM_CXSMICON, GetDpiForSystem());
    return size < 16 ? 16 : size > 64 ? 64 : size;
}

/// Draws the tray icon (again) if there is none yet or the taskbar switched between light and dark.
void refreshTrayIcon(AppState& app) {
    bool light = taskbarIsLight();
    if (app.trayIcon && light == app.trayIconLight) return;
    HICON old = app.trayIcon;
    app.trayIcon = createCatTrayIcon(trayIconSize(), light);
    app.trayIconLight = light;
    if (app.nid.cbSize) {   // already in the tray
        app.nid.hIcon = app.trayIcon;
        app.nid.uFlags = NIF_ICON;
        Shell_NotifyIconW(NIM_MODIFY, &app.nid);
        app.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    }
    if (old) DestroyIcon(old);
}

void registerTrayIcon(AppState& app) {
    app.nid = {};
    refreshTrayIcon(app);
    app.nid.cbSize = sizeof(app.nid);
    app.nid.hWnd = app.menuOwnerHwnd ? app.menuOwnerHwnd : app.hwnd;
    app.nid.uID = 1;
    app.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    app.nid.uCallbackMessage = WM_TRAYICON;
    app.nid.hIcon = app.trayIcon;
    wcscpy_s(app.nid.szTip, Loc::whiskuKeyboardCatClick());
    Shell_NotifyIconW(NIM_ADD, &app.nid);
}

/// The tray icon, the same shape as the Mac menu bar icon: Whisku as in the app icon, head and shoulders,
/// cut off at the bottom, with the eyes cut out and the slit pupils left standing. Drawn in an 18 × 18 box
/// (y down). One color, like Windows' own tray icons: white on a dark taskbar, near-black on a light one.
HICON createCatTrayIcon(int size, bool lightTaskbar) {
    using namespace Gdiplus;
    // The pupils and the bottom edge sit on whole pixels, so they stay sharp at 16 px; the eyes stay
    // mirror images of each other.
    const float s = size / 18.0f;
    const float pupil = std::max(1.0f, std::round(1.05f * s));                    // in pixels
    const float leftEye = (std::round(6.3f * s - pupil / 2) + pupil / 2) / s;     // in the 18 box
    const float eyes[2] = { leftEye, 18.0f - leftEye };
    const float bottom = std::round(17.6f * s) / s;

    // Drawn 8× larger without smoothing, then each 8 × 8 block averaged into one pixel. GDI+'s own
    // smoothing draws shapes this small too thin (the pupils came out grey).
    const int k = 8, big = size * k;
    Bitmap hi(big, big, PixelFormat32bppARGB);
    {
        Graphics g(&hi);
        g.SetSmoothingMode(SmoothingModeNone);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.Clear(Color(0, 0, 0, 0));
        g.ScaleTransform(big / 18.0f, big / 18.0f);

        GraphicsPath p(FillModeAlternate);
        PointF at(1.8f, bottom);
        auto line = [&](PointF to) { p.AddLine(at, to); at = to; };
        auto cubic = [&](PointF c1, PointF c2, PointF to) { p.AddBezier(at, c1, c2, to); at = to; };
        auto quad = [&](PointF q, PointF to) {   // GDI+ has no quadratic curve: the same curve as a cubic
            cubic(PointF(at.X + (q.X - at.X) * 2 / 3, at.Y + (q.Y - at.Y) * 2 / 3),
                  PointF(to.X + (q.X - to.X) * 2 / 3, to.Y + (q.Y - to.Y) * 2 / 3), to);
        };
        cubic(PointF(1.8f, 13.5f), PointF(2.4f, 10.4f), PointF(3.4f, 8.0f));
        line(PointF(4.4f, 2.0f));
        quad(PointF(4.9f, 1.1f), PointF(5.4f, 1.8f));
        line(PointF(7.6f, 5.0f));
        quad(PointF(9.0f, 4.6f), PointF(10.4f, 5.0f));
        line(PointF(12.6f, 1.8f));
        quad(PointF(13.1f, 1.1f), PointF(13.6f, 2.0f));
        line(PointF(14.6f, 8.0f));
        cubic(PointF(15.6f, 10.4f), PointF(16.2f, 13.5f), PointF(16.2f, bottom));
        p.CloseFigure();
        for (float x : eyes) {
            p.AddEllipse(x - 1.85f, 10.0f - 1.85f, 3.7f, 3.7f);                  // eye hole
            p.AddEllipse(x - pupil / s / 2, 10.0f - 1.4f, pupil / s, 2.8f);      // slit pupil
        }
        SolidBrush solid(Color(255, 255, 255, 255));
        g.FillPath(&solid, &p);
    }
    Bitmap bmp(size, size, PixelFormat32bppARGB);
    Rect hiRect(0, 0, big, big), loRect(0, 0, size, size);
    BitmapData from = {}, to = {};
    if (hi.LockBits(&hiRect, ImageLockModeRead, PixelFormat32bppARGB, &from) == Ok) {
        if (bmp.LockBits(&loRect, ImageLockModeWrite, PixelFormat32bppARGB, &to) == Ok) {
            const UINT ink = lightTaskbar ? 0x1B1B1F : 0xFFFFFF;
            for (int y = 0; y < size; ++y) {
                UINT* out = reinterpret_cast<UINT*>(static_cast<BYTE*>(to.Scan0) + y * to.Stride);
                for (int x = 0; x < size; ++x) {
                    UINT sum = 0;
                    for (int sy = 0; sy < k; ++sy) {
                        const UINT* in = reinterpret_cast<const UINT*>(static_cast<const BYTE*>(from.Scan0)
                                                                       + (y * k + sy) * from.Stride) + x * k;
                        for (int sx = 0; sx < k; ++sx) sum += in[sx] >> 24;
                    }
                    out[x] = (sum + k * k / 2) / (k * k) << 24 | ink;
                }
            }
            bmp.UnlockBits(&to);
        }
        hi.UnlockBits(&from);
    }

    HICON hIcon = nullptr;
    bmp.GetHICON(&hIcon);
    return hIcon;
}

void computeDefaultOrigin(int w, int h, int& outX, int& outY) {
    RECT work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    outX = work.right - w - 24;
    outY = work.bottom - h - 12;
}

POINT defaultSpot(int w, int h) {
    int x = 0, y = 0;
    computeDefaultOrigin(w, h, x, y);
    return POINT{ x, y };
}

void regWrite(const wchar_t* name, const std::wstring* str, DWORD dword);

/// The friend's cat is always the same size as ours (as on the Mac): after a size change, its window is resized
/// around its bottom centre, and where it is now is remembered (as after a drag).
void fitFriendCatToScale(AppState& app, bool persist) {
    HWND fw = app.friendCat.hwnd;
    if (!fw) return;
    int newW = (int)std::round(CatPhysics::CanvasWidth * app.settings.scale);
    int newH = (int)std::round(CatPhysics::CanvasHeight * app.settings.scale);
    RECT r = {};
    GetWindowRect(fw, &r);
    if (r.right - r.left == newW && r.bottom - r.top == newH) return;
    int x = (r.left + r.right) / 2 - newW / 2, y = r.bottom - newH;
    SetWindowPos(fw, nullptr, x, y, newW, newH, SWP_NOZORDER | SWP_NOACTIVATE);
    if (persist) {
        regWrite(L"FriendHasPos", nullptr, 1);
        regWrite(L"FriendPosX", nullptr, (DWORD)x);
        regWrite(L"FriendPosY", nullptr, (DWORD)y);
    }
}

void applyWindowScaleAndPosition(AppState& app, bool anchorBottomCenter, bool persist = true) {
    int newW = (int)std::round(CatPhysics::CanvasWidth * app.settings.scale);
    int newH = (int)std::round(CatPhysics::CanvasHeight * app.settings.scale);

    int x = app.settings.posX;
    int y = app.settings.posY;
    if (anchorBottomCenter && app.hwnd) {
        RECT r = {};
        GetWindowRect(app.hwnd, &r);
        int oldMidX = (r.left + r.right) / 2;
        int oldBotY = r.bottom;
        x = oldMidX - newW / 2;
        y = oldBotY - newH;
    } else if (x == -99999 || y == -99999) {
        computeDefaultOrigin(newW, newH, x, y);
    }

    // A spot on no monitor (its monitor unplugged) gets the default corner, which isn't saved, so the cat
    // goes back to its spot when that monitor comes back.
    bool offScreen = false;
    POINT p = placement::choose({ POINT{ x, y } }, newW, newH, placement::monitors(),
                                defaultSpot(newW, newH), &offScreen);
    x = p.x;
    y = p.y;

    HWND insertAfter = app.settings.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST;
    SetWindowPos(app.hwnd, insertAfter, x, y, newW, newH, SWP_NOACTIVATE);
    if (persist && !offScreen) {
        app.settings.posX = x;
        app.settings.posY = y;
        app.settings.saveToRegistry();
    }
    fitFriendCatToScale(app, persist);
}

DWORD regReadDword(const wchar_t* name, DWORD def);

/// Where the user last put the friend's cat, if anywhere.
std::optional<POINT> friendSavedSpot() {
    if (!regReadDword(L"FriendHasPos", 0)) return std::nullopt;
    return POINT{ (LONG)(int)regReadDword(L"FriendPosX", 0), (LONG)(int)regReadDword(L"FriendPosY", 0) };
}

/// After monitors change (one unplugged or plugged back in, a new resolution or arrangement), and after sleep,
/// unlock or a stall: puts each cat at its saved spot if that's on a monitor, else where it is now, else at its
/// default spot. Nothing is saved, so a cat goes back to its spot when that monitor comes back (as on the Mac).
void placeCatsOnScreens(AppState& app) {
    if (!app.hwnd) return;
    int w = (int)std::round(CatPhysics::CanvasWidth * app.settings.scale);
    int h = (int)std::round(CatPhysics::CanvasHeight * app.settings.scale);
    auto screens = placement::monitors();
    auto now = [](HWND hwnd) -> std::optional<POINT> {
        RECT r = {};
        if (!hwnd || !GetWindowRect(hwnd, &r)) return std::nullopt;
        return POINT{ r.left, r.top };
    };
    std::optional<POINT> saved;
    if (app.settings.posX != -99999 && app.settings.posY != -99999) saved = POINT{ app.settings.posX, app.settings.posY };
    POINT p = placement::choose({ saved, now(app.hwnd) }, w, h, screens, defaultSpot(w, h));
    SetWindowPos(app.hwnd, app.settings.alwaysOnTop ? HWND_TOPMOST : HWND_NOTOPMOST, p.x, p.y, w, h, SWP_NOACTIVATE);

    HWND fw = app.friendCat.hwnd;
    if (!fw || app.friendCat.dragging) return;
    // The friend's cat sits to the left of ours, or to the right when there's no room on the left.
    POINT left = { p.x - w - 12, p.y }, right = { p.x + w + 12, p.y };
    POINT f = placement::choose({ friendSavedSpot(), now(fw), left }, w, h, screens, right);
    SetWindowPos(fw, nullptr, f.x, f.y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

/// Puts the cat back on top of other topmost windows (borderless/fullscreen games that make
/// themselves topmost after launching used to bury the cat, which looked like it "vanished").
void assertTopmost(AppState& app) {
    if (!app.hwnd || !app.isVisible || !app.settings.alwaysOnTop) return;
    SetWindowPos(app.hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER | SWP_NOSENDCHANGING);
}

/// Full self-repair after Win+L unlock, sleep/resume, display-mode changes (games switching
/// resolution) or a rendering stall: clears stuck keys, re-registers Raw Input, rebuilds the
/// layered-window buffer, restarts the frame timer and re-places the window on a visible monitor
/// WITHOUT overwriting the user's saved position.
void recoverAfterSystemEvent(AppState& app) {
    if (!app.hwnd) return;
    double now = nowSeconds();
    app.input.resetAllState();
    app.input.registerRawInput(app.hwnd);
    app.input.lastMouseMoveTime = now; // wake the cat up so it visibly greets the user again
    app.destroyBuffer();
    app.ulwFailures = 0;
    app.isDragging = false;
    app.lastTickTime = now;
    app.frames.nextFrame = 0.0;
    app.frames.wake(now);
    app.lastRenderTime = now;
    KillTimer(app.hwnd, TIMER_RENDER);
    app.renderTimerMs = 16;
    SetTimer(app.hwnd, TIMER_RENDER, app.renderTimerMs, nullptr);
    if (app.isVisible && !app.hiddenForFullScreen) ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);
    placeCatsOnScreens(app);
    app.pendingTopmostTime = now + 1.5; // some games re-assert topmost shortly after a mode switch
}

/// Once per second: watchdog + game helpers.
/// Should the cats step aside? Only while "Show over full-screen games and apps" is off and a full-screen
/// window (a video, a game, a presentation) of another app fills the cat's monitor.
bool shouldHideForFullScreen(bool showOverFullScreen, bool foregroundFullscreen, bool sameMonitor, bool ownWindow) {
    return !showOverFullScreen && foregroundFullscreen && sameMonitor && !ownWindow;
}

void showFriendWindow(AppState& app, bool show);

/// Hides the cats while a full-screen app is in front (unless that's allowed), and shows them again after.
void updateFullScreenHiding(AppState& app, bool foregroundFullscreen) {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    bool sameMonitor = fg && app.hwnd && MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST) == MonitorFromWindow(app.hwnd, MONITOR_DEFAULTTONEAREST);
    bool hide = shouldHideForFullScreen(app.settings.fullScreenOverlay, foregroundFullscreen, sameMonitor, pid == GetCurrentProcessId());
    if (hide == app.hiddenForFullScreen) return;
    app.hiddenForFullScreen = hide;
    if (app.isVisible && app.hwnd) ShowWindow(app.hwnd, hide ? SW_HIDE : SW_SHOWNOACTIVATE);
    if (app.friendCat.hwnd) ShowWindow(app.friendCat.hwnd, app.friendCat.shown && !hide ? SW_SHOWNOACTIVATE : SW_HIDE);
}

void housekeeping(AppState& app) {
    double now = nowSeconds();
    if (now < app.nextHousekeepingTime) return;
    app.nextHousekeepingTime = now + 1.0;
    if (!app.hwnd) return;

    // Rendering stalled for >2s while visible (e.g. the layered window lost its surface): self-heal.
    if (app.isVisible && app.lastRenderTime > 0.0 && now - app.lastRenderTime > 2.0) {
        recoverAfterSystemEvent(app);
        return;
    }
    if (app.isVisible && !app.hiddenForFullScreen && !IsWindowVisible(app.hwnd)) ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);

    // Check this fork's releases again every few hours (the first check runs shortly after launch).
    if (UPDATE_CHECKS_ENABLED && app.menuOwnerHwnd && !app.isUpdating) {
        if (app.nextUpdateCheckTime == 0.0) app.nextUpdateCheckTime = now + UPDATE_CHECK_INTERVAL;
        else if (now >= app.nextUpdateCheckTime) {
            app.nextUpdateCheckTime = now + UPDATE_CHECK_INTERVAL;
            startAsyncUpdateCheck(app.menuOwnerHwnd, false);
        }
    }

    bool fullscreenFg = isForegroundFullscreen();
    updateFullScreenHiding(app, fullscreenFg);
    if (app.pendingTopmostTime > 0.0 && now >= app.pendingTopmostTime) {
        app.pendingTopmostTime = 0.0;
        assertTopmost(app);
    } else if (fullscreenFg) {
        assertTopmost(app);
    }

    // Detect admin-level games whose keystrokes Windows withholds from us.
    app.foregroundBlocksKeys = false;
    if (!app.isElevated) {
        HWND fg = GetForegroundWindow();
        DWORD pid = 0;
        if (fg) GetWindowThreadProcessId(fg, &pid);
        if (pid && pid != GetCurrentProcessId() && isProcessElevatedOrProtected(pid)) {
            app.foregroundBlocksKeys = true;
            app.lastBlockedForegroundTime = now;
            if (fullscreenFg && !app.warnedElevatedForeground) {
                app.warnedElevatedForeground = true;
                showTrayBalloon(app,
                    Loc::whiskuCanTHear(),
                    Loc::thisGameRunsAs());
            }
        }
    }
}

void quitApp(AppState& app) {
    // Destroying the overlay runs the normal WM_DESTROY cleanup (tray icon, hotkey...) and quits.
    if (app.hwnd && IsWindow(app.hwnd)) DestroyWindow(app.hwnd);
    else PostQuitMessage(0);
}

void setClickThrough(HWND hwnd, bool transparent) {
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    bool isTrans = (ex & WS_EX_TRANSPARENT) != 0;
    if (isTrans != transparent) {
        if (transparent) ex |= WS_EX_TRANSPARENT;
        else ex &= ~WS_EX_TRANSPARENT;
        SetWindowLongPtrW(hwnd, GWL_EXSTYLE, ex);
    }
}

// MARK: - Cat Link

/// Tracks whether the focused control is a password field (UI Automation, on a background thread), so
/// no keyboard activity is shared while the user types a password. Best effort: it covers browsers,
/// Win32 and UWP apps that expose UI Automation.
class PasswordFocusWatcher {
public:
    std::atomic<bool> isPassword{false};
    void start() {
        event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event_) return;
        std::thread([this] { run(); }).detach();
        hook_ = SetWinEventHook(EVENT_OBJECT_FOCUS, EVENT_OBJECT_FOCUS, nullptr, onFocus, 0, 0,
                                WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
    }
    void stop() { if (hook_) UnhookWinEvent(hook_); hook_ = nullptr; }
private:
    HANDLE event_ = nullptr;
    HWINEVENTHOOK hook_ = nullptr;
    static void CALLBACK onFocus(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD);
    void run() {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
        IUIAutomation* uia = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                    __uuidof(IUIAutomation), reinterpret_cast<void**>(&uia))) || !uia) return;
        while (WaitForSingleObject(event_, INFINITE) == WAIT_OBJECT_0) {
            IUIAutomationElement* el = nullptr;
            BOOL pw = FALSE;
            if (SUCCEEDED(uia->GetFocusedElement(&el)) && el) {
                el->get_CurrentIsPassword(&pw);
                el->Release();
            }
            isPassword = pw != FALSE;
        }
    }
};
PasswordFocusWatcher g_passwordWatcher;
void CALLBACK PasswordFocusWatcher::onFocus(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    if (g_passwordWatcher.event_) SetEvent(g_passwordWatcher.event_);
}

/// Watches the default sound output on a background thread: headphones (form factor Headphones /
/// Headset, or a headphone-like name) and whether anything is audible. Only the device type and
/// the output level are read, never any audio.
class AudioOutputWatcher {
public:
    std::atomic<int> headphones{-1};   // -1 unknown, 0 speakers, 1 headphones
    std::atomic<bool> playing{false};
    void start() { std::thread([this] { run(); }).detach(); }
private:
    void run() {
        if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
        IMMDeviceEnumerator* enumerator = nullptr;
        if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
                                    reinterpret_cast<void**>(&enumerator))) || !enumerator) return;
        static const PROPERTYKEY kFormFactor = { {0x1da5d803, 0xd492, 0x4edd, {0x8c, 0x23, 0xe0, 0xc0, 0xff, 0xee, 0x7f, 0x0e}}, 0 };
        static const PROPERTYKEY kFriendlyName = { {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}}, 14 };
        double lastSound = -100.0;
        while (true) {
            bool isHeadphones = false;
            float peak = 0.0f;
            IMMDevice* device = nullptr;
            if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device)) && device) {
                IPropertyStore* props = nullptr;
                if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, &props)) && props) {
                    PROPVARIANT v;
                    PropVariantInit(&v);
                    if (SUCCEEDED(props->GetValue(kFormFactor, &v)) && v.vt == VT_UI4) {
                        isHeadphones = v.ulVal == 3 /* Headphones */ || v.ulVal == 5 /* Headset */;
                    }
                    PropVariantClear(&v);
                    PropVariantInit(&v);
                    if (!isHeadphones && SUCCEEDED(props->GetValue(kFriendlyName, &v)) && v.vt == VT_LPWSTR && v.pwszVal) {
                        std::wstring name = v.pwszVal;
                        for (auto& ch : name) ch = (wchar_t)towlower(ch);
                        for (const wchar_t* word : { L"headphone", L"headset", L"airpods", L"buds", L"\u8033\u673A" /* 耳机 */ }) {
                            if (name.find(word) != std::wstring::npos) isHeadphones = true;
                        }
                    }
                    PropVariantClear(&v);
                    props->Release();
                }
                IAudioMeterInformation* meter = nullptr;
                if (SUCCEEDED(device->Activate(__uuidof(IAudioMeterInformation), CLSCTX_ALL, nullptr,
                                               reinterpret_cast<void**>(&meter))) && meter) {
                    meter->GetPeakValue(&peak);
                    meter->Release();
                }
                device->Release();
            }
            double now = nowSeconds();
            if (peak > 0.0005f) lastSound = now;
            headphones = isHeadphones ? 1 : 0;
            playing = now - lastSound < 3.0;   // quiet moments in a song don't count as "stopped"
            Sleep(700);
        }
    }
};
AudioOutputWatcher g_audioWatcher;

/// A small modal text prompt (Win32 has no built-in one): returns true and updates `text` on OK.
struct PromptData { const wchar_t* title; const wchar_t* prompt; std::wstring text; };

INT_PTR CALLBACK promptProc(HWND dlg, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto* data = reinterpret_cast<PromptData*>(GetWindowLongPtrW(dlg, DWLP_USER));
    switch (msg) {
        case WM_INITDIALOG:
            SetWindowLongPtrW(dlg, DWLP_USER, lParam);
            data = reinterpret_cast<PromptData*>(lParam);
            SetWindowTextW(dlg, data->title);
            SetDlgItemTextW(dlg, 102, data->prompt);
            SetDlgItemTextW(dlg, 101, data->text.c_str());
            SendDlgItemMessageW(dlg, 101, EM_SETLIMITTEXT, 16, 0);
            SetForegroundWindow(dlg);
            return TRUE;
        case WM_COMMAND:
            if (LOWORD(wParam) == IDOK && data) {
                wchar_t buf[64] = {};
                GetDlgItemTextW(dlg, 101, buf, 64);
                data->text = buf;
                EndDialog(dlg, IDOK);
                return TRUE;
            }
            if (LOWORD(wParam) == IDCANCEL) { EndDialog(dlg, IDCANCEL); return TRUE; }
            break;
    }
    return FALSE;
}

bool promptText(HWND owner, const wchar_t* title, const wchar_t* prompt, std::wstring& text) {
    std::vector<WORD> t;
    auto dword = [&](DWORD d) { t.push_back(LOWORD(d)); t.push_back(HIWORD(d)); };
    auto str = [&](const wchar_t* w) { while (*w) t.push_back((WORD)*w++); t.push_back(0); };
    auto align = [&] { if (t.size() % 2) t.push_back(0); };
    auto item = [&](DWORD style, short x, short y, short cx, short cy, WORD id, WORD cls, const wchar_t* label) {
        align();
        dword(style | WS_CHILD | WS_VISIBLE); dword(0);
        t.push_back(x); t.push_back(y); t.push_back(cx); t.push_back(cy); t.push_back(id);
        t.push_back(0xFFFF); t.push_back(cls); str(label); t.push_back(0);
    };
    dword(DS_MODALFRAME | DS_SETFONT | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU); dword(WS_EX_TOPMOST);
    t.push_back(4); t.push_back(0); t.push_back(0); t.push_back(220); t.push_back(78);
    t.push_back(0); t.push_back(0); str(L"");
    t.push_back(9); str(l10n::drawingFont());
    item(SS_LEFT, 8, 8, 204, 20, 102, 0x0082, L"");
    item(WS_BORDER | WS_TABSTOP | ES_AUTOHSCROLL, 8, 32, 204, 14, 101, 0x0081, L"");
    item(BS_DEFPUSHBUTTON | WS_TABSTOP, 100, 56, 54, 16, IDOK, 0x0080, Loc::save());       // 保存
    item(BS_PUSHBUTTON | WS_TABSTOP, 158, 56, 54, 16, IDCANCEL, 0x0080, Loc::cancel());      // 取消
    PromptData data{ title, prompt, text };
    if (DialogBoxIndirectParamW(GetModuleHandleW(nullptr), reinterpret_cast<LPCDLGTEMPLATEW>(t.data()), owner,
                                promptProc, reinterpret_cast<LPARAM>(&data)) != IDOK) return false;
    text = data.text;
    return true;
}

/// What a Cat Link friend can see, in the UI language.
const wchar_t* linkWhatIsShared() {
    return Loc::catLinkWhatIsShared();
}

/// What pausing and disconnecting do (shown in "What does my friend see?").
const wchar_t* linkPauseAndDisconnect() {
    return Loc::withPauseSharingMy();
}

std::wstring regReadString(const wchar_t* name) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Whisku", 0, KEY_READ, &k) != ERROR_SUCCESS) return L"";
    wchar_t buf[128] = {};
    DWORD size = sizeof(buf) - sizeof(wchar_t), type = 0;
    std::wstring out;
    if (RegQueryValueExW(k, name, nullptr, &type, (LPBYTE)buf, &size) == ERROR_SUCCESS && type == REG_SZ) out = buf;
    RegCloseKey(k);
    return out;
}

DWORD regReadDword(const wchar_t* name, DWORD def) {
    HKEY k = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Whisku", 0, KEY_READ, &k) != ERROR_SUCCESS) return def;
    DWORD val = def, size = sizeof(val);
    if (RegQueryValueExW(k, name, nullptr, nullptr, (LPBYTE)&val, &size) != ERROR_SUCCESS) val = def;
    RegCloseKey(k);
    return val;
}

void regWrite(const wchar_t* name, const std::wstring* str, DWORD dword) {
    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Whisku", 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS) return;
    if (str) RegSetValueExW(k, name, 0, REG_SZ, (const BYTE*)str->c_str(), (DWORD)((str->size() + 1) * sizeof(wchar_t)));
    else RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE*)&dword, sizeof(dword));
    RegCloseKey(k);
}

std::string coatName(CatCoatTheme t) {
    switch (t) {
        case CatCoatTheme::Siamese: return "siamese";
        case CatCoatTheme::Shorthair: return "shorthair";
        case CatCoatTheme::OrangeWhite: return "orangeWhite";
        default: return "classicBlack";
    }
}
std::string keyboardName(KeyboardTheme t) {
    switch (t) {
        case KeyboardTheme::MidnightHacker: return "midnightHacker";
        case KeyboardTheme::RetroCream: return "retroCream";
        default: return "classicMilk";
    }
}
std::string eyeName(EyeColorTheme t) {
    switch (t) {
        case EyeColorTheme::SiameseBlue: return "siameseBlue";
        case EyeColorTheme::WarmAmber: return "warmAmber";
        case EyeColorTheme::IceCyan: return "iceCyan";
        case EyeColorTheme::SoftAmber: return "softAmber";
        case EyeColorTheme::ReferenceHazel: return "referenceHazel";
        default: return "neonChartreuse";
    }
}

void applyFriendProfile(AppState& app) {
    auto& f = app.friendCat;
    const auto& d = f.driver;
    if (d.coat) {
        const std::string& c = *d.coat;
        f.settings.coatTheme = c == "siamese" ? CatCoatTheme::Siamese : c == "shorthair" ? CatCoatTheme::Shorthair
                             : c == "orangeWhite" ? CatCoatTheme::OrangeWhite : CatCoatTheme::ClassicBlack;
    }
    if (d.kb) {
        const std::string& k = *d.kb;
        f.settings.keyboardTheme = k == "midnightHacker" ? KeyboardTheme::MidnightHacker
                                 : k == "retroCream" ? KeyboardTheme::RetroCream : KeyboardTheme::ClassicMilk;
    }
    if (d.eye) {
        const std::string& e = *d.eye;
        f.settings.eyeTheme = e == "siameseBlue" ? EyeColorTheme::SiameseBlue : e == "warmAmber" ? EyeColorTheme::WarmAmber
                            : e == "iceCyan" ? EyeColorTheme::IceCyan : e == "softAmber" ? EyeColorTheme::SoftAmber
                            : e == "referenceHazel" ? EyeColorTheme::ReferenceHazel : EyeColorTheme::NeonChartreuse;
    }
}

void updateFriendLabel(AppState& app) {
    auto& f = app.friendCat;
    if (nowSeconds() < app.demoUntil) { f.label = Loc::demoPretendFriend(); f.labelDim = false; return; }
    std::string name = app.link.friendName();
    std::wstring who = name.empty() ? Loc::friendSCat() : Loc::sCat(catlink::widen(name));
    switch (app.link.status()) {
        case catlink::Status::Linked: f.label = Loc::friendLabelOnline(who); f.labelDim = false; break;
        case catlink::Status::FriendOffline: f.label = Loc::friendLabelOffline(who); f.labelDim = true; break;
        case catlink::Status::Connecting:
        case catlink::Status::Reconnecting: f.label = Loc::friendLabelReconnecting(who); f.labelDim = true; break;
        default: f.label = who; f.labelDim = true; break;
    }
}

void setTrayTip(AppState& app, const wchar_t* tip) {
    wcsncpy_s(app.nid.szTip, tip, _TRUNCATE);
    app.nid.uFlags = NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &app.nid);
    app.nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
}

/// The tray tooltip: whether Cat Link is on, and whether our sharing is paused.
const wchar_t* linkTrayTip(AppState& app) {
    catlink::Status st = app.link.status();
    if (st != catlink::Status::Linked && st != catlink::Status::FriendPaused) {
        return Loc::whiskuKeyboardCatClick();
    }
    return app.link.paused() ? Loc::whiskuCatLinkOn()
                             : Loc::whiskuCatLinkOn2();
}

void showFriendWindow(AppState& app, bool show) {
    auto& f = app.friendCat;
    if (!f.hwnd) return;
    bool want = show && app.showFriendCat;
    if (want == f.shown) return;
    f.shown = want;
    ShowWindow(f.hwnd, want && !app.hiddenForFullScreen ? SW_SHOWNOACTIVATE : SW_HIDE);
}

void ensureFriendCat(AppState& app) {
    auto& f = app.friendCat;
    if (!f.hwnd) {
        f.settings = app.settings;
        RECT mr = {};
        GetWindowRect(app.hwnd, &mr);
        int w = mr.right - mr.left, h = mr.bottom - mr.top;
        POINT left = { mr.left - w - 12, mr.top }, right = { mr.right + 12, mr.top };
        POINT p = placement::choose({ friendSavedSpot(), left }, w, h, placement::monitors(), right);
        int x = p.x, y = p.y;
        DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT
                      | (app.settings.alwaysOnTop ? WS_EX_TOPMOST : 0);
        f.hwnd = CreateWindowExW(exStyle, FRIEND_CLASS, L"Whisku Friend", WS_POPUP, x, y, w, h,
                                 nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    }
    showFriendWindow(app, true);
}

void onLinkStatusChanged(AppState& app, catlink::Status before, catlink::Status now) {
    using catlink::Status;
    auto& f = app.friendCat;
    if (now == Status::FriendOffline || now == Status::Off || now == Status::FriendPaused) f.driver.releaseAll();
    if (now == Status::Off || now == Status::FriendPaused) showFriendWindow(app, false);
    if (now == Status::Linked && before != Status::Linked) {
        std::string name = app.link.friendName();
        std::wstring body = Loc::catLinkFriendArrived(name.empty() ? std::wstring(Loc::yourFriend2()) : catlink::widen(name));
        showTrayBalloon(app, Loc::catLinkConnected(), body.c_str());
    }
    setTrayTip(app, linkTrayTip(app));
    updateFriendLabel(app);
}

catlink::Event linkProfile(const AppState& app) {
    catlink::Event e;
    e.k = "hello";
    e.coat = coatName(app.settings.coatTheme);
    e.kb = keyboardName(app.settings.keyboardTheme);
    e.eye = eyeName(app.settings.eyeTheme);
    if (!app.nickname.empty()) e.n = catlink::narrow(app.nickname);
    e.hp = g_audioWatcher.headphones.load() == 1;
    e.pl = g_audioWatcher.playing.load();
    return e;
}

void startLink(AppState& app, const catlink::Code& code) {
    app.savedLinkCode = code.display();
    regWrite(L"LinkCode", &app.savedLinkCode, 0);
    regWrite(L"LinkEnabled", nullptr, 1);
    app.link.start(code);
}

/// Every main-loop pass: networking, the friend's events, status changes.
void linkTick(AppState& app) {
    double now = nowSeconds();
    app.link.update(now, app.input);

    // Our sound output -> AirPods on our cat (and tell the friend)
    int hp = g_audioWatcher.headphones.load();
    if (hp >= 0 && hp != app.lastHeadphones) {
        app.physics.setHeadphonesConnected(hp == 1, app.lastHeadphones >= 0, app.settings);
        app.lastHeadphones = hp;
        app.link.profileChanged();
    }
    bool playing = g_audioWatcher.playing.load();
    if (playing != app.physics.headphonesPlaying) {
        app.physics.headphonesPlaying = playing;
        app.link.profileChanged();
    }

    std::vector<catlink::Session::Due> due = app.link.takeDue(now);
    while (!app.demoQueue.empty() && app.demoQueue.front().applyAt <= now) {
        due.push_back(app.demoQueue.front());
        app.demoQueue.pop_front();
    }
    if (!due.empty()) app.frames.wake(now);   // the friend did something: draw it at once
    for (auto& d : due) {
        const catlink::Event& e = d.e;
        if (e.k == "tail") {   // the friend is touching OUR cat's tail from their screen, d ms so far
            app.physics.registerRemoteTailTouch(e.d.value_or(0.0) / 1000.0);
            continue;
        }
        if (e.k == "pet") {   // the friend is petting OUR cat from their screen
            Pt cp = { (float)e.x.value_or(184.0), (float)e.y.value_or(100.0) };
            app.physics.registerPetStroke(cp, (float)e.d.value_or(6.0), e.h.value_or(true), app.settings);
            if (now - app.lastHeart > 1.1) { app.lastHeart = now; app.physics.spawnFloatingNote(L"\u2665"); }   // ♥
            continue;
        }
        ensureFriendCat(app);
        auto& f = app.friendCat;
        f.settings.showKeyBadges = app.settings.showKeyBadges;
        f.settings.showMouseBadges = app.settings.showMouseBadges;
        bool hadProfile = f.driver.hasProfile;
        int button = -1;
        bool down = false;
        PhysicalKey key = f.driver.apply(e, now, button, down);
        if (key != PhysicalKey::None) f.physics.triggerKeyDown(key, f.settings);
        if (button >= 0) f.physics.triggerMouseClick(button, down, f.settings);
        if (e.k == "w") f.physics.triggerScroll((float)e.d.value_or(0.0), f.settings);
        if (e.k == "hello") {
            applyFriendProfile(app);
            f.physics.setHeadphonesConnected(e.hp.value_or(false), hadProfile, f.settings);
            f.physics.headphonesPlaying = e.pl.value_or(false);
            updateFriendLabel(app);
        }
    }
    if (app.demoUntil > 0.0 && now >= app.demoUntil) {   // demo over
        app.demoUntil = 0.0;
        catlink::Status st = app.link.status();
        if (st == catlink::Status::Off || st == catlink::Status::FriendPaused) showFriendWindow(app, false);
        updateFriendLabel(app);
    }
    catlink::Status st = app.link.status();
    if (st != app.lastLinkStatus) {
        catlink::Status before = app.lastLinkStatus;
        app.lastLinkStatus = st;
        onLinkStatusChanged(app, before, st);
    }
}

std::wstring readClipboardText(HWND owner) {
    std::wstring s;
    if (!OpenClipboard(owner)) return s;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (auto* p = static_cast<const wchar_t*>(GlobalLock(h))) { s = p; GlobalUnlock(h); }
    }
    CloseClipboard();
    return s;
}

void writeClipboardText(HWND owner, const std::wstring& s) {
    if (!OpenClipboard(owner)) return;
    EmptyClipboard();
    size_t bytes = (s.size() + 1) * sizeof(wchar_t);
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        if (void* dst = GlobalLock(g)) { memcpy(dst, s.c_str(), bytes); GlobalUnlock(g); }
        if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
    }
    CloseClipboard();
}

/// A pretend friend for the menu demo: typing, fast mouse (hunting eyes), scrolling, a click, then
/// headphones with music. Entirely local: nothing is sent.
void startLinkDemo(AppState& app) {
    double t0 = nowSeconds();
    app.demoUntil = t0 + 24.0;
    app.demoQueue.clear();
    CatCoatTheme coats[] = { CatCoatTheme::ClassicBlack, CatCoatTheme::Siamese, CatCoatTheme::Shorthair, CatCoatTheme::OrangeWhite };
    std::vector<CatCoatTheme> others;
    for (auto c : coats) if (c != app.settings.coatTheme) others.push_back(c);
    std::minstd_rand rng((unsigned)GetTickCount64());
    CatCoatTheme coat = others[rng() % others.size()];
    auto hello = [&](bool hpOn) {
        catlink::Event e;
        e.k = "hello"; e.coat = coatName(coat); e.kb = "classicMilk";
        e.eye = eyeName(defaultEyeFor(coat));
        e.hp = hpOn; e.pl = hpOn;
        return e;
    };
    auto add = [&](double at, catlink::Event e) { app.demoQueue.push_back({ e, t0 + at }); };
    add(0, hello(false));
    double t = 0.5;
    int id = 1;
    while (t < 5.0) {
        catlink::Event kd; kd.k = "kd"; kd.id = id; kd.s = (rng() % 2) ? "l" : "r"; add(t, kd);
        catlink::Event ku; ku.k = "ku"; ku.id = id; add(t + 0.07, ku);
        ++id;
        t += 0.1 + (rng() % 120) / 1000.0;
        if (rng() % 9 == 0) t += 0.6;
    }
    for (int i = 0; i < 25; ++i) {
        double phase = i * 0.6;
        catlink::Event m; m.k = "m"; m.x = 0.5 + 0.3 * std::sin(phase); m.y = 0.5; m.vx = 1.6 * std::cos(phase); m.vy = 0.0;
        add(6.0 + i * 0.1, m);
    }
    catlink::Event stop; stop.k = "m"; stop.x = 0.6; stop.y = 0.5; stop.vx = 0.0; stop.vy = 0.0; add(8.6, stop);
    for (int i = 0; i < 15; ++i) { catlink::Event w; w.k = "w"; w.d = 5.0; add(9.0 + i * 0.1, w); }
    catlink::Event cd; cd.k = "c"; cd.b = 0; cd.d = 1.0; add(11.0, cd);
    catlink::Event cu; cu.k = "c"; cu.b = 0; cu.d = 0.0; add(11.12, cu);
    add(12.5, hello(true));
    add(21.0, hello(false));
    std::sort(app.demoQueue.begin(), app.demoQueue.end(), [](const auto& a, const auto& b) { return a.applyAt < b.applyAt; });
}

void handleLinkCommand(AppState& app, UINT cmd) {
    HWND owner = app.menuOwnerHwnd ? app.menuOwnerHwnd : app.hwnd;
    switch (cmd) {
        case CMD_LINK_CREATE: {
            catlink::Code code = catlink::Code::generate('G');
            startLink(app, code);
            writeClipboardText(owner, code.display());
            std::wstring msg = Loc::pairingCodeCopied(code.display()) + L"\n\n" + linkWhatIsShared();
            MessageBoxW(nullptr, msg.c_str(), Loc::whiskuCatLink(), MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
            break;
        }
        case CMD_LINK_JOIN: {
            auto code = catlink::Code::parse(readClipboardText(owner));
            if (!code) {
                MessageBoxW(nullptr, Loc::noPairingCodeFound(),
                            Loc::whiskuCatLink(), MB_OK | MB_ICONWARNING | MB_TOPMOST);
                break;
            }
            std::wstring msg = Loc::linkWithThisCode(code->display()) + L"\n\n" + linkWhatIsShared();
            if (MessageBoxW(nullptr, msg.c_str(), Loc::whiskuCatLink(), MB_OKCANCEL | MB_ICONQUESTION | MB_TOPMOST) == IDOK) {
                startLink(app, *code);
            }
            break;
        }
        case CMD_LINK_RECONNECT:
            if (auto code = catlink::Code::parse(app.savedLinkCode)) startLink(app, *code);
            break;
        case CMD_LINK_COPY:
            if (auto code = app.link.code()) writeClipboardText(owner, code->display());
            break;
        case CMD_LINK_DISCONNECT:
            regWrite(L"LinkEnabled", nullptr, 0);
            app.link.stop();
            break;
        case CMD_LINK_SHOW_FRIEND:
            app.showFriendCat = !app.showFriendCat;
            regWrite(L"LinkShowFriend", nullptr, app.showFriendCat ? 1 : 0);
            showFriendWindow(app, app.showFriendCat && (app.link.status() != catlink::Status::Off || nowSeconds() < app.demoUntil));
            break;
        case CMD_LINK_NICKNAME: {
            std::wstring name = app.nickname;
            if (promptText(owner, Loc::yourNickname(), Loc::shownAboveYourCat(), name)) {
                while (!name.empty() && iswspace(name.back())) name.pop_back();
                while (!name.empty() && iswspace(name.front())) name.erase(name.begin());
                if (name.size() > 16) name.resize(16);
                app.nickname = name;
                regWrite(L"LinkNickname", &app.nickname, 0);
                app.link.profileChanged();
            }
            break;
        }
        case CMD_LINK_DEMO:
            startLinkDemo(app);
            break;
        case CMD_LINK_PAUSE:
            app.link.setPaused(!app.link.paused());
            regWrite(L"LinkPaused", nullptr, app.link.paused() ? 1 : 0);
            setTrayTip(app, linkTrayTip(app));
            break;
        case CMD_LINK_EXPLAIN: {
            std::wstring msg = std::wstring(linkWhatIsShared()) + linkPauseAndDisconnect();
            MessageBoxW(nullptr, msg.c_str(), Loc::whatDoesCatLink(), MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
            break;
        }
        default:
            break;
    }
}

/// A Claude Code bubble appeared: cheer for "done", play the sound if our cat is on screen.
void onClaudeAlert(AppState& app, const claude::Alert* alert) {
    if (!alert) return;
    if (alert->kind == claude::Kind::Done) app.physics.cheer();
    app.frames.wake(nowSeconds());
    if (app.claude.sound && app.isVisible) MessageBeep(alert->kind == claude::Kind::Done ? MB_OK : MB_ICONASTERISK);
}

// MARK: - Looks (the looks folder; Sources/LookLibrary.swift on the Mac)

look::Result readLookFile(const std::wstring& path);
std::optional<std::string> readSmallFile(const std::wstring& path, uint64_t maxBytes, uint64_t& size);

/// The six eye colors as a look file writes them (EyeColorTheme.lookColor on the Mac; CatRenderer::eyePrimary draws
/// them). A look whose eyes are exactly one of these is drawn with that eye color's glow (and the pale gold-green's
/// ring); any other color is drawn as it is.
inline look::Color eyeLookColor(EyeColorTheme t) {
    switch (t) {
        case EyeColorTheme::SiameseBlue: return { 0x5E, 0xC7, 0xFA, 255 };
        case EyeColorTheme::WarmAmber: return { 0xFA, 0xC2, 0x38, 255 };
        case EyeColorTheme::IceCyan: return { 0x73, 0xEB, 0xF5, 255 };
        case EyeColorTheme::SoftAmber: return { 0xD9, 0xAD, 0x55, 255 };
        case EyeColorTheme::ReferenceHazel: return { 0xDA, 0xB2, 0x57, 255 };
        default: return { 0xC9, 0xF2, 0x40, 255 };
    }
}
/// The closest of the six: what a friend sees over Cat Link, which sends one of them.
inline EyeColorTheme nearestEye(look::Color c) {
    EyeColorTheme best = EyeColorTheme::NeonChartreuse;
    int bestDistance = INT_MAX;
    for (int t = 0; t < 6; ++t) {
        look::Color e = eyeLookColor((EyeColorTheme)t);
        int r = e.r - c.r, g = e.g - c.g, b = e.b - c.b, d = r * r + g * g + b * b;
        if (d < bestDistance) { bestDistance = d; best = (EyeColorTheme)t; }
    }
    return best;
}

/// The looks the user has added: .whiskulook (or .json) files in %APPDATA%\Whisku\Looks. Import… copies a file there
/// after checking it; an AI agent may save one there directly. Read when Whisku starts and whenever Settings opens,
/// never watched or polled.
namespace looks {

struct Entry {
    std::wstring file;   // its name in the folder
    std::string name;    // the look's own name (UTF-8), as shown
};

constexpr size_t MaxListed = 200;   // a folder with thousands of files can't slow Settings down

inline std::vector<Entry>& entries() { static std::vector<Entry> e; return e; }
inline std::map<std::wstring, look::Look>& loaded() { static std::map<std::wstring, look::Look> m; return m; }

/// The size and time each file (by its full path) had when it was last checked, and whether it was a valid look (then
/// it's in loaded()). reload reads a file again only when they change, so opening Settings or saving doesn't check
/// every look on the UI thread. (A change made outside Whisku that keeps both the exact size and the write time isn't
/// seen until Whisku starts again.)
struct Checked { uint64_t size; FILETIME written; bool valid; };
inline std::map<std::wstring, Checked>& checked() { static std::map<std::wstring, Checked> m; return m; }

/// Self-tests only: a scratch folder instead of the real one.
inline std::wstring& testFolder() { static std::wstring f; return f; }

inline std::wstring folder() {
    if (!testFolder().empty()) return testFolder();
    wchar_t buf[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    return std::wstring(buf) + L"\\Whisku\\Looks";
}

inline bool isLookFile(const std::wstring& name) {
    auto ends = [&](const wchar_t* ext) {
        size_t n = wcslen(ext);
        return name.size() > n && _wcsicmp(name.c_str() + name.size() - n, ext) == 0;
    };
    return (ends(L".whiskulook") || ends(L".json")) && name[0] != L'.';
}

inline std::wstring& testSelected() { static std::wstring f; return f; }
inline bool& testBuiltinsMade() { static bool b = false; return b; }

/// The file of the look the cat wears ("" only if there's none to wear: the folder can't be written).
inline std::wstring selected() { return testFolder().empty() ? regReadString(L"Look") : testSelected(); }
inline void setSelected(const std::wstring& file) {
    if (testFolder().empty()) regWrite(L"Look", &file, 0); else testSelected() = file;
}

/// Whether the four built-in cats have been saved as looks (makeBuiltinLooks).
inline bool builtinsMade() { return testFolder().empty() ? regReadDword(L"BuiltinLooksMade", 0) != 0 : testBuiltinsMade(); }
inline void setBuiltinsMade() { if (testFolder().empty()) regWrite(L"BuiltinLooksMade", nullptr, 1); else testBuiltinsMade() = true; }

inline const look::Look* find(const std::wstring& file) {
    auto it = loaded().find(file);
    return it == loaded().end() ? nullptr : &it->second;
}

/// Reads the folder again. Files that aren't looks, or have errors, are left out. `keep` (the worn look, or one just
/// imported) is listed even past MaxListed.
inline void reload(const std::wstring& keep = selected()) {
    entries().clear();
    const std::wstring dir = folder();
    if (dir.empty()) { loaded().clear(); checked().clear(); return; }
    std::map<std::wstring, std::pair<uint64_t, FILETIME>> files;   // sorted by name
    WIN32_FIND_DATAW fd{};
    HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && isLookFile(fd.cFileName))
                files[fd.cFileName] = { ((uint64_t)fd.nFileSizeHigh << 32) | fd.nFileSizeLow, fd.ftLastWriteTime };
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    std::map<std::wstring, Checked> stillThere;
    std::map<std::wstring, look::Look> kept;
    auto add = [&](const std::wstring& name) {
        const std::wstring path = dir + L"\\" + name;
        const auto& [size, written] = files[name];
        auto was = checked().find(path);
        auto old = loaded().find(name);
        const bool same = was != checked().end() && was->second.size == size && CompareFileTime(&was->second.written, &written) == 0
                          && (!was->second.valid || old != loaded().end());
        if (same) {
            if (was->second.valid) kept.emplace(name, std::move(old->second));
        } else if (look::Result r = readLookFile(path); r.look) {
            kept.emplace(name, std::move(*r.look));
        }
        stillThere[path] = { size, written, kept.count(name) > 0 };
        if (auto it = kept.find(name); it != kept.end()) entries().push_back({ name, it->second.name });
    };
    size_t read = 0;
    for (const auto& [name, stamp] : files) {
        // At most MaxListed looks, and at most twice that many files read (broken ones count too).
        if (entries().size() >= MaxListed || read >= MaxListed * 2) break;
        ++read;
        add(name);
    }
    if (!keep.empty() && files.count(keep) && !stillThere.count(dir + L"\\" + keep)) add(keep);
    loaded() = std::move(kept);   // files that are gone, or no longer read, are forgotten
    checked() = std::move(stillThere);
    std::sort(entries().begin(), entries().end(), [](const Entry& a, const Entry& b) {
        std::wstring x = utf8ToWide(a.name), y = utf8ToWide(b.name);
        return CompareStringEx(LOCALE_NAME_USER_DEFAULT, NORM_IGNORECASE | SORT_DIGITSASNUMBERS,
                               x.c_str(), (int)x.size(), y.c_str(), (int)y.size(), nullptr, nullptr, 0) == CSTR_LESS_THAN;
    });
}

/// Checks a file and copies it into the folder (under a new name if a different file has the name). Returns the
/// new file's name, or "" with the problems that stop it.
inline std::wstring importFile(const std::wstring& path, std::vector<look::Problem>& problems) {
    uint64_t size = 0;
    auto bytes = readSmallFile(path, look::MaxFileBytes, size);   // read once: the bytes copied are the ones checked
    if (!bytes) {
        problems.push_back(size > look::MaxFileBytes ? look::tooBig(size) : look::cantRead().problems[0]);
        return L"";
    }
    look::Result r = look::check(*bytes);
    if (!r.look) {
        for (const auto& p : r.problems) if (p.level == look::Problem::Error) problems.push_back(p);
        return L"";
    }
    const std::wstring dir = folder();
    auto cantCopy = [&] {
        problems.push_back({ look::Problem::Error, "file", "", "can't copy the file into the looks folder" });
        return std::wstring();
    };
    if (dir.empty()) return cantCopy();
    CreateDirectoryW(dir.substr(0, dir.size() - 6).c_str(), nullptr);   // ...\Whisku
    CreateDirectoryW(dir.c_str(), nullptr);
    // The file's own name without its extension, made safe, then " 2", " 3"... if a different file has it.
    std::wstring stem = path.substr(path.find_last_of(L"\\/") == std::wstring::npos ? 0 : path.find_last_of(L"\\/") + 1);
    if (size_t dot = stem.find_last_of(L'.'); dot != std::wstring::npos) stem = stem.substr(0, dot);
    std::wstring clean;
    for (wchar_t c : stem) if (c >= 32 && !wcschr(L"/\\:*?\"<>|", c)) clean += c;
    while (!clean.empty() && clean.back() == L' ') clean.pop_back();
    while (!clean.empty() && clean.front() == L' ') clean.erase(0, 1);
    if (clean.size() > 60) clean.resize(60);
    if (clean.empty() || clean[0] == L'.') clean = L"Look";
    std::wstring name = clean + L".whiskulook";
    for (int n = 2; ; ++n) {
        uint64_t existingSize = 0;
        auto existing = readSmallFile(dir + L"\\" + name, look::MaxFileBytes, existingSize);
        if (GetFileAttributesW((dir + L"\\" + name).c_str()) == INVALID_FILE_ATTRIBUTES) break;   // free
        if (existing && *existing == *bytes) { reload(name); return name; }                        // already there
        name = clean + L" " + std::to_wstring(n) + L".whiskulook";
    }
    HANDLE f = CreateFileW((dir + L"\\" + name).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return cantCopy();
    DWORD written = 0;
    BOOL ok = WriteFile(f, bytes->data(), (DWORD)bytes->size(), &written, nullptr);
    CloseHandle(f);
    if (!ok || written != bytes->size()) return cantCopy();
    reload(name);
    return name;
}

/// Writes a file in the looks folder through a temporary file, so a failed write never leaves half a look.
inline bool writeFile(const std::wstring& name, const std::string& bytes) {
    const std::wstring dir = folder();
    if (dir.empty()) return false;
    CreateDirectoryW(dir.substr(0, dir.size() - 6).c_str(), nullptr);   // ...\Whisku
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::wstring target = dir + L"\\" + name, temp = target + L".tmp";
    HANDLE f = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, bytes.data(), (DWORD)bytes.size(), &written, nullptr);
    CloseHandle(f);
    checked().erase(target);   // read again at the next reload, even if its size and time look the same
    if (!ok || written != bytes.size() || !MoveFileExW(temp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(temp.c_str());
        return false;
    }
    return true;
}

inline look::Value jsonString(const std::string& s) { look::Value v; v.type = look::Value::String; v.str = s; return v; }

inline bool sameColor(const std::optional<look::Color>& a, const std::optional<look::Color>& b) {
    if (!a || !b) return !a && !b;
    return a->r == b->r && a->g == b->g && a->b == b->b && a->a == b->a;
}

inline std::optional<look::Color> ownColor(const look::Look& l, look::ColorKey key) {
    auto it = l.colors.find(key);
    return it == l.colors.end() ? std::nullopt : std::optional<look::Color>(it->second);
}

/// Settings > Cat's color row (Save): `changes` (none: taken out) in a look's file, everything else in it kept (a changed
/// color keeps its place). The new file must still be a valid look.
inline bool setColors(const std::vector<std::pair<look::ColorKey, std::optional<look::Color>>>& changes, const std::wstring& file) {
    uint64_t size = 0;
    auto bytes = readSmallFile(folder() + L"\\" + file, look::MaxFileBytes, size);
    look::Value root;
    look::Failure failure;
    if (!bytes || !look::Reader(*bytes).parse(root, failure)) return false;
    look::Value colors;
    colors.type = look::Value::Object;
    size_t at = root.keys.size();
    for (size_t i = 0; i < root.keys.size(); ++i) if (root.keys[i] == "colors") { at = i; break; }
    if (at < root.keys.size() && root.items[at].type == look::Value::Object) colors = root.items[at];
    for (const auto& [key, color] : changes) {
        const std::string name = look::colorKeyName(key);
        size_t found = colors.keys.size();
        for (size_t i = 0; i < colors.keys.size(); ++i) if (colors.keys[i] == name) { found = i; break; }
        if (color && found < colors.keys.size()) {
            colors.items[found] = jsonString(look::colorHex(*color));   // a changed color keeps its place
        } else {
            if (found < colors.keys.size()) { colors.keys.erase(colors.keys.begin() + found); colors.items.erase(colors.items.begin() + found); }
            if (color) { colors.keys.push_back(name); colors.items.push_back(jsonString(look::colorHex(*color))); }
        }
    }
    if (at < root.keys.size()) {
        if (colors.keys.empty()) { root.keys.erase(root.keys.begin() + at); root.items.erase(root.items.begin() + at); }
        else root.items[at] = colors;
    } else if (!colors.keys.empty()) {
        size_t after = root.keys.size();
        for (size_t i = 0; i < root.keys.size(); ++i) if (root.keys[i] == "base") { after = i + 1; break; }
        root.keys.insert(root.keys.begin() + after, "colors");
        root.items.insert(root.items.begin() + after, colors);
    }
    const std::string out = look::jsonWrite(root);
    if (!look::check(out).look || !writeFile(file, out)) return false;
    reload();
    return true;
}

inline bool setColor(look::ColorKey key, const std::optional<look::Color>& color, const std::wstring& file) {
    return setColors({ { key, color } }, file);
}

inline std::wstring saveNew(const std::string& name, const std::string& text);

/// A new look of just `base` and `colors` (a built-in cat's: makeBuiltinLooks), saved in the folder under `name`
/// (UTF-8; " 2", " 3"... if the file name is taken). Its file, or "" if it couldn't be written.
inline std::wstring createOwn(look::Base base, const std::string& name, const std::vector<std::pair<look::ColorKey, look::Color>>& colors) {
    look::Value root, number;
    root.type = look::Value::Object;
    number.type = look::Value::Number;
    number.number = 1;
    root.keys = { "whiskuLook", "name", "base" };
    root.items = { number, jsonString(name), jsonString(look::baseName(base)) };
    if (!colors.empty()) {
        look::Value c;
        c.type = look::Value::Object;
        for (const auto& [key, color] : colors) { c.keys.push_back(look::colorKeyName(key)); c.items.push_back(jsonString(look::colorHex(color))); }
        root.keys.push_back("colors");
        root.items.push_back(c);
    }
    const std::string out = look::jsonWrite(root);
    if (!look::check(out).look) return L"";
    return saveNew(name, out);
}

/// Saves `text` (a checked look) as a new file named after `name` (UTF-8; " 2", " 3"... if the file name is taken). Its
/// file, or "" if it couldn't be written.
inline std::wstring saveNew(const std::string& name, const std::string& text) {
    std::wstring stem;
    for (wchar_t c : utf8ToWide(name)) if (c >= 32 && !wcschr(L"/\\:*?\"<>|", c)) stem += c;
    while (!stem.empty() && stem.back() == L' ') stem.pop_back();
    while (!stem.empty() && stem.front() == L' ') stem.erase(0, 1);
    if (stem.empty() || stem[0] == L'.') stem = L"Look";
    const std::wstring dir = folder();
    std::wstring file = stem + L".whiskulook";
    for (int n = 2; GetFileAttributesW((dir + L"\\" + file).c_str()) != INVALID_FILE_ATTRIBUTES; ++n)
        file = stem + L" " + std::to_wstring(n) + L".whiskulook";
    if (!writeFile(file, text)) return L"";
    reload();
    return file;
}

inline look::Base baseOf(CatCoatTheme coat) {
    return coat == CatCoatTheme::Siamese ? look::Base::Siamese : coat == CatCoatTheme::Shorthair ? look::Base::Shorthair
         : coat == CatCoatTheme::OrangeWhite ? look::Base::OrangeWhite : look::Base::Black;
}

/// The name of a built-in cat's look (UTF-8): the coat's name without "(...)".
inline std::string builtinName(CatCoatTheme coat) {
    std::wstring cat = coat == CatCoatTheme::Siamese ? Loc::sealPointSiamese() : coat == CatCoatTheme::Shorthair ? Loc::americanShorthairSilverTabby()
                     : coat == CatCoatTheme::OrangeWhite ? Loc::orangeWhite() : Loc::classicBlackCatOriginal();
    if (size_t open = cat.find_last_of(L"(\xFF08"); open != std::wstring::npos && !cat.empty() && (cat.back() == L')' || cat.back() == L'\xFF09')) {
        cat.resize(open);
        while (!cat.empty() && iswspace(cat.back())) cat.pop_back();
    }
    std::vector<uint32_t> points = look::codePoints(catlink::narrow(cat));
    if (points.size() > look::MaxNameLength) points.resize(look::MaxNameLength);
    std::string name;
    for (uint32_t c : points) look::appendUtf8(name, c);
    return name;
}

// The file of each built-in cat's look, by base ("black", "siamese", ...), so Whisku knows which looks have a default
// to go back to (Settings > Cat's Return to default). In HKCU\Software\Whisku\BuiltinLooks.
constexpr const wchar_t* BuiltinLooksKey = L"Software\\Whisku\\BuiltinLooks";
inline std::map<std::wstring, std::wstring>& testBuiltinFiles() { static std::map<std::wstring, std::wstring> m; return m; }

/// The built-in file kept under `key`: a cat's base ("black", ...), or "look:<name>" for an extra look.
inline std::wstring builtinFileFor(const std::wstring& key) {
    if (!testFolder().empty()) { auto it = testBuiltinFiles().find(key); return it == testBuiltinFiles().end() ? L"" : it->second; }
    wchar_t buf[MAX_PATH] = {};
    DWORD size = sizeof(buf);
    if (RegGetValueW(HKEY_CURRENT_USER, BuiltinLooksKey, key.c_str(), RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS) return L"";
    return buf;
}

/// `file` "" forgets it.
inline void setBuiltinFileFor(const std::wstring& key, const std::wstring& file) {
    if (!testFolder().empty()) {
        if (file.empty()) testBuiltinFiles().erase(key); else testBuiltinFiles()[key] = file;
        return;
    }
    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, BuiltinLooksKey, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr) != ERROR_SUCCESS) return;
    if (file.empty()) RegDeleteValueW(k, key.c_str());
    else RegSetValueExW(k, key.c_str(), 0, REG_SZ, (const BYTE*)file.c_str(), (DWORD)((file.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
}

inline std::wstring builtinFile(CatCoatTheme coat) { return builtinFileFor(utf8ToWide(look::baseName(baseOf(coat)))); }
inline void setBuiltinFile(CatCoatTheme coat, const std::wstring& file) { setBuiltinFileFor(utf8ToWide(look::baseName(baseOf(coat))), file); }

inline bool isOnlyBase(const look::Look& l, CatCoatTheme coat) {
    for (const auto& [key, color] : l.colors) if (key != look::ColorKey::Eyes) return false;
    return l.base == baseOf(coat) && l.parts.empty();
}

/// Every cat is a look file: the four built-in cats are saved in the folder as looks of their own (only their base cat
/// and eye color: the pattern still comes from Whisku), named in Whisku's language. applySelectedLook does it at the
/// first start, and again whenever the folder has no looks. `eye`: each cat's eye color. A cat whose file, or another
/// look of only its base (and an eye color), is already there is skipped (the registry may have been reset while the
/// folder stayed). Whisku remembers each cat's file (builtinFile).
inline void makeBuiltinLooks(const std::function<EyeColorTheme(CatCoatTheme)>& eye) {
    bool all = true;
    for (int c = 0; c < 4; ++c) {
        const CatCoatTheme coat = (CatCoatTheme)c;
        const std::string name = builtinName(coat);
        std::wstring there = find(utf8ToWide(name) + L".whiskulook") ? utf8ToWide(name) + L".whiskulook" : L"";
        for (const auto& e : entries()) if (there.empty()) if (const look::Look* l = find(e.file); l && isOnlyBase(*l, coat)) there = e.file;
        if (!there.empty()) {
            if (builtinFile(coat).empty()) setBuiltinFile(coat, there);
            continue;
        }
        const std::wstring made = createOwn(baseOf(coat), name, { { look::ColorKey::Eyes, eyeLookColor(eye(coat)) } });
        if (made.empty()) all = false; else setBuiltinFile(coat, made);
    }
    if (all) setBuiltinsMade();
}

/// The built-in cats saved before Whisku kept their files (a test build) are found by name.
inline void findBuiltinLooks() {
    for (int c = 0; c < 4; ++c) {
        const CatCoatTheme coat = (CatCoatTheme)c;
        const std::wstring known = builtinFile(coat);
        if (!known.empty() && find(known)) continue;
        const std::wstring file = utf8ToWide(builtinName(coat)) + L".whiskulook";
        if (const look::Look* l = find(file); l && l->base == baseOf(coat)) setBuiltinFile(coat, file);
    }
}

/// The built-in cat whose look is in `file`, if it's one of the four.
inline std::optional<CatCoatTheme> builtinCoat(const std::wstring& file) {
    for (int c = 0; c < 4; ++c) {
        const CatCoatTheme coat = (CatCoatTheme)c;
        const look::Look* l = find(file);
        if (!file.empty() && builtinFile(coat) == file && l && l->base == baseOf(coat)) return coat;
    }
    return std::nullopt;
}

// ---- Looks that come with Whisku besides the four cats (shared/default-looks/: TenMillion, Huahua) ----

struct ExtraLook { std::wstring key; std::string name; std::string text; look::Look look; };

/// Each extra look: its key among the built-in files ("look:<name>"), its name, its file's text and the look itself.
inline const std::vector<ExtraLook>& extras() {
    static const std::vector<ExtraLook> list = [] {
        std::vector<ExtraLook> out;
        for (const auto& e : builtin_looks::extras)
            if (look::Result r = look::check(e.text); r.look) out.push_back({ L"look:" + utf8ToWide(e.name), e.name, e.text, *r.look });
        return out;
    }();
    return list;
}

inline bool sameColors(const look::Look& a, const look::Look& b) {
    if (a.colors.size() != b.colors.size()) return false;
    for (const auto& [key, color] : a.colors) if (!sameColor(color, ownColor(b, key))) return false;
    return true;
}

/// An extra look's name in Whisku's language (花花 and 一千万 in Chinese), UTF-8.
inline std::string localName(const std::string& name) {
    if (name == "Huahua") return catlink::narrow(Loc::lookHuahua());
    if (name == "TenMillion") return catlink::narrow(Loc::lookTenMillion());
    return name;
}

/// An extra look's file with `name` as its name (the file as it came when that's its `own` name).
inline std::string named(const std::string& text, const std::string& name, const std::string& own) {
    look::Value root;
    look::Failure failure;
    if (name == own || !look::Reader(text).parse(root, failure)) return text;
    for (size_t i = 0; i < root.keys.size(); ++i) if (root.keys[i] == "name") root.items[i] = jsonString(name);
    return look::jsonWrite(root);
}

/// Saves the extra looks into the folder, each once and named in Whisku's language, like the four cats (Whisku remembers
/// it among the built-in files, so one deleted in Explorer doesn't come back), or all again (`again`: the folder had no
/// looks). A look already there with the same base and paint, under its own name or its name in Whisku's language, is
/// used as it is, with its own colors (an imported copy, maybe recolored: Return to default gives it these).
inline void makeExtraLooks(bool again) {
    for (const auto& x : extras()) {
        if (!again && !builtinFileFor(x.key).empty()) continue;
        const std::string name = localName(x.name);
        std::wstring there;
        for (const auto& e : entries())
            if (const look::Look* l = find(e.file); there.empty() && l && (l->name == x.name || l->name == name) && look::sameShapes(*l, x.look)) there = e.file;
        if (there.empty()) there = saveNew(name, named(x.text, name, x.name));
        if (!there.empty()) setBuiltinFileFor(x.key, there);
    }
}

/// The extra look in `file`, if it's one: the file Whisku saved it as, still with its base and paint (another look
/// imported under that file name later isn't it; recolored, it still is).
inline const ExtraLook* builtinExtra(const std::wstring& file) {
    const look::Look* l = file.empty() ? nullptr : find(file);
    if (!l) return nullptr;
    for (const auto& x : extras()) if (builtinFileFor(x.key) == file && look::sameShapes(*l, x.look)) return &x;
    return nullptr;
}

/// Whether `file` is one of the looks that come with Whisku (the four cats and the extras): Settings has no Delete for
/// them.
inline bool isBuiltin(const std::wstring& file) { return builtinCoat(file).has_value() || builtinExtra(file) != nullptr; }

/// Whether `file` is a built-in look that isn't as it came (a cat: its base cat and own eye color, nothing else; an extra
/// look: its own base, paint and colors): in its file, or as `shown` (with the colors picked but not saved yet).
inline bool canReturnToDefault(const std::wstring& file, const look::Look* shown = nullptr) {
    const look::Look* l = find(file);
    if (!l) return false;
    std::function<bool(const look::Look&)> changed;
    if (auto coat = builtinCoat(file)) {
        changed = [coat](const look::Look& x) {
            return !x.parts.empty() || x.colors.size() != 1 || !sameColor(ownColor(x, look::ColorKey::Eyes), eyeLookColor(defaultEyeFor(*coat)));
        };
    } else if (const ExtraLook* x = builtinExtra(file)) {
        changed = [x](const look::Look& y) { return !look::sameShapes(y, x->look) || !sameColors(y, x->look); };
    } else {
        return false;
    }
    return changed(*l) || (shown && changed(*shown));
}

/// Writes a built-in look's default back into its file (keeping the look's name; an extra look gets its paint and colors
/// as they came). False if it couldn't be written.
inline bool returnToDefault(const std::wstring& file) {
    if (const ExtraLook* x = builtinExtra(file)) {   // an extra look: its paint and colors as they came, its name kept
        if (!writeFile(file, named(x->text, find(file)->name, x->name))) return false;
        reload();
        return true;
    }
    auto coat = builtinCoat(file);
    const look::Look* l = find(file);
    if (!coat || !l) return false;
    look::Value root, number, colors;
    root.type = look::Value::Object;
    number.type = look::Value::Number;
    number.number = 1;
    colors.type = look::Value::Object;
    colors.keys = { look::colorKeyName(look::ColorKey::Eyes) };
    colors.items = { jsonString(look::colorHex(eyeLookColor(defaultEyeFor(*coat)))) };
    root.keys = { "whiskuLook", "name", "base", "colors" };
    root.items = { number, jsonString(l->name), jsonString(look::baseName(baseOf(*coat))), colors };
    const std::string out = look::jsonWrite(root);
    if (!look::check(out).look || !writeFile(file, out)) return false;
    reload();
    return true;
}

/// The look to wear when none is chosen, or the worn one is gone: Huahua for someone new to Whisku (`firstStart`); else a
/// plain look on `coat`'s base (its built-in look, unless that was deleted), else any look on that base, else the first in
/// the list. "" if there's none.
inline std::wstring preferred(CatCoatTheme coat, bool firstStart = false) {
    if (const std::wstring huahua = builtinFileFor(L"look:Huahua"); firstStart && find(huahua)) return huahua;
    const Entry* onBase = nullptr;
    for (const auto& e : entries()) {
        const look::Look* l = find(e.file);
        if (!l || l->base != baseOf(coat)) continue;
        if (l->parts.empty()) return e.file;
        if (!onBase) onBase = &e;
    }
    if (onBase) return onBase->file;
    return entries().empty() ? L"" : entries()[0].file;
}

/// Moves a look's file to the Recycle Bin.
inline void remove(const std::wstring& file) {
    std::wstring from = folder() + L"\\" + file;
    from.push_back(L'\0');   // SHFileOperation wants a double-null-terminated list
    SHFILEOPSTRUCTW op{};
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
    SHFileOperationW(&op);
    if (selected() == file) setSelected(L"");
    for (int c = 0; c < 4; ++c) if (builtinFile((CatCoatTheme)c) == file) setBuiltinFile((CatCoatTheme)c, L"");
    reload();
}

}  // namespace looks

/// Gets a look ready off the UI thread: cut into pieces and made into pictures (GDI+ lays those on). A huge look
/// takes a while; the cat keeps what it wears until the new one is ready, and a newer request replaces an older one
/// (its work stops part way and its result is dropped). The Mac's LookLoader.
namespace lookLoader {

/// What a request posts back to the window with WM_LOOK_READY (paint null: it couldn't be made).
struct Ready {
    int request;
    std::unique_ptr<look::Paint> paint;
};

inline std::atomic<int> latest{0};
inline std::atomic<int> running{0};   // threads still at work

/// Drops whatever is being got ready (its result won't be worn).
inline void cancel() { ++latest; }

inline bool isLatest(int request) { return request == latest.load(); }

/// At quit, after cancel(): waits (up to `ms`) for the threads to stop, so none is still reading the built-in looks
/// while the app shuts down. A cancelled one stops at its next shape or batch.
inline void waitIdle(int ms) {
    for (int waited = 0; running.load() > 0 && waited < ms; waited += 5) Sleep(5);
}

/// Makes `l` ready on a thread of its own, then posts it to `hwnd`. No GDI+ object is made there: the Paint makes its
/// brushes and paths when it's first drawn, on the UI thread. False if no thread could be started.
inline bool prepare(HWND hwnd, const look::Look& l) {
    const int request = ++latest;
    ++running;
    try {
        std::thread([hwnd, l, request] {
            struct Done { ~Done() { --running; } } done;
            std::unique_ptr<look::Paint> paint;
            try {
                if (!isLatest(request)) return;   // already replaced: don't even start
                paint = std::make_unique<look::Paint>(l);
                if (look::cpu::enabled() && !paint->prepareCpuPictures([request] { return !isLatest(request); })) return;
            } catch (...) {   // out of memory, say: the cat keeps what it wears
                paint.reset();
            }
            if (!isLatest(request)) return;
            auto* ready = new Ready{ request, std::move(paint) };
            if (!PostMessageW(hwnd, WM_LOOK_READY, 0, reinterpret_cast<LPARAM>(ready))) delete ready;
        }).detach();
    } catch (...) {   // out of threads, say
        --running;
        return false;
    }
    return true;
}

}  // namespace lookLoader

/// The coat setting becomes the look's base cat, and the eye color setting the closest of the six to its eye color
/// (what Cat Link sends). Saved and sent to Cat Link if either changed (at launch Cat Link isn't set up yet: it sends
/// them when it starts).
void wearSettings(AppState& app, const look::Look& l) {
    const CatCoatTheme coat = look::Paint::baseCoatOf(l.base);   // the Shorthair, not the black cat its look is drawn on
    EyeColorTheme eye = defaultEyeFor(coat);
    const auto colors = look::Paint::colorsOf(l);
    if (auto e = colors.find(look::ColorKey::Eyes); e != colors.end()) eye = nearestEye({ e->second.r, e->second.g, e->second.b, 255 });
    if (app.settings.coatTheme == coat && app.settings.eyeTheme == eye) return;
    app.settings.coatTheme = coat;
    app.settings.eyeTheme = eye;
    app.settings.saveToRegistry();
    app.link.profileChanged();
}

/// Wears a look (as its file is, without colors picked but not saved): its settings at once (wearSettings), and its
/// paint at once if only colors change, else when the look loader has it ready.
void wear(AppState& app, const look::Look& l) {
    wearSettings(app, l);
    // The same shapes as on the cat: only colors change, so the pieces and pictures are shared (recolored).
    if (app.lookPaint && look::sameShapes(app.lookPaint->look(), l)) {
        lookLoader::cancel();   // a look still being got ready mustn't land on top of this
        app.wearing.reset();
        app.lookPaint = app.lookPaint->recolored(l);
        return;
    }
    // Already being got ready: these colors go on when it's ready.
    if (app.wearing && look::sameShapes(*app.wearing, l)) { app.wearing = l; return; }
    app.wearing = l;
    // No window to post to yet (at launch, in self-tests), or no thread to be had: made here, its pictures when first drawn.
    if (!app.hwnd || !lookLoader::prepare(app.hwnd, l)) {
        lookLoader::cancel();
        app.wearing.reset();
        app.lookPaint = std::make_unique<look::Paint>(l);
    }
}

/// The look with the colors picked but not saved yet on it.
look::Look drafted(const AppState& app, const look::Look& l) {
    look::Look out = l;
    for (const auto& [key, color] : app.draft) {
        if (color) out.colors[key] = *color; else out.colors.erase(key);
    }
    return out;
}

/// Lays the colors picked but not saved on the cat, if they're for its look and it's on the cat (a look still being got
/// ready gets them when it's ready: lookReady).
void layDraft(AppState& app) {
    if (app.wearing || !app.lookPaint || app.draft.empty() || app.draftFile != looks::selected()) return;
    app.lookPaint = app.lookPaint->recolored(drafted(app, app.lookPaint->look()));
}

/// WM_LOOK_READY: the look last asked for is ready (null: it couldn't be made, and the cat keeps what it wears).
void lookReady(AppState& app, std::unique_ptr<look::Paint> paint) {
    if (!app.wearing) return;
    const look::Look wanted = *app.wearing;
    app.wearing.reset();
    if (!paint) {   // the coat and eye settings go back to the look the cat keeps wearing
        if (app.lookPaint) wearSettings(app, app.lookPaint->look());
        return;
    }
    const look::Look& made = paint->look();
    // Its colors changed while it was being got ready (a save): laid on the same pieces and pictures.
    if (made.name != wanted.name || made.colors != wanted.colors) paint = paint->recolored(wanted);
    app.lookPaint = std::move(paint);
    layDraft(app);
}

/// Every cat is a look file (the four built-in cats too). Puts on the look in `file`.
void setLook(AppState& app, const std::wstring& file) {
    const look::Look* l = looks::find(file);
    if (!l) return;
    looks::setSelected(file);
    wear(app, *l);
}

/// At launch, and each time Settings opens: read the folder again, then wear the chosen look as its file is now (an AI
/// agent may have changed it), or another if it's gone or no longer valid (looks::preferred). Someone new to Whisku starts
/// with Huahua. The four built-in cats are saved as looks at the first start (an update from 1.5 keeps the cat and eye
/// color worn so far), and again whenever the folder has no looks.
/// A changed base cat or eye color is saved and sent to Cat Link (wearSettings); `notifyFriend` false (at launch, Reset)
/// also saves the settings when nothing changed.
void applySelectedLook(AppState& app, bool notifyFriend = false) {
    looks::reload();
    const bool worn = looks::find(looks::selected()) != nullptr;
    const bool wasEmpty = looks::entries().empty();
    if (!looks::builtinsMade() || wasEmpty) {
        const bool keep = !looks::builtinsMade() && !worn;
        const CatCoatTheme coat = app.settings.coatTheme;
        const EyeColorTheme eye = app.settings.eyeTheme;
        looks::makeBuiltinLooks([&](CatCoatTheme c) { return keep && c == coat ? eye : defaultEyeFor(c); });
    }
    looks::makeExtraLooks(wasEmpty);   // TenMillion and Huahua, once (again if the folder was empty)
    looks::findBuiltinLooks();
    if (!looks::find(looks::selected())) looks::setSelected(looks::preferred(app.settings.coatTheme, app.settings.isFirstStart));
    if (const look::Look* l = looks::find(looks::selected())) {
        wear(app, *l);
        if (!notifyFriend) app.settings.saveToRegistry();
        // Colors picked but not saved stay on the cat (only for this look).
        if (app.draftFile == looks::selected()) layDraft(app);
        else { app.draftFile.clear(); app.draft.clear(); }
    } else {   // nothing to wear (the folder can't be written): the coat setting's cat
        looks::setSelected(L"");
        lookLoader::cancel();   // a look still being got ready mustn't land on top of this
        app.wearing.reset();
        app.lookPaint.reset();
    }
}

// ---- Settings > Cat's color row: unsaved colors, Save, Reset, Return to default ----

/// A picked color (none: taken off) shows on the cat at once; the file changes only on Save.
void draftColor(AppState& app, look::ColorKey key, const std::optional<look::Color>& color) {
    const std::wstring file = looks::selected();
    const look::Look* l = looks::find(file);
    if (!l) return;
    if (app.draftFile != file) app.draft.clear();
    app.draftFile = file;
    if (looks::sameColor(looks::ownColor(*l, key), color)) app.draft.erase(key);   // its own color again: no change
    else app.draft[key] = color;
    if (app.draft.empty()) app.draftFile.clear();
    // Only the cat's colors change: its pieces and pictures stay (if its look isn't on the cat yet, it's put on first).
    if (app.wearing || !app.lookPaint || !look::sameShapes(app.lookPaint->look(), *l)) wear(app, *l);
    else app.lookPaint = app.lookPaint->recolored(*l);
    layDraft(app);
}

bool hasUnsavedColors(const AppState& app) { return !app.draft.empty(); }

/// Settings > Cat's Return to default shows: the worn look is a built-in cat that was changed, in its file or with colors
/// not saved yet.
bool canReturnLookToDefault(const AppState& app) {
    const std::wstring file = looks::selected();
    const look::Look* l = looks::find(file);
    if (!l) return false;
    const look::Look shown = app.draftFile == file ? drafted(app, *l) : *l;
    return looks::canReturnToDefault(file, &shown);
}

/// Save: the picked colors go into the look's file. If it can't be written, Whisku says so and they stay picked.
void saveColors(AppState& app, HWND owner) {
    if (app.draft.empty()) return;
    // In the row's order (as on the Mac), so the same changes always give the same file.
    std::vector<std::pair<look::ColorKey, std::optional<look::Color>>> changes;
    for (look::ColorKey key : { look::ColorKey::Eyes, look::ColorKey::BodyOutline, look::ColorKey::Nose, look::ColorKey::Mouth })
        if (auto it = app.draft.find(key); it != app.draft.end()) changes.push_back(*it);
    const bool saved = looks::setColors(changes, app.draftFile);
    if (saved) {   // else they stay picked (on the cat, with Save and Reset), to save again once the file can be written
        app.draft.clear();
        app.draftFile.clear();
    }
    applySelectedLook(app, true);
    if (!saved) MessageBoxW(owner, Loc::cantSaveLookDetail(), Loc::cantSaveLook(), MB_OK | MB_ICONWARNING);
}

/// Reset: the picked colors are thrown away; the cat goes back to the file (which never changed).
void discardColors(AppState& app) {
    app.draft.clear();
    app.draftFile.clear();
    applySelectedLook(app);
}

/// A question with buttons of our own (a task dialog), or Yes/No/Cancel (or OK/Cancel) if there's no task dialog (an exe
/// without the common-controls 6 manifest). Returns the pressed button's index, or -1 for Cancel.
int askWithButtons(HWND owner, const std::wstring& question, const std::vector<std::wstring>& buttons) {
    std::vector<TASKDIALOG_BUTTON> list;
    for (size_t i = 0; i < buttons.size(); ++i) list.push_back({ (int)(100 + i), buttons[i].c_str() });
    TASKDIALOGCONFIG dialog{};
    dialog.cbSize = sizeof(dialog);
    dialog.hwndParent = owner;
    dialog.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
    dialog.dwCommonButtons = TDCBF_CANCEL_BUTTON;
    dialog.pszWindowTitle = L"Whisku";
    dialog.pszMainInstruction = question.c_str();
    dialog.cButtons = (UINT)list.size();
    dialog.pButtons = list.data();
    dialog.nDefaultButton = 100;
    using TaskDialogFn = HRESULT (WINAPI*)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
    HMODULE controls = GetModuleHandleW(L"comctl32.dll");
    auto taskDialog = controls ? reinterpret_cast<TaskDialogFn>(reinterpret_cast<void*>(GetProcAddress(controls, "TaskDialogIndirect"))) : nullptr;
    int pressed = 0;
    if (taskDialog && SUCCEEDED(taskDialog(&dialog, &pressed, nullptr, nullptr))) return pressed >= 100 ? pressed - 100 : -1;
    const int answer = MessageBoxW(owner, question.c_str(), L"Whisku", (buttons.size() > 1 ? MB_YESNOCANCEL : MB_OKCANCEL) | MB_ICONQUESTION);
    return answer == IDYES || answer == IDOK ? 0 : answer == IDNO ? 1 : -1;
}

/// Before leaving the worn look (another look, Import..., closing Settings) with colors not saved: Save, Don't Save or
/// Cancel. False for Cancel.
bool confirmUnsavedColors(AppState& app, HWND owner) {
    if (app.draft.empty()) return true;
    const look::Look* l = looks::find(app.draftFile);
    const std::wstring name = l ? utf8ToWide(l->name) : app.draftFile;
    switch (askWithButtons(owner, Loc::saveColorChanges(name), { Loc::save(), Loc::dontSave() })) {
        case 0: saveColors(app, owner); return true;
        case 1: discardColors(app); return true;
        default: return false;
    }
}

/// Settings > Cat's Return to default (a built-in cat's look that was changed, in its file or with colors not saved yet):
/// after asking, the colors not saved go and its default goes back into its file.
void returnLookToDefault(AppState& app, HWND owner) {
    const std::wstring file = looks::selected();
    const look::Look* l = looks::find(file);
    if (!l || !canReturnLookToDefault(app)) return;
    if (askWithButtons(owner, Loc::returnToDefaultQuestion(utf8ToWide(l->name)), { Loc::returnToDefault() }) != 0) return;
    app.draft.clear();
    app.draftFile.clear();
    const bool written = looks::canReturnToDefault(file) ? looks::returnToDefault(file) : true;   // else the file is as it came
    applySelectedLook(app, true);
    if (!written) MessageBoxW(owner, Loc::cantSaveLookDetail(), Loc::cantSaveLook(), MB_OK | MB_ICONWARNING);
}

/// Settings > Cat > Import...: pick a look file, check it, copy it into the looks folder and put it on.
/// Returns true if the list changed.
bool importLook(AppState& app, HWND owner) {
    wchar_t path[MAX_PATH] = {};
    std::wstring filter = std::wstring(Loc::lookFiles()) + L" (*.whiskulook; *.json)";
    filter.push_back(L'\0');
    filter += L"*.whiskulook;*.json";
    filter.push_back(L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = owner;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) return false;
    std::vector<look::Problem> problems;
    std::wstring file = looks::importFile(path, problems);
    if (file.empty()) {
        std::string text, all;
        for (size_t i = 0; i < problems.size(); ++i) {
            all += problems[i].line() + "\n";
            if (i < 8) text += problems[i].line() + "\n";
        }
        if (problems.size() > 8) text += "... " + std::to_string(problems.size() - 8) + " more\n";
        // "Copy the problems" puts every one on the clipboard, to send back to the AI that made the file (whisku.app/look).
        const std::wstring content = utf8ToWide(text);
        constexpr int copyId = 100;
        TASKDIALOG_BUTTON buttons[] = { { copyId, Loc::copyProblems() } };
        TASKDIALOGCONFIG dialog{};
        dialog.cbSize = sizeof(dialog);
        dialog.hwndParent = owner;
        dialog.dwFlags = TDF_ALLOW_DIALOG_CANCELLATION;
        dialog.dwCommonButtons = TDCBF_OK_BUTTON;
        dialog.pszWindowTitle = L"Whisku";
        dialog.pszMainIcon = TD_WARNING_ICON;
        dialog.pszMainInstruction = Loc::lookCantBeUsed();
        dialog.pszContent = content.c_str();
        dialog.cButtons = 1;
        dialog.pButtons = buttons;
        dialog.nDefaultButton = IDOK;
        // Looked up when needed: an exe without the common-controls 6 manifest (a MinGW build) gets comctl32 5.8,
        // which has no task dialog, and importing it by name would stop the exe from starting at all.
        using TaskDialogFn = HRESULT (WINAPI*)(const TASKDIALOGCONFIG*, int*, int*, BOOL*);
        HMODULE controls = GetModuleHandleW(L"comctl32.dll");
        auto taskDialog = controls ? reinterpret_cast<TaskDialogFn>(reinterpret_cast<void*>(GetProcAddress(controls, "TaskDialogIndirect"))) : nullptr;
        int pressed = 0;
        if (!taskDialog || FAILED(taskDialog(&dialog, &pressed, nullptr, nullptr))) {
            MessageBoxW(owner, content.c_str(), Loc::lookCantBeUsed(), MB_OK | MB_ICONWARNING);
        } else if (pressed == copyId) {
            writeClipboardText(owner, utf8ToWide(all));
        }
        return false;
    }
    setLook(app, file);
    return true;
}

/// Settings > Cat > Delete: after asking, moves the worn look's file to the Recycle Bin; the cat then wears another.
/// Returns true if the list changed.
bool deleteLook(AppState& app, HWND owner) {
    const std::wstring file = looks::selected();
    const look::Look* l = file.empty() ? nullptr : looks::find(file);
    if (!l || looks::isBuiltin(file)) return false;   // the looks that come with Whisku stay
    std::wstring text = Loc::deleteLookQuestion(utf8ToWide(l->name)) + L"\n\n" + Loc::lookGoesToRecycleBin();
    if (MessageBoxW(owner, text.c_str(), Loc::deleteLook(), MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK) return false;
    app.draft.clear();   // colors not saved go with the look
    app.draftFile.clear();
    looks::remove(file);
    applySelectedLook(app, true);   // another look (the four built-in cats come back if none is left)
    return true;
}

// The settings window (everything that isn't in the short menu).
#include "SettingsWindow.hpp"

/// 8637 -> "8,637", grouped the way Windows shows numbers.
std::wstring groupedNumber(long long n) {
    std::wstring digits = std::to_wstring(n);
    wchar_t sep[8] = L",", dec[8] = L".";
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_STHOUSAND, sep, 8);
    NUMBERFMTW fmt = {};
    fmt.Grouping = 3;
    fmt.lpDecimalSep = dec;
    fmt.lpThousandSep = sep;
    fmt.NegativeOrder = 1;
    wchar_t buf[64] = {};
    return GetNumberFormatEx(LOCALE_NAME_USER_DEFAULT, 0, digits.c_str(), &fmt, buf, 64) > 0 ? std::wstring(buf) : digits;
}

/// The short menu's Cat Link line ("🔗 Linked with Mia"), or empty while Cat Link is off.
std::wstring linkMenuLine(AppState& app) {
    std::string fname = app.link.friendName();
    std::wstring friendW = fname.empty() ? Loc::yourFriend() : catlink::widen(fname);
    switch (app.link.status()) {
        case catlink::Status::Off: return L"";
        case catlink::Status::Connecting:
        case catlink::Status::Reconnecting: return Loc::catLinkConnecting();
        case catlink::Status::WaitingForFriend: return Loc::catLinkWaitingFor();
        case catlink::Status::Linked: return Loc::linkedWith2(friendW);
        case catlink::Status::FriendOffline: return Loc::isOffline(friendW);
        case catlink::Status::FriendPaused: return Loc::pausedSharing(friendW);
    }
    return L"";
}

/// The menu: the same from the cat (right-click), the friend's cat and the tray icon. Kept short (the same
/// as macOS): everything else is in Settings, and lines that only matter sometimes appear only then.
HMENU buildContextMenu(AppState& app) {
    HMENU menu = CreatePopupMenu();
    bool warned = false;
    if (!app.input.isRawInputRegistered) {
        AppendMenuW(menu, MF_STRING, CMD_SETTINGS_GENERAL, Loc::rawInputNotRunningSee());
        warned = true;
    }
    if (!app.isElevated && app.lastBlockedForegroundTime > 0.0 && nowSeconds() - app.lastBlockedForegroundTime < 600.0) {
        AppendMenuW(menu, MF_STRING, CMD_RELAUNCH_ADMIN, Loc::theLastGameRan());
        warned = true;
    }
    if (warned) AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, Loc::keysTodayWin(groupedNumber(app.input.totalKeystrokesToday)).c_str());
    // The break timer. (A Windows menu item has one line, so this is two items, both opening Settings › Alerts.)
    double t = breaks::clock();
    std::wstring status = app.breaks.statusText(t);
    if (!status.empty()) {
        std::wstring next = app.breaks.nextBreakClock(t);
        if (next.empty()) {
            AppendMenuW(menu, MF_STRING, CMD_SETTINGS_ALERTS, (L"\u2615 " + status).c_str());
        } else {
            AppendMenuW(menu, MF_STRING, CMD_SETTINGS_ALERTS, (L"\u23F1 " + status).c_str());
            AppendMenuW(menu, MF_STRING, CMD_SETTINGS_ALERTS, (L"\u2615 " + std::wstring(Loc::nextBreakAt2()) + next).c_str());
        }
    }
    std::wstring linkLine = linkMenuLine(app);
    if (!linkLine.empty()) AppendMenuW(menu, MF_STRING, CMD_SETTINGS_LINK, linkLine.c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    // Which cats to show. Without Cat Link there's only ours; with it, ours and the friend's, or both.
    bool linkOn = app.link.status() != catlink::Status::Off;
    if (linkOn) {
        HMENU showMenu = CreatePopupMenu();
        AppendMenuW(showMenu, MF_STRING | (app.isVisible ? MF_CHECKED : 0), CMD_TOGGLE_VISIBLE, Loc::myCat());
        AppendMenuW(showMenu, MF_STRING | (app.showFriendCat ? MF_CHECKED : 0), CMD_LINK_SHOW_FRIEND, Loc::friendSCat());
        AppendMenuW(showMenu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(showMenu, MF_STRING, CMD_SHOW_ALL, Loc::showAll());
        AppendMenuW(showMenu, MF_STRING, CMD_HIDE_ALL, Loc::hideAll());
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)showMenu, Loc::catsToShow());
    } else {
        AppendMenuW(menu, MF_STRING | (app.isVisible ? MF_CHECKED : 0), CMD_TOGGLE_VISIBLE, Loc::showMyCat());
    }
    AppendMenuW(menu, MF_STRING, CMD_SETTINGS_CAT, Loc::catLook());   // look, eyes, keyboard, size
    AppendMenuW(menu, MF_STRING | (app.settings.showKeyBadges ? MF_CHECKED : 0), CMD_TOGGLE_KEY_BUBBLES, Loc::showKeyBubbles());
    if (linkOn) {
        AppendMenuW(menu, MF_STRING | (app.link.paused() ? MF_CHECKED : 0), CMD_LINK_PAUSE, Loc::pauseSharingMyCat2());
    }
    AppendMenuW(menu, MF_STRING, CMD_RESET_POS, Loc::moveToCorner());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);

    if (UPDATE_CHECKS_ENABLED && !app.availableUpdateVersion.empty()) {
        std::wstring upTxt = app.isUpdating
            ? Loc::downloadingUpdate(app.availableUpdateVersion)
            : Loc::newVersionClickToUpdateWin(app.availableUpdateVersion);
        AppendMenuW(menu, MF_STRING | (app.isUpdating ? MF_GRAYED : 0), CMD_OPEN_UPDATE, upTxt.c_str());
    }
    AppendMenuW(menu, MF_STRING, CMD_SETTINGS_ABOUT, Loc::aboutWhisku());
    AppendMenuW(menu, MF_STRING, CMD_SETTINGS, Loc::settingsCatLinkAnd());
    AppendMenuW(menu, MF_STRING, CMD_QUIT, Loc::quitWhisku());
    return menu;
}

void showContextMenu(AppState& app, POINT screenPt) {
    HMENU menu = buildContextMenu(app);
    HWND menuOwner = app.menuOwnerHwnd ? app.menuOwnerHwnd : app.hwnd;
    SetForegroundWindow(menuOwner);
    UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, screenPt.x, screenPt.y, 0, menuOwner, nullptr);
    PostMessageW(menuOwner, WM_NULL, 0, 0);
    DestroyMenu(menu);

    switch (cmd) {
        case CMD_TOGGLE_VISIBLE:
            app.isVisible = !app.isVisible;
            ShowWindow(app.hwnd, app.isVisible && !app.hiddenForFullScreen ? SW_SHOWNOACTIVATE : SW_HIDE);
            break;
        case CMD_SHOW_ALL:
        case CMD_HIDE_ALL: {
            bool show = cmd == CMD_SHOW_ALL;
            app.isVisible = show;
            ShowWindow(app.hwnd, show && !app.hiddenForFullScreen ? SW_SHOWNOACTIVATE : SW_HIDE);
            app.showFriendCat = show;
            regWrite(L"LinkShowFriend", nullptr, show ? 1 : 0);
            showFriendWindow(app, show && (app.link.status() != catlink::Status::Off || nowSeconds() < app.demoUntil));
            break;
        }
        case CMD_LINK_SHOW_FRIEND:
        case CMD_LINK_PAUSE:
            handleLinkCommand(app, cmd);
            break;
        case CMD_TOGGLE_KEY_BUBBLES:   // the same switch as Settings › Fun › Show key bubbles
            app.settings.showKeyBadges = !app.settings.showKeyBadges;
            app.settings.saveToRegistry();
            break;
        case CMD_RESET_POS:
            app.settings.posX = -99999;
            app.settings.posY = -99999;
            applyWindowScaleAndPosition(app, false);
            break;
        case CMD_OPEN_UPDATE:
            startInAppUpdate(app);
            break;
        case CMD_RELAUNCH_ADMIN:
            // The elevated copy starts with --takeover and waits for this one to exit.
            if (relaunchSelfElevated(L"--takeover --no-elevate")) quitApp(app);
            break;
        case CMD_SETTINGS: settingsui::open(app); break;
        case CMD_SETTINGS_GENERAL: settingsui::open(app, settingsui::General); break;
        case CMD_SETTINGS_CAT: settingsui::open(app, settingsui::Cat); break;
        case CMD_SETTINGS_ALERTS: settingsui::open(app, settingsui::Alerts); break;
        case CMD_SETTINGS_LINK: settingsui::open(app, settingsui::CatLink); break;
        case CMD_SETTINGS_ABOUT: settingsui::open(app, settingsui::About); break;
        case CMD_QUIT:
            quitApp(app);
            break;
        default:
            break;
    }
    settingsui::refresh(app);   // an open settings window shows the change at once
}

bool physicsLooksSane(const CatPhysics& p) {
    const float vals[] = {
        p.leftPaw.x.value, p.leftPaw.y.value, p.rightPaw.x.value, p.rightPaw.y.value,
        p.hindFoot.x.value, p.hindFoot.y.value, p.bodyShiftX.value, p.bodyTilt.value,
        p.bodySquash.value, p.headTilt.value, p.headYaw.value, p.headPitch.value,
        p.headOffsetY.value, p.eyeGaze.x.value, p.eyeGaze.y.value, p.pupilScale.value,
        p.huntIntensity.value, p.mouseOffset.x.value, p.mouseOffset.y.value, p.time
    };
    for (float v : vals) {
        if (!std::isfinite(v) || std::fabs(v) > 1.0e6f) return false;
    }
    return true;
}

/// The GPU (Direct3D 11, GpuGraphics.hpp) instead of GDI+: asked for with WHISKU_GPU=1 for now. Null if it isn't asked
/// for or Direct3D can't start (then GDI+ draws, as always).
inline std::unique_ptr<GpuGraphics>& gpuCanvasHolder() { static std::unique_ptr<GpuGraphics> canvas; return canvas; }
inline GpuGraphics* gpuCanvas() {
    static bool tried = false;
    if (!tried) {
        tried = true;
        wchar_t v[8] = {};
        // Not on Direct3D's software renderer: there GDI+ is 10-20 times faster (GpuGraphics::Device::software).
        if (GetEnvironmentVariableW(L"WHISKU_GPU", v, 8) && v[0] == L'1' && GpuGraphics::available() && !GpuGraphics::Device::shared().software) {
            gpuCanvasHolder() = std::make_unique<GpuGraphics>(GpuGraphics::Device::shared());
            textcache::beforeShutdown().push_back([] { gpuCanvasHolder().reset(); });   // it keeps GDI+ objects
        }
    }
    // Only with the switch on: available() starts Direct3D, which nobody else should pay for. After the GPU stops: GDI+.
    return gpuCanvasHolder() && GpuGraphics::available() ? gpuCanvasHolder().get() : nullptr;
}

template <class G> void drawFriendLabel(G& g, const std::wstring& text, bool dim) {
    if (text.empty()) return;
    const Gdiplus::Font* font = textcache::font(l10n::drawingFont(), 11.0f, Gdiplus::FontStyleBold, true);
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    Gdiplus::RectF bounds = textcache::measure(g, text, font);
    float h = bounds.Height + 4.0f, w = bounds.Width + 14.0f;
    float x = CatPhysics::SeatAnchor.x - w / 2.0f, y = 46.0f;   // just above the ear tips (same as macOS nameLabelTop)
    Gdiplus::GraphicsPath pill;
    pill.AddArc(x, y, h, h, 90.0f, 180.0f);
    pill.AddArc(x + w - h, y, h, h, 270.0f, 180.0f);
    pill.CloseFigure();
    Gdiplus::SolidBrush bg(Gdiplus::Color(dim ? 90 : 158, 0, 0, 0));
    g.FillPath(&bg, &pill);
    Gdiplus::SolidBrush fg(Gdiplus::Color(dim ? 185 : 255, 255, 255, 255));
    g.DrawString(text.c_str(), -1, font, Gdiplus::PointF(x + 7.0f, y + 2.0f), &fg);
}

/// The friend's cat: same physics and renderer, driven by their events instead of this PC's input.
/// Moves and draws the friend's cat; returns the pace it wants next (Hidden when it isn't shown).
FramePace renderFriendCat(AppState& app, double dt) {
    auto& f = app.friendCat;
    if (!f.hwnd || !f.shown) return FramePace::Hidden;
    double now = nowSeconds();
    RECT wr = {};
    GetWindowRect(f.hwnd, &wr);
    int w = std::max(1, (int)(wr.right - wr.left));
    int h = std::max(1, (int)(wr.bottom - wr.top));

    f.settings.fullClickThrough = app.settings.fullClickThrough;
    f.settings.petInteraction = app.settings.petInteraction;
    f.settings.footEasterEgg = app.settings.footEasterEgg;
    f.settings.showMouseBadges = app.settings.showMouseBadges;
    f.settings.showKeyBadges = app.settings.showKeyBadges;   // bubbles show the random stand-in keys
    f.settings.showKeyLegends = app.settings.showKeyLegends;
    f.driver.prepareFrame(now, dt);
    for (const auto& step : frames::steps(now, dt)) f.physics.step(step.dt, wr, f.driver.input, f.settings, step.clock);
    if (!physicsLooksSane(f.physics)) f.physics = CatPhysics();

    // Petting the friend's cat: it purrs here, and their own cat feels it too.
    if (!f.dragging) {
        POINT cur = {};
        GetCursorPos(&cur);
        if (PtInRect(&wr, cur)) {
            Pt cp = { (float)(cur.x - wr.left) / (float)w * CatPhysics::CanvasWidth,
                      (float)(cur.y - wr.top) / (float)h * CatPhysics::CanvasHeight };
            CatHitZone zone = CatRenderer::hitTest(cp, f.physics);
            if (zone == CatHitZone::Head || zone == CatHitZone::Body) {
                if (f.hasLastHover) {
                    float d = std::hypot(cp.x - f.lastHover.x, cp.y - f.lastHover.y);
                    if (d > 0.5f && d < 80.0f) {
                        f.physics.registerPetStroke(cp, d, zone == CatHitZone::Head, f.settings);
                        if (now >= app.demoUntil) app.link.notePet(cp, d, zone == CatHitZone::Head);
                    }
                }
                f.lastHover = cp;
                f.hasLastHover = true;
            } else if (zone == CatHitZone::Tail) {   // keep touching the tail and the cat gets grumpy
                if (f.hasLastHover) {
                    float d = std::hypot(cp.x - f.lastHover.x, cp.y - f.lastHover.y);
                    if (d > 0.5f && d < 80.0f) {
                        f.physics.registerTailTouch();
                        double held = f.physics.tailTouchHeld();   // their own cat feels it too (not in the demo)
                        if (held >= 0.0 && now >= app.demoUntil) app.link.noteTail(held);
                    }
                }
                f.lastHover = cp;
                f.hasLastHover = true;
            } else {
                f.hasLastHover = false;
            }
            bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            setClickThrough(f.hwnd, (app.settings.fullClickThrough && !altHeld) || zone == CatHitZone::None);
        } else {
            f.hasLastHover = false;
            setClickThrough(f.hwnd, true);
        }
    }

    FramePace pace = f.dragging ? FramePace::Full : f.physics.framePace(now);
    f.ensureBuffer(w, h);
    if (!f.memDC || !f.dibBits) return pace;
    Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(f.dibBits));
    Gdiplus::Graphics g(&bmp);
    g.Clear(Gdiplus::Color(0, 0, 0, 0));
    g.ScaleTransform((float)w / CatPhysics::CanvasWidth, (float)h / CatPhysics::CanvasHeight);
    CatRenderer::draw(g, f.physics, f.settings);
    drawFriendLabel(g, f.label, f.labelDim);

    POINT ptDst = { wr.left, wr.top };
    SIZE szWnd = { w, h };
    POINT ptSrc = { 0, 0 };
    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;
    HDC screenDC = GetDC(nullptr);
    if (!UpdateLayeredWindow(f.hwnd, screenDC, &ptDst, &szWnd, f.memDC, &ptSrc, 0, &blend, ULW_ALPHA)) f.destroyBuffer();
    ReleaseDC(nullptr, screenDC);
    return pace;
}

/// Moves and draws both cats; returns the pace they want next. `woken`: input started this frame early.
FramePace tickAndRender(AppState& app, bool woken = false) {
    if (!app.hwnd) return FramePace::Hidden;

    double now = nowSeconds();
    app.lastRenderTime = now;
    double elapsed = now - app.lastTickTime;
    app.lastTickTime = now;
    // Movement to step: the time since the last frame, but one full-rate step in a frame that input started.
    // The input is already applied, so stepping the whole slow-rate wait with it would make a paw jump; the slow
    // idle or sleeping movement skipped (under 0.1 s) doesn't show.
    double dt = woken ? std::min(elapsed, FRAME_INTERVAL) : elapsed;
    // Mouse speed is measured once per frame, over the real time since the last one (Cat Link sends it even
    // while our cat is hidden).
    app.input.pollMouse((float)std::clamp(elapsed, 0.001, frames::MaxCatchUp));

    if (!app.isVisible || app.hiddenForFullScreen) return renderFriendCat(app, dt);

    RECT wr = {};
    GetWindowRect(app.hwnd, &wr);
    int w = std::max(1, (int)(wr.right - wr.left));
    int h = std::max(1, (int)(wr.bottom - wr.top));

    app.claude.step(now);
    onClaudeAlert(app, app.claude.releaseHeld(now));   // Codex requests that waited (CodexHold)
    {
        POINT cursor = {};
        GetCursorPos(&cursor);
        double t = breaks::clock();
        app.breaks.step(cursor, t);
        app.physics.wantsAttention = app.claude.needsAttention() || app.breaks.isWaving(t);
        app.physics.bubblesShowing = !app.claude.alerts.empty() || app.breaks.isShowingBubble();
        app.physics.workedHours = app.breaks.logic.workedSeconds(t) / 3600.0;
    }
    // A password field has focus: the cat hides every key and covers its eyes.
    app.physics.passwordFocused = g_passwordWatcher.isPassword.load();
    for (const auto& step : frames::steps(now, dt)) app.physics.step(step.dt, wr, app.input, app.settings, step.clock);
    if (!physicsLooksSane(app.physics)) {
        // A single non-finite value would otherwise make every later frame draw nothing (the cat
        // "vanishes" until restart). Rebuild the pose but keep the session statistics.
        int pets = app.physics.totalPetSessions;
        app.physics = CatPhysics();
        app.physics.totalPetSessions = pets;
    }

    // Smart Click-Through + Petting Detection
    if (!app.isDragging) {
        POINT cur = {};
        GetCursorPos(&cur);
        if (PtInRect(&wr, cur)) {
            Pt cp = {
                (float)(cur.x - wr.left) / (float)w * CatPhysics::CanvasWidth,
                (float)(cur.y - wr.top)  / (float)h * CatPhysics::CanvasHeight
            };
            CatHitZone zone = CatRenderer::hitTest(cp, app.physics);
            if (zone == CatHitZone::Head || zone == CatHitZone::Body) {
                if (app.hasLastHover) {
                    float d = std::hypot(cp.x - app.lastHoverCanvas.x, cp.y - app.lastHoverCanvas.y);
                    if (d > 0.5f && d < 80.0f) {
                        app.physics.registerPetStroke(cp, d, zone == CatHitZone::Head, app.settings);
                    }
                }
                app.lastHoverCanvas = cp;
                app.hasLastHover = true;
            } else if (zone == CatHitZone::Tail) {   // keep touching the tail and the cat gets grumpy
                if (app.hasLastHover) {
                    float d = std::hypot(cp.x - app.lastHoverCanvas.x, cp.y - app.lastHoverCanvas.y);
                    if (d > 0.5f && d < 80.0f) app.physics.registerTailTouch();
                }
                app.lastHoverCanvas = cp;
                app.hasLastHover = true;
            } else {
                app.hasLastHover = false;
            }
            // Holding Alt temporarily unlocks click-through so user can ALWAYS right-click or drag the cat!
            bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            bool onBreakBubble = false;
            app.breaks.hit(cp, &onBreakBubble);
            bool overAlert = onBreakBubble || (!app.breaks.isShowingBubble() && app.claude.hit(cp, now) != 0);
            bool clickThrough = ((app.settings.fullClickThrough && !altHeld) || (zone == CatHitZone::None)) && !overAlert;
            setClickThrough(app.hwnd, clickThrough);
        } else {
            app.hasLastHover = false;
            setClickThrough(app.hwnd, true);
        }
    }

    FramePace pace = app.isDragging || app.claude.isAppearing(now) ? FramePace::Full : app.physics.framePace(now);
    pace = std::max(pace, renderFriendCat(app, dt));

    // Render 32-bit Premultiplied ARGB frame directly into DIB and present via UpdateLayeredWindow
    app.ensureBuffer(w, h);
    if (!app.memDC || !app.dibBits) return pace;

    bool drawn = false;
    GpuGraphics* gpu = gpuCanvas();
    if (gpu && gpu->begin(w, h)) {
        // The GPU draws the frame, then it's read back into the same bitmap, so the window works as it always did.
        gpu->ScaleTransform((float)w / CatPhysics::CanvasWidth, (float)h / CatPhysics::CanvasHeight);
        CatRenderer::draw(*gpu, app.physics, app.settings, app.lookPaint.get());
        if (app.breaks.isShowingBubble()) app.breaks.draw(*gpu, breaks::clock());
        else app.claude.draw(*gpu, now);
        drawn = gpu->end(app.dibBits);   // false: the GPU stopped (from now on GDI+ draws)
    }
    if (!drawn) {
    Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(app.dibBits));
    Gdiplus::Graphics g(&bmp);
    g.Clear(Gdiplus::Color(0, 0, 0, 0));
    g.ScaleTransform((float)w / CatPhysics::CanvasWidth, (float)h / CatPhysics::CanvasHeight);
    CatRenderer::draw(g, app.physics, app.settings, app.lookPaint.get());
    // While the break reminder is up, it takes the Claude bubbles' place above the cat.
    if (app.breaks.isShowingBubble()) app.breaks.draw(g, breaks::clock());
    else app.claude.draw(g, now);
    }

    POINT ptDst = { wr.left, wr.top };
    SIZE szWnd = { w, h };
    POINT ptSrc = { 0, 0 };
    BLENDFUNCTION blend = {};
    blend.BlendOp = AC_SRC_OVER;
    blend.SourceConstantAlpha = 255;
    blend.AlphaFormat = AC_SRC_ALPHA;

    HDC screenDC = GetDC(nullptr);
    BOOL presented = UpdateLayeredWindow(app.hwnd, screenDC, &ptDst, &szWnd, app.memDC, &ptSrc, 0, &blend, ULW_ALPHA);
    ReleaseDC(nullptr, screenDC);
    if (presented) {
        app.ulwFailures = 0;
    } else if (++app.ulwFailures > 30) {
        // Surface lost (typically after Win+L / display reconnect): rebuild the DIB next frame.
        app.ulwFailures = 0;
        app.destroyBuffer();
    }
    return pace;
}

/// Renders when a frame is due (60 a second while busy, fewer while idle or asleep, at once on input); called from
/// both the main loop and WM_TIMER (the latter keeps the cat alive while a menu / message box runs its own modal
/// loop).
void renderIfDue(AppState& app) {
    double now = nowSeconds();
    bool woken = false;
    if (!app.frames.due(now, woken)) return;
    app.frames.frameDone(now, tickAndRender(app, woken));
    UINT ms = (UINT)std::lround(1000.0 / frames::framesPerSecond(app.frames.pace));
    if (app.frames.pace == FramePace::Full) ms = 16;
    if (ms != app.renderTimerMs && app.hwnd) {
        app.renderTimerMs = ms;
        SetTimer(app.hwnd, TIMER_RENDER, ms, nullptr);
    }
}

/// Wheel scrolling (mouse wheels and touchpads) anywhere on screen -> the paw on the mini mouse.
HHOOK g_mouseHook = nullptr;
LRESULT CALLBACK mouseHookProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION && wParam == WM_MOUSEWHEEL && g_app) {
        const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
        float delta = (float)(short)HIWORD(info->mouseData) / 12.0f;   // one notch (120) ~ 10 points, like macOS
        g_app->input.lastMouseMoveTime = nowSeconds();
        g_app->physics.triggerScroll(delta, g_app->settings);
        g_app->link.noteScroll(delta);
        g_app->breaks.noteInput(breaks::clock());
        g_app->frames.wake(nowSeconds());
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

/// The friend's cat window: drag it around (its own saved position) and right-click for the menu.
LRESULT CALLBACK friendWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppState* app = g_app;
    if (!app) return DefWindowProcW(hwnd, msg, wParam, lParam);
    auto& f = app->friendCat;
    switch (msg) {
        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) { SetCursor(LoadCursorW(nullptr, IDC_HAND)); return TRUE; }
            break;
        case WM_LBUTTONDOWN: {
            bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            if (!app->settings.fullClickThrough || altHeld) {
                f.dragging = true;
                GetCursorPos(&f.dragStartCursor);
                RECT wr = {};
                GetWindowRect(hwnd, &wr);
                f.dragStartWinOrigin = { wr.left, wr.top };
                SetCapture(hwnd);
            }
            return 0;
        }
        case WM_MOUSEMOVE:
            if (f.dragging) {
                POINT cur = {};
                GetCursorPos(&cur);
                SetWindowPos(hwnd, nullptr, f.dragStartWinOrigin.x + (cur.x - f.dragStartCursor.x),
                             f.dragStartWinOrigin.y + (cur.y - f.dragStartCursor.y), 0, 0,
                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;
        case WM_LBUTTONUP:
            if (f.dragging) {
                f.dragging = false;
                ReleaseCapture();
                RECT wr = {};
                GetWindowRect(hwnd, &wr);
                regWrite(L"FriendHasPos", nullptr, 1);
                regWrite(L"FriendPosX", nullptr, (DWORD)wr.left);
                regWrite(L"FriendPosY", nullptr, (DWORD)wr.top);
            }
            return 0;
        case WM_RBUTTONUP: {
            POINT pt = {};
            GetCursorPos(&pt);
            showContextMenu(*app, pt);
            return 0;
        }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    AppState* app = g_app;
    switch (msg) {
        case WM_INPUT:
            if (app) app->input.handleRawInput(lParam);
            return 0;

        case WM_TIMER:
            if (wParam == TIMER_RENDER && app) renderIfDue(*app);
            if (wParam == TIMER_OFFER_HOOKS && app) {
                KillTimer(hwnd, TIMER_OFFER_HOOKS);
                setUpHooksOnFirstRun(app->menuOwnerHwnd);
            }
            return 0;

        case WM_WTSSESSION_CHANGE:
            if (app && hwnd == app->hwnd) {
                switch (wParam) {
                    case WTS_SESSION_LOCK:
                    case WTS_CONSOLE_DISCONNECT:
                    case WTS_REMOTE_DISCONNECT:
                        // Win+L: the key-ups for Win and L go to the secure desktop, never to us.
                        app->input.resetAllState();
                        app->breaks.logic.screenLocked(breaks::clock());
                        break;
                    case WTS_SESSION_UNLOCK:
                    case WTS_SESSION_LOGON:
                    case WTS_CONSOLE_CONNECT:
                    case WTS_REMOTE_CONNECT:
                        app->breaks.logic.screenUnlocked(breaks::clock());
                        recoverAfterSystemEvent(*app);
                        break;
                    default:
                        break;
                }
            }
            return 0;

        case WM_POWERBROADCAST:
            if (app && hwnd == app->hwnd && wParam == PBT_APMSUSPEND) {
                app->breaks.logic.willSleep(breaks::clock());
            }
            if (app && hwnd == app->hwnd &&
                (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND)) {
                app->breaks.logic.didWake(breaks::clock());
                recoverAfterSystemEvent(*app);
            }
            return TRUE;

        case WM_DISPLAYCHANGE:
            // Fullscreen games often switch resolution; the cat could end up off-screen or with a
            // stale surface. Re-place it (without touching the saved position) and rebuild the buffer.
            if (app && hwnd == app->hwnd) recoverAfterSystemEvent(*app);
            return 0;

        case WM_REQUEST_QUIT:
            if (app) quitApp(*app);
            return 0;

        case WM_LOOK_READY: {   // from the look loader's thread
            std::unique_ptr<lookLoader::Ready> ready(reinterpret_cast<lookLoader::Ready*>(lParam));
            if (app && ready && lookLoader::isLatest(ready->request)) {
                lookReady(*app, std::move(ready->paint));
                app->frames.wake(nowSeconds());   // shown at once, even by a sleeping cat
            }
            return 0;
        }

        case WM_COPYDATA: {   // from `Whisku.exe --claude-hook` (a Claude Code hook)
            const auto* cds = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
            if (!app || !cds || cds->dwData != claude::COPYDATA_ID || !cds->lpData || cds->cbData < sizeof(wchar_t) || cds->cbData > 8192) return FALSE;
            std::wstring payload((const wchar_t*)cds->lpData, cds->cbData / sizeof(wchar_t));
            while (!payload.empty() && payload.back() == L'\0') payload.pop_back();
            onClaudeAlert(*app, app->claude.receivePayload(payload, nowSeconds()));
            return TRUE;
        }

        case WM_SETCURSOR:
            if (LOWORD(lParam) == HTCLIENT) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            break;

        case WM_LBUTTONDOWN: {
            if (app && hwnd == app->hwnd) {
                // A Claude Code bubble: close it and bring back the session's window.
                RECT wr = {};
                GetWindowRect(hwnd, &wr);
                POINT cur = {};
                GetCursorPos(&cur);
                float w = (float)std::max(1L, wr.right - wr.left), h = (float)std::max(1L, wr.bottom - wr.top);
                Pt cp = { (cur.x - wr.left) / w * CatPhysics::CanvasWidth, (cur.y - wr.top) / h * CatPhysics::CanvasHeight };
                bool onBreakBubble = false;
                breaks::Button button = app->breaks.hit(cp, &onBreakBubble);
                if (onBreakBubble) {
                    app->breaks.tap(button, breaks::clock());
                    return 0;
                }
                if (int id = app->breaks.isShowingBubble() ? 0 : app->claude.hit(cp, nowSeconds())) {
                    app->claude.activate(id);
                    return 0;
                }
            }
            bool altHeld = (GetAsyncKeyState(VK_MENU) & 0x8000) != 0;
            if (app && (!app->settings.fullClickThrough || altHeld)) {
                app->isDragging = true;
                GetCursorPos(&app->dragStartCursor);
                RECT wr = {};
                GetWindowRect(hwnd, &wr);
                app->dragStartWinOrigin = { wr.left, wr.top };
                SetCapture(hwnd);
            }
            return 0;
        }

        case WM_MOUSEMOVE:
            if (app && app->isDragging) {
                POINT cur = {};
                GetCursorPos(&cur);
                int nx = app->dragStartWinOrigin.x + (cur.x - app->dragStartCursor.x);
                int ny = app->dragStartWinOrigin.y + (cur.y - app->dragStartCursor.y);
                SetWindowPos(hwnd, nullptr, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            return 0;

        case WM_LBUTTONUP:
            if (app && app->isDragging) {
                app->isDragging = false;
                ReleaseCapture();
                RECT wr = {};
                GetWindowRect(hwnd, &wr);
                app->settings.posX = wr.left;
                app->settings.posY = wr.top;
                app->settings.saveToRegistry();
            }
            return 0;

        case WM_RBUTTONUP:
            if (app) {
                POINT pt = {};
                GetCursorPos(&pt);
                showContextMenu(*app, pt);
            }
            return 0;

        case WM_TRAYICON:
            if (app && (lParam == WM_RBUTTONUP || lParam == WM_LBUTTONUP || lParam == WM_CONTEXTMENU)) {
                POINT pt = {};
                GetCursorPos(&pt);
                showContextMenu(*app, pt);
            }
            return 0;

        case WM_HOTKEY:
            if (app && wParam == HOTKEY_CLICKTHROUGH_ID) {
                app->settings.fullClickThrough = !app->settings.fullClickThrough;
                app->settings.saveToRegistry();
                if (app->settings.fullClickThrough) {
                    showTrayBalloon(*app,
                        Loc::whiskuFullClickThrough(),
                        Loc::pressCtrlAltShift());
                } else {
                    showTrayBalloon(*app,
                        Loc::whiskuFullClickThroughIs(),
                        Loc::youCanDragPet());
                }
            }
            return 0;

        case WM_WAKE_EXISTING:
            if (app) {
                // Re-launching Whisku.exe unlocks click-through, restores visibility & opens settings menu!
                if (app->settings.fullClickThrough) {
                    app->settings.fullClickThrough = false;
                    app->settings.saveToRegistry();
                }
                if (!app->isVisible) {
                    app->isVisible = true;
                    if (!app->hiddenForFullScreen) ShowWindow(app->hwnd, SW_SHOWNOACTIVATE);
                }
                POINT pt = {};
                GetCursorPos(&pt);
                showContextMenu(*app, pt);
            }
            return 0;

        case WM_UPDATE_CHECK_DONE: {
            auto* res = reinterpret_cast<UpdateCheckResult*>(lParam);
            if (res) {
                bool askNow = false;
                if (app && res->ok && res->hasUpdate) {
                    app->availableUpdateVersion = res->latestTag;
                    app->availableUpdateUrl = res->releaseUrl;
                    app->availableAssetUrl = res->assetUrl;
                    app->availableAssetSize = res->assetSize;
                    app->availableAssetName = res->assetName;
                    // Ask once per new version; after "no" the menu keeps offering it.
                    askNow = res->manual || regReadString(L"UpdatePromptedTag") != res->latestTag;
                    if (askNow) regWrite(L"UpdatePromptedTag", &res->latestTag, 0);
                }
                if (app && res->ok && res->hasUpdate && askNow) {
                    // Show WHICH exe is running: the usual cause of "I already updated but it still
                    // says there's a new version" is an old copy (Desktop / autostart) still running.
                    std::wstring msg = Loc::updateAvailablePrompt(res->latestTag, APP_VERSION, currentExePath());
                    if (MessageBoxW(nullptr, msg.c_str(), Loc::whiskuUpdate(),
                                    MB_YESNO | MB_ICONINFORMATION | MB_TOPMOST) == IDYES) {
                        startInAppUpdate(*app);
                    }
                } else if (app && res->ok && res->hasUpdate) {
                    // Already asked about this version: the menu shows it.
                } else if (res->manual) {
                    if (res->noRelease) {
                        std::wstring msg = Loc::noNewerVersionWin(APP_VERSION);
                        MessageBoxW(nullptr, msg.c_str(), Loc::whiskuUpdates(), MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
                    } else if (res->ok) {
                        std::wstring msg = Loc::latestVersionWin(APP_VERSION);
                        MessageBoxW(nullptr, msg.c_str(), Loc::whiskuUpdates(), MB_OK | MB_ICONINFORMATION | MB_TOPMOST);
                    } else {
                        MessageBoxW(nullptr, Loc::couldnTReachGitHub(),
                                    Loc::whiskuUpdates(), MB_OK | MB_ICONWARNING | MB_TOPMOST);
                    }
                }
                delete res;
            }
            return 0;
        }

        case WM_UPDATE_DOWNLOAD_DONE: {
            auto* res = reinterpret_cast<UpdateDownloadResult*>(lParam);
            if (res) {
                if (app) app->isUpdating = false;
                if (res->ok && !res->batPath.empty()) {
                    ShellExecuteW(nullptr, L"open", res->batPath.c_str(), nullptr, nullptr, SW_HIDE);
                    PostQuitMessage(0);
                } else {
                    if (MessageBoxW(nullptr,
                                    Loc::downloadingOrInstallingThe(),
                                    Loc::whiskuUpdate2(), MB_YESNO | MB_ICONWARNING | MB_TOPMOST) == IDYES) {
                        const wchar_t* url = (app && !app->availableUpdateUrl.empty())
                            ? app->availableUpdateUrl.c_str()
                            : UPDATE_PAGE_URL;
                        ShellExecuteW(nullptr, L"open", url, nullptr, nullptr, SW_SHOWNORMAL);
                    }
                }
                delete res;
            }
            return 0;
        }

        case WM_DESTROY:
            if (hwnd == (app ? app->hwnd : nullptr)) {
                KillTimer(hwnd, TIMER_RENDER);
                if (app) {
                    if (app->sessionNotifyRegistered) {
                        WTSUnRegisterSessionNotification(hwnd);
                        app->sessionNotifyRegistered = false;
                    }
                    if (app->foregroundHook) {
                        UnhookWinEvent(app->foregroundHook);
                        app->foregroundHook = nullptr;
                    }
                    if (app->menuOwnerHwnd) {
                        UnregisterHotKey(app->menuOwnerHwnd, HOTKEY_CLICKTHROUGH_ID);
                        RemovePropW(app->menuOwnerHwnd, VERSION_PROP);
                        DestroyWindow(app->menuOwnerHwnd);
                        app->menuOwnerHwnd = nullptr;
                    }
                    Shell_NotifyIconW(NIM_DELETE, &app->nid);
                    if (app->trayIcon) DestroyIcon(app->trayIcon);
                    app->destroyBuffer();
                    app->link.stop();
                    g_passwordWatcher.stop();
                    if (g_mouseHook) { UnhookWindowsHookEx(g_mouseHook); g_mouseHook = nullptr; }
                    if (app->friendCat.hwnd) { DestroyWindow(app->friendCat.hwnd); app->friendCat.hwnd = nullptr; }
                    app->friendCat.destroyBuffer();
                }
                PostQuitMessage(0);
            }
            return 0;
    }
    // The taskbar switched between light and dark: redraw the tray icon to match.
    if (msg == WM_SETTINGCHANGE && app && hwnd == app->menuOwnerHwnd && lParam
        && wcscmp(reinterpret_cast<const wchar_t*>(lParam), L"ImmersiveColorSet") == 0) {
        refreshTrayIcon(*app);
    }
    if (g_msgTaskbarCreated != 0 && msg == g_msgTaskbarCreated && app && hwnd == app->menuOwnerHwnd) {
        registerTrayIcon(*app);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void CALLBACK onForegroundChanged(HWINEVENTHOOK, DWORD, HWND, LONG, LONG, DWORD, DWORD) {
    // A game just came to the front: many make themselves topmost right after showing, so
    // re-assert our own topmost state shortly afterwards instead of staying buried ("vanished").
    if (g_app) g_app->pendingTopmostTime = nowSeconds() + 0.4;
}

/// Asks the already-running Whisku to exit and waits for it. Builds <= 1.3.2 do not know
/// WM_REQUEST_QUIT, but they shut down cleanly when their overlay window receives WM_CLOSE.
bool shutDownRunningInstance(HWND owner, DWORD timeoutMs) {
    DWORD pid = 0;
    if (owner) GetWindowThreadProcessId(owner, &pid);
    HANDLE hProc = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
    if (owner) PostMessageW(owner, WM_REQUEST_QUIT, 0, 0);
    if (HWND overlay = FindWindowW(OVERLAY_CLASS, nullptr)) PostMessageW(overlay, WM_CLOSE, 0, 0);
    bool gone = false;
    if (hProc) {
        gone = (WaitForSingleObject(hProc, timeoutMs) == WAIT_OBJECT_0);
        CloseHandle(hProc);
    } else {
        for (DWORD waited = 0; waited <= timeoutMs; waited += 100) {
            if (!FindWindowW(TRAY_OWNER_CLASS, nullptr) && !FindWindowW(OVERLAY_CLASS, nullptr)) { gone = true; break; }
            Sleep(100);
        }
    }
    return gone;
}

// MARK: - Preview sheet (CI renders it so the drawing can be checked without a Windows screen)

bool pngEncoder(CLSID& clsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (!size) return false;
    std::vector<BYTE> buf(size);
    auto* info = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    Gdiplus::GetImageEncoders(num, size, info);
    for (UINT i = 0; i < num; ++i) if (wcscmp(info[i].MimeType, L"image/png") == 0) { clsid = info[i].Clsid; return true; }
    return false;
}

/// One still pose of the cat, for pictures and checks.
struct PreviewPose { const wchar_t* name; std::function<void(CatPhysics&)> set; };

/// Grooming, the same on every run: for the preview sheet and the GPU check (as the Mac's GPUCompare).
std::vector<PreviewPose> groomingPoses() {
    std::mt19937 dice(1);
    auto pose = [](const wchar_t* name, groom::Plan plan, groom::Action action, float u) {
        return PreviewPose{ name, [=](CatPhysics& p) {
            p.leftPaw.x.value = CatPhysics::LeftPawRest.x; p.leftPaw.y.value = CatPhysics::LeftPawRest.y;
            p.rightPaw.x.value = CatPhysics::RightPawRest.x; p.rightPaw.y.value = CatPhysics::RightPawRest.y;
            p.setGroomingPicture(plan, plan.timeInto(action, u)); } };
    };
    const groom::Plan paw = groom::Plan::random(groom::Move::LickRightPaw, dice), face = groom::Plan::random(groom::Move::WashLeft, dice),
                      chest = groom::Plan::random(groom::Move::LickChest, dice);
    return {
        pose(L"Licking its paw", paw, groom::Action::Lick, 0.5f),
        pose(L"Washing its ear", face, groom::Action::ReachEar, 0.9f),
        pose(L"Wiping over its eye", face, groom::Action::Wipe, 0.5f),
        pose(L"Licking its chest", chest, groom::Action::Lick, 0.3f),
    };
}

/// `Whiskerkey.exe --render-preview out.png`: drives the real physics + renderer through the fork's
/// features (resting paws, scroll paw, AirPods on/off, petting with AirPods, a friend's cat label).
int renderPreviewSheet(const std::wstring& outPath) {
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
    struct Frame { std::wstring label; std::unique_ptr<Gdiplus::Bitmap> bmp; };
    std::vector<Frame> frames;
    const float zoom = 1.5f;
    const int fw = (int)(CatPhysics::CanvasWidth * zoom), fh = (int)(CatPhysics::CanvasHeight * zoom);
    RECT rect = { 600, 300, 600 + fw, 300 + fh };

    auto snap = [&](const CatPhysics& p, const CatSettings& st, const std::wstring& label, const std::wstring& tag = L"",
                    const claude::Center* bubbles = nullptr, const breaks::Center* reminder = nullptr) {
        auto bmp = std::make_unique<Gdiplus::Bitmap>(fw, fh, PixelFormat32bppARGB);
        Gdiplus::Graphics g(bmp.get());
        g.Clear(Gdiplus::Color(255, 219, 222, 217));
        g.ScaleTransform(zoom, zoom);
        CatRenderer::draw(g, p, st);
        if (!tag.empty()) drawFriendLabel(g, tag, false);
        if (bubbles) bubbles->draw(g, nowSeconds());
        if (reminder) reminder->draw(g, breaks::clock());
        frames.push_back({ label, std::move(bmp) });
    };
    auto run = [&](CatPhysics& p, InputEngine& eng, const CatSettings& st, double seconds, std::function<void()> each) {
        double end = nowSeconds() + seconds;
        while (nowSeconds() < end) {
            if (each) each();
            p.step(1.0f / 60.0f, rect, eng, st);
            Sleep(16);
        }
    };
    auto feed = [] { InputEngine e; e.externalFeed = true; e.lastCursorPos = { 600 + 276, 300 + 190 }; return e; };

    CatSettings st;
    st.showKeyBadges = st.showMouseBadges = true;
    {   // resting paws on every coat
        for (CatCoatTheme coat : { CatCoatTheme::ClassicBlack, CatCoatTheme::Siamese, CatCoatTheme::Shorthair, CatCoatTheme::OrangeWhite }) {
            CatSettings cs = st; cs.coatTheme = coat;
            cs.eyeTheme = defaultEyeFor(coat);
            CatPhysics p; InputEngine eng = feed();
            eng.lastMouseMoveTime = nowSeconds() - 10;
            run(p, eng, cs, 0.6, nullptr);
            snap(p, cs, L"resting paws");
        }
    }
    {   // the front of the paws (typing) and the back of one (waving: a pad), on every coat
        for (bool waving : { false, true }) {
            for (CatCoatTheme coat : { CatCoatTheme::ClassicBlack, CatCoatTheme::Siamese, CatCoatTheme::Shorthair, CatCoatTheme::OrangeWhite }) {
                CatSettings cs = st; cs.coatTheme = coat;
                cs.eyeTheme = defaultEyeFor(coat);
                cs.showKeyBadges = false;
                CatPhysics p; InputEngine eng = feed();
                eng.lastMouseMoveTime = nowSeconds() - 10;
                if (waving) p.wantsAttention = true;
                else { eng.activeKeys = { PhysicalKey::F, PhysicalKey::J }; eng.pressedOrder = { PhysicalKey::F, PhysicalKey::J }; }
                run(p, eng, cs, waving ? 0.62 : 0.4, [&] { if (!waving) eng.lastKeyActivityTime = nowSeconds(); });
                snap(p, cs, waving ? L"waving: the pad" : L"typing: front of the paws");
            }
        }
    }
    {   // scroll paw
        CatPhysics p; InputEngine eng = feed();
        run(p, eng, st, 0.8, [&] { eng.lastMouseMoveTime = nowSeconds(); p.triggerScroll(4.0f, st); });
        snap(p, st, L"scrolling");
    }
    {   // AirPods on, petting with AirPods, off
        CatPhysics p; InputEngine eng = feed();
        eng.lastMouseMoveTime = nowSeconds() - 10;
        run(p, eng, st, 0.5, nullptr);
        p.setHeadphonesConnected(true, true, st);
        double start = nowSeconds();
        for (double u : { 0.2, 0.45, 0.7 }) {
            run(p, eng, st, start + u * CatPhysics::EarbudPutOnDuration - nowSeconds(), nullptr);
            snap(p, st, L"AirPods on " + std::to_wstring((int)(u * 100)) + L"%");
        }
        run(p, eng, st, 1.0, nullptr);
        snap(p, st, L"wearing");
        int i = 0;
        run(p, eng, st, 1.8, [&] { ++i; p.registerPetStroke({ 172.0f + (i % 4) * 5.0f, 100.0f }, 6.0f, true, st); });
        p.spawnFloatingNote(L"\u2665");
        run(p, eng, st, 0.3, nullptr);
        snap(p, st, L"petted (ears fold, \u2665)");
        p.setHeadphonesConnected(false, true, st);
        start = nowSeconds();
        run(p, eng, st, start + 0.42 * CatPhysics::EarbudTakeOffDuration - nowSeconds(), nullptr);
        snap(p, st, L"AirPods off 42%");
    }
    {   // a friend's cat with a name tag, wearing AirPods, music note
        CatSettings fs = st; fs.coatTheme = CatCoatTheme::OrangeWhite; fs.eyeTheme = defaultEyeFor(CatCoatTheme::OrangeWhite); fs.showKeyBadges = false;
        CatPhysics p; InputEngine eng = feed();
        eng.lastMouseMoveTime = nowSeconds() - 10;
        p.setHeadphonesConnected(true, false, fs);
        p.headphonesPlaying = true;
        run(p, eng, fs, 3.0, nullptr);
        snap(p, fs, L"friend's cat", L"小明 的猫 · 在线");
    }

    {   // Claude Code: a "done" cheer, then waving while a session waits for an approval
        claude::Center c;
        CatPhysics p; InputEngine eng = feed();
        eng.lastMouseMoveTime = nowSeconds() - 10;
        auto sync = [&] { p.wantsAttention = c.needsAttention(); c.step(nowSeconds()); };
        run(p, eng, st, 0.5, sync);
        c.receive(claude::Kind::Done, L"x_project", L"a", nullptr, nowSeconds());
        p.cheer();
        run(p, eng, st, 0.1, sync);
        snap(p, st, L"Claude done +0.1s", L"", &c);
        run(p, eng, st, 0.4, sync);
        snap(p, st, L"Claude done +0.5s", L"", &c);
        c.receive(claude::Kind::NeedsYou, L"Whiskerkey-vibecoding-long-name", L"b", nullptr, nowSeconds());
        run(p, eng, st, 0.5, sync);
        snap(p, st, L"Claude needs you +0.5s", L"", &c);
        run(p, eng, st, 0.35, sync);
        snap(p, st, L"Claude needs you +0.85s", L"", &c);
    }

    {   // English UI: Claude Code bubbles and the scroll badge (not saved: only this process switches)
        l10n::useForTest(L"en");
        claude::Center c;
        CatPhysics p; InputEngine eng = feed();
        auto sync = [&] { c.step(nowSeconds()); };
        run(p, eng, st, 0.3, sync);
        c.receive(claude::Kind::Done, L"x_project", L"a", nullptr, nowSeconds());
        run(p, eng, st, 0.4, sync);
        c.receive(claude::Kind::NeedsYou, L"Whiskerkey-vibecoding", L"b", nullptr, nowSeconds());
        p.triggerScroll(4.0f, st);
        run(p, eng, st, 0.5, [&] { sync(); eng.lastMouseMoveTime = nowSeconds(); });
        snap(p, st, L"English: bubbles + Wheel badge", L"", &c);
        l10n::useForTest(nullptr);
    }
    {   // Break reminder: the first one (OK / Later) waving, a later one with "I've rested" in English,
        // and "Enjoy your break" after OK
        breaks::Center c;
        double t0 = breaks::clock();
        c.begin(60, t0);
        c.logic = breaks::Logic(3600.0, t0 - 3601);   // worked an hour...
        c.logic.lastInput = t0;                       // ...without a break
        c.logic.tick(t0);
        CatPhysics p; InputEngine eng = feed();
        auto sync = [&] { p.wantsAttention = c.isWaving(breaks::clock()); };
        l10n::useForTest(L"en");
        run(p, eng, st, 0.75, sync);
        snap(p, st, L"English: first break reminder", L"", nullptr, &c);
        breaks::Center v;   // the preview: a later reminder, then "Enjoy your break" after OK
        v.begin(60, breaks::clock());
        CatPhysics q; InputEngine eng2 = feed();
        auto sync2 = [&] { q.wantsAttention = v.isWaving(breaks::clock()); };
        l10n::useForTest(L"zh-Hans");
        v.showPreview(breaks::clock());
        run(q, eng2, st, 0.5, sync2);
        snap(q, st, L"Chinese: later break reminder", L"", nullptr, &v);
        l10n::useForTest(L"en");
        v.tap(breaks::Button::Ok, breaks::clock());
        run(q, eng2, st, 0.5, sync2);
        snap(q, st, L"English: after OK", L"", nullptr, &v);
        l10n::useForTest(nullptr);
    }
    // Every other language: the alert bubbles with the scroll badge, and a later break reminder (its font, how the
    // text fits, the three buttons).
    for (const auto& choice : l10n::choices()) {
        const wchar_t* code = l10n::codeOf(choice.language);
        if (!code || std::wstring(code) == L"en" || std::wstring(code) == L"zh-Hans") continue;
        l10n::useForTest(code);
        {
            claude::Center c;
            CatPhysics p; InputEngine eng = feed();
            auto sync = [&] { c.step(nowSeconds()); };
            run(p, eng, st, 0.3, sync);
            c.receive(claude::Kind::Done, L"x_project", L"a", nullptr, nowSeconds());
            run(p, eng, st, 0.4, sync);
            c.receive(claude::Kind::NeedsYou, L"Whiskerkey-vibecoding", L"b", nullptr, nowSeconds());
            p.triggerScroll(4.0f, st);
            run(p, eng, st, 0.5, [&] { sync(); eng.lastMouseMoveTime = nowSeconds(); });
            snap(p, st, std::wstring(code) + L": bubbles + Wheel badge", L"", &c);
        }
        {
            breaks::Center v;
            v.begin(60, breaks::clock());
            CatPhysics q; InputEngine eng2 = feed();
            auto sync2 = [&] { q.wantsAttention = v.isWaving(breaks::clock()); };
            v.showPreview(breaks::clock());
            run(q, eng2, st, 0.5, sync2);
            snap(q, st, std::wstring(code) + L": break reminder", L"", nullptr, &v);
        }
    }
    l10n::useForTest(nullptr);
    {   // Mosquito (while you're away): the cat watches it circle, swats twice, and it leaves.
        // The mosquito counts its own steps, so wait on its age (a slow CI machine falls behind the clock).
        CatPhysics p; InputEngine eng = feed();
        eng.lastMouseMoveTime = nowSeconds();   // you just stepped away: the cat is awake
        auto runUntil = [&](std::function<bool()> done, double maxSeconds) {
            double end = nowSeconds() + maxSeconds;
            while (!done() && nowSeconds() < end) { p.step(1.0f / 60.0f, rect, eng, st); Sleep(16); }
        };
        p.summonMosquito();
        for (float age : { 2.0f, 2.95f, 3.95f }) {
            runUntil([&] { return p.mosquito.active && p.mosquito.age >= age; }, 30.0);
            snap(p, st, L"mosquito age " + std::to_wstring(age).substr(0, 4));
        }
        runUntil([&] { return !p.mosquito.active && p.mosquitoDisturb < 0.05f; }, 30.0);
        snap(p, st, L"mosquito gone");
    }
    {   // Grumpy tail: touched for 1 s (faster flicks), 2.7 s (flat ears, narrow eyes, anger mark, wider lashes),
        // then grumpy with the tail tucked away
        CatPhysics p; InputEngine eng = feed();
        eng.lastMouseMoveTime = nowSeconds() - 10;
        run(p, eng, st, 0.3, nullptr);
        double start = nowSeconds();
        p.demoGrumpyTail();
        run(p, eng, st, start + 1.0 - nowSeconds(), nullptr);
        snap(p, st, L"tail touched 1 s");
        run(p, eng, st, start + 2.7 - nowSeconds(), nullptr);
        snap(p, st, L"tail touched 2.7 s");
        double end = nowSeconds() + 6.0;
        while ((p.tailTuck < 1.0f || p.angerLevel < 0.98f) && nowSeconds() < end) { p.step(1.0f / 60.0f, rect, eng, st); Sleep(16); }
        snap(p, st, L"grumpy, tail tucked");
    }
    {   // Ball of yarn: rolling in, a bat, hooked back, the big bat
        CatPhysics p; InputEngine eng = feed();
        eng.lastMouseMoveTime = nowSeconds() - 10;
        run(p, eng, st, 0.3, nullptr);
        p.demoYarn();
        auto runUntilAge = [&](float age) {
            double end = nowSeconds() + 15.0;
            while (p.yarn.active && p.yarn.age < age && nowSeconds() < end) { p.step(1.0f / 60.0f, rect, eng, st); Sleep(16); }
        };
        for (float age : { 0.5f, 1.6f, 3.15f, 6.62f }) {
            runUntilAge(age);
            snap(p, st, L"yarn " + std::to_wstring(age).substr(0, 4) + L" s");
        }
    }
    for (CatCoatTheme coat : { CatCoatTheme::ClassicBlack, CatCoatTheme::Siamese, CatCoatTheme::Shorthair, CatCoatTheme::OrangeWhite }) {
        CatSettings cs = st; cs.coatTheme = coat;
        cs.eyeTheme = defaultEyeFor(coat);
        for (const PreviewPose& pose : groomingPoses()) {
            CatPhysics p;
            pose.set(p);
            snap(p, cs, std::wstring(L"grooming: ") + pose.name);
        }
    }
    {   // Waking up: stretch and yawn (black, Siamese, orange tabby)
        for (CatCoatTheme coat : { CatCoatTheme::ClassicBlack, CatCoatTheme::Siamese, CatCoatTheme::OrangeWhite }) {
            CatSettings cs = st; cs.coatTheme = coat;
            cs.eyeTheme = defaultEyeFor(coat);
            CatPhysics p; InputEngine eng = feed();
            eng.lastMouseMoveTime = nowSeconds() - 10;
            run(p, eng, cs, 0.2, nullptr);
            p.demoWakeUp();
            auto runUntil = [&](std::function<bool()> done) {
                double end = nowSeconds() + 10.0;
                while (!done() && nowSeconds() < end) { p.step(1.0f / 60.0f, rect, eng, cs); Sleep(16); }
            };
            if (coat == CatCoatTheme::ClassicBlack) {
                runUntil([&] { return p.stretchLevel > 0.97f; });
                snap(p, cs, L"wake-up: stretch");
            }
            runUntil([&] { return p.yawnLevel > 0.97f; });
            snap(p, cs, L"wake-up: yawn");
        }
    }
    {   // A password field: covering its eyes (every coat)
        for (CatCoatTheme coat : { CatCoatTheme::ClassicBlack, CatCoatTheme::Siamese, CatCoatTheme::Shorthair, CatCoatTheme::OrangeWhite }) {
            CatSettings cs = st; cs.coatTheme = coat;
            cs.eyeTheme = defaultEyeFor(coat);
            CatPhysics p; InputEngine eng = feed();
            run(p, eng, cs, 0.3, nullptr);
            p.passwordFocused = true;
            run(p, eng, cs, 1.4, nullptr);
            snap(p, cs, L"password: covers its eyes");
        }
    }

    const int cols = 4, labelH = 28;
    const int rows = (int)(frames.size() + cols - 1) / cols;
    Gdiplus::Bitmap sheet(cols * fw, rows * (fh + labelH), PixelFormat32bppARGB);
    Gdiplus::Graphics g(&sheet);
    g.Clear(Gdiplus::Color(255, 255, 255, 255));
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
    Gdiplus::FontFamily ff(L"Segoe UI");
    Gdiplus::Font font(&ff, 16.0f, Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
    Gdiplus::SolidBrush black(Gdiplus::Color(255, 0, 0, 0));
    for (size_t i = 0; i < frames.size(); ++i) {
        int x = (int)(i % cols) * fw, y = (int)(i / cols) * (fh + labelH);
        g.DrawString(frames[i].label.c_str(), -1, &font, Gdiplus::PointF((float)x + 6, (float)y + 4), &black);
        g.DrawImage(frames[i].bmp.get(), x, y + labelH, fw, fh);
    }
    CLSID png;
    bool ok = pngEncoder(png) && sheet.Save(outPath.c_str(), &png, nullptr) == Gdiplus::Ok;
    frames.clear();
    textcache::shutdownGdiplus(token);
    return ok ? 0 : 1;
}

// MARK: - Look preview (`--look-preview <file> <out.png>`)

look::Result readLookFile(const std::wstring& path);
void writeToCaller(const std::string& utf8);
std::optional<std::wstring> stringArgument(const wchar_t* flag);

/// The eight look-preview poses (the same as the Mac's LookPreview).
std::vector<PreviewPose> previewPoses() {
    auto rest = [](CatPhysics& p) {
        p.leftPaw.x.value = CatPhysics::LeftPawRest.x; p.leftPaw.y.value = CatPhysics::LeftPawRest.y;
        p.rightPaw.x.value = CatPhysics::RightPawRest.x; p.rightPaw.y.value = CatPhysics::RightPawRest.y;
    };
    auto key = [](PhysicalKey k) { return KeyboardLayout::canvasPointForKey(k); };
    return {
        { L"Sitting", [&](CatPhysics& p) { rest(p); } },
        { L"Typing, head turned", [&](CatPhysics& p) {
            Pt l = key(PhysicalKey::O), r = key(PhysicalKey::F);
            p.leftPaw.x.value = l.x; p.leftPaw.y.value = l.y; p.rightPaw.x.value = r.x; p.rightPaw.y.value = r.y;
            p.leftPawTyping = p.rightPawTyping = true;
            p.headYaw.value = 0.72f; p.headPitch.value = 0.6f; p.headTilt.value = 0.09f;
            p.eyeGaze.x.value = 0.65f; p.eyeGaze.y.value = 0.6f; } },
        { L"Using the mouse", [&](CatPhysics& p) {
            rest(p);
            p.leftPaw.x.value = CatPhysics::MouseBaseCenter.x + 2; p.leftPaw.y.value = CatPhysics::MouseBaseCenter.y - 3;
            p.leftPawOnMouse = true;
            p.bodyShiftX.value = -9; p.bodyTilt.value = -0.07f;
            p.headYaw.value = -0.88f; p.headPitch.value = -0.5f; p.headTilt.value = -0.11f;
            p.eyeGaze.x.value = -0.78f; p.eyeGaze.y.value = -0.5f; } },
        { L"Waving (pad side)", [&](CatPhysics& p) {
            rest(p); p.rightPaw.x.value = 214; p.rightPaw.y.value = 146; p.rightPawTyping = true; p.wantsAttention = true; } },
        { L"Covering its eyes", [&](CatPhysics& p) {
            p.coverLevel = 1; p.leftPawTyping = p.rightPawTyping = true;
            Pt l = p.coverPawPoint(true), r = p.coverPawPoint(false);
            p.leftPaw.x.value = l.x; p.leftPaw.y.value = l.y; p.rightPaw.x.value = r.x; p.rightPaw.y.value = r.y;
            p.headPitch.value = 0.22f; } },
        { L"Grumpy, tail tucking", [&](CatPhysics& p) { rest(p); p.angerLevel = 1; p.tailTuck = 0.45f; p.earFold.value = 0.6f; } },
        { L"Hind foot on a key", [&](CatPhysics& p) {
            Pt l = key(PhysicalKey::Space), r = key(PhysicalKey::W), f = key(PhysicalKey::LeftShift);
            p.leftPaw.x.value = l.x; p.leftPaw.y.value = l.y; p.rightPaw.x.value = r.x; p.rightPaw.y.value = r.y;
            p.leftPawTyping = p.rightPawTyping = true;
            p.hindFoot.x.value = f.x; p.hindFoot.y.value = f.y; p.hindFootActive.value = 1; p.headPitch.value = 0.5f; } },
        { L"Asleep", [&](CatPhysics& p) { rest(p); p.sleepiness = 1; p.headPitch.value = 0.35f; } },
    };
}

/// The look in eight poses on one picture (the same poses as the Mac's LookPreview), so whoever made it can see it
/// without installing it. Changes no settings.
int runLookPreview() {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring file, out;
    for (int i = 1; argv && i + 2 < argc; ++i) {
        if (wcscmp(argv[i], L"--look-preview") == 0) { file = argv[i + 1]; out = argv[i + 2]; }
    }
    if (argv) LocalFree(argv);
    if (file.empty() || out.empty()) {
        writeToCaller("usage: Whisku --look-preview <file.whiskulook> <out.png>\n");
        return 2;
    }
    look::Result r = readLookFile(file);
    if (!r.look) {
        int code = 0;
        writeToCaller(look::checkReport(r, code));
        if (code == 1) writeToCaller("REFUSED: the look has errors, so there is no picture\n");
        return code;
    }
    writeToCaller(look::problemLines(r.problems));
    auto paintHolder = std::make_unique<look::Paint>(*r.look);   // freed before GDI+ shuts down (its cached objects)
    const look::Paint& paint = *paintHolder;

    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
    CatSettings st;
    st.coatTheme = paint.baseCoat;
    st.eyeTheme = defaultEyeFor(paint.baseCoat);
    st.keyboardTheme = KeyboardTheme::ClassicMilk;
    st.showKeyBadges = st.showMouseBadges = false;

    const std::vector<PreviewPose> poses = previewPoses();

    // 4 across, 2 down, at twice the cat's size (the canvas's top 20 is empty room for bubbles).
    const float scale = 2.0f, cellW = 360, cellH = 300, labelH = 24, top = 40;
    const int cols = 4, rows = ((int)poses.size() + cols - 1) / cols;
    bool ok = false;
    {   // the sheet and everything drawn on it are gone before GDI+ shuts down
    Gdiplus::Bitmap sheet((INT)(cellW * cols * scale), (INT)((top + (cellH + labelH) * rows) * scale), PixelFormat32bppARGB);
    {
        Gdiplus::Graphics g(&sheet);
        g.Clear(Gdiplus::Color(255, 204, 209, 204));
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
        g.ScaleTransform(scale, scale);
        Gdiplus::FontFamily ff(L"Segoe UI");
        Gdiplus::Font titleFont(&ff, 17.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::Font font(&ff, 13.0f, Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
        Gdiplus::SolidBrush ink(Gdiplus::Color(255, 31, 31, 31));
        std::wstring title = L"Look \"" + utf8ToWide(r.look->name) + L"\" (base " + utf8ToWide(look::baseName(r.look->base)) + L")";
        g.DrawString(title.c_str(), -1, &titleFont, Gdiplus::PointF(14, 10), &ink);
        for (size_t i = 0; i < poses.size(); ++i) {
            const float x = (float)(i % cols) * cellW, y = top + (float)(i / cols) * (cellH + labelH);
            CatPhysics p;
            poses[i].set(p);
            Gdiplus::GraphicsState state = g.Save();
            g.TranslateTransform(x, y - 20);
            g.SetClip(Gdiplus::RectF(0, 20, cellW, cellH), Gdiplus::CombineModeIntersect);
            CatRenderer::draw(g, p, st, &paint);
            g.Restore(state);
            g.DrawString(poses[i].name, -1, &font, Gdiplus::PointF(x + 14, y + cellH), &ink);
        }
    }
    CLSID png;
    ok = pngEncoder(png) && sheet.Save(out.c_str(), &png, nullptr) == Gdiplus::Ok;
    }
    paintHolder.reset();
    textcache::shutdownGdiplus(token);
    if (!ok) { writeToCaller("error [file] can't write the picture\n"); return 2; }
    int n = WideCharToMultiByte(CP_UTF8, 0, out.c_str(), (int)out.size(), nullptr, 0, nullptr, nullptr);
    std::string outUtf8(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, out.c_str(), (int)out.size(), &outUtf8[0], n, nullptr, nullptr);
    writeToCaller("wrote " + outUtf8 + "\n");
    return 0;
}


// MARK: - GPU check (`--gpu-check <folder> [look files…]`)

/// Draws every look-preview pose with GDI+ and with the GPU (Direct3D 11) and compares them, as the Mac's --gpu-check:
/// first each body part's paint on its own (it must show in the same place both ways, so a small part that's missing or
/// misplaced fails), then each look given (and no look): a GPU frame that's almost blank, or with over 2% of its pixels
/// off by more than 32 of 255, fails. Writes gpu-check.txt and a side-by-side picture of each frame (GDI+ | GPU) into the folder. Skips (exit 0)
/// where Direct3D 11 can't start.
int runGpuCheck() {
    auto wideToUtf8 = [](const std::wstring& w) {
        int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string out(n > 0 ? n : 0, '\0');
        if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &out[0], n, nullptr, nullptr);
        return out;
    };
    auto writeLog = [](const wchar_t* path, const std::string& text) {
        FILE* f = nullptr;
        if (_wfopen_s(&f, path, L"wb") == 0 && f) { fwrite(text.data(), 1, text.size(), f); fclose(f); }
    };
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::wstring folder;
    std::vector<std::wstring> files = { L"" };   // "": no look
    for (int i = 1; argv && i < argc; ++i) {
        if (wcscmp(argv[i], L"--gpu-check") == 0 && i + 1 < argc) {
            folder = argv[i + 1];
            for (int k = i + 2; k < argc; ++k) if (wcsncmp(argv[k], L"--", 2) != 0) files.push_back(argv[k]);   // not the options
            break;
        }
    }
    if (argv) LocalFree(argv);
    if (folder.empty()) { writeToCaller("usage: Whisku --gpu-check <folder> [look files...]\n"); return 2; }
    CreateDirectoryW(folder.c_str(), nullptr);
    const std::wstring reportPath = folder + L"\\gpu-check.txt";
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
    std::string report;
    int failures = 0, frames = 0;
    double worst = 0;
    // `--cpu-pictures`: GDI+ with look paint from CPU pictures is checked against GDI+ (no GPU needed).
    const bool cpuMode = commandLineHasFlag(L"--cpu-pictures");
    if (!cpuMode && !GpuGraphics::available()) {
        report = "SKIP: Direct3D 11 can't start here: " + GpuGraphics::Device::shared().problem + "\n";
    } else {
        report = cpuMode ? std::string("Checking GDI+ with CPU pictures against GDI+\n") : "Adapter: " + GpuGraphics::Device::shared().adapter + "\n";
        auto gpu = cpuMode ? nullptr : std::make_unique<GpuGraphics>(GpuGraphics::Device::shared());
        const int W = 720, H = 640;
        std::vector<BYTE> a((size_t)W * H * 4), b((size_t)W * H * 4), a0(a.size()), b0(b.size());
        CLSID png;
        const bool canSave = pngEncoder(png);
        // The preview's poses, and grooming (the raised paw, the tongue, and the head bent further than anywhere else).
        auto poses = previewPoses();
        for (const auto& pose : groomingPoses()) poses.push_back(pose);
        bool stopped = false;   // the GPU stopped: nothing more to compare
        // One pose drawn both ways: GDI+ into ga, the GPU into gb (both W × H premultiplied BGRA). False: the GPU stopped.
        auto drawBoth = [&](const CatPhysics& p, const CatSettings& st, const look::Paint* paint, std::vector<BYTE>& ga, std::vector<BYTE>& gb) {
            std::fill(ga.begin(), ga.end(), 0);
            {
                look::cpu::forced() = false;   // GDI+ with paint as vectors: what the other way is checked against
                Gdiplus::Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, ga.data());
                Gdiplus::Graphics g(&bmp);
                g.Clear(Gdiplus::Color(0, 0, 0, 0));
                g.ScaleTransform((float)W / CatPhysics::CanvasWidth, (float)H / CatPhysics::CanvasHeight);
                CatRenderer::draw(g, p, st, paint);
            }
            std::fill(gb.begin(), gb.end(), 0);
            if (cpuMode) {   // the same GDI+, with paint from CPU pictures
                look::cpu::forced() = true;
                Gdiplus::Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, gb.data());
                Gdiplus::Graphics g(&bmp);
                g.Clear(Gdiplus::Color(0, 0, 0, 0));
                g.ScaleTransform((float)W / CatPhysics::CanvasWidth, (float)H / CatPhysics::CanvasHeight);
                CatRenderer::draw(g, p, st, paint);
                look::cpu::forced().reset();
                return true;
            }
            if (!gpu->begin(W, H)) return false;
            gpu->ScaleTransform((float)W / CatPhysics::CanvasWidth, (float)H / CatPhysics::CanvasHeight);
            CatRenderer::draw(*gpu, p, st, paint);
            return gpu->end(gb.data());
        };
        auto gpuStopped = [&] { report += "FAIL: the GPU " + GpuGraphics::Device::shared().problem + "\n"; ++failures; stopped = true; };
        CatSettings plain;   // the black cat, as the part looks' base
        plain.keyboardTheme = KeyboardTheme::ClassicMilk;
        plain.showKeyBadges = plain.showMouseBadges = false;
        plain.coatTheme = CatCoatTheme::ClassicBlack;
        plain.eyeTheme = defaultEyeFor(CatCoatTheme::ClassicBlack);

        // 1. Each body part on its own (as the Mac's check): where its paint shows (a frame with the look against one
        // without) must be the same place on the GPU as with GDI+, so even a small part that's missing or misplaced fails.
        {
            const look::Color red{ 0xD0, 0x30, 0x30, 255 };
            auto blob = [](double u0, double v0, double u1, double v1) {
                return std::vector<look::Point>{ { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } };
            };
            auto shape = [&](std::vector<look::Point> pts, double lineWidth) {
                look::Shape sh;
                sh.stroke = lineWidth > 0;
                sh.width = lineWidth;
                sh.color = red;
                sh.points = std::move(pts);
                sh.smooth = false;
                return sh;
            };
            std::vector<std::pair<std::string, look::Look>> partLooks;
            for (int k = 0; k < (int)look::Part::Count; ++k) {
                const look::Part part = (look::Part)k;
                // Not shown by today's drawing (as the Mac's LookPart.shownToday).
                if (part == look::Part::Back || part == look::Part::LeftHindFront || part == look::Part::LeftHindBack ||
                    part == look::Part::RightHindBack) continue;
                look::Look l;
                l.name = look::partName(part);
                l.parts[part] = { shape(part == look::Part::Head ? blob(15, 20, 85, 75)
                                        : look::kind(part) == look::Kind::Bending ? blob(5, -10, 95, 110) : blob(10, 10, 90, 70), 0) };
                partLooks.push_back({ l.name, l });
            }
            {   // Head lines just past the map's edges: GDI+ draws nothing there, so the GPU mustn't either.
                look::Look l;
                l.name = "head lines past the map";
                l.parts[look::Part::Head] = { shape({ { 10, -3 }, { 90, -3 } }, 3), shape({ { 10, 103 }, { 90, 103 } }, 3),
                                              shape({ { -3, 10 }, { -3, 90 } }, 3), shape({ { 103, 10 }, { 103, 90 } }, 3),
                                              shape({ { 20, -50 }, { 80, -48 } }, 12) };
                partLooks.push_back({ l.name, l });
            }
            {   // A dot of belly paint away from the arms and paws: the arms then fade in from the chest (fillArm's gradient).
                look::Look l;
                l.name = "belly dot";
                l.parts[look::Part::Belly] = { shape(blob(46, 30, 54, 38), 0) };
                partLooks.push_back({ l.name, l });
            }
            {   // The tucked hind paws show the belly's paint: a band low on the belly, mostly over the paws.
                look::Look l;
                l.name = "tucked paws";
                l.parts[look::Part::Belly] = { shape(blob(14, 86, 86, 106), 0) };
                partLooks.push_back({ l.name, l });
            }
            auto differs = [](const std::vector<BYTE>& x, const std::vector<BYTE>& y, size_t k) {
                for (int c = 0; c < 4; ++c) if (std::abs((int)x[k + c] - (int)y[k + c]) > 24) return true;
                return false;
            };
            double worstPart = 0;
            std::map<std::string, int> mostShown;   // the most paint pixels each part shows in any pose (GDI+)
            for (size_t i = 0; i < poses.size() && !stopped; ++i) {
                CatPhysics p0;
                poses[i].set(p0);
                if (!drawBoth(p0, plain, nullptr, a0, b0)) { gpuStopped(); break; }
                for (const auto& [name, l] : partLooks) {
                    look::Paint paint(l);
                    CatPhysics p;
                    poses[i].set(p);
                    if (!drawBoth(p, plain, &paint, a, b)) { gpuStopped(); break; }
                    int inG = 0, inD = 0, apart = 0;
                    for (size_t k = 0; k < a.size(); k += 4) {
                        const bool g = differs(a0, a, k), d = differs(b0, b, k);
                        inG += g; inD += d; apart += g != d;
                    }
                    ++frames;
                    mostShown[name] = std::max(mostShown[name], inG);
                    // Shown in this pose (40+ pixels with GDI+): at most 30% may be in different places (edges). Not shown:
                    // the GPU mustn't paint 40+ either. Barely shown (10–39, like legs mostly behind the body): the GPU must
                    // show at least a third as much, so a dropped part still fails.
                    const double share = inG >= 40 ? (double)apart / inG : 0;
                    worstPart = std::max(worstPart, share);
                    if ((inG >= 40 && share > 0.3) || (inG < 40 && inD >= 40) || (inG >= 10 && inG < 40 && inD * 3 < inG)) {
                        ++failures;
                        char line[256];
                        snprintf(line, sizeof line, "FAIL: %s paint, %s: GDI+ %d pixels, GPU %d, %.0f%% in different places (part-%d.png)\n",
                                 name.c_str(), wideToUtf8(poses[i].name).c_str(), inG, inD, share * 100, frames);
                        report += line;
                        if (canSave) {   // GDI+ | GPU | where the paint shows: red only with GDI+, blue only on the GPU, gray both
                            std::vector<BYTE> map(a.size(), 0);
                            for (size_t k = 0; k < a.size(); k += 4) {
                                const bool g = differs(a0, a, k), d = differs(b0, b, k);
                                if (!g && !d) continue;
                                map[k] = g && !d ? 0 : g && d ? 120 : 220;          // B
                                map[k + 1] = g && d ? 120 : 0;                       // G
                                map[k + 2] = g && !d ? 220 : g && d ? 120 : 0;      // R
                                map[k + 3] = 255;
                            }
                            Gdiplus::Bitmap left(W, H, W * 4, PixelFormat32bppPARGB, a.data()), mid(W, H, W * 4, PixelFormat32bppPARGB, b.data()),
                                right(W, H, W * 4, PixelFormat32bppPARGB, map.data());
                            Gdiplus::Bitmap three(W * 3, H, PixelFormat32bppARGB);
                            Gdiplus::Graphics pg(&three);
                            pg.Clear(Gdiplus::Color(255, 204, 209, 204));
                            pg.DrawImage(&left, 0, 0, W, H);
                            pg.DrawImage(&mid, W, 0, W, H);
                            Gdiplus::SolidBrush white(Gdiplus::Color(255, 255, 255, 255));
                            pg.FillRectangle(&white, W * 2, 0, W, H);
                            pg.DrawImage(&right, W * 2, 0, W, H);
                            const std::wstring out = folder + L"\\part-" + std::to_wstring(frames) + L".png";
                            three.Save(out.c_str(), &png, nullptr);
                            // The same GPU frame again, saving the pictures its non-solid brushes were painted into.
                            int k = 0;
                            if (gpu) gpu->onBrushPicture = [&](Gdiplus::Bitmap& bmp, float x0, float y0) {
                                const std::wstring f = folder + L"\\part-" + std::to_wstring(frames) + L"-brush-" + std::to_wstring(++k) + L".png";
                                bmp.Save(f.c_str(), &png, nullptr);
                                char at[160];
                                snprintf(at, sizeof at, "      part-%d-brush-%d.png: %ux%u at %.0f, %.0f\n", frames, k, bmp.GetWidth(), bmp.GetHeight(), x0, y0);
                                report += at;
                            };
                            CatPhysics again;
                            poses[i].set(again);
                            std::vector<BYTE> scratch(a.size()), scratchB(b.size());
                            drawBoth(again, plain, &paint, scratch, scratchB);
                            if (gpu) gpu->onBrushPicture = nullptr;
                            // That second GPU frame had the look's pictures made already (the first made them mid-frame).
                            Gdiplus::Bitmap second(W, H, W * 4, PixelFormat32bppPARGB, scratchB.data());
                            const std::wstring f2 = folder + L"\\part-" + std::to_wstring(frames) + L"-again.png";
                            second.Save(f2.c_str(), &png, nullptr);
                        }
                    }
                }
            }
            char line[256];
            snprintf(line, sizeof line, "  parts: %d looks x %d poses, at most %.0f%% of a part's paint in different places\n",
                     (int)partLooks.size(), (int)poses.size(), worstPart * 100);
            report += line;
            std::string unseen;   // under 10 pixels in every pose: can't be checked here (nobody sees them today either)
            for (const auto& [name, l] : partLooks)
                if (name != "head lines past the map" && mostShown[name] < 10) unseen += (unseen.empty() ? "" : ", ") + name;
            if (!unseen.empty()) report += "  not shown by any preview pose (so not checked): " + unseen + "\n";
        }

        // 2. Whole looks: the frames must match apart from edge smoothing and head lines.
        for (const std::wstring& file : files) {
            if (stopped) break;
            std::unique_ptr<look::Paint> paint;
            CatSettings st = plain;
            std::string name = "no look";
            if (!file.empty()) {
                look::Result r = readLookFile(file);
                if (!r.look) { report += "FAIL: can't read " + wideToUtf8(file) + "\n"; ++failures; continue; }
                paint = std::make_unique<look::Paint>(*r.look);
                st.coatTheme = paint->baseCoat;
                st.eyeTheme = defaultEyeFor(paint->baseCoat);
                name = wideToUtf8(file.substr(file.find_last_of(L"\\/") + 1));
            }
            for (size_t i = 0; i < poses.size(); ++i) {
                CatPhysics p;
                poses[i].set(p);
                if (!drawBoth(p, st, paint.get(), a, b)) { gpuStopped(); break; }
                int over = 0, painted = 0;
                for (size_t k = 0; k < a.size(); k += 4) {
                    if (b[k + 3]) ++painted;
                    int m = 0;
                    for (int c = 0; c < 4; ++c) m = std::max(m, std::abs((int)a[k + c] - (int)b[k + c]));
                    if (m > 32) ++over;
                }
                ++frames;
                const double share = 100.0 * over / (W * H);
                worst = std::max(worst, share);
                const bool fail = painted < W * H / 50 || share > 2.0;
                if (fail) ++failures;
                char line[256];
                snprintf(line, sizeof line, "%s %s, %s: %.2f%% of pixels differ by over 32%s\n", fail ? "FAIL:" : "ok:  ", name.c_str(),
                         wideToUtf8(poses[i].name).c_str(), share, painted < W * H / 50 ? " (GPU frame almost blank)" : "");
                report += line;
                if (canSave) {   // GDI+ | GPU, side by side
                    Gdiplus::Bitmap left(W, H, W * 4, PixelFormat32bppPARGB, a.data()), right(W, H, W * 4, PixelFormat32bppPARGB, b.data());
                    Gdiplus::Bitmap pair(W * 2, H, PixelFormat32bppARGB);
                    Gdiplus::Graphics pg(&pair);
                    pg.Clear(Gdiplus::Color(255, 204, 209, 204));
                    pg.DrawImage(&left, 0, 0, W, H);
                    pg.DrawImage(&right, W, 0, W, H);
                    std::wstring out = folder + L"\\" + std::to_wstring(frames) + L".png";
                    pair.Save(out.c_str(), &png, nullptr);
                }
            }
        }
        char sum[200];
        snprintf(sum, sizeof sum, "%s: %d frames, at most %.2f%% of pixels differ by over 32\n", failures ? "FAILED" : "PASS", frames, worst);
        report = sum + report;
        gpu.reset();
        look::cpu::forced().reset();
    }
    textcache::shutdownGdiplus(token);
    writeLog(reportPath.c_str(), report);
    writeToCaller(report);
    return failures ? 1 : 0;
}

// MARK: - Speed benchmark (`--bench-render`, `--bench-present`; nothing here runs in normal use)

namespace bench {

/// Scripted input for one scene, fed to the physics like the real input engine.
struct Script {
    InputEngine eng;
    int frame = 0;
    Script() { eng.externalFeed = true; eng.lastCursorPos = { 0, 0 }; }
};

const PhysicalKey typedKeys[] = {
    PhysicalKey::T, PhysicalKey::H, PhysicalKey::E, PhysicalKey::Space, PhysicalKey::Q, PhysicalKey::U, PhysicalKey::I,
    PhysicalKey::C, PhysicalKey::K, PhysicalKey::Space, PhysicalKey::B, PhysicalKey::R, PhysicalKey::O, PhysicalKey::W,
    PhysicalKey::N, PhysicalKey::Space, PhysicalKey::F, PhysicalKey::O, PhysicalKey::X, PhysicalKey::Enter };

/// Awake, nobody typing: the last input was 5 s ago.
void awakeIdle(Script& s, CatPhysics&, const CatSettings&) {
    s.eng.activeKeys.clear();
    s.eng.pressedOrder.clear();
    s.eng.lastKeyActivityTime = nowSeconds() - 5.0;
}

/// About 400 keys a minute: a new key every 9 frames, held for 6.
void typing(Script& s, CatPhysics& p, const CatSettings& st) {
    const int n = (int)(sizeof(typedKeys) / sizeof(typedKeys[0]));
    PhysicalKey key = typedKeys[(s.frame / 9) % n];
    s.eng.activeKeys.clear();
    s.eng.pressedOrder.clear();
    if (s.frame % 9 < 6) { s.eng.activeKeys.insert(key); s.eng.pressedOrder.push_back(key); }
    if (s.frame % 9 == 0) { s.eng.lastKeyActivityTime = nowSeconds(); p.triggerKeyDown(key, st); }
}

/// No input since the program started. The cat's clock starts at 0, so this scene runs last and first waits in real
/// time: it dozes off after DozeDelay and is fully asleep about 35 s later (see `realTimeUntil`).
void asleep(Script& s, CatPhysics&, const CatSettings&) {
    s.eng.activeKeys.clear();
    s.eng.pressedOrder.clear();
    s.eng.lastKeyActivityTime = s.eng.lastMouseMoveTime = 0.001;
}

struct Scene {
    const char* name;
    void (*drive)(Script&, CatPhysics&, const CatSettings&);
    bool friendCat = false;
    bool claudeBubbles = false;
    double realTimeUntil = 0.0;   // step in real time until the clock reads this (the cat's clock starts at 0)
};

const Scene scenes[] = {
    { "awake, idle", awakeIdle },
    { "typing", typing },
    { "Claude bubbles", awakeIdle, false, true },
    { "friend's cat", awakeIdle, true },
    { "asleep", asleep, false, false, CatPhysics::DozeDelay + 40.0 },
};

int intArgument(const wchar_t* name, int value) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; argv && i + 1 < argc; ++i) {
        if (_wcsicmp(argv[i], name) == 0) { long n = wcstol(argv[i + 1], nullptr, 10); if (n > 0) value = (int)n; }
    }
    if (argv) LocalFree(argv);
    return value;
}

/// The settings every run uses (the defaults), and the friend's look.
CatSettings fixedSettings() { return CatSettings(); }
CatSettings friendSettings() {
    CatSettings fs;
    fs.coatTheme = CatCoatTheme::Siamese;
    fs.keyboardTheme = KeyboardTheme::MidnightHacker;
    fs.eyeTheme = EyeColorTheme::SiameseBlue;
    fs.showKeyBadges = false;
    return fs;
}

/// A top-down 32-bit DIB, like the cat window's own buffer.
struct Buffer {
    HDC dc = nullptr; HBITMAP bmp = nullptr; HGDIOBJ old = nullptr; void* bits = nullptr;
    Buffer(int w, int h) {
        HDC screen = GetDC(nullptr);
        dc = CreateCompatibleDC(screen);
        ReleaseDC(nullptr, screen);
        BITMAPINFO bmi = {};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = w;
        bmi.bmiHeader.biHeight = -h;
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        bmp = CreateDIBSection(dc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp) old = SelectObject(dc, bmp);
    }
    ~Buffer() { if (old) SelectObject(dc, old); if (bmp) DeleteObject(bmp); if (dc) DeleteDC(dc); }
};

/// `--look <file>`: the user's cat wears this look (for measuring what a look costs); a friend's cat never does.
const look::Paint* benchLook = nullptr;

/// How long the last frame drawn by the GPU waited for it to come back (ms; 0 for GDI+): the rest was the CPU's work.
double lastFrameWaitMs = 0;

/// `--vs-gdiplus`: "before" draws with GDI+ and "now" with the GPU (benchWay says which this frame).
bool gpuVsGdiplus = false;
int benchWay = 0;
/// `--three-ways`: GDI+ (0), GDI+ with look paint from CPU pictures (1) and the GPU (2) take turns.
bool threeWays = false;
std::unique_ptr<GpuGraphics> benchGpu;   // freed before GDI+ shuts down
GpuGraphics* benchCanvas() {
    if (!gpuVsGdiplus) return gpuCanvas();
    if (benchWay != (threeWays ? 2 : 1) || !GpuGraphics::available()) return nullptr;
    if (!benchGpu) benchGpu = std::make_unique<GpuGraphics>(GpuGraphics::Device::shared());
    return benchGpu.get();
}

/// Draws one frame exactly as tickAndRender / renderFriendCat do.
void drawFrame(Buffer& buf, int w, int h, const CatPhysics& p, const CatSettings& st, const Scene& scene,
               const claude::Center& bubbles) {
    if (threeWays) look::cpu::forced() = benchWay == 1;   // GDI+ (0) with paint as vectors, (1) from CPU pictures
    GpuGraphics* gpu = benchCanvas();
    if (gpu && gpu->begin(w, h)) {   // WHISKU_GPU=1: the GPU, read back into the buffer (as the window does)
        gpu->ScaleTransform((float)w / CatPhysics::CanvasWidth, (float)h / CatPhysics::CanvasHeight);
        CatRenderer::draw(*gpu, p, st, scene.friendCat ? nullptr : benchLook);
        if (scene.friendCat) drawFriendLabel(*gpu, L"Mochi · online", false);
        if (scene.claudeBubbles) bubbles.draw(*gpu, nowSeconds());
        const bool drawn = gpu->end(buf.bits);
        lastFrameWaitMs = gpu->lastWaitMs;
        textcache::dropLoose();
        if (drawn) return;
    }
    lastFrameWaitMs = 0;
    Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(buf.bits));
    Gdiplus::Graphics g(&bmp);
    g.Clear(Gdiplus::Color(0, 0, 0, 0));
    g.ScaleTransform((float)w / CatPhysics::CanvasWidth, (float)h / CatPhysics::CanvasHeight);
    CatRenderer::draw(g, p, st, scene.friendCat ? nullptr : benchLook);
    if (scene.friendCat) drawFriendLabel(g, L"Mochi · online", false);
    if (scene.claudeBubbles) bubbles.draw(g, nowSeconds());
    textcache::dropLoose();   // fonts made with the cache off are freed with each frame, as they used to be
}

// CPU use is the measured time of the work itself (QueryPerformanceCounter): Windows charges a thread's CPU time
// only at timer ticks (15.6 ms), too coarse for frames that sleep between ticks. The work is single-threaded and
// never waits, so the two only differ when Windows interrupts it.

void writeLog(const wchar_t* path, const std::string& log) {
    FILE* f = nullptr;
    if (_wfopen_s(&f, path, L"wb") == 0 && f) { fwrite(log.data(), 1, log.size(), f); fclose(f); }
}

std::string line(const char* fmt, ...) {
    char buf[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    return std::string(buf) + "\n";
}

/// `Whisku.exe --bench-render [--frames N] [--scale 1|2]`: draws fixed scenes offscreen with the cat window's own
/// code (at 2x unless asked), paced at 60 frames a second, and writes the time per frame to whisku-bench-render.txt (~2 minutes).
/// Each scene is drawn two ways in turns, 60 frames at a time, so both see the same machine at the same moment:
/// "before" draws the keyboard in full and sets text up every frame (as v1.5.0 did), "now" is this build.
/// `--vs-gdiplus`: "before" is GDI+ and "now" the GPU (Direct3D 11, read back as the window does), both wearing the look.
int runRender() {
    const int frames = intArgument(L"--frames", 600);
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
    l10n::useForTest(L"en");
    const int scale = std::min(2, intArgument(L"--scale", 2));
    const int w = (int)(CatPhysics::CanvasWidth * scale), h = (int)(CatPhysics::CanvasHeight * scale);
    const RECT rect = { 600, 300, 600 + w, 300 + h };
    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    auto ms = [&](LARGE_INTEGER a, LARGE_INTEGER b) { return (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)freq.QuadPart; };

    std::string log = line("Whisku render benchmark: Windows, %dx%d px (%dx), %d frames per scene each way, paced at 60 fps", w, h, scale, frames);
    threeWays = commandLineHasFlag(L"--three-ways");
    gpuVsGdiplus = threeWays || commandLineHasFlag(L"--vs-gdiplus");
    const int ways = threeWays ? 3 : 2;
    auto wayName = [&](int way) -> const char* {
        static const char* three[] = { "GDI+", "pictures", "GPU" };
        return threeWays ? three[way] : gpuVsGdiplus ? (way == 0 ? "GDI+" : "GPU") : (way == 0 ? "before" : "now");
    };
    if (gpuVsGdiplus) {
        if (!GpuGraphics::available()) {
            writeLog(L"whisku-bench-render.txt", log + "The GPU can't start: " + GpuGraphics::Device::shared().problem + "\n");
            textcache::shutdownGdiplus(token);
            return 1;
        }
        log += "GPU: " + GpuGraphics::Device::shared().adapter + "\n";
    }
    // `--look <file>`: "before" is this build without the look, "now" the same with it, taking turns every second,
    // so a busy machine slows both alike and the difference is what the look costs.
    std::unique_ptr<look::Paint> lookPaint;
    if (auto lookFile = stringArgument(L"--look")) {
        look::Result r = readLookFile(*lookFile);
        if (!r.look) { writeLog(L"whisku-bench-render.txt", log + "The look can't be used:\n" + look::problemLines(r.problems)); return 1; }
        lookPaint = std::make_unique<look::Paint>(*r.look);
        if (threeWays) log += "GDI+ = paint as vectors (the old way), pictures = GDI+ with paint from CPU pictures (the default), GPU = Direct3D; all wearing the look \"" + r.look->name + "\" (base " + look::baseName(r.look->base) + ")\n";
        else if (gpuVsGdiplus) log += "before = GDI+, now = the GPU, both wearing the look \"" + r.look->name + "\" (base " + look::baseName(r.look->base) + ")\n";
        else log += "before = this build, no look; now = wearing the look \"" + r.look->name + "\" (base " + look::baseName(r.look->base) + ")\n";
    } else if (gpuVsGdiplus) {
        log += threeWays ? "GDI+, pictures (CPU pictures for paint) and GPU, no look\n" : "before = GDI+, now = the GPU, no look\n";
    } else {
        log += "before = keyboard drawn in full, text set up every frame (as v1.5.0); now = this build\n";
    }
    log += line("%-16s%-9s%-16s%-8s%-8s%-9s%-15s%-13s%s", "scene", "way", "draw ms median", "p95", "mean", "step ms", "CPU at 60 fps", "fps reached",
                "of which waiting for the GPU, median");
    {
        Buffer buf(w, h);
        if (!buf.bits) { writeLog(L"whisku-bench-render.txt", log + "Could not make a drawing buffer\n"); return 1; }
        if (gpuVsGdiplus && lookPaint) {   // the GPU's first frame with the look also makes its pictures
            CatPhysics p;
            const CatSettings st = fixedSettings();
            const Scene& scene = scenes[0];
            claude::Center none;
            for (int way = 0; way < ways; ++way) {
                benchWay = way;
                benchLook = lookPaint.get();
                LARGE_INTEGER t0, t1;
                QueryPerformanceCounter(&t0);
                drawFrame(buf, w, h, p, st, scene, none);
                QueryPerformanceCounter(&t1);
                log += line("first frame wearing the look: %s %.1f ms%s", wayName(way), ms(t0, t1),
                            way == 0 ? "" : " (includes making its pictures)");
            }
            benchWay = 0;
            benchLook = nullptr;
        }
        // `--scene <name>`: only that scene (huge looks drawn the old way can take seconds a frame).
        const auto onlyScene = stringArgument(L"--scene");
        for (const Scene& scene : scenes) {
            if (onlyScene) {
                const std::string name = scene.name;
                if (std::wstring(name.begin(), name.end()) != *onlyScene) continue;
            }
            const CatSettings st = scene.friendCat ? friendSettings() : fixedSettings();
            CatPhysics p;
            Script s;
            claude::Center bubbles;
            if (scene.claudeBubbles) {
                bubbles.receive(claude::Kind::Done, L"whisku-site", L"bench-1", nullptr, nowSeconds());
                bubbles.receive(claude::Kind::NeedsYou, L"x_project", L"bench-2", nullptr, nowSeconds());
            }
            auto prepare = [&] {
                scene.drive(s, p, st);
                if (scene.claudeBubbles) {
                    bubbles.step(nowSeconds());
                    p.wantsAttention = bubbles.needsAttention();
                    p.bubblesShowing = !bubbles.alerts.empty();
                }
            };
            // The cat's clock is the real one, so frames are paced like the app's (60 a second): otherwise faster
            // drawing would also change the scene (key glows fade by time).
            double next = nowSeconds();
            auto pace = [&] {
                next += FRAME_INTERVAL;
                double wait = next - nowSeconds();
                if (wait > 0.0) MsgWaitForMultipleObjectsEx(0, nullptr, (DWORD)(wait * 1000.0), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                else if (wait < -0.25) next = nowSeconds();
            };
            while (nowSeconds() < scene.realTimeUntil) { prepare(); p.step(1.0f / 60.0f, rect, s.eng, st); Sleep(16); ++s.frame; }
            next = nowSeconds();
            const int warmup = intArgument(L"--warmup", 120);   // fewer for huge looks drawn the old way
            for (int i = 0; i < warmup; ++i, ++s.frame) {
                if (gpuVsGdiplus) { benchWay = (i / std::max(1, warmup / (2 * ways))) % ways; benchLook = lookPaint.get(); }
                prepare(); p.step(1.0f / 60.0f, rect, s.eng, st); drawFrame(buf, w, h, p, st, scene, bubbles); pace();
            }
            std::vector<double> draw[3], step[3], waits[3];
            double seconds[3] = { 0.0, 0.0, 0.0 };
            for (int i = 0; i < frames * ways; ++i, ++s.frame) {
                const int way = (i / 60) % ways;   // before / now, or the three ways
                CatRenderer::useSavedKeyboard = lookPaint || gpuVsGdiplus || way == 1;
                textcache::useCache = lookPaint || gpuVsGdiplus || way == 1;
                benchLook = way == 1 || gpuVsGdiplus ? lookPaint.get() : nullptr;
                benchWay = way;
                const double f0 = nowSeconds();
                LARGE_INTEGER t0, t1, t2;
                QueryPerformanceCounter(&t0);
                prepare();
                p.step(1.0f / 60.0f, rect, s.eng, st);
                QueryPerformanceCounter(&t1);
                drawFrame(buf, w, h, p, st, scene, bubbles);
                QueryPerformanceCounter(&t2);
                step[way].push_back(ms(t0, t1));
                draw[way].push_back(ms(t1, t2));
                waits[way].push_back(lastFrameWaitMs);
                pace();
                seconds[way] += nowSeconds() - f0;
            }
            CatRenderer::useSavedKeyboard = true;
            textcache::useCache = true;
            benchLook = nullptr;
            for (int way = 0; way < ways; ++way) {
                auto mean = [](const std::vector<double>& v) { double t = 0; for (double x : v) t += x; return v.empty() ? 0.0 : t / v.size(); };
                std::vector<double>& d = draw[way];
                const double drawMean = mean(d), stepMean = mean(step[way]);
                const double cpuMsPerFrame = drawMean + stepMean;
                std::sort(d.begin(), d.end());
                auto pct = [&](double q) { return d.empty() ? 0.0 : d[std::min(d.size() - 1, (size_t)((d.size() - 1) * q + 0.5))]; };
                char cpu[16];
                snprintf(cpu, sizeof(cpu), "%.1f%%", cpuMsPerFrame * 60.0 / 1000.0 * 100.0);
                std::vector<double>& wv = waits[way];
                std::sort(wv.begin(), wv.end());
                const double waitMedian = wv.empty() ? 0.0 : wv[wv.size() / 2];
                char fps[16];
                snprintf(fps, sizeof fps, "%.0f", seconds[way] > 0 ? d.size() / seconds[way] : 0.0);
                log += line("%-16s%-9s%-16.2f%-8.2f%-8.2f%-9.2f%-15s%-13s%.2f", scene.name, wayName(way),
                            pct(0.5), pct(0.95), drawMean, stepMean, cpu, fps, waitMedian);
            }
            writeLog(L"whisku-bench-render.txt", log + "(still running)\n");   // a run cut short keeps what it measured
        }
    }
    if (gpuVsGdiplus && !GpuGraphics::available())
        log += "WARNING: the GPU stopped during the run (" + GpuGraphics::Device::shared().problem + "); \"now\" frames after that were GDI+\n";
    {
        PROCESS_MEMORY_COUNTERS mem = {};
        mem.cb = sizeof mem;
        if (K32GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof mem))
            log += line("Memory: peak working set %.0f MB, peak private %.0f MB (the whole run)", mem.PeakWorkingSetSize / 1048576.0,
                        mem.PeakPagefileUsage / 1048576.0);
    }
    log += "CPU at 60 fps = measured time per frame (moving + drawing) x 60, as a share of one core.\n";
    log += "Sending frames to the screen is extra: see --bench-present.\n";
    writeLog(L"whisku-bench-render.txt", log);
    l10n::useForTest(nullptr);
    benchLook = nullptr;
    benchWay = 0;
    gpuVsGdiplus = false;
    threeWays = false;
    look::cpu::forced().reset();
    lookPaint.reset();   // its GDI+ objects can't outlive GDI+
    benchGpu.reset();
    textcache::shutdownGdiplus(token);
    return 0;
}

/// `Whisku.exe --bench-present [--seconds N]`: shows a test cat window and writes the time this process spends
/// on each frame, including sending it to the screen (UpdateLayeredWindow), to whisku-bench-present.txt. Frames
/// are paced like the app's own loop. Desktop Window Manager's work isn't counted.
int runPresent() {
    const double seconds = intArgument(L"--seconds", 10);
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
    // `--look <file>`: the cat wears it (the drawing way comes from WHISKU_GPU / WHISKU_CPU_PICTURES=0, as in the app).
    std::unique_ptr<look::Paint> lookPaint;
    if (auto lookFile = stringArgument(L"--look")) {
        look::Result r = readLookFile(*lookFile);
        if (r.look) lookPaint = std::make_unique<look::Paint>(*r.look);
    }
    benchLook = lookPaint.get();
    l10n::useForTest(L"en");
    HINSTANCE inst = GetModuleHandleW(nullptr);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcW;
    wc.hInstance = inst;
    wc.lpszClassName = L"WhiskuBenchWindow";
    RegisterClassExW(&wc);
    const UINT dpi = GetDpiForSystem();
    const int w = MulDiv((int)CatPhysics::CanvasWidth, dpi, 96), h = MulDiv((int)CatPhysics::CanvasHeight, dpi, 96);
    const RECT rect = { 40, 40, 40 + w, 40 + h };
    HWND hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                                wc.lpszClassName, L"", WS_POPUP, rect.left, rect.top, w, h, nullptr, nullptr, inst, nullptr);
    std::string log = line("Whisku frame-sending benchmark: Windows, a %dx%d px window (%u dpi), 60 fps, %d s per phase", w, h, dpi, (int)seconds);
    log += "(Measured time of this process's work per frame; Desktop Window Manager's work isn't counted.)\n";
    if (!hwnd) { writeLog(L"whisku-bench-present.txt", log + "Could not make a window\n"); return 1; }
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    {
        Buffer buf(w, h);
        const CatSettings st = fixedSettings();
        claude::Center noBubbles;
        CatPhysics p;
        Script s;
        struct Phase { const char* name; bool draws; bool cat; };
        const Phase phases[] = { { "frame loop only, nothing sent", false, false },
                                 { "blank frame each tick", true, false },
                                 { "cat (awake, idle)", true, true } };
        for (const Phase& phase : phases) {
            double phaseStart = nowSeconds(), next = phaseStart + FRAME_INTERVAL, work = 0.0;
            bool measuring = false;
            int sent = 0, tick = 0, ticks = 0;
            while (true) {
                double now = nowSeconds();
                if (next > now) MsgWaitForMultipleObjectsEx(0, nullptr, (DWORD)((next - now) * 1000.0), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
                MSG msg;
                while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
                now = nowSeconds();
                if (now < next) continue;
                next = (now - next < FRAME_INTERVAL) ? next + FRAME_INTERVAL : now + FRAME_INTERVAL;
                ++tick;
                ++ticks;
                const double workStart = nowSeconds();
                if (phase.cat) {
                    awakeIdle(s, p, st);
                    p.step(1.0f / 60.0f, rect, s.eng, st);
                    drawFrame(buf, w, h, p, st, scenes[0], noBubbles);
                } else if (phase.draws) {
                    Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, static_cast<BYTE*>(buf.bits));
                    Gdiplus::Graphics g(&bmp);
                    g.Clear(Gdiplus::Color(0, 0, 0, 0));
                    Gdiplus::SolidBrush dot(Gdiplus::Color(128, 0, 0, 0));
                    g.FillRectangle(&dot, w / 2 + tick % 20, h - 20, 2, 2);
                }
                if (phase.draws) {
                    POINT dst = { rect.left, rect.top }, src = { 0, 0 };
                    SIZE size = { w, h };
                    BLENDFUNCTION blend = { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
                    HDC screen = GetDC(nullptr);
                    UpdateLayeredWindow(hwnd, screen, &dst, &size, buf.dc, &src, 0, &blend, ULW_ALPHA);
                    ReleaseDC(nullptr, screen);
                    ++sent;
                }
                work += nowSeconds() - workStart;
                const double elapsed = now - phaseStart;
                if (!measuring && elapsed >= 1.0) {   // one second to settle, then measure
                    measuring = true;
                    work = 0.0;
                    sent = 0;
                    ticks = 0;
                    phaseStart = now;
                } else if (measuring && elapsed >= seconds) {
                    if (phase.draws) {
                        log += line("%s: %.1f%% of one core, %.2f ms per frame, %.0f fps (%d frames)", phase.name,
                                    work / elapsed * 100.0, sent > 0 ? work * 1000.0 / sent : 0.0, sent / elapsed, sent);
                    } else {
                        log += line("%s: %.1f%% of one core, %.0f ticks a second (%d ticks)", phase.name,
                                    work / elapsed * 100.0, ticks / elapsed, ticks);
                    }
                    break;
                }
            }
        }
    }
    DestroyWindow(hwnd);
    if (lookPaint) log += "Wearing the look \"" + lookPaint->look().name + "\"\n";
    benchLook = nullptr;
    lookPaint.reset();   // its GDI+ objects can't outlive GDI+
    writeLog(L"whisku-bench-present.txt", log);
    l10n::useForTest(nullptr);
    textcache::shutdownGdiplus(token);
    return 0;
}

}  // namespace bench

// MARK: - Look files (`--look-check`, `--look-selftest`; rules in docs/look-format.md)

/// The value after `flag` on the command line, if there is one.
std::optional<std::wstring> stringArgument(const wchar_t* flag) {
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    std::optional<std::wstring> value;
    for (int i = 1; argv && i + 1 < argc; ++i) {
        if (wcscmp(argv[i], flag) == 0) { value = argv[i + 1]; break; }
    }
    if (argv) LocalFree(argv);
    return value;
}

/// A whole file, or nothing if it can't be read or is bigger than `maxBytes` (then `size` says how big).
std::optional<std::string> readSmallFile(const std::wstring& path, uint64_t maxBytes, uint64_t& size) {
    size = 0;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return std::nullopt;   // also a folder
    LARGE_INTEGER li{};
    if (!GetFileSizeEx(f, &li)) { CloseHandle(f); return std::nullopt; }
    size = (uint64_t)li.QuadPart;
    if (size > maxBytes) { CloseHandle(f); return std::nullopt; }
    std::string bytes((size_t)size, '\0');
    DWORD read = 0;
    BOOL ok = bytes.empty() ? TRUE : ReadFile(f, bytes.data(), (DWORD)bytes.size(), &read, nullptr);
    CloseHandle(f);
    if (!ok || read != bytes.size()) return std::nullopt;
    return bytes;
}

/// Reads and checks a look file. The size is checked before reading, so a huge file is never loaded.
look::Result readLookFile(const std::wstring& path) {
    uint64_t size = 0;
    auto bytes = readSmallFile(path, look::MaxFileBytes, size);
    if (!bytes) {
        if (size > look::MaxFileBytes) {
            look::Result r;
            r.problems.push_back(look::tooBig(size));
            return r;
        }
        return look::cantRead();
    }
    return look::check(*bytes);
}

/// Text for whoever ran Whisku.exe from a command line: the pipe or file it reads, else its console.
/// (Whisku is a GUI app, so it has no console of its own.)
void writeToCaller(const std::string& utf8) {
    HANDLE out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) {
            out = CreateFileW(L"CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        }
    }
    if (!out || out == INVALID_HANDLE_VALUE) return;
    DWORD mode = 0, written = 0;
    if (GetConsoleMode(out, &mode)) {
        std::wstring w = utf8ToWide(utf8);
        WriteConsoleW(out, w.c_str(), (DWORD)w.size(), &written, nullptr);
    } else {
        WriteFile(out, utf8.data(), (DWORD)utf8.size(), &written, nullptr);
    }
}

/// `Whisku.exe --look-check <file>`: is this look file OK? Exit code 0 = it loads, 1 = refused, 2 = can't read.
int runLookCheck() {
    auto path = stringArgument(L"--look-check");
    if (!path) {
        writeToCaller("usage: Whisku --look-check <file.whiskulook>\n");
        return 2;
    }
    int code = 0;
    writeToCaller(look::checkReport(readLookFile(*path), code));
    return code;
}

/// The looks folder (Import..., the list) in a scratch folder, never the real one: the same cases as the Mac's
/// `--look-library-selftest`. Adds to `failures`.
std::string lookLibrarySelfTest(const std::wstring& fixtures, int& failures) {
    std::string log;
    auto expect = [&](bool ok, const std::string& what) {
        log += (ok ? "PASS  " : "FAIL  ") + what + "\n";
        if (!ok) ++failures;
    };
    wchar_t tmp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tmp);
    const std::wstring scratch = std::wstring(tmp) + L"whisku-look-library-test-" + std::to_wstring(GetCurrentProcessId());
    const std::wstring dir = scratch + L"\\Looks", other = scratch + L"\\other";
    CreateDirectoryW(scratch.c_str(), nullptr);
    CreateDirectoryW(dir.c_str(), nullptr);
    CreateDirectoryW(other.c_str(), nullptr);
    looks::testFolder() = dir;
    std::vector<look::Problem> problems;
    auto names = [] { std::string s; for (const auto& e : looks::entries()) { if (!s.empty()) s += ", "; s += e.name; } return s; };

    std::wstring a = looks::importFile(fixtures + L"\\ok-mochi.whiskulook", problems);
    expect(a == L"ok-mochi.whiskulook" && looks::entries().size() == 1 && looks::entries()[0].name == "Mochi",
           "Import copies a look into the folder and lists it by its name");
    std::wstring again = looks::importFile(fixtures + L"\\ok-mochi.whiskulook", problems);
    expect(again == a && looks::entries().size() == 1, "importing the same file again doesn't make a copy");
    looks::importFile(fixtures + L"\\ok-minimal.whiskulook", problems);
    expect(names() == "Mochi, Plain", "the list is sorted by name (" + names() + ")");
    CopyFileW((fixtures + L"\\ok-everything.whiskulook").c_str(), (other + L"\\ok-mochi.whiskulook").c_str(), FALSE);
    std::wstring second = looks::importFile(other + L"\\ok-mochi.whiskulook", problems);
    expect(second == L"ok-mochi 2.whiskulook" && looks::entries().size() == 3, "a different file with a taken name gets \" 2\"");
    problems.clear();
    std::wstring bad = looks::importFile(fixtures + L"\\bad-several.whiskulook", problems);
    expect(bad.empty() && problems.size() == 4 && looks::entries().size() == 3, "a look with errors is refused, with every error");
    CopyFileW((fixtures + L"\\bad-json-nan.whiskulook").c_str(), (dir + L"\\broken.whiskulook").c_str(), FALSE);
    CopyFileW((fixtures + L"\\ok-minimal.whiskulook").c_str(), (dir + L"\\notes.txt").c_str(), FALSE);
    looks::reload();
    expect(looks::entries().size() == 3, "broken files and other files in the folder aren't listed");

    // Settings > Cat's color row writes into the look's file and keeps everything else in it.
    auto json = [&](const std::wstring& file) {
        uint64_t size = 0;
        auto bytes = readSmallFile(dir + L"\\" + file, look::MaxFileBytes, size);
        look::Value v;
        look::Failure failure;
        if (!bytes || !look::Reader(*bytes).parse(v, failure)) v = look::Value();
        return v;
    };
    auto without = [](look::Value v, const std::string& key) {
        for (size_t i = 0; i < v.keys.size(); ++i) if (v.keys[i] == key) { v.keys.erase(v.keys.begin() + i); v.items.erase(v.items.begin() + i); break; }
        return look::jsonCompact(v);
    };
    auto rest = [&](const std::wstring& file) { return without(json(file), "colors"); };
    auto colors = [&](const std::wstring& file, const std::string& key) {
        look::Value v = json(file);
        const look::Value* c = v.get("colors");
        return c && c->type == look::Value::Object ? without(*c, key) : std::string();
    };
    auto color = [](uint32_t hex) { return look::Color{ (uint8_t)(hex >> 24), (uint8_t)(hex >> 16), (uint8_t)(hex >> 8), (uint8_t)hex }; };
    auto colorOf = [](const std::wstring& file, look::ColorKey key) -> std::string {
        const look::Look* l = looks::find(file);
        if (!l) return "no look";
        auto it = l->colors.find(key);
        return it == l->colors.end() ? "" : look::colorHex(it->second);
    };
    const std::wstring mochi = L"ok-mochi.whiskulook", everything = L"ok-mochi 2.whiskulook", plain = L"ok-minimal.whiskulook";
    const std::string mochiBefore = look::jsonCompact(json(mochi)), mochiRest = rest(mochi), mochiColors = colors(mochi, "mouth");
    const look::Color rose = color(0xC97C7CFF);
    expect(looks::setColor(look::ColorKey::Mouth, rose, mochi) && colorOf(mochi, look::ColorKey::Mouth) == "#C97C7C" && rest(mochi) == mochiRest
           && colors(mochi, "mouth") == mochiColors && looks::entries().size() == 3, "a color set in a look's file keeps the rest of it");
    expect(looks::setColor(look::ColorKey::Mouth, std::nullopt, mochi) && colorOf(mochi, look::ColorKey::Mouth).empty()
           && look::jsonCompact(json(mochi)) == mochiBefore, "taking the color out again gives back the same look");
    const std::string everythingRest = rest(everything), everythingColors = colors(everything, "nose");
    expect(looks::setColor(look::ColorKey::Nose, color(0x2A252280), everything) && colorOf(everything, look::ColorKey::Nose) == "#2A252280"
           && rest(everything) == everythingRest && colors(everything, "nose") == everythingColors && everythingColors.find("_note") != std::string::npos,
           "comments, unknown keys and see-through colors stay");
    looks::setColor(look::ColorKey::BodyOutline, color(0x9AA0A6FF), plain);
    uint64_t writtenSize = 0;
    auto written = readSmallFile(dir + L"\\" + plain, look::MaxFileBytes, writtenSize);
    expect(written && *written == "{\n  \"whiskuLook\": 1,\n  \"name\": \"Plain\",\n  \"base\": \"siamese\",\n  \"colors\": {\n    \"bodyOutline\": \"#9AA0A6\"\n  }\n}\n",
           "new colors go after the base, one member per line");
    expect(looks::setColor(look::ColorKey::BodyOutline, std::nullopt, plain) && json(plain).keys == std::vector<std::string>{ "whiskuLook", "name", "base" },
           "the colors are taken out when the last one goes");
    CopyFileW((fixtures + L"\\ok-numbers.whiskulook").c_str(), (dir + L"\\numbers.whiskulook").c_str(), FALSE);
    const std::string numbersRest = rest(L"numbers.whiskulook");
    expect(looks::setColor(look::ColorKey::Nose, rose, L"numbers.whiskulook") && looks::find(L"numbers.whiskulook") && rest(L"numbers.whiskulook") == numbersRest,
           "numbers are written back as the same numbers");
    expect(!looks::setColor(look::ColorKey::Nose, rose, L"missing.whiskulook"), "a missing file isn't written");
    const std::wstring own = looks::createOwn(look::Base::Shorthair, "My Shorthair", { { look::ColorKey::BodyOutline, color(0x5C5F66FF) } });
    const look::Look* made = looks::find(own);
    expect(own == L"My Shorthair.whiskulook" && made && made->name == "My Shorthair" && made->base == look::Base::Shorthair
           && made->colors.size() == 1 && colorOf(own, look::ColorKey::BodyOutline) == "#5C5F66", "a built-in cat's own look is saved under its name");
    expect(looks::createOwn(look::Base::Shorthair, "My Shorthair", { { look::ColorKey::Nose, rose } }) == L"My Shorthair 2.whiskulook"
           && looks::createOwn(look::Base::Black, "A/B: c", { { look::ColorKey::Mouth, rose } }) == L"AB c.whiskulook" && looks::entries().size() == 7,
           "a taken name gets \" 2\", and the file name is made safe");

    // Every cat is a look file: the four built-in cats, saved in a folder of their own.
    const std::wstring builtins = scratch + L"\\Builtins";
    looks::testFolder() = builtins;
    looks::testBuiltinsMade() = false;
    looks::reload();
    expect(!looks::builtinsMade() && looks::preferred(CatCoatTheme::Siamese).empty(), "an empty folder has no look to wear");
    looks::makeBuiltinLooks([](CatCoatTheme c) { return c == CatCoatTheme::Siamese ? EyeColorTheme::IceCyan : defaultEyeFor(c); });
    std::vector<std::string> bases, lookNames, expectedNames;
    for (const auto& e : looks::entries()) {
        const look::Look* l = looks::find(e.file);
        auto eyes = l ? l->colors.find(look::ColorKey::Eyes) : std::map<look::ColorKey, look::Color>::const_iterator();
        bases.push_back(std::string(look::baseName(l->base)) + ":" + (eyes != l->colors.end() ? look::colorHex(eyes->second) : "-") + ":"
                        + std::to_string(l->parts.size()));
        lookNames.push_back(e.name);
    }
    for (int c = 0; c < 4; ++c) expectedNames.push_back(looks::builtinName((CatCoatTheme)c));
    std::sort(bases.begin(), bases.end());
    std::sort(lookNames.begin(), lookNames.end());
    std::sort(expectedNames.begin(), expectedNames.end());
    std::string basesText;
    for (const auto& b : bases) basesText += (basesText.empty() ? "" : " ") + b;
    expect(looks::builtinsMade() && looks::entries().size() == 4
           && bases == std::vector<std::string>{ "black:#C9F240:0", "orangeWhite:#C9F240:0", "shorthair:#D9AD55:0", "siamese:#73EBF5:0" },
           "the four built-in cats are saved as looks: base cat and eye color only (" + basesText + ")");
    bool parenthesis = false;
    for (const auto& n : lookNames) if (n.find('(') != std::string::npos) parenthesis = true;
    expect(lookNames == expectedNames && !parenthesis, "they're named after the cats, without \"(...)\"");
    const look::Look* siameseLook = looks::find(looks::preferred(CatCoatTheme::Siamese));
    expect(siameseLook && siameseLook->base == look::Base::Siamese, "the look to wear is the one on the same cat");
    CopyFileW((fixtures + L"\\ok-mochi.whiskulook").c_str(), (builtins + L"\\a-mochi.whiskulook").c_str(), FALSE);
    looks::reload();
    const look::Look* blackLook = looks::find(looks::preferred(CatCoatTheme::ClassicBlack));
    expect(blackLook && blackLook->parts.empty(), "a plain look comes before a painted one on the same cat");
    const size_t count = looks::entries().size();
    looks::testBuiltinsMade() = false;
    looks::makeBuiltinLooks([](CatCoatTheme c) { return defaultEyeFor(c); });
    expect(looks::entries().size() == count && looks::builtinsMade(), "making them again skips the cats already there (no \" 2\" copies)");

    // Return to default: Whisku knows the built-in cats' files and their defaults.
    const std::wstring black = looks::preferred(CatCoatTheme::ClassicBlack), siameseFile = looks::preferred(CatCoatTheme::Siamese);
    expect(looks::builtinCoat(black) == CatCoatTheme::ClassicBlack && looks::builtinCoat(siameseFile) == CatCoatTheme::Siamese
           && !looks::builtinCoat(L"a-mochi.whiskulook"), "Whisku knows which files are the built-in cats");
    expect(!looks::canReturnToDefault(black) && looks::canReturnToDefault(siameseFile) && !looks::canReturnToDefault(L"a-mochi.whiskulook"),
           "a built-in cat that isn't as it came can return to default (the Siamese with ice blue eyes), others not");
    const std::string siameseName = looks::find(siameseFile) ? looks::find(siameseFile)->name : "";
    const bool returned = looks::returnToDefault(siameseFile);
    const look::Look* defaultSiamese = looks::find(siameseFile);
    expect(returned && defaultSiamese && defaultSiamese->colors.size() == 1 && colorOf(siameseFile, look::ColorKey::Eyes) == "#5EC7FA"
           && defaultSiamese->name == siameseName && !looks::canReturnToDefault(siameseFile), "Return to default writes its default back, keeping its name");
    looks::setColors({ { look::ColorKey::Nose, rose }, { look::ColorKey::Mouth, rose } }, black);
    expect(looks::canReturnToDefault(black), "saved color changes count as changed");
    {   // The looks that come with Whisku besides the cats (TenMillion, Huahua): saved once, built-in, a default of their own.
        const size_t before = looks::entries().size(), extraCount = std::size(builtin_looks::extras);
        looks::makeExtraLooks(false);
        std::vector<std::wstring> extraFiles;
        for (const auto& x : builtin_looks::extras)
            for (const auto& e : looks::entries()) if (e.name == looks::localName(x.name)) extraFiles.push_back(e.file);
        bool allBuiltin = extraFiles.size() == extraCount;
        for (const auto& f : extraFiles) allBuiltin = allBuiltin && looks::isBuiltin(f);
        expect(looks::entries().size() == before + extraCount && allBuiltin && looks::isBuiltin(black) && looks::isBuiltin(siameseFile)
               && !looks::isBuiltin(L"a-mochi.whiskulook"),
               "the extra looks are saved and, like the four cats, count as built-in (no Delete); others don't");
        const look::Look* firstCat = looks::find(looks::preferred(CatCoatTheme::ClassicBlack, true));
        expect(firstCat && firstCat->name == looks::localName("Huahua") && looks::preferred(CatCoatTheme::ClassicBlack) == black
               && looks::preferred(CatCoatTheme::Siamese) == siameseFile, "someone new to Whisku starts with Huahua; others keep their cat");
        looks::makeExtraLooks(false);
        expect(looks::entries().size() == before + extraCount, "they're saved only once");
        if (!extraFiles.empty()) {
            const std::wstring file = extraFiles[0];
            uint64_t size = 0;
            const auto original = readSmallFile(builtins + L"\\" + file, look::MaxFileBytes, size);
            const bool untouched = !looks::canReturnToDefault(file);
            looks::setColors({ { look::ColorKey::Nose, rose } }, file);
            const bool changed = looks::canReturnToDefault(file);
            const bool back = looks::returnToDefault(file);
            expect(untouched && changed && back && original && readSmallFile(builtins + L"\\" + file, look::MaxFileBytes, size) == original
                   && !looks::canReturnToDefault(file), "an extra look changed can return to default: its file as it came");
            DeleteFileW((builtins + L"\\" + file).c_str());   // as if removed in Explorer
            looks::reload();
            looks::makeExtraLooks(false);
            const bool stayedAway = !looks::find(file);
            // Another look imported later under that file name isn't the built-in one (it can be deleted).
            CopyFileW((fixtures + L"\\ok-mochi.whiskulook").c_str(), (builtins + L"\\" + file).c_str(), FALSE);
            looks::reload();
            expect(looks::find(file) && !looks::isBuiltin(file) && !looks::canReturnToDefault(file),
                   "another look saved later under an extra look's file name isn't built-in");
            DeleteFileW((builtins + L"\\" + file).c_str());
            looks::reload();
            looks::makeExtraLooks(true);
            expect(stayedAway && looks::find(file), "one removed in Explorer doesn't come back, unless the folder had no looks");
        }
        {   // Named in Whisku's language when saved (花花 and 一千万 in Simplified Chinese).
            const std::wstring zhDir = scratch + L"\\ExtrasZh";
            CreateDirectoryW(zhDir.c_str(), nullptr);
            looks::testFolder() = zhDir;
            const auto keptFiles = looks::testBuiltinFiles();
            looks::testBuiltinFiles().clear();
            l10n::useForTest(L"zh-Hans");
            looks::reload();
            looks::makeExtraLooks(true);
            std::set<std::string> zhNames;
            for (const auto& e : looks::entries()) zhNames.insert(e.name);
            const std::wstring zhFile = L"\u82b1\u82b1.whiskulook";   // 花花
            looks::setColors({ { look::ColorKey::Eyes, rose } }, zhFile);
            const bool zhBack = looks::returnToDefault(zhFile);
            l10n::useForTest(nullptr);
            const look::Look* zhLook = looks::find(zhFile);
            expect(zhNames == std::set<std::string>{ "\xe8\x8a\xb1\xe8\x8a\xb1", "\xe4\xb8\x80\xe5\x8d\x83\xe4\xb8\x87" } && zhBack && zhLook
                   && zhLook->name == "\xe8\x8a\xb1\xe8\x8a\xb1" && looks::isBuiltin(zhFile) && !looks::canReturnToDefault(zhFile),
                   "in Chinese they're saved as Huahua and TenMillion's Chinese names, and Return to default keeps the name");
            for (const auto& e : std::vector<looks::Entry>(looks::entries())) DeleteFileW((zhDir + L"\\" + e.file).c_str());
            RemoveDirectoryW(zhDir.c_str());
            looks::testBuiltinFiles() = keptFiles;
        }
        // A folder that already has the same look under another name, recolored: that file is used, no copy is made.
        const std::wstring there = scratch + L"\\ExtrasThere";
        CreateDirectoryW(there.c_str(), nullptr);
        looks::testFolder() = there;
        const auto savedFiles = looks::testBuiltinFiles();
        looks::testBuiltinFiles().clear();
        looks::writeFile(L"my cat.whiskulook", builtin_looks::extras[0].text);
        looks::reload();
        looks::setColors({ { look::ColorKey::Eyes, rose } }, L"my cat.whiskulook");
        looks::makeExtraLooks(false);
        size_t sameName = 0;
        for (const auto& e : looks::entries()) if (e.name == builtin_looks::extras[0].name || e.name == looks::localName(builtin_looks::extras[0].name)) ++sameName;
        expect(looks::isBuiltin(L"my cat.whiskulook") && sameName == 1 && looks::entries().size() == extraCount
               && colorOf(L"my cat.whiskulook", look::ColorKey::Eyes) == "#C97C7C" && looks::canReturnToDefault(L"my cat.whiskulook"),
               "a look already in the folder with the same name and paint is used as it is, its colors kept (Return to default offered)");
        for (const auto& e : std::vector<looks::Entry>(looks::entries())) DeleteFileW((there + L"\\" + e.file).c_str());
        RemoveDirectoryW(there.c_str());
        looks::testBuiltinFiles() = savedFiles;
        looks::testFolder() = builtins;
        looks::reload();
    }
    looks::testBuiltinFiles().clear();
    const bool forgotten = !looks::builtinCoat(black);
    looks::findBuiltinLooks();
    expect(forgotten && looks::builtinCoat(black) == CatCoatTheme::ClassicBlack && looks::builtinCoat(siameseFile) == CatCoatTheme::Siamese,
           "built-in cats saved before Whisku kept their files are found by name");
    // a changed color keeps its place, so changing it back gives the very same file
    looks::testFolder() = dir;
    looks::reload();
    uint64_t mochiSize = 0;
    const auto mochiBytes = readSmallFile(dir + L"\\" + mochi, look::MaxFileBytes, mochiSize);
    const std::optional<look::Color> mochiNose = looks::find(mochi) ? looks::ownColor(*looks::find(mochi), look::ColorKey::Nose) : std::nullopt;
    looks::setColors({ { look::ColorKey::Nose, color(0x2A2522FF) }, { look::ColorKey::Mouth, rose } }, mochi);
    const bool back = looks::setColors({ { look::ColorKey::Nose, mochiNose }, { look::ColorKey::Mouth, std::nullopt } }, mochi);
    expect(back && mochiBytes && readSmallFile(dir + L"\\" + mochi, look::MaxFileBytes, mochiSize) == mochiBytes,
           "changing colors and back gives the very same file (a changed color keeps its place)");
    looks::testFolder() = builtins;
    looks::reload();
    const auto eyePalette = settingsui::palette(look::ColorKey::Eyes);
    bool hazel = false;
    for (const auto& c : eyePalette) if (c.r == 0xDA && c.g == 0xB2 && c.b == 0x57) hazel = true;
    expect(eyePalette.size() == 5 && !hazel && settingsui::palette(look::ColorKey::Nose).size() == 6 && settingsui::palette(look::ColorKey::BodyOutline).size() == 6,
           "the eye color palette has five colors (not the pale gold-green), the others six");
    bool six = true;
    for (int t = 0; t < 6; ++t) if (nearestEye(eyeLookColor((EyeColorTheme)t)) != (EyeColorTheme)t) six = false;
    expect(six && nearestEye({ 0x60, 0xC0, 0xFF, 255 }) == EyeColorTheme::SiameseBlue,
           "each of the six eye colors is itself; another color goes to the closest one");
    {
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW((builtins + L"\\*").c_str(), &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do { if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW((builtins + L"\\" + fd.cFileName).c_str()); } while (FindNextFileW(h, &fd));
            FindClose(h);
        }
        RemoveDirectoryW(builtins.c_str());
    }
    {   // A full folder: the worn look, or one just imported, is listed even past MaxListed; a file changed outside Whisku
        // is read again.
        const std::wstring full = scratch + L"\\full";
        CreateDirectoryW(full.c_str(), nullptr);
        looks::testFolder() = full;
        auto numbered = [](size_t i) { std::wstring n = std::to_wstring(i); return L"a" + std::wstring(3 - n.size(), L'0') + n + L".whiskulook"; };
        for (size_t i = 0; i <= looks::MaxListed; ++i)
            CopyFileW((fixtures + L"\\ok-minimal.whiskulook").c_str(), (full + L"\\" + numbered(i)).c_str(), FALSE);
        const std::wstring last = numbered(looks::MaxListed);
        looks::reload(L"");
        const bool capped = looks::entries().size() == looks::MaxListed && !looks::find(last);
        looks::reload(last);
        expect(capped && looks::find(last) && looks::entries().size() == looks::MaxListed + 1, "a full folder lists 200 looks, and the worn one too");
        std::vector<look::Problem> refused;
        const std::wstring added = looks::importFile(fixtures + L"\\ok-mochi.whiskulook", refused);
        expect(!added.empty() && looks::find(added), "importing one more into a full folder lists it");
        CopyFileW((fixtures + L"\\ok-mochi.whiskulook").c_str(), (full + L"\\" + numbered(0)).c_str(), FALSE);
        looks::reload(L"");
        expect(looks::find(numbered(0)) && looks::find(numbered(0))->name == "Mochi", "a look file changed outside Whisku is read again");
        for (size_t i = 0; i <= looks::MaxListed; ++i) DeleteFileW((full + L"\\" + numbered(i)).c_str());
        DeleteFileW((full + L"\\" + added).c_str());
        RemoveDirectoryW(full.c_str());
    }
    looks::testFolder() = dir;

    for (const wchar_t* f : { L"ok-mochi.whiskulook", L"ok-minimal.whiskulook", L"ok-mochi 2.whiskulook", L"broken.whiskulook", L"notes.txt",
                              L"numbers.whiskulook", L"My Shorthair.whiskulook", L"My Shorthair 2.whiskulook", L"AB c.whiskulook" })
        DeleteFileW((dir + L"\\" + f).c_str());
    DeleteFileW((other + L"\\ok-mochi.whiskulook").c_str());
    RemoveDirectoryW(dir.c_str());
    RemoveDirectoryW(other.c_str());
    RemoveDirectoryW(scratch.c_str());
    looks::testFolder().clear();
    looks::reload();
    return log;
}

/// Collects what the look loader posts (lookLoaderSelfTest).
LRESULT CALLBACK lookLoaderTestProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_LOOK_READY) {
        auto* landed = reinterpret_cast<std::vector<std::unique_ptr<lookLoader::Ready>>*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        std::unique_ptr<lookLoader::Ready> ready(reinterpret_cast<lookLoader::Ready*>(lParam));
        if (landed) landed->push_back(std::move(ready));
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/// The look loader (a look got ready off the UI thread) and its pictures, which can stop part way. Adds to `failures`.
std::string lookLoaderSelfTest(const std::wstring& fixtures, int& failures) {
    std::string log;
    auto expect = [&](bool ok, const std::string& what) {
        log += (ok ? "PASS  " : "FAIL  ") + what + "\n";
        if (!ok) ++failures;
    };
    const look::Result smallLook = readLookFile(fixtures + L"\\ok-everything.whiskulook");
    const look::Result bigLook = readLookFile(fixtures + L"\\ok-at-limits.whiskulook");
    if (!smallLook.look || !bigLook.look) {
        expect(false, "look loader: its test looks can be read");
        return log;
    }
    auto madeAlready = [](const look::Paint& p) { return p.prepareCpuPictures([] { return true; }); };   // true only if made
    {
        look::Paint paint(*bigLook.look);
        const bool stopped = !paint.prepareCpuPictures([] { return true; });
        const bool notKept = !madeAlready(paint);
        const bool made = paint.prepareCpuPictures(nullptr) && madeAlready(paint);
        expect(stopped && notKept && made, "look pictures: stopped part way, nothing is kept; made in full later");
    }
    WNDCLASSW wc{};
    wc.lpfnWndProc = lookLoaderTestProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"WhiskuLookLoaderTest";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, wc.hInstance, nullptr);
    std::vector<std::unique_ptr<lookLoader::Ready>> landed;
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(&landed));
    auto pump = [&](int ms, const std::function<bool()>& done) {
        const ULONGLONG end = GetTickCount64() + ms;
        MSG msg;
        while (GetTickCount64() < end && !(done && done())) {
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&msg);
            Sleep(5);
        }
    };
    auto latestLanded = [&] {
        int n = 0;
        for (const auto& r : landed) if (lookLoader::isLatest(r->request)) ++n;
        return n;
    };
    if (!hwnd) {
        expect(false, "look loader: a window for its test");
    } else {
        lookLoader::prepare(hwnd, *smallLook.look);
        pump(30000, [&] { return !landed.empty(); });
        expect(landed.size() == 1 && lookLoader::isLatest(landed[0]->request) && landed[0]->paint
                   && landed[0]->paint->look().name == smallLook.look->name && madeAlready(*landed[0]->paint),
               "look loader: a look lands ready, its pictures made");
        landed.clear();
        lookLoader::prepare(hwnd, *bigLook.look);
        lookLoader::prepare(hwnd, *smallLook.look);
        pump(30000, [&] { return latestLanded() > 0; });
        pump(300, nullptr);   // anything else still on its way
        bool newer = latestLanded() == 1;
        for (const auto& r : landed) if (lookLoader::isLatest(r->request)) newer = newer && r->paint && r->paint->look().name == smallLook.look->name;
        expect(newer, "look loader: a newer request replaces an older one (only the newer is worn)");
        landed.clear();
        lookLoader::prepare(hwnd, *bigLook.look);
        lookLoader::cancel();
        pump(2000, nullptr);
        expect(latestLanded() == 0, "look loader: a cancelled look isn't worn");
        lookLoader::waitIdle(10000);
        expect(lookLoader::running.load() == 0, "look loader: its threads stop once cancelled");
        landed.clear();
        DestroyWindow(hwnd);
    }
    UnregisterClassW(wc.lpszClassName, wc.hInstance);
    return log;
}

/// `Whisku.exe --look-selftest <folder>`: the shared look test files (tests/looks), the same ones the Mac app
/// checks. Writes whisku-look-selftest.txt.
int runLookSelfTest() {
    auto folder = stringArgument(L"--look-selftest");
    if (!folder) {
        writeToCaller("usage: Whisku --look-selftest <folder>\n");
        return 2;
    }
    const std::wstring dir = *folder;
    uint64_t size = 0;
    std::optional<std::string> manifest = readSmallFile(dir + L"\\expected.txt", 1024 * 1024, size);
    std::vector<std::string> files;
    WIN32_FIND_DATAW fd{};
    HANDLE find = FindFirstFileW((dir + L"\\*.whiskulook").c_str(), &fd);
    if (find != INVALID_HANDLE_VALUE) {
        do {
            std::wstring name = fd.cFileName;
            int n = WideCharToMultiByte(CP_UTF8, 0, name.c_str(), (int)name.size(), nullptr, 0, nullptr, nullptr);
            std::string utf8(n > 0 ? n : 0, '\0');
            if (n > 0) WideCharToMultiByte(CP_UTF8, 0, name.c_str(), (int)name.size(), &utf8[0], n, nullptr, nullptr);
            files.push_back(utf8);
        } while (FindNextFileW(find, &fd));
        FindClose(find);
    }
    int failures = 0;
    std::string log = look::selfTest(manifest, [&](const std::string& file) {
        return readLookFile(dir + L"\\" + utf8ToWide(file));
    }, files, failures, [&](int& f) { return lookLibrarySelfTest(dir, f); },
       [](const look::Look& l, look::Part part) { return look::Paint(l).drawnPoints(part); });
    log += lookLoaderSelfTest(dir, failures);
    bench::writeLog(L"whisku-look-selftest.txt", log);
    return failures == 0 ? 0 : 1;
}

// MARK: - Keyboard self-test (run on GitHub Actions by windows/selftest.ps1)

/// `Whisku.exe --keyboard-selftest`: the keyboard drawn from saved pictures must match the keyboard drawn in full,
/// at most 1 apart per color channel. Every style, labels on and off, every Size the app offers (65 to 150%) and
/// 200%, no key lit and keys lit at several glow levels and in several glow colors, a key that isn't on this small
/// keyboard, every key lit alone, and two cats in different styles one after the other (Cat Link), first in a fixed
/// order, then shuffled, so a picture that isn't remade when it should be shows up. Then a walk across the keyboard
/// (each key lit while the two before it fade), so a lit-keys picture that keeps anything of the frame before shows
/// up. Fails too if no frame was drawn from saved pictures.
/// Writes whisku-keyboard-selftest.txt; exit code 0 = pass.
int runKeyboardSelfTest() {
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
    struct Scene {
        float scale;
        KeyboardTheme theme;
        bool legends;
        EyeColorTheme eye;
        std::unordered_map<PhysicalKey, float> lit;
        std::string name;
    };
    const KeyboardTheme themes[] = { KeyboardTheme::ClassicMilk, KeyboardTheme::MidnightHacker, KeyboardTheme::RetroCream };
    const char* themeNames[] = { "classic", "midnight", "retro" };
    std::unordered_map<PhysicalKey, float> several = { { PhysicalKey::K1, 1.0f }, { PhysicalKey::W, 0.75f },
        { PhysicalKey::S, 0.5f }, { PhysicalKey::V, 0.2f }, { PhysicalKey::Space, 0.9f } };
    std::unordered_map<PhysicalKey, float> all;
    for (const auto& cap : KeyboardLayout::keycaps()) all[cap.key] = 1.0f;
    std::vector<Scene> scenes;
    const float scales[] = { 0.65f, 0.85f, 1.0f, 1.25f, 1.5f, 2.0f };   // the Size setting's values, and 200%
    for (float scale : scales) {
        for (bool legends : { false, true }) {
            for (int t = 0; t < 3; ++t) {
                char base[64];
                snprintf(base, sizeof(base), "%d%% %s labels %s", (int)std::lround(scale * 100), themeNames[t], legends ? "on" : "off");
                Scene s = { scale, themes[t], legends, EyeColorTheme::NeonChartreuse, {}, std::string(base) + ", no key lit" };
                scenes.push_back(s);
                for (float glow : { 1.0f, 0.5f, 0.1f, 0.04f }) {
                    Scene k = s; k.lit = { { PhysicalKey::F, glow } };
                    k.name = std::string(base) + ", one key at " + std::to_string(glow).substr(0, 4);
                    scenes.push_back(k);
                }
                Scene sv = s; sv.lit = several; sv.name = std::string(base) + ", several keys"; scenes.push_back(sv);
                // Keys with no key on this small keyboard still glow.
                Scene off = s; off.lit = { { PhysicalKey::Fn, 1.0f } }; off.name = std::string(base) + ", fn lit (not on this keyboard)";
                scenes.push_back(off);
                Scene a = s; a.lit = all; a.name = std::string(base) + ", every key lit"; scenes.push_back(a);
                for (EyeColorTheme eye : { EyeColorTheme::SiameseBlue, EyeColorTheme::WarmAmber, EyeColorTheme::IceCyan }) {
                    Scene c = s; c.eye = eye; c.lit = { { PhysicalKey::F, 1.0f } };
                    c.name = std::string(base) + ", one key at 1 in another glow color"; scenes.push_back(c);
                }
                // Cat Link draws two cats one after the other: the friend's in its own style.
                Scene f = s; f.theme = themes[(t + 1) % 3];
                f.name = std::string(base) + ", then the friend's cat (" + themeNames[(t + 1) % 3] + ")";
                scenes.push_back(f);
                scenes.push_back(s);
                scenes.push_back(sv);
            }
        }
    }
    // Every key lit alone (the review agent's test found edge differences that only some keys show).
    for (float scale : scales) {
        for (int t = 0; t < 3; ++t) {
            for (int k = 0; k < (int)PhysicalKey::None; ++k) {
                char name[96];
                snprintf(name, sizeof(name), "%d%% %s labels on, key %d lit alone", (int)std::lround(scale * 100), themeNames[t], k);
                scenes.push_back({ scale, themes[t], true, EyeColorTheme::NeonChartreuse, { { (PhysicalKey)k, 1.0f } }, name });
            }
        }
    }
    std::vector<Scene> order = scenes;
    std::mt19937 rng(7);
    std::shuffle(order.begin(), order.end(), rng);
    scenes.insert(scenes.end(), order.begin(), order.end());
    // The walk: along the keys in order, each lit while the two before it fade, then no key lit.
    for (float scale : scales) {
        const auto& caps = KeyboardLayout::keycaps();
        for (size_t i = 0; i <= caps.size(); ++i) {
            Scene w = { scale, KeyboardTheme::ClassicMilk, true, EyeColorTheme::NeonChartreuse, {}, "" };
            if (i < caps.size()) w.lit[caps[i].key] = 1.0f;
            if (i >= 1 && i - 1 < caps.size()) w.lit[caps[i - 1].key] = 0.6f;
            if (i >= 2) w.lit[caps[i - 2].key] = 0.25f;
            if (i == caps.size()) w.lit.clear();
            char name[96];
            snprintf(name, sizeof(name), "%d%% walk, step %d", (int)std::lround(scale * 100), (int)i);
            w.name = name;
            scenes.push_back(w);
        }
    }

    auto render = [](const Scene& s, bool saved, std::vector<BYTE>& buf, int& w, int& h) {
        w = (int)std::lround(CatPhysics::CanvasWidth * s.scale);
        h = (int)std::lround(CatPhysics::CanvasHeight * s.scale);
        buf.assign((size_t)w * h * 4, 0);
        Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, buf.data());
        Gdiplus::Graphics g(&bmp);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        g.ScaleTransform((float)w / CatPhysics::CanvasWidth, (float)h / CatPhysics::CanvasHeight);
        CatPhysics p;
        p.keyGlow = s.lit;
        CatSettings st;
        st.keyboardTheme = s.theme;
        st.showKeyLegends = s.legends;
        st.eyeTheme = s.eye;
        CatRenderer::useSavedKeyboard = saved;
        CatRenderer::draw(g, p, st);
        CatRenderer::useSavedKeyboard = true;
        g.Flush(Gdiplus::FlushIntentionSync);
    };

    std::string log = bench::line("Keyboard self-test: %d frames, each drawn in full and from saved pictures", (int)scenes.size());
    CatRenderer::savedFrames = CatRenderer::litFrames = 0;
    int failed = 0, framesOff = 0, largest = 0;
    long long pixelsOff = 0;
    std::vector<BYTE> full, fromSaved;
    for (const Scene& s : scenes) {
        int w = 0, h = 0;
        render(s, false, full, w, h);
        render(s, true, fromSaved, w, h);
        int frameLargest = 0, over = 0;
        long long off = 0;
        for (size_t i = 0; i < full.size(); i += 4) {
            int d = 0;
            for (int c = 0; c < 4; ++c) d = std::max(d, std::abs((int)full[i + c] - (int)fromSaved[i + c]));
            if (d > 0) ++off;
            if (d > 1) ++over;
            frameLargest = std::max(frameLargest, d);
        }
        if (off > 0) { ++framesOff; pixelsOff += off; }
        largest = std::max(largest, frameLargest);
        if (over > 0) {
            if (++failed <= 10) log += bench::line("FAIL %s: %d pixels differ by more than 1, up to %d", s.name.c_str(), over, frameLargest);
        }
    }
    log += bench::line("%d frames differ, %lld pixels in all; largest difference %d", framesOff, pixelsOff, largest);
    log += bench::line("%lld frames were drawn from saved pictures, %lld of them with lit keys", CatRenderer::savedFrames, CatRenderer::litFrames);
    const bool used = CatRenderer::savedFrames > 0 && CatRenderer::litFrames > 0;
    if (!used) log += "FAIL: the saved pictures were never used\n";
    log += failed == 0 ? "PASS: the saved keyboard matches the full drawing within 1 per channel\n"
                       : bench::line("FAIL: %d frames differ by more than 1", failed);
    bench::writeLog(L"whisku-keyboard-selftest.txt", log);
    textcache::shutdownGdiplus(token);
    return failed == 0 && used ? 0 : 1;
}

// MARK: - Text self-test (run on GitHub Actions by windows/selftest.ps1)

/// `Whisku.exe --text-selftest`: the cat window's text drawn with cached fonts and measurements must match the same
/// frames drawn with every font made and every text measured afresh, pixel for pixel. Key labels and key bubbles
/// while typing (and a scroll badge), the friend's name tag (dimmed too), Claude Code bubbles, the break reminder and
/// "enjoy your break", in every language and at every Size the app offers (plus 200%).
/// Writes whisku-text-selftest.txt; exit code 0 = pass.
int runTextSelfTest() {
    Gdiplus::GdiplusStartupInput in;
    ULONG_PTR token = 0;
    Gdiplus::GdiplusStartup(&token, &in, nullptr);
    textcache::hits = {};
    const float scales[] = { 0.65f, 0.85f, 1.0f, 1.25f, 1.5f, 2.0f };
    std::vector<BYTE> plain, cached;
    std::string log;
    int frames = 0, failed = 0;

    auto render = [](bool useCache, std::vector<BYTE>& buf, int w, int h, const CatPhysics& p, const CatSettings& st,
                     int what, const claude::Center& bubbles, const breaks::Center& reminder, double now, double clock) {
        buf.assign((size_t)w * h * 4, 0);
        Gdiplus::Bitmap bmp(w, h, w * 4, PixelFormat32bppPARGB, buf.data());
        Gdiplus::Graphics g(&bmp);
        g.Clear(Gdiplus::Color(0, 0, 0, 0));
        g.ScaleTransform((float)w / CatPhysics::CanvasWidth, (float)h / CatPhysics::CanvasHeight);
        textcache::useCache = useCache;
        CatRenderer::draw(g, p, st);
        if (what == 0) bubbles.draw(g, now);
        if (what == 1) reminder.draw(g, clock);
        if (what >= 2) drawFriendLabel(g, L"Mochi · online", what == 3);
        textcache::useCache = true;
        g.Flush(Gdiplus::FlushIntentionSync);
    };

    for (const auto& choice : l10n::choices()) {
        const wchar_t* code = l10n::codeOf(choice.language);
        if (!code) continue;
        l10n::useForTest(code);
        std::string language(code, code + wcslen(code));
        for (float scale : scales) {
            const int w = (int)std::lround(CatPhysics::CanvasWidth * scale), h = (int)std::lround(CatPhysics::CanvasHeight * scale);
            const RECT rect = { 600, 300, 600 + w, 300 + h };
            CatSettings st;
            CatPhysics p;
            bench::Script s;
            claude::Center bubbles;
            bubbles.receive(claude::Kind::Done, L"whisku-site", L"text-1", nullptr, nowSeconds());
            bubbles.receive(claude::Kind::NeedsYou, L"x_project", L"text-2", nullptr, nowSeconds());
            bubbles.receive(claude::Kind::Done, L"a-much-longer-project-name", L"text-3", nullptr, nowSeconds());
            breaks::Center reminder;
            reminder.begin(60, breaks::clock());
            reminder.showPreview(breaks::clock());
            for (int f = 0; f < 72; ++f, ++s.frame) {
                bench::typing(s, p, st);
                if (f == 20) p.triggerScroll(4.0f, st);
                if (f == 48) reminder.tap(breaks::Button::Ok, breaks::clock());   // then "enjoy your break"
                bubbles.step(nowSeconds());
                p.step(1.0f / 60.0f, rect, s.eng, st);
                const double now = nowSeconds(), clock = breaks::clock();
                const int what = f % 4;
                render(false, plain, w, h, p, st, what, bubbles, reminder, now, clock);
                textcache::dropLoose();
                render(true, cached, w, h, p, st, what, bubbles, reminder, now, clock);
                ++frames;
                int off = 0, largest = 0;
                for (size_t i = 0; i < plain.size(); ++i) {
                    int d = std::abs((int)plain[i] - (int)cached[i]);
                    if (d > 0) ++off;
                    largest = std::max(largest, d);
                }
                if (off > 0 && ++failed <= 10) {
                    const char* whatNames[] = { "Claude bubbles", "break reminder", "name tag", "dimmed name tag" };
                    log += bench::line("FAIL %s %d%% frame %d (%s): %d bytes differ, up to %d", language.c_str(),
                                       (int)std::lround(scale * 100), f, whatNames[what], off, largest);
                }
            }
        }
    }
    l10n::useForTest(nullptr);
    log = bench::line("Text self-test: %d frames, each drawn with fresh fonts and measurements and with cached ones", frames) + log;
    log += bench::line("The cache answered %lld font and %lld measurement requests", textcache::hits.fonts, textcache::hits.sizes);
    const bool used = textcache::hits.fonts > 0 && textcache::hits.sizes > 0;
    if (!used) log += "FAIL: the cache was never used\n";
    log += failed == 0 ? "PASS: cached text matches text drawn afresh, pixel for pixel\n"
                       : bench::line("FAIL: %d frames differ", failed);
    bench::writeLog(L"whisku-text-selftest.txt", log);
    textcache::shutdownGdiplus(token);
    return failed == 0 && used ? 0 : 1;
}

/// `Whisku.exe --frame-pace-selftest`: the movement steps, that the cat moves the same at 60, 30, 20 and 10 frames a
/// second, and the paces it asks for (the same checks as the Mac's `Whisku --frame-pace-selftest`).
/// Writes whisku-frame-pace-selftest.txt; exit code 0 = pass.
int runFramePaceSelfTest() {
    std::string log;
    int failures = 0;
    auto check = [&](bool ok, std::string what) {   // `what` may come from bench::line, which ends the line
        if (!what.empty() && what.back() == '\n') what.pop_back();
        log += (ok ? "PASS  " : "FAIL  ") + what + "\n";
        if (!ok) ++failures;
    };

    // 1. Steps: equal, 1/60 s at the usual rates, adding up to the frame (capped), the last one at `now`.
    bool stepsOK = true;
    for (double dt : { 0.0, 0.001, 1.0 / 60, 0.0175, 1.0 / 45, 0.023, 1.0 / 30, 0.05, 0.1, 0.25, 1.0, 100.0 }) {
        auto s = frames::steps(500.0, dt);
        double total = 0.0;
        bool ascending = true, sixtieths = true, short40 = true;
        for (size_t i = 0; i < s.size(); ++i) {
            total += s[i].dt;
            if (i > 0 && !(s[i - 1].clock < s[i].clock)) ascending = false;
            if (std::fabs(s[i].dt - 1.0 / 60) > 1e-6) sixtieths = false;
            if (s[i].dt > 1.0 / 40 + 1e-6) short40 = false;
        }
        bool nominal = dt == 1.0 / 60 || dt == 1.0 / 30 || dt == 0.05 || dt == 0.1;
        stepsOK = stepsOK && !s.empty() && short40 && std::fabs(total - std::min(dt, frames::MaxCatchUp)) < 1e-5
                  && s.back().clock == 500.0 && ascending && (dt > 0.025 || s.size() == 1) && (!nominal || sixtieths);
    }
    check(stepsOK, "movement steps: 1/60 s at 60, 30, 20 and 10 fps, never over 1/40 s, adding up to the frame (up to 0.25 s)");

    // 2. The same input, drawn at 60, 30, 20 and 10 frames a second: the cat must move the same.
    const double start = 1000.0;
    const RECT window = { 0, 0, (LONG)CatPhysics::CanvasWidth, (LONG)CatPhysics::CanvasHeight };
    CatSettings st;
    auto input = [&](InputEngine& e, double t) {
        e.activeKeys.clear();
        e.pressedOrder.clear();
        auto hold = [&](PhysicalKey k) { e.activeKeys.insert(k); e.pressedOrder.push_back(k); };
        if (t >= 0.5 && t < 1.5) hold(PhysicalKey::A);
        if (t >= 1.0 && t < 2.0) hold(PhysicalKey::J);
        if (t >= 2.5 && t < 3.0) hold(PhysicalKey::Space);
        // Input just before the start, so the cat isn't idle (idle life may start a game of yarn at random).
        double lastKey = t >= 2.5 ? 2.5 : t >= 1.0 ? 1.0 : t >= 0.5 ? 0.5 : -0.1;
        e.lastKeyActivityTime = start + lastKey;
        // The mouse circles from 3.5 s to 5 s, then a click from 5.5 s to 5.8 s.
        double m = std::max(0.0, std::min(t, 5.0) - 3.5);
        bool moving = t >= 3.5 && t < 5.0;
        e.lastCursorPos = { (LONG)std::lround(300 + 160 * std::cos(m * 4)), (LONG)std::lround(400 + 160 * std::sin(m * 4)) };
        e.mouseVelocity = moving ? Pt{ (float)(-640 * std::sin(m * 4)), (float)(640 * std::cos(m * 4)) } : Pt{ 0.0f, 0.0f };
        e.leftMouseDown = t >= 5.5 && t < 5.8;
        double lastMove = t >= 5.8 ? 5.8 : t >= 5.5 ? 5.5 : t >= 3.5 ? std::min(t, 5.0) : 0.0;
        e.lastMouseMoveTime = lastMove > 0.0 ? start + lastMove : 0.0;
        e.lastMouseClickTime = t >= 5.5 ? start + 5.5 : 0.0;
    };
    struct Frame { double t; FramePace pace; bool asleep; };
    // Runs `seconds` at `rate` frames a second; the pose every 0.5 s, and the pace after every frame (with the
    // scheduler's HoldFull).
    auto run = [&](int rate, int seconds, std::vector<std::vector<float>>& poses, std::vector<Frame>& paces) {
        CatPhysics p;
        InputEngine e;
        e.externalFeed = true;
        e.kpmOverride = 0;
        double lastFull = -1e9;
        for (int k = 0; k <= seconds * rate; ++k) {
            double t = (double)k / rate;
            for (const auto& step : frames::steps(start + t, k == 0 ? 1.0 / 60 : 1.0 / rate)) {
                input(e, step.clock - start);
                p.step(step.dt, window, e, st, step.clock);
            }
            FramePace pace = p.framePace(start + t);
            if (pace == FramePace::Full) lastFull = t;
            paces.push_back({ t, t - lastFull < frames::HoldFull ? FramePace::Full : pace, p.sleepiness > 0.9f });
            if (k % (rate / 2) == 0) {
                poses.push_back({ p.leftPaw.x.value, p.leftPaw.y.value, p.rightPaw.x.value, p.rightPaw.y.value,
                                  p.hindFoot.x.value, p.hindFoot.y.value, p.bodyShiftX.value, p.headOffsetY.value,
                                  p.bodySquash.value * 80, p.mouseOffset.x.value, p.mouseOffset.y.value, p.tailPhase * 10 });
            }
        }
    };
    std::vector<std::vector<float>> reference;
    std::vector<Frame> unused;
    run(60, 8, reference, unused);
    for (int rate : { 30, 20, 10 }) {
        std::vector<std::vector<float>> other;
        std::vector<Frame> ignored;
        run(rate, 8, other, ignored);
        float worst = other.size() == reference.size() ? 0.0f : 1e9f;
        for (size_t i = 0; i < std::min(other.size(), reference.size()); ++i)
            for (size_t j = 0; j < other[i].size(); ++j) worst = std::max(worst, std::fabs(other[i][j] - reference[i][j]));
        // Windows physics uses float, so steps that start from slightly different clocks round a little differently.
        check(worst <= 1e-3f, bench::line("the cat moves the same at %d fps as at 60 (largest difference %.2g, allowed 0.001)",
                                          rate, worst));
    }

    // 3. Paces: full while typing and using the mouse, gentle once it settles, sleeping rate once it sleeps.
    std::vector<std::vector<float>> poses;
    std::vector<Frame> paces;
    run(60, 200, poses, paces);
    auto share = [&](FramePace pace, double from, double to) {
        int n = 0, hit = 0;
        for (auto& f : paces) if (f.t >= from && f.t < to) { ++n; if (f.pace == pace) ++hit; }
        return n ? (double)hit / n : 0.0;
    };
    check(share(FramePace::Full, 0.5, 6.8) == 1.0, "full rate while typing, moving the mouse and clicking");
    double gentle = share(FramePace::Gentle, 8, 20);   // before idle life may start a game of yarn (15 s on)
    check(gentle >= 0.6, bench::line("mostly gentle while awake and idle (%d%% of frames)", (int)(gentle * 100)));
    // When it falls asleep depends on idle life (a game of yarn puts it off), so look at the frames it sleeps.
    int sleeping = 0, sleepingRate = 0;
    for (auto& f : paces) if (f.asleep) { ++sleeping; if (f.pace == FramePace::Asleep) ++sleepingRate; }
    double asleep = sleeping ? (double)sleepingRate / sleeping : 0.0;
    check(sleeping >= 600 && asleep >= 0.6, bench::line("mostly the sleeping rate while asleep (%d%% of %d sleeping frames)",
                                                        (int)(asleep * 100), sleeping));

    log += failures == 0 ? "RESULT: all passed\n" : bench::line("RESULT: %d failed", failures);
    bench::writeLog(L"whisku-frame-pace-selftest.txt", log);
    return failures == 0 ? 0 : 1;
}

/// `Whisku.exe --grooming-selftest`: whole grooming sessions played through the cat's real motion, frame by frame (the
/// same checks as the Mac's tests/grooming): nothing jumps, the paw waits for the tongue, every session ends at rest, and
/// a key or a mouse move stops it. Writes whisku-grooming-selftest.txt; exit code 0 = pass.
int runGroomingSelfTest() {
    using groom::Action;
    std::vector<std::string> failures;
    auto check = [&](bool ok, const std::string& what) { if (!ok) failures.push_back(what); };
    auto distance = [](Pt a, Pt b) { return std::hypot(a.x - b.x, a.y - b.y); };

    // A cat whose mouse just stopped: its own idle habits start 15 s later at the earliest, after any session here.
    struct Cat {
        CatPhysics physics;
        InputEngine engine;
        CatSettings settings;
        double dt, now = 1000.0;
        explicit Cat(double framesPerSecond = 60.0) : dt(1.0 / framesPerSecond) {
            engine.externalFeed = true;
            engine.kpmOverride = 0;
            engine.lastMouseMoveTime = now;
            engine.lastCursorPos = { 780, 490 };   // on the cat, as in the Mac's check
            run(1.0);
        }
        void step() {
            now += dt;
            const RECT window = { 600, 300, 960, 620 };
            physics.step((float)dt, window, engine, settings, now);
        }
        void run(double seconds) { for (int i = 0, n = (int)std::lround(seconds / dt); i < n; ++i) step(); }
        void moveMouse() { engine.lastMouseMoveTime = now + dt; }
        void pressKey() { engine.lastKeyActivityTime = now + dt; engine.activeKeys = { PhysicalKey::A }; engine.pressedOrder = { PhysicalKey::A }; }
        void releaseKey() { engine.activeKeys.clear(); engine.pressedOrder.clear(); }
    };
    // What a viewer sees in one frame.
    struct Frame {
        float eyes, ear, tongue, level, raise;
        Pt mouth, paw, eye;
        Frame(const CatPhysics& p, bool left)
            : eyes(p.groomEyeClosure()), ear(p.groomEarPress(left)), tongue(p.groomPose.tongue), level(p.groomPose.level),
              raise(p.groomRaise(left)), mouth(p.mouthCanvasPoint()),
              paw(left ? p.leftPaw.point() : p.rightPaw.point()), eye(p.eyeCanvasPoint(left)) {}
    };
    // The biggest change from one frame to the next. A jump would be the whole way at once: 1 for the eyes, 80 points
    // for the paw.
    float mostEyes = 0.0f, mostHead = 0.0f, mostPaw = 0.0f;
    auto checkNoJump = [&](const Frame& a, const Frame& b, const std::string& name, float pawLimit = 14.0f) {
        const float eyes = std::fabs(b.eyes - a.eyes), head = distance(a.mouth, b.mouth), paw = distance(a.paw, b.paw);
        mostEyes = std::max(mostEyes, eyes); mostHead = std::max(mostHead, head); mostPaw = std::max(mostPaw, paw);
        check(eyes < 0.2f, name + ": the eyes jump by " + std::to_string(eyes));
        check(head < 4.0f, name + ": the head jumps by " + std::to_string(head) + " points");
        check(paw < pawLimit, name + ": the paw jumps by " + std::to_string(paw) + " points");
        const float pose = std::max(std::fabs(b.level - a.level), std::fabs(b.raise - a.raise)), tongue = std::fabs(b.tongue - a.tongue);
        check(pose < 0.2f, name + ": the pose jumps by " + std::to_string(pose));
        check(tongue < 0.4f, name + ": the tongue jumps by " + std::to_string(tongue));
    };
    auto checkAtRest = [&](const Cat& cat, const std::string& name) {
        const CatPhysics& p = cat.physics;
        check(!p.grooming.active, name + ": still grooming");
        check(p.groomPose.level == 0.0f && p.groomPose.raise == 0.0f && p.groomPose.tongue == 0.0f, name + ": still in the pose");
        check(p.groomEyeClosure() < 0.05f, name + ": the eyes are still " + std::to_string(p.groomEyeClosure()) + " closed");
    };

    // A whole session: its frames, step by step.
    auto play = [&](const groom::Plan& plan, const std::string& name) {
        Cat cat;
        const CatPhysics& p = cat.physics;
        const bool left = plan.steps[0].side < 0.0f;
        std::vector<std::vector<Frame>> steps(plan.steps.size());
        Frame last(p, left);
        cat.physics.startGrooming(plan);
        while (p.grooming.active) {
            size_t i = 0;
            for (float end = plan.steps[0].duration; p.grooming.age >= end && i + 1 < plan.steps.size(); end += plan.steps[i].duration) ++i;
            const Frame frame(p, left);
            checkNoJump(last, frame, name);
            steps[i].push_back(frame);
            last = frame;
            cat.step();
        }
        for (int k = 0; k < 30; ++k) {
            const Frame frame(p, left);
            checkNoJump(last, frame, name);
            last = frame;
            cat.step();
        }
        checkAtRest(cat, name + ", after the session");
        check(distance(last.paw, left ? CatPhysics::LeftPawRest : CatPhysics::RightPawRest) < 3.0f, name + ": the paw doesn't come back to the desk");

        // The frame of a step in which the paw is nearest to the eye's height.
        auto atEye = [](const std::vector<Frame>& frames) {
            return *std::min_element(frames.begin(), frames.end(), [](const Frame& a, const Frame& b) {
                return std::fabs(a.paw.y - a.eye.y) < std::fabs(b.paw.y - b.eye.y); });
        };
        for (size_t i = 0; i < plan.steps.size(); ++i) {
            const auto& frames = steps[i];
            if (frames.empty()) { check(false, name + ": step " + std::to_string(i) + " never ran"); continue; }
            const Frame& first = frames.front(), & end = frames.back();
            if (plan.steps[i].action == Action::Lick) {
                float tongue = 0.0f, top = 1e9f, bottom = -1e9f, pawMoves = 0.0f;
                for (const Frame& f : frames) {
                    tongue = std::max(tongue, f.tongue);
                    top = std::min(top, f.mouth.y); bottom = std::max(bottom, f.mouth.y);
                    pawMoves = std::max(pawMoves, distance(f.paw, first.paw));
                }
                check(tongue > 0.95f && end.tongue < 0.05f, name + ": the tongue isn't out for the lick and back after it");
                check(first.eyes > 0.6f, name + ": a lick with open eyes");
                check(bottom - top > 2.0f, name + ": the head hardly moves in a lick");
                // Once the paw has arrived, only the head moves.
                check(plan.move == groom::Move::LickChest || i < 2 || pawMoves < 3.5f, name + ": the paw moves while the head licks it");
            } else if (plan.steps[i].action == Action::ReachEar) {
                check(end.paw.y < end.eye.y - 6.0f && end.ear > 0.7f, name + ": the paw doesn't reach the ear and fold it");
            } else if (plan.steps[i].action == Action::Wipe) {
                check(end.paw.y > end.eye.y + 8.0f && end.ear < 0.25f, name + ": the wipe doesn't end below the eye with the ear up again");
                // Up past the cheek, down over the eye: at the eye's height the paw is closer to the nose on the way down.
                const Frame up = atEye(steps[i - 1]), down = atEye(frames);
                check(std::fabs(up.paw.x - up.mouth.x) - std::fabs(down.paw.x - down.mouth.x) > 3.0f, name + ": the paw comes down the way it went up");
            }
        }
    };

    // The same at the fewest frames a second the motion ever takes: a spring that's too stiff would never settle.
    auto playSlowly = [&](const groom::Plan& plan, const std::string& name) {
        Cat cat(25.0);
        cat.physics.startGrooming(plan);
        cat.run(plan.duration() + 0.5);
        checkAtRest(cat, name + ", at 25 fps");
    };

    // Grooming stops at once, and the cat is out of the pose within 0.3 s without a jump.
    auto interrupt = [&](const groom::Plan& plan, double time, bool byKey, std::string name) {
        Cat cat;
        const bool left = plan.steps[0].side < 0.0f;
        name += (byKey ? ", a key press at " : ", a mouse move at ") + std::to_string(time) + " s";
        cat.physics.startGrooming(plan);
        cat.run(time);
        Frame last(cat.physics, left);
        if (byKey) cat.pressKey(); else cat.moveMouse();
        cat.step();
        check(!cat.physics.grooming.active, name + ": it doesn't stop");
        for (int k = 0; k < 18; ++k) {
            const Frame frame(cat.physics, left);
            checkNoJump(last, frame, name, byKey ? 35.0f : 25.0f);   // to the desk, or on to the key, at typing speed
            last = frame;
            cat.step();
        }
        checkAtRest(cat, name);
    };

    // The next one asked for in the middle of this one (Demo pressed twice): the cat gets out of this pose without a jump,
    // then plays the next one to its end.
    auto startNext = [&](const groom::Plan& plan, const groom::Plan& next, double time, std::string name) {
        Cat cat;
        const CatPhysics& p = cat.physics;
        name += ", the next one at " + std::to_string(time) + " s";
        cat.physics.startGrooming(plan);
        cat.run(time);
        cat.physics.startGrooming(next);
        Frame lastLeft(p, true), lastRight(p, false);
        float played = 0.0f;
        for (int k = 0, n = (int)((next.duration() + 0.7f) * 60.0f); k < n; ++k) {
            cat.step();
            const Frame left(p, true), right(p, false);
            checkNoJump(lastLeft, left, name, 25.0f);
            checkNoJump(lastRight, right, name, 25.0f);
            lastLeft = left; lastRight = right;
            if (p.grooming.active) played = p.grooming.age;
        }
        check(played > next.duration() - 0.05f, name + ": it doesn't play to its end");
        checkAtRest(cat, name);
    };

    std::mt19937 dice(7);
    const char* names[groom::MoveCount] = { "lick left paw", "lick right paw", "wash left", "wash right", "lick chest" };
    const int rounds = 16;
    for (int i = 0; i < rounds; ++i) {
        for (int m = 0; m < groom::MoveCount; ++m) {
            const groom::Plan plan = groom::Plan::random((groom::Move)m, dice);
            const std::string name = std::string(names[m]) + " " + std::to_string(i);
            play(plan, name);
            playSlowly(plan, name);
            for (bool byKey : { false, true })
                interrupt(plan, std::uniform_real_distribution<double>(0.1, plan.duration() - 0.1)(dice), byKey, name);
            const int then = std::uniform_int_distribution<int>(0, groom::MoveCount - 1)(dice);
            startNext(plan, groom::Plan::random((groom::Move)then, dice),
                      std::uniform_real_distribution<double>(0.1, plan.duration() - 0.1)(dice), name + ", then " + names[then]);
        }
    }

    // The Settings demo: each press shows the next of the five; a mouse move doesn't end it and the other paw stays off the
    // mouse; a key press does end it.
    Cat demo;
    for (int m = 0; m < groom::MoveCount; ++m) {
        const std::string name = std::string("demo of ") + names[m];
        demo.physics.demoGrooming(demo.now);
        check(demo.physics.grooming.plan.move == (groom::Move)m, name + ": out of turn");
        demo.run(0.8);
        demo.moveMouse();
        demo.run(0.5);
        check(demo.physics.grooming.active && !demo.physics.leftPawOnMouse, name + ": the mouse gets in the way");
        demo.pressKey();
        demo.step();
        check(!demo.physics.grooming.active, name + ": a key press doesn't stop it");
        demo.releaseKey();
        demo.run(1.0);
    }

    // Demos of two habits, one soon after the other (picking one in Settings shows it at once): the first ends, and a moment
    // later the cat shows only the second.
    struct Demo { std::string name; void (*show)(Cat&); std::string part; };   // part: another habit that belongs to it
    const Demo demos[] = {
        { "typing", [](Cat& c) { c.physics.demoTyping(c.now); }, "" },
        { "foot", [](Cat& c) { c.physics.demoFoot(c.settings, c.now); }, "typing" },
        { "covered eyes", [](Cat& c) { c.physics.demoCoverEyes(c.now); }, "" },
        { "petting", [](Cat& c) { c.physics.demoPetting(c.now); }, "" },
        { "grumpy", [](Cat& c) { c.physics.demoGrumpyTail(c.now); }, "" },
        { "AirPods", [](Cat& c) { c.physics.demoEarbuds(c.now); }, "" },
        { "yarn", [](Cat& c) { c.physics.demoYarn(c.now); }, "" },
        { "grooming", [](Cat& c) { c.physics.demoGrooming(c.now); }, "" },
        { "mosquito", [](Cat& c) { c.physics.summonMosquito(c.now); }, "" },
        { "yawn", [](Cat& c) { c.physics.demoYawn(c.now); }, "" },
        { "waking up", [](Cat& c) { c.physics.demoWakeUp(c.now); }, "yawn" },
    };
    auto addHabits = [](const CatPhysics& p, std::set<std::string>& habits) {
        for (const auto& [key, glow] : p.keyGlow) if (glow > 0.3f) habits.insert("typing");
        if (p.hindFootActive.value > 0.3f) habits.insert("foot");
        if (p.coverLevel > 0.3f) habits.insert("covered eyes");
        if (p.petHeadIntensity > 0.3f) habits.insert("petting");
        if (p.angerLevel > 0.3f || p.tailLash > 0.3f) habits.insert("grumpy");
        if (p.earbudPhase != CatPhysics::EarbudPhase::Off) habits.insert("AirPods");
        if (p.isPlayingYarn()) habits.insert("yarn");
        if (p.groomPose.level > 0.3f) habits.insert("grooming");
        if (p.mosquito.active && !p.mosquito.fleeing) habits.insert("mosquito");
        if (p.isYawning()) habits.insert("yawn");
        if (p.sleepiness > 0.5f || p.stretchLevel > 0.2f) habits.insert("waking up");
    };
    for (const Demo& first : demos) {
        for (const Demo& second : demos) {
            if (&first == &second) continue;
            for (double wait : { 0.4, 1.2, 3.0, 5.0 }) {
                Cat cat;
                first.show(cat);
                cat.run(wait);
                second.show(cat);
                std::set<std::string> early, seen;
                for (int i = 0; i < 360; ++i) { cat.step(); addHabits(cat.physics, i < 54 ? early : seen); }
                const std::string name = "demo of " + second.name + ", " + std::to_string(wait).substr(0, 3) + " s after " + first.name;
                check(early.count(second.name) || seen.count(second.name), name + ": the cat doesn't show it");
                seen.erase(second.name);
                seen.erase(second.part);
                std::string others;
                for (const std::string& habit : seen) others += " " + habit;
                check(seen.empty(), name + ": the cat still shows" + others);
            }
        }
    }

    // The same demo again while it's on: the ball and the mosquito go on from where they are.
    {
        Cat yarnCat, mosquitoCat;
        for (int i = 0; i < 2; ++i) {
            yarnCat.physics.demoYarn(yarnCat.now);
            mosquitoCat.physics.summonMosquito(mosquitoCat.now);
            yarnCat.run(1.5);
            mosquitoCat.run(1.5);
        }
        check(yarnCat.physics.yarn.age > 2.9f, "demo of the yarn, twice: the ball starts over");
        check(mosquitoCat.physics.mosquito.age > 2.9f, "demo of the mosquito, twice: it starts over");
    }

    // A grooming demo during a long alert: it doesn't wait for the alert to end and groom then.
    {
        Cat cat;
        cat.physics.wantsAttention = true;
        cat.physics.demoGrooming(cat.now);
        cat.run(10.0);
        check(!cat.physics.grooming.active, "demo of the grooming during an alert: it still waits after 10 s");
    }

    // A habit picked with the keyboard: that key doesn't end the demo, nor does the mouse after it.
    {
        Cat cat;
        cat.pressKey();
        cat.step();
        cat.physics.demoGrooming(cat.now);
        cat.run(0.15);
        cat.releaseKey();
        cat.moveMouse();
        cat.run(1.0);
        check(cat.physics.groomPose.level > 0.3f, "demo picked with a key: the key ends it");
    }

    // The yawn's demo: a mouse move doesn't end it, a key does.
    for (bool byKey : { false, true }) {
        demo.physics.demoYawn(demo.now);
        demo.run(0.7);
        if (byKey) demo.pressKey(); else demo.moveMouse();
        demo.run(0.3);
        const std::string name = std::string("demo of the yawn, ") + (byKey ? "a key press" : "a mouse move");
        check(demo.physics.isYawning() != byKey, name + (byKey ? ": it doesn't stop" : ": it stops"));
        demo.releaseKey();
        demo.run(1.5);
        check(!demo.physics.isYawning(), name + ": it goes on too long");
        checkAtRest(demo, name);
    }

    // Idle pauses, half a minute each: how often each habit comes, and never two in one pause.
    const int pauses = 3000;
    int yarn = 0, mosquito = 0, groomed[groom::MoveCount] = {}, two = 0;
    Cat idle(10.0);
    for (int i = 0; i < pauses; ++i) {
        idle.moveMouse();
        bool sawYarn = false, sawMosquito = false;
        int sawGrooming = -1;
        for (int k = 0; k < 300; ++k) {
            idle.step();
            sawYarn = sawYarn || idle.physics.isPlayingYarn();
            sawMosquito = sawMosquito || (idle.physics.mosquito.active && !idle.physics.mosquito.fleeing);
            if (idle.physics.grooming.active) sawGrooming = (int)idle.physics.grooming.plan.move;
        }
        yarn += sawYarn; mosquito += sawMosquito;
        if (sawGrooming >= 0) ++groomed[sawGrooming];
        two += sawYarn + sawMosquito + (sawGrooming >= 0) > 1;
    }
    // A two-minute pause after a mouse move: when the cat yawned in it (0 = it didn't).
    auto yawnInPause = [](Cat& cat) {
        const CatPhysics& p = cat.physics;
        const double end = cat.now + 120.0;
        cat.moveMouse();
        double at = 0.0;
        while (cat.now < end) {
            if (!p.grooming.active && !p.yarn.active && !p.mosquito.active) cat.now += 0.5;   // nothing to watch: be quick
            cat.step();
            if (p.isYawning() && at == 0.0) at = cat.now;
        }
        return at;
    };
    // The longer you've worked, the likelier a yawn in a pause (each of these comes long after the last yawn).
    std::string yawns;
    const double expectedYawns[][2] = { { 0.0, 0.1 }, { 1.0, 0.3 }, { 2.0, 0.5 }, { 5.0, 0.5 } };   // hours, share of pauses
    for (const auto& [hours, expected] : expectedYawns) {
        Cat cat(25.0);
        cat.physics.workedHours = hours;
        int count = 0;
        for (int i = 0; i < 400; ++i) {
            count += yawnInPause(cat) > 0.0;
            cat.now += CatPhysics::YawnRest;
        }
        const std::string percent = std::to_string(count / 4) + "% after " + std::to_string((int)hours) + " h";
        check(std::fabs(count / 400.0 - expected) < 0.11, "a yawn in " + percent + " of work");
        yawns += (yawns.empty() ? "" : ", ") + percent;
    }
    // Eight hours with a pause every three minutes, tired all along: never two yawns within the rest.
    Cat tired(25.0);
    tired.physics.workedHours = 5.0;
    int tiredYawns = 0;
    double lastYawn = 0.0, closest = 1e9;
    for (int i = 0; i < 160; ++i) {
        if (const double at = yawnInPause(tired); at > 0.0) {
            if (tiredYawns++ > 0) closest = std::min(closest, at - lastYawn);
            lastYawn = at;
        }
        tired.now += 60.0;
    }
    check(closest >= CatPhysics::YawnRest - 1.0, "two yawns " + std::to_string(closest) + " s apart");
    check(tiredYawns >= 10, "only " + std::to_string(tiredYawns) + " yawns in eight tired hours");

    std::string shares;
    int allGrooming = 0;
    for (int m = 0; m < groom::MoveCount; ++m) {
        allGrooming += groomed[m];
        shares += std::string(m ? ", " : "") + names[m] + " " + std::to_string(groomed[m]);
        check(groomed[m] > pauses * 0.015 && groomed[m] < pauses * 0.045, std::string(names[m]) + " isn't about 3% of the pauses");
    }
    check(yarn > pauses * 0.075 && yarn < pauses * 0.125, "the yarn isn't about 10% of the pauses");
    check(mosquito > pauses * 0.03 && mosquito < pauses * 0.07, "the mosquito isn't about 5% of the pauses");
    check(two == 0, "two habits in one pause, " + std::to_string(two) + " times");

    std::string log;
    for (size_t i = 0; i < failures.size() && i < 20; ++i) log += "FAIL  " + failures[i] + "\n";
    log += (failures.empty() ? "PASS  " : std::to_string(failures.size()) + " failures in ") + std::to_string(rounds * groom::MoveCount)
        + " grooming sessions (five kinds), each also stopped by a mouse move, by a key press and by the next one. Biggest change between two frames: eyes "
        + std::to_string(mostEyes) + ", head " + std::to_string(mostHead) + " points, paw " + std::to_string(mostPaw) + " points\n";
    log += std::to_string(pauses) + " idle pauses: yarn " + std::to_string(yarn) + ", mosquito " + std::to_string(mosquito)
        + ", grooming " + std::to_string(allGrooming) + " (" + shares + "), two at once " + std::to_string(two) + "\n";
    log += "a yawn in " + yawns + " of work; " + std::to_string(tiredYawns) + " in eight tired hours with 160 pauses, at least "
        + std::to_string((int)(closest / 60.0)) + " minutes apart\n";
    bench::writeLog(L"whisku-grooming-selftest.txt", log);
    return failures.empty() ? 0 : 1;
}

/// `Whisku.exe --placement-selftest`: where the cats go when a monitor is unplugged and plugged back in.
/// Fake monitors first, then real windows on this PC's monitors. Writes whisku-placement-selftest.txt.
int runPlacementSelfTest() {
    std::string log;
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        log += (ok ? "PASS  " : "FAIL  ") + what + "\n";
        if (!ok) ++failures;
    };
    auto same = [](POINT a, POINT b) { return a.x == b.x && a.y == b.y; };

    // 1. The rule, with fake monitors (y grows downward; the empty room for bubbles is at the top).
    const RECT builtIn = { 0, 0, 1440, 900 }, external = { 1440, 0, 3360, 1080 };
    constexpr int w = 360, h = 320;                // size 100%
    const POINT corner = { 1052, 562 }, onExternal = { 2400, 300 }, onBuiltIn = { 200, 200 };
    using Spots = std::vector<std::optional<POINT>>;
    auto place = [&](Spots c, std::vector<RECT> screens, int cw = 360, int ch = 320) {
        return placement::choose(c, cw, ch, screens, corner);
    };
    check(same(place({ onExternal, onExternal }, { builtIn, external }), onExternal), "saved spot on the external monitor: the cat stays there");
    check(same(place({ onExternal, onExternal }, { builtIn }), corner), "external monitor unplugged: the cat moves to the default spot");
    check(same(place({ onExternal, corner }, { builtIn, external }), onExternal), "plugged back in: the cat goes back to its saved spot");
    check(same(place({ onBuiltIn, onBuiltIn }, { builtIn }), onBuiltIn), "saved spot on the built-in monitor: the cat stays there");
    check(same(place({ std::nullopt, onBuiltIn }, { builtIn }), onBuiltIn), "never moved: the cat stays where it is");
    check(same(place({ onExternal, onBuiltIn }, { builtIn }), onBuiltIn), "saved spot gone, the cat still on a monitor: it stays where it is");
    check(same(place({ std::nullopt, onExternal }, { builtIn }), corner), "never moved, its monitor gone: the default spot");
    check(same(place({ onExternal, onExternal }, {}), onExternal), "no monitors for a moment: the cat isn't moved");
    // Inside the box around both monitors, but on neither (a wide monitor next to a shorter one).
    check(same(place({ POINT{ 600, 950 }, std::nullopt }, { builtIn, external }), corner), "below the shorter monitor, on no monitor: the default spot");
    // Only the empty room for bubbles (the top 66 of 320) on a monitor: the cat itself can't be seen.
    check(same(place({ POINT{ 200, 900 - 66 }, std::nullopt }, { builtIn }), corner), "only the empty room above the cat on a monitor: the default spot");
    check(!same(place({ POINT{ 200, 900 - 66 - 40 }, std::nullopt }, { builtIn }), corner), "40 pixels of the cat on a monitor: it stays");
    check(same(place({ POINT{ 200, 900 - 66 - 39 }, std::nullopt }, { builtIn }), corner), "39 pixels of the cat on a monitor: the default spot");
    // The window's sides and bottom are empty too (the cat is drawn from x 64 to 296 and down to 306 of 320).
    check(same(place({ POINT{ 1440 - 64, 200 }, std::nullopt }, { builtIn }), corner), "only the empty side of the window on a monitor: the default spot");
    check(!same(place({ POINT{ 1440 - 64 - 40, 200 }, std::nullopt }, { builtIn }), corner), "40 pixels of the cat across on a monitor's edge: it stays");
    check(same(place({ POINT{ 1440 - 64 - 39, 200 }, std::nullopt }, { builtIn }), corner), "39 pixels of the cat across on a monitor's edge: the default spot");
    check(!same(place({ POINT{ -(360 - 64) + 40, 200 }, std::nullopt }, { builtIn }), corner), "40 pixels of the cat on the left edge: it stays");
    check(same(place({ POINT{ -(360 - 64) + 39, 200 }, std::nullopt }, { builtIn }), corner), "39 pixels of the cat on the left edge: the default spot");
    check(same(place({ POINT{ 200, -306 }, std::nullopt }, { builtIn }), corner), "only the empty strip under the cat on a monitor: the default spot");
    check(!same(place({ POINT{ 200, 900 - 33 - 40 }, std::nullopt }, { builtIn }, w / 2, h / 2), corner), "size 50%: 40 pixels of the cat on a monitor: it stays");
    check(same(place({ POINT{ 200, 900 - 33 - 39 }, std::nullopt }, { builtIn }, w / 2, h / 2), corner), "size 50%: the room above the cat isn't counted");

    // 2. Real windows on this PC's monitors, through the code that runs after a monitor change.
    AppState& app = *new AppState();   // never freed: the test process just exits
    app.settings.scale = 1.0f;
    auto window = [&](int x, int y) {
        return CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP, x, y, w, h,
                               nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    };
    auto at = [](HWND hwnd) { RECT r = {}; GetWindowRect(hwnd, &r); return POINT{ r.left, r.top }; };
    const int away = 50000;                         // on no monitor, like a spot on an unplugged one
    app.hwnd = window(away, away);
    app.settings.posX = away;
    app.settings.posY = away;
    POINT def = defaultSpot(w, h);
    placeCatsOnScreens(app);
    check(same(at(app.hwnd), def), "real window: saved spot on no monitor -> the default spot");
    check(app.settings.posX == away && app.settings.posY == away, "real window: the saved spot is kept");
    RECT primary = placement::monitors().empty() ? RECT{ 0, 0, 1024, 768 } : placement::monitors()[0];
    POINT back = { primary.left + 100, primary.top + 100 };
    app.settings.posX = back.x;                    // as if its monitor came back
    app.settings.posY = back.y;
    placeCatsOnScreens(app);
    check(same(at(app.hwnd), back), "real window: saved spot on a monitor again -> the cat goes back there");
    if (!regReadDword(L"FriendHasPos", 0)) {      // a clean PC (as on GitHub Actions): no saved spot for a friend's cat
        app.friendCat.hwnd = window(away, away);
        placeCatsOnScreens(app);
        POINT f = at(app.friendCat.hwnd);
        bool beside = same(f, POINT{ back.x - w - 12, back.y }) || same(f, POINT{ back.x + w + 12, back.y });
        check(beside && placement::isOnScreen(f, w, h, placement::monitors()), "real window: a friend's cat on no monitor -> next to ours");
        DestroyWindow(app.friendCat.hwnd);
        app.friendCat.hwnd = nullptr;
    } else {
        log += "SKIP  a friend's cat (this PC has a saved spot for it)\n";
    }
    DestroyWindow(app.hwnd);
    app.hwnd = nullptr;

    log += failures == 0 ? "ALL PASS\n" : std::to_string(failures) + " FAILED\n";
    bench::writeLog(L"whisku-placement-selftest.txt", log);
    return failures == 0 ? 0 : 1;
}

// MARK: - Cat Link self-test (run on GitHub Actions by windows/selftest.ps1)

catlink::Event testHello(const char* name, const char* coat) {
    catlink::Event e;
    e.k = "hello"; e.n = name; e.coat = coat; e.kb = "classicMilk"; e.eye = "softAmber"; e.hp = false; e.pl = false;
    return e;
}

/// `Whiskerkey.exe --link-selftest [pairing code]`: checks crypto + JSON against macOS test vectors,
/// runs two sessions against the real relay, and (with a code) talks to a macOS peer. Writes
/// whisku-selftest.txt and returns the number of failures.
int runLinkSelfTest(const std::wstring& joinCode) {
    std::string log;
    int failures = 0;
    auto check = [&](bool ok, const std::string& what) {
        log += (ok ? "PASS " : "FAIL ") + what + "\n";
        if (!ok) ++failures;
    };
    auto fromHex = [](const std::string& h) {
        catlink::Bytes b;
        for (size_t i = 0; i + 1 < h.size(); i += 2) b.push_back((uint8_t)strtoul(h.substr(i, 2).c_str(), nullptr, 16));
        return b;
    };
    auto save = [&] {
        FILE* f = nullptr;
        if (fopen_s(&f, "whisku-selftest.txt", "wb") == 0 && f) { fwrite(log.data(), 1, log.size(), f); fclose(f); }
    };

    // 1. macOS test vectors
    const char* macSealed = "000102030405060708090a0b7a53a828b253c9f6a2a2e34df3dbfd4c3b45eac42e182cf3af2a52a88bbeedf341243adf3decd7d50f9378a60dad44af94ac7c178dc520ace4903d6f6c30545caf90d9ba2e4bbfcbacda99c3ea79f80861dbc6ffee6cab88a1de4abf0f91b8b7a2767253eed47919dba93b90bc2c8b999482b7767684296890ba2eea43930dd74aa820f9ae895549b21e10d923a080065ffcc1278517d9c93140726ce9779da3bb4a600232d09403a56d1c1ea3c2778d413bf97e75ea769d642d88d83a108a0ce0d8cae4f23311c7d6c0e06ca3a2afeead6fd173609143274efc0702c8e3e6a20ffd27a63b6cdb3ec5aab003a13919918eeafefa40d225d3c5eb4b7a9818e110f350aecbdc97d1c37311ec55153e26e968943ce62071f4a79dbba4852090e59e2958fd3e1aa3c3e6de0876c3a55fd58606d7fc2b9e2f702e";
    auto code = catlink::Code::parse(L"wk-c-2345-6789-abcd-efgh-jkmn");
    check(code.has_value(), "parse pairing code");
    auto kuroCatCode = catlink::Code::parse(L"KC-C-2345-6789-ABCD-EFGH-JKMN");
    check(kuroCatCode && code && kuroCatCode->secret == code->secret && kuroCatCode->server == code->server, "a KuroCat code (KC-…) is the same code");
    if (code) {
        check(code->display() == L"WK-C-2345-6789-ABCD-EFGH-JKMN", "display format");
        check(catlink::Code::masked(code->display()) == L"WK-C-\u2022\u2022\u2022\u2022-\u2022\u2022\u2022\u2022-\u2022\u2022\u2022\u2022-\u2022\u2022\u2022\u2022-JKMN",
              "Settings shows only the server letter and the last 4 characters");
        check(code->topic() == "whiskerkey/v1/7ec2a518abf1e18f8212a0099ef14038", "topic matches macOS");
        catlink::Bytes key = code->key();
        check(catlink::toHex(key.data(), key.size()) == "a5de3d642d78922fe3cc9f9c112ebb9082b41a76d67f3c862aa98357d4cfb7c9", "AES key matches macOS");
        auto plain = catlink::Session::openForTest(*code, fromHex(macSealed));
        check(plain.has_value(), "decrypt a macOS message");
        if (plain) {
            log += "  macOS json: " + *plain + "\n";
            auto b = catlink::decodeBatch(*plain);
            check(b && b->f == "aaaa1111" && b->q == 7 && b->e.size() == 4, "decode the macOS batch");
            if (b && b->e.size() == 4) {
                const auto& h = b->e[0]; const auto& kd = b->e[1]; const auto& m = b->e[2]; const auto& pet = b->e[3];
                check(h.k == "hello" && h.n && *h.n == "小猫/Mimi \"q\"" && h.coat == std::string("siamese") &&
                      h.kb == std::string("retroCream") && h.eye == std::string("siameseBlue") && h.hp == true && h.pl == false,
                      "hello fields (Chinese text, escaped / and quotes)");
                check(kd.k == "kd" && kd.id == 3 && kd.s == std::string("l") && kd.o == 12, "key-down fields");
                check(m.k == "m" && m.x == 0.625 && m.y == 0.25 && m.vx == -1.5 && m.vy && std::fabs(*m.vy - 0.001) < 1e-9 && m.o == 40, "mouse fields");
                check(pet.k == "pet" && pet.x == 172.5 && pet.y == 98.0 && pet.d == 7.0 && pet.h == true && pet.o == 90, "pet fields");
            }
        }
        // 2. A Windows-made message for macOS to check (fixed nonce 00..0b)
        catlink::Batch wb;
        wb.f = "bbbb2222"; wb.q = 9;
        wb.e.push_back(testHello("Windows 小猫", "orangeWhite"));
        catlink::Event kd; kd.k = "kd"; kd.o = 15; kd.id = 5; kd.s = "r"; wb.e.push_back(kd);
        catlink::Event m; m.k = "m"; m.o = 50; m.x = 0.1; m.y = 0.9; m.vx = 0.25; m.vy = -0.5; wb.e.push_back(m);
        catlink::Event c; c.k = "c"; c.o = 70; c.b = 1; c.d = 1.0; wb.e.push_back(c);
        std::string json = catlink::encodeBatch(wb);
        auto round = catlink::decodeBatch(json);
        check(round && round->e.size() == 4 && round->e[0].n == std::string("Windows 小猫") && round->e[2].vy == -0.5, "JSON round trip");
        uint8_t nonce[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
        log += "WINDOWS_JSON=" + json + "\n";
        log += "WINDOWS_SEALED=" + catlink::Session::sealForTest(*code, json, nonce) + "\n";
    }

    // 3. Two sessions over the real relay (broker.emqx.io, the server every new code uses)
    {
        catlink::Code live = catlink::Code::generate('G');
        catlink::Session a, b, c;
        a.profile = [] { return testHello("A", "siamese"); };
        b.profile = [] { return testHello("B", "orangeWhite"); };
        InputEngine idle;
        idle.externalFeed = true;
        std::map<std::string, int> gotB, gotA;
        std::string helloOnB;
        auto pump = [&](double seconds, std::function<bool()> until) {
            double end = nowSeconds() + seconds;
            while (nowSeconds() < end) {
                double now = nowSeconds();
                a.update(now, idle);
                b.update(now, idle);
                c.update(now, idle);
                for (auto& d : b.takeDue(now)) { gotB[d.e.k]++; if (d.e.k == "hello") helloOnB = d.e.n.value_or("") + "/" + d.e.coat.value_or(""); }
                for (auto& d : a.takeDue(now)) gotA[d.e.k]++;
                if (until && until()) return;
                Sleep(15);
            }
        };
        double t0 = nowSeconds();
        a.start(live);
        b.start(live);
        pump(25, [&] { return a.status() == catlink::Status::Linked && b.status() == catlink::Status::Linked; });
        char buf[64];
        snprintf(buf, sizeof buf, " (%.1f s)", nowSeconds() - t0);
        check(a.status() == catlink::Status::Linked && b.status() == catlink::Status::Linked, std::string("two sessions linked over broker.emqx.io") + buf);
        if (a.status() != catlink::Status::Linked) log += "  last error: " + catlink::narrow(a.lastError()) + "\n";
        const PhysicalKey keys[] = { PhysicalKey::H, PhysicalKey::E, PhysicalKey::L, PhysicalKey::L, PhysicalKey::O };
        for (PhysicalKey k : keys) {
            a.noteKeyDown(k, prefersViewerLeftPaw(k), false); pump(0.04, nullptr);
            a.noteKeyUp(k); pump(0.05, nullptr);
        }
        a.noteKeyDown(PhysicalKey::X, false, true);   // password field focused: must not be sent
        a.noteKeyUp(PhysicalKey::X);
        a.noteClick(0, true); pump(0.08, nullptr); a.noteClick(0, false);
        for (int i = 0; i < 12; ++i) { b.notePet({172.0f + (i % 4) * 5.0f, 100.0f}, 6.0f, true); pump(0.05, nullptr); }
        for (int i = 0; i < 6; ++i) { b.noteTail(0.12 * i); pump(0.12, nullptr); }
        pump(2.5, nullptr);
        check(gotB["kd"] == 5 && gotB["ku"] == 5, "5 key presses arrive (password-field press not sent): kd=" + std::to_string(gotB["kd"]) + " ku=" + std::to_string(gotB["ku"]));
        check(gotB["c"] == 2, "click down + up arrive");
        check(gotA["pet"] == 12, "12 petting strokes arrive the other way: " + std::to_string(gotA["pet"]));
        check(gotA["tail"] == 6, "6 tail touches arrive the other way: " + std::to_string(gotA["tail"]));
        check(helloOnB == "A/siamese", "friend's hello arrives: " + helloOnB);

        // Pausing: only a "hide" heartbeat goes out, so the friend hides our cat; we still see theirs.
        auto kinds = [](const std::map<std::string, int>& got) {
            std::string out;
            for (auto& kv : got) out += " " + kv.first + "=" + std::to_string(kv.second);
            return out.empty() ? std::string(" none") : out;
        };
        a.setPaused(true);
        pump(5, [&] { return b.status() == catlink::Status::FriendPaused; });
        check(b.status() == catlink::Status::FriendPaused, "pausing: the friend sees 'paused'");
        check(a.status() == catlink::Status::Linked, "pausing: we stay linked");
        gotA.clear(); gotB.clear();
        for (PhysicalKey k : keys) {
            a.noteKeyDown(k, prefersViewerLeftPaw(k), false); pump(0.04, nullptr);
            a.noteKeyUp(k); pump(0.05, nullptr);
        }
        a.noteClick(0, true); a.noteClick(0, false); a.noteScroll(4.0f);
        a.notePet({172.0f, 100.0f}, 6.0f, true);
        a.profileChanged();
        for (int i = 0; i < 4; ++i) { b.notePet({172.0f, 100.0f}, 6.0f, true); pump(0.05, nullptr); }
        pump(2.5, nullptr);
        check(gotB.empty(), "pausing: none of our activity arrives:" + kinds(gotB));
        check(gotA["pet"] == 4, "pausing: the friend's petting still reaches us:" + kinds(gotA));
        pump(28, nullptr);
        check(b.status() == catlink::Status::FriendPaused, "pausing: after 28 s still 'paused', not 'offline' (heartbeat)");
        check(gotB.empty(), "pausing: still nothing but the heartbeat:" + kinds(gotB));
        helloOnB.clear();
        a.setPaused(false);
        pump(5, [&] { return b.status() == catlink::Status::Linked && !helloOnB.empty(); });
        check(b.status() == catlink::Status::Linked && helloOnB == "A/siamese", "resuming: our profile arrives and we're linked again");

        a.stop();
        pump(5, [&] { return b.status() == catlink::Status::FriendOffline; });
        check(b.status() == catlink::Status::FriendOffline, "friend leaving is noticed");
        pump(0.5, nullptr);   // let A's last events (still in the 120 ms playback buffer) play out

        // A friend who links while already paused never shows up as a cat.
        c.profile = [] { return testHello("C", "shorthair"); };
        c.setPaused(true);
        gotB.clear();
        c.start(live);
        pump(25, [&] { return b.status() == catlink::Status::FriendPaused; });
        check(b.status() == catlink::Status::FriendPaused && gotB.empty(), "linking while paused: the friend sees 'paused' and no events:" + kinds(gotB));
        c.stop();
        b.stop();
    }

    // 4. Optional: talk to a macOS peer that joined `joinCode`
    if (!joinCode.empty()) {
        auto code2 = catlink::Code::parse(joinCode);
        check(code2.has_value(), "parse the macOS peer's code");
        if (code2) {
            catlink::Session w;
            w.profile = [] { return testHello("Windows CI", "shorthair"); };
            InputEngine idle;
            idle.externalFeed = true;
            std::map<std::string, int> got;
            std::string macHello;
            auto pump = [&](double seconds, std::function<bool()> until) {
                double end = nowSeconds() + seconds;
                while (nowSeconds() < end) {
                    double now = nowSeconds();
                    w.update(now, idle);
                    for (auto& d : w.takeDue(now)) { got[d.e.k]++; if (d.e.k == "hello") macHello = d.e.n.value_or("") + "/" + d.e.coat.value_or(""); }
                    if (until && until()) return;
                    Sleep(15);
                }
            };
            w.start(*code2);
            pump(240, [&] { return !macHello.empty(); });
            check(!macHello.empty(), "macOS peer's hello received: " + macHello);
            for (int i = 0; i < 6; ++i) {
                PhysicalKey k = i % 2 ? PhysicalKey::J : PhysicalKey::F;
                w.noteKeyDown(k, prefersViewerLeftPaw(k), false); pump(0.06, nullptr);
                w.noteKeyUp(k); pump(0.1, nullptr);
            }
            for (int i = 0; i < 40; ++i) { w.notePet({172.0f + (i % 4) * 5.0f, 98.0f}, 7.0f, true); pump(0.05, nullptr); }
            pump(20, [&] { return got["kd"] >= 3; });
            log += "  from macOS:";
            for (auto& kv : got) log += " " + kv.first + "=" + std::to_string(kv.second);
            log += "\n";
            check(got["kd"] >= 3, "macOS key presses received");
            w.stop();
            pump(1, nullptr);
        }
    }

    log += failures ? "RESULT: " + std::to_string(failures) + " failure(s)\n" : "RESULT: all passed\n";
    save();
    return failures;
}

} // namespace

// MARK: - Claude Code hook self-test (CI)

LRESULT CALLBACK claudeTestWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_COPYDATA) {
        const auto* cds = reinterpret_cast<const COPYDATASTRUCT*>(lParam);
        if (cds && cds->dwData == claude::COPYDATA_ID && cds->lpData) {
            auto* out = reinterpret_cast<std::wstring*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (out) out->assign((const wchar_t*)cds->lpData);
        }
        return TRUE;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/// Runs `Whiskerkey.exe --claude-hook` with `json` on stdin, like Claude Code does. Returns its exit code.
DWORD runHookProcess(const std::string& json, double& seconds) {
    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE readEnd = nullptr, writeEnd = nullptr;
    if (!CreatePipe(&readEnd, &writeEnd, &sa, 0)) return 999;
    SetHandleInformation(writeEnd, HANDLE_FLAG_INHERIT, 0);
    wchar_t exe[MAX_PATH * 2] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH * 2 - 1);
    std::wstring cmd = L"\"" + std::wstring(exe) + L"\" --claude-hook";
    STARTUPINFOW si = { sizeof(si) };
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = readEnd;
    si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION pi = {};
    double start = nowSeconds();
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(readEnd); CloseHandle(writeEnd); return 998;
    }
    CloseHandle(readEnd);
    DWORD wrote = 0;
    WriteFile(writeEnd, json.data(), (DWORD)json.size(), &wrote, nullptr);
    CloseHandle(writeEnd);
    DWORD code = 997;
    // Pump messages while waiting: the hook process SendMessage()s our window.
    while (MsgWaitForMultipleObjects(1, &pi.hProcess, FALSE, 10000, QS_ALLINPUT) == WAIT_OBJECT_0 + 1) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m);
    }
    GetExitCodeProcess(pi.hProcess, &code);
    seconds = nowSeconds() - start;
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return code;
}

/// `Whiskerkey.exe --claude-selftest`: hook parsing, bubble rules, and the real hook process talking to a
/// stand-in Whiskerkey window over WM_COPYDATA. Writes whisku-claude-selftest.txt; exit code 0 = pass.
int runClaudeSelfTest() {
    // Bubbles measure their text with GDI+, which must be started first (as the app does at launch).
    Gdiplus::GdiplusStartupInput gdipInput;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipInput, nullptr);
    std::string report;
    int failures = 0;
    auto save = [&] {   // after every check, so a crash still leaves a log that shows where
        HANDLE f = CreateFileW(L"whisku-claude-selftest.txt", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) { DWORD n = 0; WriteFile(f, report.data(), (DWORD)report.size(), &n, nullptr); CloseHandle(f); }
    };
    auto check = [&](bool ok, const std::string& what) {
        report += (ok ? "PASS  " : "FAIL  ") + what + "\r\n";
        if (!ok) ++failures;
        save();
    };
    report += "started\r\n";
    save();
    using claude::Kind;
    {
        // Session names: made-up session files in %TEMP%, read the way the hook reads Claude Code's.
        wchar_t tmp[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, tmp);
        std::vector<std::wstring> made;
        auto write = [&](const std::wstring& name, const std::string& text) {
            std::wstring path = std::wstring(tmp) + L"whisku-session-" + name + L".jsonl";
            HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f != INVALID_HANDLE_VALUE) {
                for (size_t done = 0; done < text.size();) {
                    DWORD n = 0, part = (DWORD)std::min<size_t>(text.size() - done, 1 << 20);
                    if (!WriteFile(f, text.data() + done, part, &n, nullptr) || n == 0) break;
                    done += n;
                }
                CloseHandle(f);
            }
            made.push_back(path);
            return path;
        };
        auto filler = [](size_t bytes) {
            std::string row = "{\"type\":\"assistant\",\"message\":\"" + std::string(900, 'x') + "\"}\n", out;
            while (out.size() < bytes) out += row;
            return out;
        };
        const std::string first = "{\"type\":\"user\",\"cwd\":\"C:\\\\Users\\\\a\\\\projects\\\\x_project\",\"sessionId\":\"s\"}\n";
        auto title = [](const std::string& t) { return "{\"type\":\"custom-title\",\"customTitle\":\"" + t + "\",\"sessionId\":\"s\"}\n"; };
        auto nearFile = write(L"near", first + title("Whisku feature agent") + "{\"type\":\"user\",\"cwd\":\"C:\\\\Users\\\\a\\\\other\"}\n");
        check(claude::session::name(nearFile) == L"Whisku feature agent", "session name near the end of the file");
        auto farFile = write(L"far", first + title("far name") + filler(3u << 20));
        check(claude::session::name(farFile) == L"far name", "session name 3 MB before the end");
        auto tooFar = write(L"toofar", first + title("too far") + filler(9u << 20));
        check(claude::session::name(tooFar).empty() && claude::session::startFolder(tooFar) == L"x_project",
              "name more than 8 MB back: not found, start folder from the first cwd");
        auto renamed = write(L"renamed", first + title("old") + "{\"type\":\"agent-name\",\"agentName\":\"newer\",\"sessionId\":\"s\"}\n");
        check(claude::session::name(renamed) == L"newer", "renamed: the newest name of either kind");
        auto cleared = write(L"cleared", first + title("had a name") + title(""));
        check(claude::session::name(cleared).empty(), "name cleared: none");
        auto partial = write(L"partial", first + title("complete one") + "{\"type\":\"custom-title\",\"customTi");
        check(claude::session::name(partial) == L"complete one", "half-written last line: the one before");
        auto cjk = write(L"cjk", first + title("\\\"hi\\\" \xe7\x8c\xab"));
        check(claude::session::name(cjk) == L"\"hi\" \u732b", "escaped quotes and CJK in the name");
        auto straddle = write(L"straddle", first + title("straddling") + "{\"type\":\"assistant\",\"message\":\"" + std::string((64 << 10) - 40, 'y') + "\"}\n");
        check(claude::session::name(straddle) == L"straddling", "name line cut by the first read");
        check(claude::session::name(std::wstring(tmp) + L"whisku-session-missing.jsonl").empty(), "missing file");
        // The hook uses the name only for Claude Code events that show a bubble.
        std::string json = catlink::narrow(nearFile);
        std::string escaped;
        for (char c : json) { if (c == '\\') escaped += "\\\\"; else escaped += c; }
        auto stop = claude::parseHook("{\"hook_event_name\":\"Stop\",\"cwd\":\"C:\\\\a\\\\sub\",\"session_id\":\"s\",\"transcript_path\":\"" + escaped + "\"}");
        check(stop && stop->project == L"Whisku feature agent", "Stop with transcript_path -> the session's name");
        auto none = write(L"none", first + "{\"type\":\"assistant\",\"message\":\"hi\"}\n");
        std::string noneEscaped;
        for (char c : catlink::narrow(none)) { if (c == '\\') noneEscaped += "\\\\"; else noneEscaped += c; }
        auto unnamed = claude::parseHook("{\"hook_event_name\":\"PermissionRequest\",\"cwd\":\"C:\\\\a\\\\sub\",\"session_id\":\"s\",\"transcript_path\":\"" + noneEscaped + "\"}");
        check(unnamed && unnamed->project == L"x_project", "no name -> the folder the session started in");
        auto codex = claude::parseHook("{\"hook_event_name\":\"Stop\",\"cwd\":\"C:\\\\a\\\\web\",\"session_id\":\"s\",\"transcript_path\":\"" + escaped + "\"}", claude::Agent::Codex);
        check(codex && codex->project == L"web", "Codex keeps the folder");
        // Codex: who approves its requests, from the newest turn_context line (auto review asks nobody).
        auto turn = [](const std::string& reviewer) {
            return "{\"timestamp\":\"t\",\"type\":\"turn_context\",\"payload\":{\"approval_policy\":\"on-request\",\"approvals_reviewer\":\""
                + reviewer + "\",\"sandbox_policy\":{\"type\":\"workspace-write\",\"network_access\":false},\"disabled_plugin_ids\":[]}}\n";
        };
        auto autoFile = write(L"codex-auto", turn("user") + filler(200u << 10) + turn("auto_review") + filler(300u << 10));
        auto userFile = write(L"codex-user", turn("auto_review") + turn("user") + filler(2u << 20));
        auto olderFile = write(L"codex-older", "{\"type\":\"turn_context\",\"payload\":{\"approval_policy\":\"on-request\"}}\n");
        check(claude::session::codexReviewer(autoFile) == "auto_review", "Codex reviewer: the newest turn's (auto review)");
        check(claude::session::codexReviewer(userFile) == "user", "Codex reviewer: the newest turn's (you), 2 MB back");
        check(claude::session::codexReviewer(olderFile).empty() && claude::session::codexReviewer(none).empty(), "Codex reviewer: none named");
        auto codexAsk = [&](const std::wstring& file) {
            std::string esc;
            for (char c : catlink::narrow(file)) { if (c == '\\') esc += "\\\\"; else esc += c; }
            return claude::parseHook("{\"hook_event_name\":\"PermissionRequest\",\"cwd\":\"C:\\\\a\\\\web\",\"session_id\":\"s\",\"tool_name\":\"Bash\",\"tool_input\":{\"command\":\"gh pr view\"},\"transcript_path\":\"" + esc + "\"}", claude::Agent::Codex);
        };
        check(!codexAsk(autoFile), "Codex PermissionRequest with auto review -> no bubble");
        auto userAsk = codexAsk(userFile);
        check(userAsk && userAsk->kind == Kind::NeedsYou, "Codex PermissionRequest when you approve -> needs you");
        // Bubble length: 28 columns, CJK and emoji count 2, never cut inside a character.
        check(claude::session::shortened(L"Whisku feature agent") == L"Whisku feature agent", "short name unchanged");
        check(claude::session::shortened(L"Whisku review and testing agent") == L"Whisku review and testing a\u2026", "long name cut to 28 columns");
        check(claude::session::shortened(std::wstring(16, L'\u732b')) == std::wstring(13, L'\u732b') + L"\u2026", "CJK counts 2");
        std::wstring emoji;
        for (int i = 0; i < 16; ++i) emoji += L"\U0001F431";
        std::wstring cut = claude::session::shortened(emoji);
        check(cut == emoji.substr(0, 26) + L"\u2026", "emoji count 2 and aren't split");
        check(claude::session::shortened(std::wstring(26, L'a') + L"\U0001F1EF\U0001F1F5bcd") == std::wstring(26, L'a') + L"\u2026",
              "a flag stays whole (cut before it)");
        check(claude::session::shortened(std::wstring(25, L'a') + L"\U0001F469\u200D\U0001F4BBbcd") == std::wstring(25, L'a') + L"\U0001F469\u200D\U0001F4BB\u2026",
              "a ZWJ emoji stays whole");
        check(claude::session::shortened(std::wstring(27, L'a') + L"e\u0301xyz") == std::wstring(27, L'a') + L"\u2026", "an accent stays with its letter");
        // A first line too long to read whole (a big first message) still gives its "cwd".
        auto bigFirst = write(L"bigfirst", "{\"type\":\"user\",\"cwd\":\"C:\\\\Users\\\\a\\\\big \\\"q\\\"\",\"message\":\"" + std::string(100 << 10, 'z') + "\"}\n");
        check(claude::session::startFolder(bigFirst) == L"big \"q\"", "start folder from a first line longer than 64 KB");
        for (auto& p : made) DeleteFileW(p.c_str());
    }
    {
        auto e = claude::parseHook(R"({"hook_event_name":"Stop","cwd":"C:\\Users\\\u5f20\u4e09\\projects\\x_project\\","session_id":"s1"})");
        check(e && e->kind == Kind::Done && e->project == L"x_project" && e->session == L"s1", "Stop -> done, project from a Windows path");
        auto n = claude::parseHook(R"({"hook_event_name":"Notification","notification_type":"permission_prompt","message":"Claude needs your permission to use Bash","cwd":"/home/a/Whiskerkey","session_id":"s2"})");
        check(n && n->kind == Kind::NeedsYou && n->project == L"Whiskerkey", "Notification permission_prompt -> needs you");
        check(!claude::parseHook(R"({"hook_event_name":"Notification","notification_type":"idle_prompt","message":"x","cwd":"C:\\a"})"), "idle_prompt ignored");
        check(!claude::parseHook(R"({"hook_event_name":"Notification","message":"Claude is waiting for your input","cwd":"C:\\a"})"), "'waiting for your input' ignored");
        auto r = claude::parseHook(R"({"hook_event_name":"PermissionRequest","tool_name":"Bash","cwd":"D:\\","session_id":"s3"})");
        check(r && r->kind == Kind::NeedsYou && r->project == L"Claude Code", "PermissionRequest at a drive root -> needs you, 'Claude Code'");
        auto u = claude::parseHook("{\"hook_event_name\":\"Stop\",\"cwd\":\"C:\\\\\xe9\xa1\xb9\xe7\x9b\xae\"}");
        check(u && u->project == L"\u9879\u76ee", "UTF-8 folder name");
        check(!claude::parseHook("not json") && !claude::parseHook(R"({"hook_event_name":"SessionStart"})"), "garbage and other events ignored");
    }
    {
        claude::Center c;
        double t = 1000.0;
        check(c.receive(Kind::NeedsYou, L"p", L"s", nullptr, t) != nullptr, "first needs-you bubble shown");
        check(c.receive(Kind::NeedsYou, L"p", L"s", nullptr, t + 1) == nullptr, "duplicate needs-you within 3 s dropped");
        c.receive(Kind::Done, L"p", L"s", nullptr, t + 5);
        check(c.alerts.size() == 1 && c.alerts[0].kind == Kind::Done && !c.needsAttention(), "done replaces the session's needs-you bubble");
        for (int i = 0; i < 5; ++i) c.receive(Kind::Done, L"p", L"x" + std::to_wstring(i), nullptr, t + 6 + i);
        check(c.alerts.size() == 3, "at most 3 bubbles");
        c.step(t + 6 + 4 + 46);
        check(c.alerts.empty(), "done bubbles expire after 45 s");
        auto a = c.receivePayload(L"needs\nWhiskerkey\nsess\n0", t);
        check(a && a->kind == Kind::NeedsYou && a->project == L"Whiskerkey" && c.hit({ CatPhysics::SeatAnchor.x, claude::Center::NewestBubbleY + 10.0f }, t + 1) == a->id, "payload parsed, bubble clickable");
        check(c.receivePayload(L"bogus\nx\ny", t) == nullptr, "bad payload ignored");
        c.enabled = false;
        check(c.receive(Kind::Done, L"p", L"z", nullptr, t) == nullptr, "nothing while disabled");
    }
    {   // Closing "needs you" once you answer (1.3.0).
        auto perm = claude::parseHook(R"({"hook_event_name":"PermissionRequest","cwd":"C:\\a\\proj","session_id":"s","tool_name":"Bash","tool_input":{"command":"del x","description":"d"}})");
        auto post = claude::parseHook(R"({"hook_event_name":"PostToolUse","cwd":"C:\\a\\proj","session_id":"s","tool_name":"Bash","tool_input":{"description":"d","command":"del x"},"tool_response":{}})");
        auto other = claude::parseHook(R"({"hook_event_name":"PostToolUse","session_id":"s","tool_name":"Read","tool_input":{"file_path":"C:\\a"}})");
        auto fail = claude::parseHook(R"({"hook_event_name":"PostToolUseFailure","session_id":"s","tool_name":"Bash","tool_input":{"command":"dir"},"error":"x"})");
        auto prompt = claude::parseHook(R"({"hook_event_name":"UserPromptSubmit","session_id":"s","prompt":"hi"})");
        auto end = claude::parseHook(R"({"hook_event_name":"SessionEnd","session_id":"s","reason":"other"})");
        check(perm && perm->kind == Kind::NeedsYou && !perm->tool.empty(), "PermissionRequest -> needs you with a tool key");
        check(post && post->kind == Kind::ToolDone && post->tool == perm->tool, "PostToolUse of the same call -> same key (key order ignored)");
        check(other && fail && fail->kind == Kind::ToolDone && other->tool != perm->tool && fail->tool != perm->tool, "other calls -> other keys; PostToolUseFailure -> tool done");
        check(prompt && prompt->kind == Kind::Resumed && end && end->kind == Kind::Resumed, "UserPromptSubmit and SessionEnd -> resumed");

        claude::Center c;
        double t = 2000.0;
        auto feed = [&](const std::optional<claude::HookEvent>& e, double at) { return c.receive(e->kind, e->project, e->session, nullptr, at, e->tool); };
        check(feed(perm, t) != nullptr, "needs-you bubble shown");
        check(feed(other, t + 1) == nullptr && feed(fail, t + 5) == nullptr && c.needsAttention(), "other tools finishing don't close it");
        feed(post, t + 6);
        check(c.alerts.empty(), "the approved call finishing closes it");
        auto note = claude::parseHook(R"({"hook_event_name":"Notification","notification_type":"permission_prompt","message":"Claude needs your permission to use Bash","session_id":"s"})");
        feed(note, t + 10); feed(other, t + 10.5); feed(perm, t + 11);
        check(c.alerts.size() == 1 && c.alerts[0].tool == perm->tool, "Notification + PermissionRequest -> one bubble that learns its tool");
        feed(post, t + 20);
        check(c.alerts.empty(), "closed by its call");
        feed(note, t + 30); feed(other, t + 31);
        check(c.alerts.size() == 1, "unknown-tool bubble survives a tool finishing within 3 s");
        feed(other, t + 34);
        check(c.alerts.empty(), "unknown-tool bubble closed by a tool finishing later");
        feed(perm, t + 40);
        c.receive(Kind::Done, L"p2", L"s2", nullptr, t + 41);
        feed(prompt, t + 42);
        check(c.alerts.size() == 1 && c.alerts[0].session == L"s2", "a new prompt closes that session's bubbles only");
        feed(perm, t + 50);
        check(c.receivePayload(L"tooldone\nx\nother\n0\n" + perm->tool, t + 51) == nullptr && c.alerts.size() == 2, "another session's tool doesn't close it");
        c.receivePayload(L"tooldone\nx\ns\n0\n" + perm->tool, t + 52);
        check(c.alerts.size() == 1, "tooldone payload closes the bubble");
        c.receivePayload(L"resumed\nx\ns2\n0\n", t + 53);
        check(c.alerts.empty(), "resumed payload closes the done bubble");
        check(c.receivePayload(L"needs\nWhisku\nold\n0", t + 60) != nullptr, "payload without a tool part (before 1.3.0) still works");
    }
    {   // Codex: its request names the reason ("description"), the finished call doesn't; and the 1.5 s wait.
        using claude::Agent;
        auto perm = claude::parseHook(R"({"hook_event_name":"PermissionRequest","session_id":"cx","tool_name":"Bash","tool_input":{"command":"gh pr view 1","description":"Look at the PR"}})", Agent::Codex);
        auto post = claude::parseHook(R"({"hook_event_name":"PostToolUse","session_id":"cx","tool_name":"Bash","tool_input":{"command":"gh pr view 1"},"tool_response":"ok"})", Agent::Codex);
        auto otherPost = claude::parseHook(R"({"hook_event_name":"PostToolUse","session_id":"cx","tool_name":"Bash","tool_input":{"command":"ls"},"tool_response":"ok"})", Agent::Codex);
        auto claudePerm = claude::parseHook(R"({"hook_event_name":"PermissionRequest","session_id":"cx","tool_name":"Bash","tool_input":{"command":"gh pr view 1","description":"Look at the PR"}})");
        check(perm && post && perm->tool == post->tool, "Codex: the finished call matches its request (description left out)");
        check(otherPost && otherPost->tool != perm->tool && claudePerm && claudePerm->tool != perm->tool, "Codex: other commands differ; Claude Code keys unchanged");

        claude::Center c;
        double t = 3000.0;
        auto feed = [&](const std::optional<claude::HookEvent>& e, double at) { return c.receive(e->kind, e->project, e->session, nullptr, at, e->tool, e->agent); };
        check(feed(perm, t) == nullptr && c.alerts.empty() && c.releaseHeld(t + 1.0) == nullptr, "Codex request waits 1.5 s");
        feed(post, t + 1.2);
        check(c.releaseHeld(t + 2.0) == nullptr && c.alerts.empty(), "approved by itself (the call ran within 1.5 s) -> no bubble");
        feed(perm, t + 10);
        feed(otherPost, t + 10.5);
        const claude::Alert* shown = c.releaseHeld(t + 11.6);
        check(shown && shown->kind == Kind::NeedsYou && shown->agent == Agent::Codex && c.needsAttention(), "still waiting after 1.5 s -> needs-you bubble");
        feed(post, t + 20);
        check(c.alerts.empty(), "closed when its call runs");
        feed(perm, t + 30);
        c.receive(Kind::Done, L"web", L"cx", nullptr, t + 30.5, L"", Agent::Codex);
        c.releaseHeld(t + 32);
        check(c.alerts.size() == 1 && c.alerts[0].kind == Kind::Done, "the turn finished while waiting -> only the done bubble");
        feed(perm, t + 40);
        c.receivePayload(L"resumed\nx\ncx\n0\n", t + 40.5);
        check(c.releaseHeld(t + 42) == nullptr && c.alerts.empty(), "a new prompt while waiting -> nothing");
        check(c.receivePayload(L"needs\nweb\ncx\n0\nabc\ncodex", t + 50) == nullptr && c.releaseHeld(t + 51.6) != nullptr, "Codex payload waits too");
    }
    {   // Adding the hooks to settings.json.
        const std::wstring exe = L"C:\\Users\\a\\Whisku.exe";
        auto fresh = claude::addHooks("", exe);
        check(fresh.result == claude::HookSetup::Added && fresh.added.size() == std::size(claude::HOOK_EVENTS), "no settings -> all 7 hooks");
        auto again = claude::addHooks(fresh.text, exe);
        check(again.result == claude::HookSetup::AlreadySetUp, "second run -> already set up");
        std::string old = "\xEF\xBB\xBF{\n  \"model\": \"opus\",\n  \"n\": 0.1,\n  \"big\": 1234567890123,\n  \"s\": \"tab\\there \\u5f20 \\\"q\\\"\",\n"
                          "  \"hooks\": {\n"
                          "    \"Stop\": [{ \"hooks\": [{ \"type\": \"command\", \"command\": \"C:/Users/a/Whisku.exe\", \"args\": [\"--claude-hook\"], \"async\": true, \"timeout\": 5 }] }],\n"
                          "    \"Notification\": [{ \"hooks\": [{ \"type\": \"command\", \"command\": \"C:/Users/a/Whisku.exe\", \"args\": [\"--claude-hook\"], \"async\": true, \"timeout\": 5 }] }],\n"
                          "    \"PermissionRequest\": [{ \"hooks\": [{ \"type\": \"command\", \"command\": \"C:/Users/a/Whisku.exe\", \"args\": [\"--claude-hook\"], \"async\": true, \"timeout\": 5 }] }],\n"
                          "    \"PostToolUse\": [{ \"matcher\": \"Write|Edit\", \"hooks\": [{ \"type\": \"command\", \"command\": \"prettier --write\" }] }]\n"
                          "  },\n  \"flag\": false,\n  \"none\": null,\n  \"empty\": {}\n}\n";
        auto up = claude::addHooks(old, exe);
        check(up.result == claude::HookSetup::Added && up.added == std::vector<std::string>{ "PostToolUse", "PostToolUseFailure", "UserPromptSubmit", "SessionEnd" },
              "old setup -> the 4 new events added");
        auto v = catlink::JsonReader::parse(up.text);
        const auto* hooks = v ? v->get("hooks") : nullptr;
        const auto* postGroups = hooks ? hooks->get("PostToolUse") : nullptr;
        check(postGroups && postGroups->items.size() == 2 && postGroups->items[0].get("matcher") && postGroups->items[0].get("matcher")->str == "Write|Edit",
              "user's own PostToolUse hook kept, ours appended");
        check(hooks && hooks->get("Stop")->items.size() == 1, "existing Whisku hooks not duplicated");
        check(v && v->keys.size() == 8 && v->keys[0] == "model" && v->keys[7] == "empty", "other settings kept, in their order");
        check(up.text.find("\"n\": 0.1,") != std::string::npos && up.text.find("\"big\": 1234567890123,") != std::string::npos
              && up.text.find("\"flag\": false") != std::string::npos && up.text.find("\"none\": null") != std::string::npos
              && up.text.find("\"empty\": {}") != std::string::npos, "numbers, booleans, null and {} written back as they were");
        check(v && v->get("s") && v->get("s")->str == "tab\there \xe5\xbc\xa0 \"q\"", "escapes and non-ASCII text survive");
        check(up.text.find("\"command\": \"C:/Users/a/Whisku.exe\",\n") != std::string::npos && up.text.find("\"async\": true") != std::string::npos,
              "new entry: exe with forward slashes, async");
        check(claude::addHooks("{ not json", exe).result == claude::HookSetup::Unreadable, "invalid JSON -> left alone");
        check(claude::addHooks(R"({"hooks": []})", exe).result == claude::HookSetup::Unreadable, "odd hooks shape -> left alone");
        check(claude::addHooks("[1]", exe).result == claude::HookSetup::Unreadable, "not an object -> left alone");
    }
    {   // End to end: the real hook process finds a stand-in Whiskerkey window and delivers the event.
        WNDCLASSEXW wc = { sizeof(wc) };
        wc.lpfnWndProc = claudeTestWndProc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = TRAY_OWNER_CLASS;
        RegisterClassExW(&wc);
        std::wstring got;
        double secs = 0;
        DWORD code = runHookProcess(R"({"hook_event_name":"Stop","cwd":"C:\\Users\\a\\x_project","session_id":"e2e"})", secs);
        check(code == 0, "hook exits 0 with no Whiskerkey running");   // window not created yet
        HWND w = CreateWindowExW(0, TRAY_OWNER_CLASS, L"WhiskerkeyTray", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, wc.hInstance, nullptr);
        SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)&got);
        code = runHookProcess(R"({"hook_event_name":"Stop","cwd":"C:\\Users\\a\\x_project","session_id":"e2e"})", secs);
        check(code == 0 && got.rfind(L"done\nx_project\ne2e\n", 0) == 0, "hook process -> WM_COPYDATA delivered");
        report += "      hook process took " + std::to_string((int)(secs * 1000)) + " ms\r\n";
        got.clear();
        code = runHookProcess("garbage", secs);
        check(code == 0 && got.empty(), "garbage input: exit 0, nothing sent");
        DestroyWindow(w);
    }
    std::wstring snippet = claude::settingsSnippet(L"C:\\Users\\a\\Whiskerkey.exe");
    check(snippet.find(L"\"command\": \"C:/Users/a/Whiskerkey.exe\", \"args\": [\"--claude-hook\"]") != std::wstring::npos, "settings snippet uses exec form");
    {   // After the rename to Whisku.exe, hooks that start Whiskerkey.exe are pointed at the new exe.
        std::string before = catlink::narrow(snippet) + R"({"x": "C:\\Users\\a\\whiskerkey.EXE", "keep": "D:/Other/Whiskerkey.exe"})";
        std::string after = claude::pointHooks(before, "C:\\Users\\a\\Whiskerkey.exe", "C:\\Users\\a\\Whisku.exe");
        size_t n = 0;
        for (size_t p = 0; (p = after.find("\"C:/Users/a/Whisku.exe\", \"args\": [\"--claude-hook\"]", p)) != std::string::npos; ++p) ++n;
        check(n == std::size(claude::HOOK_EVENTS) && after.find("C:/Users/a/Whiskerkey.exe") == std::string::npos, "renamed exe: every hook points at Whisku.exe");
        check(after.find(R"("C:\\Users\\a\\Whisku.exe")") != std::string::npos, "renamed exe: escaped backslash path, any case, replaced too");
        check(after.find("D:/Other/Whiskerkey.exe") != std::string::npos, "renamed exe: another folder's exe is left alone");
        check(claude::pointHooks("{}", "C:\\a\\Whiskerkey.exe", "C:\\a\\Whisku.exe") == "{}", "renamed exe: nothing to change -> unchanged");
    }
    check(catlink::JsonReader::parse(catlink::narrow(snippet)).has_value(), "settings snippet is valid JSON");
    {   // Codex: the same events (plus Interrupt) in its own hooks.json, run through a shell; bubbles say "Codex ·".
        using claude::Agent;
        auto cperm = claude::parseHook(R"({"hook_event_name":"PermissionRequest","cwd":"C:\\a\\web","session_id":"thr_1","turn_id":"t1","tool_name":"shell","tool_input":{"command":"del x"}})", Agent::Codex);
        auto cpost = claude::parseHook(R"({"hook_event_name":"PostToolUse","cwd":"C:\\a\\web","session_id":"thr_1","turn_id":"t1","tool_name":"shell","tool_use_id":"u1","tool_input":{"command":"del x"},"tool_response":"ok"})", Agent::Codex);
        auto cint = claude::parseHook(R"({"hook_event_name":"Interrupt","cwd":"C:\\a\\web","session_id":"thr_1","turn_id":"t1"})", Agent::Codex);
        check(cperm && cpost && cperm->agent == Agent::Codex && cperm->kind == Kind::NeedsYou && cpost->kind == Kind::ToolDone && cpost->tool == cperm->tool,
              "Codex: PermissionRequest/PostToolUse map like Claude Code's, keys match");
        check(cint && cint->kind == Kind::Resumed, "Codex: Interrupt (stopped or declined) closes the session's bubbles");
        claude::Center c;
        c.receivePayload(L"needs\nweb\nthr_1\n0\n" + cperm->tool + L"\ncodex", 3000.0);
        auto a = c.releaseHeld(3001.6);   // a Codex request shows after its 1.5 s wait
        check(a && a->agent == Agent::Codex && a->text().rfind(L"Codex \u00B7 web", 0) == 0, "Codex: payload -> bubble 'Codex \u00B7 web …'");
        c.receivePayload(L"resumed\nweb\nthr_1\n0\n\ncodex", 3002.0);
        check(c.alerts.empty(), "Codex: Interrupt payload closes it");
        check(claude::codexCommand(L"C:\\Tools\\Whisku.exe") == L"C:\\Tools\\Whisku.exe --agent-hook codex", "Codex: command without spaces needs no quotes");
        check(claude::codexCommand(L"C:\\No Such Dir\\Whisku.exe") == L"\"C:\\No Such Dir\\Whisku.exe\" --agent-hook codex", "Codex: a path with spaces (no short name) is quoted");
        auto fresh = claude::addHooks("", L"C:\\Tools\\Whisku.exe", Agent::Codex);
        check(fresh.result == claude::HookSetup::Added && fresh.added.size() == std::size(claude::CODEX_HOOK_EVENTS), "Codex: no hooks.json -> all 6 events");
        check(fresh.text.find("\"matcher\": \"^request_permissions$\"") != std::string::npos, "Codex: PreToolUse is limited to request_permissions");
        auto pre = claude::parseHook(R"({"hook_event_name":"PreToolUse","session_id":"thr_2","tool_name":"request_permissions","tool_input":{"permissions":"x","reason":"y"}})", Agent::Codex);
        auto preOther = claude::parseHook(R"({"hook_event_name":"PreToolUse","session_id":"thr_2","tool_name":"shell","tool_input":{"command":"ls"}})", Agent::Codex);
        auto postPerm = claude::parseHook(R"({"hook_event_name":"PostToolUse","session_id":"thr_2","tool_name":"request_permissions","tool_input":{"reason":"y","permissions":"x"},"tool_response":"ok"})", Agent::Codex);
        check(pre && pre->kind == Kind::NeedsYou && !preOther && postPerm && postPerm->tool == pre->tool,
              "Codex app: request_permissions -> needs you, closed by its PostToolUse; other tools ignored");
        check(fresh.text.find("\"command\": \"C:\\\\Tools\\\\Whisku.exe --agent-hook codex\"") != std::string::npos && fresh.text.find("\"args\"") == std::string::npos,
              "Codex: a shell command, no args");
        check(claude::addHooks(fresh.text, L"C:\\Tools\\Whisku.exe", Agent::Codex).result == claude::HookSetup::AlreadySetUp, "Codex: second run -> already set up");
        auto mixed = claude::addHooks(R"({"description":"mine","hooks":{"Stop":[{"hooks":[{"type":"command","command":"notify.cmd"}]},{"hooks":[{"type":"command","command":"C:/x/Whisku.exe","args":["--claude-hook"]}]}]}})",
                                      L"C:\\Tools\\Whisku.exe", Agent::Codex);
        auto v = catlink::JsonReader::parse(mixed.text);
        check(mixed.result == claude::HookSetup::Added && mixed.added.size() == 6 && v && v->get("description") && v->get("hooks")->get("Stop")->items.size() == 3,
              "Codex: a Claude Code hook doesn't count; the user's own hooks and description are kept");
        check(catlink::JsonReader::parse(catlink::narrow(claude::settingsSnippet(L"C:\\Tools\\Whisku.exe", Agent::Codex))).has_value(), "Codex: copied snippet is valid JSON");
    }
    report += failures == 0 ? "RESULT: all passed\r\n" : "RESULT: " + std::to_string(failures) + " failed\r\n";
    save();
    textcache::shutdownGdiplus(gdipToken);
    return failures == 0 ? 0 : 1;
}

/// `Whiskerkey.exe --break-selftest`: the break reminder rules (same cases as the macOS test), the
/// tiny-movement filter, and the bubble's buttons. Writes whisku-break-selftest.txt; exit code 0 = pass.
int runBreakSelfTest() {
    Gdiplus::GdiplusStartupInput gdipInput;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipInput, nullptr);
    std::string report;
    int failures = 0;
    auto save = [&] {
        HANDLE f = CreateFileW(L"whisku-break-selftest.txt", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) { DWORD n = 0; WriteFile(f, report.data(), (DWORD)report.size(), &n, nullptr); CloseHandle(f); }
    };
    auto check = [&](bool ok, const std::string& what) {
        report += (ok ? "PASS  " : "FAIL  ") + what + "\r\n";
        if (!ok) ++failures;
        save();
    };
    report += "started\r\n";
    save();
    using breaks::Logic; using breaks::Phase; using breaks::Button;
    const double H = 3600, M = 60;
    auto work = [](Logic& l, double from, double to) {
        for (double t = from; t < to; t += 1) { if ((long long)t % 20 == 0) l.noteInput(t); l.tick(t); }
    };
    auto idle = [](Logic& l, double from, double to) { for (double t = from; t < to; t += 1) l.tick(t); };
    auto shownAt = [](const Logic& l, double t) { return l.bubbleShownAt && *l.bubbleShownAt == t; };

    {   // first reminder after 1 h; ignored; I've rested
        Logic l(H, 0);
        work(l, 0, H - 1);
        check(l.phase == Phase::Work && !l.bubbleShownAt, "no reminder before 1 h");
        work(l, H - 1, H + 1);
        check(l.phase == Phase::Remind && shownAt(l, H) && !l.bubbleOffersRested, "first reminder at 1 h, without I've rested");
        check(l.isWaving(H + 6.9) && !l.isWaving(H + 7.1), "waves for 7 s");
        work(l, H + 1, H + 31);
        check(!l.bubbleShownAt && l.phase == Phase::Remind, "bubble gone after 30 s, still reminding (ignored)");
        work(l, H + 31, H + 30 * M + 1);
        check(shownAt(l, H + 30 * M) && l.bubbleOffersRested && l.remindersShown == 2, "ignored + working: second reminder 30 min later, with I've rested");
        l.tap(Button::Rested, H + 30 * M + 5);
        check(l.phase == Phase::Work && l.workStart == H + 30 * M + 5 && !l.bubbleShownAt, "I've rested -> work, fresh timer");
        work(l, H + 30 * M + 6, 2 * H + 30 * M + 4);
        check(l.phase == Phase::Work, "no reminder until a full hour after I've rested");
        work(l, 2 * H + 30 * M + 4, 2 * H + 30 * M + 7);
        check(l.phase == Phase::Remind && !l.bubbleOffersRested, "next round starts with a first reminder again");
    }
    {   // Later
        Logic l(H, 0);
        work(l, 0, H + 2);
        l.tap(Button::Later, H + 3);
        check(l.phase == Phase::Remind && !l.bubbleShownAt, "Later -> remind, bubble closed");
        work(l, H + 4, H + 30 * M + 1);
        check(shownAt(l, H + 30 * M) && l.bubbleOffersRested, "Later: next reminder in 30 min, with I've rested");
    }
    {   // OK, save for 25 s, then away
        Logic l(H, 0);
        work(l, 0, H + 2);
        l.tap(Button::Ok, H + 3);
        for (double s : { 5.0, 12.0, 20.0, 28.0 }) { l.noteInput(H + s); l.tick(H + s); }
        check(l.okAt.has_value() && l.phase == Phase::Remind, "input during the 30 s after OK is ignored");
        idle(l, H + 29, H + 28 + 2 * M - 1);
        check(l.phase == Phase::Remind, "not yet a break 1:59 after the last input");
        idle(l, H + 28 + 2 * M - 1, H + 28 + 2 * M + 1);
        check(l.phase == Phase::Rest && !l.bubbleShownAt, "OK + 2 min without input -> break");
        idle(l, H + 3 * M, H + 20 * M);
        check(l.phase == Phase::Rest, "stays on a break while away");
        l.noteInput(H + 20 * M);
        check(l.phase == Phase::Work && l.workStart == H + 20 * M, "back -> work, fresh timer");
    }
    {   // OK, then keeps working
        Logic l(H, 0);
        work(l, 0, H + 2);
        l.tap(Button::Ok, H + 3);
        work(l, H + 4, H + 30 * M + 1);
        check(l.phase == Phase::Remind && !l.okAt, "OK + keeps working -> still reminding");
        check(shownAt(l, H + 30 * M) && l.bubbleOffersRested, "OK + keeps working: reminder 30 min later, with I've rested");
    }
    {   // OK, back within 2 min; then thinking for 5 min
        Logic l(H, 0);
        work(l, 0, H + 2);
        l.tap(Button::Ok, H + 3);
        idle(l, H + 4, H + 3 + 100);
        l.noteInput(H + 3 + 100);
        check(l.phase == Phase::Remind && !l.okAt, "OK + back after 1:40 -> still reminding");
        idle(l, H + 104, H + 104 + 5 * M);
        check(l.phase == Phase::Remind, "after that, 5 min without input is not a break");
    }
    {   // OK, back after 3 min
        Logic l(H, 0);
        work(l, 0, H + 2);
        l.tap(Button::Ok, H + 3);
        idle(l, H + 4, H + 3 + 3 * M);
        l.noteInput(H + 3 + 3 * M);
        check(l.phase == Phase::Work && l.workStart == H + 3 + 3 * M, "OK + back after 3 min -> work");
    }
    {   // ignored: 14 min without input is thinking, 15 min is a break
        Logic l(H, 0);
        work(l, 0, H + 2);
        idle(l, H + 2, H + 2 + 14 * M);
        check(l.phase == Phase::Remind, "ignored + 14 min without input: still reminding");
        idle(l, H + 2 + 14 * M, H + 2 + 15 * M + 2);
        check(l.phase == Phase::Rest, "ignored + 15 min without input -> break");
    }
    {   // work: a 14 min pause keeps the timer, 15 min resets it
        Logic l(H, 0);
        work(l, 0, 20 * M);
        idle(l, 20 * M, 34 * M);
        l.noteInput(34 * M);
        check(l.phase == Phase::Work && l.workStart == 0, "14 min pause in work: timer keeps counting");
        idle(l, 34 * M, 49 * M + 1);
        check(l.phase == Phase::Rest, "15 min pause in work -> break");
        l.noteInput(50 * M);
        check(l.workStart == 50 * M, "back after the break: fresh timer");
    }
    {   // locked screen
        Logic l(H, 0);
        work(l, 0, 30 * M);
        l.screenLocked(30 * M);
        idle(l, 30 * M, 31 * M);
        l.screenUnlocked(31 * M); l.noteInput(31 * M);
        check(l.phase == Phase::Work && l.workStart == 0, "locked 1 min: not a break");
        l.screenLocked(40 * M);
        idle(l, 40 * M, 42 * M + 1);
        check(l.phase == Phase::Rest, "locked 2 min -> break");
        l.screenUnlocked(45 * M); l.noteInput(45 * M);
        check(l.phase == Phase::Work && l.workStart == 45 * M, "unlock + input: fresh timer");
    }
    {   // asleep (no ticks while asleep)
        Logic l(H, 0);
        work(l, 0, 50 * M);
        l.willSleep(50 * M);
        l.didWake(60 * M);
        check(l.phase == Phase::Rest, "asleep 10 min -> break, seen at wake");
        l.noteInput(60 * M + 5);
        check(l.phase == Phase::Work && l.workStart == 60 * M + 5, "first input after waking: fresh timer");
        l.willSleep(70 * M);
        l.didWake(71 * M);
        l.noteInput(71 * M);
        check(l.phase == Phase::Work && l.workStart == 60 * M + 5, "asleep 1 min: not a break");
    }
    {   // no reminder while locked
        Logic l(H, 0);
        work(l, 0, H - 30);
        l.screenLocked(H - 30);
        idle(l, H - 30, H + 60);
        check(!l.bubbleShownAt && l.remindersShown == 0, "no reminder while the screen is locked");
    }
    {   // settings
        Logic l(H, 0);
        work(l, 0, H + 2);
        l.setInterval(2 * H, H + 2);
        check(l.phase == Phase::Work && !l.bubbleShownAt, "raising the setting past the time worked stops reminding");
        l.setInterval(0, H + 3);
        work(l, H + 3, 4 * H);
        check(l.phase == Phase::Work && l.remindersShown == 0, "Off: never reminds");
        l.setInterval(30 * M, 4 * H);
        work(l, 4 * H, 4 * H + 2);
        check(l.phase == Phase::Remind, "turning it back on with less than the time worked reminds right away");
    }
    {   // the clock, tiny movements, the bubble's buttons and the preview
        double a = breaks::clock();
        check(a > 0 && breaks::clock() >= a, "GetTickCount64 clock");
        breaks::Center c;
        c.begin(60, 0);
        POINT p = {}; GetCursorPos(&p);
        c.logic.lastInput = 0;
        c.step({ p.x + 5, p.y + 5 }, 100);
        check(c.logic.lastInput == 0, "a 7 px nudge is not input");
        c.step({ p.x + 14, p.y }, 101);
        check(c.logic.lastInput == 101, "a 14 px move is input");

        breaks::Center v;
        double t = breaks::clock();
        v.begin(60, t);
        l10n::useForTest(L"en");
        check(breaks::spokenDuration(60) == L"1 minute" && breaks::spokenDuration(1800) == L"30 minutes" &&
              breaks::spokenDuration(3600) == L"1 hour" && breaks::spokenDuration(5400) == L"1 hour 30 min" &&
              breaks::spokenDuration(7200) == L"2 hours", "spoken durations");
        v.showPreview(t);
        check(v.isShowingBubble() && v.isWaving(t + 1), "preview shows the bubble and waves");
        std::vector<Button> found;
        for (float x = 0; x < CatPhysics::CanvasWidth; x += 2) {
            Button b = v.hit({ x, 46.0f + 21.0f - 16.0f });
            if (b != Button::None && (found.empty() || found.back() != b)) found.push_back(b);
        }
        check(found == std::vector<Button>{ Button::Ok, Button::Later, Button::Rested }, "buttons hit-test left to right: OK, Later, I've rested");
        bool onBubble = false;
        v.hit({ CatPhysics::SeatAnchor.x, 46.0f + 21.0f - 40.0f }, &onBubble);
        check(onBubble, "the title row is part of the bubble (clicks don't fall through)");
        v.tap(Button::Ok, t + 2);
        check(v.isShowingBubble() && !v.isWaving(t + 2), "OK in the preview: 'enjoy your break' shows");
        l10n::useForTest(L"zh-Hans");
        v.showPreview(t + 3);
        v.tap(Button::Later, t + 4);
        check(!v.isShowingBubble(), "Later in the preview closes it");
        check(v.logic.phase == Phase::Work && v.logic.remindersShown == 0, "preview taps don't change the real state");
        l10n::useForTest(nullptr);
    }
    report += failures == 0 ? "RESULT: all passed\r\n" : "RESULT: " + std::to_string(failures) + " failed\r\n";
    save();
    textcache::shutdownGdiplus(gdipToken);
    return failures == 0 ? 0 : 1;
}

bool copySettingsKey(const wchar_t* from, const wchar_t* to, bool deleteOld);   // defined with the migration below

/// `Whisku.exe --update-selftest`: version rules, release parsing, and a real download through
/// GitHub (upstream's latest release has the same file names). Writes whisku-update-selftest.txt.
#ifndef PW_RENDERFULLCONTENT
#define PW_RENDERFULLCONTENT 0x00000002
#endif

/// A window as the screen shows it, saved as a PNG (for checking the settings window's layout).
void saveWindowPng(HWND hwnd, const std::wstring& path) {
    RECT r;
    GetWindowRect(hwnd, &r);
    int w = r.right - r.left, h = r.bottom - r.top;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, w, h);
    HGDIOBJ old = SelectObject(mem, bmp);
    PrintWindow(hwnd, mem, PW_RENDERFULLCONTENT);
    SelectObject(mem, old);
    {
        Gdiplus::Bitmap image(bmp, nullptr);
        CLSID png;
        if (pngEncoder(png)) image.Save(path.c_str(), &png, nullptr);
    }
    DeleteObject(bmp);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
}

/// `Whisku.exe --settings-selftest`: the short menu and the settings window (every tab, both languages,
/// with a picture of each: whisku-settings-<tab>-<en|zh>.png). Results in whisku-settings-selftest.txt.
int runSettingsSelfTest() {
    Gdiplus::GdiplusStartupInput gdipInput;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipInput, nullptr);
    std::string report;
    int failures = 0;
    auto save = [&] {
        HANDLE f = CreateFileW(L"whisku-settings-selftest.txt", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) { DWORD n = 0; WriteFile(f, report.data(), (DWORD)report.size(), &n, nullptr); CloseHandle(f); }
    };
    auto check = [&](bool ok, const std::string& what) {
        report += (ok ? "PASS  " : "FAIL  ") + what + "\r\n";
        if (!ok) ++failures;
        save();
    };
    auto pump = [](int ms) {
        double until = nowSeconds() + ms / 1000.0;
        MSG m;
        do {
            while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageW(&m); }
            Sleep(10);
        } while (nowSeconds() < until);
    };
    report += "started\r\n";
    save();
    l10n::Language languageBefore = l10n::current();
    AppState& app = *new AppState();   // never freed: the test process just exits
    g_app = &app;
    app.breaks.begin(60, breaks::clock());
    namespace ui = settingsui;

    {   // The short menu.
        l10n::set(l10n::Language::English);
        HMENU m = buildContextMenu(app);
        std::vector<std::wstring> items;
        std::string list;
        for (int i = 0; i < GetMenuItemCount(m); ++i) {
            wchar_t buf[256] = {};
            GetMenuStringW(m, i, buf, 256, MF_BYPOSITION);
            items.push_back(buf);
            if (buf[0]) list += catlink::narrow(buf) + " | ";
        }
        DestroyMenu(m);
        auto has = [&](const wchar_t* part) { for (auto& t : items) if (t.find(part) != std::wstring::npos) return true; return false; };
        report += "      menu: " + list + "\r\n";
        check(has(L"Keys today"), "menu: keys today");
        check(has(L"Working for") && has(L"Next break at"), "menu: the break timer (working time and next break)");
        check(has(L"Show my cat") && !has(L"Cats to show") && !has(L"Pause sharing"), "menu: Cat Link off -> 'Show my cat', no 'Cats to show' or pause");
        check(has(L"Cat look") && has(L"Move to corner") && has(L"Settings (Cat Link and more)") && has(L"Quit Whisku"), "menu: cat look, corner, settings, quit");
        check(has(L"About Whisku"), "menu: About Whisku");
        check(!has(L"click-through") && !has(L"KPM") && !has(L"Pets") && !has(L"Eye color"), "menu: no click-through, KPM, pets or old submenus");
        check(items.size() <= 14, "menu: short (" + std::to_string(items.size()) + " lines)");
    }
    {   // The tray icon as the taskbar shows it: one color, white on a dark taskbar and near-black on a light
        // one, drawn at the tray's size. Picture: whisku-settings-tray-icon.png (16, 20, 24 and 32 px, for
        // 100-200 % scaling, and the 16 px one enlarged so its pixels show).
        report += "      tray icon: " + std::to_string(trayIconSize()) + " px here, taskbar "
                  + (taskbarIsLight() ? "light" : "dark") + "\r\n";
        refreshTrayIcon(app);
        HICON first = app.trayIcon;
        refreshTrayIcon(app);
        bool kept = app.trayIcon == first;
        app.trayIconLight = !app.trayIconLight;   // as if the taskbar had just switched
        refreshTrayIcon(app);
        check(first && kept && app.trayIcon != first && app.trayIconLight == taskbarIsLight(),
              "tray: the icon is drawn once, and again when the taskbar switches between light and dark");

        const int sizes[] = { 16, 20, 24, 32 }, W = 236, rowH = 80, H = 2 * rowH, firstX = 88;
        const DWORD bar[2] = { 0x1C1C1C, 0xEEEEEE }, ink[2] = { 0xFFFFFF, 0x1B1B1F };   // 0xRRGGBB, dark / light
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
        bi.bmiHeader.biWidth = W;
        bi.bmiHeader.biHeight = -H;   // top-down
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HDC dc = CreateCompatibleDC(nullptr);
        HBITMAP sheet = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        HGDIOBJ oldBmp = SelectObject(dc, sheet);
        for (int light = 0; light < 2; ++light) {
            int y0 = light * rowH, x = firstX;
            RECT row = { 0, y0, W, y0 + rowH };
            DWORD c = bar[light];
            HBRUSH b = CreateSolidBrush(RGB(c >> 16, (c >> 8) & 0xFF, c & 0xFF));
            FillRect(dc, &row, b);
            DeleteObject(b);
            for (int size : sizes) {
                HICON icon = createCatTrayIcon(size, light != 0);
                DrawIconEx(dc, x, y0 + (rowH - size) / 2, icon, size, size, 0, nullptr, DI_NORMAL);
                DestroyIcon(icon);
                x += size + 16;
            }
        }
        GdiFlush();
        // How far a pixel is from the icon's color toward the taskbar's: 0 = icon, 1 = taskbar.
        auto away = [&](int x, int y, int light) {
            double p = (((const DWORD*)bits)[y * W + x] >> 8) & 0xFF, i = (ink[light] >> 8) & 0xFF, t = (bar[light] >> 8) & 0xFF;
            return (p - i) / (t - i);
        };
        for (int light = 0; light < 2; ++light) {
            const char* name = light ? "light" : "dark";
            int x32 = firstX + 16 + 16 + 20 + 16 + 24 + 16, y32 = light * rowH + 24;   // the 32 px icon
            auto icon = [&](int x, int y) { return away(x32 + x, y32 + y, light) < 0.1; };
            auto taskbar = [&](int x, int y) { return away(x32 + x, y32 + y, light) > 0.9; };
            check(icon(16, 26) && taskbar(0, 0) && taskbar(16, 4),
                  std::string("tray: the cat on a ") + name + " taskbar is " + (light ? "near-black" : "white") + ", around it the taskbar shows");
            check(taskbar(9, 17) && taskbar(22, 17) && icon(11, 17) && icon(20, 17),
                  std::string("tray: see-through eyes with slit pupils (32 px, ") + name + ")");
            // At 16 px each eye still shows the taskbar, with a pupil in the middle.
            int x16 = firstX, y16 = light * rowH + 32;
            bool eyes = true;
            for (double cx : { 6.3, 11.7 }) {
                double s = 16 / 18.0, most = 0;
                for (int y = (int)((10 - 1.85) * s); y <= (int)((10 + 1.85) * s); ++y)
                    for (int x = (int)((cx - 1.85) * s); x <= (int)((cx + 1.85) * s); ++x)
                        most = std::max(most, away(x16 + x, y16 + y, light));
                eyes = eyes && most > 0.6 && away(x16 + (int)(cx * s), y16 + (int)(10 * s), light) < 0.25;
            }
            check(eyes, std::string("tray: the eyes and pupils still show at 16 px (") + name + ")");
            // The 16 px icon, 4x (nearest neighbor), at the left.
            SetStretchBltMode(dc, COLORONCOLOR);
            StretchBlt(dc, 8, light * rowH + 8, 64, 64, dc, x16, y16, 16, 16, SRCCOPY);
        }
        SelectObject(dc, oldBmp);
        {
            Gdiplus::Bitmap image(sheet, nullptr);
            CLSID png;
            if (pngEncoder(png)) image.Save(L"whisku-settings-tray-icon.png", &png, nullptr);
        }
        DeleteObject(sheet);
        DeleteDC(dc);
    }
    {   // Cat Link: a friend touching our cat's tail. Their count is followed, so a network pause doesn't start it over
        // (our own touches do start over after a pause, as before).
        CatPhysics remote, own;
        double t0 = nowSeconds() + 100.0;
        for (double t : { 0.0, 0.4, 2.5 }) remote.registerRemoteTailTouch(t, t0 + t);   // 2.1 s with nothing in between
        for (double t : { 0.0, 0.4, 2.5 }) own.registerTailTouch(t0 + t);
        double held = remote.tailTouchHeld(t0 + 2.5), ownHeld = own.tailTouchHeld(t0 + 2.5);
        report += "      tail touches after a 2.1 s pause: friend's " + std::to_string(held) + " s, own " + std::to_string(ownHeld) + " s\r\n";
        check(std::fabs(held - 2.5) < 0.01 && ownHeld < 0.01, "cat link: a friend's tail touches keep their count through a network pause");
        check(remote.tailTouchHeld(t0 + 2.5 + 0.7) < 0.0, "cat link: a friend's tail touches end 0.6 s after the last one");
    }
    {   // A friend's cat follows our cat's size (Settings › Cat › Size), keeping its bottom centre.
        HWND friendWnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP, 300, 200,
                                         (int)std::round(CatPhysics::CanvasWidth * 1.2f), (int)std::round(CatPhysics::CanvasHeight * 1.2f),
                                         nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        RECT before = {}, after = {};
        GetWindowRect(friendWnd, &before);
        float scaleBefore = app.settings.scale;
        HWND ownBefore = app.hwnd;
        app.hwnd = nullptr;   // only the friend's window is checked here
        app.friendCat.hwnd = friendWnd;
        app.settings.scale = 0.7f;
        applyWindowScaleAndPosition(app, true, false);
        GetWindowRect(friendWnd, &after);
        int wantW = (int)std::round(CatPhysics::CanvasWidth * 0.7f), wantH = (int)std::round(CatPhysics::CanvasHeight * 0.7f);
        report += "      friend's cat: " + std::to_string(before.right - before.left) + "x" + std::to_string(before.bottom - before.top)
                  + " -> " + std::to_string(after.right - after.left) + "x" + std::to_string(after.bottom - after.top) + "\r\n";
        check(after.right - after.left == wantW && after.bottom - after.top == wantH,
              "cat link: a friend's cat changes size with ours");
        check(std::abs((after.left + after.right) / 2 - (before.left + before.right) / 2) <= 1 && after.bottom == before.bottom,
              "cat link: a friend's cat keeps its bottom centre when it changes size");
        app.friendCat.hwnd = nullptr;
        app.hwnd = ownBefore;
        app.settings.scale = scaleBefore;
        DestroyWindow(friendWnd);
    }
    {   // Settings › About › Report a bug: GitHub's form, with the version and the system filled in.
        std::string url = catlink::narrow(ui::bugReportUrl());
        report += "      bug report: " + url + "\r\n";
        check(url.rfind("https://github.com/whisku-app/whisku/issues/new?template=bug.yml&version=", 0) == 0
              && url.find("&system=Windows%20") != std::string::npos && url.find("language%20en") != std::string::npos,
              "about: the bug report link names the form, the version and the system");
        std::string mail = catlink::narrow(ui::bugReportMailUrl());
        report += "      bug email: " + mail + "\r\n";
        check(mail.rfind("mailto:support@whisku.app?subject=Whisku%20bug%20report&body=", 0) == 0
              && mail.find("%0D%0AWhisku%20") != std::string::npos && mail.find("Windows%20") != std::string::npos,
              "about: the bug email goes to the support address, with the version and the system");
    }
    for (const auto& choice : l10n::choices()) {   // every language with text ("zh" = Simplified Chinese, as before)
        const wchar_t* code = l10n::codeOf(choice.language);
        if (!code) continue;
        std::wstring tag = std::wstring(code) == L"zh-Hans" ? L"zh" : code;
        l10n::set(choice.language);
        std::string t8 = catlink::narrow(tag);
        for (int i = 0; i < (int)std::size(ui::Habits); ++i)   // the picture of Fun shows the longest name
            if (wcslen(ui::Habits[i].name()) > wcslen(ui::Habits[ui::state().habit].name())) ui::state().habit = i;
        ui::open(app, ui::General);
        pump(300);
        HWND w = ui::state().hwnd;
        check(w && IsWindowVisible(w), "settings window opens (" + t8 + ")");
        if (!w) continue;
        for (int t = 0; t < ui::TabCount; ++t) {
            double t0 = nowSeconds();
            ui::showTab(t);
            double ms = (nowSeconds() - t0) * 1000.0;
            pump(150);
            RECT client;
            GetClientRect(w, &client);
            bool onlyThis = true;
            for (int o = 0; o < ui::TabCount; ++o) for (HWND c : ui::state().pages[o]) if ((IsWindowVisible(c) != FALSE) != (o == t)) onlyThis = false;
            std::string name = catlink::narrow(ui::tabTitle(t)) + " (" + t8 + ")";
            check(onlyThis, name + ": only its page is visible");
            check(client.bottom == ui::state().pageHeight[t], name + ": the window fits the page (" + std::to_string(client.bottom) + " px)");
            check(ms < 50.0, name + ": switching took " + std::to_string((int)ms) + " ms");
            saveWindowPng(w, L"whisku-settings-" + std::to_wstring(t) + L"-" + tag + L".png");
        }
        check(ui::tallestPage() < MulDiv(860, (int)ui::state().dpi, 96), "every tab fits on a 1080p screen (" + t8 + ")");
        {
            HWND list = GetDlgItem(w, ui::IdHabit);
            COMBOBOXINFO info = { sizeof(info) };
            GetComboBoxInfo(list, &info);
            HDC dc = GetDC(list);
            HGDIOBJ old = SelectObject(dc, (HFONT)SendMessageW(list, WM_GETFONT, 0, 0));
            LONG longest = 0;
            for (const ui::Habit& habit : ui::Habits) {
                SIZE size = {};
                GetTextExtentPoint32W(dc, habit.name(), (int)wcslen(habit.name()), &size);
                longest = std::max(longest, size.cx);
            }
            SelectObject(dc, old);
            ReleaseDC(list, dc);
            const LONG room = info.rcItem.right - info.rcItem.left;
            check(room >= longest, "Fun: every habit's name fits in the closed list (" + t8 + ", " + std::to_string(longest) + " of " + std::to_string(room) + " px)");
        }
        wchar_t address[64] = {};
        GetWindowTextW(GetDlgItem(w, ui::IdSupportAddress), address, 64);
        check(std::wstring(address).find(ui::SupportAddress) != std::wstring::npos, "about: shows the support address (" + t8 + ")");
        RECT addressRect = {}, updateRect = {};
        GetWindowRect(GetDlgItem(w, ui::IdSupportAddress), &addressRect);
        GetWindowRect(GetDlgItem(w, ui::IdCheckUpdate), &updateRect);
        check(addressRect.bottom <= updateRect.top, "about: the support address is on the version's line, above Check for updates (" + t8 + ")");
        wchar_t credit[512] = {};
        GetWindowTextW(GetDlgItem(w, ui::IdCredit), credit, 512);
        std::wstring link = std::wstring(L"<a href=\"") + ui::KuroCatUrl + L"\">" + ui::KuroCatName + L"</a>";
        check(std::wstring(credit).find(link) != std::wstring::npos, "about: the credit links KuroCat v1.3.3 to its release page (" + t8 + ")");
        RECT creditRect = {}, inside = {};
        HWND creditLink = GetDlgItem(w, ui::IdCredit);
        GetWindowRect(creditLink, &creditRect);
        MapWindowPoints(nullptr, w, reinterpret_cast<POINT*>(&creditRect), 2);
        GetClientRect(w, &inside);
        check(creditRect.bottom <= inside.bottom, "about: the credit isn't cut off at the bottom (" + t8 + ")");
        wchar_t licensesLink[128] = {};
        GetWindowTextW(GetDlgItem(w, ui::IdLicenses), licensesLink, 128);
        check(std::wstring(licensesLink).find(Loc::licenses()) != std::wstring::npos, "about: the Licenses link (" + t8 + ")");
        if (tag == L"en") {   // the Licenses window: both files, whole, with no line wrapped
            ui::licenses::open(w);
            pump(300);
            HWND lw = ui::licenses::window();
            HWND edit = lw ? GetDlgItem(lw, ui::licenses::IdText) : nullptr;
            std::wstring all(edit ? GetWindowTextLengthW(edit) + 1 : 1, L'\0');
            if (edit) all.resize(GetWindowTextW(edit, all.data(), (int)all.size()));
            report += "      licenses: " + std::to_string(all.size()) + " characters\r\n";
            check(all.rfind(L"This project started from KuroCat v1.3.3 by chanke17", 0) == 0 && all.find(L"\r\nMIT License\r\n") != std::wstring::npos
                  && all.find(L"GNU GENERAL PUBLIC LICENSE") != std::wstring::npos && all.find(L"END OF TERMS AND CONDITIONS") != std::wstring::npos,
                  "licenses: the window shows LICENSE-MIT, then the whole GPL-3.0");
            size_t lines = 1;
            for (size_t at = all.find(L"\r\n"); at != std::wstring::npos; at = all.find(L"\r\n", at + 2)) ++lines;
            LRESULT shown = edit ? SendMessageW(edit, EM_GETLINECOUNT, 0, 0) : 0;
            check(shown == (LRESULT)lines, "licenses: no line wraps (" + std::to_string(shown) + " lines shown, " + std::to_string(lines) + " in the text)");
            if (lw) {
                saveWindowPng(lw, L"whisku-settings-licenses.png");
                DestroyWindow(lw);
            }
            check(!ui::licenses::window(), "licenses: closing the window forgets it, so the link opens a new one");
        }
        DestroyWindow(w);
        pump(100);
    }
    {   // Changes apply at once.
        l10n::set(l10n::Language::English);
        ui::open(app, ui::Fun);
        pump(200);
        HWND w = ui::state().hwnd;
        bool bubbles = app.settings.showKeyBadges;
        SendMessageW(GetDlgItem(w, ui::IdKeyBubbles), BM_CLICK, 0, 0);
        check(app.settings.showKeyBadges != bubbles, "Fun: clicking 'Show key bubbles' changes it at once");
        check(!CatSettings().fullScreenOverlay, "General: 'Show over full-screen games and apps' is off by default");
        check(shouldHideForFullScreen(false, true, true, false) && !shouldHideForFullScreen(true, true, true, false)
              && !shouldHideForFullScreen(false, false, true, false) && !shouldHideForFullScreen(false, true, false, false)
              && !shouldHideForFullScreen(false, true, true, true),
              "full screen: hide only when the switch is off and another app fills the cat's monitor");
        ui::showTab(ui::General);
        bool over = app.settings.fullScreenOverlay;
        SendMessageW(GetDlgItem(w, ui::IdFullScreenOverlay), BM_CLICK, 0, 0);
        check(app.settings.fullScreenOverlay != over, "General: clicking 'Show over full-screen games and apps' changes it at once");
        SendMessageW(GetDlgItem(w, ui::IdFullScreenOverlay), BM_CLICK, 0, 0);
        ui::showTab(ui::Fun);
        SendMessageW(GetDlgItem(w, ui::IdKeyBubbles), BM_CLICK, 0, 0);
        for (int i = 0; i < (int)std::size(ui::Habits); ++i) {   // each habit: pick it, read its note, show it
            HWND list = GetDlgItem(w, ui::IdHabit);
            SendMessageW(list, CB_SETCURSEL, i, 0);
            SendMessageW(w, WM_COMMAND, MAKEWPARAM(ui::IdHabit, CBN_SELCHANGE), (LPARAM)list);
            wchar_t note[256] = {};
            GetWindowTextW(ui::state().habitWhen, note, 256);
            check(ui::Habits[i].when() == note, "Fun: the note follows the habit picked (" + catlink::narrow(ui::Habits[i].name()) + ")");
            if (ui::Habits[i].name == &Loc::habitYarn) check(app.physics.isPlayingYarn(), "Fun: picking a habit shows it at once");
            SendMessageW(GetDlgItem(w, ui::IdHabitDemo), BM_CLICK, 0, 0);
        }
        app.settings.saveToRegistry();
        CatSettings loaded;
        loaded.footEasterEgg = loaded.petInteraction = loaded.earbudAnimation = loaded.mosquitoVisits = false;
        loaded.loadFromRegistry();
        check(loaded.footEasterEgg && loaded.petInteraction && loaded.earbudAnimation && loaded.mosquitoVisits,
              "Fun: the demos run, and the cat's habits are always on");
        check(!loaded.isFirstStart, "once Whisku has saved something, it isn't a first start");
        {   // Grumpy tail: warning, last warning, grumpy (tail tucked, petting calms it faster), calm again
            CatPhysics p;
            InputEngine eng; eng.externalFeed = true;
            CatSettings cs;
            RECT r = { 600, 300, 600 + 368, 300 + 320 };
            double last = nowSeconds();
            auto runFor = [&](double seconds, std::function<void()> each) {   // real frame times, like the app
                double end = nowSeconds() + seconds;
                while (nowSeconds() < end) {
                    if (each) each();
                    double t = nowSeconds();
                    p.step((float)(t - last), r, eng, cs);
                    last = t;
                    Sleep(16);
                }
            };
            runFor(0.3, nullptr);
            CatRenderer::TailCurve c = CatRenderer::tailCurve(p);
            Gdiplus::PointF tipPt = CatRenderer::bezierPoint(c, 0.9f);
            check(CatRenderer::hitTest({ tipPt.X, tipPt.Y }, p) == CatHitZone::Tail, "Grumpy: the tail is a hover zone");
            double start = nowSeconds();
            p.demoGrumpyTail();
            runFor(start + 1.0 - nowSeconds(), nullptr);
            check(p.angerLevel < 0.1f && p.tailLash > 0.3f && p.tailLash < 0.6f && !p.isGrumpy(),
                  "Grumpy: at 1 s only the tail flicks faster (half-strength lashing)");
            runFor(start + 2.6 - nowSeconds(), nullptr);
            check(p.angerLevel > 0.6f && p.tailLash > 0.8f && !p.isGrumpy(),
                  "Grumpy: at 2.6 s the ears flatten, the eyes narrow, the anger mark shows and the tail lashes wider");
            runFor(start + 3.8 - nowSeconds(), nullptr);
            check(p.isGrumpy() && p.tailTuck > 0.9f && p.angerLevel > 0.9f, "Grumpy: at 3.8 s the tail is tucked away");
            check(CatRenderer::hitTest({ tipPt.X, tipPt.Y }, p) != CatHitZone::Tail, "Grumpy: a tucked tail can't be touched");
            check(p.huntIntensity.value < 0.05f, "Grumpy: no hunting eyes");
            int i = 0;
            runFor(0.5, [&] { ++i; p.registerPetStroke({ 172.0f + (i % 2) * 12.0f, 100.0f }, 12.0f, true, cs); });   // 6 s of grumpiness: a second of petting would calm it
            check(p.isGrumpy() && p.petHeadIntensity < 0.05f, "Grumpy: petting doesn't make it close its eyes");
            runFor(3.0, [&] { ++i; p.registerPetStroke({ 172.0f + (i % 2) * 12.0f, 100.0f }, 12.0f, true, cs); });
            check(!p.isGrumpy(), "Grumpy: petting calms it down faster than 6 s");
            runFor(0.8, nullptr);
            check(p.tailTuck < 0.1f && p.angerLevel < 0.1f, "Grumpy: then the tail comes back");
        }
        {   // Idle life: the ball of yarn (script, rolling away when you're back) and waking up from a nap
            check(std::abs(CatPhysics::yarnScriptX(0.0f) - CatPhysics::YarnOffstageX) < 0.5f
                  && std::abs(CatPhysics::yarnScriptX(1.2f) - 268.0f) < 0.5f && std::abs(CatPhysics::yarnScriptX(2.5f) - 290.0f) < 0.5f
                  && std::abs(CatPhysics::yarnScriptX(3.5f) - 268.0f) < 0.5f && CatPhysics::yarnScriptX(7.65f) > CatPhysics::YarnOffstageX,
                  "Yarn: rolls in, is batted away and hooked back, then rolls off");
            CatPhysics p;
            InputEngine eng; eng.externalFeed = true;
            eng.lastMouseMoveTime = nowSeconds();
            CatSettings cs;
            RECT r = { 600, 300, 600 + 368, 300 + 320 };
            double last = nowSeconds();
            auto runFor = [&](double seconds) {
                double end = nowSeconds() + seconds;
                while (nowSeconds() < end) {
                    double t = nowSeconds();
                    p.step((float)(t - last), r, eng, cs);
                    last = t;
                    Sleep(16);
                }
            };
            runFor(0.2);
            p.demoYarn();
            runFor(1.7);
            check(p.isPlayingYarn() && p.rightPaw.point().x > CatPhysics::RightPawRest.x + 20.0f && p.headYaw.value > 0.4f,
                  "Yarn: the cat watches the ball and bats it with its right paw");
            check(p.playLevel > 0.8f, "Yarn: the tail lifts out of the paw's way");
            eng.lastMouseMoveTime = nowSeconds();   // the demo ignores the mouse...
            runFor(0.3);
            check(p.isPlayingYarn(), "Yarn: moving the mouse doesn't end the demo");
            p.triggerKeyDown(PhysicalKey::A, cs);   // ...but a key does: the ball rolls away
            eng.lastKeyActivityTime = nowSeconds();
            eng.activeKeys.insert(PhysicalKey::A);
            runFor(0.1);
            eng.activeKeys.clear();
            runFor(1.0);
            check(!p.yarn.active, "Yarn: a key press sends the ball rolling away");

            CatPhysics q;
            InputEngine e2; e2.externalFeed = true;
            e2.lastMouseMoveTime = nowSeconds();
            last = nowSeconds();
            auto runQ = [&](double seconds) {
                double end = nowSeconds() + seconds;
                while (nowSeconds() < end) {
                    double t = nowSeconds();
                    q.step((float)(t - last), r, e2, cs);
                    last = t;
                    Sleep(16);
                }
            };
            double start = nowSeconds();
            q.demoWakeUp();
            runQ(start + 1.7 - nowSeconds());
            check(q.sleepiness > 0.9f, "Wake-up: the demo naps first");
            float maxStretch = 0.0f, maxYawn = 0.0f;
            bool yawnEyes = false;
            double end = start + 1.8 + CatPhysics::WakeUpDuration + 0.3;
            while (nowSeconds() < end) {
                runQ(0.03);
                maxStretch = std::max(maxStretch, q.stretchLevel);
                maxYawn = std::max(maxYawn, q.yawnLevel);
                yawnEyes = yawnEyes || q.isYawning();
            }
            check(maxStretch > 0.9f && maxYawn > 0.9f && yawnEyes, "Wake-up: it stretches, then yawns with its eyes squeezed shut");
            float mostOpen = 1.0f;   // over a moment, so a blink doesn't count
            for (int i = 0; i < 12; ++i) { runQ(0.03); mostOpen = std::min(mostOpen, q.effectiveEyeClosure()); }
            check(mostOpen < 0.3f && q.sleepiness < 0.1f, "Wake-up: then its eyes are open");
            runQ(1.0);
            check(q.sleepiness < 0.1f, "Wake-up: it stays awake to look around");

            {   // A password field: it covers its eyes and hides every key
                CatPhysics pw;
                InputEngine e3; e3.externalFeed = true;
                e3.lastMouseMoveTime = nowSeconds();
                double lastPw = nowSeconds();
                auto runPw = [&](double seconds) {
                    double end = nowSeconds() + seconds;
                    while (nowSeconds() < end) {
                        double t = nowSeconds();
                        pw.step((float)(t - lastPw), r, e3, cs);
                        lastPw = t;
                        Sleep(16);
                    }
                };
                runPw(0.3);
                pw.passwordFocused = true;
                pw.keyGlow.clear(); pw.floatingKeycaps.clear();
                pw.triggerKeyDown(PhysicalKey::P, cs);
                e3.activeKeys.insert(PhysicalKey::A); e3.pressedOrder.push_back(PhysicalKey::A);
                e3.lastKeyActivityTime = nowSeconds();
                runPw(1.3);
                check(pw.keyGlow.empty() && pw.floatingKeycaps.empty(), "Password: no key lights up and no key bubble appears");
                Pt l = pw.coverPawPoint(true), lp = pw.leftPaw.point(), rr = pw.coverPawPoint(false), rp = pw.rightPaw.point();
                check(pw.coverLevel > 0.95f && std::hypot(l.x - lp.x, l.y - lp.y) < 3.0f && std::hypot(rr.x - rp.x, rr.y - rp.y) < 3.0f,
                      "Password: both paws cover the eyes");
                check(pw.effectiveEyeClosure() > 0.95f, "Password: its eyes are shut underneath");
                e3.activeKeys.clear(); e3.pressedOrder.clear();
                pw.passwordFocused = false;
                runPw(1.0);
                check(pw.coverLevel < 0.02f, "Password: after the field, the paws come down");
                pw.triggerKeyDown(PhysicalKey::K, cs);
                check(!pw.keyGlow.empty(), "Password: after the field, keys show again");
                pw.demoCoverEyes();
                runPw(1.2);
                check(pw.coverLevel > 0.95f, "Password: the demo covers its eyes");
            }
        }
        check(GetDlgItem(w, ui::IdDonate) != nullptr, "About: the Donate button is there");
        ui::showTab(ui::Cat);
        HWND coat = GetDlgItem(w, ui::IdCoat);
        auto builtin = [](look::Base base) {   // a built-in cat's look in the list (every cat is a look file)
            for (size_t i = 0; i < looks::entries().size(); ++i) {
                const look::Look* l = looks::find(looks::entries()[i].file);
                if (l && l->base == base && l->parts.empty()) return (int)i;
            }
            return -1;
        };
        const int siamese = builtin(look::Base::Siamese), black = builtin(look::Base::Black);
        check(looks::entries().size() >= 4 && siamese >= 0 && black >= 0
              && SendMessageW(coat, CB_GETCOUNT, 0, 0) == (LRESULT)looks::entries().size(), "Cat: the four built-in cats are looks in the list");
        SendMessageW(coat, CB_SETCURSEL, siamese, 0);
        SendMessageW(w, WM_COMMAND, MAKEWPARAM(ui::IdCoat, CBN_SELCHANGE), (LPARAM)coat);
        check(app.settings.coatTheme == CatCoatTheme::Siamese && app.settings.eyeTheme == EyeColorTheme::SiameseBlue,
              "Cat: the Siamese comes with its blue eyes");
        check(IsWindowEnabled(GetDlgItem(w, ui::IdEyesColor)) && GetDlgItem(w, ui::IdMouthColor) && !GetDlgItem(w, ui::IdMouthOff),
              "Cat: the color row is there (no x where the look sets no color)");
        {   // Save and Reset: a picked color shows on the cat; only Save writes it into the file
            auto fileHas = [&](look::ColorKey key) { const look::Look* l = looks::find(looks::selected()); return l && l->colors.count(key) > 0; };
            draftColor(app, look::ColorKey::Nose, look::Color{ 0xE8, 0xA0, 0xA8, 255 });
            ui::refresh(app);
            check(GetDlgItem(w, ui::IdSaveColors) && GetDlgItem(w, ui::IdResetColors) && GetDlgItem(w, ui::IdNoseOff) && !fileHas(look::ColorKey::Nose),
                  "Cat: a picked color shows Reset and Save, and isn't in the file yet");
            SendMessageW(GetDlgItem(w, ui::IdSaveColors), BM_CLICK, 0, 0);
            pump(50);
            check(fileHas(look::ColorKey::Nose) && !GetDlgItem(w, ui::IdSaveColors) && GetDlgItem(w, ui::IdReturnToDefault),
                  "Cat: Save writes it; the changed built-in cat offers Return to default");
            draftColor(app, look::ColorKey::Mouth, look::Color{ 0x4A, 0x33, 0x2C, 255 });
            ui::refresh(app);
            check(GetDlgItem(w, ui::IdReturnToDefault) && GetDlgItem(w, ui::IdSaveColors), "Cat: Return to default stays while a color isn't saved");
            NMHDR reset{ GetDlgItem(w, ui::IdResetColors), (UINT_PTR)ui::IdResetColors, (UINT)NM_CLICK };
            SendMessageW(w, WM_NOTIFY, ui::IdResetColors, (LPARAM)&reset);
            pump(50);
            check(!fileHas(look::ColorKey::Mouth) && !GetDlgItem(w, ui::IdSaveColors) && !hasUnsavedColors(app), "Cat: Reset throws the change away; the file stays");
            looks::returnToDefault(looks::selected());   // (the button asks first)
            applySelectedLook(app, true);
            ui::refresh(app);
            check(!fileHas(look::ColorKey::Nose) && !GetDlgItem(w, ui::IdReturnToDefault), "Cat: back to default, the button goes");
            draftColor(app, look::ColorKey::Mouth, look::Color{ 0x4A, 0x33, 0x2C, 255 });
            ui::refresh(app);
            check(GetDlgItem(w, ui::IdReturnToDefault) && !fileHas(look::ColorKey::Mouth), "Cat: a color not saved on the cat as it came offers it too");
            discardColors(app);
            ui::refresh(app);
        }
        SendMessageW(coat, CB_SETCURSEL, black, 0);
        SendMessageW(w, WM_COMMAND, MAKEWPARAM(ui::IdCoat, CBN_SELCHANGE), (LPARAM)coat);
        ui::showTab(ui::CatLink);
        SetWindowTextW(GetDlgItem(w, ui::IdJoinCode), L"WK-C-NOPE");
        SendMessageW(GetDlgItem(w, ui::IdJoin), BM_CLICK, 0, 0);
        pump(100);
        wchar_t typed[64] = {};
        GetWindowTextW(GetDlgItem(w, ui::IdJoinCode), typed, 64);
        check(ui::state().codeError && app.link.status() == catlink::Status::Off, "Cat Link: a wrong code shows a note and doesn't link");
        check(std::wstring(typed) == L"WK-C-NOPE" && IsWindowVisible(GetDlgItem(w, ui::IdJoinCode)), "Cat Link: what was typed stays after the page is rebuilt");
        ui::showTab(ui::General);
        HWND lang = GetDlgItem(w, ui::IdLanguage);
        int simplified = 0;
        auto langs = l10n::choices();
        for (size_t i = 0; i < langs.size(); ++i) if (langs[i].language == l10n::Language::Chinese) simplified = (int)i;
        SendMessageW(lang, CB_SETCURSEL, simplified, 0);
        SendMessageW(w, WM_COMMAND, MAKEWPARAM(ui::IdLanguage, CBN_SELCHANGE), (LPARAM)lang);
        wchar_t title[64] = {};
        GetWindowTextW(w, title, 64);
        wchar_t first[64] = {};
        TCITEMW item = {};
        item.mask = TCIF_TEXT;
        item.pszText = first;
        item.cchTextMax = 64;
        SendMessageW(ui::state().tabs, TCM_GETITEMW, 0, (LPARAM)&item);
        check(std::wstring(title) == L"Whisku 设置" && std::wstring(first) == L"通用", "language: the window and its tabs switch to Chinese at once");
        DestroyWindow(w);
        pump(100);
    }
    l10n::set(languageBefore);
    report += failures == 0 ? "RESULT: all passed\r\n" : "RESULT: " + std::to_string(failures) + " failed\r\n";
    save();
    textcache::shutdownGdiplus(gdipToken);
    return failures == 0 ? 0 : 1;
}

int runUpdateSelfTest() {
    std::string report;
    int failures = 0;
    auto save = [&] {
        HANDLE f = CreateFileW(L"whisku-update-selftest.txt", GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) { DWORD n = 0; WriteFile(f, report.data(), (DWORD)report.size(), &n, nullptr); CloseHandle(f); }
    };
    auto check = [&](bool ok, const std::string& what) {
        report += (ok ? "PASS  " : "FAIL  ") + what + "\r\n";
        if (!ok) ++failures;
        save();
    };
    struct Case { const wchar_t* a; const wchar_t* b; bool newer; };
    for (const Case& c : { Case{ L"v1.3.3-mmccqq.6", L"1.3.3-mmccqq.5", true }, Case{ L"v1.3.3-mmccqq.5", L"1.3.3-mmccqq.5", false },
                           Case{ L"v1.3.3-mmccqq.4", L"1.3.3-mmccqq.5", false }, Case{ L"v1.3.3-mmccqq.10", L"1.3.3-mmccqq.9", true },
                           Case{ L"v1.3.3-mmccqq.5", L"1.3.3", true }, Case{ L"v1.3.4-mmccqq.1", L"1.3.3-mmccqq.9", true } }) {
        check(isSemVerNewer(c.a, c.b) == c.newer, catlink::narrow(std::wstring(c.a) + L" newer than " + c.b + (c.newer ? L" == true" : L" == false")));
    }
    check(versionToNumber(L"1.3.3-mmccqq.5") > versionToNumber(L"1.3.3-mmccqq.4") && versionToNumber(L"1.3.3-mmccqq.4") > 10303,
          "running-copy numbers grow with the fork number and beat the old 1.3.3 value (10303)");
    check(versionToNumber(APP_VERSION) >= 1000000, "APP_VERSION is a Whiskerkey version (1.0.0 or later)");
    check(!isWhiskerkeyRelease(L"v1.3.3-mmccqq.8") && isWhiskerkeyRelease(L"v1.0.1"), "KuroCat's releases are never updates for Whiskerkey");

    UpdateCheckResult r;
    check(parseLatestRelease(R"({"tag_name":"v1.3.3-mmccqq.9","html_url":"https://github.com/x/y/releases/tag/v1.3.3-mmccqq.9","assets":[{"name":"Whiskerkey-macOS-universal.zip","size":1,"browser_download_url":"https://a/mac.zip"},{"name":"Whiskerkey-Windows-x64.exe","size":585728,"browser_download_url":"https://a/win.exe"}]})", r)
          && r.latestTag == L"v1.3.3-mmccqq.9" && r.assetUrl == L"https://a/win.exe" && r.assetSize == 585728 && r.assetName == L"Whiskerkey-Windows-x64.exe", "release JSON -> tag, .exe URL and size");
    UpdateCheckResult kuroOnly;
    check(parseLatestRelease(R"({"tag_name":"v1.3.3-mmccqq.8","assets":[{"name":"KuroCat-Windows-x64.exe","size":1,"browser_download_url":"https://a/old.exe"}]})", kuroOnly)
          && kuroOnly.assetUrl.empty(), "a KuroCat exe is not a Whiskerkey download");
    UpdateCheckResult both;
    check(parseLatestRelease(R"({"tag_name":"v1.1.0","assets":[{"name":"Whiskerkey-Windows-x64.exe","size":1,"browser_download_url":"https://a/old.exe"},{"name":"Whisku-Windows-x64.exe","size":2,"browser_download_url":"https://a/new.exe"}]})", both)
          && both.assetName == L"Whisku-Windows-x64.exe" && both.assetUrl == L"https://a/new.exe", "a Whisku exe is preferred over a Whiskerkey one");
    UpdateCheckResult whiskuOnly;
    check(parseLatestRelease(R"({"tag_name":"v1.1.0","assets":[{"name":"Whisku-Windows-x64.exe","size":2,"browser_download_url":"https://a/new.exe"}]})", whiskuOnly)
          && whiskuOnly.assetUrl == L"https://a/new.exe", "a Whisku-only release is a download (the rename)");
    {
        UpdateTarget a = updateTarget(L"C:\\Users\\a\\Downloads\\Whiskerkey (1).exe", L"Whiskerkey-Windows-x64.exe", L"C:\\Users\\a\\AppData\\Local", L"C:\\T\\");
        check(a.renamed && a.exe == L"C:\\Users\\a\\Downloads\\Whiskerkey.exe" && a.fallbackExe == L"C:\\Users\\a\\AppData\\Local\\Programs\\Whiskerkey\\Whiskerkey.exe",
              "\"Whiskerkey (1).exe\" + update -> Whiskerkey.exe in the same folder");
        UpdateTarget b = updateTarget(L"C:\\Users\\a\\Downloads\\Whiskerkey.exe", L"Whiskerkey-Windows-x64.exe", L"", L"C:\\T\\");
        check(!b.renamed && b.exe == L"C:\\Users\\a\\Downloads\\Whiskerkey.exe" && b.fallbackExe == L"C:\\T\\Whiskerkey\\Whiskerkey.exe", "an update replaces Whiskerkey.exe");
        UpdateTarget c = updateTarget(L"D:\\Apps\\whiskerkey.EXE", L"Whiskerkey-Windows-x64.exe", L"C:\\L", L"C:\\T\\");
        check(!c.renamed && c.exe == L"D:\\Apps\\whiskerkey.EXE", "Whiskerkey.exe updates in place");
        UpdateTarget d = updateTarget(L"C:\\Users\\a\\Downloads\\Whiskerkey.exe", L"Whisku-Windows-x64.exe", L"C:\\Users\\a\\AppData\\Local", L"C:\\T\\");
        check(d.renamed && d.exe == L"C:\\Users\\a\\Downloads\\Whisku.exe" && d.fallbackExe == L"C:\\Users\\a\\AppData\\Local\\Programs\\Whisku\\Whisku.exe",
              "Whiskerkey.exe + Whisku update -> Whisku.exe in the same folder, Whiskerkey.exe removed");
        UpdateTarget e = updateTarget(L"C:\\Apps\\Whisku.exe", L"Whisku-Windows-x64.exe", L"C:\\L", L"C:\\T\\");
        check(!e.renamed && e.exe == L"C:\\Apps\\Whisku.exe", "Whisku.exe updates in place");
    }
    {   // Run the real batch file on throwaway files (`rem` instead of starting anything; PID 99999999 isn't running)
        wchar_t tmpW[MAX_PATH] = {};
        GetTempPathW(MAX_PATH, tmpW);
        std::string tmp = catlink::narrow(tmpW);
        auto writeFile = [](const std::string& path, const std::string& text) {
            HANDLE f = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (f == INVALID_HANDLE_VALUE) return false;
            DWORD n = 0; BOOL ok = WriteFile(f, text.data(), (DWORD)text.size(), &n, nullptr); CloseHandle(f);
            return ok && n == text.size();
        };
        auto readFile = [](const std::string& path) -> std::string {
            HANDLE f = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            if (f == INVALID_HANDLE_VALUE) return "<missing>";
            char buf[64] = {}; DWORD n = 0; ReadFile(f, buf, sizeof(buf), &n, nullptr); CloseHandle(f);
            return std::string(buf, n);
        };
        auto exists = [](const std::string& path) { return GetFileAttributesA(path.c_str()) != INVALID_FILE_ATTRIBUTES; };
        auto runBatch = [&](const std::string& bat, const std::string& path) {
            if (!writeFile(path, bat)) return false;
            std::wstring cmd = L"cmd.exe /c \"" + utf8ToWide(path) + L"\"";
            STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
            if (!CreateProcessW(nullptr, &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return false;
            bool done = WaitForSingleObject(pi.hProcess, 60000) == WAIT_OBJECT_0;
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
            return done;
        };
        std::string dir = tmp + "whisku-update-test";
        CreateDirectoryA(dir.c_str(), nullptr);
        std::string oldExe = dir + "\\Whiskerkey (1).exe", src = dir + "\\Whiskerkey.update.exe", dst = dir + "\\Whiskerkey.exe", bat = dir + "\\u.bat";
        DeleteFileA(dst.c_str());
        writeFile(oldExe, "old"); writeFile(src, "new");
        bool ran = runBatch(updateBatch(99999999, src, dst, oldExe, true, dir + "\\fb", dir + "\\fb\\Whiskerkey.exe", "rem"), bat);
        check(ran && readFile(dst) == "new" && !exists(oldExe) && !exists(src) && !exists(bat),
              "batch: Whiskerkey.exe in place, \"Whiskerkey (1).exe\" and the download removed, batch deleted itself");
        writeFile(oldExe, "old"); writeFile(src, "new");
        writeFile(dst, "old");
        ran = runBatch(updateBatch(99999999, src, dst, dst, false, dir + "\\fb", dir + "\\fb\\Whiskerkey.exe", "rem"), bat);
        check(ran && readFile(dst) == "new" && !exists(src), "batch: same name replaces Whiskerkey.exe in place");
        DeleteFileA(oldExe.c_str()); DeleteFileA(dst.c_str());
        RemoveDirectoryA(dir.c_str());
    }
    UpdateCheckResult none;
    check(!parseLatestRelease(R"({"message":"Not Found"})", none) && !parseLatestRelease("garbage", none), "404 body and garbage rejected");
    check(ExtractIconExW(currentExePath().c_str(), -1, nullptr, nullptr, 0) >= 1, "the exe carries its icon (windows/app.rc)");

    DWORD status = 0;
    std::string body = httpsGet(L"https://api.github.com/repos/chanke17/KuroCat/releases/latest", status, 15000, 1u << 20);
    UpdateCheckResult live;
    bool parsed = status == 200 && parseLatestRelease(body, live, "KuroCat-Windows-x64.exe");   // upstream's file name
    check(parsed && !live.assetUrl.empty() && live.assetSize > 50000, "live GitHub API: " + catlink::narrow(live.latestTag) + ", exe " + std::to_string(live.assetSize) + " bytes (HTTP " + std::to_string(status) + ")");
    if (parsed && !live.assetUrl.empty()) {
        double t0 = nowSeconds();
        std::string exe = httpsGet(live.assetUrl, status, 60000, 64u << 20);
        report += "      download took " + std::to_string((int)((nowSeconds() - t0) * 1000)) + " ms\r\n";
        check((long long)exe.size() == live.assetSize && exe.size() > 2 && exe[0] == 'M' && exe[1] == 'Z',
              "download follows GitHub's redirect, exact size, starts with MZ (" + std::to_string(exe.size()) + " bytes)");
    }
    l10n::useForTest(L"zh-Hans");
    bool zh = std::wstring(Loc::cancel()) == L"取消";
    l10n::useForTest(L"en");
    bool en = std::wstring(Loc::cancel()) == L"Cancel";
    l10n::useForTest(nullptr);
    check(zh && en, std::string("language switch works; this machine's display language -> ") + (l10n::isChinese() ? "Chinese" : "English"));

    // Older versions still ask the repo's old addresses (1.0.1: whiskerkey/whiskerkey, 1.0.2: whiskerkey/whisku);
    // GitHub redirects both to whisku-app/whisku.
    for (const wchar_t* old : { L"https://api.github.com/repos/whiskerkey/whiskerkey/releases/latest",
                                L"https://api.github.com/repos/whiskerkey/whisku/releases/latest" }) {
        DWORD moved = 0;
        std::string movedBody = httpsGet(old, moved, 15000, 1u << 20);
        UpdateCheckResult viaOldName;
        bool movedParsed = moved == 200 && parseLatestRelease(movedBody, viaOldName);   // before the message reads the tag
        check(movedParsed && !viaOldName.latestTag.empty(), "old address " + catlink::narrow(old).substr(29) + " still answers (HTTP "
              + std::to_string(moved) + ", " + catlink::narrow(viaOldName.latestTag) + ")");
    }
    {   // Moving settings to HKCU\Software\Whisku (throwaway keys, removed afterwards)
        const wchar_t* oldK = L"Software\\WhiskuSelfTestOld";
        const wchar_t* newK = L"Software\\WhiskuSelfTestNew";
        RegDeleteTreeW(HKEY_CURRENT_USER, oldK); RegDeleteTreeW(HKEY_CURRENT_USER, newK);
        const wchar_t code[] = L"WK-C-TEST";
        DWORD scale = 150;
        RegSetKeyValueW(HKEY_CURRENT_USER, oldK, L"CatLinkCode", REG_SZ, code, sizeof(code));
        RegSetKeyValueW(HKEY_CURRENT_USER, oldK, L"Scale", REG_DWORD, &scale, sizeof(scale));
        bool copied = copySettingsKey(oldK, newK, true);
        wchar_t got[64] = {}; DWORD gotSize = sizeof(got), gotScale = 0, scaleSize = sizeof(gotScale);
        bool haveCode = RegGetValueW(HKEY_CURRENT_USER, newK, L"CatLinkCode", RRF_RT_REG_SZ, nullptr, got, &gotSize) == ERROR_SUCCESS;
        bool haveScale = RegGetValueW(HKEY_CURRENT_USER, newK, L"Scale", RRF_RT_REG_DWORD, nullptr, &gotScale, &scaleSize) == ERROR_SUCCESS;
        HKEY probe = nullptr;
        bool oldGone = RegOpenKeyExW(HKEY_CURRENT_USER, oldK, 0, KEY_READ, &probe) != ERROR_SUCCESS;
        if (probe) RegCloseKey(probe);
        check(copied && haveCode && wcscmp(got, code) == 0 && haveScale && gotScale == 150 && oldGone, "settings moved to the new key, old key removed");
        RegSetKeyValueW(HKEY_CURRENT_USER, oldK, L"Scale", REG_DWORD, &scale, sizeof(scale));
        check(!copySettingsKey(oldK, newK, true), "settings are never copied over an existing key");
        check(!copySettingsKey(L"Software\\WhiskuSelfTestMissing", L"Software\\WhiskuSelfTestNew2", false), "nothing to copy -> false");
        RegDeleteTreeW(HKEY_CURRENT_USER, oldK); RegDeleteTreeW(HKEY_CURRENT_USER, newK);
    }
    DWORD missing = 0;
    httpsGet(L"https://api.github.com/repos/whisku-app/whisku/releases/tags/no-such-release-tag", missing, 15000, 1u << 16);
    check(missing == 404, "a missing release answers 404 (shown as 'no release yet'): HTTP " + std::to_string(missing));
    report += failures == 0 ? "RESULT: all passed\r\n" : "RESULT: " + std::to_string(failures) + " failed\r\n";
    save();
    return failures == 0 ? 0 : 1;
}

/// Copies an earlier app's settings (HKCU\<from>) to HKCU\<to> if <to> doesn't exist yet. With
/// `deleteOld`, the old key is removed once the copy worked. Returns true if it copied.
bool copySettingsKey(const wchar_t* from, const wchar_t* to, bool deleteOld) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, to, 0, KEY_READ, &key) == ERROR_SUCCESS) { RegCloseKey(key); return false; }
    if (RegOpenKeyExW(HKEY_CURRENT_USER, from, 0, KEY_READ, &key) != ERROR_SUCCESS) return false;
    HKEY created = nullptr;
    bool copied = false;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, to, 0, nullptr, 0, KEY_ALL_ACCESS, nullptr, &created, nullptr) == ERROR_SUCCESS) {
        copied = RegCopyTreeW(key, nullptr, created) == ERROR_SUCCESS;
        RegCloseKey(created);
    }
    RegCloseKey(key);
    if (copied && deleteOld) RegDeleteTreeW(HKEY_CURRENT_USER, from);
    return copied;
}

/// Asks a running copy of an earlier app (found by its window class names) to quit and waits for it:
/// two cats would both react to the keyboard. Same WM_REQUEST_QUIT number in all versions.
void quitEarlierApp(const wchar_t* trayClass, const wchar_t* overlayClass) {
    HWND tray = FindWindowW(trayClass, nullptr);
    if (!tray) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(tray, &pid);
    HANDLE proc = pid ? OpenProcess(SYNCHRONIZE, FALSE, pid) : nullptr;
    PostMessageW(tray, WM_REQUEST_QUIT, 0, 0);
    if (HWND overlay = FindWindowW(overlayClass, nullptr)) PostMessageW(overlay, WM_CLOSE, 0, 0);
    if (proc) { WaitForSingleObject(proc, 5000); CloseHandle(proc); }
}

/// Whisku was called Whiskerkey up to 1.1.0 and KuroCat before that. On the first launch of 1.2.0 it
/// moves Whiskerkey's settings (HKCU\Software\Whiskerkey, incl. the Cat Link pairing code and nickname)
/// to HKCU\Software\Whisku, or copies KuroCat's (HKCU\Software\KuroCat) if there's no Whiskerkey; moves
/// "start with Windows" over; and asks a Whiskerkey or KuroCat that is still running to quit. Old exes
/// stay where they are; they can simply be deleted.
void migrateFromKuroCat() {
    if (!copySettingsKey(L"Software\\Whiskerkey", L"Software\\Whisku", true))
        copySettingsKey(L"Software\\KuroCat", L"Software\\Whisku", false);
    HKEY run = nullptr;
    bool kuroCatStartedWithWindows = false;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ | KEY_SET_VALUE, &run) == ERROR_SUCCESS) {
        DWORD type = 0, size = 0;
        kuroCatStartedWithWindows = RegQueryValueExW(run, L"KuroCat", nullptr, &type, nullptr, &size) == ERROR_SUCCESS;
        if (kuroCatStartedWithWindows) RegDeleteValueW(run, L"KuroCat");
        RegCloseKey(run);
    }
    if (kuroCatStartedWithWindows) setAutoStartEnabled(true);   // a "Whiskerkey" entry is renamed by setAutoStartEnabled
    quitEarlierApp(L"WhiskerkeyTrayOwnerClass", L"WhiskerkeyOverlayWindowClass");
    quitEarlierApp(L"KuroCatTrayOwnerClass", L"KuroCatOverlayWindowClass");
}

/// %USERPROFILE%\.claude\settings.json, or "" if the profile folder is unknown.
std::wstring claudeSettingsPath() {
    wchar_t profile[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"USERPROFILE", profile, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    return std::wstring(profile) + L"\\.claude\\settings.json";
}

/// The whole file, or nothing if it can't be opened.
std::optional<std::string> readWholeFile(const std::wstring& path) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return std::nullopt;
    std::string text;
    char buf[4096];
    for (DWORD got = 0; ReadFile(f, buf, sizeof(buf), &got, nullptr) && got > 0 && text.size() < (4u << 20);) text.append(buf, got);
    CloseHandle(f);
    return text;
}

/// Replaces `path` with `text`, keeping the old file as `path + backupSuffix` (if there was one).
bool replaceFileKeepingBackup(const std::wstring& path, const std::string& text, const wchar_t* backupSuffix) {
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES
        && !CopyFileW(path.c_str(), (path + backupSuffix).c_str(), FALSE)) return false;
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    BOOL ok = WriteFile(f, text.data(), (DWORD)text.size(), &written, nullptr);
    CloseHandle(f);
    return ok && written == text.size();
}

/// Whiskerkey became Whisku in 1.1.0, so Claude Code's hooks may still start Whiskerkey.exe next to this
/// exe. Once that file is gone, they're pointed at this exe (the old file is kept as settings.json.before-whisku).
void repointClaudeHooksAfterRename() {
    std::wstring cur = currentExePath();
    size_t slash = cur.find_last_of(L"\\/");
    if (slash == std::wstring::npos || _wcsicmp(cur.c_str() + slash + 1, L"Whiskerkey.exe") == 0) return;
    std::wstring old = cur.substr(0, slash) + L"\\Whiskerkey.exe";
    if (GetFileAttributesW(old.c_str()) != INVALID_FILE_ATTRIBUTES) return;   // still there: leave the hooks alone
    std::wstring settingsPath = claudeSettingsPath();
    auto text = settingsPath.empty() ? std::nullopt : readWholeFile(settingsPath);
    if (!text) return;
    std::string updated = claude::pointHooks(*text, catlink::narrow(old), catlink::narrow(cur));
    if (updated != *text) replaceFileKeepingBackup(settingsPath, updated, L".before-whisku");
}

/// Codex's hooks file: %CODEX_HOME%\hooks.json, else %USERPROFILE%\.codex\hooks.json ("" if unknown).
std::wstring codexHooksPath() {
    wchar_t home[MAX_PATH] = {};
    DWORD n = GetEnvironmentVariableW(L"CODEX_HOME", home, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return std::wstring(home) + L"\\hooks.json";
    n = GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return L"";
    return std::wstring(home) + L"\\.codex\\hooks.json";
}

std::wstring agentHooksPath(claude::Agent agent) {
    return agent == claude::Agent::Codex ? codexHooksPath() : claudeSettingsPath();
}

/// How the agent's file is shown to people.
const wchar_t* agentHooksShownPath(claude::Agent agent) {
    return agent == claude::Agent::Codex ? L"%USERPROFILE%\\.codex\\hooks.json" : L"%USERPROFILE%\\.claude\\settings.json";
}

/// Adds Whisku's missing hooks to the agent's file (creating it if needed). The old file is kept next to it
/// as <name>.before-whisku-hooks.
claude::HookSetup installAgentHooks(claude::Agent agent) {
    claude::HookSetup failed;
    std::wstring path = agentHooksPath(agent);
    if (path.empty()) return failed;
    std::string text;
    if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
        auto read = readWholeFile(path);
        if (!read) return failed;
        text = *read;
    }
    claude::HookSetup setup = claude::addHooks(text, currentExePath(), agent);
    if (setup.result != claude::HookSetup::Added) return setup;
    CreateDirectoryW(path.substr(0, path.find_last_of(L'\\')).c_str(), nullptr);
    return replaceFileKeepingBackup(path, setup.text, L".before-whisku-hooks") ? setup : failed;
}

/// What to do after the hooks were added: reopen Claude Code, or trust the hook once in Codex.
std::wstring afterHookSetupNote(claude::Agent agent) {
    if (agent == claude::Agent::Codex) {
        return Loc::codexRunsANewHookOnly();
    }
    return Loc::ifAClaudeCodeSession();
}

void reportHookSetup(HWND owner, const claude::HookSetup& setup, claude::Agent agent) {
    std::wstring name = claude::agentName(agent);
    std::wstring where = agentHooksShownPath(agent);
    switch (setup.result) {
        case claude::HookSetup::Added:
            MessageBoxW(owner, (std::wstring(Loc::theCatTellsYouWhen())
                                + afterHookSetupNote(agent)).c_str(),
                        Loc::hooksAreSetUp(name).c_str(), MB_OK | MB_ICONINFORMATION);
            break;
        case claude::HookSetup::AlreadySetUp:
            MessageBoxW(owner, (Loc::alreadyHasEveryHook(where)
                                + (agent == claude::Agent::Codex ? L"\n\n" + afterHookSetupNote(agent) : std::wstring())).c_str(),
                        Loc::hooksAreAlreadySet(name).c_str(), MB_OK | MB_ICONINFORMATION);
            break;
        case claude::HookSetup::Unreadable:
            MessageBoxW(owner, Loc::itIsnTJSONThat(),
                        Loc::couldntChange(where).c_str(), MB_OK | MB_ICONWARNING);
            break;
    }
}

/// At launch, until it has happened once per agent: if the agent is on this PC (its folder exists, e.g.
/// %USERPROFILE%\.claude), add Whisku's missing hooks and say so. After that it never runs again, so hooks you
/// remove on purpose stay removed. Without the agent it looks again at the next launch.
void setUpHooksOnFirstRun(HWND owner) {
    for (claude::Agent agent : { claude::Agent::Claude, claude::Agent::Codex }) {
        const wchar_t* flag = agent == claude::Agent::Codex ? L"SetUpCodexHooks" : L"SetUpClaudeHooks";
        if (regReadDword(flag, 0)) continue;
        std::wstring path = agentHooksPath(agent);
        if (path.empty()) continue;
        DWORD folder = GetFileAttributesW(path.substr(0, path.find_last_of(L'\\')).c_str());
        if (folder == INVALID_FILE_ATTRIBUTES || !(folder & FILE_ATTRIBUTE_DIRECTORY)) continue;
        regWrite(flag, nullptr, 1);
        if (installAgentHooks(agent).result != claude::HookSetup::Added) continue;
        std::wstring name = claude::agentName(agent);
        MessageBoxW(owner,
            (Loc::whiskuAddedItsHooks(agentHooksShownPath(agent)) + L"\n\n" + afterHookSetupNote(agent) + L"\n\n" + Loc::alertsOffHint()).c_str(),
            Loc::whiskuIsNowConnected(name).c_str(), MB_OK | MB_ICONINFORMATION);
    }
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int) {
    // Enable crisp Per-Monitor V2 DPI awareness on Windows 10/11
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    // Coding agent hooks: `--claude-hook` (Claude Code) or `--agent-hook codex`, plus an optional test kind.
    if (commandLineHasFlag(L"--claude-hook") || commandLineHasFlag(L"--agent-hook")) {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        std::wstring manual;
        claude::Agent agent = claude::Agent::Claude;
        for (int i = 1; argv && i < argc; ++i) {
            if (wcscmp(argv[i], L"--claude-hook") == 0 && i + 1 < argc) manual = argv[i + 1];
            if (wcscmp(argv[i], L"--agent-hook") == 0 && i + 1 < argc) {
                if (_wcsicmp(argv[i + 1], L"codex") == 0) agent = claude::Agent::Codex;
                if (i + 2 < argc) manual = argv[i + 2];
            }
        }
        if (argv) LocalFree(argv);
        return claude::runHook(TRAY_OWNER_CLASS, manual, agent);
    }
    if (commandLineHasFlag(L"--bench-render")) return bench::runRender();
    if (commandLineHasFlag(L"--bench-present")) return bench::runPresent();
    if (commandLineHasFlag(L"--keyboard-selftest")) return runKeyboardSelfTest();
    if (commandLineHasFlag(L"--text-selftest")) return runTextSelfTest();
    if (commandLineHasFlag(L"--frame-pace-selftest")) return runFramePaceSelfTest();
    if (commandLineHasFlag(L"--grooming-selftest")) return runGroomingSelfTest();
    if (commandLineHasFlag(L"--placement-selftest")) return runPlacementSelfTest();
    if (commandLineHasFlag(L"--look-check")) return runLookCheck();
    if (commandLineHasFlag(L"--look-selftest")) return runLookSelfTest();
    if (commandLineHasFlag(L"--look-preview")) return runLookPreview();
    if (commandLineHasFlag(L"--gpu-check")) return runGpuCheck();
    if (commandLineHasFlag(L"--claude-selftest")) return runClaudeSelfTest();
    if (commandLineHasFlag(L"--break-selftest")) return runBreakSelfTest();
    if (commandLineHasFlag(L"--update-selftest")) return runUpdateSelfTest();
    if (commandLineHasFlag(L"--settings-selftest")) return runSettingsSelfTest();
    if (commandLineHasFlag(L"--link-selftest")) {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        std::wstring join;
        for (int i = 1; argv && i + 1 < argc; ++i) if (wcscmp(argv[i], L"--link-selftest") == 0) join = argv[i + 1];
        if (argv) LocalFree(argv);
        return runLinkSelfTest(join);
    }
    if (commandLineHasFlag(L"--render-preview")) {
        int argc = 0;
        LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
        std::wstring out = L"preview.png";
        for (int i = 1; argv && i + 1 < argc; ++i) if (wcscmp(argv[i], L"--render-preview") == 0) out = argv[i + 1];
        if (argv) LocalFree(argv);
        return renderPreviewSheet(out);
    }

    // Before anything reads the settings (the language is read on the first text shown).
    migrateFromKuroCat();

    const int myVersion = versionToNumber(APP_VERSION);
    const bool forceTakeover = commandLineHasFlag(L"--takeover");   // admin relaunch
    const bool noElevate = commandLineHasFlag(L"--no-elevate");
    const wchar_t* kMutexName = L"Local\\WhiskuDesktopPetSingleInstance";

    // Single-instance guard. Re-launching the SAME version wakes the existing cat (cancels full
    // click-through and pops the menu so users never get stuck). Launching a NEWER version (e.g. a
    // freshly downloaded exe while the old one still sits in the tray or autostarts from another
    // folder) now replaces the old process instead of silently waking it — previously the old
    // version kept running and kept reporting "new version available".
    HANDLE hMutex = CreateMutexW(nullptr, FALSE, kMutexName);
    DWORD mutexErr = GetLastError();
    bool alreadyRunning = (hMutex && mutexErr == ERROR_ALREADY_EXISTS) || (!hMutex && mutexErr == ERROR_ACCESS_DENIED);
    if (alreadyRunning) {
        HWND owner = FindWindowW(TRAY_OWNER_CLASS, nullptr);
        if (!owner && forceTakeover) {
            // The instance we replace is already shutting down; give it a moment to disappear.
            for (int i = 0; i < 50 && FindWindowW(OVERLAY_CLASS, nullptr); ++i) Sleep(100);
        } else if (!owner) {
            if (hMutex) CloseHandle(hMutex);
            return 0;
        }
        if (owner) {
            int runningVersion = (int)(INT_PTR)GetPropW(owner, VERSION_PROP);
            bool replace = forceTakeover || runningVersion < myVersion;
            if (!replace || !shutDownRunningInstance(owner, 6000)) {
                PostMessageW(owner, WM_WAKE_EXISTING, 0, 0);
                if (hMutex) CloseHandle(hMutex);
                return 0;
            }
        }
        if (!hMutex) hMutex = CreateMutexW(nullptr, FALSE, kMutexName);
    }

    AppState app;
    g_app = &app;
    app.settings.loadFromRegistry();
    applySelectedLook(app);
    app.isElevated = isCurrentProcessElevated();
    app.savedLinkCode = regReadString(L"LinkCode");
    app.showFriendCat = regReadDword(L"LinkShowFriend", 1) != 0;
    app.nickname = regReadString(L"LinkNickname");
    app.claude.enabled = regReadDword(L"ClaudeAlerts", 1) != 0;
    app.claude.sound = regReadDword(L"ClaudeAlertSound", 1) != 0;
    app.breaks.begin((int)std::min<DWORD>(regReadDword(L"BreakReminderMinutes", 60), 24 * 60), breaks::clock());
    app.link.profile = [&app] { return linkProfile(app); };

    // "Always run as administrator": hand over to an elevated copy (one UAC prompt). If the user
    // declines, simply carry on non-elevated.
    if (app.settings.runAsAdmin && !app.isElevated && !noElevate) {
        if (hMutex) { CloseHandle(hMutex); hMutex = nullptr; }
        if (relaunchSelfElevated(L"--takeover --no-elevate")) {
            g_app = nullptr;
            return 0;
        }
        hMutex = CreateMutexW(nullptr, FALSE, kMutexName);
    }

    g_msgTaskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");

    Gdiplus::GdiplusStartupInput gdipInput;
    ULONG_PTR gdipToken = 0;
    Gdiplus::GdiplusStartup(&gdipToken, &gdipInput, nullptr);

    // Refresh auto-start exe path if user enabled auto-start and moved Whisku.exe
    if (isAutoStartEnabled()) {
        setAutoStartEnabled(true);
    }
    repointClaudeHooksAfterRename();

    app.input.onKeyDown = [&](PhysicalKey k) {
        app.physics.triggerKeyDown(k, app.settings);
        app.link.noteKeyDown(k, prefersViewerLeftPaw(k), g_passwordWatcher.isPassword.load());
        app.breaks.noteInput(breaks::clock());
        app.frames.wake(nowSeconds());
    };
    app.input.onKeyUp = [&](PhysicalKey k) { app.link.noteKeyUp(k); app.frames.wake(nowSeconds()); };
    app.input.onMouseMove = [&] { app.frames.wake(nowSeconds()); };
    app.input.onMouseClick = [&](int btn, bool down) {
        app.physics.triggerMouseClick(btn, down, app.settings);
        app.link.noteClick(btn, down);
        if (down) app.breaks.noteInput(breaks::clock());
        app.frames.wake(nowSeconds());
    };

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = OVERLAY_CLASS;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&wc);

    // Dedicated hidden tray/menu owner window (NO WS_EX_NOACTIVATE / WS_EX_TRANSPARENT)
    WNDCLASSEXW trayWc = {};
    trayWc.cbSize = sizeof(trayWc);
    trayWc.lpfnWndProc = wndProc;
    trayWc.hInstance = hInst;
    trayWc.lpszClassName = TRAY_OWNER_CLASS;
    RegisterClassExW(&trayWc);

    WNDCLASSEXW friendWc = {};
    friendWc.cbSize = sizeof(friendWc);
    friendWc.lpfnWndProc = friendWndProc;
    friendWc.hInstance = hInst;
    friendWc.lpszClassName = FRIEND_CLASS;
    friendWc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    RegisterClassExW(&friendWc);

    app.menuOwnerHwnd = CreateWindowExW(
        WS_EX_TOOLWINDOW,
        trayWc.lpszClassName,
        L"WhiskuTray",
        WS_POPUP,
        0, 0, 0, 0,
        nullptr, nullptr, hInst, nullptr
    );
    if (app.menuOwnerHwnd) {
        SetPropW(app.menuOwnerHwnd, VERSION_PROP, (HANDLE)(INT_PTR)myVersion);
        // When elevated, UIPI would drop messages from the (non-elevated) taskbar and from a
        // re-launched Whisku. Explicitly allow the few messages we rely on.
        const UINT allowed[] = { WM_TRAYICON, WM_WAKE_EXISTING, WM_REQUEST_QUIT, WM_COPYDATA, WM_SETTINGCHANGE };
        for (UINT m : allowed) ChangeWindowMessageFilterEx(app.menuOwnerHwnd, m, MSGFLT_ALLOW, nullptr);
        if (g_msgTaskbarCreated) ChangeWindowMessageFilterEx(app.menuOwnerHwnd, g_msgTaskbarCreated, MSGFLT_ALLOW, nullptr);
    }

    int initW = (int)std::round(CatPhysics::CanvasWidth * app.settings.scale);
    int initH = (int)std::round(CatPhysics::CanvasHeight * app.settings.scale);
    int initX = 0, initY = 0;
    if (app.settings.posX != -99999 && app.settings.posY != -99999) {
        initX = app.settings.posX; initY = app.settings.posY;
    } else {
        computeDefaultOrigin(initW, initH, initX, initY);
    }

    DWORD exStyle = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT
                  | (app.settings.alwaysOnTop ? WS_EX_TOPMOST : 0);

    app.hwnd = CreateWindowExW(
        exStyle,
        wc.lpszClassName,
        L"Whisku",
        WS_POPUP,
        initX, initY, initW, initH,
        nullptr, nullptr, hInst, nullptr
    );
    if (!app.hwnd) {
        if (app.menuOwnerHwnd) DestroyWindow(app.menuOwnerHwnd);
        lookLoader::cancel();
        lookLoader::waitIdle(2000);
        app.lookPaint.reset();   // its GDI+ objects can't outlive GDI+
        textcache::shutdownGdiplus(gdipToken);
        if (hMutex) CloseHandle(hMutex);
        return 1;
    }

    applyWindowScaleAndPosition(app, false);
    app.input.registerRawInput(app.hwnd);
    registerTrayIcon(app);

    // Win+L / fast-user-switch notifications (see recoverAfterSystemEvent)
    app.sessionNotifyRegistered = WTSRegisterSessionNotification(app.hwnd, NOTIFY_FOR_THIS_SESSION) != FALSE;
    // Foreground changes (games launching) -> re-assert topmost
    app.foregroundHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                         onForegroundChanged, 0, 0, WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);

    // Global shortcut Ctrl+Alt+Shift+P to toggle full click-through anytime!
    if (app.menuOwnerHwnd) {
        RegisterHotKey(app.menuOwnerHwnd, HOTKEY_CLICKTHROUGH_ID, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'P');
        if (UPDATE_CHECKS_ENABLED) startAsyncUpdateCheck(app.menuOwnerHwnd, false, 2500);
    }

    ShowWindow(app.hwnd, SW_SHOWNOACTIVATE);

    // Cat Link: hide keyboard activity in password fields; reconnect if it was on.
    g_passwordWatcher.start();
    g_audioWatcher.start();
    g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouseHookProc, hInst, 0);
    app.link.setPaused(regReadDword(L"LinkPaused", 0) != 0);
    if (regReadDword(L"LinkEnabled", 0)) {
        if (auto code = catlink::Code::parse(app.savedLinkCode)) app.link.start(*code);
    }

    app.lastTickTime = nowSeconds();
    app.frames.frameDone(nowSeconds(), tickAndRender(app));
    app.frames.fullUntil = nowSeconds() + frames::HoldFull;
    SetTimer(app.hwnd, TIMER_RENDER, app.renderTimerMs, nullptr);
    SetTimer(app.hwnd, TIMER_OFFER_HOOKS, 4000, nullptr);

    // Frame loop. WM_TIMER is only generated when the queue is empty, so a 1000-8000 Hz gaming mouse
    // (one WM_INPUT per report) could starve it and freeze the cat. Here frames are driven by time:
    // drain messages for at most ~10 ms, then render if a frame is due. WM_TIMER still calls
    // renderIfDue() so the cat keeps animating inside menus / message boxes (their own modal loops).
    MSG msg = {};
    int exitCode = 0;
    bool running = true;
    while (running) {
        double now = nowSeconds();
        bool frameRate = app.isVisible || app.friendCat.shown || app.link.connected();
        double waitSec = frameRate ? (app.frames.wakeRequested ? 0.0 : app.frames.nextFrame - now) : 0.25;
        if (waitSec > 0.0) {
            MsgWaitForMultipleObjectsEx(0, nullptr, (DWORD)(waitSec * 1000.0), QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        double drainUntil = nowSeconds() + 0.010;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                running = false;
                exitCode = (int)msg.wParam;
                break;
            }
            if (settingsui::handleKeyboard(&msg)) continue;   // Tab / Enter in the settings window
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            if (nowSeconds() > drainUntil) break;
        }
        if (!running) break;
        renderIfDue(app);
        linkTick(app);
        housekeeping(app);
    }

    g_app = nullptr;
    lookLoader::cancel();    // a look being got ready is dropped (it holds no GDI+ objects)
    lookLoader::waitIdle(2000);
    app.lookPaint.reset();   // its GDI+ objects can't outlive GDI+
    textcache::shutdownGdiplus(gdipToken);
    if (hMutex) CloseHandle(hMutex);
    // A loader thread still cutting a huge look (it can't stop in the middle of a shape) mustn't meet the built-in
    // looks it reads being torn down: end without static destructors then.
    if (lookLoader::running.load() > 0) std::_Exit(exitCode);
    return exitCode;
}
