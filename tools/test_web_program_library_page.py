#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web part: the Program Library in the Files tab, as
Win32's Tools > Program Library. Book, then program, for the current
calculator only; the details give the book, HP part number, edition, example
page, credit, source and the note where the listing was corrected from HP's
printed one; Load asks the CLEAR PRGM question and keys the listing in
through the calculator's keyboard, checking every step
(native/program_library.h). library.xml is fetched once and a listing only
when it is loaded. The bare-module bridge test is test_web_program_library.py.

    python3 tools/test_web_program_library_page.py [--url URL] [--output DIR]
"""
import json
import sys
from pathlib import Path

from web_test_support import (Checks, arguments, chromium, click_key, display,
                              new_page, open_model, served, until)

check = Checks()


def library(page):
    return json.loads(page.evaluate('() => { const M = window.nonpareilTest.module();'
                                    ' return M.UTF8ToString(M._npw_program_library_json(0)); }'))


def programs_fetched(page):
    """Every programs/ file the page fetched since it loaded, without a packaged page's ?v=HASH."""
    return page.evaluate("performance.getEntriesByType('resource').map(e => e.name)"
                         ".filter(n => n.includes('/programs/')).map(n => n.split('/programs/')[1].split('?')[0])")


def shown(page):
    page.locator('[data-tab="library"]').click()
    page.wait_for_function("document.getElementById('program-book').options.length > 0 ||"
                           " document.getElementById('program-details').textContent.length > 0",
                           timeout=30000)


def choose(page, book_id, title):
    books = library(page)['books']
    b = next(i for i, book in enumerate(books) if book['id'] == book_id)
    page.select_option('#program-book', str(b))
    program = next(p for p in books[b]['programs'] if p['title'] == title)
    page.select_option('#program-entry', str(program['index']))
    return books[b], program


def load(page, choice):
    page.evaluate("document.getElementById('program-library-out').textContent = ''")
    page.click('#program-library-load')
    page.wait_for_function("document.getElementById('confirm-dialog').open")
    question = page.locator('#confirm-title').text_content() + '\n' + \
        page.locator('#confirm-message').text_content()
    page.click('#' + choice)
    if choice != 'confirm-cancel':
        page.wait_for_function("(t => t.length > 0 && !t.startsWith('Keying in'))"
                               "(document.getElementById('program-library-out').textContent)", timeout=120000)
    return question, page.locator('#program-library-out').text_content(), \
        page.evaluate('window.nonpareilTest.module()._npw_program_status()')


