#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The legends of a default face against the independent transcription of HP's keyboard figure.

    test_face_legends.py MODEL

Every face of the model (portrait, landscape and its variants) is read as it is shipped, with all keys
released. Each key's legends must have the characters of the transcription, in its inks, on the key or beside
it; no other text may stand on or beside a key; and the switch labels and bracket headings must be there.
A sign drawn as an outline (an arrow, Σ, π, a dot) has no character to read: it may be missing where the key
has an outline in the legend's ink. Not compared: the size and the height of a legend's pieces (a raised 2 reads
as 2), and spaces.
"""
import collections
import re
import sys
import unicodedata
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
try:
    import face_fonts
    import keycap_glyphs
except ImportError as missing:
    print('SKIP:', missing)
    sys.exit(77)

MODEL = sys.argv[1]
DIR = ROOT / f'pacs/adaptive/faces/{MODEL}-adaptive'
SAME_KEYBOARD = {'25c': '25', '41cv': '41c', '41cx': '41c'}
DARK = ('black', 'digit_ink', 'dark_ink', 'ink', 'blue_key_ink', 'g_ink')
NO_LEGEND = (255, 200)                                  # the paper advance; the DM41-style display's own key
DRAWN = set('↑↓→←⇄≷Σπxy·.:-÷√*')               # signs some faces draw as outlines
if MODEL == '67':
    DRAWN.add('f')                                       # the f of GSB f and LBL f, traced
# Where the face follows HP's photograph and the transcription the handbook's figure: (row, column): fields.
FG_DARK = {(1, 4): dict(ink='black'), (1, 5): dict(ink='black')}
LAST_X = {(7, 3): dict(beside='gold:LAST x')}
E38 = {(2, 4): dict(ink='black'), (2, 5): dict(ink='black'), (3, 1): dict(front='blue:LAST x'),
       (3, 4): dict(front='blue:CLP')}
PHOTOGRAPH = {
    '19c': {(1, 6): dict(ink='black'), (2, 5): dict(ink='black'), (1, 3): dict(beside='gold:FIX'),
            (1, 4): dict(beside='gold:SCI'), (1, 5): dict(beside='gold:ENG')},
    '25': FG_DARK, '29c': FG_DARK, '27': {(1, 4): dict(ink='black')},
    '31e': {(2, 4): dict(beside='gold:LAST x'), (2, 5): dict(ink='black')},
    '32e': FG_DARK, '33c': FG_DARK | LAST_X, '33e': FG_DARK | LAST_X,
    '34c': FG_DARK
    | {place: dict(ink='black', front=f'black:{front}') for place, front in {
        (1, 1): 'DSP I', (1, 2): 'RTN', (1, 3): 'LBL', (2, 1): 'x≷(i)', (2, 2): 'DEL', (2, 3): 'BST',
        (2, 4): 'SST', (3, 1): 'MANT', (3, 2): 'INT', (3, 3): 'FRAC', (3, 4): 'ABS'}.items()}
    | {(4, column): dict(beside=f'gold:{name} | blue:⁻¹') for column, name in ((2, 'SIN'), (3, 'COS'), (4, 'TAN'))}
    | {(7, 2): dict(beside='gold:∫ʸₓ')},
    '37e': {(2, 5): dict(ink='black')}, '38c': E38, '38e': E38,
    '70': {(8, 4): dict(cap='CLx')},
    '55': {(5, 1): dict(beside='gold:DEG'), (6, 1): dict(beside='gold:RAD'), (7, 1): dict(beside='gold:GRD'),
           (4, 4): dict(beside='gold:CL R | blue:CL .R')},
    '12c-portrait': {36: dict(beside='gold:CLEAR PREFIX')},
    # The 41's landscape face: short names on USER and PRGM, a blue ALPHA key, f on the gold key.
    **{f'41c{which}-landscape{style}': {(1, 2): dict(cap='USR'), (1, 3): dict(cap='PGM'), (1, 4): dict(cap=''),
                                        (4, 1): dict(cap='f', ink='#151515'), (5, 1): dict(cap='ENTER')}
       for which in ('', 'v', 'x') for style in ('', '-dmstyle')},
    **{f'41c{which}-blanknut-landscape': {(1, 2): dict(cap='USR'), (1, 3): dict(cap='PGM'), (1, 4): dict(cap='')}
       for which in ('', 'v', 'x')},
    '97': {(1, 6): dict(ink='black'), (5, 5): dict(beside='gold:%CH')},
}
WINDOW = {'65': ('1/x', '√x', 'yx', 'R↓', 'x≷y')}            # printed above A-E, where a card's legends stand
WINDOW['67'] = WINDOW['65']
SHORT = {'DISPLAY': 'DSP', 'PRINT': 'PRT'}                 # the HP-10's switches
failures = []


def plain(text):
    """The characters of a legend: no spaces, raised and lowered characters as their plain ones."""
    text = unicodedata.normalize('NFKD', text.replace('\u2212', '-').replace('\u207b', '-'))
    return ''.join(c for c in text if not c.isspace())


def transcription(name):
    """Keys in reading order (or by key code), and the switch labels and bracket headings."""
    code_keyed = ROOT / f'tests/hp{name}-keyboard-legends.tsv'
    path = code_keyed if code_keyed.is_file() else ROOT / f'tests/faces/{name}-legends.tsv'
    keys, extra = {}, dict(switch=[], bracket=[], other=[])
    for line in path.read_text(encoding='utf-8').splitlines():
        f = line.split('\t')
        if f[0] in extra:
            extra[f[0]].append(f[1:])
            continue
        if not f[0].isdigit():
            continue
        f = ['' if x == '-' else x for x in f] + [''] * 4
        if name == '67':                                         # row, column, cap, front, gold and blue below
            keys[int(f[0]), int(f[1])] = dict(cap=f[2], ink=None, front=f'black:{f[3]}' if f[3] else '', beside=' | '.join(
                f'{ink}:{s}' for ink, s in (('gold', f[4]), ('blue', f[5])) if s))
        elif name[-1] == 'c' and code_keyed.is_file():             # code, cap, above, front
            keys[int(f[0])] = dict(cap=f[1], ink=None, front=f'blue:{f[3]}' if f[3] else '',
                                   beside=f'gold:{f[2]}' if f[2] else '')
        elif code_keyed.is_file() or name == '41c':              # row, column, cap, above, front
            keys[int(f[0]), int(f[1])] = dict(cap=f[2], ink=None, front=f'blue:{f[4]}' if f[4] else '',
                                              beside=f'gold:{f[3]}' if f[3] else '')
        elif name == '01':                                       # row, column, cap, ink, above
            keys[int(f[0]), int(f[1])] = dict(cap=f[2], ink=f[3], front='', beside=f'gold:{f[4]}' if f[4] else '')
        else:                                                    # row, column, cap, ink, above, front, below
            below = f[6] if re.match(r'\w+:', f[6]) else ''
            keys[int(f[0]), int(f[1])] = dict(cap=f[2], ink=f[3].replace('dark', 'black'), front=f[5],
                                              beside=' | '.join(x for x in (f[4], below) if x))
    return keys, extra


def read(text):
    """Keys and texts of a face, all keys released."""
    keys, texts, paths = {}, [], []
    for line in text.splitlines():
        t = line.split()
        if t[:1] == ['key']:
            keys[int(t[1])] = tuple(map(float, t[2:6]))
            continue
        if t[:2] == ['when', 'key']:
            if t[3] != '0':
                continue
            t, owner = t[4:], int(t[2])
        else:
            t, owner = (t[3:] if t[:1] == ['when'] else t), None
        if t[:1] == ['path'] and not t[1].startswith(('#', 'gradient')):
            points = [float(v) for v in re.findall(r'-?\d+(?:\.\d+)?', line.split(' M ', 1)[1])]
            cx, y = (min(points[0::2]) + max(points[0::2])) / 2, (min(points[1::2]) + max(points[1::2])) / 2
            if 'uniform' in t:
                cx, y = map(float, t[t.index('uniform') + 1:t.index('uniform') + 3])
            paths.append(dict(cx=cx, y=y, ink=t[1].split('__')[0], s=None, owner=owner))
        if t[:1] == ['ellipse'] and t[5] == 'fill' and not t[6].startswith('#') and 'uniform' in t:
            cx, y = map(float, t[t.index('uniform') + 1:t.index('uniform') + 3])
            paths.append(dict(cx=cx, y=y, ink=t[6], s=None, owner=owner))
        if t[:1] != ['text']:
            continue
        s = line[line.index('"') + 1:line.rindex('"')]
        weight = {'bold': True, 'medium': 'medium'}.get(t[6], False)
        x, y, size = map(float, t[1:4])
        w = face_fonts.advance(s, size, weight, bold_symbols=weight is True)
        cx = x + {'left': w / 2, 'right': -w / 2}.get(t[5], 0)
        if 'uniform' in t:                                       # a legend in pieces: the whole legend's place
            cx, y = map(float, t[t.index('uniform') + 1:t.index('uniform') + 3])
        s = keycap_glyphs.decode(s).translate(getattr(face_fonts, 'MEMORY_OPERATOR_NAMES', {}))
        texts.append(dict(cx=cx, y=y, ink=t[4].split('__')[0], s=s, owner=owner))
    return {c: box for c, box in keys.items() if c not in NO_LEGEND}, texts + paths


def in_reading_order(keys):
    """Key codes as the transcriptions number them: rows from the top, a desktop model's left block first."""
    centres = sorted({round(x + w / 2) for x, _, w, _ in keys.values()})
    split = max(zip(centres, centres[1:]), key=lambda p: p[1] - p[0]) if MODEL in ('91', '92', '95c', '97') else (0, 0)
    order = []
    for block in (0, 1):
        codes = [c for c, (x, _, w, _) in keys.items() if (x + w / 2 > sum(split) / 2) == block]
        rows = []
        for c in sorted(codes, key=lambda c: keys[c][1]):
            if rows and keys[c][1] - keys[rows[-1][0]][1] < 0.4 * keys[c][3]:
                rows[-1].append(c)
            else:
                rows.append([c])
        order += [c for row in rows for c in sorted(row, key=lambda c: keys[c][0])]
    return order


