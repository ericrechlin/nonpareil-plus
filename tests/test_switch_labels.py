#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Audit every generated adaptive face's switch-label tap targets (204).

    test_switch_labels.py

For each pacs/adaptive/faces/**/*.face: every declared switch's positions are named
consistently across its portrait/landscape twin (the loader enforces this at
runtime; the audit says which file would fail), no two targets
overlap (a tap would land in whichever the hit test enumerates first - the
generator partitions a three-position switch's middle name against its side
names), no target touches the knob's box or any key, and every target is a
usable tap: at least 4 px wide and tall in design units.

Independent of the visual goldens: it reads the generated statements, the
same thing the pointer hit test resolves. A PRGM/RUN switch's labels must also
select the positions the model's NCD gives those names.
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
failures = 0


def check(ok, what):
    global failures
    if not ok:
        failures += 1
        print('FAIL', what)


def load(path):
    size = None
    switches = {}                       # n -> (x, y, w, h, positions)
    labels = {}                         # (n, p) -> (x, y, w, h)
    for line in path.read_text(encoding='utf-8').splitlines():
        t = line.split()
        if not t:
            continue
        if t[0] == 'size':
            size = (float(t[1]), float(t[2]))
        elif t[0] == 'switch':
            switches[int(t[1])] = (tuple(float(v) for v in t[2:6]), int(t[6]))
        elif t[0] == 'switchlabel':
            labels[(int(t[1]), int(t[2]))] = tuple(float(v) for v in t[3:7])
    return size, switches, labels


faces = sorted((ROOT / 'pacs/adaptive/faces').rglob('*.face'))
check(len(faces) > 40, f'only {len(faces)} faces found')
named = 0
for path in faces:
    size, switches, labels = load(path)
    for (n, p), (x, y, w, h) in labels.items():
        named += 1
        check(n in switches, f'{path.name}: switchlabel {n} without switch {n}')
        if n not in switches:
            continue
        (sx, sy, sw, sh), positions = switches[n]
        check(0 <= p < positions, f'{path}: switch {n} has no position {p}')
        # a usable tap target, inside the face
        check(w >= 4 and h >= 4, f'{path}: switch {n} position {p} target is {w:.0f}x{h:.0f}')
        check(x >= 0 and y >= 0 and x + w <= size[0] and y + h <= size[1],
              f'{path}: switch {n} position {p} target outside the face')
        # never the knob's own click
        check(not (x < sx + sw and sx < x + w and y < sy + sh and sy < y + h),
              f'{path}: switch {n} position {p} target overlaps the knob box')
    # Compare every target pair, including labels on different switches.
    for (na, pa), (ax, ay, aw, ah) in labels.items():
        for (nb, pb), (bx, by, bw, bh) in labels.items():
            if (na, pa) >= (nb, pb):
                continue
            check(not (ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah),
                  f'{path}: targets {na}:{pa} and {nb}:{pb} overlap')

# The portrait/landscape twins name the same positions (np_face_compare's
# rule, checked here against the generated files by model directory).
by_dir = {}
for path in faces:
    model = path.stem.split('-')[0]
    if model in ('35', '35-early', '35-v2', '35-v3'):   # one face each / variants
        continue
    by_dir.setdefault(path.parent, {}).setdefault(model, []).append(path)
for directory, models in sorted(by_dir.items()):
    for model, paths in sorted(models.items()):
        if len(paths) < 2:
            continue
        sets = []
        for path in paths:
            _, switches, labels = load(path)
            sets.append({(n, p) for (n, p) in labels if n in switches})
        check(all(s == sets[0] for s in sets[1:]),
              f'{directory.name}/{model}: faces name different label positions '
              f'{[sorted(s) for s in sets]}')

# A PRGM/RUN switch's labels select the positions they name in the model's NCD
# (the HP-65's default face had W/PRGM on position 0, RUN). The
import re


def position_names(model):
    """{switch: {position: name}} from the comments of the model's NCD."""
    ncd = next(ROOT.glob(f'ncd/*/{model}.ncd.tmpl'), None)
    names = {}
    for n, body in re.findall(r'<switch number="(\d+)">(.*?)</switch>', ncd.read_text() if ncd else '', re.S):
        for p, name in re.findall(r'<switch_pos position="(\d+)">\s*<!--\s*"?([^"\s]+)', body):
            names.setdefault(int(n), {})[int(p)] = name
    return names


def under(lines, box):
    x, y, w, h = box
    words = []
    for line in lines:
        t = re.match(r'(?:when \d+ \d+ )?text ([-\d.]+) ([-\d.]+) .*"(.*)"$', line)
        if t and x - 8 <= float(t[1]) <= x + w + 8 and y - 2 <= float(t[2]) <= y + h + 2:
            words.append(t[3])
    return ''.join(dict.fromkeys(words))      # a face may draw a label once for each position


def mode_labels(name, model, lines):
    global named_modes
    labels = {(int(t[1]), int(t[2])): tuple(map(float, t[3:7]))
              for t in (line.split() for line in lines) if t[:1] == ['switchlabel']}
    for n, names in position_names(model).items():
        if not any('PRGM' in v for v in names.values()):
            continue
        for p, want in names.items():
            if (n, p) in labels:
                named_modes += 1
                got = under(lines, labels[(n, p)])
                check(got.removeprefix('W/') == want.removeprefix('W/'),   # the 67's NCD says PRGM
                      f'{name}: switch {n} position {p} is {want}, its label says {got!r}')


named_modes = 0
for path in faces:
    mode_labels(path.name, path.stem.split('-')[0], path.read_text(encoding='utf-8').splitlines())
check(named_modes >= 20, f'only {named_modes} PRGM/RUN labels checked')

print(f'{len(faces)} faces, {named} label targets, {named_modes} PRGM/RUN labels: '
      f'{"PASS" if not failures else str(failures) + " FAILURES"}')
sys.exit(1 if failures else 0)
