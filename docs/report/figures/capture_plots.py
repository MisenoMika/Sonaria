"""Render board capture figures using the (sample-indexed) CSVs in this report."""
from pathlib import Path
import wave

import matplotlib
matplotlib.use("Agg")
from matplotlib import font_manager as fm
import matplotlib.pyplot as plt
import numpy as np

HERE = Path(__file__).resolve().parent
RATE = 16000
BLUE, RUST = "#176878", "#a24b2c"
GREY = "#6c7a80"
for font in (Path.home() / ".local/share/fonts/windows/TIMES.TTF",
             Path.home() / ".local/share/fonts/windows/SIMSUN.TTC"):
    if font.exists():
        fm.fontManager.addfont(str(font))
plt.rcParams.update({"font.family": ["SimSun", "Times New Roman", "Noto Serif CJK SC",
                                   "DejaVu Serif"],
                     "pdf.fonttype": 42, "axes.unicode_minus": False,
                     "axes.spines.top": False, "axes.spines.right": False, "font.size": 10})


def data(name):
    return np.genfromtxt(HERE.parent / "data" / name, delimiter=",", names=True)


def plot_lag_comparison():
    frame = data("a1-pcm-frame.csv")["normalized"]
    yin = data("a1-yin.csv")
    indices = np.arange(311, 384)
    fig, axes = plt.subplots(1, 2, figsize=(6.3, 2.08), sharey=True,
                             layout="constrained")
    for ax, lag in zip(axes, (18, 36)):
        ax.plot(indices, frame[indices], color=BLUE, lw=1.7,
                label="原窗样本")
        ax.plot(indices, frame[indices + lag], color=RUST, lw=1.3,
                ls="--", label="平移后配对的样本")
        difference = yin["difference"][yin["lag"] == lag].item()
        ax.set(title=f"延迟 {lag} 点，平方差之和 {difference:.3g} FS²",
               xlabel="原窗样本的帧内索引",
               xlim=(indices[0], indices[-1]), xticks=[311, 329, 347, 365, 383],
               ylim=(-.060, .060), yticks=[-.05, 0, .05])
        ax.grid(axis="y", alpha=.2)
    axes[0].set_ylabel("归一化幅值（FS）")
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="outside upper center", ncol=2, frameon=False)
    fig.savefig(HERE / "a4-lag-comparison.pdf")
    plt.close(fig)


def plot_capture():
    capture = data("a1-pcm-capture.csv")
    frame = data("a1-pcm-frame.csv")
    t = capture["sample"] / RATE
    x = capture["normalized"]
    block = 64
    n = len(x) // block * block
    envelope = np.sqrt(np.mean(x[:n].reshape(-1, block) ** 2, axis=1))
    envelope_t = (np.arange(len(envelope)) * block + block / 2) / RATE

    fig = plt.figure(figsize=(10.4, 4.25), layout="constrained")
    grid = fig.add_gridspec(2, 2, height_ratios=(1, 1.15), hspace=.52, wspace=.28)
    full = fig.add_subplot(grid[0, :])
    full.plot(t, x, color=BLUE, lw=.55)
    full.axvspan(13312 / RATE, 14336 / RATE, color=RUST, alpha=.20, lw=0)
    full.annotate("分析帧 64 ms", xy=(13824 / RATE, .0), xytext=(1.02, .082),
                  color=RUST, fontsize=9,
                  arrowprops={"arrowstyle": "->", "color": RUST, "lw": .9})
    full.set(title="（a）A1 的 3 s 录音与一帧的位置", xlabel="时间（s）",
             ylabel="归一化振幅（FS）", xlim=(0, 3), ylim=(-.070, .095))

    env = fig.add_subplot(grid[1, 0])
    env.plot(envelope_t, envelope, color=BLUE, lw=.8)
    env.axhline(5.6234e-4, color=RUST, ls="--", lw=1.2, label="静音门限 -65 dBFS")
    env.set(title="（b）每 4 ms 的短时 RMS", xlabel="时间（s）",
            ylabel="RMS（FS）", yscale="log", ylim=(2e-4, .06))
    env.set_yticks([2e-4, 1e-3, 1e-2, 4e-2])
    env.set_yticklabels(["0.0002", "0.001", "0.01", "0.04"])
    env.legend(frameon=False, fontsize=8, loc="lower right")

    ax = fig.add_subplot(grid[1, 1])
    frame_index = frame["sample"] - frame["sample"][0]
    ax.plot(frame_index, frame["normalized"], color=BLUE, lw=1.1)
    ax.axhline(frame["normalized"].mean(), color=RUST, ls=":", lw=1.1,
               label="帧均值")
    ax.set(title="（c）选中的 1024 点分析帧", xlabel="帧内样本索引",
           ylabel="归一化振幅（FS）", xlim=(0, 1023))
    ax.legend(frameon=False, fontsize=8, loc="upper right")
    fig.savefig(HERE / "a1-capture-to-frame.pdf")
    plt.close(fig)


