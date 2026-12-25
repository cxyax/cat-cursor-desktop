/**
 * 桌面合成模块按屏幕密度与菜单倍率在固定宿主位图内缩放授权原画。
 * 毛线球、水波和定位点使用同一预乘 BGRA 格式，各自独立定位。
 */
#include "Drawing.h"
#include "Yarn.h"
#include <math.h>
#include <string.h>

/** 在两个预乘像素间插值，红蓝和透明度绿通道分别并行计算。 */
static inline uint32_t mix_pixel(uint32_t a, uint32_t b, uint32_t t) {
    // 大片纯色区域不需要逐通道运算。
    if (a == b || !t) return a;
    const uint32_t mask = 0x00ff00ffu;
    uint32_t rb = (a & mask) * (256 - t) + (b & mask) * t + 0x00800080u;
    uint32_t ag = ((a >> 8) & mask) * (256 - t) + ((b >> 8) & mask) * t + 0x00800080u;
    return ((rb >> 8) & mask) | (ag & 0xff00ff00u);
}

/** 对齐源和目标的像素中心，防止不同 DPI 下轮廓随窗口位置抖动。 */
static void resize(uint32_t *pixels, int side, const CCImage *image, double artScale) {
    // 缩小后的空白均分到两侧，窗口、位图和指针坐标系在整个过渡中保持不变。
    const double scale = side * artScale / CC_ART_SIDE;
    const double offset = side * (1 - artScale) * 0.5;
    int left = (int)ceil(offset + (image->left + 0.5) * scale - 0.5);
    int top = (int)ceil(offset + (image->top + 0.5) * scale - 0.5);
    int right = (int)ceil(offset + (image->left + image->width - 0.5) * scale - 0.5);
    int bottom = (int)ceil(offset + (image->top + image->height - 0.5) * scale - 0.5);
    // 水平坐标可跨行复用，定点数的低八位作为插值权重。
    uint32_t columns[4096];
    for (int x = left; x < right; ++x) {
        double u = ((x + 0.5 - offset) / scale - image->left - 0.5) * 256;
        columns[x] = (uint32_t)fmin((image->width - 1) * 256 - 1, fmax(0, u));
    }
    for (int y = top; y < bottom; ++y) {
        double v = ((y + 0.5 - offset) / scale - image->top - 0.5) * 256;
        uint32_t row = (uint32_t)fmin((image->height - 1) * 256 - 1, fmax(0, v));
        const uint32_t *a = image->pixels + (row >> 8) * image->width;
        const uint32_t *b = a + image->width;
        uint32_t *dst = pixels + y * side;
        for (int x = left; x < right; ++x) {
            uint32_t col = columns[x], i = col >> 8, t = col & 255;
            uint32_t upper = mix_pixel(a[i], a[i + 1], t);
            uint32_t lower = mix_pixel(b[i], b[i + 1], t);
            dst[x] = mix_pixel(upper, lower, row & 255);
        }
    }
}

/** 根据边缘的亚像素覆盖率压入一层实色圆点。 */
static inline uint32_t cover(uint32_t base, uint32_t ink, float edge) {
    // 透明过渡带仅占一个物理像素。
    if (edge <= 0) return base;
    return edge >= 1 ? ink : mix_pixel(base, ink, (uint32_t)(edge * 256));
}

/** 在真实点击位置画三层圆点，使黑猫、橘猫和不同桌面背景下都能辨认。 */
static void pointer_dot(uint32_t *pixels, int side, const CCFrame *frame) {
    // 定位点的坐标已由宿主纠正窗口舍入误差。
    float scale = (float)side / CC_TILE;
    float cx = (side - 1) * 0.5f + (float)frame->aimX * scale;
    float cy = (side - 1) * 0.5f + (float)frame->aimY * scale;
    float radius = 4.4f * scale + 0.5f;
    int left = (int)fmaxf(0, cx - radius), top = (int)fmaxf(0, cy - radius);
    int right = (int)fminf((float)side, cx + radius + 1);
    int bottom = (int)fminf((float)side, cy + radius + 1);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            float dx = x - cx, dy = y - cy, d = sqrtf(dx * dx + dy * dy) - 0.5f;
            uint32_t *pixel = pixels + y * side + x;
            uint32_t ring = cover(*pixel, 0xfffff9ebu, 4.4f * scale - d);
            ring = cover(ring, 0xff171623u, 3.1f * scale - d);
            *pixel = cover(ring, 0xffffbf41u, 1.25f * scale - d);
        }
    }
}

