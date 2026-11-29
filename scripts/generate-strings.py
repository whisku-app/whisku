#!/usr/bin/env python3
"""The app's text in every language: l10n/<language>.json -> Sources/Strings.swift and windows/src/Strings.hpp.

l10n/en.json is the source: every key, its English text, and its {placeholders}. A value is a string, or
{"one": ..., "other": ...} for text that depends on a number (the number is the {count} placeholder). Every
other language file has the same keys; a translation may reorder the placeholders but must keep all of them.
The app shows English for a key a language leaves out, but `--check` (run in CI) fails on any missing key,
unknown key or placeholder mismatch, and on generated files that are out of date.

    python3 scripts/generate-strings.py          regenerate both files
    python3 scripts/generate-strings.py --check  check the language files and the generated files
"""
import argparse
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
L10N = ROOT / 'l10n'
# Table order: English first (the fallback), then the others.
LANGUAGES = ['en', 'zh-Hans', 'zh-Hant', 'ja', 'ko', 'fr', 'es']
PLACEHOLDER = re.compile(r'\{([A-Za-z][A-Za-z0-9]*)\}')
SEP = '\u001f'   # joins the plural forms of one entry in the tables
# Keys become Swift and C++ names: no keywords, and nothing windows.h defines as a macro.
RESERVED = set('''as any associatedtype break case catch class continue default defer deinit do else enum extension
    fallthrough false fileprivate for func guard if import in init inout internal is let nil open operator private
    protocol public repeat rethrows return self some static struct subscript super switch throw throws true try
    typealias var where while auto bool char const delete double float goto inline int long new register short
    signed sizeof template this typedef typename union unsigned using virtual void volatile
    min max near far small interface hyper boolean cdecl pascal friend protected explicit export mutable namespace
    noexcept nullptr static_assert thread_local typeid decltype constexpr alignas alignof and or not xor bitand bitor
    compl asm wchar_t concept requires module'''.split())


def param(name):
    """A placeholder's name as a Swift/C++ parameter (the text keeps {name})."""
    return name + '_' if name in RESERVED else name


def load(lang):
    path = L10N / f'{lang}.json'
    return json.loads(path.read_text()) if path.exists() else None


def forms(value):
    """(one, other) of a value; a plain string is both."""
    if isinstance(value, dict):
        return value.get('one', value['other']), value['other']
    return value, value


def placeholders(value):
    names = []
    for text in forms(value):
        for name in PLACEHOLDER.findall(text):
            if name not in names:
                names.append(name)
    return names


def check(langs):
    en = langs['en']
    problems = []
    for key, value in en.items():
        if not re.fullmatch(r'[a-z][A-Za-z0-9]*', key):
            problems.append(f'en: key "{key}" must be lowerCamelCase')
        if key in RESERVED:
            problems.append(f'en: key "{key}" is a Swift/C++ keyword or a windows.h macro')
        if isinstance(value, dict) and 'count' not in placeholders(value):
            problems.append(f'en: plural "{key}" needs a {{count}} placeholder')
    for lang, table in langs.items():
        if lang == 'en':
            continue
        for key in en:
            if key not in table:
                problems.append(f'{lang}: missing "{key}"')
            elif set(placeholders(table[key])) != set(placeholders(en[key])):
                problems.append(f'{lang}: "{key}" has placeholders {placeholders(table[key])}, English has {placeholders(en[key])}')
            elif isinstance(en[key], dict) != isinstance(table[key], dict):
                problems.append(f'{lang}: "{key}" must {"" if isinstance(en[key], dict) else "not "}have plural forms like English')
        for key in table:
            if key not in en:
                problems.append(f'{lang}: unknown key "{key}"')
    return problems


def swift_literal(text):
    out = text.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\t', '\\t')
    out = out.replace(SEP, '\\u{1F}')
    return f'"{out}"'


def cpp_literal(text):
    out = []
    for ch in text:
        code = ord(ch)
        if ch == '\\': out.append('\\\\')
        elif ch == '"': out.append('\\"')
        elif ch == '\n': out.append('\\n')
        elif ch == '\t': out.append('\\t')
        elif ch == SEP: out.append('\\037')   # octal: can't run into a following character
        elif code > 0xFFFF: out.append(f'\\U{code:08X}')   # outside the BMP (emoji): escaped
        else: out.append(ch)
    return 'L"' + ''.join(out) + '"'


