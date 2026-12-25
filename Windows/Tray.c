/**
 * 托盘提供主动试听、菜单避让和毛线球控制，使用 Win32 菜单和当前用户注册表。
 * 只在明确选择登录启动时设置本程序的启动项，从不写入系统光标配置。
 */
#include "Tray.h"
#include <shellapi.h>
#include <strsafe.h>
#include <wchar.h>

/** 通知图标及气泡使用的系统描述符。 */
static NOTIFYICONDATAW icon;
/** 当前用户的外观与音效偏好位置。 */
static const wchar_t settingsKey[] = L"Software\\CatCursor\\Desktop";
/** 当前用户自启动程序所在的系统键。 */
static const wchar_t loginKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
/** 仅本程序管理的登录项名称。 */
static const wchar_t loginName[] = L"CatCursor.Desktop";
/** 提供给系统菜单的尺寸档位。 */
static const unsigned sizes[] = {75, 100, 125, 150};

/** 外观配置的低位标志，保留旧版毛色与显式音效选择的含义。 */
typedef enum {
    /** 使用橘猫。 */
    PrefGinger = 1,
    /** 开启互动音效。 */
    PrefSound = 2,
    /** 关闭菜单自动缩小，旧版没有此位，默认启用。 */
    PrefFullSize = 4,
    /** 收起毛线球，旧版没有此位，默认显示。 */
    PrefHideYarn = 8
} PreferenceFlag;

/** 创建支持键盘菜单和高分辨率图标的托盘入口。 */
bool tray_add(HWND window) {
    // 资源管理器重启后仍沿用同一图标标识。
    icon = (NOTIFYICONDATAW){0};
    icon.cbSize = sizeof(icon);
    icon.hWnd = window;
    icon.uID = 1;
    icon.uCallbackMessage = CatTrayEvent;
    icon.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    icon.hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(101));
    if (!icon.hIcon) icon.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    StringCchCopyW(icon.szTip, ARRAYSIZE(icon.szTip), L"猫咪指针 · 点击设置");
    if (!Shell_NotifyIconW(NIM_ADD, &icon)) return false;
    icon.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &icon);
    return true;
}

/** 退出时移除当前实例的图标。 */
void tray_remove(void) {
    // 系统共享的图标资源无需单独释放。
    Shell_NotifyIconW(NIM_DELETE, &icon);
}

/** 使用非阻塞通知说明降级和恢复操作。 */
void tray_notice(const wchar_t *message) {
    // 避免弹窗抢走用户正在编辑的窗口焦点。
    NOTIFYICONDATAW note = icon;
    note.uFlags = NIF_INFO;
    note.dwInfoFlags = NIIF_INFO;
    StringCchCopyW(note.szInfoTitle, ARRAYSIZE(note.szInfoTitle), L"猫咪指针");
    StringCchCopyW(note.szInfo, ARRAYSIZE(note.szInfo), message);
    Shell_NotifyIconW(NIM_MODIFY, &note);
}

/** 构造只包含当前程序完整路径的带引号启动命令。 */
static bool launch_path(wchar_t *command, size_t capacity) {
    // 使用引号保留路径中的空格，拒绝被截断的路径。
    wchar_t path[32768];
    DWORD count = GetModuleFileNameW(NULL, path, ARRAYSIZE(path));
    return count && count < ARRAYSIZE(path) &&
        SUCCEEDED(StringCchPrintfW(command, capacity, L"\"%ls\"", path));
}

/** 仅读取本应用的自启动项，其他程序的同名值不会被覆盖。 */
static LONG login_value(wchar_t *value, DWORD capacity) {
    // 只接受字符串类型的注册表值。
    DWORD bytes = capacity * sizeof(wchar_t);
    return RegGetValueW(HKEY_CURRENT_USER, loginKey, loginName, RRF_RT_REG_SZ, NULL, value, &bytes);
}

/** 查询当前可执行文件是否已经被加入登录启动。 */
static bool login_enabled(void) {
    // 切换安装位置后不把旧路径误显示为当前已启用。
    wchar_t command[512], stored[512];
    return launch_path(command, ARRAYSIZE(command)) && login_value(stored, ARRAYSIZE(stored)) == ERROR_SUCCESS &&
           _wcsicmp(stored, command) == 0;
}

/** 仅在用户选择菜单项后登记或删除当前程序的登录项。 */
static void toggle_login(void) {
    // Windows Run 键的命令长度受限，超长路径不写入。
    wchar_t command[260], stored[512];
    if (!launch_path(command, ARRAYSIZE(command))) {
        tray_notice(L"程序路径过长，请将程序移到较短的固定路径后再开启登录启动。");
        return;
    }
    LONG result = login_value(stored, ARRAYSIZE(stored));
    if (result == ERROR_FILE_NOT_FOUND || result == ERROR_PATH_NOT_FOUND) {
        result = RegSetKeyValueW(HKEY_CURRENT_USER, loginKey, loginName, REG_SZ, command,
                                 (DWORD)((wcslen(command) + 1) * sizeof(wchar_t)));
    } else if (result == ERROR_SUCCESS && _wcsicmp(stored, command) == 0) {
        result = RegDeleteKeyValueW(HKEY_CURRENT_USER, loginKey, loginName);
    } else {
        tray_notice(L"已有不同的同名登录项，未修改原设置。");
        return;
    }
    if (result != ERROR_SUCCESS) tray_notice(L"系统未允许更改登录启动设置。");
}

