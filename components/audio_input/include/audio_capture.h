#ifndef SONARIA_AUDIO_CAPTURE_H
#define SONARIA_AUDIO_CAPTURE_H
#include <stdint.h>  // 使用位宽确定的整数类型。
#include "driver/i2s_std.h"  // 引入 ESP-IDF 的标准 I2S 通道类型、配置和读写接口。
#define SAMPLE_RATE_HZ 16000  // 采样率为 16000 Hz，相邻两个左声道样本相隔 62.5 微秒。
#define MIC_BCLK GPIO_NUM_4  // ESP32-S3 从 GPIO4 向麦克风输出位时钟 SCK。
#define MIC_WS GPIO_NUM_5  // ESP32-S3 从 GPIO5 输出 WS，用于选择左右时隙。
#define MIC_SD GPIO_NUM_6  // ESP32-S3 的 GPIO6 接收麦克风 SD 线上送来的数据。
#define BLOCK_FRAMES 256  // 每块最多读取 256 个采样时刻，对应 16 ms 音频。
#define WARMUP_FRAMES 8192  // 上电后跳过的采样时刻数；8192 除以 16000 约为 0.512 秒。
#define PCM24_SCALE 8388608.0  // 满量程参考值 2 的 23 次方；主循环将左声道整数除以它，得到供三种模式使用的浮点振幅。

i2s_chan_handle_t init_microphone(void);  // 声明采集入口：返回已经初始化并启用的 I2S 接收通道。
int32_t pcm24(int32_t word);  // 声明解包函数：传入 32 位槽字，返回带符号的 24 位样本值。
#endif
