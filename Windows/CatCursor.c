/**
 * Windows 桌面入口把原始鼠标脉冲与真实屏幕坐标合并，按指针屏幕帧率调度并通知布局变化。
 * 双语提示、作者页、原声播放与托盘操作由主线程协调，光标保护、音量订阅和猫咪玩具窗分别管理系统资源。
 */
#include "Tray.h"
#include <mmsystem.h>
#include <objbase.h>
#include <shellapi.h>
#include <wtsapi32.h>
#include <stdio.h>
#include <wchar.h>

/** 一台桌面同时维护一个透明伴随窗口。 */
static const wchar_t className[] = L"CatCursor.Desktop.Overlay";

/** 暂停原因可同时存在，解锁时不能覆盖用户主动暂停的意愿。 */
typedef enum {
    /** 正常显示。 */
    Active = 0,
    /** 用户主动暂停。 */
    Paused = 1,
    /** 当前会话处于锁屏。 */
    Locked = 2,
    /** 系统休眠。 */
    Sleeping = 4
} Inhibition;

/** 只由窗口线程更新的运行时状态。 */
typedef struct {
    /** 当前分层窗口。 */
    HWND window;
    /** 单次触发的高精度时钟，暂停时取消。 */
    HANDLE timer;
    /** 单调计时器的每秒计数。 */
    double frequency;
    /** 当前交互帧是否已降频。 */
    bool idle;
    /** 原始输入是否已被当前实例成功注册。 */
    bool observing;
    /** 音频 COM 环境是否就绪。 */
    bool audioReady;
    /** Windows 无障碍设置是否要求减少运动。 */
    bool reduced;
    /** 当前禁止绘制的原因位。 */
    unsigned blocked;
    /** 系统托盘重建通知。 */
    UINT taskbarMessage;
    /** 当前应用偏好。 */
    Preferences prefs;
    /** 本帧累积的鼠标按键与滚轮脉冲。 */
    CCInput pending;
    /** 当前显示器的绘制资源。 */
    CatSurface surface;
    /** 本次圆点替换的独立恢复进程。 */
    CursorGuard guard;
    /** 最近一次音量反馈的时间。 */
    double lastCall;
} Desktop;

/** 当前登录桌面唯一的运行会话。 */
static Desktop app;

/** 读取不受系统时间调整影响的运行秒数。 */
static double now(void) {
    // 用性能计数器计算真实帧间隔和播放冷却时间。
    LARGE_INTEGER ticks;
    QueryPerformanceCounter(&ticks);
    return ticks.QuadPart / app.frequency;
}

/** 安排一次将来的渲染，避免全局修改 Windows 定时器精度。 */
static void arm_timer(double seconds) {
    // 使用负数相对时间，最短等待一个 100 纳秒刻度。
    if (app.blocked) return;
    LARGE_INTEGER due;
    due.QuadPart = seconds > 0.0000001 ? -(LONGLONG)(seconds * 10000000) : -1;
    SetWaitableTimer(app.timer, &due, 0, NULL, NULL, FALSE);
}

/** 唤醒低频时钟，连续移动时由现有帧统一采样。 */
static void wake(void) {
    // 不为高回报率鼠标的每一条消息单独绘制。
    if (!app.idle || app.blocked) return;
    app.idle = false;
    arm_timer(0);
}

/** 只登记鼠标设备的后台输入，不屏蔽其他应用的传统鼠标消息。 */
static void observe(bool enabled) {
    // 删除注册时系统要求窗口字段为 NULL。
    if (app.observing == enabled) return;
    RAWINPUTDEVICE device = {1, 2, enabled ? RIDEV_INPUTSINK : RIDEV_REMOVE, enabled ? app.window : NULL};
    if (RegisterRawInputDevices(&device, 1, sizeof(device))) app.observing = enabled;
    else if (enabled) tray_notice(tray_text(L"Mouse events are unavailable. Following still works, but scrolling may not trigger a roll.", L"鼠标事件订阅不可用，已保留位置跟随，滚动反馈可能缺失。"));
}

