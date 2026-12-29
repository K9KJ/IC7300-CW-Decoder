"""The loader checker accepts only the intended MENU tile changes."""
import struct
import unittest

from scripts import check_loader as c

TARGET, END = c.LOADER + 0x200, c.LOADER + 0x400


class CheckCw(unittest.TestCase):
    def setUp(self):
        self.old = bytearray(0x20100000 - c.BASE)
        self.new = bytearray(self.old)
        for site, (before, after) in c.CW_TILE.items():
            if after is None:
                after = 0xea000000 | (TARGET - site - 8) >> 2 & 0xffffff
            self.put(self.old, site, before)
            self.put(self.new, site, after)

    @staticmethod
    def put(image, address, word):
        struct.pack_into("<I", image, address - c.BASE, word)

    def check(self, old, new, target=TARGET):
        c.check_cw(old, new, {"hb_cw_tile": target}, END)

    def test_accepts_intended_tile(self):
        self.check(self.old, self.new)

    def test_rejects_any_other_word(self):
        for image in (self.old, self.new):
            for site in c.CW_TILE:
                with self.subTest(hex(site), stock=image is self.old):
                    changed = bytearray(image)
                    changed[site - c.BASE] ^= 1
                    pair = (changed, self.new) if image is self.old else (self.old, changed)
                    with self.assertRaises(c.Rejected):
                        self.check(*pair)

    def test_rejects_wrong_target(self):
        with self.assertRaises(c.Rejected):
            self.check(self.old, self.new, TARGET + 4)


if __name__ == "__main__":
    unittest.main()
