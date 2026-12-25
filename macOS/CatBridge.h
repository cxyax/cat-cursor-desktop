/**
 * macOS 桥接边界。Swift 只调用共享猫咪与毛线球内核和本进程的光标控制器，
 * 私有符号、Carbon 热键与显示计数均留在 C 实现中。
 */
#ifndef CAT_CURSOR_MAC_BRIDGE_H
#define CAT_CURSOR_MAC_BRIDGE_H

#include "../Shared/CatCore.h"
#include "../Shared/Yarn.h"

/** 注册本次替换会话专用的紧急还原组合键。 */
bool cc_mac_arm(void (*escape)(void));

/** 判断系统当前是否显示原生指针，用于识别应用主动隐藏指针的场景。 */
bool cc_mac_visible(void);

/** 仅接管可见的系统箭头，失败时返回 false 并保留原指针。 */
bool cc_mac_hide(void);

/** 对称释放本进程持有的隐藏计数，不抵消其他应用的隐藏请求。 */
bool cc_mac_show(void);

/** 归还箭头、取消快捷键并撤销本进程临时的后台光标属性。 */
bool cc_mac_disarm(void);

#endif
