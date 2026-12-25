//! macOS 应用入口负责单实例、原画资源、双语菜单栏和作者页的屏幕定位与退出清理，桌面交互委托给 Companion。
//! 作为登录用户的菜单栏应用运行，不创建 Dock 主窗口或后台守护服务。
import AppKit
import SwiftUI

/**
 * 创建菜单栏入口，并将控制面板与当前唯一的桌面猫咪会话连接。
 * @author 程序员阿鑫
 */
@main
@MainActor
final class CatApp: NSObject, NSApplicationDelegate {
    /// 保持菜单栏按钮存活直到应用退出。
    private let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.squareLength)
    /// 所有显示器共用一份设置内容，每次展开时重新计算可用区域。
    private var settings: SettingsPanel?
    /// 当前应用唯一的动画及系统光标控制器。
    private let companion = Companion()
    /// 持有原画的只读数据，确保共享内核在整个运行期间都可按需访问各帧。
    private var artwork: NSData?

    /// 启动原生事件循环，重复打开应用时只激活已经运行的实例。
    static func main() {
        // 防止多个调试进程互相改变隐藏计数。
        let app = NSApplication.shared
        if let id = Bundle.main.bundleIdentifier,
           let other = NSRunningApplication.runningApplications(withBundleIdentifier: id)
            .first(where: { $0.processIdentifier != ProcessInfo.processInfo.processIdentifier }) {
            other.activate(options: [])
            return
        }
        let delegate = CatApp()
        app.setActivationPolicy(.accessory)
        app.delegate = delegate
        withExtendedLifetime(delegate) { app.run() }
    }

    /// 安装菜单栏图标、控制面板和可跨应用工作的鼠标观察。
    func applicationDidFinishLaunching(_ notification: Notification) {
        // 在创建预览和观察鼠标前绑定原画，载入失败时不尝试隐藏系统箭头。
        guard let url = Bundle.main.url(forResource: "Cats", withExtension: "catpack"),
              let data = try? NSData(contentsOf: url, options: .mappedIfSafe),
              cc_open_art(data.bytes, data.length) else {
            let alert = NSAlert()
            alert.messageText = companion.language.text("Could not load cat artwork", "无法加载猫咪素材")
            alert.informativeText = companion.language.text("Check Cats.catpack in the app resources. Your pointer is unchanged.",
                                                            "请检查应用资源中的 Cats.catpack。系统指针未更改。")
            alert.runModal()
            NSApp.terminate(nil)
            return
        }
        artwork = data
        // 菜单栏既是设置入口也是随时可用的退出入口。
        guard let button = item.button else {
            NSApp.terminate(nil)
            return
        }
        if let icon = NSApp.applicationIconImage?.copy() as? NSImage {
            // 复用作者黑猫头像的小尺寸图标，保留眼睛与耳朵的辨识度。
            icon.size = NSSize(width: 20, height: 20)
            button.image = icon
        }
        updateStatusTitle()
        button.target = self
        button.action = #selector(togglePanel)
        button.sendAction(on: [.leftMouseUp, .rightMouseUp])
        let controls = ControlPanel(companion: companion, layoutChanged: { [weak self] in
            // SwiftUI 提交新文字与内容后，再按当前屏幕重新测量页面。
            DispatchQueue.main.async {
                self?.updateStatusTitle()
                self?.settings?.refit()
            }
        }) { [weak self] in
            self?.settings?.orderOut(nil)
            DispatchQueue.main.asyncAfter(deadline: .now() + 0.2) { self?.companion.call() }
        }
        settings = SettingsPanel(controls: controls)
        companion.controlsFrame = { [weak self] in
            guard let panel = self?.settings, panel.isVisible else { return nil }
            return panel.frame.insetBy(dx: -12, dy: -12)
        }
        companion.start()
        // 仅首次展示使用说明，之后登录启动不弹窗。
        if !UserDefaults.standard.bool(forKey: "introduced") {
            UserDefaults.standard.set(true, forKey: "introduced")
            DispatchQueue.main.async { [weak self] in self?.openPanel() }
        }
    }

    /// 让菜单栏图标、备用文字和辅助功能名称随语言选择立即切换。
    private func updateStatusTitle() {
        // 图标仍然复用当前窗口的本地资源。
        guard let button = item.button else { return }
        let title = companion.language.text("Cat Cursor", "猫咪指针")
        button.toolTip = title
        button.image?.accessibilityDescription = title
        if button.image == nil { button.title = companion.language.text("Cat", "猫") }
    }

    /// 点击菜单栏时在按钮下方展开或收起设置。
    @objc private func togglePanel() {
        // 多屏上的菜单栏按钮可能共享同一窗口，用点击点确认实际屏幕。
        if settings?.isVisible == true {
            settings?.orderOut(nil)
            return
        }
        openPanel(at: NSEvent.mouseLocation)
    }

    /// 首次启动和从访达唤起时使用状态项自身的位置。
    private func openPanel(at click: NSPoint? = nil) {
        // 每次展开前同步外部修改过的登录项状态。
        guard let button = item.button else { return }
        companion.refreshLogin()
        settings?.show(below: button, click: click)
    }

    /// 屏幕拔插或分辨率改变后撤下失去原锚点的面板。
    func applicationDidChangeScreenParameters(_ notification: Notification) {
        // 下次打开时重新读取菜单栏高度和当前工作区。
        settings?.orderOut(nil)
    }

    /// 从访达再次打开时找回设置面板。
    func applicationShouldHandleReopen(_ sender: NSApplication, hasVisibleWindows flag: Bool) -> Bool {
        // 伴随面板的可见性不代表设置已经展开。
        if settings?.isVisible != true { openPanel() }
        return false
    }

    /// 退出前停止显示并归还本进程持有的所有光标状态。
    func applicationWillTerminate(_ notification: Notification) {
        // 先释放光标，再移除菜单栏按钮。
        companion.shutDown()
        settings?.orderOut(nil)
        NSStatusBar.system.removeStatusItem(item)
    }
}