/** 合并同一帧收到的设备按键与滚动消息，真实位置由系统查询提供。 */
static void receive_input(LPARAM event) {
    // 使用固定的鼠标原始输入结构，不收集其他设备的数据。
    if (app.blocked) return;
    RAWINPUT raw;
    UINT bytes = sizeof(raw);
    UINT count = GetRawInputData((HRAWINPUT)event, RID_INPUT, &raw, &bytes, sizeof(RAWINPUTHEADER));
    if (count == (UINT)-1 || count < sizeof(RAWINPUTHEADER) + sizeof(RAWMOUSE) ||
        raw.header.dwType != RIM_TYPEMOUSE) return;
    USHORT buttons = raw.data.mouse.usButtonFlags;
    if (buttons & RI_MOUSE_LEFT_BUTTON_DOWN) app.pending.pressed |= CCButtonLeft;
    if (buttons & RI_MOUSE_RIGHT_BUTTON_DOWN) app.pending.pressed |= CCButtonRight;
    if (buttons & RI_MOUSE_MIDDLE_BUTTON_DOWN) app.pending.pressed |= CCButtonMiddle;
    if (buttons & (RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL)) {
        app.pending.scroll += (SHORT)raw.data.mouse.usButtonData / (double)WHEEL_DELTA;
    }
    wake();
}

/** 直接异步播放程序自带的原声音效，仅在资源不可用时使用合成备用音。 */
static void play(CCSound sound) {
    /** 异步播放期间保留每种备用短音的内存。 */
    static uint8_t waves[CCStopSound][CC_WAVE_CAPACITY];
    /** 上一次报告输出设备异常的时刻，防止每次点击都弹出通知。 */
    static double noticeAfter;
    // 主动呼唤可立即接替上一声鼠标点击，静默帧不干扰正在播放的短音。
    if (sound == CCStopSound) {
        PlaySoundW(NULL, NULL, 0);
        return;
    }
    if (sound <= CCSilent || sound >= CCStopSound) return;
    const char *name = cc_sound_name(sound);
    if (name && PlaySoundA(name, GetModuleHandleW(NULL), SND_RESOURCE | SND_ASYNC | SND_NODEFAULT)) return;
    if ((waves[sound][0] || cc_sound(sound, waves[sound]) > 0) &&
        PlaySoundW((LPCWSTR)(const void *)waves[sound], NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT)) return;
    if (now() >= noticeAfter) {
        noticeAfter = now() + 10;
        tray_notice(tray_text(L"Audio playback failed. Check your sound output.", L"音效未能播放，请检查系统声音输出设备。"));
    }
}

/** 归还原始系统箭头，明确告知用户是否需要手动恢复。 */
static GuardResult restore(void) {
    // 未进入替换模式时不会更改指针。
    GuardResult result = guard_stop(&app.guard);
    if (result == GuardRestoreFailed) {
        tray_notice(tray_text(L"Restore was not confirmed. Reapply your pointer scheme in Mouse Properties → Pointers.", L"系统未确认箭头还原，请在鼠标属性的“指针”页重新应用原方案。"));
    }
    return result;
}

/** 同步用户暂停、锁屏和电源状态，区分主动暂停与系统暂挂。 */
static void inhibit(Inhibition reason, bool enable) {
    // 只在首次禁止或最后一次解禁时变更系统资源。
    unsigned old = app.blocked;
    if (enable) app.blocked |= reason;
    else app.blocked &= ~(unsigned)reason;
    if ((old == Active) == (app.blocked == Active)) return;
    if (app.blocked) {
        CancelWaitableTimer(app.timer);
        restore();
        observe(false);
        volume_stop();
        PlaySoundW(NULL, NULL, 0);
        ShowWindow(app.window, SW_HIDE);
        surface_clear(&app.surface);
        app.pending = (CCInput){0};
        return;
    }
    observe(true);
    if (app.audioReady) volume_start(app.window);
    arm_timer(0);
}

/** 输出本帧并扣除绘制耗时，空闲期间主动延长下一帧间隔。 */
static void render(void) {
    // 定时器可能在暂停前已触发，避免重新显示已收起的小窗。
    if (app.blocked) return;
    CCInput input = app.pending;
    app.pending = (CCInput){0};
    input.now = now();
    input.reducedMotion = app.reduced;
    CCFrame pose = {0};
    SurfaceResult result = surface_draw(&app.surface, app.window, input, app.prefs.zoom,
        app.prefs.coat, app.prefs.compactMenus, app.prefs.yarnEnabled, &pose);
    if (result == SurfaceFailed) {
        inhibit(Paused, true);
        tray_notice(tray_text(L"The overlay could not be drawn. Select Resume following in the tray to try again.", L"透明窗口绘制失败，已暂停。请从托盘选择继续跟随。"));
        return;
    }
    if (result == SurfaceHidden) {
        app.idle = true;
        arm_timer(0.125);
        return;
    }
    if (app.prefs.audible) play(pose.sound);
    app.idle = pose.idleFPS > 0;
    double fps = app.idle ? pose.idleFPS : app.surface.refresh;
    arm_timer(1 / fps - (now() - input.now));
}

