#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Voyager ROM words: read .rom and .patch files and check the self-test sum.

    voyager_rom.py checksum FILE...   print each 6K chip's sum, the files
                                      applied in order (a .rom, then patches)

Both formats are lines of "ADDR:WORD" in hex, "#" starting a comment. The
Voyager ON/x self-test adds every word of each 6K ROM chip with a 10-bit
end-around carry and wants 0x001 (ncd/15c/15c-192-checksum.patch).
"""
import re
import sys

LINE = re.compile(r'\s*([0-9a-fA-F]+)\s*:\s*([0-9a-fA-F]+)')
CHIPS = {'15c': ((0x0000, 0x1800), (0x2000, 0x3800)), '16c': ((0x0000, 0x1800),)}


def load(path):
    """The words of one .rom or .patch file, {address: word}."""
    words = {}
    for line in open(path, encoding='ascii'):
        m = LINE.match(line.split('#', 1)[0])
        if m:
            words[int(m.group(1), 16)] = int(m.group(2), 16)
    return words


def apply(paths):
    """The ROM that the files make, applied in order as build_ncd does."""
    rom = {}
    for p in paths:
        rom.update(load(p))
    return rom


def chip_sum(rom, start, end):
    """The self-test's sum of one chip: 10-bit words, end-around carry."""
    s = 0
    for a in range(start, end):
        s += rom.get(a, 0)
        if s > 0x3ff:
            s = (s & 0x3ff) + 1
    return s


def main(argv):
    if len(argv) < 3 or argv[1] != 'checksum':
        sys.exit(__doc__)
    rom = apply(argv[2:])
    for start, end in CHIPS['15c' if max(rom) >= 0x2000 else '16c']:
        print(f'{start:04x}-{end - 1:04x}: {chip_sum(rom, start, end):03x}')


if __name__ == '__main__':
    main(sys.argv)
