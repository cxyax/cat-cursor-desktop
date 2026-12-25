/**
 * CatCore 为两个桌面端提供统一的追随与拖动步态、菜单避让、原画选帧、拍击水波与音效事件。
 * 宿主持有只读动画包，负责原生窗口、光标生命周期与时钟，所有绘制在界面线程完成。
 * 所有长度均为缩放前的逻辑点，原点在屏幕左上角，时间使用单调时钟秒数。
 */
#ifndef CAT_CURSOR_CORE_H
#define CAT_CURSOR_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/** 正方形透明窗口的逻辑边长，包含甩尾、伸爪与点击标记所需的留白。 */
#define CC_TILE 176

/** 独立水波透明窗的逻辑边长，可容纳双爪拍击的最大扩散范围。 */
#define CC_RIPPLE_TILE 112
/** 连续点击同时保留的波纹上限，限制小窗与缓冲区占用。 */
#define CC_RIPPLE_COUNT 5

/** 可在托盘切换的毛色。 */
typedef enum {
    /** 琥珀眼的黑猫。 */
    CCCoatBlack,
    /** 带深色条纹的橘猫。 */
    CCCoatGinger
} CCCoat;

/** 原生宿主汇总的鼠标按键位，允许同时按下多个键。 */
typedef enum {
    /** 左爪对应主键。 */
    CCButtonLeft = 1,
    /** 右爪对应次键。 */
    CCButtonRight = 2,
    /** 双爪对应中键。 */
    CCButtonMiddle = 4
} CCButton;

/** 猫咪在任意时刻的主动作。 */
typedef enum {
    /** 站立观察指针。 */
    CCIdle,
    /** 小步追随。 */
    CCWalk,
    /** 加速奔跑。 */
    CCRun,
    /** 原地坐下。 */
    CCSit,
    /** 伏下身体准备入睡。 */
    CCLie,
    /** 闭眼呼吸。 */
    CCSleep,
    /** 从睡眠中伸展醒来。 */
    CCWake,
    /** 朝点击位置拍爪。 */
    CCPounce,
    /** 按住主键移动时伸爪。 */
    CCStretch,
    /** 随滚轮翻身。 */
    CCRoll,
    /** 轻摇时眯眼撒娇。 */
    CCPurr,
    /** 快速来回摇晃后晕转。 */
    CCDizzy,
    /** 对音量变化或菜单呼唤作出回应。 */
    CCMeow,
    /** 宿主检测到系统等待光标。 */
    CCBusy
} CCAction;

/** 区分菜单主动试听与系统调音产生的自动回应。 */
typedef enum {
    /** 本帧没有呼唤。 */
    CCCallNone,
    /** 系统主音量变化，遵循互动音效开关。 */
    CCCallVolume,
    /** 主动试听已由宿主播放，此处只需配合张嘴。 */
    CCCallPreview
} CCCall;

/** 在交互或动作切换时提交一次的声音请求。 */
typedef enum {
    /** 本帧保持安静。 */
    CCSilent,
    /** 爪垫触地的短音。 */
    CCTapSound,
    /** 轻摇时发出的呼噜声。 */
    CCPurrSound,
    /** 呼唤时的猫叫。 */
    CCMeowSound,
    /** 调音或开启音效时的轻声回应。 */
    CCSoftMeowSound,
    /** 双爪同时落地。 */
    CCBothPawsSound,
    /** 拖动开始时的摩擦声。 */
    CCRubSound,
    /** 拖动结束时的落地声。 */
    CCDropSound,
    /** 翻滚一圈的短音。 */
    CCRollSound,
    /** 晕转倒地。 */
    CCFallSound,
    /** 刚入睡时的一次呼吸。 */
    CCSleepSound,
    /** 当前持续声音需要随动作中断。 */
    CCStopSound
} CCSound;

/** 一次落爪的原始目标和时间，不受后来鼠标移动影响。 */
typedef struct {
    /** 按下时的屏幕内横坐标。 */
    double x;
    /** 按下时的屏幕内纵坐标。 */
    double y;
    /** 原画中爪垫落地的时刻。 */
    double start;
    /** 综合菜单倍率和双爪加成的扩散尺度，零表示减动模式不绘制。 */
    double scale;
    /** 拍击的按键位，零表示空闲。 */
    uint32_t paw;
    /** 该次拍击已向音效和毛线球提交过冲量。 */
    bool delivered;
} CCImpact;

/** 本次动画采样需要的最小输入，不包含屏幕图像和键盘内容。 */
typedef struct {
    /** 当前单调时间。 */
    double now;
    /** 实际点击位置的水平坐标。 */
    double x;
    /** 实际点击位置的垂直坐标。 */
    double y;
    /** 当前屏幕的逻辑宽度。 */
    double width;
    /** 当前屏幕的逻辑高度。 */
    double height;
    /** 当前按住的按键位。 */
    uint32_t held;
    /** 两次采样之间按下过的按键位，保留短促点击。 */
    uint32_t pressed;
    /** 带方向的滚动量，触控板连续事件合并处理。 */
    double scroll;
    /** 正在使用系统忙碌指针。 */
    bool busy;
    /** 本帧猫叫的来源，避免主动试听和自动音效重复播放。 */
    CCCall call;
    /** 宿主已确认指针位于菜单上，且用户启用了自动缩小。 */
    bool overMenu;
    /** 减少动态效果时停用大幅度翻滚与摇晃。 */
    bool reducedMotion;
} CCInput;

