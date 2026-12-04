# Sonaria

Sonaria 是基于 ESP32-S3 的单音调音与跟谱练习系统。INMP441 麦克风以 16 kHz 采样，开发板用 YIN 算法估计基频，跨帧确认音高后，在 OLED 上显示音名、八度和音分偏差。跟谱时可以按自己的速度弹奏，弹对后曲谱前进一音，弹错时屏幕保留当前目标，串口报告错音所在的小节和拍位。

[开发板接线](#硬件接线) · [网页控制台](#网页控制台) · [电脑回放与测试](#电脑回放与测试) · [实验报告（PDF）](docs/report/report.pdf)

## 硬件接线

断开 USB 供电，按模块丝印和 ESP32-S3-DevKitC-1 的 GPIO 编号接线。两个模块与开发板共地。

| 模块 | 电源与接口选择 | 信号线（模块引脚 → ESP32-S3） |
| --- | --- | --- |
| INMP441 麦克风 | VDD → 3V3，GND → GND，L/R → GND 选择左声道 | SCK → GPIO4，WS → GPIO5，SD → GPIO6 |
| Waveshare 1.5 英寸 RGB OLED（SSD1351，128×128） | VCC → 5V，GND → GND，选择四线 SPI | DIN → GPIO11，CLK → GPIO12，CS → GPIO10，DC → GPIO9，RST → GPIO8 |

表中的 5V 供电适用于本项目使用的带稳压电路的 Waveshare 模块。单独检查外设时，麦克风测试会输出音量统计，屏幕测试会循环显示纯色和彩条。[麦克风接线与测试](docs/MICROPHONE_TEST.md) · [OLED 接线与测试](docs/OLED_TEST.md)

## 烧录并开始第一次练习

以下构建步骤已用 ESP-IDF 6.3.0 验证。安装 ESP-IDF 和 ESP32-S3 工具链后，打开已激活环境的终端，通过开发板的 USB-to-UART 接口连接电脑。在仓库根目录运行以下命令。首次配置工程时执行 `set-target`，将示例串口 `/dev/ttyUSB0` 换成实际端口。

```sh
idf.py set-target esp32s3
idf.py -DSONARIA_TEST=practice -DSONARIA_PITCH_MODE=mono reconfigure build
idf.py -p /dev/ttyUSB0 flash monitor
```

开机后，OLED 显示默认曲目 Mary 和 `READY`。在串口终端（115200 波特）逐行输入以下命令，选择《小星星》并开始练习。

```text
list
select twinkle
start
```

用扬声器向麦克风播放[《小星星》单音 WAV](assets/twinkle_twinkle_monophonic.wav)。观察 OLED 的 `TARGET` 随正确音符推进，识别完 42 个音后显示 `COMPLETE`。输入 `restart`，再播放[含一个错音的版本](assets/twinkle_twinkle_wrong1.wav)。第 3 音应为 G4，录音先弹 F4 再纠正，预期串口输出如下。

```text
ERROR song=twinkle note=3/42 bar=1 beat=3 expected=G4 actual=F4
```

练习中换曲先输入 `stop`，再输入 `select mary` 或 `select twinkle`。输入 `help` 查看全部命令，按 `Ctrl+]` 退出 ESP-IDF 串口监视器。

## 网页控制台

烧录本仓库的 `practice` 固件，将 ESP32-S3 的 USB-to-UART 接口接到电脑，退出占用该串口的 `idf.py monitor`。可用桌面 Chrome 或 Edge 直接打开 [console/dist/index.html](console/dist/index.html)。点击「连接设备」，在浏览器弹窗中选择开发板的串口，如 `CP2102N USB to UART Bridge Controller (ttyUSB0)`。请将网页与同目录的 JS、CSS 文件放在一起。

站点所有者也可打开[已部署的控制台](https://sonaria-device-console.cleanonyx5.chatgpt.site)。如需通过 localhost 访问，在仓库根目录启动静态网页服务：

```sh
python3 -m http.server 8000 --bind 127.0.0.1 --directory console/dist
```

用桌面 Chrome 或 Edge 打开 [本机控制台](http://localhost:8000)，点击「连接设备」并选择串口。网页按 115200 波特连接，读取板上曲目与状态。选择「跟谱练习」、曲目和「开始」即可观察逐音判定。也可以切换到实时音高或扫音演示，或在终端直接输入固件指令。

在 Linux 上，如果选中设备后立即提示 `The device has been lost`，且系统仍能看到串口，退出串口监视器后运行 `stty -F /dev/ttyUSB0 -a`。若看到 `min = 0; time = 0`，执行 `stty -F /dev/ttyUSB0 min 1 time 0` 后重新连接（按实际端口替换）。部分 Chromium 版本会把这种配置下的空读当作设备断开。[Chromium 串口读取实现](https://chromium.googlesource.com/chromium/src/+/main/services/device/serial/serial_io_handler_posix.cc)

| 控制台指标 | 计算口径 |
| --- | --- |
| 跟谱准确率 | 本轮板上累计正确判定数 ÷（正确数 + 错误数）。尚无判定时显示空值。 |
| 扫音准确率 | 固件将实测序列与 22 键参考序列对齐，按插入、删除和替换计错，在扫音结束时给出结果。 |
| 平均判定延迟 | 按设备采样时钟，计算包络检测到起音与跟谱判定之间的时间差，对本次连接中本轮有有效起音的事件取平均。无起音参照的事件只计入准确率。 |
| 单帧计算耗时 | 板上计时器测得的最近一次上报帧的分析时间，单位 ms。 |

网页连接时发送 `telemetry on` 和 `list`。`status` 查询模式、运行编号、状态、采样率和计数；`EVENT` 包含逐音判定及采样位置，`FRAME` 以约 10 Hz 回传电平、音高和计算耗时，判定发生时也上报。可用 `telemetry off` 关闭回传。详细诊断仍用 `debug on/off` 单独控制。

「采集记录」按串口连接保存在当前浏览器中，可导出 CSV，逐行查看收发时间、运行编号、原始报文和测量值。时间戳使用电脑时钟，判定延迟使用设备采样时钟。浏览器刷新后可在同一地址打开历史记录。

### 在板上切换模式

以下命令均在已烧录的 `practice` 固件中生效。切到实时识别或扫音演示会停止当前跟谱练习。

| 串口命令 | 用法 |
| --- | --- |
| `mode practice` | 返回跟谱页面，用 `start` 从曲首开始。按音名和八度判定，重复音需要再次起音。 |
| `mode live` | 持续识别当前单音。播放 440 Hz 标准音时，OLED 应显示 A4，音分偏差接近 0。 |
| `mode demo up` / `mode demo down` | 按顺序弹奏 C3 至 C6 的 22 个白键（上行或下行），结束后查看序列准确率和识别速率。 |

## 固件构建选项

`SONARIA_TEST` 是 CMake 缓存变量。新构建默认选择 `tuner`。要切换固件，在构建命令里显式指定下表的值，重新构建并烧录。

| `SONARIA_TEST` | 用途 |
| --- | --- |
| `tuner` | 独立调音器，在 OLED 上查看音名、频率和音准标尺 |
| `practice` | 通过串口切换跟谱、实时音高和扫音演示 |
| `pitch` | 通过串口查看音高识别结果 |
| `mic` | 检查 I²S 采样、电平和削波计数 |
| `oled` | 检查屏幕颜色、方向和边框 |
| `capture` | 串口收到 `c` 后采集 3 秒音频，以 460800 波特导出实验数据 |

例如，下面的命令构建独立单音调音器。`tuner` 和 `pitch` 也可设为 `-DSONARIA_PITCH_MODE=melody` 试验带伴奏音频的主旋律识别。`practice` 和 `capture` 使用 `mono`。

```sh
idf.py -DSONARIA_TEST=tuner -DSONARIA_PITCH_MODE=mono reconfigure build
idf.py -p /dev/ttyUSB0 flash monitor
```

## 电脑回放与测试

主机测试直接编译固件使用的 C 代码，无需开发板或 ESP-IDF。在装有 C 编译器（`cc`）、CMake、Python 3 和 FFmpeg 的电脑上，从仓库根目录执行以下命令。

```sh
cmake -S tests -B build/host
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

要查看一次完整练习的逐音判定，可把同一份《小星星》WAV 送入练习引擎。正常完成时，输出包含 `SUMMARY 42/42 errors=0 complete=1`。

```sh
python3 tests/simulate_practice.py build/host/simulate_practice twinkle \
  assets/twinkle_twinkle_monophonic.wav --check
```

## 工程与文档

| 位置 | 内容 |
| --- | --- |
| [main/](main/) | 各固件的入口与构建选项 |
| [components/](components/) | I²S 采集、音高检测与跟踪、练习判定、OLED 驱动与界面 |
| [scores/](scores/) | 构建时将 JSON 乐谱编译为 C 常量。[添加曲目](docs/PRACTICE_TEST.md#录入乐谱) |
| [assets/](assets/README.md) · [tests/](tests/) | 配套乐谱、正确与错音样本、主机回放程序和回归测试 |
| [experiments/](experiments/README.md) · [实验报告](docs/report/README.md) | 实验脚本、主机与实机复现步骤、测量记录和图表来源 |

[独立调音器](docs/TUNER_TEST.md) · [跟谱与串口控制](docs/PRACTICE_TEST.md) · [实时单音识别速度](docs/LIVE_SPEED.md) · [滑奏演示与评分](docs/SWEEP_DEMO.md)
