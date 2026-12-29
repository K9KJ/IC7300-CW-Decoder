"""Check that a loader candidate differs from stock 1.42 only where intended.

    python scripts/check_loader.py STOCK CANDIDATE LOADER_BIN SYMBOLS TOOLS_DIR

SYMBOLS is `nm` output for loader.elf. TOOLS_DIR is Homebrew's tools directory.
Offline file check only. A pass says nothing about behavior on a radio.
"""
import hashlib
from pathlib import Path
import struct
import sys

STOCK_SHA256 = "8cf5324a126f105cd2307c30b191b9dd8183f86b2c8bf229e61bf9a6a8c32f32"
BASE, LOADER = 0x20005000, 0x20600000
BODY, SLOT_END = 0x1002c, 0x21002c
GAP, GAP_END = 0x2018ed48 + 0x881 * 20, 0x201998cc
REGISTRY = 0x20199500
APP_REGION = 0x20610000
# MENU page 2, first tile, in a CW build: stock word, new word. None is a branch to hb_cw_tile.
CW_TILE = {
    0x20083a80: (0xe3a030d1, 0xe28d301c),
    0x20083a84: (0xe3a020d2, 0xe3a020e2),
    0x20083a94: (0xeb00a7a6, 0xeb00a20c),
    0x20038890: (0xe2401001, 0xe2401002),
    0x20038894: (0xe3510007, 0xe3510006),
    0x20034638: (0xe3a00000, 0xe8bd4010),
    0x2003463c: (0xe8bd8010, None),
}
CALLS = {
    0x20052f64: ("06f9feeb", "hb_idle_hook"),
    0x20052f24: ("5f73ffeb", "hb_input_hook"),
    0x200606d8: ("12fdffeb", "hb_audio_hook"),
    0x20041430: ("000180e0", "hb_catalog_flags_index"),
}


class Rejected(Exception):
    pass


def need(condition, message):
    if not condition:
        raise Rejected(message)


def branch_target(site, word):
    need(word >> 24 == 0xeb, f"{site:#x} is not a BL")
    offset = word & 0xffffff
    if offset & 0x800000:
        offset -= 1 << 24
    return site + 8 + offset * 4


def check(stock, candidate, loader, symbols, parse, stock_sha=STOCK_SHA256):
    need(hashlib.sha256(stock).hexdigest() == stock_sha, "stock file is not the pinned 1.42")
    need(len(stock) == len(candidate), "container size changed")
    size1 = struct.unpack_from("<I", stock, 0x10)[0]
    digest = 0x2c + size1
    need(stock[:BODY] == candidate[:BODY], "header or shared boot region changed")
    need(stock[SLOT_END:digest] == candidate[SLOT_END:digest], "data after MAIN changed")
    need(stock[digest + 16:] == candidate[digest + 16:], "DSP or FPGA data changed")
    need(hashlib.md5(candidate[0x2c:digest]).digest() == candidate[digest:digest + 16],
         "update checksum is wrong")
    # Each parser warning in stock is expected. A new one is not.
    before, after = parse(stock), parse(candidate)
    need(not any("main body" in w for w in after.warnings), "MAIN overruns its slot")
    old, new = before.body.decompressed, after.body.decompressed
    start = LOADER - BASE
    need(len(old) <= start, "stock MAIN reaches the loader area")
    need(not any(new[len(old):start]), "padding below the loader is not empty")
    need(new[start:] == loader, "embedded loader differs from loader.bin")

    allowed = set()
    for site, (original, name) in CALLS.items():
        at = site - BASE
        need(old[at:at + 4].hex() == original, f"unexpected stock bytes at {site:#x}")
        target = branch_target(site, struct.unpack_from("<I", new, at)[0])
        need(target == symbols.get(name), f"{site:#x} does not call {name}")
        need(LOADER <= target < LOADER + len(loader), f"{name} is outside the loader")
        allowed.update(range(at, at + 4))
    allowed.update(range(REGISTRY - BASE, REGISTRY - BASE + 8))
    allowed.update(range(GAP - BASE, GAP_END - BASE))
    need(not any(old[GAP - BASE:GAP_END - BASE]), "stock menu gap is not empty")
    # The built-in CW panel may change one empty MENU tile, but only in a CW build.
    if "hb_cw_tile" in symbols:
        check_cw(old, new, symbols, LOADER + len(loader))
        for site in CW_TILE:
            allowed.update(range(site - BASE, site - BASE + 4))
    changed = [i for i in range(len(old)) if old[i] != new[i]]
    stray = [i for i in changed if i not in allowed]
    need(not stray, f"unintended change at {BASE + stray[0]:#x}" if stray else "")
    need(struct.unpack_from("<I", new, REGISTRY - BASE)[0] == 9, "SD Card menu is not 9 rows")
    need(struct.unpack_from("<I", new, GAP - BASE)[0] == symbols.get("hb_menu_action"),
         "menu row does not call hb_menu_action")
    need(LOADER + len(loader) <= APP_REGION, "loader reaches the app region")
    return len(changed)


def check_cw(old, new, symbols, end):
    """The first tile on MENU page 2 shows Icom's DECODE icon and starts the CW panel."""
    for site, (before, after) in CW_TILE.items():
        at = site - BASE
        need(struct.unpack_from("<I", old, at)[0] == before, f"unexpected stock MENU tile at {site:#x}")
        word = struct.unpack_from("<I", new, at)[0]
        if after is None:
            need(word >> 24 == 0xea, f"{site:#x} is not a branch")
            target = branch_target(site, word | 0x01000000)
            need(target == symbols["hb_cw_tile"], "CW tile does not call hb_cw_tile")
            need(LOADER <= target < end, "hb_cw_tile is outside the loader")
        else:
            need(word == after, f"wrong MENU tile change at {site:#x}")


def read_symbols(text):
    rows = (line.split() for line in text.splitlines())
    return {row[2]: int(row[0], 16) for row in rows if len(row) == 3}


def main(argv):
    stock, candidate, loader, names, tools = map(Path, argv)
    sys.path.insert(0, str(tools))
    from icom_fw.container import parse
    try:
        changed = check(stock.read_bytes(), candidate.read_bytes(), loader.read_bytes(),
                        read_symbols(names.read_text()), parse)
    except Rejected as error:
        raise SystemExit(f"REJECTED: {error}")
    print(f"PASS {changed} stock bytes changed, all in intended places")
    print("candidate SHA-256", hashlib.sha256(candidate.read_bytes()).hexdigest())


if __name__ == "__main__":
    main(sys.argv[1:])
