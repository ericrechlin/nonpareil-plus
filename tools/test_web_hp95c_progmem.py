#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify the HP-95C Program Memory slot viewer against the real ROM."""
import sys

from test_web_program_loader import load_listing
from web_test_support import Checks, arguments, chromium, new_page, open_model, served


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '95c')
        tab = page.locator('[data-tab="programs"]')
        tab.click()
        select = page.locator('#hp41-programs')
        status = page.locator('#progmem-status')
        rows = page.locator('#progmem-rows tr')
        check('four editable slots', select.locator('option').all_text_contents() == list('ABCD')
              and page.locator('#progmem-edit-row').is_visible())
        check('fresh slot is empty', rows.count() == 0 and status.text_content() == 'Program A is empty.')

        message, code = load_listing(page, b'''model: 95c
A-001  1  1
A-002  g JUMP D 5  62 63 d5
C-001  3  3
D-001  4  4
''')
        if not check('partitioned listing loads', code == 0, message):
            return check.finish()

        page.click('#pause')
        before = page.evaluate('''() => {
          const m = window.nonpareilTest.module();
          return m.UTF8ToString(m._npw_display_text());
        }''')
        tab.click()
        for index, expected in enumerate((
                [['A-001', '1', '1'], ['A-002', '62 63 d5', 'JUMP D 5']], [],
                [['C-001', '3', '3']], [['D-001', '4', '4']])):
            select.select_option(str(index))
            actual = rows.evaluate_all("trs => trs.map(tr => [...tr.cells].map(td => td.textContent))")
            check(f'listing for slot {chr(ord("A") + index)}', actual == expected, actual)
            if not expected:
                check('empty slot status', status.text_content() == 'Program B is empty.')

        page.click('#progmem-reload')
        check('reload retains the selected slot', select.input_value() == '3' and rows.count() == 1)
        after = page.evaluate('''() => {
          const m = window.nonpareilTest.module();
          return {running: !!m._npw_running(), display: m.UTF8ToString(m._npw_display_text())};
        }''')
        check('viewing preserves paused state and display', after == {'running': False, 'display': before}, after)
        check('no browser errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
