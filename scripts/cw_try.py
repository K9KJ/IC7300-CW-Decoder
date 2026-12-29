"""Try the CW build by hand in a virtual radio window. QEMU only.

    python scripts/cw_try.py [SCALE]

Run scripts/try.sh, which prepares .local/cw-try. Nothing here
reaches a radio, USB, a sound device or an SD card, and nothing is saved.
"""
import os
from pathlib import Path
import re
import subprocess
import sys
import threading
import time
import wave

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
HB = ROOT / ".local/homebrew/qemu-machine"
HOME = ROOT / ".local/cw-try"
RATE = 12000
MORSE = dict(zip("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789?/.,=", (
    ".- -... -.-. -.. . ..-. --. .... .. .--- -.- .-.. -- -. --- .--. --.- .-. ... - ..- ...- "
    ".-- -..- -.-- --.. ----- .---- ..--- ...-- ....- ..... -.... --... ---.. ----. "
    "..--.. -..-. .-.-.- --..-- -...-").split()))
CQ = "CQ CQ CQ DE K9KJ K9KJ K"
HELP = """
IN THE RADIO WINDOW
  Left click   touch, hold about 1 s   Wheel         main dial
  M  MENU      Esc  EXIT               S  M.SCOPE    left/right  fine tune
  Click the window once first so the keys work. Hold keys about 1 s too.

  Open the CW panel:  M,  the 2 dot,  DECODE

IN THIS WINDOW, then press Enter
  1  easy CW, 20 WPM            4  your own recording
  2  fast CW, 30 WPM            5  no signal
  3  weak CW in heavy noise     q  quit
  Or type any text to send it as CW, for example  TEST DE K9KJ
  w25  sets the speed for typed text
"""


def cw(text, wpm, level, noise, name):
    dit, parts = 1.2 / wpm, [(0, 0.5)]
    for word in text.upper().split():
        for letter in filter(MORSE.get, word):
            for mark in MORSE[letter]:
                parts += [(1, dit * (3 if mark == "-" else 1)), (0, dit)]
            parts[-1] = (0, 3 * dit)
        parts[-1] = (0, 7 * dit)
    parts.append((0, 2.5))
    gate = np.concatenate([np.full(round(t * RATE), k, float) for k, t in parts])
    ramp = np.hanning(61)
    out = level * np.convolve(gate, ramp / ramp.sum(), "same")
    out *= np.sin(2 * np.pi * 700 * np.arange(gate.size) / RATE)
    out += np.random.default_rng().normal(0, noise, gate.size)
    path = HOME / f"{name}.wav"
    with wave.open(str(path), "wb") as f:
        f.setnchannels(1); f.setsampwidth(2); f.setframerate(RATE)
        f.writeframes(np.rint(out).clip(-32768, 32767).astype("<i2").tobytes())
    return path


def main():
    sys.path.insert(0, str(HB / "tools"))
    from screenshot import qmp_cmd
    from vdc5_framebuffer_peek import qmp_open
    scale = sys.argv[1] if len(sys.argv) > 1 else "2"
    if not (HOME / "flash.bin").exists():
        raise SystemExit("Run scripts/try.sh instead")
    print("Enter  accurate: decodes properly, but in slow motion, about 1/5 speed")
    print("f      fast: near normal speed for menus and buttons, but CW is garbled")
    pace = [] if input("Choose, then press Enter: ").strip().lower() == "f" else [
        "-icount", "shift=1,sleep=off"]
    qmp, panel = f"/tmp/cw-try-{os.getpid()}.qmp", f"/tmp/cw-try-{os.getpid()}.fp"
    env = dict(os.environ, RZA1H_AF_TONE="none", RZA1H_AF_NOISE="0.001",
               GDK_BACKEND="x11", GDK_SCALE=scale)
    radio = subprocess.Popen(
        [str(HB / "qemu-src/build/qemu-system-arm"), "-M", "rz-a1h", "-display", "gtk,show-menubar=off",
         "-name", "IC-7300 CW test (virtual radio)", "-kernel", str(HOME / "flash.bin"),
         "-monitor", "none", "-serial", "none", *pace,
         "-global", f"rza1h-riic.image={HOME / 'eeprom.img'}",
         "-qmp", f"unix:{qmp},server,nowait",
         "-chardev", f"socket,id=fpctl,path={panel},server=on,wait=off"],
        stdin=subprocess.DEVNULL, stderr=(HOME / "qemu.log").open("w"), env=env)

    def closed():
        radio.wait()
        print("\nThe radio window has closed.")
        for path in (qmp, panel):
            Path(path).unlink(missing_ok=True)
        os._exit(0)

    threading.Thread(target=closed, daemon=True).start()
    try:
        for _ in range(100):
            if Path(qmp).exists():
                break
            time.sleep(0.1)
        link = qmp_open(qmp)

        def play(path):
            value = f"{path},gain=1.0,loop" if path else "none"
            reply = qmp_cmd(link, "qom-set", path="/machine/ssif", property="af-file", value=value)
            print("  Playing on a loop." if path and "error" not in reply else
                  "  No signal." if not path else f"  Could not play: {reply}", flush=True)

        print("Starting the virtual radio. The screen takes about half a minute.")
        print(HELP)
        play(cw(CQ, 20, 6000, 100, "easy"))
        speed = 20
        for line in sys.stdin:
            text = line.strip()
            if text.lower() == "q":
                break
            if text == "1":
                play(cw(CQ, 20, 6000, 100, "easy"))
            elif text == "2":
                play(cw(CQ, 30, 6000, 100, "fast"))
            elif text == "3":
                play(cw(CQ, 20, 2500, 900, "weak"))
            elif text == "4":
                tape = HOME / "recording.wav"
                play(tape) if tape.exists() else print("  Put a mono 16-bit 12 kHz file at .local/cw-try/recording.wav first.")
            elif text == "5":
                play(None)
            elif re.fullmatch(r"w\d+", text.lower()):
                speed = min(35, max(10, int(text[1:])))
                print(f"  Typed text will be sent at {speed} WPM.")
            elif any(c in MORSE for c in text.upper()):
                play(cw(text, speed, 6000, 100, f"typed{time.time_ns()}"))
            else:
                print(HELP)
    finally:
        radio.terminate()
        radio.wait()


if __name__ == "__main__":
    main()
