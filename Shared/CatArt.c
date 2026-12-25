/**
 * 猫咪原画模块读取 Cat Cursor 的离线动作包。宿主在界面线程绑定只读资源，
 * 本模块只解析目录和所需的单帧，按步距切换拖动原画，按显示比例换算爪尖触点，不访问文件。
 */
#include "Drawing.h"
#include <math.h>
#include <string.h>

/** 素材包中的动作顺序，左右爪和双爪分别保留独立的落点与时长。 */
typedef enum {
    /** 站立眨眼。 */
    ArtIdle,
    /** 走路。 */
    ArtWalk,
    /** 奔跑。 */
    ArtRun,
    /** 坐姿。 */
    ArtSit,
    /** 从坐姿趴下。 */
    ArtLie,
    /** 睡眠呼吸与睡眠符号。 */
    ArtSleep,
    /** 苏醒。 */
    ArtWake,
    /** 左前爪拍击。 */
    ArtLeft,
    /** 右前爪拍击。 */
    ArtRight,
    /** 双前爪同时拍击。 */
    ArtBoth,
    /** 伸展身体。 */
    ArtStretch,
    /** 向前翻滚。 */
    ArtRoll,
    /** 伴随爱心的撒娇转圈。 */
    ArtPurr,
    /** 晕转后倒地。 */
    ArtDizzy,
    /** 带气泡的猫叫。 */
    ArtMeow,
    /** 等待时的转圈提示。 */
    ArtLoading,
    /** 双前爪保持抓取，后腿随拖动步距交替支撑。 */
    ArtDragWalk,
    /** 素材目录应当包含的动作总数。 */
    ArtCount
} ArtClip;

/** 同一动作下连续存储的方向和时间采样信息。 */
typedef struct {
    /** 在单种毛色中的第一帧下标。 */
    uint32_t first;
    /** 每个方向所含的帧数。 */
    uint16_t frames;
    /** 视角数，三个视角依次为正面、偏右和偏左，其余为等距整圈。 */
    uint16_t views;
    /** 本段原画完整播放的秒数。 */
    double duration;
    /** 爪子与目标接触的采样帧，非拍击动作没有接触帧。 */
    uint16_t hit;
} ClipInfo;

/** 版本一固定的颜色表容量，透明色、主体颜色与描边均以预乘格式保存。 */
#define COLOR_COUNT 16256u
/** 头部和每段动作目录之后紧接按帧编号排列的偏移表。 */
#define DIRECTORY_SIZE (24u + 12u * ArtCount)

/** 宿主持有的只读素材首地址，目录验证通过后才设置。 */
static const uint8_t *pack;
/** 资源的总字节数，解码前验证每张原画的范围。 */
static size_t packSize;
/** 跳过目录、偏移表与调色板后的第一张原画位置。 */
static size_t dataStart;
/** 每种毛色的总帧数，切换毛色时不改变播放位置。 */
static uint32_t perCoat;
/** 按动作查找时间与朝向信息。 */
static ClipInfo clips[ArtCount];
/** 共用颜色表，按字节读入一次后直接使用本机小端像素。 */
static uint32_t colors[COLOR_COUNT];
/** 最近完成解码的帧号，零表示尚无可用帧。 */
static uint32_t cached;
/** 唯一的解码画布，桌面动画和设置预览在同一界面线程上顺序调用。 */
static CCImage image;

/** 从字节流读取小端短整数，允许帧头位于未对齐的地址。 */
static inline uint16_t read16(const uint8_t *p) {
    // 宿主架构均为小端，使用复制避免未对齐指针解引用。
    uint16_t value;
    memcpy(&value, p, sizeof(value));
    return value;
}

/** 从帧目录或原始像素流读取小端四字节值。 */
static inline uint32_t read32(const uint8_t *p) {
    // 调色板未覆盖的颜色也采用相同字节序。
    uint32_t value;
    memcpy(&value, p, sizeof(value));
    return value;
}

