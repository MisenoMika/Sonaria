# Sonaria 实时调音器（SSD1351 + INMP441）

两个外设已独立实物验证，第二次标准音频复测通过基础基频识别验收（见 PITCH_TEST_RESULT.md）。本阶段整合显示，保留串口及已验证的算法参数。

## 硬件

接线不变：INMP441 3V3、GND、GPIO4 SCK、GPIO5 WS、GPIO6 SD、L/R 接 GND；已验证的 SSD1351 模块 5V、GND、GPIO11 DIN、GPIO12 CLK、GPIO10 CS、GPIO9 DC、GPIO8 RST。所有外设共地。

## 构建

在项目根目录：

```sh
idf.py -DSONARIA_TEST=tuner reconfigure build
idf.py -p /dev/ttyUSB0 flash monitor
```

主旋律模式可加 `-DSONARIA_PITCH_MODE=melody`，原单音调音使用 `-DSONARIA_PITCH_MODE=mono`。乐谱仿真见 [MELODY_SIMULATION.md](MELODY_SIMULATION.md)。

tuner（完整系统）为新配置默认模式；缓存可能仍是 pitch，故显式指定。其他 `SONARIA_TEST` 模式：`pitch` 串口识别、`oled` 独立屏幕测试、`mic` 独立麦克风测试。

## 显示与任务

- 屏幕 128×128 RGB565，显示音名/八度、测得频率（Hz）、音分（CT）、-50～+50 音分偏差标尺。
- 标尺向左偏低（FLAT），向右偏高（SHARP），±5 cent 绿字（IN TUNE），其他有效音符黄字。初次候选显示 LISTENING，连续 4 帧确认后才显示音名；短暂失稳显示 HOLD，最多 128 ms 后清除旧音名。持续静音显示 NO SIGNAL，低可信信号显示 UNSTABLE。详见 [PITCH_STABILITY.md](PITCH_STABILITY.md)。
- 保留 SPI Mode 3 初始化，将 SPI 提升至 4 MHz；32 KiB DMA 帧缓冲及 32 KiB 上次发送画面缓存，仅发送变化行。4 MHz 仍需实物确认。
- 音频任务每 32 ms 处理一帧，串口约 10 Hz；长度 1 的 FreeRTOS 队列始终保留最新识别结果，OLED 独立任务在 CPU1 等待新结果并立即更新变化行，无固定 200 ms 等待。音频任务不等待 OLED；4 MHz 全屏传输理论约 65.5 ms，实际端到端延迟需实测。详见 [LATENCY_ANALYSIS.md](LATENCY_ANALYSIS.md)。

## 联合验收

1. 上电观察 SONARIA 标题和 NO SIGNAL；确认无重启、花屏。
2. 播放 `tests/generate_tones.py` 生成的标准测试 WAV。确认 A2、A3、C4、A4、C5、A5、A6 正确显示。
3. 435 Hz 显示 A4、约 -19.8 CT、左侧黄标；440 Hz 为 A4、近 0 CT、中央绿标；445 Hz 为 A4、约 +19.6 CT、右侧黄标。
4. 停止发声后允许短暂 HOLD（首个失稳帧后最多 128 ms），随后回到 NO SIGNAL 或 UNSTABLE，旧音名和指针消失。
5. 比较串口 `compute_us` 与上一测试最大约 14.5 ms，确认低于 32 ms，并观察是否有 I2S、SPI 错误或失去响应。另测哨音、哼唱、乐器。

PC 测试：`cmake -S tests -B /tmp/sonaria-host-tests`、`cmake --build /tmp/sonaria-host-tests`、`ctest --test-dir /tmp/sonaria-host-tests --output-on-failure`。screen_tests 检查指针左右、绿/黄状态、静音清除及边界裁剪。实际屏幕显示及联合实时性尚待上板确认。

## 组件目录

| 组件 | 职责 |
| --- | --- |
| `components/audio_input/` | I2S 驱动和 PCM 数据格式 |
| `components/pitch_analysis/` | 纯 C 基频检测、音符换算、连续帧跟踪 |
| `components/oled_display/` | SSD1351 驱动和与硬件无关的画布绘图 |
| `components/tuner_display/` | 调音器界面和 FreeRTOS 显示任务；依赖 pitch_analysis、oled_display |
| `main/` | 固件入口、外设独立测试入口、构建模式选择 |

各组件有自己的 `CMakeLists.txt` 和 `include/` 公共头文件目录。PC 测试直接编译对应组件的纯 C 源码，无需 ESP-IDF。
