"""Make the offline patch tool from a finished build.

    python scripts/make_patcher.py STOCK CANDIDATE TOOLS_DIR OUTPUT.html

The page carries only bytes that differ from Icom's firmware. The menu list that
the loader extends is Icom's, so the page copies it from the user's own file.
"""
import base64
import hashlib
import html
import json
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
BASE, LOADER = 0x20005000, 0x20600000
MENU_LIST, MENU_ROWS, REGISTRY = 0x201990bc, 8, 0x20199500
LICENSES = (
    ("CW decoder", "LICENSE"),
    ("ic7300-homebrew loader and SDK", "patches/loader/LICENSE.homebrew"),
    ("IC7300-ICAP-Port, loader patch 01", "patches/loader/LICENSE.icap"),
    ("DejaVu Sans Mono, panel font", "patches/cw/LICENSE.dejavu"),
)


def b64(data):
    return base64.b64encode(data).decode()


def make_patch(stock, candidate, old, new):
    """old and new are the unpacked main programs of stock and candidate."""
    at = LOADER - BASE
    start = struct.unpack_from("<I", new, REGISTRY - BASE + 4)[0] - BASE
    source, size = MENU_LIST - BASE, MENU_ROWS * 4
    if new[start:start + size] != old[source:source + size]:
        raise SystemExit("the new menu list does not start with Icom's rows")
    expected = bytearray(old)
    expected[start:start + size] = old[source:source + size]
    write, i = [], 0
    while i < len(old):
        end = i
        while end < len(old) and expected[end] != new[end]:
            end += 1
        if end > i:
            write.append([i, b64(new[i:end])])
        i = end + 1
    checksum = 0x2c + struct.unpack_from("<I", stock, 0x10)[0]
    return {
        "stock": hashlib.sha256(stock).hexdigest(),
        "result": hashlib.sha256(candidate).hexdigest(),
        "copy": [[start, source, size]],
        "write": write,
        "loaderAt": at,
        "loader": b64(new[at:]),
        "checksumAt": checksum,
        "checksum": b64(candidate[checksum:checksum + 16]),
    }


def make_page(patch):
    def read(name):
        return (ROOT / name).read_text(encoding="utf-8").strip()

    licenses = "\n\n".join(f"=== {name} ===\n\n{read(path)}" for name, path in LICENSES)
    page = read("patcher/template.html") + "\n"
    for mark, text in (("@LICENSES@", html.escape(licenses)), ("@PATCH@", json.dumps(patch)),
                       ("@CORE@", read("patcher/patcher.js"))):
        if page.count(mark) != 1:
            raise SystemExit(f"template needs {mark} once")
        page = page.replace(mark, text)
    return page


def main(argv):
    stock, candidate, tools, output = map(Path, argv)
    sys.path.insert(0, str(tools))
    from icom_fw.container import parse
    stock, candidate = stock.read_bytes(), candidate.read_bytes()
    patch = make_patch(stock, candidate, parse(stock).body.decompressed,
                       parse(candidate).body.decompressed)
    output.write_bytes(make_page(patch).encode())
    print("patch tool SHA-256", hashlib.sha256(output.read_bytes()).hexdigest())


if __name__ == "__main__":
    main(sys.argv[1:])
