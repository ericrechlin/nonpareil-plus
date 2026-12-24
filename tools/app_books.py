#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Helpers for transcribing the HP-95C Applications and HP-55 books into
Program Library listings (225/226; pacs/programs-95c, pacs/programs-hp55).

    app_books.py page <book> <pdf page> [dpi] [x0 x1]   render the page (or a
                                                        horizontal slice) to PNG
    app_books.py lines <book> <pdf page...>              the text layer's words,
                                                        regrouped into lines and
                                                        split into columns
    app_books.py 95c <book> <pdf page...>                proposed listing lines:
                                                        the printed mnemonics
                                                        fuzzy-matched against
                                                        ncd/95c/95c-steps.tsv and
                                                        rewritten as the PRGM
                                                        display's keycodes

<book> is the PDF's name in pacs/manuals-95c or pacs/manuals-hp55 without .pdf.
The text layer is OCR on the scans (a printed GTO1 reads "€701", X⇄Y reads
"X3Y"): every proposal is read against the page image before it is committed,
and the loader's read-back plus the book's worked examples settle the rest.
Images go to $APP_BOOKS_SCRATCH (default: the system temp dir)."""
import difflib
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
STEPS = ROOT / 'ncd/95c/95c-steps.tsv'


def pdf_of(book):
    for d in ('pacs/manuals-95c', 'pacs/manuals-hp55'):
        p = ROOT / d / (book + '.pdf')
        if p.is_file():
            return p
    sys.exit(f'{book}.pdf is missing from pacs/manuals-95c and pacs/manuals-hp55')


def scratch():
    d = os.environ.get('APP_BOOKS_SCRATCH')
    return Path(d) if d else Path(tempfile.mkdtemp(prefix='app-books-'))


def render(book, page, dpi, x0=None, x1=None, y0=None, y1=None):
    out = scratch() / f'{book}-{page}-{dpi}.png'
    base = str(out)[:-4]
    subprocess.run(['pdftoppm', '-f', str(page), '-l', str(page), '-r', str(dpi),
                    '-png', str(pdf_of(book)), base], check=True)
    made = Path(base + f'-{page:03d}.png')
    if made != out:
        made.replace(out)
    if any(v is not None for v in (x0, x1, y0, y1)):
        from PIL import Image
        im = Image.open(out)
        w, h = im.size
        im.crop((int(x0 * w) if x0 else 0, int(y0 * h) if y0 else 0,
                 int(x1 * w) if x1 else w, int(y1 * h) if y1 else h)).save(out)
    print(out)
    return out


def ocr(book, page, dpi, x0, x1, y0, y1):
    """tesseract on a rendered slice, as line text (a second reading beside
    the PDF's own text layer)."""
    png = render(book, page, dpi, x0, x1, y0, y1)
    r = subprocess.run(['tesseract', str(png), 'stdout', '--psm', '6'],
                       capture_output=True, text=True)
    for l in r.stdout.splitlines():
        if l.strip():
            print(l)


def words(page_xml):
    for m in re.finditer(r'<word xMin="([\d.]+)" yMin="([\d.]+)" xMax="([\d.]+)" '
                         r'yMax="([\d.]+)">([^<]*)</word>', page_xml):
        yield float(m.group(1)), float(m.group(2)), m.group(5)


def layer_lines(pdf, page):
    xml = subprocess.run(['pdftotext', '-bbox', '-f', str(page), '-l', str(page),
                          str(pdf), '-'], capture_output=True, text=True).stdout
    lines = {}
    for x, y, w in words(xml):
        lines.setdefault(round(y / 2.5), []).append((x, w))
    for k in sorted(lines):
        ws = sorted(lines[k])
        yield [(x, w) for x, w in ws]


def print_lines(book, pages):
    for page in pages:
        for ws in layer_lines(pdf_of(book), page):
            print(f'{page}: ' + '  '.join(f'[{x:.0f}]{w}' for x, w in ws))


# ---- the 95C print-mnemonic table -------------------------------------------
def read_95c():
    """{printed mnemonic: display keycodes}, from the ROM's own table."""
    out = {}
    for l in STEPS.read_text(encoding='utf-8').splitlines():
        if not l or l.startswith(('#', 'code')):
            continue
        f = l.split('\t')
        code, name, disp = int(f[0], 16), f[1], f[2]
        if name in out:                     # a run shares its name; keep the first
            continue
        out[name] = disp.replace('X', '%L')  # %L: the JUMP target's letter
    return out


def normalise(s):
    return re.sub(r'[^a-z0-9]', '', s.lower())


def guess_95c(book, pages):
    table = read_95c()
    keys = {normalise(k): (k, v) for k, v in table.items()}
    for page in pages:
        for ws in layer_lines(pdf_of(book), page):
            text = [(x, w) for x, w in ws if re.fullmatch(r'[AaDdCcBb]-\d{3}', w)]
            if not text:
                continue
            for x0, marker in text:
                step = re.sub(r'[abcd]', lambda m: m.group(0).upper(), marker)
                rest = [w for x, w in ws if x0 < x < x0 + 150 and
                        not re.fullmatch(r'[AaDdCcBb]-\d{3}', w)]
                joined = ' '.join(rest)
                n = normalise(joined)
                best = difflib.get_close_matches(n, keys, n=3, cutoff=0.5)
                if not best:
                    print(f'{step}  ???  ({joined!r})')
                    continue
                for rank, b in enumerate(best):
                    name, disp = keys[b]
                    if rank:
                        print(f'{" " * len(step)}  or: {name}  ->  {disp}')
                    else:
                        print(f'{step}  {name}  ->  {disp}')


def main(argv):
    if argv[1:2] == ['page']:
        a = [float(x) for x in argv[5:9]]
        render(argv[2], int(argv[3]), int(argv[4]) if len(argv) > 4 else 130,
               *a)
        return 0
    if argv[1:2] == ['ocr']:
        a = [float(x) for x in argv[5:9]]
        ocr(argv[2], int(argv[3]), int(argv[4]), *a)
        return 0
    if len(argv) >= 4 and argv[1] == 'lines':
        print_lines(argv[2], [int(p) for p in argv[3:]])
        return 0
    if len(argv) >= 4 and argv[1] == '95c':
        guess_95c(argv[2], [int(p) for p in argv[3:]])
        return 0
    print(__doc__)
    return 2

if __name__ == '__main__':
    sys.exit(main(sys.argv))
