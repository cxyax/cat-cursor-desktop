/**
 * 猫咪运动模块负责追随、拖拽步态、菜单避让、摇晃识别、落爪水波、动作音效和节能节奏。
 * 使用作者原画的动作时长与落爪坐标推进，不读系统事件，也不依赖具体刷新率。
 */
#include "Drawing.h"
#include <math.h>

/** 一整圈对应的弧度。 */
static const double circle = 6.283185307179586;

/** 将动作参数限制在允许范围，避免跨屏跳变和极端采样间隔放大反馈。 */
static double limit(double value, double low, double high) {
    // 极小屏幕两侧的安全距离发生重叠时，优先使用中线。
    return low > high ? (low + high) * 0.5 : fmin(high, fmax(low, value));
}

/** 以时间常数平滑靠近目标，让不同刷新率的屏幕具有相同的跟随感。 */
static double follow(double value, double target, double rate, double dt) {
    // 指数衰减在丢帧时也不会越过目标点。
    return target + (value - target) * exp(-rate * dt);
}

/** 统一记录可被下一次输入打断的短动作时间。 */
static void begin(CCState *s, CCAction effect, double now) {
    // 同一按键连续点击也从新的落爪时刻开始。
    s->effect = effect;
    s->started = now;
    s->until = now + cc_duration(effect, s->paw);
}

/** 从最近几次沿主轴反向移动的幅度和频率区分撒娇与晕转。 */
static CCSound shake(CCState *s, CCInput in, double dx, double dy) {
    // 拖动文件、辅助功能减动和过大的位置跳变都不触发摇晃。
    if (in.held || in.reducedMotion || in.now < s->shakeAfter || hypot(dx, dy) > 240) {
        s->sweep = 0;
        s->reversals = 0;
        return CCSilent;
    }
    if (fabs(dx) + fabs(dy) < 1) return CCSilent;
    // 第一段有效移动确定挥动方向，接受纵向和斜向来回摇动。
    if (in.now - s->reversed > 0.36 || s->sweep == 0) {
        s->shakeAxis = atan2(dy, dx);
        s->reversed = in.now;
        s->reversals = 0;
        s->sweep = hypot(dx, dy);
        return CCSilent;
    }
    double along = dx * cos(s->shakeAxis) + dy * sin(s->shakeAxis);
    if (s->sweep * along >= 0 || fabs(s->sweep) < 13) {
        s->sweep += along;
        return CCSilent;
    }
    // 忽略反向不足一个逻辑点的抖动，按整段速度判断强度。
    if (fabs(along) < 1) return CCSilent;
    double speed = fabs(s->sweep) / fmax(0.016, in.now - s->reversed);
    s->reversed = in.now;
    s->sweep = along;
    if (++s->reversals < 3) return CCSilent;
    bool fast = speed > 780;
    begin(s, fast ? CCDizzy : CCPurr, in.now);
    s->shakeAfter = s->until + 0.45;
    s->reversals = 0;
    return fast ? CCFallSound : CCPurrSound;
}

