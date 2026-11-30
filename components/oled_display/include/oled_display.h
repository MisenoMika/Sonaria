#ifndef SONARIA_OLED_DISPLAY_H
#define SONARIA_OLED_DISPLAY_H

#include <stdbool.h>  // 提供布尔类型和真假值。
#include <stdint.h>  // 使用位宽确定的整数类型。

#define OLED_WIDTH 128  // 屏幕水平方向 128 个像素。
#define OLED_HEIGHT 128  // 屏幕垂直方向 128 个像素。
#define OLED_CLOCK_HZ 4000000  // SPI 时钟频率 4 MHz。
#define BLACK 0x0000  // 黑色用于清屏和背景。
#define RED 0xF800  // 红色用于错音提示。
#define GREEN 0x07E0  // 绿色用于正确或准音提示。
#define BLUE 0x001F  // RGB565 的蓝色常量。
#define WHITE 0xFFFF  // 白色用于普通文字。
#define YELLOW 0xFFE0  // 黄色用于偏差与错误计数。
#define CYAN 0x07FF  // 青色用于标题和目标音。
#define MAGENTA 0xF81F  // RGB565 的品红色常量。

typedef struct {
    uint8_t pixels[OLED_HEIGHT][OLED_WIDTH][2];  // 按行、列、字节存放 RGB565 像素。
} oled_frame_t;

// Graphics are hardware-independent; RGB565 pixels are stored MSB first.
void oled_rect(oled_frame_t *frame, unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color);  // 在内存画面上填充指定的矩形，绘制边界和文字笔画都用它。
void oled_clear(oled_frame_t *frame, uint16_t color);  // 把整帧填成指定颜色，黑色时直接清零。
void oled_text(oled_frame_t *frame,unsigned x,unsigned y,const char *s,unsigned scale,uint16_t color);  // 按每个字符的字模逐行扫描，把置位的笔画放大成像素矩形。
void oled_centered_text(oled_frame_t *frame,unsigned y,const char *s,unsigned scale,uint16_t color);  // 先计算整段文字的像素宽度，再从居中的横坐标开始画。

// Find the next contiguous range of changed rows at or after start.
// Pass NULL for previous to force a complete first refresh.
bool oled_next_dirty_rows(const oled_frame_t *frame, const oled_frame_t *previous,  // 从 start 起找到下一段连续变化的行，用左闭右开区间返回。
                          unsigned start, unsigned *first, unsigned *end);

// The display task exclusively owns this DMA-capable framebuffer and SPI device.
void oled_init(void);  // 设置 SPI 和控制引脚，复位 OLED，写入寄存器并清屏点亮。
oled_frame_t *oled_frame(void);  // 返回显示任务当前要绘制的内存画面，绘图函数通过它修改像素。
// Returns the number of pixel rows actually transmitted.
unsigned oled_present(void);  // 与上次画面逐行比较，只把变化的行送到屏幕，返回实际传输的行数。

#endif
