# Changelog

English | [中文](CHANGELOG.md)

What changed in each version of Whisku, newest first. Whisku was called Whiskerkey until v1.0.2. It started from [KuroCat](https://github.com/chanke17/KuroCat) v1.3.3 by chanke17 and was called KuroCat until v1.3.3-mmccqq.8: those versions are listed below Whiskerkey 1.0, with version numbers like `v1.3.3-mmccqq.5` (the upstream version, then this project's release number).

## v1.4.4 — 2026-11-28

macOS and Windows.

- **Covers its eyes for passwords**: while you type in a password field, the cat covers its eyes with its paws and shows nothing of what you press (no paw on the key, no glowing key, no key bubble), so a screen share or recording can't give your password away. When you leave the field, it types along again. **Settings → Fun** has a **Demo** button.
- **(Mac) What's hiding your typing**: when an app keeps macOS's Secure Input on (usually a password box left focused), the cat can't see your typing. After 15 seconds, the cat's menu says which app, and clicking it explains how to fix it.
- **A fresh look**: the American Shorthair's face is gray now, so it no longer looks like it's wearing a white mask. The tabby coats' front legs show their fur color, and stretched arms grow out of the body smoothly. The mini mouse sits closer to the cat, so the arm on it is shorter. Orange & white now comes with classic neon chartreuse eyes.
- **Timing**: the ball of yarn comes on 30% of pauses (was 40%), the cat dozes off 60 seconds after your last input (was 45), and it stays grumpy for 8 seconds (was 10).
- **Fix (Mac)**: clicking the AirPods demo again while it runs no longer leaves the cat wearing AirPods for good.

## v1.4.3 — 2026-11-28

macOS and Windows.

- **Settings → About** has a new **Buy the cat a treat** row. Its **Donate** button opens [whisku.app/donate](https://whisku.app/donate/), where you can support Whisku by card, PayPal, WeChat Pay or Alipay. Whisku works the same either way.

## v1.4.2 — 2026-11-28

macOS and Windows.

- **Grumpy tail**: keep the pointer moving over the cat's tail and it gets annoyed. First the tail flicks faster. After 1.5 seconds its ears go flat, its eyes narrow and a 💢 appears. After 2 seconds the tail lashes even harder. At 3 seconds it tucks its tail out of sight for 10 seconds. While it's grumpy, petting doesn't make it close its eyes, but it calms the cat down faster.
- **A ball of yarn**: now and then, when you step away, a ball of yarn rolls in. The cat bats it, hooks it back, and finally knocks it off the screen (about 8 seconds), then dozes off 45 seconds later. Touch the keyboard or mouse and the ball rolls away. It never starts while a bubble or the break reminder is showing.
- **Waking up**: after napping for 30–40 minutes, the cat wakes up by itself. It stretches, gives a big yawn, looks around for a minute (sometimes the ball of yarn comes back), then dozes off again.
- **Settings → Fun** has a **Demo** button for each of the three.

## v1.4.1 — 2026-11-28

macOS and Windows.

- **Codex alerts**: besides Claude Code, the cat now shows a bubble when a Codex session (in the ChatGPT app or the Codex CLI) finishes or needs your OK, such as "Codex · project needs you". A "needs you" bubble closes once you approve, decline or stop.
- **Set up for you**: if Codex is on your computer, Whisku adds its hooks to `~/.codex/hooks.json` the first time it starts (the old file is kept as `hooks.json.before-whisku-hooks`). **Codex runs a new hook only after you trust it once**: **Settings → Hooks** in the ChatGPT app, or `/hooks` in the Codex CLI.
- **Settings → Alerts**: "Claude Code alerts" is now "AI agent alerts", with **Set up hooks** and **Copy hook settings** for each agent.
- **Full screen**: the cats now step aside while a full-screen app is in front (a YouTube video, IINA, VLC, a game, a presentation) and come back afterwards. To keep them on top, for example in games, turn on **Settings → General → Show over full-screen games and apps** (new on Windows; off by default on both). On Mac, turning that switch off didn't keep the cat out of full-screen apps before.
- **Mac**: you can drag the cat all the way up until its ears touch the menu bar. It used to stop well below it, because the empty room above its head (for bubbles) couldn't go under the menu bar.

## v1.4.0 — 2026-11-28

macOS and Windows.

- **Settings window**: every setting now lives in **Settings**, in six tabs (General, Cat, Fun, Alerts, Cat Link and About), and changes apply at once. Open it with **Settings (Cat Link and more)…** in the menu.
- **A short menu**: today's keys, how long you've worked and when your next break is due, Cat Link's status, **Show my cat** (**Cats to show** while linked), **Cat coat 🐱**, **Pause sharing my cat** (while linked), **Move to corner** and **Settings**. Full click-through, the coat, eye, keyboard and size lists, the demos, the language and update checks are in Settings.
- **Demos for the cat's habits**: in **Settings → Fun**, each habit has a **Demo** button (new: pressing a key with a foot, closing its eyes when petted, AirPods). The habits are always on now.
- **Cat Link**: new pairing codes use EMQX global (US) unless you choose China (Shanghai) in **Settings → Cat Link**. Existing codes keep their server. On Windows, paste a friend's code into the box in **Settings → Cat Link**; there's no clipboard step any more.
- The menu no longer shows KPM or the petting count.
- **Windows**: buttons, check boxes and tabs use the modern Windows 10/11 look.

## v1.3.0 — 2026-11-28

macOS and Windows.

- **"Needs you" bubbles close once you answer**: after you approve, the bubble closes as soon as that step has run. Typing a new prompt in that session, or ending it, closes its bubbles too ("done" included). Before, a "needs you" bubble stayed up for 10 minutes. (If you deny a request, Claude Code doesn't tell the cat, so the bubble stays until your next prompt, at most 10 minutes.)
- **Hooks set up for you**: if Claude Code is on your computer, Whisku adds its hooks to `~/.claude/settings.json` the first time it starts (the old file is kept as `settings.json.before-whisku-hooks`) and tells you, so there's nothing to merge by hand. If you set them up before, the new ones are added. It happens only once: hooks you remove yourself aren't added back. To set them up again later, use **Claude Code alerts 🤖 → Set up Claude Code hooks**.

## v1.2.0 — 2026-11-28

macOS and Windows. Whisku now uses its own name inside too.

- **Mac**: Whisku has its own app ID (`app.whisku`) and signing certificate ("Whisku Code Signing"). Whisku 1.1.0 updates to it by itself. On the first launch your settings, cats and Cat Link pairing code come along, "start at login" moves over, and the old settings are removed. **macOS asks once for Input Monitoring again**: click the "Allow keyboard access" pill under the cat. The old "Whisku" switch in Input Monitoring can be removed with the − button.
- **Windows**: settings move to `HKEY_CURRENT_USER\Software\Whisku`; the old `Software\Whiskerkey` key is removed.
- **Cat Link is unchanged**: codes still start with `WK-`, and you stay linked with friends on Whiskerkey 1.0 or later.

## v1.1.0 — 2026-11-28

macOS and Windows. **Whiskerkey is now Whisku**, named after its cat.

- **It updates itself**: Whiskerkey 1.0.2 installs this version as Whisku.app (Mac) or Whisku.exe (Windows) and removes the old Whiskerkey app. Your settings, cats, Cat Link pairing code and the Mac's keyboard permission all stay: only the name changed. If you have Whiskerkey 1.0.1 or older, update to 1.0.2 first, or download Whisku from the [release page](https://github.com/whisku-app/whisku/releases/latest).
- **New home**: the project moved to [github.com/whisku-app/whisku](https://github.com/whisku-app/whisku). Old links, and the update checks of older versions, still work.
- **Claude Code alerts keep working**: once the old app is gone, Whisku points Claude Code's hooks at itself. The previous settings file is kept as `~/.claude/settings.json.before-whisku`.
- **Windows**: "start with Windows" moves to the new name too.
- **Cat Link is unchanged**: pairing codes still start with `WK-`, and Whisku links with Whiskerkey 1.0 or later.
- **Getting ready for 1.2.0**, which gives Whisku its own app ID and signing certificate on the Mac: this version already trusts them, so 1.2.0 can update it by itself.

## v1.0.2 — 2026-11-27

macOS and Windows.

- **Whiskerkey is becoming Whisku**: the app takes its cat's name. The project now lives at [github.com/whiskerkey/whisku](https://github.com/whiskerkey/whisku) (old links still work). This version gets ready for the new name: it checks for updates at the new address, and its updater can install the renamed app (Whisku.app on Mac, Whisku.exe on Windows) in place of Whiskerkey. Your settings, Cat Link and keyboard permission stay as they are.

## v1.0.1 — 2026-11-27

macOS and Windows.

- **New icon**: Whisku, the app's own cat, rising from the bottom of a sky-blue tile. The Windows exe now has this icon too (it showed the generic program icon before). `scripts/make-icons.sh` remakes both icons from the cat the app draws.

## v1.0.0 — 2026-11-27

macOS and Windows. **KuroCat is now Whiskerkey**, and its cat is called **Whisku** (WHIS-koo).

- **Install it by hand once**: download Whiskerkey from the [release page](https://github.com/whiskerkey/whiskerkey/releases/latest). KuroCat won't offer it as an update, because the numbers start again at 1.0. From now on Whiskerkey updates itself.
- **Everything comes along**: on its first launch Whiskerkey copies KuroCat's settings (your cats, Cat Link pairing code, nickname, positions and options), quits KuroCat if it's still running, and moves "start at login" over.
- **Cat Link has its own Whiskerkey protocol**, so both of you need Whiskerkey: it doesn't link with KuroCat. Your pairing code stays the same and connects again by itself once your friend has Whiskerkey too. Codes are now shown as `WK-…`; old `KC-…` codes still work.
- **Mac**: Whiskerkey offers to move the old KuroCat to the Trash and to point Claude Code's hooks at Whiskerkey (the old settings file is kept as `~/.claude/settings.json.before-whiskerkey`). It's a new app for macOS, so it asks once for Input Monitoring again. It's signed with its own "Whiskerkey Code Signing" certificate.
- **Windows**: the program is now `Whiskerkey.exe`; you can delete `KuroCat.exe`.

## v1.3.3-mmccqq.8 — 2026-11-27

macOS and Windows.

- **KuroCat is becoming Whiskerkey**: the project now lives at [github.com/whiskerkey/whiskerkey](https://github.com/whiskerkey/whiskerkey) (old links still work). This version gets ready for the new name: it checks for updates at the new address, and its updater can install the renamed app (Whiskerkey.app on Mac, Whiskerkey.exe on Windows) in place of KuroCat. The next version will be Whiskerkey 2.0, and it will bring your settings and Cat Link along.
- **New license**: the project is now licensed under the [GNU GPL v3.0](LICENSE). This covers every change made since KuroCat v1.3.3, in all versions from v1.3.3-mmccqq.1 on. The code it started from (KuroCat v1.3.3 by chanke17) keeps its MIT notice in [LICENSE-MIT](LICENSE-MIT). Older versions are no longer offered for download.

## v1.3.3-mmccqq.7 — 2026-11-27

macOS and Windows.

- **☕ Break reminder**: after you've worked for an hour, the cat waves for a few seconds and a bubble says "You've worked for 1 hour. Time for a break ☕". Choose how long in **Break reminder ☕** (Off, 30 min, 1 h, 2 h, 3 h), and try it with **Preview the reminder**.
  - **OK**: you have 30 seconds to save your work, then 2 minutes away counts as a break. If you keep working instead, the cat keeps reminding you.
  - **Later**, or ignoring the bubble (it closes after 30 seconds): the cat reminds you again every 30 minutes.
  - **I've rested** (from the second reminder on): for a break the cat couldn't see. The work timer starts again.
  - **What counts as a break**: 15 minutes without the mouse or keyboard (shorter pauses could just be thinking), 2 minutes after OK, or 2 minutes with the screen locked or the computer asleep. Tiny mouse movements, like bumping the desk, don't count as input. After a break, the timer starts again when you come back.
  - It stays on this computer: nothing about it goes over Cat Link.
- **Fixed (Mac): a paw stuck on the keyboard**: after the screen was locked, or while typing in a password field, macOS sometimes didn't tell KuroCat that a key was released, so a paw stayed pressed on that key until you pressed it again. Caps Lock also kept a paw down while it was on. The cat now checks the keyboard four times a second and lets go of keys that aren't held anymore, as the Windows version already did. Keys you really hold, like WASD in a game, stay down.

## v1.3.3-mmccqq.6 — 2026-11-26

macOS and Windows.

- **⏸ Pause sharing in Cat Link**: **🔗 Cat Link → ⏸ Pause sharing my cat** keeps you linked but stops sending your activity. Your cat disappears from your friend's screen at once, and you still see theirs. Their menu says you paused sharing (not that you went offline): while paused, the only thing sent is a tiny "paused" signal every 10 seconds, with no keys, mouse movement, clicks, scrolling, petting, headphones or nickname. Uncheck it and your cat comes back. The switch stays on after a restart. Both of you need this version: an older version keeps showing a paused friend's cat, standing still.
- **Friend's name tag sits lower**: the tag above your friend's cat ("…'s cat · online") now sits just above its ears instead of floating high above its head.

## v1.3.3-mmccqq.5 — 2026-11-26

macOS and Windows. From this version on, both platforms have the same version number and features. It's also the first fork version for Windows: the changes in v1.3.3-mmccqq.1 to .4 below were Mac-only, and Windows gets all of them here (see "Windows catches up" at the end of this section).

### New

- **🔗 Cat Link (see a faraway friend's cat)**: one person creates a pairing code in the **🔗 Cat Link** menu and sends it to a friend, who enters it (on Windows: copy it, then click **Paste a friend's pairing code and link**). Each friend's cat then appears next to the other's, with their skin, nickname and online status, typing, moving the mouse, scrolling and wearing headphones along with them. Pet your friend's cat and theirs closes its eyes on their screen, with floating ♥. Macs and Windows PCs can link with each other.
  - **Privacy**: only "left paw / right paw is typing" is sent, never which key (the friend's cat presses random keys on that side, and its key bubbles show those random keys). Keyboard activity pauses while a password field is focused. Everything is encrypted with the pairing code and relayed through EMQX's free public server (Shanghai or US), so the server can't read it. It's opt-in, and nothing is sent after you disconnect.
  - The **Cats to show** submenu shows or hides your cat and your friend's cat separately, or all at once.
  - **🎬 Demo: pretend friend** in the menu previews it locally without sending anything. The wire format is in [docs/cat-link-protocol.md](docs/cat-link-protocol.md).
- **🤖 Claude Code alerts**: when you code with [Claude Code](https://claude.com/claude-code), a bubble pops up over the cat when a session finishes ("✓ project done"), and the cat hops twice with happy ^^ eyes. When Claude is waiting for you to approve something, an orange bubble says "project needs you", and the cat looks at you and waves until you deal with it. Clicking a bubble closes it and brings back the window the session runs in (VS Code, a terminal, ...). Several sessions can show at once: a new bubble pops in at the bottom and older ones move up.
  - **Setup**: in the menu, choose **Claude Code alerts 🤖 → Copy Claude Code hook settings**, merge what it copies into `~/.claude/settings.json` (Windows: `%USERPROFILE%\.claude\settings.json`), then reopen Claude Code. It uses Claude Code hooks (`Stop`, `Notification`, `PermissionRequest`) that run `KuroCat --claude-hook`. The same menu can show a test bubble and turn off the sound or the whole feature.
  - **Local only**: only the project folder name, the event type and the window to bring back are passed. KuroCat never reads the conversation, and nothing goes over Cat Link.
- **🦟 A mosquito while it sleeps**: after the cat has been asleep for about 3 minutes, a cartoon mosquito buzzes in from the left and circles its head. The cat wakes up, follows it with half-open eyes and swats at it once on each side, but the mosquito dodges both times and flies off to the right, and the cat dozes off again. While it stays asleep, another one comes every 5–9 minutes; if you touch the keyboard or mouse, the mosquito leaves at once. **🎬 Demo: here comes a mosquito** in the menu shows it right away, and **Mosquito visits while asleep 🦟** turns it off.
- **🔄 Updates from this fork only**: auto-update checks only this repository's [GitHub Releases](https://github.com/whiskerkey/whiskerkey/releases) and never contacts upstream, so it can't replace this fork with the official release. It checks at launch and every 6 hours. When there's a new version, it asks you once per version (after that, the menu keeps showing **🆕 New version**); **Update now** downloads it, swaps it in and restarts. The Mac app installs only builds signed with the same certificate (which also keeps the Input Monitoring permission), and both platforms check the download's exact size. GitHub downloads can be slow or fail from mainland China; the download page is then offered instead.

- **🌐 English and Chinese**: the whole app (menus, alerts, bubbles, the Cat Link name tag) is now in both languages. It follows the system language (Chinese on a Chinese system, English otherwise); **语言 / Language** in the menu switches any time. Nicknames and project names show as typed, and a Chinese cat and an English cat can still link.

### Windows catches up (v1.3.3-mmccqq.5)

The features that were Mac-only before (v1.3.3-mmccqq.1 to .4) are now on Windows too: deliberate petting, the keyboard not counting as the cat's body, delayed hunting pupils, resting paws, the scroll-wheel paw, and AirPods for headphones (read from Windows' sound output device).

## v1.3.3-mmccqq.4 — 2026-11-25

macOS only (Windows got these in v1.3.3-mmccqq.5).

- **More realistic AirPods**: they show the outer side you see when AirPods are in someone's ears, with the stem pointing down. When petting folds the ears back, the AirPods stay in the ears instead of floating off.

## v1.3.3-mmccqq.3 — 2026-11-25

macOS only (Windows got these in v1.3.3-mmccqq.5).

- **AirPods for headphones**: when the sound output switches to headphones (Bluetooth, USB, or the headphone jack), the cat lifts both paws and puts a pair of AirPods in its ears, and ♪ notes drift out while something is playing. When the output switches back to the computer's own speakers (or a monitor's speakers), it takes the AirPods out and tucks them away. Bluetooth speakers may count as headphones too, because the system reports them the same way. KuroCat reads only the output device's type, never any audio. It can be turned off in the menu.

## v1.3.3-mmccqq.2 — 2026-11-24

macOS only (Windows got these in v1.3.3-mmccqq.5).

- **Scroll-wheel paw**: while you scroll, the paw resting on the mini mouse moves onto its wheel and strokes it back and forth in rhythm. The wheel's ridges roll, and a wheel badge pops up like the click badges.
- **No update check**: the app stopped checking upstream's update server, so it never offers to replace this fork with the official release. (v1.3.3-mmccqq.5 replaced this with updates from this fork only.)
- **Stable signing certificate** (from upstream v1.3.4): builds are signed with the self-signed certificate that `scripts/create-macos-signing-cert.sh` creates, so the Input Monitoring permission survives rebuilds.

## v1.3.3-mmccqq.1 — 2026-11-23

macOS only (Windows got these in v1.3.3-mmccqq.5). The first fork version, based on upstream v1.3.3.

- **Petting must be deliberate**: the eyes-closed reaction starts only after about **1 second** of stroking the head or back, so a cursor passing over the cat no longer triggers it. Slow strokes count, and short pauses (up to 0.6 s, e.g. lifting a finger off the trackpad) don't reset the progress.
- **The keyboard isn't part of the cat**: moving the cursor over the mini keyboard no longer counts as petting. You can still drag the cat by its keyboard.
- **Hunting eyes need sustained motion**: the big round pupils appear only after about **0.8 seconds** of continuous fast mouse movement. Ordinary cursor moves across the screen no longer trigger them; waving the mouse back and forth quickly still does.
- **Resting paws**: when idle, both front paws rest on the edge of the keyboard, with toe lines, in the coat's colors.

The timings can be tuned in `Sources/CatPhysics.swift` (Windows: `windows/src/CatPhysics.hpp`): `petEngageDuration`, `petStrokeGap`, `huntArmDuration`, `huntGap` (later versions add `scrollHoldDuration`, `earbudPutOnDuration`, `earbudTakeOffDuration`, `mosquitoFirstDelay`, `mosquitoRepeatDelay`).
