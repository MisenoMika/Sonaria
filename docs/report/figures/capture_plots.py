"""Render board capture figures using the (sample-indexed) CSVs in this report."""
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

HERE = Path(__file__).resolve().parent
RATE = 16000
BLUE, RUST = "#176878", "#a24b2c"
plt.rcParams.update({"font.family": ["Times New Roman", "SimSun"], "pdf.fonttype": 42,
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


def plot_period():
    frame = data("a1-pcm-frame.csv")
    yin = data("a1-yin.csv")
    measured = np.atleast_1d(data("a1-frame.csv"))[0]
    fig, axes = plt.subplots(1, 3, figsize=(10.4, 2.6), layout="constrained")
    start = int(measured["start_sample"])
    excerpt = frame[:192]
    axes[0].plot((excerpt["sample"] - start) / 16, excerpt["normalized"], c=BLUE)
    axes[0].set(xlabel="帧内时间（ms）", ylabel="归一化振幅（FS）", title="（a）A4 波形（前 12 ms）")
    pcm_scale = axes[0].secondary_yaxis("right", functions=(lambda fs: fs * 2**23 / 1000,
                                                           lambda k: k * 1000 / 2**23))
    pcm_scale.set_ylabel("PCM24（千计数）")
    axes[1].plot(yin["lag"], yin["difference"], c=BLUE)
    axes[1].set(xlabel="延迟（采样点）", ylabel="平方差之和（FS²）", title="（b）原始差分函数")
    tau = int(round(measured["period_samples"]))
    a, b, c = yin["difference"][tau - 1:tau + 2]
    dx = measured["period_samples"] - tau
    valley = b + (c - a) * dx / 2 + (a - 2 * b + c) * dx**2 / 2
    axes[1].plot(tau + dx, valley, "o", color=RUST, ms=4)
    axes[1].annotate(f"插值周期 {tau+dx:.3f} 点", (tau + dx, valley),
                     xytext=(.32, .32), textcoords="axes fraction", fontsize=8,
                     arrowprops={"arrowstyle": "->", "color": RUST})
    axes[2].plot(yin["lag"], yin["cmnd"], c=BLUE)
    axes[2].axhline(.15, c=RUST, ls="--", label="门限 0.15")
    axes[2].plot(36, yin["cmnd"][yin["lag"] == 36], "o", color=RUST)
    axes[2].set(xlabel="延迟（采样点）", ylabel="归一化差分", title="（c）累积均值归一化差分函数")
    axes[2].legend(frameon=False)
    for ax in axes:
        ax.grid(axis="y", alpha=.18)
    fig.savefig(HERE / "a4-period.pdf")
    plt.close(fig)


def plot_reattack():
    env = data("a2-envelope.csv")
    frames = data("a2-frames.csv")
    events = data("a2-events.csv")
    fig, axes = plt.subplots(2, 1, figsize=(9, 2.85), sharex=True, layout="constrained")
    axes[0].plot(env["sample"] / RATE, env["rms"], color=BLUE, lw=1.15)
    axes[0].set_ylabel("短时 RMS（FS）")
    valid = frames["raw_hz"] > 0
    axes[1].scatter(frames["sample"][valid] / RATE, frames["raw_hz"][valid], s=9,
                    color="#69777c", label="候选频率")
    confirmed = frames["state"] == 2
    axes[1].scatter(frames["sample"][confirmed] / RATE, frames["tracked_hz"][confirmed],
                    color=BLUE, s=13, marker="x", label="确认频率")
    for i, event in enumerate(events):
        for ax in axes:
            ax.axvline(event["sample"] / RATE, color=RUST, ls="--", lw=1.2,
                       label="C4 演奏事件" if ax is axes[1] and i == 0 else None)
    axes[1].set(xlabel="相对采集起点的时间（s）", ylabel="频率（Hz）", xlim=(0, 3))
    axes[1].legend(loc="lower left", ncol=3, frameon=False, fontsize=8)
    fig.savefig(HERE / "c4-reattack.pdf")
    plt.close(fig)


if __name__ == "__main__":
    plot_lag_comparison()
    plot_period()
    plot_reattack()
