#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Printer paper as plain text in the page (doc/native/printer-text.md).

Each known printout of tests/fixtures/paper-text (the ROMs' own tapes,
tests/paper_export.c) is loaded into its calculator as the page restores a
model's roll (the per-model paper file, npw_paper_file). Copy as text must put
the fixture's text on the clipboard and Save as text... must download it as
MODEL-paper.txt; with no paper, both say so."""
import base64
from pathlib import Path

from web_test_support import Checks, arguments, chromium, new_page, open_model, served

FIXTURES = Path(__file__).resolve().parents[1] / 'tests/fixtures/paper-text'
# fixture, model, with the 82143A
CASES = (('97', '97', False), ('19c', '19c', False), ('91', '91', False), ('92', '92', False),
         ('95c', '95c', False), ('10', '10', False), ('41', '41cv', True))

LOAD = """b64 => {
  const M = nonpareilTest.module();
  M.FS.writeFile('/paper-fixture', Uint8Array.from(atob(b64), c => c.charCodeAt(0)));
  const bytes = M.lengthBytesUTF8('/paper-fixture') + 1, path = M._malloc(bytes);
  M.stringToUTF8('/paper-fixture', path, bytes);
  try { return M._npw_paper_file(path, 0) && M._npw_paper_lines(); } finally { M._free(path); }
}"""


def install_printer(page):
    page.click('[data-tab="stack"]')
    page.select_option('#module-select', '82143a.mod')
    page.select_option('#module-port', '1')
    page.click('#module-load')
    page.wait_for_function("document.querySelector('#module-ports').textContent.includes('82143A')")


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        for fixture, model, printer in CASES:
            page = new_page(browser, base)
            page.context.grant_permissions(['clipboard-read', 'clipboard-write'], origin=base)
            open_model(page, model)
            if printer:
                install_printer(page)
            tape = (FIXTURES / f'{fixture}.tape').read_bytes()
            expected = (FIXTURES / f'{fixture}.txt').read_text(encoding='utf-8')
            lines = page.evaluate(LOAD, base64.b64encode(tape).decode())
            check(f'{fixture}: the fixture tape loads as the paper file', lines == len(tape) // 168, lines)
            page.click('[data-tab="printer"]')
            visible = page.is_visible('#paper-copy-text') and page.is_visible('#paper-save-text')
            check(f'{fixture}: Copy as text and Save as text... are in the Printer tab', visible)
            page.evaluate("navigator.clipboard.writeText('')")
            page.click('#paper-copy-text')
            copied = ''
            for _ in range(50):
                copied = page.evaluate('navigator.clipboard.readText()')
                if copied:
                    break
                page.wait_for_timeout(100)
            outcome = page.evaluate('document.body.dataset.paperText')
            check(f'{fixture}: Copy as text reports it copied', outcome == 'copied', outcome)
            check(f'{fixture}: Copy as text puts the fixture text on the clipboard', copied == expected,
                  f'\n{copied}\n--- expected ---\n{expected}')
            with page.expect_download() as download:
                page.click('#paper-save-text')
            saved = Path(download.value.path()).read_bytes()
            check(f'{fixture}: Save as text... downloads {model}-paper.txt with the fixture text (UTF-8, LF)',
                  download.value.suggested_filename == f'{model}-paper.txt' and saved == expected.encode('utf-8'),
                  f'{download.value.suggested_filename}: {saved!r}')
            if fixture in ('97', '41'):
                page.screenshot(path=str(args.output / f'web-paper-text-{fixture}.png'), full_page=True)
            page.evaluate('nonpareilTest.module()._npw_paper_clear()')
            page.click('#paper-copy-text')
            outcome = page.evaluate('document.body.dataset.paperText')
            check(f'{fixture}: with no paper, Copy as text says there is none', outcome == 'empty', outcome)
            check(f'{fixture}: no page errors', not page.errors, page.errors)
            page.close()
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
