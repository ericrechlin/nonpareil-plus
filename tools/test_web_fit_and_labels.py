#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web regression checks for Fit, Back Label and module selection."""
import sys

from test_web_back_faceplate import vector_exact
from web_test_support import Checks, arguments, chromium, new_page, open_model, served


def drag_corner(page, dx, dy):
    rect = page.locator('#back-resize').bounding_box()
    x, y = rect['x'] + rect['width'] / 2, rect['y'] + rect['height'] / 2
    page.mouse.move(x, y)
    page.mouse.down()
    page.mouse.move(x + dx, y + dy, steps=4)
    page.mouse.up()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=1.5, width=1120, height=900)
        face = page.locator('#face')
        for model, orientation in (('25', 'portrait'), ('15c', 'landscape')):
            open_model(page, model)
            for shape, w, h in (('wide', 1480, 900), ('tall', 900, 1460),
                                ('short', 1240, 420), ('narrow', 360, 1000),
                                ('very-short', 1240, 150)):
                page.set_viewport_size({'width': w, 'height': h})
                page.wait_for_timeout(250)
                width, height, across, down = face.evaluate("""face => {
                  const rect = face.getBoundingClientRect();
                  const area = face.closest('#calc-pane');
                  const inset = Math.min(innerWidth, innerHeight) * 0.007;
                  return [rect.width, rect.height,
                    area.clientWidth - 2 * inset, area.clientHeight - 2 * inset];
                }""")
                check(f'{model}-fit-{shape}', page.input_value('#zoom') == 'fit' and
                      (width > height) == (orientation == 'landscape') and
                      width <= across + 1 and height <= down + 1 and
                      min(abs(width - across), abs(height - down)) <= 1,
                      (width, height, across, down))
                if shape in ('short', 'narrow'):
                    page.screenshot(path=args.output / f'{model}-fit-{shape}.png')

        check('calculator-has-no-tooltip', face.get_attribute('title') is None)
        page.set_viewport_size({'width': 2200, 'height': 720})
        page.select_option('#zoom', '1')
        tab = page.locator('#tab-back')
        canvas = page.locator('#tab-back-scroll canvas')

        def geometry():
            return canvas.evaluate("""canvas => {
              const pane = canvas.closest('#side-pane');
              const holder = canvas.parentElement;
              const M = window.nonpareilTest.module();
              return {width: canvas.clientWidth, height: canvas.clientHeight,
                pane: pane.clientWidth, labelWidth: M._npw_back_design_width(),
                labelHeight: M._npw_back_design_height(),
                scroll: [holder.scrollWidth - holder.clientWidth,
                         holder.scrollHeight - holder.clientHeight]};
            }""")

        for model in ('15c', '41cx'):
            open_model(page, model)
            page.click('[data-tab=back]')
            canvas.wait_for()
            before = geometry()
            if model == '15c':
                drag_corner(page, -290, 340)
                after = geometry()
                check('voyager-free-resize-reflows', after['width'] < before['width'] - 260 and
                      after['height'] > before['height'] + 300 and
                      after['labelHeight'] > before['labelHeight'], (before, after))
                exact = vector_exact(page)
                check('voyager-reflow-is-rendered-at-device-resolution',
                      exact['css_match'] and exact['same'], exact)
                tab.screenshot(path=args.output / '15c-reflowed-back.png')
                page.reload()
                page.wait_for_function("window.nonpareilTest?.currentModel === '15c'")
                page.click('[data-tab=back]')
                canvas.wait_for()
                check('voyager-custom-dimensions-survive-reload', geometry() == after)
                page.locator('#back-resize').press('Home')
            drag_corner(page, 555, 280)
            after = geometry()
            check(model + '-panel-grows-to-fit', after['width'] > before['width'] + 250 and
                  after['pane'] >= after['width'] + 28 and after['pane'] > before['pane'] and
                  after['scroll'] == [0, 0], (before, after))
            if model == '41cx':
                check('fixed-label-keeps-its-ratio', abs(after['height'] / after['width'] -
                      before['height'] / before['width']) < 0.01, (before, after))
            canvas.click()
            check(model + '-click-keeps-size', geometry() == after)
            tab.screenshot(path=args.output / f'{model}-resized-back.png')

        page.click('[data-tab=stack]')
        select = page.locator('#module-select')
        load = page.locator('#module-load')
        # blank until a module is picked: the placeholder is an empty entry that is hidden and cannot be picked
        # (it said "Choose...", and picking it did nothing); index 1 is "Browse modules…"
        check('module-starts-blank', select.input_value() == '' and
              select.locator('option:checked').text_content() == '' and
              select.locator('option:checked').get_attribute('hidden') is not None and
              select.locator('option:checked').is_disabled() and load.is_disabled())
        select.select_option(index=2)
        check('module-selection-enables-load', bool(select.input_value()) and load.is_enabled())
        page.evaluate("() => { const s = document.querySelector('#module-select'); s.value = '';"
                      " s.dispatchEvent(new Event('change')); }")
        check('empty-selection-disables-load', load.is_disabled())
        page.screenshot(path=args.output / '41cx-choose-module.png')

        for model in ('25', '25c', '33c', '33e', '55'):
            open_model(page, model)
            page.click('[data-tab=programs]')
            rows = page.locator('#progmem-rows tr td:last-child')
            check(model + '-filler-mnemonic-matches-hint', rows.count() == 49 and
                  set(rows.all_inner_texts()) == {'GTO 00'} and
                  'GTO 00' in page.locator('#progmem-filler-hint').inner_text(),
                  (rows.count(), set(rows.all_inner_texts())))
        page.screenshot(path=args.output / '55-program-filler.png')
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
