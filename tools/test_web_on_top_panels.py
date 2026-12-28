#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The On top window opens with the calculator alone, whatever is open in the tab, and gives the tab its panels back.
A panel opened there lies over the calculator and scrolls within itself. Fitted, nothing else scrolls; a calculator
bigger than the window scrolls by its bar and by the wheel. Chromium uses the real window and visible scroll bars."""
import contextlib
import copy
import functools
import http.server
import sys
import threading
import time
from pathlib import Path

from web_test_support import BUILD, Checks, Printer, arguments, firefox, open_model, served

SIZE = {'width': 370, 'height': 700}
# Keeps the window it opens as window.small. A browser without the real one gets a popup in its place.
OPENS = """(() => { const real = window.documentPictureInPicture;
  const open = real ? options => real.requestWindow(options) : async () => window.open();
  Object.defineProperty(window, 'documentPictureInPicture', {value: {requestWindow: async options => {
    const small = window.small = await open(options); small.nonpareilTest = window.nonpareilTest; return small; }}}); })()"""
# Everything outside a panel that is taller or wider than what it shows and lets the user scroll there.
SCROLLS = """() => { const root = document.documentElement, found = [];
  for (const e of [root, document.body, ...document.querySelectorAll('body *')]) {
    if (e !== root && e.closest('.panel, dialog, select, #toasts') || !e.getClientRects().length) continue;
    const style = getComputedStyle(e), over = e === root && style.overflowY === 'visible' ? getComputedStyle(document.body) : style;
    const can = v => v === 'auto' || v === 'scroll' || e === root && v === 'visible';
    if (can(over.overflowY) && e.scrollHeight > e.clientHeight + 1 || can(over.overflowX) && e.scrollWidth > e.clientWidth + 1)
      found.push([e.id || e.tagName, e.clientWidth, e.clientHeight, e.scrollWidth, e.scrollHeight]); }
  if (innerWidth !== root.clientWidth) found.push(['bar at the window', innerWidth - root.clientWidth]);
  return found; }"""
FACE = "() => { const r = document.getElementById('face').getBoundingClientRect(); return [r.x, r.y, r.width, r.height].map(Math.round); }"
SHOWN = "() => [...document.querySelectorAll('.panel')].filter(p => p.getClientRects().length).map(p => p.dataset.panel)"
SAVED = "() => localStorage.getItem('nonpareil.panels')"
PANELS = ('stack', 'programs', 'library', 'nut-ram', 'modules', 'keyboard', 'debugger', 'settings')


@contextlib.contextmanager
def visible_bars():
    from playwright.sync_api import sync_playwright
    with sync_playwright() as playwright:
        found = sorted((Path.home() / '.cache' / 'ms-playwright').glob('chromium-*/chrome-linux*/chrome'))
        browser = playwright.chromium.launch(executable_path=str(found[-1]) if found else None,
                                             ignore_default_args=['--hide-scrollbars'],
                                             args=['--disable-features=OverlayScrollbar,FluentOverlayScrollbar'])
        try:
            yield browser
        finally:
            browser.close()


def tab(browser, base, model='41cx'):
    context = browser.new_context(viewport={'width': 1500, 'height': 950})
    context.add_init_script(OPENS)
    page = context.new_page()
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    open_model(page, model)
    return page


def on_top(page):
    with page.context.expect_page() as opened:
        page.click('#on-top')
    small = opened.value
    small.wait_for_selector('#face')
    small.set_viewport_size(SIZE)
    small.wait_for_timeout(700)
    return small


def back(page):
    page.evaluate('small.close()')
    page.wait_for_selector('#face')
    page.wait_for_timeout(400)


def fitted(check, name, small):
    scrolls = small.evaluate(SCROLLS)
    check(f'{name}: nothing scrolls outside a panel', not scrolls, scrolls)


def from_tab(check, name, browser, base):
    for panel in ('', *PANELS):
        page = tab(browser, base)
        what = f"{name}: {panel or 'nothing'} open in the tab"
        if panel:
            page.click(f'#tabs [data-tab={panel}]')
            page.wait_for_timeout(200)
        shown, saved = page.evaluate(SHOWN), page.evaluate(SAVED)
        small = on_top(page)
        check(f'{what}: the calculator opens alone', small.evaluate(SHOWN) == [], small.evaluate(SHOWN))
        fitted(check, what, small)
        small.click('#collapse-header')
        small.wait_for_timeout(300)
        fitted(check, what + ', toolbar hidden', small)
        check(f'{what}: the saved layout stays', page.evaluate(SAVED) == saved, page.evaluate(SAVED))
        back(page)
        check(f'{what}: and it is open again after closing', page.evaluate(SHOWN) == shown, page.evaluate(SHOWN))
        page.context.close()


def opened_there(check, name, browser, base):
    page = tab(browser, base)
    page.click('#tabs [data-tab=library]')
    small = on_top(page)
    face = small.evaluate(FACE)
    for panel in PANELS:
        button = small.locator(f'#tabs [data-tab={panel}]')
        button.click()
        small.wait_for_timeout(400)
        what = f'{name}: {panel} opened there'
        check(f'{what}: it is the only one', small.evaluate(SHOWN) == [panel], small.evaluate(SHOWN))
        fitted(check, what, small)
        check(f'{what}: the calculator keeps its size and place', small.evaluate(FACE) == face, (face, small.evaluate(FACE)))
        box = small.locator(f'[data-panel={panel}]').bounding_box()
        check(f'{what}: the panel is inside the window', box['x'] >= 0 and box['x'] + box['width'] <= SIZE['width'] + 1 and
              box['y'] + box['height'] <= SIZE['height'] + 1, box)
        end = small.locator(f'#tab-{panel}').evaluate("""e => { e.scrollTop = 1e6;
            return [e.scrollTop + e.clientHeight, e.scrollHeight, getComputedStyle(e).overflowY]; }""")
        check(f'{what}: its end can be reached', end[0] >= end[1] - 2 and end[2] != 'visible', end)
        small.keyboard.press('Escape')
        small.wait_for_timeout(150)
        check(f'{what}: Escape closes it', small.evaluate(SHOWN) == [], small.evaluate(SHOWN))
        button.click()
        small.click(f'[data-panel={panel}] .panel-close')
        check(f'{what}: Close closes it', small.evaluate(SHOWN) == [], small.evaluate(SHOWN))
        button.click()
        button.click()
        check(f'{what}: its toolbar button closes it', small.evaluate(SHOWN) == [], small.evaluate(SHOWN))
    small.set_viewport_size({'width': 1400, 'height': 900})
    small.click('#tabs [data-tab=stack]')
    small.click('#tabs [data-tab=keyboard]')
    small.wait_for_timeout(400)
    face, panes = small.evaluate(FACE), small.locator('#side-pane').bounding_box()
    check(f'{name}: made wide, the window has panels beside the calculator', small.evaluate(SHOWN) == ['stack', 'keyboard']
          and face[0] + face[2] <= panes['x'] + 1, (small.evaluate(SHOWN), face, panes))
    small.set_viewport_size(SIZE)
    small.wait_for_timeout(400)
    check(f'{name}: narrow again, the newest stays', small.evaluate(SHOWN) == ['keyboard'], small.evaluate(SHOWN))
    fitted(check, f'{name}: narrow again', small)
    back(page)
    check(f'{name}: the tab shows its own panel again', page.evaluate(SHOWN) == ['library'], page.evaluate(SHOWN))
    page.context.close()


def printer(check, name, browser, base):
    page = tab(browser, base, '97')
    device = Printer(page, base, '97')
    page.click('#tabs [data-tab=printer]')
    device.ready()
    check(f'{name}: the printer prints in the tab', device.print_line() > 0)
    small = on_top(page)
    there = copy.copy(device)
    there.page = small
    check(f'{name}: its panel is not in the small window', small.evaluate(SHOWN) == [], small.evaluate(SHOWN))
    before = device.lines()
    there.print_line()
    after = device.lines()
    check(f'{name}: it prints with the panel hidden', after > before, (before, after))
    back(page)
    check(f'{name}: the panel is back with all the paper', page.evaluate(SHOWN) == ['printer'] and
          device.lines() == after and page.locator('#paper').is_visible(), (page.evaluate(SHOWN), device.lines(), after))
    page.context.close()


def bigger(check, name, browser, base):
    page = tab(browser, base)
    page.select_option('#zoom', '2')
    small = on_top(page)
    pane = small.locator('#calc-pane')
    top = 'e => e.scrollTop'
    size = pane.evaluate('e => [e.clientHeight, e.scrollHeight, e.offsetWidth - e.clientWidth]')
    check(f'{name}: at 2x the calculator is taller than the window', size[1] > size[0] + 100, size)
    box = pane.bounding_box()
    small.mouse.move(box['x'] + box['width'] / 2, box['y'] + 200)
    small.mouse.wheel(0, 150)
    small.wait_for_timeout(500)
    check(f'{name}: the wheel scrolls it', pane.evaluate(top) > 50, pane.evaluate(top))
    pane.evaluate('e => { e.scrollTop = 0; }')
    if size[2] >= 8:
        x, y = box['x'] + box['width'] - size[2] / 2, box['y'] + 50
        small.mouse.move(x, y)
        small.mouse.down()
        for step in range(1, 11):
            small.mouse.move(x, y + 12 * step)
            small.wait_for_timeout(30)
        held = pane.evaluate(top)
        small.mouse.up()
        small.wait_for_timeout(400)
        check(f'{name}: so does dragging its bar, and it stays there', held > 50 and pane.evaluate(top) == held,
              (held, pane.evaluate(top)))
    else:
        check(f'{name}: only a browser that hides its bars has none', 'chromium' not in name, size)
    small.select_option('#zoom', 'fit')
    small.wait_for_timeout(400)
    fitted(check, f'{name}: back to Fit', small)
    page.context.close()


@contextlib.contextmanager
def slow_styles():
    """The page, with every style sheet after the first 1.5 seconds late."""
    asked = []

    class Slow(http.server.SimpleHTTPRequestHandler):
        def do_GET(self):
            if self.path.split('?')[0].endswith('.css'):
                asked.append(self.path)
                if len(asked) > 1:
                    time.sleep(1.5)
            super().do_GET()

        def end_headers(self):
            self.send_header('Cache-Control', 'no-store')
            super().end_headers()

        def log_message(self, *args):
            pass

    server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Slow, directory=str(BUILD)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        yield f'http://127.0.0.1:{server.server_port}', asked
    finally:
        server.shutdown()


def late(check, name, browser):
    with slow_styles() as (base, asked):
        page = tab(browser, base)
        with page.context.expect_page() as opened:
            page.click('#on-top')
        small = opened.value
        small.wait_for_selector('#face')
        small.set_viewport_size(SIZE)
        small.wait_for_timeout(300)
        scrolls = [found for found in small.evaluate(SCROLLS) if found[0] in ('HTML', 'BODY', 'bar at the window')]
        check(f'{name}: without its styles the window does not scroll either', not scrolls, scrolls)
        small.wait_for_timeout(3000)
        face = small.evaluate(FACE)
        check(f'{name}: and they fit the calculator when they come', len(asked) > 1 and face[0] >= 0 and face[1] >= 0 and
              face[0] + face[2] <= SIZE['width'] + 1 and face[1] + face[3] <= SIZE['height'] + 1, (face, asked))
        fitted(check, f'{name}: styles late', small)
        page.context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base:
        for name, launch in (('chromium', visible_bars), ('firefox', firefox)):
            with launch() as browser:
                for part in (from_tab, opened_there, printer, bigger):
                    part(check, name, browser, base)
                late(check, name, browser)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