/**
 * 在菜单栏下方展示设置，按所在显示器的可用高度提供滚动区域。
 * @author 程序员阿鑫
 */
@MainActor
private final class SettingsPanel: NSPanel {
    /// 保留所有控件的自然高度，避免小屏上压缩或截断内容。
    private let document: NSHostingView<ControlPanel>
    /// 仅在面板放不下全部控件时提供滚动。
    private let scroll = NSScrollView()
    /// 仅在面板可见时监听其他应用和本应用桌面玩具的点击。
    private var clickMonitors: [Any] = []
    /// 面板与菜单栏、Dock 和屏幕边缘之间的安全间距。
    private let gap: CGFloat = 10
    /// 允许键盘操作设置和按 Escape 收起。
    override var canBecomeKey: Bool { true }
    /// 设置面板不作为应用主窗口。
    override var canBecomeMain: Bool { false }

    /// 复用原有 SwiftUI 设置内容，不抢占前台应用的激活状态。
    init(controls: ControlPanel) {
        // 窗口边框不额外占用菜单栏下方的空间。
        let host = NSHostingView(rootView: controls)
        document = host
        super.init(contentRect: NSRect(origin: .zero, size: host.fittingSize),
                   styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        isReleasedWhenClosed = false
        isMovable = false
        isOpaque = false
        backgroundColor = .clear
        hasShadow = true
        hidesOnDeactivate = false
        level = .popUpMenu
        collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .ignoresCycle]
        scroll.drawsBackground = false
        scroll.scrollerStyle = .overlay
        scroll.autohidesScrollers = true
        scroll.hasVerticalScroller = true
        scroll.wantsLayer = true
        scroll.layer?.cornerRadius = 17
        scroll.layer?.masksToBounds = true
        scroll.documentView = document
        contentView = scroll
    }

