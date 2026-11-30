#include "practice_display.h"  // 使用跟谱、基本识别与滑奏的显示接口。
#include "esp_err.h"  // 使用 ESP-IDF 的错误码与驱动返回值检查。
#include "esp_timer.h"  // 读取微秒时间戳，用于区分处理和传输耗时。
#include "freertos/FreeRTOS.h"  // 引入 FreeRTOS 的基础类型和节拍参数。
#include "freertos/queue.h"  // 使用队列在任务之间传递完整消息。
#include "freertos/task.h"  // 创建独立任务或让当前任务延时。
#include <stdio.h>  // 使用标准文本输出或格式化函数。
#include <inttypes.h>  // 为串口打印提供与整数位宽匹配的格式宏。
#include <stdatomic.h>  // 使用原子读写在任务间同步调试开关。
typedef struct  // 定义任务之间传递的一份画面快照。
{
    union  // 三种模式共用这块存储，每条消息只装其中一种数据。
    {
        practice_session_t session;  // 跟谱时存放会话状态。
        tuner_result_t pitch;  // 基本模式存放当前音高结果。
        sweep_demo_t demo;  // 滑奏时存放已记录音序及统计。
    } view;  // view 在同一块内存里保存当前模式需要的那种结果。
    bool live;  // 置位时选择实时音高页面。
    bool demo;  // 置位时选择滑奏页面。
    bool debug;  // 记录发布快照时是否开启调试。
    int64_t published;  // 微秒时间戳，用来算消息等了多久。
} packet_t;  // 用 packet_t 一次复制画面数据、模式标记与计时信息。
static QueueHandle_t queue;  // 音频任务写入快照，显示任务取出快照。
static atomic_bool debug_enabled;  // 两个任务间用原子标志同步调试开关。
static void display_task(void *arg)  // 单独运行的刷屏任务：等最新结果到达，画入帧缓冲，再通过 SPI 发给 OLED。
{
    (void)arg;  // 任务入口遵循 FreeRTOS 的签名，这里不使用传入参数。
    oled_init();  // 准备 OLED 引脚、SPI 总线和屏幕寄存器。
    packet_t packet;  // 在本地保存从队列取出的快照。
    int64_t last_live_log = 0;  // 记录快速模式上次打印显示耗时的时刻。
    for (;;)  // 显示任务持续工作，每轮处理一条结果。
    {
        if (xQueueReceive(queue, &packet, portMAX_DELAY) != pdTRUE)  // 阻塞等待有结果可画，避免空转。
            continue;  // 未收到有效快照就重新等待。
        int64_t start = esp_timer_get_time();  // 记录开始绘图的时刻。
        if (packet.demo)  // 优先看这条消息是否标记为滑奏。
            practice_demo_screen_render(oled_frame(), &packet.view.demo);  // 在内存画面中绘制滑奏进度或成绩。
        else if (packet.live)  // 否则检查是否为基本识别。
            practice_live_screen_render(oled_frame(), &packet.view.pitch);  // 绘制稳定音名、频率和音分。
        else  // 剩下的情况属于跟谱，按会话绘制。
            practice_screen_render(oled_frame(), &packet.view.session);  // 其余快照按跟谱会话绘制。
        int64_t rendered = esp_timer_get_time();  // 记录内存画面绘制完成的时刻。
        unsigned rows = oled_present();  // 向屏幕发送发生变化的行并返回行数。
        int64_t done = esp_timer_get_time();  // 记录 SPI 传输结束时刻。
        if (packet.debug && atomic_load(&debug_enabled) &&  // 消息产生时和当前都开启调试，才允许输出。
            (!(packet.live || packet.demo) || done - last_live_log >= 500000))  // 快速模式至少间隔半秒打印一次显示耗时。
        {
            if (packet.live || packet.demo)  // 若是两个快速模式之一，记下本次打印时间。
                last_live_log = done;  // 更新下一次限频所用的基准。
            printf("DEBUG display queue_us=%" PRId64 " render_us=%" PRId64 " spi_us=%" PRId64  // 依次打印排队、绘图、SPI 传输三个阶段的耗时。
                   " rows=%u\n",  // 最后还输出实际发送的像素行数。
                   start - packet.published, rendered - start, done - rendered, rows);  // 用相邻阶段时间戳相减得到各段耗时。
        }
        vTaskDelay(1);  // 让出一个系统节拍，给其他任务运行机会。
    }
}
void practice_display_start(void)  // 创建只保留一条最新画面的队列，并启动显示任务。
{
    queue = xQueueCreate(1, sizeof(packet_t));  // 容量为一，允许发布者覆盖尚未显示的旧快照。
    ESP_ERROR_CHECK(queue ? ESP_OK : ESP_ERR_NO_MEM);  // 确认队列成功创建。
#if CONFIG_FREERTOS_UNICORE  // 编译时根据硬件单核或双核选择任务运行位置。
    int core = 0;  // 单核构建把任务放在核 0。
#else  // 双核构建走下面的分支。
    int core = 1;  // 双核构建把显示任务放在核 1。
#endif
    ESP_ERROR_CHECK(  // 检查显示任务是否成功创建。
        xTaskCreatePinnedToCore(display_task, "practice_oled", 4096, NULL, 1, NULL, core) == pdPASS  // 将刷屏函数作为任务入口，设置 4096 字节栈并绑定所选核心。
            ? ESP_OK  // 创建成功映射为 ESP_OK。
            : ESP_ERR_NO_MEM);  // 失败按内存不足处理。
}
void practice_display_publish(const practice_session_t *session, bool debug)  // 复制跟谱会话快照，让显示任务读取当前目标、进度和对错。
{
    atomic_store(&debug_enabled, debug);  // 同步显示端的调试开关。
    packet_t packet = {.view.session = *session, .debug = debug, .published = esp_timer_get_time()};  // 保存当前会话和发布时间。
    xQueueOverwrite(queue, &packet);  // 用最新跟谱进度覆盖旧消息。
}

void practice_display_publish_live(const tuner_result_t *result, bool debug)  // 复制当前音高跟踪结果，并标记为基本识别界面。
{
    atomic_store(&debug_enabled, debug);  // 同步实时音高页面的调试开关。
    packet_t packet = {  // 组装实时音高快照。
        .view.pitch = *result, .live = true, .debug = debug, .published = esp_timer_get_time()};  // 复制音高结果，置 live 标记并记下发布时间。
    xQueueOverwrite(queue, &packet);  // 把最新音高快照交给显示任务。
}

void practice_display_publish_demo(const sweep_demo_t *demo, bool debug)  // 复制滑奏音序及评分状态，并标记为滑奏界面。
{
    atomic_store(&debug_enabled, debug);  // 同步滑奏页面的调试开关。
    packet_t packet = {  // 组装滑奏快照。
        .view.demo = *demo, .demo = true, .debug = debug, .published = esp_timer_get_time()};  // 复制本轮滑奏数据，置 demo 标记并记下发布时间。
    xQueueOverwrite(queue, &packet);  // 让显示端下一次拿到最新的滑奏进度。
}
