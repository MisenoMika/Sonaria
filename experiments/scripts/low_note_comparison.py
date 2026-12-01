"""Recreate the paired replay CSV and the F3 figure from the two committed INMP441 WAVs."""
import csv
import subprocess
import tempfile
import wave
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "docs/figures"
BEFORE, AFTER = "cfb5844", "c7f5248"
RATE, FRAME, HOP = 16000, 1024, 256
BLUE, ORANGE, INK = "#126678", "#ac492d", "#243242"

# Supply the same overlapping frames as practice_engine_live_sample. The
# detector, note mapper and tracker (including its state) come from each revision.
DRIVER = r"""
#include "pitch_tracker.h"
#include <math.h>
#include <stdio.h>

int main(void)
{
    pitch_tracker_t tracker = {0};
    float frame[PITCH_FRAME_SIZE];
    while (fread(frame, sizeof(float), PITCH_FRAME_SIZE, stdin) == PITCH_FRAME_SIZE) {
        tuner_result_t r = pitch_track_live(&tracker, frame);
        note_result_t note;
        int lag = r.raw.status == PITCH_VALID ? lroundf(PITCH_SAMPLE_RATE / r.raw.frequency_hz) : 0;
        int raw_midi = lag && frequency_to_note(r.raw.frequency_hz, &note) ? note.midi : -1;
        printf("%d %.8f %d %.8f %.8f %s %d\n", raw_midi, r.raw.frequency_hz, lag,
               lag ? tracker.detector.normalized[lag] : 0, r.raw.confidence,
               pitch_tracking_name(r.tracking), r.tracking == TRACK_CONFIRMED ? r.note.midi : -1);
    }
    return ferror(stdin) ? 1 : 0;
}
"""


def build_replay(rev, tmp):
    names = ("pitch_tracker", "pitch_detector", "note_mapper")
    for name in names:
        for suffix in (f"{name}.c", f"include/{name}.h"):
            source = f"{rev}:components/pitch_analysis/{suffix}"
            (tmp / Path(suffix).name).write_bytes(subprocess.check_output(["git", "show", source], cwd=ROOT))
    (tmp / "replay.c").write_text(DRIVER)
    subprocess.run(["cc", "-std=c11", "-O2", "replay.c", *(f"{n}.c" for n in names),
                    "-lm", "-o", rev], cwd=tmp, check=True)
    return tmp / rev


def load_recording(direction):
    with wave.open(str(ROOT / f"tests/fixtures/low_piano_{direction}.wav"), "rb") as wav:
        assert (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) == (RATE, 1, 2)
        return np.frombuffer(wav.readframes(wav.getnframes()), "<i2").astype(np.float32) / 32768


def replay(exe, direction, pcm):
    frames = np.lib.stride_tricks.sliding_window_view(pcm, FRAME)[::HOP]
    output = subprocess.check_output([exe], input=frames.tobytes()).decode().splitlines()
    assert len(output) == len(frames)
    for i, line in enumerate(output):
        midi, hz, lag, cmnd, score, state, confirmed = line.split()
        valid = int(midi) >= 0
        end = FRAME + i * HOP
        yield dict(revision=exe.name, direction=direction, end_sample=end, end_ms=end * 1000 // RATE,
                   raw_midi=int(midi) if valid else None, raw_hz=float(hz) if valid else None,
                   lag=int(lag) if valid else None, cmnd=float(cmnd) if valid else None,
                   score=float(score) if valid else None, state=state,
                   confirmed_midi=int(confirmed) if int(confirmed) >= 0 else None)


def events(rows):
    last = None
    for row in rows:
        note = row["confirmed_midi"]
        if note is not None and note != last:
            yield row
            last = note


def note_name(midi):
    names = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")
    return f"{names[midi % 12]}{midi // 12 - 1}"


