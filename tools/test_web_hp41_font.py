#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Appearance offers the HP-41 display's lettering, on the HP-41 only, and
remembers the choice.

    python3 tools/test_web_hp41_font.py [--url http://127.0.0.1:8765]
"""
import sys

from web_test_support import Checks, arguments, chromium, new_page, open_model, served

FONT = "window.nonpareilTest.module()._npw_hp41_font(-1)"


def appearance(page):
    page.click('#appearance-button')
    page.wait_for_selector('#appearance-dialog[open]')


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '41cx')
        appearance(page)
        radios = page.locator('#hp41-font-radios input')
        check('the HP-41 offers its display lettering',
              page.is_visible('#hp41-font-group') and radios.count() > 1, radios.count())
        check('the list itself is not shown', not page.is_visible('#hp41-font-select'))
        before = page.evaluate(FONT)
        other = next(i for i in range(radios.count()) if int(radios.nth(i).get_attribute('value')) != before)
        chosen = int(radios.nth(other).get_attribute('value'))
        radios.nth(other).click()
        check('choosing it changes the display', page.evaluate(FONT) == chosen, (before, page.evaluate(FONT)))
        page.reload()
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        open_model(page, '41cx')
        appearance(page)
        check('the choice is remembered', page.evaluate(FONT) == chosen
              and page.locator(f'#hp41-font-radios input[value="{chosen}"]').is_checked(), page.evaluate(FONT))
        page.click('#appearance-dialog .title button')
        open_model(page, '15c')
        appearance(page)
        check('other calculators do not offer it', not page.is_visible('#hp41-font-group'))
        check('no page errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
