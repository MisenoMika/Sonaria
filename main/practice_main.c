#include "audio_capture.h"  // 音频输入接口：配置 I2S，取出麦克风送来的 24 位样本。
#include "practice_control.h"  // 模式控制接口：处理串口命令，把样本交给当前模式。
#include "practice_display.h"  // 显示接口：把音高、练习进度或滑奏结果发给 OLED 显示任务。
#include "driver/uart.h"  // 串口驱动收发字节；下一行的接口把标准输入输出接到串口驱动。
#include "driver/uart_vfs.h"  // 让标准输入输出通过已安装的 UART 驱动收发数据。
#include "esp_err.h"  // 提供 ESP_OK 及驱动错误检查宏。
#include "esp_log.h"  // 通过 ESP 日志接口报告错误；计时器用于测量一帧的处理耗时。
#include "esp_timer.h"  // 提供微秒计时，用于记录音高分析的起止时间。
#include "freertos/FreeRTOS.h"  // FreeRTOS 的任务和队列让串口接收与音频处理分别运行。
#include "freertos/task.h"  // 提供创建串口接收任务的接口。
#include "freertos/queue.h"  // 提供在串口与主循环间传递完整命令的队列。
#include <inttypes.h>  // 提供 64 位整数的打印格式，用于输出起音位置和微秒耗时。
#include <math.h>  // 提供 fmaxf 和 log10f，便于把响度换算成分贝。
#include <stdio.h>  // 提供 puts、printf，向串口输出应答和诊断数据。
#include <string.h>  // 引入 C 字符串接口。

#define COMMAND_MAX 80  // 一条命令最多存 79 个字符，最后一个位置留给字符串结束符。
#define COMMAND_QUEUE_LENGTH 8  // 队列最多暂存 8 条完整命令，等待音频主循环取走。
static practice_control_t control;  // 保存当前模式、音高识别状态、跟谱进度和滑奏记录。
static QueueHandle_t commands;  // 串口任务往这个队列写命令，音频主循环从这里取命令。
static int32_t rx_words[BLOCK_FRAMES][2];   //256：缓冲区和采集速度之间留平衡
typedef struct  // 定义队列中一条命令的数据格式。
{
    char line[COMMAND_MAX];  // 队列每次复制一整条命令，因此入队后可以复用串口接收变量。
} command_t;  // 后续用 command_t 表示一整条尚待解析的命令。

static void emit(const char *line, void *ctx)  // 命令应答、跟谱事件和滑奏报告共用这个输出回调。
{
    (void)ctx;  // 回调接口预留了上下文指针，本实现只需要要输出的文字。
    puts(line);  // 将一行文本写到标准输出，并自动补上换行。
}

static void serial_task(void *arg)  // 独立的串口任务：把陆续收到的字节拼成一条命令，遇到回车或换行就提交。
{
    (void)arg;  // 创建任务时没有传参，这里显式忽略 arg。
    command_t cmd = {0};  // 初始化空命令，收到的字符从第一个位置开始填。
    size_t length = 0;  // 跨多次串口读取保留已收字符数，一条命令可以分几批到达。
    bool overflow = false;  // 本行超长后置位，直到行尾才报错并丢弃整行。
    for (;;)  // 串口任务常驻，持续接收新命令。
    {
        uint8_t bytes[64];  // 每次最多读 64 个字节，下面的读取最多等待约 50 毫秒。
        int count = uart_read_bytes(UART_NUM_0, bytes, sizeof bytes, pdMS_TO_TICKS(50));  // 数据读入 bytes；count 是实际读到的字节数。
        for (int i = 0; i < count; ++i)  // 同一批可能含半条或多条命令，因此按字节解析。
        {
            uint8_t ch = bytes[i];  // 保存当前字节，下面判断是否为回车、退格或普通字符。
            if (ch == '\r' || ch == '\n')  // 回车和换行都表示行尾；连续收到两者时，后一个按空行跳过。
            {
                if (overflow)  // 已经超长的一行，在收到行尾后统一报错。
                    puts("ERROR command too long");  // 输出超长提示，本行不会加入队列。
                else if (length)  // 只提交有内容且未超长的命令。
                {
                    cmd.line[length] = 0;  // 在末尾写入零，组成可以交给命令解析函数的 C 字符串。
                    if (xQueueSend(commands, &cmd, 0) != pdTRUE)  // 不等待队列腾位置；队列已满就报告这条命令未能提交。
                        puts("ERROR command queue full");  // 队列已满，告诉发送方这条命令没有入队。
                }
                length = 0;  // 处理完一行，清空长度和超长标记，准备接收下一行。
                overflow = false;  // 带入下一条命令前解除超长标记。
            }
            else if (ch == 8 || ch == 127)  // 兼容两种常见退格码；本行有效且非空时，撤销最后一个字符。
            {
                if (length && !overflow)  // 行内还有字符且未被标为超长，才允许退格。
                    --length;  // 将写入位置退回一格，下一次输入会覆盖被撤销的字符。
            }
            else if (ch >= 32 && ch <= 126)  // 普通输入只接收可打印的 ASCII 字符。
            {
                if (length < sizeof(cmd.line) - 1 && !overflow)  // 留出结束符位置；写不下时标记整行超长。
                    cmd.line[length++] = (char)ch;  // 把字符放在当前末尾，再把长度加一。
                else  // 缓冲区已满或本行已超长时，转入丢弃分支。
                    overflow = true;  // 记住超长状态，后续字符一直丢弃到行尾。
            }
        }
    }
}

