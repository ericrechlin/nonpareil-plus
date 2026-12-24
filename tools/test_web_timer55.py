#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-55's TIMER in a browser: the ROM lights two decimal points (after the hours and
after the minutes), so the display reads H.MM.SS  CC, and so do Copy Display as text, the
copied picture's display and the X row of Stack and Registers.

The timer is set up with the mouse on the face: TIMER, R/S, R/S, and times keyed in RUN.

    python3 tools/test_web_timer55.py [--url URL] [--output DIR]
"""
import argparse
import re
import sys
from pathlib import Path

from web_test_support import ROOT, Checks, new_page, open_model, press_face_point, served, statement_box

check = Checks()
READING = re.compile(r'^\s*\d+\.\d\d\.\d\d  \d\d$')
DIGITS = {'0': 82, '1': 72, '2': 73, '3': 74, '4': 62, '5': 63, '6': 64, '7': 52, '8': 53, '9': 54, '.': 83}
RS, CLX = 84, 44


class Timer:
    def __init__(self, page, base):
        self.page, self.base = page, base

    def press(self, kind, code, position=None, hold=120):
        box = self.page.locator('#face').bounding_box()
        x, y, w, h, W, H = statement_box(self.base, '55', kind, code, position, box['width'] / box['height'])
        press_face_point(self.page, (x + w / 2) / W, (y + h / 2) / H, hold)
        self.page.wait_for_timeout(150)

    def key(self, code):
        self.press('key', code)

    def mode(self, position):
        self.press('switchlabel', 1, position)

    def text(self):
        return self.page.evaluate('window.nonpareilTest.module().UTF8ToString('
                                  'window.nonpareilTest.module()._npw_display_text())')


def run(browser, base, output):
    page = new_page(browser, base, width=1400, height=1000)
    page.context.grant_permissions(['clipboard-read', 'clipboard-write'])
    open_model(page, '55')
    t = Timer(page, base)
    shot = lambda name: page.locator('#face').screenshot(path=str(output / f'timer55-{name}.png'))

    for c in '43.170992':
        t.key(DIGITS[c])
    t.mode(0)
    page.wait_for_timeout(600)
    check('handbook-example', t.text().strip() == '43.17.09  92', repr(t.text()))
    shot('handbook-43-17-09-92')
    t.mode(2)
    t.key(CLX)
    for c in '99.99':
        t.key(DIGITS[c])
    t.mode(0)
    page.wait_for_timeout(600)
    check('invalid-time', t.text().strip() == '0.00.00  00', repr(t.text()))
    t.mode(2)
    t.key(CLX)
    t.mode(0)
    t.key(RS)
    page.wait_for_timeout(2500)
    t.key(RS)                                   # stop: the reading holds for the checks below
    page.wait_for_timeout(600)
    shown = t.text()
    check('running-and-stopped-reading', READING.match(shown) and shown.count('.') == 2 and
          shown.strip() != '0.00.00  00', repr(shown))
    check('display-mirror', page.locator('#display-text').text_content().strip() == shown.strip(),
          (page.locator('#display-text').text_content(), shown))
    shot('timer')

    page.locator('#copy-display-text').click()
    page.wait_for_timeout(300)
    copied = page.evaluate('navigator.clipboard.readText()')
    check('copy-display-as-text', copied.strip() == shown.strip(), (copied, shown))
    page.locator('#copy-display-image').click()
    page.wait_for_timeout(500)
    image = page.evaluate('''async () => { const items = await navigator.clipboard.read();
      const blob = await items[0].getType('image/png'); const bitmap = await createImageBitmap(blob);
      const c = document.createElement('canvas'); c.width = bitmap.width; c.height = bitmap.height;
      const g = c.getContext('2d'); g.drawImage(bitmap, 0, 0);
      const d = g.getImageData(0, 0, c.width, c.height).data; let lit = 0;
      for (let i = 0; i < d.length; i += 4) if (d[i] > 150 && d[i + 1] < 90) lit++;
      return [c.width, c.height, lit]; }''')
    check('copy-display-as-image', image[0] > 50 and image[2] > 100, image)

    page.click('[data-tab="stack"]')
    page.wait_for_timeout(800)
    rows = page.evaluate("""() => [...document.querySelectorAll('#stack-levels label')].map(l =>
      [l.textContent.trim(), [...l.querySelectorAll('input')].map(i => i.value).join('|')])""")
    x = [value for label, value in rows if label.startswith('X')]
    check('stack-x-row', x == [shown.strip()], (rows, shown))
    page.screenshot(path=str(output / 'timer55-stack.png'))

    # RUN and PRGM with the timer stopped keep the face usable; TIMER shows the same reading.
    t.mode(2)
    t.mode(0)
    page.wait_for_timeout(400)
    check('timer-after-run', t.text() == shown, (t.text(), shown))
    check('no-page-errors', not page.errors, page.errors)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--url')
    parser.add_argument('--output', type=Path, default=ROOT / 'build' / 'test-web-timer55')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    from playwright.sync_api import sync_playwright
    with served(args.url) as base, sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        run(browser, base, args.output)
        browser.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
