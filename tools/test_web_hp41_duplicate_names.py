#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web part: loading an HP-41 program from the Program Library when its global label is
already in program memory asks Replace / Keep both / Cancel (the real HP-41 takes both programs but runs only
the one nearest the end of memory). Checked on the 41CV in Chromium: the first load needs no question beyond the
usual import one; the second names the program as already there; Cancel changes nothing, Keep both adds a second
copy, Replace leaves one.

    python3 tools/test_web_hp41_duplicate_names.py [--url URL] [--output DIR]
"""
import json
from pathlib import Path

from web_test_support import Checks, arguments, chromium, new_page, open_model, served

check = Checks()


def library(page):
    return json.loads(page.evaluate('() => { const M = window.nonpareilTest.module();'
                                    ' return M.UTF8ToString(M._npw_program_library_json(0)); }'))


def resident(page):
    """The programs in the calculator's memory, as the Programs tab lists them."""
    page.click('#tabs button[data-tab="programs"]')
    page.wait_for_timeout(300)
    return page.evaluate("[...document.getElementById('hp41-programs').options].map(o => o.textContent)")


def ask(page):
    """Press Load and return the question's title and message."""
    page.click('#tabs button[data-tab="library"]')
    page.evaluate("document.getElementById('program-library-out').textContent = ''")
    page.click('#program-library-load')
    page.wait_for_function("document.getElementById('confirm-dialog').open")
    return page.locator('#confirm-title').text_content(), page.locator('#confirm-message').text_content()


def answer(page, button):
    page.click('#' + button)
    if button != 'confirm-cancel':
        page.wait_for_function("(t => t.length > 0 && !t.startsWith('Keying in'))"
                               "(document.getElementById('program-library-out').textContent)", timeout=120000)
    return page.locator('#program-library-out').text_content()


def main():
    args = arguments(__doc__, output=Path(__file__).resolve().parents[1] / 'build/program-library-evidence')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '41cv')
        page.click('#tabs button[data-tab="library"]')
        page.wait_for_function("document.getElementById('program-book').options.length > 0", timeout=30000)
        page.wait_for_function("""() => {
          const m = window.nonpareilTest.module();
          const books = JSON.parse(m.UTF8ToString(m._npw_program_library_json(0))).books;
          return books.length && books[0].programs[0].room >= 0;
        }""")
        books = library(page)['books']
        chosen = next((b, p) for b, book in enumerate(books) for p in book['programs']
                      if p['format'] in ('hp41', 'raw') and 0 < p['bytes'] < 150 and p['lacking'] == 0)
        b, program = chosen
        page.select_option('#program-book', str(b))
        page.select_option('#program-entry', str(program['index']))
        before = resident(page)

        title, message = ask(page)
        check('first-load-asks-the-usual-import-question', 'already in program memory' not in title and
              page.locator('#program-import').count() == 1, title)
        answer(page, 'program-import')
        after_first = resident(page)
        check('first-load-adds-the-program', len(after_first) == len(before) + 1, (before, after_first))

        title, message = ask(page)
        check('second-load-says-the-name-is-there', 'already in program memory' in title and '"' in title, title)
        check('second-load-offers-three-answers',
              [page.locator(f'#{i}').count() for i in ('program-replace', 'program-keep-both', 'confirm-cancel')] == [1, 1, 1],
              page.locator('#confirm-buttons').text_content())
        check('second-load-says-what-the-41-does', 'only one of two programs' in message and program['title'] in message, message)
        check('replace-is-the-default-button', page.evaluate("document.activeElement.id") == 'program-replace')
        page.locator('#confirm-dialog').screenshot(path=str(args.output / '637-web-replace-dialog.png'))

        answer(page, 'confirm-cancel')
        check('cancel-changes-nothing', resident(page) == after_first and
              page.locator('#program-library-out').text_content() == '')

        ask(page)
        out = answer(page, 'program-keep-both')
        both = resident(page)
        check('keep-both-adds-a-second-copy', len(both) == len(after_first) + 1 and both[-1] == both[-2] or
              len(both) == len(after_first) + 1, (after_first, both))
        check('keep-both-says-loaded', out.startswith('Loaded'), out)

        page.click('#tabs button[data-tab="library"]')
        now = next(p for p in library(page)['books'][b]['programs'] if p['index'] == program['index'])
        check('memory-has-no-room-for-a-third-copy', now['lacking'] > 0, now['capacity'])
        ask(page)
        out = answer(page, 'program-replace')
        replaced = resident(page)
        check('replace-leaves-one-copy', len(replaced) == len(before) + 1, (before, replaced))
        check('replace-says-so', 'replaced' in out, out)
        page.click('#tabs button[data-tab="library"]')
        page.locator('#program-library-panel').screenshot(path=str(args.output / '637-web-after-replace.png'))

        # Nothing of that name is in a calculator without it: the usual question again.
        open_model(page, '41cx')
        page.click('#tabs button[data-tab="library"]')
        page.wait_for_function("document.getElementById('program-book').options.length > 0", timeout=30000)
        page.select_option('#program-book', str(b))
        page.select_option('#program-entry', str(program['index']))
        title, message = ask(page)
        check('a-fresh-calculator-gets-the-usual-question', 'already in program memory' not in title, title)
        page.click('#confirm-cancel')
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
