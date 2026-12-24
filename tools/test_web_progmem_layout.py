#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Program Memory on the web: the rows in the order, the listing edited
in place under a Cancel / Convert text to steps bar, bytes next to the HP-41's steps, and HP-41 .raw files
through Import, Export and Export all."""
import sys
from pathlib import Path

from test_web_hp41_progmem import FIXTURES
from web_test_support import Checks, arguments, chromium, new_page, open_model, served

check = Checks()
LVA = Path(__file__).resolve().parent.parent / 'pacs' / 'programs-ul-41' / 'antennas' / \
    '01 Loaded Vertical Antennas.txt'


def top(page, selector):
    return page.locator(selector).bounding_box()['y']


def status(page):
    return page.locator('#progmem-status').text_content()


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        page.set_viewport_size({'width': 1280, 'height': 1000})
        page.on('dialog', lambda dialog: dialog.accept())
        open_model(page, '25')
        page.click('#tabs button[data-tab="programs"]')
        check('25-no-bytes', 'bytes' not in status(page) and 'steps' in status(page), status(page))
        check('25-no-export-all', page.locator('#pm-export-all').is_disabled())
        with page.expect_download() as event:
            page.click('#pm-export')
        check('25-export-text', event.value.suggested_filename == '25.txt', event.value.suggested_filename)

        open_model(page, '41cx')
        page.wait_for_timeout(1500)
        page.click('#tabs button[data-tab="programs"]')
        check('files-tab-raw-gone', page.locator('#raw-import, #raw-export, #prog-list, #prog-export').count() == 0)
        check('41-export-all', page.locator('#pm-export-all').is_enabled())
        page.click('#pm-edit-text')
        page.fill('#pm-text', LVA.read_text(encoding='utf-8'))
        page.click('#pm-accept')
        page.click('#progmem-apply')
        check('lva-applied', page.locator('#hp41-programs').evaluate('s => s.selectedOptions[0].text').startswith('LVA (113 bytes)'),
              page.locator('#hp41-programs').evaluate('s => s.selectedOptions[0].text'))
        check('41-bytes', ' steps, ' in status(page) and ' bytes.' in status(page), status(page))
        order = ['#hp41-programs', '#pm-transfer-row', '#progmem-table', '#progmem-edit-row',
                 '#progmem-button-row', '#progmem-status']
        tops = [top(page, s) for s in order]
        check('rows-in-mockup-order', tops == sorted(tops), tops)
        labels = page.locator('#progmem-button-row button').all_text_contents()
        check('bottom-row', labels == ['Reload', 'Insert step', 'Change step', 'Remove step', 'Undo', 'Redo', 'Apply'],
              labels)
        labels = page.locator('#pm-transfer-row button').all_text_contents()
        check('top-row', labels == ['Edit as text', 'Import...', 'Export...', 'Export all...', 'Copy', 'Paste'],
              labels)
        check('separators', page.locator('#pm-transfer-row .pm-sep').count() == 2 and
              page.locator('#progmem-button-row .pm-sep').count() == 3)
        page.locator('#progmem-rows tr').first.click()
        page.locator('#tab-programs').screenshot(path=str(args.output / 'web-pm-41-list.png'))

        page.click('#pm-edit-text')
        check('editor-bar', page.locator('#pm-editor').is_visible() and not page.locator('#progmem-table').is_visible())
        check('edit-listing-disabled', page.locator('#pm-edit-text').is_disabled())
        check('step-editing-waits', all(page.locator(s).is_disabled() for s in
              ['#progmem-reload', '#progmem-insert', '#progmem-apply', '#progmem-mnemonics']))
        check('bar-above-text', top(page, '#pm-accept') < top(page, '#pm-text'))
        check('accept-label', page.locator('#pm-accept').inner_text().strip() == 'Convert text to steps')
        page.locator('#tab-programs').screenshot(path=str(args.output / 'web-pm-41-editing.png'))
        page.click('#pm-cancel')
        check('cancel-closes', not page.locator('#pm-editor').is_visible() and page.locator('#pm-edit-text').is_enabled()
              and page.locator('#progmem-reload').is_enabled())

        programs = page.locator('#hp41-programs option').count()
        with page.expect_file_chooser() as chooser:
            page.click('#pm-import')
        chooser.value.set_files({'name': 'two.raw', 'mimeType': 'application/octet-stream',
                                 'buffer': (FIXTURES / 'two-programs.raw').read_bytes()})
        page.wait_for_function('n => document.querySelectorAll("#hp41-programs option").length > n', arg=programs)
        check('raw-import', status(page) == 'Imported 2 programs.', status(page))
        check('raw-import-selects-new', page.locator('#hp41-programs').evaluate('s => s.selectedIndex') == programs and
              'LBL "AA"' in page.locator('#progmem-rows tr').first.text_content())

        page.select_option('#hp41-programs', '0')
        page.click('#pm-export')
        with page.expect_download() as event:
            page.click('#pm-export-raw')
        raw = Path(event.value.path()).read_bytes()
        check('raw-export', event.value.suggested_filename == 'LVA.raw' and raw[:3] == bytes([0xc0, 0, 0xf4]),
              event.value.suggested_filename)
        with page.expect_download() as event:
            page.click('#pm-export-all')
        everything = Path(event.value.path()).read_bytes()
        check('export-all', len(everything) > len(raw) and raw[:-3] in everything, len(everything))
        page.locator('#progmem-rows tr').nth(1).click()
        page.click('#progmem-remove')
        page.click('#pm-export-all')
        check('raw-waits-for-apply', status(page).startswith('Apply or Reload first'), status(page))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
