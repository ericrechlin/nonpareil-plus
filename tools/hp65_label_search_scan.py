#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""List HP-65 programs whose behaviour depends on the in-program label-search rule.

A label key A-E executed inside a program is a subroutine call; the controller
searches from the top of memory (Owner's Handbook rev. 7/74 p.76). Keyboard keys
and GTO search forward from the pointer. The two rules give different targets
only when the called letter has two or more LBL definitions and a forward
search from the call site (wrapping) reaches a definition other than the first.
The scan reports those calls as CHANGES; calls to duplicated labels whose
targets agree are listed as 'same target'. Input: .prog cards
(PROG n / keycodes) and *.transcription.txt listings; default = all HP-65
collections under pacs/.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LETTERS = {'11': 'A', '12': 'B', '13': 'C', '14': 'D', '15': 'E'}


def steps_of(path):
    text = path.read_text().splitlines()
    if path.suffix == '.prog':
        return [l.strip() for l in text[1:] if l.strip()]
    return [l.split('|')[0].strip() for l in text if '|' in l and not l.startswith('#')]


def scan(steps):
    defs, calls = {}, []
    for i, code in enumerate(steps):
        prev = steps[i - 1] if i else None
        if code in LETTERS:
            if prev == '23':
                defs.setdefault(LETTERS[code], []).append(i + 1)
            elif prev not in ('22', '31', '32', '35'):     # not GTO or a shifted key
                calls.append((i + 1, LETTERS[code]))
    out = []
    for step, letter in calls:
        where = defs.get(letter, [])
        if len(where) > 1:
            forward = next((d for d in where if d > step), where[0])   # forward search, wrapping
            out.append((step, letter, where, forward != where[0], forward))
    return out


def main():
    paths = [Path(p) for p in sys.argv[1:]] or sorted(
        list(ROOT.glob('pacs/cards-hp65-*/*.prog')) +
        list(ROOT.glob('pacs/verification-hp65-*/transcriptions/*.transcription.txt')))
    changed = same = 0
    for path in paths:
        found = scan(steps_of(path))
        if found:
            differs = any(f[3] for f in found)
            changed += differs; same += not differs
            print(('CHANGES ' if differs else 'same target ') + f'{path.relative_to(ROOT) if path.is_relative_to(ROOT) else path}: ' + '; '.join(
                f'step {s} calls {l} (LBL {l} at {",".join(map(str, d))}; forward -> {fw}, top -> {d[0]})'
                for s, l, d, _, fw in found))
    print(f'{len(paths)} programs scanned; {changed} whose behaviour changes, '
          f'{same} with duplicated-label calls that resolve identically')
    return changed


if __name__ == '__main__':
    main()
