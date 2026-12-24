#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Switching calculators remembers the orientation, as it does the size and Compact Mode.

Turn a calculator with Rotate (not locked), open another, and open the first again: it comes back in
the orientation it was turned to. A calculator never turned opens in its standard orientation; a
reload keeps the choice; a lock, when set, still wins; and a drag of the face to the other shape is
remembered too.

    python3 tools/test_web_orientation_memory.py [--url URL] [--output DIR]
"""
from web_test_support import ROOT, Checks, arguments, chromium, new_page, open_model, served, until

check = Checks()


def call(page, name, *args):
    return page.evaluate('([n, a]) => window.nonpareilTest.module()["_npw_" + n](...a)', [name, list(args)])


def shown(page):
    return chr(call(page, 'shown_orientation'))


def stored(page, model, key='nonpareil.orientation.'):
    return page.evaluate('k => window.localStorage.getItem(k)', key + model)


def main():
    args = arguments(__doc__, ROOT / 'build' / 'test-web-orientation-memory')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=1)
        open_model(page, '15c')                       # landscape standard
        rotate = page.locator('#rotate-button')
        check('15c-opens-in-its-standard-orientation', shown(page) == 'L' and stored(page, '15c') in (None, 'L'),
              (shown(page), stored(page, '15c')))
        rotate.click()
        until(page, lambda: shown(page) == 'P', 5)
        check('15c-turned-portrait-and-remembered', shown(page) == 'P' and stored(page, '15c') == 'P',
              (shown(page), stored(page, '15c')))

        open_model(page, '65')                        # another calculator, portrait standard
        check('another-calculator-opens-in-its-standard-orientation',
              shown(page) == 'P' and stored(page, '65') in (None, 'P'), (shown(page), stored(page, '65')))
        open_model(page, '15c')
        until(page, lambda: shown(page) == 'P', 5)
        w, h = page.evaluate("() => { const r = document.getElementById('face').getBoundingClientRect(); return [r.width, r.height]; }")
        check('15c-comes-back-portrait', shown(page) == 'P' and h > w and not call(page, 'orientation_lock'),
              (shown(page), w, h, call(page, 'orientation_lock')))

        # The other calculator, turned the other way.
        open_model(page, '65')
        page.locator('#rotate-button').click()
        until(page, lambda: shown(page) == 'L', 5)
        open_model(page, '15c')
        check('15c-still-portrait', shown(page) == 'P')
        open_model(page, '65')
        check('65-comes-back-landscape', shown(page) == 'L' and stored(page, '65') == 'L', (shown(page), stored(page, '65')))

        # Back to the standard one: remembered as such.
        page.locator('#rotate-button').click()
        until(page, lambda: shown(page) == 'P', 5)
        open_model(page, '15c')
        open_model(page, '65')
        check('65-turned-back-and-remembered', shown(page) == 'P' and stored(page, '65') == 'P', (shown(page), stored(page, '65')))

        # A reload keeps it.
        open_model(page, '15c')
        page.reload()
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        open_model(page, '15c')
        until(page, lambda: shown(page) == 'P', 5)
        check('reload-keeps-the-orientation', shown(page) == 'P', shown(page))

        # A lock wins over the remembered orientation, and Rotate while locked moves both.
        page.check('#orientation-lock')
        page.wait_for_timeout(200)
        check('locked-where-it-is', call(page, 'orientation_lock') == ord('P') and shown(page) == 'P')
        page.locator('#rotate-button').click()
        until(page, lambda: shown(page) == 'L', 5)
        check('rotate-while-locked-follows', call(page, 'orientation_lock') == ord('L') and stored(page, '15c') == 'L',
              (call(page, 'orientation_lock'), stored(page, '15c')))
        open_model(page, '65')
        open_model(page, '15c')
        check('locked-orientation-comes-back', shown(page) == 'L' and call(page, 'orientation_lock') == ord('L'), shown(page))
        page.uncheck('#orientation-lock')
        page.wait_for_timeout(200)
        check('unlocked-keeps-what-is-shown', shown(page) == 'L' and stored(page, '15c') == 'L')
        check('no-page-errors', not page.errors, page.errors)
    check.finish()


if __name__ == '__main__':
    main()