/** 消费托盘操作，切换替换模式前确保原生绘制已就绪。 */
static void choose(void) {
    // 菜单期间收起悬浮图像，原生圆点仍然可用。
    if (IsWindowVisible(app.window)) ShowWindow(app.window, SW_HIDE);
    surface_hide_effects(&app.surface);
    TrayAction action = tray_choose(app.window, app.prefs, app.blocked == Active, app.guard.process != NULL);
    app.pending = (CCInput){0};
    switch (action) {
        case TrayPause:
            inhibit(Paused, !(app.blocked & Paused));
            break;
        case TrayPointer:
            if (app.guard.process) restore();
            else if (!app.blocked && app.surface.cat.bitmap && guard_start(&app.guard)) {
                tray_notice(tray_text(L"Dot enabled. Press Ctrl+Alt+Shift+K to restore the system pointer and pause.", L"圆点已开启。按 Ctrl+Alt+Shift+K 恢复系统箭头并暂停。"));
            } else {
                tray_notice(tray_text(L"The pointer or rescue shortcut is unavailable. Keeping the system pointer.", L"无法替换箭头或恢复热键被占用，继续使用系统指针。"));
            }
            break;
        case TrayCall:
            // 手动试听独立于互动音效开关，不永久解除静音。
            play(CCMeowSound);
            app.pending.call = CCCallPreview;
            break;
        case TrayAbout:
            // 作者页关闭后丢弃在对话框中产生的鼠标操作，不将点击转为桌面拍击。
            tray_about(app.window);
            app.pending = (CCInput){0};
            break;
        case TrayRecall:
            surface_reset_yarn(&app.surface);
            break;
        case TrayQuit:
            DestroyWindow(app.window);
            return;
        default: {
            double oldZoom = app.prefs.zoom;
            tray_preference(&app.prefs, action);
            // 重新计算各屏的合成倍率，保留毛线球所在屏幕和运动状态。
            if (oldZoom != app.prefs.zoom) app.surface.monitor = NULL;
            if (action == TrayYarn) surface_reset_yarn(&app.surface);
            if (action == TraySound) {
                if (!app.prefs.audible) play(CCStopSound);
                else if (!app.blocked) play(CCSoftMeowSound);
            }
            break;
        }
    }
    arm_timer(0);
}

/** 更新系统减动偏好并使显示器缓存失效。 */
static void system_settings(void) {
    // 将新资源的创建推迟到下一次绘制，避开窗口消息重入。
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    app.reduced = !animate;
    app.surface.monitor = NULL;
    wake();
}