def plot_windows():
    frame = data("a1-pcm-frame.csv")["normalized"]
    yin = data("a1-yin.csv")
    index = np.arange(1024)
    fig = plt.figure(figsize=(10.4, 3.55), layout="constrained")
    grid = fig.add_gridspec(2, 2, height_ratios=(1, 1.15), hspace=.48, wspace=.28)

    ax = fig.add_subplot(grid[0, :])
    ax.plot(index, frame, color=BLUE, lw=.85)
    ax.axvspan(311, 822, color=BLUE, alpha=.13, lw=0)
    ax.axvspan(311 + 36, 822 + 36, color=RUST, alpha=.13, lw=0)
    ax.text(320, .061, "第一段 311-822", color=BLUE, fontsize=8, va="bottom")
    ax.text(580, .061, "第二段 347-858（τ=36）", color=RUST, fontsize=8, va="bottom")
    ax.set(title="（a）1024 点分析帧中的两段比较窗", xlabel="帧内样本索引",
           ylabel="归一化振幅（FS）", xlim=(0, 1023), ylim=(-.06, .078))

    indices = np.arange(311, 384)
    for column, lag in enumerate((18, 36)):
        ax = fig.add_subplot(grid[1, column])
        ax.plot(indices, frame[indices], color=BLUE, lw=1.5, label="原窗")
        ax.plot(indices, frame[indices + lag], color=RUST, lw=1.2, ls="--",
                label=f"平移 {lag} 点")
        difference = yin["difference"][yin["lag"] == lag].item()
        ax.set(title=f"（{'bc'[column]}）延迟 {lag} 点，$d$={difference:.3g} FS²",
               xlabel="帧内样本索引", ylabel="归一化振幅（FS）",
               xlim=(311, 383), ylim=(-.060, .060))
        ax.legend(frameon=True, framealpha=.88, edgecolor="none", fontsize=7,
                  loc="upper right")
        ax.grid(axis="y", alpha=.18)
    fig.savefig(HERE / "a1-comparison-windows.pdf")
    plt.close(fig)


