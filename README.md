<h1 align="center">
  <img src="Assets/Logo.png" width="108" height="108" alt="Cat Cursor"><br>
  Cat Cursor
</h1>

<p align="center">A little cat that follows your pointer. Toss a ball of yarn across displays or let your cat curl up for a nap.</p>

<p align="center">
  <a href="https://github.com/cxyax/cat-cursor-desktop/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/cxyax/cat-cursor-desktop?label=Download&amp;color=267359&amp;logo=github"></a>
  <a href="https://github.com/cxyax/cat-cursor-desktop/stargazers"><img alt="GitHub Stars" src="https://img.shields.io/github/stars/cxyax/cat-cursor-desktop?style=flat&amp;logo=github&amp;label=Stars&amp;color=f3b63e"></a>
  <a href="https://github.com/cxyax/cat-cursor-desktop/actions/workflows/release.yml"><img alt="GitHub Actions" src="https://github.com/cxyax/cat-cursor-desktop/actions/workflows/release.yml/badge.svg"></a>
</p>

<p align="center">
  <b>English</b> · <a href="README.zh-CN.md">简体中文</a>
  · <a href="https://github.com/cxyax/cat-cursor-desktop">GitHub</a>
  · <a href="https://cxyax.github.io/cat-cursor-desktop/">中文下载页</a>
  · <a href="https://github.com/cxyax/cat-cursor-desktop/releases/latest">Download</a>
  · <a href="https://x.com/bitan_builds/status/2136065279038029899">Original post</a>
  · <a href="https://cat-cursor-xi.vercel.app/#play">Web version</a>
</p>

![Black and ginger cats sitting, running, tapping, sleeping and meowing](Assets/CatPreview.png)