/** 将短按、持续拖拽、滚动和唤醒转换为互斥的动作请求。 */
static CCSound interact(CCState *s, CCInput in, double dx, double dy) {
    // 原生事件和按键快照合并，短于一帧的按下也能产生拍爪。
    uint32_t pressed = in.pressed | (in.held & ~s->previousHeld);
    s->previousHeld = in.held;
    if (pressed & CCButtonLeft) {
        s->downX = in.x;
        s->downY = in.y;
        s->dragging = false;
        s->dragMovedAt = 0;
    }
    s->dragging = (in.held & CCButtonLeft) &&
        (s->dragging || hypot(in.x - s->downX, in.y - s->downY) > 5);
    bool moved = fabs(dx) + fabs(dy) > 0.01;
    if (s->dragging && moved) s->dragMovedAt = in.now;
    if (moved || pressed || in.held || in.scroll != 0 || in.call || in.busy) {
        s->lastActive = in.now;
    }
    if (in.call == CCCallPreview) {
        // 主动试听直接在菜单操作中发声，动画不能再播一次。
        begin(s, CCMeow, in.now);
        return CCSilent;
    }
    if (pressed) {
        s->paw = pressed;
        begin(s, CCPounce, in.now);
        bool both = (pressed & CCButtonMiddle) || ((pressed & CCButtonLeft) && (pressed & CCButtonRight));
        return both ? CCBothPawsSound : CCTapSound;
    }
    if (in.call == CCCallVolume) {
        begin(s, CCMeow, in.now);
        return CCSoftMeowSound;
    }
    // 单次滚动完成整圈翻身，连续触控板事件不反复重置正在执行的动画。
    if (in.scroll != 0 && !in.reducedMotion && !s->dragging) {
        if (s->effect != CCRoll || in.now >= s->until) {
            s->reverseRoll = in.scroll < 0;
            begin(s, CCRoll, in.now);
            return CCRollSound;
        }
        return CCSilent;
    }
    if (moved && (s->previous == CCSleep || s->previous == CCLie)) {
        begin(s, CCWake, in.now);
    } else if (moved && s->effect == CCWake && s->speed > 85 && in.now - s->started > 0.12) {
        // 连续移动时及时从伸懒腰过渡到走跑，轻碰鼠标则保留完整苏醒动作。
        s->until = in.now;
    }
    return shake(s, in, dx, dy);
}

/** 只在动作边界触发拖动和休息音效，移动唤醒时停止睡眠声。 */
static CCSound transition_sound(CCAction previous, CCAction current) {
    // 持续同一动作时保持安静，避免随刷新频率反复播放。
    if (previous == current) return CCSilent;
    if (current == CCStretch) return CCRubSound;
    if (previous == CCStretch) return CCDropSound;
    if (current == CCSleep) return CCSleepSound;
    if (previous == CCSleep || previous == CCPurr || previous == CCDizzy) return CCStopSound;
    return CCSilent;
}

/** 按网页原有的 70 毫秒时间常数过渡到菜单尺寸，跨子菜单时避免突然放大。 */
static double menu_scale(CCState *s, CCInput in, double dt) {
    // 从一层菜单移向下一层时，允许经过短暂的空隙。
    if (in.overMenu) s->menuUntil = in.now + 0.08;
    double target = in.overMenu || in.now < s->menuUntil ? 1 : 0;
    if (in.reducedMotion || !s->ready) s->menuBlend = target;
    else s->menuBlend = follow(s->menuBlend, target, 1.0 / 0.07, dt);
    if (fabs(s->menuBlend - target) < 0.01) s->menuBlend = target;
    return 1 - 0.42 * s->menuBlend;
}

/** 记住按下坐标，到原画落爪帧再统一派发声音、碰撞和水波。 */
static void impacts(CCState *s, CCInput in, CCFrame *frame) {
    // 记录按下时的坐标与倍率，即使鼠标已经移走也不拖动旧波纹。
    if (frame->sound == CCTapSound || frame->sound == CCBothPawsSound) {
        double scale = frame->artScale * (frame->sound == CCBothPawsSound ? 1.4 : 1);
        s->impacts[s->nextImpact] = (CCImpact){
            .x = in.x, .y = in.y, .start = in.now + cc_hit_delay(frame->paw),
            .scale = in.reducedMotion ? 0 : scale, .paw = frame->paw
        };
        s->nextImpact = (s->nextImpact + 1) % CC_RIPPLE_COUNT;
        frame->sound = CCSilent;
    }
    // 从最早的记录开始消费，低帧率下同帧到期的动作延至下一帧各自触发。
    for (unsigned i = 0; i < CC_RIPPLE_COUNT; ++i) {
        CCImpact *hit = &s->impacts[(s->nextImpact + i) % CC_RIPPLE_COUNT];
        if (!hit->paw) continue;
        double elapsed = in.now - hit->start;
        if (elapsed >= 0.5 || (!hit->delivered && s->dragging && (hit->paw & CCButtonLeft))) {
            *hit = (CCImpact){0};
            continue;
        }
        if (in.reducedMotion) hit->scale = 0;
        if (elapsed < 0 || hit->scale > 0) frame->idleFPS = 0;
        if (elapsed < 0 || hit->delivered || frame->impact.paw) continue;
        hit->delivered = true;
        frame->impact = *hit;
        if (frame->sound == CCSilent && in.call != CCCallPreview) {
            bool both = (hit->paw & CCButtonMiddle) || ((hit->paw & CCButtonLeft) && (hit->paw & CCButtonRight));
            frame->sound = both ? CCBothPawsSound : CCTapSound;
        }
    }
}

