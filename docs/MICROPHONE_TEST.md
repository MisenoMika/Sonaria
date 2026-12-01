# INMP441 独立测试

第一阶段只验证麦克风采集，不运行 YIN，不接入 SSD1351 OLED。

## 接线

断开 USB 电源后连接，按开发板丝印的 GPIO 编号接线，不是排针序号。

| INMP441 | ESP32-S3-DevKitC-1 |
| --- | --- |
| VDD | 3V3 |
| GND | GND |
| SCK (BCLK) | GPIO4 |
| WS (LRCLK) | GPIO5 |
| SD (DOUT) | GPIO6 |
| L/R | GND（左声道） |

使用短杜邦线。若模块没有 SD 下拉电阻，按 INMP441 数据手册在 SD 与 GND 之间增加 100 kΩ 电阻；裸芯片还需要电源去耦和 CHIPEN 拉高。不要连接 5V 电源。

## 编译与烧录

当前工程使用 ESP-IDF，目标为 esp32s3。Linux 下激活已安装的 SDK（本机使用 master）：

```bash
source ~/.espressif/tools/activate_idf_master.sh
idf.py -DSONARIA_TEST=mic reconfigure build
idf.py -p /dev/ttyUSB0 flash monitor
```

实际串口可能不同，使用 `ls /dev/ttyUSB* /dev/ttyACM*` 确认。建议使用板上的 USB-to-UART 接口，监视器波特率为 115200（当前 sdkconfig）。退出监视器按 Ctrl+]。

## 采集配置

- ESP32 为 I2S 主机，INMP441 为从机；Philips I2S，采样率 16 kHz。
- 左右各 32 位时隙，BCLK = 1.024 MHz，WS = 16 kHz。
- 只取左声道，右移 8 位得到有符号 24 位 PCM。
- 丢弃启动后的 8192 帧（512 ms），每 4096 帧（256 ms）连续输出一次统计。

串口字段：`samples` 为样本数，`min/max` 为 PCM 极值，`dc` 为均值，`rms` 为去直流后的均方根，`dBFS` 为相对于数字满量程的 RMS 分贝，`zeros/clips` 为零值和满量程样本数。dBFS 不是声压级 dB SPL。

## 实物验收

1. 安静环境观察约 5 秒：数据持续更新，每条 samples=4096，没有持续 I2S 报错；不应长期全零或固定值。
2. 距麦克风约 10～30 cm 哼唱或说话：RMS 明显增加，dBFS 变得不那么负，min/max 出现随声音变化的幅度。
3. 停止发声：RMS 回落到环境底噪附近。
4. 如果持续全零，检查 3V3、共地、L/R 是否接 GND、SCK/WS/SD 是否接反；持续出现满量程值或异常偏移时检查数据线和供电。
5. 可选：有示波器或逻辑分析仪时核对 BCLK 约 1.024 MHz、WS 约 16 kHz。

完成本阶段后再进行 SSD1351 独立测试以及基频算法开发。实际声音统计值取决于环境、距离及模块，不设固定的绝对音量通过阈值。
