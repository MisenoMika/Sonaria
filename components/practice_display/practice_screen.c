#include "practice_display.h"  // 使用跟谱、基本识别与滑奏的显示接口。
#include "tuner_screen.h"  // 复用音高、频率与音分的调音器绘图函数。
#include <stdio.h>  // 使用标准文本输出或格式化函数。
#include <string.h>  // 使用 C 字符串和内存块操作。

#define CAROUSEL_MUTED 0x6B4D  // 上一个音和下一个音用较暗的颜色显示。
#define CAROUSEL_BORDER 0x4208  // 为当前音区和进度条提供边框颜色。

static void carousel_note(oled_frame_t *frame, int midi, unsigned center, unsigned y,  // 把 MIDI 编号转成音名，并围绕给定横坐标绘制。
                          unsigned scale, uint16_t color)  // scale 控制字的大小，color 决定绘制颜色。
{
    char label[8];  // 预留音名字符串空间。
    practice_note_name(midi, label, sizeof label);  // 例如把 MIDI 69 写成 A4。
    unsigned width = (unsigned)strlen(label) * 6 * scale - scale;  // 按字号算出字符串宽度，末尾不计字间空白。
    oled_text(frame, center - width / 2, y, label, scale, color);  // 从中心左移半个文字宽度再开始写字。
}

static void render_targets(oled_frame_t *frame, const practice_session_t *s)  // 在左、中、右三个固定位置画上一音、当前目标音、下一音。
{
    size_t position = s->position;  // 取当前谱面下标。
    size_t count = s->score->count;  // 取整曲的音符个数。
    int previous = position > 0 && position <= count ? s->score->notes[position - 1].midi : -1;  // 有上一音才访问前一个下标。
    int current = position < count ? s->score->notes[position].midi : -1;  // 曲目尚未结束时取当前位置。
    int next = position < count && count - position > 1 ? s->score->notes[position + 1].midi : -1;  // 下一个下标仍在范围内时才取下一音。

    // Three fixed slots: 3-character sharp notes fit without overlapping.
    oled_rect(frame, 37, 41, 1, 25, CAROUSEL_BORDER);  // 画当前目标区域的左边界。
    oled_rect(frame, 90, 41, 1, 25, CAROUSEL_BORDER);  // 画目标区域的右边界。
    oled_rect(frame, 37, 65, 54, 1, CAROUSEL_BORDER);  // 画目标区域的底边。
    carousel_note(frame, previous, 19, 46, 2, CAROUSEL_MUTED);  // 左侧用较小的暗色字显示上一音。
    carousel_note(frame, current, 64, 42, 3, CYAN);  // 中间用更大字号突出当前目标。
    carousel_note(frame, next, 109, 46, 2, CAROUSEL_MUTED);  // 右侧提示下一音。
}

void practice_screen_render(oled_frame_t *frame, const practice_session_t *s)  // 把乐谱目标、实际演奏音和判分反馈画入同一帧。
{
    oled_clear(frame, BLACK);  // 先清空原有画面。
    oled_centered_text(frame, 3, "PRACTICE", 2, CYAN);  // 输出跟谱模式标题。
    if (!s->score)  // 若还没有选中曲目，先显示提示。
    {
        oled_centered_text(frame, 52, "NO SCORE", 2, WHITE);  // 提示无乐谱。
        return;  // 没有曲目就无需继续访问音符表。
    }
    char text[32];  // 留出临时的界面文本缓冲。
    if (s->state == PRACTICE_COMPLETE)  // 练完整首时切换到总结画面。
    {
        oled_centered_text(frame, 34, "COMPLETE", 2, GREEN);  // 用绿色标出完成状态。
        snprintf(text, sizeof text, "%zu/%zu", s->position, s->score->count);  // 拼出已完成数与总音符数。
        oled_centered_text(frame, 61, text, 2, WHITE);  // 居中绘制完成进度。
        snprintf(text, sizeof text, "ERRORS %zu", s->errors);  // 拼出累计错音次数。
        oled_centered_text(frame, 84, text, 1, YELLOW);  // 显示错音统计。
        oled_centered_text(frame, 110, "RESTART TO PLAY", 1, CYAN);  // 提示可以从头练习。
        return;  // 完成画面绘制完毕。
    }
    size_t pos = s->position < s->score->count ? s->position + 1 : s->score->count;  // 把内部从零起的下标换成从一开始的显示位置。
    snprintf(text, sizeof text, "%.8s %zu/%zu", s->score->id, pos, s->score->count);  // 把曲目编号和练习进度排成一行。
    oled_centered_text(frame, 21, text, 1, WHITE);  // 把曲目和进度画在顶部。
    oled_centered_text(frame, 32, "TARGET", 1, CYAN);  // 写出目标音区域的标签。
    render_targets(frame, s);  // 绘制上一音、当前音和下一音。
    oled_centered_text(frame, 67, "PLAYED", 1, WHITE);  // 标出实际弹奏音所在区域。
    practice_note_name(s->last_event.midi, text, sizeof text);  // 取最近一次事件的音名。
    uint16_t color = s->feedback == PRACTICE_WRONG     ? RED  // 实际弹错时采用红色。
                     : s->feedback == PRACTICE_CORRECT ? GREEN  // 弹对采用绿色。
                                                       : WHITE;  // 尚未判分时用白色。
    oled_centered_text(frame, 77, text, 2, color);  // 按判分颜色绘制实际音名。
    if (s->last_event.midi >= 0)  // 收到过有效事件才显示偏差值。
    {
        snprintf(text, sizeof text, "%+.1f CT", s->last_event.cents);  // 将音分保留一位小数并显示正负号。
        oled_centered_text(frame, 95, text, 1, color);  // 在实际音下方画出音分。
    }
    const char *status = s->state == PRACTICE_READY        ? "READY"  // 按会话状态选择底部提示。
                         : s->state == PRACTICE_STOPPED    ? "STOPPED"  // 已停止时显示停止状态。
                         : s->feedback == PRACTICE_WRONG   ? "WRONG"  // 有错音反馈时显示错误。
                         : s->feedback == PRACTICE_CORRECT ? "OK"  // 正确时显示通过。
                                                           : "LISTENING";  // 正在练习且尚无反馈时显示监听中。
    oled_centered_text(frame, 110, status, 2, s->state == PRACTICE_ACTIVE ? color : WHITE);  // 绘制底部状态；练习中沿用反馈颜色。
}

