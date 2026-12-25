/**
 * Windows 桌面显示模块识别原生菜单，并用小型分层窗分别承载猫咪、毛线球和落爪水波。
 * 猫咪与毛线球独立选用所属显示器的原点和 DPI，不移动设备指针，只有毛线球开放局部鼠标命中。
 */
#include "Desktop.h"
#include <shellscalingapi.h>
#include <windowsx.h>
#include <math.h>
#include <stdlib.h>
#include <wchar.h>

/** 辅助窗与托盘主窗分开注册，销毁水波和玩具不会结束程序。 */
static const wchar_t effectClass[] = L"CatCursor.Desktop.Effect";

/** 辅助窗口只在球体与线头上接收点击，正在抓取时持续跟踪直到放手。 */
static LRESULT CALLBACK effect_proc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    // 水波没有交互上下文，窗口系统直接把鼠标传给下方应用。
    CatSurface *s = (CatSurface *)GetWindowLongPtrW(window, GWLP_USERDATA);
    switch (message) {
        case WM_NCCREATE:
            SetWindowLongPtrW(window, GWLP_USERDATA, (LONG_PTR)((CREATESTRUCTW *)lParam)->lpCreateParams);
            break;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_NCHITTEST: {
            if (!s || !s->yarn.interactive || s->yarn.screen.scale <= 0) return HTTRANSPARENT;
            if (s->yarn.grip != CCYarnFree) return HTCLIENT;
            const CCYarnScreen *owner = &s->yarn.screen;
            return cc_yarn_contains(&s->yarn, (GET_X_LPARAM(lParam) - owner->left) / owner->scale,
                                    (GET_Y_LPARAM(lParam) - owner->top) / owner->scale) ? HTCLIENT : HTTRANSPARENT;
        }
        case WM_LBUTTONDOWN:
            if (s) SetCapture(window);
            return 0;
        case WM_LBUTTONUP:
            if (GetCapture() == window) ReleaseCapture();
            return 0;
        case WM_DPICHANGED:
            // 跨屏后由主窗口统一重建目标 DPI 的位图。
            return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

/** 首次启动时注册透明辅助窗口，不创建任务栏条目或单独的事件循环。 */
bool surface_register(HINSTANCE instance) {
    // 标准箭头由现有光标会话统一管理。
    WNDCLASSW type = {0};
    type.hInstance = instance;
    type.lpfnWndProc = effect_proc;
    type.hCursor = LoadCursorW(NULL, IDC_ARROW);
    type.lpszClassName = effectClass;
    return RegisterClassW(&type) != 0;
}

/** 释放一层位图并按所有权决定是否销毁窗口，主窗口由应用入口管理。 */
static void release_layer(CatLayer *layer, bool owned) {
    // 销毁位图前必须先从设备上下文中移除。
    if (owned && layer->window) DestroyWindow(layer->window);
    if (layer->dc && layer->previous) SelectObject(layer->dc, layer->previous);
    if (layer->bitmap) DeleteObject(layer->bitmap);
    if (layer->dc) DeleteDC(layer->dc);
    *layer = (CatLayer){0};
}

/** 暂时收起一层，不回收后续点击会复用的位图。 */
static void hide_layer(CatLayer *layer) {
    // 不允许隐藏的窗口继续捕获鼠标。
    if (!layer->window) return;
    if (GetCapture() == layer->window) ReleaseCapture();
    if (IsWindowVisible(layer->window)) ShowWindow(layer->window, SW_HIDE);
}

/** 打开托盘、进入隐藏指针应用时立即收起辅助窗口并中断本次抓取。 */
void surface_hide_effects(CatSurface *s) {
    // 保留正常放置的球体，下次显示时可从原位置继续。
    hide_layer(&s->toy);
    s->yarn.grip = CCYarnFree;
    s->yarn.pending = (CCImpact){0};
    for (int i = 0; i < CC_RIPPLE_COUNT; ++i) hide_layer(&s->ripples[i]);
}

/** 找回毛线球或切换显示状态时清除上一次的运动与缓存版本。 */
void surface_reset_yarn(CatSurface *s) {
    // 下一帧按当前显示器的可用坐标重新放置。
    hide_layer(&s->toy);
    s->toy.sprite = 0;
    s->yarn = (CCYarn){0};
}

/** 暂停或退出时释放全部绘制资源和屏幕布局。 */
void surface_clear(CatSurface *s) {
    // 主窗口仍是托盘消息接收者，只释放其位图。
    surface_hide_effects(s);
    release_layer(&s->cat, false);
    release_layer(&s->toy, true);
    for (int i = 0; i < CC_RIPPLE_COUNT; ++i) release_layer(&s->ripples[i], true);
    free(s->screens);
    *s = (CatSurface){0};
}

/** 创建自上向下的预乘 BGRA 位图，窗口存在期间重复使用。 */
static bool allocate_layer(CatLayer *layer, HWND window, int side) {
    // 当前层的透明窗口必须已就绪，且位图不超过绘制内核的安全上限。
    if (!window || side <= 0 || side > 4096) return false;
    layer->window = window;
    layer->side = side;
    BITMAPINFO format = {0};
    format.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    format.bmiHeader.biWidth = side;
    format.bmiHeader.biHeight = -side;
    format.bmiHeader.biPlanes = 1;
    format.bmiHeader.biBitCount = 32;
    format.bmiHeader.biCompression = BI_RGB;
    layer->dc = CreateCompatibleDC(NULL);
    if (layer->dc) layer->bitmap = CreateDIBSection(layer->dc, &format, DIB_RGB_COLORS,
                                                   (void **)&layer->pixels, NULL, 0);
    if (layer->bitmap) layer->previous = SelectObject(layer->dc, layer->bitmap);
    if (!layer->previous || layer->previous == HGDI_ERROR) {
        layer->previous = NULL;
        release_layer(layer, false);
        return false;
    }
    return true;
}

/** 仅在首次显示时创建小窗，跨 DPI 时只换位图，保留正在抓取的窗口句柄。 */
static bool ensure_effect(CatLayer *layer, int side, CatSurface *toy) {
    // 先申请目标屏幕所需的位图，原窗口持有的鼠标捕获不受影响。
    if (layer->window) {
        if (layer->side == side) return true;
        CatLayer resized = {0};
        if (!allocate_layer(&resized, layer->window, side)) return false;
        release_layer(layer, false);
        *layer = resized;
        return true;
    }
    DWORD flags = WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TRANSPARENT;
    HWND window = CreateWindowExW(flags, effectClass, L"", WS_POPUP, 0, 0, side, side,
                                  NULL, NULL, GetModuleHandleW(NULL), toy);
    if (allocate_layer(layer, window, side)) return true;
    if (window) DestroyWindow(window);
    return false;
}

/** 枚举期间暂存新屏幕列表，完整取得后再替换现有缓存。 */
typedef struct {
    /** 按系统枚举顺序保存有效的桌面区域。 */
    CCYarnScreen *items;
    /** 已写入的显示器数量。 */
    size_t count;
    /** 用户选定的猫咪及玩具尺寸倍率。 */
    double zoom;
} ScreenList;

/** 记录显示器的实际像素矩形和按分层位图边长舍入后的精确倍率。 */
static BOOL CALLBACK collect_screen(HMONITOR monitor, HDC dc, LPRECT rect, LPARAM context) {
    // 无裁剪区域时系统直接返回虚拟桌面坐标，保留负坐标副屏。
    (void)dc;
    ScreenList *list = (ScreenList *)context;
    if (IsRectEmpty(rect)) return TRUE;
    CCYarnScreen *items = realloc(list->items, (list->count + 1) * sizeof(*items));
    if (!items) return FALSE;
    list->items = items;
    UINT xdpi = 96, ydpi = 96;
    if (FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &xdpi, &ydpi))) xdpi = 96;
    double scale = (double)lround(CC_TILE * list->zoom * xdpi / 96.0) / CC_TILE;
    items[list->count++] = (CCYarnScreen){ .identifier = (uintptr_t)monitor,
        .left = rect->left, .top = rect->top, .width = rect->right - rect->left,
        .height = rect->bottom - rect->top, .scale = scale };
    return TRUE;
}

