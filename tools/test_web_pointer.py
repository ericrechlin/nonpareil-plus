#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""0.16 (web): over a key the mouse pointer is a hand; elsewhere on
the faceplate it is the default arrow, and it is the arrow again once the
pointer leaves the face. The hit test is the core's own (npw_control_at ->
np_control_at, what a press acts on).

    python3 tools/test_web_pointer.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import (ROOT, Checks, arguments, button_box, chromium, new_page,
                              open_model, served)

check = Checks()


def cursor(page):
    return page.evaluate("getComputedStyle(document.getElementById('face')).cursor")


def touch_keys(check, browser, base):
    with browser.new_context(has_touch=True, is_mobile=True, viewport={'width': 390, 'height': 844}) as phone:
        page = phone.new_page()
        page.goto(base + '/#15c')
        page.wait_for_function("window.nonpareilTest?.currentModel === '15c'")
        box = page.locator('#face').bounding_box()
        x, y, w, h, W, H = button_box(base, '15c', 41, box['width'] / box['height'])
        key = box['x'] + (x + w / 2) * box['width'] / W, box['y'] + (y + h / 2) * box['height'] / H
        page.evaluate('() => { window.buzz = []; navigator.vibrate = ms => buzz.push(ms); }')
        page.mouse.click(*key)
        page.touchscreen.tap(box['x'] + 3, box['y'] + 3)
        check('no vibration from the mouse or the bezel', page.evaluate('buzz') == [])
        page.touchscreen.tap(*key)
        check('one short vibration on a key', page.evaluate('buzz') == [8])
        check('no tap highlight', page.locator('#face').evaluate(
            "e => getComputedStyle(e).webkitTapHighlightColor") == 'rgba(0, 0, 0, 0)')


def main():
    args = arguments(__doc__, ROOT / 'doc' / 'native' / 'evidence' / 'web-0.19-2026-11-18')
    with served(args.url) as base, chromium() as browser:
        touch_keys(check, browser, base)
        page = new_page(browser, base, scale=1, width=1400, height=1100)
        open_model(page, '15c', 'adaptive')
        page.wait_for_timeout(300)
        box = page.locator('#face').bounding_box()
        x, y, w, h, W, H = button_box(base, '15c', 41, box['width'] / box['height'])
        on_x = box['x'] + (x + w / 2) * box['width'] / W
        on_y = box['y'] + (y + h / 2) * box['height'] / H

        page.mouse.move(on_x, on_y)                                  # over the ON key
        page.wait_for_timeout(150)
        check('hand-over-a-key', cursor(page) == 'pointer', cursor(page))

        page.mouse.move(box['x'] + 6, box['y'] + 6)                  # bezel corner, no key
        page.wait_for_timeout(150)
        check('arrow-off-the-keys', cursor(page) == 'default', cursor(page))

        page.mouse.move(on_x, on_y)
        page.wait_for_timeout(150)
        page.mouse.move(1, 1)                                        # off the page: pointerleave
        page.wait_for_timeout(150)
        check('arrow-after-leaving-the-face', cursor(page) == 'default', cursor(page))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