/** 仅为已经落地且仍在半秒扩散期内的拍击显示独立水波。 */
bool cc_ripple_at(const CCState *state, int index, CCImpact *impact) {
    // 未触发的记录和减动模式不占用绘图缓冲。
    if (!state || !impact || index < 0 || index >= CC_RIPPLE_COUNT) return false;
    const CCImpact *hit = &state->impacts[index];
    if (!hit->delivered || hit->scale <= 0 || state->lastTime - hit->start >= 0.5) return false;
    *impact = *hit;
    return true;
}

/** 根据速度与休息时间选择持续姿势，直接操作优先于空闲动作。 */
static CCAction choose(const CCState *s, CCInput in, double rest) {
    // 持续按住主键时，伸展姿势接替最初的短促拍爪。
    if (s->dragging) return CCStretch;
    if (in.now < s->until) return s->effect;
    if (in.busy) return CCBusy;
    if (rest >= 6.5 + cc_duration(CCLie, 0)) return CCSleep;
    if (rest >= 6.5) return CCLie;
    if (rest >= 1.8) return CCSit;
    if (s->speed > (s->previous == CCRun ? 245 : 345)) return CCRun;
    if (s->speed > (s->previous == CCWalk ? 10 : 20)) return CCWalk;
    return CCIdle;
}

/** 约束追赶距离并处理屏幕边缘，使猫咪不挡住当前点击目标。 */
static double track(CCState *s, CCInput in, double distance, double dt) {
    // 原画的脚底在中心下方 24 点，地面纵深随作者的俯视投影压缩。
    double tx = limit(in.x - 39 * cos(s->heading), 36, in.width - 36);
    double ty = limit(in.y - 24 - 15 * sin(s->heading), 48, in.height - 36);
    if (hypot(tx - in.x, ty - in.y) < 28) {
        double side = in.x < in.width * 0.5 ? 1 : -1;
        tx = limit(in.x + side * 36, 36, in.width - 36);
    }
    if (s->menuBlend > 0) {
        // 菜单通常靠左排字，优先移到指针右上方，靠近屏幕边缘时换侧。
        double mx = in.x + (in.x + 67 < in.width ? 32 : -32);
        double my = in.y + (in.y < 72 ? 42 : -38);
        tx += (limit(mx, 28, in.width - 28) - tx) * s->menuBlend;
        ty += (limit(my, 30, in.height - 30) - ty) * s->menuBlend;
    }
    // 第一次显示和跨屏大跳跃直接定位，避免整块桌面上出现飞掠动画。
    if (!s->ready || distance > 360) {
        s->bodyX = tx;
        s->bodyY = ty;
        s->yaw = atan2((in.y - ty - 24) / 0.375, in.x - tx);
    }
    double oldX = s->bodyX;
    double oldY = s->bodyY;
    double rate = in.reducedMotion ? 85 : (s->dragging ? 43 : 26);
    s->bodyX = follow(oldX, tx, rate, dt);
    s->bodyY = follow(oldY, ty, rate, dt);
    double dx = in.x - s->bodyX;
    double dy = in.y - s->bodyY;
    double gap = hypot(dx, dy);
    // 指针和爪子必须始终落在透明小窗内，包括高速甩动时。
    if (gap > 57) {
        s->bodyX = in.x - dx * 57 / gap;
        s->bodyY = in.y - dy * 57 / gap;
    }
    if (hypot(dx, dy - 24) > 3) {
        double turn = remainder(atan2((dy - 24) / 0.375, dx) - s->yaw, circle);
        s->yaw += follow(0, turn, 21, dt);
    }
    return hypot(s->bodyX - oldX, s->bodyY - oldY);
}

