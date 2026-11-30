#ifndef SONARIA_PRACTICE_CONTROL_H
#define SONARIA_PRACTICE_CONTROL_H
#include "practice_engine.h"  // 使用音高窗口、起音检测和跟谱会话组成的引擎。
#include "sweep_demo.h"  // 使用滑奏音序、打分和速度统计接口。
typedef void (*practice_emit_fn)(const char *line, void *context);  // 控制模块通过这个回调输出一整行文字。
typedef enum
{
    PRACTICE_MODE_SCORE,  // 跟谱训练，用目标音判断每次实际演奏事件。
    PRACTICE_MODE_LIVE,  // 基本识别，直接显示当前音高。
    PRACTICE_MODE_DEMO  // 滑奏演示，记录音序再评分。
} practice_mode_t;
typedef struct
{
    practice_engine_t engine;  // 引擎保存音频窗口、音高状态、起音检测器和跟谱进度。
    practice_mode_t mode;  // 当前选中的工作模式。
    bool debug;  // 控制是否输出详细的串口诊断。
    sweep_demo_t demo;  // 滑奏单独保存本轮演奏的音序与得分。
    sweep_direction_t demo_direction;  // 下次开始滑奏时使用的方向设置。
} practice_control_t;
void practice_control_init(practice_control_t *c);  // 上电时选好默认乐谱和模式，并清空上次音频的识别状态。
bool practice_control_listening(const practice_control_t *c);  // 决定这个样本是否要送入算法：基本识别一直监听，跟谱要先开始，滑奏完成后停止收音。
bool practice_control_sample(practice_control_t *c, float sample, bool *has_event,  // 主循环每次传入一个归一化振幅；返回真表示分析完一帧，has_event 单独表示判出了跟谱事件。
                             practice_result_t *result);
// All mutations run on the audio/control owner; input task only queues command strings.
bool practice_control_command(practice_control_t *c, const char *line, practice_emit_fn emit,  // 解析串口送来的一整行命令；返回真时主循环会同步调试记录并刷新画面。
                              void *context);
void practice_control_report_demo(const practice_control_t *c, practice_emit_fn emit, void *context);  // 按顺序输出滑奏总分、实际音序，以及每一处错音、漏音或多音。
void practice_control_report_event(const practice_control_t *c, const practice_result_t *r,  // 报告一次已经判分的跟谱事件：错音输出位置，开启调试后还输出起音类型和进度。
                                   practice_emit_fn emit, void *context);
#endif
