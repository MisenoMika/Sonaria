#include "oled_display.h"  // 使用帧缓冲、绘图及 SPI 刷屏接口。
#include <string.h>  // 使用 C 字符串和内存块操作。

// Compact 5x7 glyphs, indexed by uppercase ASCII letter or decimal digit.
static const uint8_t letters[26][7] = {  // 26 个字母各用七行编码；每个数字的低五位对应这一行的五个像素。
    {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},  // 依次为 A、B、C 的七行字模。
    {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},  // 依次为 D、E、F。
    {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},  // 依次为 G、H、I。
    {7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},  // 依次为 J、K、L。
    {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},  // 依次为 M、N、O。
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},  // 依次为 P、Q、R。
    {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},  // 依次为 S、T、U。
    {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},  // 依次为 V、W、X。
    {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},  // 最后两项为 Y 和 Z。
};
static const uint8_t digits[10][7] = {  // 数字字模沿用五列七行的编码。
    {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},  // 依次为数字 0、1、2。
    {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},  // 依次为数字 3、4、5。
    {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},  // 依次为数字 6、7、8。
    {14,17,17,15,1,1,14},  // 最后一项为数字 9。
};
static const uint8_t *glyph(char c)  // 将一个字符映射为 5 列、7 行的字模，找不到的字符按空白画。
{
    static const uint8_t space[7] = {0};  // 空格的七行都不点亮。
    static const uint8_t sharp[7] = {10,10,31,10,31,10,10};  // 升号的七行像素位图。
    static const uint8_t plus[7] = {0,4,4,31,4,4,0};  // 加号字模，用于正音分。
    static const uint8_t minus[7] = {0,0,0,31,0,0,0};  // 减号字模，用于负音分。
    static const uint8_t dot[7] = {0,0,0,0,0,6,6};  // 小数点用于频率和音分。
    static const uint8_t slash[7] = {1,1,2,4,8,16,16};  // 斜线用于进度数字的分隔。
    if (c >= 'a' && c <= 'z') c -= 'a'-'A';  // 小写字母统一转为大写以复用同一套字模。
    if (c >= 'A' && c <= 'Z') return letters[c-'A'];  // 用 A 起的偏移量查字母表。
    if (c >= '0' && c <= '9') return digits[c-'0'];  // 数字用 0 起的偏移查数字表。
    switch (c) { case '#': return sharp; case '+': return plus; case '-': return minus; case '.': return dot; case '/': return slash; default: return space; }  // 显式匹配常用符号，其余返回空格。
}

void oled_text(oled_frame_t *frame, unsigned x, unsigned y, const char *s, unsigned scale, uint16_t color)  // 按每个字符的字模逐行扫描，把置位的笔画放大成像素矩形。
{
    for (; *s; ++s, x += 6 * scale) {  // 读取下一个字符，并按五列笔画加一列间距移动横坐标。
        const uint8_t *rows = glyph(*s);  // 取这个字符对应的七行字模。
        for (unsigned row = 0; row < 7; ++row)  // 从上到下扫描七行。
            for (unsigned col = 0; col < 5; ++col)  // 每行从左到右检查五列。
                if (rows[row] & (1U << (4-col))) oled_rect(frame, x+col*scale, y+row*scale, scale, scale, color);  // 对应位为一时，按倍率绘制一个实心小矩形。
    }
}

void oled_centered_text(oled_frame_t *frame, unsigned y, const char *s, unsigned scale, uint16_t color)  // 先计算整段文字的像素宽度，再从居中的横坐标开始画。
{
    unsigned width = (unsigned)strlen(s) * 6 * scale;  // 每个字符先按六列计算宽度，再乘显示倍率。
    if (width) width -= scale;  // 最后一个字符之后无需留字间空白。
    oled_text(frame, width < OLED_WIDTH ? (OLED_WIDTH-width)/2 : 0, y, s, scale, color);  // 文字比屏幕窄时居中，否则从屏幕左侧开始画。
}

