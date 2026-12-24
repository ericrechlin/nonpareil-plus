#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The card band on the adaptive HP-65, HP-67 and HP-97 faces in the browser.

On an adaptive face the page paints the card band into the face itself, at
the face's device pixels. Its place comes from np_card_geometry_make, from the
A-E keys at the current size, as on Win32 and Android. With a real card
loaded from the Card Library, at the design size and at three
other sizes, this checks:

- the page's band, title and label boxes equal the native ones (np-face-test
  state, from the same prepared KML at the same size);
- the band is clear of every key and of the display (the native layout);
- the card is drawn inside the band: the browser canvas differs from its
  empty frame only in the band and the display. The tray edges still match
  the empty frame on the HP-97;
- the band's heading is the card side's printed name, "[BD1-19A]".

    python3 tools/test_web_adaptive_card_band.py [--url URL] [--output DIR]
"""
import argparse
import base64
import io
import json
import sys
import tempfile
from pathlib import Path

import numpy
from PIL import Image

from web_test_support import BUILD, ROOT, Checks, chromium, served
from test_web_adaptive_faces import Native, resize

check = Checks()
# A card per model, by its printed name (pac manifest <name>); the 67 and 97
# read the same card.
CARDS = {'65': 'STD 08A', '67': 'BD1-19A', '97': 'BD1-19A'}


def overlap(a, b):
    return a[0] < b[0] + b[2] and b[0] < a[0] + a[2] and a[1] < b[1] + b[3] and b[1] < a[1] + a[3]


def canvas(page):
    url = page.evaluate("document.getElementById('face').toDataURL('image/png')")
    return numpy.array(Image.open(io.BytesIO(base64.b64decode(url.split(',', 1)[1]))).convert('RGB'))


def web_geometry(page):
    text = page.evaluate('() => { const M = window.nonpareilTest.module();'
                         ' return M.UTF8ToString(M._npw_card_band_geometry()); }')
    boxes = json.loads(text)
    return None if boxes is None else {'band': tuple(boxes[0]), 'title': tuple(boxes[1]),
                                       'label': [tuple(b) for b in boxes[2:7]]}


def load_card(page, name):
    page.locator('[data-tab="cards"]').click()
    page.wait_for_function("/Bundled executable|not added/.test(document.querySelector('#card-out').textContent)",
                           timeout=180000)
    values = page.locator('#library-list option').evaluate_all(
        '(os, n) => os.filter(o => o.textContent.includes(" · " + n + " — ")).map(o => o.value)', name)
    if not values:
        return False
    page.select_option('#library-list', values[0])
    page.click('#library-load')
    page.wait_for_function("!window.nonpareilTest.cardArt() || window.nonpareilTest.cardArt().state !== 'loading'",
                           timeout=30000)
    page.wait_for_timeout(600)
    return True


def run_model(browser, base, native, model, output):
    tag = f'{model}-adaptive'
    context = browser.new_context(viewport={'width': 2400, 'height': 2400}, device_scale_factor=1)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    page.evaluate('([m]) => window.nonpareilTest.openModel(m, "adaptive")', [model])
    page.wait_for_function('m => window.nonpareilTest.currentModel === m && '
                           'window.nonpareilTest.currentSkin === "adaptive"', arg=model, timeout=90000)
    page.wait_for_timeout(1500)
    dw, dh = page.evaluate('[window.nonpareilTest.module()._npw_design_width(), '
                           'window.nonpareilTest.module()._npw_design_height()]')
    sizes = dict.fromkeys([(dw, dh), (round(1.5 * dw), round(1.5 * dh)),
                           (round(1.4 * dw), dh), (dw, round(1.3 * dh))])
    empty = {}
    for w, h in sizes:
        resize(page, w, h)
        empty[w, h] = canvas(page)
    name = CARDS[model]
    check(f'{tag}-card-loaded', load_card(page, name), name)
    for w, h in sizes:
        resize(page, w, h)
        page.wait_for_timeout(400)
        where = f'{tag}-{w}x{h}'
        ref = native.state(model, 'adaptive', w, h)
        web = web_geometry(page)
        check(f'{where}-band-where-native-puts-it', web == ref['card'], {'web': web, 'native': ref['card']})
        if not ref['card'] or not web:
            continue
        band = ref['card']['band']
        clear_keys = [code for code, box in ref['keys'].items() if overlap(band, box)]
        check(f'{where}-band-clear-of-keys', not clear_keys, clear_keys)
        check(f'{where}-band-clear-of-display', not overlap(band, ref['display']), (band, ref['display']))
        shown = canvas(page)
        before = empty[w, h]
        changed = (shown != before).any(axis=2) if shown.shape == before.shape else None
        if changed is None:
            check(f'{where}-same-size-as-empty', False, (shown.shape, before.shape))
            continue
        x, y, bw, bh = band
        inside = changed[y:y + bh, x:x + bw].sum()
        # Reading the card may also change the display.
        dx, dy, dwid, dhei = ref['display']
        in_display = int(changed[dy:dy + dhei, dx:dx + dwid].sum())
        outside = int(changed.sum() - inside - in_display)
        check(f'{where}-card-drawn-in-the-band', inside > 0, int(inside))
        check(f'{where}-nothing-drawn-outside-the-band', outside == 0, outside)
        if model == '97':
            # Whole pixels under the long bevels and the right wall stay the
            # same after loading a card. The band's bounds include these lips.
            edges = [(x + bw // 2, y), (x + bw // 2, y + bh - 1),
                     (x + bw - 2, y + bh // 2)]
            check(f'{where}-covered-edge-pixels-match-empty',
                  all(not changed[py, px] for px, py in edges), edges)
        state = page.evaluate('window.nonpareilTest.cardBand()')
        # 39744297: with the drawing, the title and printed ID are the card's own picture (the full card bitmap), not text runs; the text band's heading is still its runs.
        if state and state['cells']:
            heading = ''.join(run['text'] for run in state['cells'][1]['runs'])
            check(f'{where}-heading-is-the-printed-name', heading == f'[{name}]', heading)
        else:
            check(f'{where}-heading-is-the-card-picture', bool(state) and state.get('drawn') is not None and state['originalArt'], state)
        if (w, h) == (dw, dh):
            page.locator('#face-frame').screenshot(path=str(output / f'card-band-{tag}.png'))
    check(f'{tag}-no-page-errors', not errors, errors)
    context.close()


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--url')
    p.add_argument('--runtime', type=Path, default=BUILD)
    p.add_argument('--face-test', type=Path, default=ROOT / 'build' / 'native-small' / 'np-face-test')
    p.add_argument('--calculators', type=Path, default=ROOT / 'build' / 'all-calculators')
    p.add_argument('--output', type=Path,
                   default=ROOT / 'doc' / 'native' / 'evidence' / 'web-adaptive-faces-38e3eb21')
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    with served(a.url, a.runtime) as base, chromium() as browser, tempfile.TemporaryDirectory() as scratch:
        native = Native(a.face_test, a.calculators, Path(scratch))
        for model in CARDS:
            print(model, flush=True)
            run_model(browser, base, native, model, a.output)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
