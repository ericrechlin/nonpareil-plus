#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The program editor uses one fixed-width font with the calculators' symbols, and the web page reads a
JRPN HP-16C file and writes it back."""
from pathlib import Path
from web_test_support import arguments, chromium, new_page, open_model, served

SAMPLE = Path(__file__).resolve().parents[1] / 'tests' / 'jrpn-16c-towers.txt'
MONO = 'DejaVu Sans Mono'

def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '16c')
        page.locator('[data-tab="programs"]').click()
        with page.expect_file_chooser() as chooser:
            page.click('#pm-import')
        chooser.value.set_files({'name': 'towers.16c', 'mimeType': 'text/plain', 'buffer': SAMPLE.read_bytes()})
        page.wait_for_function("document.querySelectorAll('#progmem-rows tr').length === 91", timeout=30000)
        for selector in ('#progmem-rows td', '#progmem-codes', '#pm-text'):
            family = page.evaluate('s => getComputedStyle(document.querySelector(s)).fontFamily', selector)
            assert family.startswith('"%s"' % MONO), (selector, family)
        page.evaluate('async f => { await document.fonts.load(`14px "${f}"`, "R⬇ x≠ 0 ↔"); }', MONO)
        assert page.evaluate('f => document.fonts.check(`14px "${f}"`, "R⬇x≠↔")', MONO), 'font did not load'
        # fixed width: i, M and the arrow take the same room, in the font the table is set in
        widths = page.evaluate('''f => { const c = document.createElement('canvas').getContext('2d'); c.font = `14px "${f}"`;
            return ['i', 'M', '⬇', '≠', '↔'].map(t => c.measureText(t).width); }''', MONO)
        assert max(widths) - min(widths) < 0.01, widths
        page.locator('#progmem-table').screenshot(path=str(args.output / 'web-program-steps-16c.png'))
        page.click('#pm-edit-text')
        text = page.locator('#pm-text').input_value()
        assert text.startswith('# model: 16c'), text[:40]
        page.locator('#tab-programs').screenshot(path=str(args.output / 'web-program-list-16c.png'))
        page.locator('#pm-editor').screenshot(path=str(args.output / 'web-program-text-16c.png'))
        page.click('#pm-cancel')
        # export in the JRPN file layout
        page.select_option('#pm-export-format', 'manz')
        with page.expect_download() as download:
            page.click('#pm-export')
        data = Path(download.value.path()).read_bytes()
        assert data.startswith(b'#  Program produced by') and b'   001 { 43 22  A } g LBL A\r\n' in data, data[:80]
        assert download.value.suggested_filename.endswith('.16c'), download.value.suggested_filename
        print('PASS web program editor font and the JRPN 16C file')

main()
