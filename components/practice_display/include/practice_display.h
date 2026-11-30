#ifndef SONARIA_PRACTICE_DISPLAY_H
#define SONARIA_PRACTICE_DISPLAY_H
#include "practice_session.h"  // 使用逐音对谱的会话与演奏事件类型。
#include "pitch_tracker.h"  // 使用跨帧跟踪状态和已确认的音高。
#include "sweep_demo.h"  // 使用滑奏音序、打分和速度统计接口。
#include "oled_display.h"  // 使用帧缓冲、绘图及 SPI 刷屏接口。
void practice_live_screen_render(oled_frame_t *frame, const tuner_result_t *result);  // 复用调音器页面展示连续识别结果，并改用实时模式标题。
void practice_screen_render(oled_frame_t *frame, const practice_session_t *session);  // 把乐谱目标、实际演奏音和判分反馈画入同一帧。
void practice_demo_screen_render(oled_frame_t *frame, const sweep_demo_t *demo);  // 滑奏过程中显示经过的音，结束后显示序列成绩、错误数和速度。
void practice_display_publish_demo(const sweep_demo_t *demo, bool debug);  // 复制滑奏音序及评分状态，并标记为滑奏界面。
void practice_display_start(void);  // 创建只保留一条最新画面的队列，并启动显示任务。
void practice_display_publish(const practice_session_t *session, bool debug);  // 复制跟谱会话快照，让显示任务读取当前目标、进度和对错。
void practice_display_publish_live(const tuner_result_t *result, bool debug);  // 复制当前音高跟踪结果，并标记为基本识别界面。
#endif
