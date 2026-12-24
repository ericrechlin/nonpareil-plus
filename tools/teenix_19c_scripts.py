#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Translate the HP-29C example scripts of the HP-19C/HP-29C books into HP-19C
scripts (pacs/programs-teenix/README.md).

The books are written for both calculators: same programs, same examples. The
two keyboards differ, so a 29C key sequence is translated key by key:

- Unshifted keys and digits carry the same legend on both models.
- After f or g, the shifted function generally follows the key's legend.
  The ROMs and the books' paired listings give these 19C display formats:
  f GSB (16 13 n) is FIX n, f GTO (16 14 n) is SCI n, and f SST (16 15 n)
  is ENG n. The 29C uses f SST, f GSB, and f GTO for those same functions.
  RTN is g GSB and LBL is g GTO on both. g SST (BST, not programmable)
  was not derived, so it is refused.

The table was derived on the emulated calculators, not from memory: each 29C
f/g key was keyed into the 29C as a one-step program, its program memory read
back on the 19C (the two share the encoding), and the 19C's printer named the
step in TRACE mode (for example 29C g CLx -> 19C 25 24 -> "DEG").

A 19C script may add only what the 19C's printer needs: "switch: 2 P" (print
mode), "keys: PRTx" (a result the book's user printed), "print:" checks of the
book's tape, extra "wait:" lines, comments and source lines, plus explicit
"# 19C instead of:" substitutions (see essential()). --check strips
exactly those from both sides and requires the rest (every key and every
display check) to equal the translation of the 29C script.

usage: teenix_19c_scripts.py --write DIR...  create missing 19C scripts (../19c/)
       teenix_19c_scripts.py --check DIR...  compare every 19C script with its 29C one
(each DIR a book's 29c/ folder)
"""
import os
import re
import sys

LEGEND29 = {'#11': 'SST', '#12': 'GSB', '#13': 'GTO', '#14': 'f', '#15': 'g', '#21': 'x≷y',
            '#22': 'R↓', '#23': 'STO', '#24': 'RCL', '#25': 'Σ+', '#31': 'ENTER↑', '#32': 'CHS',
            '#33': 'EEX', '#34': 'CLx', '#41': '−', '#42': '7', '#43': '8', '#44': '9', '#51': '+',
            '#52': '4', '#53': '5', '#54': '6', '#61': '×', '#62': '1', '#63': '2', '#64': '3',
            '#71': '÷', '#72': '0', '#73': '.', '#74': 'R/S'}
# Translate physical keys by their format action on each ROM.
F_TOP_ROW = {
    'SST': 'GSB',  # FIX
    'GSB': 'GTO',  # SCI
    'GTO': 'SST',  # ENG
}


def translate_keys(text):
    out, shifted = [], None
    for tok in text.split():
        legend = LEGEND29.get(tok, tok)
        if shifted == 'f' and legend in F_TOP_ROW:
            legend = F_TOP_ROW[legend]
        elif shifted == 'g' and legend == 'SST':
            raise SystemExit(f'g SST (BST) has no derived 19C equivalent: {text!r}')
        out.append(legend)
        shifted = legend if legend in ('f', 'g') else None
    return ' '.join(out)


def translate(script, name):
    lines = []
    for line in script.splitlines():
        if line.startswith('model:'):
            lines.append('model: 19c')
            continue
        if line.startswith('keys:'):
            body = line[len('keys:'):]
            keys, sep, check = body.partition('=>')
            line = 'keys: ' + translate_keys(keys) + (('  => ' + check.strip()) if sep else '')
        elif line.startswith('stop:') and line[5:].strip():
            line = 'stop: ' + translate_keys(line[5:])
        lines.append(line)
    if not script.startswith('model: 29c'):
        raise SystemExit(f'{name}: not a 29C script')
    # The provenance line goes after the script's own source lines.
    i = max(k for k, l in enumerate(lines) if l.startswith(('model:', 'source:'))) + 1
    lines.insert(i, 'source: the HP-29C script of the same example, translated key by key to the 19C '
                    'keyboard by tools/teenix_19c_scripts.py')
    return '\n'.join(lines) + '\n'


MARK = '# 19C instead of: '


def essential(text):
    """The lines a 19C script must share with its translated 29C script.

    Where a book's 19C example genuinely differs from its 29C one (Mechanical
    06 prints the stack with PRST where the 29C reviews it with R-down), a
    run of "# 19C instead of: LINE" comments names the translated 29C lines
    that the single 19C line after them replaces; the check then compares
    the named lines, so the substitution is explicit in the script."""
    keep, pending = [], []
    for line in text.splitlines():
        if line.startswith(MARK):
            pending.append(line[len(MARK):].strip())
            continue
        if not line.strip() or line.startswith(('#', 'source:', 'print:', 'switch: 2 ', 'wait:')):
            continue
        if line.strip() == 'keys: PRTx' and not pending:
            continue
        if pending:
            keep += pending
            pending = []
            continue
        keep.append(line.strip())
    return keep


def main(mode, dirs):
    bad = 0
    for d in dirs:
        out = os.path.join(os.path.dirname(os.path.normpath(d)), '19c')
        n = 0
        for f in sorted(os.listdir(d)):
            if not f.endswith('.script') or re.search(r'[ -]example( \d+)?\.script$', f):
                continue
            if not os.path.exists(os.path.join(out, f[:-len('.script')] + '.txt')):
                print(f'{d}: no 19C listing for {f}', file=sys.stderr)
                continue
            with open(os.path.join(d, f), encoding='utf-8') as fh:
                want = translate(fh.read(), f)
            target = os.path.join(out, f)
            if mode == '--write':
                if not os.path.exists(target):
                    with open(target, 'w', encoding='utf-8') as fh:
                        fh.write(want)
                    n += 1
                continue
            if not os.path.exists(target):
                print(f'MISSING {target}')
                bad += 1
                continue
            with open(target, encoding='utf-8') as fh:
                have = fh.read()
            if essential(have) != essential(want):
                a, b = essential(have), essential(want)
                k = next((i for i in range(min(len(a), len(b))) if a[i] != b[i]), min(len(a), len(b)))
                print(f'DIFFERS {target}: 19C has {a[k] if k < len(a) else "(end)"!r}, '
                      f'the translated 29C script {b[k] if k < len(b) else "(end)"!r}')
                bad += 1
            n += 1
        print(f'{out}: {n} scripts {"written" if mode == "--write" else "checked"}')
    return 1 if bad else 0


if __name__ == '__main__':
    if len(sys.argv) < 3 or sys.argv[1] not in ('--write', '--check'):
        raise SystemExit(__doc__)
    sys.exit(main(sys.argv[1], sys.argv[2:]))
