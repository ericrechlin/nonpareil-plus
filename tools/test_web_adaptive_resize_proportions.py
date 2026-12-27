#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web: dragging the resize handle of an adaptive face
stretches it freely; holding Ctrl (as on Windows) or Shift (the web's
convention) keeps the face's own proportions, with the axis the pointer moved
further leading. The modifier is read on every move, so pressing it mid-drag
takes effect at once. Bitmap skins keep their proportions either way.

    python3 tools/test_web_adaptive_resize_proportions.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import ROOT, Checks, arguments, chromium, new_page, served

check = Checks()


def face(page):
    return page.evaluate('''() => { const r = document.getElementById('face').getBoundingClientRect();
      const M = window.nonpareilTest.module();
      return {w: r.width, h: r.height, dw: M._npw_design_width(), dh: M._npw_design_height(),
              cw: M._npw_width(), ch: M._npw_height()}; }''')


def drag(page, dx, dy, modifier=None, press_midway=None):
    box = page.locator('#face-resize').bounding_box()
    x, y = box['x'] + box['width'] / 2, box['y'] + box['height'] / 2
    page.mouse.move(x, y)
    if modifier:
        page.keyboard.down(modifier)
    page.mouse.down()
    for i in range(1, 11):
        if press_midway and i == 6:
            page.keyboard.down(press_midway)
        page.mouse.move(x + dx * i / 10, y + dy * i / 10)
    page.mouse.up()
    for key in (modifier, press_midway):
        if key:
            page.keyboard.up(key)
    page.wait_for_timeout(300)
    return face(page)


def ratio(f):
    return f['w'] / f['h']


def reset(page):
    page.evaluate("window.nonpareilTest.setFaceSize(window.nonpareilTest.module()._npw_design_width(),"
                  " window.nonpareilTest.module()._npw_design_height())")
    page.wait_for_timeout(200)


def loaded_zoom(check, browser, base):
    from test_web_load_skin import load, upstream_zip
    page = new_page(browser, base, scale=2)
    page.evaluate("window.nonpareilTest.openModel('15c', 'adaptive')")
    page.wait_for_function("window.nonpareilTest.currentModel === '15c'")
    load(page, [{'name': 'upstream-15c.zip', 'mimeType': 'application/zip',
                 'buffer': upstream_zip('nui/voyager', '15c')}])
    page.wait_for_function("window.nonpareilTest.currentSkin.startsWith('loaded:')", timeout=90000)
    page.select_option('#zoom', '1')
    shown = face(page)
    title = page.get_attribute('#zoom', 'title')
    check('loaded-bitmap-at-1x-uses-css-pixels',
          page.evaluate('devicePixelRatio') == 2 and 'one CSS pixel' in title and
          shown['w'] == shown['cw'] and shown['h'] == shown['ch'], (title, shown))
    page.context.close()


def main():
    args = arguments(__doc__, ROOT / 'doc' / 'native' / 'evidence' / 'web-0.15-2026-11-15')
    with served(args.url) as base, chromium() as browser:
        loaded_zoom(check, browser, base)
        page = new_page(browser, base, scale=1, width=1600, height=1300)
        page.evaluate("window.nonpareilTest.openModel('15c', 'adaptive')")
        page.wait_for_function("window.nonpareilTest.currentModel === '15c' && "
                               "window.nonpareilTest.currentSkin === 'adaptive'", timeout=90000)
        page.wait_for_timeout(500)
        reset(page)
        start = face(page)
        design = start['dw'] / start['dh']
        check('starts-at-design-proportions', abs(ratio(start) - design) < 0.01, (start, design))

        free = drag(page, 240, -60, 'Control')
        check('ctrl-drag-stretches-freely', abs(free['w'] - (start['w'] + 240)) <= 1 and
              abs(free['h'] - (start['h'] - 60)) <= 1 and abs(ratio(free) - design) > 0.1, free)
        page.locator('#face-frame').screenshot(path=str(args.output / 'item14-free-stretch-15c.png'))

        reset(page)
        plain = drag(page, 240, 30)                           # width moved further: it leads
        check('plain-drag-keeps-proportions', abs(ratio(plain) - design) < 0.005, (ratio(plain), design))
        check('plain-drag-width-leads', abs(plain['w'] - (start['w'] + 240)) <= 1, plain)
        page.locator('#face-frame').screenshot(path=str(args.output / 'item14-proportional-15c.png'))

        reset(page)
        tall = drag(page, 20, 160)                            # height moved further: it leads
        check('plain-drag-height-leads', abs(tall['h'] - (start['h'] + 160)) <= 1 and
              abs(ratio(tall) - design) < 0.005, tall)

        reset(page)
        smaller = drag(page, -200, -10)
        check('proportional-shrink', abs(ratio(smaller) - design) < 0.005 and smaller['w'] < start['w'], smaller)

        reset(page)
        shift = drag(page, 240, -60, 'Shift')
        check('shift-changes-nothing', abs(ratio(shift) - design) < 0.005, (ratio(shift), design))

        reset(page)
        midway = drag(page, 260, -80, press_midway='Control')
        check('ctrl-pressed-mid-drag-applies', abs(ratio(midway) - design) > 0.1, (ratio(midway), design))

        reset(page)
        kept = drag(page, 200, -70)
        check('proportional-again-after-release', abs(ratio(kept) - design) < 0.005, kept)
        check('face-rendered-at-the-new-size', abs(kept['cw'] - kept['w']) <= 1 and
              abs(kept['ch'] - kept['h']) <= 1, kept)

        page.dblclick('#face-resize')
        page.wait_for_timeout(300)
        check('double-click-returns-to-fit', page.input_value('#zoom') == 'fit', page.input_value('#zoom'))
        reset(page)
        page.press('#face-resize', 'Home')
        page.wait_for_timeout(300)
        check('home-returns-to-fit', page.input_value('#zoom') == 'fit', page.input_value('#zoom'))

        # A bitmap skin keeps its proportions with or without a modifier.
        # (The package ships no bitmap skin, so one is loaded with Load skin... from
        # the upstream sources, as a user would.)
        from test_web_load_skin import load, upstream_zip
        page.evaluate("window.nonpareilTest.openModel('15c', 'adaptive')")
        load(page, [{'name': 'upstream-15c.zip', 'mimeType': 'application/zip',
                     'buffer': upstream_zip('nui/voyager', '15c')}])
        page.wait_for_function("window.nonpareilTest.currentSkin.startsWith('loaded:')", timeout=90000)
        page.wait_for_timeout(500)
        before = face(page)
        plain = drag(page, 150, -40)
        check('bitmap-plain-drag-keeps-proportions', abs(ratio(plain) - ratio(before)) < 0.01, (plain, before))
        with_ctrl = drag(page, 120, 10, 'Control')
        check('bitmap-ctrl-drag-keeps-proportions', abs(ratio(with_ctrl) - ratio(before)) < 0.01, with_ctrl)
        title = page.get_attribute('#face-resize', 'title')
        check('handle-says-how', 'Ctrl' in title and 'double-click' in title, title)
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
