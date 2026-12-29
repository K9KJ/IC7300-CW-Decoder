import hashlib
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
from types import SimpleNamespace
import unittest

from scripts import check_loader as cl

ROOT = Path(__file__).resolve().parents[1]
HOMEBREW = ROOT / ".local/homebrew/sdk/loader/loader.c"
SIZE1 = 0x220000


def fake_parse(data):
    """The checker takes the real parser. Here MAIN is stored uncompressed elsewhere."""
    return SimpleNamespace(warnings=[], body=SimpleNamespace(
        decompressed=BODIES[hashlib.sha256(data).digest()]))


BODIES = {}


def seal(raw, body):
    raw = bytearray(raw)
    raw[cl.BODY:cl.BODY + 32] = hashlib.sha256(bytes(body)).digest()
    end = 0x2c + SIZE1
    raw[end:end + 16] = hashlib.md5(raw[0x2c:end]).digest()
    BODIES[hashlib.sha256(raw).digest()] = bytes(body)
    return bytes(raw)


def put(body, address, data):
    at = address - cl.BASE
    body[at:at + len(data)] = data


class LoaderCheck(unittest.TestCase):
    def setUp(self):
        BODIES.clear()
        raw = bytearray(0x230000)
        struct.pack_into("<I", raw, 0x10, SIZE1)
        old = bytearray(0x20200000 - cl.BASE)
        for site, (original, _) in cl.CALLS.items():
            put(old, site, bytes.fromhex(original))
        put(old, cl.REGISTRY, struct.pack("<2I", 8, 0x201990bc))
        self.stock = seal(raw, old)
        self.raw = raw
        self.loader = b"\x01" * 256
        names = [n for _, n in cl.CALLS.values()] + ["hb_menu_action"]
        self.symbols = {n: cl.LOADER + 16 * i for i, n in enumerate(names)}
        new = old + bytes(cl.LOADER - cl.BASE - len(old)) + self.loader
        for site, (_, name) in cl.CALLS.items():
            offset = (self.symbols[name] - site - 8) >> 2
            put(new, site, struct.pack("<I", 0xeb000000 | offset & 0xffffff))
        put(new, cl.REGISTRY, struct.pack("<2I", 9, cl.GAP + 300))
        put(new, cl.GAP, struct.pack("<I", self.symbols["hb_menu_action"]))
        self.new = new

    def run_check(self, candidate):
        return cl.check(self.stock, candidate, self.loader, self.symbols, fake_parse,
                        hashlib.sha256(self.stock).hexdigest())

    def rejects(self, candidate, text):
        with self.assertRaisesRegex(cl.Rejected, text):
            self.run_check(candidate)

    def test_accepts_intended_changes(self):
        self.assertGreater(self.run_check(seal(self.raw, self.new)), 16)

    def test_rejects_unintended_change(self):
        put(self.new, 0x20100000, b"\x55")
        self.rejects(seal(self.raw, self.new), "0x20100000")

    def cw_build(self):
        """Turn the fixture into a CW build and return its new body."""
        old = bytearray(BODIES[hashlib.sha256(self.stock).digest()])
        self.symbols["hb_cw_tile"] = target = cl.LOADER + 128
        for site, (before, after) in cl.CW_TILE.items():
            put(old, site, struct.pack("<I", before))
            if after is None:
                after = 0xea000000 | (target - site - 8) >> 2 & 0xffffff
            put(self.new, site, struct.pack("<I", after))
        self.stock = seal(self.raw, old)

    def test_accepts_cw_tile(self):
        self.cw_build()
        self.assertGreater(self.run_check(seal(self.raw, self.new)), 16)

    def test_rejects_cw_tile_in_plain_build(self):
        self.cw_build()
        del self.symbols["hb_cw_tile"]
        self.rejects(seal(self.raw, self.new), "unintended change")

    def test_rejects_wrong_branch(self):
        put(self.new, 0x20052f24, struct.pack("<I", 0xeb000000))
        self.rejects(seal(self.raw, self.new), "hb_input_hook")

    def test_rejects_boot_region_change(self):
        self.raw[0x100] = 1
        self.rejects(seal(self.raw, self.new), "boot region")

    def test_rejects_dsp_change(self):
        self.raw[0x22fff0] = 1
        self.rejects(seal(self.raw, self.new), "DSP")

    def test_rejects_bad_checksum(self):
        good = seal(self.raw, self.new)
        bad = bytearray(good)
        bad[0x2c + SIZE1] ^= 1
        self.rejects(bytes(bad), "checksum")

    def test_rejects_other_stock_version(self):
        with self.assertRaisesRegex(cl.Rejected, "pinned"):
            cl.check(self.stock, self.stock, self.loader, self.symbols, fake_parse)


@unittest.skipUnless(HOMEBREW.exists() and shutil.which("gcc") and shutil.which("patch"),
                     "needs Linux tools and the pinned Homebrew checkout")
class InputHook(unittest.TestCase):
    def run_hook(self, test, folders):
        with tempfile.TemporaryDirectory() as name:
            work = Path(name)
            shutil.copytree(HOMEBREW.parents[1], work / "sdk")
            for folder in folders:
                for change in sorted((ROOT / "patches" / folder).glob("0*.patch")):
                    subprocess.run(["patch", "-s", "-p1", "--fuzz=0", "-i", change], cwd=work, check=True)
            text = (work / "sdk/loader/loader.c").read_text()
            start = text.index("#define FW_TX_ACTIVE")
            hook = text[start:text.index("/* Checkpoint 3B: called ONLY")]
            address = "(*(volatile uint8_t *)0x203902d4u)"
            self.assertIn(address, hook)
            (work / "hook.inc").write_text(hook.replace(address, "tx_status"))
            subprocess.run(["gcc", "-Wall", "-Wextra", "-Werror", "-fsanitize=undefined",
                            f'-DHOOK_SOURCE="{work / "hook.inc"}"',
                            ROOT / "tests" / test, "-o", work / "hook"], check=True)
            subprocess.run([work / "hook"], check=True, stdout=subprocess.DEVNULL)

    def test_transmit_key(self):
        self.run_hook("input_hook.c", ["loader"])

    def test_panel_touch(self):
        self.run_hook("panel_hook.c", ["loader", "cw"])


if __name__ == "__main__":
    unittest.main()
