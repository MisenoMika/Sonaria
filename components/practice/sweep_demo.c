#include "sweep_demo.h"  // 使用滑奏音序、打分和速度统计接口。
#include <stddef.h>  // 引入标准长度类型及空指针常量。

#define SWEEP_TIMEOUT_SAMPLES (PITCH_SAMPLE_RATE * 3 / 4)  // 没有新音达到采样率的四分之三秒，即触发超时结算。

static const int white_keys[SWEEP_NOTE_COUNT] = {  // C3 到 C6 的白键编号，连同两个端点共 22 音。
    48, 50, 52, 53, 55, 57, 59, 60, 62, 64, 65,  // 参考表前半段从 C3 开始，只列白键的 MIDI 编号。
    67, 69, 71, 72, 74, 76, 77, 79, 81, 83, 84  // 后半段延伸到 C6，末位编号为 84。
};

void sweep_demo_start(sweep_demo_t *d, sweep_direction_t direction)  // 清空上一轮音序与计数，保存本轮指定的上行、下行或自动方向。
{
    *d = (sweep_demo_t){.direction = direction};  // 结构体整体清零，只保留指定方向。
}

int sweep_demo_expected(sweep_direction_t direction, unsigned index)  // 按方向和下标取标准白键音；下行时倒着读同一张表。
{
    if (index >= SWEEP_NOTE_COUNT || direction == SWEEP_AUTO)  // 下标越界或方向尚未确定时，无法读取标准音。
        return -1;  // 用 −1 表示该位置没有确定的标准音。
    return white_keys[direction == SWEEP_DOWN ? SWEEP_NOTE_COUNT - 1 - index : index];  // 上行顺序读，下行从最后一个元素往前读。
}

static unsigned min(unsigned a, unsigned b) { return a < b ? a : b; }  // 取两个编辑代价的较小值，用来比较不同的音序对齐方法。

unsigned sweep_demo_errors(const sweep_demo_t *d, sweep_error_t errors[SWEEP_NOTE_COUNT])  // 把演奏音序与标准白键序列对齐，算出最少改动数；传入错误数组时还原错误位置。
{
    // Full edit-distance matrix permits backtracking the exact error locations. 保留完整代价表才能倒推每个错误位置。
    // Counts are bounded by 22, so the matrix needs only 529 bytes. 序列长度最多 22，代价可存入一个字节。
    uint8_t cost[SWEEP_NOTE_COUNT + 1][SWEEP_NOTE_COUNT + 1];  // 额外的第零行和第零列用于表示空序列。
    sweep_direction_t direction = d->direction == SWEEP_AUTO ? SWEEP_UP : d->direction;  // 若整轮都没能推断方向，结算时以上行为参考。
    for (unsigned j = 0; j <= SWEEP_NOTE_COUNT; ++j)  // 初始化实际序列为空时的整行代价。
        cost[0][j] = j;  // 从空序列得到 j 个标准音，需要补 j 个音。
    for (unsigned i = 1; i <= d->count; ++i) {  // 逐步纳入实际弹出的前 i 个音。
        cost[i][0] = i;  // 目标序列为空时，要去掉所有 i 个多出的实奏音。
        for (unsigned j = 1; j <= SWEEP_NOTE_COUNT; ++j)  // 逐步扩展目标序列的长度。
            cost[i][j] = min(min(cost[i - 1][j] + 1, cost[i][j - 1] + 1),  // 比较多一个音、漏一个音和配对这两个音的代价，保留最小值。
                             cost[i - 1][j - 1] +  // 对角单元格代表前一对音已经对齐。
                                 (d->notes[i - 1] != sweep_demo_expected(direction, j - 1)));  // 当前音相同不加代价，不同就加一。
    }
    unsigned count = cost[d->count][SWEEP_NOTE_COUNT];  // 矩阵右下角就是两段完整序列之间所需的最少改动次数。
    if (!errors)  // 调用方未提供错误数组时无需回溯。
        return count;  // 直接返回最少编辑次数。

    unsigned i = d->count, j = SWEEP_NOTE_COUNT, remaining = count;  // 从实际和目标两段末尾开始，并从错误数组末尾填写。
    while (i || j) {  // 一直回溯到两边都到达起点。
        int actual = i ? d->notes[i - 1] : -1;  // 当前实奏音，若实奏侧已空则取占位值。
        int expected = j ? sweep_demo_expected(direction, j - 1) : -1;  // 当前目标音，若目标侧已空则取占位值。
        // Prefer exact matches, then substitutions in equally good alignments. 同代价时优先精确匹配，其次考虑替换。
        // Walk backwards and fill the output backwards to preserve playing order. 逆向回溯也逆向写入，所以输出仍按演奏次序排列。
        if (i && j && actual == expected && cost[i][j] == cost[i - 1][j - 1]) {  // 两音相同且代价没增加时，两边同时前进一步回溯。
            --i;  // 回到上一个实奏位置。
            --j;  // 回到上一个标准音。
        } else if (i && j && cost[i][j] == cost[i - 1][j - 1] + 1) {  // 两边都有音且对角代价加一时，按一个错音处理。
            errors[--remaining] = (sweep_error_t){SWEEP_WRONG, j, i, expected, actual};  // 当前实际音与目标音配作一对，但音高不同，登记错音。
            --i;  // 消耗这个实奏音。
            --j;  // 同时消耗对应目标音。
        } else if (j && cost[i][j] == cost[i][j - 1] + 1) {  // 向左回溯可以少一次改动时，说明目标有音而实际漏掉。
            errors[--remaining] = (sweep_error_t){SWEEP_MISSING, j, 0, expected, -1};  // 只消耗目标序列的一个位置，登记为漏音。
            --j;  // 只回退目标位置。
        } else {  // 剩下的情况按实奏多出一个音处理。
            errors[--remaining] = (sweep_error_t){SWEEP_EXTRA, 0, i, -1, actual};  // 只消耗实奏序列的一个位置，登记为多音。
            --i;  // 只回退实奏位置。
        }
    }
    return count;  // 返回已还原的错误总数。
}

