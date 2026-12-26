#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify HP-65 editable Program Memory on the Web with the packaged ROM."""
import sys

from web_test_support import Checks, arguments, chromium, new_page, open_model, served


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '65')
        check('blank card clears program memory',
              page.evaluate('window.nonpareilTest.module()._npw_card_insert(0, 1, 0)') == 1)
        page.click('[data-tab="programs"]')
        rows = page.locator('#progmem-rows tr')
        check('one editable program memory',
              page.locator('#progmem-edit-row').is_visible()
              and page.locator('#progmem-program-picker').is_hidden()
              and page.locator('#hp65-progmem-hint').is_visible())
        check('cleared memory exposes all 100 NOP steps',
              rows.count() == 100 and rows.first.locator('td').all_text_contents() == ['01', '35 01', 'NOP']
              and rows.last.locator('td').all_text_contents() == ['100', '35 01', 'NOP'])

        status = page.locator('#progmem-status').inner_text()
        check('cleared memory has no steps', status.startswith('0 steps, then NOP to the end.'), status)

        before, after = page.evaluate("""() => {
          const m = window.nonpareilTest.module();
          const path = '/program-memory-test.prog';
          m.FS.writeFile(path, 'PROG 7\\n23\\n11\\n02\\n41\\n03\\n61\\n24\\n');
          const pointer = m._malloc(path.length + 1);
          m.stringToUTF8(path, pointer, path.length + 1);
          try {
            if (!m._npw_card_insert(pointer, 0, 0))
              throw new Error('HP-65 card could not be read');
          } finally {
            m._free(pointer);
          }
          m._npw_pause(1);
          m._npw_key_identity(100, 50, 1); // host '2'
          const state = () => ({
            display: m.UTF8ToString(m._npw_display_text()),
            running: m._npw_running(),
            owners: m._npw_input_owners(),
          });
          const before = state();
          document.querySelector('#progmem-reload').click();
          const after = state();
          m._npw_key_identity(100, 50, 0);
          return [before, after];
        }""")
        actual = rows.evaluate_all("trs => trs.slice(0, 8).map(row => row.cells[1].textContent)")
        check('card program and trailing NOPs',
              actual == ['23', '11', '02', '41', '03', '61', '24', '35 01']
              and rows.count() == 100, actual)
        status = page.locator('#progmem-status').inner_text()
        check('the card program has seven steps', status.startswith('7 steps, then NOP to the end.'), status)
        check('paused display and held input preserved',
              before == after and not after['running'] and after['owners'] == 1,
              (before, after))
        page.click('#pm-edit-text')
        listing = page.locator('#pm-text')
        check('Edit as text writes the shared HP-65 header',
              listing.input_value().startswith('# model: 65\n01 23'))
        listing.fill('PROG 999\n01\n02\n03\n')
        page.click('#pm-accept')
        check('Edit as text ignores an outdated count',
              not listing.is_visible()
              and rows.evaluate_all("trs => trs.map(row => row.cells[1].textContent)") == ['01', '02', '03'])
        check('no browser errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
