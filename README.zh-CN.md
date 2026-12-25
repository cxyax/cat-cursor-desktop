<h1 align="center">
  <img src="Assets/Logo.png" width="108" height="108" alt="Cat Cursor"><br>
  猫咪指针 · Cat Cursor
</h1>

<p align="center">一只跟着鼠标走的小猫。把毛线球扔到另一块屏幕，或者停下来等它打个盹。</p>

<p align="center">
  <a href="https://github.com/cxyax/cat-cursor-desktop/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/cxyax/cat-cursor-desktop?label=Download&amp;color=267359&amp;logo=github"></a>
  <a href="https://github.com/cxyax/cat-cursor-desktop/stargazers"><img alt="GitHub Stars" src="https://img.shields.io/github/stars/cxyax/cat-cursor-desktop?style=flat&amp;logo=github&amp;label=Stars&amp;color=f3b63e"></a>
  <a href="https://github.com/cxyax/cat-cursor-desktop/actions/workflows/release.yml"><img alt="GitHub Actions" src="https://github.com/cxyax/cat-cursor-desktop/actions/workflows/release.yml/badge.svg"></a>
</p>

<p align="center">
  <a href="README.md">English</a> · <b>简体中文</b>
  · <a href="https://github.com/cxyax/cat-cursor-desktop">GitHub</a>
  · <a href="https://cxyax.github.io/cat-cursor-desktop/">中文下载页</a>
  · <a href="https://github.com/cxyax/cat-cursor-desktop/releases/latest">GitHub 发行版</a>
  · <a href="https://x.com/bitan_builds/status/2136065279038029899">原帖</a>
  · <a href="https://cat-cursor-xi.vercel.app/#play">原版网页</a>
</p>

![黑猫坐下、橘猫奔跑、黑猫拍爪、橘猫打盹和黑猫回应](Assets/CatPreview.png)

