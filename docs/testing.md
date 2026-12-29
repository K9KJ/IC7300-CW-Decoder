# Testing

## Unit tests

```bash
python3 scripts/sources.py homebrew
python3 -m unittest discover -s tests -v
```

These use made-up data and need no Icom files. Without the first command, three tests are skipped. One of them also needs Node.js.

## Try it in the emulator

The emulator boots the firmware you built in a virtual radio. It cannot reach a real one. The first setup downloads and compiles QEMU, which takes a while:

```bash
sudo apt install build-essential ninja-build pkg-config python3-dev libglib2.0-dev libpixman-1-dev libfdt-dev zlib1g-dev libgtk-3-dev
bash scripts/qemu.sh
bash scripts/try.sh
```

The console lists the controls and test signals. You can type text to hear it as CW. Choose **accurate** to judge decoding, which runs slowly, or **fast** to try the buttons.

The automatic panel test covers the menu, buttons, decoding, stuck touches and virtual transmit:

```bash
bash scripts/test_panel.sh
```

The emulator does not model CPU load, display timing or power button restarts reliably.

## What has been tested

| Test | Result |
| --- | --- |
| One US IC-7300, receive only, RF power 0 | Panel and controls work, by the owner's report. Strong and some weak stations readable |
| Emulator: panel test with both no-finger signals | Passed |
| Emulator: update, cold start, return to Icom's firmware | Passed |
| Two builds from the same inputs | Identical |
| Patch tool with Icom's real 1.42 file | Identical to the build on the test radio |
| Transmitting into an antenna, long sessions, other regions | **Not tested** |

A build with Ubuntu 24.04's Arm GCC 13.2.1 should have this SHA-256:

    4d24823ea1f8e833ed74a83c50ca4ae5a9a9497ec2327b5b591c123bbf767b1f

## Accuracy

Simulated signals in a 500 Hz passband, six runs each at 20 WPM unless stated. The test text was not used for tuning, but the same kinds of signal were. AGC means a simulated gain control that raises the noise in pauses.

| Signal | Wrong characters |
| --- | --- |
| 20 dB signal to noise, AGC | 1.2% |
| 10 dB, AGC | 2.0% |
| 3 dB, AGC | 2.8% |
| 0 dB, AGC | 6.9% |
| -3 dB | 62.1% |
| Second station 200 Hz away, 12 dB weaker | 1.3% |
| Second station 200 Hz away, equal strength | 3.3% on this text, 51% on another |
| 7 WPM | 3.1% |
| 33 WPM | 3.4% |
| Uneven timing, 10 / 20 / 30% | 1.2 / 15.6 / 41.9% |
| Very heavy keying | 9.2% |

Real signals are harder. There is no measured accuracy yet against independent copy of on-air stations.

**Recording from USB on Windows:** use WASAPI exclusive mode or turn off audio enhancements. Windows' Voice Clarity effect suppresses steady tones and ruins CW recordings.