/** 单只猫的连续运动记忆，换屏时只保留尚未结束的手势与步态。 */
typedef struct {
    /** 已记录第一个指针位置。 */
    bool ready;
    /** 上一帧的时钟读数。 */
    double lastTime;
    /** 最近一次交互的时间。 */
    double lastActive;
    /** 上次鼠标横坐标。 */
    double lastX;
    /** 上次鼠标纵坐标。 */
    double lastY;
    /** 身体中心横坐标。 */
    double bodyX;
    /** 身体中心纵坐标。 */
    double bodyY;
    /** 平滑后的移动速度。 */
    double speed;
    /** 转身角，正方向沿屏幕顺时针。 */
    double yaw;
    /** 猫想要朝向的运动方向。 */
    double heading;
    /** 随落脚距离推进的步态相位。 */
    double stride;
    /** 最近一次按下主键的横坐标。 */
    double downX;
    /** 最近一次按下主键的纵坐标。 */
    double downY;
    /** 当前是否已进入拖动。 */
    bool dragging;
    /** 最近一次实际拖动的时刻，短暂停顿时保持当前落脚相位。 */
    double dragMovedAt;
    /** 上一帧仍按住的鼠标键。 */
    uint32_t previousHeld;
    /** 当前出爪的按键位。 */
    uint32_t paw;
    /** 当前短动作类别。 */
    CCAction effect;
    /** 短动作启动时间。 */
    double started;
    /** 短动作到期时间。 */
    double until;
    /** 向反方向滚动时倒放原画翻滚序列。 */
    bool reverseRoll;
    /** 识别来回摇动所用的轴向。 */
    double shakeAxis;
    /** 本次单向挥动的累计距离。 */
    double sweep;
    /** 上一次确认换向的时间。 */
    double reversed;
    /** 有效的连续换向次数。 */
    int reversals;
    /** 摇晃反馈后允许下一次识别的时间。 */
    double shakeAfter;
    /** 上次显示的动作，用于识别唤醒。 */
    CCAction previous;
    /** 当前连续姿势的起点，切换时从第一帧开始。 */
    double actionSince;
    /** 菜单缩小的过渡进度，零为普通桌面，一为菜单尺寸。 */
    double menuBlend;
    /** 从主菜单移到子菜单的短间隙内保持紧凑的截止时间。 */
    double menuUntil;
    /** 近期的拍击记录，用于连续点击与离开后留在原处的水波。 */
    CCImpact impacts[CC_RIPPLE_COUNT];
    /** 环形记录下一次写入位置。 */
    unsigned nextImpact;
} CCState;

/** 单帧绘制快照。宿主只移动悬浮窗，永远不以该位置移动系统鼠标。 */
typedef struct {
    /** 当前主动作。 */
    CCAction action;
    /** 本次需要播放的声音。 */
    CCSound sound;
    /** 本帧刚触地的拍击，供毛线球判断是否命中。 */
    CCImpact impact;
    /** 当前身体中心横坐标。 */
    double x;
    /** 当前身体中心纵坐标。 */
    double y;
    /** 只作用于猫咪原画和爪尖的临时倍率，不改变鼠标或窗口尺寸。 */
    double artScale;
    /** 真实点击点相对身体的水平偏移。 */
    double aimX;
    /** 真实点击点相对身体的垂直偏移。 */
    double aimY;
    /** 身体朝向角。 */
    double yaw;
    /** 走跑或拖动时后腿的步态相位。 */
    double stride;
    /** 保持前爪伸出时，后腿是否仍在交替迈步。 */
    bool dragWalking;
    /** 当前短动作完成比例。 */
    double progress;
    /** 无交互秒数，用于自然过渡到睡眠。 */
    double rest;
    /** 当前姿势已持续的秒数，用于播放呼吸、眨眼与尾巴动画。 */
    double time;
    /** 反向滚动时反序采样翻滚原画。 */
    bool reverseRoll;
    /** 当前出爪的按键位。 */
    uint32_t paw;
    /** 建议的静止刷新率，零表示随屏幕刷新。 */
    int idleFPS;
} CCFrame;

/** 绑定随应用分发的只读猫咪原画包，内存由宿主持有到进程退出。 */
bool cc_open_art(const void *bytes, size_t length);

/** 将鼠标采样推进为动作和绘制快照。 */
CCFrame cc_step(CCState *state, CCInput input);

/** 提取指定水波窗当前需要绘制的落爪，尚未触地或过期时返回 false。 */
bool cc_ripple_at(const CCState *state, int index, CCImpact *impact);

/** 在独立的点击位置绘制半秒钟的椭圆扩散波纹。 */
void cc_paint_ripple(uint32_t *pixels, int side, const CCImpact *impact, double now);

/** 根据毛色、方向和动作进度取得可缓存的原画编号，零表示素材不可用。 */
uint32_t cc_sprite(const CCFrame *frame, CCCoat coat);

/** 输出指定原画的预乘 BGRA 像素，失败时宿主应保留系统指针。 */
bool cc_paint(uint32_t *pixels, int side, uint32_t sprite, const CCFrame *frame, bool dot);

/** 选择原站音效的资源名，不包含扩展名。每个宿主只从自己的播放线程调用。 */
const char *cc_sound_name(CCSound sound);

/** 原声音频不可用时合成备用短音所需的最大 WAV 字节数。 */
#define CC_WAVE_CAPACITY 36000

/** 向固定大小缓冲写入备用单声道 PCM WAV，返回有效字节数。 */
int cc_sound(CCSound sound, uint8_t *wave);

#endif
