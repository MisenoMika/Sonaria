#include "oled_display.h"  // 使用帧缓冲、绘图及 SPI 刷屏接口。
#include <stdbool.h>  // 提供布尔类型和真假值。
#include <stddef.h>  // 引入标准长度类型及空指针常量。
#include <stdint.h>  // 使用位宽确定的整数类型。
#include <string.h>  // 使用 C 字符串和内存块操作。

#include "driver/gpio.h"  // 使用 GPIO 接口控制 OLED 的复位与命令选择引脚。
#include "driver/spi_master.h"  // 使用 SPI 主机驱动向 OLED 发送命令和像素。
#include "esp_attr.h"  // 使用属性宏，将屏幕缓冲放进 DMA 可以访问的内存。
#include "esp_err.h"  // 使用 ESP-IDF 的错误码与驱动返回值检查。
#include "esp_log.h"  // 引入 ESP-IDF 的日志接口。
#include "freertos/FreeRTOS.h"  // 引入 FreeRTOS 的基础类型和节拍参数。
#include "freertos/task.h"  // 创建独立任务或让当前任务延时。

#define OLED_MOSI GPIO_NUM_11  // SPI 数据线，开发板向屏幕发送像素。
#define OLED_SCK GPIO_NUM_12  // SPI 时钟线，给数据位定时。
#define OLED_CS GPIO_NUM_10  // 片选信号，指定本次传输发往 OLED。
#define OLED_DC GPIO_NUM_9  // DC 控制线，区分命令和数据。
#define OLED_RST GPIO_NUM_8  // 硬件复位屏幕的引脚。
#define TRANSFER_BYTES 4096  // 限制每个 SPI 事务最多发送 4096 字节。

static spi_device_handle_t oled;  // 记录已添加到 SPI 总线的 OLED 设备句柄。
// Store RGB565 in wire order (most significant byte first). RGB565 每像素两个字节，高字节在前。
static DMA_ATTR oled_frame_t framebuffer;  // 当前画面放在 DMA 可访问的内存中。
static oled_frame_t previous_frame;  // 保存上一次发出的画面，供差异比较。
static bool previous_valid;  // 上电后还没有上一幅有效画面。

oled_frame_t *oled_frame(void) { return &framebuffer; }  // 返回显示任务当前要绘制的内存画面，绘图函数通过它修改像素。

static void delay_ms(unsigned ms)  // 把毫秒换算成 FreeRTOS 的节拍，让屏幕有时间复位或上电。
{
    vTaskDelay(pdMS_TO_TICKS(ms));  // 阻塞当前任务指定的节拍数。
}

static void write_spi(bool data, const uint8_t *bytes, size_t count)  // 用 DC 引脚区分命令与数据，再通过 SPI 发送指定数量的字节。
{
    ESP_ERROR_CHECK(gpio_set_level(OLED_DC, data));  // DC 低发命令，高发数据。
    spi_transaction_t transaction = {.length = count * 8};  // SPI 事务长度单位为位，所以字节数乘以 8。
    if (count <= sizeof(transaction.tx_data)) {  // 短数据可以直接放进事务结构本身。
        transaction.flags = SPI_TRANS_USE_TXDATA;  // 告诉驱动使用事务内部的短数据数组。
        for (size_t i = 0; i < count; ++i) transaction.tx_data[i] = bytes[i];  // 逐字节填入短数据。
    } else {  // 较长数据直接引用外部缓冲。
        transaction.tx_buffer = bytes;  // 记录这批数据的起始地址。
    }
    ESP_ERROR_CHECK(spi_device_polling_transmit(oled, &transaction));  // 同步传输并检查 SPI 驱动返回值。
}

static void command(uint8_t cmd, const uint8_t *data, size_t count)  // 先送一个命令字；如果命令带参数，再把参数按数据发送。
{
    write_spi(false, &cmd, 1);  // 按命令类型发送一个字节的操作码。
    if (count != 0) write_spi(true, data, count);  // 有参数时改用数据类型继续发送。
}

