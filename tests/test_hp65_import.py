# SPDX-License-Identifier: GPL-2.0-or-later
"""Firmware address mapping and malformed-listing regressions, on a made-up listing."""
import importlib.util
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("import_hp65", ROOT / "tools/import_hp65.py")
hp65 = importlib.util.module_from_spec(spec)
spec.loader.exec_module(hp65)


class HP65ListingTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        # A complete listing in the archive's format; each word is its address's low ten bits.
        cls.listing = "".join(
            f"{a + 1:04d}   L{a >> 11:o}{a >> 8 & 7:o}{a & 255:03o}:  "
            + f"{a & 1023:010b}".replace("0", ".") + "\n" for a in range(3072)).encode()

    def test_group_boundary_is_contiguous(self):
        words = hp65.decode_listing(self.listing)
        self.assertEqual(len(words), 3072)
        # The second group starts at decimal 2048, not octal 10000 (4096).
        for label, address in [(b"L07377:", 2047), (b"L10000:", 2048),
                               (b"L13377:", 3071)]:
            line = next(line for line in self.listing.splitlines() if label in line)
            binary = line.split(b":", 1)[1].split()[0]
            self.assertEqual(words[address], int(binary.replace(b".", b"0"), 2))

    def test_duplicate_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "Duplicate"):
            hp65.decode_listing(self.listing + b"\n" + self.listing.splitlines()[0])

    def test_missing_word_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "twelve complete"):
            hp65.decode_listing(b"\n".join(self.listing.splitlines()[1:]))

    def test_pc_overflow_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "eight bits"):
            hp65.decode_listing(self.listing.replace(b"L00000:", b"L00400:", 1))

    def test_malformed_opcode_is_rejected(self):
        with self.assertRaisesRegex(ValueError, "Malformed"):
            hp65.decode_listing(b"0001   L00000:  11.....1.X\n")


if __name__ == "__main__":
    unittest.main()