/** 鼠标换屏时复用已知布局，显示配置变化或新增屏幕时再枚举一次。 */
static bool select_screen(CatSurface *s, HMONITOR monitor, double zoom) {
    // 屏幕列表不依赖鼠标移动频率，静止帧和常规跟随都不需要分配内存。
    if (!s->monitor) {
        ScreenList list = { .zoom = zoom };
        if (!EnumDisplayMonitors(NULL, NULL, collect_screen, (LPARAM)&list) || !list.count) {
            free(list.items);
            return false;
        }
        free(s->screens);
        s->screens = list.items;
        s->screenCount = list.count;
    }
    for (size_t i = 0; i < s->screenCount; ++i) {
        if (s->screens[i].identifier == (uintptr_t)monitor) {
            s->pointerIndex = i;
            return true;
        }
    }
    // 新显示器可能已收到指针，系统布局变更消息仍在排队。
    if (!s->monitor) return false;
    s->monitor = NULL;
    return select_screen(s, monitor, zoom);
}

/** 换屏时只更新猫咪的刷新率与位图，毛线球继续使用原来的窗口和物理状态。 */
static bool prepare(CatSurface *s, HWND window, HMONITOR monitor, double zoom) {
    // 跨屏拖动不能释放玩具窗口的鼠标捕获，也不能重置抓取和惯性。
    MONITORINFOEXW info = {0};
    info.cbSize = sizeof(info);
    if (!monitor || !GetMonitorInfoW(monitor, (MONITORINFO *)&info) ||
        !select_screen(s, monitor, zoom)) return false;
    DEVMODEW mode = {0};
    mode.dmSize = sizeof(mode);
    s->refresh = 60;
    if (EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode) && mode.dmDisplayFrequency > 1) {
        s->refresh = mode.dmDisplayFrequency > 240 ? 240 : mode.dmDisplayFrequency;
    }
    int side = (int)lround(CC_TILE * s->screens[s->pointerIndex].scale);
    if (s->cat.side != side) {
        release_layer(&s->cat, false);
        if (!allocate_layer(&s->cat, window, side)) return false;
    }
    s->motion.ready = false;
    s->nextMenuCheck = 0;
    s->monitor = monitor;
    return true;
}

