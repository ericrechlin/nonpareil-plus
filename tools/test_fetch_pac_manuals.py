#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Integrity tests use small synthetic downloads, never the live archive."""
import contextlib
import hashlib
import io
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import fetch_pac_manuals as fetch


class IntegrityTest(unittest.TestCase):
    def run_fetch(self, existing=None, downloaded=b"verified scan"):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            target = root / "manual.pdf"
            if existing is not None:
                target.write_bytes(existing)
            expected = hashlib.sha256(b"verified scan").hexdigest()

            def retrieve(url, destination):
                Path(destination).write_bytes(downloaded)

            with patch.object(fetch, "ROOT", root), patch.object(
                fetch, "FILES", {"manual.pdf": ("scan.pdf", expected)}
            ), patch.object(fetch.urllib.request, "urlretrieve", side_effect=retrieve) as download:
                with contextlib.redirect_stdout(io.StringIO()):
                    result = fetch.main()
                return result, target.read_bytes() if target.exists() else None, download.call_count, sorted(p.name for p in root.iterdir())

    def test_valid_download(self):
        self.assertEqual(self.run_fetch(), (0, b"verified scan", 1, ["manual.pdf"]))

    def test_existing_verified_without_network(self):
        self.assertEqual(self.run_fetch(existing=b"verified scan"), (0, b"verified scan", 0, ["manual.pdf"]))

    def test_existing_mismatch_preserved_and_rejected(self):
        self.assertEqual(self.run_fetch(existing=b"wrong"), (1, b"wrong", 0, ["manual.pdf"]))

    def test_bad_download_never_installed(self):
        self.assertEqual(self.run_fetch(downloaded=b"wrong"), (1, None, 1, []))


if __name__ == "__main__":
    unittest.main()
