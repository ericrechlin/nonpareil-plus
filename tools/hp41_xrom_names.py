#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Derive the XROM function names of HP-41 plug-in modules from the real ROM.

With a module plugged in, the 41 shows its functions by name instead of
XROM n,m. Every XROM id 0-31 and function 0-63 is listed through the emulated
calculator; a row is written where the ROM shows a name.

usage: hp41_xrom_names.py <np-hp41-listing> <kml> <out.tsv> <set-name>=<module.mod>[,<module.mod>...] ...
Example set names: 82143a (printer), time, extfuns, cardrdr, wand; use the model's
KML (41cx.kml) with no module for the CX's built-in functions: cx=
"""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
from hp41_rom_listing import HEAD, END, list_raw, clean


def names_for(tool, kml, modules):
    found = {}
    for n in range(32):
        items = [bytes([0xA0 | (n >> 2), ((n & 3) << 6) | m]) for m in range(64)]
        code = HEAD + b"".join(items) + END
        try:
            lines = list_raw(tool, kml, code, len(items) + 1, modules=modules)
        except Exception:
            continue
        for m, line in enumerate(lines[1:]):
            shown = clean(line)
            if not shown.startswith("XROM") and "@" not in shown and shown.strip():
                found[(n, m)] = shown
    return found


def main(tool, out, *sets):
    rows = []
    for spec in sets:
        name, rest = spec.split("=", 1)
        kml, *mods = rest.split(",")
        for (n, m), shown in sorted(names_for(tool, kml, [x for x in mods if x]).items()):
            rows.append(f"{name}\t{n}\t{m}\t{shown}\n")
    Path(out).write_text("# set\tXROM id\tfunction\tROM display (derived by hp41_xrom_names.py)\n" + "".join(rows))
    print(f"{len(rows)} names -> {out}")


if __name__ == "__main__":
    main(*sys.argv[1:])
