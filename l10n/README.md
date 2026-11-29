# Whisku's text in every language

Each file holds all of the app's text (macOS and Windows) in one language:

- `en.json`: English, the source. Every key, its text, and its `{placeholders}`.
- `zh-Hans.json` Simplified Chinese, `zh-Hant.json` Traditional Chinese (Taiwan), `ja.json` Japanese, `ko.json` Korean,
  `fr.json` French, `es.json` Spanish.

`GLOSSARY.md` has the terms every translation uses (and each OS's own names for its settings) and the style rules.

A value is a string, or `{"one": "...", "other": "..."}` for text that depends on a number (the number is
`{count}`). Languages without plural forms (Chinese, Japanese, Korean) use only `"other"`.

To translate: keep every key and every `{placeholder}` (you may move placeholders around in the sentence),
keep emoji and symbols such as `→`, `●` and `🐱`, and keep the product names Whisku, Claude Code, Codex,
ChatGPT and AirPods as they are.

After editing, run `python3 scripts/generate-strings.py`. It writes `Sources/Strings.swift` (macOS) and
`windows/src/Strings.hpp` (Windows); don't edit those by hand. `--check` (also run in CI) reports missing
keys, unknown keys and placeholder mismatches.
