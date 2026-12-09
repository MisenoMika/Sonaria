# G021 · Sonaria 单音音高识别与演奏反馈系统

[阅读报告](report.pdf) · [LaTeX 入口](report.tex) · [实验原始记录与输入音频](data/measurement-records.zip)

报告日期为 2026 年 12 月 1 日，12 月 3 日补测了 H 组全音域分类。第 3 节给出 PC 仿真与声学测试结果；第 3.2 节用 A2 的一段两次 C4 录音，从 PCM 一直追踪到演奏事件与谱位输出。第 3.4 节比较两版算法处理同一段钢琴录音时的候选频率、周期得分及音符确认时刻，并报告独立声学复测的命中数。在线网页钢琴的人工按键验证属于定性观察。

## 独立编译

在本目录使用 XeLaTeX 连续编译两次。需要 TeX Live 的 fontspec、geometry、amsmath、amssymb、booktabs、tabularx、graphicx、TikZ、titlesec、caption、fancyhdr 和 hyperref。正文字体为 Times New Roman 和宋体。附录代码路径优先使用 DejaVu Sans Mono，缺少时使用 Consolas。所有正文插图均随项目附带，编译不需连接开发板、运行 Python 或解压实验数据。

```sh
xelatex -interaction=nonstopmode -halt-on-error report.tex
xelatex -interaction=nonstopmode -halt-on-error report.tex
pdftotext -layout report.pdf -
```

组号、成员和日期在 `report.tex` 中设置。正文依次位于 `sections/` 下的 `front.tex`、`introduction.tex`、`method.tex`、`results.tex`、`conclusion.tex` 和 `appendix.tex`。图 3 的逐帧处理流程可在 `figures/sonaria-flowchart.svg` 中编辑。编辑后，在本目录运行以下命令更新报告引用的矢量 PDF。

```sh
rsvg-convert --format=pdf --output=figures/sonaria-flowchart.pdf figures/sonaria-flowchart.svg
```

图 1 的接线图使用 `figures/` 中的 TikZ 源文件，三张实拍照片按模块背面、开盖俯视和侧视排列，报告用 JPEG 位于 `figures/`，原图保存在仓库的 `docs/figures/`。图 2 的三模式架构图由 `docs/figures/Sonaria_ESP32-S3三模式系统架构.drawio.svg` 导出，命令如下。图 4 的 A4 波形平移对照、图 6 与图 7 的 C4 完整链路与周期图、图 9 的低音复核图可用以下脚本从采集记录重新生成。脚本使用 NumPy、Matplotlib、Times New Roman 和宋体。

```sh
rsvg-convert --format=pdf --output=figures/three-mode-architecture.pdf \
  "../figures/Sonaria_ESP32-S3三模式系统架构.drawio.svg"
```

```sh
python figures/capture_plots.py
```

## 从提交源码复现实验

在含顶层 `CMakeLists.txt`、`tests/` 和 `experiments/` 的源码目录中操作。将报告的 `data/measurement-records.zip` 中的 `experiments/fixtures/` 解压到此目录，保留其中 23 对 WAV 和 JSON 文件。若报告保存在仓库的 `docs/report/`，可直接执行以下命令提取输入。

```sh
unzip docs/report/data/measurement-records.zip 'experiments/fixtures/*'
```

在项目源码根目录配置并编译。`cmake -S tests -B build/host-experiments` 创建构建目录，下一条 `cmake --build` 命令从源码生成回放程序。`run.py --backend host --once` 对每组输入运行一次，并在 `experiments/results/` 的新批次目录中生成 `metrics.csv`。如需重新合成音频，可安装 GeneralUser GS v1.47 音色库，通过 `SONARIA_SOUNDFONT` 指定 SF2 路径，然后运行 `uv run --project experiments python experiments/scripts/fixtures.py`。

## 图表与数据来源

