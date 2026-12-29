# Credits and notices

This project is not affiliated with, endorsed by or supported by Icom. Icom and IC-7300 are trademarks of Icom Incorporated.

**No Icom firmware is included.** You supply your own copy. The build changes seven stock instructions for the DECODE icon, and the patches and tests list those few instruction words so they can be checked. Do not share the file you build, because it contains Icom's firmware.

| Used here | Author | License |
| --- | --- | --- |
| [ic7300-homebrew](https://github.com/jeskko/ic7300-homebrew): loader, app SDK and virtual radio. Downloaded by the build and modified by patches/ | Jarkko Vääräniemi | MIT, [copy](patches/loader/LICENSE.homebrew). Its QEMU parts are GPL |
| Patch 01, from [IC7300-ICAP-Port](https://github.com/crisemme/IC7300-ICAP-Port) | Cristiano Maranci, IZ0IEN | MIT, [copy](patches/loader/LICENSE.icap) |
| Panel font, drawn from DejaVu Sans Mono | Bitstream and the DejaVu authors | [Font license](patches/cw/LICENSE.dejavu) |

[QEMU](https://www.qemu.org) is downloaded only for emulator testing and has its own licenses.

The transmit status address also comes from the ICAP project.