static void publish_view(void)  // 按当前模式选择要发送的结果，真正的绘图和刷屏由显示任务完成。
{
    if (control.mode == PRACTICE_MODE_LIVE)  // 当前模式是基本识别时，选择音高结果。
        practice_display_publish_live(&control.engine.pitch, control.debug);  // 基本识别：发送稳定后的音名、频率、音高偏差等信息。
    else if (control.mode == PRACTICE_MODE_DEMO)  // 如果是滑奏演示，就选择本轮音序和统计。
        practice_display_publish_demo(&control.demo, control.debug);  // 滑奏演示：发送已记录的音序、完成状态和评分所需数据。
    else  // 其余模式为跟谱训练，选择会话状态。
        practice_display_publish(&control.engine.session, control.debug);  // 跟谱训练：发送目标音位置、最近一次演奏事件和对错反馈。
}

static void serial_start(void)  // 启动串口控制通路：先建命令队列，再接好串口并创建接收任务。
{
    commands = xQueueCreate(COMMAND_QUEUE_LENGTH, sizeof(command_t));  // 每个队列元素是一份完整的命令副本，最多排队 8 条。
    ESP_ERROR_CHECK(commands ? ESP_OK : ESP_ERR_NO_MEM);  // 队列创建失败时按内存不足处理。
    if (!uart_is_driver_installed(UART_NUM_0))  // UART0 尚未安装驱动时才执行安装。
        ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 512, 2048, 0, NULL, 0));  // 串口尚未安装驱动时，分配 512 字节接收缓冲和 2048 字节发送缓冲。
    uart_vfs_dev_use_driver(UART_NUM_0);  // 让标准输入输出使用 UART0 驱动，串口即可收到命令应答和调试信息。
    ESP_ERROR_CHECK(xTaskCreate(serial_task, "practice_uart", 4096, NULL, 2, NULL) == pdPASS  // 启动接收任务，栈大小 4096 字节，优先级为 2。
                        ? ESP_OK  // 任务创建成功，把结果转成 ESP_OK 供统一检查。
                        : ESP_ERR_NO_MEM);  // 创建失败转成内存不足错误。
}

