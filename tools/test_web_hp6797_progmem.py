#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check each HP-67/97 Web picker instruction against the ROM's stored display."""
import sys
from pathlib import Path

from test_web_program_loader import load_listing
from test_web_program_memory import test_catalog_roundtrip
from web_test_support import Checks, arguments, chromium, new_page, open_model, served

ROOT = Path(__file__).resolve().parents[1]


def test_picker(page, check, model, expected_codes, expected_labels, edit):
    open_model(page, model)
    initial, replacement, mnemonic = edit
    listing = f'model: {model}\n001  {initial}\n'.encode()
    message, status = load_listing(page, listing)
    if not check(f'HP-{model} loads the initial listing', status == 0, message):
        return
    page.locator('[data-tab="programs"]').click()
    rows = page.locator('#progmem-rows tr')
    picker = page.locator('#progmem-mnemonics')
    options = picker.locator('option[value]:not([value=""])').evaluate_all(
        '(options) => options.map(option => [option.value, option.textContent])')
    labels = dict(options)
    check(f'HP-{model} picker contains the exact {len(expected_codes)} ROM-proven instructions',
          picker.is_visible() and not page.locator('#progmem-codes').is_visible()
          and len(options) == len(labels) and set(labels) == expected_codes,
          sorted(set(labels) ^ expected_codes))
    check(f'HP-{model} labels retain Unicode and model-specific operations',
          all(labels.get(code) == f'{code}: {label}' for code, label in expected_labels.items()),
          {code: labels.get(code) for code in expected_labels})
    check(f'HP-{model} all instructions have mnemonic text',
          all(text != code + ': ' for code, text in options))
    rows.first.click()
    check(f'HP-{model} displayed instruction selects its own dropdown entry',
          picker.input_value() == initial)
    picker.select_option(replacement)
    page.click('#progmem-change')
    check(f'HP-{model} change updates the draft with the selected mnemonic',
          rows.first.locator('td').all_text_contents()[1:] == [replacement, mnemonic])
    page.click('#progmem-apply')
    status = page.evaluate('window.nonpareilTest.module()._npw_progmem_status()')
    check(f'HP-{model} applies the dropdown edit', status == 0,
          page.locator('#progmem-status').text_content())
    page.click('#progmem-reload')
    check(f'HP-{model} stored row has the same code and mnemonic',
          rows.first.locator('td').all_text_contents()[1:] == [replacement, mnemonic])
    test_catalog_roundtrip(page, check, model, list(labels))


def main():
    args = arguments(__doc__)
    check = Checks()
    table = ROOT / 'pacs/manual-transcription/hp67-hp97-keycodes.tsv'
    codes = [line.split('\t')[1:] for line in table.read_text().splitlines()
             if line and not line.startswith('#')]
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        test_picker(page, check, '67', {row[0] for row in codes} - {'-'}, {
            '35 53': 'R↓', '35 54': 'R↑', '35 52': 'X⇄Y', '31 54': '√X',
            '32 71': 'X≤Y?', '31 25 00': 'LBL 0', '22 31 13': 'GTO c',
            '33 71 09': 'STO × 9', '32 84': 'g STK', '31 84': 'f −x−',
        }, ('35 53', '35 54', 'R↑'))
        test_picker(page, check, '97', {row[1] for row in codes} - {'-'}, {
            '-31': 'R↓', '16 -31': 'R↑', '-41': 'X⇄Y', '54': '√X',
            '16 -35': 'X≤Y?', '21 00': 'LBL 0', '22 16 13': 'GTO c',
            '35 -35 09': 'STO × 9', '16 -14': 'PRT STK', '-14': 'PRT X',
            '16 21 04': 'SF 4', '16 22 04': 'CF 4',
        }, ('-31', '16 21 04', 'SF 4'))
        check('no browser errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
