#include "practice_session.h"  // 使用逐音对谱的会话与演奏事件类型。
#include <stdio.h>  // 使用标准文本输出或格式化函数。
void practice_session_select(practice_session_t *s, const practice_score_t *score)  // 保留选定乐谱，把谱面退回曲首，清空错误数和上一个演奏音。
{
    *s = (practice_session_t){.score = score, .state = PRACTICE_READY, .last_event = {.midi = -1}};  // 保留所选曲谱，从头初始化会话，上一次实奏音设为无效。
}
bool practice_session_start(practice_session_t *s, bool restart)  // 检查是否选曲，并从第一个音开始或重新开始练习。
{
    if (!s->score || !s->score->count || (s->state == PRACTICE_ACTIVE && !restart))  // 无曲、曲目为空，或已运行且未要求重练时拒绝启动。
        return false;  // 启动失败，不改动原会话。
    const practice_score_t *score = s->score;  // 先保存乐谱指针，以便重置进度时继续使用同一首曲子。
    practice_session_select(s, score);  // 复用选曲逻辑把当前位置、错误数和反馈清零。
    s->state = PRACTICE_ACTIVE;  // 进入可接收音符事件的练习状态。
    return true;  // 告知命令处理模块启动成功。
}
void practice_session_stop(practice_session_t *s) { s->state = PRACTICE_STOPPED; }  // 把跟谱状态改为已停止，后续采样不再推进谱面。
bool practice_session_event(practice_session_t *s, practice_note_event_t event,  // 取当前位置的目标 MIDI 音号，与本次演奏音号比较，填入对谱结果。
                            practice_result_t *r)  // r 是回传本次对谱详情的地址。
{
    if (s->state != PRACTICE_ACTIVE || !s->score || s->position >= s->score->count ||  // 检查会话是否正在运行、曲谱存在且位置仍在范围内。
        event.midi < 0 || event.midi > 127)  // 同时要求事件携带合法的 MIDI 编号。
        return false;  // 任一条件不符就跳过本事件。
    *r = (practice_result_t){.score = s->score,  // 先把本次判断所依据的曲谱写入结果。
                             .index = s->position,  // 保存判分发生时的谱面下标。
                             .expected = s->score->notes[s->position],  // 保存当前目标音；即使后面移动谱面，这次事件仍能追溯到原位置。
                             .actual = event};  // 将实际弹出的整个事件存入结果。
    s->last_event = event;  // 更新屏幕要展示的最近实奏事件。
    if (event.midi == r->expected.midi)  // 跟谱按音符编号判对错；音分偏差另行保留供显示。
    {
        s->feedback = PRACTICE_CORRECT;  // 给界面设置正确反馈。
        if (++s->position == s->score->count)  // 弹对才进入下一音；越过最后一个目标时标记整曲完成。
            s->state = PRACTICE_COMPLETE;  // 已走完整首，设置练习完成状态。
    }
    else  // 音号与目标不符时转入错音处理。
    {
        s->feedback = PRACTICE_WRONG;  // 给界面设置错误反馈。
        ++s->errors;  // 弹错只增加错误数，目标音留在原位等待重试。
    }
    r->feedback = s->feedback;  // 把本次对错写回结果。
    r->complete = s->state == PRACTICE_COMPLETE;  // 用布尔值告知调用方是否刚好完成全曲。
    return true;  // 本事件已处理，主循环可以报告和刷新。
}
void practice_format_error(const practice_result_t *r, char *out, size_t size)  // 把错音所在的小节、拍位、预期音和实际音写成一行串口提示。
{
    char expected[8], actual[8], beat[16];  // 为预期音名、实际音名和拍位文本留空间。
    practice_note_name(r->expected.midi, expected, sizeof expected);  // 将目标编号转成音名。
    practice_note_name(r->actual.midi, actual, sizeof actual);  // 将实际编号转成音名。
    unsigned per_beat = PRACTICE_TICKS_PER_QUARTER * 4 / r->score->denominator;  // 按拍号分母折算每拍的时值，再把小节内的偏移量换成第几拍。
    if (r->expected.bar_ticks % per_beat == 0)  // 拍内余数为零说明目标恰在整数拍上。
        snprintf(beat, sizeof beat, "%u", r->expected.bar_ticks / per_beat + 1);  // 对整拍用从一开始的整数拍号。
    else  // 否则要输出含小数的拍位。
        snprintf(beat, sizeof beat, "%.3f", 1.0 + (double)r->expected.bar_ticks / per_beat);  // 把小节内的时值偏移除以每拍时值，保留三位小数。
    snprintf(out, size, "ERROR song=%s note=%zu/%zu bar=%u beat=%s expected=%s actual=%s",  // 将曲目、音序号、小节、拍位与对照音名组成一行。
             r->score->id, r->index + 1, r->score->count, r->expected.bar, beat, expected, actual);  // 显示给演奏者的音序号从一开始计。
}
