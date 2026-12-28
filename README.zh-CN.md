<p align="center">
  <img src="assets/whisku-icon.png" width="128" alt="Whisku 图标：天蓝色背景里的花花，白底带橘色和棕色花斑的小猫"/>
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

- **陪你打字**：你按哪一侧的键，它就按同一侧；你动鼠标它也动；玩游戏也跟得上。
- **猫咪连线**：在你的屏幕上看到朋友的猫，不管朋友在哪儿，还能互相摸猫。Mac 和 Windows 可以互连。
- **休息提醒**：工作满一小时（或你设定的时间）后，它会招手提醒你休息。
- **AI 助手提醒**：[Claude Code](https://claude.com/claude-code) 或 [Codex](https://openai.com/codex/) 的会话完成或等你确认时，小猫头上弹出气泡。
- **小习惯**：摸它会闭眼，你离开时它会打盹，一直摸它的尾巴会生气，你输入密码时它会捂住眼睛。
- **按你的喜好**：6 款猫咪皮肤、3 种键盘配色、6 种瞳色、5 档大小，支持 7 种语言。还可以在 whisku.app 上[画一只自己的猫](https://whisku.app/zh/look/)，自己动手或让你的 AI 来画，再导入 Whisku。
- **小巧**：不到 3 MB，在两个系统上都是原生程序，会自动更新。

| 经典小黑猫（Whisku） | 暹罗猫 | 美短 | 花花 |
| :---: | :---: | :---: | :---: |
| <img src="assets/coat-classicBlack.webp" width="200" alt="经典小黑猫"/> | <img src="assets/coat-siamese.webp" width="200" alt="暹罗猫"/> | <img src="assets/coat-shorthair.webp" width="200" alt="美国短毛猫"/> | <img src="assets/coat-huahua.webp" width="200" alt="花花：白底带橘色和棕色花斑的小猫"/> |

## 安装

**Mac**

1. 解压下载的文件，把 **Whisku** 拖进「应用程序」。它常驻在顶部菜单栏。
2. 第一次打开时，macOS 无法验证这个程序（它还没有经过 Apple 公证）。打开 **系统设置 → 隐私与安全性**，点 **仍要打开**。
3. 点小猫下方的「点击开启全局/游戏键盘监听 🔑」，在 **输入监控** 里打开 **Whisku**，然后在小猫的菜单里选「重启 Whisku」。

**Windows**

1. 运行 **Whisku-Windows-x64.exe**。只有一个文件，不用安装。
2. 如果 Windows 提示「Windows 已保护你的电脑」，点 **更多信息 → 仍要运行**（这个 exe 暂时还没有代码签名）。
3. Whisku 常驻在系统托盘，在任务栏的 **^** 里。

**从 Whiskerkey 或 KuroCat 换过来？** Whiskerkey 会自动更新成 Whisku，设置都保留。如果用的是 KuroCat，手动安装一次 Whisku，它会带上你的设置、小猫和猫咪连线。

## 怎么用

右键小猫，或者点菜单栏/托盘里的小猫图标，打开菜单。其他的都在「设置」里。

- **猫咪连线**：在「设置 → 猫咪连线」里点「新配对码」，把配对码发给朋友。朋友在同一个地方粘贴配对码，点「连线」。「演示：模拟一位朋友」可以先看看效果。
- **休息提醒**：在「设置 → 提醒 → 工作多久后提醒」里设定时间。点「好的」后离开 2 分钟，或者点「等会儿」，30 分钟后再提醒。离开电脑的时间也算休息。
- **AI 助手提醒**：装了 Claude Code 或 Codex 的话，Whisku 第一次启动时会自己加上钩子（并备份原文件）。否则在「设置 → 提醒」里点「设置钩子」，然后重新打开这个助手。
  - Codex 要你先信任一次新钩子才会运行：ChatGPT 应用里是「设置 → Hooks」，Codex 命令行里是 `/hooks`。
  - Claude Code 的气泡显示会话的名字（用 `/rename` 设置），没有名字时显示文件夹。
- **全屏**：全屏的视频和游戏在最前面时，小猫会让开。想让它留在上面，打开「设置 → 通用 → 在全屏游戏和应用上方显示」。
- **看看所有小动作**：在「设置 → 趣味」里选一个，小猫就会演示给你看。

## 隐私

完整的隐私政策在 [whisku.app/zh/privacy](https://whisku.app/zh/privacy/)，全部代码都在这个仓库里。

- **从不记录你按了哪些键**：按键、鼠标和滚动只用来让小猫动起来。你输入密码时，它完全不显示按键。
- **没有任何追踪**：没有统计分析，没有账号，没有广告。
- **什么时候联网、发送什么**：
  - **检查更新**：向 GitHub 查询最新版本，只有你同意后才会下载。
  - **猫咪连线，只在你打开之后**：通过 EMQX 的免费公共中转服务器（broker.emqx.io），发送：
    - 哪只爪子在打字（从不发送按了哪个键）。你输入密码时，这一项什么都不发送。
    - 鼠标动作（位置、速度、点击和滚动），以及你摸朋友的猫、摸它的尾巴
    - 小猫的昵称和配色，以及是否戴着耳机、是否在播放声音

    所有内容都经过加密，中转服务器只能看到随机的数据、你的 IP 地址和发送时间。[工作原理](docs/cat-link-protocol.md)
- **需要的权限**：Mac 上需要「输入监控」。Windows 上用系统标准的方式读取键盘和鼠标输入，不需要管理员权限（以管理员身份运行的游戏除外）。为了知道你在输入密码，Windows 版会检查当前的输入框是不是密码框，但从不读取里面的内容。

**彻底删除**：先在「设置 → 通用」里关掉「开机自动启动」，退出 Whisku，然后：

- **Mac**：删除程序，然后在「终端」里运行 `defaults delete app.whisku`。
- **Windows**：删除 exe，然后在「命令提示符」里运行 `reg delete HKCU\Software\Whisku /f`。
- **Claude Code**：在 `~/.claude/settings.json`（Windows：`%USERPROFILE%\.claude\settings.json`）里，删掉 `"hooks"` 中含有 `--claude-hook` 的条目。
- **Codex**：在 `~/.codex/hooks.json`（Windows：`%USERPROFILE%\.codex\hooks.json`）里，删掉含有 `--agent-hook codex` 的条目；如果这个文件是 Whisku 建的，直接删掉整个文件。

## 常见问题

- **Mac：小猫对键盘没反应？** 在 **系统设置 → 隐私与安全性 → 输入监控** 里打开 **Whisku**，然后在小猫的菜单里选「重启 Whisku」。
- **Mac：小猫突然不跟着打字了？** 某个密码框（常在浏览器里）打开了系统的「安全输入」，它会对所有应用隐藏你的输入。15 秒后，小猫的菜单里会显示是哪个应用。点一下密码框外面、关掉那个页面，或者重新打开那个应用。
- **Windows：游戏里小猫不跟键盘？** 这个游戏以管理员身份运行。右键小猫，选「以管理员身份重新启动」（或「每次启动都以管理员身份运行」）。
- **Windows：进游戏后小猫消失？** 把游戏从「独占全屏」改成「无边框窗口」或「窗口化全屏」。
- **点击会穿过小猫，打不开它的菜单？** 这是开启了「完全鼠标穿透」。按住 **Alt**（Windows）或 **⌥ Option**（Mac）再右键小猫，或者用托盘/菜单栏图标。Windows 上也可以按 **Ctrl + Alt + Shift + P**。

还有别的问题？在「设置 → 关于」里点「在 GitHub 上报告」或「发邮件」，两者都会自动填好你的 Whisku 版本和系统。也可以直接[提个 Issue](https://github.com/whisku-app/whisku/issues/new?template=bug.yml)，或者发邮件到 [support@whisku.app](mailto:support@whisku.app)。

## 从源码构建

- **Mac**：运行 `./build.sh`，然后 `open Whisku.app`。想让「输入监控」权限在重新构建后保留，先运行一次 `bash scripts/create-macos-signing-cert.sh`。它会创建一张免费的自签名证书，备份在 `~/Whisku-signing`。不要上传这份备份。
- **Windows**：`cd windows`，然后运行 `build.bat`（MSVC 或 MinGW），或者 `cmake -B build && cmake --build build --config Release`。
- **更多**：[发布流程](docs/releasing.md)、[猫咪连线的协议](docs/cat-link-protocol.md)和[发布说明](https://github.com/whisku-app/whisku/releases)。

## 支持 Whisku

Whisku 是免费的。如果这只猫陪你工作让你开心，可以[请它吃个小鱼干](https://whisku.app/zh/donate/)，支持微信、支付宝和 Ko-fi。给这个仓库点个 Star，或者推荐给朋友，也很有帮助。

## 致谢与许可证

Whisku 基于 chanke17 的 [KuroCat](https://github.com/chanke17/KuroCat) v1.3.3，其中美短和橘白猫两款皮肤由 andyforfun168 制作。v1.3.3-mmccqq.8 之前它叫 KuroCat，v1.0.2 之前叫 Whiskerkey。上游 KuroCat 还有 Linux 版，但 Whisku 不包含它。

本项目采用 [GNU 通用公共许可证 v3.0（GPL-3.0）](LICENSE)。KuroCat v1.3.3 之后新增或修改的全部内容（从 v1.3.3-mmccqq.1 起的每个版本），版权归 mmccqq 所有（Copyright (C) 2026 mmccqq）。项目最初基于的代码采用 MIT 许可证，保留其 [MIT 声明](LICENSE-MIT)，MIT 许可证只适用于这部分代码。