下表中的文件名以本工程为基准。批次文件夹在原始记录压缩包的 `experiments/results/` 下。A–G 的设备批次为 2026-11-30，板端采样率 16 kHz。基线构建来自以 `f74da97` 为基础、加入采集与诊断代码的工作区。历史实验以记录的镜像指纹为准。

| 正文位置 | 输入、批次和版本 | 出图或取数入口 |
| --- | --- | --- |
| 图 1 至图 3、图 5 的帧内索引示意、表 1 与附录表 13 | 正式单音固件 `main/practice_main.c` 和 `components/` 下采样、检测、跟踪、演奏、显示模块；项目 INMP441 与 OLED 接线记录 | `figures/sonaria-flowchart.svg`、`figures/three-mode-architecture.pdf`、`sample-window.png`、`wiring.tex` 及方法、附录章节 |
| 图 4 的 A4 波形平移对照 | `20261130-204225-board/A1_yin-01/`，440 Hz 正弦，采集镜像 SHA-256 前缀 `27a9a1f8c6a4` | 原始 `pcm.csv`、`yin.csv`、`yin_frame.csv`；`data/a1-pcm-frame.csv`、`a1-yin.csv` 和 `figures/capture_plots.py` |
| 3.2 节图 6、图 7 与表 3，C4 重弹 | 同批 `A2_reattack-01/`，钢琴 C4 两次 | 原始 `env.csv`、`frame.csv`、`event.csv`；`data/a2-pcm-capture.csv`、`a2-frame.csv`、`a2-yin.csv`、`a2-envelope.csv`、`a2-frames.csv`、`a2-events.csv` 和 `figures/capture_plots.py`。逐帧差分按式 (2) 在该帧上复算 |
| 3.2 节图 8、表 4，交付版两帧确认 | 同一 A2 录音的 48,000 个归一化样本 | 将各样本乘以 2²³ 并取最近整数恢复 PCM24，按序送入交付版 experiment_capture_analyze。a2-current-frames.csv 保存全部 184 帧及击键事件，时间为帧末样本号除以 16,000。 |
| 3.7 节，跟谱错音事件 | `20261130-204447-board/D_wrong-01/` 的串口事件，第三谱位应弹 G4、实弹 F4 | `data/d-wrong-spine.csv`、`d-wrong-events.csv`；原始串口的样本号除以 16000 得到秒 |
| 3.5 节表 7、图 10，全音域单音分类 | 12 月 3 日 H 组 `20261203-182156-board`，正弦音、采样钢琴音各 20 轮，板端启动日志中的 ELF SHA-256 前缀为 `2d106aa28` | `data/note-confusion-{sine,piano}.csv`、`data/note-confusion-trials.csv` 及 `data/h-board-records.zip` |
| 早期三轮快速换音基线（引言和结论）；第 3.6 节表 8 另列十轮测试 | `20261130-204447-board` 原始串口，`20261130-204447-board-analysis` 按响度曲线对齐时间，基线镜像 `1783142fa383`。PC 参数对照来自仓库 `docs/LIVE_SPEED.md` 的同一批钢琴 49 音实验 | `data/bf-trials.csv`、`bf-summary.csv`，仓库 `experiments/scripts/reanalyze.py`、`summarize.py`。PC 比较脚本为 `tests/test_live_speed.py` |
| 早期跟谱与扫音记录；第 3.7 节表 9、表 10 另列新版测试 | 同一基线的 `D_normal`、`D_reattack`、`D_wrong` 各三轮；E 组为 150 ms 钢琴，`20261130-210144-board` 的 G 组为 300 ms 增益 1.8 纯音 | `data/bf-trials.csv`、`d-wrong-events.csv`、`sweep-sequences.txt`、`g-sweeps.csv`，G 批次另含关闭调试输出的 `debug-off-demo.txt` |
| 3.3 节图 9 与 3.4 节，固定录音低音复核 | `low-pcm-20261130-212507`。截取下行样本 [6400, 26000)、上行 [6400, 30800)，两版处理相同 PCM。提交 `cfb5844` 与 `c7f5248` | `data/low_piano_down.wav`、`low_piano_up.wav`、`low-note-frames.csv`。仓库 `experiments/scripts/low_note_comparison.py` 逐帧运行两个提交，`figures/capture_plots.py` 绘制图 9 |
| 3.4 节表 5 与表 6，独立声学复测与固定录音对照 | `bass-baseline-20261130-212745`、`bass-optimized-20261130-213003`。基线版与复核版的镜像指纹前缀分别为 `1783142fa383` 和 `91f96c2039d8`。快速和加噪音阶的补录批次为 `bass-control-pcm-20261130-213222` | `data/ab-baseline.json`、`ab-optimized.json`、`sweep-sequences.txt` 及 `paired-controls.json`。两个 `*-setup.json` 保存完整镜像、检测器与输入文件的 SHA-256 |
| 早期处理耗时与声学条件记录；第 3.7 节表 11 另列十轮测试 | 上述独立声学复测的各轮 `serial.log`，以及基线 B、C、F 组 | `data/ab-compute-histogram.csv` 按版本统计 TRACE 最后一列的微秒数，按 `frames` 展开后取第 95 百分位数。轮内中位数和低幅度输入下未能对齐的轮次见 `bf-trials.csv` |
| 3.7 节，最终 1.5 s 窗口 | 最终固件独立的 A4 → C5 超时验证 | `data/window-trace.txt` 保留设备 TRACE、音符序列和结算；以样本号算相邻音间隔和静止时长 |
| PC 仿真 | `20261130-204721-host` 的 21 个场景。既有 PC 正弦扫描及两首曲目的回放另见仓库 `tests/test_pitch.c`、`docs/PRACTICE_TEST.md` | `data/pc-matrix.csv` 与项目的 `tests/`；PC 数据按数字样本位置计时 |