    /// 用屏幕绝对坐标对齐状态项，并在 Dock、刘海和屏幕边缘内保留间距。
    func show(below button: NSStatusBarButton, click: NSPoint?) {
        // 点击副屏状态项时，主屏按钮的几何信息不能用来定位副屏面板。
        let clicked = click.flatMap { point in NSScreen.screens.first { NSMouseInRect(point, $0.frame, false) } }
        guard let screen = clicked ?? button.window?.screen ?? NSScreen.screens.first else { return }
        let anchor = button.window?.convertToScreen(button.convert(button.bounds, to: nil))
        let localAnchor = anchor.flatMap { screen.frame.intersects($0) ? $0 : nil }
        let visible = screen.visibleFrame
        let barBottom = screen.frame.maxY - max(NSStatusBar.system.thickness, screen.safeAreaInsets.top)
        let top = min(visible.maxY, barBottom, localAnchor?.minY ?? barBottom) - gap
        let center = localAnchor?.midX ?? click?.x ?? visible.midX
        guard fit(in: visible, top: top, center: center) else { return }
        makeKeyAndOrderFront(nil)
        observeOutsideClicks()
    }

    /// 切换设置、作者页或语言时固定原来的上边缘，重新适应内容高度。
    func refit() {
        // 继续使用打开面板的显示器，避免鼠标移至其他屏幕后发生跳屏。
        guard isVisible, let screen else { return }
        _ = fit(in: screen.visibleFrame, top: frame.maxY, center: frame.midX)
    }

    /// 将当前页面限制在指定工作区内，并把滚动位置重置到页首。
    private func fit(in visible: NSRect, top: CGFloat, center: CGFloat) -> Bool {
        // 先确定内容的自然尺寸，再限制可见窗口。
        let available = top - visible.minY - gap
        guard available > 0, visible.width > 2 * gap else { return false }
        let natural = document.fittingSize
        let width = min(ceil(natural.width), visible.width - 2 * gap)
        let height = min(ceil(natural.height), floor(available))
        let left = min(visible.maxX - width - gap, max(visible.minX + gap, floor(center - width / 2)))
        scroll.hasHorizontalScroller = width < natural.width
        document.setFrameSize(natural)
        setFrame(NSRect(x: left, y: top - height, width: width, height: height), display: true)
        scroll.layoutSubtreeIfNeeded()
        let start = document.isFlipped ? 0 : max(0, natural.height - scroll.contentSize.height)
        scroll.contentView.scroll(to: NSPoint(x: 0, y: start))
        scroll.reflectScrolledClipView(scroll.contentView)
        return true
    }

    /// 点击其他应用或毛线球时收起设置，菜单栏按钮仍由原来的开关动作处理。
    private func observeOutsideClicks() {
        // 同一份监听只在本次展开期间存在，不吞掉原窗口的点击和拖动。
        guard clickMonitors.isEmpty else { return }
        let mask: NSEvent.EventTypeMask = [.leftMouseDown, .rightMouseDown, .otherMouseDown]
        if let global = NSEvent.addGlobalMonitorForEvents(matching: mask, handler: { [weak self] _ in
            self?.orderOut(nil)
        }) { clickMonitors.append(global) }
        if let local = NSEvent.addLocalMonitorForEvents(matching: mask, handler: { [weak self] event in
            if event.window is SpritePanel { self?.orderOut(nil) }
            return event
        }) { clickMonitors.append(local) }
    }

    /// 收起设置时立即释放临时鼠标监听。
    override func orderOut(_ sender: Any?) {
        // 多次收起和应用退出共用清理路径。
        for monitor in clickMonitors { NSEvent.removeMonitor(monitor) }
        clickMonitors.removeAll()
        super.orderOut(sender)
    }

    /// 支持通过 Escape 退出当前设置。
    override func cancelOperation(_ sender: Any?) {
        // 保留面板以便下次展开。
        orderOut(sender)
    }
}