/** 仅在启动时解析资源布局，失败时不让宿主进入光标替换流程。 */
bool cc_open_art(const void *bytes, size_t length) {
    // 校验包版本、画布、采样倍率和两种毛色的共同约定。
    const uint8_t *p = bytes;
    if (!p || pack || length < DIRECTORY_SIZE || length > UINT32_MAX ||
        memcmp(p, "CCAT0001", 8) || read16(p + 8) != CC_TILE ||
        read16(p + 10) != CC_ART_SCALE || read16(p + 12) != ArtCount ||
        read16(p + 14) != 2 || read32(p + 20) != COLOR_COUNT) return false;

    // 每个动作必须完整覆盖各个方向，防止跨段误读和无效的落爪时间。
    uint32_t count = read32(p + 16), next = 0;
    if (!count || count > (length - DIRECTORY_SIZE) / 8) return false;
    for (int i = 0; i < ArtCount; ++i) {
        const uint8_t *entry = p + 24 + i * 12;
        ClipInfo c = {read32(entry), read16(entry + 4), read16(entry + 6),
                      read16(entry + 8) / 1000.0, read16(entry + 10)};
        if (c.first != next || c.frames < 2 || !c.views || c.duration <= 0 ||
            c.frames > (count - next) / c.views) return false;
        if (i >= ArtLeft && i <= ArtBoth && (!c.hit || c.hit >= c.frames - 1)) return false;
        clips[i] = c;
        next += (uint32_t)c.frames * c.views;
    }
    size_t palette = DIRECTORY_SIZE + (2u * count + 1u) * sizeof(uint32_t);
    if (next != count || palette > length || sizeof(colors) > length - palette) return false;
    dataStart = palette + sizeof(colors);
    if (read32(p + DIRECTORY_SIZE) != dataStart ||
        read32(p + palette - sizeof(uint32_t)) != length) return false;
    // 仅将高频颜色复制到对齐的数组，原画保留在系统映射里。
    memcpy(colors, p + palette, sizeof(colors));
    perCoat = count;
    packSize = length;
    pack = p;
    return true;
}

/** 把桌面交互映射到作者的动作片段。 */
static ArtClip clip_for(CCAction action, uint32_t paw) {
    // 同时按下左右键时也采用双爪姿势。
    switch (action) {
        case CCWalk: return ArtWalk;
        case CCRun: return ArtRun;
        case CCSit: return ArtSit;
        case CCLie: return ArtLie;
        case CCSleep: return ArtSleep;
        case CCWake: return ArtWake;
        case CCPounce:
            if ((paw & CCButtonMiddle) || ((paw & CCButtonLeft) && (paw & CCButtonRight))) return ArtBoth;
            return (paw & CCButtonRight) ? ArtRight : ArtLeft;
        case CCStretch: return ArtStretch;
        case CCRoll: return ArtRoll;
        case CCPurr: return ArtPurr;
        case CCDizzy: return ArtDizzy;
        case CCMeow: return ArtMeow;
        case CCBusy: return ArtLoading;
        case CCIdle: return ArtIdle;
    }
    return ArtIdle;
}

/** 用素材携带的动作长度驱动状态机，保证收爪和叫声气泡播放完整。 */
double cc_duration(CCAction action, uint32_t paw) {
    // 两种毛色共用同一份时长表。
    return clips[clip_for(action, paw)].duration;
}

/** 以落爪帧为音效、水波及毛线球碰撞提供同一个时间基准。 */
double cc_hit_delay(uint32_t paw) {
    // 非循环拍击的最后一帧对应完整动作时长。
    const ClipInfo *clip = &clips[clip_for(CCPounce, paw)];
    return clip->frames > 1 ? clip->duration * clip->hit / (clip->frames - 1) : 0;
}

/** 将屏幕上向右为零的朝向换算为原画中正面朝下的视角。 */
static uint32_t view_index(const ClipInfo *c, double yaw) {
    // 静坐与表情动作保留正面视角，避免朝后遮住眼睛和气泡。
    if (c->views == 3) {
        double horizontal = cos(yaw);
        if (horizontal > 0.32) return 1;
        if (horizontal < -0.32) return 2;
        return 0;
    }
    double turns = 0.25 - yaw / 6.283185307179586;
    return (uint32_t)lround((turns - floor(turns)) * c->views) % c->views;
}

/** 按实际步距、动作进度或静止时长采样，循环片段不重复最后一帧。 */
static uint32_t sample_index(const ClipInfo *c, const CCFrame *frame) {
    // 翻滚已由原画完成整圈旋转，只需按滚轮符号决定播放顺序。
    double phase;
    switch (frame->action) {
        case CCStretch:
            // 停手后恢复原有的伸爪呼吸循环，不继续原地踏步。
            phase = frame->dragWalking ? frame->stride / 6.283185307179586 : frame->time / c->duration;
            break;
        case CCWalk:
        case CCRun: phase = frame->stride / 6.283185307179586; break;
        case CCRoll: phase = frame->reverseRoll ? 1 - frame->progress : frame->progress; break;
        case CCLie: return (uint32_t)lround(fmin(1, frame->time / c->duration) * (c->frames - 1));
        case CCWake:
        case CCPounce:
        case CCPurr:
        case CCDizzy:
        case CCMeow: return (uint32_t)lround(frame->progress * (c->frames - 1));
        default: phase = frame->time / c->duration; break;
    }
    return (uint32_t)((phase - floor(phase)) * c->frames) % c->frames;
}