/** 擦除上一帧，按原画固定锚点合成猫咪，最后覆盖定位点。 */
void cc_blit(uint32_t *pixels, int side, const CCImage *image, const CCFrame *frame, bool dot) {
    // 原生二倍屏可直接逐行复制，不重复采样贴纸描边。
    memset(pixels, 0, (size_t)side * side * sizeof(*pixels));
    double artScale = frame->artScale > 0 && frame->artScale < 1 ? frame->artScale : 1;
    if (side == CC_ART_SIDE && artScale == 1) {
        for (int y = 0; y < image->height; ++y) {
            memcpy(pixels + (image->top + y) * side + image->left,
                   image->pixels + y * image->width, (size_t)image->width * sizeof(*pixels));
        }
    } else {
        resize(pixels, side, image, artScale);
    }
    if (dot) pointer_dot(pixels, side, frame);
}

/** 以低矮椭圆表现桌面水波，落爪时快速向外推开，半秒内变淡消失。 */
void cc_paint_ripple(uint32_t *pixels, int side, const CCImpact *hit, double now) {
    // 位置由独立小窗锁定到原点击点，猫咪离开时不改变波纹中心。
    if (!pixels || !hit || side <= 0 || side > 4096) return;
    memset(pixels, 0, (size_t)side * side * sizeof(*pixels));
    float t = (float)((now - hit->start) / 0.5);
    if (t < 0 || t >= 1 || hit->scale <= 0) return;
    float fade = 1 - t, unit = side / (float)CC_RIPPLE_TILE;
    float radius = (float)hit->scale * 0.8f * (8 + 34 * (1 - fade * fade * fade)) * unit;
    float center = (side - 1) * 0.5f;
    float pen = (0.55f + 0.45f * fade) * unit;
    int first = (int)fmaxf(0, floorf(center - radius - pen - 1));
    int top = (int)fmaxf(0, floorf(center - radius * 0.375f - pen - 1));
    // 椭圆梯度用来校正轮廓线宽，两端和上下缘都保留白色细边。
    for (int y = top; y < side - top; ++y) {
        float v = (y - center) / 0.375f;
        uint32_t *row = pixels + y * side;
        for (int x = first; x < side - first; ++x) {
            float u = x - center;
            float d = sqrtf(u * u + v * v);
            float gradient = sqrtf(u * u + v * v / (0.375f * 0.375f));
            float edge = gradient > 0 ? (radius - d) * d / gradient : radius;
            if (edge < -pen - 0.5f) continue;
            uint32_t fill = cover(0, 0xff061023u, fminf(1, edge + pen + 0.5f) * fade * 0.07f);
            float stroke = fminf(1, pen + 0.5f - fabsf(edge));
            row[x] = cover(fill, 0xffffffffu, stroke * fade * 0.72f);
        }
    }
}

/** 用带圆端的短线连接相邻线结，白色外沿和金色内芯分两遍绘制。 */
static void yarn_strand(uint32_t *pixels, int side, const CCYarn *b, float scale, bool rim) {
    // 每个短线段只访问包围盒，线头摆动不需要重绘整片桌面。
    float center = (side - 1) * 0.5f;
    float ax = center, ay = center + CC_YARN_RADIUS * 0.84f * scale;
    float radius = (rim ? 2.95f : 0.98f) * scale;
    for (int i = 0; i < CC_YARN_KNOTS; ++i) {
        float bx = center + (float)(b->knots[i].x - b->x) * scale;
        float by = center + (float)(b->knots[i].y - b->y) * scale;
        float dx = bx - ax, dy = by - ay;
        float inverse = 1 / fmaxf(0.0001f, dx * dx + dy * dy);
        int left = (int)fmaxf(0, fminf(ax, bx) - radius - 1);
        int right = (int)fminf((float)side, fmaxf(ax, bx) + radius + 2);
        int top = (int)fmaxf(0, fminf(ay, by) - radius - 1);
        int bottom = (int)fminf((float)side, fmaxf(ay, by) + radius + 2);
        for (int y = top; y < bottom; ++y) {
            for (int x = left; x < right; ++x) {
                float t = fminf(1, fmaxf(0, ((x - ax) * dx + (y - ay) * dy) * inverse));
                float u = x - ax - t * dx, v = y - ay - t * dy;
                float edge = radius + 0.5f - sqrtf(u * u + v * v);
                uint32_t *dst = pixels + y * side + x;
                *dst = cover(*dst, rim ? 0xfff6f6f3u : 0xffe9b53au, edge);
            }
        }
        ax = bx;
        ay = by;
    }
}

