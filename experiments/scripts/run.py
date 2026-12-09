"""Run labeled WAVs through host C replay or the ESP32 acoustic path."""
import argparse
import csv
import datetime
import json
import math
import hashlib
import os
from pathlib import Path
import re
import statistics
import subprocess
import threading
import time
import wave

import numpy as np
from classification import aggregate, decisions, HEADER
os.environ.setdefault("MPLCONFIGDIR", "/tmp/sonaria-matplotlib")
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parents[2]
BASE = ROOT / "experiments"
RATE = 16000
HOST = ROOT / "build/host-experiments"


def save_csv(path, header, rows):
    with path.open("w", newline="") as f:
        w = csv.writer(f)
        w.writerow(header)
        w.writerows(rows)


def host_run(case, pcm):
    mode = case["mode"]
    if mode == "capture":
        cmd = ["simulate_capture"]
    elif mode == "live":
        cmd = ["simulate_live", "--trace"]
    elif mode == "demo":
        cmd = ["simulate_sweep", "mode demo " + case["direction"]]
    else:
        cmd = ["simulate_practice", case["score"]]
        pcm = (np.frombuffer(pcm, dtype="<i2").astype("<f4") / 32768).tobytes()
    return subprocess.check_output([str(HOST / cmd[0]), *cmd[1:]], input=pcm).decode()


def board_run(case, wav, args, log_path, audio_target):
    import serial
    lines = []
    closing = threading.Event()
    port = serial.Serial(port=None, baudrate=args.baud, timeout=.1)
    port.port = args.port
    port.dtr = False
    port.rts = False
    port.open()
    with port, log_path.open("w") as log:
        def receive():
            while not closing.is_set():
                line = port.readline().decode(errors="replace").strip()
                if line:
                    lines.append(line)
                    log.write(f"{time.monotonic():.6f} {line}\n")
                    log.flush()

        reader = threading.Thread(target=receive, daemon=True)
        reader.start()
        # USB-UART control-line transitions can reset ESP32 at open.
        time.sleep(1.5)
        def command(text, expected, timeout=5):
            start = len(lines)
            port.write((text+"\n").encode())
            deadline = time.monotonic()+timeout
            while time.monotonic() < deadline:
                if any(expected in line for line in lines[start:]):
                    return
                time.sleep(.02)
            raise TimeoutError(f"{text}: no reply {expected!r}")
        try:
            if case["mode"] == "capture":
                command("c", "CAPTURE BEGIN")
            else:
                command("debug off", "OK debug off")
                command("mode practice", "OK mode practice")
                command("debug on", "OK debug on")
                if case["mode"] == "practice":
                    command("stop", "OK stopped")
                    command("select "+case["score"], "OK selected")
                    command("start", "OK started")
                elif case["mode"] == "demo":
                    command("mode demo "+case["direction"], "OK mode demo")
                else:
                    command("mode live", "OK mode live")
            player = (["pw-play", "--target", audio_target, "--latency", "20ms", str(wav)]
                      if audio_target else ["aplay", "-q", str(wav)])
            with wave.open(str(wav), "rb") as source:
                seconds = source.getnframes() / source.getframerate()
            print(f"播放 {wav.name} → {audio_target or 'ALSA 默认输出'}，约 {seconds:.0f} 秒", flush=True)
            subprocess.run(player, check=True, timeout=120)
            if case["mode"] == "capture":
                deadline = time.monotonic()+180
                while not any("CAPTURE END" in line for line in lines):
                    if time.monotonic() > deadline:
                        raise TimeoutError("capture export incomplete")
                    time.sleep(.1)
            else:
                time.sleep(.8)
                command("debug off", "OK debug off")
        finally:
            closing.set()
            reader.join(timeout=2)
    return "\n".join(lines)


def figure(path, name, x, series, xlabel, ylabel):
    fig, ax = plt.subplots(figsize=(8,3.2))
    for label, y in series.items():
        ax.plot(x, y, label=label, linewidth=1)
    ax.set(xlabel=xlabel, ylabel=ylabel)
    ax.grid(alpha=.25)
    ax.legend(loc="best")
    fig.tight_layout()
    for ext in ("svg","pdf"):
        fig.savefig(path / (name+"."+ext))
    plt.close(fig)


