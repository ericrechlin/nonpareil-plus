#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A state that version 1.0 saved with a module of the user's own opens in a browser that never saw the module's
file: the page asks for it by name. A file the page has is found by its contents, whatever its name and folder."""
import zipfile
from pathlib import Path

from web_test_support import Checks, arguments, choose_state, chromium, display, fetch, new_page, open_model, served

RELEASED = Path(__file__).resolve().parents[1] / 'tests/fixtures/states-1.0.zip'
MODEL = 'nonpareilTest.currentModel'


def another(module):
    """A module with another title."""
    return module[:5] + b'ANOTHER ONE'.ljust(50, b'\0') + module[55:]


def answer(page, name, data):
    """Give the module's file to the question."""
    with page.expect_file_chooser() as chosen:
        page.click('#choose-state-module')
    chosen.value.set_files({'name': name, 'mimeType': 'application/octet-stream', 'buffer': data})


def upload(page, name, data, port):
    page.evaluate("document.querySelector('[data-tab=\"stack\"]').click()")
    page.select_option('#module-port', str(port))
    with page.expect_file_chooser() as chosen:
        page.click('#module-upload')
    chosen.value.set_files({'name': name, 'mimeType': 'application/octet-stream', 'buffer': data})
    page.wait_for_timeout(1000)
    if page.locator('#confirm-module').is_visible():
        page.click('#confirm-module')
    page.wait_for_selector(f'.port-row[data-port="{port}"]')


def main():
    args = arguments(__doc__)
    check = Checks()
    with zipfile.ZipFile(RELEASED) as archive:
        state, module = archive.read('own-module.nst'), archive.read('own-module.mod')
        shown = archive.read('own-module.txt').decode().strip()
    ports = "document.querySelector('#module-ports').textContent"

    with served(args.url) as base, chromium() as browser:
        for front in ('15c', '41cx'):
            page = new_page(browser, base)
            open_model(page, front)
            page.wait_for_timeout(1000)
            before = display(page)
            choose_state(page, state)
            page.wait_for_selector('#choose-state-module')
            question = page.text_content('#confirm-message')
            check(f'{front}: the page asks for the module by its names', 'OWN MODULE' in question and 'own.mod' in question, question)
            page.screenshot(path=str(args.output / f'module-needed-{front}.png'))
            page.click('#confirm-cancel')
            page.wait_for_function("document.querySelector('#status').textContent.includes('OWN MODULE')", timeout=5000)
            check(f'{front}: Cancel changes nothing', page.evaluate(MODEL) == front and display(page) == before and
                  'OWN MODULE' not in page.evaluate(ports), (page.evaluate(MODEL), display(page), before))
            choose_state(page, state)
            answer(page, 'other.mod', another(module))
            page.wait_for_function("document.querySelector('#status').textContent.includes('is not the module')", timeout=5000)
            check(f'{front}: another module is refused', page.evaluate(MODEL) == front and
                  'ANOTHER' not in page.evaluate(ports), page.evaluate(ports))
            choose_state(page, state)
            answer(page, 'renamed (2).mod', module)
            page.wait_for_function("document.querySelector('#module-ports').textContent.includes('OWN MODULE')", timeout=15000)
            page.wait_for_timeout(1500)
            check(f'{front}: with its file the state opens', page.evaluate(MODEL) == '41cx' and display(page).strip() == shown,
                  (page.evaluate(MODEL), display(page), shown))
            page.reload()
            page.wait_for_function('window.nonpareilTest && nonpareilTest.currentModel === "41cx"', timeout=90000)
            page.wait_for_timeout(1500)
            check(f'{front}: and is there after a reload', 'OWN MODULE' in page.evaluate(ports) and display(page).strip() == shown,
                  (page.evaluate(ports), display(page)))
            check(f'{front}: no error on the page', not page.errors, page.errors)
            page.context.close()

        page = new_page(browser, base)
        open_model(page, '41c')
        memory = fetch(base + '/modules/MEM.MOD')
        # Three independent uploads, as saved by 1.0. The first alternative for
        # the third name is already the second module's name.
        for port, name in enumerate(('MEM.MOD', '2-MEM.MOD', 'MEM.MOD'), 1):
            upload(page, name, memory, port)
            page.wait_for_timeout(1300)
        page.focus('#face')
        page.keyboard.type('314', delay=220)
        page.wait_for_timeout(1500)
        value = display(page).strip()
        check('Three memory modules are installed', '314' in value and
              page.evaluate(ports).count('HP 82106A Memory Module') == 3, (value, page.evaluate(ports)))
        page.reload()
        page.wait_for_function('window.nonpareilTest && nonpareilTest.currentModel === "41c"', timeout=90000)
        page.wait_for_timeout(1500)
        check('All three modules and the value come back after a reload',
              not page.locator('#confirm-dialog').is_visible() and display(page).strip() == value and
              page.evaluate(ports).count('HP 82106A Memory Module') == 3, (display(page), page.evaluate(ports)))
        page.context.close()

        # The file is there, but it is this page's second upload and has another name.
        page = new_page(browser, base)
        open_model(page, '41cx')
        page.wait_for_timeout(1000)
        upload(page, 'first.mod', another(module), 1)
        upload(page, 'mine.mod', module, 2)
        choose_state(page, state)
        page.wait_for_timeout(2500)
        check('A module of this page is found by its contents', not page.locator('#confirm-dialog').is_visible() and
              'ANOTHER ONE' not in page.evaluate(ports) and 'OWN MODULE' in page.evaluate(ports) and display(page).strip() == shown,
              (page.evaluate(ports), display(page), page.text_content('#status')))
        check('No error on the page', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
