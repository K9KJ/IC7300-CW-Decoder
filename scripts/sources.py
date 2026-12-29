"""Fetch pinned sources: python3 scripts/sources.py homebrew [qemu]"""
import json
from pathlib import Path
import subprocess as sp
import sys

pins = json.loads(Path("upstreams.json").read_text())


def checkout(name, path):
    if not path.exists():
        path.mkdir(parents=True)
        sp.run(["git", "init", "-q", str(path)], check=True)
        sp.run(["git", "-C", path, "config", "core.autocrlf", "false"], check=True)
        sp.run(["git", "-C", path, "fetch", "--depth=1",
                f"https://github.com/{name}.git", pins[name]], check=True)
        sp.run(["git", "-C", path, "checkout", "--detach", "FETCH_HEAD"], check=True)
    rev = sp.check_output(["git", "-C", path, "rev-parse", "HEAD"], text=True).strip()
    if rev != pins[name]:
        raise SystemExit(f"Unexpected revision in {path}: {rev}")
    print(name, rev)


home = Path(".local/homebrew")
qemu = Path(".local/qemu")
checkout("jeskko/ic7300-homebrew", home)
if "qemu" not in sys.argv[1:]:
    raise SystemExit
checkout("qemu/qemu", qemu)
patch = sp.check_output(["git", "-C", home, "show",
                         "HEAD:qemu-machine/patches/hw-arm-build.patch"])
sp.run(["git", "-C", qemu, "apply", "--check", "-"], input=patch, check=True)
print("Clean QEMU patch preflight passed")
