#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Measured checks of the vector HP-67/97 cards against their scans.

    test_card_vector.py RENDERER [--sample|--remaining]

For every side of pacs/card-vector/*.cards, the drawn card (np-card-vector-render at
the scan's width) is measured against the scan's card-art anchors
(pacs/card-art/<collection>/<card>.art-anchors.xml):
  - each label's ink, in its row's band, is centred within 0.25 key pitch of where
    the scan prints it (the anchor);
  - a drawn label exactly where the scan prints one (no missing or extra labels);
  - the printed ID's ink starts at 0.769 of the width (the template), +-0.015;
  - the title's ink ends before the ID;
  - the inks contrast with the card (WCAG ratio at least 4.5).
A planted violation must fail: a label transcribed one key to the right.
"""
import re
import json
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools'))
import card_vector as cv  # noqa: E402

KEY_A, PITCH = 0.142, 0.172
ROWS = {'shifted': (0.47, 0.70), 'normal': (0.72, 0.99)}   # row bands (of H) for the ink
failures = []
notes = []


def check(cond, msg):
    if not cond:
        failures.append(msg)
    return cond


def lum(rgb):
    c = [(v / 255) / 12.92 if v / 255 <= 0.03928 else ((v / 255 + 0.055) / 1.055) ** 2.4 for v in rgb]
    return 0.2126 * c[0] + 0.7152 * c[1] + 0.0722 * c[2]


def measure(cards, side, renderer, width):
    with tempfile.TemporaryDirectory(prefix='np-card-vector-test-') as d:
        subprocess.run([str(renderer), str(cards), side, str(width), d + '/v.png', 'ffffff'], check=True, timeout=120)
        return np.asarray(Image.open(d + '/v.png').convert('RGB'))


def side_checks(cards, side, block, renderer, inventory, images):
    """Measure this drawing against the scan's crop and anchor regions."""
    before = len(failures)
    collection = cards.stem
    entry = inventory[collection, side]
    image = images[entry['manual'], entry['image']]
    base = ROOT / 'pacs/card-art' / collection
    art = base / (entry['file'] + '.art.xml')
    if not image.get('scan') and entry['status'] == 'art' and art.is_file():
        crop = ET.parse(art).getroot().get('crop').split(',')
        anchors = ET.parse(base / (entry['file'] + '.art-anchors.xml')).getroot()
    else:
        # Hand scans and drawings traced whole have no per-label anchors.
        crop = image['crop']
        anchors = ET.Element('card-art-anchors')
    width, crop_h = map(int, crop[2:4])
    px = measure(cards, side, renderer, width)
    h, w, _ = px.shape
    ink = px.max(2) > 90
    fields = dict(l.split(':', 1) for l in block if re.match(r'(f|n):', l))
    labels = {'shifted': [v.strip() for v in fields.get('f', '').split('|')],
              'normal': [v.strip() for v in fields.get('n', '').split('|')]}
    graphic = {tuple(l.split()[1:3]) for l in block if l.startswith('graphic:')}
    # What the scan prints, line by line: each region's <ink> lines, placed in
    # the row their position says (not the region's colour-based row: some
    # cards print both rows in gold, and their regions hold both rows), and
    # title ink a region took in by mistake left out (SU18B's B).
    printed = {}            # (row, k) -> x centres (px) of the lines printed there
    traced_keys = {'ABCDE'.index(key) for row, key in graphic if row in ('f', 'n') and key in 'ABCDE'}
    for r in anchors.findall('region'):
        k = 'ABCDE'.index(r.get('key'))
        for ink_line in r.findall('ink'):
            x, y, lw, lh = (int(ink_line.get(a)) for a in ('x', 'y', 'w', 'h'))
            mid, top, bottom = (y + lh / 2) / crop_h, y / crop_h, (y + lh) / crop_h
            if bottom < 0.45:
                continue                      # title ink
            if top < 0.42:
                # One ink box from the title down to a label (the segmentation
                # merged them): its row is where it ends; its centre is not the
                # label's, so it is not compared.
                row = 'shifted' if bottom < 0.72 else 'normal'
                printed.setdefault((row, k), [])
                notes.append(f'{collection} {side}: {row} {"ABCDE"[k]} merged with title ink; centre not checked')
                continue
            row = 'shifted' if mid < 0.715 else 'normal'
            printed.setdefault((row, k), []).append(x + lw / 2)
    for (row, k), centres in sorted(printed.items()):
        key = 'ABCDE'[k]
        text = labels[row][k] if k < len(labels[row]) else ''
        if k in traced_keys:
            continue                          # a traced drawing covers the key
        # The drawn card has a label exactly where the scan prints one.
        if not check(bool(text), f'{collection} {side}: the card prints a {row} label at {key}; the drawn card has none'):
            continue
        y0, y1 = (int(f * h) for f in ROWS[row])
        x0, x1 = int((KEY_A + PITCH * (k - 0.5)) * w), int((KEY_A + PITCH * (k + 0.5)) * w)
        if k == 0:
            x0 = round(0.062 * w)  # The badge ends at 0.060 of the stock width.
        cols = np.flatnonzero(ink[y0:y1, x0:x1].any(0))
        if not check(len(cols), f'{collection} {side}: {row} {key} "{text}" has no ink in its row'):
            continue
        if not centres:
            continue
        centre = x0 + (cols[0] + cols[-1]) / 2
        want = (min(centres) + max(centres)) / 2
        check(abs(centre - want) <= 0.25 * PITCH * w,
              f'{collection} {side}: {row} {key} "{text}" centred at {centre:.0f} px, the card prints it at {want:.0f}')
    for row in labels:
        for k, text in enumerate(labels[row]):
            check(not text or (row, k) in printed or k in traced_keys or not anchors.findall('region'),
                  f'{collection} {side}: the drawn card has a {row} label at {"ABCDE"[k]} ("{text}"); the card prints none there')
    idband = ink[int(0.20 * h):int(0.40 * h), int(0.758 * w):int(0.97 * w)]
    cols = np.flatnonzero(idband.any(0))
    if check(len(cols), f'{collection} {side}: no printed ID'):
        start = (int(0.758 * w) + cols[0]) / w
        check(abs(start - 0.769) <= 0.015, f'{collection} {side}: the ID starts at {start:.3f} of the width, not 0.769')
    title = ink[int(0.15 * h):int(0.42 * h), int(0.07 * w):int(0.76 * w)]
    cols = np.flatnonzero(title.any(0))
    if len(cols):
        check(0.07 + cols[-1] / w < 0.765, f'{collection} {side}: the title runs into the ID')
    card = px[int(0.45 * h), int(0.60 * w)]
    for name, colour in (('white', (0xf3, 0xf1, 0xea)), ('yellow', (0xd0, 0xbf, 0x1b))):
        a, b = sorted((lum(colour), lum(card)), reverse=True)
        check((a + 0.05) / (b + 0.05) >= 4.5, f'{collection} {side}: {name} ink contrast below 4.5:1')
    return len(failures) - before


def physical_card_checks(renderer):
    width = 1200
    for pac, side, hp65 in (('hp65-stress', 'SA1-21A4', True), ('hp67-97-ee1', 'EE1-02A', False)):
        px = measure(cv.DATA / f'cards-{pac}.cards', side, renderer, width)
        stock = np.any(px < 200, axis=2)
        h = len(px)
        # The two sample rows intersect the straight 45-degree run, away from the fillets.
        left = stock.argmax(axis=1)
        right = stock[:, ::-1].argmax(axis=1)
        check(abs(left[24] - left[48] - 24) <= 2, f'{side}: upper-left cut angle')
        check(66 <= left[0] <= 80 and left[67] > 2, f'{side}: cut size and softened join')
        check(21 <= right[0] <= 32 and right[12] > 1, f'{side}: upper-right radius')
        check(21 <= left[h-1] <= 32, f'{side}: lower-left radius')
        if hp65:
            check(21 <= right[h-1] <= 32, f'{side}: lower-right radius')
            places = [i for i in range(13) if px[1, round(width * (.0953 + i*.04292))].min() > 180]
            check(places == [0, 5, 8, 11], f'{side}: printed code must decode to 490')
        else:
            check(abs(right[h-25] - right[h-49] - 24) <= 2, f'{side}: lower-right cut angle')
            yellow = np.all(px == [208, 191, 27], axis=2)
            check(yellow[:, :60].any() and yellow[:, 912:].any(), f'{side}: yellow badge and card ID')

    # Photo readings include a worn start box, separately encoded revisions,
    # and A revisions for which only the B card was photographed.
    for pac, side, expected in (
        ('ee1', 'EE103B', []),
        ('ee1', 'EE108B', [0, 1, 3, 5, 8, 10]),
        ('ee1', 'EE1-18A-corrected', [0, 1, 2, 5, 6, 10]),
        ('ee2', 'EE2-01A', [0, 1, 4, 5, 6, 7, 9, 11]),
        ('ee2', 'EE2-18A', [0, 10, 11]),
        ('ee2', 'EE2-27A2', [0, 4, 5, 10, 11]),
        ('math1', 'Math1-06B', [0, 1, 4, 11]),
        ('navigation', 'NAV1-12B', [0, 2, 3, 5, 7, 11]),
        ('navigation', 'NAV1-16A', [0, 4, 5, 6, 7, 9, 11]),
        ('navigation', 'NAV1-16B', [0, 4, 5, 6, 7, 9, 11]),
        ('medical', 'Med1-01A1', [0, 1, 8]),
        ('chemical', 'ChmE1-14A2', []),
        ('chemical', 'ChmE1-14A3', [0, 3, 7, 11]),
        ('machine', 'MD1-10A1', [0, 1, 2, 6, 10, 11]),
        ('machine', 'MD1-10B1', [0, 1, 2, 6, 10, 11]),
        ('surveying', 'Surv1-01A', []),
        ('surveying', 'Surv1-02A', [0, 5, 6, 7, 9]),
        ('surveying', 'Surv1-05A', []),
        ('standard', 'STD01A', [0, 6, 7, 9]),
        ('standard', 'STD01B', [0, 1, 2, 3, 6, 7, 9, 10]),
        ('standard', 'STD04B', [0, 1, 5, 8, 10]),
        ('standard', 'STD07B', [0, 2, 5, 8, 10]),
        ('standard', 'STD14A', [0, 1, 2, 5, 8, 10]),
        ('standard', 'STD15A', [0, 3, 5, 8, 10]),
    ):
        cards = cv.DATA / f'cards-hp65-{pac}.cards'
        px = measure(cards, side, renderer, width)
        places = [i for i in range(13) if px[1, round(width * (.0953 + i*.04292))].min() > 180]
        check(places == expected, f'{side}: code boxes differ from the photographed revision')
        if side == 'NAV1-16A':
            edge = np.flatnonzero((px[24:-24, 1160:1192, 0] > 180).any(axis=1)) + 24
            check(len(edge) > 0 and abs((edge[0] + edge[-1]) / 2 - len(px) / 2) < 8,
                  f'{side}: SST edge lettering must be vertically centered')
        if side == 'EE2-01A':
            h = len(px)
            title = np.flatnonzero((px[28:82, 145:710, 0] > 180).any(axis=0))
            number = np.flatnonzero((px[28:82, 795:1090, 0] > 180).any(axis=0))
            rows = np.flatnonzero((px[24:h-24, 1160:1192, 0] > 180).any(axis=1)) + 24
            check(len(title) > 0 and .38 < np.ptp(title) / width < .41,
                  f'{side}: the title must use the photographed width')
            check(len(number) > 0 and .18 < np.ptp(number) / width < .20
                  and .018 < np.max(np.diff(number)) / width < .025,
                  f'{side}: the ID must use the photographed width and word space')
            check(len(rows) > 0 and abs((rows[0] + rows[-1]) / 2 - h / 2) < 8
                  and .37 < np.ptp(rows) / h < .43,
                  f'{side}: the side title must be centered and use the photographed length')
        if side in ('EE103B', 'EE108B'):
            check(f'id: EE 1-{side[3:]}' in dict(cv.parse(cards))[side], f'{side}: incorrect printed revision')
        if side in ('STD04B', 'STD07B'):
            check(f'id: STD {side[3:]}' in dict(cv.parse(cards))[side], f'{side}: incorrect printed revision')
        if side == 'STD04B':
            start = int(.56 * len(px))
            rows = np.flatnonzero((px[start:, 130:220, 0] > 180).any(axis=1)) + start
            check(len(rows) > 0 and .61 < rows[0] / len(px) < .66 and .80 < rows[-1] / len(px) < .85,
                  f'{side}: B₁ legend is missing or misplaced')

    stars = measure(cv.DATA / 'cards-hp65-navigation.cards', 'NAV1-17A7', renderer, width)
    middle = stars[int(.49 * len(stars)):int(.68 * len(stars)), 420:750, 0]
    name = np.flatnonzero((middle > 180).any(axis=0))
    check(len(name) > 0 and np.ptp(name) > .24 * width,
          'NAV1-17A7: Rigil Kentaurus must use space from the blank B and D columns')

    # Keep the old IDs and payload paths for saves. The name and lettering
    # must describe the revision named inside the program.
    standard = ROOT / 'pacs/cards-hp65-standard'
    manifest = ET.parse(standard / 'manifest.xml').getroot()
    drawings = dict(cv.parse(cv.DATA / 'cards-hp65-standard.cards'))
    for number, labels in ((14, 'δ|x_{1}|x_{2}|SOLN x_{0}|f(x)'), (15, 'a,b,c|D⩾0|D<0||')):
        legacy_id = f'STD{number}A'
        entry = manifest.find(f'card[id="{legacy_id}"]')
        if not check(entry is not None, f'{legacy_id}: saved catalog ID must still resolve'):
            continue
        filename = f'STD-{number}A.prog'
        check(entry.findtext('file') == filename, f'{legacy_id}: saved card path must still resolve')
        data = (standard / filename).read_text(encoding='utf-8')
        title = re.search(r'^Title: STD-(\d\d[A-Z]) - ', data, re.M)
        if check(title is not None and title[1] == f'{number}B', f'{legacy_id}: wrong embedded revision'):
            printed = f'STD {title[1]}'
            check(entry.findtext('name') == printed, f'{legacy_id}: name must match the program revision')
            check(f'id: {printed}' in drawings[legacy_id], f'{legacy_id}: drawing must match the program revision')
        check(f'n: {labels}' in drawings[legacy_id], f'{legacy_id}: wrong key legends for the B revision')

    # The two triangle halves each have an open center. A line fills the shared edge.
    with tempfile.TemporaryDirectory(prefix='np-card-triangles-') as d:
        cards = Path(d) / 'glyph.cards'
        cards.write_text('[glyph]\nid: GLYPH\nn: ⇔||||\n', encoding='utf-8')
        px = measure(cards, 'glyph', renderer, width)
    row0 = int(.68 * len(px))
    rows, cols = np.nonzero(px[row0:, 140:200, 0] > 180)
    if check(len(rows) > 10, 'paired triangle glyph has no ink'):
        x = (cols.min() + cols.max()) // 2
        y = (rows.min() + rows.max()) // 2
        box = px[row0:, 140:200, 0]
        check(box[y, x] > 180 and box[y, x-5] < 100 and box[y, x+5] < 100
              and box[y-4, x] > 180 and box[y+4, x] > 180, 'paired triangles must have a vertical shared edge')


def hp65_lettering_checks(renderer):
    width = 1200
    with tempfile.TemporaryDirectory(prefix='np-card-lettering-') as d:
        cards = Path(d) / 'lettering.cards'
        cards.write_text('[lettering]\ntemplate: hp65\nid: SAMPLE\n'
                         r'n: x|\var{x}|H1|H\raise{1}|H^{1}' '\n')
        ink = measure(cards, 'lettering', renderer, width)[:, :, 0] > 180
    variables = []
    digit_baselines = []
    for key in range(5):
        center = round(width * (.147 + .1705 * key))
        top = len(ink)//2
        rows, cols = np.nonzero(ink[top:, center-85:center+85])
        if not check(len(cols) > 0, f'HP-65 sample letter {key} has no ink'):
            return
        if key < 2:
            variables.append(ink[top+rows.min():top+rows.max()+1, center-85+cols.min():center-85+cols.max()+1])
        else:
            # The far-right ink belongs to the 1, away from the H.
            digit = rows[cols >= cols.max() - 5]
            digit_baselines.append(digit.max())
    check(variables[1].shape[1] < 35 and not np.array_equal(variables[0], variables[1]),
          'HP-65 variable markup must draw one italic serif x')
    plain, raised, superscript = digit_baselines
    check(plain > raised > superscript,
          'HP-65 raised digit must sit between the baseline and a superscript')

    std = cv.DATA / 'cards-hp65-standard.cards'
    px = measure(std, 'STD07B', renderer, width)
    gap = round(width * (.147 + .1705 / 2))
    check(not (px[len(px)//2:, gap-12:gap+12, 0] > 180).any(), 'STD 07B distance legends need a clear gap')
    block = dict(cv.parse(std))['STD07B']
    check(any(r'\large{▵}ELEV' in line for line in block) and any('▵ ELEVATION' in line for line in block),
          'STD 07B should have outlined deltas in the title and legend')
    px = measure(std, 'STD06A', renderer, width)
    center = round(width * (.147 + .1705 * 4))
    rows, cols = np.nonzero(px[len(px)//2:, center-40:center+40, 0] > 180)
    check(len(rows) > 0 and np.ptp(rows) >= 31 and np.ptp(cols) >= 22,
          'STD 06A needs the larger, wide-headed up arrow')

    stat1 = dict(cv.parse(cv.DATA / 'cards-hp65-stat1.cards'))
    stat2 = dict(cv.parse(cv.DATA / 'cards-hp65-stat2.cards'))
    check(r'n: Σ+|\bar{\var{x}}|s_{\var{x}}|s_{\bar{\var{x}}}|Σ−' in stat1['Stat1-01A'],
          'Stat Pac 1 mean and deviation legends use the printed italic x')
    check(r'n: INIT|▸\bar{x}_{n}|||' in stat2['Stat2-02A'],
          'Stat Pac 2 moving averages uses the plain x printed on that card')
    aviation = dict(cv.parse(cv.DATA / 'cards-hp65-aviation.cards'))
    ee2 = dict(cv.parse(cv.DATA / 'cards-hp65-ee2.cards'))
    check(any(r'\large{▵} ALT' in line for line in aviation['AV1-07A']),
          'AV 1-07A uses the tall outlined altitude delta')
    check(any('→+▵dB|→−▵dB' in line for line in ee2['EE2-01A']),
          'EE 2-01A uses the outlined delta visible on the original card')
    check(any('X_{L}⬆R_{L}|X_{S}⬆R_{S}' in line for line in ee2['EE2-16A']),
          'EE 2-16A uses broad arrows between the impedance inputs')
    with tempfile.TemporaryDirectory(prefix='np-card-marks-') as d:
        cards = Path(d) / 'marks.cards'
        cards.write_text('[marks]\ntemplate: hp65\nid: MARKS\n'
                         r'n: ↑|⬆|\vec{\var{x}}|\vec{\var{y}}|' '\n', encoding='utf-8')
        px = measure(cards, 'marks', renderer, width)
    sizes = []
    for key in range(4):
        center = round(width * (.147 + .1705 * key))
        rows, cols = np.nonzero(px[len(px)//2:, center-70:center+70, 0] > 180)
        if not check(rows.size > 0, f'HP-65 mark sample {key} has no ink'):
            return
        sizes.append((np.ptp(cols), np.ptp(rows), rows.min()))
    check(sizes[1][0] >= sizes[0][0] + 2 and abs(sizes[1][1] - sizes[0][1]) <= 1,
          'HP-65 wide up arrow must preserve the regular arrow height')
    check(abs(sizes[2][2] - sizes[3][2]) <= 1, 'HP-65 x and y vector arrows need aligned heights')

    math2 = dict(cv.parse(cv.DATA / 'cards-hp65-math2.cards'))
    check(any(r'∣\var{z}∣' in line and r'\var{x}≷\var{y}' in line for line in math2['Math2-05A']),
          'Math 2-05A uses italic z and the HP exchange mark')
    check(any('m↑n▸LVL' in line for line in ee2['EE2-12A']),
          'EE 2-12A uses the small right-pointing marker')
    with tempfile.TemporaryDirectory(prefix='np-card-symbols-') as d:
        cards = Path(d) / 'symbols.cards'
        cards.write_text('[symbols]\ntemplate: hp65\nid: SYMBOLS\n'
                         r'n: z|\var{z}|≷|▼\\I|▸' '\n', encoding='utf-8')
        px = measure(cards, 'symbols', renderer, width)
    band = px[len(px)//2:, :, 0] > 180
    samples = []
    for key in range(5):
        center = round(width * (.147 + .1705 * key))
        sample = band[:, center-70:center+70]
        y, x = np.nonzero(sample)
        if not check(x.size, f'HP-65 symbol sample {key} has no ink'):
            return
        samples.append(sample[y.min():y.max()+1, x.min():x.max()+1])
    plain, italic, exchange, down, right = samples
    check(italic.shape[1] < 30 and not np.array_equal(plain, italic),
          'HP-65 variable markup must draw one italic serif z')
    middle = exchange.shape[0] // 2
    gap = any(len(cv.runs(row)) == 2 for row in exchange[middle-1:middle+2])
    check(gap and 27 <= exchange.shape[0] <= 34 and 12 <= exchange.shape[1] <= 16,
          'HP-65 exchange mark needs two small stacked heads')
    down_head = cv.runs(down.any(axis=1))[0]
    check(19 <= down_head[1]-down_head[0] <= 24 and 21 <= down.shape[1] <= 26,
          'HP-65 down marker must match the measured print size')
    check(19 <= right.shape[0] <= 24 and 18 <= right.shape[1] <= 23,
          'HP-65 right marker must match the measured print size')


def diagram_checks(renderer):
    civil = cv.DATA / 'cards-hp67-97-ce1.cards'
    px = measure(civil, 'CE1-03A', renderer, 2000)
    for shape, x, dx in (('rectangle', 292, 72), ('ellipse', 974, 45)):
        y, dy = 196, 26
        bright = px[y-dy:y+dy+1, x-dx:x+dx+1, 0] >= 180
        check(not bright[dy, dx], f'CE1-03A {shape} must be hollow')
        mask = Image.fromarray(bright.astype(np.uint8) * 255).copy()
        ImageDraw.floodfill(mask, (dx, dy), 128)
        edges = np.asarray(mask)
        check(not (edges[[0, -1], :] == 128).any() and not (edges[:, [0, -1]] == 128).any(),
              f'CE1-03A {shape} has a break in its outline')

    # The formula is drawn by the text renderer, independently of path fill.
    section = 'CE1-02B2'
    lines = dict(cv.parse(civil))[section]
    with tempfile.TemporaryDirectory(prefix='np-card-legend-') as temp:
        path = Path(temp) / 'section.cards'
        path.write_text(f'[{section}]\n' + '\n'.join(line for line in lines if not line.startswith('legend:')) + '\n',
                        encoding='utf-8')
        plain = measure(path, section, renderer, 2000)
    with_legend = measure(civil, section, renderer, 2000)
    changed = np.any(with_legend != plain, axis=2)
    check(changed[145:220, 1060:1624].sum() > 400, 'CE1-02A2 shifted formula is missing its positioned text')
    check(changed.sum() == changed[145:220, 1060:1624].sum(), 'CE1-02A2 shifted formula extends beyond its row')

    wall = measure(civil, 'CE1-12A', renderer, 2000)[55:140, :, 0] > 180
    left = np.flatnonzero(wall[:, 498:522].any(axis=1))
    right = np.flatnonzero(wall[:, 734:762].any(axis=1))
    check(len(left) > 0 and len(right) > 0 and abs(left[0] - right[0]) <= 3
          and abs(left[-1] - right[-1]) <= 3 and wall[76-55:119-55, 742].all(),
          'CE1-12A fixed walls must line up and have a continuous spine')

    moment = measure(civil, 'CE1-07A', renderer, 2000)[:, :, 0] > 180
    check(moment[64:76, 570:601].sum() >= 12 and moment[108:121, 572:610].sum() >= 20,
          'CE1-07A moment arrow must extend above the beam and end below it')

    mechanical = cv.DATA / 'cards-hp67-97-me1.cards'
    beam = measure(mechanical, 'ME1-08A', renderer, 2000)[97:112, :, 0] > 180
    left = np.flatnonzero(beam[:, 534])
    right = np.flatnonzero(beam[:, 604])
    check(len(left) > 0 and len(right) > 0 and abs(left[-1] - right[-1]) <= 1,
          'ME1-08A bottom edge must run level into the fixed wall')

    electrical = cv.DATA / 'cards-hp67-97-ee1.cards'
    registers = np.asarray(measure(electrical, 'EE1-03A', renderer, 1000))[82:115, 100:845]
    bright = registers[..., 0] > 150
    check(bright.sum() > 250 and (registers[..., 2][bright] > 140).all(),
          'EE1-03A register legend must print in white')
    ee1 = dict(cv.parse(electrical))
    check(any(line.startswith('legend: white ') and 'Registers:' in line for line in ee1['EE1-03A']),
          'EE1-03A register legend must use live text')
    check(len([line for line in ee1['EE1-13A'] if line.startswith('graphic: f ')]) == 5
          and not any(line.startswith('trace:') for line in ee1['EE1-13A']),
          'EE1-13A needs five redrawn transmission-line diagrams')

    finance = dict(cv.parse(cv.DATA / 'cards-hp65-finance.cards'))['Fin1-15A']
    check(any(line.startswith('legend: ') and line.endswith(' CONT') for line in finance),
          'FIN 1-15A CONT must use live text')
    standard = dict(cv.parse(cv.DATA / 'cards-hp65-standard.cards'))['STD16A']
    letters = [line.split()[-1] for line in standard if line.startswith('legend: graphic ')]
    check(letters == list('AAAAS'), 'STD 16A needs five live letters beside the shapes')
    shapes = measure(cv.DATA / 'cards-hp65-standard.cards', 'STD16A', renderer, 1200)
    y, x = np.nonzero(shapes[90:156, 568:643, 0] > 180)
    check(len(x) and np.ptp(x) > 2 * np.ptp(y), 'STD 16A needs a wide rectangle beside C')

    matching = measure(electrical, 'EE1-02A', renderer, 2000)[:, :, 0] > 180
    check(5 <= matching[251:270, 950].sum() <= 7 and 5 <= matching[174:185, 950].sum() <= 7,
          'EE1-02A rails and component boxes must match the printed line weight')
    network = measure(electrical, 'EE1-01A1', renderer, 2000)[:, :, 0] > 180
    winding = network[243, 954:992]
    check(np.count_nonzero(winding & ~np.r_[False, winding[:-1]]) == 3,
          'EE1-01A1 coil must show three separate loops above the wire')

    stress = cv.DATA / 'cards-hp65-stress.cards'
    px = measure(stress, 'SA1-21A4', renderer, 2000)
    sign = px[112:138, 808:840, 0] > 180
    left = np.flatnonzero(sign[:, 4])
    right = np.flatnonzero(sign[:, 26])
    check(len(left) > 0 and len(right) > 0 and right[-1] - left[-1] >= 7,
          'SA1-21A4 must use the wide less-or-equal sign with a slanted lower bar')
    check(not (px[153:165, 246:280, 0] > 180).any(),
          'SA1-21A4 wall must clear the printed label')


def main():
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] not in ('--sample', '--remaining')):
        sys.exit(__doc__)
    renderer = Path(sys.argv[1])
    tier = sys.argv[2] if len(sys.argv) == 3 else None
    # Load the inventory once for the run. Only the crop and per-key
    # anchors are needed, not the generator's manual rendering recipes.
    data = json.loads((ROOT / 'pacs/card-art/inventory.json').read_text())
    images = {(name, im['name']): im for name, manual in data['manuals'].items()
              for im in manual.get('card_images', [])}
    inventory = {(s['collection'], s['id']): s for s in data['sides']}
    sides = 0
    for cards in sorted(cv.DATA.glob('*.cards')):
        first = True
        for side, lines in cv.parse(cards):
            # Finished transcriptions of scanned sides; drafts and catalog-only sides
            # have no scan to be measured against.
            # (HP-65 blocks use their own template; the geometry checked here is the HP-67/97's.)
            # SD-12B is traced whole, outside the template rows.
            if ('status: draft' in lines or 'template: hp65' in lines or not cv.has_scan(cards.stem, side)
                    or any(line.startswith(('rotate:', 'badge: none', 'layout: reversible')) for line in lines)):
                continue
            # One per collection plus the title/label and misplaced-key cases.
            sample = first or side in ('SU18B', 'STD09-1')
            first = False
            if tier and sample != (tier == '--sample'):
                continue
            side_checks(cards, side, lines, renderer, inventory, images)
            sides += 1
    check(sides > 0, 'no vector card scans checked')
    if tier != '--remaining':
        physical_card_checks(renderer)
        hp65_lettering_checks(renderer)
        diagram_checks(renderer)
        real = list(failures)
        # A planted violation must be caught: SD-09A's first key label, one key to the right.
        src = cv.DATA / 'cards-hp67-standard.cards'
        text = src.read_text(encoding='utf-8')
        bad = text.replace('n: x\u2794f(x)|a_{0}|', 'n: |x\u2794f(x)|')
        assert bad != text
        with tempfile.TemporaryDirectory(prefix='np-card-vector-plant-') as d:
            planted = Path(d) / src.name
            planted.write_text(bad, encoding='utf-8')
            caught = side_checks(planted, 'STD09-1', dict(cv.parse(planted))['STD09-1'], renderer, inventory, images)
        failures[:] = real
        if check(caught > 0, 'planted violation not caught: a label one key to the right'):
            print('planted violation caught: a label one key to the right')
    for n in notes:
        print('NOTE', n)
    for f in failures:
        print('FAIL', f)
    print(f'{"FAIL" if failures else "PASS"}: {sides} vector cards measured against their scans'
          + (f' ({len(failures)} failures)' if failures else ''))
    return 1 if failures else 0


if __name__ == '__main__':
    sys.exit(main())