static void set_window(unsigned first_row, unsigned end_row)  // 在屏幕上选定将要更新的连续行，并发出写显存命令。
{
    const uint8_t columns[] = {0, OLED_WIDTH - 1};  // 列范围取全屏宽。
    const uint8_t rows[] = {first_row, end_row - 1};  // 软件区间末端不含 end_row，屏幕寄存器需要最后一行实际编号。
    command(0x15, columns, sizeof(columns));  // 设置显存的起始列和结束列。
    command(0x75, rows, sizeof(rows));  // 设置要更新的行范围。
    command(0x5C, NULL, 0);  // 切换为写入显示显存，准备接收像素。
}

unsigned oled_present(void)  // 与上次画面逐行比较，只把变化的行送到屏幕，返回实际传输的行数。
{
    unsigned start = 0, first, end, sent = 0;  // 从第零行开始查找变化，并清零本次发送行数。
    const size_t row_bytes = sizeof(framebuffer.pixels[0]);  // 一行的字节数等于屏幕宽度乘以每像素两字节。
    while (oled_next_dirty_rows(&framebuffer, previous_valid ? &previous_frame : NULL,  // 寻找下一段变化行；没有有效上一帧时刷新整屏。
                                start, &first, &end)) {  // first 和 end 接收起始行及不包含的结束行。
        set_window(first, end);  // 在屏幕上选定这段行对应的显存区域。
        const uint8_t *pixels = (const uint8_t *)&framebuffer.pixels[first];  // 取第一行的像素数据地址。
        size_t total = (end-first)*row_bytes;  // 行数乘以每行字节数得到这段像素总长度。
        for (size_t offset = 0; offset < total;) {  // 从段首开始按块传输。
            size_t chunk = total-offset < TRANSFER_BYTES ? total-offset : TRANSFER_BYTES;  // 末块可能不足 4096 字节，只发送剩余长度。
            write_spi(true, pixels+offset, chunk);  // 以数据方式写入这一块像素。
            offset += chunk;  // 指向下一个尚未发送的字节。
        }
        memcpy(previous_frame.pixels[first], pixels, total);  // 将成功发送的行存作下一轮比较基准。
        sent += end-first;  // 累计本次发出的像素行数。
        start = end;  // 从这段末尾继续查找下一段。
    }
    previous_valid = true;  // 现在已经有可用于比较的画面。
    return sent;  // 把实际刷新的行数交给显示耗时日志。
}

