<p align="center">
  <img src="assets/whisku-icon.png" width="128" alt="Whisku icon: a little black cat on a sky-blue tile"/>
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

- **Types with you.** Whisku sits at a little keyboard and presses keys on the same side you do, moves the mouse when you do, and strokes the scroll wheel while you scroll. It keeps up in games too, including held keys like WASD.
- **Cat Link.** See a faraway friend's cat on your screen, typing along with them, and pet each other's cats. Macs and Windows PCs can link. It's encrypted, and it never sends which keys you press.
- **Break reminder.** After an hour of work (or 30 minutes to 3 hours, your choice), Whisku waves and suggests a break.
- **AI agent alerts.** A bubble over the cat when a [Claude Code](https://claude.com/claude-code) or [Codex](https://openai.com/codex/) session finishes or needs your OK.
- **Little details.** Petting makes Whisku close its eyes, fast mouse movements turn on big "hunting" eyes, it puts on AirPods when you switch to headphones, and it naps when you're away (sometimes a mosquito wakes it). Keep touching its tail and it gets grumpy. While you're away it sometimes plays with a ball of yarn, and after a long nap it wakes up with a stretch and a yawn. When you type a password, it covers its eyes with its paws.
- **Make it yours.** Four coats, three keyboard themes, six eye colors and five sizes. In English, Simplified and Traditional Chinese, Japanese, Korean, French and Spanish.
- **Small and native.** About 1 MB, no Electron: Swift on Mac, C++ on Windows. It updates itself from this repository's releases.

| Classic black (Whisku) | Siamese | American Shorthair | Orange & white |
| :---: | :---: | :---: | :---: |
| <img src="assets/coat-classicBlack.webp" width="200" alt="Classic black cat"/> | <img src="assets/coat-siamese.webp" width="200" alt="Siamese cat"/> | <img src="assets/coat-shorthair.webp" width="200" alt="American Shorthair cat"/> | <img src="assets/coat-orangeWhite.webp" width="200" alt="Orange and white cat"/> |

## Install

### Mac

1. Download **Whisku-macOS-universal.zip**, unzip it, and move **Whisku** into **Applications**. It lives in the menu bar (no Dock icon).
2. The first time you open it, macOS says it can't check the app, because Whisku isn't notarized by Apple yet. Open **System Settings → Privacy & Security**, scroll down, and click **Open Anyway** next to Whisku.
3. Click the **Allow keyboard access** pill under the cat, turn on **Whisku** under **Input Monitoring**, then choose **Restart Whisku** from the cat's menu.

### Windows

1. Download **Whisku-Windows-x64.exe** and run it. It's a single file; there's nothing to install.
2. If Windows says **Windows protected your PC**, click **More info → Run anyway**. The exe isn't code-signed yet.
3. Whisku lives in the system tray (in the **^** area of the taskbar). Right-click the cat or its tray icon for the menu.

**Using Whiskerkey?** That was Whisku's name until v1.0.2. It updates itself to Whisku and keeps your settings and Cat Link. On Mac, Whisku 1.2.0 asks once more for Input Monitoring.

**Moving from KuroCat?** Install Whisku once by hand. On its first launch it brings over your settings, cats and Cat Link pairing code, and quits KuroCat. Details are in the [release notes](https://github.com/whisku-app/whisku/releases).

## How to use

Right-click the cat, or click its icon in the menu bar or the tray, for a short menu: today's keys, how long you've worked and when your next break is due, Cat Link's status, **Show my cat**, **Cat coat 🐱**, **Move to corner** (if the cat is out of sight) and **Settings (Cat Link and more)…**. Everything else is in **Settings**, in six tabs: General, Cat, Fun, Alerts, Cat Link and About. Changes apply at once.

- **Cat Link**: in **Settings → Cat Link**, click **Create a pairing code to invite a friend…** and send the code to your friend. They paste it into the pairing code box in the same place and click **Link**. **Pause sharing my cat** (also in the menu while you're linked) hides your cat from your friend without disconnecting. **Demo: pretend friend** shows what it looks like, without sending anything.
- **Break reminder**: **Settings → Alerts → Remind me after working** sets how long you work before Whisku reminds you, and **Preview the reminder** shows it right away. Click **OK** and step away for 2 minutes (you get 30 seconds to save your work first), or **Later** to be reminded again in 30 minutes. 15 minutes without the mouse or keyboard, or 2 minutes with the screen locked or the computer asleep, also counts as a break.
- **AI agent alerts** (Claude Code and Codex): if an agent is installed, Whisku adds its hooks to it the first time it starts, and keeps the old file as `<name>.before-whisku-hooks`: `~/.claude/settings.json` for Claude Code, `~/.codex/hooks.json` for Codex (Windows: under `%USERPROFILE%`). Otherwise, or to set them up again, use **Settings → Alerts → Set up hooks** next to the agent, or **Copy hook settings** to add them yourself. Reopen Claude Code afterwards. A Claude Code bubble shows the session's name (set one with `/rename`), or else the folder the session started in; Codex bubbles show the folder. **Codex runs a new hook only after you trust it once**: in the ChatGPT app, **Settings → Hooks**; in the Codex CLI, `/hooks`. A "needs you" bubble closes once you answer.
- **Full screen**: while a full-screen app is in front (a video, a game, a presentation), the cat steps aside and comes back afterwards. To keep it on top, for example in games, turn on **Settings → General → Show over full-screen games and apps**.
- **The cat's habits**: **Settings → Fun** has a **Demo** button for each one: typing along, pressing a key with a foot, closing its eyes when petted, AirPods, the mosquito, the grumpy tail, the ball of yarn, waking up and covering its eyes.
- **Updates**: Whisku checks at launch and every 6 hours, and asks before installing. **Settings → About → Check for updates** checks right away.
- **Language**: Whisku follows your system language. **Settings → General → Language** changes it.

## Privacy

Whisku sees every key you press, so here is exactly what it does with that.

- **What it reads.** Key presses, mouse movement, clicks and scrolling, only to move the cat. It never records which keys you type. While you type a password, the cat covers its eyes and shows no keys at all. On Mac it also saves two numbers: today's keystroke count, and how many times you've petted the cat. On Windows, the keystroke count is kept only while the app runs.
- **What it stores.** Your settings and your Cat Link pairing code and nickname (plus those two numbers on Mac), only on your computer: in `~/Library/Preferences/app.whisku.plist` on Mac, and under `HKEY_CURRENT_USER\Software\Whisku` in the Windows registry.
- **No tracking.** No analytics, no accounts, no ads.
- **When it goes online:**
  - **Update checks.** It asks GitHub for this repository's latest release, and downloads it only after you agree to update.
  - **Cat Link, only after you turn it on.** It connects to EMQX's free public relay server (broker.emqx.io; codes from older versions use broker-cn.emqx.io, which leads to the same servers) and sends:
    - which paw is typing (left or right, never the key)
    - mouse position and speed, clicks, scrolling and petting
    - your cat's nickname and colors, and whether headphones are on

    Everything is encrypted with your pairing code, so the relay only sees scrambled data, plus your IP address and the times you send. While a password field is active, no typing activity is sent at all. **Pause sharing my cat** sends nothing but a "paused" signal, and turning Cat Link off stops everything. The details are in [docs/cat-link-protocol.md](docs/cat-link-protocol.md).
  - **AI agent alerts and the break reminder** never leave your computer. To show a Claude Code session's name on its bubble, Whisku also reads parts of that session's file, which Claude Code keeps on your computer, and uses only the name (or the folder the session started in).
- **Permissions.** On Mac, Input Monitoring, so the cat can see the keyboard while you work in other apps. On Windows, the standard way to read raw keyboard and mouse input. It doesn't need administrator rights, except to see keys in games that themselves run as administrator. To hide your typing while you type a password (the cat covers its eyes, and Cat Link sends nothing), the Windows version checks whether the active text box is a password field, but never reads what's in it. On Mac, macOS's Secure Input tells it.
- **Removing everything.** First turn off **Start at login** (Mac) or **Start with Windows** in **Settings → General**, and quit Whisku.
  - **Mac:** delete the app, then run `defaults delete app.whisku` in Terminal.
  - **Windows:** delete the exe, then run `reg delete HKCU\Software\Whisku /f` in Command Prompt.
  - **Claude Code:** in the `"hooks"` section of `~/.claude/settings.json` (Windows: `%USERPROFILE%\.claude\settings.json`), delete the entries that contain `--claude-hook`.
  - **Codex:** in `~/.codex/hooks.json` (Windows: `%USERPROFILE%\.codex\hooks.json`), delete the entries that contain `--agent-hook codex`, or the whole file if Whisku created it.
- **Check it yourself.** All the code is in this repository.

## Troubleshooting

- **Windows: the cat follows the mouse but not the keyboard in a game.** The game (or its launcher) runs as administrator, and Windows keeps its keystrokes from normal apps. Right-click the cat → **Restart as administrator**, or tick **Always run as administrator**. Whisku shows a tray tip when it notices such a game.
- **Windows: the cat disappears in a game.** Exclusive fullscreen can't be covered by any desktop window. Switch the game to borderless or windowed fullscreen.
- **Clicks go through the cat, and I can't reach its menu.** That's **Full click-through**. On Windows, press **Ctrl + Alt + Shift + P**, hold **Alt** while right-clicking the cat, use the tray icon, or open `Whisku.exe` again. On Mac, hold **⌥ Option** while right-clicking the cat, or use the menu bar icon.
- **Mac: the cat suddenly stops typing along.** Another app has macOS's Secure Input on (usually a password box left focused, for example in a browser), which hides your typing from every other app. After 15 seconds the cat's menu says which app. Click outside the password box, close that page, or quit and reopen that app.
- **Mac: the cat doesn't react to the keyboard.** Check that **Whisku** is on under **System Settings → Privacy & Security → Input Monitoring**, then choose **Restart Whisku** from the cat's menu.

## Build from source

- **Mac:** `./build.sh`, then `open Whisku.app`. To keep the Input Monitoring permission across rebuilds, first run `bash scripts/create-macos-signing-cert.sh` once. It creates a free self-signed signing certificate in your login keychain, with a private backup in `~/Whisku-signing`. Never upload that backup.
- **Windows:** `cd windows`, then `build.bat` (MSVC or MinGW), or `cmake -B build && cmake --build build --config Release`.
- **More:**
  - how releases are made: [docs/releasing.md](docs/releasing.md)
  - Cat Link's wire format: [docs/cat-link-protocol.md](docs/cat-link-protocol.md)
  - the icons: `scripts/make-icons.sh` draws them from the app's own cat
  - what changed in each version: the [release notes](https://github.com/whisku-app/whisku/releases)

## Support Whisku

Whisku is free, with no ads and no account. If the cat keeps you company and you'd like to say thanks, you can [buy it a treat](https://whisku.app/donate/) by card, PayPal, WeChat Pay or Alipay (the **Donate** button in **Settings → About** opens the same page). Starring this repository or telling a friend helps too.

## Credits and license

Whisku started from [KuroCat](https://github.com/chanke17/KuroCat) v1.3.3 by chanke17, with the Shorthair and Orange & white coats by andyforfun168. It was called KuroCat until v1.3.3-mmccqq.8, and Whiskerkey until v1.0.2. Upstream KuroCat also has a Linux version, which Whisku doesn't include.

This project is licensed under the [GNU General Public License v3.0](LICENSE). Everything added or changed after KuroCat v1.3.3, in every version from v1.3.3-mmccqq.1 on, is Copyright (C) 2026 mmccqq. The code it started from is MIT-licensed and keeps its [MIT notice](LICENSE-MIT), which covers only that code.
