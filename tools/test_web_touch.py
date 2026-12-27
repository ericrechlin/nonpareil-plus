#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The page on a phone, by touch: the top bar, panels, dialogs, keys, Compact, rotation."""
import sys

from playwright.sync_api import sync_playwright

from web_test_support import Checks, arguments, served

SIZES = ((390, 844), (360, 640), (844, 390))


def open_model(page, url, model):
    page.goto(url + '/index.html#' + model)
    page.reload()
    page.wait_for_function('m => window.nonpareilTest && window.nonpareilTest.currentModel === m', arg=model,
                           timeout=60000)
    page.wait_for_timeout(800)


def box(page, selector):
    return page.locator(selector).bounding_box()


def settings_with_cards(check, page, url):
    """A long open library must not push the keypad away from Settings."""
    open_model(page, url, '41cx')
    page.tap('[data-tab=modules]')
    page.select_option('#module-select', 'CARD-RDR.MOD')
    page.select_option('#module-port', '4')
    page.tap('#module-load')
    page.wait_for_selector('[data-tab=cards]')
    page.tap('[data-panel=modules] .panel-close')
    page.tap('[data-tab=cards]')
    page.wait_for_timeout(700)
    page.locator('#toolbar').evaluate("bar => bar.scrollIntoView({block: 'start'})")
    page.tap('#settings-button')
    page.wait_for_timeout(700)
    on_screen = """e => {
        const r = e.getBoundingClientRect();
        return r.width > 0 && r.height > 0 && r.left >= 0 && r.right <= innerWidth &&
          r.top >= 0 && r.bottom <= innerHeight &&
          document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2) === e;
    }"""
    for selector in ('#face', '#speed-range'):
        check(f'640x360: {selector} in reach after opening Cards then Settings',
              page.locator(selector).evaluate(on_screen), box(page, selector))
    check('640x360: Card library stays open', page.is_visible('#tab-cards.active'))
    page.tap('[data-panel=settings] .panel-close')
    check('640x360: Card library still available', page.is_visible('#tab-cards.active'))