def plot_period():
    yin = data("a1-yin.csv")
    measured = np.atleast_1d(data("a1-frame.csv"))[0]
    fig = plt.figure(figsize=(10.4, 2.7), layout="constrained")
    grid = fig.add_gridspec(1, 3, wspace=.30)

    ax = fig.add_subplot(grid[0, 0])
    ax.plot(yin["lag"], yin["difference"], color=BLUE, lw=1.4)
    for lag, label, offset in ((18, "18 点", (5, 8)), (36, "36 点", (5, 8))):
        value = yin["difference"][yin["lag"] == lag].item()
        ax.plot(lag, value, "o", color=RUST, ms=4)
        ax.annotate(label, (lag, value), xytext=offset, textcoords="offset points",
                    fontsize=8, color=RUST)
    ax.set(title="（a）原始差分函数", xlabel="延迟（采样点）",
           ylabel="平方差之和（FS²）", ylim=(-.1, 3.0))

    ax = fig.add_subplot(grid[0, 1])
    ax.plot(yin["lag"], yin["cmnd"], color=BLUE, lw=1.4)
    ax.axhline(.15, color=RUST, ls="--", lw=1.1, label="门限 0.15")
    ax.plot(33, yin["cmnd"][yin["lag"] == 33], "o", mfc="white", mec=RUST, ms=5)
    ax.plot(36, yin["cmnd"][yin["lag"] == 36], "o", color=RUST, ms=5)
    ax.annotate("33 点仍下降", xy=(33, yin["cmnd"][yin["lag"] == 33].item()),
                xytext=(.04, .72), textcoords="axes fraction", fontsize=8,
                color=RUST, arrowprops={"arrowstyle": "->", "color": RUST, "lw": .8})
    ax.annotate("36 点谷底", xy=(36, yin["cmnd"][yin["lag"] == 36].item()),
                xytext=(.58, .12), textcoords="axes fraction", fontsize=8,
                color=RUST, arrowprops={"arrowstyle": "->", "color": RUST, "lw": .8})
    ax.set(title="（b）归一化差分与门限", xlabel="延迟（采样点）",
           ylabel="归一化差分", yscale="log", ylim=(1e-3, 3))
    ax.set_yticks([1e-3, 1e-2, 1e-1, 1])
    ax.set_yticklabels(["0.001", "0.01", "0.1", "1"])
    ax.legend(frameon=False, fontsize=8, loc="upper right")

    ax = fig.add_subplot(grid[0, 2])
    lags = np.arange(33, 38)
    values = yin["difference"][np.isin(yin["lag"], lags)]
    ax.plot(lags, values, "o", color=BLUE, ms=5, label="原始差分")
    tau = int(round(measured["period_samples"]))
    a, b, c = yin["difference"][tau - 1:tau + 2]
    fit_x = np.linspace(34, 38, 100)
    coeff = np.polyfit([tau - 1, tau, tau + 1], [a, b, c], 2)
    ax.plot(fit_x, np.polyval(coeff, fit_x), color=RUST, lw=1.3,
            label="抛物线拟合")
    ax.axvline(measured["period_samples"], color=GREY, ls=":", lw=1.0)
    ax.annotate(f"$\\tau+\\delta$={measured['period_samples']:.3f} 点\n"
                f"$\\hat f$={measured['hz']:.2f} Hz",
                xy=(measured["period_samples"], 0.0), xytext=(.05, .72),
                textcoords="axes fraction", fontsize=8, color=RUST,
                arrowprops={"arrowstyle": "->", "color": RUST, "lw": .8})
    ax.set(title="（c）谷底附近的插值", xlabel="延迟（采样点）",
           ylabel="平方差之和（FS²）", xlim=(34, 38))
    ax.legend(frameon=True, framealpha=.88, edgecolor="none", fontsize=7,
              loc="upper right")
    for ax in fig.axes:
        ax.grid(axis="y", alpha=.18)
    fig.savefig(HERE / "a4-period.pdf")
    plt.close(fig)


def note_name(midi):
    names = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
    return f"{names[int(midi) % 12]}{int(midi) // 12 - 1}"


