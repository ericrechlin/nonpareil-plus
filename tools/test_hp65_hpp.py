#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Independent overlap, integrity and malformed-input checks for HP65 HPP."""
import hashlib
import json
import unittest
from unittest.mock import patch
from pathlib import Path
import tempfile
from import_hp65_hpp import SOURCES, ROOT, OPCODES, decode, convert, write_atomic


class HppTests(unittest.TestCase):
    def test_exact_overlap(self):
        evidence = json.loads((SOURCES / 'overlap.json').read_text())
        covered = set()
        self.assertEqual(len(evidence['exact']), 43)
        for member, prog, differences in evidence['exact']:
            raw = (SOURCES / member).read_bytes()
            expected = (ROOT / prog).read_text().splitlines()[1:101]
            expected = [line.split(':')[-1].strip() for line in expected]
            codes = decode(raw)[2]
            self.assertEqual([OPCODES[c] for c in codes], expected, member)
            covered.update(codes)
        self.assertEqual(covered, set(OPCODES))
        self.assertEqual(len(covered), 59)
        for member, prog, differences in evidence['different']:
            actual = [OPCODES[c] for c in decode((SOURCES / member).read_bytes())[2]]
            expected = [s.split(':')[-1].strip() for s in (ROOT / prog).read_text().splitlines()[1:101]]
            self.assertEqual([i + 1 for i, (a, b) in enumerate(zip(actual, expected)) if a != b], differences)

    def test_inventory(self):
        inventory = json.loads((SOURCES / 'inventory.json').read_text())
        for item in inventory['members']:
            raw = (SOURCES / item['member']).read_bytes()
            self.assertEqual(hashlib.sha256(raw).hexdigest(), item['sha256'])
            self.assertEqual(len(raw), item['size'])
            decode(raw)

    def test_atomic_output(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / "card.prog"
            output.write_bytes(b"original")
            with patch("import_hp65_hpp.os.fsync", side_effect=OSError("write failure")):
                with self.assertRaises(OSError):
                    write_atomic(output, b"replacement")
            self.assertEqual(output.read_bytes(), b"original")
            self.assertEqual(list(Path(directory).iterdir()), [output])
            write_atomic(output, b"replacement")
            self.assertEqual(output.read_bytes(), b"replacement")

    def test_rejections(self):
        raw = (SOURCES / 'StandPac1/STD 08A.hpp').read_bytes()
        plain = bytes(b ^ 85 for b in raw)
        def enc(b): return bytes(c ^ 85 for c in b)
        bad = [b'', raw[:-1], raw + b'x', enc(plain.replace(b'\r65\r', b'\r67\r')),
               enc(plain.replace(b'411', b'410', 1)), enc(plain.replace(b'215', b'214')),
               enc(plain.replace(b'12\r\n', b'63\r\n', 1).replace(b'215\r\n', b'164\r\n')),
               enc(plain.replace(b'12\r\n', b'-1\r\n', 1)), enc(plain.replace(b'NeWe', b'Ne\x00e'))]
        for data in bad:
            with self.assertRaises((ValueError, UnicodeError)):
                convert(data)


if __name__ == '__main__':
    unittest.main()
