#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The release of a key never reaches the page: the session is kept after ten seconds all the same,
and the key goes up when the window loses the focus or the page is hidden."""
import time

from web_test_support import Checks, arguments, chromium, new_page, served

STORED = "() => localStorage.getItem('nonpareil.session.25')"
IDLE = "() => !!cCall('inputs_idle')"


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        page.evaluate("location.hash = '25'")
        page.wait_for_function("nonpareilTest.currentModel === '25'")
        page.wait_for_timeout(2500)
        page.evaluate("document.activeElement?.blur()")
        before = page.evaluate(STORED)
        page.keyboard.down('2')                      # and no page.keyboard.up
        start = time.monotonic()
        page.wait_for_timeout(300)
        check('The key is down', not page.evaluate(IDLE))
        while time.monotonic() - start < 16 and page.evaluate(STORED) == before:
            page.wait_for_timeout(200)
        waited = time.monotonic() - start
        kept = page.evaluate(STORED)
        check('The session is kept after ten seconds with a key down', kept != before and 9 <= waited < 16, f'{waited:.1f} s')
        check('The save leaves the key down', not page.evaluate(IDLE))
        page.evaluate("window.dispatchEvent(new Event('blur'))")
        check('The key goes up when the window loses the focus', page.evaluate(IDLE))
        page.keyboard.up('2')
        page.keyboard.down('3')
        check('Another key is down', not page.evaluate(IDLE))
        page.evaluate("""() => {
            Object.defineProperty(document, 'hidden', {configurable: true, get: () => true});
            document.dispatchEvent(new Event('visibilitychange'));
        }""")
        check('The key goes up when the page is hidden', page.evaluate(IDLE))
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
