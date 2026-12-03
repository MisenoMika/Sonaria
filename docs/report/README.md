# G021 · Sonaria 单音音高识别与演奏反馈系统

[阅读报告](report.pdf) · [LaTeX 入口](report.tex) · [实验原始记录与输入音频](data/measurement-records.zip)

报告日期为 2026 年 12 月 1 日。第 3 节给出数字回放与声学测试结果。第 3.5 节比较两版算法处理同一段钢琴录音时的候选频率、得分及音符确认时刻，并报告独立声学复测的命中数。在线网页钢琴的人工按键验证属于定性观察。

## 独立编译

在本目录使用 XeLaTeX 连续编译两次。需要 TeX Live 的 fontspec、geometry、amsmath、amssymb、booktabs、tabularx、graphicx、TikZ、titlesec、caption、fancyhdr 和 hyperref。系统字体为 Source Han Serif CN、Source Han Sans CN 和 DejaVu Sans Mono。所有正文插图均随项目附带，编译不需连接开发板、运行 Python 或解压实验数据。

```sh
xelatex -interaction=nonstopmode -halt-on-error report.tex
xelatex -interaction=nonstopmode -halt-on-error report.tex
pdftotext -layout report.pdf -
```

组号、成员、日期与报告版本号在 `report.tex` 中设置。正文依次位于 `sections/` 下的 `front.tex`、`introduction.tex`、`method.tex`、`results.tex`、`conclusion.tex` 和 `appendix.tex`。图 1 的逐帧处理流程可在 `figures/sonaria-flowchart.svg` 中编辑。编辑后，在本目录运行以下命令更新报告引用的矢量 PDF。

```sh
rsvg-convert --format=pdf --output=figures/sonaria-flowchart.pdf figures/sonaria-flowchart.svg
```

模式切换图和接线图使用 `figures/` 中的 TikZ 源文件。图 4 和图 5 可在装有 NumPy、Matplotlib 和思源黑体的环境中运行以下脚本重新生成。

```sh
python figures/capture_plots.py
```

## 从提交源码复现实验

在含顶层 `CMakeLists.txt`、`tests/` 和 `experiments/` 的源码目录中操作。将报告的 `data/measurement-records.zip` 中的 `experiments/fixtures/` 解压到此目录，保留其中 23 对 WAV 和 JSON 文件。若报告保存在仓库的 `docs/report/`，可直接执行以下命令提取输入。

```sh
unzip docs/report/data/measurement-records.zip 'experiments/fixtures/*'
```

按附录 B 的主机命令配置并编译。`cmake -S tests -B build/host-experiments` 创建构建目录，下一条 `cmake --build` 命令从源码生成回放程序。`run.py --backend host --once` 对每组输入运行一次，并在 `experiments/results/` 的新批次目录中生成 `metrics.csv`。如需重新合成音频，可安装 GeneralUser GS v1.47 音色库，通过 `SONARIA_SOUNDFONT` 指定 SF2 路径，然后运行 `uv run --project experiments python experiments/scripts/fixtures.py`。

## 图表与数据来源

下表中的文件名以本工程为基准。批次文件夹在原始记录压缩包的 `experiments/results/` 下。A–G 的设备批次为 2026-11-30，板端采样率 16 kHz。基线构建来自以 `f74da97` 为基础、加入采集与诊断代码的工作区。历史实验以记录的镜像指纹为准。