def capture_metrics(lines, dst, figs):
    formats = {
        "PCM": ["sample","pcm24","normalized"],
        "YIN": ["lag","difference","cmnd"],
        "YIN_FRAME": ["start_sample","hz","period_samples","confidence"],
        "ENV": ["sample","rms","attack_sample","attack_pending"],
        "FRAME": ["sample","raw_hz","tracked_hz","state","midi","rms"],
        "EVENT": ["sample","midi","feedback"],
    }
    tables = {k: [] for k in formats}
    for line in lines.splitlines():
        fields = line.split(",")
        if fields[0] in tables:
            tables[fields[0]].append([float(v) for v in fields[1:]])
    for key, rows in tables.items():
        save_csv(dst/(key.lower()+".csv"), formats[key], rows)
    pcm = np.asarray(tables["PCM"])
    if not len(pcm):
        raise ValueError("no PCM rows")
    if len(pcm) != (48000 if "CAPTURE DATA" in lines else len(pcm)):
        raise ValueError("board PCM count differs from expected 48000 samples")
    if not np.array_equal(pcm[:,0], np.arange(len(pcm))):
        raise ValueError("PCM sample indices discontinuous")
    start = int(tables["YIN_FRAME"][0][0]) if tables["YIN_FRAME"] else 0
    chunk = pcm[start:start+1024]
    figure(figs, "waveform", chunk[:,0]/RATE, {"normalized":chunk[:,2]}, "Time (s)", "Amplitude / FS")
    figure(figs, "pcm24", chunk[:,0]/RATE, {"PCM24":chunk[:,1]}, "Time (s)", "PCM24 integer")
    yin = np.asarray(tables["YIN"])
    if len(yin):
        figure(figs, "yin_difference", yin[:,0], {"difference":yin[:,1]}, "Lag (samples)", "Squared difference")
        figure(figs, "yin_cmnd", yin[:,0], {"CMND":yin[:,2], "threshold":np.full(len(yin),.15)}, "Lag (samples)", "Normalized difference")
    env = np.asarray(tables["ENV"])
    if len(env):
        fig, ax = plt.subplots(figsize=(8,3.2))
        ax.plot(env[:,0]/RATE,env[:,1],label="RMS")
        attacks = np.unique(env[env[:,2]>0,2])
        for i,t in enumerate(attacks):
            ax.axvline(t/RATE,color="orange",alpha=.7,label="attack" if i==0 else None)
        for i,event in enumerate(tables["EVENT"]):
            ax.axvline(event[0]/RATE,color="green",linestyle="--",label="note event" if i==0 else None)
        ax.set(xlabel="Time (s)",ylabel="Amplitude / FS")
        ax.legend();fig.tight_layout()
        for ext in ("svg","pdf"):
            fig.savefig(figs/("envelope."+ext))
        plt.close(fig)
    frames = np.asarray(tables["FRAME"])
    if len(frames):
        figure(figs, "tracking", frames[:,0]/RATE, {"raw":frames[:,1], "tracked":frames[:,2]}, "Time (s)", "Frequency (Hz)")
    if not tables["YIN_FRAME"] or len(yin)<3:
        return dict(samples=len(pcm),yin_frequency=None,events=len(tables["EVENT"]))
    trough = min(range(1,len(yin)-1),key=lambda i: yin[i,2])
    integer_period = int(yin[trough,0])
    return dict(samples=len(pcm), yin_frequency=tables["YIN_FRAME"][0][1],
                integer_period=integer_period, interpolated_period=tables["YIN_FRAME"][0][2],
                events=len(tables["EVENT"]))


