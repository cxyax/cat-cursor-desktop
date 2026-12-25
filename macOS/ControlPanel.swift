//! 菜单栏面板提供双语设置和原作者信息，偏好及系统操作仍由 Companion 管理。
//! 两个页面共用原生滚动窗口，只有用户点击链接时才打开外部站点。
import SwiftUI

/// 允许在桌面控制与作品来源之间切换，不创建第二个常驻窗口。
private enum PanelPage {
    /// 日常控制和语言选择。
    case controls
    /// 原作者、原帖及桌面项目入口。
    case credits
}

/// 紧凑的桌面控制与作品信息面板。
struct ControlPanel: View {
    /// 和桌面动画共用的会话模型。
    @ObservedObject var companion: Companion
    /// 页面内容变化后通知宿主重新约束面板高度。
    let layoutChanged: () -> Void
    /// 收起面板后在桌面播放呼唤动作。
    let summon: () -> Void
    /// 设置与作者信息之间的导航位置。
    @State private var page: PanelPage = .controls
    /// 让同一套控件适配系统浅色与深色外观。
    @Environment(\.colorScheme) private var scheme
    /// 当前显示语言的文本选择器。
    private var text: (String, String) -> String { companion.language.text }
    /// 操作按钮、选中态和滑块的统一强调色。
    private var accent: Color { scheme == .dark ? Color(red: 1, green: 0.68, blue: 0.35) : Color(red: 0.74, green: 0.32, blue: 0.1) }
    /// 深浅模式下的分组背景。
    private var paper: Color { scheme == .dark ? .white.opacity(0.075) : .white.opacity(0.84) }

    /// 根据页面与语言同步调整原生窗口，始终从内容顶部展示。
    var body: some View {
        VStack(alignment: .leading, spacing: 12) {
            switch page {
            case .controls: controls
            case .credits: credits
            }
            Divider()
            HStack {
                Button {
                    // 回到控制页后继续使用切换前的动画会话。
                    page = page == .controls ? .credits : .controls
                } label: {
                    Label(page == .controls ? text("About & credits", "关于与作者") : text("Back to settings", "返回设置"),
                          systemImage: page == .controls ? "info.circle" : "chevron.left")
                }.buttonStyle(.plain).foregroundStyle(accent)
                Spacer()
                Picker(text("Language", "语言"), selection: $companion.language) {
                    ForEach(InterfaceLanguage.allCases, id: \.rawValue) { language in
                        Text(language.title).tag(language)
                    }
                }.labelsHidden().pickerStyle(.menu).controlSize(.small).fixedSize()
            }
        }
        .font(.system(size: 13, weight: .medium))
        .tint(accent).padding(16).frame(width: 364)
        .fixedSize(horizontal: false, vertical: true)
        .background(scheme == .dark ? Color(red: 0.125, green: 0.12, blue: 0.145)
                                    : Color(red: 0.974, green: 0.965, blue: 0.938))
        .environment(\.locale, Locale(identifier: companion.language.rawValue))
        .onChange(of: page) { _, _ in layoutChanged() }
        .onChange(of: companion.language) { _, _ in layoutChanged() }
    }

    /// 按日常使用顺序组织外观、行为和恢复操作。
    @ViewBuilder private var controls: some View {
        HStack(spacing: 9) {
            VStack(alignment: .leading, spacing: 4) {
                Text(text("Cat Cursor", "猫咪指针")).font(.system(size: 21, weight: .bold))
                HStack(spacing: 5) {
                    Circle().fill(companion.running ? Color.green : Color.secondary).frame(width: 6, height: 6)
                    Text(status).font(.caption).foregroundStyle(.secondary)
                }
            }
            Spacer()
            Button(action: companion.toggleRunning) {
                Label(companion.running ? text("Pause", "暂停") : text("Resume", "继续"),
                      systemImage: companion.running ? "pause.fill" : "play.fill")
                    .font(.system(size: 12, weight: .medium))
                    .padding(.vertical, 7).padding(.horizontal, 12)
                    .background(paper, in: Capsule())
            }.buttonStyle(.plain)
        }
        HStack(spacing: 10) {
            ForEach(CoatChoice.allCases, id: \.rawValue) { coat in
                coatButton(coat)
            }
        }
        VStack(spacing: 9) {
            HStack {
                Label(text("Cat size", "猫咪大小"), systemImage: "arrow.up.left.and.arrow.down.right")
                Spacer()
                Text("\(Int((companion.zoom * 100).rounded()))%").monospacedDigit().foregroundStyle(.secondary)
            }
            Slider(value: $companion.zoom, in: 0.65...1.5, step: 0.05)
                .accessibilityLabel(text("Cat size", "猫咪大小"))
        }.padding(13).background(paper, in: RoundedRectangle(cornerRadius: 14))
        switches
        Group {
            if companion.message.isEmpty {
                Text(companion.yarnEnabled
                     ? text("Tap the yarn to bat it. Hold to drag it across displays, then flick to throw.",
                            "轻点毛线球拍走它，按住可跨屏拖动，甩手松开就能抛出。")
                     : text("Wiggle gently for a purr, shake faster for a spin, or stay still for a nap.",
                            "轻摇鼠标撒娇，快速摇动转圈，停下后打个盹。")).foregroundStyle(.secondary)
            } else {
                Text(companion.message).foregroundStyle(accent)
            }
        }.font(.caption).lineLimit(3).frame(height: 40, alignment: .topLeading)
        HStack {
            Button(action: summon) {
                Label(companion.audible ? text("Meow", "叫一声") : text("Try sound", "试听猫叫"),
                      systemImage: "waveform")
            }.disabled(!companion.running)
            Spacer()
            Button(text("Restore pointer", "恢复指针")) { companion.setReplacement(false) }.disabled(!companion.replacing)
            Button(text("Quit", "退出")) { NSApp.terminate(nil) }.keyboardShortcut("q")
        }.controlSize(.regular)
    }

