#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The 80's COMPUTE label bold.

    test_80_compute_bold.py

Request: "80: Make the COMPUTE label bold to match the rest of the
gold-shifted text." The bracket heading over the Σ+ and Σ- keys is the one
bracket drawn in bold (spec bracket_bold); the 19C's and 29C's CLEAR
brackets stay as they were.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def fail(msg):
    print(f'FAIL 80-compute-bold: {msg}')
    sys.exit(1)


def line_of(face, word):
    for l in (ROOT / face).read_text(encoding='utf-8').splitlines():
        if l.startswith('text') and f'"{word}"' in l:
            return l
    return None


def main():
    for face in ('pacs/adaptive/faces/80-adaptive/80.face', 'pacs/adaptive/faces/80-adaptive/80-landscape.face'):
        l = line_of(face, 'COMPUTE')
        if l is None:
            fail(f'{face}: no COMPUTE label')
        if ' bold ' not in l:
            fail(f'{face}: COMPUTE is not bold: {l!r}')
    for face in ('pacs/adaptive/faces/19c-adaptive/19c.face', 'pacs/adaptive/faces/29c-adaptive/29c.face'):
        l = line_of(face, 'CLEAR')
        if l is None:
            fail(f'{face}: no CLEAR label')
        if ' bold ' in l:
            fail(f'{face}: CLEAR must stay plain: {l!r}')
    print('PASS 80-compute-bold: COMPUTE bold on both of the 80\'s faces; the 19C\'s and '
          "29C's CLEAR brackets plain, as before")


if __name__ == '__main__':
    main()
