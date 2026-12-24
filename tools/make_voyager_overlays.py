#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Write the HP-15C keyboard overlays (nui/overlays/voyager): the Aviation Pac's and the Finance Pac's.

The Aviation Pac for the HP-15C (Geoff Quickfall; hpcalc.org) has one overlay as it was produced,
transcribed from a photograph of it: the calculator's keyboard with the programs' names in its own
gold and blue, and "HP15c Aviation Pac" at its bottom left (here "HP 15C AVIATION PAC"). (The pac's user guide shows two overlays
mocked up for the prototype, with names on the number keys' tops; the produced one keeps the keys as
they are.) The gold names stand where the face's gold legends stood (`unlabel`, DY `legend`): the
programs A to E and the conversions over the number keys. The blue ones replace the key fronts' own
blue legends on 7, 8, 9, 4, 5 and 6 (`relabel KEY front`, DY `front`); 6's is two lines, as in the
photograph (DY `front-0.55` and `front+0.55`). The pac's name takes the wordmark's place (`ring
wordmark`; "the pac name, which replaces the HP wordmark, in the same font/size/color as
the wordmark was in", the silver line running up to it as it did to HEWLETT·PACKARD).

The Finance Pac for the HP-15C (hpcalc.org; its notes: "programs in yellow in the overlay are
launched by ... the function key (A to F) or GSB number", "programs in blue ... by GSB
.number") has its overlay in a photograph of the Finance Pac card: the calculator's keyboard with the
programs' names in its own gold and blue, and "HP15c FINANCE" (here "HP 15C FINANCE PAC") where the calculator prints
HEWLETT·PACKARD. The gold names stand where the face's gold legends stood (`unlabel`, DY
`legend`), the blue ones in place of the key fronts' own blue legends (`relabel KEY front`,
DY `front`; "replace the key's own blue legends"), at the face's sizes but where the
picture sets one smaller to fit. The pac's name takes the wordmark's place, as the Aviation Pac's
does (`ring wordmark`).

Sizes are the Adaptive 15C's (pacs/adaptive/faces/15c-adaptive), the face the 15C opens with; each
face declares its overlay-scale.

    python3 tools/make_voyager_overlays.py [--check]
"""
import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))

OUT = ROOT / 'nui/overlays/voyager'
SCALE = 797 / 350                       # the Adaptive face's pixels per overlay size unit

# The Aviation Pac (the overlay's photograph: 1421 x 656 PNG, SHA-256
# e87f3d9cc9035138f85fc0cb3f1ba3c3126ecc1fa296c501847ac2de4255b326). Each gold name with
# the height of its capitals there, in pixels (an ascender's, where it has no capital), and its width:
# condensed (xscale) where the face's keys stand closer for it than the photograph's, so that
# neighbours stay apart. Each is set at the face's size times its share of the calculator's own
# capitals there, as the photograph sets it.
AVIATION_GOLD = {11: ('Lat.Lon Load', 17, 0.9), 12: ('Great Circle', 17, 0.9), 13: ('Inter.Lat', 17, 0.9),
                 14: ('Alt.Corr.', 17, 0.9), 15: ('Fuel Check', 17, 0.9), 17: ('C°→F°', 19, 1), 18: ('F°→C°', 19, 1),
                 19: ('X-H-T WIND', 16, 1), 27: ('hPa→inHg', 19, 0.9), 28: ('inHg→hPa', 19, 0.9),
                 29: ('Km→nm/sm', 19, 0.85), 37: ('m→ft', 19, 1), 38: ('ft→m', 19, 1), 39: ('nm→Km/sm', 19, 1),
                 47: ('Total Time', 20, 1)}
# The blue ones, their lines, capitals and width, condensed to stay on their key.
AVIATION_BLUE = {17: (('Mach→Tas',), 17, 0.81), 18: (('Tas→Mach',), 17, 0.81), 19: (('Mach1→Knot',), 15, 0.77),
                 27: (('P.Alt & D.Alt',), 15, 0.79), 28: (('ISA DEV',), 18, 0.93), 29: (('TAS from', 'IAS&OAT'), 16, 0.93)}
AVIATION_CAPS = {'gold': 19.5, 'blue': 19.6}   # the calculator's own capitals there (MATRIX, LBL; ABS, RTN)
AVIATION_NAME = 'HP 15C AVIATION PAC'    # in the wordmark's lettering
AVIATION_LINES = 0.55                    # a two-line front's lines, each this many ems from the front's line

# The Finance Pac (the card's photograph: 720 x 330, AVIF, SHA-256
# 4a384ba0e27ee168b3761949aed36d2a9816dd19b7b5caffe14430ae16abedf6). Each gold name with the height
# of its capitals there, in pixels; the blue names.
FINANCE_GOLD = {11: ('n', 10), 12: ('i', 10), 13: ('PV', 10), 14: ('PMT', 10), 15: ('FV', 10),
                17: ('%T', 10), 18: ('-TAX', 10), 19: ('DDAYS', 10), 29: ('MDY→Julian', 8), 47: ('wx̄', 10)}
FINANCE_BLUE = {18: ('+TAX', 11), 19: ('DATE+', 11), 28: ('Day of W', 9), 29: ('Jul→MDY', 9), 37: ('NPV', 10)}
FINANCE_CAPS = {'gold': 10, 'blue': 11}   # the calculator's own capitals there (SOLVE, DSE, PMT; DEG, SF, LOG)
FINANCE_NAME = 'HP 15C FINANCE PAC'  # in the wordmark's lettering
SMALLER = 0.85                      # capitals at most this share of the others': a name set smaller to fit


def face(model):
    """The lines of a model's Default face."""
    return (ROOT / f'pacs/adaptive/faces/{model}-adaptive/{model}.face').read_text(encoding='utf-8').splitlines()


