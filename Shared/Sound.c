/**
 * 反馈音模块将动作请求映射到离线猫咪音效，并为素材缺失提供备用短音。
 * 仅负责挑选声音与合成备用波形，实际播放、设备切换与静音由宿主管理。
 */
#include "CatCore.h"
#include <math.h>
#include <string.h>

/** 在同一组猫叫间轮换，让连续呼唤有音色变化。 */
const char *cc_sound_name(CCSound sound) {
    /** 主动呼唤时依次播放的猫叫。 */
    static const char *const voices[] = {"meow1", "meow2", "meow3", "meow4"};
    /** 轻声回应时依次播放的猫叫。 */
    static const char *const soft[] = {"mew1", "mew2"};
    /** 下一次主动呼唤的音色序号。 */
    static unsigned voiceIndex;
    /** 下一次轻声回应的音色序号。 */
    static unsigned softIndex;
    // 两个平台使用相同的资源名，静默和中断命令不加载文件。
    switch (sound) {
        case CCMeowSound: return voices[voiceIndex++ % 4];
        case CCSoftMeowSound: return soft[softIndex++ % 2];
        case CCTapSound: return "pat";
        case CCBothPawsSound: return "pats";
        case CCPurrSound: return "purr";
        case CCRubSound: return "rub";
        case CCDropSound: return "drop";
        case CCRollSound: return "roll";
        case CCFallSound: return "fall";
        case CCSleepSound: return "sleep";
        case CCSilent:
        case CCStopSound: return NULL;
    }
    return NULL;
}

/** 按 WAV 规范写入小端序的字节数、采样率等数字。 */
static void little(uint8_t *dest, uint32_t value, int bytes) {
    // 不依赖目标平台的对齐规则或结构体填充。
    for (int i = 0; i < bytes; ++i) dest[i] = (uint8_t)(value >> (8 * i));
}

/** 用缓入缓出包络合成短促的爪声、呼噜和上扬后下降的猫叫。 */
int cc_sound(CCSound sound, uint8_t *wave) {
    // 每种声音只生成一次，保持播放时的鼠标响应。
    if (!wave || sound == CCSilent || sound == CCStopSound) return 0;
    // 备用声音按猫叫、低频呼噜和短促触地三类复用。
    if (sound == CCSleepSound) sound = CCPurrSound;
    else if (sound == CCSoftMeowSound) sound = CCMeowSound;
    else if (sound != CCMeowSound && sound != CCPurrSound) sound = CCTapSound;
    const int rate = 22050;
    double duration = sound == CCTapSound ? 0.064 : (sound == CCPurrSound ? 0.79 : 0.57);
    int count = (int)(duration * rate);
    if (44 + count * 2 > CC_WAVE_CAPACITY) return 0;
    memcpy(wave, "RIFF", 4);
    little(wave + 4, 36 + count * 2, 4);
    memcpy(wave + 8, "WAVEfmt ", 8);
    little(wave + 16, 16, 4);
    little(wave + 20, 1, 2);
    little(wave + 22, 1, 2);
    little(wave + 24, rate, 4);
    little(wave + 28, rate * 2, 4);
    little(wave + 32, 2, 2);
    little(wave + 34, 16, 2);
    memcpy(wave + 36, "data", 4);
    little(wave + 40, count * 2, 4);
    double phase = 0;
    for (int i = 0; i < count; ++i) {
        double u = (double)i / count;
        double envelope = sin(3.14159265 * u);
        double hz = 395 + 210 * sin(4.5 * u) + 9 * sin(31 * u);
        // 呼噜用低频振幅调制，爪声迅速衰减，以免连续点击刺耳。
        if (sound == CCPurrSound) {
            hz = 94 + 8 * sin(14 * u);
            envelope *= 0.62 + 0.38 * sin(121 * u);
        } else if (sound == CCTapSound) {
            hz = 480 - 310 * u;
            envelope *= 0.48 * exp(-4 * u);
        }
        phase += 6.28318531 * hz / rate;
        double value = sin(phase) + 0.39 * sin(phase * 2) + 0.22 * sin(phase * 3.01);
        int16_t sample = (int16_t)(value * envelope * 5500);
        little(wave + 44 + 2 * i, (uint16_t)sample, 2);
    }
    return 44 + count * 2;
}
