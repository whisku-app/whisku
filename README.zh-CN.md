<p align="center">
  <img src="assets/whisku-icon.png" width="128" alt="Whisku 图标：天蓝色背景里的小黑猫"/>
</p>

<h1 align="center">Whisku</h1>

<p align="center">
  一只陪你打字、滚动、打盹的桌面小黑猫，支持 Mac 和 Windows。<br/>
  小猫和程序同名，都叫 <b>Whisku</b>（读作 WHIS-koo）。
</p>

<p align="center">
  <a href="README.md">English</a> | <b>简体中文</b>
</p>

<p align="center">
  <img src="assets/demo_typing.gif" width="265" alt="Whisku 跟着你在小键盘上打字，然后去够鼠标"/>
  <img src="assets/demo_hunting.gif" width="265" alt="Whisku 的头跟着鼠标转，鼠标晃得快时眼睛变大"/>
  <img src="assets/demo_petting.gif" width="265" alt="摸摸 Whisku，它会眯起眼睛；同时按三个键时，第三个键用后脚踩"/>
</p>

<p align="center">
  <a href="https://github.com/whisku-app/whisku/releases/latest/download/Whisku-macOS-universal.zip"><b>下载 Mac 版</b></a>（macOS 13 及以上，Apple 芯片和 Intel 都支持）
  &nbsp;·&nbsp;
  <a href="https://github.com/whisku-app/whisku/releases/latest/download/Whisku-Windows-x64.exe"><b>下载 Windows 版</b></a>（Windows 10 或 11，64 位）
</p>

## 它能做什么

