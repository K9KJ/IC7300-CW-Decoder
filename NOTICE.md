# Credits and notices

This project is not affiliated with, endorsed by or supported by Icom. Icom and IC-7300 are trademarks of Icom Incorporated.

**No Icom firmware is included.** You supply your own copy. The build changes seven stock instructions for the DECODE icon, and the patches and tests list those few instruction words so they can be checked. Do not share the finished file, because it contains Icom's firmware.

The patch tool contains this project's compiled code and the edits that connect it. The one piece of Icom data it needs to move, a 32-byte menu list, is copied from your own file. Icom's download terms forbid modifying its firmware, and this project cannot give you permission to do so.

| Used here | Author | License |
| --- | --- | --- |
| [ic7300-homebrew](https://github.com/jeskko/ic7300-homebrew): loader, app SDK and virtual radio. Downloaded by the build and modified by patches/ | Jarkko Vääräniemi | MIT, [copy](patches/loader/LICENSE.homebrew). Its QEMU parts are GPL |
| Patch 01, from [IC7300-ICAP-Port](https://github.com/crisemme/IC7300-ICAP-Port) | Cristiano Maranci, IZ0IEN | MIT, [copy](patches/loader/LICENSE.icap) |
| Panel font, drawn from DejaVu Sans Mono | Bitstream and the DejaVu authors | [Font license](patches/cw/LICENSE.dejavu) |

The compiled code also includes small math routines from GCC's libgcc, used under the [GCC Runtime Library Exception](https://www.gnu.org/licenses/gcc-exception-3.1.html).

[QEMU](https://www.qemu.org) is downloaded only for emulator testing and has its own licenses.

The transmit status address also comes from the ICAP project.
