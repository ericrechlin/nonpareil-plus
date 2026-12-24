#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Browser regression coverage for changes of the page."""
import sys

from web_test_support import Checks, arguments, chromium, new_page, open_model, served


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=1.5, width=1440, height=900)
        face = page.locator('#face')
        zoom = page.locator('#zoom')

        def fills(axis):
            return face.evaluate("""(face, axis) => {
                const rect = face.getBoundingClientRect();
                const area = face.closest('#calc-pane');
                const inset = Math.min(innerWidth, innerHeight) * 0.007;
                const across = area.clientWidth - 2 * inset, down = area.clientHeight - 2 * inset;
                return rect.width <= across + 1 && rect.height <= down + 1 &&
                    Math.abs(axis === 'width' ? rect.width - across : rect.height - down) < 2;
            }""", axis)

        open_model(page, '25')
        check('vertical-fit-by-default', zoom.input_value() == 'fit' and fills('height'))

        # A control with a single choice is hidden, one with a choice is shown: the firmware menu with
        # two or more firmwares, the skin menu with two or more skins, the overlay menu for an adaptive
        # face that takes overlays. Checked as the rule across models with and without choices (the 25
        # gained its Panamatik firmware and more skins; the 95C has one firmware, one skin and no
        # overlay, so every control stays hidden there).
        def core(name):
            return page.evaluate(f'window.nonpareilTest.module()._npw_{name}()')

        def choices_shown():
            # the lists sit in dialogs: "offered" is their own hidden state, not visibility
            return {name: page.locator('#' + name).evaluate('e => !e.hidden && !e.parentElement.hidden')
                    for name in ('firmware-select', 'skin-select', 'overlay-wrap')}

        all_hidden = False
        for model in ('25', '41cx', '15c', '95c'):
            open_model(page, model)
            shown = choices_shown()
            want = {'firmware-select': core('firmware_count') >= 2,
                    'skin-select': page.locator('#skin-select option').count() >= 2,
                    'overlay-wrap': bool(core('overlay_available') and core('adaptive'))}
            check(f'single-choice-controls-hidden-{model}', shown == want, (shown, want))
            all_hidden = all_hidden or not any(shown.values())
        check('single-choice-controls-hidden-somewhere', all_hidden,
              'no model in the list has only single choices: pick one that does')
        open_model(page, '25')
        page.click('[data-tab="programs"]')
        check('25-explains-GTO-00', page.locator('#tab-programs .hint:visible').all_inner_texts()[-1].startswith(
                  'On the HP-25, clearing program memory fills every step with GTO 00.'))
        page.screenshot(path=args.output / '25-program-memory.png')

        open_model(page, '97')
        check('97-explains-R/S', page.locator('#tab-programs .hint:visible').all_inner_texts()[-1].startswith(
                  'On the HP-97, clearing program memory fills every step with R/S.'))
        check('horizontal-fit-by-default', zoom.input_value() == 'fit' and (fills('width') or fills('height')))
        page.set_viewport_size({'width': 1250, 'height': 820})
        page.wait_for_timeout(200)
        check('fit-follows-window', zoom.input_value() == 'fit' and (fills('width') or fills('height')))
        zoom.select_option('2')
        open_model(page, '25')
        check('manual-zoom-survives-model-switch', zoom.input_value() == '2')
        page.reload()
        page.wait_for_function("window.nonpareilTest?.currentModel === '25'")
        check('manual-zoom-survives-reload', zoom.input_value() == '2')
        if zoom.locator('option[value=fit]').count():
            zoom.select_option('fit')
        page.reload()
        page.wait_for_function("window.nonpareilTest?.currentModel === '25'")
        check('fit-choice-survives-reload', zoom.input_value() == 'fit' and fills('height'))
        page.evaluate('window.nonpareilTest.setFaceSize(640, 420)')
        zoom.select_option('fit')
        check('fit-uses-the-active-landscape-face', (fills('width') or fills('height')) and
              face.evaluate('face => face.clientWidth > face.clientHeight'))
        page.locator('#orientation-lock').check()
        # The lock keeps the orientation shown (landscape here), not the 25's standard portrait.
        check('fit-honors-the-shown-landscape-lock',
              page.evaluate('window.nonpareilTest.module()._npw_orientation_lock()') == ord('L') and
              (fills('width') or fills('height')) and
              face.evaluate('face => face.clientWidth > face.clientHeight'))
        page.locator('#orientation-lock').uncheck()
        zoom.select_option('1')

        for model, instruction in (('25c', 'GTO 00'), ('33c', 'GTO 00'), ('33e', 'GTO 00'),
                                   ('19c', 'R/S'), ('29c', 'R/S'), ('67', 'R/S'), ('55', 'GTO 00')):
            open_model(page, model)
            page.click('[data-tab="programs"]')
            hint = page.locator('#progmem-filler-hint')
            check(model + '-shows-its-filler', hint.is_visible() and
                  'HP-' + model.upper() in hint.inner_text() and instruction in hint.inner_text())

        for model in ('10c', '12c', '38e', '95c'):
            open_model(page, model)
            page.click('[data-tab="programs"]')
            check(model + '-has-no-full-memory-warning', page.locator('#progmem-filler-hint').is_hidden())

        open_model(page, '15c')
        page.click('[data-tab="programs"]')
        check('15c-has-no-filler-warning', all('filler' not in hint
              for hint in page.locator('#tab-programs .hint:visible').all_inner_texts()))
        check('hardware-options-in-order', page.evaluate("""() => {
            const ids = ['model-select', 'overlay-wrap', 'appearance-button', 'rotate-button',
                         'firmware-button', 'zoom'];
            return ids.every((id, i) => !i || !!(document.getElementById(ids[i-1])
                .compareDocumentPosition(document.getElementById(id)) & Node.DOCUMENT_POSITION_FOLLOWING));
        }"""))
        check('multi-firmware-control-shown', page.locator('#firmware-button').is_visible())
        check('single-skin-describes-adaptive', page.locator('#skin-select option:checked').inner_text().startswith('Default (Adaptive'))
        page.click('#appearance-button')
        check('load-skin-remains-reachable', page.get_by_role('button', name='Load skin…', exact=True).is_visible())
        page.click('#appearance-dialog .title button')
        page.click('[data-tab="back"]')
        canvas = page.locator('#tab-back-scroll canvas')
        canvas.wait_for()
        check('back-label-explanation-removed', page.locator('#tab-back .hint').count() == 0)
        handle = page.locator('#back-resize')
        check('back-label-has-corner-handle', handle.is_visible())
        if handle.is_visible():
            rect = handle.bounding_box()
            before = canvas.bounding_box()
            page.mouse.move(rect['x'] + rect['width'] / 2, rect['y'] + rect['height'] / 2)
            page.mouse.down()
            page.mouse.move(rect['x'] - 135, rect['y'] - 60, steps=5)
            page.mouse.up()
            after = canvas.bounding_box()
            check('drag-resizes-back-label', after['width'] < before['width'] - 25, (before, after))
            canvas.click()
            clicked = canvas.bounding_box()
            check('click-keeps-custom-label-size',
                  (clicked['width'], clicked['height']) == (after['width'], after['height']))
            page.reload()
            page.wait_for_function("window.nonpareilTest?.currentModel === '15c'")
            page.click('[data-tab="back"]')
            canvas.wait_for()
            check('custom-back-label-size-survives-reload', canvas.bounding_box()['width'] == after['width'])
        page.screenshot(path=args.output / '15c-back-label.png')

        page.click('[data-tab="debugger"]')
        check('debug-heading-before-step-controls', page.evaluate("""() => {
            const headings = Array.from(document.querySelectorAll('#tab-debugger h3'));
            const debug = headings.find(h => h.textContent === 'Debug');
            return debug?.nextElementSibling.contains(document.getElementById('dbg-run'));
        }"""))
        check('mnemonics-under-disassembly', page.evaluate("""() => {
            const heading = [...document.querySelectorAll('#tab-debugger h3')]
                .find(h => h.textContent === 'Disassembly');
            return heading.nextElementSibling.contains(document.getElementById('dialect'));
        }"""))
        page.locator('#tab-debugger').screenshot(path=args.output / '15c-debugger.png')
        page.click('#docs-button')
        page.get_by_role('menuitem', name='About', exact=True).click()
        credit = page.locator('#about-dialog').get_by_text(
            'built for WebAssembly by Eric Rechlin from the native-port core', exact=False)
        check('about-credits-eric', credit.is_visible())
        page.locator('#about-dialog').get_by_role('button', name='Close', exact=True).click()
        open_model(page, '10')
        page.click('[data-tab="printer"]')
        hint = page.locator('#tab-printer > .hint').inner_text()
        check('printer-note-includes-10-and-95c', 'HP-10' in hint and 'HP-95C' in hint, hint)
        check('printer-keeps-png-and-removes-pbm',
              page.locator('#paper-save-png').is_visible() and page.locator('#paper-save').count() == 0)
        page.set_viewport_size({'width': 440, 'height': 780})
        open_model(page, '41cv')
        page.click('#overlay-button')
        menu = page.locator('#overlay-menu').bounding_box()
        check('overlay-menu-fits-the-narrow-header',
              menu['x'] >= 0 and menu['x'] + menu['width'] <= 440, menu)
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
