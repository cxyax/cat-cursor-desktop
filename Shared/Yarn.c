/**
 * 毛线球物理在各显示器的局部地面上计算惯性与线头牵引，只在实际相接的边界允许滚动跨屏。
 * 通过宿主传入的虚拟桌面几何转换抓取和落爪坐标，不持有系统窗口或屏幕列表。
 */
#include "Yarn.h"
#include <math.h>

/** 与猫咪原画相同的地面纵深投影比例。 */
static const double depth = 0.375;
/** 球体半径用于确定滚动角度、落点与地面接触。 */
static const double radius = CC_YARN_RADIUS;
/** 在无法通往其他屏幕的边缘留出球体和投影的空间。 */
static const double margin = CC_YARN_RADIUS + 8;

/** 本次物理更新借用的显示器布局。 */
typedef struct {
    /** 各显示器在统一桌面坐标系中的位置和缩放。 */
    const CCYarnScreen *screens;
    /** 当前可用的显示器数量。 */
    size_t count;
    /** 鼠标及猫咪所在的屏幕下标。 */
    size_t pointer;
} YarnLayout;

/** 分轴检查接缝，横向与纵向显示器使用相同的边界规则。 */
typedef enum {
    /** 桌面的左右方向。 */
    YarnHorizontal,
    /** 桌面的上下方向。 */
    YarnVertical
} YarnDirection;

/** 把球心保留在桌面内，屏幕极小时退回中点。 */
static double bounded(double value, double size) {
    // 底边留出投影和线头，上边保留球体的浅色描边。
    return size < margin * 2 ? size / 2 : fmax(margin, fmin(size - margin, value));
}

/** 先还原桌面位置，再换算到目标屏幕的逻辑坐标，保留接缝处的实际距离。 */
static CCYarnKnot project(CCYarnKnot point, CCYarnScreen from, CCYarnScreen to) {
    // 同一屏幕的输入和绘制使用完全相同的局部坐标。
    if (from.identifier == to.identifier && from.scale == to.scale) return point;
    return (CCYarnKnot){(from.left - to.left + point.x * from.scale) / to.scale,
                        (from.top - to.top + point.y * from.scale) / to.scale};
}

/** 转移球体所属屏幕，保留滚动方向、抓取阶段和线头相对球心的形状。 */
static void relocate(CCYarn *b, YarnLayout layout, size_t index) {
    // 同一显示器改变分辨率或桌面位置时保持相对该屏左上角的位置。
    CCYarnScreen from = b->screen, to = layout.screens[index];
    bool reconfigured = from.identifier == to.identifier;
    if (reconfigured) {
        from.left = to.left;
        from.top = to.top;
        b->lastPointer = 0;
    }
    CCYarnKnot center = project((CCYarnKnot){b->x, b->y}, from, to);
    if (reconfigured) {
        center.x = bounded(center.x, to.width / to.scale);
        center.y = bounded(center.y, to.height / to.scale);
    }
    // 线节长度采用逻辑点，跨 DPI 时整体平移，避免突然拉长或收紧。
    for (int i = 0; i < CC_YARN_KNOTS; ++i) {
        b->knots[i].x += center.x - b->x;
        b->knots[i].y += center.y - b->y;
    }
    b->press = project(b->press, from, to);
    b->previousCat = project(b->previousCat, from, to);
    if (b->pending.paw) {
        CCYarnKnot hit = project((CCYarnKnot){b->pending.x, b->pending.y}, from, to);
        b->pending.x = hit.x;
        b->pending.y = hit.y;
    }
    b->x = center.x;
    b->y = center.y;
    b->screen = to;
    b->screenIndex = index;
    ++b->revision;
}

