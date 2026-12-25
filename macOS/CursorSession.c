/**
 * macOS 光标会话只在用户显式启用后控制当前进程的 WindowServer 连接。
 * 所有调用及热键回调均在主线程执行。没有可用符号或快捷键时拒绝隐藏。
 */
#include "CatBridge.h"
#include <Carbon/Carbon.h>
#include <CoreGraphics/CoreGraphics.h>
#include <dlfcn.h>
#include <stdlib.h>

/** 获取调用程序自己的图形连接标识。 */
typedef int32_t (*ConnectionID)(void);
/** 设定本进程连接的临时图形属性。 */
typedef CGError (*SetProperty)(int32_t, int32_t, CFStringRef, CFTypeRef);
/** 查询系统原生指针目前是否可见。 */
typedef boolean_t (*Visibility)(void);

/** 仅保存本程序的隐藏请求与已注册的退出通道。 */
typedef struct {
    /** 当前持有的图形连接。 */
    int32_t connection;
    /** 仅会话期间使用的属性函数。 */
    SetProperty property;
    /** 紧急恢复热键句柄。 */
    EventHotKeyRef hotkey;
    /** Carbon 事件处理器。 */
    EventHandlerRef handler;
    /** Swift 端同步还原开关的入口。 */
    void (*escape)(void);
    /** 是否有一次尚未归还的隐藏调用。 */
    bool hidden;
} CursorSession;

/** 单进程仅允许一个可撤销会话。 */
static CursorSession session;

/** 判断指针可见性，接口缺失时只允许普通跟随。 */
bool cc_mac_visible(void) {
    // 首次查询后缓存符号，避免每帧查找动态链接表。
    static Visibility visible;
    static bool resolved;
    if (!resolved) {
        visible = (Visibility)dlsym(RTLD_DEFAULT, "CGCursorIsVisible");
        resolved = true;
    }
    return !visible || visible() != 0;
}

/** 处理本程序独占的恢复组合键，不观察或截取任何其他按键。 */
static OSStatus emergency(EventHandlerCallRef next, EventRef event, void *context) {
    // 过滤属于同进程其他组件的热键标识。
    (void)next;
    (void)context;
    EventHotKeyID key = {0};
    OSStatus result = GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID,
                                        NULL, sizeof(key), NULL, &key);
    if (result != noErr || key.signature != 0x43415443 || key.id != 1) return eventNotHandledErr;
    if (session.escape) session.escape();
    return noErr;
}

/** 在正常退出路径之外补充进程级别的清理。 */
static void finish(void) {
    // 空会话可以重复清理。
    cc_mac_disarm();
}

/** 保证热键可用后，才为当前连接打开可选后台光标控制。 */
bool cc_mac_arm(void (*escape)(void)) {
    // 私有接口只做运行时探测，缺失时不调用、不申请输入控制权限。
    if (session.property) return true;
    ConnectionID connection = (ConnectionID)dlsym(RTLD_DEFAULT, "CGSMainConnectionID");
    SetProperty set = (SetProperty)dlsym(RTLD_DEFAULT, "CGSSetConnectionProperty");
    if (!escape || !connection || !set || !dlsym(RTLD_DEFAULT, "CGCursorIsVisible")) return false;
    EventTypeSpec event = {kEventClassKeyboard, kEventHotKeyPressed};
    EventHotKeyID key = {0x43415443, 1};
    EventTargetRef app = GetApplicationEventTarget();
    if (InstallEventHandler(app, emergency, 1, &event, NULL, &session.handler) != noErr) return false;
    if (RegisterEventHotKey(kVK_ANSI_K, cmdKey | optionKey | controlKey, key, app, 0,
                            &session.hotkey) != noErr) {
        cc_mac_disarm();
        return false;
    }
    session.connection = connection();
    if (!session.connection || set(session.connection, session.connection,
        CFSTR("SetsCursorInBackground"), kCFBooleanTrue) != kCGErrorSuccess) {
        cc_mac_disarm();
        return false;
    }
    session.property = set;
    session.escape = escape;
    static bool registered;
    if (!registered) registered = atexit(finish) == 0;
    return true;
}

/** 只归还本应用发起的一次隐藏，失败时保留记录以便重试。 */
bool cc_mac_show(void) {
    // 匹配 CoreGraphics 的隐藏计数规则，避免反复 show 干扰全屏程序。
    if (!session.hidden) return true;
    if (CGDisplayShowCursor(kCGDirectMainDisplay) != kCGErrorSuccess) return false;
    session.hidden = false;
    return true;
}

/** 仅当窗口准备好并且当前系统指针可见时尝试接管。 */
bool cc_mac_hide(void) {
    // 桌面切换后系统可能主动显示箭头，先平衡旧计数再尝试一次。
    if (!session.property) return false;
    if (session.hidden && !cc_mac_visible()) return true;
    if (!cc_mac_show() || !cc_mac_visible()) return false;
    if (CGDisplayHideCursor(kCGDirectMainDisplay) != kCGErrorSuccess) return false;
    session.hidden = true;
    if (!cc_mac_visible()) return true;
    cc_mac_show();
    return false;
}

/** 退出替换模式时按相反顺序释放控制权。 */
bool cc_mac_disarm(void) {
    // 恢复失败时留下紧急热键，允许用户再次尝试。
    if (!cc_mac_show()) return false;
    if (session.property) {
        session.property(session.connection, session.connection,
                         CFSTR("SetsCursorInBackground"), kCFBooleanFalse);
    }
    if (session.hotkey) UnregisterEventHotKey(session.hotkey);
    if (session.handler) RemoveEventHandler(session.handler);
    session = (CursorSession){0};
    return true;
}
