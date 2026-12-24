#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-41 RAW compiler test: compile tests/fixtures/hp41/compile-forms.txt, then
(1) the real ROM must list the RAW program back as the same mnemonics, and
(2) the calculator's own keyboard entry must produce the same bytes. A byte
changed in the RAW file must be caught by (1).

usage: test_hp41_raw_compile.py <np-hp41-listing> <np-hp41-keyed> <41cv.kml>
"""
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TOOLS = ROOT / "tools"


def run(*a):
    return subprocess.run([sys.executable, *map(str, a)], capture_output=True, text=True)


def main(listing_tool, keyed_tool, kml):
    lst = ROOT / "tests/fixtures/hp41/compile-forms.txt"
    mods = [str(Path(kml).parent.parent / "modules" / m) for m in ("82143a.mod", "TIME.MOD", "EXT-FUNS.MOD")]
    with tempfile.TemporaryDirectory() as d:
        raw = Path(d) / "p.raw"
        r = run(TOOLS / "hp41_raw_compile.py", lst, raw)
        assert r.returncode == 0, r.stdout + r.stderr
        r = run(TOOLS / "hp41_raw_check.py", listing_tool, kml, lst, raw, *mods)
        assert r.returncode == 0, "ROM listing disagrees:\n" + r.stdout + r.stderr
        r = run(TOOLS / "hp41_raw_keyed.py", keyed_tool, kml, lst, raw, *mods)
        assert r.returncode == 0, "keyed entry disagrees:\n" + r.stdout + r.stderr
        data = bytearray(raw.read_bytes())
        i = data.index(0x9C)                         # FIX 4: change its operand
        data[i + 1] = 0x05
        bad = Path(d) / "bad.raw"
        bad.write_bytes(data)
        r = run(TOOLS / "hp41_raw_check.py", listing_tool, kml, lst, bad, *mods)
        assert r.returncode != 0 and "FIX" in r.stdout, "a changed byte went unnoticed:\n" + r.stdout
    print("hp41 raw compile: ok")
    return 0


if __name__ == "__main__":
    sys.exit(main(*sys.argv[1:4]))
