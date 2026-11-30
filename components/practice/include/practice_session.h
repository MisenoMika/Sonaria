#ifndef SONARIA_PRACTICE_SESSION_H
#define SONARIA_PRACTICE_SESSION_H
#include "practice_score.h"  // 使用乐谱、MIDI 音符和曲库查找接口。
#include <stdbool.h>  // 提供布尔类型和真假值。
#include <stdint.h>  // 使用位宽确定的整数类型。

typedef enum
{
    PRACTICE_READY,  // 已选曲，等待开始。
    PRACTICE_ACTIVE,  // 正在处理演奏事件。
    PRACTICE_STOPPED,  // 已手动停止。
    PRACTICE_COMPLETE  // 整首乐谱的目标音均已通过。
} practice_state_t;
typedef enum
{
    PRACTICE_NO_FEEDBACK,  // 尚无判分结果。
    PRACTICE_CORRECT,  // 本次演奏音和目标音一致。
    PRACTICE_WRONG  // 本次演奏音与目标音不同。
} practice_feedback_t;
typedef enum
{
    PRACTICE_NEW_NOTE,  // 首次确认或换成不同的音符。
    PRACTICE_REATTACK  // 同一个音再次触键。
} practice_articulation_t;
typedef struct
{
    int midi;  // 被确认的音符编号。
    float frequency, cents;  // 保存这次演奏的稳定频率以及相对标准音的偏差。
    uint64_t sample;  // 从开始处理音频起计数，以采样点为单位记录事件位置。
    practice_articulation_t articulation;  // 记录是换音还是同音重弹。
} practice_note_event_t;
typedef struct
{
    const practice_score_t *score;  // 指向正在练习的乐谱。
    practice_state_t state;  // 本轮跟谱处于哪个阶段。
    size_t position, errors;  // 当前目标音在乐谱中的下标，以及累计错音次数。
    practice_feedback_t feedback;  // 最近一次判为正确、错误，还是尚无判分。
    practice_note_event_t last_event;  // 保留最近演奏事件给显示任务读取。
} practice_session_t;
typedef struct
{
    const practice_score_t *score;  // 此次对谱使用的曲目。
    size_t index;  // 此次判分发生时的谱面下标。
    practice_score_note_t expected;  // 该位置原本要求弹奏的音。
    practice_note_event_t actual;  // 实际演奏事件包含音名编号、频率、音分和起音类型。
    practice_feedback_t feedback;  // 本次事件的判分结果。
    bool complete;  // 本次判断后是否已完成全曲。
} practice_result_t;
void practice_session_select(practice_session_t *s, const practice_score_t *score);  // 保留选定乐谱，把谱面退回曲首，清空错误数和上一个演奏音。
bool practice_session_start(practice_session_t *s, bool restart);  // 检查是否选曲，并从第一个音开始或重新开始练习。
void practice_session_stop(practice_session_t *s);  // 把跟谱状态改为已停止，后续采样不再推进谱面。
bool practice_session_event(practice_session_t *s, practice_note_event_t event,  // 取当前位置的目标 MIDI 音号，与本次演奏音号比较，填入对谱结果。
                            practice_result_t *result);
// Exact, single-line machine-readable learner error (no newline).
void practice_format_error(const practice_result_t *r, char *out, size_t size);  // 把错音所在的小节、拍位、预期音和实际音写成一行串口提示。
#endif