def counted(parts, one_ink):
    """Characters by ink; an outline counts under None."""
    out = collections.Counter()
    for ink, s in parts:
        ink = 'black' if ink in DARK else {'copper': 'gold'}.get(ink, ink)
        if one_ink and ink in ('black', 'white'):
            ink = 'cap'
        out.update((ink, c) for c in (plain(s) if s is not None else [None]))
    return out


def fields(text):
    return [tuple(part.split(':', 1)) for part in text.split(' | ') if part]


def check_face(stem, text, by_code, extra):
    """Compare one face's text; the number of legends compared. Adds what is wrong to `failures`."""
    keys, texts = read(text)
    if set(keys) != set(by_code):
        failures.append(f'{stem}: keys {sorted(set(keys) ^ set(by_code))} differ from the transcription')
        return 0
    below = MODEL in ('67', '91', '92', '95c', '97')
    on, beside, rest = collections.defaultdict(list), collections.defaultdict(list), []
    headings = {plain(b[0]) for b in extra['bracket']} | {'LIST:', 'PRINT:'}
    for t in texts:
        inside = [c for c, (x, y, w, h) in keys.items() if x <= t['cx'] <= x + w and y <= t['y'] <= y + h]
        near = [((t['y'] - y - h) if below else (y - t['y']), c) for c, (x, y, w, h) in keys.items()
                if x - 0.1 * w <= t['cx'] <= x + 1.1 * w and
                (0 <= t['y'] - y - h < 0.75 * h if below else 0 <= y - t['y'] < 0.75 * h)]
        if t['owner'] is not None or inside:
            on[t['owner'] if t['owner'] is not None else inside[0]].append((t['ink'], t['s']))
        elif near and not (MODEL in WINDOW and t['ink'] == 'white') and t['ink'] in ('gold', 'blue', 'black', 'white', 'orange') and (t['s'] is None or plain(t['s']) not in headings):
            beside[min(near)[1]].append((t['ink'], t['s']))
        elif t['s'] is not None:
            rest.append(t['s'])
    count = 0
    for code, want in by_code.items():
        one_ink = want['ink'] is None
        for place, got, wanted in (('on', on[code], [(want['ink'] or 'white', want['cap'])] + fields(want['front'])),
                                   ('beside', beside[code], fields(want['beside']))):
            a, b = counted(got, one_ink), counted(wanted, one_ink)
            count += bool(b)
            drawn = {ink for ink, c in a if c is None}
            wrong = [x for x in a - b if x[1] is not None] + [(i, c) for i, c in b - a if not (i in drawn and c in DRAWN)]
            if wrong:
                show = lambda parts: ' | '.join(f'{ink}:{"(outline)" if s is None else s}' for ink, s in parts if s != '') or '-'
                failures.append(f'{stem} key {code} {place} it: face {show(got)}, HP {show(wanted)}')
    printed = ''.join(plain(s) for s in rest)
    labels = [x for row in extra['switch'] for x in row[:3]] + [b[0] for b in extra['bracket']]
    words = [w for label in labels for w in re.split(r'[/\s]+', re.sub(r'^(above|below):|\(.*\)', '', label))]
    for word in [SHORT.get(w, w) if MODEL == '10' else w for w in words] + list(WINDOW.get(MODEL, ())):
        if word.strip('-') and plain(word) not in printed:
            failures.append(f'{stem}: {word!r} is missing')
    return count


