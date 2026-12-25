//! 桌面伴随模块串联 AppKit 只读鼠标观察、显示器刷新、光标会话与共享猫咪内核。
//! 界面线程协调菜单避让、跨屏毛线球和水波窗口，并按用户选择的语言提供会话反馈。
import AppKit
import Combine
import QuartzCore
import ServiceManagement

/// 菜单栏面板的显示语言，使用独立的应用偏好，不更改系统语言。
enum InterfaceLanguage: String, CaseIterable {
    /// 首次安装及无法识别旧偏好时使用英文。
    case english = "en"
    /// 面板、帮助与操作反馈使用简体中文。
    case simplifiedChinese = "zh-Hans"

    /// 在任何界面语言下都能辨认的语言名称。
    var title: String { self == .english ? "English" : "简体中文" }

    /// 按同一份偏好选择原生控件、悬浮提示和系统通知中的文本。
    func text(_ english: String, _ chinese: String) -> String {
        // 切换时立即使用新语言，无需重建桌面会话。
        self == .english ? english : chinese
    }
}

/// 保留操作结果本身，使已显示的提示也能随设置切换语言。
private enum CompanionNotice {
    /// 本地音频播放失败。
    case audioFailed
    /// 系统未能写入登录项，附带系统返回的错误说明。
    case loginFailed(String)
    /// 系统仍在等待用户允许登录项。
    case loginApproval
    /// 无法安全接管当前指针。
    case replacementUnavailable
    /// 恢复请求尚未生效。
    case restoreFailed
    /// 当前系统未提供光标类型。
    case cursorUnavailable
    /// 猫咪面板未能显示。
    case renderFailed
    /// 系统拒绝在后台隐藏箭头。
    case hideDenied
}

/// 菜单栏可切换的两种毛色。
enum CoatChoice: String, CaseIterable {
    /// 黑色短毛猫。
    case midnight
    /// 橘色虎斑猫。
    case marmalade

    /// 将用户的毛色选择转换为共享内核的绘制类型。
    var pigment: CCCoat { self == .midnight ? CCCoatBlack : CCCoatGinger }
    /// 按面板语言提供毛色按钮和辅助功能共用的名称。
    func title(in language: InterfaceLanguage) -> String {
        // 不改变已经持久化的毛色标识。
        self == .midnight ? language.text("Black", "黑猫") : language.text("Ginger", "橘猫")
    }
}

/// 暂时停止观察鼠标的系统原因，屏幕唤醒与会话激活必须分别匹配。
private enum Suspension {
    /// 所有屏幕已进入休眠。
    case displays
    /// 当前用户已退出活动会话。
    case session
}

/// 由原生紧急热键触发的会话还原请求。
private let restoreNotification = Notification.Name("CatCursor.restorePointer")

/**
 * 管理桌面猫的生命周期，按屏幕节奏绘制，空闲后交给低频定时器。
 * @author 程序员阿鑫
 */
