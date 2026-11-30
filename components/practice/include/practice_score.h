#ifndef SONARIA_PRACTICE_SCORE_H
#define SONARIA_PRACTICE_SCORE_H
#include <stddef.h>  // 引入标准长度类型及空指针常量。
#include <stdint.h>  // 使用位宽确定的整数类型。
#define PRACTICE_TICKS_PER_QUARTER 96  // 每个四分音符划分为 96 个时值单位，用于定位拍位。

typedef struct
{
    uint8_t midi;  // 这个谱面音符的 MIDI 编号。
    uint16_t ticks;  // 音符时值，以 ticks 为单位。
    uint16_t bar;       // 1-based 小节号从 1 开始。
    uint16_t bar_ticks; // Offset from the measure start. 相对该小节开头的时值偏移。
} practice_score_note_t;
typedef struct
{
    const char *id, *title;  // 曲目编号及显示名称。
    uint16_t bpm;  // 曲目的每分钟拍数。
    uint8_t numerator, denominator;  // 拍号的分子与分母。
    const practice_score_note_t *notes;  // 按演奏顺序排列的目标音表。
    size_t count;  // 乐谱包含多少个目标音。
} practice_score_t;
extern const practice_score_t practice_scores[];  // 编译乐谱时生成的曲目表，保存每首曲子的元数据和音符数组。
extern const size_t practice_score_count;  // 编译进固件的曲目数。
const practice_score_t *practice_score_find(const char *id);  // 用曲目编号查板上的乐谱表，找到就返回该谱的地址。
void practice_note_name(int midi, char *out, size_t size);  // 把 MIDI 编号格式化成 C4、A4 等可读音名；超出范围时写入两个短横线。
#endif
