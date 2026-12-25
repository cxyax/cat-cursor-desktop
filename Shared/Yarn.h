/**
 * 桌面毛线球使用独立的所属屏幕和局部逻辑坐标，负责跨屏抓取、惯性、反弹和线头约束。
 * 宿主提供虚拟桌面布局、鼠标快照与落爪事件，并按球所在的显示器定位透明窗。
 */
#ifndef CAT_CURSOR_YARN_H
#define CAT_CURSOR_YARN_H

#include "CatCore.h"

/** 与原画导出比例匹配的毛线球半径，不含浅色描边。 */
#define CC_YARN_RADIUS 14
/** 用有限个线结模拟受球体牵引的短线头。 */
#define CC_YARN_KNOTS 15

/** 区分地面滚动、等待短按判定和跟随拖动三种状态。 */
typedef enum {
    /** 可以自由滚动或停在原位。 */
    CCYarnFree,
    /** 鼠标已按住球体，等待区分拍击与拖动。 */
    CCYarnPressed,
    /** 球体已被抓起，松开时继承移动速度。 */
    CCYarnHeld
} CCYarnGrip;

/** 单个显示器在虚拟桌面中的实际区域，坐标向右、向下递增，允许负原点。 */
typedef struct {
    /** 系统显示器标识，屏幕枚举顺序变化时仍能找回原屏幕。 */
    uint64_t identifier;
    /** 屏幕左边界的桌面坐标。 */
    double left;
    /** 屏幕上边界的桌面坐标。 */
    double top;
    /** 屏幕在桌面坐标系内的宽度。 */
    double width;
    /** 屏幕在桌面坐标系内的高度。 */
    double height;
    /** 每个逻辑点对应的桌面单位数，已包含用户尺寸和系统缩放。 */
    double scale;
} CCYarnScreen;

/** 线头在桌面上的一个约束点。 */
typedef struct {
    /** 相对当前屏幕左侧的逻辑距离。 */
    double x;
    /** 相对当前屏幕顶部的逻辑距离。 */
    double y;
} CCYarnKnot;

/** 球体绕线方向的一个单位基向量，用于从可见球面反推纱线位置。 */
typedef struct {
    /** 在画面水平方向的分量。 */
    double x;
    /** 在画面垂直方向的分量。 */
    double y;
    /** 朝向观察者的分量。 */
    double z;
} CCYarnAxis;

/** 所有显示器共用一颗毛线球，静止后不再重绘。 */
typedef struct {
    /** 球体已经完成初始摆放。 */
    bool ready;
    /** 当前承载球心的屏幕，独立于指针和猫咪。 */
    CCYarnScreen screen;
    /** 宿主用此下标选择本帧绘制球体的显示器。 */
    size_t screenIndex;
    /** 上一帧指针所在的屏幕，切换时避免产生虚假的碰撞速度。 */
    uint64_t lastPointer;
    /** 透明窗口此刻能否接收鼠标操作。 */
    bool interactive;
    /** 当前抓取阶段。 */
    CCYarnGrip grip;
    /** 上次更新的单调时间。 */
    double lastTime;
    /** 球心静止时在桌面上的横坐标。 */
    double x;
    /** 球心静止时在桌面上的纵坐标。 */
    double y;
    /** 球体离地高度，绘制时保留地面投影。 */
    double height;
    /** 横向滚动速度。 */
    double vx;
    /** 沿桌面纵深方向的滚动速度。 */
    double vy;
    /** 沿高度方向的弹跳速度。 */
    double lift;
    /** 最初按住毛线球的时间。 */
    double pressedAt;
    /** 按下球体或线头的原始位置。 */
    CCYarnKnot press;
    /** 用户长按期间暂缓的拍击，拖动后取消。 */
    CCImpact pending;
    /** 上一帧鼠标按键，兼容只收到状态而没有按下事件的情况。 */
    uint32_t lastHeld;
    /** 上次猫身投影，计算接近球体时的冲量。 */
    CCYarnKnot previousCat;
    /** 球体局部坐标系，随实际滚动距离旋转。 */
    CCYarnAxis axes[3];
    /** 从球体到线端按顺序排列的线结。 */
    CCYarnKnot knots[CC_YARN_KNOTS];
    /** 可见形态变化时递增，供宿主跳过重复绘制。 */
    uint32_t revision;
} CCYarn;

/** 判断指定逻辑点是否落在球或线头上，不把透明留白和投影算作点击区域。 */
bool cc_yarn_contains(const CCYarn *ball, double x, double y);

/** 按指针所在屏幕接收输入，借用本帧显示器列表推进毛线球，返回时不保存数组指针。 */
void cc_yarn_step(CCYarn *ball, CCInput input, CCFrame *cat,
                  const CCYarnScreen *screens, size_t count, size_t pointerIndex);

/** 以球体静止时的中心为锚点，在原生透明位图上合成纱线、阴影和球面。 */
void cc_paint_yarn(uint32_t *pixels, int side, const CCYarn *ball);

#endif
