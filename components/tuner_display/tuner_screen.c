#include "tuner_screen.h"  // 复用音高、频率与音分的调音器绘图函数。
#include <math.h>  // 使用平方根、对数及其他浮点数学函数。
#include <stdio.h>  // 使用标准文本输出或格式化函数。
#include <string.h>  // 使用 C 字符串和内存块操作。

void tuner_render(oled_frame_t *frame, const tuner_result_t *result) {  // 把当前稳定音高画成调音器界面，包括音名、频率、音分和指针。
    oled_clear(frame, BLACK);  // 擦除上一帧内容。
    oled_centered_text(frame, 4, "SONARIA", 2, CYAN);  // 写入调音器标题。
    oled_rect(frame, 8, 20, 112, 1, 0x4208);  // 画标题分隔线。
    const bool valid =  // 先判断这次能否显示有效的频率和音名。
        result->pitch.status == PITCH_VALID && result->note.name &&  // 要求音高有效且音名指针可用。
        isfinite(result->pitch.frequency_hz) && isfinite(result->note.cents);  // 频率和音分都必须是有限数。
    if (!valid) {  // 缺少有效音高时显示状态提示。
        oled_centered_text(frame, 40,  // 在主读数位置绘制等待、静音或不稳定的提示。
                           result->tracking == TRACK_PENDING       ? "LISTENING"  // 候选音正在确认时提示继续监听。
                           : result->pitch.status == PITCH_SILENCE ? "NO SIGNAL"  // 静音时提示没有信号。
                                                                   : "UNSTABLE",  // 其他未确认情形显示不稳定。
                           2, WHITE);  // 提示用二倍字号和白色绘制。
        oled_centered_text(frame, 65, "PLAY A NOTE", 1, CYAN);  // 提示演奏一个音。
        oled_centered_text(frame, 90, "-- HZ", 2, 0x8410);  // 频率区用占位符替代数值。
        return;  // 提示画完即可返回。
    }
    const float cents = result->note.cents;  // 取出相对最近标准音的音分偏差。
    uint16_t color = fabsf(cents) <= 5.0f ? GREEN : YELLOW;  // 偏差在正负 5 音分内用绿色，否则用黄色。
    char label[24];  // 准备反复使用的文字缓冲来格式化音名、频率和音分。
    snprintf(label, sizeof(label), "%s%d", result->note.name,  // 将音名和八度拼接。
             result->note.octave);  // 例如 A 和 4 拼成 A4。
    oled_centered_text(frame, 25, label, 4, color);  // 用大字显示音名。
    snprintf(label, sizeof(label), "%.2f HZ", result->pitch.frequency_hz);  // 实际频率保留两位小数。
    oled_centered_text(frame, 59, label, 2, WHITE);  // 把 Hz 读数居中绘制。
    snprintf(label, sizeof(label), "%+.1f CT", cents);  // 音分保留一位小数，高低用正负号区分。
    oled_centered_text(frame, 77, label, 2, color);  // 在频率下方显示偏差。
    // Meter: One pixel per cent, from -50 (x=14) to +50 (x=114).
    oled_rect(frame, 14, 103, 101, 2, 0x8410);  // 横线表示完整的音分刻度。
    oled_rect(frame, 59, 101, 11, 6, 0x0320);  // 标出接近零音分的区域。
    for (unsigned i = 14; i <= 114; i += 25)  // 每隔 25 音分画一条分度线。
        oled_rect(frame, i, 100, 1, 8, WHITE);  // 在对应位置绘制竖刻度。
    float clamped = fmaxf(-50, fminf(50, cents));  // 将指针限制在 ±50 音分的表盘内。
    unsigned marker = (unsigned)lroundf(64 + clamped);  // 围绕零音分的中心像素计算指针位置。
    oled_rect(frame, marker - 2, 98, 5, 12, color);  // 画出随偏差左右移动的指针。
    oled_text(frame, 3, 119, "-50", 1, WHITE);  // 标出偏低一端。
    oled_text(frame, 61, 119, "0", 1, WHITE);  // 标出中央零点。
    oled_text(frame, 104, 119, "+50", 1, WHITE);  // 标出偏高一端。
    oled_centered_text(frame, 111,  // 在表盘下方显示偏高、偏低、音准合格或保持状态。
                       result->tracking == TRACK_HOLD ? "HOLD"  // 沿用旧读数时优先显示 HOLD。
                       : cents < -5                   ? "FLAT"  // 低于 −5 音分提示偏低。
                       : cents > 5                    ? "SHARP"  // 高于 +5 音分提示偏高。
                                                      : "IN TUNE",  // 其余显示音高在准音区内。
                       1, color);  // 用单倍字号和当前音准对应的颜色绘制提示。
}
