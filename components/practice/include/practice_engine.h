#ifndef SONARIA_PRACTICE_ENGINE_H
#define SONARIA_PRACTICE_ENGINE_H
#include "note_event_detector.h"  // 使用响度包络和重复按键判定接口。
typedef struct
{
    practice_session_t session;  // 保存曲目、进度和最近一次对谱结果。
    note_event_detector_t events;  // 响度包络和起音候选的历史。
    pitch_tracker_t tracker;  // 连续多帧确认音名所需的状态。
    float frame[PITCH_FRAME_SIZE];  // 存放 1024 个浮点振幅，16 kHz 采样时覆盖 64 ms。
    size_t filled;  // 当前窗口中已有多少个有效点。
    tuner_result_t pitch;  // 最近一帧的原始和稳定音高结果。
} practice_engine_t;
void practice_engine_reset_audio(practice_engine_t *engine);  // 丢弃未满的窗口，清除音高跟踪和起音历史；已选曲目与乐谱进度保留。
// Process continuous pitch only; do not update the score or articulation state.
bool practice_engine_live_sample(practice_engine_t *engine, float sample);  // 基本识别与滑奏共用这个入口，只推进快速音高跟踪。
// Returns true at each processed audio hop. has_event is true only if a judged event exists.
bool practice_engine_sample(practice_engine_t *engine, float sample, bool *has_event,  // 跟谱把同一份样本用于响度和音高，等一帧算完再判断是否产生一次演奏事件。
                            practice_result_t *result);
#endif