def live_metrics(case, lines, dst, figs, backend):
    rows = []
    for line in lines.splitlines():
        if line.startswith("TRACE "):
            fields = line.split()[1:]
            if len(fields) == 6:
                rows.append([float(x) for x in fields])
    save_csv(dst/"frames.csv", ["sample","midi","state","hz","rms","compute_us"], rows)
    if not rows:
        raise ValueError("no TRACE frames")
    frames = np.asarray(rows)
    # Host index is exact. Board onset is estimated from the first rising RMS frame.
    # Do not label the estimate as end-to-end or sample-exact latency.
    offset = 0
    if backend == "board":
        blocks = np.asarray([[float(a),float(b)] for a,b in re.findall(r"^BLOCK (\d+) ([\d.]+)$",lines,re.M)])
        if blocks.size == 0:
            raise ValueError("no acoustic block envelope telemetry")
        save_csv(dst/"blocks.csv", ["end_sample","rms"], blocks)
        # The mode ACK precedes playback launch. Use receipt timestamps only
        # to narrow the possible onset range, then correlate sampled RMS
        # against the known input envelope. They are not acoustic timestamps.
        log = (dst/"serial-timed.log").read_text(errors="replace")
        ack = re.findall(r"^(\d+\.\d+) OK mode live$",log,re.M)
        timing = re.findall(r"^(\d+\.\d+) BLOCK (\d+) ([\d.]+)$",log,re.M)
        if not ack or not timing:
            raise ValueError("missing playback alignment timing records")
        timed = np.asarray([[float(v) for v in t] for t in timing])
        clock = float(ack[-1])
        nominal = clock + case["notes"][0]["start"]/RATE
        idx = int(np.argmin(abs(timed[:,0]-nominal)))
        rough_start = int(timed[idx,1])
        with wave.open(str(BASE/"fixtures"/(case["name"]+".wav")),"rb") as wav:
            ref_pcm = np.frombuffer(wav.readframes(wav.getnframes()),dtype="<i2").astype(float)
        ref_end = np.arange(256,len(ref_pcm)+1,256)
        ref_energy = np.sqrt(np.mean(ref_pcm[:len(ref_end)*256].reshape(-1,256)**2,axis=1))
        ref_energy /= max(float(np.max(ref_energy)),1)
        # Offset candidates are constrained by the ACK and known lead silence.
        # A 16 ms block resolution cannot prove sub-block onset accuracy.
        first = case["notes"][0]["start"]
        candidates = np.arange(rough_start-first-2048,rough_start-first+8192,128)
        values = []
        for candidate in candidates:
            observed = np.interp(ref_end+candidate,blocks[:,0],blocks[:,1],left=np.nan,right=np.nan)
            valid = np.isfinite(observed)
            if np.count_nonzero(valid) < len(ref_end)*.8 or np.std(observed[valid]) < 1e-8:
                values.append(-1.)
            else:
                values.append(float(np.corrcoef(ref_energy[valid],observed[valid])[0,1]))
        best = int(np.argmax(values))
        offset = int(candidates[best])
        alignment_score = values[best]
        if alignment_score < .2:
            raise ValueError(f"acoustic envelope alignment unreliable: correlation {alignment_score:.3f}")
    classification_metrics = {}
    if case.get("classification"):
        rows = decisions(case, frames, offset)
        save_csv(dst/"classification.csv", HEADER, rows)
        correct = sum(row[3] == row[0] and row[4] == 2 for row in rows)
        classification_metrics = dict(classification_correct=correct,
                                      classification_total=len(rows),
                                      classification_accuracy=correct / len(rows))
    note_rows = []
    errors = []
    delays = []
    for n in case["notes"]:
        start, end = n["start"]+offset, n["end"]+offset
        in_note = frames[(frames[:,0]>start)&(frames[:,0]<=end)&(frames[:,2]==2)]
        hits = in_note[in_note[:,1]==n["midi"]]
        delay = (hits[0,0]-start)*1000/RATE if len(hits) else None
        stable = hits[hits[:,0]>=start+(end-start)/2]
        hz = float(np.median(stable[:,3])) if len(stable) else None
        error = 1200*math.log2(hz/n["hz"]) if hz else None
        if delay is not None:
            delays.append(delay)
        if error is not None:
            errors.append(abs(error))
        note_rows.append([n["midi"],start,end,len(hits)>0,delay,hz,error])
    save_csv(dst/"notes.csv", ["midi","start","end","hit","delay_ms","frequency_hz","error_cents"], note_rows)
    figure(figs,"pitch_time",(frames[:,0]-offset)/RATE,{"tracked":frames[:,3]}, "Time (s)","Frequency (Hz)")
    display = re.findall(r"queue_us=(\d+) render_us=(\d+) spi_us=(\d+)",lines)
    save_csv(dst/"display.csv", ["queue_us","render_us","spi_us"], display)
    transitions = []
    begin = case["notes"][0]["start"]+offset
    end = case["notes"][-1]["end"]+offset
    for frame in frames:
        if begin < frame[0] <= end and frame[2]==2 and frame[1]>=0 and (not transitions or transitions[-1]!=int(frame[1])):
            transitions.append(int(frame[1]))
    outside = int(np.sum(((frames[:,0]<=begin)|(frames[:,0]>end))&(frames[:,2]==2)))
    expected = [n["midi"] for n in case["notes"]]
    (dst/"sequence.json").write_text(json.dumps(dict(expected=expected,detected=transitions),indent=2))
    return dict(**classification_metrics, hits=len(delays), total=len(note_rows), median_delay_ms=statistics.median(delays) if delays else None,
                sequence_exact=transitions==expected, outside_confirmed_frames=outside,
                mae_cents=statistics.mean(errors) if errors else None, max_abs_cents=max(errors,default=None),
                alignment="exact PCM index" if backend=="host" else "reference-envelope correlation (16ms sampled RMS); estimated",
                alignment_correlation=alignment_score if backend=="board" else None,
                offset_samples=offset, compute_us_median=float(np.median(frames[:,5])) if backend=="board" else None,
                compute_us_p95=float(np.percentile(frames[:,5],95)) if backend=="board" else None,
                compute_us_max=float(np.max(frames[:,5])) if backend=="board" else None,
                display_queue_us_median=statistics.median(int(r[0]) for r in display) if display else None,
                display_render_us_median=statistics.median(int(r[1]) for r in display) if display else None,
                display_spi_us_median=statistics.median(int(r[2]) for r in display) if display else None,
                wrong_confirmed_frames=sum(int(np.sum((frames[:,0]>n["start"]+offset)&(frames[:,0]<=n["end"]+offset)&(frames[:,2]==2)&(frames[:,1]!=n["midi"]))) for n in case["notes"]))


