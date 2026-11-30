#include "pitch_tracker.h"  // 使用跨帧跟踪状态和已确认的音高。
#include <string.h>  // 使用 C 字符串和内存块操作。

_Static_assert(PITCH_HOLD_MS % PITCH_HOP_MS == 0, "Hold must align to audio hops");  // 保证跟谱保持时间能换算成整数个更新步长。
_Static_assert(PITCH_LIVE_HOLD_MS % PITCH_LIVE_HOP_MS == 0, "Live hold must align to audio hops");  // 快速模式也须能按整帧计保持时间。

void pitch_tracker_reset(pitch_tracker_t *tracker)  // 清掉候选音、已确认音和历史帧计数，重新开始跟踪。
{
    memset(tracker, 0, sizeof(*tracker));  // 把整个跟踪器复位，避免把切换前的音误带到下一段。
}

static void push(float history[3], unsigned *count, float value)  // 保留最近三个频率值；满了就移出最旧的一个。
{
    if (*count < 3) history[(*count)++] = value;  // 历史不足三个时直接追加。
    else {  // 历史已满三个值，就移出最旧的一帧。
        history[0] = history[1];  // 丢弃最早的频率，让后两个依次前移。
        history[1] = history[2];  // 把原先最新的值移到中间。
        history[2] = value;  // 末尾放入当前帧频率。
    }
}

static float median3(float a, float b, float c)  // 找出三个频率的中间值，压低一次偶然跳高或跳低对读数的影响。
{
    if (a > b) { float t = a; a = b; b = t; }  // 先保证前两个数从小到大。
    if (b > c) { float t = b; b = c; c = t; }  // 再把后两个数中的较大者移到末尾。
    return a > b ? a : b;  // 剩下两个数中较大的一个就是原来三个数的中位数。
}

static void clear_candidate(pitch_tracker_t *tracker)  // 把候选帧数和候选频率个数归零，上一候选从此失效。
{
    tracker->candidate_frames = 0;  // 下一帧必须重新开始累计同一个候选音。
    tracker->candidate_count = 0;  // 以前的候选频率也不再参与平滑。
}

static void update_confirmed(pitch_tracker_t *tracker, pitch_result_t raw)  // 更新已确认频率，攒够三个值时先取中位数，再换算音名与音分。
{
    tracker->confirmed_pitch = raw;  // 先保留当前帧的原始测量。
    if (tracker->confirmed_count == 3)  // 只有集齐三个历史值才做中位数平滑。
        tracker->confirmed_pitch.frequency_hz = median3(tracker->confirmed_history[0], tracker->confirmed_history[1], tracker->confirmed_history[2]);  // 用最近三次同音的中间频率覆盖本次对外读数。
    frequency_to_note(tracker->confirmed_pitch.frequency_hz, &tracker->confirmed_note);  // 从平滑后的频率重新计算音名与音分。
    tracker->has_confirmed = true;  // 后续帧可沿用这个已确认的音。
    tracker->lost_frames = 0;  // 收到可靠更新后重新计算失跟时长。
}

static tuner_result_t output(const pitch_tracker_t *tracker, pitch_result_t raw, pitch_tracking_state_t state)  // 整理本帧原始测量、候选状态和最终可对外显示的音高。
{
    tuner_result_t result = {.raw = raw, .tracking = state,  // raw 始终保存当前帧；tracking 说明跟踪器作了什么决定。
        .candidate_midi = tracker->candidate_frames ? tracker->candidate_midi : -1,  // 无候选时用 -1 作为占位。
        .candidate_frames = tracker->candidate_frames};  // 对外给出候选音已连续出现的帧数。
    if (state == TRACK_CONFIRMED || state == TRACK_HOLD) {  // 已确认和短时保持两种状态都可输出旧或新的稳定读数。
        result.pitch = tracker->confirmed_pitch;  // 复制稳定频率。
        result.note = tracker->confirmed_note;  // 复制与稳定频率对应的音名和偏差。
    } else {  // 没有可用稳定音时，仍把本帧的响度和置信指标传给调用方。
        result.pitch = (pitch_result_t){.status = raw.status == PITCH_SILENCE ? PITCH_SILENCE : PITCH_UNCERTAIN,  // 尚无可显示音高时，仍区分静音与不确定。
                                       .rms = raw.rms, .confidence = raw.confidence};  // 保留响度和置信指标，便于调试。
    }
    return result;  // 把本帧整理好的结果返回给引擎。
}

