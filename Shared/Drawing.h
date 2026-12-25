/**
 * 猫咪原画与绘制模块的内部边界。动作层只读取时长、拍击时刻与触点，
 * 栅格层只接收已经解码的透明裁片，不接触系统文件或鼠标事件。
 */
#ifndef CAT_CURSOR_DRAWING_H
#define CAT_CURSOR_DRAWING_H

#include "CatCore.h"

/** 原画每个逻辑点使用两个源像素，适合默认尺寸的 Retina 显示。 */
#define CC_ART_SCALE 2
/** 原画未裁切时的完整像素边长，用于还原每一帧固定的猫身锚点。 */
#define CC_ART_SIDE (CC_TILE * CC_ART_SCALE)

/** 单张猫咪原画的可见矩形和解码空间，只缓存最近一次使用的帧。 */
typedef struct {
    /** 裁片左边缘在原画中的像素位置。 */
    int left;
    /** 裁片上边缘在原画中的像素位置。 */
    int top;
    /** 每行有效像素数。 */
    int width;
    /** 有效像素行数。 */
    int height;
    /** 逐行紧密存储的预乘 BGRA 像素，包含一圈透明采样边界。 */
    uint32_t pixels[CC_ART_SIDE * CC_ART_SIDE];
} CCImage;

/** 根据真实按键和动作取得作者给定的播放秒数。 */
double cc_duration(CCAction action, uint32_t paw);

/** 计算拍击从抬爪到原画实际触地所需的秒数。 */
double cc_hit_delay(uint32_t paw);

/** 按原画接触点修正拍击时的猫身位置，保持真实指针坐标不变。 */
void cc_align_paw(CCFrame *frame, const CCInput *input);

/** 把裁片按当前显示倍率写入透明小窗，可选叠加高对比度定位点。 */
void cc_blit(uint32_t *pixels, int side, const CCImage *image, const CCFrame *frame, bool dot);

#endif
