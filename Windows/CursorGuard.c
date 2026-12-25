/**
 * 仅在用户开启圆点定位时运行的 Windows 光标保护进程。
 * 持有原始箭头副本，同时等待主动关闭、主程序退出或紧急组合键。
 * 不写入鼠标主题、不修改其他指针类型，也不与其他登录会话共享配置。
 */
#include "Desktop.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

/** 当前会话内部临时使用的普通箭头图案尺寸。 */
enum { DotSide = 32, DotHotspot = 15 };

/** 生成带深色边缘及暖白外圈的可见小点，动画停止后仍能定位。 */
static HCURSOR create_dot(void) {
    // 彩色图标要求按蓝、绿、红、透明度的预乘顺序提供像素。
    BITMAPINFO info = {0};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = DotSide;
    info.bmiHeader.biHeight = -DotSide;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void *data = NULL;
    HBITMAP color = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, &data, NULL, 0);
    if (!color) return NULL;
    uint32_t *pixels = data;
    BYTE maskBits[DotSide * DotSide / 8] = {0};
    for (int y = 0; y < DotSide; ++y) {
        for (int x = 0; x < DotSide; ++x) {
            double radius = hypot(x - DotHotspot, y - DotHotspot);
            uint32_t pixel = 0;
            if (radius <= 4.6) pixel = 0xfffff9eb;
            if (radius <= 3.4) pixel = 0xff171623;
            if (radius <= 1.3) pixel = 0xffffbf41;
            pixels[y * DotSide + x] = pixel;
            if (!pixel) maskBits[y * (DotSide / 8) + x / 8] |= (BYTE)(0x80 >> (x % 8));
        }
    }
    HBITMAP mask = CreateBitmap(DotSide, DotSide, 1, 1, maskBits);
    ICONINFO icon = {FALSE, DotHotspot, DotHotspot, mask, color};
    HCURSOR cursor = mask ? (HCURSOR)CreateIconIndirect(&icon) : NULL;
    if (mask) DeleteObject(mask);
    DeleteObject(color);
    return cursor;
}

/** 系统实际安装的指针图案，仅在替换和还原两个时刻采样。 */
typedef struct {
    /** 实际水平热点。 */
    DWORD x;
    /** 实际垂直热点。 */
    DWORD y;
    /** 系统调整后的宽度。 */
    LONG width;
    /** 系统调整后的高度。 */
    LONG height;
    /** 是否使用黑白掩码。 */
    bool monochrome;
    /** 从系统光标资源读取的完整像素，不包含任何屏幕内容。 */
    uint32_t *pixels;
} ArrowImage;

/** 获取当前普通箭头在系统完成缩放与格式转换后的真实图案。 */
static ArrowImage capture_arrow(void) {
    // 不假定系统保留输入的图标尺寸、调色或热点位置。
    ArrowImage image = {0};
    ICONINFO current = {0};
    HCURSOR arrow = LoadCursorW(NULL, IDC_ARROW);
    if (!arrow || !GetIconInfo(arrow, &current)) return image;
    HBITMAP source = current.hbmColor ? current.hbmColor : current.hbmMask;
    BITMAP bitmap = {0};
    if (source && GetObjectW(source, sizeof(bitmap), &bitmap) && bitmap.bmWidth > 0 &&
        bitmap.bmWidth <= 1024 && bitmap.bmHeight > 0 && bitmap.bmHeight <= 2048) {
        image.x = current.xHotspot;
        image.y = current.yHotspot;
        image.width = bitmap.bmWidth;
        image.height = bitmap.bmHeight;
        image.monochrome = !current.hbmColor;
        BITMAPINFO format = {0};
        format.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        format.bmiHeader.biWidth = image.width;
        format.bmiHeader.biHeight = -image.height;
        format.bmiHeader.biPlanes = 1;
        format.bmiHeader.biBitCount = 32;
        HDC dc = GetDC(NULL);
        if (dc) {
            image.pixels = calloc((size_t)image.width * image.height, sizeof(uint32_t));
            if (image.pixels && GetDIBits(dc, source, 0, (UINT)image.height,
                                         image.pixels, &format, DIB_RGB_COLORS) != image.height) {
                free(image.pixels);
                image.pixels = NULL;
            }
            ReleaseDC(NULL, dc);
        }
    }
    if (current.hbmColor) DeleteObject(current.hbmColor);
    if (current.hbmMask) DeleteObject(current.hbmMask);
    return image;
}

/** 用户主动切换了新主题时保留新值，仍为本程序的圆点时才归还旧图案。 */
static bool still_ours(const ArrowImage *installed) {
    // 读取暂时不可用时优先恢复已保存的原始箭头。
    ArrowImage current = capture_arrow();
    bool same = !current.pixels || (current.x == installed->x && current.y == installed->y &&
        current.width == installed->width && current.height == installed->height &&
        current.monochrome == installed->monochrome &&
        memcmp(installed->pixels, current.pixels, (size_t)current.width * current.height * sizeof(uint32_t)) == 0);
    free(current.pixels);
    return same;
}

/** 用当前会话和宿主进程号隔离握手事件。 */
static HANDLE session_event(DWORD owner, const wchar_t *suffix, bool create) {
    // 只有主进程创建事件，子进程不接受缺少握手的独立调用。
    wchar_t name[96];
    swprintf_s(name, 96, L"Local\\CatCursor.%lu.%ls", owner, suffix);
    if (!create) return OpenEventW(EVENT_MODIFY_STATE | SYNCHRONIZE, FALSE, name);
    HANDLE event = CreateEventW(NULL, TRUE, FALSE, name);
    if (event && GetLastError() == ERROR_ALREADY_EXISTS) {
        CloseHandle(event);
        return NULL;
    }
    return event;
}

