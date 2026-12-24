#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Topcat legends and key travel of the default faces.

    test_adaptive_topcat_legends.py

1. Every Topcat key, the paper advance included, moves 7 units when pressed, but the HP-97's small
   keys at its left, which move 6.
2. The → of the HP-91's P→R and R→P and of the HP-97's →P, →R, D→R and R→D is the R↓ arrow turned to
   point right: as long as the R↓ arrow is tall and as tall as it is wide (on the HP-97, in proportion
   to the legend's em), and it stands clear of the letters beside it.
3. The x and y of CL x, PRINT x and x⇄y on the HP-91, HP-92 and HP-97 are the emboldened math
   letters, and the Σ of the HP-91's and HP-92's Σ+ and %Σ and of the HP-95C's Σ+ is drawn bold: no
   font glyph is left for them.
4. The HP-92's BEGIN/NOTE and END/BOND rules are 3.2 units thick.
5. The HP-97 tray keeps its original palette and its measured front-to-back rim height.
"""

from pathlib import Path
import re
import sys

FACES = Path(__file__).resolve().parents[1] / 'pacs/adaptive/faces'

X, Y, SIGMA, RIGHT = '\ue103', '\ue104', '\ue106', '\ue108'
EPSILON = 1e-3


class Face:
    def __init__(self, path):
        self.text = path.read_text(encoding='utf-8')
        self.keys = {int(m[1]): tuple(map(float, m.groups()[1:])) for m in
                     re.finditer(r'^key (-?\d+) (\S+) (\S+) (\S+) (\S+)', self.text, re.M)}
        self.items = []  # (key condition or None, command, body); path continuations joined
        for line in self.text.splitlines():
            m = re.match(r'^(?:when key (-?\d+) ([01]) )?(.*)$', line)
            body = m[3]
            if body.startswith('path+ ') and self.items:
                cond, kind, prev = self.items[-1]
                self.items[-1] = (cond, kind, prev + ' ' + body[6:])
            else:
                self.items.append(((int(m[1]), int(m[2])) if m[1] else None, body.split(' ', 1)[0], body))

    def legend_paths(self, box):
        """Bounds of the legend paths (named inks) at rest inside box (l, t, r, b)."""
        found = []
        for cond, kind, body in self.items:
            if kind != 'path' or (cond and cond[1]) or body.split()[1].startswith(('#', 'gradient')):
                continue
            nums = [float(v) for v in re.findall(r'-?\d+(?:\.\d+)?', body[body.index(' M '):])]
            bounds = min(nums[0::2]), min(nums[1::2]), max(nums[0::2]), max(nums[1::2])
            if box[0] <= bounds[0] and bounds[2] <= box[2] and box[1] <= bounds[1] and bounds[3] <= box[3]:
                found.append(bounds)
        return found

    def texts(self, box):
        return [body for cond, kind, body in self.items if kind == 'text' and not (cond and cond[1])
                and box[0] <= float(body.split()[1]) <= box[2] and box[1] <= float(body.split()[2]) <= box[3]]

    def cap(self, code):
        x, y, w, h = self.keys[code]
        return (x, y, x + w, y + h)

    def below(self, code):
        x, y, w, h = self.keys[code]
        return (x - 12, y + h, x + w + 12, y + h + 45)


def main():
    faces = {model: Face(FACES / f'{model}-adaptive' / f'{model}.face') for model in ('91', '92', '95c', '97')}
    failures = []

    # Compare the HP-97's long rim, excluding the taller left recess.
    rim_heights = [float(body.split()[4]) for _, kind, body in faces['97'].items
                   if kind == 'rect' and body.endswith('gradient #28241e #6a6353')]
    if len(rim_heights) != 2 or abs(min(rim_heights) - 101.45) > 0.01:
        failures.append('97: card tray needs the original gradient and a 101.45-unit main rim')
    if 'color card_slot #3b372d' not in faces['97'].text:
        failures.append('97: card tray needs the original floor color')

    for model, face in faces.items():
        travels = re.findall(r'^.*\bkey (-?\d+) .* travel (\S+) (\S+)$', face.text, re.M)
        wrong = [(code, dx, dy) for code, dx, dy in travels
                 if (dx, dy) != ('0', '6' if model == '97' and 0 < int(code) < 255 else '7')]
        if not travels or wrong:
            failures.append(f'{model}: key travel {wrong}, expected 0 7 (0 6 on the HP-97\'s small keys)')

    for model, down, arrows in (('91', -12, [(24, 'cap'), (34, 'cap')]),
                                ('97', -31, [(34, 'cap'), (44, 'cap'), (45, 'below'), (46, 'below')])):
        face = faces[model]
        [(dl, dt, dr, db)] = face.legend_paths(face.cap(down))
        for code, part in arrows:
            box = face.cap(code) if part == 'cap' else face.below(code)
            paths = face.legend_paths(box)
            if len(paths) != 1:
                failures.append(f'{model} key {code}: {len(paths)} drawn arrows')
                continue
            [(al, at, ar, ab)] = paths
            scale = (ar - al) / (db - dt)
            if model == '91' and abs(scale - 1) > EPSILON:
                failures.append(f'{model} key {code}: the arrow is {scale:.4f} of the R↓ arrow, expected 1')
            if abs((ab - at) / (dr - dl) - scale) > EPSILON:
                failures.append(f'{model} key {code}: the arrow is not the R↓ arrow turned')
            if any(RIGHT in body.split('"')[1] for body in face.texts(box)):
                failures.append(f'{model} key {code}: a → glyph is left')

    for model, codes, glyphs in (('91', (-51, -14, -11), (X, Y)), ('92', (-51, -14, -11), (X, Y)),
                                 ('97', (-51, -14, -41), (X, Y)), ('91', (32, 43), (SIGMA,)),
                                 ('92', (44, -63), (SIGMA,)), ('95c', (67,), (SIGMA,))):
        face = faces[model]
        for code in codes:
            box = face.cap(code)
            left = [body for body in face.texts(box) if any(g in body.split('"')[1] for g in glyphs)]
            if left or not face.legend_paths(box):
                failures.append(f'{model} key {code}: {left or "no drawn letters"}')

    rules = re.findall(r'^line \S+ \S+ \S+ \S+ (\S+) #353027$', faces['92'].text, re.M)
    if rules != ['3.2', '3.2']:
        failures.append(f'92: BEGIN/NOTE and END/BOND rules {rules}, expected 3.2 units each')

    for model, face in faces.items():
        lines = face.text.splitlines()
        tracks, labels, waiting = {}, {}, None
        for i, line in enumerate(lines):
            f = line.split()
            if f[:1] == ['switch']:
                waiting = int(f[1])
            elif f[:1] == ['rect'] and waiting is not None:
                tracks[waiting] = float(f[2]) + float(f[4]) / 2   # the first rect drawn is the track
                waiting = None
            elif f[:1] == ['switchlabel']:
                number, position = int(f[1]), int(f[2])
                marks = []                                         # the ink drawn for this label
                for back in reversed(lines[:i]):
                    g = back.split()
                    if g[:1] == ['switchlabel'] or g[:1] == ['switch'] or g[:1] == ['rect']:
                        break
                    if g[:1] == ['text'] and '#343027' in g:
                        marks.append(('word', float(g[2])))
                    if g[:1] == ['line'] and g[-1] == '#353027':
                        marks.append(('rule', float(g[2])))
                labels.setdefault(number, []).append((position, float(f[4]) + float(f[6]) / 2, marks))
        if not tracks:
            failures.append(f'{model}: no switches')
        for number, entries in labels.items():
            last = max(position for position, _, _ in entries)
            for position, box, marks in entries:
                if position not in (0, last):
                    continue                                       # ALL, TRACE and GRD: above or below
                rule = [y for kind, y in marks if kind == 'rule']
                middles = rule or [y for kind, y in marks if kind == 'word']
                for what, y in [('box', box)] + [('ink', y) for y in middles]:
                    if abs(y - tracks[number]) > EPSILON:
                        failures.append(f'{model}: switch {number} label {position} {what} middle {y:g}, '
                                        f'the track\'s {tracks[number]:g}')
                if not middles:
                    failures.append(f'{model}: switch {number} label {position} has no ink')

    for failure in failures:
        print('FAIL', failure)
    if failures:
        return 1
    print('PASS Topcat keys travel 7 units (the HP-97\'s small keys 6); six → are the R↓ arrow turned; '
          'bold x and y on the HP-91, HP-92 and HP-97, Σ bold on the HP-91, HP-92 and HP-95C; '
          'the HP-92 switch rules are 3.2 units thick; '
          'the labels beside every switch centered on its track')
    return 0


if __name__ == '__main__':
    sys.exit(main())