static tuner_result_t update(pitch_tracker_t *tracker, pitch_result_t raw, unsigned confirm_frames, unsigned hold_frames)  // 逐帧决定维持旧音、确认新音、短暂保持或退回等待。
{
    note_result_t note = {0};  // 准备接收当前原始频率对应的音符。
    const bool valid = raw.status == PITCH_VALID && frequency_to_note(raw.frequency_hz, &note);  // 只有有效基频且成功映射为音符，才可用来跟踪。
    if (tracker->has_confirmed && valid && note.midi == tracker->confirmed_note.midi &&  // 优先检查这帧是否仍是之前确认的同一个音。
        raw.confidence >= PITCH_MAINTAIN_CONFIDENCE) {  // 维持旧音的置信门限为 0.85。
        if (tracker->lost_frames) tracker->confirmed_count = 0;  // 失跟后重新跟上时，从头积累平滑用的频率。
        push(tracker->confirmed_history, &tracker->confirmed_count, raw.frequency_hz);  // 把新读数送入三点频率历史。
        update_confirmed(tracker, raw);  // 更新已确认的频率与偏差。
        clear_candidate(tracker);  // 旧音已得到证实，取消其他候选。
        return output(tracker, raw, TRACK_CONFIRMED);  // 本帧立刻返回确认状态。
    }

    if (valid && raw.confidence >= PITCH_CONFIRM_CONFIDENCE) {  // 建立或推进新音候选，门限更高，至少为 0.90。
        if (!tracker->candidate_frames || note.midi != tracker->candidate_midi) {  // 没有候选或候选音改变时，从第一帧重新计数。
            clear_candidate(tracker);  // 丢掉旧候选积累的记录。
            tracker->candidate_midi = note.midi;  // 保存新候选的 MIDI 编号。
        }
        ++tracker->candidate_frames;  // 当前高置信帧给候选计数加一。
        push(tracker->candidate_history, &tracker->candidate_count, raw.frequency_hz);  // 同时保存它的原始频率。
        if (tracker->candidate_frames >= confirm_frames) {  // 检查是否达到本模式所需的连续帧数。
            memcpy(tracker->confirmed_history, tracker->candidate_history, sizeof(tracker->confirmed_history));  // 把候选历史交给已确认音的平滑缓冲。
            tracker->confirmed_count = tracker->candidate_count;  // 同步其中有效频率值的个数。
            update_confirmed(tracker, raw);  // 生成新音的稳定输出。
            clear_candidate(tracker);  // 新音已经确认，候选计数归零。
            return output(tracker, raw, TRACK_CONFIRMED);  // 返回确认状态及对应读数。
        }
    } else {  // 当前帧不够可靠，打断候选音的连续计数。
        clear_candidate(tracker);  // 不合格的一帧会打断候选的连续性。
    }

    if (tracker->has_confirmed) {  // 手中还有上次确认的读数时，可短时间保留。
        // First lost frame starts the hold clock.
        if (tracker->lost_frames++ < hold_frames)  // 每次丢失可靠帧就推进一次保持计数。
            return output(tracker, raw, TRACK_HOLD);  // 保持期间对外继续给出上次稳定音高。
        tracker->has_confirmed = false;  // 超出允许时长，撤销旧音确认。
        tracker->confirmed_count = 0;  // 清空稳定频率历史。
        tracker->lost_frames = 0;  // 复位失跟计数。
    }
    return output(tracker, raw, tracker->candidate_frames ? TRACK_PENDING : TRACK_IDLE);  // 有候选就等待确认，否则回到空闲。
}

tuner_result_t pitch_tracker_update_with_confirmation(pitch_tracker_t *tracker, pitch_result_t raw, unsigned confirm_frames)  // 按指定的确认帧数更新跟踪，保持时长沿用跟谱参数。
{
    return update(tracker, raw, confirm_frames, PITCH_HOLD_MS / PITCH_HOP_MS);  // 用保持毫秒数除以步长毫秒数，换成可保持的帧数。
}

tuner_result_t pitch_tracker_update(pitch_tracker_t *tracker, pitch_result_t raw)  // 用跟谱模式所需的连续四帧确认新音。
{
    return pitch_tracker_update_with_confirmation(tracker, raw, PITCH_CONFIRM_FRAMES);  // 向可配置入口传入默认的跟谱确认帧数。
}

tuner_result_t pitch_track(pitch_tracker_t *tracker, const float samples[PITCH_FRAME_SIZE])  // 跟谱入口：先估基频，再用跟谱的确认和保持参数更新状态。
{
    return pitch_tracker_update(tracker, pitch_detect(&tracker->detector, samples));  // 同一帧先走 YIN，再走跟谱跟踪器。
}

tuner_result_t pitch_track_live(pitch_tracker_t *tracker, const float samples[PITCH_FRAME_SIZE])  // 基本识别和滑奏入口：用快速参数对同一个基频检测结果进行跟踪。
{
    return update(tracker, pitch_detect(&tracker->detector, samples),  // 基本识别与滑奏共用 YIN。
                  PITCH_LIVE_CONFIRM_FRAMES, PITCH_LIVE_HOLD_MS / PITCH_LIVE_HOP_MS);  // 快速通路用两帧确认，最多保留原音 48 ms。
}

const char *pitch_tracking_name(pitch_tracking_state_t state)  // 把内部跟踪状态换成串口诊断用的文字。
{
    switch (state) {  // 根据状态枚举挑选对应的诊断文字。
    case TRACK_PENDING: return "PENDING";  // 有候选音，仍在等待足够多的帧。
    case TRACK_CONFIRMED: return "CONFIRMED";  // 已有可靠音符可供显示或比较。
    case TRACK_HOLD: return "HOLD";  // 暂时沿用此前确认的音。
    default: return "IDLE";  // 其余情形按空闲输出。
    }
}