def midi_name(name):
    match = re.fullmatch(r"([A-G])(#?)(-?\d+)",name)
    if not match:
        raise ValueError(f"invalid note name {name}")
    letter,sharp,octave = match.groups()
    return (int(octave)+1)*12 + {"C":0,"D":2,"E":4,"F":5,"G":7,"A":9,"B":11}[letter] + bool(sharp)


def metrics(case, lines, dst, figs, backend):
    if case["mode"]=="capture":
        result = capture_metrics(lines,dst,figs)
        result["reference_hz"] = case["notes"][0]["hz"]
        result["error_cents"] = (1200*math.log2(result["yin_frequency"]/result["reference_hz"])
                                 if result["yin_frequency"] else None)
        result["matches_reference"] = (result["error_cents"] is not None and abs(result["error_cents"]) < 50
                                       and (case["capture"]!="events" or result["events"]==2))
        return result
    if case["mode"]=="live":
        return live_metrics(case,lines,dst,figs,backend)
    if case["mode"]=="demo":
        matches = re.findall(r"DEMO RESULT direction=(\w+) detected=(\d+)/22 errors=(\d+) accuracy=([\d.]+)% rate=([\d.]+)",lines)
        if not matches:
            raise ValueError("no DEMO RESULT")
        direction,count,errors,accuracy,rate = matches[-1]
        (dst/"sequence.txt").write_text("\n".join(line for line in lines.splitlines() if line.startswith(("DEMO NOTES","DEMO ERROR")))+"\n")
        sequences = re.findall(r"^DEMO NOTES(.*)$",lines,re.M)
        detected = [midi_name(name) for name in sequences[-1].split()] if sequences else []
        exact = detected == [n["midi"] for n in case["notes"]]
        return dict(direction=direction, detected=int(count), errors=int(errors), expected_errors=case["expected_errors"], accuracy=float(accuracy), rate=float(rate),
                    sequence_exact=exact, matches_reference=exact and int(errors)==case["expected_errors"] and direction.lower()==case["direction"])
    summary = re.findall(r"SUMMARY (\d+)/(\d+) errors=(\d+) complete=(\d+)",lines)
    if summary:
        position,total,errors,complete=map(int,summary[-1])
    else:
        events = re.findall(r"DEBUG event .*?result=(CORRECT|WRONG) progress=(\d+)/(\d+)( COMPLETE)?",lines)
        if not events:
            raise ValueError("no practice events")
        position,total=map(int,events[-1][1:3])
        errors=sum(e[0]=="WRONG" for e in events)
        complete=position==total
    actual = re.findall(r"ERROR song=.*",lines)
    (dst/"wrong_notes.txt").write_text("\n".join(actual)+"\n")
    if backend=="host":
        events = [(int(pos),int(midi),int(sample),state) for pos,midi,sample,state in re.findall(r"EVENT (\d+) (\d+) (\d+) (OK|WRONG)",lines)]
    else:
        events = [(int(pos)+(state=="WRONG"),int(midi),int(sample),state)
                  for sample,midi,state,pos in re.findall(r"DEBUG event .*?sample=(\d+) midi=(\d+) .*?result=(CORRECT|WRONG) progress=(\d+)/",lines)]
    save_csv(dst/"events.csv", ["position","midi","sample","result"], events)
    exact = [e[1] for e in events] == [n["midi"] for n in case["notes"]]
    return dict(position=position,total=total,errors=errors,complete=bool(complete),expected_errors=case["expected_errors"],
                sequence_exact=exact,matches_reference=exact and bool(complete) and errors==case["expected_errors"])


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--backend",choices=["host","board"],required=True)
    p.add_argument("--case",default="*",help="fixture glob, e.g. C_*")
    p.add_argument("--port",default="/dev/ttyUSB0")
    p.add_argument("--baud",type=int,default=None,help="default 460800 for capture, 115200 otherwise")
    rounds = p.add_mutually_exclusive_group()
    rounds.add_argument("--repeat", type=int, metavar="N",
                        help="run each selected case N times (default: fixture repeat)")
    rounds.add_argument("--once", dest="repeat", action="store_const", const=1,
                        help="run each selected case once (same as --repeat 1)")
    p.add_argument("--audio-target",help="PipeWire sink node name or serial; H defaults to the CS43131, other cases use aplay")
    p.add_argument("--conditions",default="",help="speaker, volume, distance, ambient conditions")
    a=p.parse_args()
    if a.repeat is not None and a.repeat < 1:
        p.error("--repeat must be a positive integer")
    cases=sorted((BASE/"fixtures").glob(a.case+".json"))
    if not cases:
        p.error("no fixtures; run fixtures.py")
    fixtures = [json.loads(f.read_text()) for f in cases]
    capture_cases = [case["mode"] == "capture" for case in fixtures]
    audio_targets = {}
    if a.backend == "board":
        from demo import DEFAULT_TARGET
        for case in fixtures:
            target = a.audio_target
            if target is None and case.get("classification"):
                target = DEFAULT_TARGET
            audio_targets[case["name"]] = target
    if a.backend=="board" and any(capture_cases) and not all(capture_cases):
        p.error("run capture cases A* and normal firmware cases B–F separately")
    if a.baud is None:
        a.baud = 460800 if all(capture_cases) else 115200
    if a.backend=="board" and not Path(a.port).exists():
        p.error(f"serial device {a.port} is not accessible")
    run=BASE/"results"/(datetime.datetime.now().strftime("%Y%m%d-%H%M%S")+"-"+a.backend)
    run.mkdir(parents=True)
    revision = dirty = None
    if (ROOT / ".git").exists():
        revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
        status = subprocess.check_output(["git", "status", "--porcelain"], cwd=ROOT, text=True)
        dirty = bool(status)
        (run / "git-status.txt").write_text(status)
        (run / "source.patch").write_bytes(subprocess.check_output(
            ["git", "diff", "HEAD", "--", "main", "components", "tests"], cwd=ROOT))
    source_files = [p for folder in ("main","components","tests","scores","experiments/scripts") for p in (ROOT/folder).rglob("*")
                    if p.is_file() and p.suffix in (".c",".h",".py",".json",".txt")]
    (run/"source-sha256.json").write_text(json.dumps({str(p.relative_to(ROOT)):hashlib.sha256(p.read_bytes()).hexdigest()
                                                     for p in sorted(source_files)},indent=2))
    routes = set(audio_targets.values())
    batch_target = routes.pop() if len(routes) == 1 else None
    (run/"metadata.json").write_text(json.dumps(dict(backend=a.backend,revision=revision,conditions=a.conditions,port=a.port,baud=a.baud,audio_target=batch_target,audio_targets=audio_targets,dirty=dirty,repeat_override=a.repeat),indent=2))
    results=[]
    for file, case in zip(cases, fixtures):
        wav=file.with_suffix(".wav")
        with wave.open(str(wav),"rb") as f:
            pcm=f.readframes(f.getnframes())
        repetitions = a.repeat if a.repeat is not None else case["repeat"]
        for i in range(1, repetitions + 1):
            if a.backend == "board":
                print(f"{case['name']} 第 {i}/{repetitions} 轮，连接 {a.port}", flush=True)
            dst=run/(case["name"]+f"-{i:02d}")
            figures=dst/"figures";figures.mkdir(parents=True)
            (dst/"fixture.json").write_text(file.read_text())
            (dst/"wav_sha256.txt").write_text(hashlib.sha256(wav.read_bytes()).hexdigest()+"\n")
            row=dict(case=case["name"],repeat=i)
            try:
                output=host_run(case,pcm) if a.backend=="host" else board_run(case,wav,a,dst/"serial-timed.log",audio_targets[case["name"]])
                (dst/"serial.log").write_text(output)
                row.update(metrics(case,output,dst,figures,a.backend))
            except Exception as e:
                row["error"]=str(e)
            (dst/"metrics.json").write_text(json.dumps(row,indent=2))
            results.append(row)
            print(row,flush=True)
    keys=list(dict.fromkeys(k for row in results for k in row))
    save_csv(run/"metrics.csv",keys,[[r.get(k) for k in keys] for r in results])
    aggregate(run)
    print(run)
    return int(any("error" in r for r in results))
if __name__=="__main__":
    raise SystemExit(main())
