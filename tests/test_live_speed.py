"""Replay continuous single-note sequences through the firmware's live engine."""
import argparse
import math
import random
import statistics
import struct
import subprocess
import wave
from itertools import groupby
from pathlib import Path

RATE = 16000
NOTES = list(range(60, 85)) + list(range(83, 59, -1))


def replay_frames(executable, pcm):
    output = subprocess.check_output([executable], input=pcm)
    return [tuple(map(int, line.split())) for line in output.splitlines()]


def evaluate(executable, duration, piano, noise, wav_dir=None):
    count = RATE * duration // 1000
    rng = random.Random(42)
    audio = bytearray(bytes(RATE // 5 * 2))
    start = len(audio) // 2
    for note in NOTES:
        if piano:
            samples = struct.unpack(f'<{count}h', piano.note(note, count))
        else:
            hz = 440 * 2 ** ((note - 69) / 12)
            samples = [int(12000 * (math.sin(2 * math.pi * hz * i / RATE)
                       + .25 * math.sin(4 * math.pi * hz * i / RATE))
                       * min(1, i / 32, (count - 1 - i) / 64)) for i in range(count)]
        audio += struct.pack(f'<{count}h', *(int(s + rng.uniform(-noise, noise)) for s in samples))
    audio += bytes(RATE // 5 * 2)
    if wav_dir is not None:
        wav_dir.mkdir(parents=True, exist_ok=True)
        with wave.open(str(wav_dir / f"live_{duration}ms.wav"), "wb") as wav:
            wav.setparams((1, 2, RATE, 0, "NONE", "not compressed"))
            wav.writeframes(audio)
    delays = {}
    wrong = 0
    confirmed = 0
    transitions = []
    previous = None
    for sample, midi, state in replay_frames(executable, audio):
        idx = (sample - start - 1) // count
        if state == 2 and midi != previous:
            transitions.append(midi)
            previous = midi
        if not 0 <= idx < len(NOTES) or state != 2:
            continue
        confirmed += 1
        if midi == NOTES[idx]:
            delays.setdefault(idx, (sample - start - idx * count) * 1000 / RATE)
        else:
            wrong += 1
    median = statistics.median(delays.values()) if delays else float('inf')
    worst = max(delays.values(), default=float("inf"))
    print(f'{duration:3} ms: {len(delays)}/{len(NOTES)} notes, median {median:.1f} ms, max {worst:.1f} ms, '
          f'{wrong}/{confirmed} late or incorrect confirmed frames; sequence exact={transitions == NOTES}')
    return len(delays), median, transitions == NOTES


def check_recorded_transitions(executable):
    fixtures = Path(__file__).with_name("fixtures")
    for direction, notes in (("up", [48, 50, 52, 53, 55, 57, 59, 60]),
                             ("down", [57, 55, 53, 52, 50, 48])):
        with wave.open(str(fixtures / f"low_piano_{direction}.wav"), "rb") as wav:
            pcm = wav.readframes(wav.getnframes())
        frames = replay_frames(executable, pcm)
        confirmed = [i for i, (_, _, state) in enumerate(frames) if state == 2]
        assert confirmed, f"{direction}: no confirmed notes"
        # Include every display update between the first and last confirmations.
        visible = [midi for _, midi, _ in frames[confirmed[0]:confirmed[-1] + 1]]
        sequence = [midi for midi, _ in groupby(visible)]
        assert sequence == notes, f"{direction}: displayed MIDI sequence {sequence}"


def check_noise(executable):
    rng = random.Random(21)
    audio = struct.pack(f"<{RATE}h", *(rng.randint(-12000, 12000) for _ in range(RATE)))
    assert all(state != 2 for _, _, state in replay_frames(executable, audio)), "noise confirmed as a note"

    # After a confirmed A4, both silence and sustained noise must clear the display.
    tone = struct.pack("<4096h", *(int(12000 * math.sin(2 * math.pi * 440 * i / RATE))
                                   for i in range(4096)))
    for tail, hold_ms in ((bytes(len(audio)), 48), (audio, 128)):
        frames = replay_frames(executable, tone + tail)
        last_confirmed = max(sample for sample, midi, state in frames if midi == 69 and state == 2)
        assert last_confirmed >= len(tone) // 2
        deadline = last_confirmed + hold_ms * RATE // 1000
        assert frames[-1][0] > deadline
        assert all(midi == -1 for sample, midi, _ in frames if sample > deadline)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('executable')
    parser.add_argument('--piano', action='store_true')
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--noise', type=int, default=300, metavar='PCM_AMPLITUDE')
    parser.add_argument('--wav-dir', type=Path, help='also save the replay signals as WAV files')
    args = parser.parse_args()
    if not 0 <= args.noise <= 4000:
        parser.error("--noise must be between 0 and 4000")
    piano = None
    if args.piano:
        from piano_samples import GrandPiano
        piano = GrandPiano()
    if args.check:
        check_noise(args.executable)
        check_recorded_transitions(args.executable)
    for duration in (80, 100, 120, 150, 200):
        hit, delay, exact = evaluate(args.executable, duration, piano, args.noise, args.wav_dir)
        if args.check and duration >= (80 if args.noise <= 300 else 100):
            assert hit == len(NOTES) and delay <= 80 and exact


if __name__ == '__main__':
    main()