void sweep_demo_finish(sweep_demo_t *d)  // 按当前已记录的音序结算一次，标记本轮完成。
{
    if (d->complete)  // 已经结算过的滑奏保持现有成绩。
        return;  // 直接返回以免重复结算。
    d->errors = sweep_demo_errors(d, NULL);  // 只需最少编辑数，不请求输出错误明细。
    d->complete = true;  // 锁定结果，停止接收后续音符。
}

void sweep_demo_tick(sweep_demo_t *d)  // 每输入一个新采样点，滑奏时钟前进一步。
{
    if (!d->complete)  // 只在本轮仍进行时计时。
        ++d->samples;  // 每收到一个新采样点加一。
}

void sweep_demo_update(sweep_demo_t *d, const tuner_result_t *p)  // 每个新音高帧检查一次，遇到与上个记录不同的确认音才把它加入音序。
{
    if (d->complete)  // 结算后即使调用此函数也保持结果。
        return;  // 立即退出，不修改计数。
    if (p->tracking == TRACK_CONFIRMED && p->pitch.status == PITCH_VALID) {  // 只接受已经确认且仍然有效的音高。
        int midi = p->note.midi;  // 读出该稳定音的 MIDI 编号。
        if (!d->count || midi != d->notes[d->count - 1]) {  // 同一键持续多帧时只记录一次。
            if (!d->count) {  // 首个有效音到来时记录起点。
                if (d->direction == SWEEP_AUTO)  // 自动方向才需要用首音推断。
                    d->direction = midi <= 66 ? SWEEP_UP : SWEEP_DOWN;  // 自动方向看第一个确认音：MIDI 编号不高于 66 选上行，否则选下行。
                d->first_sample = d->samples;  // 存下首音的采样时刻，供速度计算。
            }
            d->notes[d->count++] = midi;  // 把音号写入序列末端，再增加已记录数。
            d->last_sample = d->samples;  // 更新最近一次收进新音的时刻。
            if (d->count == SWEEP_NOTE_COUNT)  // 记录满 22 个音就按完成处理。
                sweep_demo_finish(d);  // 立即结算本轮。
        }
    }
    // A partial sweep must still produce a result if some keys were missed. 即使有漏音也能用超时结束并得到分数。
    if (d->count && d->samples - d->last_sample >= SWEEP_TIMEOUT_SAMPLES)  // 已收过音且 0.75 秒没有新音时，即使不足 22 个也结算。
        sweep_demo_finish(d);  // 用已有部分与完整标准序列比较。
}

float sweep_demo_accuracy(const sweep_demo_t *d)  // 按 22 个标准音计算吻合率，每个最少编辑错误扣去一个音的分值。
{
    return 100.0f * (SWEEP_NOTE_COUNT - d->errors) / SWEEP_NOTE_COUNT;  // 从 22 个标准位置中扣掉编辑代价，换算成百分数。
}

float sweep_demo_rate(const sweep_demo_t *d)  // 首末记音之间的换音次数除以经过的秒数，得到每秒经过多少个音。
{
    return d->count > 1 && d->last_sample > d->first_sample  // 至少有两次记音且时间差为正，才能计算速度。
        ? (float)(d->count - 1) * PITCH_SAMPLE_RATE / (d->last_sample - d->first_sample) : 0;  // 用换音间隔数除以秒数；资料不足时速度记零。
}

const char *sweep_demo_direction_name(sweep_direction_t direction)  // 把方向枚举变成屏幕和串口可用的文字。
{
    return direction == SWEEP_UP ? "UP" : direction == SWEEP_DOWN ? "DOWN" : "AUTO";  // 将方向枚举换成 UP、DOWN 或 AUTO。
}
