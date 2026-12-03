"""Generate deterministic acoustic test inputs and independent reference labels."""
import json
import sys
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tests"))
from piano_samples import GrandPiano
from score_fixtures import SCORES, performance
from test_live_speed import NOTES
from simulate_sweep import NOTES as WHITE_KEYS

RATE = 16000
OUT = ROOT / "experiments/fixtures"
rng = np.random.default_rng(42)
piano = GrandPiano()
OUT.mkdir(parents=True, exist_ok=True)


def write(name, mode, notes, *, repeat=1, timbre="piano", gap=0, noise=0,
          gain=1, overlap=0, **extra):
    parts = [np.zeros(RATE // 2)]
    labels = []
    pos = len(parts[0])
    for index, (midi, ms) in enumerate(notes):
        count = round(ms * RATE / 1000)
        hz = 440 * 2 ** ((midi - 69) / 12)
        if timbre == "piano":
            audio = np.frombuffer(piano.note(midi, count), dtype="<i2").astype(float)
        else:
            t = np.arange(count)
            audio = 12000 * np.sin(2 * np.pi * hz * t / RATE)
            audio *= np.minimum(np.minimum(t / 32, (count - 1 - t) / 64), 1)
        labels.append(dict(midi=midi, hz=hz, start=pos, end=pos+count))
        gap_ms = gap[index] if isinstance(gap, (list, tuple, np.ndarray)) else gap
        parts.extend([audio, np.zeros(round(gap_ms * RATE / 1000))])
        pos += count + len(parts[-1])
    parts.append(np.zeros(RATE))
    audio = np.concatenate(parts) * gain
    if overlap:
        tail = round(overlap * RATE / 1000)
        for label in labels[:-1]:
            end = label["end"]
            n = min(tail, end-label["start"])
            audio[end:end+n] += audio[end-n:end] * np.linspace(.3, 0, n)
    snr_db = None
    if noise:
        interference = rng.uniform(-noise, noise, len(audio))
        active = np.concatenate([np.arange(n["start"], n["end"]) for n in labels])
        snr_db = float(10*np.log10(np.mean(audio[active]**2)/np.mean(interference[active]**2)))
        audio += interference
    with wave.open(str(OUT / (name+".wav")), "wb") as f:
        f.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
        f.writeframes(np.clip(audio, -32768, 32767).astype("<i2").tobytes())
    data = dict(name=name, mode=mode, rate=RATE, notes=labels, repeat=repeat,
                timbre=timbre, input_snr_db=snr_db, noise_peak_pcm=noise, gain=gain, overlap_ms=overlap, **extra)
    (OUT / (name+".json")).write_text(json.dumps(data, indent=2))


write("A1_yin", "capture", [(69, 1100)], timbre="sine", capture="yin")
write("A2_reattack", "capture", [(60, 450), (60, 450)], gap=160, capture="events")
for midi in (48, 60, 69, 72, 84):
    write(f"B_{midi}", "live", [(midi, 1000)], repeat=10, timbre="sine")
for ms in (80, 100, 150, 200):
    write(f"C_{ms}", "live", [(n, ms) for n in NOTES], repeat=3, noise=300)
for kind, wrong in (("normal", ()), ("wrong", ((3,65),)), ("reattack", ())):
    notes = [(n, beats*600) for n, beats in performance("twinkle", wrong=wrong)]
    if kind == "reattack":
        notes[0] = (60, 1600)
    write("D_"+kind, "practice", notes, repeat=3, gap=100, score="twinkle",
          expected_position=len(SCORES["twinkle"]), expected_errors=len(wrong))
for name, notes, errors, direction in (
    ("up", WHITE_KEYS, 0, "up"), ("down", WHITE_KEYS[::-1], 0, "down"),
    ("missing", WHITE_KEYS[:3]+WHITE_KEYS[4:], 1, "up"),
    ("wrong", WHITE_KEYS[:3]+[54]+WHITE_KEYS[4:], 1, "up")):
    write("E_"+name, "demo", [(n,150) for n in notes], repeat=3,
          direction=direction, expected_errors=errors)
for name, kwargs in (("noise", {"noise":2000}), ("quiet", {"gain":.05}),
                     ("overlap", {"overlap":100})):
    write("F_"+name, "live", [(n,100) for n in NOTES], repeat=3, **kwargs)

# Follow-up comparison: slower, higher-level pure tones test a more favorable
# acoustic condition. The changes are combined, so this is not a single-factor test.
for direction, sequence in (("up", WHITE_KEYS), ("down", WHITE_KEYS[::-1])):
    write("G_sine_"+direction, "demo", [(n,300) for n in sequence],
          repeat=3, timbre="sine", gain=1.8, direction=direction, expected_errors=0)
# Full-range isolated-note classification. Irregular pauses avoid a periodic
# envelope producing an ambiguous alignment one note early or late.
classification_rng = np.random.default_rng(56)
classification_notes = classification_rng.permutation(np.arange(40, 96)).tolist()
classification_gaps = classification_rng.integers(280, 441, size=56).tolist()
for timbre in ("sine", "piano"):
    write("H_confusion_" + timbre, "live", [(n, 300) for n in classification_notes],
          repeat=20, timbre=timbre, gap=classification_gaps, decision_ms=256,
          classification=True)
print(f"Generated {len(list(OUT.glob('*.json')))} labeled fixtures in {OUT}")
