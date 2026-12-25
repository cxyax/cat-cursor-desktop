//! macOS 显示模块将猫咪、毛线球和落爪水波分别合成到独立的小面板。
//! 统一处理屏幕坐标、像素对齐和缓存，只有毛线球和线头在命中时接收鼠标。
import AppKit
import QuartzCore

/**
 * 管理与屏幕像素密度匹配的预乘位图，提供桌面和设置预览共用的绘制入口。
 * @author 程序员阿鑫
 */
final class SpriteSurface {
    /// 缓存最近一种物理分辨率的位图上下文。
    private var bitmap: CGContext?
    /// 上次成功合成的原画编号，已包含毛色、动作、方向和播放进度。
    private var lastSprite: UInt32 = 0
    /// 上次合成时的菜单倍率，原画未换帧时仍需更新缩放。
    private var lastScale = 1.0
    /// 保存上次定位点的位置，跟随模式中使用空值。
    private var lastDot: CGPoint?
    /// 同一帧跨越多个刷新周期时直接复用不可变图像。
    private var lastImage: CGImage?

    /// 生成不可变帧快照，像素密度变化时才重新创建上下文。
    func image(frame: CCFrame, coat: CCCoat, side: Int, dot: Bool) -> CGImage? {
        // 选择与共享内核相同的预乘 BGRA 字节序，不在每帧转换通道。
        guard (1...4096).contains(side) else { return nil }
        var pose = frame
        let key = cc_sprite(&pose, coat)
        guard key != 0 else { return nil }
        // 鼠标只发生平移时，合成器可以继续使用上一张猫咪图像。
        let marker = dot ? CGPoint(x: frame.aimX, y: frame.aimY) : nil
        if bitmap?.width == side, key == lastSprite, frame.artScale == lastScale,
           marker == lastDot, let lastImage {
            return lastImage
        }
        guard let image = snapshot(side: side, draw: { buffer in
            cc_paint(buffer, Int32(side), key, &pose, dot)
        }) else { return nil }
        lastSprite = key
        lastScale = frame.artScale
        lastDot = marker
        lastImage = image
        return image
    }

    /// 让三个显示层复用相同的预乘位图格式和写时复制处理。
    func snapshot(side: Int, draw: (UnsafeMutablePointer<UInt32>) -> Bool) -> CGImage? {
        // 只有分辨率切换时才需要重新创建图形上下文。
        guard (1...4096).contains(side) else { return nil }
        lastImage = nil
        if bitmap?.width != side {
            let format = CGBitmapInfo.byteOrder32Little.rawValue | CGImageAlphaInfo.premultipliedFirst.rawValue
            bitmap = CGContext(data: nil, width: side, height: side, bitsPerComponent: 8,
                               bytesPerRow: side * 4, space: CGColorSpaceCreateDeviceRGB(), bitmapInfo: format)
        }
        guard let bitmap else { return nil }
        // 在访问裸指针前触发 Core Graphics 写时复制，避免改写合成器仍使用的上一帧。
        bitmap.clear(CGRect(x: 0, y: 0, width: side, height: side))
        guard let buffer = bitmap.data?.assumingMemoryBound(to: UInt32.self) else { return nil }
        guard draw(buffer) else { return nil }
        return bitmap.makeImage()
    }
}

/// 桌面图层的显示顺序和鼠标响应范围。
enum SpriteRole {
    /// 猫身和实际定位点位于最上层。
    case cat
    /// 玩具在系统弹出菜单下方，避免盖住菜单文字。
    case yarn
    /// 水波保留在原点击处，永不截获鼠标。
    case ripple
}

/**
 * 让未激活的毛线球面板接收第一次抓取，实际动作仍由统一鼠标观察器处理。
 * @author 程序员阿鑫
 */
private final class YarnHitView: NSView {
    /// 抓取不需要先激活菜单栏应用。
    override func acceptsFirstMouse(for event: NSEvent?) -> Bool {
        // 只有光标位于可见球体或线头上时宿主才开放窗口命中。
        true
    }
}

/**
 * 为猫咪、毛线球或单圈波纹承载原生非激活面板，不夺走前台应用的键盘焦点。
 * @author 程序员阿鑫
 */
final class SpritePanel: NSPanel {
    /// 桌面动画复用的绘制面。
    private let surface = SpriteSurface()
    /// 托管单帧像素内容的图层。
    private let sprite = CALayer()
    /// 最近一次已提交的毛线球姿态，静止时跳过重绘。
    private var yarnRevision: UInt32 = 0
    /// 面板不能夺走当前应用的键盘焦点。
    override var canBecomeKey: Bool { false }
    /// 面板不参与应用主窗口切换。
    override var canBecomeMain: Bool { false }

