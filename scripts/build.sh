#!/usr/bin/env bash
# Build the CW firmware file twice from your own copy of Icom's 1.42 and check it.
#     bash scripts/build.sh [7300_142.dat]
# Writes under .local only. Never touches an SD card or a radio.
set -euo pipefail
umask 077
root=$(cd "$(dirname "$0")/.." && pwd)
stock=$(realpath "${1:-$root/private/7300_142.dat}")
cd "$root"
hb=$root/.local/homebrew
pin=84fb65b457f00bddcf5fb3d044e9f29dad3be48b
echo "8cf5324a126f105cd2307c30b191b9dd8183f86b2c8bf229e61bf9a6a8c32f32  $stock" | sha256sum -c -
python3 scripts/sources.py homebrew
dst=$(mktemp -d "$root/.local/build.XXXXXXXX")
for run in a b; do
    mkdir "$dst/$run"
    git -C "$hb" archive "$pin" sdk tools | tar -x -C "$dst/$run"
    (
        cd "$dst/$run"
        for p in "$root"/patches/loader/0*.patch "$root"/patches/cw/0*.patch; do
            patch -s -p1 --fuzz=0 --no-backup-if-mismatch < "$p"
        done
        mkdir sdk/loader/cw
        cp "$root"/src/{cw_live.c,cw_live.h,cw_auto.h,cw_panel.h,cw_font.h} sdk/loader/cw/
        python3 sdk/loader/build.py "$stock" 7300_142_cw.dat
        arm-none-eabi-nm sdk/loader/build/loader.elf > loader.symbols
    )
done
cmp "$dst/a/7300_142_cw.dat" "$dst/b/7300_142_cw.dat"
echo "PASS two builds are identical"
python3 scripts/check_loader.py "$stock" "$dst/a/7300_142_cw.dat" \
    "$dst/a/sdk/loader/build/loader.bin" "$dst/a/loader.symbols" "$dst/a/tools"
python3 scripts/make_patcher.py "$stock" "$dst/a/7300_142_cw.dat" "$dst/a/tools" \
    "$dst/a/ic7300-cw-patch-tool.html"
arm-none-eabi-gcc --version | sed -n 1p
ln -sfn "$(basename "$dst")/a" .local/latest
echo "Built .local/latest/7300_142_cw.dat and ic7300-cw-patch-tool.html"