/** 每次找回或首次出现时，在靠右下方摆放一只带弯曲线头的球。 */
static void place(CCYarn *b, CCInput in, CCYarnKnot cat, YarnLayout layout) {
    // 使用正交的初始绕线方向，球面上能同时看到几组不同走向的纱线。
    *b = (CCYarn){ .ready = true, .lastTime = in.now, .revision = b->revision + 1,
        .screen = layout.screens[layout.pointer], .screenIndex = layout.pointer, .lastHeld = in.held,
        .x = bounded(in.width * 0.74, in.width), .y = bounded(in.height * 0.78, in.height),
        .axes = {{0.8, -0.6, 0}, {0.36, 0.48, -0.8}, {0.48, 0.64, 0.6}}, .previousCat = cat };
    for (int i = 0; i < CC_YARN_KNOTS; ++i) {
        b->knots[i].x = b->x + (i + 1) * radius * 0.2;
        b->knots[i].y = b->y + radius * (0.94 + 0.15 * sin(i * 0.62));
    }
}

/** 屏幕顺序变化时按标识重新关联，只有原屏幕已拔除时才在鼠标屏幕找回球。 */
static void sync_screen(CCYarn *b, CCInput in, CCYarnKnot cat, YarnLayout layout) {
    // 通常一次下标检查即可命中，屏幕重排才需要搜索。
    size_t index = b->screenIndex;
    if (index >= layout.count || layout.screens[index].identifier != b->screen.identifier) {
        index = 0;
        while (index < layout.count && layout.screens[index].identifier != b->screen.identifier) ++index;
    }
    if (!b->ready || in.now < b->lastTime || index == layout.count) {
        place(b, in, cat, layout);
        return;
    }
    b->screenIndex = index;
    CCYarnScreen current = layout.screens[index];
    if (current.left != b->screen.left || current.top != b->screen.top ||
        current.width != b->screen.width || current.height != b->screen.height ||
        current.scale != b->screen.scale) relocate(b, layout, index);
}

/** 接缝处只放开邻屏真实覆盖的范围，错位排列留下的空白仍按桌面外沿处理。 */
static double edge_limit(const CCYarn *b, YarnLayout layout, YarnDirection axis,
                         double target, double cross, size_t *destination) {
    // 远离边缘的常规滚动完全不需要遍历显示器。
    bool horizontal = axis == YarnHorizontal;
    CCYarnScreen here = b->screen;
    double length = (horizontal ? here.width : here.height) / here.scale;
    if (target >= margin && target <= length - margin) return target;
    bool lower = target < margin;
    double seam = horizontal ? here.left : here.top;
    if (!lower) seam += horizontal ? here.width : here.height;
    double along = (horizontal ? here.top : here.left) + cross * here.scale;
    for (size_t i = 0; i < layout.count; ++i) {
        if (i == b->screenIndex) continue;
        CCYarnScreen other = layout.screens[i];
        double opposite = horizontal ? other.left : other.top;
        if (lower) opposite += horizontal ? other.width : other.height;
        double start = horizontal ? other.top : other.left;
        double end = start + (horizontal ? other.height : other.width);
        if (fabs(opposite - seam) > 0.5 || along < start || along >= end) continue;
        // 中心越过接缝后才转移窗口；抓取时由指针屏幕直接决定归属。
        if (destination && (target < 0 || target >= length)) *destination = i;
        return target;
    }
    return bounded(target, length);
}

/** 沿单轴滚动，只有向屏幕外侧运动才产生一次反弹。 */
static void move_axis(CCYarn *b, YarnLayout layout, YarnDirection axis, double dt) {
    // 纵深速度投影到屏幕上后再判断上下接缝。
    bool horizontal = axis == YarnHorizontal;
    double *position = horizontal ? &b->x : &b->y;
    double *speed = horizontal ? &b->vx : &b->vy;
    double target = *position + *speed * dt * (horizontal ? 1 : depth);
    size_t next = b->screenIndex;
    *position = edge_limit(b, layout, axis, target, horizontal ? b->y : b->x, &next);
    if (next != b->screenIndex) relocate(b, layout, next);
    else if ((target - *position) * *speed > 0) *speed *= -0.72;
}

