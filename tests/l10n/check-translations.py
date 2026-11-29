#!/usr/bin/env python3
"""Checks on the translations in l10n/*.json that generate-strings.py --check doesn't make.

Errors (exit 1): something that will show up wrong in the app.
  - a plural form that loses a placeholder (French "one" is also used for 0, so it must keep {count})
  - an emoji or symbol from the English text missing (→ ● ⌥ ⌘ ⌨ ✓ ☕ 🐱 💢 …)
  - a name, key combination, file name, command or link from the English text missing (GLOSSARY.md: keep
    them; a whisku.app link may add the language's folder, such as /fr/)
  - leading or trailing spaces/newlines that differ from English (some texts are joined to others)
  - Simplified-only characters in Traditional Chinese
Warnings (printed, don't fail): worth a look by someone who reads the language.
  - text identical to English (maybe untranslated)
  - a glossary term in the English text whose agreed translation is missing
  - short texts (menus, buttons, bubbles) much wider than the English

    python3 tests/l10n/check-translations.py            errors and warnings
    python3 tests/l10n/check-translations.py --errors   errors only
"""
import json
import re
import sys
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
L10N = ROOT / 'l10n'
LANGS = ['zh-Hans', 'zh-Hant', 'ja', 'ko', 'fr', 'es']
PLACEHOLDER = re.compile(r'\{([A-Za-z][A-Za-z0-9]*)\}')

# Kept as they are in every language (GLOSSARY.md). WeChat is 微信 in Chinese.
# Simplified Chinese is the app's original second language and is checked only for placeholders and symbols
# (its donate text and link differ on purpose). "WeChat" as an example chat app may become LINE, KakaoTalk ...
NAMES = ['Whisku', 'Claude Code', 'Codex', 'ChatGPT', 'AirPods', 'GitHub', 'EMQX', 'HID', 'EventTap', 'Raw Input',
         'Ko-fi', 'PayPal', 'WeChat Pay']
NAMES_FREE = {'zh-Hans'}
CJK = {'zh-Hans', 'zh-Hant', 'ja'}   # no spaces between words: may drop a space next to the joined text
TOKEN = re.compile(r'(?:Ctrl|Alt|Shift|⌥|⌘)(?:\s*\+\s*[A-Za-z]+)+'      # key combinations
                   r'|[\w.-]+\.(?:json|exe|app|before-whisku-hooks)\b'     # file names
                   r'|(?<![\w/])/hooks\b'                                  # the /hooks command
                   r'|https?://\S+')

# Characters that exist only in Simplified Chinese (their Traditional forms differ). Only common UI ones;
# ambiguous characters that are also valid Traditional (系, 准, 里, 只, 台, 干, 面, 制 …) are left out.
# 后 几 据 种 适 术 价 stay: they are Traditional only in rare words (listed in TRADITIONAL_WORDS when needed), and
# in UI text they almost always mean a Simplified form slipped in (後, 幾, 據, 種, 適, 術, 價).
SIMPLIFIED_ONLY = set(
    '这们设键连线开关时钟发现认个为会对后动显应务载检页标盘复请输码击离还没从让给听说话过进选择语画声览题颜肤头实么样机'
    '电脑转换戏总优价传伤体侧储儿兴养写军决况净凉减几创删别剧办劳势区医华协单卖压厌县参双变叠号吗启员响团园围国图圆场坏块'
    '执扩扫扬扰抢护报担拟拥拦择挂挡挤挥损换据摄摆摇数无旧显暂术杀杂权条来极构枪标栏树档梦检楼横欢毁毕气汇汤沟泽洁浅测浏'
    '浓满滚灭灯灵热烦烧爱状独猎猫环现电画疗盖监盘矿础确种积称稳穷竞笔签简类紧红约级纪纯纸练组细终经结络绝统继续维绿缓编'
    '缩网罗职联肤脑脚脱艺节药获营虑虽补装见规视觉触计订讨训议讯记讲许论访证评识诉词译试该详误说读课谁调谈谢贝负财责败货'
    '质购费赏赛赞赶趋跃踪车轨轮软轻较辅辆辑输边达过运远违迟适递逻遗邮释针钢钥钮钱铁铃银链销锁错锅镜长门闭问闲间闻阅队阶'
    '际陆险随隐难静须顶项顺预领频额风飞饭饮马驱验鱼鲜鸟鸡黄齐龙')
# Traditional words that use one of those characters correctly.
TRADITIONAL_WORDS = ('皇后', '茶几', '拮据')

# English term → agreed translation per language (GLOSSARY.md). Matched case-insensitively in the English text.
GLOSSARY = {
    'Cat Link': {'zh-Hant': '貓咪連線', 'ja': '猫リンク', 'ko': '캣 링크', 'fr': 'Cat Link', 'es': 'Cat Link'},
    'pairing code': {'zh-Hant': '配對碼', 'ja': 'ペアリングコード', 'ko': '페어링 코드', 'fr': "code d'appairage",
                     'es': 'código de emparejamiento'},
    'break reminder': {'zh-Hant': '休息提醒', 'ja': '休憩リマインダー', 'ko': '휴식 알림', 'fr': 'rappel de pause',
                       'es': 'recordatorio de descanso'},
    'eye color': {'zh-Hant': '瞳色', 'ja': '目の色', 'ko': '눈 색', 'fr': 'couleur des yeux', 'es': 'color de ojos'},
    'keyboard colors': {'zh-Hant': '鍵盤配色', 'ja': 'キーボードの配色', 'ko': '키보드 색', 'fr': 'couleurs du clavier',
                        'es': 'colores del teclado'},
    'System Settings': {'zh-Hant': '系統設定', 'ja': 'システム設定', 'ko': '시스템 설정', 'fr': 'Réglages Système',
                        'es': 'Ajustes del Sistema'},
    'Input Monitoring': {'zh-Hant': '輸入監控', 'ja': '入力監視', 'ko': '입력 모니터링', 'fr': "Surveillance de l'entrée",
                         'es': 'Monitorización de entrada'},
    'Privacy & Security': {'zh-Hant': '隱私權與安全性', 'ja': 'プライバシーとセキュリティ', 'ko': '개인정보 보호 및 보안',
                           'fr': 'Confidentialité et sécurité', 'es': 'Privacidad y seguridad'},
    'Open Anyway': {'zh-Hant': '強制打開', 'ja': 'このまま開く', 'ko': '그래도 열기', 'fr': 'Ouvrir quand même',
                    'es': 'Abrir igualmente'},
}

