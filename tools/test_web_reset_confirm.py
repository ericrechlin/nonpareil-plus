#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Reset and "New HP-41
session" ask for confirmation, so a stray click cannot wipe memory. Cancel
has the focus; Escape and Cancel change nothing.

    python3 tools/test_web_reset_confirm.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import (Checks, arguments, chromium, click_key, display,
                              new_page, open_model, served, until)

check = Checks()


def dialog_open(page):
    return page.evaluate("document.getElementById('confirm-dialog').open")


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '15c')
        if not display(page).strip():
            click_key(page, base, '15c', 41)
        until(page, lambda: display(page).strip(), 5)
        click_key(page, base, '15c', 35)
        for key in (37, 38, 39):                       # 1 2 3
            click_key(page, base, '15c', key)
        before = until(page, lambda: '123' in display(page) and display(page), 5)
        check('number-entered', before, display(page))

        page.click('#reset')
        check('reset-asks-first', dialog_open(page))
        check('cancel-has-focus', page.evaluate('document.activeElement.id') == 'confirm-cancel')
        check('dialog-names-the-model', '15C' in page.locator('#confirm-title').text_content(),
              page.locator('#confirm-title').text_content())
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'reset-confirmation.png'))
        page.keyboard.press('Escape')
        page.wait_for_timeout(300)
        check('escape-cancels', not dialog_open(page) and '123' in display(page), display(page))
        page.click('#reset')
        page.keyboard.press('Enter')                   # Enter on the focused Cancel
        page.wait_for_timeout(300)
        check('enter-on-cancel-keeps-memory', not dialog_open(page) and '123' in display(page), display(page))
        page.click('#reset')
        page.click('#confirm-reset')
        page.wait_for_timeout(800)
        check('confirmed-reset-resets', '123' not in display(page), display(page))

        open_model(page, '41cv')
        page.locator('[data-tab="stack"]').click()
        page.click('#hp41-new')
        check('new-session-asks-first', dialog_open(page))
        check('new-session-offers-both-choices',
              page.locator('#confirm-new-keep').is_visible() and page.locator('#confirm-new-remove').is_visible())
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'new-hp41-confirmation.png'))
        page.click('#confirm-cancel')
        check('new-session-cancelled', not dialog_open(page))
        check('top-bar-unchanged', page.evaluate(
            "[...document.querySelectorAll('header .toolbar-button')].every(b => getComputedStyle(b).borderRadius"
            " === getComputedStyle(document.getElementById('theme')).borderRadius)"))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