**Cat Cursor 原作者是 [@bitan_builds](https://x.com/bitan_builds)。** macOS 和 Windows 桌面版由 [cxyax](https://github.com/cxyax) 独立维护，沿用原作的猫咪造型、动画和音效。上图是动作合辑，桌面上一次显示一只猫。

# 1、下载与安装

打开[中文下载页](https://cxyax.github.io/cat-cursor-desktop/)，选择 Windows 或 macOS。网页和安装包都由 GitHub Pages 提供。下载较慢时，可使用下表中的 [GitHub 发行版](https://github.com/cxyax/cat-cursor-desktop/releases/latest)直链。

| 设备 | 下载 | 首次使用 |
| --- | --- | --- |
| macOS 14 及以上，Apple 芯片或 Intel 处理器 | [通用版 DMG](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/CatCursor-macOS-universal.dmg) 或 [通用版 ZIP](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/CatCursor-macOS-universal.zip) | 打开磁盘映像或解压 ZIP，把 `CatCursor.app` 拖进“应用程序”后打开。点击屏幕顶部菜单栏的猫咪图标。 |
| Windows 10 1803 及以上或 Windows 11，Intel 或 AMD 处理器 | [x64 ZIP](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/CatCursor-Windows-x64.zip) | 将压缩包完整解压到固定文件夹，运行 `CatCursor.exe`。点击任务栏通知区域的猫咪图标，它可能位于折叠区域。 |
| Windows 11，Arm 处理器 | [ARM64 ZIP](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/CatCursor-Windows-ARM64.zip) | 解压与运行步骤同上。不确定处理器类型时，打开“设置 → 系统 → 系统信息”，查看“系统类型”。 |

**打开前先核对文件。** 下载同一版本的 [SHA256SUMS.txt](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/SHA256SUMS.txt)，将对应文件的 SHA-256 值与本机结果逐字比较。可在下载目录中使用下列命令，文件名按实际下载内容替换。

| 系统 | 命令 |
| --- | --- |
| macOS 终端 | `shasum -a 256 CatCursor-macOS-universal.dmg` |
| Windows PowerShell | `Get-FileHash .\CatCursor-Windows-x64.zip -Algorithm SHA256` |

macOS 使用临时签名，未经 Apple 公证。Windows 程序未签名。系统可能提示无法验证开发者。请先确认来源和校验值。如 macOS 阻止应用启动，可参考 [Apple 官方说明](https://support.apple.com/zh-cn/102445)。请保留系统安全保护。

# 2、第一次使用

1、点击菜单栏或托盘图标。macOS 面板会在点击的屏幕上展开，顶部留出间距。屏幕高度不足时可以在面板内滚动，按 Escape 或点击外部收起。

2、**切换为中文**。首次启动默认英文。Mac 在面板底部的语言选择器中选择“简体中文”，Windows 在托盘的 **Language → 简体中文** 中切换。下次启动会记住你的选择。

3、选择黑猫或橘猫，调整“猫咪大小”，点击“叫一声”试听。互动音效、菜单内自动缩小和毛线球默认开启。关闭自动音效后仍可点击“试听猫叫”。需要登录时启动，请先把应用移到固定位置再开启。

4、打开“关于与作者”，可查看原作者主页、X 原帖、原版网页和桌面版 GitHub 仓库。

# 3、互动玩法

| 操作 | 猫咪的反应 |
| --- | --- |
| 移动鼠标、逐渐加速 | 转向、小步走路、奔跑 |
| 点击左键、右键或中键 | 分别用左爪、右爪或双爪拍击，落爪位置出现逐渐消散的白色水波 |
| 拖动文件或其他物品 | 前爪向前伸，后腿跟随拖动距离交替迈步，停下后保持抓取姿势 |
| 指针移入系统菜单 | 猫咪缩至当前尺寸的 58%，让开菜单项，离开后恢复 |
| 轻点毛线球或线头 | 猫咪拍走毛线球，球会滚动、反弹并逐渐停下 |
| 按住毛线球约 220 毫秒或直接拖动 | 可以跨屏拖动。停稳松手即可放下，快速甩手松开即可抛出 |
| 滚动、轻摇、快速摇动鼠标 | 翻滚、撒娇或晕转 |
| 停止移动 | 约 1.8 秒坐下，约 6.5 秒开始趴下，随后入睡 |
| 调节系统输出音量 | 在支持的设备上张嘴回应，开启音效后可听到轻声猫叫 |

**多块屏幕共用一颗球。** 只把鼠标移到副屏，球仍停在原处或沿原方向继续滚动。拍击或抛出后，球可以通过左右、上下显示器真正相接的区域，在错位的空白处反弹。拔掉球所在的显示器后，它会回到鼠标所在屏幕。Mac 点击毛线球旁的“找回”，Windows 选择“找回毛线球”，也可以主动找回。

猫咪和水波允许鼠标穿透。球和线头可以接收点击，如果挡住内容，可先拖走或关闭。在其他位置开始的文件拖动不会被毛线球接手。系统启用“减少动态效果”时，会限制抛球惯性并跳过水波、翻滚和摇晃反馈。自绘菜单或独占全屏应用可能无法识别。

# 4、恢复系统指针

首次启动默认保留系统指针。“用圆点替换箭头”属于实验功能，仅在本次会话生效。开启前请先记住恢复快捷键。

| 操作 | macOS | Windows |
| --- | --- | --- |
| 恢复箭头并继续跟随 | 恢复指针 | 恢复系统箭头 |
| 圆点模式下恢复并暂停 | **Control + Option + Command + K** | **Ctrl + Alt + Shift + K** |
| 结束程序 | 退出 | 恢复并退出 |

- **macOS** 临时隐藏箭头并绘制圆点。该模式依赖非公开的 WindowServer 属性，系统更新后可能失效。无法识别指针类型时会保留系统指针。若应用无响应，可对 CatCursor 使用“强制退出”。
- **Windows** 只替换普通箭头。开启后会多一个 CatCursor 保护进程，负责保存和还原箭头，请避免同时强制结束两个进程。如箭头未恢复，按 `Win + R`，输入 `main.cpl`，在“指针”页重新应用原方案。

# 5、常见问题和卸载

- **没有声音**。先恢复跟随，点击“叫一声”或“试听猫叫”，再检查系统输出设备与音量。部分外接显示器不提供软件音量变化通知。
- **找不到设置**。查看菜单栏或托盘折叠区域。再次打开程序也可唤回控制入口。
- **更新或卸载**。先关闭“登录时启动”，退出程序，再替换或删除应用或解压目录。macOS 可能需要在系统设置中允许登录项，更新后可按需重新开启。

桌面动画和音效都在本地运行。应用不记录鼠标轨迹、不读取拖动文件的内容、不采集键入文本，也不使用麦克风。偏好保存在 macOS 的 UserDefaults 或 Windows 的 `HKCU\Software\CatCursor\Desktop`。只有点击外部链接时，应用才会调用浏览器。

# 6、开发与打包

| 平台 | 源码和工具 |
| --- | --- |
| macOS | Swift、AppKit、SwiftUI 和 C 光标辅助模块。使用 Xcode 15 或更新版本打开 [CatCursor.xcodeproj](CatCursor.xcodeproj)，选择 **CatCursor → My Mac**，按 **⌘R**。 |
| Windows | Win32 C、Visual Studio 2022、“使用 C++ 的桌面开发”、Windows SDK 和 CMake 3.24 及以上。可在仓库根目录执行下列命令。 |
| 两端共享 | [C 动画内核](Shared) 负责动作、原画解码、音效选择、毛线球物理和水波。原画和声音随应用一起打包。 |

```powershell
cmake -S . -B out/windows -G "Visual Studio 17 2022" -A x64
cmake --build out/windows --config Release
.\out\windows\Release\CatCursor.exe
```

编译 ARM64 版时，请安装对应的 C++ 工具，将参数更换为 `-A ARM64` 并另选构建目录。[GitHub Actions 工作流](.github/workflows/release.yml) 生成 macOS 通用版和两种架构的 Windows 包。手动运行时取消勾选 **Publish**，即可只构建并下载产物。维护者可以从 `main` 手动发布，或推送与项目版本一致的标签。四个文件全部生成成功后，发布任务才会生成校验文件并创建 Release。

# 7、作者与权利说明

- **原作者** [@bitan_builds](https://x.com/bitan_builds) · [X 原帖](https://x.com/bitan_builds/status/2136065279038029899) · [原版 Cat Cursor](https://cat-cursor-xi.vercel.app/#play)。
- **桌面移植** [cxyax / cat-cursor-desktop](https://github.com/cxyax/cat-cursor-desktop) · [反馈桌面版问题](https://github.com/cxyax/cat-cursor-desktop/issues)。

代码公开供查阅，暂未授予开源许可。原画、动画包、图标、预览图和音效的权利单独保留。详见 [NOTICE.md](NOTICE.md)。