    /// 设置项的文字与操作分开排布，长短不同的两种语言都保持开关靠右。
    private var switches: some View {
        VStack(alignment: .leading, spacing: 10) {
            HStack(spacing: 6) {
                Label(text("Replace arrow with a dot", "用圆点替换箭头"), systemImage: "cursorarrow")
                Text(text("Beta", "实验")).font(.caption2.bold()).foregroundStyle(accent)
                    .padding(.horizontal, 5).padding(.vertical, 2)
                    .background(accent.opacity(0.12), in: Capsule())
                Spacer()
                Toggle(text("Replace arrow with a dot", "用圆点替换箭头"),
                       isOn: Binding(get: { companion.replacing }, set: companion.setReplacement))
                    .labelsHidden().disabled(!companion.running && !companion.replacing)
            }
            Text(text("This session only. Press ⌃⌥⌘K to restore and pause.", "仅本次运行生效。按 ⌃⌥⌘K 恢复指针并暂停。"))
                .font(.caption).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
            Divider()
            option(text("Shrink over menus", "菜单内自动缩小"), icon: "arrow.down.right.and.arrow.up.left", value: $companion.compactMenus)
                .help(text("The cat shrinks to 58% while over a menu.", "指针移入菜单时缩至当前大小的 58%，离开后自动恢复。"))
            Divider()
            HStack(spacing: 8) {
                Label(text("Yarn ball", "毛线球"), systemImage: "circle.hexagongrid")
                Spacer()
                Button(text("Recall", "找回"), action: companion.resetYarn)
                    .disabled(!companion.yarnEnabled || !companion.running)
                    .help(text("Bring the yarn back to this display.", "将毛线球放回当前屏幕右下方。"))
                Toggle(text("Yarn ball", "毛线球"), isOn: $companion.yarnEnabled).labelsHidden()
            }
            Divider()
            option(text("Sound effects", "互动音效"), icon: companion.audible ? "speaker.wave.2" : "speaker.slash", value: $companion.audible)
                .help(text("You can still preview a meow when muted.", "关闭后仍可手动试听猫叫。"))
            Divider()
            option(text("Open at login", "登录时启动"), icon: "power",
                   value: Binding(get: { companion.loginEnabled }, set: companion.setLogin))
        }
        .toggleStyle(.switch).controlSize(.small).padding(13)
        .background(paper, in: RoundedRectangle(cornerRadius: 14))
    }

    /// 用同一组可访问性名称展示图标、文字和开关。
    private func option(_ title: String, icon: String, value: Binding<Bool>) -> some View {
        // 将操作绑定交还给会话模型，由模型决定是否允许切换。
        HStack {
            Label(title, systemImage: icon)
            Spacer()
            Toggle(title, isOn: value).labelsHidden()
        }
    }