| 正文位置 | 输入、批次和版本 | 出图或取数入口 |
| --- | --- | --- |
| 图 1、图 2、图 3、表 1、附录图 8 与表 8 | 正式单音固件 `main/practice_main.c` 和 `components/` 下采样、检测、跟踪、演奏、显示模块；项目 INMP441 与 OLED 接线记录 | `figures/sonaria-flowchart.svg`、`modes.tex`、`sample-window.png`、`wiring.tex` 及方法、附录章节 |
| 图 4，A4 周期 | `20261130-204225-board/A1_yin-01/`，440 Hz 正弦，采集镜像 SHA-256 前缀 `27a9a1f8c6a4` | 原始 `pcm.csv`、`yin.csv`、`yin_frame.csv`。取从样本 13312 开始的 1024 点，见 `data/a1-*.csv`、`a-capture.csv` 和 `figures/capture_plots.py` |
| 图 5，C4 重弹 | 同批 `A2_reattack-01/`，钢琴 C4 两次 | 原始 `env.csv`、`frame.csv`、`event.csv`；`data/a2-*.csv` 和 `figures/capture_plots.py` |
| 表 2、表 3，稳态和快速换音 | `20261130-204447-board` 原始串口，`20261130-204447-board-analysis` 包络对齐，基线镜像 `1783142fa383`。PC 参数对照来自仓库 `docs/LIVE_SPEED.md` 的同一批钢琴 49 音实验 | `data/bf-trials.csv`、`bf-summary.csv`，仓库 `experiments/scripts/reanalyze.py`、`summarize.py`。PC 比较脚本为 `tests/test_live_speed.py` |
| 表 4、表 5，跟谱纠错 | 同一基线的 `D_normal`、`D_reattack`、`D_wrong` 各三轮。事件摘录来自 `D_wrong-01` | `data/bf-trials.csv`、`d-wrong-events.csv`；原始串口的样本号除以 16000 得到秒 |
| 表 6 与 G 对照，扫音 | 上述 E 组为 150 ms 钢琴，`20261130-210144-board` 的 G 组为 300 ms 增益 1.8 纯音。同一基线镜像 | `data/sweep-sequences.txt`、`bf-trials.csv`、`g-sweeps.csv`，G 批次另含关闭调试输出的 `debug-off-demo.txt` |
| 图 7 与第 3.5 节，固定录音 | `low-pcm-20261130-212507`。截取下行样本 [6400, 26000)、上行 [6400, 30800)，两版处理相同 PCM。提交 `cfb5844` 与 `c7f5248` | `data/low_piano_down.wav`、`low_piano_up.wav`、`low-note-frames.csv`。仓库 `experiments/scripts/low_note_comparison.py` 逐帧运行两个提交中的 C 实现并导出矢量图 |
| 表 7 与第 3.5 节，独立声学复测与固定录音对照 | `bass-baseline-20261130-212745`、`bass-optimized-20261130-213003`。基线版与复核版的镜像指纹前缀分别为 `1783142fa383` 和 `91f96c2039d8`。快速和加噪音阶的补录批次为 `bass-control-pcm-20261130-213222` | `data/ab-baseline.json`、`ab-optimized.json`、`sweep-sequences.txt` 及 `paired-controls.json`。两个 `*-setup.json` 保存完整镜像、检测器与输入文件的 SHA-256 |
| 第 3.6 节，处理耗时与声学条件 | 上述独立声学复测的各轮 `serial.log`，以及基线 B、C、F 组 | `data/ab-compute-histogram.csv` 按版本统计 TRACE 最后一列的微秒数，按 `frames` 展开后取第 95 百分位数。轮内中位数和低幅度输入下未能对齐的轮次见 `bf-trials.csv` |
| 第 3.4 节，最终 1.5 s 窗口 | 最终固件独立的 A4 → C5 超时验证 | `data/window-trace.txt` 保留设备 TRACE、音符序列和结算；以样本号算相邻音间隔和静止时长 |
| 数字回放 | `20261130-204721-host` 的 21 个场景。既有 PC 正弦扫描及两首曲目的回放另见仓库 `tests/test_pitch.c`、`docs/PRACTICE_TEST.md` | `data/pc-matrix.csv` 与项目的 `tests/`；PC 数据按数字样本位置计时 |

原始记录压缩包包含上述板端批次的输入 WAV、音符标注 JSON、串口日志以及 A 组的逐样本记录。低音补录以带符号的 32 位字存储 PCM24。B 至 F 组的统计值取自重新对齐参考音频和板端包络后的分析结果。

在完整 Sonaria Git 工作区的根目录运行以下命令，可根据两个历史提交和两段固定录音重新生成逐帧 CSV 和图 7。输出位于 `docs/figures/`，第二条命令更新报告引用的矢量图。

```sh
uv run --project experiments python experiments/scripts/low_note_comparison.py
cp docs/figures/low-note-recheck.pdf docs/report/figures/
```

## 全音域混淆矩阵（第 3.3 节，图 6）

使用当前源码构建的调音模式主机回放程序，对 MIDI 40–95 的全部 56 个标准音分别以正弦和采样钢琴输入进行 10 次独立数字回放。每个试验在起音后 256 ms 取一次分类结果，包含域外和未确认两类输出。输入由脚本按固定随机种子生成，无需保存 WAV 文件。

```sh
cmake -S tests -B build/host
cmake --build build/host
uv run --project experiments python experiments/scripts/note_confusion.py build/host/simulate_live
```

使用 GeneralUser GS v1.47 音色库。脚本保存逐次分类记录 `data/note-confusion-trials.csv`、两种音色的完整计数矩阵 `data/note-confusion-{sine,piano}.csv` 以及报告插图 `figures/note-confusion.pdf`。
