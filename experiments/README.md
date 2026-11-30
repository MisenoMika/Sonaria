# Sonaria 实验自动化

从仓库根目录执行：

```sh
uv sync --project experiments
uv run --project experiments python experiments/scripts/fixtures.py
cmake -S tests -B build/host-experiments
cmake --build build/host-experiments -j
ctest --test-dir build/host-experiments --output-on-failure
uv run --project experiments python experiments/scripts/run.py --backend host --once
```

需要系统具备 ALSA 的 aplay、ESP-IDF 与 GeneralUser SF2。后者默认读取 /usr/share/minuet/soundfonts/GeneralUser-v1.47.sf2，可用 SONARIA_SOUNDFONT 指定。fixtures/ 内生成 23 个 WAV（21 个原计划输入及两个追加对照） 及对应 JSON。--once 仅做一轮自检，去掉它按 JSON repeat 执行完整矩阵。

## 实机

让电脑扬声器与麦克风相距适当距离，暂停其他声源，并记录音量、距离和环境。不要同时打开串口监视器。

```sh
source ~/.espressif/tools/activate_idf_master.sh
idf.py -B build/capture-experiment -DSONARIA_TEST=capture -DSONARIA_PITCH_MODE=mono -p /dev/ttyUSB0 flash
uv run --project experiments python experiments/scripts/run.py --backend board --case 'A*' --conditions '距离、音量、环境'
idf.py -B build/practice-experiment -DSONARIA_TEST=practice -DSONARIA_PITCH_MODE=mono -p /dev/ttyUSB0 flash
uv run --project experiments python experiments/scripts/run.py --backend board --case 'B*' --conditions '距离、音量、环境'
uv run --project experiments python experiments/scripts/run.py --backend board --case 'C*' --conditions '距离、音量、环境'
uv run --project experiments python experiments/scripts/run.py --backend board --case 'D*' --conditions '距离、音量、环境'
uv run --project experiments python experiments/scripts/run.py --backend board --case 'E*' --conditions '距离、音量、环境'
uv run --project experiments python experiments/scripts/run.py --backend board --case 'F*' --conditions '距离、音量、环境'
```

capture 固件等待 c 命令，实时缓存 3 秒 PCM24，之后复用正式算法生成中间值，通过 460800 波特率导出，通常需数十秒。正式 practice 固件使用 115200。可用 --port、--baud 覆盖；A 与 B–F 必须分别烧录执行。实验配置采用 USB Hi-Fi 声卡接外置扬声器，额外传入 `--audio-target alsa_output.usb-JCALLY_CS43131_HIFI_Audio_5000000001-01.analog-stereo` 固定 PipeWire 输出，不改变系统默认输出。用 `wpctl status` 核对设备。

每轮保留原始日志、真值、指标与矢量图，所有结果位于 results/。聚合某次运行：

```sh
uv run --project experiments python experiments/scripts/summarize.py experiments/results/<run-id>
```

主机模式使用数字样本索引精确对齐；板端用已知音频的 RMS 包络与采集到的 16 ms RMS 块做相关匹配估计偏移，利用串口命令确认时间限制搜索范围，受音响、DMA、房间声学影响，确认时间及按区间命中率为估计值。端到端延迟需用同步录像独立验证。开启 debug 会增加串口输出，板端计算耗时来自处理函数内部计时；持续实时运行应另外以 debug off 验证。

实验中真实采集失败、命令超时或无有效 YIN 谷都应保留，不准以 PC 结果代替。源代码指纹与 WAV 哈希随运行保存。现场拍摄、真实乐器鲁棒性测试和最终报告回填另行完成。

## 现场录像（关闭调试输出）

打开手机录像，将声源、OLED 和板子纳入同一画面，保留声音：

```sh
uv run --project experiments python experiments/scripts/demo.py --mode all
# 单独录制 A4 延迟片段，可重复拍摄：
uv run --project experiments python experiments/scripts/demo.py --mode latency
```

延迟测量记录录像帧率，并以音轨声学起音与屏幕首次显示正确音名的时刻之差计算；仅从屏幕变化读取两帧之间的差值会遗漏声源时刻。若采用高帧率录像，确认录像保留同步音频。

G 为追加的有利条件对照（300 ms 纯音、提高输入 WAV 幅度），不要与原 150 ms 钢琴扫音合并统计。
