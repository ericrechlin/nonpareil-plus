#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the Printer tab's "Blue print color" setting
 in the page as a user meets it:
- a fresh profile starts with it on;
- the tape the printer draws on the faceplate follows it, as the Printer
  tab's roll does, on all six printing models: navy ink when on, none when
  off, and it switches while the calculator runs;
- the PNG download is always the black 1-bit tape, the same bytes with the
  setting on or off;
- turned off, it stays off after a reload, and the faceplate prints black
  from the first line.
    python3 tools/test_web_print_color.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import Checks, Printer, arguments, chromium, served
from test_web_paper_export import decode_png, download

check = Checks()
MODELS = ('97', '91', '92', '19c', '10', '95c')

# The navy pixels of a canvas: the thermal blue ink (NP_PAPER_BLUE_RGB).
INK = """id => { const c = document.getElementById(id);
  const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  let navy = 0;
  for (let i = 0; i < d.length; i += 4) {
    const r = d[i], g = d[i + 1], b = d[i + 2];
    if (r < 60 && g < 60 && b > 90 && b - r > 50) navy++;
  }
  return navy; }"""


def set_blue(page, on):
    page.evaluate("""on => { const box = document.getElementById('blue-print-color');
      box.checked = on; box.dispatchEvent(new Event('change')); }""", on)
    page.wait_for_timeout(400)


def face_navy(page):
    return page.evaluate(INK, 'face')


def roll_navy(page):
    page.click('#tabs button[data-tab="printer"]')
    page.wait_for_timeout(300)
    return page.evaluate(INK, 'paper')


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        context = browser.new_context(viewport={'width': 2200, 'height': 1500},
                                      device_scale_factor=1, accept_downloads=True)
        page = context.new_page()
        errors = []
        page.on('pageerror', lambda error: errors.append(str(error)))
        page.goto(base + '/index.html')
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)

        check('fresh-profile-blue-is-on', page.locator('#blue-print-color').is_checked())

        for model in MODELS:
            printer = Printer(page, base, model)
            printer.ready()
            # the ink is counted in pixels: the panel stays open, so the calculator keeps one size
            page.click('#tabs button[data-tab="printer"]')
            page.wait_for_timeout(300)
            face_before = face_navy(page)
            for _ in range(3):
                printer.print_line()
            page.wait_for_timeout(400)
            check(model + '-printed', printer.lines() >= 3, printer.lines())
            blue_face = face_navy(page)
            check(model + '-face-tape-blue', blue_face > face_before + 50, (face_before, blue_face))
            check(model + '-roll-blue', roll_navy(page) > 50)
            name, blue_png = download(page, '#paper-save-png')
            page.screenshot(path=str(args.output / f'{model}-print-blue.png'))

            set_blue(page, False)
            black_face = face_navy(page)
            check(model + '-face-tape-black', black_face == face_before, (face_before, black_face))
            check(model + '-roll-black', roll_navy(page) == 0)
            name, black_png = download(page, '#paper-save-png')
            page.screenshot(path=str(args.output / f'{model}-print-black.png'))
            check(model + '-png-same-either-way', blue_png == black_png,
                  (len(blue_png), len(black_png)))
            try:
                width, height, rows = decode_png(black_png)
                check(model + '-png-is-black-1-bit', width == 168 and height > 0)
            except Exception as error:   # decode_png names what is wrong
                check(model + '-png-is-black-1-bit', False, str(error))
            set_blue(page, True)
            check(model + '-face-tape-blue-again', face_navy(page) == blue_face)

        # Off is remembered, and a calculator opened afterward prints black.
        set_blue(page, False)
        page.reload()
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        check('reload-keeps-blue-off', not page.locator('#blue-print-color').is_checked())
        printer = Printer(page, base, '97')
        printer.ready()
        before = face_navy(page)
        printer.print_line()
        page.wait_for_timeout(400)
        check('reload-face-prints-black', printer.lines() >= 1 and face_navy(page) == before,
              (printer.lines(), before, face_navy(page)))
        check('no-page-errors', not errors, errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
