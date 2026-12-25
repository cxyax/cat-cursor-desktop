//! 反馈音模块监听默认输出设备的音量变化，在独立串行队列播放授权音效与备用短音。
//! 不接收键盘事件，不改变用户音量，不打开录音设备。
import Foundation
import AVFAudio
import AudioToolbox
import CoreAudio

/**
 * 管理音量观察和可复用的音效播放器，设备切换时重新绑定输出。
 * @author 程序员阿鑫
 */
final class CompanionAudio {
    /// 需要触发张嘴动作时通知桌面动画控制器。
    var onVolume: (() -> Void)?
    /// 原声和备用音均无法播放时，在主队列提示用户检查设备。
    var onFailure: (() -> Void)?
    /// 音频解码与设备初始化不占用鼠标跟随的显示帧。
    private let playback = DispatchQueue(label: "app.catcursor.desktop.feedback", qos: .userInitiated)
    /// 已加载的原声播放器，只允许播放队列访问。
    private var sounds = [String: AVAudioPlayer]()
    /// 保持最近一次短音的播放生命周期，打断姿势时及时停止。
    private var current: AVAudioPlayer?
    /// 正在观察的扬声器或耳机标识。
    private var output = AudioObjectID(kAudioObjectUnknown)
    /// 系统默认输出设备变更地址。
    private var route = AudioObjectPropertyAddress(mSelector: kAudioHardwarePropertyDefaultOutputDevice,
                                                   mScope: kAudioObjectPropertyScopeGlobal,
                                                   mElement: kAudioObjectPropertyElementMain)
    /// 当前输出设备的虚拟主音量属性。
    private var volume = AudioObjectPropertyAddress(mSelector: kAudioHardwareServiceDeviceProperty_VirtualMainVolume,
                                                    mScope: kAudioDevicePropertyScopeOutput,
                                                    mElement: kAudioObjectPropertyElementMain)
    /// 默认输出切换后从旧设备迁移监听。
    private lazy var routeListener: AudioObjectPropertyListenerBlock = { [weak self] _, _ in
        // 新设备就绪后重新建播放器，防止继续向已经断开的蓝牙设备播放。
        self?.clearPlayers()
        self?.bindOutput()
    }
    /// 将连续音量变化合并为温和的叫声反馈。
    private lazy var volumeListener: AudioObjectPropertyListenerBlock = { [weak self] _, _ in
        guard let self, self.observing else { return }
        let now = ProcessInfo.processInfo.systemUptime
        guard now - self.lastCall > 0.65 else { return }
        self.lastCall = now
        self.onVolume?()
    }
    /// 控制短时间连续调音时的叫声频率。
    private var lastCall = 0.0
    /// 只在桌面动画运行时观察设备变化。
    private var observing = false

    /// 注册输出设备观察，失败的设备不影响其他鼠标反馈。
    func start() {
        // 主队列串行处理音频属性回调和用户操作。
        guard !observing else { return }
        observing = true
        AudioObjectAddPropertyListenerBlock(AudioObjectID(kAudioObjectSystemObject), &route, .main, routeListener)
        bindOutput()
    }

    /// 释放先前绑定的设备，避免耳机断开后残留回调。
    private func unbindOutput() {
        // 没有可调主音量的设备不会留下有效标识。
        guard output != kAudioObjectUnknown else { return }
        AudioObjectRemovePropertyListenerBlock(output, &volume, .main, volumeListener)
        output = AudioObjectID(kAudioObjectUnknown)
    }

    /// 从系统读取当前输出并订阅其音量，兼容没有软件音量的外接设备。
    private func bindOutput() {
        // 设备变更回调可能在暂停后才到达。
        guard observing else { return }
        unbindOutput()
        var device = AudioObjectID(kAudioObjectUnknown)
        var bytes = UInt32(MemoryLayout<AudioObjectID>.size)
        guard AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &route, 0,
                                         nil, &bytes, &device) == noErr,
              device != kAudioObjectUnknown, AudioObjectHasProperty(device, &volume) else { return }
        if AudioObjectAddPropertyListenerBlock(device, &volume, .main, volumeListener) == noErr {
            output = device
        }
    }

    /// 提交单次声音请求，静默帧不调度任务。
    func play(_ sound: CCSound) {
        // 多次快速鼠标操作按先后顺序处理。
        guard sound != CCSilent else { return }
        if sound == CCStopSound {
            silence()
            return
        }
        playback.async { [weak self] in self?.playClip(sound) }
    }

    /// 按资源名缓存授权 WAV，启动失败时尝试一次共享内核的备用音。
    private func playClip(_ sound: CCSound) {
        // 载入用户实际触发的音效，避免启动时创建整套播放器。
        guard let source = cc_sound_name(sound) else { return }
        let name = String(cString: source)
        if sounds[name] == nil,
           let url = Bundle.main.url(forResource: name, withExtension: "wav", subdirectory: "Sounds") {
            sounds[name] = try? AVAudioPlayer(contentsOf: url)
        }
        current?.stop()
        current = nil
        if let clip = sounds[name] {
            clip.currentTime = 0
            if clip.play() {
                current = clip
                return
            }
            // 失败的设备绑定不能留在缓存中。
            sounds[name] = nil
        }
        var wave = [UInt8](repeating: 0, count: Int(CC_WAVE_CAPACITY))
        let count = Int(cc_sound(sound, &wave))
        if count > 0, let clip = try? AVAudioPlayer(data: Data(wave.prefix(count))), clip.play() {
            current = clip
            return
        }
        DispatchQueue.main.async { [weak self] in self?.onFailure?() }
    }

    /// 即时关闭正在播放的短音。
    func silence() {
        // 保留缓存，方便用户重新启用。
        playback.async { [weak self] in
            self?.current?.stop()
            self?.current = nil
        }
    }

    /// 暂停或切换设备时释放所有与旧输出关联的播放器。
    private func clearPlayers() {
        // 串行释放，避免从设备回调中并发修改播放缓存。
        playback.async { [weak self] in
            self?.current?.stop()
            self?.current = nil
            self?.sounds.removeAll()
        }
    }

    /// 暂停、休眠和退出时取消系统回调。
    func stop() {
        // 与启动配对，重复调用不会创建新监听。
        clearPlayers()
        guard observing else { return }
        observing = false
        unbindOutput()
        AudioObjectRemovePropertyListenerBlock(AudioObjectID(kAudioObjectSystemObject), &route, .main, routeListener)
    }
}
