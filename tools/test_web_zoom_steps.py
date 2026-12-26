#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The zoom select offers 0.5x, 0.75x, 1x and then every
0.5x up to the largest size at which the face fits the screen, and at least
up to 3x. A large screen (the 4K monitor at 100%, 3840 x 2160) offers
more sizes than a 1080p one, all of them fitting; picking one zooms to it.
A size between two of them (the corner handle nudged, or
Fit) is shown where it falls ("4.9×"), selected unless Fit is; Not
grayed, selected as the sizes are, and choosing it zooms to it.

    python3 tools/test_web_zoom_steps.py [--url URL]
"""
import sys

from web_test_support import ROOT, Checks, arguments, chromium, open_model, served

check = Checks()


def page_on(browser, base, screen):
    context = browser.new_context(viewport={'width': 1400, 'height': 1100}, screen=screen)
    page = context.new_page()
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    return page


def sizes(page):
    return page.evaluate("() => [...document.getElementById('zoom').options]"
                         ".filter(o => o.value !== 'fit' && !o.dataset.custom).map(o => parseFloat(o.value))")


def main():
    args = arguments(__doc__, ROOT / 'build' / 'test-web-zoom-steps')
    with served(args.url) as base, chromium() as browser:
        small = page_on(browser, base, {'width': 1920, 'height': 1080})
        large = page_on(browser, base, {'width': 3840, 'height': 2160})
        # The web's 1x is the face's design size (the 15C's is 1289 px wide), so a
        # large face stays at 3x even on 4K; the small HP-01 goes past it.
        open_model(small, '15c')
        open_model(large, '15c')
        check('15c-large-face-stops-at-3x', sizes(small) == sizes(large) == [0.5, 0.75, 1, 1.5, 2, 2.5, 3],
              (sizes(small), sizes(large)))
        open_model(small, '01')
        open_model(large, '01')
        few, many = sizes(small), sizes(large)
        check('01-small-screen-list', few[:3] == [0.5, 0.75, 1] and few[-1] >= 3, few)
        check('01-large-screen-offers-more', len(many) > len(few) and many[-1] > few[-1], (few, many))
        check('01-every-half-step', all(b - a == 0.5 for a, b in zip(many[2:], many[3:])), many)
        fits = large.evaluate("""(z) => {
            const M = window.nonpareilTest.module();
            return M._npw_design_width() * z <= screen.availWidth && M._npw_design_height() * z <= screen.availHeight &&
                   !(M._npw_design_width() * (z + 0.5) <= screen.availWidth && M._npw_design_height() * (z + 0.5) <= screen.availHeight);
        }""", many[-1])
        check('01-largest-is-the-last-that-fits', fits, many[-1])
        large.select_option('#zoom', f'{many[-1]:g}')
        large.wait_for_timeout(500)
        width = large.evaluate("() => document.getElementById('face').getBoundingClientRect().width")
        design = large.evaluate("() => window.nonpareilTest.module()._npw_design_width()")
        check('01-picking-the-largest-zooms', abs(width - design * many[-1]) <= 2, (width, design, many[-1]))
        # The corner handle nudged 0.1x smaller: between two sizes.
        large.focus('#face-resize')
        large.keyboard.press('ArrowLeft')
        large.wait_for_timeout(500)
        state = """() => {
            const select = document.getElementById('zoom'), shown = select.querySelector('option[data-custom]');
            return {value: select.value, scale: window.nonpareilTest.faceScale ?? null,
                    shown: shown && {text: shown.textContent, disabled: shown.disabled,
                                     before: parseFloat(shown.previousElementSibling.value),
                                     after: shown.nextElementSibling ? parseFloat(shown.nextElementSibling.value) : null}};
        }"""
        nudged = large.evaluate(state)
        want = round(many[-1] - 0.1, 2)
        shown = nudged['shown']
        check('534-between-two-sizes-selected', shown is not None and not shown['disabled'] and
              shown['text'] == f'{want:g}\u00d7' and shown['before'] == many[-2] and shown['after'] == many[-1] and
              nudged['value'] == f'{want:g}', nudged)
        large.select_option('#zoom', '1')
        large.wait_for_timeout(300)
        check('519-a-size-selected-not-shown-twice', large.evaluate(state)['shown'] is None and
              large.evaluate(state)['value'] == '1', large.evaluate(state))
        large.select_option('#zoom', 'fit')
        large.wait_for_timeout(500)
        fit = large.evaluate(state)
        check('519-fit-shows-its-size', fit['value'] == 'fit' and (fit['shown'] is None or (
              not fit['shown']['disabled'] and fit['shown']['before'] < float(fit['shown']['text'][:-1]) and
              (fit['shown']['after'] is None or float(fit['shown']['text'][:-1]) < fit['shown']['after']))), fit)
        if fit['shown'] is not None:          # Choosing the size shown zooms to it
            named = fit['shown']['text'][:-1]
            large.select_option('#zoom', named)
            large.wait_for_timeout(500)
            chosen = large.evaluate(state)
            width = large.evaluate("() => document.getElementById('face').getBoundingClientRect().width")
            check('534-choosing-the-size-shown', chosen['value'] == named and abs(width - design * float(named)) <= 2,
                  (chosen, width, design))
        # What a screen reader is told lies between the bounds it is told, at every size.
        slider = '''() => { const handle = document.getElementById('face-resize');
          return ['min', 'now', 'max'].map(name => Number(handle.getAttribute('aria-value' + name))); }'''
        told = [large.evaluate(slider)]
        for scale, key, presses in (('0.5', 'ArrowDown', 4), (f'{many[-1]:g}', 'ArrowUp', 12)):
            large.select_option('#zoom', scale)
            large.focus('#face-resize')
            for _ in range(presses):
                large.keyboard.press(key)
            large.wait_for_timeout(300)
            told.append(large.evaluate(slider))
        check('scale-within-the-announced-bounds', told[1][1] < 0.5 and all(low <= now <= high for low, now, high in told), told)
        print('01 design', design, 'sizes on 1080p', few, 'on 4K', many, 'nudged', nudged, 'fit', fit)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
