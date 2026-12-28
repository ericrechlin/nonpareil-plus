#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""After a click or tap on the triangle that hides or shows the toolbar, or on another button that stays where it is,
the next key goes to the calculator. Used from the keyboard, the triangle keeps the focus. Chromium and Firefox."""
import argparse
from pathlib import Path

from playwright.sync_api import sync_playwright

from check_saved import wait_for

CLICKED = ('#collapse-header', '#expand-header', '#theme', '#keyboard', '#keyboard', '#stack-link', '#stack-link')


def shown(page):
    return page.evaluate('engine.UTF8ToString(engine._lite_display())').strip()


def active(page):
    return page.evaluate('document.activeElement.id || document.activeElement.tagName')


def opened(browser, file, touch=False):
    page = browser.new_context(viewport={'width': 1200, 'height': 900}, has_touch=touch).new_page()
    page.goto(file.resolve().as_uri())
    wait_for(page, "document.body.dataset.ready === 'true'", 90)
    page.wait_for_timeout(700)
    return page


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--file', type=Path, required=True)
    args = parser.parse_args()
    failures = []

    def check(ok, *what):
        print('PASS' if ok else 'FAIL', *what)
        if not ok:
            failures.append(what)

    with sync_playwright() as playwright:
        for kind in (playwright.chromium, playwright.firefox):
            browser = kind.launch()
            for touch in (False, True):
                page = opened(browser, args.file, touch)
                for i, selector in enumerate(CLICKED):
                    button = page.locator(selector)
                    (button.tap if touch else button.click)()
                    page.wait_for_timeout(400)
                    before, digit = shown(page), str(i + 1)
                    page.keyboard.press(digit, delay=120)
                    page.wait_for_timeout(250)
                    after = shown(page)
                    check(active(page) == 'face' and after != before and digit in after, kind.name,
                          'tap' if touch else 'click', selector, 'then', digit, (active(page), before, after))
                page.context.close()
            page = opened(browser, args.file)
            for selector, key, focus in (('#collapse-header', 'Enter', 'expand-header'),
                                         ('#expand-header', 'Space', 'collapse-header')):
                page.locator(selector).press(key)
                page.wait_for_timeout(300)
                check(active(page) == focus, kind.name, key, 'on', selector, 'leaves the focus on', active(page))
            browser.close()
    print('FAIL' if failures else 'PASS', 'focus')
    return bool(failures)


if __name__ == '__main__':
    raise SystemExit(main())
