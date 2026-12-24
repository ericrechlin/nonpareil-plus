#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Stack and Registers' Edit mode and the Nut RAM Editor's tab.

An "Edit mode" checkbox right of Copy to clipboard, off by
default and remembered. Off, the stack is read only and Undo, Set and the
register editor are gone; on, each Undo is shown, disabled until its field
is edited, and clicking a register puts its value, selected, in the box
below. The Nut RAM Editor tab comes just before the Internal
Debugger.

    python3 tools/test_web_stack_edit_mode.py [--url URL] [--output DIR]
"""
import re
import sys

from web_test_support import (ROOT, Checks, arguments, chromium, face_text, new_page, open_model,
                              press_face_point, served, until)
import test_web

check = Checks()


def visible_tabs(page):
    return [b.get_attribute('data-tab') for b in page.locator('#tabs button[data-tab]').all() if b.is_visible()]


def visible(page, selector):
    return [e.is_visible() for e in page.locator(selector).all()]


def turn_on(page, base):
    """ON at the face's own coordinates, then a key clears Pr Error."""
    box = page.locator('#face').bounding_box()
    face, W, H = face_text(base, '15c', box['width'] / box['height'])
    x, y, w, h = map(float, re.search(r'^key\s+41\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)',
                                      face, re.M).groups())
    press_face_point(page, (x + w / 2) / W, (y + h / 2) / H, 200)
    until(page, lambda: page.evaluate('window.__np.display()').strip() != '', 5)
    page.evaluate('window.__np.key(8, 300)')
    until(page, lambda: '0.0000' in page.evaluate('window.__np.display()'), 5)


def main():
    args = arguments(__doc__, ROOT / 'build' / 'test-web-stack-edit-mode')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=2)
        errors = []
        page.on('pageerror', lambda error: errors.append(str(error)))
        alerts = []
        page.on('dialog', lambda d: (alerts.append(d.message), d.accept()))

        # The Nut RAM Editor just before the Internal Debugger.
        for model in ('41cx', '15c'):
            open_model(page, model)
            tabs = visible_tabs(page)
            check(model + '-nut-ram-in-the-top-bar-order', 'nut-ram' in tabs and
                  tabs.index('stack') < tabs.index('nut-ram') < tabs.index('debugger'), tabs)

        test_web.install_helpers(page)
        turn_on(page, base)
        page.click('[data-tab="stack"]')
        page.wait_for_timeout(400)
        mode = page.locator('#stack-edit-mode')
        copy = page.locator('#stack-copy').bounding_box()
        label = page.locator('#stack-edit-mode').locator('xpath=..').bounding_box()
        check('edit-mode-off-by-default', mode.count() == 1 and not mode.is_checked())
        check('edit-mode-right-of-copy', label['x'] >= copy['x'] + copy['width'] and
              label['y'] < copy['y'] + copy['height'] and label['y'] + label['height'] > copy['y'], (copy, label))
        check('no-undo-or-set', not any(visible(page, '#stack-levels button')), visible(page, '#stack-levels button'))
        check('no-register-editor', not page.locator('#storage-editor').is_visible())
        check('stack-read-only', all(page.locator('#stack-levels input').evaluate_all('l => l.map(i => i.readOnly)')))
        view_list = page.evaluate("() => { const t = document.getElementById('storage-section').getBoundingClientRect().top; "
                                  "return document.getElementById('storage-values').getBoundingClientRect().bottom - t; }")
        whole = page.evaluate("() => { const l = document.getElementById('storage-values'); "
                              "return l.scrollHeight <= l.clientHeight + 1; }")
        page.locator('#tab-stack').screenshot(path=str(args.output / 'stack-view-mode.png'))
        y = page.locator('#stack-levels label').nth(2)
        field, undo, setb = y.locator('input'), y.locator('button').nth(0), y.locator('button').nth(1)

        mode.check()
        page.wait_for_timeout(400)
        check('edit-mode-shows-undo-and-set', all(visible(page, '#stack-levels button')))
        check('undo-disabled-until-an-edit', all(page.locator('#stack-levels button:text("Undo")').evaluate_all(
            'l => l.map(b => b.disabled)')))
        check('edit-mode-register-editor', page.locator('#storage-editor').is_visible())
        editor = page.evaluate("() => { const t = document.getElementById('storage-section').getBoundingClientRect().top; "
                               "return document.getElementById('storage-editor').getBoundingClientRect().bottom - t; }")
        # The list reaches where the editor ended, unless it already shows every register.
        check('list-takes-the-editors-place', abs(view_list - editor) <= 2 or (whole and view_list < editor),
              (view_list, editor, whole))
        check('y-editable', not field.evaluate('i => i.readOnly'))
        page.locator('#storage-values dt', has_text=re.compile(r'^R0$')).click()
        page.wait_for_timeout(300)
        state = page.evaluate("""() => { const e = document.getElementById('storage-edit');
          return {value: e.value, focused: document.activeElement === e, start: e.selectionStart, end: e.selectionEnd}; }""")
        check('click-selects-register-value', state['value'] == '0.0000' and state['focused'] and
              state['start'] == 0 and state['end'] == len(state['value']), state)
        page.locator('#tab-stack').screenshot(path=str(args.output / 'stack-edit-mode.png'))
        page.keyboard.type('4')
        page.keyboard.press('Enter')
        page.wait_for_timeout(400)
        r0 = page.locator('#storage-values dd').nth(
            page.locator('#storage-values dt').evaluate_all("l => l.findIndex(t => t.textContent === 'R0')")).text_content()
        check('typing-replaces-and-sets', '4.0000' in r0, r0)
        field.fill('12.5')
        page.wait_for_timeout(400)
        check('edit-enables-undo', not undo.is_disabled() and not setb.is_disabled())
        page.locator('#tab-stack').screenshot(path=str(args.output / 'stack-edit-mode-undo.png'))
        undo.click()
        page.wait_for_timeout(400)
        check('undo-restores-and-disables', field.input_value() == '0.0000' and undo.is_disabled(), field.input_value())

        # Remembered across visits; leaving Edit mode drops an edit not Set.
        page.reload(wait_until='networkidle')
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        page.click('[data-tab="stack"]')
        page.wait_for_timeout(400)
        check('edit-mode-remembered', page.locator('#stack-edit-mode').is_checked())
        field = page.locator('#stack-levels label').nth(2).locator('input')
        field.fill('7')
        page.locator('#stack-edit-mode').uncheck()
        page.wait_for_timeout(400)
        check('leaving-edit-mode-drops-the-edit', field.input_value() != '7', field.input_value())
        page.reload(wait_until='networkidle')
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        page.click('[data-tab="stack"]')
        check('edit-mode-off-remembered', not page.locator('#stack-edit-mode').is_checked())
        # A long list (the 41CX's) ends where the editor ended.
        open_model(page, '41cx')
        page.click('[data-tab="stack"]')
        page.wait_for_timeout(600)
        ends = "id => document.getElementById(id).getBoundingClientRect().bottom - " \
               "document.getElementById('storage-section').getBoundingClientRect().top"
        page.locator('#stack-edit-mode').check()
        page.wait_for_timeout(400)
        editor = page.evaluate(ends, 'storage-editor')
        page.locator('#stack-edit-mode').uncheck()
        page.wait_for_timeout(400)
        view_list = page.evaluate(ends, 'storage-values')
        check('41cx-list-takes-the-editors-place', abs(view_list - editor) <= 2, (view_list, editor))
        check('no-page-errors', not errors and not alerts, errors + alerts)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
