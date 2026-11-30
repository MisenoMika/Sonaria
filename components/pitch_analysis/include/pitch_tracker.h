#ifndef SONARIA_PITCH_TRACKER_H
#define SONARIA_PITCH_TRACKER_H
#include "pitch_detector.h"  // 使用单帧基频检测结果、窗口长度及采样率。
#include "note_mapper.h"  // 使用频率、音名与音分的换算接口。

#define PITCH_CONFIRM_FRAMES 4  // 跟谱要连续四帧认成同一新音。
#define PITCH_LIVE_HOP_SIZE 256  // 快速模式每 256 个新样本更新一次。
#define PITCH_LIVE_CONFIRM_FRAMES 2  // 快速模式两帧即可确认。
#define PITCH_LIVE_HOLD_MS 48  // 快速模式最多保持先前读数 48 ms。
#define PITCH_LIVE_HOP_MS (PITCH_LIVE_HOP_SIZE * 1000 / PITCH_SAMPLE_RATE)  // 把快速步长从采样点数换算成毫秒。
#define PITCH_CONFIRM_CONFIDENCE 0.90f  // 新音候选的置信门限。
#define PITCH_MAINTAIN_CONFIDENCE 0.85f  // 维持已确认音的置信门限。
#define PITCH_HOLD_MS 128  // 跟谱最多保持先前读数 128 ms。
#define PITCH_HOP_MS (PITCH_HOP_SIZE * 1000 / PITCH_SAMPLE_RATE)  // 把跟谱步长换算成毫秒。

typedef enum {
    TRACK_IDLE,  // 当前没有可用音符。
    TRACK_PENDING,  // 正在等待足够多的同音帧。
    TRACK_CONFIRMED,  // 已经确认有效音符。
    TRACK_HOLD,  // 短暂沿用上一可靠音符。
} pitch_tracking_state_t;

typedef struct {
    pitch_result_t pitch; // Confirmed/held output, otherwise no valid frequency. 已确认或保持的读数。
    note_result_t note;  // 稳定读数对应的音名和音分。
    pitch_result_t raw;   // Current frame, including during HOLD. 当前这一帧本身的检测结果。
    pitch_tracking_state_t tracking;  // 这次更新后处于哪种跟踪状态。
    int candidate_midi;  // -1 means no candidate. 尚待确认的 MIDI 编号。
    unsigned candidate_frames;  // 该候选已经连续出现了多少帧。
} tuner_result_t;

typedef struct {
    pitch_detector_t detector;  // 保存 YIN 检测所需的差分数组。
    bool has_confirmed;  // 当前是否已有经过多帧确认的音符。
    pitch_result_t confirmed_pitch;  // 最近一个稳定音高结果。
    note_result_t confirmed_note;  // 该音高对应的可读音名及音分。
    float confirmed_history[3];  // 平滑频率时使用的最近三个确认读数。
    unsigned confirmed_count;  // 确认历史中实际有效的读数个数。
    int candidate_midi;  // 当前候选音符编号。
    unsigned candidate_frames;  // 候选音已连续出现的帧数。
    float candidate_history[3];  // 最近三个候选频率。
    unsigned candidate_count;  // 候选历史中实际有效的读数个数。
    unsigned lost_frames;  // 已连续多少帧没能更新确认音，用于限制保持时长。
} pitch_tracker_t;

// Initialize to zero before first use; reset after a discontinuity in audio.
void pitch_tracker_reset(pitch_tracker_t *tracker);  // 清掉候选音、已确认音和历史帧计数，重新开始跟踪。
// One update per audio hop. Accepts raw detector output, for deterministic replay as well.
tuner_result_t pitch_tracker_update(pitch_tracker_t *tracker, pitch_result_t raw);  // 用跟谱模式所需的连续四帧确认新音。
tuner_result_t pitch_tracker_update_with_confirmation(pitch_tracker_t *tracker, pitch_result_t raw, unsigned confirm_frames);  // 按指定的确认帧数更新跟踪，保持时长沿用跟谱参数。
tuner_result_t pitch_track(pitch_tracker_t *tracker, const float samples[PITCH_FRAME_SIZE]);  // 跟谱入口：先估基频，再用跟谱的确认和保持参数更新状态。
tuner_result_t pitch_track_live(pitch_tracker_t *tracker, const float samples[PITCH_FRAME_SIZE]);  // 基本识别和滑奏入口：用快速参数对同一个基频检测结果进行跟踪。
const char *pitch_tracking_name(pitch_tracking_state_t state);  // 把内部跟踪状态换成串口诊断用的文字。
#endif