/** 距离短线段的最近点用于线头命中，避免把弯曲线段之间的空白当成玩具。 */
static double segment_distance(CCYarnKnot a, CCYarnKnot b, double x, double y) {
    // 将指针投影到线段内部，处理两个线结重叠的情形。
    double dx = b.x - a.x, dy = b.y - a.y;
    double t = ((x - a.x) * dx + (y - a.y) * dy) / fmax(0.0001, dx * dx + dy * dy);
    t = fmin(1, fmax(0, t));
    return hypot(x - a.x - t * dx, y - a.y - t * dy);
}

/** 仅球体和纱线是可交互区域，投影与其余背景保持穿透。 */
bool cc_yarn_contains(const CCYarn *b, double x, double y) {
    // 空中小球的命中区域跟着球心向上移动。
    if (!b || !b->ready) return false;
    if (hypot(x - b->x, y - (b->y - b->height)) <= radius + 2.6) return true;
    CCYarnKnot previous = {b->x, b->y + radius * 0.84};
    for (int i = 0; i < CC_YARN_KNOTS; ++i) {
        if (segment_distance(previous, b->knots[i], x, y) <= 3) return true;
        previous = b->knots[i];
    }
    return false;
}

/** 将地面位移转换为刚体滚动，并以有限线长拖动后续各个线结。 */
static void roll(CCYarn *b, double dx, double dy) {
    // 按滚动距离除以半径得到转角，绕垂直于行进方向的地面轴旋转。
    double travel = hypot(dx, dy);
    if (travel > 0.00001) {
        double u = -dy / travel, v = dx / travel;
        double c = cos(travel / radius), s = sin(travel / radius);
        for (int i = 0; i < 3; ++i) {
            CCYarnAxis a = b->axes[i];
            double projection = (u * a.x + v * a.y) * (1 - c);
            b->axes[i] = (CCYarnAxis){
                a.x * c + v * a.z * s + u * projection,
                a.y * c - u * a.z * s + v * projection,
                a.z * c + (u * a.y - v * a.x) * s
            };
        }
    }
    // 保留松弛部分，仅在一节被拉直时带动下一节。
    CCYarnKnot anchor = {b->x, b->y + radius * 0.84};
    for (int i = 0; i < CC_YARN_KNOTS; ++i) {
        CCYarnKnot *p = &b->knots[i];
        double x = p->x - anchor.x, y = (p->y - anchor.y) / depth;
        double distance = hypot(x, y), length = radius * (i ? 0.24 : 0.55);
        if (distance > length) {
            double curl = fmin(distance - length, length) * 0.45 * sin(i * 0.75);
            p->x = anchor.x + (length * x - curl * y) / distance;
            p->y = anchor.y + (length * y + curl * x) / distance * depth;
        }
        anchor = *p;
    }
}

/** 限制高速甩动的出手速度，保证低刷新率下仍能捕捉边界碰撞。 */
static void cap_speed(CCYarn *b, double maximum) {
    // 水平速度与地面纵深速度必须按同一比例缩放。
    double speed = hypot(b->vx, b->vy);
    if (speed <= maximum) return;
    b->vx *= maximum / speed;
    b->vy *= maximum / speed;
}

/** 合并猫咪朝向和接触位置，双爪拍击产生更大的水平冲量。 */
static void strike(CCYarn *b, CCImpact hit, const CCFrame *cat, bool reduced) {
    // 瞄准球边时略向碰撞点反方向偏转，左右爪有各自的出力方向。
    bool both = (hit.paw & CCButtonMiddle) || ((hit.paw & CCButtonLeft) && (hit.paw & CCButtonRight));
    double angle = cat->yaw + (both ? 0 : (hit.paw & CCButtonLeft ? 0.22 : -0.22));
    double dx = b->x - hit.x, dy = (b->y - hit.y) / depth;
    double bias = 0.45 / fmax(radius, hypot(dx, dy));
    double x = cos(angle) + bias * dx, y = sin(angle) + bias * dy;
    double impulse = (reduced ? 135 : 870) * (both ? 1.4 : 1) / fmax(0.1, hypot(x, y));
    b->vx = b->vx * 0.2 + x * impulse;
    b->vy = b->vy * 0.2 + y * impulse;
    b->lift = reduced ? 0 : 210;
    cap_speed(b, 1500);
}

