#include "oled_display.h"  // 使用帧缓冲、绘图及 SPI 刷屏接口。
#include <string.h>  // 使用 C 字符串和内存块操作。

void oled_rect(oled_frame_t *frame, unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)  // 在内存画面上填充指定的矩形，绘制边界和文字笔画都用它。
{
    if (x >= OLED_WIDTH || y >= OLED_HEIGHT) return;  // 起点落在屏幕外，直接跳过。
    if (w > OLED_WIDTH - x) w = OLED_WIDTH - x;  // 限制矩形宽度，防止写出右边缘。
    if (h > OLED_HEIGHT - y) h = OLED_HEIGHT - y;  // 限制高度，防止写出底边。
    for (unsigned row = y; row < y + h; ++row) {  // 逐行覆盖矩形区域。
        for (unsigned col = x; col < x + w; ++col) {  // 对本行需要上色的像素逐列处理。
            frame->pixels[row][col][0] = color >> 8;  // 先写颜色值的高字节。
            frame->pixels[row][col][1] = color & 0xFF;  // 再写颜色值的低字节，符合屏幕发送顺序。
        }
    }
}

void oled_clear(oled_frame_t *frame, uint16_t color)  // 把整帧填成指定颜色，黑色时直接清零。
{
    if (color == BLACK) memset(frame, 0, sizeof(*frame));  // 全黑像素均为零，可整帧一次清空。
    else oled_rect(frame, 0, 0, OLED_WIDTH, OLED_HEIGHT, color);  // 其他颜色则绘制覆盖全屏的实心矩形。
}

bool oled_next_dirty_rows(const oled_frame_t *frame, const oled_frame_t *previous,  // 从 start 起找到下一段连续变化的行，用左闭右开区间返回。
                          unsigned start, unsigned *first, unsigned *end)  // 通过 first 和 end 输出需要发送的行范围。
{
    unsigned row = start;  // 从调用方上一次停下的位置起查。
    if (row >= OLED_HEIGHT) return false;  // 已经过了屏幕末行，说明没有下一段。
    if (!previous) {  // 首帧没有比较对象，应传输全部剩余行。
        *first = row;  // 把当前行设为起点。
        *end = OLED_HEIGHT;  // 屏幕高度即末行之后的位置。
        return true;  // 告诉调用方已经找到待更新区间。
    }
    while (row < OLED_HEIGHT && !memcmp(frame->pixels[row], previous->pixels[row], sizeof(frame->pixels[row]))) ++row;  // 跳过与旧帧完全相同的行。
    if (row == OLED_HEIGHT) return false;  // 一直相同到末尾就不再需要传输。
    *first = row++;  // 找到第一行变化，并检查其下一行。
    while (row < OLED_HEIGHT && memcmp(frame->pixels[row], previous->pixels[row], sizeof(frame->pixels[row]))) ++row;  // 连续变化的行合成一次窗口传输。
    *end = row;  // 将第一行未变化的下标或屏幕高度作为结束位置。
    return true;  // 成功找到了下一段变化行。
}
