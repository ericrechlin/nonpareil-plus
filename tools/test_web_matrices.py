#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-15C's matrices on Stack and Registers, in a browser.

Matrices are entered by clicking the calculator's keys; the screen's grids are
compared with RCL on the calculator; elements are edited in the screen's box
with the PC keyboard and read back the same way.

    python3 tools/test_web_matrices.py [--url URL] [--output DIR] [--browser firefox]
"""
import argparse
import re
import sys
from pathlib import Path

from web_test_support import (ROOT, Checks, display, face_text, new_page, open_model, press_face_point,
                              served)

check = Checks()
DIGITS = {'0': 47, '1': 37, '2': 38, '3': 39, '4': 27, '5': 28, '6': 29, '7': 17, '8': 18, '9': 19,
          '.': 48}
A, B, E = 11, 12, 15  # the top row's keys, which also name the matrices


class Calculator:
    def __init__(self, page, base):
        self.page = page
        box = page.locator('#face').bounding_box()
        self.face, self.width, self.height = face_text(base, '15c', box['width'] / box['height'])

    def key(self, *codes):
        for code in codes:
            line = re.search(rf'^key\s+{code}\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)',
                             self.face, re.M)
            x, y, w, h = map(float, line.groups())
            press_face_point(self.page, (x + w / 2) / self.width, (y + h / 2) / self.height, 70)
            self.page.wait_for_timeout(130)

    def number(self, text):
        for c in text.lstrip('-'):
            self.key(DIGITS[c])
        if text.startswith('-'):
            self.key(16)  # CHS

    def dim(self, matrix, rows, columns):
        self.number(str(rows))
        self.key(36)
        self.number(str(columns))
        self.key(42, 23, matrix)  # f DIM

    def fill(self, matrix, values):
        """Row by row, with MATRIX 1 and USER mode's stepping."""
        self.key(42, 16, 37, 42, 45)  # f MATRIX 1, f USER
        for value in values:
            self.number(value)
            self.key(44, matrix)
        self.key(42, 45)

    def idle(self):
        """Until a long matrix operation has finished and the screen has caught up."""
        self.page.wait_for_timeout(500)
        last = None
        for _ in range(60):
            self.page.wait_for_timeout(700)
            now = (display(self.page), self.page.locator('#stack-values').text_content())
            if now == last and now[0].strip() and 'running' not in now[0]:
                return
            last = now

    def shown(self):
        self.page.wait_for_timeout(500)
        return display(self.page).strip()

    def recall(self, matrix, row, column):
        self.number(str(row))
        self.key(44, 47)
        self.number(str(column))
        self.key(44, 37)
        self.key(45, matrix)
        return self.shown()


def cell(page, label):
    return page.locator(f'#stack-matrices button[data-element="{label}"]')


def value(page, label):
    page.wait_for_timeout(400)
    return cell(page, label).text_content().strip()


def titles(page):
    page.wait_for_timeout(400)
    return page.locator('.matrix-title').all_text_contents()


def matches(page, calculator, name, matrix, rows, columns):
    letter = name.lower()
    screen = {f'{letter}{i},{j}': value(page, f'{letter}{i},{j}')
              for i in range(1, rows + 1) for j in range(1, columns + 1)}
    lcd = {f'{letter}{i},{j}': calculator.recall(matrix, i, j)
           for i in range(1, rows + 1) for j in range(1, columns + 1)}
    squeeze = lambda d: {k: ' '.join(v.split()) for k, v in d.items()}
    check(f'{name}-{rows}x{columns}-matches-RCL', squeeze(screen) == squeeze(lcd), (screen, lcd))


