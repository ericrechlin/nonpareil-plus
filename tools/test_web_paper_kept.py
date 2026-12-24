#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""On the web page: the HP-41's printer paper keeps
its contents when a module is plugged in. Prints with the 82143A in TRACE
mode, plugs the Time module in through the Files tab's Load, and checks the
tape byte for byte and what the Printer tab shows; printing then goes on at
the end of the kept tape.

    python3 tools/test_web_paper_kept.py [--url URL] [--output DIR]
"""
import re
import sys

from web_test_support import (ROOT, Checks, Printer, arguments, canvas_ink, chromium,
                              new_page, served)

check = Checks()
OUTPUT = ROOT / 'doc' / 'native' / 'evidence' / 'paper-kept' / 'web'


def files_tab(page):
    page.locator('[data-tab="stack"]').click()


def printer_tab(page):
    page.locator('[data-tab="printer"]').click()
    page.wait_for_timeout(400)


def dialog_open(page):
    return page.evaluate("document.getElementById('confirm-dialog').open")


def ports(page):
    out = page.evaluate("window.nonpareilTest.module().UTF8ToString("
                        "window.nonpareilTest.module()._npw_module_names())")
    return dict((int(n), name) for n, name in re.findall(r'Port ([1-4]): (.*)', out))


def tape(page):
    """The tape as the page draws it: its line count and its bytes."""
    return page.evaluate('''() => { const M = window.nonpareilTest.module();
      const lines = M._npw_paper_lines(), data = M._npw_paper_data();
      return [lines, Array.from(M.HEAPU8.subarray(data, data + lines * 168))]; }''')


def plug(page, module, port):
    files_tab(page)
    page.select_option('#module-select', module)
    page.select_option('#module-port', str(port))
    page.click('#module-load')
    page.wait_for_timeout(1500)


def print_lines(printer, wanted):
    """E+ pressed in TRACE mode: each key prints a line (the core's clock is
    run by hand for the printer)."""
    for _ in range(3 * wanted):
        if printer.lines() >= wanted:
            break
        printer.host(13)
        printer.run(2.0)
    return printer.lines()


def main():
    args = arguments(__doc__, OUTPUT)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        page.on('dialog', lambda d: (check('no-browser-confirm', False, d.message), d.dismiss()))
        printer = Printer(page, base, '41cv')
        plug(page, '82143a.mod', 1)
        check('printer-plugged-in-asks-nothing', not dialog_open(page))
        check('printer-in-port-1', ports(page).get(1) == 'HP 82143A Printer', ports(page))
        check('82143a-in-trace-mode', printer.value('_npw_printer_mode', 1) == 1)
        printer.clear()
        printer.run(0.5)
        check('three-lines-printed', print_lines(printer, 3) == 3, printer.lines())
        before = tape(page)
        printer_tab(page)
        width, height, ink = canvas_ink(page, 'paper')
        dots = sum(sum(row) for row in ink)
        check('printer-tab-shows-the-tape', dots > 0, (width, height, dots))
        page.locator('#paper-frame').screenshot(path=str(args.output / 'web-367-paper-before.png'))

        plug(page, 'TIME.MOD', 2)
        check('time-module-plugged-in-asks-nothing', not dialog_open(page))
        check('time-module-in-port-2', ports(page).get(2) == 'HP 82182A Time Module', ports(page))
        check('paper-kept-across-the-module-change', tape(page) == before,
              (tape(page)[0], before[0]))
        printer_tab(page)
        check('printer-tab-shows-the-same-paper', canvas_ink(page, 'paper') == (width, height, ink))
        page.locator('#paper-frame').screenshot(path=str(args.output / 'web-367-paper-after.png'))

        check('printing-goes-on-at-the-end-of-the-kept-tape',
              print_lines(printer, 5) == 5 and tape(page)[1][:len(before[1])] == before[1])
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
