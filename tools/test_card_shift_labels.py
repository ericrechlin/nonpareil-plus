#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Every gold (shifted) label of an HP-67/97 card names a shifted label of its program.

A gold label over key K (the f: row of pacs/card-vector/*.cards, or "f:" in a
manifest label) says that f K runs something, so the program on the card must
hold LBL k. Each card's program is read through the stock HP-97 ROM from the
card files themselves (np-pac-listing-print --cards), both sides together.

This finds transcription mistakes such as a hand-lettered two-line label read as
a gold line over a white one (calendars-13's "New Moon"
and "Full Moon"). What the original card prints decides, so the gold labels below
are kept, each for a reason; a new one fails until it is looked at the same way.

    python3 tools/test_card_shift_labels.py <np-pac-listing-print> <97.kml>
"""
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GLYPHS = ROOT / 'pacs/manual-transcription/hp97-printer-glyphs.txt'
KEYS = 'ABCDE'

# (card id of the first side, key): why the gold label stays without LBL k.
HP_PRINTED = 'HP prints it in gold on the original card'
OTHER_CARD = 'a two-card program: the label names a function of its other card'
UL_OPEN = "the original card's drawing is not one key's two-line label; left open"
UL_INSTRUCTIONS = ("the book's User Instructions key it as f B (step 3', the barometer's P_A), and the drawing "
                   "puts it over the B label; the program as printed (51 steps) has no LBL b")
KEPT = {
    ('MA03A', 'A'): HP_PRINTED + ' ("P?")',
    ('anesthesia-12-1', 'B'): UL_INSTRUCTIONS,
    ('NAV03', 'A'): HP_PRINTED + ' ("Print?")',
    ('ST20A', 'C'): HP_PRINTED + ' ("inf:", the heading of f D and f E)',
    **{(card, k): OTHER_CARD for card, keys in (
        ('ME1-10A1', 'BC'), ('ME1-10A2', 'A'), ('ME1-23A2', 'ABCDE'),
        ('ST08A1', 'CD'), ('ST08A2', 'AB'), ('ST14A1', 'ABC')) for k in keys},
    **{(card, k): UL_OPEN for card, keys in (
        ('aero-10-1', 'E'), ('antennas-08-1', 'D'), ('calendars-10-1', 'D'),
        ('chemistry-11-1', 'ABCDE'), ('eelab-10-1', 'DE'), ('geometry-10-1', 'AC'),
        ('medical-04-1', 'C'), ('optics-03-1', 'A'), ('optics-06-1', 'B'),
        ('pmbonds-02-1', 'D'), ('realestate-03-1', 'BCDE'), ('taxes-12-1', 'A'),
        ('taxes1978-12-1', 'A')) for k in keys},
}


def vector_gold(path):
    rows, cur = {}, None
    for line in path.read_text(encoding='utf-8').splitlines():
        if line.startswith('['):
            cur = rows.setdefault(line.strip('[]'), [''] * 5)
        elif cur is not None and line.startswith('f:'):
            cur[:] = ([s.strip() for s in line[2:].strip().split('|')] + [''] * 5)[:5]
    return rows


def manifest_gold(text):
    t = (text or '').lstrip()
    for sep in ('; f:', '\nf:'):
        if sep in t:
            return t.split(sep, 1)[1].strip()
    return t[2:].strip() if t.startswith('f:') else ''


def sides(directory, file):
    """The card's sides in order: (first side's file, second's or None)."""
    m = re.match(r'(.*?)(-[12])?\.xml$', file)
    base, side = m.group(1), m.group(2)
    if side == '-2':
        first = directory / (base + '-1.xml')
        return (first if first.exists() else directory / (base + '.xml')), directory / file
    second = directory / (base + '-2.xml')
    return directory / file, (second if second.exists() else None)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    tool, kml = sys.argv[1:]
    labels, failures, checked, kept = {}, [], 0, set()
    with tempfile.TemporaryDirectory() as tmp:
        def program_labels(first, second):
            key = (first, second)
            if key not in labels:
                out = Path(tmp) / f'{len(labels)}.txt'
                r = subprocess.run([tool, '--cards', kml, str(first), str(second) if second else '-',
                                    str(out), str(GLYPHS)], capture_output=True, text=True)
                if r.returncode:
                    sys.exit(f'{first.name}: {r.stderr.strip()}')
                labels[key] = set(re.findall(r'\*LBL([a-e])', out.read_text()))
            return labels[key]

        manifests = sorted((ROOT / 'pacs').glob('cards-hp67-97-*/manifest.xml')) + \
            sorted((ROOT / 'pacs').glob('cards-hp6[7]-standard/manifest.xml')) + \
            sorted((ROOT / 'pacs').glob('cards-hp97-standard/manifest.xml'))
        for manifest in manifests:
            directory = manifest.parent
            vector = ROOT / 'pacs/card-vector' / (directory.name + '.cards')
            vgold = vector_gold(vector) if vector.exists() else {}
            for card in ET.parse(manifest).getroot().iter('card'):
                ident, file = card.findtext('id'), card.findtext('file')
                mgold = {l.get('key'): manifest_gold(l.text) for l in card.findall('label')}
                gold = {k for i, k in enumerate(KEYS) if vgold.get(ident, [''] * 5)[i] or mgold.get(k)}
                if not gold:
                    continue
                first, second = sides(directory, file)
                have = program_labels(first, second)
                checked += 1
                # the exceptions name the first side: X for X-2, X-1 for X-2 on the Users' Library
                firsts = {ident, re.sub(r'-2$', '', ident), re.sub(r'-2$', '-1', ident)}
                for k in sorted(gold):
                    if k.lower() in have:
                        continue
                    hit = [(f, k) for f in firsts if (f, k) in KEPT]
                    if hit:
                        kept.update(hit)
                        continue
                    failures.append(f'{directory.name} {ident} {k}: gold label '
                                    f'{vgold.get(ident, [""] * 5)[KEYS.index(k)] or mgold.get(k)!r} '
                                    f'but the program has no LBL {k.lower()}')
    stale = sorted(set(KEPT) - kept)
    for card, k in stale:
        failures.append(f'{card} {k}: listed as kept, but no longer a gold label without LBL {k.lower()}')
    for line in failures:
        print('FAIL', line)
    print(f'{checked} card sides with gold labels, {len(kept)} reviewed exceptions, {len(failures)} failures')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
