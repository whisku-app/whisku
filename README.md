<p align="center">
  <img src="assets/whisku-icon.png" width="128" alt="Whisku icon: Huahua, a white cat with orange and brown patches, on a sky-blue tile"/>
</p>

<h1 align="center">Whisku</h1>

<p align="center">
  A tiny desktop cat that types, scrolls and naps along with you. For Mac and Windows.<br/>
  Its name is <b>Whisku</b> (WHIS-koo), like the app.
</p>

<p align="center">
  <b>English</b> | <a href="README.zh-CN.md">简体中文</a>
</p>

<p align="center">
  <img src="assets/demo_typing.gif" width="265" alt="Whisku typing along on its little keyboard, then reaching for the mouse"/>
  <img src="assets/demo_hunting.gif" width="265" alt="Whisku's head follows the mouse, and its eyes go big when the mouse moves fast"/>
  <img src="assets/demo_petting.gif" width="265" alt="Whisku closes its eyes when petted, then presses a third key with a hind paw"/>
</p>

<p align="center">
  <a href="https://github.com/whisku-app/whisku/releases/latest/download/Whisku-macOS-universal.zip"><b>Download for Mac</b></a> (macOS 13 or later, Apple Silicon and Intel)
  &nbsp;·&nbsp;
  <a href="https://github.com/whisku-app/whisku/releases/latest/download/Whisku-Windows-x64.exe"><b>Download for Windows</b></a> (Windows 10 or 11, 64-bit)
</p>

## What it does

