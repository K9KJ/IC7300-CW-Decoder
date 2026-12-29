#!/usr/bin/env bash
# Open the last build in a clickable virtual radio. See docs/testing.md.
set -euo pipefail
umask 077
cd "$(dirname "$0")/.."
root=$PWD
mkdir -p .local/cw-try
hb=.local/homebrew/qemu-machine
(cd .local/homebrew && python3 qemu-machine/tools/build_riic_eeprom_image.py
 python3 qemu-machine/tools/build_flash.py "$root/.local/latest/7300_142_cw.dat" "$root/.local/cw-try/flash.bin")
cp "$hb/riic2_eeprom.img" .local/cw-try/eeprom.img
exec python3 -u scripts/cw_try.py "$@"