    /// 创建无边框、无鼠标命中区域的轻量面板。
    init(role: SpriteRole = .cat) {
        // 先配置穿透和窗口级别，再由第一帧负责显示，防止出现空白闪烁。
        let side = CGFloat(role == .ripple ? CC_RIPPLE_TILE : CC_TILE)
        super.init(contentRect: NSRect(x: 0, y: 0, width: side, height: side),
                   styleMask: [.borderless, .nonactivatingPanel], backing: .buffered, defer: false)
        isOpaque = false
        backgroundColor = .clear
        ignoresMouseEvents = true
        isMovable = false
        hasShadow = false
        hidesOnDeactivate = false
        canHide = false
        isReleasedWhenClosed = false
        isExcludedFromWindowsMenu = true
        animationBehavior = .none
        switch role {
        case .cat: level = NSWindow.Level(rawValue: NSWindow.Level.popUpMenu.rawValue + 1)
        case .ripple: level = .popUpMenu
        case .yarn: level = NSWindow.Level(rawValue: NSWindow.Level.popUpMenu.rawValue - 1)
        }
        collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary, .stationary, .ignoresCycle]
        let bounds = NSRect(x: 0, y: 0, width: side, height: side)
        let host = role == .yarn ? YarnHitView(frame: bounds) : NSView(frame: bounds)
        host.layer = sprite
        host.wantsLayer = true
        contentView = host
    }

    /// 允许透明边缘越过屏幕边界，保证猫爪在菜单栏附近也能对准落点。
    override func constrainFrameRect(_ frameRect: NSRect, to screen: NSScreen?) -> NSRect {
        // 可见内容的避边由共享运动层负责。
        frameRect
    }

    /// 将屏幕内的逻辑位置变成对齐物理像素的面板矩形。
    private func placement(x: Double, y: Double, tile: CGFloat, on screen: NSScreen,
                           zoom: CGFloat) -> NSRect {
        // 翻转纵轴并按物理像素对齐窗口，兼容主屏左侧和上方的副屏。
        let density = screen.backingScaleFactor
        let side = (tile * zoom * density).rounded() / density
        let left = screen.frame.minX + x * zoom - side / 2
        let bottom = screen.frame.maxY - y * zoom - side / 2
        return NSRect(x: (left * density).rounded() / density, y: (bottom * density).rounded() / density,
                      width: side, height: side)
    }

    /// 使用当前显示器的原点和倍率更新图像，输出成功后才允许隐藏系统箭头。
    func present(_ pose: CCFrame, on screen: NSScreen, mouse: NSPoint,
                 zoom: CGFloat, coat: CCCoat, dot: Bool) -> Bool {
        // 真实定位点必须相对最终的窗口中心校正。
        let target = placement(x: pose.x, y: pose.y, tile: CGFloat(CC_TILE), on: screen, zoom: zoom)
        let side = target.width
        let density = screen.backingScaleFactor
        let pixels = Int((side * density).rounded())
        var aligned = pose
        aligned.aimX = (mouse.x - target.midX) * CGFloat(CC_TILE) / side
        aligned.aimY = (target.midY - mouse.y) * CGFloat(CC_TILE) / side
        guard let image = surface.image(frame: aligned, coat: coat, side: pixels, dot: dot) else { return false }
        return display(image, at: target, density: density)
    }

    /// 只在球体姿态发生变化时合成纹理，鼠标离开球体后立即恢复穿透。
    func presentYarn(_ ball: inout CCYarn, on screen: NSScreen, zoom: CGFloat) {
        // 静止时仍检查命中，因为用户可能在不触碰毛线球的情况下移动鼠标。
        if ignoresMouseEvents == ball.interactive { ignoresMouseEvents = !ball.interactive }
        let target = placement(x: ball.x, y: ball.y, tile: CGFloat(CC_TILE), on: screen, zoom: zoom)
        let density = screen.backingScaleFactor
        if isVisible && yarnRevision == ball.revision && frame == target && sprite.contentsScale == density {
            return
        }
        let pixels = Int((target.width * density).rounded())
        guard let image = surface.snapshot(side: pixels, draw: { buffer in
            cc_paint_yarn(buffer, Int32(pixels), &ball)
            return true
        }) else {
            orderOut(nil)
            return
        }
        if display(image, at: target, density: density) { yarnRevision = ball.revision }
    }

    /// 波纹使用按下时的屏幕内坐标，不随当前猫身位置移动。
    func presentRipple(_ impact: CCImpact, now: Double, on screen: NSScreen, zoom: CGFloat) {
        // 每个小窗只需覆盖一圈水波的最大范围。
        let target = placement(x: impact.x, y: impact.y, tile: CGFloat(CC_RIPPLE_TILE), on: screen, zoom: zoom)
        let density = screen.backingScaleFactor
        let pixels = Int((target.width * density).rounded())
        var value = impact
        guard let image = surface.snapshot(side: pixels, draw: { buffer in
            cc_paint_ripple(buffer, Int32(pixels), &value, now)
            return true
        }) else {
            orderOut(nil)
            return
        }
        _ = display(image, at: target, density: density)
    }

    /// 在同一个事务中提交窗口和纹理位置，避免不同图层出现额外的隐式滑动。
    private func display(_ image: CGImage, at target: NSRect, density: CGFloat) -> Bool {
        // 禁用图层隐式插值，避免补间动画让真实点击点产生拖尾。
        CATransaction.begin()
        CATransaction.setDisableActions(true)
        if frame.size != target.size {
            setFrame(target, display: false)
        } else if frame.origin != target.origin {
            setFrameOrigin(target.origin)
        }
        sprite.contentsScale = density
        sprite.contents = image
        CATransaction.commit()
        if !isVisible { orderFrontRegardless() }
        return isVisible
    }
}
