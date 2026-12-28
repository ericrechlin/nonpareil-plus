#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The site's name at the left of the toolbar is level with the model and the controls beside it, whether the toolbar
takes one row or more: in a tab, on a phone and in the installed app, with and without the triangle. Where the model
has no room beside the name and starts a row below, the name is level with the triangle."""
import contextlib
import sys
import tempfile
from pathlib import Path

from web_test_support import Checks, arguments, chromium, firefox, open_model, served

SIZES = [(1500, 900), (829, 900), (700, 900), (560, 900), (390, 844), (360, 740), (320, 568)]
# The middle of the name and of every control in the model's group, and the rows the whole toolbar takes.
BAR = """triangle => {
  document.getElementById('collapse-header').hidden = !triangle;
  const link = document.getElementById('home-link');
  link.textContent = 'nonpareil11'; link.hidden = false;
  const middle = e => { const r = e.getBoundingClientRect(); return (r.top + r.bottom) / 2; };
  const shown = [...document.querySelectorAll('#toolbar .actions > *')].filter(e => e.getClientRects().length);
  const all = [...shown, ...[...document.querySelectorAll('#tabs > *')].filter(e => e.getClientRects().length)];
  let rows = 0, last = -100;
  for (const y of all.map(middle).sort((a, b) => a - b)) { if (y - last > 12) rows++; last = y; }
  const arrow = document.getElementById('collapse-header');
  return {name: middle(link), triangle: arrow.hidden ? null : middle(arrow), model: middle(document.getElementById('model-control')), rows,
          group: shown.map(e => [e.id, middle(e)]), standalone: matchMedia('(display-mode: standalone)').matches}; }"""


def ready(page, base):
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)


def measure(check, name, page, installed=False):
    most = 0
    for model in ('12c', '41cx'):
        open_model(page, model)
        for width, height in SIZES:
            page.set_viewport_size({'width': width, 'height': height})
            page.wait_for_timeout(200)
            for triangle in (True, False):
                bar = page.evaluate(BAR, triangle)
                most = max(most, bar['rows'])
                where = f"{name}: {model}, {width} px, {bar['rows']} row(s), {'with' if triangle else 'without'} triangle"
                below = triangle and bar['model'] - bar['triangle'] > 12
                check(f"{where}: the name is level with the {'triangle' if below else 'model'}",
                      abs(bar['name'] - bar['triangle' if below else 'model']) <= (3 if below else 2), bar)
                check(f'{where}: the model is beside the name', width < 360 or not below, bar)
                first = [y for _, y in bar['group'] if y - bar['model'] < 12]
                check(f'{where}: so are the controls beside it', len(first) >= 2 and
                      all(abs(y - bar['model']) <= 2 for y in first), bar)
                if installed:
                    check(f'{where}: this is the installed look', bar['standalone'], bar)
    check(f'{name}: some of these toolbars take more than one row', most >= 2, most)


@contextlib.contextmanager
def app_window(browser, base):
    """The page in a window of its own, without tabs and address bar."""
    found = sorted((Path.home() / '.cache' / 'ms-playwright').glob('chromium-*/chrome-linux*/chrome'))
    with tempfile.TemporaryDirectory() as profile:
        context = browser.browser_type.launch_persistent_context(
            profile, executable_path=str(found[-1]) if found else None, args=[f'--app={base}/index.html'],
            viewport={'width': 1500, 'height': 900})
        try:
            yield context.pages[0]
        finally:
            context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base:
        for name, launch in (('chromium', chromium), ('firefox', firefox)):
            with launch() as browser:
                context = browser.new_context(viewport={'width': 1500, 'height': 900})
                page = context.new_page()
                ready(page, base)
                measure(check, name, page)
                context.close()
                context = browser.new_context(viewport={'width': 390, 'height': 844}, has_touch=True)
                page = context.new_page()
                ready(page, base)
                measure(check, name + ' touch', page)
                context.close()
                if name == 'chromium':
                    with app_window(browser, base) as page:
                        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
                        measure(check, name + ' app', page, installed=True)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