def run(browser, base, output, kind):
    page = new_page(browser, base, width=1400, height=1000)
    alerts = []
    page.on('dialog', lambda d: (alerts.append(d.message), d.accept()))
    open_model(page, '15c')
    calculator = Calculator(page, base)
    calculator.key(41, 35)  # ON, and clear Pr Error
    page.click('[data-tab="stack"]')
    page.wait_for_timeout(600)
    section = page.locator('#stack-matrix-section')
    check('no-section-without-a-matrix', not section.is_visible())

    calculator.dim(A, 2, 3)
    calculator.fill(A, ['1', '-2.5', '3', '4', '5', '6'])
    calculator.dim(B, 3, 3)
    calculator.fill(B, ['1', '2', '3', '4', '5', '6', '7', '8', '.1'])
    page.wait_for_timeout(500)
    check('section-below-flags', section.is_visible() and section.bounding_box()['y'] >
          page.locator('#stack-flag-section').bounding_box()['y'])
    check('titles', titles(page) == ['Matrix A, 2×3, RESULT', 'Matrix B, 3×3'], titles(page))
    matches(page, calculator, 'A', A, 2, 3)
    matches(page, calculator, 'B', B, 3, 3)
    calculator.key(45, 16, A)  # RCL MATRIX A
    check('descriptor', ' '.join(calculator.shown().split()) == 'A 2 3', calculator.shown())

    editor = page.locator('#matrix-edit')
    check('no-editor-outside-edit-mode', not page.locator('#matrix-editor').is_visible())
    page.locator('#tab-stack').screenshot(path=str(output / f'matrices-{kind}-view.png'))
    page.locator('#stack-edit-mode').check()
    cell(page, 'a2,3').click()
    state = editor.evaluate('e => ({value: e.value, focused: document.activeElement === e, '
                            'all: e.selectionStart === 0 && e.selectionEnd === e.value.length})')
    check('click-puts-the-value-in-the-box', state == {'value': '6.0000', 'focused': True, 'all': True}, state)
    page.keyboard.type('-1.234567891E-12')
    check('undo-enabled-by-an-edit', page.locator('#matrix-undo').is_enabled())
    page.locator('#matrix-undo').click()
    page.wait_for_timeout(300)
    check('undo-restores', editor.input_value() == '6.0000' and
          page.locator('#matrix-undo').is_disabled(), editor.input_value())
    cell(page, 'a2,3').click()
    page.keyboard.type('-1.234567891E-12')
    page.keyboard.press('Enter')
    lcd = calculator.recall(A, 2, 3)
    check('edit-read-back-on-the-calculator', ' '.join(value(page, 'a2,3').split()) == ' '.join(lcd.split())
          and lcd.startswith('-1.2346'), (value(page, 'a2,3'), lcd))
    cell(page, 'b1,1').click()
    page.keyboard.type('12abc')
    page.keyboard.press('Enter')
    page.wait_for_timeout(400)
    check('invalid-number-refused', not alerts and 'not a number' in page.locator('#status').text_content() and
          value(page, 'b1,1') == '1.0000', (alerts, value(page, 'b1,1')))
    page.locator('#matrix-undo').click()
    page.locator('#tab-stack').screenshot(path=str(output / f'matrices-{kind}-edit.png'))

    calculator.key(42, 26, B)        # f RESULT B
    calculator.key(45, 16, B, 42, 16, 19)  # det B: LU form in the result
    calculator.idle()
    check('lu-title', titles(page)[1] == 'Matrix B, 3×3, LU decomposed (B--), RESULT', titles(page))
    matches(page, calculator, 'B', B, 3, 3)
    page.locator('#tab-stack').screenshot(path=str(output / f'matrices-{kind}-lu.png'))

    calculator.key(42, 16, 47)  # MATRIX 0
    page.wait_for_timeout(600)
    check('matrix-0-removes-the-section', not section.is_visible())

    calculator.number('1')
    calculator.key(42, 23, 24)  # DIM (i): 64 matrix registers
    calculator.dim(E, 8, 8)
    page.wait_for_timeout(800)
    check('large-matrix', page.locator('#stack-matrices td button').count() == 64 and
          titles(page) == ['Matrix E, 8×8'], titles(page))
    scroll = "() => { const s = document.querySelector('.matrix-scroll'); " \
             "return [s.scrollWidth > s.clientWidth, s.scrollHeight > s.clientHeight]; }"
    page.set_viewport_size({'width': 390, 'height': 844})
    page.wait_for_timeout(800)
    cell(page, 'e8,8').scroll_into_view_if_needed()
    cell(page, 'e8,8').click()
    page.keyboard.type('-77')
    page.keyboard.press('Enter')
    check('last-element-on-a-phone', value(page, 'e8,8') == '-77.0000', value(page, 'e8,8'))
    wide, tall = page.evaluate(scroll)
    check('8x8-scrolls-down-in-its-box', tall, (wide, tall))
    page.screenshot(path=str(output / f'matrices-{kind}-phone.png'))
    page.set_viewport_size({'width': 1400, 'height': 1000})
    page.wait_for_timeout(500)
    calculator.dim(E, 1, 64)
    page.set_viewport_size({'width': 390, 'height': 844})
    page.wait_for_timeout(800)
    cell(page, 'e1,64').scroll_into_view_if_needed()
    cell(page, 'e1,64').click()
    page.keyboard.type('64')
    page.keyboard.press('Enter')
    check('1x64-last-element-on-a-phone', value(page, 'e1,64') == '64.0000', value(page, 'e1,64'))
    wide, tall = page.evaluate(scroll)
    body = page.evaluate('document.documentElement.scrollWidth <= innerWidth')
    check('1x64-scrolls-sideways-not-the-page', wide and body, (wide, body))
    page.screenshot(path=str(output / f'matrices-{kind}-phone-1x64.png'))
    check('no-page-errors', not page.errors, page.errors)
    page.context.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--url')
    parser.add_argument('--output', type=Path, default=ROOT / 'build' / 'test-web-matrices')
    parser.add_argument('--browser', choices=('chromium', 'firefox'), default='chromium')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    from playwright.sync_api import sync_playwright
    with served(args.url) as base, sync_playwright() as playwright:
        browser = getattr(playwright, args.browser).launch()
        run(browser, base, args.output, args.browser)
        browser.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
