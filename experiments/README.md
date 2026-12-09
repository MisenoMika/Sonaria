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

需要系统具备 ALSA 的 aplay、ESP-IDF 与 GeneralUser SF2。后者默认读取 /usr/share/minuet/soundfonts/GeneralUser-v1.47.sf2，可用 SONARIA_SOUNDFONT 指定。fixtures/ 内生成 25 个 WAV（原有 A–G 组共 23 个，以及 H 组的两个全音域输入） 及对应 JSON。默认按各用例 JSON 的 `repeat` 执行。主机与板端均可用 `--repeat N` 指定每个用例的轮数（正整数），`--once` 等价于 `--repeat 1`。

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

capture 固件等待 c 命令，实时缓存 3 秒 PCM24，之后复用正式算法生成中间值，通过 460800 波特率导出，通常需数十秒。正式 practice 固件使用 115200。可用 --port、--baud 覆盖；A 与 B–H 必须分别烧录执行。实验配置采用 USB Hi-Fi 声卡接外置扬声器，额外传入 `--audio-target alsa_output.usb-JCALLY_CS43131_HIFI_Audio_5000000001-01.analog-stereo` 固定 PipeWire 输出，不改变系统默认输出。用 `wpctl status` 核对设备。

要把报告 3.6 的快速换音与 3.7 的跟谱、扫音、困难输入分别复测十轮，使用 practice 固件，在仓库根目录执行：

```sh
sink='alsa_output.usb-JCALLY_CS43131_HIFI_Audio_5000000001-01.analog-stereo'
uv run --project experiments python experiments/scripts/run.py --backend board \
  --case 'C_*' --repeat 10 --audio-target "$sink"
uv run --project experiments python experiments/scripts/run.py --backend board \
  --case '[D-G]_*' --repeat 10 --audio-target "$sink"
```

这两条命令分别采集 40 和 120 轮。每个用例连续运行十轮，每轮单独记入批次的 `metrics.csv`。
可用 `--conditions` 记录实际距离、音量和环境。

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

## H 组：全音域单音分类混淆矩阵

`H_confusion_sine` 和 `H_confusion_piano` 各包含 MIDI 40–95（E2–B6）的全部 56 个标准音。每音 300 ms，采用固定种子的打乱音序及 280–440 ms 不规则静默间隔，以减少板端包络对齐的周期性歧义。每种音色重复播放 20 轮，共 2240 次分类。两种输入不额外注入数字噪声。

先生成输入并进行主机自检：

```sh
uv run --project experiments python experiments/scripts/fixtures.py
cmake -S tests -B build/host-experiments
cmake --build build/host-experiments -j
uv run --project experiments python experiments/scripts/run.py --backend host --case 'H_*' --once
```

烧录当前 practice/mono 固件，关闭串口监视器，运行完整声学测试（不要加 `--once`）：

```sh
uv run --project experiments python experiments/scripts/run.py --backend board --case 'H_*' --port /dev/ttyUSB0 --conditions '记录实际扬声器距离、音量、环境'
```

H 组默认通过 PipeWire 将声音送到 CS43131 外置声卡。可用 `--audio-target` 指定其他输出。终端在每轮开始时显示串口、轮次、播放设备和预计时长。脚本自动切换 `mode live`，不需要新增 score 或修改扫音模式。每轮音频约 39 秒，完整采集约 28 分钟。

分类指标在参考起音后 256 ms 起，取 16 ms 内第一个实际输出帧：确认的音名记为预测类别，域外音名和未确认分别计入两列。每个参考音只计一次，不以“曾经识别正确”替代分类结果。板端对齐沿用现有 16 ms RMS 包络相关法。若对齐失败或缺少决策帧，将整个轮次标记为采集失败；失败轮次不算作模型漏检，汇总单独显示有效轮次与失败原因。

每次运行自动生成 `results/<run-id>/confusion/`：

- `note-confusion.pdf`：两种音色的行归一化混淆矩阵。
- `*-counts.csv`、`*-percent.csv`：完整 56×58 计数与比例矩阵。
- `*-per-note.csv`：每个标准音的正确次数、总次数和准确率。
- `*-trials.csv`：逐音参考值、决策时间、原始输出和类别。
- `summary.json`：总体准确率、错分、未确认、实际有效轮数与采集失败原因。

报告图 5 采用 H 组板端逐音分类记录。可用 `reanalyze.py` 从同批参考 WAV 和原始串口日志重算每轮的包络对齐、分类结果与汇总矩阵。