/** 推进一帧状态，并向系统宿主提示何时可以降低唤醒频率。 */
CCFrame cc_step(CCState *s, CCInput in) {
    // 休眠恢复时舍弃陈旧速度，保留这一帧的真实输入。
    if (!s->ready || in.now - s->lastTime > 2 || in.now < s->lastTime) {
        // 跨屏只重定位猫身，持续按住的主键不能重新触发拍爪或打断拖动步态。
        bool carry = !s->ready && s->dragging && (in.held & CCButtonLeft);
        *s = (CCState){ .lastTime = in.now, .lastActive = in.now, .lastX = in.x, .lastY = in.y,
            .downX = in.x, .downY = in.y, .previousHeld = s->previousHeld, .dragging = carry,
            .heading = carry ? s->heading : 2.65, .stride = carry ? s->stride : 0,
            .dragMovedAt = carry ? s->dragMovedAt : 0, .previous = carry ? CCStretch : CCIdle,
            .actionSince = in.now };
    }
    double dt = limit(in.now - s->lastTime, 1.0 / 500, 0.1);
    double dx = in.x - s->lastX;
    double dy = in.y - s->lastY;
    double distance = hypot(dx, dy);
    if (distance > 0.3 && distance < 360) {
        double turn = remainder(atan2(dy, dx) - s->heading, circle);
        s->heading += follow(0, turn, 33, dt);
    }
    s->speed = follow(s->speed, fmin(distance / dt, 2200), 14, dt);
    CCFrame frame = {0};
    frame.sound = interact(s, in, dx, dy);
    frame.artScale = menu_scale(s, in, dt);
    double travel = track(s, in, distance, dt);
    frame.rest = in.now - s->lastActive;
    frame.action = choose(s, in, frame.rest);
    if (frame.sound == CCSilent && in.call != CCCallPreview) {
        frame.sound = transition_sound(s->previous, frame.action);
    }
    frame.progress = limit((in.now - s->started) / fmax(0.001, s->until - s->started), 0, 1);
    // 每个持续姿势独立计时，避免坐下、趴下和等待动画从中途开始。
    if (s->previous != frame.action) s->actionSince = in.now;
    frame.time = frame.action == CCLie ? frame.rest - 6.5 : in.now - s->actionSince;
    frame.x = s->bodyX;
    frame.y = s->bodyY;
    frame.yaw = s->yaw;
    frame.paw = s->paw;
    cc_align_paw(&frame, &in);
    frame.aimX = in.x - frame.x;
    frame.aimY = in.y - frame.y;
    // 拖动时前爪始终抓住目标，后腿按实际移动距离迈步；短暂的采样间隔不切回静止姿势。
    if (frame.action == CCStretch) {
        frame.dragWalking = s->dragMovedAt > 0 && in.now - s->dragMovedAt < 0.10;
        if (!frame.dragWalking && s->dragMovedAt > 0) frame.time = in.now - s->dragMovedAt - 0.10;
    }
    // 伸爪时原画后腿的步幅为正常行走的 85%，快速拖动仍限制换帧速度。
    if (frame.action == CCWalk || frame.action == CCRun || frame.dragWalking) {
        double stride = frame.dragWalking ? 32 * 0.85 : (frame.action == CCRun ? 80 : 32);
        double rate = in.reducedMotion ? 10 : 27;
        double moved = frame.dragWalking ? distance : travel;
        s->stride = fmod(s->stride + fmin(moved * circle / stride, dt * rate), circle);
    }
    frame.stride = s->stride;
    frame.reverseRoll = s->reverseRoll;
    // 静止时按原画采样密度降频，鼠标移动仍由宿主立即唤醒。
    if (frame.action == CCSleep) frame.idleFPS = 9;
    else if (frame.action == CCLie) frame.idleFPS = 16;
    else if (frame.action == CCSit || (frame.action == CCIdle && frame.rest > 0.6)) frame.idleFPS = 12;
    // 在静止指针下弹出或关闭菜单也要完整播放缩放过渡。
    if (s->menuBlend > 0 && s->menuBlend < 1) frame.idleFPS = 0;
    impacts(s, in, &frame);
    s->ready = true;
    s->previous = frame.action;
    s->lastX = in.x;
    s->lastY = in.y;
    s->lastTime = in.now;
    return frame;
}
