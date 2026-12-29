"""Synthetic 12 kHz audio through the built-in CW screen's receive path."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

try:
    import numpy as np
except ImportError:
    np = None

SRC = Path(__file__).resolve().parents[1] / "src"
CODE = {"C": "-.-.", "Q": "--.-", "D": "-..", "E": ".", "K": "-.-", "9": "----.", "J": ".---",
        "W": ".--", "1": ".----", "A": ".-", "/": "-..-.", "8": "---..", "O": "---", "H": "...."}


def morse(text, wpm, hz, level=6000, noise=0, rate=12000):
    dit = 1.2 / wpm
    keyed = [(0, 1.0)]
    for word in text.split():
        for letter in word:
            for mark in CODE[letter]:
                keyed += [(1, dit * (3 if mark == "-" else 1)), (0, dit)]
            keyed[-1] = (0, 3 * dit)
        keyed[-1] = (0, 7 * dit)
    keyed.append((0, 1.0))
    gate = np.concatenate([np.full(round(t * rate), k, float) for k, t in keyed])
    ramp = np.hanning(61)
    gate = np.convolve(gate, ramp / ramp.sum(), "same")
    wave = level * gate * np.sin(2 * np.pi * hz * np.arange(gate.size) / rate)
    wave += np.random.default_rng(7300).normal(0, noise, gate.size) if noise else 0
    return np.rint(wave).clip(-32768, 32767).astype("<i2")


@unittest.skipUnless(np and shutil.which("gcc"), "requires numpy and GCC")
class CwLive(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory()
        cls.host = Path(cls.temp.name) / "host"
        subprocess.run(["gcc", "-Wall", "-Wextra", "-Werror", "-O2", "-fsanitize=undefined",
                        "-fno-sanitize-recover", "-DHOST_TEST", str(SRC / "cw_live.c"),
                        "-o", str(cls.host)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def decode(self, pcm):
        out = subprocess.run([str(self.host)], input=pcm.tobytes(), stdout=subprocess.PIPE, check=True)
        return out.stdout.decode().split("\n")[:4]

    def test_speeds_and_tones(self):
        for wpm, hz in ((15, 600), (20, 700), (25, 800)):
            with self.subTest(wpm=wpm, hz=hz):
                rows = self.decode(morse("CQ CQ CQ DE K9KJ K9KJ", wpm, hz, noise=200))
                self.assertIn("DE K9KJ K9KJ", rows[3])

    def receiver(self, text, wpm=22, hz=700, snr=8, other=None):
        """Band noise, then a gain control that turns up the noise in each pause."""
        signal = morse(text, wpm, hz, level=1000).astype(float)
        rng = np.random.default_rng(8)
        spectrum = np.fft.rfft(rng.normal(size=signal.size))
        at = np.fft.rfftfreq(signal.size, 1/12000)
        spectrum[(at < 350) | (at > 850)] = 0
        noise = np.fft.irfft(spectrum, signal.size)
        signal += noise / noise.std() * 1000 / 2**.5 / 10**(snr/20)
        if other is not None:
            signal += np.resize(morse("KD9 CQ JE", wpm + 4, hz - 200, level=other), signal.size)
        gain, out = 1.0, np.empty(signal.size)
        for i, v in enumerate(np.abs(signal)):
            gain += (v - gain) * (.04 if v > gain else 1/1800)
            out[i] = signal[i] / gain
        return np.rint(out * 3000).clip(-32768, 32767).astype("<i2")

    def test_first_mark_after_pause(self):
        """Seen on the radio: CQ became RQ, and / showed as a question mark."""
        rows = self.decode(self.receiver("CQ CQ K9KJ/1 K9KJ/1 CQ K9KJ/1 K9KJ/1"))
        self.assertIn("CQ K9KJ/1 K9KJ/1", " ".join("".join(rows).split()))

    def test_nearby_station(self):
        rows = self.decode(self.receiver("CQ CQ DE K9KJ K9KJ", snr=20, other=400))
        self.assertIn("DE K9KJ K9KJ", "".join(rows))

    def test_scrolls(self):
        rows = self.decode(morse("CQ CQ DE K9KJ " * 6, 20, 700))
        self.assertTrue(all(rows))
        self.assertTrue(all(len(row) <= 24 for row in rows))
        self.assertIn("DE K9KJ", rows[1])

    def test_silence_and_noise(self):
        self.assertEqual(self.decode(np.zeros(120000, "<i2")), [""] * 4)
        noise = np.rint(np.random.default_rng(9).normal(0, 1500, 360000)).astype("<i2")
        self.assertLessEqual(len("".join(self.decode(noise))), 5)

    def test_lost_audio_counter(self):
        host = Path(self.temp.name) / "loss"
        subprocess.run(["gcc", "-Wall", "-Wextra", "-Werror", "-O2", "-fsanitize=undefined",
                        "-fno-sanitize-recover", str(SRC.parent / "tests/test_cw_loss.c"),
                        "-o", str(host)], check=True)
        subprocess.run([str(host)], check=True, stdout=subprocess.DEVNULL)

    def test_panel(self):
        host = Path(self.temp.name) / "panel"
        subprocess.run(["gcc", "-Wall", "-Wextra", "-Werror", "-O2", "-fsanitize=undefined",
                        "-fno-sanitize-recover", str(SRC.parent / "tests/test_cw_panel.c"),
                        "-o", str(host)], check=True)
        for noise in (0, 200):
            pcm = morse("CQ CQ CQ DE K9KJ K9KJ", 20, 700, noise=noise)
            subprocess.run([str(host)], input=pcm.tobytes(), check=True, stdout=subprocess.DEVNULL)

    def test_rejects_tone_above_new_band(self):
        """A 5 kHz tone must not alias into the 400 to 1000 Hz detector."""
        self.assertEqual(self.decode(morse("CQ CQ DE K9KJ", 20, 5000)), [""] * 4)


if __name__ == "__main__":
    unittest.main()
