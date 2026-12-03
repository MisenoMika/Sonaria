"""Measure isolated-note classification with the current live C engine."""
import argparse
import csv
import math
from pathlib import Path
import random
import struct
import subprocess
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests"))
from piano_samples import GrandPiano

RATE = 16000
NOTES = list(range(40, 96))
TRIALS = 10
LABELS = [f"{'C C# D D# E F F# G G# A A# B'.split()[n % 12]}{n // 12 - 1}"
          for n in NOTES] + ["Other", "None"]


def measure(executable, piano, timbre):
    matrix = np.zeros((len(NOTES), len(LABELS)), dtype=int)
    records = []
    rng = random.Random(42)
    count = RATE * 300 // 1000
    start = RATE * 192 // 1000
    decision = start + RATE * 256 // 1000
    for row, midi in enumerate(NOTES):
        hz = 440 * 2 ** ((midi - 69) / 12)
        for trial in range(TRIALS):
            gain = 0.5 + trial / 9 * 0.5
            phase = 2 * math.pi * trial / TRIALS
            if timbre == "piano":
                samples = struct.unpack(f"<{count}h", piano.note(midi, count))
            else:
                samples = [16384 * math.sin(2 * math.pi * hz * i / RATE + phase)
                           * min(1, i / 32, (count - 1 - i) / 64)
                           for i in range(count)]
            audio = bytes(start * 2) + struct.pack(
                f"<{count}h", *(round(gain * s + rng.uniform(-300, 300)) for s in samples))
            output = subprocess.check_output([str(executable)], input=audio).decode()
            frames = [tuple(map(int, line.split())) for line in output.splitlines()]
            _, predicted, state = next(frame for frame in frames if frame[0] == decision)
            col = (NOTES.index(predicted) if predicted in NOTES else len(NOTES)
                   ) if state == 2 and predicted >= 0 else len(NOTES) + 1
            matrix[row, col] += 1
            records.append([timbre, midi, trial + 1, gain, phase if timbre == "sine" else "",
                            predicted, state, LABELS[col]])
    return matrix, records


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    report = ROOT / "experiments/results/host-isolated-confusion"
    (report / "data").mkdir(parents=True, exist_ok=True)
    (report / "figures").mkdir(exist_ok=True)
    piano = GrandPiano()
    plt.rcParams.update({"font.family": "Source Han Sans CN", "pdf.fonttype": 42,
                         "font.size": 9})
    fig, axes = plt.subplots(1, 2, figsize=(10, 5.2))
    fig.subplots_adjust(left=0.08, right=0.88, top=0.90, bottom=0.20, wspace=0.23)
    records = []
    for ax, timbre, title in zip(axes, ("sine", "piano"), ("正弦信号", "采样钢琴")):
        matrix, rows = measure(args.executable.resolve(), piano, timbre)
        records.extend(rows)
        correct = int(np.trace(matrix[:, :len(NOTES)]))
        total = matrix.sum()
        print(timbre, correct, total, "other", matrix[:, -2].sum(),
              "none", matrix[:, -1].sum(), "perfect", sum(matrix[i, i] == TRIALS
                                                           for i in range(len(NOTES))))
        for i, j in zip(*np.nonzero(matrix)):
            if i != j:
                print(LABELS[i], LABELS[j], matrix[i, j])
        with (report / "data" / f"note-confusion-{timbre}.csv").open("w") as f:
            writer = csv.writer(f)
            writer.writerow(["reference"] + LABELS)
            writer.writerows([label, *row] for label, row in zip(LABELS, matrix))
        im = ax.imshow(matrix * 100 / TRIALS, cmap="Blues", vmin=0, vmax=100,
                       interpolation="nearest", aspect="equal")
        ticks = [0, *[i for i, note in enumerate(NOTES) if note % 12 == 0], 55]
        ax.set_xticks(ticks[:-1] + [55, 56.5],
                      [LABELS[i] for i in ticks[:-1]] + ["B6", "域外/未确认"],
                      rotation=90, fontsize=7)
        ax.set_yticks(ticks, [LABELS[i] for i in ticks])
        ax.set(xlabel="识别音名", ylabel="参考音名",
               title=f"{title}：{correct}/{total}（{100 * correct / total:.1f}%）")
        ax.axvline(55.5, color="#777777", linewidth=0.7)
    fig.colorbar(im, cax=fig.add_axes([0.91, 0.25, 0.018, 0.59]),
                 label="行内比例（%）")
    fig.savefig(report / "figures" / "note-confusion.pdf")
    with (report / "data" / "note-confusion-trials.csv").open("w") as f:
        writer = csv.writer(f)
        writer.writerow(["timbre", "reference_midi", "trial", "gain", "phase_rad",
                         "output_midi", "tracking_state", "prediction"])
        writer.writerows(records)


if __name__ == "__main__":
    main()