void practice_live_screen_render(oled_frame_t *frame, const tuner_result_t *result)  // 复用调音器页面展示连续识别结果，并改用实时模式标题。
{
    // Reuse the validated tuner layout and only change the title to distinguish modes.
    tuner_render(frame, result);  // 绘制与基础调音器相同的读数和刻度。
    oled_rect(frame, 0, 0, OLED_WIDTH, 20, BLACK);  // 擦除原来的标题区域。
    oled_centered_text(frame, 4, "LIVE PITCH", 2, CYAN);  // 写入实时识别页面标题。
}

void practice_demo_screen_render(oled_frame_t *frame, const sweep_demo_t *d)  // 滑奏过程中显示经过的音，结束后显示序列成绩、错误数和速度。
{
    char text[32];  // 留出用于速度和分数的文本缓冲。
    oled_clear(frame, BLACK);  // 清屏，避免前一画面残留。
    oled_centered_text(frame, 3, "SWEEP DEMO", 2, CYAN);  // 绘制滑奏页面标题。
    snprintf(text, sizeof text, "%s  %u/%d", sweep_demo_direction_name(d->direction),  // 格式化滑奏方向与记录进度。
             d->count, SWEEP_NOTE_COUNT);  // 显示已记录音数和标准音数 22。
    oled_centered_text(frame, 24, text, 1, WHITE);  // 在标题下显示方向与进度。
    if (d->complete) {  // 本轮完成后显示成绩。
        snprintf(text, sizeof text, "%.1f%%", sweep_demo_accuracy(d));  // 把序列得分格式化为百分比。
        oled_centered_text(frame, 42, text, 3, d->errors ? YELLOW : GREEN);  // 全对用绿色，有错误用黄色。
        snprintf(text, sizeof text, "ERRORS %u", d->errors);  // 拼出最少编辑错误数。
        oled_centered_text(frame, 68, text, 1, WHITE);  // 显示错音、漏音及多音的总成本。
        oled_centered_text(frame, 110, "RESTART TO PLAY", 1, CYAN);  // 提示可重新开始。
    } else {  // 演奏途中显示最近通过的音，尚不显示最终分数。
        practice_note_name(d->count ? d->notes[d->count - 1] : -1, text, sizeof text);  // 滑奏中显示最新音，尚未收音则用占位符。
        oled_centered_text(frame, 42, text, 4, WHITE);  // 用大字画当前音名。
        oled_centered_text(frame, 110, d->count ? "KEEP PLAYING" : "SWIPE C3-C6", 1, CYAN);  // 提示继续演奏或从 C3 到 C6 滑奏。
    }
    snprintf(text, sizeof text, "%.1f NOTES/S", sweep_demo_rate(d));  // 将实测速率格式化为每秒音符数。
    oled_centered_text(frame, 84, text, 1, WHITE);  // 在进度条上方显示速度。
    oled_rect(frame, 5, 98, 118, 5, CAROUSEL_BORDER);  // 画出进度条背景。
    if (d->count)  // 已经记录过音才需要绘制填充。
        oled_rect(frame, 5, 98, 118 * d->count / SWEEP_NOTE_COUNT, 5, CYAN);  // 填充宽度随已记录的音数成比例增长。
}
