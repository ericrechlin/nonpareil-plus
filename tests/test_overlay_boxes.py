#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""No overlay's lettering covers a key, other lettering or the overlay's name.

`np-overlay-test fit --boxes` draws every built-in overlay on the HP-41CX Default faces, portrait and
landscape, and lists each legend, turned word or name whose drawn box covers a key, another one or
the name. What is in tests/fixtures/overlay-boxes.txt is known; anything else fails, and so does a
line of the list that is no longer found. Run from CTest as overlay-boxes; --write renews the list.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KNOWN = ROOT / 'tests/fixtures/overlay-boxes.txt'
HEAD = '''# Lettering of the HP-41 overlays whose drawn box covers a key, other lettering or the overlay's name:
# face, overlay, lettering (text, key, place), what it covers, by how much (design pixels, across x down).
# Checked by tests/test_overlay_boxes.py, which writes this file with --write.
'''


def readable(line):
    """The keyboard font's own characters as their code points."""
    return ''.join(c if ord(c) < 0xe000 or ord(c) > 0xf8ff else f'<{ord(c):04X}>' for c in line)


def boxes(test, faces):
    r = subprocess.run([test, 'fit', '--boxes', *faces], cwd=ROOT, capture_output=True, text=True, encoding='utf-8')
    if r.returncode:
        sys.exit(f'{r.stdout}{r.stderr}FAIL overlay boxes: np-overlay-test ended with {r.returncode}')
    return sorted({readable(line[4:]) for line in r.stdout.splitlines() if line.startswith('box\t')})


def main():
    args = sys.argv[1:]
    write = '--write' in args
    test = next(a for a in args if a != '--write')
    # The report names each face by its file; copies carry the names of the list.
    with tempfile.TemporaryDirectory() as tmp:
        folder = Path(tmp) / '41cx-adaptive'
        shutil.copytree(ROOT / 'pacs/adaptive/faces/41cx-adaptive', folder)
        faces = []
        for suffix in ('', '-landscape'):
            face = folder / f'41cx{suffix}.face'
            faces.append(str(face.rename(face.with_name(f'{face.stem}-adaptive.face'))))
        found = boxes(test, faces)
    if write:
        KNOWN.write_text(HEAD + ''.join(line + '\n' for line in found), encoding='utf-8')
    known = [line for line in KNOWN.read_text(encoding='utf-8').splitlines() if line and line[0] != '#']

    def place(line):      # without the measure
        return line.rsplit('\t', 1)[0]
    new = [x for x in found if place(x) not in set(map(place, known))]
    gone = [x for x in known if place(x) not in set(map(place, found))]
    for line in new:
        print('FAIL covers:', line)
    for line in gone:
        print('FAIL listed, but no longer found:', line)
    print('FAIL' if new or gone else 'PASS', f'overlay boxes: {len(faces)} faces, {len(found)} found, {len(known)} known')
    sys.exit(bool(new or gone))


if __name__ == '__main__':
    main()
