#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web: the browser must not draw a box around the
faceplate. The faceplate canvas takes focus so its keys reach the calculator
(app.js: tabIndex 0), and the browser's default focus ring drew the box. The
ring is removed; the focus is kept, so the calculator still takes its keys.

    python3 tools/test_web_focus_ring.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import ROOT, Checks, arguments, chromium, click_key, display, new_page, open_model, served

check = Checks()


def outline(page):
    return page.evaluate('''() => { const s = getComputedStyle(document.getElementById('face'));
      return {style: s.outlineStyle, width: s.outlineWidth, color: s.outlineColor}; }''')


def press(page, key):
    page.keyboard.down(key)
    page.wait_for_timeout(100)
    page.keyboard.up(key)
    page.wait_for_timeout(200)


def main():
    args = arguments(__doc__, ROOT / 'doc' / 'native' / 'evidence' / 'web-0.19-2026-11-18')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=1, width=1400, height=1100)
        open_model(page, '15c', 'adaptive')
        page.wait_for_timeout(300)

        click_key(page, base, '15c', 41)                            # ON; the press also focuses the faceplate
        page.wait_for_timeout(1200)
        focused = page.evaluate("document.activeElement && document.activeElement.id")
        check('faceplate-takes-focus', focused == 'face', focused)
        o = outline(page)
        check('no-focus-outline-on-faceplate', o['style'] == 'none', o)
        box = page.locator('#face').bounding_box()                  # the faceplate with 24px around it,
        page.screenshot(path=str(args.output / 'item162-focused-faceplate.png'),   # where a ring would show
                        clip={'x': box['x'] - 24, 'y': box['y'] - 24,
                              'width': box['width'] + 48, 'height': box['height'] + 48})

        page.keyboard.press('Backspace')                            # CLx dismisses Pr Error
        page.wait_for_timeout(300)
        page.keyboard.press('7')                                    # a digit must reach the calculator
        page.wait_for_timeout(300)
        check('keys-still-reach-calculator-after-focus', '7' in display(page), display(page))

        page.keyboard.press('Tab')                                  # keyboard focus, not a click
        page.wait_for_timeout(150)
        page.evaluate("document.getElementById('face').focus()")
        page.wait_for_timeout(150)
        o = outline(page)
        check('no-focus-visible-outline-either', o['style'] == 'none', o)
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
