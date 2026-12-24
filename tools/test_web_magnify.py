#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Appearance dialog's "Magnify display", as View > Magnify Display in Nonpareil+: larger
digits in the same glass, off by default, remembered per model and orientation, on every model but
the HP-75C. Saves each face without and with it.

    python3 tools/test_web_magnify.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import ROOT, Checks, arguments, chromium, new_page, open_model, served, until

check = Checks()


def call(page, name, *args):
    return page.evaluate('([n, a]) => window.nonpareilTest.module()["_npw_" + n](...a)', [name, list(args)])


def shot(page, output, name):
    page.wait_for_timeout(300)
    return page.locator('#face').screenshot(path=str(output / (name + '.png')))


def appearance(page):
    page.click('#appearance-button')
    return page.locator('#magnify-display')


def close(page):
    page.locator('#appearance-dialog .title button').click()


def toggle(page, on):
    appearance(page).set_checked(on)
    close(page)


def shown(page):
    box = appearance(page)
    state = box.is_checked()
    close(page)
    return state


def main():
    args = arguments(__doc__, ROOT / 'build' / 'test-web-magnify')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=2)
        for model in ('15c', '41cx', '10', '97'):
            open_model(page, model)
            if model == '15c':      # opens switched off: its ON key, bottom left
                width, height = page.locator('#face').bounding_box()['width'], page.locator('#face').bounding_box()['height']
                page.locator('#face').click(position={'x': width * 0.101, 'y': height * 0.87}, delay=200)
                page.wait_for_timeout(1500)
            page.wait_for_timeout(1500)     # a calculator still starting can miss a key
            page.locator('#face').focus()
            for key in '1234':
                page.keyboard.press(key, delay=150)
                page.wait_for_timeout(200)
            box = appearance(page)
            check(f'{model}-offered-and-off', box.is_visible() and not box.is_checked() and not call(page, 'magnify'))
            if model == '15c':
                page.locator('#appearance-dialog').screenshot(path=str(args.output / 'appearance-dialog.png'))
            close(page)
            before = shot(page, args.output, f'{model}-before')
            toggle(page, True)
            after = shot(page, args.output, f'{model}-after')
            check(f'{model}-magnified', call(page, 'magnify') == 1 and before != after)
            toggle(page, False)
            check(f'{model}-back-to-declared', not call(page, 'magnify') and shot(page, args.output, f'{model}-off') == before)

        # One choice for each orientation, kept over a reload and another model.
        open_model(page, '15c')
        toggle(page, True)
        page.click('#rotate-button')
        until(page, lambda: chr(call(page, 'shown_orientation')) == 'P', 5)
        check('portrait-has-its-own-choice', not shown(page) and not call(page, 'magnify'))
        page.click('#rotate-button')
        until(page, lambda: chr(call(page, 'shown_orientation')) == 'L', 5)
        check('landscape-still-on', shown(page) and call(page, 'magnify') == 1)
        open_model(page, '41cx')
        check('another-model-unaffected', not shown(page))
        page.reload()
        page.wait_for_function('() => window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        open_model(page, '15c')
        check('kept-after-reload', shown(page) and call(page, 'magnify') == 1)

        open_model(page, '75c')
        box = appearance(page)
        check('hp75-not-offered', not box.is_visible() and not call(page, 'magnify'))
        close(page)
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
