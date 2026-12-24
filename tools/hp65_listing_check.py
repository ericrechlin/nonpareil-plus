#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Cross-check a hand transcription of an HP-65 manual CODE/KEYS listing.

A transcription (`*.transcription.txt`) is one line per printed step,
``CODE | KEYS``, with a ``--`` line between printed columns. It is the human
reading of the primary scan. This tool checks it three independent ways:

1. **CODE vs KEYS.** Every CODE must decode (HP-65 keyboard table below) to the
   KEYS text read separately from the adjacent column. A digit misread in one
   column (08/06, 03/05...) therefore shows up as a mismatch.
2. **Shape.** Exactly 100 printed steps, column lengths as printed.
3. **OCR second reader (optional, --page).** The page is rendered from the
   pinned PDF, the orange listing boxes are located, and tesseract reads the
   CODE column. Every disagreement is reported for a fresh look at the scan.
   OCR is navigation only: it never changes the transcription, and its output
   is not the source of any instruction.

`--emit` writes the listing JSON used by the ROM runner (codes and keys).
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

DIGITS = {f'0{d}': str(d) for d in range(10)}
PLAIN = {'11': 'A', '12': 'B', '13': 'C', '14': 'D', '15': 'E',
         '21': 'DSP', '22': 'GTO', '23': 'LBL', '24': 'RTN',
         '31': 'f', '32': 'f-1', '33': 'STO', '34': 'RCL', '35': 'g',
         '41': 'ENTER', '42': 'CHS', '43': 'EEX', '44': 'CLX',
         '51': '-', '61': '+', '71': 'X', '81': '÷', '83': '.', '84': 'R/S',
         **DIGITS}
F = {'00': '>OCT', '01': 'R>P', '02': 'D.MS+', '03': '>D.MS', '04': 'SIN',
     '05': 'COS', '06': 'TAN', '07': 'LN', '08': 'LOG', '09': 'SQRT', '83': 'INT',
     '41': 'PREFIX', '42': 'STK', '43': 'REG', '44': 'PRGM',
     '51': 'SF1', '61': 'TF1', '71': 'SF2', '81': 'TF2'}
G = {'00': 'LSTX', '01': 'NOP', '02': 'PI', '03': 'N!', '04': '1/X', '05': 'Y^X',
     '06': 'ABS', '07': 'X<>Y', '08': 'RDN', '09': 'RUP', '83': 'DSZ',
     '21': 'X!=Y', '22': 'X<=Y', '23': 'X=Y', '24': 'X>Y',
     '41': 'DEG', '42': 'RAD', '43': 'GRD'}


def decode(code, previous=None):
    """Canonical mnemonic for one printed CODE (one or two key codes).

    A lone prefix step (31 f, 32 f-1, 35 g) shifts the next printed step, whose
    KEYS column then shows the shifted name (e.g. 31 / 61 printed as f / TF1).
    """
    parts = code.split()
    if len(parts) == 1 and previous in ('31', '32') and parts[0] in F:
        return F[parts[0]]
    if len(parts) == 1 and previous == '35' and parts[0] in G:
        return G[parts[0]]
    if len(parts) == 1 and parts[0] in PLAIN:
        return PLAIN[parts[0]]
    if len(parts) == 2:
        prefix, key = parts
        if prefix in ('33', '34') and key in DIGITS:
            return ('STO ' if prefix == '33' else 'RCL ') + DIGITS[key]
        if prefix == '33' and key in ('51', '61', '71', '81'):
            return 'STO ' + PLAIN[key]
        if prefix == '31' and key in F:
            return 'f ' + F[key]
        if prefix == '32' and key in F:
            return 'f-1 ' + F[key]
        if prefix == '35' and key in G:
            return 'g ' + G[key]
    raise ValueError(f'undecodable CODE {code!r}')


