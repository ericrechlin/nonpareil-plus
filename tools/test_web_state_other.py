#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Open State with a file of another calculator opens that calculator; the one in front is kept, and a file that
cannot be read changes nothing."""
from web_test_support import Checks, arguments, choose_state, chromium, display, new_page, open_model, served


def keys(page, digits):
    page.focus('#face')
    page.keyboard.type(digits, delay=250)
    page.wait_for_timeout(700)


def open_state(page, data):
    choose_state(page, data)
    page.wait_for_timeout(3000)


def main():
    args = arguments(__doc__)
    check = Checks()
    model = 'nonpareilTest.currentModel'
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '25')
        page.wait_for_timeout(1500)
        keys(page, '125')
        with page.expect_download() as download:
            page.evaluate("document.getElementById('state-save').click()")
        state = open(download.value.path(), 'rb').read()
        open_model(page, '34c')
        page.wait_for_timeout(1500)
        keys(page, '534')   # the first key only clears Pr Error of a cold start
        open_state(page, state)
        check('The calculator of the file opens', page.evaluate(model) == '25', page.evaluate(model))
        check('It shows what the file holds', '125' in display(page), repr(display(page)))
        open_model(page, '34c')
        page.wait_for_timeout(1500)
        check('The calculator that was in front is kept', '34' in display(page), repr(display(page)))
        for name, data in (('half a state', state[:len(state) // 2]), ('no state', b'no state')):
            open_state(page, data)
            check(f'{name}: the calculator in front stays', page.evaluate(model) == '34c' and '34' in display(page),
                  (page.evaluate(model), display(page)))
        # What the 25 held before a state file opens it is kept, five at most, and Open state offers it.
        def labels():
            page.evaluate("document.getElementById('state-restore').click()")
            page.wait_for_timeout(500)
            return page.locator('#confirm-buttons button').all_inner_texts()
        open_model(page, '25')
        page.wait_for_timeout(1500)
        for number in range(1, 8):
            keys(page, '%d7' % number)
            open_model(page, '34c')
            page.wait_for_timeout(1000)
            open_state(page, state)
        shown = labels()
        check('Five backups and the file are offered', len(shown) == 7 and shown[0] == 'Choose a file…'
              and all(text.startswith('Backup, ') for text in shown[1:6]) and shown[6] == 'Cancel', shown)
        if shown:
            page.screenshot(path=str(args.output / 'open-state.png'))
        if len(shown) > 1:
            page.locator('#confirm-buttons button').nth(1).click()
            page.wait_for_timeout(1500)
        check('The newest backup holds what the 25 showed', display(page).strip().endswith('77') or '77' in display(page), repr(display(page)))
        with page.expect_file_chooser() as chosen:
            if labels():
                page.locator('#open-state-file').click()
        chosen.value.set_files({'name': 'carried.nst', 'mimeType': 'application/octet-stream', 'buffer': state})
        page.wait_for_timeout(1500)
        check('Choose a file… opens a file', '125' in display(page), repr(display(page)))
        # An older file of the calculator in front replaces newer work: that is kept as well.
        keys(page, '9')
        newer = display(page)
        open_state(page, state)
        check('An older file of the same calculator opens', '125' in display(page) and display(page) != newer, repr(display(page)))
        labels()
        page.locator('#confirm-buttons button').nth(1).click()
        page.wait_for_timeout(1500)
        check('The newer work is the newest backup', display(page) == newer, (display(page), newer))
        page.reload()
        page.wait_for_timeout(4000)
        check('The backups are there after a reload', len(labels()) == 7, page.evaluate(model))
        page.keyboard.press('Escape')
        # The browser has no room for the backup: nothing opens.
        open_model(page, '34c')
        page.wait_for_timeout(1000)
        storage = page.context.new_cdp_session(page)
        storage.send('Storage.overrideQuotaForOrigin', {'origin': page.evaluate('location.origin'), 'quotaSize': 1})
        open_state(page, state)
        check('No room for a backup: the calculator in front stays', page.evaluate(model) == '34c', page.evaluate(model))
        open_model(page, '25')
        page.wait_for_timeout(1000)
        before = display(page)
        open_state(page, state)
        check('For the same calculator the page asks first', page.locator('#open-without-backup').is_visible())
        page.click('#confirm-cancel')
        page.wait_for_timeout(500)
        check('and Cancel changes nothing', display(page) == before, (display(page), before))
        storage.send('Storage.overrideQuotaForOrigin', {'origin': page.evaluate('location.origin')})
        open_model(page, '25')
        page.wait_for_timeout(1500)
        check('and the backups are as before', len(labels()) == 7)
        page.keyboard.press('Escape')
        check('No error on the page', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