/** 猫身经过球边时推开小球，主动瞄准、静止或减动时不抢走目标。 */
static void bump(CCYarn *b, CCYarnKnot cat, double dt, CCInput in) {
    // 用身体接近球体的法向速度计算碰撞，离开时不再重复施力。
    if (in.reducedMotion || in.overMenu || b->height > radius ||
        hypot(in.x - b->x, in.y - b->y) < radius + 28) return;
    double dx = b->x - cat.x, dy = (b->y + radius * 0.9 - cat.y) / depth;
    double gap = hypot(dx, dy);
    if (gap < 0.01 || gap >= radius + 11) return;
    double nx = dx / gap, ny = dy / gap;
    double approach = ((cat.x - b->previousCat.x) / dt - b->vx) * nx
        + ((cat.y - b->previousCat.y) / (depth * dt) - b->vy) * ny;
    if (approach <= 0) return;
    b->vx += nx * approach * 1.12;
    b->vy += ny * approach * 1.12;
    if (approach > 500) b->lift = fmax(b->lift, 90);
    cap_speed(b, 1500);
}

/** 按固定上限的时间片积分阻力、桌面回弹和垂直跳动。 */
static void advance(CCYarn *b, YarnLayout layout, double dt) {
    // 拆分低刷新率下的长时间片，提升快速抛球时的碰撞稳定性。
    int steps = (int)ceil(dt * 120);
    double h = dt / steps;
    for (int i = 0; i < steps; ++i) {
        double speed = hypot(b->vx, b->vy);
        if (speed > 0) {
            double ratio = fmax(0, speed * exp(-1.05 * h) - 46 * h) / speed;
            b->vx *= ratio;
            b->vy *= ratio;
        }
        // 第一轴跨屏后，第二轴直接在新的屏幕和倍率下推进。
        move_axis(b, layout, YarnHorizontal, h);
        move_axis(b, layout, YarnVertical, h);
        // 轻微的最后一次落地直接吸收，让静止时钟及时降频。
        if (b->height > 0 || b->lift > 0) {
            b->lift -= 1500 * h;
            b->height += b->lift * h;
            if (b->height <= 0) {
                b->height = 0;
                b->lift = b->lift < -90 ? -b->lift * 0.42 : 0;
            }
        }
    }
}

/** 区分短按与拖动，返回本帧是否刚放下球，避免放手时再次拍击。 */
static bool handle_grip(CCYarn *b, CCInput in, CCFrame *cat, double dt, YarnLayout layout) {
    // 只有从球体或线头开始的按下才能抓取，拖动桌面文件经过时不接手。
    uint32_t pressed = in.pressed | (in.held & ~b->lastHeld);
    b->lastHeld = in.held;
    CCYarnKnot mouse = project((CCYarnKnot){in.x, in.y}, layout.screens[layout.pointer], b->screen);
    if (b->grip == CCYarnFree && !in.overMenu && (pressed & CCButtonLeft) &&
        cc_yarn_contains(b, mouse.x, mouse.y)) {
        b->grip = CCYarnPressed;
        b->press = mouse;
        b->pressedAt = in.now;
        b->pending = (CCImpact){0};
        b->vx = b->vy = b->lift = 0;
        b->y -= b->height;
        b->height = 0;
    }
    bool down = (in.held & CCButtonLeft) != 0;
    if (b->grip == CCYarnPressed && ((down && in.now - b->pressedAt >= 0.22) ||
        hypot(mouse.x - b->press.x, mouse.y - b->press.y) > 4)) {
        b->grip = CCYarnHeld;
        b->pending = (CCImpact){0};
    }
    if (b->grip == CCYarnHeld) {
        // 先将上帧球心换算到指针屏幕，再估算速度，松手当帧也要接收最后一段移动。
        if (b->screenIndex != layout.pointer) relocate(b, layout, layout.pointer);
        double x = edge_limit(b, layout, YarnHorizontal, in.x, in.y, NULL);
        double y = edge_limit(b, layout, YarnVertical, in.y, in.x, NULL);
        double gain = 1 - exp(-dt / 0.06);
        b->vx += ((x - b->x) / dt - b->vx) * gain;
        b->vy += ((y - b->y) / (dt * depth) - b->vy) * gain;
        b->x = x;
        b->y = y;
        if (down && cat->action != CCStretch) {
            // 长按尚未产生移动时也要伸爪，正常拖动保留动作层的步态和静止计时。
            cat->action = CCStretch;
            cat->time = in.now - b->pressedAt;
        }
    }
    if (down || b->grip == CCYarnFree) return false;
    // 短按在落爪后松开时补发一次拍击，抓取后松开则继承最近的拖动速度。
    bool dropped = b->grip == CCYarnHeld;
    if (dropped) {
        if (in.reducedMotion || hypot(b->vx, b->vy) < 60) b->vx = b->vy = 0;
        cap_speed(b, 1100);
    } else if (b->pending.paw) strike(b, b->pending, cat, in.reducedMotion);
    b->grip = CCYarnFree;
    b->pending = (CCImpact){0};
    return dropped;
}