/** 判断鼠标是否正指向系统弹出菜单、级联菜单或窗口菜单栏。 */
static bool menu_at(POINT mouse) {
    // 读取命中窗口的类与菜单栏几何信息，不读取菜单项标题。
    HWND hit = WindowFromPoint(mouse);
    if (!hit) return false;
    wchar_t name[64] = {0};
    if (GetClassNameW(hit, name, ARRAYSIZE(name)) && wcscmp(name, L"#32768") == 0) return true;
    HWND root = GetAncestor(hit, GA_ROOT);
    if (!root || !GetMenu(root)) return false;
    MENUBARINFO bar = {0};
    bar.cbSize = sizeof(bar);
    return GetMenuBarInfo(root, OBJID_MENU, 0, &bar) && PtInRect(&bar.rcBar, mouse);
}

/** 将显示器内的逻辑中心换算为当前图层的左上角物理像素。 */
static POINT placement(const CCYarnScreen *screen, const CatLayer *layer, double x, double y) {
    // 以实际所属屏幕为基准，猫咪和毛线球可以位于不同倍率的显示器。
    return (POINT){lround(screen->left + x * screen->scale - layer->side * 0.5),
                   lround(screen->top + y * screen->scale - layer->side * 0.5)};
}

/** 提交变更的像素或只平移窗口，同一姿态跨多个刷新周期时复用 DWM 内容。 */
static bool present(CatLayer *layer, POINT destination, bool changed, HWND below) {
    // 首次显示必须先上传完整位图，避免空白窗口短暂闪烁。
    if (changed) {
        POINT origin = {0, 0};
        SIZE size = {layer->side, layer->side};
        BLENDFUNCTION alpha = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        if (!UpdateLayeredWindow(layer->window, NULL, &destination, &size, layer->dc,
                                 &origin, 0, &alpha, ULW_ALPHA)) return false;
    } else if (destination.x != layer->origin.x || destination.y != layer->origin.y) {
        if (!SetWindowPos(layer->window, NULL, destination.x, destination.y, 0, 0,
                          SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOZORDER)) return false;
    }
    layer->origin = destination;
    if (!IsWindowVisible(layer->window)) {
        ShowWindow(layer->window, SW_SHOWNOACTIVATE);
        if (below) SetWindowPos(layer->window, below, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    return true;
}

/** 根据鼠标命中更新玩具的穿透状态，只在球面或线头改变时绘制。 */
static void present_yarn(CatSurface *s) {
    // 可选玩具层失败时不影响系统指针和主窗口。
    CatLayer *toy = &s->toy;
    const CCYarnScreen *owner = &s->yarn.screen;
    if (!ensure_effect(toy, (int)lround(CC_TILE * owner->scale), s)) {
        hide_layer(toy);
        return;
    }
    LONG_PTR style = GetWindowLongPtrW(toy->window, GWL_EXSTYLE);
    bool transparent = (style & WS_EX_TRANSPARENT) != 0;
    if (transparent == s->yarn.interactive) {
        LONG_PTR next = transparent ? style & ~(LONG_PTR)WS_EX_TRANSPARENT : style | WS_EX_TRANSPARENT;
        SetWindowLongPtrW(toy->window, GWL_EXSTYLE, next);
    }
    bool changed = toy->sprite != s->yarn.revision;
    if (changed) cc_paint_yarn(toy->pixels, toy->side, &s->yarn);
    POINT point = placement(owner, toy, s->yarn.x, s->yarn.y);
    if (present(toy, point, changed, s->cat.window)) toy->sprite = s->yarn.revision;
    else hide_layer(toy);
}

/** 使用有限数量的透明小窗保留连续点击留下的水波。 */
static void present_ripples(CatSurface *s, double now) {
    // 每一圈使用自己的落爪原点，时间结束后收起等待复用。
    const CCYarnScreen *screen = &s->screens[s->pointerIndex];
    for (int i = 0; i < CC_RIPPLE_COUNT; ++i) {
        CCImpact hit;
        CatLayer *layer = &s->ripples[i];
        if (!cc_ripple_at(&s->motion, i, &hit)) {
            if (layer->window && IsWindowVisible(layer->window)) hide_layer(layer);
            continue;
        }
        if (!ensure_effect(layer, (int)lround(CC_RIPPLE_TILE * screen->scale), NULL)) continue;
        cc_paint_ripple(layer->pixels, layer->side, &hit, now);
        if (!present(layer, placement(screen, layer, hit.x, hit.y), true, s->cat.window)) hide_layer(layer);
    }
}

/** 采样真实系统指针，推进猫咪、玩具和水波并提交各自发生变化的图层。 */
SurfaceResult surface_draw(CatSurface *s, HWND window, CCInput in, double zoom,
                           CCCoat coat, bool compactMenus, bool yarnEnabled, CCFrame *pose) {
    // 应用主动隐藏光标时，所有伴随窗口同时收起。
    CURSORINFO cursor = {0};
    cursor.cbSize = sizeof(cursor);
    if (!GetCursorInfo(&cursor) || !(cursor.flags & CURSOR_SHOWING)) {
        if (IsWindowVisible(window)) ShowWindow(window, SW_HIDE);
        surface_hide_effects(s);
        s->motion = (CCState){0};
        return SurfaceHidden;
    }
    POINT mouse = cursor.ptScreenPos;
    HMONITOR monitor = MonitorFromPoint(mouse, MONITOR_DEFAULTTONEAREST);
    if (!monitor || (s->monitor != monitor && !prepare(s, window, monitor, zoom))) return SurfaceFailed;
    const CCYarnScreen *screen = &s->screens[s->pointerIndex];
    in.x = (mouse.x - screen->left) / screen->scale;
    in.y = (mouse.y - screen->top) / screen->scale;
    in.width = screen->width / screen->scale;
    in.height = screen->height / screen->scale;
    if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) in.held |= CCButtonLeft;
    if (GetAsyncKeyState(VK_RBUTTON) & 0x8000) in.held |= CCButtonRight;
    if (GetAsyncKeyState(VK_MBUTTON) & 0x8000) in.held |= CCButtonMiddle;
    in.busy = cursor.hCursor == LoadCursorW(NULL, IDC_WAIT) || cursor.hCursor == LoadCursorW(NULL, IDC_APPSTARTING);
    // 限制菜单查询频率，用户关闭自动缩小时完全跳过。
    if (compactMenus && (in.pressed || in.now >= s->nextMenuCheck)) {
        s->overMenu = menu_at(mouse);
        s->nextMenuCheck = in.now + 1.0 / 30;
    }
    in.overMenu = compactMenus && s->overMenu;
    *pose = cc_step(&s->motion, in);
    if (yarnEnabled) cc_yarn_step(&s->yarn, in, pose, s->screens, s->screenCount, s->pointerIndex);

    // 定位点使用原生光标，缩放只作用于猫咪纹理。
    CatLayer *cat = &s->cat;
    POINT destination = placement(screen, cat, pose->x, pose->y);
    uint32_t sprite = cc_sprite(pose, coat);
    if (!sprite) return SurfaceFailed;
    bool changed = sprite != cat->sprite || cat->artScale != pose->artScale;
    if (changed && !cc_paint(cat->pixels, cat->side, sprite, pose, false)) return SurfaceFailed;
    if (!present(cat, destination, changed, NULL)) return SurfaceFailed;
    cat->sprite = sprite;
    cat->artScale = pose->artScale;
    if (yarnEnabled) present_yarn(s);
    present_ripples(s, in.now);
    return SurfacePresented;
}