# Typographic forms read off the scan -> canonical spelling used by decode().
KEY_ALIASES = [('⁻¹', '-1'), ('−', '-'), ('–', '-'), ('×', 'x'), ('•', '.'),
               ('·', '.'), ('↑', ''), ('⇄', '<>'), ('≠', '!='), ('≤', '<='),
               ('LST X', 'LSTX'), ('R↓', 'RDN'), ('R↑', 'RUP'), ('√x', 'SQRT'), ('√', 'SQRT'),
               ('π', 'PI'), ('→', '>'), ('yˣ', 'Y^X'), ('yx', 'Y^X')]


def canonical_keys(text):
    t = text.strip()
    for a, b in sorted(KEY_ALIASES, key=lambda p: -len(p[0])):
        t = t.replace(a, b)
    t = re.sub(r'\s+', ' ', t).upper()
    t = t.replace('F-1', 'f-1')
    t = re.sub(r'^F ', 'f ', t)
    t = re.sub(r'^G ', 'g ', t)
    if t in ('F', 'G'):
        t = t.lower()
    t = t.replace('ENTER', 'ENTER').replace('SQRTX', 'SQRT')
    return t


# Transcription token for a printed row whose CODE is legible but whose KEYS cell is
# demonstrably empty on the scan (never for a CODE/KEYS conflict).
KEYS_MISSING = 'KEYS-MISSING'


def parse(path):
    columns, current = [], []
    for n, raw in enumerate(Path(path).read_text().splitlines(), 1):
        line = raw.strip()
        if not line or line.startswith('#'):
            continue
        if line == '--':
            columns.append(current); current = []
            continue
        if line == 'BLANK':
            # A printed row with no glyph in either column, kept verbatim: it occupies a printed
            # row (shape) but contributes no program step.
            current.append((n, None, ''))
            continue
        code, sep, keys = line.partition('|')
        if not sep:
            raise ValueError(f'{path}:{n}: expected CODE | KEYS')
        code = ' '.join(code.split())
        if not re.fullmatch(r'\d\d( \d\d)?', code):
            raise ValueError(f'{path}:{n}: bad CODE {code!r}')
        current.append((n, code, keys.strip()))
    columns.append(current)
    return columns


def check(columns, expected_lengths):
    errors = []
    lengths = [len(c) for c in columns]
    if lengths != expected_lengths:
        errors.append(f'column lengths {lengths} != {expected_lengths}')
    previous = None
    step = 0
    for column in columns:
        for n, code, keys in column:
            if code is None:
                continue
            step += 1
            try:
                mnemonic = decode(code, previous)
                previous = code
            except ValueError as error:
                errors.append(f'line {n}: {error}'); continue
            if keys == KEYS_MISSING:
                # The printed KEYS cell is empty; CODE alone is the instruction. This is always
                # reported; hp65_manual_pac.py accepts it only with a pinned keys_missing record.
                errors.append(f'step {step}: CODE {code} with {KEYS_MISSING}')
                continue
            if mnemonic != canonical_keys(keys):
                errors.append(f'line {n}: CODE {code} = {mnemonic!r} but KEYS read {keys!r} '
                              f'({canonical_keys(keys)!r})')
    return errors


def listing_boxes(png, keys_first=False):
    """Locate printed CODE/KEYS boxes by their orange rules (KEYS|CODE order if keys_first)."""
    from PIL import Image
    import numpy as np
    rgb = np.array(Image.open(png).convert('RGB')).astype(int)
    orange = (rgb[..., 0] > 150) & (rgb[..., 0] - rgb[..., 2] > 60)
    h, w = orange.shape

    def runs(mask_sum, limit):
        positions = [i for i, v in enumerate(mask_sum) if v > limit]
        groups = []
        for p in positions:
            if groups and p - groups[-1][-1] <= 8:  # a rule may print as two close strokes
                groups[-1].append(p)
            else:
                groups.append([p])
        return [(g[0], g[-1]) for g in groups]

    # Current thresholds first (unchanged result for every page that already worked); a faintly
    # printed rule (e.g. Finance Pac p131 column 2 middle) needs a weaker orange or shorter run.
    for redness, fraction in ((60, 0.15), (40, 0.15), (60, 0.10)):
        orange = (rgb[..., 0] > 150) & (rgb[..., 0] - rgb[..., 2] > redness)
        verticals = runs(orange.sum(0), h * fraction)
        if not len(verticals) % 3:
            break
    else:
        raise ValueError(f'unexpected vertical rules {verticals}')
    boxes = []
    for i in range(0, len(verticals), 3):
        left, middle, right = verticals[i:i+3]
        column = orange[:, left[0]:left[1]+1].any(1)
        ys = [y for y in range(h) if column[y]]
        top, bottom = ys[0], ys[-1]
        across = orange[top:bottom, left[1]:right[0]].sum(1)
        header = top + next(y for y in range(40, bottom-top) if across[y] > (right[0]-left[1])*0.8)
        first = (left[1]+4, header+6, middle[0]-2, bottom-4)
        second = (middle[1]+3, header+6, right[0]-3, bottom-4)
        boxes.append({'code': second, 'keys': first} if keys_first else {'code': first, 'keys': second})
    return boxes