**Original Cat Cursor by [@bitan_builds](https://x.com/bitan_builds).** [cxyax](https://github.com/cxyax) maintains the independent macOS and Windows adaptation, which uses the original artwork, animations and sounds. The preview shows several poses. One cat appears on your desktop at a time.

# 1、Download and install

Choose a file from the [latest release](https://github.com/cxyax/cat-cursor-desktop/releases/latest). The source archives at the bottom are for developers.

| Your computer | Download | First launch |
| --- | --- | --- |
| macOS 14 or later · Apple silicon or Intel | [Universal DMG](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/CatCursor-macOS-universal.dmg) or [Universal ZIP](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/CatCursor-macOS-universal.zip) | Open the disk image or extract the ZIP. Drag `CatCursor.app` into Applications, open it and look for the cat in the menu bar. |
| Windows 10 version 1803 or later, or Windows 11 · Intel or AMD | [x64 ZIP](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/CatCursor-Windows-x64.zip) | Extract the whole ZIP to a permanent folder and launch `CatCursor.exe`. Click the cat in the notification area, including the hidden icons menu. |
| Windows 11 · Arm-based PC | [ARM64 ZIP](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/CatCursor-Windows-ARM64.zip) | Extract and launch as above. Check **Settings → System → About → System type** if unsure. |

**Before opening a download** compare its SHA-256 value with [SHA256SUMS.txt](https://github.com/cxyax/cat-cursor-desktop/releases/latest/download/SHA256SUMS.txt) from the same release. For example, in the download folder use `shasum -a 256 CatCursor-macOS-universal.dmg` on macOS or `Get-FileHash .\CatCursor-Windows-x64.zip -Algorithm SHA256` in PowerShell. Change the filename to match your package.

The Mac app has an ad hoc signature and has not been notarized by Apple. Windows executables are unsigned. Your system may display a warning. Check the publisher, source and digest before proceeding. If macOS stops the app, see [Apple's guidance on opening apps](https://support.apple.com/en-us/102445). Keep system protections enabled.

# 2、Make it yours

1、Click the menu bar or tray icon. The Mac settings panel opens on the display you clicked. Scroll inside it on short displays. Press Escape or click outside to close it.

2、Choose **Black** or **Ginger**, then adjust **Cat size**. English is the default. Choose **简体中文** from the language picker at the bottom of the Mac panel or the **Language** menu on Windows. The choice persists across launches.

3、Try **Meow**. Sound effects, automatic shrinking over menus and the yarn ball start enabled. **Try sound** still plays a preview when automatic sounds are off. Enable **Open at login** only after moving the app to its permanent location.

4、Open **About & credits** for the creator's profile, original post, web version and desktop GitHub repository.

# 3、Play with your cat

| Gesture | What happens |
| --- | --- |
| Move slowly, then speed up | The cat turns, walks and runs. |
| Left, right or middle click | The corresponding paw or both paws tap the target. A white ripple fades at the point of contact. |
| Drag an item | The front paws reach forward as the hind paws step. Stop moving to hold the pose. |
| Move into a native menu | The cat shrinks to 58% of its selected size and moves clear of the menu item. |
| Tap the yarn or its loose end | The cat bats the ball. It rolls, bounces and slows down. |
| Hold for about 220 ms or start dragging the yarn | Drag between displays, stop before releasing to set it down, or flick and release to throw it. |
| Scroll, wiggle or shake the pointer | The cat rolls, purrs or spins. |
| Stop moving | The cat sits after about 1.8 seconds, lies down after 6.5 seconds and falls asleep. |
| Change the output volume | On supported devices the cat responds with a soft meow when sounds are enabled. |

**One ball, multiple displays.** Moving the pointer to another screen leaves the ball where it was. It rolls through shared display edges and bounces off gaps in an offset layout. If a display is disconnected, the ball returns to the pointer's display. Use **Recall** on Mac or **Recall yarn ball** on Windows to bring it back.

The cat and ripples let clicks pass through. The ball and yarn accept clicks, so move or disable the toy if it covers something. A drag that starts elsewhere stays with the original app. Reduced motion limits throwing and skips ripples, rolls and shake effects. Custom-drawn menus and exclusive full-screen apps may behave differently.

# 4、Restore your pointer

The normal system pointer is the default. **Replace arrow with a dot** is experimental and lasts for one session. Learn the recovery shortcut before turning it on.

| Action | macOS | Windows |
| --- | --- | --- |
| Restore and keep following | **Restore pointer** | **Restore system pointer** |
| Restore and pause in dot mode | **Control + Option + Command + K** | **Ctrl + Alt + Shift + K** |
| Exit | **Quit** | **Restore pointer and quit** |

- **Mac** uses a temporary cursor hide request and a drawn dot. It relies on a private WindowServer property and may stop working on a future macOS release. When the cursor type cannot be identified, the app keeps the system pointer. If unresponsive, use Force Quit for CatCursor.
- **Windows** replaces the ordinary arrow only. A second CatCursor process keeps the original arrow for restoration. Avoid ending both processes at once. If the arrow stays changed, open `main.cpl`, select **Pointers** and reapply your scheme.

# 5、Troubleshooting and removal

- **No sound** — Resume the app, click **Meow** or **Try sound**, then check the selected output device and volume. Some external displays do not report software volume changes.
- **Missing settings** — Check the menu bar or hidden tray icons. Reopen the app to bring the controls back.
- **Upgrade or remove** — Turn off **Open at login**, quit, then replace or delete the app or extracted folder. A Mac may ask you to approve its login item in System Settings. Re-enable it after an upgrade if desired.

The desktop animation and audio run locally. The app does not record pointer history, read dragged files, capture typed text or use the microphone. Preferences are stored in macOS UserDefaults or `HKCU\Software\CatCursor\Desktop` on Windows. External links open in your browser only when selected.

# 6、Build and package

| Platform | Source and tools |
| --- | --- |
| macOS | Swift, AppKit, SwiftUI and a C cursor helper. Open [CatCursor.xcodeproj](CatCursor.xcodeproj) in Xcode 15 or later, select **CatCursor → My Mac** and press **⌘R**. |
| Windows | Win32 C, Visual Studio 2022 with Desktop development with C++, Windows SDK and CMake 3.24+. Run the commands below from the repository root. |
| Shared | [C engine](Shared) for animation, artwork decoding, sound selection, yarn physics and ripples. Assets are bundled into the app or executable. |

```powershell
cmake -S . -B out/windows -G "Visual Studio 17 2022" -A x64
cmake --build out/windows --config Release
.\out\windows\Release\CatCursor.exe
```

For Arm builds, install the ARM64 C++ tools and use `-A ARM64` with a separate build directory. The [GitHub Actions workflow](.github/workflows/release.yml) builds the universal Mac app and both Windows architectures. A manual run with **Publish** unchecked produces downloadable build artifacts. A maintainer can publish from `main` or push a matching version tag. All four packages must succeed before the release job generates checksums and publishes.

# 7、Credits and rights

- **Original creator** — [@bitan_builds](https://x.com/bitan_builds) · [Original post on X](https://x.com/bitan_builds/status/2136065279038029899) · [Play Cat Cursor](https://cat-cursor-xi.vercel.app/#play).
- **Desktop adaptation** — [cxyax / cat-cursor-desktop](https://github.com/cxyax/cat-cursor-desktop) · [Report a desktop issue](https://github.com/cxyax/cat-cursor-desktop/issues).

The code is publicly viewable. No open-source license has been granted. The artwork, animation pack, icons, preview and sounds have separate rights. See [NOTICE.md](NOTICE.md) for attribution and scope.
