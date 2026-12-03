"""Single-decision note classification and batch confusion matrices."""
import csv
import json

import numpy as np

RATE = 16000
NOTES = list(range(40, 96))
LABELS = [f"{'C C# D D# E F F# G G# A A# B'.split()[n % 12]}{n // 12 - 1}"
          for n in NOTES] + ["Other", "None"]
HEADER = ["reference_midi", "decision_sample", "frame_sample", "output_midi",
          "tracking_state", "prediction"]


def decisions(case, frames, offset):
    """Select the first available frame at/after a fixed time, regardless of truth."""
    rows = []
    for note in case["notes"]:
        target = note["start"] + offset + round(case["decision_ms"] * RATE / 1000)
        eligible = frames[(frames[:, 0] >= target) &
                          (frames[:, 0] < target + 256) &
                          (frames[:, 0] <= note["end"] + offset)]
        if not len(eligible):
            raise ValueError(f"missing decision-frame telemetry at sample {target}")
        sample, midi, state = map(int, eligible[0, :3])
        if state != 2 or midi < 0:
            prediction = "None"
        elif midi not in NOTES:
            prediction = "Other"
        else:
            prediction = LABELS[NOTES.index(midi)]
        rows.append([note["midi"], target, sample, midi, state, prediction])
    return rows


def write_csv(path, header, rows):
    with path.open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(header)
        writer.writerows(rows)


def aggregate(run):
    """Only aggregate successfully measured trials, and disclose missing runs."""
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    groups = {}
    for trial in sorted(run.iterdir()):
        fixture = trial / "fixture.json"
        if not fixture.is_file():
            continue
        case = json.loads(fixture.read_text())
        if not case.get("classification"):
            continue
        group = groups.setdefault(case["timbre"], {"matrix": np.zeros((len(NOTES), len(LABELS)), dtype=int),
                                                   "records": [], "failed": [], "expected": 0})
        group["expected"] += 1
        metrics = json.loads((trial / "metrics.json").read_text())
        if "error" in metrics or not (trial / "classification.csv").is_file():
            group["failed"].append({"trial": trial.name,
                                    "error": metrics.get("error", "missing classification.csv")})
            continue
        with (trial / "classification.csv").open() as f:
            rows = list(csv.DictReader(f))
        if sorted(int(row["reference_midi"]) for row in rows) != NOTES:
            raise ValueError(f"incomplete or duplicate reference classes in {trial}")
        for row in rows:
            group["matrix"][NOTES.index(int(row["reference_midi"])),
                            LABELS.index(row["prediction"])] += 1
            group["records"].append([trial.name, *[row[k] for k in HEADER]])
    if not groups:
        return
    backend = json.loads((run / "metadata.json").read_text())["backend"]
    output = run / "confusion"
    output.mkdir(exist_ok=True)
    plt.rcParams.update({"font.family": "Source Han Sans CN", "pdf.fonttype": 42,
                         "font.size": 9})
    fig, axes = plt.subplots(1, len(groups), figsize=(5 * len(groups), 5.2), squeeze=False)
    fig.subplots_adjust(left=0.08, right=0.88, top=0.88, bottom=0.20, wspace=0.23)
    summary = {}
    for ax, (timbre, group) in zip(axes[0], sorted(groups.items(), reverse=True)):
        matrix = group["matrix"]
        totals = matrix.sum(axis=1)
        correct = matrix.diagonal()
        count = int(totals.sum())
        accuracy = 100 * int(correct.sum()) / count if count else None
        wrong = count - int(correct.sum()) - int(matrix[:, -1].sum())
        summary[timbre] = dict(backend=backend, attempts=group["expected"],
                               valid_runs=group["expected"] - len(group["failed"]),
                               failed_runs=group["failed"], correct=int(correct.sum()),
                               total=count, wrong=wrong,
                               unconfirmed=int(matrix[:, -1].sum()), accuracy_percent=accuracy)
        write_csv(output / f"{timbre}-counts.csv", ["reference", *LABELS],
                  [[label, *row] for label, row in zip(LABELS, matrix)])
        write_csv(output / f"{timbre}-per-note.csv",
                  ["reference", "correct", "total", "accuracy_percent"],
                  [[label, int(hit), int(total), 100 * hit / total if total else ""]
                   for label, hit, total in zip(LABELS, correct, totals)])
        write_csv(output / f"{timbre}-trials.csv", ["trial", *HEADER], group["records"])
        percentages = np.divide(matrix * 100., totals[:, None],
                                out=np.full(matrix.shape, np.nan), where=totals[:, None] != 0)
        write_csv(output / f"{timbre}-percent.csv", ["reference", *LABELS],
                  [[label, *row] for label, row in zip(LABELS, percentages)])
        # Give the two non-note outcomes enough space for separate axis labels.
        note_edges = np.arange(len(NOTES) + 1) - 0.5
        outcome_width = 3
        x_edges = np.append(note_edges, note_edges[-1] + outcome_width * np.arange(1, 3))
        im = ax.pcolormesh(x_edges, note_edges, percentages, cmap="Blues",
                           vmin=0, vmax=100, rasterized=True)
        ax.set_aspect("equal")
        ax.set_ylim(note_edges[-1], note_edges[0])
        ticks = [0, *[i for i, n in enumerate(NOTES) if n % 12 == 0], len(NOTES) - 1]
        outcome_centers = note_edges[-1] + outcome_width * np.array([0.5, 1.5])
        ax.set_xticks([*ticks, *outcome_centers], [LABELS[i] for i in ticks] + ["域外", "未确认"],
                      rotation=90, fontsize=7)
        ax.set_yticks(ticks, [LABELS[i] for i in ticks])
        title = {"sine": "正弦信号", "piano": "采样钢琴"}.get(timbre, timbre)
        result = f"{int(correct.sum())}/{count}（{accuracy:.2f}%）" if count else "无有效数据"
        ax.set(xlabel="识别音名", ylabel="参考音名",
               title=f"{title}：{result}\n有效轮次 {summary[timbre]['valid_runs']}/{group['expected']}")
        ax.axvline(55.5, color="#777777", linewidth=0.7)
    fig.suptitle("板端声学回放" if backend == "board" else "主机数字回放")
    fig.colorbar(im, cax=fig.add_axes([0.91, 0.25, 0.018, 0.59]), label="行内比例（%）")
    fig.savefig(output / "note-confusion.pdf", dpi=240)
    plt.close(fig)
    (output / "summary.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False))
    return summary
