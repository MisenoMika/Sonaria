#ifndef SONARIA_SWEEP_DEMO_H
#define SONARIA_SWEEP_DEMO_H
#include "pitch_tracker.h"  // 使用跨帧跟踪状态和已确认的音高。
#include <stdint.h>  // 使用位宽确定的整数类型。

#define SWEEP_NOTE_COUNT 22  // C3 至 C6 的白键参考音序长度。
typedef enum { SWEEP_AUTO, SWEEP_UP, SWEEP_DOWN } sweep_direction_t;  // 滑奏可自动判断方向，也可明确指定上行或下行。
typedef struct {
    sweep_direction_t direction;  // 本轮采用的音序方向。
    bool complete;  // 记录和评分是否已结束。
    unsigned count;  // 目前记下了多少个不同于上一个的音。
    int notes[SWEEP_NOTE_COUNT];  // 按经过的顺序保存各音的 MIDI 编号。
    unsigned errors;  // 序列对齐产生的最少错误数。
    uint64_t samples, first_sample, last_sample;  // 样本计数用于求首末换音的时间差，以及判断是否超时。
} sweep_demo_t;

typedef enum { SWEEP_WRONG, SWEEP_MISSING, SWEEP_EXTRA } sweep_error_kind_t;  // 区分替换错音、漏音和多音。
typedef struct {
    sweep_error_kind_t kind;  // 这条错误属于哪种编辑类型。
    unsigned expected_pos, actual_pos; // 1-based; 0 when absent. 谱面和实奏中的位置从 1 起算；缺失侧为 0。
    int expected_midi, actual_midi;     // -1 when absent. 缺失侧没有有效音高，用 −1 占位。
} sweep_error_t;

// Reconstruct the same minimum-edit alignment used for the final accuracy.
unsigned sweep_demo_errors(const sweep_demo_t *demo, sweep_error_t errors[SWEEP_NOTE_COUNT]);  // 把演奏音序与标准白键序列对齐，算出最少改动数；传入错误数组时还原错误位置。

void sweep_demo_start(sweep_demo_t *demo, sweep_direction_t direction);  // 清空上一轮音序与计数，保存本轮指定的上行、下行或自动方向。
int sweep_demo_expected(sweep_direction_t direction, unsigned index);  // 按方向和下标取标准白键音；下行时倒着读同一张表。
// Count capture samples independently of the analysis hop.
void sweep_demo_tick(sweep_demo_t *demo);  // 每输入一个新采样点，滑奏时钟前进一步。
void sweep_demo_update(sweep_demo_t *demo, const tuner_result_t *pitch);  // 每个新音高帧检查一次，遇到与上个记录不同的确认音才把它加入音序。
void sweep_demo_finish(sweep_demo_t *demo);  // 按当前已记录的音序结算一次，标记本轮完成。
float sweep_demo_accuracy(const sweep_demo_t *demo);  // 按 22 个标准音计算吻合率，每个最少编辑错误扣去一个音的分值。
float sweep_demo_rate(const sweep_demo_t *demo);  // 首末记音之间的换音次数除以经过的秒数，得到每秒经过多少个音。
const char *sweep_demo_direction_name(sweep_direction_t direction);  // 把方向枚举变成屏幕和串口可用的文字。
#endif
