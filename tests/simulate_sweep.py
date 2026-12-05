"""Replay the white-key demo and optionally export piano sweeps and fast songs."""
import argparse
from pathlib import Path
import subprocess
import wave

from piano_samples import GrandPiano

NOTES = [48, 50, 52, 53, 55, 57, 59, 60, 62, 64, 65,
         67, 69, 71, 72, 74, 76, 77, 79, 81, 83, 84]
CHROMATIC_NOTES = range(40, 96)  # E2 through B6, inclusive
# Each pair gives the original score position (one-based) and wrong MIDI note.
SONG_WRONG_NOTES = {
    "mary": (((8, 75), (17, 77)), ((3, 73), (12, 78), (24, 77))),
    "twinkle": (((5, 68), (11, 63)), ((3, 65), (21, 61), (36, 68))),
}


def render_sweep(piano, notes, duration_ms):
    samples = piano.rate * duration_ms // 1000
    lead_in = bytes(2 * (piano.rate // 5))
    tail = bytes(2 * piano.rate)
    return lead_in + b"".join(piano.note(n, samples) for n in notes) + tail


def write_wav(path, audio, rate):
    with wave.open(str(path), "wb") as wav:
        wav.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        wav.writeframes(audio)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable")
    parser.add_argument("--wav-dir", type=Path,
                        help="save the piano sweeps and 400 BPM versions of Mary and Twinkle")
    args = parser.parse_args()
    piano = GrandPiano()
    if args.wav_dir:
        from score_fixtures import generate

        args.wav_dir.mkdir(parents=True, exist_ok=True)
        song_bpm = 400  # One quarter note every 150 ms.
        for score, variants in SONG_WRONG_NOTES.items():
            for wrong in ((), *variants):
                suffix = f"_wrong{len(wrong)}" if wrong else ""
                path = args.wav_dir / f"{score}_{song_bpm}bpm{suffix}.wav"
                generate(score, path, bpm=song_bpm, lead=0.2, timbre="piano", wrong=wrong)
                print(f"Wrote {path}")
    for duration in (100, 120, 150, 200):
        for label, notes, chromatic in (("up", NOTES, CHROMATIC_NOTES),
                                        ("down", NOTES[::-1], CHROMATIC_NOTES[::-1])):
            audio = render_sweep(piano, notes, duration)
            if args.wav_dir:
                write_wav(args.wav_dir / f"sweep_{label}_{duration}ms.wav", audio, piano.rate)
                path = args.wav_dir / f"sweep_chromatic_{label}_{duration}ms.wav"
                write_wav(path, render_sweep(piano, chromatic, duration), piano.rate)
                print(f"Wrote {path} ({len(chromatic)} notes)")
            output = subprocess.check_output([args.executable], input=audio, text=False).decode()
            print(f"{duration} ms {label}:\n{output.strip()}")
            assert f"direction={label.upper()} detected=22/22 errors=0 accuracy=100.0%" in output


if __name__ == "__main__":
    main()