def planted(stem, text, by_code, extra):
    """A wrong legend, a missing legend and a wrong switch label must each be found."""
    lines = text.splitlines()
    at = [i for i, line in enumerate(lines) if (m := re.match(r'when key (-?\d+) 0 text ', line))
          and line[-2].isalnum() and int(m[1]) not in NO_LEGEND]
    if not at:
        at = [i for i, line in enumerate(lines) if line.startswith('text ') and line[-2].isalnum()]
    first, last = at[0], at[-1]
    changes = {'a wrong legend': [*lines[:first], lines[first][:-2] + 'Q"', *lines[first + 1:]],
               'a missing legend': [*lines[:last], *lines[last + 1:]]}
    label = next((w for row in extra['switch'] for w in row[:2] if w.isalpha() and f'"{w}"' in text), None)
    if label:
        changes['a wrong switch label'] = text.replace(f'"{label}"', '"QQ"').splitlines()
    for what, changed in changes.items():
        before = len(failures)
        check_face(stem, '\n'.join(changed), by_code, extra)
        found = failures[before:]
        del failures[before:]
        if found:
            print(f'  planted {what}: found ({found[0]})')
        else:
            failures.append(f'{stem}: planted {what} was not found')


def main():
    faces = sorted(DIR.glob('*.face'), key=lambda p: (p.stem != MODEL, p.stem))
    assert faces and faces[0].stem == MODEL, faces
    codes = in_reading_order(read(faces[0].read_text(encoding='utf-8'))[0])
    count = 0
    for path in faces:
        name = SAME_KEYBOARD.get(MODEL, MODEL)
        if MODEL == '35':
            name = '35' if path.stem.startswith(('35-v1', '35-v2', '35-v3')) else '35-later'
        keys, extra = transcription(name)
        for place, change in {**PHOTOGRAPH.get(name, {}), **PHOTOGRAPH.get(path.stem, {})}.items():
            keys[place] = {**keys[place], **change}
        if 'blanknut' in path.stem:                             # nothing on the upper keys, nothing above any
            keys = {k: {**v, 'beside': '', 'cap': '' if 2 <= k[0] <= 5 else v['cap']} for k, v in keys.items()}
        if isinstance(next(iter(keys)), int):
            by_code = keys
        elif len(keys) != len(codes):
            failures.append(f'{path.name}: {len(codes)} keys, the transcription has {len(keys)}')
            continue
        else:
            by_code = dict(zip(codes, (keys[k] for k in sorted(keys))))
        text = path.read_text(encoding='utf-8')
        n = check_face(path.stem, text, by_code, extra)
        print(f'{path.stem}: {n} legends compared')
        if not n and 'blanknut' not in path.stem:
            failures.append(f'{path.stem}: no legend compared')
        count += n
        if not failures and (path == faces[0] or 'landscape' in path.stem or path == faces[-1]):
            planted(path.stem, text, by_code, extra)
    for f in failures:
        print('FAIL', f)
    if not failures:
        print(f'PASS {MODEL}: {count} legends on {len(faces)} faces as transcribed from HP\'s figure')
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