def keycap(text):
    """A name in the face's keycap symbols where it has them (the arrow, x-bar); the letters as typed."""
    import keycap_glyphs
    return text.replace('x̄', keycap_glyphs.WHOLE['x̄']).replace('→', keycap_glyphs.GLYPH['→'])


def fmt(v):
    return f'{v:.4f}'.rstrip('0').rstrip('.')


def face_size(ink, code, model='15c'):
    """The size of the face's legend of one ink (gold, blue) at a key, in overlay units."""
    key = None
    for line in face(model):
        if line.startswith('key '):
            key = int(line.split()[1])
        elif key == code and (m := re.match(rf'(?:when key {code} 0 )?text \S+ \S+ (\S+) {ink} ', line)):
            return float(m[1]) / SCALE
    raise SystemExit(f'make_voyager_overlays: the face has no {ink} legend at key {code}')


def fitted(caps, ink, standard):
    """The face's size; smaller in proportion where the picture sets the name smaller than the
    calculator's own legends (more than a pixel's difference at this resolution)."""
    share = caps / FINANCE_CAPS[ink]
    return standard if share > SMALLER else round(standard * share, 2)


def finance(check=False):
    colours = {m[1]: m[2] for line in face('15c')
               if (m := re.fullmatch(r'color (gold|blue) (#\w+)', line))}
    o = ['overlay 1', 'name "Finance Pac"', 'family voyager',
         'description "The HP-15C Finance Pac\'s programs on its keyboard: in gold, A to E and the keys '
         'GSB starts them from; in blue, on their key fronts, those GSB . starts; its name in place of the '
         'wordmark."',
         'source "Transcribed from a photograph of the HP-15C Finance Pac card; the program list in the '
         'Finance Pac\'s notes (hpcalc.org). Generated by tools/make_voyager_overlays.py."',
         f'color gold {colours["gold"]}', f'color blue {colours["blue"]}', 'keep legends']
    gold = face_size('gold', 17)
    for code, (text, caps) in FINANCE_GOLD.items():
        o += [f'unlabel {code}', f'text {code} 0.5 legend {fmt(fitted(caps, "gold", gold))} gold center medium '
              f'"{keycap(text)}"']
    blue = face_size('blue', 17)
    for code, (text, caps) in FINANCE_BLUE.items():
        o += [f'relabel {code} front', f'text {code} 0.5 front {fmt(fitted(caps, "blue", blue))} blue center medium '
              f'"{keycap(text)}"']
    o.append(f'ring wordmark "{FINANCE_NAME}"')
    return write('finance-pac', '\n'.join(o) + '\n', check)


def write(stem, text, check):
    path = OUT / f'{stem}.nov'
    if check:
        return path.exists() and path.read_text(encoding='utf-8') == text
    OUT.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding='utf-8')
    return True


def aviation(check=False):
    colours = {m[1]: m[2] for line in face('15c') if (m := re.fullmatch(r'color (gold|blue) (#\w+)', line))}
    o = ['overlay 1', 'name "Aviation Pac"', 'family voyager',
         'description "The HP-15C Aviation Pac\'s overlay: its programs\' names in gold over A to E and the '
         'number keys, its conversions in blue on the fronts of 4 to 9, and its name in place of the wordmark."',
         'source "Geoff Quickfall\'s HP-15C Aviation Pac (hpcalc.org), transcribed from a photograph of its '
         'overlay as produced. Generated by tools/make_voyager_overlays.py."',
         f'color gold {colours["gold"]}', f'color blue {colours["blue"]}', 'keep legends']
    def shared(caps, ink):      # the face's size, by the photograph's share of the calculator's capitals
        return fmt(round(face_size(ink, 17) * min(1, caps / AVIATION_CAPS[ink]), 2))

    def condensed(xscale):
        return '' if xscale == 1 else f' xscale {fmt(xscale)}'

    for code, (text, caps, xscale) in AVIATION_GOLD.items():
        o += [f'unlabel {code}', f'text {code} 0.5 legend {shared(caps, "gold")} gold center medium{condensed(xscale)} '
              f'"{keycap(text)}"']
    for code, (lines, caps, xscale) in AVIATION_BLUE.items():
        size = shared(caps, 'blue')
        o.append(f'relabel {code} front')
        for i, text in enumerate(lines):
            dy = 'front' if len(lines) == 1 else f'front{(2 * i - 1) * AVIATION_LINES:+g}'
            o.append(f'text {code} 0.5 {dy} {size} blue center medium{condensed(xscale)} "{keycap(text)}"')
    o.append(f'ring wordmark "{AVIATION_NAME}"')
    return write('aviation-pac', '\n'.join(o) + '\n', check)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--check', action='store_true', help='fail if a file is not what this writes')
    a = ap.parse_args()
    stale = [] if aviation(a.check) else ['aviation-pac']
    stale += [] if finance(a.check) else ['finance-pac']
    if stale:
        sys.exit('stale: ' + ', '.join(f'nui/overlays/voyager/{s}.nov' for s in stale) +
                 ' (run tools/make_voyager_overlays.py)')
    if not a.check:
        print('wrote aviation-pac.nov, finance-pac.nov')


if __name__ == '__main__':
    main()