# Texts that are the same as English on purpose.
SAME_AS_ENGLISH_OK = re.compile(r'^[\W\d_]*$|^(?:OK|Demo|Cat Link|Whisku.*|Raw Input|EMQX.*|Ko-fi|GitHub|Codex|Claude Code)$')


def forms(value):
    if isinstance(value, dict):
        return {'one': value.get('one', value['other']), 'other': value['other']}
    return {'other': value}


def names(text):
    return set(PLACEHOLDER.findall(text))


def symbols(text):
    """Emoji and symbols (Unicode So/Sm, arrows, dingbats), ignoring ones inside placeholders."""
    text = PLACEHOLDER.sub('', text)
    return {ch for ch in text if unicodedata.category(ch) in ('So', 'Sm') and ch not in '+<>=|~'}


def width(text):
    text = PLACEHOLDER.sub('xxxx', text)
    return sum(2 if unicodedata.east_asian_width(ch) in 'WF' else 1 for ch in text)


def edges(text):
    lead = re.match(r'\s*', text).group()
    trail = re.search(r'\s*$', text).group()
    return lead, trail


def check():
    en = json.loads((L10N / 'en.json').read_text())
    errors, warnings = [], []
    for lang in LANGS:
        table = json.loads((L10N / f'{lang}.json').read_text())
        for key, en_value in en.items():
            if key not in table:
                continue   # generate-strings.py --check reports missing keys
            en_forms, tr_forms = forms(en_value), forms(table[key])
            en_text = en_forms['other']
            for form, text in tr_forms.items():
                where = f'{lang} {key}' + (f' ({form})' if isinstance(en_value, dict) else '')
                # Placeholders, per form. English "one" may spell out the 1; French "one" is also used for 0.
                want = names(en_text)
                if form == 'one' and lang == 'es':
                    want = want - {'count'} | (names(text) & {'count'})
                missing = want - names(text)
                if missing:
                    errors.append(f'{where}: missing placeholder {", ".join("{" + m + "}" for m in sorted(missing))}')
                # Symbols and emoji.
                lost = symbols(en_forms.get(form, en_text)) - symbols(text)
                if lost:
                    errors.append(f'{where}: missing symbol {" ".join(sorted(lost))}')
                # Names, key combinations, file names, commands.
                for name in NAMES if lang not in NAMES_FREE else []:
                    if name in en_text and name not in text:
                        errors.append(f'{where}: "{name}" must stay as it is')
                for token in TOKEN.findall(en_text) if lang not in NAMES_FREE else []:
                    squash = lambda s: re.sub(r'\s+', '', s)
                    # whisku.app has a page per language: its links may add the language's folder.
                    site = re.fullmatch(r'(https://whisku\.app/)(\S*)', token)
                    if site and re.search(re.escape(site[1]) + r'(?:[a-z]{2}(?:-[a-z]+)?/)?' + re.escape(site[2]), text):
                        continue
                    if squash(token) not in squash(text):
                        errors.append(f'{where}: "{token}" must stay as it is')
                # Leading/trailing whitespace.
                ours, theirs = edges(text), edges(en_forms.get(form, en_text))
                if lang in CJK:   # a dropped edge space is fine; an added one or a newline change is not
                    ours, theirs = (tuple(e.replace(' ', '') for e in ours), tuple(e.replace(' ', '') for e in theirs))
                if ours != theirs:
                    errors.append(f'{where}: leading/trailing whitespace {edges(text)!r} differs from English '
                                  f'{edges(en_forms.get(form, en_text))!r}')
                # Simplified characters in Traditional Chinese.
                if lang == 'zh-Hant':
                    plain = text
                    for word in TRADITIONAL_WORDS:
                        plain = plain.replace(word, '')
                    bad = sorted({ch for ch in plain if ch in SIMPLIFIED_ONLY})
                    if bad:
                        errors.append(f'{where}: Simplified characters {"".join(bad)} in "{text[:40]}"')
                # Warnings.
                if text == en_text and not SAME_AS_ENGLISH_OK.match(text.strip()) and len(re.findall(r'[A-Za-z]{3,}', PLACEHOLDER.sub('', text))) >= 1:
                    warnings.append(f'{where}: same as English: "{text[:60]}"')
                for term, wanted in GLOSSARY.items():
                    if term.lower() in en_text.lower() and lang in wanted and wanted[lang].lower() not in text.lower():
                        warnings.append(f'{where}: English has "{term}", expected "{wanted[lang]}": "{text[:70]}"')
                if '\n' not in en_text and len(en_text) <= 32 and width(text) > max(width(en_text) * 1.5, width(en_text) + 8):
                    warnings.append(f'{where}: {width(text)} wide vs English {width(en_text)}: "{text}" / "{en_text}"')
    return errors, warnings


def main():
    errors, warnings = check()
    if '--errors' not in sys.argv:
        for w in warnings:
            print('warning:', w)
    for e in errors:
        print('ERROR:', e)
    print(f'{len(errors)} errors, {len(warnings)} warnings')
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
