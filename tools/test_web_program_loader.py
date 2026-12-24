#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the keyboard loader through the test bridge and run a handbook example.

    python3 tools/test_web_program_loader.py [--url URL] [--output DIR]
"""
import sys
from pathlib import Path

from web_test_support import (ROOT, Checks, arguments, chromium, click_key, display,
                              new_page, open_model, served, until)

check = Checks()
FIXTURES = ROOT / 'tests' / 'fixtures' / 'programs'


def load_listing(page, path):
    data = path.read_bytes() if isinstance(path, Path) else path
    return page.evaluate("""listing => {
        const m = nonpareilTest.module();
        const p = m._malloc(m.lengthBytesUTF8(listing) + 1);
        try {
            m.stringToUTF8(listing, p, m.lengthBytesUTF8(listing) + 1);
            return [m.UTF8ToString(m._npw_program_load(p, 1)), m._npw_program_status()];
        } finally { m._free(p); }
    }""", data.decode('utf-8'))


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        for model in ('35', '41cv', '65', '25', '15c'):
            open_model(page, model)
            page.locator('[data-tab="stack"]').click()
            check(model + '-files-has-no-listing-loader', page.locator('#program-load').count() == 0)

        open_model(page, '25')
        message, status = load_listing(page, FIXTURES / 'hp25-balloon.txt')
        check('hp25-balloon-loads-and-verifies', status == 0, message)
        # Handbook page 81: 30 ENTER 35 R/S displays 8312.13.
        for key in (64, 72, 31, 64, 53, 74):
            click_key(page, base, '25', key)
        shown = until(page, lambda: '8312.13' in display(page) and display(page), 20)
        check('handbook-example-runs', shown, display(page))
        page.locator('#calc-pane').screenshot(path=str(args.output / 'item15-hp25-balloon-result.png'))

        # Refusals: bad code (names the line), wrong model, paused calculator.
        bad = b'model: 25\n01  ENTER  31\n02  ?  99 99 99 99 99 99 99\n'
        message, status = load_listing(page, bad)
        check('bad-listing-refused', status != 0 and message.strip() != '', message)
        message, status = load_listing(page, FIXTURES / 'hp15c-eiffel.txt')
        check('wrong-model-refused', status != 0 and '15' in message, message)
        page.click('#pause')
        message, status = load_listing(page, FIXTURES / 'hp25-balloon.txt')
        check('paused-calculator-refused', status != 0, message)
        page.click('#pause')
        open_model(page, '15c')
        if not display(page).strip():
            click_key(page, base, '15c', 41)
        until(page, lambda: display(page).strip(), 5)
        click_key(page, base, '15c', 35)
        message, status = load_listing(page, FIXTURES / 'hp15c-eiffel.txt')
        check('hp15c-eiffel-loads-and-verifies', status == 0, message)
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