    /// 在原作者信息和桌面移植信息之间明确区分作品来源与维护职责。
    private var credits: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 10) {
                Image(nsImage: NSApp.applicationIconImage).resizable().frame(width: 68, height: 68)
                    .accessibilityHidden(true)
                VStack(alignment: .leading, spacing: 4) {
                    Text("Cat Cursor").font(.title.bold())
                    Text(text("Desktop edition", "桌面版") + " · " +
                         (Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? ""))
                        .font(.caption).foregroundStyle(.secondary)
                }
            }
            VStack(alignment: .leading, spacing: 11) {
                Text(text("Original creator", "原作者")).font(.caption).foregroundStyle(.secondary)
                creditLink("@bitan_builds", "https://x.com/bitan_builds", icon: "person.crop.circle")
                Text(text("The original web experience, cat artwork, animations and sounds are by @bitan_builds. Used with permission.",
                          "原版网页、猫咪造型、动作与音效由 @bitan_builds 创作。桌面版已获授权使用。"))
                    .font(.callout).fixedSize(horizontal: false, vertical: true)
                Divider()
                creditLink(text("Original post on X", "在 X 查看原帖"),
                           "https://x.com/bitan_builds/status/2136065279038029899", icon: "quote.bubble")
                creditLink(text("Play the web version", "体验原版网页"), "https://cat-cursor-xi.vercel.app/#play", icon: "globe")
            }.padding(14).background(paper, in: RoundedRectangle(cornerRadius: 14))
            VStack(alignment: .leading, spacing: 9) {
                Text(text("Desktop adaptation", "桌面移植")).font(.caption).foregroundStyle(.secondary)
                creditLink("cxyax / cat-cursor-desktop", "https://github.com/cxyax/cat-cursor-desktop", icon: "chevron.left.forwardslash.chevron.right")
                Text(text("An independent native app for macOS and Windows.", "独立维护的 macOS 与 Windows 原生应用。"))
                    .font(.caption).foregroundStyle(.secondary)
            }.padding(14).background(paper, in: RoundedRectangle(cornerRadius: 14))
        }
    }

    /// 只允许在用户主动选择作品或项目链接后交给默认浏览器打开。
    @ViewBuilder private func creditLink(_ title: String, _ address: String, icon: String) -> some View {
        // 原帖和项目地址在两种语言下共用同一目标，悬停可查看完整地址。
        if let url = URL(string: address) {
            Link(destination: url) {
                HStack {
                    Label(title, systemImage: icon).fontWeight(.semibold)
                    Spacer()
                    Image(systemName: "arrow.up.right").font(.caption)
                }.contentShape(Rectangle())
            }.buttonStyle(.plain).foregroundStyle(accent).help(address)
        }
    }

    /// 当前运行状态，区分暂停、纯跟随和箭头替换。
    private var status: String {
        if !companion.running { return text("Paused", "已暂停") }
        return companion.replacing ? text("Dot · this session", "圆点定位 · 本次运行") : text("Following the pointer", "跟随系统指针")
    }

    /// 在毛色选择按钮中展示由动画内核绘制的对应角色。
    private func coatButton(_ choice: CoatChoice) -> some View {
        // 预览图仅在首次展示时渲染，之后重复使用。
        let selected = choice == companion.coat
        let swatch = choice == .midnight ? Self.black : Self.ginger
        return Button {
            companion.coat = choice
        } label: {
            ZStack(alignment: .topTrailing) {
                HStack(spacing: 0) {
                    Image(nsImage: swatch).resizable().frame(width: 124, height: 124)
                        .frame(width: 75, height: 74)
                    Text(choice.title(in: companion.language)).font(.system(size: 14, weight: .semibold))
                    Spacer(minLength: 12)
                }.frame(maxWidth: .infinity).padding(.leading, 4)
                if selected {
                    Image(systemName: "checkmark.circle.fill").foregroundStyle(accent)
                        .padding(7).accessibilityHidden(true)
                }
            }
            .background(selected ? accent.opacity(0.10) : paper, in: RoundedRectangle(cornerRadius: 14))
            .overlay(RoundedRectangle(cornerRadius: 14).stroke(selected ? accent : .clear, lineWidth: 1.5))
            .contentShape(Rectangle())
        }.buttonStyle(.plain).accessibilityLabel(choice.title(in: companion.language))
            .accessibilityAddTraits(selected ? .isSelected : [])
    }

    /// 用于黑猫选择按钮的静态坐姿。
    private static let black = preview(CCCoatBlack)
    /// 用于橘猫选择按钮的静态坐姿。
    private static let ginger = preview(CCCoatGinger)

    /// 复用桌面图像生成器，避免额外素材与实际造型不一致。
    private static func preview(_ coat: CCCoat) -> NSImage {
        // 固定睁眼帧使两种毛色便于并排比较。
        var pose = CCFrame()
        pose.artScale = 1
        pose.action = CCSit
        pose.time = 0.3
        pose.yaw = .pi * 0.75
        let size = NSSize(width: 124, height: 124)
        guard let image = SpriteSurface().image(frame: pose, coat: coat, side: 248, dot: false)
        else { return NSImage(size: size) }
        return NSImage(cgImage: image, size: size)
    }
}