def entry(value):
    one, other = forms(value)
    return one + SEP + other if isinstance(value, dict) else other


def generate(langs):
    en = langs['en']
    keys = list(en)
    present = [lang for lang in LANGUAGES if lang in langs]
    tables = {lang: [entry(langs[lang].get(key, '')) for key in keys] for lang in present}
    ident = {lang: re.sub(r'[^A-Za-z]', '', lang.title().replace('-', '')) for lang in present}
    ident = {lang: name[0].lower() + name[1:] for lang, name in ident.items()}   # en, zhHans, zhHant, ...

    # ---- Swift ----
    sw = ['// Generated by scripts/generate-strings.py from l10n/*.json; edit those, not this file.',
          'import Foundation', '',
          '/// The app\'s text in the current language (`Loc.current`, set by L10n). A text a language lacks is',
          '/// shown in English.',
          'enum Loc {',
          '    /// The languages with text, in table order (English first).',
          f'    static let languages = [{", ".join(swift_literal(l) for l in present)}]',
          '    /// Index into `languages` (starts from the saved setting on first use).',
          '    static var current = L10n.startIndex()', '',
          f'    private static let tables: [[String]] = [{", ".join(ident[l] for l in present)}]',
          '    private static func s(_ i: Int) -> String {',
          '        let text = tables[current][i]',
          '        return text.isEmpty ? tables[0][i] : text',
          '    }',
          '    private static func f(_ i: Int, _ args: [(String, Any)]) -> String {',
          '        fill(s(i), args)',
          '    }',
          '    private static func fill(_ text: String, _ args: [(String, Any)]) -> String {',
          '        var out = text',
          '        for (name, value) in args { out = out.replacingOccurrences(of: "{\\(name)}", with: "\\(value)") }',
          '        return out',
          '    }',
          '    /// One or other form by the current language\'s plural rule.',
          '    private static func p(_ i: Int, _ count: Int, _ args: [(String, Any)]) -> String {',
          f'        let parts = s(i).components(separatedBy: "\\u{{{ord(SEP):X}}}")',
          '        let lang = languages[current]',
          '        let one = lang == "fr" ? (count == 0 || count == 1) : (count == 1 && (lang == "en" || lang == "es"))',
          '        return fill(one && parts.count > 1 ? parts[0] : parts[parts.count - 1], [("count", count)] + args)',
          '    }', '']
    for i, key in enumerate(keys):
        value = en[key]
        names = placeholders(value)
        one, other = forms(value)
        sw.append(f'    /// {other.splitlines()[0] if other else ""}'[:120].rstrip())
        if isinstance(value, dict):
            rest = [n for n in names if n != 'count']
            params = ', '.join(['_ count: Int'] + [f'_ {param(n)}: Any' for n in rest])
            args = ', '.join(f'("{n}", {param(n)})' for n in rest)
            sw.append(f'    static func {key}({params}) -> String {{ p({i}, count, [{args}]) }}')
        elif names:
            params = ', '.join(f'_ {param(n)}: Any' for n in names)
            args = ', '.join(f'("{n}", {param(n)})' for n in names)
            sw.append(f'    static func {key}({params}) -> String {{ f({i}, [{args}]) }}')
        else:
            sw.append(f'    static var {key}: String {{ s({i}) }}')
    for lang in present:
        sw.append('')
        sw.append(f'    private static let {ident[lang]}: [String] = [')
        sw += [f'        {swift_literal(t)},' for t in tables[lang]]
        sw.append('    ]')
    sw.append('}')

    # ---- C++ (Windows) ----
    cp = ['// Generated by scripts/generate-strings.py from l10n/*.json; edit those, not this file.',
          '#pragma once', '#include <initializer_list>', '#include <string>', '#include <utility>', '',
          '// The app\'s text in the current language (Loc::current(), set by l10n). A text a language lacks is',
          '// shown in English.',
          'namespace l10n { inline int startIndex(); }   // Localization.hpp', '',
          'namespace Loc {', '',
          f'inline const wchar_t* const languages[] = {{ {", ".join(cpp_literal(l) for l in present)} }};',
          f'constexpr int languageCount = {len(present)};',
          '/// Index into `languages` (starts from the saved setting on first use).',
          'inline int& current() { static int value = l10n::startIndex(); return value; }', '',
          'namespace detail {']
    for lang in present:
        cp.append(f'inline const wchar_t* const {ident[lang]}[] = {{')
        cp += [f'    {cpp_literal(t)},' for t in tables[lang]]
        cp.append('};')
    cp += [f'inline const wchar_t* const* const tables[] = {{ {", ".join(ident[l] for l in present)} }};',
           'inline const wchar_t* s(int i) {',
           '    const wchar_t* text = tables[current()][i];',
           '    return *text ? text : tables[0][i];',
           '}',
           'inline std::wstring fill(std::wstring text, std::initializer_list<std::pair<const wchar_t*, std::wstring>> args) {',
           '    for (const auto& [name, value] : args) {',
           '        std::wstring token = std::wstring(L"{") + name + L"}";',
           '        for (size_t at = text.find(token); at != std::wstring::npos; at = text.find(token, at + value.size()))',
           '            text.replace(at, token.size(), value);',
           '    }',
           '    return text;',
           '}',
           'inline std::wstring f(int i, std::initializer_list<std::pair<const wchar_t*, std::wstring>> args) { return fill(s(i), args); }',
           '/// One or other form by the current language\'s plural rule.',
           'inline std::wstring p(int i, int count, std::initializer_list<std::pair<const wchar_t*, std::wstring>> args) {',
           '    std::wstring all = s(i);',
           f'    size_t split = all.find(L\'\\x{ord(SEP):X}\');',
           '    std::wstring lang = languages[current()];',
           '    bool one = lang == L"fr" ? (count == 0 || count == 1) : (count == 1 && (lang == L"en" || lang == L"es"));',
           '    std::wstring text = split == std::wstring::npos ? all : (one ? all.substr(0, split) : all.substr(split + 1));',
           '    text = fill(text, { { L"count", std::to_wstring(count) } });',
           '    return fill(text, args);',
           '}',
           '}  // namespace detail', '']
    for i, key in enumerate(keys):
        value = en[key]
        names = placeholders(value)
        one, other = forms(value)
        cp.append(f'/// {other.splitlines()[0] if other else ""}'[:120].rstrip())
        if isinstance(value, dict):
            rest = [n for n in names if n != 'count']
            params = ', '.join(['int count'] + [f'const std::wstring& {param(n)}' for n in rest])
            args = ', '.join(f'{{ L"{n}", {param(n)} }}' for n in rest)
            cp.append(f'inline std::wstring {key}({params}) {{ return detail::p({i}, count, {{ {args} }}); }}')
        elif names:
            params = ', '.join(f'const std::wstring& {param(n)}' for n in names)
            args = ', '.join(f'{{ L"{n}", {param(n)} }}' for n in names)
            cp.append(f'inline std::wstring {key}({params}) {{ return detail::f({i}, {{ {args} }}); }}')
        else:
            cp.append(f'inline const wchar_t* {key}() {{ return detail::s({i}); }}')
    cp += ['', '}  // namespace Loc', '']
    return {ROOT / 'Sources/Strings.swift': '\n'.join(sw) + '\n', ROOT / 'windows/src/Strings.hpp': '\n'.join(cp)}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--check', action='store_true')
    args = parser.parse_args()
    langs = {lang: table for lang in LANGUAGES if (table := load(lang)) is not None}
    problems = check(langs)
    outputs = generate(langs)
    if args.check:
        problems += [f'out of date: {path.relative_to(ROOT)} (run scripts/generate-strings.py)'
                     for path, text in outputs.items() if not path.exists() or path.read_text() != text]
        if problems:
            print('\n'.join(problems)); sys.exit(1)
        print(f'Strings are consistent: {len(langs["en"])} texts in {", ".join(langs)}')
        return
    if problems:
        print('\n'.join(problems)); sys.exit(1)
    for path, text in outputs.items():
        path.write_text(text)
    print(f'Generated {len(langs["en"])} texts in {", ".join(langs)}')


if __name__ == '__main__':
    main()