/** 只在父进程为同一可执行程序时允许启动会话。 */
static bool is_owner(HANDLE process) {
    // 不接受任意进程作为生命周期来源。
    wchar_t ours[32768], other[32768];
    DWORD size = 32768;
    DWORD count = GetModuleFileNameW(NULL, ours, 32768);
    return count > 0 && count < 32768 && QueryFullProcessImageNameW(process, 0, other, &size) &&
           _wcsicmp(ours, other) == 0;
}

/** 独立等待宿主退出、停止信号或用户按下 Ctrl+Alt+Shift+K。 */
static GuardResult wait_for_restore(HANDLE owner, HANDLE stop) {
    // 主应用卡住时仍可通过还原进程的消息队列启动恢复。
    HANDLE handles[] = {owner, stop};
    for (;;) {
        DWORD result = MsgWaitForMultipleObjects(2, handles, FALSE, INFINITE, QS_ALLINPUT);
        if (result != WAIT_OBJECT_0 + 2) return GuardRestored;
        MSG msg;
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_HOTKEY || msg.message == WM_QUIT) return GuardEmergency;
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

/** 保存现有箭头后替换标准指针，无论主程序如何退出均尝试归还。 */
GuardResult guard_run(DWORD owner) {
    // 所有回滚条件就绪后才触碰系统箭头。
    HANDLE parent = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, owner);
    HANDLE stop = session_event(owner, L"Stop", false);
    HANDLE ready = session_event(owner, L"Ready", false);
    GuardResult result = GuardUnavailable;
    HCURSOR saved = NULL;
    bool key = false;
    if (!parent || !stop || !ready || !is_owner(parent)) goto cleanup;
    key = RegisterHotKey(NULL, 1, MOD_CONTROL | MOD_ALT | MOD_SHIFT | MOD_NOREPEAT, 'K') != 0;
    if (!key) goto cleanup;
    saved = (HCURSOR)CopyImage(LoadCursorW(NULL, IDC_ARROW), IMAGE_CURSOR, 0, 0, 0);
    if (!saved || WaitForSingleObject(parent, 0) != WAIT_TIMEOUT) goto cleanup;
    HCURSOR dot = create_dot();
    if (!dot || !SetSystemCursor(dot, OCR_NORMAL)) goto cleanup;
    ArrowImage installed = capture_arrow();
    if (installed.pixels && SetEvent(ready)) result = wait_for_restore(parent, stop);
    if (!installed.pixels || still_ours(&installed)) {
        // SetSystemCursor 接管传入句柄，回填失败时从用户设置重载。
        BOOL restored = SetSystemCursor(saved, OCR_NORMAL);
        saved = NULL;
        if (!restored && !SystemParametersInfoW(SPI_SETCURSORS, 0, NULL, 0)) result = GuardRestoreFailed;
    }
    free(installed.pixels);
cleanup:
    if (saved) DestroyCursor(saved);
    if (key) UnregisterHotKey(NULL, 1);
    if (ready) CloseHandle(ready);
    if (stop) CloseHandle(stop);
    if (parent) CloseHandle(parent);
    return result;
}

/** 请求会话结束并获取是否由紧急热键触发的结果。 */
GuardResult guard_stop(CursorGuard *guard) {
    // 最多等待两秒，超时后仍保留进程句柄供主循环跟进。
    if (!guard->process) return GuardRestored;
    SetEvent(guard->stop);
    if (WaitForSingleObject(guard->process, 2000) != WAIT_OBJECT_0) return GuardRestoreFailed;
    DWORD code = GuardRestoreFailed;
    GetExitCodeProcess(guard->process, &code);
    CloseHandle(guard->process);
    CloseHandle(guard->stop);
    *guard = (CursorGuard){0};
    return code <= GuardRestoreFailed ? (GuardResult)code : GuardRestoreFailed;
}

/** 从同一程序启动临时会话，确认替换成功后才更新菜单。 */
bool guard_start(CursorGuard *guard) {
    // 不提供任意程序路径或额外参数，正常启动时不创建保护进程。
    if (guard->process) return false;
    DWORD pid = GetCurrentProcessId();
    wchar_t path[32768], command[96];
    DWORD size = GetModuleFileNameW(NULL, path, 32768);
    if (!size || size == 32768) return false;
    swprintf_s(command, 96, L"CatCursor.exe --cursor-guard %lu", pid);
    HANDLE stop = session_event(pid, L"Stop", true);
    HANDLE ready = session_event(pid, L"Ready", true);
    STARTUPINFOW startup = {0};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION child = {0};
    if (!stop || !ready || !CreateProcessW(path, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &child)) {
        if (stop) CloseHandle(stop);
        if (ready) CloseHandle(ready);
        return false;
    }
    CloseHandle(child.hThread);
    guard->process = child.hProcess;
    guard->stop = stop;
    HANDLE signals[] = {ready, child.hProcess};
    DWORD result = WaitForMultipleObjects(2, signals, FALSE, 2500);
    CloseHandle(ready);
    if (result == WAIT_OBJECT_0) return true;
    guard_stop(guard);
    return false;
}