- **陪你打字**：Whisku 坐在小键盘前，你按哪一侧的键，它就按同一侧；你动鼠标它也动，你滚动时它的爪子拨滚轮。玩游戏也跟得上，长按 WASD 这样的按键也没问题。
- **猫咪连线**：在你的屏幕上看到异地朋友的猫，跟着朋友一起打字，还能隔空互相摸猫。Mac 和 Windows 可以互连。内容加密，从不发送按了哪个键。
- **休息提醒**：连续工作 1 小时（可选 30 分钟到 3 小时）后，Whisku 招手提醒你休息一下。
- **AI 助手提醒**：[Claude Code](https://claude.com/claude-code) 或 [Codex](https://openai.com/codex/) 的会话完成或等你确认时，小猫头上弹出气泡。
- **小细节**：摸它会闭眼；快速晃鼠标会出现捕猎大圆眼；切到耳机时会戴上 AirPods；你离开时它会打盹（有时会有蚊子来吵醒它）；一直摸它的尾巴会生气；你不在时偶尔玩毛线球，睡久了会伸着懒腰、打着哈欠醒来；你输入密码时，它会用爪子捂住眼睛。
- **按你的喜好**：4 款猫咪皮肤、3 种键盘配色、6 种瞳色、5 档大小，界面支持简体中文、繁體中文、English、日本語、한국어、Français 和 Español。
- **小巧原生**：大约 1 MB，不用 Electron：Mac 版用 Swift，Windows 版用 C++。从本仓库的发布页自动更新。

| 经典小黑猫（Whisku） | 暹罗猫 | 美短 | 橘白猫 |
| :---: | :---: | :---: | :---: |
| <img src="assets/coat-classicBlack.webp" width="200" alt="经典小黑猫"/> | <img src="assets/coat-siamese.webp" width="200" alt="暹罗猫"/> | <img src="assets/coat-shorthair.webp" width="200" alt="美国短毛猫"/> | <img src="assets/coat-orangeWhite.webp" width="200" alt="橘白猫"/> |

## 安装

### Mac

1. 下载 **Whisku-macOS-universal.zip**，解压后把 **Whisku** 拖进「应用程序」。它常驻在顶部菜单栏，不占 Dock。
2. 第一次打开时，macOS 会提示无法验证这个程序，因为 Whisku 还没有经过 Apple 公证。打开 **系统设置 → 隐私与安全性**，往下滚动，在 Whisku 旁边点 **仍要打开**。
3. 点小猫下方的「点击开启全局/游戏键盘监听 🔑」，在 **输入监控** 里打开 **Whisku**，然后在小猫的菜单里选「重启 Whisku」。

### Windows

1. 下载 **Whisku-Windows-x64.exe** 直接运行。只有一个文件，不用安装。
2. 如果 Windows 提示「Windows 已保护你的电脑」，点 **更多信息 → 仍要运行**。这个 exe 暂时还没有代码签名。
3. Whisku 常驻在系统托盘（任务栏右下角的 **^** 里）。右键小猫或托盘图标打开菜单。

**在用 Whiskerkey？** 那是 Whisku 在 v1.0.2 之前的名字。它会自动更新成 Whisku，设置和猫咪连线都保留。Mac 上更新到 Whisku 1.2.0 时，需要再允许一次「输入监控」。

**从 KuroCat 换过来？** 手动安装一次 Whisku。第一次打开时，它会带上你的设置、小猫和猫咪连线配对码，并关掉 KuroCat。详见[发布说明](https://github.com/whisku-app/whisku/releases)。

## 怎么用

右键小猫，或者点菜单栏/托盘里的小猫图标，打开一个简短的菜单：今日击键、已经工作多久和下次休息的时间、猫咪连线的状态、「显示我的猫」、「猫咪皮肤 🐱」、「移回右下角」（小猫找不到时用）和「设置（猫咪连线等）…」。其他的都在「设置」里，分为六个标签：通用、猫咪、趣味、提醒、猫咪连线、关于。改动立即生效。

- **猫咪连线**：在「设置 → 猫咪连线」里点「创建配对码，邀请朋友…」，把配对码发给朋友。朋友在同一个地方把配对码粘贴进输入框，点「连线」。「暂停分享我的猫」（连线时菜单里也有）可以不断开连线，只让朋友看不到你的猫。「演示：模拟一位朋友」可以先看看效果，不会发送任何内容。
- **休息提醒**：「设置 → 提醒 → 工作多久后提醒」选择工作多久后提醒，「预览提醒」可以立刻看效果。点「好的」后离开 2 分钟就算休息（先给你 30 秒保存工作），点「等会儿」30 分钟后再提醒。15 分钟没碰鼠标和键盘，或者锁屏、电脑睡眠 2 分钟，也算休息。
- **AI 助手提醒**（Claude Code 和 Codex）：装了的话，Whisku 第一次启动时会自己把钩子加进去，原文件保留为 `<文件名>.before-whisku-hooks`：Claude Code 是 `~/.claude/settings.json`，Codex 是 `~/.codex/hooks.json`（Windows：在 `%USERPROFILE%` 下）。否则，或者想重新设置，在「设置 → 提醒」里点对应助手的「设置钩子」，或者用「复制钩子设置」自己添加。之后重新打开 Claude Code。Claude Code 的气泡显示会话的名字（用 `/rename` 设置），没有名字时显示会话开始时所在的文件夹；Codex 的气泡显示文件夹。**Codex 要你先信任一次新钩子才会运行**：ChatGPT 应用里是「设置 → Hooks」，Codex 命令行里是 `/hooks`。你回应后，「等你确认」的气泡就会消失。
- **全屏**：全屏应用（视频、游戏、演示文稿）在最前面时，小猫会让开，退出后再回来。想让它留在上面（比如玩游戏时），打开「设置 → 通用 → 在全屏游戏和应用上方显示」。
- **小猫的小动作**：「设置 → 趣味」里每个小动作都有「演示」按钮：跟着打字、用脚按键、被摸时闭眼、戴 AirPods、蚊子来捣乱、摸尾巴会生气、玩毛线球、睡醒、捂眼睛。
- **更新**：Whisku 启动时和之后每 6 小时检查一次，安装前会先问你。「设置 → 关于 → 检查更新」可以立刻检查。
- **语言**：默认跟随系统语言，可以在「设置 → 通用 → 语言」里切换。

## 隐私

Whisku 能看到你按的每一个键，所以这里写清楚它怎么处理这些信息。

- **它读取什么**：按键、鼠标移动、点击和滚动，只用来让小猫动起来。它从不记录你按了哪些键。你输入密码时，小猫会捂住眼睛，完全不显示按键。Mac 版还会保存两个数字：今天的按键次数，以及你摸过小猫多少次；Windows 版的按键次数只在程序运行时记着，不保存。
- **它保存什么**：你的设置、猫咪连线配对码和昵称（Mac 版还有上面那两个数字），只保存在你的电脑上：Mac 上在 `~/Library/Preferences/app.whisku.plist`，Windows 上在注册表的 `HKEY_CURRENT_USER\Software\Whisku` 里。
- **没有任何追踪**：没有统计分析，没有账号，没有广告。
- **什么时候联网**：
  - **检查更新**：向 GitHub 查询本仓库的最新版本，只有你同意更新后才会下载。
  - **猫咪连线，只在你打开之后**：连接 EMQX 的免费公共中转服务器（broker.emqx.io；旧版本生成的配对码使用 broker-cn.emqx.io，现在两者通往同一批服务器），发送：
    - 哪只爪子在打字（左或右，从不发送按了哪个键）
    - 鼠标位置和速度、点击、滚动、摸猫
    - 小猫的昵称和配色，以及是否戴着耳机

    所有内容都用配对码加密，中转服务器只能看到加密后的数据，以及你的 IP 地址和发送时间。正在输入密码时，完全不发送打字动作。「暂停分享我的猫」期间只发送一个「已暂停」信号，关掉猫咪连线后什么都不发送。细节见 [docs/cat-link-protocol.md](docs/cat-link-protocol.md)。
  - **AI 助手提醒和休息提醒**从不离开你的电脑。为了在气泡上显示 Claude Code 会话的名字，Whisku 还会读取该会话文件的一部分（Claude Code 把它保存在你的电脑上），只用其中的名字（或会话开始时所在的文件夹）。
- **需要的权限**：Mac 上需要「输入监控」，这样你在其他程序里打字时小猫也能看到键盘。Windows 上用系统标准的方式读取键盘和鼠标的原始输入，不需要管理员权限；只有当游戏本身以管理员身份运行时，才需要管理员权限才能看到它的按键。为了在你输入密码时隐藏打字（小猫会捂住眼睛，猫咪连线也不发送任何打字动作），Windows 版会检查当前的输入框是不是密码框，但从不读取里面的内容；Mac 上由系统的「安全输入」告诉它。
- **彻底删除**：先在「设置 → 通用」里关掉「开机自动启动」，再退出 Whisku。
  - **Mac**：删除程序，然后在「终端」里运行 `defaults delete app.whisku`。
  - **Windows**：删除 exe，然后在「命令提示符」里运行 `reg delete HKCU\Software\Whisku /f`。
  - **Claude Code**：在 `~/.claude/settings.json`（Windows：`%USERPROFILE%\.claude\settings.json`）的 `"hooks"` 里，删掉含有 `--claude-hook` 的条目。
  - **Codex**：在 `~/.codex/hooks.json`（Windows：`%USERPROFILE%\.codex\hooks.json`）里，删掉含有 `--agent-hook codex` 的条目；如果这个文件是 Whisku 建的，直接删掉整个文件。
- **自己检查**：全部代码都在这个仓库里。

## 常见问题

- **Windows：游戏里小猫只跟鼠标、不跟键盘？** 这个游戏（或它的启动器）以管理员身份运行，Windows 不让普通程序看到它的按键。右键小猫 →「以管理员身份重新启动」，或者勾选「每次启动都以管理员身份运行」。Whisku 发现这种游戏时，也会在托盘弹出提示。
- **Windows：进游戏后小猫消失？** 「独占全屏」时任何桌面窗口都盖不上去。请在游戏设置里改成「无边框窗口」或「窗口化全屏」。
- **点击会穿过小猫，打不开它的菜单？** 这是开启了「完全鼠标穿透」。Windows 上按 **Ctrl + Alt + Shift + P**，或按住 **Alt** 再右键小猫，或用托盘图标，或再打开一次 `Whisku.exe`。Mac 上按住 **⌥ Option** 再右键小猫，或用菜单栏图标。
- **Mac：小猫突然不跟着打字了？** 另一个应用打开了系统的「安全输入」（通常是某个密码框一直被选中，比如在浏览器里），它会对其他所有应用隐藏你的输入。15 秒后，小猫的菜单里会显示是哪个应用。点一下密码框外面、关掉那个页面，或者退出那个应用再重新打开。
- **Mac：小猫对键盘没反应？** 检查 **系统设置 → 隐私与安全性 → 输入监控** 里的 **Whisku** 是否已打开，然后在小猫的菜单里选「重启 Whisku」。

## 从源码构建

- **Mac**：运行 `./build.sh`，然后 `open Whisku.app`。想让「输入监控」权限在重新构建后保留，请先运行一次 `bash scripts/create-macos-signing-cert.sh`。它会在「登录」钥匙串里创建一张免费的自签名签名证书，备份在 `~/Whisku-signing`。不要上传这份备份。
- **Windows**：`cd windows`，然后运行 `build.bat`（MSVC 或 MinGW），或者 `cmake -B build && cmake --build build --config Release`。
- **更多**：
  - 发布流程：[docs/releasing.md](docs/releasing.md)
  - 猫咪连线的协议：[docs/cat-link-protocol.md](docs/cat-link-protocol.md)
  - 图标：`scripts/make-icons.sh` 根据程序里画的小猫生成
  - 每个版本的改动：[发布说明](https://github.com/whisku-app/whisku/releases)

## 支持 Whisku

Whisku 免费，没有广告，也不用注册账号。如果这只猫陪你工作让你开心，想说声谢谢，可以[请它吃个小鱼干](https://whisku.app/zh/donate/)，支持微信、支付宝和 Ko-fi（「设置 → 关于」里的「赞助」按钮也会打开这个页面）。给这个仓库点个 Star，或者推荐给朋友，也很有帮助。

## 致谢与许可证

Whisku 基于 chanke17 的 [KuroCat](https://github.com/chanke17/KuroCat) v1.3.3，其中美短和橘白猫两款皮肤由 andyforfun168 制作。v1.3.3-mmccqq.8 之前它叫 KuroCat，v1.0.2 之前叫 Whiskerkey。上游 KuroCat 还有 Linux 版，但 Whisku 不包含它。

本项目采用 [GNU 通用公共许可证 v3.0（GPL-3.0）](LICENSE)。KuroCat v1.3.3 之后新增或修改的全部内容（从 v1.3.3-mmccqq.1 起的每个版本），版权归 mmccqq 所有（Copyright (C) 2026 mmccqq）。项目最初基于的代码采用 MIT 许可证，保留其 [MIT 声明](LICENSE-MIT)，MIT 许可证只适用于这部分代码。
