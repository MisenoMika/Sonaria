# G021 · Sonaria 单音音高识别与演奏反馈系统

[阅读报告](report.pdf) · [LaTeX 入口](report.tex) · [实验原始记录与输入音频](data/measurement-records.zip)

报告日期为 2026 年 12 月 1 日。正文第 3 章给出定量实验，第 3.5 节用 F3 的实录波形和连续两帧的得分解释低音复核。人工按键使用在线网页钢琴，单列为定性记录。周文康的完整学号待补。项目经费约 150 元，整机照片与声源到 OLED 的同步录像均缺。

## 独立编译

在本目录使用 XeLaTeX 连续编译两次。需要 TeX Live 的 fontspec、geometry、amsmath、amssymb、booktabs、tabularx、graphicx、TikZ、titlesec、caption、fancyhdr 和 hyperref。系统字体为 Source Han Serif CN、Source Han Sans CN 和 DejaVu Sans Mono。所有正文插图均随项目附带，编译不需连接开发板、运行 Python 或解压实验数据。

```sh
xelatex -interaction=nonstopmode -halt-on-error report.tex
xelatex -interaction=nonstopmode -halt-on-error report.tex
pdftotext -layout report.pdf -
```

组号、成员、日期及版本在 `report.tex` 中设置。正文依次位于 `sections/front.tex`、`introduction.tex`、`method.tex`、`results.tex`、`conclusion.tex` 和 `appendix.tex`。系统与接线示意图直接由 `figures/` 内的 TikZ 源文件绘制。两幅板端采集图可用装有 NumPy、Matplotlib 和思源黑体的 Python 单独重画：

```sh
python figures/capture_plots.py
```

## 图表如何追溯

下表中的文件名以本工程为基准。批次文件夹在原始记录压缩包的 `experiments/results/` 下。A–G 的设备批次为 2026-11-30，板端采样率 16 kHz。基线构建来自以 `f74da97` 为基础、加入采集与诊断代码的工作区。历史实验以记录的镜像指纹为准。

| 正文位置 | 输入、批次和版本 | 出图或取数入口 |
| --- | --- | --- |
| 图 1、图 2、表 1、附录图 6 与表 8 | 正式单音固件 `main/practice_main.c` 和 `components/` 下采样、检测、跟踪、演奏、显示模块；项目 INMP441 与 OLED 接线记录 | `figures/system.tex`、`modes.tex`、`wiring.tex` 及方法、附录章节 |
| 图 3，A4 周期 | `20261130-204225-board/A1_yin-01/`，440 Hz 正弦，采集镜像 SHA-256 前缀 `27a9a1f8c6a4` | 原始 `pcm.csv`、`yin.csv`、`yin_frame.csv`。取从样本 13312 开始的 1024 点，见 `data/a1-*.csv`、`a-capture.csv` 和 `figures/capture_plots.py` |
| 图 4，C4 重弹 | 同批 `A2_reattack-01/`，钢琴 C4 两次 | 原始 `env.csv`、`frame.csv`、`event.csv`；`data/a2-*.csv` 和 `figures/capture_plots.py` |
| 表 2、表 3，稳态和快速换音 | `20261130-204447-board` 原始串口，`20261130-204447-board-analysis` 包络对齐，基线镜像 `1783142fa383`。PC 参数对照来自仓库 `docs/LIVE_SPEED.md` 的同一批钢琴 49 音实验 | `data/bf-trials.csv`、`bf-summary.csv`，仓库 `experiments/scripts/reanalyze.py`、`summarize.py`。PC 比较脚本为 `tests/test_live_speed.py` |
| 表 4、表 5，跟谱纠错 | 同一基线的 `D_normal`、`D_reattack`、`D_wrong` 各三轮。事件摘录来自 `D_wrong-01` | `data/bf-trials.csv`、`d-wrong-events.csv`；原始串口的样本号除以 16000 得到秒 |
| 表 6 与 G 对照，扫音 | 上述 E 组为 150 ms 钢琴，`20261130-210144-board` 的 G 组为 300 ms 增益 1.8 纯音。同一基线镜像 | `data/sweep-sequences.txt`、`bf-trials.csv`、`g-sweeps.csv`，G 批次另含关闭调试输出的 `debug-off-demo.txt` |
| 图 5 与第 3.5 节，固定录音 | `low-pcm-20261130-212507`。截取下行样本 [6400, 26000)、上行 [6400, 30800)，两版处理相同 PCM。提交 `cfb5844` 与 `c7f5248` | `data/low_piano_down.wav`、`low_piano_up.wav`、`low-note-frames.csv`。仓库 `experiments/scripts/low_note_comparison.py` 逐帧运行两个提交中的 C 实现并导出矢量图 |
| 表 7，独立实机与同录音快速、加噪对照 | `bass-baseline-20261130-212745`、`bass-optimized-20261130-213003`。旧／新镜像分别为 `1783142fa383`、`91f96c2039d8`；补录批次 `bass-control-pcm-20261130-213222` | `data/ab-baseline.json`、`ab-optimized.json`、`sweep-sequences.txt` 及 `paired-controls.json`；两个 `*-setup.json` 保存完整镜像、检测器与输入文件的 SHA-256 |
| 第 3.6 节，实时性与困难条件 | 上述独立实机测试的各轮 `serial.log`，以及基线 B、C、F 组 | `data/ab-compute-histogram.csv` 按版本统计 TRACE 最后一列的微秒数；按 `frames` 展开后取第 95 百分位。轮内中位数和低幅度的无效轮见 `bf-trials.csv` |
| 第 3.4 节，最终 1.5 s 窗口 | 最终固件独立的 A4 → C5 超时验证 | `data/window-trace.txt` 保留设备 TRACE、音符序列和结算；以样本号算相邻音间隔和静止时长 |
| 数字回放 | `20261130-204721-host` 的 21 个场景。既有 PC 正弦扫描及两首曲目的回放另见仓库 `tests/test_pitch.c`、`docs/PRACTICE_TEST.md` | `data/pc-matrix.csv` 与项目的 `tests/`；PC 数据按数字样本位置计时 |

原始记录压缩包含上述板端批次的输入 WAV、JSON 真值、原始串口以及 A 组的逐样本文件。低音补录保存带符号 32 位容器中的 PCM24。原始串口和分析表分开保存，B–F 的论文数值以重新对齐后的批次为准。报告封面所列日期为本版撰写日期。

在完整 Sonaria Git 工作区中，使用下列命令可重算低音逐帧 CSV 和矢量图。该命令读取两份 Git 历史版本和仓库内的两段固定录音，图和 CSV 写到 `docs/figures/`。

```sh
uv run --project experiments python experiments/scripts/low_note_comparison.py
```