def run(check, page, url, width, height):
    name = f'{width}x{height}'
    phone = width < 720
    open_model(page, url, '41cx')
    bar = box(page, '#toolbar')['height']
    check(f'{name}: the bar takes at most two rows', bar <= (80 if phone else 52), bar)
    check(f'{name}: nothing scrolls before a panel opens', page.evaluate(
        'document.documentElement.scrollWidth <= innerWidth && document.documentElement.scrollHeight <= innerHeight')
        and page.locator('#workspace').evaluate('w => w.scrollWidth <= w.clientWidth && w.scrollHeight <= w.clientHeight'))

    # every panel: in sight when opened, and the page back at the calculator when closed
    names = page.eval_on_selector_all('#toolbar button[data-tab]',
                                      'b => b.filter(e => e.offsetParent).map(e => e.dataset.tab)')
    for panel in names:
        page.tap(f'button[data-tab="{panel}"]')
        page.wait_for_timeout(700)
        top = box(page, f'.panel[data-panel="{panel}"]')['y']
        check(f'{name}: the {panel} panel is on screen when opened', top <= height * 0.6, top)
        page.tap(f'.panel[data-panel="{panel}"] .panel-close')
        page.wait_for_timeout(300)
        check(f'{name}: closing {panel} leaves the calculator in place',
              page.evaluate('scrollY === 0 && document.documentElement.scrollHeight <= innerHeight') and
              page.locator('#workspace').evaluate('w => !w.scrollTop && w.scrollHeight <= w.clientHeight'))

    # dialogs and Settings fit the screen
    open_model(page, url, '15c')
    for button, dialog in (('#appearance-button', '#appearance-dialog'), ('#settings-button', '[data-panel=settings]'),
                           ('#reset-button', '#reset-dialog'), ('#firmware-button', '#firmware-dialog')):
        page.tap(button)
        page.wait_for_selector(dialog)
        outside = page.evaluate("""s => { const d = document.querySelector(s), b = d.getBoundingClientRect();
            return [b.left < 0 || b.right > innerWidth || b.top < 0 || b.bottom > innerHeight,
              ...[...d.querySelectorAll('button, select, input')].filter(e => e.offsetParent &&
                e.getBoundingClientRect().right > b.right).map(e => e.id)]; }""", dialog)
        check(f'{name}: {dialog[1:]} fits', outside == [False], outside)
        page.tap(dialog + (' .panel-close' if button == '#settings-button' else ' .title button'))

    # a tap presses a key: ON, then 7
    face = box(page, '#face')
    before = page.locator('#face').screenshot()
    page.touchscreen.tap(face['x'] + face['width'] * 0.07, face['y'] + face['height'] * 0.86)
    page.wait_for_timeout(1500)
    on = page.locator('#face').screenshot()
    check(f'{name}: a tap on ON turns the 15C on', on != before)
    check(f'{name}: tapping a key neither scrolls nor zooms',
          page.evaluate('scrollY === 0 && visualViewport.scale === 1') and
          page.locator('#workspace').evaluate('w => !w.scrollTop'))

    # Compact and Rotate
    whole = page.evaluate('window.nonpareilTest.module()._npw_design_height()')
    page.tap('#appearance-button')
    page.tap('#compact-mode')
    page.wait_for_timeout(600)
    check(f'{name}: Compact by touch', page.evaluate('window.nonpareilTest.module()._npw_design_height()') < whole)
    page.tap('#compact-mode')
    page.tap('#appearance-dialog .title button')
    page.wait_for_timeout(600)
    shape = lambda: box(page, '#face')['width'] / box(page, '#face')['height']
    wide = shape()
    page.tap('#rotate-button')
    page.wait_for_timeout(900)
    check(f'{name}: Rotate by touch', (shape() > 1) != (wide > 1), (wide, shape()))
    page.tap('#rotate-button')
    page.wait_for_timeout(600)

    # turning the phone with a panel open keeps the calculator usable
    page.tap('button[data-tab="stack"]')
    page.set_viewport_size({'width': height, 'height': width})
    page.wait_for_timeout(900)
    face = box(page, '#face')
    check(f'{name}: turned with a panel open, the calculator is inside the width',
          face['x'] >= -1 and face['x'] + face['width'] <= height + 1, face)
    page.set_viewport_size({'width': width, 'height': height})
    page.wait_for_timeout(900)
    page.tap('.panel[data-panel="stack"] .panel-close')


AREA = """id => { const h = document.getElementById(id).getBoundingClientRect(); const hit = [];
  for (let y = h.top - 30; y < h.bottom + 30; y++) for (let x = h.left - 30; x < h.right + 30; x++)
    if (x >= 0 && y >= 0 && x < innerWidth && y < innerHeight && document.elementFromPoint(x, y)?.id === id) hit.push([x, y]);
  const xs = hit.map(p => p[0]), ys = hit.map(p => p[1]);
  return hit.length ? [Math.max(...xs) - Math.min(...xs) + 1, Math.max(...ys) - Math.min(...ys) + 1] : [0, 0]; }"""


