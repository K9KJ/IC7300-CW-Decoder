# Contributing

Reports from other radios are the most useful thing right now.

**Reporting a problem:** include your radio's region and all version numbers from MENU > SET > Others > Information, the SHA-256 of the file you installed, what you did, and a photo if you can. Remove your serial number.

**Reporting poor copy:** include the speed, whether LOST was showing, what the panel printed and what was actually sent.

**Code changes:**

- Run the unit tests. Run `scripts/test_panel.sh` too if you change the panel or patches.
- If you change `src`, `patches` or `patcher`, run `scripts/build.sh` and copy the new patch tool from `.local/latest` to `patcher`.
- Say what was tested in the emulator and what was tested on a radio. They are not the same.
- Keep it receive only. Changes that key the transmitter or weaken Icom's band limits or protections will not be accepted.

**Never post Icom's firmware, a built firmware file, or other people's recordings** in an issue or pull request.
