#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Derive the HP-41 one-byte function table from the real ROM.

Every row is what the emulated 41CV shows for that byte in PRGM mode (via
tests/hp41_listing.c); nothing is taken from documentation. The ROM's display
has no glyphs outside ASCII, so those show as '?'; the canonical ASCII name for
each such byte is the fixed spelling in CANON below (printer tapes print the
real glyph, e.g. X≠Y?; the compiler accepts both).

usage: hp41_opcode_table.py <np-hp41-listing> <41cv.kml> <out.tsv>
"""
import re
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from hp41_rom_listing import HEAD, END, list_raw, clean

# bytes whose display contains '?' -> canonical ASCII spelling
CANON = {
    0x47: "SIGMA+", 0x48: "SIGMA-", 0x51: "X^2", 0x53: "Y^X", 0x55: "E^X",
    0x57: "10^X", 0x58: "E^X-1", 0x63: "X#0?", 0x70: "CLSIGMA", 0x74: "R^",
    0x79: "X#Y?", 0x83: "ENTER^",
}


def main(tool, kml, out):
    bs = list(range(0x01, 0x10)) + list(range(0x20, 0x90))
    code = HEAD + bytes(bs) + END
    lines = list_raw(tool, kml, code, len(bs) + 2)
    rows = []
    for b, line in zip(bs, lines[1:]):
        shown = clean(line)
        # a real '?' ends the test names (X<Y?, FS?, X=0?); a glyph shows as '?' elsewhere
        if re.search(r"\?(?!$)", shown) and b not in CANON and not re.match(r"^(FS|FC)\?|^X.?[<>=]", shown):
            raise SystemExit(f"byte {b:02x}: shown {shown!r} has a glyph with no canonical name")
        rows.append((b, shown, CANON.get(b, shown)))
    Path(out).write_text("# byte\tROM display\tcanonical name (derived by hp41_opcode_table.py)\n" +
                         "".join(f"{b:02x}\t{s}\t{c}\n" for b, s, c in rows))
    print(f"{len(rows)} rows -> {out}")


if __name__ == "__main__":
    main(*sys.argv[1:4])
