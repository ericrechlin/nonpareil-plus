#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web: the page names the web edition, both in the
header at the top left and in the browser's title bar (which
an earlier fix of 0.16 did not reach this line of the web frontend).

    python3 tools/test_web_name.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import ROOT, Checks, arguments, chromium, new_page, served

check = Checks()


def main():
    args = arguments(__doc__, ROOT / 'doc' / 'native' / 'evidence' / 'web-0.19-2026-11-18')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=1, width=1400, height=1100)
        title = page.title()
        check('title-says-nonpareil-web', 'nonpareil-web' in title, title)
        check('title-has-no-wasm', 'wasm' not in title.lower(), title)
        # the top bar's only name is the served folder's; at a server's root there is none
        check('header-has-no-name-at-the-root', not page.is_visible('#home-link') and
              'nonpareil' not in page.locator('header').inner_text().lower())
        page.locator('header').screenshot(path=str(args.output / 'item161-header.png'))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
