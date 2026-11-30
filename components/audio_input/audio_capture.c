#include "audio_capture.h"  // 使用 I2S 采集参数、通道初始化与样本解包函数。
#include "esp_err.h"  // 使用 ESP-IDF 的错误码与驱动返回值检查。

i2s_chan_handle_t init_microphone(void)  // 把 ESP32-S3 配成 I2S 主机，只申请接收通道，最后把句柄交给主循环。
{
    i2s_chan_handle_t rx = NULL;  // 先留一个空句柄；通道申请成功后，驱动会把实际句柄写到这里。
    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);  // 自动选可用 I2S 控制器；主机负责向麦克风提供位时钟和左右时隙时钟。
    ESP_ERROR_CHECK(i2s_new_channel(&channel, NULL, &rx));  // 第二个参数传空，表示不申请发送通道；第三个参数接收新建的 RX 句柄。

    // 即使只有一个麦克风，每个左右时隙组合仍需要 64 个位时钟。
    i2s_std_config_t config = {  // 将标准模式的时钟、数据时隙和 GPIO 组合到一份配置里。
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(SAMPLE_RATE_HZ),  // 用 16 kHz 设置采样节奏，每秒有 16000 轮左右时隙。
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,  // Philips I2S 在 WS 切换后延迟一个位时钟送最高位；本项目每个时隙占 32 位。
                                                       I2S_SLOT_MODE_STEREO),    //32位接收+左右两个时隙（时隙 = 数据线上"轮流分配给左耳/右耳的时间段"）
        .gpio_cfg = {  // 以下字段逐个指定 I2S 信号接到开发板的哪个引脚。
            .mclk = I2S_GPIO_UNUSED,  // 麦克风无需开发板额外输出 MCLK。
            .bclk = MIC_BCLK,  // GPIO4 输出位时钟 SCK，给串行数据的每一位定时。
            .ws = MIC_WS,  // GPIO5 输出 WS，区分当前传输左时隙还是右时隙。
            .dout = I2S_GPIO_UNUSED,  // 这里只有麦克风输入，开发板的数据输出引脚闲置。
            .din = MIC_SD,  // GPIO6 接麦克风的 SD，声音的数字样本从这根线进入开发板。
        },
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(rx, &config));  // 把时钟、时隙和 GPIO 配置应用到接收通道；ESP_ERROR_CHECK 检查驱动返回值。
    ESP_ERROR_CHECK(i2s_channel_enable(rx));  // 启动已经配置好的通道，随后主循环即可调用 i2s_channel_read 读取数据。
    return rx;  // 主循环用返回的句柄指定从哪个通道读取。
}

int32_t pcm24(int32_t word)  // 把一个 32 位接收槽拆成单个有正负号的 24 位 PCM 样本。
{
    // 24 个有效位位于槽字的高位，低 8 位不属于这个样本。
    return word >> 8;  // 算术右移 8 位：例如 0x40000000 变为 4194304；负样本仍保留负号。
}

