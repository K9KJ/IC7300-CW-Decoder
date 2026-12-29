#!/usr/bin/env bash
# Fetch and build the virtual radio. Needed only for emulator testing.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $(uname -s) == Linux ]] || { echo 'Linux required' >&2; exit 2; }
python3 scripts/sources.py homebrew qemu
q=.local/homebrew/qemu-machine
[[ -d $q/qemu-src ]] || git clone --no-hardlinks .local/qemu "$q/qemu-src"
test "$(git -C "$q/qemu-src" rev-parse HEAD)" = "$(git -C .local/qemu rev-parse HEAD)"
bash "$q/setup.sh"
"$q/qemu-src/build/qemu-system-arm" -machine help | grep -w rz-a1h
