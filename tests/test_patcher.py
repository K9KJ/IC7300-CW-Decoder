import base64
import hashlib
import json
import os
from pathlib import Path
import random
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest

from scripts import check_loader, make_patcher

ROOT = Path(__file__).resolve().parents[1]
PAGE = ROOT / "patcher/ic7300-cw-patch-tool.html"
TOOLS = ROOT / ".local/homebrew/tools"
NODE = os.environ.get("NODE") or shutil.which("node")
RUN = """
const fs = require("fs"), core = require(process.argv[2]), dir = process.argv[3] + "/";
const read = name => new Uint8Array(fs.readFileSync(dir + name));
const patch = JSON.parse(fs.readFileSync(dir + "patch.json", "utf8"));
fs.writeFileSync(dir + "packed", core.compress(read("body")));
fs.writeFileSync(dir + "unpacked", core.decompress(read("packed"), 0, read("body").length));
const result = { sha: core.sha256(read("body")) };
const attempt = (name, data, p) => {
  try { fs.writeFileSync(dir + name, core.applyPatch(data, p)); result[name] = "saved"; }
  catch (error) { result[name] = error.message; }
};
attempt("good", read("stock"), patch);
const damaged = read("stock"); damaged[70000] ^= 1;
attempt("damaged", damaged, patch);
attempt("zip", new Uint8Array([0x50, 0x4b, 3, 4]), patch);
attempt("again", read("candidate"), patch);
attempt("bad-patch", read("stock"), { ...patch, checksum: "AAAAAAAAAAAAAAAAAAAAAA==" });
console.log(JSON.stringify(result));
"""


class Page(unittest.TestCase):
    def setUp(self):
        self.page = PAGE.read_text(encoding="utf-8")
        self.patch = json.loads(re.search(r'id="patch">(.*?)</script>', self.page, re.S)[1])

    def test_page_matches_its_sources(self):
        self.assertEqual(self.page, make_patcher.make_page(self.patch), "run scripts/build.sh again")

    def test_only_known_files(self):
        self.assertEqual(self.patch["stock"], check_loader.STOCK_SHA256)
        self.assertIn(self.patch["result"], (ROOT / "docs/testing.md").read_text(encoding="utf-8"))

    def test_carries_little_beyond_the_loader(self):
        self.assertLess(sum(len(base64.b64decode(data)) for _, data in self.patch["write"]), 100)
        self.assertLess(len(base64.b64decode(self.patch["loader"])),
                        check_loader.APP_REGION - check_loader.LOADER)

    def test_page_cannot_use_the_network(self):
        self.assertIn("default-src 'none'", self.page)


@unittest.skipUnless(NODE and TOOLS.exists(), "needs Node.js and the pinned Homebrew checkout")
class Core(unittest.TestCase):
    def test_apply(self):
        sys.path.insert(0, str(TOOLS))
        self.addCleanup(sys.path.remove, str(TOOLS))
        from icom_fw.lzss import compress
        # A made-up firmware file with the real layout.
        rng = random.Random(7300)
        old = bytearray(0x20199900 - make_patcher.BASE)
        for i in range(0, 60000):
            old[i] = rng.choice(b"\0\1\2abcdefgh") if i % 5000 < 3000 else rng.randrange(256)
        rows = make_patcher.MENU_LIST - make_patcher.BASE
        old[rows:rows + 32] = rng.randbytes(32)
        new, moved = bytearray(old), 0x20199888 - make_patcher.BASE
        new[moved:moved + 36] = old[rows:rows + 32] + b"mine"
        struct.pack_into("<I", new, make_patcher.REGISTRY - make_patcher.BASE + 4, 0x20199888)
        new[100:104] = b"edit"
        new += bytes(make_patcher.LOADER - make_patcher.BASE - len(new)) + rng.randbytes(20000)

        def seal(body):
            raw = bytearray(0x210200)
            struct.pack_into("<I", raw, 0x10, 0x210100 - 0x2c)
            struct.pack_into("<I", raw, 0x1002c, len(body))
            packed = compress(bytes(body))
            raw[0x10030:0x10030 + len(packed)] = packed
            raw[0x210100:0x210110] = hashlib.md5(raw[0x2c:0x210100]).digest()
            return bytes(raw)

        stock, candidate = seal(old), seal(new)
        patch = make_patcher.make_patch(stock, candidate, bytes(old), bytes(new))
        carried = b"".join(base64.b64decode(data) for _, data in patch["write"])
        self.assertNotIn(bytes(old[rows:rows + 32]), carried)
        with tempfile.TemporaryDirectory() as name:
            work = Path(name)
            for file, data in (("stock", stock), ("candidate", candidate), ("body", new)):
                (work / file).write_bytes(data)
            (work / "patch.json").write_text(json.dumps(patch))
            (work / "run.js").write_text(RUN)
            shutil.copy(ROOT / "patcher/patcher.js", work / "core.js")
            done = subprocess.run([NODE, str(work / "run.js"), str(work / "core.js"), str(work)],
                                  capture_output=True, text=True)
            self.assertEqual(done.returncode, 0, done.stderr)
            result = json.loads(done.stdout)
            self.assertEqual((work / "packed").read_bytes(), compress(bytes(new)))
            self.assertEqual((work / "unpacked").read_bytes(), new)
            self.assertEqual(result["sha"], hashlib.sha256(new).hexdigest())
            self.assertEqual(result["good"], "saved")
            self.assertEqual((work / "good").read_bytes(), candidate)
            for case, text in (("damaged", "not Icom's"), ("zip", "ZIP"), ("again", "already"),
                               ("bad-patch", "failed its check")):
                self.assertIn(text, result[case])
                self.assertFalse((work / case).exists())


if __name__ == "__main__":
    unittest.main()
