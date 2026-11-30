"""Play representative three-mode examples for a continuous phone recording."""
import argparse
from pathlib import Path
import subprocess
import time

import serial

BASE = Path(__file__).resolve().parents[1]
DEFAULT_TARGET = "alsa_output.usb-JCALLY_CS43131_HIFI_Audio_5000000001-01.analog-stereo"


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--port",default="/dev/ttyUSB0")
    p.add_argument("--audio-target",default=DEFAULT_TARGET)
    p.add_argument("--mode",choices=("all","live","practice","demo","latency"),default="all")
    a=p.parse_args()
    port=serial.Serial(port=None,baudrate=115200,timeout=.2)
    port.port=a.port;port.dtr=False;port.rts=False;port.open()
    with port:
        time.sleep(1.5)
        port.reset_input_buffer()
        def command(text,expected):
            port.write((text+"\n").encode())
            deadline=time.monotonic()+5
            while time.monotonic()<deadline:
                line=port.readline().decode(errors="replace").strip()
                if line:
                    print(line,flush=True)
                if expected in line:
                    return
            raise TimeoutError(text)
        def play(name):
            path=BASE/"fixtures"/(name+".wav")
            print("Playing",path.name,flush=True)
            subprocess.run(["pw-play","--target",a.audio_target,"--latency","20ms",str(path)],check=True)
        command("debug off","OK debug off")
        if a.mode in ("all","live","latency"):
            command("mode live","OK mode live")
            play("B_69" if a.mode=="latency" else "C_150")
        if a.mode in ("all","practice"):
            command("mode practice","OK mode practice")
            command("stop","OK stopped")
            command("select twinkle","OK selected")
            command("start","OK started")
            play("D_wrong")
        if a.mode in ("all","demo"):
            command("mode demo up","OK mode demo")
            play("G_sine_up")
            deadline=time.monotonic()+3
            while time.monotonic()<deadline:
                line=port.readline().decode(errors="replace").strip()
                if line:
                    print(line,flush=True)
        print("Recording segment finished.",flush=True)


if __name__=="__main__":
    main()
