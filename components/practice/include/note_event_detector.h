#ifndef SONARIA_NOTE_EVENT_DETECTOR_H
#define SONARIA_NOTE_EVENT_DETECTOR_H
#include "practice_session.h"  // 使用逐音对谱的会话与演奏事件类型。
#include "pitch_tracker.h"  // 使用跨帧跟踪状态和已确认的音高。
#define PRACTICE_ENVELOPE_SAMPLES 64  // 每 64 个新样本计算一个响度值。
#define PRACTICE_SILENCE_SAMPLES (PITCH_SAMPLE_RATE * 32 / 1000)  // 静音持续至少 32 ms 后再变响，可形成起音候选。
#define PRACTICE_DIP_SAMPLES (PITCH_SAMPLE_RATE * 8 / 1000)  // 低谷至少持续 8 ms，才开始等待回升。
#define PRACTICE_REPEAT_MIN_SAMPLES (PITCH_SAMPLE_RATE * 100 / 1000)  // 同音重弹与上次已发事件至少相距 100 ms。
#define PRACTICE_ATTACK_WAIT_SAMPLES (PITCH_SAMPLE_RATE * 64 / 1000)  // 候选起音出现后至少等待 64 ms 再确认重弹。
#define PRACTICE_ATTACK_EXPIRY_SAMPLES (PITCH_SAMPLE_RATE * 500 / 1000)  // 超过 500 ms 的候选起音失效。
typedef struct
{
    uint64_t samples, last_event_sample, attack_sample;  // 当前样本时刻、上次发出事件时刻和候选起音时刻。
    int last_midi;  // 上次发出事件的音号，用来判断本次是否为重弹。
    float sum_sq, peak, trough, reference, rms;  // 记录累加能量、峰值、谷底、谷前参考和当前响度。
    unsigned block_samples, quiet_samples, dip_samples;  // 当前块、持续安静和持续低谷的采样点数。
    bool dipping, attack_pending;  // 分别表示正在等低谷反弹、已经发现一个候选起音。
} note_event_detector_t;
void note_event_reset(note_event_detector_t *d);  // 把起音历史清零，上一音设为无效，下一次有效音可作为新音。
// Called once for each newly acquired sample, not on overlapping frame data.
void note_event_sample(note_event_detector_t *d, float sample);  // 每到一个新样本累加一次能量，每满 64 点更新响度并寻找新起音。
bool note_event_update(note_event_detector_t *d, const tuner_result_t *r,  // 在音高帧到齐时合并响度与音高，区分换音、同音重弹和持续按住。
                       practice_note_event_t *event);
#endif
