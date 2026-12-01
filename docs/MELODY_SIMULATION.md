# 乐谱驱动的音符识别仿真与主旋律模式

## 现象与输入

`assets/twinkle-twinkle-little-star.png` 是 4/4、双声部钢琴谱；右手主旋律是 C4～A4，左手同时奏出伴奏。`assets/twinkle_twinkle.mp3` 为 44.1 kHz 双声道、33.785 s，频谱中可观察到例如 C3/C4、E3/G4 同时存在。YIN 寻找单一周期，混合声部不能保证满足这一前提；仅放宽置信度或减少确认帧数无法解决声部选择。

按右手谱面独立转录 42 个音符事件（包括重复四分音符和二拍长音），总计 48 拍；从音频谱通量核对拍点约为 100 BPM，第一拍约 0 s，谱面结束 28.8 s，其后为衰减/静音。此参考仅用于评估，不传入识别器，不用于推动音名或预测下一音。

## 仿真平台

依赖本机 `cc`、Python 3、FFmpeg，不依赖开发板或第三方 Python 包。对输入音频解码为 16 kHz、单声道浮点 PCM，按照固件相同的 1024 点帧 / 512 点帧移处理。C 执行器直接编译生产版 `pitch_analysis` 源码及跟踪器，逐帧返回原始音名、确认/保持后音名、置信度、频率和主机计算用时；Python 仅对比参考及输出结果。

```sh
python tests/simulate_score.py --mode mono
python tests/simulate_score.py --mode melody --check --csv /tmp/twinkle-simulation.csv
```

默认输入为 Twinkle 测试 MP3。任意音频可以作为第一个位置参数；其他乐曲需提供独立参考 CSV（`onset_s,duration_s,midi`，绝对音频时间），使用 `--reference path.csv`。默认 Twinkle 参考支持 `--bpm`、`--offset` 调整演奏速度与起点。`--csv` 导出带原始音名、显示音名、期望音名、帧时间的完整轨迹；默认 `--mode melody`。`--score mary` 可选择 Mary 谱面，`--synthesize` 生成无伴奏的单音测试输入，`--transpose` 可显式指定录音的半音移调。`--check` 对基准音频要求全部参考事件出现、稳定窗口 100% 音名一致、实际换音 P95 延迟不超过 160 ms，否则退出非零。

定义：事件成功是该音符持续段内至少有一次正确 CONFIRMED；同音符重复不要求屏幕先清除再恢复。稳定准确率在每个参考音起点后 160 ms 到终点前一帧间隔（32 ms）计算，包含保持与无音符状态；全时段准确率包含换音过渡。延迟从参考起点到首个正确 CONFIRMED 帧末计算，另单独统计实际音名变化以排除重复音符的零等待。未计入开发板计算、I2S 缓冲、SPI、面板扫描或声学传输。

## 新模式

保留原 `mono`（80～2000 Hz YIN、4 帧确认），新增 `melody`（可配置音域 C4～C6 的高声部优先）：

1. 1024 点 Hann 窗、2048 点零填充 FFT，提取亚频点插值峰；零填充不增加真实频率分辨率。
2. MIDI 网格收集谱峰，按基频和高次谐波支持打分，同时扣除低音谐波证据；音域下方低音的二次谐波允许与高声部八度重合。
3. 利用谱峰增长判断新音的起音，并在旧音仍有频谱证据时增加连续性权重，缓解乐音衰减期间伴奏占优；宽带噪声及静音拒绝。
4. 复用确认/保持状态机，主旋律模式改为连续 2 帧（32 ms 首末间隔）确认。实际频率由谱峰或其谐波反推，绝不从目标乐谱赋值。
5. 主旋律 confidence 是频谱证据评分，不等同于 YIN 周期性或统计概率。FFT 表在打开 I2S 之前初始化，临时频谱存储由静态检测器持有，FFT 源文件启用 `-O2`；板端仍需验证每帧时间 <32 ms。

模式针对当前音域内的突出高声部，音域在 `melody_detector.h` 定义，不包含曲谱、时间轴或目标音符序列。参数使用本测试曲调试，另外使用独立合成音、不同音名/八度、低音伴奏及白噪声检验，不代表普遍多声部音乐的可靠分离。尤其多重八度重合、伴奏在同一音域、主旋律很弱时可能误判；低频乐器、哼唱或纯音调音用 mono。Mary 单音专项测试见 [MONO_SCORE_TEST.md](MONO_SCORE_TEST.md)。

## 当前仿真结果

| 指标 | mono | melody |
| --- | ---: | ---: |
| 参考音符事件正确识别 | 2/42 | 42/42 |
| 稳定窗口音名一致率 | 2.01% | 100.00% |
| 全演奏时段音名一致率 | 1.67% | 93.76% |
| 全部正确事件首次确认中位数 | 360 ms | 64 ms |
| 实际换音首次确认中位数 | 无匹配换音 | 80 ms |
| 实际换音 P95 / 最大 | — | 112 / 160 ms |

注意：这是数字 PCM 重放结果，不等同于声学实测或 OLED 光学显示延迟。由于算法设计参数以此歌曲为开发样例，本曲是回归基准而不是独立泛化测试集。

## 固件

```sh
idf.py -DSONARIA_TEST=tuner -DSONARIA_PITCH_MODE=melody reconfigure build
idf.py -p /dev/ttyUSB0 flash monitor
```

启动日志 `MELODY` 表示当前主旋律模式；串口识别模式同样支持 `-DSONARIA_TEST=pitch`。恢复原始调音器模式：

```sh
idf.py -DSONARIA_TEST=tuner -DSONARIA_PITCH_MODE=mono reconfigure build
```

CMake 新项目默认 mono；当前已构建的镜像为 melody。保持硬件接线和 OLED 事件驱动局部刷新不变。烧录后播放同一音频，核对乐谱音名、`compute_us` 和 `latency`，后续再利用录制的板端 PCM 进行真实声学回归。

PC 自动化测试增加 `melody_tests` 和 `score_twinkle`（资产、Python、FFmpeg、cc 可用时自动执行），原有四组测试保持通过。