void oled_init(void)  // 设置 SPI 和控制引脚，复位 OLED，写入寄存器并清屏点亮。
{
    previous_valid = false;  // 刚启动时先强制全屏刷新。
    gpio_config_t outputs = {  // 准备同时配置 DC 和复位这两根输出线。
        .pin_bit_mask = (1ULL << OLED_DC) | (1ULL << OLED_RST),  // 将 DC 和 RST 加入 GPIO 配置掩码。
        .mode = GPIO_MODE_OUTPUT,  // 两根控制线都由开发板输出。
    };
    ESP_ERROR_CHECK(gpio_config(&outputs));  // 将控制引脚配置应用到硬件。
    ESP_ERROR_CHECK(gpio_set_level(OLED_DC, 0));  // 初始选择发送命令。
    ESP_ERROR_CHECK(gpio_set_level(OLED_RST, 1));  // 释放复位信号。

    spi_bus_config_t bus = {  // 组装 SPI 总线配置。
        .mosi_io_num = OLED_MOSI,  // 指定从开发板到 OLED 的数据引脚。
        .miso_io_num = -1,  // 此屏只写，不配置回读数据线。
        .sclk_io_num = OLED_SCK,  // 指定 SPI 时钟引脚。
        .quadwp_io_num = -1,  // 普通串行发送不使用四线模式的 WP 引脚。
        .quadhd_io_num = -1,  // 不使用四线模式的 HD 引脚。
        .data4_io_num = -1,  // 不使用扩展数据线 4。
        .data5_io_num = -1,  // 不使用扩展数据线 5。
        .data6_io_num = -1,  // 不使用扩展数据线 6。
        .data7_io_num = -1,  // 不使用扩展数据线 7。
        .max_transfer_sz = TRANSFER_BYTES,  // 把单笔事务允许的最大长度设为分块大小。
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));  // 初始化 SPI2 并交给驱动分配 DMA 通道。
    spi_device_interface_config_t device = {  // 准备 OLED 设备专用参数。
        .clock_speed_hz = OLED_CLOCK_HZ,  // 把总线时钟设为 4 MHz。
        .mode = 3, // Matches the Waveshare module example. 选择屏幕采用的 SPI 模式 3。
        .spics_io_num = OLED_CS,  // 由驱动在每次事务中控制片选。
        .queue_size = 1,  // 设备队列一次容纳一个事务。
        .flags = SPI_DEVICE_HALFDUPLEX,  // 总线以半双工方式工作。
        .cs_ena_pretrans = 1,  // 在送出数据前留出片选建立时间。
        .cs_ena_posttrans = 1,  // 传输结束后保持片选一个时钟周期。
    };
    ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &device, &oled));  // 把 OLED 注册成 SPI2 上的设备并取得句柄。

    delay_ms(100);  // 上电后先等电平稳定。
    ESP_ERROR_CHECK(gpio_set_level(OLED_RST, 0));  // 把复位脚拉低，触发硬件复位。
    delay_ms(100);  // 维持复位脉冲。
    ESP_ERROR_CHECK(gpio_set_level(OLED_RST, 1));  // 再拉高让屏幕退出复位。
    delay_ms(100);  // 等待控制器恢复，可接收初始化命令。

    // Panel-specific register values from docs/oled Waveshare 1.5 RGB example. 这组寄存器值来自本项目屏幕模块的示例。
    static const struct { uint8_t cmd, count, data[3]; } init[] = {  // 每项包含一个命令、参数字节数和最多三个参数。
        {0xFD, 1, {0x12}}, {0xFD, 1, {0xB1}},  // 先解锁后续要访问的屏幕配置寄存器。
        {0xAE, 0, {0}}, {0xA4, 0, {0}},  // 先关闭面板显示，再设置显示模式；初始化完成后才点亮。
        {0x15, 2, {0, 127}}, {0x75, 2, {0, 127}},  // 把列、行的显存范围都设为 0 到 127。
        {0xB3, 1, {0xF1}}, {0xCA, 1, {0x7F}},  // 设置面板时钟参数和 128 行扫描所需的复用比。
        {0xA0, 1, {0x74}}, // 65K colors, horizontal addressing. 选择 RGB565 像素格式和横向递增的写入方式。
        {0xA1, 1, {0}}, {0xA2, 1, {0}}, {0xAB, 1, {1}},  // 设置起始行、显示偏移和面板供电配置。
        {0xB4, 3, {0xA0, 0xB5, 0x55}},  // 按模块示例写入三字节驱动参数。
        {0xC1, 3, {0xC8, 0x80, 0xC0}}, {0xC7, 1, {0x0F}},  // 配置三个颜色通道的对比度和总体亮度系数。
        {0xB1, 1, {0x32}}, {0xB2, 3, {0xA4, 0, 0}},  // 写入模块的显示驱动时序参数。
        {0xBB, 1, {0x17}}, {0xB6, 1, {1}}, {0xBE, 1, {5}},  // 写入预充电和面板电压相关参数。
        {0xA6, 0, {0}},  // 回到正常显示模式。
    };
    for (size_t i = 0; i < sizeof(init) / sizeof(init[0]); ++i) {  // 按表中顺序配置屏幕。
        command(init[i].cmd, init[i].data, init[i].count);  // 依次发送命令和对应参数。
    }
    oled_clear(&framebuffer, BLACK);  // 将内存画面填黑。
    oled_present();  // 把黑画面送入显存，避免上电残影。
    delay_ms(200);  // 等待面板稳定后再打开显示。
    command(0xAF, NULL, 0);  // 发送显示开启指令。
}