/** 逐帧组合拍击、拖动和自由滚动，静止后复用最后一次合成结果。 */
void cc_yarn_step(CCYarn *b, CCInput in, CCFrame *cat,
                  const CCYarnScreen *screens, size_t count, size_t pointerIndex) {
    // 屏幕热插拔期间不借用失效的屏幕或缩放。
    if (!screens || pointerIndex >= count || screens[pointerIndex].scale <= 0) return;
    YarnLayout layout = {screens, count, pointerIndex};
    CCYarnScreen pointer = screens[pointerIndex];
    CCYarnKnot center = {cat->x, cat->y + 24 * cat->artScale};
    sync_screen(b, in, center, layout);
    double dt = fmin(0.08, fmax(0.002, in.now - b->lastTime));
    CCYarnScreen oldScreen = b->screen;
    CCYarnKnot old = {b->x, b->y};
    double oldHeight = b->height;
    b->lastTime = in.now;
    bool dropped = handle_grip(b, in, cat, dt, layout);

    // 只转换碰撞所需的局部副本，猫咪和水波仍使用原来的屏幕坐标。
    center = project(center, pointer, b->screen);
    CCImpact hit = cat->impact;
    if (hit.paw && !in.overMenu && !dropped && b->grip != CCYarnHeld) {
        CCYarnKnot target = project((CCYarnKnot){hit.x, hit.y}, pointer, b->screen);
        hit.x = target.x;
        hit.y = target.y;
        if (cc_yarn_contains(b, hit.x, hit.y) || hypot(b->x - hit.x, b->y - hit.y) < radius + 10) {
            if (b->grip == CCYarnPressed) b->pending = hit;
            else strike(b, hit, cat, in.reducedMotion);
        }
    }
    CCYarnKnot mouse = {in.x, in.y};
    if (b->grip == CCYarnFree && !dropped && b->lastPointer == pointer.identifier) {
        CCYarnKnot local = project(mouse, pointer, b->screen);
        in.x = local.x;
        in.y = local.y;
        bump(b, center, dt, in);
    }
    b->lastPointer = pointer.identifier;
    b->previousCat = center;
    if (b->grip == CCYarnFree) advance(b, layout, dt);

    // 只将实际移动距离用于绕线旋转，跨屏原点变化不能被计入滚动。
    old = project(old, oldScreen, b->screen);
    if (b->x != old.x || b->y != old.y || b->height != oldHeight) {
        roll(b, b->x - old.x, (b->y - old.y) / depth);
        ++b->revision;
    }
    // 只有球、线或已开始的抓取可以接收鼠标，其余区域继续穿透。
    mouse = project(mouse, pointer, b->screen);
    b->interactive = b->grip != CCYarnFree ||
        (!in.overMenu && !in.held && cc_yarn_contains(b, mouse.x, mouse.y));
    if (b->grip != CCYarnFree || b->vx != 0 || b->vy != 0 || b->height > 0) cat->idleFPS = 0;
}
