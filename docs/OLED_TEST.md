# SSD1351 OLED 独立测试

针对 `docs/oled` 中 Waveshare 1.5inch RGB OLED 模块（128×128），使用 ESP-IDF SPI 主机驱动。此次只测屏幕，不启动麦克风或 YIN。

## 接线

断开 USB 供电，按模块丝印接线，不按连接器物理序号。模块背面的接口选择应为 4-wire SPI（BS0=0）；如已为默认 4-wire SPI，不需要改焊。

| OLED 模块 | ESP32-S3-DevKitC-1 | 用途 |
| --- | --- | --- |
| VCC | 5V | 对照所附 Waveshare 模块原理图：板载 RT9193-33 降压稳压至 3.3V，并有屏幕升压电路 |
| GND | GND | 公共地 |
| SDA / DIN | GPIO11 | SPI MOSI（不是 I2C SDA） |
| SCK / CLK | GPIO12 | SPI 时钟 |
| CS | GPIO10 | 低有效片选 |
| DC | GPIO9 | 命令/数据选择 |
| RES / RST | GPIO8 | 低有效复位 |

上述供电针对所附带稳压/升压电路的模块，不适用于裸 SSD1351 面板或其他未确认供电规格的模块。ESP32 信号线均为 3.3V。麦克风原 GPIO4/5/6 连接可以保留，测试固件不会初始化它。不要将麦克风 VDD 接到 5V。

## 编译与烧录

```bash
source ~/.espressif/tools/activate_idf_master.sh
idf.py -DSONARIA_TEST=oled reconfigure build
idf.py -p /dev/ttyUSB0 flash monitor
```

`SONARIA_TEST` 是 CMake 缓存变量，新配置默认 tuner（完整调音器）。使用 `idf.py -DSONARIA_TEST=mic reconfigure build` 可恢复原麦克风测试，再烧录。各固件模式独立编译；`idf.py -DSONARIA_TEST=tuner reconfigure build` 为完整调音器，`idf.py -DSONARIA_TEST=pitch reconfigure build` 为基频识别。串口 115200，退出监视器 Ctrl+]。

## 测试序列

初始化参考 `OLED_Module_Code/RaspberryPi/c/lib/OLED/OLED_1in5_rgb.c` 和 SSD1351 数据手册。SPI2，4-wire，模式 3，当前 4 MHz（原实物测试为 2 MHz），RGB565，高字节先发。程序反复显示：

1. 红、绿、蓝、白、黑全屏，各约 1 秒。
2. 几何图案约 4 秒：完整白色 1 像素边框、四角彩色方块（RAM 坐标左上红、右上绿、左下蓝、右下黄）、横向彩条（红绿蓝青品红黄白黑）及从黑至白的灰阶。

串口提示当前画面。由于 SPI 仅写入，日志显示命令发送成功不代表屏幕已正常显示，必须实物确认。几何方向取决于面板安装和映射配置；请记录实际方向与颜色，必要时调整 A0 映射寄存器。

## 验收

- 五种全屏依次出现，颜色正确、无花屏或明显缺行。
- 边框完整，四角方块及色条/灰阶清晰，确认横纵方向。
- 连续运行至少三轮，无重启或 SPI 错误。
- 如屏幕全黑，检查 VCC、GND、BS0、RES、CS、DC、SDA/SCK；红蓝互换记录现象，不改接线；如有花屏先缩短连接线。