@MainActor
final class Companion: NSObject, ObservableObject {
    /// 用户是否希望猫咪在桌面显示。
    @Published private(set) var running = true
    /// 是否已成功开启本次会话的实验性箭头替换。
    @Published private(set) var replacing = false
    /// 应用语言在退出后保留，首次启动默认使用英文。
    @Published var language = InterfaceLanguage(rawValue: UserDefaults.standard.string(forKey: "language") ?? "") ?? .english {
        didSet {
            // 仅保存本应用的选择，保留系统及其他应用的语言偏好。
            UserDefaults.standard.set(language.rawValue, forKey: "language")
        }
    }
    /// 最近一次需要告知用户的操作结果。
    @Published private var notice: CompanionNotice?
    /// 根据当前语言呈现登录项、声音和指针恢复反馈。
    var message: String {
        // 系统原始错误说明保留原文，方便用户对照系统设置排查。
        let text = language.text
        switch notice {
        case .audioFailed: return text("Audio playback failed. Check your sound output.", "音效未能播放，请检查系统声音输出设备。")
        case .loginFailed(let reason): return text("Login settings unchanged. ", "登录项未更改，") + reason
        case .loginApproval: return text("Allow Cat Cursor in System Settings → Login Items & Extensions.", "请在系统设置的“登录项与扩展”中允许猫咪启动。")
        case .replacementUnavailable: return text("The pointer or rescue shortcut is unavailable. Keeping the system pointer.", "当前系统无法识别箭头或恢复快捷键已被占用，保留原指针。")
        case .restoreFailed: return text("Could not restore the pointer. Press ⌃⌥⌘K again or quit.", "系统暂未恢复箭头，请再次按 ⌃⌥⌘K 或退出应用。")
        case .cursorUnavailable: return text("Cursor type unavailable. Following the system pointer.", "系统未返回光标类型，已恢复普通跟随。")
        case .renderFailed: return text("The overlay could not be shown. Pointer replacement stopped.", "透明面板无法显示，已停止替换。")
        case .hideDenied: return text("macOS declined to hide the arrow. Following the system pointer.", "系统未允许后台隐藏箭头，已恢复普通跟随。")
        case nil: return ""
        }
    }
    /// 登录项是否已在系统中生效。
    @Published private(set) var loginEnabled = SMAppService.mainApp.status == .enabled
    /// 用户上次选择的猫咪外观。
    @Published var coat = CoatChoice(rawValue: UserDefaults.standard.string(forKey: "coat") ?? "") ?? .midnight {
        didSet {
            // 下次启动仍使用同一种毛色。
            UserDefaults.standard.set(coat.rawValue, forKey: "coat")
            wake()
        }
    }
    /// 单独调节猫咪尺寸，不更改系统鼠标的速度或大小。
    @Published var zoom = min(1.5, max(0.65, UserDefaults.standard.object(forKey: "zoom") as? Double ?? 1)) {
        didSet {
            // 尺寸变化后重新定位，不把缩放产生的坐标差当作甩动。
            UserDefaults.standard.set(zoom, forKey: "zoom")
            state = CCState()
            updateYarnScreens()
            wake()
        }
    }
    /// 未设置时启用互动音效，保留用户明确选择的静音状态。
    @Published var audible = UserDefaults.standard.object(forKey: "sound") as? Bool ?? true {
        didSet {
            // 开启时用一声轻叫确认，关闭时停止当前音效。
            UserDefaults.standard.set(audible, forKey: "sound")
            if !audible { audio.silence() }
            else if active && !oldValue { audio.play(CCSoftMeowSound) }
        }
    }
    /// 默认在系统菜单上缩小，关闭后不再查询其他窗口的层级。
    @Published var compactMenus = UserDefaults.standard.object(forKey: "compactMenus") as? Bool ?? true {
        didSet {
            // 开关切换不改用户设置的常规猫咪大小。
            UserDefaults.standard.set(compactMenus, forKey: "compactMenus")
            menuProbe = MenuProbe()
            wake()
        }
    }
    /// 默认展示毛线球，关闭后归还整块桌面的鼠标命中区域。
    @Published var yarnEnabled = UserDefaults.standard.object(forKey: "yarn") as? Bool ?? true {
        didSet {
            // 再次开启时从当前屏幕的默认摆放位置开始。
            UserDefaults.standard.set(yarnEnabled, forKey: "yarn")
            resetYarn()
            wake()
        }
    }
    /// 记录当前鼠标命中窗口的菜单层级，避免每帧扫描窗口列表。
    private var menuProbe = MenuProbe()
    /// 面板矩形由菜单栏宿主提供，操作设置时不遮挡控件。
    var controlsFrame: (() -> NSRect?)?
    /// 猫咪显示面板。
    private let panel = SpritePanel()
    /// 可单独抓取的悬浮玩具，不改变猫咪面板的鼠标穿透策略。
    private let yarnPanel = SpritePanel(role: .yarn)
    /// 与猫咪所在屏幕无关的毛线球运动与抓取记忆。
    private var yarn = CCYarn()
    /// 按需要首次创建并循环使用的独立波纹面板。
    private var ripples = [Int: SpritePanel]()
    /// 本地动作音效和音量观察。
    private let audio = CompanionAudio()
    /// 当前动画的关节和动作记忆。
    private var state = CCState()
    /// 下一帧将消费的按键、滚动和呼唤。
    private var pending = CCInput()
    /// 桌面处于暂时不可用状态的原因。
    private var suspensions: Set<Suspension> = []
    /// 目标显示器的刷新同步源。
    private var link: CADisplayLink?
    /// 降频时替代显示同步的时钟。
    private var idleTimer: Timer?
    /// 当前静止帧率，零表示随屏幕刷新。
    private var rate = 0
    /// 当前承载猫咪的屏幕。
    private var display: NSScreen?
    /// 当前屏幕列表，显示器重新配置时才更新。
    private var screens = NSScreen.screens
    /// 与屏幕列表一一对应的桌面几何，缩放或布局变化时才重新计算。
    private var yarnScreens: [CCYarnScreen] = []
    /// 全局和应用内观察令牌。
    private var monitors: [Any] = []
    /// 当前是否持有一次系统光标隐藏。
    private var hidden = false
    /// 缓存系统箭头类型检查，避免每帧读取系统光标图像。
    private var arrow = false
    /// 下一次重新判断光标用途的时间。
    private var inspectAfter = 0.0
    /// 当前是否允许渲染和接收交互。
    private var active: Bool { running && suspensions.isEmpty }

