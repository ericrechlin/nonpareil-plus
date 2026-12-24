#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Stack and Registers flags and the Internal Debugger tab.

Each flag's tooltip gives its purpose from the owner's handbook, or "User
Flag". A flag with side effects asks Yes/No first; No changes nothing, and
15C flag 8 runs the calculator's own SF 8 / CF 8. Opening the Internal
Debugger leaves the calculator running, and a paused calculator's
Resume button is red.

    python3 tools/test_web_flags_debugger.py [--url URL] [--output DIR]
"""
import re
import sys

from web_test_support import (ROOT, Checks, arguments, chromium, face_text, new_page, open_model,
                              press_face_point, served, until)
import test_web

check = Checks()


def flag(page, number):
    return page.locator(f'#stack-flags input[aria-label="Flag {number}"]')


def tip(page, number):
    return flag(page, number).evaluate('box => box.closest("label").title')


def question(page):
    return page.evaluate("document.getElementById('confirm-dialog').open && "
                         "document.getElementById('confirm-message').textContent")


def running(page):
    return page.evaluate('!!window.nonpareilTest.module()._npw_running()')


def main():
    args = arguments(__doc__, ROOT / 'build' / 'test-web-flags-debugger')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=2)
        errors = []
        page.on('pageerror', lambda error: errors.append(str(error)))
        alerts = []
        page.on('dialog', lambda d: (alerts.append(d.message), d.accept()))

        # 15C: on and showing X, as SF 8 needs.
        open_model(page, '15c')
        test_web.install_helpers(page)
        # ON (this face's coordinates have decimals), then a key clears Pr Error.
        box = page.locator('#face').bounding_box()
        face, W, H = face_text(base, '15c', box['width'] / box['height'])
        x, y, w, h = map(float, re.search(r'^key\s+41\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)',
                                          face, re.M).groups())
        press_face_point(page, (x + w / 2) / W, (y + h / 2) / H, 200)
        until(page, lambda: page.evaluate('window.__np.display()').strip() != '', 5)
        page.evaluate('window.__np.key(8, 300)')
        until(page, lambda: '0.0000' in page.evaluate('window.__np.display()'), 5)
        check('15c-on', '0.0000' in page.evaluate('window.__np.display()'), page.evaluate('window.__np.display()'))
        page.click('[data-tab="stack"]')
        page.wait_for_timeout(300)
        check('15c-flag-1-tooltip', tip(page, 1) == 'User Flag', tip(page, 1))
        check('15c-flag-8-tooltip', 'Complex mode' in tip(page, 8), tip(page, 8))
        check('15c-flag-9-tooltip', 'blink' in tip(page, 9), tip(page, 9))

        flag(page, 1).click()
        page.wait_for_timeout(200)
        check('15c-user-flag-asks-nothing', not question(page) and flag(page, 1).is_checked())

        flag(page, 8).click()
        until(page, lambda: bool(question(page)), 3)
        asked = question(page) or ''
        check('15c-flag-8-asks', 'imaginary' in asked and '?' in asked, asked)
        names = page.locator('#confirm-buttons button').all_text_contents()
        check('15c-flag-8-yes-no', names == ['Yes', 'No'], names)
        page.locator('#confirm-dialog').screenshot(path=str(args.output / '15c-flag-8-question.png'))
        page.click('#confirm-cancel')
        page.wait_for_timeout(300)
        check('15c-no-leaves-flag-8-clear', not flag(page, 8).is_checked())

        flag(page, 8).click()
        until(page, lambda: bool(question(page)), 3)
        page.click('#confirm-yes')
        until(page, lambda: flag(page, 8).is_checked(), 3)
        check('15c-yes-sets-flag-8', flag(page, 8).is_checked(), alerts)
        flag(page, 8).click()
        until(page, lambda: bool(question(page)), 3)
        check('15c-clearing-flag-8-asks', 'leaves Complex' in (question(page) or ''), question(page))
        page.click('#confirm-yes')
        until(page, lambda: not flag(page, 8).is_checked(), 3)
        check('15c-yes-clears-flag-8', not flag(page, 8).is_checked())

        # The Internal Debugger tab does not pause.
        check('running-before-debugger', running(page))
        page.click('[data-tab="debugger"]')
        page.wait_for_timeout(700)
        check('debugger-tab-keeps-running', running(page) and
              page.locator('#pause').text_content() == 'Pause',
              page.locator('#pause').text_content())
        color = lambda: page.locator('#pause').evaluate('b => getComputedStyle(b).backgroundColor')
        running_color = color()
        page.click('#pause')
        until(page, lambda: page.locator('#pause').text_content() == 'Resume', 3)
        page.mouse.move(0, 0)  # not hovering
        page.wait_for_timeout(200)
        check('paused-resume-is-red', color() == 'rgb(179, 38, 30)', color())
        page.locator('#pause').screenshot(path=str(args.output / 'paused-resume.png'))
        bar = page.locator('#pause').bounding_box()
        page.screenshot(path=str(args.output / 'paused-toolbar.png'),
                        clip={'x': 0, 'y': bar['y'] - 8, 'width': 900, 'height': bar['height'] + 16})
        page.click('#pause')
        until(page, lambda: page.locator('#pause').text_content() == 'Pause', 3)
        page.mouse.move(0, 0)
        page.wait_for_timeout(200)
        check('running-pause-not-red', color() == running_color, color())

        # HP-41CV: an internal flag explains itself first; No changes nothing.
        open_model(page, '41cv')
        page.wait_for_timeout(1500)
        page.click('[data-tab="stack"]')
        page.wait_for_timeout(300)
        check('41-flag-21-tooltip', 'printer' in tip(page, '21').lower(), tip(page, '21'))
        check('41-flag-05-tooltip', tip(page, '05') == 'User Flag', tip(page, '05'))
        before = flag(page, '30').is_checked()
        flag(page, '30').click()
        until(page, lambda: bool(question(page)), 3)
        check('41-flag-30-internal', 'internal use' in (question(page) or ''), question(page))
        page.locator('#confirm-dialog').screenshot(path=str(args.output / '41cv-flag-30-question.png'))
        page.click('#confirm-cancel')
        page.wait_for_timeout(300)
        check('41-no-leaves-flag-30', flag(page, '30').is_checked() == before)
        check('no-browser-errors', not errors, errors)
        check('no-alerts', not alerts, alerts)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
