#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Open State with a file of another calculator opens that calculator; the one in front is kept, and a file that
cannot be read changes nothing. The import of a DM41 dump or a V41
configuration keeps what it replaces in the same way."""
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
        # The clock was set back: the backup just made is older than the others, and stays.
        open_model(page, '25')
        page.wait_for_timeout(1000)
        keys(page, '6')
        newer = display(page)
        page.evaluate("() => { const now = Date.now; Date.now = () => now() - 1e11; }")
        open_state(page, state)
        page.evaluate("() => { const now = Date.now; Date.now = () => now() + 1e11; }")
        count = len(labels())
        page.locator('#confirm-buttons button').nth(5).click()
        page.wait_for_timeout(1500)
        check('A backup made with the clock set back stays', count == 7 and display(page) == newer, (count, display(page), newer))
        # A DM41 dump or a V41 configuration replaces what the HP-41 in front holds.
        def bring(kind, name, data):
            with page.expect_file_chooser() as chosen:
                page.evaluate("id => document.getElementById(id).click()", kind + '-import')
            chosen.value.set_files({'name': name, 'mimeType': 'application/octet-stream', 'buffer': data})
            page.wait_for_timeout(2000)
        open_model(page, '41cx')
        page.wait_for_timeout(2500)
        for number, kind in enumerate(('dump', 'lod')):
            empty = display(page)
            with page.expect_download() as download:
                page.evaluate("id => document.getElementById(id).click()", kind + '-export')
            name, exported = download.value.suggested_filename, open(download.value.path(), 'rb').read()
            keys(page, '789')
            held = display(page)
            check(f'{kind}: a number is keyed in', held != empty and '789' in held, repr(held))
            for bad in (name, 'bad.' + ('dmp' if kind == 'dump' else 'lod')):
                bring(kind, bad, exported[:len(exported) // 2] if bad == name else b'no import')
            shown = []
            if number:
                shown = labels()
                page.keyboard.press('Escape')
            else:   # no backup, so the page does not ask
                with page.expect_file_chooser():
                    page.evaluate("document.getElementById('state-restore').click()")
            check(f'{kind}: a file that cannot be read changes nothing and leaves no backup',
                  display(page) == held and len(shown) == (0 if not number else 3), (display(page), shown))
            bring(kind, name, exported)
            shown = labels()
            check(f'{kind}: what the HP-41CX held is a backup', len(shown) == 3 + number, shown)
            if len(shown) > 1:
                page.locator('#confirm-buttons button').nth(1).click()
            page.wait_for_timeout(2000)
            check(f'{kind}: and opens', display(page) == held, (display(page), held))
            page.keyboard.press('Backspace')
            page.wait_for_timeout(500)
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
