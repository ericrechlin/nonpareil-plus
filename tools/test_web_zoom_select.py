#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web: after the calculator is resized, the zoom
dropdown shows the current zoom, often fractional, and any level can be picked
from it. Before the fix a free-stretched adaptive face left the dropdown on the
last preset; picking that preset again fired no change, so the face stayed
resized.

    python3 tools/test_web_zoom_select.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import ROOT, Checks, arguments, chromium, new_page, open_model, served

check = Checks()


def face(page):
    return page.evaluate('''() => { const r = document.getElementById('face').getBoundingClientRect();
      const M = window.nonpareilTest.module();
      return {w: r.width, h: r.height, dw: M._npw_design_width(), dh: M._npw_design_height()}; }''')


def zoom(page):
    return page.evaluate('''() => { const s = document.getElementById('zoom');
      return {value: s.value, text: s.options[s.selectedIndex].textContent}; }''')


def drag(page, dx, dy):
    box = page.locator('#face-resize').bounding_box()
    x, y = box['x'] + box['width'] / 2, box['y'] + box['height'] / 2
    page.mouse.move(x, y)
    page.mouse.down()
    for i in range(1, 11):
        page.mouse.move(x + dx * i / 10, y + dy * i / 10)
    page.mouse.up()
    page.wait_for_timeout(300)


def reset(page):
    page.evaluate("window.nonpareilTest.setFaceSize(window.nonpareilTest.module()._npw_design_width(),"
                  " window.nonpareilTest.module()._npw_design_height())")
    page.wait_for_timeout(200)


def main():
    args = arguments(__doc__, ROOT / 'doc' / 'native' / 'evidence' / 'web-0.19-2026-11-18')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=1, width=1600, height=1300)
        open_model(page, '15c', 'adaptive')
        page.wait_for_timeout(300)

        # 1. A drag to a fractional size shows that zoom in the dropdown.
        page.select_option('#zoom', '2')
        page.wait_for_timeout(200)
        reset(page)
        drag(page, 55, 0)
        f = face(page)
        shown = zoom(page)
        expected = round(f['w'] / f['dw'], 2)
        check('dropdown-shows-fractional-zoom-after-resize', shown['value'] == str(expected) and
              shown['text'] == f'{expected}×', (shown, expected, f))
        page.locator('#face-frame').screenshot(path=str(args.output / 'item164-fractional-zoom.png'))

        # 2. Re-picking the preset that was last picked (2x) must act; before the fix it did nothing.
        page.select_option('#zoom', '2')
        page.wait_for_timeout(300)
        g = face(page)
        check('repicking-2x-after-resize-applies', abs(g['w'] - g['dw'] * 2) <= 1, (g, g['dw'] * 2))
        check('dropdown-back-on-2x', zoom(page)['value'] == '2', zoom(page))

        # 3. Any other level can be picked straight after a resize.
        drag(page, -40, 0)
        page.select_option('#zoom', '3')
        page.wait_for_timeout(300)
        h = face(page)
        check('picking-3x-after-resize-applies', abs(h['w'] - h['dw'] * 3) <= 1, (h, h['dw'] * 3))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
