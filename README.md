# CW decoder for the Icom IC-7300

Adds a live CW decoder to the original IC-7300's own screen, laid out like the one on the IC-7300MK2. Tap **MENU > page 2 > DECODE** and copy appears under the normal frequency display. No computer or SD card is needed while it runs.

This is a free community project from K9KJ, shared to help people learn Morse code. Listen first, then check your copy against the screen.

![The CW DECODE panel running on an IC-7300, below the normal frequency display and scope](docs/images/radio.jpg)

*Running on the test radio during quick 20 meter Parks on the Air contacts. Most of it reads, with some errors. Callsigns are blurred. The radio is receiving: the outlined TX is Icom's own marker.*

> [!WARNING]
> **This is experimental firmware and it could permanently disable your radio.** It has run on one radio, a US-model IC-7300 with Main CPU 1.42. An earlier build locked that radio's buttons until its power was removed. No way is known to recover a radio that cannot open its menu. Read [installing](docs/installing.md) first, and use it at your own risk.

## What it does

- Decodes CW from about 5 to 45 WPM and finds the speed and tone by itself
- Shows text, WPM, a keying trace, and a tone spectrum with waterfall
- HOLD, CLR, speed lock and tone lock buttons
- Leaves Icom's dials, buttons, meter and scope working above the panel
- **Receive only.** It adds no way to key the transmitter, and pauses while you transmit

With a clean test signal in the emulator:

![The panel showing CQ CQ DE K9KJ K9KJ at 20 WPM, with keying trace and waterfall](docs/images/panel.png)

## How well it copies

On the test radio it works on strong stations and some weak ones. It is not a replacement for your ears. It struggles with uneven hand keying, two equally strong stations on nearby tones, and quick exchanges, where words can run together. See the [measurements](docs/testing.md#accuracy).

## Get it

There is **no finished firmware to download**, because it would contain Icom's code. Instead, a small patch tool adds the decoder to your own copy. It is a web page that runs offline on your computer, with nothing to install.

1. Download [ic7300-cw-patch-tool.html](patcher/ic7300-cw-patch-tool.html): open the link, then use GitHub's **Download raw file** button.
2. Download and unzip [Icom's 1.42 firmware](https://www.icomjapan.com/support/firmware_driver/4102/).
3. Open the patch tool in a current web browser, choose `7300_142.dat`, and save the result.
4. Read [installing](docs/installing.md) before you go near the radio.

The tool accepts only Icom's exact 1.42 file. It saves nothing unless the result is identical to the build running on the test radio.

Icom's download terms forbid modifying its firmware. Whether to go ahead is your decision.

## Build it from source

You need Ubuntu 24.04, or WSL with Ubuntu 24.04 on Windows.

```bash
sudo apt install git patch gcc gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi python3-venv
git clone https://github.com/K9KJ/IC7300-CW-Decoder.git
cd IC7300-CW-Decoder
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
bash scripts/build.sh /path/to/7300_142.dat
```

The script accepts only the exact 1.42 file, builds twice, and checks that nothing in Icom's code changed except the intended places. The results are `7300_142_cw.dat` and the patch tool, in `.local/latest`.

Then [try it in the emulator](docs/testing.md#try-it-in-the-emulator) or read [installing](docs/installing.md).

## More

- [How it works](docs/how-it-works.md)
- [Testing and accuracy](docs/testing.md)
- [Contributing](CONTRIBUTING.md)
- [Credits and notices](NOTICE.md)

This is built on Jarkko Vääräniemi's [ic7300-homebrew](https://github.com/jeskko/ic7300-homebrew), which made it possible. Much of the code and documentation was written with AI assistants and tested by K9KJ.

MIT licensed. Not affiliated with or supported by Icom.