/** 将球面法线投影到转动后的纱线轴，恢复每一组绕线的曲率。 */
static inline float yarn_axis(CCYarnAxis a, float x, float y, float z) {
    // 只对朝向观察者的半球取样，背面的线不穿透球体。
    return (float)a.x * x + (float)a.y * y + (float)a.z * z;
}

/** 根据法线所在的球面分区选择纱线方向，模拟分股交错缠绕的毛线。 */
static uint32_t yarn_color(const CCYarn *b, float x, float y, float radius) {
    // 从屏幕坐标还原三维球面点，再用实际滚动姿态计算平行线束。
    float z = sqrtf(fmaxf(0, 1 - x * x - y * y));
    float u = yarn_axis(b->axes[0], x, y, z);
    float v = yarn_axis(b->axes[1], x, y, z);
    float w = yarn_axis(b->axes[2], x, y, z);
    float strand;
    if (fabsf(u) >= fmaxf(fabsf(v), fabsf(w))) strand = v;
    else if (fabsf(v) >= fabsf(w)) strand = w;
    else strand = u;
    float index = fminf(2, fmaxf(-2, roundf(strand / 0.27f)));
    float gap = fabsf(strand - index * 0.27f) * radius;
    return cover(0xffe9b53au, 0xffb98717u, fmaxf(0.65f, radius * 0.043f) + 0.5f - gap);
}

/** 合成毛线球、短线头和投影，球弹起时影子留在原来的地面上。 */
void cc_paint_yarn(uint32_t *pixels, int side, const CCYarn *b) {
    // 绘制区域与猫咪共用逻辑边长，球心和抓取坐标一致。
    if (!pixels || !b || side <= 0 || side > 4096) return;
    memset(pixels, 0, (size_t)side * side * sizeof(*pixels));
    float scale = (float)side / CC_TILE;
    float center = (side - 1) * 0.5f, radius = scale * CC_YARN_RADIUS;
    float height = (float)b->height * scale;
    float shadowX = center + radius * 0.5f + height * 0.34f;
    float shadowY = center + radius + height * 0.08f;
    float reach = radius * 1.24f;
    for (int y = (int)fmaxf(0, shadowY - reach); y < side && y < shadowY + reach; ++y) {
        for (int x = (int)fmaxf(0, shadowX - reach); x < side && x < shadowX + reach; ++x) {
            float u = (x - shadowX) / reach, v = (y - shadowY) / (reach * 0.375f);
            float shade = fmaxf(0, 1 - u * u - v * v) * 0.16f;
            pixels[y * side + x] = cover(0, 0xff000000u, shade);
        }
    }
    yarn_strand(pixels, side, b, scale, true);
    yarn_strand(pixels, side, b, scale, false);
    // 最后描绘球体，线头自然从球底露出。
    float cy = center - height, outer = radius + 2.65f * scale;
    int left = (int)fmaxf(0, center - outer - 1);
    int top = (int)fmaxf(0, cy - outer - 1);
    int bottom = (int)fminf((float)side, cy + outer + 2);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < side - left; ++x) {
            float u = x - center, v = y - cy, d = sqrtf(u * u + v * v);
            if (d > outer + 0.5f) continue;
            uint32_t *pixel = pixels + y * side + x;
            *pixel = cover(*pixel, 0xfff6f6f3u, outer + 0.5f - d);
            if (d <= radius + 0.5f) {
                *pixel = cover(*pixel, yarn_color(b, u / radius, v / radius, radius), radius + 0.5f - d);
            }
        }
    }
}
