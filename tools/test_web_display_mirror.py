#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The text display mirror under the faceplate matches
the LCD. Blank HP-10 digits read as spaces (not "A"), and the Voyager
"running" message reads "running" (not "??????9"), with g only there.

The mirror is np_display_text, the decoder Win32 Copy Display as Text also
uses; tests/display_text_mirror.c covers it on the host.

    python3 tools/test_web_display_mirror.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import (Checks, arguments, chromium, click_key, display,
                              mirror, new_page, open_model, served, until)

check = Checks()

# Voyager loops that never end: P/R, LBL A, GTO A, P/R, f A (11C/15C) and
# P/R, GTO 01, P/R, R/S (12C). Keys are KML button numbers.
LOOPS = {
    '15c': [43, 31, 42, 21, 11, 22, 11, 43, 31, 42, 11],
    '11c': [43, 31, 42, 21, 11, 22, 11, 43, 31, 42, 11],
    '12c': [42, 31, 43, 33, 47, 37, 42, 31, 31],
}


def power_on_voyager(page, base, model):
    if not display(page).strip():
        click_key(page, base, model, 41)          # ON
    until(page, lambda: display(page).strip(), 5)
    click_key(page, base, model, 35)              # clear Pr Error / CLx


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=2)

        open_model(page, '10')
        text = until(page, lambda: mirror(page).strip() and mirror(page), 8)
        check('hp10-blank-digits-are-spaces', text and 'A' not in text, text)
        check('hp10-reads-0.00', text and text.strip() == '0.00', text)
        page.locator('#calc-pane').screenshot(path=str(args.output / 'item18-hp10-mirror.png'))

        for model, keys in LOOPS.items():
            open_model(page, model)
            power_on_voyager(page, base, model)
            for key in keys:
                click_key(page, base, model, key)
            seen = until(page, lambda: 'running' in mirror(page) and mirror(page), 6, 40)
            check(model + '-running-message', seen, mirror(page))
            if seen and model == '15c':
                page.locator('#calc-pane').screenshot(
                    path=str(args.output / 'item18-15c-running-mirror.png'))
            samples = []
            for _ in range(30):
                samples.append(mirror(page))
                page.wait_for_timeout(35)
            check(model + '-no-unknown-glyphs-while-running',
                  not any('?' in s or '9' in s for s in samples), sorted(set(samples)))
            click_key(page, base, model, 31)          # R/S stops the program
            page.wait_for_timeout(400)
            click_key(page, base, model, 35)
            click_key(page, base, model, 19)          # 9
            text = until(page, lambda: '9' in mirror(page) and mirror(page), 4)
            check(model + '-nine-outside-running-is-9', text and 'g' not in text, mirror(page))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