def ocr_codes(pdf, page, keys_first=False):
    from PIL import Image
    with tempfile.TemporaryDirectory() as temporary:
        stem = Path(temporary)/'p'
        subprocess.run(['pdftoppm', '-r', '300', '-f', str(page), '-l', str(page), '-png',
                        str(pdf), str(stem)], check=True)
        png = next(Path(temporary).glob('p-*.png'))
        image = Image.open(png)
        result = []
        for box in listing_boxes(png, keys_first):
            crop = Path(temporary)/'crop.png'
            image.crop(box['code']).convert('L').save(crop)
            text = subprocess.run(['tesseract', str(crop), '-', '--psm', '6', '-c',
                                   'tessedit_char_whitelist=0123456789 '],
                                  check=True, capture_output=True, text=True).stdout
            lines = [' '.join(re.findall(r'\d\d', l)) for l in text.splitlines() if l.strip()]
            result.append([l for l in lines if l])
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('transcription', type=Path)
    parser.add_argument('--lengths', default='35,35,30')
    parser.add_argument('--pdf', type=Path)
    parser.add_argument('--page', type=int, help='PDF page number for OCR second reader')
    parser.add_argument('--keys-first', action='store_true', help='printed columns are KEYS | CODE')
    parser.add_argument('--emit', type=Path, help='write listing JSON')
    parser.add_argument('--id')
    parser.add_argument('--printed-page', type=int)
    args = parser.parse_args()
    expected = [int(x) for x in args.lengths.split(',')]
    columns = parse(args.transcription)
    errors = check(columns, expected)
    for e in errors:
        print('MISMATCH', e)
    disagreements = 0
    if args.page:
        ocr = ocr_codes(args.pdf, args.page, args.keys_first)
        if [len(c) for c in ocr] != [len(c) for c in columns]:
            print(f'OCR column lengths {[len(c) for c in ocr]} (navigation only)')
        for ci, (mine, theirs) in enumerate(zip(columns, ocr)):
            for ri, (n, code, keys) in enumerate([r for r in mine if r[1] is not None]):
                other = theirs[ri] if ri < len(theirs) else None
                if other != code:
                    disagreements += 1
                    print(f'OCR-DIFF col {ci+1} row {ri+1} (line {n}): mine {code!r} OCR {other!r}')
    steps = [code for column in columns for _, code, _ in column if code is not None]
    print(f'{args.transcription.name}: {len(steps)} steps, {len(errors)} CODE/KEYS mismatches'
          + (f', {disagreements} OCR disagreements to re-inspect' if args.page else ''))
    if args.emit and not errors:
        listing = {'id': args.id, 'manual_printed_page': args.printed_page,
                   'column_lengths': [len(c) for c in columns], 'steps': steps,
                   'keys': [keys for column in columns for _, code, keys in column if code is not None]}
        args.emit.write_text(json.dumps(listing, indent=2, ensure_ascii=False) + '\n')
    return 1 if errors else 0


if __name__ == '__main__':
    sys.exit(main())
