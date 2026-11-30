#ifndef SONARIA_TUNER_SCREEN_H
#define SONARIA_TUNER_SCREEN_H
#include "oled_display.h"  // 使用帧缓冲、绘图及 SPI 刷屏接口。
#include "pitch_tracker.h"  // 使用跨帧跟踪状态和已确认的音高。
void tuner_render(oled_frame_t *frame, const tuner_result_t *result);  // 把当前稳定音高画成调音器界面，包括音名、频率、音分和指针。
#endif
