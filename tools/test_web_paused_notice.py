#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web part: pressing a calculator key while the
emulator is paused shows a short on-screen notice, with the rule, words and
duration shared with Win32 and Android (native/pause_notice.h). It is not
modal: it takes no focus or pointer input, goes away on its own and at once
on Resume.

    python3 tools/test_web_paused_notice.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import (Checks, arguments, chromium, click_key, new_page,
                              open_model, served, until)

check = Checks()


def notice_visible(page):
    return page.evaluate("!document.getElementById('paused-notice').hidden")


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=2)
        open_model(page, '15c')
        click_key(page, base, '15c', 23)
        check('running-key-shows-no-notice', not notice_visible(page))

        page.click('#pause')
        until(page, lambda: page.locator('#pause').text_content() == 'Resume', 3)
        check('paused', page.locator('#pause').text_content() == 'Resume')

        # Bezel click: not a calculator key, so no notice.
        box = page.locator('#face').bounding_box()
        page.mouse.click(box['x'] + 4, box['y'] + 4)
        page.wait_for_timeout(150)
        check('bezel-click-shows-no-notice', not notice_visible(page))

        page.mouse.move(box['x'] + 2, box['y'] + 2)
        page.mouse.down()
        page.mouse.up()
        click_key(page, base, '15c', 23)
        check('mouse-key-while-paused-shows-notice', notice_visible(page))
        words = page.locator('#paused-notice').text_content()
        check('notice-uses-shared-words', words.startswith('The calculator is paused') and 'Resume' in words,
              words)  # NP_PAUSE_NOTICE_TEXT, native/pause_notice.h
        check('notice-is-a-status-not-a-dialog',
              page.evaluate("document.getElementById('paused-notice').getAttribute('role')") == 'status'
              and not page.evaluate("!!document.querySelector('dialog[open]')"))
        check('notice-takes-no-pointer-input',
              page.evaluate("getComputedStyle(document.getElementById('paused-notice')).pointerEvents") == 'none')
        check('pause-button-highlighted', page.evaluate("$('pause').classList.contains('attention')"))
        box = page.locator('#paused-notice').bounding_box()
        check('notice-clears-toolbar-and-calculator', all(
            box['y'] + box['height'] <= page.locator(s).bounding_box()['y'] + 0.5
            for s in ('#toolbar', '#calc-pane')))
        page.screenshot(path=str(args.output / 'item1-paused-notice.png'))
        check('notice-goes-away', until(page, lambda: not notice_visible(page), 5))

        # Keyboard: a key the calculator maps (digit 7) while paused.
        page.locator('#face').focus()
        page.keyboard.down('7')
        page.wait_for_timeout(60)
        visible = notice_visible(page)
        page.keyboard.up('7')
        check('keyboard-key-while-paused-shows-notice', visible)
        check('focus-stays-on-face', page.evaluate("document.activeElement.id") == 'face',
              page.evaluate("document.activeElement.id"))
        until(page, lambda: not notice_visible(page), 5)
        page.keyboard.press('ArrowUp')                 # not a calculator key
        page.wait_for_timeout(100)
        check('unmapped-key-shows-no-notice', not notice_visible(page))

        # Typing into a tool-panel field is not a calculator key.
        page.locator('[data-tab="debugger"]').click()
        page.locator('#bp-add-text').fill('')
        page.locator('#bp-add-text').type('12')
        page.wait_for_timeout(100)
        check('text-field-typing-shows-no-notice', not notice_visible(page))

        click_key(page, base, '15c', 23)
        check('notice-shown-again', notice_visible(page))
        page.click('#pause')
        until(page, lambda: page.locator('#pause').text_content() == 'Pause', 3)
        check('resume-hides-notice-at-once', until(page, lambda: not notice_visible(page), 0.3))
        click_key(page, base, '15c', 23)
        check('resumed-key-shows-no-notice', not notice_visible(page))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