void app_main(void)  // 固件入口：初始化各模块，然后循环处理命令、读取音频并发布结果。
{
    // 把各模块的日志级别设为错误，串口上更容易看到命令应答和演奏反馈。
    esp_log_level_set("*", ESP_LOG_ERROR);  //只输出error，不输出warn
    practice_control_init(&control);  // 初始化三种模式的控制状态，上电默认选中跟谱模式。
    serial_start();  // 启动串口接收任务；它会把用户输入送到命令队列。
    practice_display_start();  // 启动显示任务，下一行把初始界面状态送进显示队列。
    publish_view();  // 把刚初始化的跟谱待命状态发布给屏幕。
    i2s_chan_handle_t rx = init_microphone(); //从麦克风听声音
    unsigned warmup = WARMUP_FRAMES, report_count = 0;  // 跳过最初的 8192 个采样时刻；另用 report_count 控制调试输出频率。
    uint64_t last_attack = 0;  // 记住上次已报告的起音位置，同一次起音只打印一次。
    pitch_tracking_state_t previous = TRACK_IDLE;  // 这两个变量保存上次打印的跟踪状态和音符编号，供后面比较。
    int previous_midi = -1;  // 用 −1 表示还没有打印过有效音符。
    for (;;)  // 固件持续重复三件事：取命令、读音频、分发新结果。
    {
        command_t command;  // 给本轮从队列取出的命令准备本地存储。
        while (xQueueReceive(commands, &command, 0) == pdTRUE)  // 读下一块音频前，先取完队列中的命令；队列为空就继续采音。
        {
            if (practice_control_command(&control, command.line, emit, NULL))  // 解析命令；返回真表示需要刷新状态，例如切换模式或重新开始练习。
            {
                report_count = 0;  // 重置调试计数和上一次音高记录，并同步当前起音位置。
                previous = TRACK_IDLE;  // 清空供调试输出比较的上一次跟踪状态。
                previous_midi = -1;  // 让下一次识别的有效音符与初始占位值区分开。
                last_attack = control.engine.events.attack_sample;  // 用当前起音位置作为新基准，避免重新打印旧起音。
                publish_view();  // 立即发布命令执行后的界面。
            }
        }
        size_t bytes = 0;  // bytes 接收实际读到的字节数，后续只处理这些有效数据。
        esp_err_t err = i2s_channel_read(rx, rx_words, sizeof rx_words, &bytes, 1000);  //从 I2S 通道读取数据的函数。它接受通道句柄、目标缓冲区、读取大小、已读取字节数的指针和超时时间（毫秒）作为参数，并返回一个错误码
        if (err != ESP_OK || !bytes || bytes % sizeof(rx_words[0]))  // 每行含左右各一个 32 位槽；读取失败、空读或不足整行时进入恢复分支。
        {
            ESP_LOGE("practice", "I2S read failed: %s, bytes=%zu", esp_err_to_name(err), bytes);  // 同时打印驱动错误名和实际字节数，便于排查采样中断。
            practice_engine_reset_audio(&control.engine);  // 清掉旧采样窗口、音高跟踪和起音状态，避免把中断前后的声音拼在一起。
            last_attack = 0;  // 起音检测也已复位，所以同步清掉日志记录的位置。
            if (control.mode == PRACTICE_MODE_LIVE)  // 基本模式需要立即擦掉此前显示的音高。
                publish_view();  // 基本识别模式立即刷新已清空的结果；随后跳过这次读取。
            continue;  // 丢弃这次读取，回到外层循环重新收一块数据。
        }
        for (size_t i = 0; i < bytes / sizeof(rx_words[0]); ++i)  // 按实际行数遍历接收块：每行对应一个采样时刻，[0] 为左槽，[1] 为右槽。
        {
            if (warmup)  // 预热计数仍大于零时跳过当前采样点。
            {
                --warmup;  // 启动时每经过一个采样时刻就减一，约 0.512 秒后开始处理音频。
                continue;  // 本点仅用于预热，继续处理同一接收块的下一行。
            }
            if (!practice_control_listening(&control))  // 基本模式持续监听；跟谱开始后、滑奏尚未结束时才处理对应模式的样本。
                continue;  // 当前模式无需监听时跳过本点，不推进识别窗口。
            bool frame_due = control.engine.filled + 1 == PITCH_FRAME_SIZE;  // 若再加这个点就凑满 1024 点分析窗，本次调用就要做一次音高分析。
            int64_t start = frame_due ? esp_timer_get_time() : 0;  // 只在即将处理完整分析窗时记录开始时间，单位为微秒。
            practice_result_t result;  // 预留跟谱判分结果；只有 event 为真时才读取它。
            bool event;  // event 表示跟谱是否产生一次演奏事件；若有，result 保存对谱结果。
            if (!practice_control_sample(&control, pcm24(rx_words[i][0]) / (float)PCM24_SCALE,  // 左槽的有效 24 位除以 2 的 23 次方，得到约在正负 1 之间的波形幅值。
                                         &event, &result)) //rx_words[i][0] 拿到麦克风的原始数据 → pcm24(...) / PCM24_SCALE 变成一个波形样本 → practice_control_sample(...) 把样本送进当前模式
                continue;  // 尚无新的分析帧时，继续送入下一个样本。
            int64_t compute = esp_timer_get_time() - start;  // 得到这一帧从送入最后一个样本到返回结果的处理时间，单位为微秒。
            if (control.mode != PRACTICE_MODE_SCORE)  // 基本识别和滑奏每出一帧就发布画面；跟谱在下方按演奏事件刷新。
                publish_view();  // 把这一帧的实时音高或滑奏状态送入显示队列。
            if (control.mode == PRACTICE_MODE_DEMO && control.demo.complete)  // 滑奏刚满足完成条件时才输出本轮总成绩。
                practice_control_report_demo(&control, emit, NULL);  // 滑奏刚结束，把本轮的统计结果写到串口。
            if (event)  // 检查本次计算是否真的产生了一次已判定的演奏事件。
            {
                practice_control_report_event(&control, &result, emit, NULL);  // 收到跟谱事件后报告此次对谱结果，再刷新目标音和进度。
                publish_view();  // 将新的乐谱位置、实际音和正确或错误反馈发给屏幕。
            }
            if (control.debug)  // 开启调试时，额外输出起音和音高跟踪细节。
            {
                const tuner_result_t *r = &control.engine.pitch;  // r 指向最近分析帧，既能读原始检测结果也能读稳定结果。
                note_event_detector_t *d = &control.engine.events;  // d 指向跟谱起音检测器，可读取响度峰谷和候选标记。
                int midi = r->pitch.status == PITCH_VALID ? r->note.midi : -1;  // 有效音高取对应的 MIDI 音符编号；无有效音高时用 -1 占位。
                if (control.mode == PRACTICE_MODE_SCORE && d->attack_sample != last_attack)  // 跟谱检测到新的起音位置时，打印响度包络，便于检查重弹判定。
                {
                    printf("DEBUG onset sample=%" PRIu64  // 打印候选起音发生时累计到第几个样本。
                           " rms=%.6f trough=%.6f reference=%.6f pending=%d\n",  // 后续依次打印响度、谷底、谷前参考响度和待确认标志。
                           d->attack_sample, d->rms, d->trough, d->reference, d->attack_pending);  // 依次为起音采样位置、当前响度、谷底响度、谷前参考响度和待确认标记。
                    last_attack = d->attack_sample;  // 保存此次起音位置，下次相同的位置不再重复打印。
                }
                bool live = control.mode != PRACTICE_MODE_SCORE;  // 基本识别与滑奏用同一套快速跟踪参数，跟谱使用另一套。
                if (++report_count >= (live ? 6 : 3) || r->tracking != previous ||  // 基本识别或滑奏每 6 帧、跟谱每 3 帧打印；状态、音符改变或发生事件也立即打印。
                    midi != previous_midi || event)  // 音符编号改变或产生跟谱事件时，不等满固定帧数就打印。
                {
                    char note[8], target[8];  // 为实测音名和谱面目标音名各准备一小段字符空间。
                    practice_note_name(midi, note, sizeof note);  // 把识别出的 MIDI 编号转成可读音名，例如 A4；无效编号显示为两个短横线。
                    const practice_session_t *s = &control.engine.session;  // 从当前跟谱会话读取目标音所在的位置。
                    practice_note_name(control.mode == PRACTICE_MODE_SCORE &&  // 跟谱且仍有待弹音符时取当前位置的目标音，其他情况显示占位符。
                                               s->position < s->score->count  // 先检查谱面下标没有越过最后一个音符。
                                           ? s->score->notes[s->position].midi  // 下标有效时，取该位置的目标 MIDI 编号。
                                           : -1,  // 其他情况下传入 −1，显示为无目标音。
                                       target, sizeof target);  // 将目标音名写入 target，并告诉格式化函数缓冲区大小。
                    printf("DEBUG pitch mode=%s frequency=%.2f note=%s target=%s tracking=%s "  // 同一条日志串起模式、频率、实际音、目标音、跟踪状态以及候选音的确认过程。
                           "candidate=%d "  // 输出当前等待连续多帧确认的候选音编号。
                           "count=%u/%d confidence=%.3f dBFS=%.1f compute_us=%" PRId64 "\n",  // 输出已累计帧数、所需帧数、置信指标、响度和本帧处理耗时。
                           control.mode == PRACTICE_MODE_DEMO ? "demo" : live ? "live" : "practice",  // 按枚举选出串口里显示的模式名称。
                           r->pitch.frequency_hz, note, target, pitch_tracking_name(r->tracking),  // 输出稳定频率、实测音名、目标音名，并把跟踪状态转成文字。
                           r->candidate_midi, r->candidate_frames, live ? PITCH_LIVE_CONFIRM_FRAMES : PITCH_CONFIRM_FRAMES,  // 输出候选音编号、已连续识别的帧数，以及当前模式要求的确认帧数。
                           r->raw.confidence, 20.0f * log10f(fmaxf(r->raw.rms, 1e-12f)), compute);  // 把原始帧 RMS 换算为 dBFS；给对数设下限以避开零，最后输出计算耗时。
                    report_count = 0;  // 打印后重新计帧，并记住这次的跟踪状态和音符，供下一帧比较。
                    previous = r->tracking;  // 用本帧跟踪状态作为下一次输出判断的基准。
                    previous_midi = midi;  // 保存本次音符编号，下次用来发现换音。
                }
            }
        }
    }
}