/** 根据用户当前偏好构造勾选菜单，尺寸与毛色改变立即生效。 */
TrayAction tray_choose(HWND window, Preferences prefs, bool running, bool replacing) {
    // 不创建新的常驻设置窗口，复用系统菜单的键盘和无障碍交互。
    HMENU menu = CreatePopupMenu();
    HMENU size = CreatePopupMenu();
    if (!menu || !size) {
        if (menu) DestroyMenu(menu);
        if (size) DestroyMenu(size);
        return TrayNone;
    }
    AppendMenuW(menu, MF_STRING, TrayPause, running ? L"暂停跟随" : L"继续跟随");
    AppendMenuW(menu, running || replacing ? MF_STRING : MF_GRAYED, TrayPointer,
                replacing ? L"恢复系统箭头\tCtrl+Alt+Shift+K" : L"用圆点替换箭头（仅本次）");
    AppendMenuW(menu, running ? MF_STRING : MF_GRAYED, TrayCall, prefs.audible ? L"叫一声" : L"试听猫叫");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, TrayBlack, L"黑猫");
    AppendMenuW(menu, MF_STRING, TrayGinger, L"橘猫");
    CheckMenuRadioItem(menu, TrayBlack, TrayGinger, prefs.coat == CCCoatBlack ? TrayBlack : TrayGinger, MF_BYCOMMAND);
    for (unsigned i = 0; i < ARRAYSIZE(sizes); ++i) {
        wchar_t label[16];
        StringCchPrintfW(label, ARRAYSIZE(label), L"%u%%", sizes[i]);
        AppendMenuW(size, prefs.zoom == sizes[i] / 100.0 ? MF_CHECKED : MF_STRING, TraySmall + i, label);
    }
    AppendMenuW(menu, MF_POPUP, (UINT_PTR)size, L"猫咪大小");
    AppendMenuW(menu, prefs.compactMenus ? MF_CHECKED : MF_STRING, TrayCompact, L"菜单内自动缩小");
    AppendMenuW(menu, prefs.yarnEnabled ? MF_CHECKED : MF_STRING, TrayYarn, L"毛线球");
    AppendMenuW(menu, running && prefs.yarnEnabled ? MF_STRING : MF_GRAYED, TrayRecall, L"找回毛线球");
    AppendMenuW(menu, prefs.audible ? MF_CHECKED : MF_STRING, TraySound, L"互动音效");
    AppendMenuW(menu, login_enabled() ? MF_CHECKED : MF_STRING, TrayLogin, L"登录时启动");
    AppendMenuW(menu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(menu, MF_STRING, TrayQuit, L"恢复并退出");
    POINT point = {0};
    GetCursorPos(&point);
    SetForegroundWindow(window);
    UINT choice = TrackPopupMenu(menu, TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                                 point.x, point.y, 0, window, NULL);
    PostMessageW(window, WM_NULL, 0, 0);
    DestroyMenu(menu);
    return (TrayAction)choice;
}

/** 加载经过白名单约束的外观与偏好，首次启动启用互动音效、菜单缩小和毛线球。 */
Preferences tray_load(void) {
    // 高位保存尺寸，低位保存偏好，不保存替换光标的会话开关。
    DWORD stored = 0, bytes = sizeof(stored);
    Preferences prefs = {CCCoatBlack, 1, true, true, true};
    if (RegGetValueW(HKEY_CURRENT_USER, settingsKey, L"Appearance", RRF_RT_REG_DWORD,
                     NULL, &stored, &bytes) != ERROR_SUCCESS) return prefs;
    prefs.coat = (stored & PrefGinger) ? CCCoatGinger : CCCoatBlack;
    prefs.audible = (stored & PrefSound) != 0;
    prefs.compactMenus = (stored & PrefFullSize) == 0;
    prefs.yarnEnabled = (stored & PrefHideYarn) == 0;
    for (unsigned i = 0; i < ARRAYSIZE(sizes); ++i) {
        if ((stored >> 8) == sizes[i]) prefs.zoom = sizes[i] / 100.0;
    }
    return prefs;
}

/** 保存用户明确选择的外观、声音或登录启动动作。 */
void tray_preference(Preferences *prefs, TrayAction action) {
    // 登录项单独交由操作系统管理，不重复记录在应用偏好里。
    if (action == TrayLogin) {
        toggle_login();
        return;
    }
    if (action == TrayBlack || action == TrayGinger) prefs->coat = action == TrayBlack ? CCCoatBlack : CCCoatGinger;
    else if (action == TraySound) prefs->audible = !prefs->audible;
    else if (action == TrayCompact) prefs->compactMenus = !prefs->compactMenus;
    else if (action == TrayYarn) prefs->yarnEnabled = !prefs->yarnEnabled;
    else if (action >= TraySmall && action <= TrayLargest) prefs->zoom = sizes[action - TraySmall] / 100.0;
    else return;
    DWORD stored = ((DWORD)(prefs->zoom * 100 + 0.5) << 8) | (prefs->audible ? PrefSound : 0) |
                   (prefs->coat == CCCoatGinger ? PrefGinger : 0) |
                   (prefs->compactMenus ? 0 : PrefFullSize) | (prefs->yarnEnabled ? 0 : PrefHideYarn);
    if (RegSetKeyValueW(HKEY_CURRENT_USER, settingsKey, L"Appearance", REG_DWORD,
                        &stored, sizeof(stored)) != ERROR_SUCCESS) {
        tray_notice(L"本次设置已生效，系统未能保存下次启动的偏好。");
    }
}
