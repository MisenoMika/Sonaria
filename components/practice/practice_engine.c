#include "practice_engine.h"  // 使用音高窗口、起音检测和跟谱会话组成的引擎。
#include <string.h>  // 使用 C 字符串和内存块操作。
void practice_engine_reset_audio(practice_engine_t *e)  // 丢弃未满的窗口，清除音高跟踪和起音历史；已选曲目与乐谱进度保留。
{
    e->filled = 0;  // 把窗口有效点数清零，旧数据不会参与下一帧。
    pitch_tracker_reset(&e->tracker);  // 清掉候选音、已确认读数及历史帧。
    note_event_reset(&e->events);  // 清掉响度谷底、起音标记和上次按键。
    e->pitch = (tuner_result_t){  // 重新建立对外可读的音高结果。
        .pitch = {.status = PITCH_SILENCE}, .raw = {.status = PITCH_SILENCE}, .candidate_midi = -1};  // 将原始与稳定结果都置为静音，候选音设为无效编号。
}
static bool pitch_sample(practice_engine_t *e, float sample, bool live)  // 将一个新样本追加到窗口；满 1024 点时估计音高，再保留重叠部分。
{
    e->frame[e->filled++] = sample;  // 把新点写入数组末端，再把有效点数加一。
    if (e->filled != PITCH_FRAME_SIZE)  // 看本点到来后是否已凑齐 1024 个点。
        return false;  // 未满一帧，告诉上层继续收样本。
    const size_t hop = live ? PITCH_LIVE_HOP_SIZE : PITCH_HOP_SIZE;  // 快速模式每次移 256 点（16 ms），跟谱每次移 512 点（32 ms）。
    e->pitch = live ? pitch_track_live(&e->tracker, e->frame) : pitch_track(&e->tracker, e->frame);  // 依据模式估算音高并更新跟踪结果，保存到引擎供显示或判分。
    memmove(e->frame, e->frame + hop,  // 把仍有用的旧点挪到数组开头，下次只需补足一个步长。
            (PITCH_FRAME_SIZE - hop) * sizeof(float));  // 移动的字节数为保留点数乘以每个浮点数的大小。
    e->filled = PITCH_FRAME_SIZE - hop;  // 下次从保留的数据末尾继续写。
    return true;  // 已经产生一帧分析结果。
}

bool practice_engine_live_sample(practice_engine_t *e, float sample)  // 基本识别与滑奏共用这个入口，只推进快速音高跟踪。
{
    return pitch_sample(e, sample, true);  // 传入 true，选择快速步长和跟踪参数。
}

bool practice_engine_sample(practice_engine_t *e, float sample, bool *has_event,  // 跟谱把同一份样本用于响度和音高，等一帧算完再判断是否产生一次演奏事件。
                            practice_result_t *result)  // result 用来返回本次跟谱对错和完成状态。
{
    *has_event = false;  // 默认本次没有新的按键事件。
    if (e->session.state != PRACTICE_ACTIVE)  // 只有会话处于练习中才会收音并推进谱面。
        return false;  // 返回假告知调用方本点未产生新帧。
    note_event_sample(&e->events, sample);  // 响度支路逐点接收，重叠窗口里的旧样本不会被重复计数。
    if (!pitch_sample(e, sample, false))  // 同一个样本再送入跟谱的音高支路，false 选择跟谱步长。
        return false;  // 不满一帧时，保留已更新的响度状态，等后续样本。
    practice_note_event_t event;  // 准备暂存此次检测到的音符和起音类型。
    if (note_event_update(&e->events, &e->pitch, &event))  // 音高稳定后可生成换音事件；同音重弹还需要新的起音证据，再由乐谱判断对错。
        *has_event = practice_session_event(&e->session, event, result);  // 把有效演奏事件交给乐谱比较，是否成功写在 has_event 中。
    return true;  // 表示本次已有新音高帧，即使没有按键事件也返回真。
}
