"""Recompute metrics and figures in a new directory, retaining original raw runs."""
import argparse
import csv
import json
from pathlib import Path
import shutil
from run import metrics
from classification import aggregate

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("run",type=Path)
    args=parser.parse_args()
    src=args.run
    meta=json.loads((src/"metadata.json").read_text())
    dest=src.with_name(src.name+"-analysis")
    dest.mkdir(exist_ok=False)
    meta["source_run"]=str(src)
    (dest/"metadata.json").write_text(json.dumps(meta,indent=2))
    rows=[]
    for trial in sorted(src.iterdir()):
        if not trial.is_dir() or not (trial/"fixture.json").exists():
            continue
        case=json.loads((trial/"fixture.json").read_text())
        dst=dest/trial.name
        dst.mkdir()
        figs=dst/"figures";figs.mkdir()
        for name in ("fixture.json","wav_sha256.txt","serial.log","serial-timed.log"):
            if (trial/name).exists():
                shutil.copyfile(trial/name,dst/name)
        row=dict(case=case["name"],repeat=int(trial.name.rsplit("-",1)[-1]))
        try:
            output=(dst/"serial.log").read_text(errors="replace")
            row.update(metrics(case,output,dst,figs,meta["backend"]))
        except Exception as e:
            row["error"]=str(e)
        (dst/"metrics.json").write_text(json.dumps(row,indent=2))
        rows.append(row)
    keys=list(dict.fromkeys(k for row in rows for k in row))
    with (dest/"metrics.csv").open("w",newline="") as f:
        w=csv.DictWriter(f,fieldnames=keys);w.writeheader();w.writerows(rows)
    aggregate(dest)
    print(dest)
if __name__=="__main__":
    main()
