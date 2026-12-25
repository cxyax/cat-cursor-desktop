//! 菜单栏设置模块按内容自然高度布局，由外层面板处理屏幕边界，所有偏好和系统操作交给 Companion。
//! 菜单缩小、毛线球和互动音效可分别控制，试听不改变静音偏好，箭头接管须主动开启。
import SwiftUI

/// 紧凑的猫咪外观和运行控制面板。
struct ControlPanel: View {
    /// 和桌面动画共用的会话模型。
    @ObservedObject var companion: Companion
    /// 收起面板后在桌面播放呼唤动作。
    let summon: () -> Void
    /// 让同一套控件适配系统浅色与深色外观。
    @Environment(\.colorScheme) private var scheme
    /// 操作按钮、选中态和滑块的统一强调色。
    private var accent: Color { scheme == .dark ? Color(red: 1, green: 0.68, blue: 0.35) : Color(red: 0.74, green: 0.32, blue: 0.1) }
    /// 深浅模式下的分组背景。
    private var paper: Color { scheme == .dark ? .white.opacity(0.075) : .white.opacity(0.84) }

    /// 按日常使用顺序组织外观、行为和恢复操作。
    var body: some View {
        VStack(alignment: .leading, spacing: 14) {
            HStack(spacing: 9) {
                VStack(alignment: .leading, spacing: 4) {
                    Text("猫咪指针").font(.system(size: 21, weight: .bold))
                    HStack(spacing: 5) {
                        Circle().fill(companion.running ? Color.green : Color.secondary).frame(width: 6, height: 6)
                        Text(status).font(.caption).foregroundStyle(.secondary)
                    }
                }
                Spacer()
                Button(action: companion.toggleRunning) {
                    Label(companion.running ? "暂停" : "继续", systemImage: companion.running ? "pause.fill" : "play.fill")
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
                    Label("猫咪大小", systemImage: "arrow.up.left.and.arrow.down.right")
                    Spacer()
                    Text("\(Int((companion.zoom * 100).rounded()))%").monospacedDigit().foregroundStyle(.secondary)
                }
                Slider(value: $companion.zoom, in: 0.65...1.5, step: 0.05)
                    .accessibilityLabel("猫咪大小")
            }.padding(13).background(paper, in: RoundedRectangle(cornerRadius: 14))
            VStack(alignment: .leading, spacing: 11) {
                Toggle(isOn: Binding(get: { companion.replacing }, set: companion.setReplacement)) {
                    HStack(spacing: 6) {
                        Label("用圆点替换箭头", systemImage: "cursorarrow")
                        Text("实验").font(.caption2.bold()).foregroundStyle(accent)
                            .padding(.horizontal, 5).padding(.vertical, 2)
                            .background(accent.opacity(0.12), in: Capsule())
                    }
                }.disabled(!companion.running && !companion.replacing)
                Text("仅本次运行生效。按 ⌃⌥⌘K 恢复指针并暂停。")
                    .font(.caption).foregroundStyle(.secondary).fixedSize(horizontal: false, vertical: true)
                Divider()
                Toggle(isOn: $companion.compactMenus) {
                    Label("菜单内自动缩小", systemImage: "arrow.down.right.and.arrow.up.left")
                }
                .help("指针移入菜单时缩至当前大小的 58%，离开后自动恢复。")
                Divider()
                HStack(spacing: 8) {
                    Label("毛线球", systemImage: "circle.hexagongrid")
                    Spacer()
                    Button("找回", action: companion.resetYarn)
                        .disabled(!companion.yarnEnabled || !companion.running)
                        .help("将毛线球放回屏幕右下方。")
                    Toggle("毛线球", isOn: $companion.yarnEnabled).labelsHidden()
                }
                Divider()
                Toggle(isOn: $companion.audible) {
                    Label("互动音效", systemImage: companion.audible ? "speaker.wave.2" : "speaker.slash")
                }
                .help("控制自动触发的音效，关闭后仍可手动试听猫叫。")
                Divider()
                Toggle(isOn: Binding(get: { companion.loginEnabled }, set: companion.setLogin)) {
                    Label("登录时启动", systemImage: "power")
                }
            }
            .toggleStyle(.switch).controlSize(.small).padding(13)
            .background(paper, in: RoundedRectangle(cornerRadius: 14))
            Group {
                if companion.message.isEmpty {
                    Text(companion.yarnEnabled ? "轻点毛线球拍走它，按住拖动，甩手松开就能抛出。"
                         : "轻摇鼠标撒娇，快速摇动转圈，停下后打个盹。").foregroundStyle(.secondary)
                } else {
                    Text(companion.message).foregroundStyle(accent)
                }
            }.font(.caption).lineLimit(3).frame(height: 40, alignment: .topLeading)
            HStack {
                Button(action: summon) {
                    Label(companion.audible ? "叫一声" : "试听猫叫", systemImage: "waveform")
                }.disabled(!companion.running)
                Spacer()
                Button("恢复指针") { companion.setReplacement(false) }.disabled(!companion.replacing)
                Button("退出") { NSApp.terminate(nil) }.keyboardShortcut("q")
            }.controlSize(.regular)
        }
        .font(.system(size: 13, weight: .medium))
        .tint(accent).padding(18).frame(width: 348)
        .fixedSize(horizontal: false, vertical: true)
        .background(scheme == .dark ? Color(red: 0.125, green: 0.12, blue: 0.145)
                                    : Color(red: 0.974, green: 0.965, blue: 0.938))
    }

    /// 当前运行状态，区分暂停、纯跟随和箭头替换。
    private var status: String {
        if !companion.running { return "已暂停" }
        return companion.replacing ? "圆点定位 · 本次运行" : "跟随系统指针"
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
                    Text(choice.title).font(.system(size: 14, weight: .semibold))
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
        }.buttonStyle(.plain).accessibilityLabel(choice.title)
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
