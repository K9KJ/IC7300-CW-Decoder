# How it works

The [Homebrew loader](https://github.com/jeskko/ic7300-homebrew) adds small C programs to Icom's firmware. This project patches the loader and stores the CW decoder inside it, so no SD card is needed.

| File | Job |
| --- | --- |
| [src/cw_auto.h](../src/cw_auto.h) | The decoder: 8 kHz audio in, text out. Integer math, no radio dependencies |
| [src/cw_live.h](../src/cw_live.h) | Converts the radio's audio, holds the text rows and counts lost audio |
| [src/cw_panel.h](../src/cw_panel.h) | Buttons, keying trace, spectrum and waterfall |
| [src/cw_live.c](../src/cw_live.c) | The app on the radio: drawing, touch, and pausing during transmit |
| [patches/loader](../patches/loader) | Fixes to the Homebrew loader and SDK |
| [patches/cw](../patches/cw) | Adds the DECODE icon and routes touches to the panel |

## The decoder

The radio turns its gain up during a pause, so the noise rises just before the next character. A decoder with a remembered noise level then misses the first dot or dash, and CQ becomes RQ. This one:

- runs 25 narrow filters from 400 to 1000 Hz and follows one
- judges noise from the other filters at the same moment, not from the past
- stays with a station and moves about ten dits after it stops
- fits speed and keying weight together over the last 24 marks and spaces
- waits for about nine marks before printing a new station, then prints them all
- prints an asterisk for anything it cannot read

## The panel

- It covers only the lower part of the main screen and hides when Icom's firmware draws there.
- It never takes over the keys. A touch on the panel is handed back after 3 seconds or when transmit starts.
- It closes when the SD Card menu opens, so it never runs during a firmware update.
- LOST counts missing audio in 0.75 ms blocks. If it keeps climbing, do not judge the copy.

## The DECODE icon

Icom leaves eight empty tiles on MENU page 2. Seven instructions change to draw Icom's own DECODE icon on the first one and start the panel. The build checker rejects any change outside the expected places.

## The lock-up in the first build

The first build opened on the radio but could not be closed, and touch and all buttons stopped working. In the emulator the cause was the "no finger" signal. Icom's firmware accepts two forms of it, and the SDK knew only one, so it waited forever for a finger to lift.

Loader patch 04 accepts both and limits the wait. The current panel does not hold the keys at all, and the emulator test covers both signals. The signal was not measured on the radio itself, so this remains the best explanation, not a proven one.
