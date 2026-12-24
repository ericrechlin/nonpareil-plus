#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Load a small two-glyph font and structurally incomplete variants through a face."""
from pathlib import Path
from struct import pack
import subprocess
import sys
import tempfile


def words(*values):
    return pack('>' + 'H' * len(values), *values)


def sfnt(tables):
    directory = bytearray()
    data = bytearray()
    start = 12 + 16 * len(tables)
    for name, table in sorted(tables.items()):
        directory.extend(pack('>4sIII', name.encode(), 0, start + len(data), len(table)))
        data.extend(table)
        data.extend(bytes(-len(data) % 4))
    return pack('>I4H', 0x10000, len(tables), 0, 0, 0) + directory + data


def main(exe):
    # Glyph zero is empty. H is a triangle with three on-curve points.
    glyph = words(1, 0, 0, 100, 100, 2, 0) + bytes([49, 51, 39, 100, 100, 100])
    tables = {
        'head': bytes(18) + words(1000) + bytes(34),
        'hhea': bytes(34) + words(1),
        'hmtx': words(110, 0, 0),
        'maxp': pack('>IH', 0x10000, 2) + bytes(26),
        'cmap': words(0, 1, 3, 1) + pack('>I', 12) + words(6, 12, 0, 72, 1, 1),
        'loca': words(0, 0, len(glyph) // 2),
        'glyf': glyph,
    }
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        face = root / 'test.face'
        face.write_text('face 1\nsize 64 64\nfont regular "tiny.ttf"\ncolor bg #ffffff\n'
                        'color ink #000000\nbackground bg\nkey 1 0 0 16 16\n'
                        'display 16 0 48 16 bg ink\ndigits 1 16 0 16 16\n'
                        'segment a 0 0 16 0 8 8\ntext 40 40 10 ink left "H"\n')
        cases = {
            'valid': sfnt(tables),
            'short directory': pack('>I4H', 0x10000, 1, 16, 0, 0),
            'missing trailing bearing': sfnt(dict(tables, hmtx=words(110, 0))),
            'incomplete location array': sfnt(dict(tables, loca=words(0, 0))),
            'truncated outline': sfnt(dict(tables, glyf=glyph[:-1])),
            'truncated cmap record': sfnt(dict(tables, cmap=words(0, 1, 3, 1))),
            'truncated GPOS header': sfnt(dict(tables, GPOS=words(1, 0, 0, 0))),
        }
        for name, font in cases.items():
            (root / 'tiny.ttf').write_bytes(font)
            result = subprocess.run([exe, 'paint', face, root / 'canvas', '64', '64'],
                                    capture_output=True, text=True)
            if name == 'valid':
                assert result.returncode == 0, result.stderr
            else:
                assert result.returncode > 0 and 'invalid font structure' in result.stderr, (name, result)
            print(name)


if __name__ == '__main__':
    main(sys.argv[1])
