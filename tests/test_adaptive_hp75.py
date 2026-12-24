#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-75C default face keeps the photographed layout and hp56-core's key codes.

    test_adaptive_hp75.py NP_FACE_TEST

Checks: every key of tools/hp75_face_geometry.py
is declared once, with its keymap.md code and its photographed box; every legend and shifted
legend is printed; the display is a 192 x 9 dot matrix with annunciators 1-4; the fonts are the
Nonpareil Heros subsets beside it and cover every character the face prints. Then the
production rasterizer paints it (np-face-test paint, which checks every key's artwork against
its cover) at 1x, 2x and stretched, and its annunciators fit at every size (np-face-test
annunciators). Exits 77 (skipped) without fontTools.
"""
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

ROOT = Path(__file__).resolve().parents[1]
FACES = ROOT / 'pacs/adaptive/faces/75c-adaptive'
sys.path.insert(0, str(ROOT / 'tools'))
SLASH = '\ue107'
LEGENDS = {'I/R': 'I' + SLASH + 'R', '/': SLASH}      # the keycap slash
ARROWS, ROUND = '↑↓←→', ',.;'                          # drawn, not text
VARIANTS = {'large': 'Large Screen', 'large-collapsed': 'Large Screen, collapsed'}


def value(number):
    return f'{number:.6f}'.rstrip('0').rstrip('.')


def numbers(items):
    return ' '.join(map(value, items))


def cap(box, inset):
    """A key's cap inside the black (cap and hole) of the photograph."""
    (x, y, w, h), (left, top, right, bottom) = box, inset
    return x + left, y + top, w - left - right, h - top - bottom


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    try:
        from fontTools.ttLib import TTFont
        import hp75_face_geometry as G
    except ImportError as error:
        print(f'SKIP {error}')
        return 77
    tool = Path(sys.argv[1])
    text = (FACES / '75c.face').read_text(encoding='utf-8')
    failures = []

    keys = {int(m[1]): tuple(map(float, m.groups()[1:]))
            for m in re.finditer(r'^key (\d+) (\S+) (\S+) (\S+) (\S+) ', text, re.M)}
    if len(re.findall(r'^key ', text, re.M)) != len(G.KEYS) or len(keys) != len(G.KEYS):
        failures.append(f'{len(keys)} distinct keys, expected {len(G.KEYS)}')
    for key in G.KEYS:
        # The key's cap, inside the black (cap and hole) the photograph shows.
        if keys.get(key.code) != tuple(map(float, cap(key.box, G.CAP_INSET))):
            failures.append(f'{key.name}: key {key.code} at {keys.get(key.code)}, its cap is {cap(key.box, G.CAP_INSET)}')
    expected = {'LOCK': 0x48, 'SHIFT': 0x80, 'SHIFT_R': 0x83, 'CTL': 0x81, 'SPACE': 0x07, 'ATTN': 0x70}
    for name, code in expected.items():
        if G.CODES[name] != code:
            failures.append(f'{name} is {G.CODES[name]:#x}, keymap.md v3 has {code:#x}')

    printed = [LEGENDS.get(word, word) for word in
               re.findall(r'(?:^|when key \d+ \d+ )text .*"([^"]*)"$', text, re.M)]
    paths = len(re.findall(r'^when key \d+ \d+ path white ', text, re.M)) // 2   # both states
    for key in G.KEYS:
        for legend in (key.legend, key.shifted):
            drawn = legend in ARROWS or legend in ROUND or legend in ('*', '"')
            if legend and not drawn and LEGENDS.get(legend, legend) not in printed:
                failures.append(f'{key.name}: legend {legend!r} not printed')
    # The four arrows and the asterisk, and the round period (a ball), comma (a ball and its
    # tail) and semicolon (two balls and a tail).
    if paths != len(ARROWS) + 1 + 1 + 2 + 3:
        failures.append(f'{paths} drawn key symbols, expected 11: the arrows, the asterisk and the round marks')

    if not re.search(rf'^display {" ".join(map(str, G.DISPLAY))} \S+ \S+$\nmatrix 192 9$', text, re.M):
        failures.append('the display is not the 192 x 9 matrix at the measured place')
    if G.DISPLAY[2] % 192 or G.DISPLAY[3] % 9:
        failures.append(f'the display {G.DISPLAY} is not whole pixels per dot')
    if not re.search(r'^display\n\ttransparent\nend$', (FACES / '75c.kml').read_text(encoding='utf-8'), re.M):
        failures.append('the KML lets the app fill the display rectangle (no "display transparent")')
    if sorted(map(int, re.findall(r'^annunciator (\d+) ', text, re.M))) != [1, 2, 3, 4]:
        failures.append('annunciators are not 1-4 (BATT, ERROR, PRGM, APPT)')

    # The keys' bevels at 2/3 of the Classic caps', the nameplate's two separate
    # light plates, and the front's lower plane from a third of the way up the space bar.
    side, top, bottom = 14 / 3, 4, 22 / 3
    crowns = 0
    for key in G.KEYS:
        x, y, kw, kh = cap(key.box, G.CAP_INSET)
        crowns += f'rect {numbers((x + side, y + top, kw - 2 * side, kh - top - bottom))} radius 3 ' in text
    if crowns != len(G.KEYS):
        failures.append(f'{crowns} of {len(G.KEYS)} keys have the 2/3-bevel crown')
    (lx, _, lw, _), (rx, *_) = G.NAMEPLATE_PLATES
    if lx + lw >= rx:
        failures.append('the nameplate\'s plates are not separate')
    for plate in G.NAMEPLATE_PLATES:
        if f'rect {numbers(plate)} ' not in text:
            failures.append(f'nameplate plate {plate} not drawn')
    space = next(key for key in G.KEYS if key.name == 'SPACE').box
    if G.FRONT_CREASE != space[1] + space[3] * 2 / 3 or \
            not re.search(rf'^rect 36 {re.escape(numbers((G.FRONT_CREASE,)))} ', text, re.M):
        failures.append('the front\'s lower plane does not start a third of the way up the space bar')

    # The 1979 mark and wordmark, inset; I/R's leaning slash; the apostrophe as
    # one stroke of the double quote; the keys' holes as the photograph's black; the textured
    # sides from the top; the card reader's slot and exit; no lit line along the rear edge.
    if not re.search(r'^path plate_lit uniform .* C ', text, re.M) or \
            not re.search(r'^path plate_text uniform .* C ', text, re.M):
        failures.append('the nameplate lacks the 1979 wordmark drawn inset')
    if not any(w == 'I\ue107R' for w in re.findall(r'"([^"]*)"$', text, re.M)):
        failures.append("I/R does not print the keycap slash (U+E107)")
    quotes = re.findall(r'^text \S+ \S+ (\S+) orange center(?: uniform \S+ \S+)? "\'"$', text, re.M)
    if len(quotes) != 3 or len(set(quotes)) != 1:
        failures.append(f"the apostrophe and the double quote's strokes differ: sizes {quotes}")
    for key in G.KEYS:
        x, y, w, h = cap(key.box, G.CAP_INSET)
        well = (x - 4, y - 4, w + 8, h + 10)
        if tuple(round(v, 6) for v in well) != tuple(map(float, key.box)):
            failures.append(f'{key.name}: hole {well}, the photograph\'s black is {key.box}')
            break
    if not re.search(rf'^rect {G.FRONT_X[0]} {G.SIDE_TOP} ', text, re.M):
        failures.append('the textured sides do not start at the top')
    for part in (G.CARD_SLOT, G.CARD_EXIT):
        if f'rect {numbers(part)} ' not in text:
            failures.append(f'the card reader part {part} is not drawn')
    if re.search(r'^rect \S+ 18 \S+ 2 fill ', text, re.M):
        failures.append('a lit line runs along the rear edge\'s join')

    # The space bar's recess down to just above the rim, the space bar centered
    # in it; the right side's shadowed crease in line with the card's exit; every key pressed
    # as the Classics' are (classic_key: travel 5 up).
    rx, ry, rw, rh = G.SPACE_RECESS
    _, sy, _, sh = G.KEYS[-1].box
    if not G.FRONT_RIM[0] - 4 <= ry + rh <= G.FRONT_RIM[0]:
        failures.append(f'the space bar\'s recess ends at {ry + rh}, the rim starts at {G.FRONT_RIM[0]}')
    if abs((sy - ry) - (ry + rh - sy - sh)) > 1:
        failures.append(f'the space bar is not centered in its recess: {sy - ry} above, {ry + rh - sy - sh} below')
    crease_x, crease_w = G.RIGHT_CREASE
    if not G.CARD_EXIT[0] - 4 <= crease_x + crease_w <= G.CARD_EXIT[0] + 1 or G.FRONT_X[1] != crease_x:
        failures.append(f'the right crease {G.RIGHT_CREASE} is not in line with the card exit {G.CARD_EXIT}')
    travels = set(re.findall(r'^key \d+ .* travel (\S+ \S+)$', text, re.M))
    if travels != {'0 -5'}:
        failures.append(f'keys press with travels {travels}, not the Classics\' 5 up')

    # The panel's sharp lower turn in shade; the / key's leaning slash, I/R's;
    # the keyboard ring's rounded corners.
    px, py, pw, ph = G.PANEL
    tall, turn, _ = G.PANEL_TURN
    if not re.search(rf'^rect {numbers((px, py + ph - tall, pw, turn))} gradient #[0-9a-f]+ #[0-9a-f]+ vertical$',
                     text, re.M):
        failures.append('the panel has no sharp turn in shade above the keyboard ring')
    slashes = [w for w in re.findall(r'"([^"]*)"$', text, re.M) if w == SLASH]
    if len(slashes) != 2:
        failures.append(f"the / key does not print I/R's slash in both states: {len(slashes)}")
    if f'rect {numbers(G.KEYBOARD)} radius {G.RING_RADII[0]} ' not in text:
        failures.append("the keyboard ring's corners are not rounded")

    # The thin dark outline outside the ring on three sides; the nameplate's recess
    # as deep below its bezel as above.
    left, right, bottom, line = G.KEYBOARD_OUTLINE
    for edge in ((left, G.KEYBOARD[1], line, bottom - G.KEYBOARD[1]),
                 (right - line, G.KEYBOARD[1], line, bottom - G.KEYBOARD[1]), (left, bottom - line, right - left, line)):
        if not re.search(rf'^rect {numbers(edge)} fill #', text, re.M):
            failures.append(f'the keyboard outline lacks its edge {edge}')
    kx, ky, kw, kh = G.KEYBOARD
    if not (left < kx and right > kx + kw and bottom > ky + kh):
        failures.append('the keyboard outline is not outside the ring')
    nx, ny, nw, nh = G.NAMEPLATE
    bx, by, bw, bh = G.NAMEPLATE_BEZEL
    fx, fy, fw, fh = G.NAMEPLATE_FLOOR
    if by - ny != ny + nh - (by + bh) or by - fy != fy + fh - (by + bh):
        failures.append(f'the nameplate recess is {by - ny} above the bezel, {ny + nh - by - bh} below')

    # The Large Screen variants (keymap.md, "Large Screen"; Emu71+'s HP-71B): the
    # glass, 8:5 in whole 192 x 8 dots, replaces the upper bezel (the LCD window and the
    # nameplate) and the case grows upward; "large" has the same keys and legends DY lower,
    # "large-collapsed" none, its case ending below the panel. No annunciator artwork; each KML
    # has its label and terminal, and the manifest lists both.
    w, h = G.SIZE
    dy = int(re.search(r'^size \d+ (\d+)$', (FACES / '75c-large.face').read_text(encoding='utf-8'), re.M)[1]) - h
    faces = {}
    for variant, label in VARIANTS.items():
        large = faces[variant] = (FACES / f'75c-{variant}.face').read_text(encoding='utf-8')
        collapsed = variant == 'large-collapsed'
        size = re.search(r'^size (\d+) (\d+)$', large, re.M)
        tall = int(size[2]) if size else 0
        if not size or int(size[1]) != w or (tall != h + dy if not collapsed else not h + 150 < tall < h + dy):
            failures.append(f'{variant}: size {size and size.groups()}')
        large_keys = {int(m[1]): tuple(map(float, m.groups()[1:]))
                      for m in re.finditer(r'^key (\d+) (\S+) (\S+) (\S+) (\S+) ', large, re.M)}
        if collapsed and large_keys:
            failures.append(f'{variant}: has {len(large_keys)} keys')
        for key in () if collapsed else G.KEYS:
            x, y, kw, kh = map(float, cap(key.box, G.CAP_INSET))
            if large_keys.get(key.code) != (x, y + dy, kw, kh):
                failures.append(f'{variant}: {key.name} at {large_keys.get(key.code)}, expected {dy} below {key.box}')
        def printed(source):
            return sorted(re.findall(r'^(?:when key \d+ \d+ )?text .*"([^"]*)"$', source, re.M))
        legends = printed(large)
        expected = [] if collapsed else [word for word in printed(text) if word != '75C']
        if legends != expected:
            failures.append(f'{variant}: its legends differ from the default face\'s keys\'')
        if re.search(r'^path plate_text ', large, re.M):
            failures.append(f'{variant}: still has the nameplate')
        screen = re.search(r'^display (\d+) (\d+) (\d+) (\d+) \S+ \S+\nmatrix 192 8$', large, re.M)
        if not screen:
            failures.append(f'{variant}: no display with the 192 x 8 matrix')
        else:
            sx, sy, sw, sh = map(int, screen.groups())
            if sw * 5 != sh * 8 or sw % 192 or sh % 8 or sw < 1200:
                failures.append(f'{variant}: glass {sw} x {sh} is not 8:5 in whole 192 x 8 dots, 1200 or wider')
            px, py, pw, ph = G.PANEL
            if not (px < sx and sx + sw < px + pw and abs((sx - px) - (px + pw - sx - sw)) <= 1
                    and py < sy and sy + sh < py + ph + dy):
                failures.append(f'{variant}: glass {screen.groups()} not centered in the panel')
        if re.search(r'^annunciator ', large, re.M):
            failures.append(f'{variant}: has annunciator artwork; the app draws them in the last row')
        large_kml = (FACES / f'75c-{variant}.kml').read_text(encoding='utf-8')
        for statement in (f'\tlabel "{label}"', '\tterminal 80 25', f'\tface "75c-{variant}.face"'):
            if not re.search(rf'^global\n(?:\t.*\n)*{re.escape(statement)}\n(?:\t.*\n)*end\n', large_kml, re.M):
                failures.append(f'{variant}: its KML\'s global lacks {statement.strip()}')
        if f'<variant id="{variant}"/>' not in (ROOT / 'pacs/adaptive/faces/manifest.xml').read_text(encoding='utf-8'):
            failures.append(f'{variant}: the manifest does not list the variant')

    fonts = dict(re.findall(r'^font (\w+) "([^"]+)"', text, re.M))
    for weight, name in fonts.items():
        path = FACES / name
        if not path.is_file():
            failures.append(f'{name}: missing from {FACES.relative_to(ROOT)}')
            continue
        font = TTFont(path)
        family = font['name'].getDebugName(1)
        if family != 'Nonpareil Heros':
            failures.append(f'{name}: family {family!r}')
        cmap = font.getBestCmap()
        styled = re.findall(rf'text [^"]* {weight}(?: [^"]*)? "([^"]*)"', text) if weight != 'regular' else \
            re.findall(r'text \S+ \S+ \S+ \S+ center (?!bold|medium)[^"]*"([^"]*)"', text)
        missing = {c for word in styled for c in word if ord(c) not in cmap}
        if missing:
            failures.append(f'{name}: no glyph for {"".join(sorted(missing))}')

    with TemporaryDirectory() as work:
        folder = Path(work)
        (folder / '75c.face').write_text(text, encoding='utf-8')
        for variant, large in faces.items():
            (folder / f'75c-{variant}.face').write_text(large, encoding='utf-8')
        for name in fonts.values():
            (folder / name).write_bytes((FACES / name).read_bytes())
        sizes = {'75c.face': G.SIZE, **{f'75c-{v}.face': tuple(map(int, re.search(
            r'^size (\d+) (\d+)$', large, re.M).groups())) for v, large in faces.items()}}
        for name, (w, h) in sizes.items():
            for size in ((w, h), (2 * w, 2 * h), (w, round(h * 1.4)), (round(w * 0.6), round(h * 0.6))):
                run = subprocess.run([tool, 'paint', folder / name, folder / 'out.bgra', *map(str, size)],
                                     capture_output=True, text=True)
                if run.returncode:
                    failures.append(f'{name}: paint at {size[0]}x{size[1]}: {run.stdout.strip()} {run.stderr.strip()}')
        run = subprocess.run([tool, 'annunciators', folder / '75c.face'], capture_output=True, text=True)
        if run.returncode or ' 0 clipped' not in run.stdout + run.stderr:
            failures.append(f'annunciators: {run.stdout.strip()} {run.stderr.strip()}')

    for failure in failures:
        print('FAIL', failure)
    if failures:
        return 1
    print(f'PASS the HP-75C face: {len(G.KEYS)} photographed keys with their keymap.md codes, every legend, '
          'a 192 x 9 matrix and 4 annunciators, painted at 4 sizes with its fonts; its Large Screen '
          'variants, the same keys under an 8:5 glass across the panel, and the glass alone')
    return 0


if __name__ == '__main__':
    sys.exit(main())
