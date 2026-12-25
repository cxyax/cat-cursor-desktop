/**
 * Windows 宿主边界。主线程负责托盘、菜单检测和分屏定位的猫咪与玩具窗口，独立的光标会话负责回滚，
 * 音频通知仅向主线程投递动作消息，各部分共用同一套 C 动画内核。
 */
#ifndef CAT_CURSOR_DESKTOP_H
#define CAT_CURSOR_DESKTOP_H

#include <windows.h>
#include "../Shared/CatCore.h"
#include "../Shared/Yarn.h"

/** 主窗口处理的内部消息。 */
typedef enum {
    /** 任务栏通知区域的鼠标或键盘操作。 */
    CatTrayEvent = WM_APP + 1,
    /** 用户在输出设备上改变主音量。 */
    CatVolumeEvent,
    /** 默认音频输出切换，需从主线程重新订阅。 */
    CatRouteEvent
} CatMessage;

/** 临时光标会话的退出结果。 */
typedef enum {
    /** 已按请求归还箭头。 */
    GuardRestored,
    /** 系统拒绝替换或快捷键冲突。 */
    GuardUnavailable,
    /** 用户按下独立的紧急恢复组合键。 */
    GuardEmergency,
    /** 系统未接受还原操作。 */
    GuardRestoreFailed
} GuardResult;

/** 主程序持有的临时还原进程及其退出事件。 */
typedef struct {
    /** 等待还原进程退出的句柄。 */
    HANDLE process;
    /** 通知还原进程立即归还箭头。 */
    HANDLE stop;
} CursorGuard;

/** 透明小窗绘制的结果，区分应用隐藏光标与系统绘制故障。 */
typedef enum {
    /** 已成功提交可见内容。 */
    SurfacePresented,
    /** 目标程序当前不显示原生指针。 */
    SurfaceHidden,
    /** 无法为本帧准备或提交图像。 */
    SurfaceFailed
} SurfaceResult;

/** 猫咪、毛线球和任意一圈水波都使用独立且可复用的分层位图。 */
typedef struct {
    /** 承载此位图的透明窗口。 */
    HWND window;
    /** 小窗物理像素边长。 */
    int side;
    /** 分层窗取图的内存设备上下文。 */
    HDC dc;
    /** 当前复用的 32 位透明位图。 */
    HBITMAP bitmap;
    /** 销毁绘制面前需要选回的原始对象。 */
    HGDIOBJ previous;
    /** 直接写入位图的预乘像素地址。 */
    uint32_t *pixels;
    /** 分层窗口最近已提交的原画编号，零表示需重新绘制。 */
    uint32_t sprite;
    /** 最近一次成功提交的窗口位置，用于跳过静止的重复帧。 */
    POINT origin;
    /** 提交原画时使用的菜单倍率。 */
    double artScale;
} CatLayer;

/** 虚拟桌面上的显示器布局、输入、姿态与分层显示资源。 */
typedef struct {
    /** 鼠标所在显示器的标识，置空时下帧刷新整个桌面布局。 */
    HMONITOR monitor;
    /** 每块显示器的物理边界及合成缩放，供各图层独立定位。 */
    CCYarnScreen *screens;
    /** 已缓存的显示器数量。 */
    size_t screenCount;
    /** 猫咪和鼠标使用的屏幕下标，毛线球自行记录所属屏幕。 */
    size_t pointerIndex;
    /** 按屏幕刷新频率设定的最大活动帧率。 */
    unsigned refresh;
    /** 猫咪图层，窗口本身由应用主循环持有。 */
    CatLayer cat;
    /** 具有独立鼠标命中区域的玩具图层。 */
    CatLayer toy;
    /** 复用最近几次落爪的独立水波窗。 */
    CatLayer ripples[CC_RIPPLE_COUNT];
    /** 桌面玩具的物理状态。 */
    CCYarn yarn;
    /** 距离下次查询系统菜单的最早时刻。 */
    double nextMenuCheck;
    /** 两次查询之间缓存鼠标命中结果。 */
    bool overMenu;
    /** 当前显示器上连续的追随动作状态。 */
    CCState motion;
} CatSurface;

/** 注册玩具和水波专用的无焦点窗口类型。 */
bool surface_register(HINSTANCE instance);

/** 打开托盘或系统隐藏鼠标时收起全部辅助窗口。 */
void surface_hide_effects(CatSurface *surface);

/** 取消抓取与惯性，在下一个可见帧重新放置毛线球。 */
void surface_reset_yarn(CatSurface *surface);

/** 暂停或退出时释放小窗及屏幕布局资源。 */
void surface_clear(CatSurface *surface);

/** 采样当前指针和屏幕，推进动作并只重画猫咪所在的小矩形。 */
SurfaceResult surface_draw(CatSurface *surface, HWND window, CCInput input, double zoom,
                           CCCoat coat, bool compactMenus, bool yarnEnabled, CCFrame *pose);

/** 创建并等待独立光标会话就绪，失败时保留原箭头。 */
bool guard_start(CursorGuard *guard);

/** 请求恢复并回收光标会话句柄。 */
GuardResult guard_stop(CursorGuard *guard);

/** 在独立进程内保存、临时替换和归还当前用户的普通箭头。 */
GuardResult guard_run(DWORD owner);

/** 观察默认输出设备的音量与切换，仅向指定窗口发通知。 */
void volume_start(HWND target);

/** 移除音量回调并释放音频设备引用。 */
void volume_stop(void);

#endif
