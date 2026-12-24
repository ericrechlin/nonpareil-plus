#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The shadow in the Printer panel outlines the printed paper and nothing else,
on every printer with a paper on screen: HP-10, 19C, 91, 92, 95C, 97 and the
HP-41 with the 82143A.

    python3 tools/test_web_paper_shadow.py [--url http://127.0.0.1:8765] [--output DIR]
"""
import sys

from web_test_support import Checks, Printer, arguments, chromium, new_page, open_model, served

# Every element of the panel that casts a shadow, and the paper as it can be
# seen: the roll, cut to what its scrolling window shows.
STATE = """() => {
  const holder = document.getElementById('paper-holder');
  const roll = document.getElementById('paper-roll').getBoundingClientRect();
  const h = holder.getBoundingClientRect();
  const x = h.left + holder.clientLeft, y = h.top + holder.clientTop;
  const paper = [Math.max(roll.left, x), Math.max(roll.top, y),
    Math.min(roll.right, x + holder.clientWidth), Math.min(roll.bottom, y + holder.clientHeight)];
  const shadows = [...document.querySelectorAll('#paper-frame, #paper-frame *')]
    .filter(e => e.id !== 'paper-resize' && getComputedStyle(e).boxShadow !== 'none')
    .map(e => { const r = e.getBoundingClientRect();
      return {id: e.id, box: [r.left, r.top, r.right, r.bottom]}; });
  return {paper, shadows, window: holder.clientHeight,
          holder: getComputedStyle(holder).backgroundColor};
}"""


def outline(check, page, tag):
    page.wait_for_timeout(400)
    s = page.evaluate(STATE)
    ok = (len(s['shadows']) == 1 and
          all(abs(a - b) <= 1 for a, b in zip(s['shadows'][0]['box'], s['paper'])) and
          s['holder'] == 'rgba(0, 0, 0, 0)')
    check(f'{tag}: the shadow is the paper\'s box', ok, s)
    return s


def run(check, page, base, model, output):
    page.click('#tabs button[data-tab="printer"]')
    page.wait_for_timeout(400)
    paper = lambda name: output and page.locator('#tab-printer').screenshot(path=str(output / f'{model}-{name}.png'))
    outline(check, page, f'{model} empty tape')
    if model == '41cv':
        # TRACE prints every key
        page.select_option('#printer-mode', '1')
        page.evaluate("""async () => { const M = window.nonpareilTest.module();
          const press = code => new Promise(r => { M._npw_key(code, 1);
            setTimeout(() => { M._npw_release(); setTimeout(r, 150); }, 80); });
          await press(8); M._npw_paper_clear();
          for (let i = 0; i < 120 && M._npw_paper_lines() < 3; i++) await press(13); }""")
    else:
        printer = Printer(page, base, model)
        printer.ready()
        for _ in range(3):
            printer.print_line()
    lines = page.evaluate('window.nonpareilTest.module()._npw_paper_lines()')
    check(f'{model}: something is printed', lines > 0, lines)
    s = outline(check, page, f'{model} short tape')
    check(f'{model}: the short tape leaves room below', s['paper'][3] - s['paper'][1] < s['window'] - 40, s)
    paper('short')
    # a narrower, lower window on the same tape
    page.focus('#paper-resize')
    for _ in range(4):
        page.keyboard.press('ArrowLeft')
    for _ in range(25):
        page.keyboard.press('ArrowDown')
    outline(check, page, f'{model} resized')
    page.evaluate("document.getElementById('paper-holder').scrollTop = 0")
    outline(check, page, f'{model} resized, scrolled to the top')
    page.keyboard.press('Home')


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        for model in ('10', '19c', '91', '92', '95c', '97', '41cv'):
            page = new_page(browser, base)
            try:
                open_model(page, model)
                if model == '41cv':
                    page.evaluate("""() => { document.getElementById('module-port').value = '1';
                      const s = document.getElementById('module-select'); s.value = '82143a.mod';
                      s.dispatchEvent(new Event('change')); document.getElementById('module-load').click(); }""")
                    page.wait_for_function('window.nonpareilTest.module()._npw_has_printer() === 1', timeout=30000)
                    page.wait_for_timeout(500)
                run(check, page, base, model, args.output)
                check(f'{model}: no page errors', not page.errors, page.errors)
            except Exception as error:  # report it and go on with the other printers
                check(f'{model}: ran to the end', False, str(error)[:300])
            page.context.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