def plot_low_detail():
    with wave.open(str(HERE.parent / "data" / "low_piano_down.wav"), "rb") as wav:
        pcm = np.frombuffer(wav.readframes(wav.getnframes()), "<i2").astype(float) / 32768
    rows = np.genfromtxt(HERE.parent / "data" / "low-note-frames.csv",
                         delimiter=",", names=True, dtype=None, encoding="utf-8")
    down = rows[rows["direction"] == "down"]

    fig = plt.figure(figsize=(11.4, 5.2), layout="constrained")
    grid = fig.add_gridspec(2, 2, height_ratios=(1.0, .9), hspace=.52, wspace=.28)

    end = 672 * RATE // 1000
    lag = 91
    raw = [pcm[end - 512:end], pcm[end - lag - 512:end - lag]]
    grouped = []
    for signal in raw:
        y = signal.reshape(-1, 8).mean(axis=1)
        grouped.append(y - y.mean())
    raw = [y - y.mean() for y in raw]

    for column, traces, title, ylabel in (
            (0, raw, "（a）复核窗内的原始波形", "去均值振幅（FS）"),
            (1, grouped, "（b）8 点分组后的波形", "去均值振幅（‰ FS）")):
        ax = fig.add_subplot(grid[0, column])
        scale = 1 if column == 0 else 1000
        width = 1 if column == 0 else 8
        offset = 0 if column == 0 else 3.5
        x = (np.arange(len(traces[0])) * width + offset) / RATE * 1000
        ax.plot(x, traces[0] * scale, color=BLUE, lw=1.5, label="当前信号")
        ax.plot(x, traces[1] * scale, color=RUST, lw=1.1, ls="--",
                label=f"延迟 {lag} 点")
        ax.set(title=title, xlabel="相对复核窗起点的时间（ms）", ylabel=ylabel,
               xlim=(0, 32))
        ax.legend(frameon=True, framealpha=.88, edgecolor="none", fontsize=7,
                  loc="upper right")
        ax.grid(axis="y", alpha=.18)

    ax = fig.add_subplot(grid[1, :])
    for revision, label, color, marker in (("cfb5844", "基线版", RUST, "s"),
                                            ("c7f5248", "复核版", BLUE, "o")):
        candidates = down[(down["revision"] == revision) & (down["raw_midi"] == 53)]
        ax.plot(candidates["end_ms"], candidates["score"], marker=marker, lw=1.8,
                color=color, label=label)
    ax.axhline(.90, color="#566470", ls=":", lw=1.2, label="新音确认门限 0.90")
    ax.set(title="（c）F3 候选音的逐帧得分", xlabel="分析帧结束时刻（ms）",
           ylabel="候选音得分", xticks=[656, 672, 688, 704], ylim=(.83, 1.0))
    ax.legend(frameon=False, ncol=3, fontsize=8, loc="lower right")
    ax.grid(axis="y", alpha=.18)
    fig.savefig(HERE / "low-note-detail.pdf")
    plt.close(fig)


def plot_reattack():
    capture = data("a2-pcm-capture.csv")
    env = data("a2-envelope.csv")
    frames = data("a2-frames.csv")
    events = data("a2-events.csv")
    fig = plt.figure(figsize=(9.2, 4.4), layout="constrained")
    grid = fig.add_gridspec(3, 1, height_ratios=(1.0, .9, 1.0), hspace=.12)

    ax = fig.add_subplot(grid[0])
    ax.plot(capture["sample"] / RATE, capture["normalized"], color=GREY, lw=.55)
    for event in events:
        ax.axvline(event["sample"] / RATE, color=RUST, ls="--", lw=1.1)
    ax.set(ylabel="归一化振幅（FS）", xlim=(0, 3))
    ax.tick_params(labelbottom=False)

    ax = fig.add_subplot(grid[1], sharex=ax)
    ax.plot(env["sample"] / RATE, env["rms"], color=BLUE, lw=1.0)
    ax.axhline(5.6234e-4, color=RUST, ls=":", lw=1.0, label="静音门限")
    ax.set(ylabel="短时 RMS（FS）", yscale="log", ylim=(2e-4, .04))
    ax.set_yticks([2e-4, 1e-3, 1e-2, 4e-2])
    ax.set_yticklabels(["0.0002", "0.001", "0.01", "0.04"])
    ax.legend(frameon=False, fontsize=8, loc="upper right")
    ax.tick_params(labelbottom=False)

    ax = fig.add_subplot(grid[2], sharex=ax)
    valid = frames["raw_hz"] > 0
    ax.scatter(frames["sample"][valid] / RATE, frames["raw_hz"][valid], s=8,
               color="#69777c", label="候选频率")
    confirmed = frames["state"] == 2
    ax.scatter(frames["sample"][confirmed] / RATE, frames["tracked_hz"][confirmed],
               color=BLUE, s=12, marker="x", label="确认频率")
    for i, event in enumerate(events):
        ax.axvline(event["sample"] / RATE, color=RUST, ls="--", lw=1.1,
                   label="C4 演奏事件" if i == 0 else None)
    ax.set(xlabel="相对采集起点的时间（s）", ylabel="频率（Hz）", xlim=(0, 3))
    ax.legend(loc="lower left", ncol=3, frameon=False, fontsize=8)
    fig.savefig(HERE / "c4-reattack.pdf")
    plt.close(fig)


if __name__ == "__main__":
    plot_lag_comparison()
    plot_capture()
    plot_windows()
    plot_period()
    plot_low_detail()
    plot_reattack()
