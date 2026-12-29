#!/usr/bin/env bash
# Exercise the last build in the virtual radio, with both "no finger" signals.
#     bash scripts/test_panel.sh [recording.wav]
set -euo pipefail
umask 077
root=$(cd "$(dirname "$0")/.." && pwd)
rec=${1:+$(realpath "$1")}
hb=$root/.local/homebrew
run=$(mktemp -d "$root/.local/panel.XXXXXXXX")
git -C "$hb" archive 84fb65b457f00bddcf5fb3d044e9f29dad3be48b | tar -x -C "$run"
rm -r "$run/sdk"
cp -aL "$root/.local/latest/sdk" "$run/sdk"
cp "$root"/scripts/{panel_capture.py,cw_builtin_test.py} "$root/tests/test_cw_live.py" "$run/"
cd "$run"
ln -s "$hb/qemu-machine/qemu-src" qemu-machine/qemu-src
python3 qemu-machine/tools/build_riic_eeprom_image.py
python3 qemu-machine/tools/build_flash.py "$root/.local/latest/7300_142_cw.dat" flash.bin
for idle in 9999 ff; do
    echo "== no-finger signal $idle, takes several minutes"
    IDLE=$idle timeout 1800 python3 -u cw_builtin_test.py flash.bin "shots-$idle" ${rec:+"$rec"}
done
echo "Screens are in $run"
