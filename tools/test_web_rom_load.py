#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""On the Web: "Upload module…" (the Web's From file…) takes an
HP-41 ROM image (.ROM) as the HP-41CL does. The page converts it to a module
file (native/hp41_rom.h, npw_rom_convert) and plugs that in: SANDBOX.ROM
(SandBox's words, made here from the bundled SANDBOX.MOD) loads into port 1
of an HP-41CV and 2 XEQ "SINH" gives 3.6269. IR-PRINT.ROM, whose second page
has no function table, asks how its pages are laid out: Cancel changes
nothing, "Banks of one page" loads it. An image of 8191 bytes is refused and
nothing changes.

    python3 tools/test_web_rom_load.py [--url URL] [--output DIR]
"""
import sys
from pathlib import Path

from web_test_support import Checks, arguments, chromium, display, new_page, open_model, served, until
import hp41_rom2mod

check = Checks()
ROOT = Path(__file__).resolve().parents[1]
MODULES = ROOT / 'roms/41-modules'
F5 = 0x1005   # ALPHA (native/keymaps.txt; NP_HOST_F1 + 4)


def names(page):
    return page.evaluate("window.nonpareilTest.module().UTF8ToString(window.nonpareilTest.module()._npw_module_names())")


def host(page, code):
    page.evaluate('''code => new Promise(resolve => { const M = window.nonpareilTest.module();
      M._npw_key(code, 1); setTimeout(() => { M._npw_key(code, 0); setTimeout(resolve, 250); }, 120); })''', code)


def upload(page, port, name, data):
    page.select_option('#module-port', str(port))
    with page.expect_file_chooser() as chooser:
        page.click('#module-upload')
    accept = chooser.value.element.get_attribute('accept') or ''
    chooser.value.set_files(files=[{'name': name, 'mimeType': 'application/octet-stream', 'buffer': data}])
    return accept


def main():
    args = arguments(__doc__)
    sandbox = hp41_rom2mod.mod_words((MODULES / 'SANDBOX.MOD').read_bytes())
    irprint = hp41_rom2mod.mod_words((MODULES / 'IR-PRINT.MOD').read_bytes())
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '41cv')
        page.click('[data-tab=stack]')

        accept = upload(page, 1, 'SANDBOX.ROM', sandbox)
        loaded = until(page, lambda: 'Port 1: SANDBOX' in names(page) or None, 10)
        check('picker-accepts-rom', '.rom' in accept.split(','), accept)
        check('sandbox-rom-loads', bool(loaded), names(page))
        page.wait_for_timeout(500)
        host(page, ord('2'))
        host(page, ord('K'))      # XEQ
        host(page, F5)            # ALPHA
        for c in 'SINH':
            host(page, ord(c))
        host(page, F5)
        shown = until(page, lambda: '3.6269' in display(page) or None, 10)
        check('sinh-runs', bool(shown), display(page))
        print('  2 XEQ "SINH" ->', repr(display(page)))

        upload(page, 2, 'IR-PRINT.ROM', irprint)
        page.locator('#confirm-dialog[open]').wait_for()
        question = page.locator('#confirm-message').text_content()
        buttons = page.evaluate("[...document.querySelectorAll('#confirm-buttons button')].map(b => b.textContent)")
        check('ir-print-asks', 'do not say how they are laid out' in question and
              buttons == ['A lower and an upper page', 'Banks of one page', 'Cancel'], (question, buttons))
        print('  question:', question, buttons)
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'web-rom-question.png'))
        page.click('#confirm-cancel')
        page.wait_for_timeout(500)
        check('cancel-loads-nothing', 'Port 2: empty' in names(page), names(page))
        upload(page, 2, 'IR-PRINT.ROM', irprint)
        page.locator('#confirm-dialog[open]').wait_for()
        page.click('#rom-banks')
        loaded = until(page, lambda: 'Port 2: IR-PRINT' in names(page) or None, 10)
        check('banks-answer-loads', bool(loaded), names(page))

        before = names(page)
        upload(page, 3, 'SHORT.ROM', bytes(8191))
        page.locator('#confirm-dialog[open]').wait_for()
        refusal = page.locator('#confirm-message').text_content()
        check('short-image-refused', '8191 bytes' in refusal and 'Nothing changed.' in refusal, refusal)
        print('  refusal:', refusal)
        page.click('#confirm-cancel')
        page.wait_for_timeout(300)
        check('short-image-changes-nothing', names(page) == before, (before, names(page)))
        print('  ports:', names(page).replace('\n', '; '))
        check('no-page-errors', not page.errors, page.errors)
    sys.exit(check.finish())


if __name__ == '__main__':
    main()