def plot(pcm, rows):
    plt.rcParams.update({"font.sans-serif": ["Source Han Sans CN", "Noto Sans CJK SC",
                                              "WenQuanYi Zen Hei", "DejaVu Sans"],
                         "font.size": 10, "text.color": INK, "axes.labelcolor": INK,
                         "xtick.color": INK, "ytick.color": INK,
                         "axes.spines.top": False, "axes.spines.right": False})
    fig = plt.figure(figsize=(11.6, 7.5))
    layout = fig.add_gridspec(2, 2, left=.105, right=.97, top=.855, bottom=.09,
                              height_ratios=[1, 1.05], hspace=.60, wspace=.42)
    fig.text(.105, .95, "低音周期复核怎样找回 F3", fontsize=21, weight="bold")
    fig.text(.105, .902, "INMP441 实录  ·  16 kHz  ·  每音 150 ms  ·  同一段 PCM 分别送入两个版本的 C 算法")
    top = layout[0, :].subgridspec(2, 1, height_ratios=[1.1, 1], hspace=.04)
    wave_ax = fig.add_subplot(top[0])
    ticks = fig.add_subplot(top[1], sharex=wave_ax)
    wave_ax.set_title("下行六音的原始波形与首次确认时刻", loc="left", weight="bold", pad=8)
    wave_ax.plot(np.arange(len(pcm)) * 1000 / RATE, pcm, color="#788693", lw=.55)
    wave_ax.set_ylabel("振幅 / 满量程")
    wave_ax.tick_params(bottom=False, labelbottom=False)
    wave_ax.spines["bottom"].set_visible(False)
    ticks.set(xlim=(0, len(pcm) * 1000 / RATE), ylim=(-.48, 1.72),
              yticks=[0, 1], yticklabels=["复核后", "原算法"], xlabel="距下行 WAV 起点（ms）")
    for ax in (wave_ax, ticks):
        ax.axvspan(640, 672, color=BLUE, alpha=.11, lw=0)
    down = {rev: [r for r in rows if r["revision"] == rev and r["direction"] == "down"]
            for rev in (BEFORE, AFTER)}
    for rev, y, color in ((BEFORE, 1, ORANGE), (AFTER, 0, BLUE)):
        ticks.axhline(y, color="#dae1e5", lw=.8)
        for r in events(down[rev]):
            ticks.scatter(r["end_ms"], y, c=color, s=35, zorder=3)
            ticks.annotate(note_name(r["confirmed_midi"]), (r["end_ms"], y),
                           xytext=(0, 6), textcoords="offset points", ha="center", color=color)

    scores = fig.add_subplot(layout[1, 0])
    scores.set_title("F3 候选的连续四帧", loc="left", weight="bold", pad=10)
    for rev, label, color, marker in ((BEFORE, "原算法", ORANGE, "s"), (AFTER, "复核后", BLUE, "o")):
        candidates = [r for r in down[rev] if r["raw_midi"] == 53]
        scores.plot([r["end_ms"] for r in candidates], [r["score"] for r in candidates],
                    marker=marker, lw=2.0, color=color, label=label)
    scores.axhline(.9, color="#566470", ls=":", label="新音确认门限 0.90")
    scores.set(xticks=[656, 672, 688, 704], ylim=(.83, 1.0), yticks=[.85, .9, .95, 1],
               xlabel="分析帧结束时刻（ms）", ylabel="交给跟踪器的得分")
    scores.legend(loc="lower right", frameon=False, fontsize=9)
    scores.grid(axis="y", alpha=.15)

    confirmed = next(r for r in events(down[AFTER]) if r["confirmed_midi"] == 53)
    end, lag = confirmed["end_sample"], confirmed["lag"]
    period = fig.add_subplot(layout[1, 1])
    period.set_title(f"确认 F3 的一帧：延迟 {lag} 点后比较波形", loc="left", weight="bold", pad=10)
    pair = []
    for delay, label, color, style in ((0, "当前信号", BLUE, "-"), (lag, "延迟一个周期", ORANGE, "--")):
        # The firmware uses 8-sample sums. Dividing both traces by 8 preserves
        # normalized periodicity and expresses the plotted amplitudes in PCM units.
        y = pcm[end - delay - 512:end - delay].astype(float).reshape(-1, 8).mean(axis=1)
        y -= y.mean()
        pair.append(y)
        period.plot((np.arange(len(y)) * 8 + 3.5) * 1000 / RATE, y * 1000,
                    color=color, ls=style, lw=1.7, label=label)
    a, b = pair
    periodicity = 2 * (a @ b) / (a @ a + b @ b)
    assert np.isclose(periodicity, confirmed["score"], atol=2e-6, rtol=0)
    period.legend(loc="upper right", frameon=False, ncol=2, fontsize=9)
    period.set(xlabel=f"距复核窗起点（ms）  ·  周期相似度 {periodicity:.3f}",
               ylabel="去均值振幅（‰ 满量程）", xlim=(0, 32), xticks=[0, 8, 16, 24, 32])
    period.margins(y=.25)
    period.grid(axis="y", alpha=.15)
    fig.savefig(OUT / "low-note-recheck.png", dpi=180)
    fig.savefig(OUT / "low-note-recheck.pdf")
    plt.close(fig)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    recordings = {direction: load_recording(direction) for direction in ("down", "up")}
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        for rev in (BEFORE, AFTER):
            exe = build_replay(rev, Path(tmp))
            for direction, pcm in recordings.items():
                segment = list(replay(exe, direction, pcm))
                print(rev, direction, *(note_name(r["confirmed_midi"]) for r in events(segment)))
                rows.extend(segment)
    with (OUT / "low-note-frames.csv").open("w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=rows[0], lineterminator="\n")
        writer.writeheader()
        writer.writerows(rows)
    plot(recordings["down"], rows)


if __name__ == "__main__":
    main()
