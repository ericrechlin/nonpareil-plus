#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Lite ZIP holds the same pages as the released 1.0: one firmware for each calculator."""
from pathlib import Path
import sys
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT / 'tools'), str(ROOT / 'lite')]
import package_lite  # noqa: E402

RELEASED = """01 10 10c 11c 12c 15c 15cce 16c 16cce 19c 21 22 25 25c 27 29c 31e 32e 33c 33e 34c 35 37e 38c 38e
41c 41cv 41cx 41cxdm 45 55 65 67 70 75c 80 91 92 95c 97 index""".split()


class Pages(unittest.TestCase):
    def test_zip_has_the_released_pages(self):
        packed = {}

        def write(path, files, kind):
            packed.update(files)
            path.write_bytes(b'')

        with package_lite.tempfile.TemporaryDirectory() as folder, \
                mock.patch.object(package_lite, 'write_zip', write), \
                mock.patch.object(package_lite.subprocess, 'run'):
            package_lite.package('tools', 'engines', Path(folder), 'terser', 'csso')
        pages = sorted(name for name in packed if name.endswith('.html') and '/' not in name)
        self.assertEqual(pages, sorted(name + '.html' for name in RELEASED))


if __name__ == '__main__':
    unittest.main()