原始记录压缩包包含上述板端批次的输入 WAV、音符标注 JSON、串口日志以及 A 组的逐样本记录。低音补录以带符号的 32 位字存储 PCM24。B 至 F 组的统计值取自按响度曲线重新确定时间偏移后的分析结果。

在完整 Sonaria Git 工作区的根目录运行以下命令，可根据两个历史提交和两段固定录音重新生成逐帧 CSV 与低音复核图。报告中的图 9 由本目录的 `figures/capture_plots.py` 从 `data/` 重新绘制。

```sh
uv run --project experiments python experiments/scripts/low_note_comparison.py
uv run --project experiments python docs/report/figures/capture_plots.py
```

## 全音域混淆矩阵（第 3.5 节，图 10）

H 组于 2026 年 12 月 3 日 18:21 至 18:50 采集。CS43131 驱动外置扬声器播放参考音频，INMP441 拾音，ESP32-S3 在 live 模式下输出识别结果。每轮覆盖 E2–B6 的 56 个音，钢琴和正弦音各实播 20 轮。每音只取对齐音符起始后 256 ms 起一个帧移内的第一帧，分母包括错分与未确认。正弦正确 1025/1120，钢琴正确 1034/1120。

两种音色的计数矩阵见 [正弦](data/note-confusion-sine.csv) 和 [采样钢琴](data/note-confusion-piano.csv)。[2240 次逐音记录](data/note-confusion-trials.csv) 给出轮次、参考音、决策及实际帧的样本号、输出 MIDI、跟踪状态和计入的类别。[H 组原始记录](data/h-board-records.zip) 保存两份参考 WAV 和标注、40 轮的原始串口日志（含逐帧 TRACE 和 BLOCK 响度块）、输入哈希、逐轮结果与汇总。板端采集数据为串口遥测。

从完整源码根目录执行下列命令，可在 `experiments/results/20261203-182156-board-analysis/confusion/` 中根据原始记录重新生成 PDF 和计数矩阵。已有原始批次可直接执行第二条命令。

```sh
unzip -n docs/report/data/h-board-records.zip
uv run --project experiments python experiments/scripts/reanalyze.py experiments/results/20261203-182156-board
```
