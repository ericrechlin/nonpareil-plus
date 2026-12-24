#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web: the OFF/ON switch of the HP-35 (wired in 0.16)
moves only by a slide, with the mouse or a finger. A click or a tap on either
side does nothing; other switches (the HP-25's PRGM/RUN) still step on a click.

    python3 tools/test_web_power_switch.py [--url URL] [--output DIR]
"""
import re
import sys

from web_test_support import (Checks, arguments, chromium, display, fetch,
                              new_page, open_model, served, until)

check = Checks()


def switch_box(base, model, number):
    """A switch's rectangle in the first adaptive face's units, and the face's
    size: (x, y, w, h, W, H). The package ships adaptive faces only."""
    folder = f'{base}/faceplates/{model}-adaptive'
    kml = fetch(f'{folder}/{model}.kml').decode('latin-1')
    text = fetch(f'{folder}/' + re.search(r'face\s+"([^"]+)"', kml).group(1)).decode('utf-8')
    W, H = map(int, re.search(r'^size\s+(\d+)\s+(\d+)', text, re.M).groups())
    x, y, w, h = map(float, re.search(rf'^switch\s+{number}\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)', text, re.M).groups())
    return x, y, w, h, W, H


def points(page, box, fractions):
    """Page coordinates along the switch's middle line."""
    x, y, w, h, W, H = box
    face = page.locator('#face').bounding_box()
    sx, sy = face['width'] / W, face['height'] / H
    return [(face['x'] + (x + w * f) * sx, face['y'] + (y + h / 2) * sy) for f in fractions]


def mouse(page, path):
    page.mouse.move(*path[0])
    page.mouse.down()
    for p in path[1:]:
        page.mouse.move(*p, steps=3)
    page.mouse.up()
    page.wait_for_timeout(400)


def touch(page, path):
    cdp = page.context.new_cdp_session(page)
    def send(kind, p):
        cdp.send('Input.dispatchTouchEvent', {'type': kind, 'touchPoints': (
            [] if kind == 'touchEnd' else [{'x': p[0], 'y': p[1], 'id': 1}])})
    send('touchStart', path[0])
    for p in path[1:]:
        page.wait_for_timeout(30)
        send('touchMove', p)
    page.wait_for_timeout(30)
    send('touchEnd', path[-1])
    page.wait_for_timeout(400)


def lit(page):
    return bool(display(page).strip())


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '35')
        check('35-starts-on', until(page, lambda: lit(page)), display(page))
        box = switch_box(base, '35', 0)
        for side in (0.15, 0.85, 0.5):
            mouse(page, points(page, box, [side]))
        check('35-clicks-inert', lit(page), display(page))
        mouse(page, points(page, box, [0.8, 0.6, 0.4, 0.2]))
        check('35-mouse-slide-off', until(page, lambda: not lit(page)), display(page))
        page.locator('#calc-pane').screenshot(path=str(args.output / 'item13-web-35-off.png'))
        mouse(page, points(page, box, [0.85]))
        check('35-click-keeps-off', not lit(page), display(page))
        touch(page, points(page, box, [0.85]))
        check('35-tap-keeps-off', not lit(page), display(page))
        touch(page, points(page, box, [0.2, 0.35, 0.5, 0.65, 0.8]))
        check('35-touch-slide-on', until(page, lambda: lit(page)), display(page))
        page.locator('#calc-pane').screenshot(path=str(args.output / 'item13-web-35-on.png'))
        touch(page, points(page, box, [0.15]))
        check('35-tap-keeps-on', lit(page), display(page))
        check('35-still-35', page.evaluate('window.nonpareilTest.currentModel') == '35')

        # A mode switch still steps on a click: the HP-25's PRGM/RUN.
        open_model(page, '25')
        until(page, lambda: lit(page))
        before = display(page)
        mouse(page, points(page, switch_box(base, '25', 1), [0.5]))
        check('25-prgm-run-clicks', until(page, lambda: display(page) != before), (before, display(page)))
        check('no-page-errors', not page.errors, page.errors)
    sys.exit(check.finish())


if __name__ == '__main__':
    main()
