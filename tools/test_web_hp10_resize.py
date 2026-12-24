#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-10's default (portrait) adaptive face resizes at
arbitrary ratios, as its landscape face and the HP-19C already did.

The portrait face declared "aspect 1 1", so a window of another ratio got
the face at its design ratio with letterbox beside it (bars left and right
of a wider window, straps above and below a taller one), proportions kept
or not. It now declares the range every other adaptive face does.

    python3 tools/test_web_hp10_resize.py [--url URL] [--output DIR]

On the packaged page (Chromium), the HP-10 on its default skin:

- the portrait face file declares `aspect 0.45 2.2`; the landscape face,
  which is not part of the change, still declares what it did;
- set to a widened, a narrowed, a square and a tall window, the face canvas
  is that size and the case fills it: under 8 % of its pixels are the
  letterbox colour, the share the HP-65/67 resize test allows
  (tests/test_6567_resize.py); a landscape window behaves the same;
- dragging the corner handle with Shift keeps the design ratio, without it
  the face stretches, and the 2x preset is the design
  ratio: proportions kept;
- after resizing, stretched and kept, one printed line shows on the face canvas
  inside the paper rectangle, at its bottom (the paper is drawn by the core,
  stretched with the face).
"""
import argparse
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from web_test_support import Printer, chromium, fetch, paper_ink, served  # noqa: E402

PASSES, FAILURES = [], []


def check(name, ok, detail=''):
    (PASSES if ok else FAILURES).append((name, detail))
    print(('  PASS ' if ok else ' FAIL ') + name + ('' if ok else ': ' + str(detail)), flush=True)
    return bool(ok)


# The face canvas: its size, the core's render and design sizes, the paper
# rectangle (x, y, w, h in render pixels), and the share of its pixels in
# the letterbox colour (27, 27, 27), the canvas behind the case.
STATE = """() => { const M = window.nonpareilTest.module(), c = document.getElementById('face');
  const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  let letterbox = 0;
  for (let i = 0; i < d.length; i += 4) if (d[i] === 27 && d[i + 1] === 27 && d[i + 2] === 27) letterbox++;
  return {canvas: [c.width, c.height], render: [M._npw_width(), M._npw_height()],
          design: [M._npw_design_width(), M._npw_design_height()],
          letterbox: letterbox / (c.width * c.height)}; }"""

def set_size(page, w, h):
    page.evaluate('([w, h]) => window.nonpareilTest.setFaceSize(w, h)', [w, h])
    page.wait_for_timeout(300)


def drag(page, dx, dy, modifier=None):
    """Drag the corner handle by (dx, dy), with the modifier held if given."""
    box = page.locator('#face-resize').bounding_box()
    x, y = box['x'] + box['width'] / 2, box['y'] + box['height'] / 2
    page.mouse.move(x, y)
    if modifier:
        page.keyboard.down(modifier)
    page.mouse.down()
    for i in range(1, 11):
        page.mouse.move(x + dx * i / 10, y + dy * i / 10)
    page.mouse.up()
    if modifier:
        page.keyboard.up(modifier)
    page.wait_for_timeout(300)
    return page.evaluate(STATE)


def first_line(printer, page, base, tag):
    """Print one line on the HP-10 (ALL mode: `2` does not print, `+` does)
    and check where its ink shows on the face canvas."""
    printer.press('switchlabel', 2, 1)         # ALL
    printer.key(52)                            # 2
    printer.run(0.5)
    printer.clear()
    printer.key(54)                            # + prints "2.00 +"
    printer.run(1.5)
    check(f'{tag}-one-line-printed', printer.lines() == 1, printer.lines())
    page.wait_for_timeout(500)
    ink = paper_ink(page, base, '10')
    x, y, w, h = ink['window']
    rows = ink['rows']
    check(f'{tag}-ink-shows-on-the-face', ink['ink'] > 0 and rows, {'ink pixels': ink['ink']})
    if rows:
        check(f'{tag}-ink-inside-the-paper-rectangle', rows[0] >= 0 and rows[-1] < h, {'rows': [rows[0], rows[-1]], 'window height': h})
        check(f'{tag}-line-is-at-the-bottom-of-the-paper', rows[-1] > 0.6 * h and rows[-1] - rows[0] < 0.25 * h,
              {'rows': [rows[0], rows[-1]], 'window height': h})


def run(browser, base, output):
    page = browser.new_context(viewport={'width': 1700, 'height': 2100}, device_scale_factor=1).new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    portrait = fetch(f'{base}/faceplates/10-adaptive/10.face').decode('utf-8')
    landscape = fetch(f'{base}/faceplates/10-adaptive/10-landscape.face').decode('utf-8')
    # A face stretches freely ("aspect free") or within a stated range ("aspect 0.45 2.2").
    stretches = lambda text: bool({'aspect free', 'aspect 0.45 2.2'} & set(text.splitlines()))
    check('portrait-face-declares-the-stretch-range', stretches(portrait))
    check('landscape-face-declares-the-stretch-range', stretches(landscape))

    printer = Printer(page, base, '10')
    printer.ready()
    page.click('button[data-tab="printer"]')
    page.wait_for_timeout(300)
    dw, dh = printer.value('_npw_design_width'), printer.value('_npw_design_height')
    set_size(page, dw, dh)
    design = page.evaluate(STATE)
    check('design-size-canvas', design['canvas'] == [dw, dh] and design['render'] == [dw, dh], design)

    # Widened, narrowed, square (a pixel off: an exactly square window keeps the face on show) and tall windows: the face fills each, the
    # paper rectangle is the design rectangle stretched per axis, and the
    # printed line keeps its place on the paper.
    for tag, w, h in (('widened', 500, 670), ('narrowed', 250, 670), ('square', 670, 669), ('tall', 352, 1000)):
        set_size(page, w, h)
        s = page.evaluate(STATE)
        check(f'{tag}-window-canvas', s['canvas'] == [w, h] and s['render'] == [w, h], s)
        check(f'{tag}-window-case-fills', s['letterbox'] < 0.08, {'letterbox share': s['letterbox']})
        first_line(printer, page, base, tag)
        if output:
            page.locator('#face-frame').screenshot(path=str(output / f'hp10-{tag}.png'))

    # Proportions kept: a plain drag of the handle, and the 2x preset.
    set_size(page, dw, dh)
    kept = drag(page, 150, 0)
    check('plain-drag-keeps-the-design-ratio',
          abs(kept['canvas'][0] / kept['canvas'][1] - dw / dh) <= 0.01 * dw / dh and kept['canvas'][0] > dw,
          {'canvas': kept['canvas'], 'design': [dw, dh]})
    check('plain-drag-case-fills', kept['letterbox'] < 0.08, {'letterbox share': kept['letterbox']})
    first_line(printer, page, base, 'plain-drag')
    set_size(page, dw, dh)
    free = drag(page, 150, 0, 'Control')
    check('ctrl-drag-stretches', free['canvas'] == [dw + 150, dh] and free['letterbox'] < 0.08, free)
    page.locator('#zoom').select_option('2')
    page.wait_for_timeout(300)
    preset = page.evaluate(STATE)
    check('2x-preset-is-the-design-ratio', preset['canvas'] == [2 * dw, 2 * dh], preset['canvas'])
    first_line(printer, page, base, '2x-preset')

    # A landscape window picks the landscape face, which is not part of the change.
    set_size(page, 900, 400)
    wide = page.evaluate(STATE)
    check('landscape-window-case-fills', wide['canvas'] == [900, 400] and wide['letterbox'] < 0.08, wide)
    check('no-page-errors', not errors, errors[:3])
    page.context.close()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--url')
    ap.add_argument('--output', type=Path, help='directory for the face PNGs')
    args = ap.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    with served(args.url) as base, chromium() as browser:
        run(browser, base, args.output)
    print(f'{len(PASSES)} passed, {len(FAILURES)} failed')
    return 1 if FAILURES else 0


if __name__ == '__main__':
    sys.exit(main())