def narrow_things(check, page, url, width, height, name):
    """The module list, the Nut RAM rows and the resize corner under a finger."""
    page.evaluate('localStorage.clear()')
    open_model(page, url, '41cx')
    page.tap('button[data-tab="modules"]')
    page.select_option('#module-select', '@browse')
    page.wait_for_selector('#module-browser[open]')
    page.select_option('#module-browser-filter', '0')
    cut = page.evaluate("""() => [...document.querySelectorAll('#module-browser-list tr')].flatMap(r =>
        [...r.cells].slice(0, 3)).filter(c => c.scrollWidth > c.clientWidth + 1).map(c => c.textContent)""")
    rows = page.locator('#module-browser-list tr').count()
    check(f'{name}: module names, authors and dates are whole', rows > 50 and not cut, (rows, cut[:5]))
    check(f'{name}: the module list does not scroll sideways',
          page.eval_on_selector('#module-browser-rows', 'e => e.scrollWidth <= e.clientWidth'))
    page.tap('#module-browser-cancel')
    page.tap('.panel[data-panel="modules"] .panel-close')

    for model in ('15c', '41cx'):
        open_model(page, url, model)
        page.tap('button[data-tab="nut-ram"]')
        page.wait_for_selector('#nut-ram-tree .nut-tag', state='attached')
        page.evaluate("document.querySelectorAll('#nut-ram-tree details').forEach(d => d.open = true)")
        wide = page.eval_on_selector('#nut-ram-tree', 'e => e.scrollWidth - e.clientWidth')
        check(f'{name} {model}: Nut RAM rows need no sideways scroll', wide <= 0, wide)
        below = page.evaluate("""() => [...document.querySelectorAll('#nut-ram-tree .nut-tag')].filter(t =>
            t.textContent.length <= 2 && t.offsetParent &&
            t.getBoundingClientRect().top >= t.previousElementSibling.getBoundingClientRect().bottom)
            .map(t => t.textContent)""")
        check(f'{name} {model}: a short label stays beside its register', not below, below[:5])
        page.tap('.panel[data-panel="nut-ram"] .panel-close')

    # the corner: at least 32 px to a finger, and the keys beside it still get their taps
    for model, keys in (('15c', ((0.905, 0.86), (0.8, 0.86))), ('41cx', ((0.81, 0.89), (0.81, 0.82)))):
        page.evaluate('localStorage.clear()')
        open_model(page, url, model)
        area = page.evaluate(AREA, 'face-resize')
        check(f'{name} {model}: the resize corner takes a finger', min(area) >= 32, area)
        face = box(page, '#face')
        hit = [page.evaluate('([x, y]) => document.elementFromPoint(x, y)?.id',
                             [face['x'] + face['width'] * x, face['y'] + face['height'] * y]) for x, y in keys]
        check(f'{name} {model}: the keys by the corner are not covered', hit == ['face', 'face'], hit)
    # a drag that starts off the drawn corner, inside the finger's area, resizes
    handle, face = box(page, '#face-resize'), box(page, '#face')
    cdp = page.context.new_cdp_session(page)
    x, y = handle['x'] - 8, handle['y'] - 8
    cdp.send('Input.dispatchTouchEvent', {'type': 'touchStart', 'touchPoints': [{'x': x, 'y': y}]})
    for step in range(1, 9):
        cdp.send('Input.dispatchTouchEvent',
                 {'type': 'touchMove', 'touchPoints': [{'x': x - 10 * step, 'y': y - 10 * step}]})
        page.wait_for_timeout(30)
    cdp.send('Input.dispatchTouchEvent', {'type': 'touchEnd', 'touchPoints': []})
    page.wait_for_timeout(600)
    check(f'{name}: a finger beside the drawn corner resizes', box(page, '#face')['width'] < face['width'] - 20,
          (face['width'], box(page, '#face')['width']))
    page.evaluate('localStorage.clear()')


def main():
    args = arguments(__doc__, output='/tmp/np-touch')
    args.output.mkdir(parents=True, exist_ok=True)
    check = Checks()
    with served(args.url) as url, sync_playwright() as p:
        browser = p.chromium.launch()
        cards = browser.new_page(viewport={'width': 640, 'height': 360}, has_touch=True, is_mobile=True)
        settings_with_cards(check, cards, url)
        cards.close()
        for width, height in SIZES:
            context = browser.new_context(viewport={'width': width, 'height': height}, has_touch=True,
                                          is_mobile=True, device_scale_factor=2)
            page = context.new_page()
            errors = []
            page.on('pageerror', lambda e: errors.append(str(e)))
            try:
                run(check, page, url, width, height)
                narrow_things(check, page, url, width, height, f'{width}x{height}')
            except Exception as error:  # report it and go on to the next size
                page.screenshot(path=str(args.output / f'{width}x{height}.png'))
                check(f'{width}x{height}: ran to the end', False, str(error)[:500])
            check(f'{width}x{height}: no page errors', not errors, errors[:3])
            context.close()
        browser.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