- **Types with you.** It presses keys on the same side you do, moves its mouse when you move yours, and keeps up in games.
- **Cat Link.** See a friend's cat on your screen, wherever they are, and pet each other's cats. Macs and Windows PCs can link.
- **Break reminder.** After an hour of work, or the time you set, it waves and suggests a break.
- **AI agent alerts.** A bubble over the cat when a [Claude Code](https://claude.com/claude-code) or [Codex](https://openai.com/codex/) session is done or needs your OK.
- **Little habits.** It closes its eyes when you pet it, naps when you're away, gets grumpy if you keep touching its tail, and covers its eyes while you type a password.
- **Make it yours.** Six cats to pick from, three keyboard themes, six eye colors and five sizes, in 7 languages. Or [paint your own cat](https://whisku.app/look/) on whisku.app, by hand or with your own AI, and add it to Whisku.
- **Small.** Under 3 MB, native on both systems, and it updates itself.

| Classic black (Whisku) | Siamese | American Shorthair | Huahua |
| :---: | :---: | :---: | :---: |
| <img src="assets/coat-classicBlack.webp" width="200" alt="Classic black cat"/> | <img src="assets/coat-siamese.webp" width="200" alt="Siamese cat"/> | <img src="assets/coat-shorthair.webp" width="200" alt="American Shorthair cat"/> | <img src="assets/coat-huahua.webp" width="200" alt="Huahua, a white cat with orange and brown patches"/> |

## Install

**Mac**

1. Unzip the download and move **Whisku** into **Applications**. It lives in the menu bar.
2. The first time, macOS can't check the app (it isn't notarized by Apple yet). Go to **System Settings → Privacy & Security** and click **Open Anyway**.
3. Click **Allow keyboard access** under the cat, turn on **Whisku** under **Input Monitoring**, then choose **Restart Whisku** from the cat's menu.

**Windows**

1. Run **Whisku-Windows-x64.exe**. It's one file, with nothing to install.
2. If Windows says **Windows protected your PC**, click **More info → Run anyway** (the exe isn't code-signed yet).
3. Whisku lives in the tray, in the **^** area of the taskbar.

**Coming from Whiskerkey or KuroCat?** Whiskerkey updates itself to Whisku and keeps your settings. For KuroCat, install Whisku once by hand: it brings over your settings, cats and Cat Link.

## How to use

Right-click the cat, or click its icon in the menu bar or tray, for the menu. Everything else is in **Settings**.

- **Cat Link:** in **Settings → Cat Link**, click **New pairing code** and send the code to your friend. They paste it in the same place and click **Link**. **Demo: pretend friend** shows what it looks like.
- **Break reminder:** set the time in **Settings → Alerts → Remind me after working**. Click **OK** and step away for 2 minutes, or **Later** to be reminded in 30 minutes. Time away from the computer counts as a break too.
- **AI agent alerts:** if Claude Code or Codex is installed, Whisku adds its hooks the first time it starts (and keeps a backup of the old file). Otherwise use **Settings → Alerts → Set up hooks**, then reopen the agent.
  - Codex runs a new hook only after you trust it once: **Settings → Hooks** in the ChatGPT app, or `/hooks` in the Codex CLI.
  - A Claude Code bubble shows the session's name (set one with `/rename`), or else its folder.
- **Full screen:** the cat steps aside for full-screen videos and games. To keep it on top, turn on **Settings → General → Show over full-screen games and apps**.
- **See every habit:** pick one in **Settings → Fun** and the cat shows it to you.

## Privacy

The full policy is at [whisku.app/privacy](https://whisku.app/privacy/), and all the code is in this repository.

- **It never records which keys you type.** Keys, mouse and scrolling only move the cat. While you type a password, it shows no keys at all.
- **No tracking.** No analytics, no accounts, no ads.
- **When and what goes online:**
  - **Update checks:** it asks GitHub for the latest release, and downloads it only if you agree.
  - **Cat Link, only after you turn it on:** it goes through EMQX's free public relay server (broker.emqx.io) and sends:
    - which paw is typing (never the key). Nothing is sent while you type a password.
    - mouse actions (position, speed, clicks and scrolling), and petting and tail touches on your friend's cat
    - your cat's nickname and colors, and whether headphones are on and sound is playing

    All of it is encrypted, so the relay sees only random data, your IP address and when you send. [How it works](docs/cat-link-protocol.md)
- **Permissions:** Input Monitoring on Mac. On Windows, the standard way to read keyboard and mouse input, with no administrator rights (except for games that run as administrator). To know when you're typing a password, Windows checks whether the text box is a password field, but never reads what's in it.

**To remove everything,** turn off **Start at login** (Mac) or **Start with Windows** in **Settings → General**, quit Whisku, then:

- **Mac:** delete the app and run `defaults delete app.whisku` in Terminal.
- **Windows:** delete the exe and run `reg delete HKCU\Software\Whisku /f` in Command Prompt.
- **Claude Code:** in `~/.claude/settings.json` (Windows: `%USERPROFILE%\.claude\settings.json`), delete the `"hooks"` entries that contain `--claude-hook`.
- **Codex:** in `~/.codex/hooks.json` (Windows: `%USERPROFILE%\.codex\hooks.json`), delete the entries that contain `--agent-hook codex`, or the whole file if Whisku created it.

## Troubleshooting

- **Mac: the cat doesn't react to the keyboard.** Turn on **Whisku** in **System Settings → Privacy & Security → Input Monitoring**, then choose **Restart Whisku** from the cat's menu.
- **Mac: the cat suddenly stops typing.** A password box somewhere (often in a browser) has turned on Secure Input, which hides your typing from every app. After 15 seconds the cat's menu names the app. Click outside the password box, close that page, or reopen that app.
- **Windows: the cat ignores the keyboard in a game.** The game runs as administrator. Right-click the cat and choose **Restart as administrator** (or **Always run as administrator**).
- **Windows: the cat disappears in a game.** Switch the game from exclusive fullscreen to borderless or windowed.
- **Clicks go through the cat and you can't open its menu.** That's **Full click-through**. Hold **Alt** (Windows) or **⌥ Option** (Mac) while right-clicking the cat, or use the tray or menu bar icon. On Windows, **Ctrl + Alt + Shift + P** also works.

Something else? In **Settings → About**, click **Report on GitHub** or **Email us**. Both fill in your Whisku version and system. You can also [open an issue](https://github.com/whisku-app/whisku/issues/new?template=bug.yml) or email [support@whisku.app](mailto:support@whisku.app) yourself.

## Build from source

- **Mac:** `./build.sh`, then `open Whisku.app`. To keep the Input Monitoring permission across rebuilds, run `bash scripts/create-macos-signing-cert.sh` once first. It makes a free self-signed certificate, with a private backup in `~/Whisku-signing`. Never upload that backup.
- **Windows:** `cd windows`, then `build.bat` (MSVC or MinGW), or `cmake -B build && cmake --build build --config Release`.
- **More:** [how releases are made](docs/releasing.md), [Cat Link's wire format](docs/cat-link-protocol.md), and the [release notes](https://github.com/whisku-app/whisku/releases).

## Support Whisku

Whisku is free. If the cat keeps you company, you can [buy it a treat](https://whisku.app/donate/) by card, PayPal, WeChat Pay or Alipay. Starring this repository or telling a friend helps too.

## Credits and license

Whisku started from [KuroCat](https://github.com/chanke17/KuroCat) v1.3.3 by chanke17, with the Shorthair and Orange & white coats by andyforfun168. It was called KuroCat until v1.3.3-mmccqq.8, and Whiskerkey until v1.0.2. Upstream KuroCat also has a Linux version, which Whisku doesn't include.

This project is licensed under the [GNU General Public License v3.0](LICENSE). Everything added or changed after KuroCat v1.3.3, in every version from v1.3.3-mmccqq.1 on, is Copyright (C) 2026 mmccqq. The code it started from is MIT-licensed and keeps its [MIT notice](LICENSE-MIT), which covers only that code.