/** 返回从一开始的原画编号，供宿主跳过重复像素合成。 */
uint32_t cc_sprite(const CCFrame *frame, CCCoat coat) {
    // 先确定片段和视角，再在该方向内取帧。
    if (!pack || !frame || (coat != CCCoatBlack && coat != CCCoatGinger)) return 0;
    ArtClip clip = frame->action == CCStretch && frame->dragWalking
        ? ArtDragWalk : clip_for(frame->action, frame->paw);
    const ClipInfo *c = &clips[clip];
    uint32_t base = coat == CCCoatGinger ? perCoat : 0;
    return 1 + base + c->first + view_index(c, frame->yaw) * c->frames + sample_index(c, frame);
}

/** 定位单帧并验证边界，用相邻偏移限制本次读取的最大长度。 */
static const uint8_t *find_frame(uint32_t sprite, const uint8_t **end) {
    // 即使包被截断也不能读取相邻资源。
    if (!pack || !sprite || sprite > 2 * perCoat) return NULL;
    const uint8_t *slot = pack + DIRECTORY_SIZE + (sprite - 1) * 4;
    uint32_t first = read32(slot), last = read32(slot + 4);
    if (first < dataStart || first >= last || last > packSize || last - first <= 12) return NULL;
    *end = pack + last;
    return pack + first;
}

/** 从落爪姿势得到实际接触点，拍击后平滑回到追随位置。 */
void cc_align_paw(CCFrame *frame, const CCInput *input) {
    // 两种毛色共用骨骼，落点与猫身位置统一在逻辑点中计算。
    if (!pack || frame->action != CCPounce) return;
    const ClipInfo *c = &clips[clip_for(frame->action, frame->paw)];
    uint32_t key = 1 + c->first + view_index(c, frame->yaw) * c->frames + c->hit;
    const uint8_t *end;
    const uint8_t *p = find_frame(key, &end);
    if (!p) return;
    double logical = frame->artScale / CC_ART_SCALE;
    double x = input->x - (int16_t)read16(p + 8) * logical;
    double y = input->y - (int16_t)read16(p + 10) * logical;
    // 屏幕边缘保留足够的猫身，同时让真实点击标记始终跟随系统坐标。
    double margin = 30 * frame->artScale;
    x = fmin(input->width - margin, fmax(margin, x));
    y = fmin(input->height - margin, fmax(margin, y));
    double t = frame->progress * (c->frames - 1);
    double ramp = fmin(t / (c->hit - 0.5), (c->frames - 1 - t) / (c->frames - 1.5 - c->hit));
    ramp = fmin(1, fmax(0, ramp));
    double weight = ramp * ramp * (3 - 2 * ramp);
    frame->x += (x - frame->x) * weight;
    frame->y += (y - frame->y) * weight;
}

/** 还原一张裁片的像素，限制每段游程长度和读写范围。 */
static bool decode(uint32_t sprite) {
    // 先校验可见区域，避免资源损坏时写出小窗尺寸。
    const uint8_t *end;
    const uint8_t *p = find_frame(sprite, &end);
    if (!p) return false;
    image.left = CC_ART_SIDE / 2 + (int16_t)read16(p);
    image.top = CC_ART_SIDE / 2 + (int16_t)read16(p + 2);
    image.width = read16(p + 4);
    image.height = read16(p + 6);
    if (image.left < 0 || image.top < 0 || image.width < 2 || image.height < 2 ||
        image.left + image.width > CC_ART_SIDE || image.top + image.height > CC_ART_SIDE) return false;
    p += 12;

    // 高频单色占一字节，连续区域占两字节，其余使用扩展索引或原始像素。
    uint32_t *out = image.pixels, *limit = out + image.width * image.height;
    while (p < end && out < limit) {
        uint32_t op = *p++;
        if (op < 128) {
            *out++ = colors[op];
        } else if (op < 192) {
            if (p == end) return false;
            uint32_t count = *p++ + 2u, color = colors[op - 128];
            if ((size_t)(limit - out) < count) return false;
            for (uint32_t i = 0; i < count; ++i) *out++ = color;
        } else if (op < 255) {
            if (p == end) return false;
            *out++ = colors[128 + (op - 192) * 256 + *p++];
        } else {
            if (end - p < 4) return false;
            *out++ = read32(p);
            p += 4;
        }
    }
    return p == end && out == limit;
}

/** 解码并提交当前可见原画，同帧内仅定位点变化时直接复用裁片。 */
bool cc_paint(uint32_t *pixels, int side, uint32_t sprite, const CCFrame *frame, bool dot) {
    // 只有完整帧才进入缓存，失败时宿主可以撤销指针替换。
    if (!pixels || !frame || !sprite || side <= 0 || side > 4096) return false;
    if (sprite != cached) {
        cached = 0;
        if (!decode(sprite)) return false;
        cached = sprite;
    }
    cc_blit(pixels, side, &image, frame, dot);
    return true;
}
