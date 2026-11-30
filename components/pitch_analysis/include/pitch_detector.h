#ifndef SONARIA_PITCH_DETECTOR_H
#define SONARIA_PITCH_DETECTOR_H

#include <stdbool.h>  // 提供布尔类型和真假值。

#define PITCH_SAMPLE_RATE 16000  // 算法按每秒 16000 个采样点换算时间和频率。
#define PITCH_FRAME_SIZE 1024  // 每帧 1024 个单声道样本，覆盖 64 ms。
#define PITCH_HOP_SIZE 512  // 跟谱每新增 512 点再分析一次，间隔 32 ms。
#define PITCH_MIN_HZ 80.0f  // 接受的最低基频。
#define PITCH_MAX_HZ 2000.0f  // 接受的最高基频。
#define PITCH_RMS_THRESHOLD 0.0005623413f  // 归一化振幅下的 RMS 静音门限。
#define PITCH_MAX_LAG 201  // 多留一个延迟点，为最低音附近的谷底提供右邻居。

typedef enum {
    PITCH_VALID,  // 本帧找到范围内的可信基频。
    PITCH_SILENCE,  // 响度低于静音门限。
    PITCH_UNCERTAIN,  // 有波形，但此帧的周期证据不够。
} pitch_status_t;

typedef struct {
    pitch_status_t status;  // 标明本帧是有效、静音还是不确定。
    float frequency_hz;  // 估计的每秒振动次数。
    float confidence;  // 由归一化差分谷深得到的置信指标。
    float rms;  // 当前帧去直流后的均方根振幅。
} pitch_result_t;

// Reusable scratch storage; no heap allocation. Input is normalized PCM.
typedef struct {
    float difference[PITCH_MAX_LAG + 1];  // 存每个候选延迟的原始平方差和。
    float normalized[PITCH_MAX_LAG + 1];  // 存对应的归一化差分，用于判断谷底。
} pitch_detector_t;

pitch_result_t pitch_detect(pitch_detector_t *detector, const float samples[PITCH_FRAME_SIZE]);  // 输入 1024 个波形样本，用 YIN 差分寻找重复周期，返回本帧的基频、响度与置信指标。

#endif
