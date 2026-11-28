# 更新记录

[English](CHANGELOG.en.md) | 中文

Whisku 每个版本的改动，最新的在最上面。Whisku 在 v1.0.2 之前叫 Whiskerkey，基于 chanke17 的 [KuroCat](https://github.com/chanke17/KuroCat) v1.3.3，v1.3.3-mmccqq.8 之前叫 KuroCat：那些版本列在 Whiskerkey 1.0 下面，版本号形如 `v1.3.3-mmccqq.5`（前面是上游版本，最后的数字是本项目的第几个版本）。

## v1.3.0 — 2026-11-28

macOS 和 Windows。

- **「等你确认」的气泡在你回应后就消失**：你批准后，那一步一运行完，小猫就收起气泡；你在那个会话里输入新的指令，或者结束会话，它的气泡（包括「完成了」）也会消失。以前「等你确认」的气泡会一直挂 10 分钟。（如果你拒绝了请求，Claude Code 不会通知小猫，气泡会留到你输入下一条指令，最多 10 分钟。）
- **自动设置钩子**：电脑上装了 Claude Code 的话，Whisku 第一次启动时会自己把钩子加进 `~/.claude/settings.json`（原文件保留为 `settings.json.before-whisku-hooks`），然后告诉你一声，不用再自己合并。以前设置过的，会补上新的钩子。这只做一次：你自己删掉的钩子不会被加回来。以后想再设置，用「Claude Code 提醒 🤖」→「设置 Claude Code 钩子」。

## v1.2.0 — 2026-11-28

macOS 和 Windows。Whisku 的内部也改用了自己的名字。

- **Mac**：Whisku 有了自己的程序 ID（`app.whisku`）和签名证书（「Whisku Code Signing」）。Whisku 1.1.0 会自动更新上来。第一次打开时，你的设置、小猫和猫咪连线配对码都会带过来，「开机自动启动」也会接管，旧设置随后删除。**macOS 会请你再允许一次「输入监控」**：点小猫下方的「点击开启全局/游戏键盘监听 🔑」。「输入监控」里旧的 Whisku 开关可以用 − 按钮删掉。
- **Windows**：设置搬到 `HKEY_CURRENT_USER\Software\Whisku`，旧的 `Software\Whiskerkey` 会被删除。
- **猫咪连线不变**：配对码仍以 `WK-` 开头，和使用 Whiskerkey 1.0 及以上的朋友保持连线。

## v1.1.0 — 2026-11-28

macOS 和 Windows。**Whiskerkey 现在叫 Whisku**，和小猫同名。

- **自动更新**：Whiskerkey 1.0.2 会把这个版本安装为 Whisku.app（Mac）或 Whisku.exe（Windows），并删掉旧的 Whiskerkey。你的设置、小猫、猫咪连线配对码和 Mac 的键盘权限都保留，只是名字变了。如果你用的是 Whiskerkey 1.0.1 或更早的版本，先更新到 1.0.2，或者从[下载页](https://github.com/whisku-app/whisku/releases/latest)下载 Whisku。
- **新地址**：项目搬到了 [github.com/whisku-app/whisku](https://github.com/whisku-app/whisku)。旧链接和旧版本的更新检查都仍然有效。
- **Claude Code 提醒继续可用**：旧程序删掉后，Whisku 会把 Claude Code 的提醒钩子改为启动自己，原设置文件保留为 `~/.claude/settings.json.before-whisku`。
- **Windows**：「开机自动启动」也换成新名字。
- **猫咪连线不变**：配对码仍以 `WK-` 开头，Whisku 能和 Whiskerkey 1.0 及以上连线。
- **为 1.2.0 做准备**：1.2.0 会在 Mac 上给 Whisku 换成自己的程序 ID 和签名证书。这个版本已经信任它们，所以 1.2.0 能自动更新上来。

## v1.0.2 — 2026-11-27

macOS 和 Windows。

- **Whiskerkey 即将改名为 Whisku**：程序改用小猫的名字。项目现在位于 [github.com/whiskerkey/whisku](https://github.com/whiskerkey/whisku)（旧链接仍然有效）。这个版本为新名字做准备：它到新地址检查更新，更新程序也能用改名后的程序（Mac 上的 Whisku.app、Windows 上的 Whisku.exe）替换 Whiskerkey。你的设置、猫咪连线和键盘权限都保持不变。

## v1.0.1 — 2026-11-27

macOS 和 Windows。

- **新图标**：天蓝色背景里探出头的 Whisku，就是程序里画的那只小猫。Windows 的 exe 现在也有这个图标了（以前是系统默认的程序图标）。`scripts/make-icons.sh` 会根据程序画出的小猫重新生成两个平台的图标。

## v1.0.0 — 2026-11-27

macOS 和 Windows。**KuroCat 现在叫 Whiskerkey**，小猫叫 **Whisku**（读作 WHIS-koo）。

- **手动安装一次**：从[下载页](https://github.com/whiskerkey/whiskerkey/releases/latest)下载 Whiskerkey。KuroCat 不会把它当成更新，因为版本号从 1.0 重新开始。以后 Whiskerkey 会自动更新。
- **全部带过来**：第一次打开时，Whiskerkey 会复制 KuroCat 的设置（小猫、猫咪连线配对码、昵称、位置和各项选项），关掉还在运行的 KuroCat，并接管「开机自启」。
- **猫咪连线换成了 Whiskerkey 自己的协议**，所以双方都需要 Whiskerkey，它不能和 KuroCat 连线。配对码不变，朋友也装好 Whiskerkey 后会自动重新连上。配对码现在显示为 `WK-…`，旧的 `KC-…` 也还能用。
- **Mac**：Whiskerkey 会询问是否把旧的 KuroCat 移到废纸篓，并把 Claude Code 的提醒钩子改为启动 Whiskerkey（原设置文件保留为 `~/.claude/settings.json.before-whiskerkey`）。对 macOS 来说这是一个新程序，所以需要再允许一次「输入监控」。它用自己的「Whiskerkey Code Signing」证书签名。
- **Windows**：程序现在是 `Whiskerkey.exe`，`KuroCat.exe` 可以删掉了。

## v1.3.3-mmccqq.8 — 2026-11-27

macOS 和 Windows。

- **KuroCat 即将改名为 Whiskerkey**：项目已经搬到 [github.com/whiskerkey/whiskerkey](https://github.com/whiskerkey/whiskerkey)（旧链接仍然可以用）。这个版本为改名做准备：改为从新地址检查更新，自动更新也能安装改名后的程序（Mac 上是 Whiskerkey.app，Windows 上是 Whiskerkey.exe）来替换 KuroCat。下一个版本就是 Whiskerkey 2.0，会带上你的设置和猫咪连线。
- **新的许可证**：本项目现在采用 [GNU GPL v3.0](LICENSE)，适用于 KuroCat v1.3.3 之后的全部改动（从 v1.3.3-mmccqq.1 起的每个版本）。项目最初基于的代码（chanke17 的 KuroCat v1.3.3）保留其 MIT 声明，见 [LICENSE-MIT](LICENSE-MIT)。旧版本不再提供下载。

## v1.3.3-mmccqq.7 — 2026-11-27

macOS 和 Windows。

- **☕ 休息提醒**：连续工作 1 小时后，小猫会招手几秒，头上的气泡说「已经连续工作 1 小时了，休息一下吧 ☕」。在「休息提醒 ☕」里选择多久提醒一次（关闭、30 分钟、1 小时、2 小时、3 小时），「预览提醒」可以先看效果。
  - **好的**：先给你 30 秒保存工作，之后离开 2 分钟就算休息。如果点了之后继续工作，小猫会继续提醒。
  - **等会儿**，或者不理它（气泡 30 秒后自动消失）：每 30 分钟再提醒一次。
  - **我休息过了**（从第二次提醒开始出现）：告诉小猫它没看到的休息，重新开始计时。
  - **怎样算休息**：15 分钟没碰鼠标和键盘（更短的停顿可能只是在思考），点「好的」后离开 2 分钟，或者锁屏、电脑睡眠 2 分钟。轻微的鼠标移动（比如碰到桌子）不算操作。休息之后，回来时重新开始计时。
  - 只在本机，不会通过猫咪连线发送任何相关内容。
- **修复（Mac）：爪子卡在键盘上**：锁屏之后，或者在密码框里打字时，macOS 有时不会告诉 KuroCat 某个键已经松开，爪子就一直按在那个键上，直到再按一次这个键。Caps Lock 打开时也会让一只爪子一直按着。现在小猫每秒检查四次键盘，松开实际上已经没按住的键（Windows 版本来就这样做）。真正按住的键（比如游戏里的 WASD）仍然按着。

## v1.3.3-mmccqq.6 — 2026-11-26

macOS 和 Windows。

- **⏸ 猫咪连线可以暂停分享**：勾选「🔗 猫咪连线」→「⏸ 暂停分享我的猫」后，连线保持不断，但不再发送你的动作。你的猫会立刻从朋友的屏幕上消失，你仍然能看到朋友的猫。朋友的菜单里会显示你暂停了分享（而不是离线）：暂停期间只每 10 秒发一个很小的“已暂停”信号，不发送任何按键、鼠标移动、点击、滚动、摸猫、耳机状态或昵称。取消勾选，你的猫就会回来。重启后这个开关仍然保留。双方都需要这个版本：旧版本会一直显示暂停的朋友的猫，一动不动。
- **朋友的名字标签放低了**：朋友的猫头上的标签（「… 的猫 · 在线」）现在紧挨在耳朵上方，不再高高地飘在头顶上面。

## v1.3.3-mmccqq.5 — 2026-11-26

macOS 和 Windows。从这个版本开始，两个平台的版本号和功能都保持一致。这也是 Windows 版的第一个分支版本：下面 v1.3.3-mmccqq.1～.4 的改动只在 Mac 版上，Windows 版在这个版本里一次补齐（见本节最后的「Windows 版补齐」）。

### 新功能

- **🔗 猫咪连线（和异地的朋友互相看到对方的猫）**：一人在菜单「🔗 猫咪连线」里创建配对码，发给朋友；朋友输入（Windows 上是复制后点「粘贴朋友的配对码并连线」）。之后对方的猫会出现在你的猫旁边，带着对方的皮肤、昵称和在线状态，跟着对方一起打字、动鼠标、滚动、戴耳机；隔空摸对方的猫，对方屏幕上的猫也会闭眼，并飘出 ♥。Mac 和 Windows 可以互相连线。
  - **隐私**：只发送“左手/右手在打字”，从不发送按了哪个键（对方的猫随机按同侧的键，按键气泡上显示的也是这些随机键）；输入密码时自动暂停发送键盘动作；所有内容都用配对码加密后，经免费公共服务器 EMQX（上海或美国）中转，服务器也看不到内容。需要你主动开启，断开连线后就不再发送任何内容。
  - 「显示的猫咪」子菜单可以分别显示或隐藏自己的猫和朋友的猫，也可以全部显示 / 全部隐藏。
  - 菜单里的「🎬 演示：模拟一位朋友」可以在本机预览效果（不会发送任何内容）。协议细节见 [docs/cat-link-protocol.md](docs/cat-link-protocol.md)。
- **🤖 Claude Code 提醒**：用 [Claude Code](https://claude.com/claude-code) 写代码时，一个会话完成，小猫头上会弹出「✓ 项目名 完成了」，开心地蹦两下、眯眼笑；Claude 等你批准操作时，会弹出橙色的「项目名 等你确认」，小猫看着你、举起爪子招手，直到你处理。点气泡会关掉它，并切回这个会话所在的窗口（VS Code、终端等）。几个会话可以同时显示：新的气泡在最下面弹出，旧的往上移。
  - **设置**：菜单「Claude Code 提醒 🤖」→「复制 Claude Code 钩子设置」，把复制的内容合并到 `~/.claude/settings.json`（Windows：`%USERPROFILE%\.claude\settings.json`），然后重新打开 Claude Code。它用的是 Claude Code 的 hooks（`Stop`、`Notification`、`PermissionRequest`），每次运行 `KuroCat --claude-hook`；菜单里也可以试一下效果、关掉提示音或整个功能。
  - **只在本机**：只传项目文件夹名、事件类型，以及要切回的窗口；不读取对话内容，也不会通过猫咪连线发给朋友。
- **🦟 睡觉时的蚊子**：小猫睡着约 3 分钟后，会有一只卡通蚊子从左边嗡嗡飞来，绕着它的头转圈。小猫被吵醒，半睁着眼盯着蚊子，左右各挥一爪去拍，蚊子都躲开了，然后从右边飞走，小猫又慢慢睡着。之后只要一直睡着，每隔 5～9 分钟会再来一只；你一动键盘或鼠标，蚊子就会马上飞走。菜单「🎬 演示：蚊子来了」可以立刻看效果，「睡着时会有蚊子来捣乱 🦟」可以关闭。
- **🔄 只从本分支自动更新**：自动更新只检查本仓库的 [GitHub Releases](https://github.com/whiskerkey/whiskerkey/releases)，从不连接上游，所以不会被“更新”成官方版本。启动时和之后每 6 小时检查一次；有新版本时会弹窗问你（每个版本只问一次，之后菜单里一直有「🆕 发现新版本」），点「立即更新」会下载、替换并重启。Mac 版只安装用同一张签名证书签名的版本（同时保留「输入监控」权限）；两个平台都会核对下载的文件大小。在中国大陆访问 GitHub 下载可能很慢或失败，这时可以打开下载页手动下载。

- **🌐 中英文界面**：整个程序（菜单、提示框、气泡、猫咪连线的名字标签）都有中文和英文。默认跟随系统语言（中文系统显示中文，其他显示英文），随时可以在菜单「语言 / Language」里切换。昵称和项目名按原样显示；中文界面和英文界面的小猫照样可以连线。

### Windows 版补齐（v1.3.3-mmccqq.5）

之前只有 Mac 版有的功能（v1.3.3-mmccqq.1～.4），在这个版本里 Windows 版也有了：真的在摸才闭眼、键盘不算猫身、捕猎大圆眼延迟、待机露爪子、滚动时拨滚轮、戴上 AirPods 听歌（读取 Windows 的声音输出设备）。

## v1.3.3-mmccqq.4 — 2026-11-25

只有 macOS（Windows 版在 v1.3.3-mmccqq.5 补齐）。

- **AirPods 更像真的**：画的是 AirPods 戴在耳朵里时露在外面的那一面，耳机柄朝下；摸头时耳朵向后折，AirPods 也会跟着留在耳朵里，不会掉出来。

## v1.3.3-mmccqq.3 — 2026-11-25

只有 macOS（Windows 版在 v1.3.3-mmccqq.5 补齐）。

- **戴上 AirPods 听歌**：声音输出切换到耳机（蓝牙耳机、USB 耳机或耳机孔）时，小猫会举起两只爪子，把两只 AirPods 塞进耳朵；正在播放声音时，耳边还会飘出 ♪ 音符。切回电脑自带扬声器（或显示器音箱）时，它会把 AirPods 摘下收起来。蓝牙音箱也可能被当成耳机，因为系统对两者的报告方式相同。只读取输出设备的类型，不会读取任何声音内容。可在菜单「连接耳机时戴上 AirPods 🎧」中关闭。

## v1.3.3-mmccqq.2 — 2026-11-24

只有 macOS（Windows 版在 v1.3.3-mmccqq.5 补齐）。

- **滚动时爪子拨滚轮**：滚动页面时，搭在小鼠标上的爪子会伸到滚轮上，跟着节奏来回拨动，滚轮条纹也会转动，并像点击一样弹出「滚轮」气泡。
- **关闭了更新检查**：不再连接上游的更新服务器，所以不会提示“更新”成官方版本而把本分支覆盖掉。（v1.3.3-mmccqq.5 改成了只从本分支自动更新。）
- **稳定的签名证书**（来自上游 v1.3.4）：用 `scripts/create-macos-signing-cert.sh` 创建的自签名证书签名，重新构建后「输入监控」权限不会丢失。

## v1.3.3-mmccqq.1 — 2026-11-23

只有 macOS（Windows 版在 v1.3.3-mmccqq.5 补齐）。基于上游 v1.3.3 的第一个分支版本。

- **摸猫需要“真的在摸”**：持续抚摸小猫的头或背约 **1 秒** 后才会触发闭眼互动，光标只是路过不会触发。慢慢摸也算数，短暂停顿（最长 0.6 秒，比如手指离开触控板）不会清零进度。
- **键盘不算猫身**：光标在小键盘上移动不再触发摸猫，但仍然可以按住键盘拖动小猫。
- **捕猎大圆眼不再一碰就触发**：需要持续快速移动鼠标约 **0.8 秒** 瞳孔才会变圆，平时把光标划过屏幕不会触发；来回快速晃动鼠标依然可以。
- **待机时露出小爪子**：空闲时两只前爪搭在键盘边缘，带脚趾线条，颜色随皮肤变化。

这些时间可以在 `Sources/CatPhysics.swift`（Windows：`windows/src/CatPhysics.hpp`）里调整：`petEngageDuration`、`petStrokeGap`、`huntArmDuration`、`huntGap`（后来的版本还有 `scrollHoldDuration`、`earbudPutOnDuration`、`earbudTakeOffDuration`、`mosquitoFirstDelay`、`mosquitoRepeatDelay`）。
