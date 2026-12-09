import Foundation

/// UI language: follow the system, or a fixed choice from the 「语言 / Language」 picker. The text itself lives in
/// l10n/<language>.json, generated into Strings.swift as `Loc` (the Windows version does the same in
/// Localization.hpp and Strings.hpp).
enum AppLanguage: String, CaseIterable {
    // The raw values are what's saved ("chinese" is Simplified Chinese, as before Traditional existed).
    case system, english, chinese, chineseTraditional, japanese, korean, french, spanish

    /// The language code it stands for (nil = follow the system).
    var code: String? {
        switch self {
        case .system: return nil
        case .english: return "en"
        case .chinese: return "zh-Hans"
        case .chineseTraditional: return "zh-Hant"
        case .japanese: return "ja"
        case .korean: return "ko"
        case .french: return "fr"
        case .spanish: return "es"
        }
    }

    /// The name in the picker: each language in its own language, so it can be found from any other.
    var nativeName: String {
        switch self {
        case .system: return Loc.languageSystem
        case .english: return "English"
        case .chinese: return "简体中文"
        case .chineseTraditional: return "繁體中文"
        case .japanese: return "日本語"
        case .korean: return "한국어"
        case .french: return "Français"
        case .spanish: return "Español"
        }
    }

    /// The choices in the picker: the system, then the languages that have text.
    static var available: [AppLanguage] { allCases.filter { $0.code.map(Loc.languages.contains) ?? true } }
}

enum L10n {
    private static let key = "Whisku.Language"

    static var setting: AppLanguage {
        get { AppLanguage(rawValue: UserDefaults.standard.string(forKey: key) ?? "") ?? .system }
        set {
            UserDefaults.standard.set(newValue.rawValue, forKey: key)
            Loc.current = index(for: newValue)
            applyToSystemText()
        }
    }

    /// Set when Whisku has written its own AppleLanguages (below), so "System" knows to ignore it.
    private static let setsSystemTextKey = "Whisku.SetsAppleLanguages"
    private static var setsSystemText = false

    /// macOS's own text in Whisku (the OK button of a dialog, a text field's right-click menu) follows Whisku's
    /// language: Whisku's own AppleLanguages is set to it, and removed again for "System". macOS reads it as an
    /// app starts, so a change shows after a restart. Runs at launch, before any text is read, and on every change.
    static func applyToSystemText() {
        let defaults = UserDefaults.standard
        if let code = setting.code {
            defaults.set([code], forKey: "AppleLanguages")
            defaults.set(true, forKey: setsSystemTextKey)
            setsSystemText = true
        } else if defaults.bool(forKey: setsSystemTextKey) {
            defaults.removeObject(forKey: "AppleLanguages")
            defaults.removeObject(forKey: setsSystemTextKey)
        }
    }

    /// True when the UI is in Chinese.
    static var isChinese: Bool { Loc.languages[Loc.current].hasPrefix("zh") }

    /// `--render-settings` only: draw in one language without changing the saved setting.
    static func setForRendering(language code: String) { Loc.current = index(of: code) }

    /// Where `Loc.current` starts (read on first use of any text).
    static func startIndex() -> Int { index(for: setting) }

    private static func index(for language: AppLanguage) -> Int {
        index(of: language.code ?? systemLanguage())
    }

    /// The system's first preferred language, as one of ours: Chinese → the script it names ("zh-Hans-HK" is
    /// Simplified Chinese with the Hong Kong region), or else Traditional for Taiwan, Hong Kong and Macau and
    /// Simplified for the rest; anything else → the base language.
    private static func systemLanguage() -> String {
        // Once Whisku has set its own AppleLanguages (applyToSystemText), Locale.preferredLanguages returns it, so
        // read the Mac's own list instead.
        let mac = setsSystemText ? CFPreferencesCopyValue("AppleLanguages" as CFString, kCFPreferencesAnyApplication,
                                                          kCFPreferencesCurrentUser, kCFPreferencesAnyHost) as? [String] : nil
        let id = (mac?.first ?? Locale.preferredLanguages.first ?? "en").lowercased()
        if id.hasPrefix("zh") {
            if id.contains("hans") { return "zh-Hans" }
            let traditional = id.contains("hant") || ["-tw", "-hk", "-mo"].contains { id.hasSuffix($0) }
            return traditional ? "zh-Hant" : "zh-Hans"
        }
        return String(id.prefix { $0 != "-" && $0 != "_" })
    }

    /// The table index of a language code; a language without text falls back (Traditional → Simplified
    /// Chinese, anything else → English).
    static func index(of code: String) -> Int {
        if let i = Loc.languages.firstIndex(of: code) { return i }
        if code == "zh-Hant", let i = Loc.languages.firstIndex(of: "zh-Hans") { return i }
        return 0
    }
}
