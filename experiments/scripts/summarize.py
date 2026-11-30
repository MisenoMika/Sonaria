"""Aggregate runs of the same backend without treating host replay as acoustic evidence."""
import argparse
import csv
import json
from collections import defaultdict
from pathlib import Path
import statistics

import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run",type=Path)
    args=parser.parse_args()
    groups=defaultdict(list)
    for file in sorted(args.run.glob("*/metrics.json")):
        row=json.loads(file.read_text())
        groups[row["case"]].append(row)
    rows=[]
    for case, records in sorted(groups.items()):
        valid=[r for r in records if "error" not in r]
        hits=sum(r.get("hits",0) for r in valid)
        total=sum(r.get("total",0) for r in valid if "hits" in r)
        errors=[r["mae_cents"] for r in valid if r.get("mae_cents") is not None]
        worst=[r["max_abs_cents"] for r in valid if r.get("max_abs_cents") is not None]
        delays=[r["median_delay_ms"] for r in valid if r.get("median_delay_ms") is not None]
        rows.append(dict(case=case,trials=len(records),valid=len(valid),failed=len(records)-len(valid),
                         hits=hits if total else "",total=total if total else "",hit_rate=hits/total if total else "",
                         trial_mean_mae_cents=statistics.mean(errors) if errors else "",
                         max_abs_cents=max(worst) if worst else "",
                         median_of_trial_medians_ms=statistics.median(delays) if delays else "",
                         matches_reference=sum(r.get("matches_reference",False) for r in valid)))
    if not rows:
        parser.error("no completed trial records")
    with (args.run/"summary.csv").open("w",newline="") as f:
        writer=csv.DictWriter(f,fieldnames=rows[0])
        writer.writeheader();writer.writerows(rows)
    chosen=[r for r in rows if r["case"].startswith("C_") and r["hit_rate"]!=""]
    if chosen:
        chosen.sort(key=lambda r:int(r["case"][2:]))
        x=[int(r["case"][2:]) for r in chosen]
        fig,ax=plt.subplots(figsize=(6,3.5))
        ax.plot(x,[r["hit_rate"]*100 for r in chosen],"o-")
        ax.set(xlabel="Note length (ms)",ylabel="Hit rate (%)",ylim=(0,105))
        ax.grid(alpha=.25);fig.tight_layout()
        for ext in ("svg","pdf"):
            fig.savefig(args.run/("speed_summary."+ext))
        plt.close(fig)
    print(args.run/"summary.csv")
if __name__=="__main__":
    main()
