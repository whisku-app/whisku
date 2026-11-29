#pragma once
// UI language (same as macOS Sources/Localization.swift): follow the Windows display language, or a fixed
// choice from the Language menu, saved as HKCU\Software\Whisku\Language (0 = system, 1 = Simplified Chinese,
// 2 = English, 3 = Traditional Chinese, 4 = Japanese, 5 = Korean, 6 = French, 7 = Spanish). The text itself lives in l10n/<language>.json, generated into Strings.hpp as Loc::.

#include <windows.h>
#include <string>
#include <vector>
#include "Strings.hpp"

namespace l10n {

enum class Language : DWORD { System = 0, Chinese = 1, English = 2, ChineseTraditional = 3, Japanese = 4, Korean = 5, French = 6, Spanish = 7 };

inline Language readSetting() {
    DWORD value = 0, size = sizeof(value);
    if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Whisku", L"Language", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) {
        return Language::System;
    }
    return value <= 7 ? static_cast<Language>(value) : Language::System;
}

inline Language& current() {
    static Language language = readSetting();
    return language;
}

/// The table index of a language code; a language without text falls back (Traditional → Simplified
/// Chinese, anything else → English).
inline int indexOf(const std::wstring& code) {
    for (int i = 0; i < Loc::languageCount; ++i) if (code == Loc::languages[i]) return i;
    if (code == L"zh-Hant") return indexOf(L"zh-Hans");
    return 0;
}

/// The Windows display language as one of ours.
inline std::wstring systemLanguage() {
    LANGID id = GetUserDefaultUILanguage();
    switch (PRIMARYLANGID(id)) {
        case LANG_CHINESE: {
            WORD sub = SUBLANGID(id);
            bool traditional = sub == SUBLANG_CHINESE_TRADITIONAL || sub == SUBLANG_CHINESE_HONGKONG || sub == SUBLANG_CHINESE_MACAU;
            return traditional ? L"zh-Hant" : L"zh-Hans";
        }
        case LANG_JAPANESE: return L"ja";
        case LANG_KOREAN: return L"ko";
        case LANG_FRENCH: return L"fr";
        case LANG_SPANISH: return L"es";
        default: return L"en";
    }
}

inline const wchar_t* codeOf(Language language) {
    switch (language) {
        case Language::Chinese: return L"zh-Hans";
        case Language::English: return L"en";
        case Language::ChineseTraditional: return L"zh-Hant";
        case Language::Japanese: return L"ja";
        case Language::Korean: return L"ko";
        case Language::French: return L"fr";
        case Language::Spanish: return L"es";
        default: return nullptr;
    }
}

inline int indexFor(Language language) {
    const wchar_t* code = codeOf(language);
    return indexOf(code ? std::wstring(code) : systemLanguage());
}

/// A choice in the Language menu: each language in its own language, so it can be found from any other.
struct Choice { Language language; std::wstring name; };

/// The Language menu: the system, then the languages that have text.
inline std::vector<Choice> choices() {
    const std::pair<Language, const wchar_t*> all[] = {
        { Language::English, L"English" }, { Language::Chinese, L"简体中文" }, { Language::ChineseTraditional, L"繁體中文" },
        { Language::Japanese, L"日本語" }, { Language::Korean, L"한국어" }, { Language::French, L"Français" }, { Language::Spanish, L"Español" } };
    std::vector<Choice> out{ { Language::System, Loc::languageSystem() } };
    for (const auto& [language, name] : all)
        for (int i = 0; i < Loc::languageCount; ++i)
            if (std::wstring(Loc::languages[i]) == codeOf(language)) out.push_back({ language, name });
    return out;
}

/// Where Loc::current() starts (read on first use of any text).
inline int startIndex() { return indexFor(current()); }

/// The font for text Whisku draws itself (bubbles, name tags, the nickname dialog) in the current language. GDI+
/// doesn't fall back to another font, so it must have the script: YaHei has no Hangul, and Japanese and
/// Traditional Chinese want their own glyph shapes.
inline const wchar_t* drawingFont() {
    std::wstring lang = Loc::languages[Loc::current()];
    if (lang == L"ja") return L"Yu Gothic UI";
    if (lang == L"ko") return L"Malgun Gothic";
    if (lang == L"zh-Hant") return L"Microsoft JhengHei UI";
    return L"Microsoft YaHei UI";
}

/// The key bubbles' font: Segoe UI, or the drawing font for scripts it lacks.
inline const wchar_t* badgeFont() {
    std::wstring lang = Loc::languages[Loc::current()];
    return (lang == L"ja" || lang == L"ko" || lang == L"zh-Hant") ? drawingFont() : L"Segoe UI";
}

/// True when the UI is in Chinese.
inline bool isChinese() { return std::wstring(Loc::languages[Loc::current()]).rfind(L"zh", 0) == 0; }

inline void set(Language language) {
    current() = language;
    Loc::current() = indexFor(language);
    DWORD value = static_cast<DWORD>(language);
    RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Whisku", L"Language", REG_DWORD, &value, sizeof(value));
}

/// Self-tests: show one language without saving it (nullptr = back to the saved setting).
inline void useForTest(const wchar_t* code) {
    Loc::current() = code ? indexOf(code) : indexFor(current());
}

}  // namespace l10n
