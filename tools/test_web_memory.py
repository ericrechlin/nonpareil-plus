#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""WebAssembly memory starts small and grows as needed, and printed paper still
draws when it grows in the middle of drawing."""
from web_test_support import Checks, Printer, arguments, chromium, fetch, new_page, served

# Memory grows while the page fetches the paper's text, as it can on a long roll.
GROW = """() => { const call = cCall; window.grown = 0;
  cCall = (name, ...rest) => {
    if (name === 'paper_data') { const before = M.HEAPU8.length; M._malloc(before); window.grown += M.HEAPU8.length > before; }
    return call(name, ...rest); }; }"""
DARK = """() => { const c = document.getElementById('paper');
  if (!c.width || !c.height) return 0;
  const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  let n = 0; for (let i = 0; i < d.length; i += 4) if (d[i + 3] > 200 && d[i] < 100) n++;
  return n; }"""


def initial_memory(wasm):
    """The memory section's starting size in MiB."""
    def leb(at):
        value = shift = 0
        while True:
            byte = wasm[at]
            at += 1
            value |= (byte & 127) << shift
            shift += 7
            if byte < 128:
                return value, at
    at = 8
    while at < len(wasm):
        section = wasm[at]
        length, at = leb(at + 1)
        if section == 5:
            _, here = leb(at)           # one memory
            _, here = leb(here)         # its flags
            return leb(here)[0] / 16
        at += length
    raise ValueError('no memory section')


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        size = initial_memory(fetch(base + '/nonpareil_js.wasm'))
        check('memory-starts-small', size <= 11, f'{size:.2f} MiB')
        page = new_page(browser, base)
        printer = Printer(page, base, '97')
        printer.ready()
        printer.print_line()
        page.click('#tabs button[data-tab="printer"]')
        page.wait_for_timeout(500)
        before = page.evaluate(DARK)
        page.evaluate(GROW)
        printer.print_line()
        page.wait_for_timeout(1000)
        check('memory-grew-while-drawing', page.evaluate('window.grown') > 0, page.evaluate('window.grown'))
        after = page.evaluate(DARK)
        check('paper-draws-after-growth', before > 0 and after > before, (before, after))
        check('no-page-errors', not page.errors, page.errors[:3])
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