    /// 绑定系统状态变化并启动桌面跟随。
    func start() {
        // 屏幕变化、空间切换和用户注销均有独立的恢复路径。
        let center = NSWorkspace.shared.notificationCenter
        for name in [NSWorkspace.screensDidSleepNotification, NSWorkspace.screensDidWakeNotification,
                     NSWorkspace.sessionDidResignActiveNotification, NSWorkspace.sessionDidBecomeActiveNotification] {
            center.addObserver(self, selector: #selector(sessionChanged(_:)), name: name, object: nil)
        }
        center.addObserver(self, selector: #selector(spaceChanged(_:)), name: NSWorkspace.activeSpaceDidChangeNotification, object: nil)
        NotificationCenter.default.addObserver(self, selector: #selector(screensChanged(_:)),
            name: NSApplication.didChangeScreenParametersNotification, object: nil)
        NotificationCenter.default.addObserver(self, selector: #selector(emergency(_:)),
            name: restoreNotification, object: nil)
        audio.onVolume = { [weak self] in self?.call(CCCallVolume) }
        audio.onFailure = { [weak self] in
            self?.notice = .audioFailed
        }
        resume()
    }

    /// 卸载所有观察和时钟，保证退出流程不再产生新帧。
    func shutDown() {
        // 先阻止新的系统事件再释放面板。
        NSWorkspace.shared.notificationCenter.removeObserver(self)
        NotificationCenter.default.removeObserver(self)
        running = false
        suspend()
    }

    /// 用户手动暂停时归还箭头，再次启动恢复为跟随模式。
    func toggleRunning() {
        // 主动暂停不影响下次启动的默认行为。
        running.toggle()
        if active { resume() } else { suspend() }
    }

    /// 找回滚到边缘的毛线球，下一帧在当前屏幕的默认位置出现。
    func resetYarn() {
        // 清理抓取和惯性，避免旧位置继续占用鼠标。
        yarnPanel.ignoresMouseEvents = true
        if yarnPanel.isVisible { yarnPanel.orderOut(nil) }
        yarn = CCYarn()
    }

    /// 让猫咪张嘴回应，手动试听直接播放，调音回应交给自动音效开关。
    func call(_ source: CCCall = CCCallPreview) {
        // 试听不依赖指针是否在可绘制区域内，也不永久修改静音偏好。
        guard active else { return }
        if source == CCCallPreview { audio.play(CCMeowSound) }
        if pending.call != CCCallPreview { pending.call = source }
        wake()
    }

    /// 通过系统登录项服务保存自启动意愿，提示需要额外确认的情况。
    func setLogin(_ enable: Bool) {
        // 不修改登录项之外的系统偏好。
        notice = nil
        do {
            if enable { try SMAppService.mainApp.register() }
            else { try SMAppService.mainApp.unregister() }
        } catch {
            notice = .loginFailed(error.localizedDescription)
        }
        refreshLogin()
    }

    /// 从系统同步登录权限，返回应用时能够反映用户在系统设置中的选择。
    func refreshLogin() {
        // 系统可能要求用户在登录项设置中允许应用。
        let status = SMAppService.mainApp.status
        loginEnabled = status == .enabled
        if status == .requiresApproval { notice = .loginApproval }
        else if case .loginApproval = notice { notice = nil }
    }

    /// 用户显式开启实验模式，原生能力不可用时保持跟随。
    func setReplacement(_ enable: Bool) {
        // 恢复操作永远可用，即使面板已经暂停。
        notice = nil
        guard enable else {
            restore()
            wake()
            return
        }
        guard active, NSCursor.currentSystem != nil, cc_mac_arm({
            DispatchQueue.main.async {
                NotificationCenter.default.post(name: restoreNotification, object: nil)
            }
        }) else {
            notice = .replacementUnavailable
            return
        }
        replacing = true
        inspectAfter = 0
        wake()
    }

    /// 清理后台控制属性，异常时保留快捷键供再次恢复。
    private func restore() {
        // 仅在归还成功后更新设置开关。
        guard cc_mac_disarm() else {
            notice = .restoreFailed
            return
        }
        hidden = false
        arrow = false
        replacing = false
    }

    /// 随时响应紧急组合键，恢复系统指针并移走悬浮窗。
    @objc private func emergency(_ notification: Notification) {
        // 即使动画尚未刷新，恢复路径也不依赖下一帧。
        running = false
        suspend()
    }

    /// 分别跟踪休眠和会话切换，避免后台意外重启。
    @objc private func sessionChanged(_ notification: Notification) {
        // 只在实际活动状态发生变化时维护监听与时钟。
        let wasActive = active
        switch notification.name {
        case NSWorkspace.screensDidSleepNotification: suspensions.insert(.displays)
        case NSWorkspace.screensDidWakeNotification: suspensions.remove(.displays)
        case NSWorkspace.sessionDidResignActiveNotification: suspensions.insert(.session)
        case NSWorkspace.sessionDidBecomeActiveNotification: suspensions.remove(.session)
        default: return
        }
        guard active != wasActive else { return }
        if active { resume() } else { suspend() }
    }

    /// 切换空间时先释放一次隐藏，再依据新应用的指针类型判断。
    @objc private func spaceChanged(_ notification: Notification) {
        // 不把别的应用已隐藏的光标错误地显示出来。
        releaseArrow()
        inspectAfter = 0
        menuProbe = MenuProbe()
        wake()
    }

    /// 拔插显示器或更改缩放后重建目标屏幕的刷新源。
    @objc private func screensChanged(_ notification: Notification) {
        // 清理旧显示器的坐标与时钟。
        screens = NSScreen.screens
        updateYarnScreens()
        display = nil
        releaseArrow()
        if active { render() }
    }
}

/// 输入与调度部分只观察鼠标。活动时逐帧读取最新位置，休息时由下一次输入唤醒。
private extension Companion {
    /// 用 AppKit 的全局点坐标描述每块屏幕，像素密度由各自的绘制面板处理。
    func updateYarnScreens() {
        // 统一翻转纵轴，保留位于主屏左侧或上方的显示器的真实相对位置。
        let number = NSDeviceDescriptionKey("NSScreenNumber")
        yarnScreens = screens.enumerated().map { index, screen in
            let id = (screen.deviceDescription[number] as? NSNumber)?.uint64Value
            let frame = screen.frame
            return CCYarnScreen(identifier: id ?? (UInt64.max - UInt64(index)),
                                left: frame.minX, top: -frame.maxY,
                                width: frame.width, height: frame.height, scale: zoom)
        }
    }

    /// 同时接收其他应用和本应用的鼠标事件，始终向原窗口返回原事件。
    func resume() {
        // 不使用会拦截输入的事件抽头，也不需要全局键盘监听。
        guard active, monitors.isEmpty else { return }
        screens = NSScreen.screens
        updateYarnScreens()
        let mask: NSEvent.EventTypeMask = [.mouseMoved, .leftMouseDown, .rightMouseDown, .otherMouseDown,
                                         .leftMouseDragged, .rightMouseDragged, .scrollWheel]
        if let global = NSEvent.addGlobalMonitorForEvents(matching: mask, handler: { [weak self] event in
            self?.observe(event)
        }) { monitors.append(global) }
        if let local = NSEvent.addLocalMonitorForEvents(matching: mask, handler: { [weak self] event in
            self?.observe(event)
            return event
        }) { monitors.append(local) }
        audio.start()
        render()
    }

    /// 取消事件和刷新源，清除残留动作并归还光标。
    func suspend() {
        // 暂停期间不轮询鼠标、不播放音效。
        restore()
        for monitor in monitors { NSEvent.removeMonitor(monitor) }
        monitors.removeAll()
        audio.stop()
        link?.invalidate()
        link = nil
        idleTimer?.invalidate()
        idleTimer = nil
        rate = 0
        display = nil
        pending = CCInput()
        state = CCState()
        menuProbe = MenuProbe()
        hideEffects()
        if !hidden { panel.orderOut(nil) }
    }

    /// 聚合短按和滚轮脉冲，高频移动只负责唤醒已降频的显示源。
    func observe(_ event: NSEvent) {
        // 按键状态在显示帧中再次采样，覆盖按住拖拽的情况。
        switch event.type {
        case .leftMouseDown:
            let key = event.modifierFlags.contains(.control) ? CCButtonRight : CCButtonLeft
            pending.pressed |= UInt32(key.rawValue)
        case .rightMouseDown: pending.pressed |= UInt32(CCButtonRight.rawValue)
        case .otherMouseDown where event.buttonNumber == 2: pending.pressed |= UInt32(CCButtonMiddle.rawValue)
        case .scrollWheel:
            let delta = abs(event.scrollingDeltaY) >= abs(event.scrollingDeltaX)
                ? event.scrollingDeltaY : event.scrollingDeltaX
            pending.scroll += delta / (event.hasPreciseScrollingDeltas ? 26 : 1)
        default: break
        }
        wake()
    }

    /// 一次输入即可唤醒睡眠中的低频时钟，不等待下一次休眠定时器。
    func wake() {
        // 移动期间由显示器合并输入，不为每个鼠标事件单独绘制。
        guard active, rate != 0 else { return }
        // 指针仍在设置控件或全屏应用内时保留低频时钟，避免每条移动消息都重建定时器。
        if rate == 8 && (controlsFrame?()?.contains(NSEvent.mouseLocation) == true || !cc_mac_visible()) {
            pending = CCInput()
            return
        }
        schedule(0)
        render()
    }

    /// 在显示器同步与低频节能模式之间切换。
    func schedule(_ fps: Int) {
        // 只在节奏变化时替换时钟，避免反复创建定时器。
        guard rate != fps else { return }
        rate = fps
        idleTimer?.invalidate()
        idleTimer = nil
        link?.isPaused = fps > 0
        guard fps > 0 else { return }
        let timer = Timer(timeInterval: 1.0 / Double(fps), target: self,
                          selector: #selector(idleTick(_:)), userInfo: nil, repeats: true)
        timer.tolerance = 0.06 / Double(fps)
        RunLoop.main.add(timer, forMode: .common)
        idleTimer = timer
    }

    /// 静止或睡眠时更新低频呼吸、尾巴和眼睛。
    @objc func idleTick(_ timer: Timer) {
        // 旧时钟可能已经在同一轮事件处理中被撤销。
        if timer === idleTimer { render() }
    }

    /// 用显示器回调驱动跟随，跨屏后忽略旧回调。
    @objc func refresh(_ sender: CADisplayLink) {
        // 每个显示周期最多绘制一帧。
        if sender === link && rate == 0 { render() }
    }

    /// 切换猫咪的刷新源，保留连续拖动手势以及独立的毛线球窗口。
    func attach(to screen: NSScreen) {
        // 避免把不同缩放比例的两个屏幕坐标相减。
        link?.invalidate()
        idleTimer?.invalidate()
        idleTimer = nil
        display = screen
        rate = 0
        state.ready = false
        menuProbe = MenuProbe()
        let driver = screen.displayLink(target: self, selector: #selector(refresh(_:)))
        let maximum = Float(screen.maximumFramesPerSecond > 0 ? screen.maximumFramesPerSecond : 60)
        driver.preferredFrameRateRange = CAFrameRateRange(minimum: min(60, maximum),
                                                         maximum: maximum, preferred: maximum)
        driver.add(to: .main, forMode: .common)
        link = driver
    }

    /// 暂时放回系统箭头，保留用户开启的会话设置。
    func releaseArrow() {
        // 一次成功隐藏只匹配一次显示操作。
        guard hidden else { return }
        if cc_mac_show() { hidden = false } else { restore() }
    }

    /// 判断当前应用是否正在使用普通箭头，文本、缩放和链接光标保持原样。
    func canReplace(at now: Double) -> Bool {
        // 比较系统箭头的热点和逻辑尺寸，无法识别时优先保留系统光标。
        guard replacing else { return false }
        if now < inspectAfter { return arrow }
        inspectAfter = now + 1.0 / 30
        guard let current = NSCursor.currentSystem else {
            restore()
            notice = .cursorUnavailable
            return false
        }
        let normal = NSCursor.arrow
        arrow = current.hotSpot == normal.hotSpot && current.image.size == normal.image.size
        return arrow
    }

    /// 进入设置面板、隐藏指针的应用或临时无屏幕时收起猫咪。
    func waitForPointer() {
        // 保留低频观察，在游戏或演示结束时自动恢复。
        releaseArrow()
        if !hidden && panel.isVisible { panel.orderOut(nil) }
        hideEffects()
        pending = CCInput()
        state = CCState()
        schedule(8)
    }

    /// 暂停和进入不可绘制区域时撤下玩具和所有波纹，避免留下空白命中区。
    func hideEffects() {
        // 进入设置面板后保留球的位置，取消尚未结束的拖动。
        if yarnPanel.isVisible { yarnPanel.orderOut(nil) }
        yarnPanel.ignoresMouseEvents = true
        yarn.grip = CCYarnFree
        yarn.pending = CCImpact()
        for panel in ripples.values where panel.isVisible { panel.orderOut(nil) }
    }

    /// 同步毛线球和落爪波纹，屏幕上最多保留有限个独立透明小窗。
    func showEffects(on screen: NSScreen, at now: Double) {
        // 球体可在猫咪离开后继续留在原屏，也可通过惯性先进入另一块屏幕。
        if yarnEnabled, yarn.ready, screens.indices.contains(yarn.screenIndex) {
            let owner = screens[yarn.screenIndex]
            yarnPanel.presentYarn(&yarn, on: owner, zoom: zoom)
        }
        // 水波在鼠标移走后仍按原来的计时和位置扩散。
        for index in 0..<Int(CC_RIPPLE_COUNT) {
            var hit = CCImpact()
            if cc_ripple_at(&state, Int32(index), &hit) {
                let layer = ripples[index] ?? SpritePanel(role: .ripple)
                ripples[index] = layer
                layer.presentRipple(hit, now: now, on: screen, zoom: zoom)
            } else if let layer = ripples[index], layer.isVisible {
                layer.orderOut(nil)
            }
        }
    }

    /// 将实际点击位置和相对运动分开提交给共享内核，再显示原生面板。
    func render() {
        // 鼠标输入保留在猫咪所在的局部坐标系，毛线球通过屏幕列表单独换算。
        guard active else { return }
        let mouse = NSEvent.mouseLocation
        guard let index = screens.firstIndex(where: { NSMouseInRect(mouse, $0.frame, false) }) else {
            waitForPointer()
            return
        }
        let screen = screens[index]
        if display !== screen { attach(to: screen) }
        if controlsFrame?()?.contains(mouse) == true || (!hidden && !cc_mac_visible()) {
            waitForPointer()
            return
        }
        var input = pending
        pending = CCInput()
        input.now = ProcessInfo.processInfo.systemUptime
        input.x = (mouse.x - screen.frame.minX) / zoom
        input.y = (screen.frame.maxY - mouse.y) / zoom
        input.width = screen.frame.width / zoom
        input.height = screen.frame.height / zoom
        input.held = UInt32(NSEvent.pressedMouseButtons & 7)
        if input.held & UInt32(CCButtonLeft.rawValue) != 0 && NSEvent.modifierFlags.contains(.control) {
            input.held = UInt32(CCButtonRight.rawValue)
        }
        input.reducedMotion = NSWorkspace.shared.accessibilityDisplayShouldReduceMotion
        input.overMenu = compactMenus && menuProbe.contains(mouse, on: screen, input: input)
        var pose = cc_step(&state, input)
        if yarnEnabled {
            yarnScreens.withUnsafeBufferPointer { layout in
                cc_yarn_step(&yarn, input, &pose, layout.baseAddress, layout.count, index)
            }
        }
        let dot = canReplace(at: input.now)
        if !dot { releaseArrow() }
        guard panel.present(pose, on: screen, mouse: mouse, zoom: zoom, coat: coat.pigment, dot: dot) else {
            restore()
            notice = .renderFailed
            waitForPointer()
            return
        }
        showEffects(on: screen, at: input.now)
        // 首帧渲染成功后再隐藏箭头，系统拒绝时自动回到兼容模式。
        if dot {
            hidden = cc_mac_hide()
            if !hidden {
                restore()
                notice = .hideDenied
            }
        }
        if audible && pose.sound != CCSilent { audio.play(pose.sound) }
        schedule(Int(pose.idleFPS))
    }
}

/// 在系统菜单和子菜单之间追踪指针，只读取单个命中窗口的层级。
@MainActor
private struct MenuProbe {
    /// 最近命中的窗口，鼠标穿透的桌面猫咪不参与命中。
    private var window = 0
    /// 同一窗口内复用系统层级，避免高刷新率下重复分配窗口信息字典。
    private var level: Int?
    /// 限制常规移动期间向窗口服务器查询的频率。
    private var nextCheck = 0.0
    /// 弹出菜单或右键操作之后，允许识别处于浮动层级的旧式子菜单。
    private var submenuUntil = 0.0
    /// 两次系统查询之间保留的命中结果。
    private var overMenu = false

    /// 使用与系统点击相同的命中规则识别菜单栏、右键菜单和级联菜单。
    mutating func contains(_ mouse: NSPoint, on screen: NSScreen, input: CCInput) -> Bool {
        // 右键会弹出菜单，按键到达后立即更新一次，随后每秒最多查询 30 次。
        if input.pressed & UInt32(CCButtonRight.rawValue) != 0 { submenuUntil = input.now + 0.55 }
        guard input.pressed != 0 || input.now >= nextCheck else { return overMenu }
        nextCheck = input.now + 1.0 / 30
        let hit = NSWindow.windowNumber(at: mouse, belowWindowWithWindowNumber: 0)
        let staysInMenu = hit == window && overMenu
        if hit != window || level == nil {
            window = hit
            level = nil
            // 仅取目标窗口的数字层级，不截图、不解析窗口标题或菜单文字。
            if let id = CGWindowID(exactly: hit), id != kCGNullWindowID,
               let info = CGWindowListCopyWindowInfo(.optionIncludingWindow, id) as? [[String: Any]] {
                level = (info.first?[kCGWindowLayer as String] as? NSNumber)?.intValue
            }
        }
        let top = screen.frame.maxY - mouse.y
        let menuBar = top >= 0 && top < NSStatusBar.system.thickness && mouse.y >= screen.visibleFrame.maxY
        let popup = NSWindow.Level.popUpMenu.rawValue
        let isPopup = level.map { (popup...(popup + 2)).contains($0) } ?? false
        overMenu = menuBar || isPopup || level == NSWindow.Level.mainMenu.rawValue
            || level == NSWindow.Level.statusBar.rawValue
        if overMenu { submenuUntil = input.now + 0.55 }
        // 停在同一个旧式子菜单上时继续保持缩小，离开后才释放命中结果。
        if level == NSWindow.Level.floating.rawValue && (staysInMenu || input.now < submenuUntil) {
            overMenu = true
        }
        return overMenu
    }
}
