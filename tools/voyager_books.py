#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Helpers for transcribing the Voyager books (157; pacs/programs-voyager/README.md).

    voyager_books.py page <book> <pdf page> [dpi]   render the page to PNG (path printed): READ THE IMAGE
    voyager_books.py text <book> <pdf page>         the PDF's own text layer (OCR on the 11C/12C scans)
    voyager_books.py steps <book> <pdf page...>     candidate listing lines parsed from the layer's word positions

<book> is the PDF's name in pacs/manuals-voyager without .pdf (hp11c-sh-en ...). `steps` only proposes
lines: step number and keycodes in the loader's format. The text layer is OCR on the scans (a printed `52`
may read `62`, `43 35` may read `4335`): every line is read against the page image before it is committed,
and the loader's read-back plus the book's worked examples settle the rest. Images go to the scratch
directory in $VOYAGER_SCRATCH (default: the system temp dir)."""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ANCHOR = re.compile(r'^(\d{2,3})\s*[-–—](.*)$')


def pdf_of(book):
    path = ROOT / 'pacs/manuals-voyager' / (book + '.pdf')
    if not path.is_file():
        sys.exit(f'{path} is missing: python3 tools/fetch_pac_manuals.py --voyager')
    return path


def words(pdf, page):
    html = subprocess.run(['pdftotext', '-f', str(page), '-l', str(page), '-bbox', str(pdf), '-'],
                          capture_output=True, text=True, check=True).stdout
    return [(float(a), float(b), float(c), float(d), w) for a, b, c, d, w in
            re.findall(r'<word xMin="([\d.]+)" yMin="([\d.]+)" xMax="([\d.]+)" yMax="([\d.]+)">(.*?)</word>', html)]


def clean(word):
    """A code token: what an OCR word holds up to the first character that is not part of a keycode."""
    m = re.match(r'^[0-9A-Fa-f,.OoIl]+', word)
    return m.group(0).replace('O', '0').replace('o', '0').replace('I', '1').replace('l', '1') if m else ''


def steps(pdf, page):
    """[(step number text, codes text, y)] for the listing on a page, both columns."""
    ws = words(pdf, page)
    keys = sorted(x for x, _y, _x1, _y1, w in ws if w.upper().startswith('KEYSTROKES'))
    split = keys[-1] - 15 if len(keys) > 1 else 1e9      # the right column's keystrokes start a little left of their header
    anchors = []
    for x, y, _x1, _y1, w in ws:
        m = ANCHOR.match(w)
        if m:
            anchors.append((x, y, m.group(1), m.group(2)))
    out = []
    for x, y, n, rest in anchors:
        column = x < split
        codes = [clean(rest)] if rest else []
        right_anchor = min((a[0] for a in anchors if a[0] >= split), default=1e9)
        for x2, y2, _a, _b, w2 in sorted(ws, key=lambda t: t[0]):
            if abs(y2 - y) < 4.5 and x2 > x + 1 and not ANCHOR.match(w2) and w2 != rest and \
               ((column and x2 < split) or (not column and x2 >= x)):
                codes.append(clean(w2))
        out.append((n, ' '.join(c for c in codes if c).replace(' ,', ',').replace(', ', ','), y, column))
    out.sort(key=lambda t: (not t[3], t[2]))
    return out


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    cmd, book = argv[1], argv[2]
    pdf = pdf_of(book)
    if cmd == 'page':
        dpi = argv[4] if len(argv) > 4 else '110'
        scratch = Path(os.environ.get('VOYAGER_SCRATCH') or tempfile.gettempdir())
        scratch.mkdir(parents=True, exist_ok=True)
        base = scratch / f'{book}-{int(argv[3]):03d}'
        subprocess.run(['pdftoppm', '-f', argv[3], '-l', argv[3], '-r', dpi, '-png', '-singlefile', str(pdf), str(base)], check=True)
        print(f'{base}.png')
    elif cmd == 'text':
        print(subprocess.run(['pdftotext', '-f', argv[3], '-l', argv[3], '-layout', str(pdf), '-'], capture_output=True, text=True).stdout)
    elif cmd == 'steps':
        for page in argv[3:]:
            print(f'# PDF page {page}')
            for n, codes, _y, column in steps(pdf, page):
                print(f'{n}  {codes}')
    else:
        print(__doc__)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
