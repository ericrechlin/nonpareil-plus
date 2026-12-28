#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""After a click or tap on a toolbar button that stays where it is, the next key goes to the calculator. A button
used from the keyboard keeps the focus."""
import sys

from web_test_support import Checks, arguments, chromium, display, firefox, open_model, served, web_ui

web_ui.plain()

ACTIVE = "() => { const at = document.activeElement; return at.id || at.dataset.tab || at.tagName; }"
CLICKED = [('hide the toolbar', '#collapse-header'), ('show it', '#expand-header'), ('Theme', '#theme'),
           ('Rotate', '#rotate-button'), ('Rotate back', '#rotate-button'),
           ('open Stack', '#tabs [data-tab=stack]'), ('close Stack', '#tabs [data-tab=stack]'),
           ('open Keyboard labels', '#tabs [data-tab=keyboard]'), ('close them', '#tabs [data-tab=keyboard]'),
           ('open Settings', '#settings-button')]


def typed(page, digit):
    before = display(page)
    page.keyboard.press(digit, delay=120)
    page.wait_for_timeout(250)
    return before, display(page)


def pointer(check, name, browser, base, touch):
    context = browser.new_context(viewport={'width': 1500, 'height': 1000}, has_touch=touch)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda error: errors.append(str(error)))
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    open_model(page, '35')
    page.wait_for_timeout(500)
    for i, (what, selector) in enumerate(CLICKED):
        button = page.locator(selector)
        (button.tap if touch else button.click)()
        page.wait_for_timeout(400)
        digit = str(1 + i % 9)
        before, after = typed(page, digit)
        check(f'{name}: {what}, then {digit}', page.evaluate(ACTIVE) == 'face' and after != before and digit in after,
              (page.evaluate(ACTIVE), before, after))
    check(f'{name}: no errors', not errors, errors)
    context.close()


def keyboard(check, name, browser, base):
    page = browser.new_context(viewport={'width': 1500, 'height': 1000}).new_page()
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    open_model(page, '35')
    for start, key, focus in (('#collapse-header', 'Enter', 'expand-header'), ('#expand-header', 'Space', 'collapse-header'),
                              ('#theme', 'Space', 'theme'), ('#rotate-button', 'Enter', 'rotate-button'),
                              ('#tabs [data-tab=stack]', 'Enter', 'stack'), ('#tabs [data-tab=stack]', 'Space', 'stack')):
        page.locator(start).press(key)
        page.wait_for_timeout(400)
        at = page.evaluate(ACTIVE)
        check(f'{name}: {key} on {start} keeps the focus on the toolbar', at == focus, at)
    page.context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base:
        for name, launch in (('chromium', chromium), ('firefox', firefox)):
            with launch() as browser:
                pointer(check, name + ' click', browser, base, False)
                pointer(check, name + ' tap', browser, base, True)
                keyboard(check, name, browser, base)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