/** 处理托盘、原始输入和登录会话事件，不向其他应用注入消息。 */
static LRESULT CALLBACK desktop_proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    // 资源管理器重启后重新提供设置和退出入口。
    if (app.taskbarMessage && message == app.taskbarMessage) {
        if (!tray_add(window)) DestroyWindow(window);
        return 0;
    }
    switch (message) {
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_INPUT:
            receive_input(lParam);
            break;
        case CatTrayEvent: {
            UINT code = LOWORD(lParam);
            if (code == WM_CONTEXTMENU || code == NIN_SELECT || code == NIN_KEYSELECT ||
                (!HIWORD(lParam) && (code == WM_LBUTTONUP || code == WM_RBUTTONUP))) choose();
            return 0;
        }
        case CatVolumeEvent: {
            double instant = now();
            if (!app.blocked && instant - app.lastCall > 0.65) {
                app.lastCall = instant;
                if (app.pending.call != CCCallPreview) app.pending.call = CCCallVolume;
                wake();
            }
            return 0;
        }
        case CatRouteEvent:
            if (!app.blocked && app.audioReady) volume_start(window);
            return 0;
        case WM_SETTINGCHANGE:
        case WM_DISPLAYCHANGE:
            system_settings();
            break;
        case WM_DPICHANGED:
            // 小窗按鼠标所在屏幕采样，忽略基于旧窗口中心的建议尺寸。
            return 0;
        case WM_WTSSESSION_CHANGE:
            if (wParam == WTS_SESSION_LOCK) inhibit(Locked, true);
            if (wParam == WTS_SESSION_UNLOCK) inhibit(Locked, false);
            return 0;
        case WM_POWERBROADCAST:
            if (wParam == PBT_APMSUSPEND) inhibit(Sleeping, true);
            if (wParam == PBT_APMRESUMEAUTOMATIC || wParam == PBT_APMRESUMESUSPEND) inhibit(Sleeping, false);
            return TRUE;
        case WM_ENDSESSION:
            if (wParam) inhibit(Paused, true);
            return 0;
        case WM_DESTROY:
            inhibit(Paused, true);
            WTSUnRegisterSessionNotification(window);
            tray_remove();
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

/** 同时等待输入消息、单次刷新和光标保护进程，空闲时不忙轮询。 */
static int dispatch(void) {
    // 设备消息按批消费，为高回报率鼠标保留稳定的显示机会。
    for (;;) {
        HANDLE handles[] = {app.timer, app.guard.process};
        DWORD count = app.guard.process ? 2 : 1;
        DWORD result = MsgWaitForMultipleObjectsEx(count, handles, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (result == WAIT_FAILED) return 1;
        if (result == WAIT_OBJECT_0) render();
        if (result == WAIT_OBJECT_0 + 1 && count == 2) {
            GuardResult reason = restore();
            if (reason == GuardEmergency || reason == GuardRestoreFailed) inhibit(Paused, true);
        }
        MSG msg;
        for (int i = 0; i < 128 && PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE); ++i) {
            if (msg.message == WM_QUIT) return (int)msg.wParam;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

/** 创建无任务栏按钮、不激活前台、支持每像素透明的伴随窗口。 */
static bool setup(HINSTANCE instance) {
    // 入口和时钟就绪之前保持暂停，避免错误路径改动系统光标。
    app.blocked = Paused;
    // 在读取原画前恢复语言，资源缺失的启动提示也使用用户上次的选择。
    app.prefs = tray_load();
    // 锁定主程序的只读原画，资源指针在可执行模块卸载前始终有效。
    HRSRC info = FindResourceW(instance, MAKEINTRESOURCEW(102), RT_RCDATA);
    if (!info) return false;
    HGLOBAL artwork = LoadResource(instance, info);
    if (!artwork || !cc_open_art(LockResource(artwork), SizeofResource(instance, info))) return false;
    LARGE_INTEGER frequency;
    if (!QueryPerformanceFrequency(&frequency)) return false;
    app.frequency = (double)frequency.QuadPart;
    app.timer = CreateWaitableTimerExW(NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
    if (!app.timer) app.timer = CreateWaitableTimerW(NULL, FALSE, NULL);
    if (!app.timer) return false;
    WNDCLASSW type = {0};
    type.hInstance = instance;
    type.lpfnWndProc = desktop_proc;
    type.lpszClassName = className;
    if (!RegisterClassW(&type) || !surface_register(instance)) return false;
    DWORD flags = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT;
    app.window = CreateWindowExW(flags, className, tray_text(L"Cat Cursor", L"猫咪指针"), WS_POPUP,
                                 0, 0, CC_TILE, CC_TILE, NULL, NULL, instance, NULL);
    if (!app.window || !tray_add(app.window)) return false;
    app.taskbarMessage = RegisterWindowMessageW(L"TaskbarCreated");
    WTSRegisterSessionNotification(app.window, NOTIFY_FOR_THIS_SESSION);
    system_settings();
    inhibit(Paused, false);
    return true;
}

/** 启动当前用户的桌面进程，或进入由该进程明确请求的还原会话。 */
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR arguments, int show) {
    // 保护进程独立等待退出，不创建额外的猫咪或托盘图标。
    (void)previous;
    (void)show;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    DWORD owner = 0;
    if (swscanf_s(arguments, L"--cursor-guard %lu", &owner) == 1 && owner) return (int)guard_run(owner);
    HANDLE mutex = CreateMutexW(NULL, FALSE, L"Local\\CatCursor.Desktop.SingleInstance");
    if (!mutex) return 1;
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(className, NULL);
        if (existing) PostMessageW(existing, CatTrayEvent, 0, WM_CONTEXTMENU);
        CloseHandle(mutex);
        return 0;
    }
    app.audioReady = SUCCEEDED(CoInitializeEx(NULL, COINIT_APARTMENTTHREADED));
    int code = 1;
    if (setup(instance)) code = dispatch();
    else MessageBoxW(NULL, tray_text(L"Could not load the artwork or create the overlay and tray. Your pointer is unchanged.", L"无法载入猫咪素材或初始化桌面窗口与托盘，系统指针未更改。"), tray_text(L"Cat Cursor", L"猫咪指针"), MB_ICONERROR);
    if (app.window && IsWindow(app.window)) DestroyWindow(app.window);
    guard_stop(&app.guard);
    if (app.timer) CloseHandle(app.timer);
    if (app.audioReady) CoUninitialize();
    CloseHandle(mutex);
    return code;
}
