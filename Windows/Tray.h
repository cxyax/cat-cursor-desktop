/**
 * Windows 通知区域模块管理双语菜单、作者页、猫咪与玩具的控制项和本地偏好。
 * 菜单只返回用户选择，主循环负责暂停、恢复及改变光标等有生命周期的操作。
 */
#ifndef CAT_CURSOR_TRAY_H
#define CAT_CURSOR_TRAY_H

#include "Desktop.h"

/** 通知区域菜单中的操作。 */
typedef enum {
    /** 收起菜单，保持当前设置。 */
    TrayNone,
    /** 暂停或继续桌面跟随。 */
    TrayPause,
    /** 启动或结束本次箭头替换。 */
    TrayPointer,
    /** 主动让猫咪叫一声。 */
    TrayCall,
    /** 切换到黑猫。 */
    TrayBlack,
    /** 切换到橘猫。 */
    TrayGinger,
    /** 缩小猫咪。 */
    TraySmall,
    /** 使用默认尺寸。 */
    TrayMedium,
    /** 使用较大尺寸。 */
    TrayLarge,
    /** 使用最大尺寸。 */
    TrayLargest,
    /** 切换互动短音。 */
    TraySound,
    /** 切换菜单中的自动缩小。 */
    TrayCompact,
    /** 显示或隐藏毛线球。 */
    TrayYarn,
    /** 将毛线球放回当前屏幕右下区域。 */
    TrayRecall,
    /** 更改当前用户的登录启动选项。 */
    TrayLogin,
    /** 将菜单、通知和作者页切换到英文。 */
    TrayEnglish,
    /** 将菜单、通知和作者页切换到简体中文。 */
    TrayChinese,
    /** 展示原作者、原帖及桌面项目入口。 */
    TrayAbout,
    /** 归还光标并退出。 */
    TrayQuit
} TrayAction;

/** 允许跨启动保留的本机偏好，主动排除系统箭头接管状态。 */
typedef struct {
    /** 当前角色毛色。 */
    CCCoat coat;
    /** 当前猫咪相对系统逻辑点的倍率。 */
    double zoom;
    /** 是否允许播放短音。 */
    bool audible;
    /** 是否在原生菜单中临时缩小猫咪。 */
    bool compactMenus;
    /** 是否显示桌面毛线球。 */
    bool yarnEnabled;
} Preferences;

/** 添加托盘图标，资源管理器重启后可以重新添加。 */
bool tray_add(HWND window);

/** 从系统通知区域移除应用入口。 */
void tray_remove(void);

/** 向用户说明需要注意的兼容问题或操作结果。 */
void tray_notice(const wchar_t *message);

/** 选择用户保存的界面语言，供托盘和主窗口使用同一份偏好。 */
const wchar_t *tray_text(const wchar_t *english, const wchar_t *chinese);

/** 展示原生作者信息窗口，外部网页只在用户点击对应链接时打开。 */
void tray_about(HWND window);

/** 展示当前状态并返回本次选择的操作。 */
TrayAction tray_choose(HWND window, Preferences prefs, bool running, bool replacing);

/** 仅从当前用户的应用设置读取有效的偏好。 */
Preferences tray_load(void);

/** 处理并保存外观、声音及登录项偏好。 */
void tray_preference(Preferences *prefs, TrayAction action);

#endif
