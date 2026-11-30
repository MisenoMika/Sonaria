"""Replay two INMP441 recordings of consecutive 150 ms piano notes."""
from pathlib import Path
import subprocess
import sys
import wave

fixtures = Path(__file__).parent / "fixtures"
for direction, expected in (
    ("down", "A3 G3 F3 E3 D3 C3"),
    ("up", "C3 D3 E3 F3 G3 A3 B3 C4"),
):
    with wave.open(str(fixtures / f"low_piano_{direction}.wav"), "rb") as recording:
        pcm = recording.readframes(recording.getnframes())
    output = subprocess.check_output([sys.argv[1], f"mode demo {direction}"], input=pcm)
    sequence = next(line.removeprefix("DEMO NOTES").strip()
                    for line in output.decode().splitlines() if line.startswith("DEMO NOTES"))
    if sequence != expected:
        sys.exit(f"{direction}: expected [{expected}], detected [{sequence}]")