def main():
    args = arguments(__doc__, output=Path(__file__).resolve().parents[1] / 'build/program-library-evidence')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        page.evaluate('performance.setResourceTimingBufferSize(4096)')

        open_model(page, '65')
        shown(page)
        check('65-browses-source-listings-by-default',
              page.locator('#program-all-models').is_checked()
              and page.locator('#program-book option').count() > 0
              and page.locator('#program-entry option').count() > 0)

        check('65-explains-where-own-listings-are',
              page.locator('#program-hp65 p').text_content() ==
              "The HP-65's own programs are in the Card Library. "
              "These are programs from other calculators that can be translated.")
        page.locator('#program-library-panel').screenshot(path=str(args.output / '578-hp65-program-library.png'))
        page.locator('#program-card-library').click()
        check('65-opens-card-library', page.locator('#tab-cards').is_visible())
        for model in ('67', '97'):
            open_model(page, model)
            shown(page)
            books = library(page)['books']
            check(model + '-starts-with-own-listings',
                  not page.locator('#program-all-models').is_checked()
                  and not page.locator('#program-hp65').is_visible()
                  and page.locator('#program-book option').count() == len(books) == 42
                  and books[0]['id'].startswith('ul6797/'), len(books))

        open_model(page, '29c')
        shown(page)
        books = library(page)['books']
        check('29c-sees-its-10-books', not page.locator('#program-all-models').is_checked()
              and page.locator('#program-book option').count() == 10 and len(books) == 10,
              page.locator('#program-book option').count())
        check('29c-only-29c-listings', all(p['model'] == '29c' for b in books for p in b['programs']))
        fetched = programs_fetched(page)
        check('library-xml-fetched-once-no-listing-yet', fetched == ['library.xml'], fetched)
        book, program = choose(page, 'hp19c29c-games', 'Roulette')
        details = page.locator('#program-details').text_content()
        check('details-book-part-edition', book['title'] in details and book['part'] in details, details)
        check('details-page-credit-source', 'page 13' in details and 'HP program; transcribed by Teenix' in details
              and book['source'] in details, details)
        check('details-note', "Corrected from HP's printed listing" in details, details)
        # The program's stored step count, in the list line and
        # the details (Roulette keys in as 67 steps on the 29C).
        check('list-shows-step-count', ' — 67 steps' in
              page.locator('#program-entry option:checked').text_content(),
              page.locator('#program-entry option:checked').text_content())
        check('details-show-step-count', 'Steps: 67' in details, details)
        check('corrected-listing-tagged', page.locator('#program-entry option:checked').text_content().endswith('*'),
              page.locator('#program-entry option:checked').text_content())
        page.locator('#program-library-panel').screenshot(path=str(args.output / 'item15-program-library-29c.png'))

        question, out, status = load(page, 'confirm-cancel')
        fetched = programs_fetched(page)
        check('cancel-keys-nothing', out == '' and fetched == ['library.xml'], (out, fetched))
        page.click('#program-library-load')
        page.wait_for_function("document.getElementById('confirm-dialog').open")
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'item15-program-library-clear-prgm.png'))
        page.click('#confirm-cancel')
        check('clear-prgm-question', 'Roulette' in question and 'Clear program memory' in question, question)
        question, out, status = load(page, 'program-clear')
        check('roulette-keyed-in-and-verified', status == 0 and out.startswith('Loaded and verified'), out)
        fetched = programs_fetched(page)
        check('listing-fetched-on-load-only', len(fetched) == 2 and fetched[1].endswith('Roulette.txt'), fetched)
        page.locator('#program-library-panel').screenshot(path=str(args.output / 'item15-program-library-loaded-29c.png'))

        # A book whose credit is not Teenix keeps it. The
        # Black-Scholes listing is Peter Carr's, packaged by Tony Hutchins;
        # the old fallback said "As transcribed by Teenix" for any entry
        # without a note.
        open_model(page, '12c')
        shown(page)
        book, program = choose(page, 'hp12c-black-scholes', 'Black-Scholes Option Values and Implied Volatility')
        details = page.locator('#program-details').text_content()
        check('black-scholes-credit', 'Peter Carr; packaged by Tony Hutchins' in details, details)
        check('no-teenix-fallback', 'transcribed by Teenix' not in details, details)
        check('black-scholes-steps', ' — 99 steps' in
              page.locator('#program-entry option:checked').text_content(),
              page.locator('#program-entry option:checked').text_content())
        page.locator('#program-library-panel').screenshot(path=str(args.output / 'item197-black-scholes-12c.png'))

        open_model(page, '19c')
        shown(page)
        books19 = library(page)['books']
        programs19 = sum(len(b['programs']) for b in books19)
        check('19c-sees-its-own-listings', len(books19) == 10 and programs19 == 136
              and all(p['model'] == '19c' for b in books19 for p in b['programs']), (len(books19), programs19))
        check('19c-menu-follows-model', page.locator('#program-book option').count() == 10)

        open_model(page, '25')
        shown(page)
        books25 = library(page)['books']
        check('25-sees-the-hp25-book', len(books25) == 1 and books25[0]['programs'], [b['id'] for b in books25])
        first = books25[0]['programs'][0]
        page.select_option('#program-entry', str(first['index']))
        question, out, status = load(page, 'program-top')
        check('hp25-listing-keyed-in-at-top', status == 0 and out.startswith('Loaded and verified'), out)
        if not display(page).strip():
            click_key(page, base, '25', 74)
        check('calculator-still-runs', until(page, lambda: display(page).strip(), 5), display(page))
        page.locator('#side-pane').screenshot(path=str(args.output / 'item15-program-library-25.png'))
        # An HP-41 lists every RAW program (the 41's program
        # memory is bytes and registers, not steps), each one the memory as it is cannot
        # hold tagged with what it needs. Load on one is refused with the reason before the
        # question and fetches nothing; one that fits imports; the list then says again what
        # each program lacks; and the tags follow the model (a 41C, a 41CV at SIZE 273, a
        # 41CX at SIZE 100).
        def programs():
            return [p for b in library(page)['books'] for p in b['programs']]

        def book_of(program):
            return next(b['id'] for b in library(page)['books']
                        if any(p['index'] == program['index'] for p in b['programs']))

        def tagged():
            return page.locator('#program-entry option').evaluate_all(
                "options => options.filter(o => o.textContent.includes('(needs ')).length")

        open_model(page, '41c')
        until(page, lambda: programs() and programs()[0]['room'] >= 0, 30)    # the ROM sets its layout within a second
        shown(page)
        books41c = library(page)['books']
        p41c = programs()
        room = p41c[0]['room']
        lacking = [p for p in p41c if p['lacking'] > 0]
        check('41c-lists-every-hp41-program', len(books41c) == 40 and len(p41c) == 433 and room == 322
              and all(p['format'] == 'hp41' for p in p41c), (len(books41c), len(p41c), room))
        check('41c-every-program-it-cannot-hold-says-what-it-needs',
              len(lacking) == sum(p['bytes'] > room for p in p41c)
              and all(p['row'] == f"needs {p['bytes'] - room} more bytes" for p in lacking)
              and all(p['row'] == '' for p in p41c if p['lacking'] == 0)
              and page.locator('#program-book option').count() == 40, len(lacking))
        biggest = max(p41c, key=lambda p: p['bytes'])
        fitting = min((p for p in p41c if p['lacking'] == 0), key=lambda p: p['bytes'])
        book, program = choose(page, book_of(biggest), biggest['title'])
        line = page.locator('#program-entry option:checked').text_content()
        check('too-large-row-tagged', f"{biggest['bytes']} bytes" in line
              and f"(needs {biggest['bytes'] - room} more bytes)" in line, line)
        details = page.locator('#program-details').text_content()
        check('too-large-details-give-the-reason', program['capacity'] in details
              and 'Plug HP 82106A memory modules' in details, details)
        page.locator('#program-library-panel').screenshot(path=str(args.output / 'item281-41c-too-large.png'))
        page.evaluate("document.getElementById('program-library-out').textContent = ''")
        fetched = programs_fetched(page)
        page.click('#program-library-load')
        page.wait_for_function("document.getElementById('program-library-out').textContent.length > 0")
        out = page.locator('#program-library-out').text_content()
        check('too-large-load-refused-with-the-reason', out == program['capacity']
              and page.locator('#program-library-out').evaluate("e => e.classList.contains('failed')")
              and not page.evaluate("document.getElementById('confirm-dialog').open"), out)
        check('too-large-load-fetches-nothing', programs_fetched(page) == fetched, programs_fetched(page))
        book, program = choose(page, book_of(fitting), fitting['title'])
        details = page.locator('#program-details').text_content()
        check('raw-counts-bytes', 'Length: ' + str(fitting['bytes']) + ' bytes' in details and
              'Steps: ' not in details, details)
        question, out, status = load(page, 'program-import')
        check('fitting-raw-program-imported', status == 0 and out == 'Loaded into program memory.', (status, out))
        # The import took memory: the bridge says so, and the page's list, read again, says so.
        after = {p['index']: p for p in programs()}
        shown_book = next(b for b in library(page)['books'] if b['id'] == book_of(fitting))
        expected = sum(p['lacking'] > 0 for p in shown_book['programs'])
        check('list-rereads-the-room-after-an-import',
              after[fitting['index']]['room'] < room
              and sum(p['lacking'] > 0 for p in after.values()) > len(lacking)
              and until(page, lambda: tagged() == expected, 10)
              and fitting['title'] in page.locator('#program-entry option:checked').text_content(),
              (room, after[fitting['index']]['room'], tagged(), expected))
        for model, room_now, size in (('41cv', 322, 273), ('41cx', 1533, 100)):
            open_model(page, model)
            until(page, lambda: programs() and programs()[0]['room'] >= 0, 30)
            shown(page)
            listed = programs()
            short = [p for p in listed if p['lacking'] > 0]
            check(model + '-lists-every-hp41-program', len(library(page)['books']) == 40 and len(listed) == 433
                  and listed[0]['room'] == room_now and len(short) == sum(p['bytes'] > room_now for p in listed)
                  and page.locator('#program-book option').count() == 40, (len(listed), listed[0]['room'], len(short)))
            check(model + '-tags-every-program-the-size-leaves-no-room-for',
                  tagged() == sum(p['lacking'] > 0 for p in library(page)['books'][0]['programs']),
                  (tagged(), sum(p['lacking'] > 0 for p in library(page)['books'][0]['programs'])))
            book, program = choose(page, book_of(short[0]), short[0]['title'])
            check(model + '-says-which-size-would-free-the-bytes',
                  f"{room_now} free at SIZE {size}. Needs {short[0]['bytes'] - room_now} more bytes" in program['capacity']
                  and f"(needs {short[0]['bytes'] - room_now} more bytes)" in
                  page.locator('#program-entry option:checked').text_content()
                  and program['capacity'] in page.locator('#program-details').text_content(), program['capacity'])
        page.locator('#program-library-panel').screenshot(path=str(args.output / 'item281-41cx-too-large.png'))
        open_model(page, '19c')
        shown(page)
        check('tags-follow-the-model', tagged() == 0 and all(p['lacking'] == 0 for p in programs()), tagged())


        open_model(page, '15c')
        shown(page)
        # The 15C has its own listings now (the hpcalc 15C transcriptions); the menu follows the model.
        check('15c-sees-its-own-listings', 'Listing for the 15C' in
              page.locator('#program-details').text_content(), page.locator('#program-details').text_content())
        open_model(page, '41cv')
        check('41cv-has-program-library', page.locator('#program-library-panel').is_visible())
        fetched = programs_fetched(page)
        check('library-xml-fetched-once-in-all', fetched.count('library.xml') == 1, fetched)
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
