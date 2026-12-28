#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The top bar, its dialogs, the side panel and the pop-up messages.

Runs in Chromium and Firefox, at a desktop and a phone size; without
Playwright's Firefox that half is reported as skipped. It uses only
plain Playwright (no web_ui), so every control is reached by the clicks a
person makes. Needs build/wasm, or --url.
"""
import sys
from pathlib import Path

import socket
import subprocess
import tempfile
from web_test_support import BUILD, Checks, arguments, served
from playwright.sync_api import Locator, Page, sync_playwright

# web_test_support brings web_ui along for the other tests; this one must not use it.
for proxy in (Page, Locator):
    for name in ('click', 'dblclick', 'check', 'uncheck', 'set_checked', 'select_option', 'fill', 'press',
                 'hover', 'focus'):
        method = getattr(proxy, name)
        while getattr(method, '__wrapped_original__', None):
            method = method.__wrapped_original__
        setattr(proxy, name, method)

LEFT = ['model-control', 'overlay-wrap', 'appearance-button', 'rotate-button', 'firmware-button']
RIGHT = ['zoom', 'stack', 'nut-ram', 'program-debugger', 'programs', 'library', 'cards', 'modules', 'printer',
         'back', 'theme', 'keyboard', 'reset-button', 'debugger', 'settings', 'docs-wrap']
SHOWN = {
    '15c': {'left': LEFT, 'no_right': ['cards', 'modules', 'printer']},
    '41cx': {'left': ['model-control', 'overlay-wrap', 'appearance-button', 'rotate-button'],
             'no_right': ['cards', 'printer']},
    '97': {'left': ['model-control', 'appearance-button'], 'no_right': ['nut-ram', 'modules', 'back']},
    '01': {'left': ['model-control', 'appearance-button', 'firmware-button'],
           'no_right': ['nut-ram', 'program-debugger', 'programs', 'library', 'cards', 'modules', 'printer', 'back']},
}
BAR = """() => {
  const shown = e => e.offsetParent !== null;
  const names = sel => [...document.querySelectorAll(sel)].filter(shown).map(e => e.dataset.tab || e.id);
  const boxes = [...document.querySelectorAll('#toolbar .actions > *, #toolbar .toolbar > *')].filter(shown)
    .map(e => e.getBoundingClientRect());
  return {left: names('#toolbar .actions > *'), right: names('#toolbar .toolbar > *'),
          height: document.getElementById('toolbar').offsetHeight,
          outside: boxes.filter(b => b.left < 0 || b.right > innerWidth + 0.5).length,
          scroll: [document.documentElement.scrollWidth - innerWidth,
                   document.documentElement.scrollHeight - innerHeight],
          face: (b => [b.left, b.top, b.right, b.bottom])(document.getElementById('face').getBoundingClientRect())};
}"""


# The restore arrow and the face under it. Keys, switches and display are asked of the simulator at every
# pixel; "inner" is the box around all of them, with the
# legends between them.
ARROW = """() => {
  const m = window.nonpareilTest.module(), face = document.getElementById('face'), button = document.getElementById('expand-header');
  const a = button.getBoundingClientRect(), f = face.getBoundingClientRect();
  const [x, y, w, h] = m.UTF8ToString(m._npw_display_box()).split(' ').map(Number);
  const inner = [x, y, x + w, y + h], covered = new Set();
  for (let j = 0; j < face.height; j++)
    for (let i = 0; i < face.width; i++)
      if (m._npw_key_at(i, j) || m._npw_control_at(i, j)) {
        inner[0] = Math.min(inner[0], i); inner[1] = Math.min(inner[1], j);
        inner[2] = Math.max(inner[2], i + 1); inner[3] = Math.max(inner[3], j + 1);
      }
  const px = v => Math.floor((v - f.left) * face.width / f.width), py = v => Math.floor((v - f.top) * face.height / f.height);
  const left = Math.max(0, px(a.left)), top = Math.max(0, py(a.top));
  const right = Math.min(face.width - 1, px(a.right)), bottom = Math.min(face.height - 1, py(a.bottom));
  for (let j = top; j <= bottom; j++)
    for (let i = left; i <= right; i++) {
      if (m._npw_key_at(i, j)) covered.add('key');
      if (m._npw_control_at(i, j)) covered.add('switch');
      if (i >= x && i < x + w && j >= y && j < y + h) covered.add('display');
      if (i >= inner[0] && j >= inner[1]) covered.add('legends');
    }
  const middle = (a.left + a.right) / 2, half = (a.top + a.bottom) / 2;
  const reached = [[middle, half], [a.left + 1, half], [a.right - 1, half], [middle, a.top + 1], [middle, a.bottom - 1]]
    .every(([i, j]) => button.contains(document.elementFromPoint(i, j)));
  const over = right >= left && bottom >= top;
  return {covered: [...covered], size: [a.width, a.height], reached,
          inside: a.left >= 0 && a.top >= 0 && a.right <= innerWidth && a.bottom <= innerHeight,
          over: over ? [a.right - Math.max(a.left, f.left), a.bottom - Math.max(a.top, f.top)] : null,
          display: w > 0 && h > 0, inner, pixels: over ? [left, top, right, bottom] : null};
}"""


def open_model(page, url, model):
    page.goto(url + '/index.html#' + model)
    page.wait_for_function("""m => document.getElementById('model-select').value === m &&
        document.getElementById('machine-state').textContent.startsWith('running') &&
        document.getElementById('face').width > 0""", arg=model, timeout=60000)


OUTPUT = Path('/tmp/np-topbar')


def on_top(browser, url):
    # Use a popup in headless browsers. The tab must keep the only core
    # while a model change, Settings, a dialog and the face move between documents.
    page = browser.new_page()
    page.add_init_script("""Object.defineProperty(window, 'documentPictureInPicture',
        {value: {requestWindow: async () => window.open()}})""")
    open_model(page, url, '41cx')
    page.evaluate('() => { window.first = [nonpareilTest.module(), document.body]; }')
    with page.expect_popup() as opened:
        page.get_by_role('button', name='On top', exact=True).click()
    small = opened.value
    small.select_option('#model-select', '97')
    page.wait_for_function("nonpareilTest.currentModel === '97'")
    small.click('#settings-button')
    small.wait_for_selector('#tab-settings.active')
    small.click('#appearance-button')
    small.wait_for_selector('#appearance-dialog:modal')
    small.close()
    page.wait_for_selector('#appearance-dialog:modal')
    assert page.locator('#tab-settings').is_hidden()   # the tab had no panel open
    assert page.evaluate('first[0] === nonpareilTest.module() && first[1] === document.body')
    page.close()


def check_wand(page, url, output):
    open_model(page, url, '41cv')
    button = page.locator('[data-tab=wand]')
    assert button.is_hidden()
    page.click('[data-tab=modules]')

    def install():
        page.select_option('#module-port', '1')
        page.select_option('#module-select', 'WAND.MOD')
        page.click('#module-load')
        button.wait_for()

    def remove():
        # Narrow windows close the oldest panel when a new one opens.
        if page.is_hidden('#tab-modules'):
            page.click('[data-tab=modules]')
        page.click('.port-row[data-port="1"] .port-unplug')
        page.click('#confirm-module')
        button.wait_for(state='hidden')

    install()
    button.click()
    page.locator('#tab-wand').screenshot(path=str(output / 'web-wand.png'))
    entry = page.locator('#wand-entry')
    tree = page.locator('#tab-wand .wand-tree')
    top = tree.bounding_box()['y']
    assert button.get_attribute('aria-label') == button.get_attribute('title') == 'Wand...'
    assert page.locator('.panel[data-panel=wand] h2').inner_text() == 'Wand...'
    assert tree.locator('details[open]').count() == 0
    first = tree.locator('summary').first
    assert first.text_content() == 'My programsCAT 1'
    first.click()
    empty = tree.get_by_text('No programs in memory', exact=True)
    assert empty.is_visible() and empty.is_disabled()
    page.locator('#tab-wand').screenshot(path=str(output / 'web-wand-empty.png'))
    from test_web_hp41_progmem import import_raws
    import_raws(page, label=bytes.fromhex('C0 00 F2 00 50 11 C0 00 0D'))
    program = tree.get_by_text('XEQ "P"', exact=False)
    program.wait_for(timeout=5000)
    assert empty.count() == 0 and tree.get_by_text('GTO "P"', exact=False).is_visible()
    page.locator('#tab-wand').screenshot(path=str(output / 'web-wand-program.png'))
    entry.fill('Y')
    assert tree.get_by_text('Numbers and keys').count() == 0 and tree.get_by_text('Character 089').is_visible()
    page.locator('#tab-wand').screenshot(path=str(output / 'web-wand-y.png'))
    entry.fill('Character 00')
    assert tree.get_by_text('Backspace', exact=False).is_visible()
    assert tree.get_by_text('Character 002 LCD star').is_visible()
    page.locator('#tab-wand').screenshot(path=str(output / 'web-wand-characters.png'))
    entry.fill('')
    assert program.is_visible()
    button.click()
    button.click()
    assert tree.locator('summary').count() and not tree.locator('details[open]').count()
    assert page.get_by_role('searchbox', name='Search, or type your own data').count() == 1
    assert page.locator('#tab-wand button:visible:not(.wand-tree button)').count() == 0
    group = page.get_by_role('group', name='Scan what you typed as:')
    number = group.get_by_role('button', name='Number', exact=True)
    entry.fill('wndd')
    assert tree.bounding_box()['y'] > top and number.is_disabled()
    entry.press('Tab')
    assert group.get_by_role('button', name='ALPHA text').evaluate('b => b === document.activeElement')
    page.keyboard.press('Tab')
    assert group.get_by_role('button', name='Append to ALPHA').evaluate('b => b === document.activeElement')
    assert page.locator('#tab-wand .wand-tree button').count() == 2
    entry.fill('2E-')
    assert number.is_disabled()
    entry.fill('7')
    assert number.is_enabled()
    entry.press('Enter')
    assert page.locator('#tab-wand [role=status]').inner_text() == ''
    entry.press('Tab')
    assert number.evaluate('b => b === document.activeElement')
    entry.fill('')
    assert group.count() == 0 and tree.bounding_box()['y'] == top
    tree.get_by_text('Characters', exact=False).first.click()
    scroll = tree.evaluate('t => {t.scrollTop = 240; return t.scrollTop}')
    entry.fill('character')
    assert tree.evaluate('t => t.scrollTop') == 0
    assert tree.evaluate('t => {t.scrollTop = 180; return t.scrollTop}') > 0
    entry.fill('CHARACTER')
    assert tree.evaluate('t => t.scrollTop') == 0
    entry.fill('')
    assert scroll > 0 and tree.evaluate('t => t.scrollTop') == scroll
    entry.fill('7')
    top = tree.bounding_box()['y']
    page.locator('#tab-wand .wand-tree').get_by_text('7', exact=True).first.click()
    assert tree.bounding_box()['y'] == top
    feedback = page.locator('#tab-wand [role=status]')
    assert feedback.inner_text() == 'Scanned 7'
    assert tree.evaluate("""t => t.parentElement.clientHeight - t.offsetHeight -
        (t.getBoundingClientRect().top - t.parentElement.getBoundingClientRect().top) -
        parseFloat(getComputedStyle(t.parentElement).paddingBottom) < 2"""), 'empty Wand footer'
    before = tree.bounding_box(), tree.evaluate('t => t.scrollTop')
    page.locator('#tab-wand').screenshot(path=str(output / 'web-wand-scan.png'))
    page.wait_for_function("""() => { const m = nonpareilTest.module();
        return m.UTF8ToString(m._npw_display_text()).trim().startsWith('7'); }""")
    page.wait_for_function("!document.querySelector('#tab-wand [role=status]').textContent", timeout=5500)
    assert before == (tree.bounding_box(), tree.evaluate('t => t.scrollTop'))
    entry.fill('123456789012345')
    group.get_by_role('button', name='ALPHA text', exact=True).click()
    assert feedback.inner_text() == 'Enter 1 to 14 HP-41 characters.'
    entry.fill('golden ratio')
    assert not feedback.inner_text()
    constant = page.locator('#tab-wand .wand-tree button')
    assert '1.618033989' in constant.inner_text() and 'unitless' not in constant.inner_text()
    constant.click()
    page.wait_for_function("""() => { const m = nonpareilTest.module();
        return m.UTF8ToString(m._npw_display_text()).trim().startsWith('1.618'); }""")
    entry.fill(' 6.02214076E+23 ')
    remove()
    assert page.is_hidden('#tab-wand')
    install()
    assert page.is_hidden('#tab-wand')
    button.click()
    assert entry.input_value() == ' 6.02214076E+23 '
    assert number.is_enabled()
    number.click()
    page.wait_for_function("""() => { const m = nonpareilTest.module();
        return m.UTF8ToString(m._npw_display_text()).trim().startsWith('6.022'); }""")
    remove()
    page.click('.panel[data-panel="modules"] .panel-close')


def folded_fit(check, page, url, name, output):
    """The button fits beside or above the face. Folding the bar must not make Fit smaller."""
    def size():
        page.wait_for_timeout(250)
        b = page.locator('#face').bounding_box()
        return round(b['width'], 2), round(b['height'], 2)

    for model, width, height in [('25c', 495, 885), ('15c', 740, 410), ('97', 540, 500), ('75c', 495, 885)]:
        page.set_viewport_size({'width': width, 'height': height})
        open_model(page, url, model)
        before = size()
        if model == '25c':
            page.screenshot(path=output / (name + '-open.png'))
        page.click('#collapse-header')
        folded = size()
        button = page.locator('#expand-header').bounding_box()
        x, y, right, bottom = page.evaluate(BAR)['face']
        print(name, model, before, folded, flush=True)
        check(f'{name} {model} fills the extra space', folded[1] >= before[1] - 1 and
              (model != '25c' or folded[1] > before[1] + 45), (before, folded))
        check(f'{name} {model} clears the button', right <= width and bottom <= height and
              (x >= button['x'] + button['width'] or y >= button['y'] + button['height']), (x, y, button))
        if model == '25c':
            page.screenshot(path=output / (name + '-folded.png'))
        page.click('#expand-header')
        check(f'{name} {model} returns to the same size', size() == before)
    page.select_option('#zoom', '1')
    fixed = size()
    for button in ('collapse', 'expand'):
        page.click('#' + button + '-header')
        check(f'{name} {button} keeps fixed zoom', size() == fixed)
    page.select_option('#zoom', 'fit')


def run(check, page, url, name, phone):
    open_model(page, url, '15c')
    check(f'{name}: Zoom shows fractions and explains the size at 1×',
          page.locator('#zoom option:not([data-custom])').all_text_contents()[:7] ==
          ['Fit', '1/2×', '3/4×', '1×', '3/2×', '2×', '5/2×'] and
          '1×' in page.get_attribute('#zoom', 'title'))
    for model, want in SHOWN.items():
        open_model(page, url, model)
        page.wait_for_timeout(150)
        bar = page.evaluate(BAR)
        check(f'{name} {model}: left group', bar['left'] == want['left'], bar['left'])
        expect = [b for b in RIGHT if b not in want['no_right']]
        if page.evaluate("!!window.documentPictureInPicture?.requestWindow"):
            expect.insert(expect.index('settings'), 'on-top')
            pin = page.get_by_role('button', name='On top', exact=True)
            check(f'{name} {model}: On top icon', pin.is_visible() and
                  pin.get_attribute('title') == 'On top' and pin.locator('svg').is_visible())
        check(f'{name} {model}: right group, in order', bar['right'] == expect, bar['right'])
        check(f'{name} {model}: all tool buttons have matching titles, labels and icons', page.evaluate("""() =>
            [...document.querySelectorAll('#toolbar .toolbar-button')].every(b => {
                const label = b.getAttribute('aria-label');
                if (!label || !b.querySelector('svg')) return false;
                if (b.id === 'rotate-button')
                    return label === 'Rotate' && (b.hidden && b.title === label || /^Rotate to (portrait|landscape)/.test(b.title));
                return b.title === label;
            })"""))
        check(f'{name} {model}: nothing off screen or scrolling', bar['outside'] == 0 and max(bar['scroll']) <= 0,
              (bar['outside'], bar['scroll']))
        check(f'{name} {model}: bar height (one row, two on a phone)', bar['height'] <= (80 if phone else 52),
              bar['height'])
    open_model(page, url, '15c')
    check(f'{name}: closed model list reads the number', page.text_content('#model-short') == 'HP-15C')
    check(f'{name}: open list has the full names',
          'Scientific' in ' '.join(page.locator('#model-select option').all_text_contents()) or
          len(max(page.locator('#model-select option').all_text_contents(), key=len)) > 12)
    page.select_option('#model-select', '41cx')
    page.wait_for_function("document.getElementById('model-short').textContent === 'HP-41CX'")
    check(f'{name}: model list switches calculators', True)
    open_model(page, url, '15c')

    # collapse and restore
    full = page.evaluate(BAR)['face']
    page.click('#collapse-header')
    check(f'{name}: the triangle folds the bar away',
          not page.is_visible('#toolbar') and page.is_visible('#expand-header'))
    page.wait_for_timeout(200)
    arrow = page.evaluate(ARROW)
    check(f'{name}: the restore arrow covers no display, key, switch or legend',
          arrow['display'] and arrow['covered'] == [], arrow)
    check(f'{name}: the restore arrow is fully visible and can be clicked', arrow['inside'] and arrow['reached'], arrow)
    check(f'{name}: the restore arrow lies over nothing but the corner of the case',
          not arrow['over'] or min(arrow['over']) <= 8 and min(arrow['size'][0] - 12, arrow['size'][1] - 8) <= 0.5, arrow)
    page.reload()
    page.wait_for_selector('#expand-header', state='visible')
    check(f'{name}: folded is remembered', not page.is_visible('#toolbar'))
    page.click('#expand-header')
    open_model(page, url, '15c')
    check(f'{name}: the bar comes back', page.is_visible('#toolbar'))
    page.wait_for_timeout(200)
    again = page.evaluate(BAR)['face']
    check(f'{name}: the calculator returns to its size', abs((again[2] - again[0]) - (full[2] - full[0])) < 2,
          (full, again))

    # theme
    seen = []
    for _ in range(3):
        page.click('#theme')
        seen.append((page.get_attribute('#theme', 'title'),
                     page.evaluate("getComputedStyle(document.querySelector('header')).backgroundColor")))
    check(f'{name}: theme goes Light, Dark, Auto',
          [s[0] for s in seen] == ['Theme: Light', 'Theme: Dark', 'Theme: Auto'], seen)
    check(f'{name}: light and dark differ', seen[0][1] != seen[1][1], seen)
    page.click('#theme')
    page.click('#theme')
    page.reload()
    open_model(page, url, '15c')
    check(f'{name}: the theme is remembered', page.get_attribute('#theme', 'title') == 'Theme: Dark')

    # appearance
    page.click('#appearance-button')
    faces = page.locator('#faceplate-radios label').all_inner_texts()
    check(f'{name}: faceplates by plain name', faces and faces[0].strip() == 'Adaptive', faces)
    variants = [t.strip() for t in page.locator('#variant-radios label').all_inner_texts()]
    check(f'{name}: the 15C variants', variants[:2] == ['Default', 'DM Style'], variants)
    before = page.evaluate("document.getElementById('face').toDataURL()")
    page.click('#variant-radios label:has-text("HP 15c CE")')
    page.wait_for_function("d => document.getElementById('face').toDataURL() !== d", arg=before)
    check(f'{name}: a variant radio changes the face', True)
    page.click('#variant-radios label:has-text("Default")')
    check(f'{name}: no Large Screen group on the 15C', not page.is_visible('#large-screen-group'))
    page.keyboard.press('Escape')
    check(f'{name}: Escape closes Appearance', not page.is_visible('#appearance-dialog'))

    # firmware: sleep mode off by default with Panamatik
    open_model(page, url, '25')
    page.click('#firmware-button')
    values = page.eval_on_selector_all('#firmware-select option', 'o => o.map(x => x.value)')
    page.select_option('#firmware-select', values[-1])
    page.click('#confirm-firmware')
    page.wait_for_selector('#lp-sleep-toggle', state='visible')
    check(f'{name}: Panamatik boxes are both checked',
          page.is_checked('#lp-no-sleep') and page.is_checked('#lp-guise'))
    page.select_option('#firmware-select', values[0])
    page.click('#confirm-firmware')
    page.click('#firmware-dialog .title button')

    # settings
    open_model(page, url, '41cx')
    page.click('#settings-button')
    check(f'{name}: Settings keeps the keypad available',
          page.is_visible('#side-pane #tab-settings.active') and not page.is_visible('dialog:modal'))
    for ident in ('#speed-range', '#beep-settings', '#host-clock', '#state-save', '#state-restore',
                  '#dump-import', '#dump-export', '#lod-import', '#lod-export'):
        check(f'{name}: Settings has {ident}', page.is_visible(ident))
    check(f'{name}: no New Calculator: Factory reset replaces it', page.is_hidden('#new'))
    page.fill('#speed-range', '7')
    check(f'{name}: the speed slider reaches Maximum',
          page.text_content('#speed-value') == 'Maximum' and page.input_value('#speed') == '0')
    page.fill('#speed-range', '2')
    check(f'{name}: real time and beeps',
          page.text_content('#speed-value') == '1× real time' and page.input_value('#speed') == '1' and
          page.inner_text('#beep-settings') == 'Play calculator beeps')
    with page.expect_download() as download:
        page.click('#state-save')
    check(f'{name}: Save state as downloads', download.value.suggested_filename == '41cx.nst')
    page.click('[data-panel=settings] .panel-close')
    page.focus('#settings-button')
    page.keyboard.press('Enter')
    check(f'{name}: keyboard opens Settings on the slider', page.is_visible('#tab-settings') and
          page.evaluate("document.activeElement.id === 'speed-range'"))
    page.keyboard.press('Escape')
    check(f'{name}: Escape closes Settings', page.is_hidden('#tab-settings'))

    # reset
    page.click('#reset-button')
    check(f'{name}: the 41 Reset dialog', all(page.is_visible(i) for i in ('#reset', '#factory-reset', '#hp41-new')))
    for ident, confirm in (('#reset', '#confirm-reset'), ('#factory-reset', '#confirm-new')):
        if not page.is_visible('#reset-dialog'):
            page.click('#reset-button')
        page.click(ident)
        page.click('#confirm-cancel')
        check(f'{name}: {ident} can be cancelled', page.is_visible('#reset-dialog'))
        page.click(ident)
        page.click(confirm)
        page.wait_for_selector('#reset-dialog', state='hidden')
        check(f'{name}: {ident} asks, then closes the dialog', True)
    open_model(page, url, '15c')
    page.click('#reset-button')
    check(f'{name}: no HP-41 session on the 15C', not page.is_visible('#hp41-new'))
    page.keyboard.press('Escape')

    # the resize corner: a drag keeps the proportions, Ctrl frees them, double-click fits
    if not phone:
        def size():
            box = page.locator('#face').bounding_box()
            return box['width'], box['height']

        def drag(dx, dy, ctrl=False):
            grip = page.locator('#face-resize').bounding_box()
            x, y = grip['x'] + grip['width'] / 2, grip['y'] + grip['height'] / 2
            page.mouse.move(x, y)
            if ctrl:
                page.keyboard.down('Control')
            page.mouse.down()
            page.mouse.move(x + dx, y + dy, steps=8)
            page.mouse.up()
            if ctrl:
                page.keyboard.up('Control')
            page.wait_for_timeout(300)
            return size()

        page.select_option('#zoom', '0.5')    # the corner stays on screen
        page.wait_for_timeout(300)
        w, h = size()
        kept = drag(-120, -20)
        check(f'{name}: a drag keeps the proportions', kept[0] < w and abs(kept[0] / kept[1] - w / h) < 0.02, kept)
        free = drag(0, -60, ctrl=True)
        check(f'{name}: Ctrl stretches freely', abs(free[0] / free[1] - w / h) > 0.05, free)
        page.dblclick('#face-resize')
        check(f'{name}: double-click returns to Fit', page.input_value('#zoom') == 'fit')

    # the HP-75C's HP-IL devices and key hints are under Appearance
    open_model(page, url, '75c')
    page.click('#appearance-button')
    check(f'{name}: Appearance has the 75C HP-IL devices', page.is_visible('#hp75-hpil'))
    check(f'{name}: key hints only with the Large Screen',
          page.locator('#large-screen-group #hp75-key-hints').count() == 1 and
          page.is_visible('#hp75-key-hints') == page.is_visible('#hp75-screen-row'))
    page.click('#appearance-dialog .title button')
    open_model(page, url, '15c')

    # panels
    for tab in ('library', 'keyboard', 'debugger'):
        button = f'#tabs button[data-tab="{tab}"]'
        page.click(button)
        title = page.get_attribute(button, 'aria-label')
        check(f'{name}: {tab} opens under its name',
              page.is_visible('#tab-' + tab) and page.text_content(f'.panel[data-panel="{tab}"] h2') == title and
              page.get_attribute(button, 'aria-expanded') == 'true')
        page.click(button)
        check(f'{name}: its button closes {tab}', not page.is_visible('#side-pane'))
    page.click('#tabs button[data-tab="stack"]')
    page.click('.panel:not([hidden]) .panel-close')
    check(f'{name}: Close closes the panel', not page.is_visible('#side-pane'))
    page.click('#tabs button[data-tab="stack"]')
    page.focus('#copy-display-text')
    page.keyboard.press('Escape')
    check(f'{name}: Escape closes the panel', not page.is_visible('#side-pane'))
    page.click('#tabs button[data-tab="keyboard"]')
    page.reload()
    open_model(page, url, '15c')
    check(f'{name}: the open panel is remembered', page.is_visible('#tab-keyboard'))
    page.click('.panel:not([hidden]) .panel-close')

    # several panels at once, the newest at the right, and their widths
    def shown():
        return page.evaluate("""[...document.querySelectorAll('.panel:not([hidden])')]
            .sort((a, b) => a.getBoundingClientRect().left - b.getBoundingClientRect().left ||
                  a.getBoundingClientRect().top - b.getBoundingClientRect().top).map(p => p.dataset.panel)""")

    def width(tab):
        return page.locator(f'.panel[data-panel="{tab}"]').bounding_box()['width']

    def toggle(tab):
        page.click(f'#tabs button[data-tab="{tab}"]')

    def face_width():
        return page.locator('#calc-pane').bounding_box()['width']

    page.evaluate("localStorage.removeItem('nonpareil.panels'); localStorage.removeItem('nonpareil.panel')")
    page.reload()
    open_model(page, url, '15c')
    if phone:
        for tab in ('library', 'keyboard', 'stack'):
            toggle(tab)
        check(f'{name}: panels stack, full width, newest last',
              shown() == ['library', 'keyboard', 'stack'] and all(abs(width(t) - 390) < 2 for t in shown()), shown())
        for tab in ('library', 'keyboard', 'stack'):
            toggle(tab)
    else:
        page.set_viewport_size({'width': 1600, 'height': 900})
        rem = page.evaluate('parseFloat(getComputedStyle(document.documentElement).fontSize)')
        toggle('library')
        toggle('keyboard')
        check(f'{name}: two panels, the newest at the right', shown() == ['library', 'keyboard'], shown())
        check(f'{name}: at their default widths', abs(width('library') - 26 * rem) < 2 and abs(width('keyboard') - 18 * rem) < 2,
              (width('library'), width('keyboard')))
        toggle('stack')
        check(f'{name}: three', shown() == ['library', 'keyboard', 'stack'], shown())
        toggle('debugger')
        check(f'{name}: the oldest close to keep room for the calculator',
              shown()[-1] == 'debugger' and 'library' not in shown() and face_width() >= 0.3 * 1600 - 1,
              (shown(), face_width()))
        page.reload()
        open_model(page, url, '15c')
        kept = shown()
        check(f'{name}: open panels and their order are remembered', kept[-1] == 'debugger' and len(kept) > 1, kept)
        for tab in kept:
            page.click(f'.panel[data-panel="{tab}"] .panel-close')
        check(f'{name}: each Close closes its own', shown() == [] and not page.is_visible('#side-pane'))

        toggle('keyboard')
        grip = page.locator('.panel[data-panel="keyboard"] .panel-grip')
        box = grip.bounding_box()
        x, y = box['x'] + box['width'] / 2, box['y'] + 200
        before = width('keyboard')
        page.mouse.move(x, y)
        page.mouse.down()
        page.mouse.move(x - 150, y, steps=6)
        page.mouse.up()
        check(f'{name}: dragging the edge widens a panel', abs(width('keyboard') - before - 150) <= 2,
              width('keyboard'))
        grip.focus()
        page.keyboard.press('ArrowRight')
        check(f'{name}: arrow keys step 16 px', abs(width('keyboard') - before - 134) <= 2, width('keyboard'))
        page.reload()
        open_model(page, url, '15c')
        check(f'{name}: the width is remembered', abs(width('keyboard') - before - 134) <= 2, width('keyboard'))
        grip.dblclick()
        check(f'{name}: double-click restores the width', abs(width('keyboard') - before) <= 2, width('keyboard'))
        page.mouse.move(x, y)
        box = grip.bounding_box()
        page.mouse.move(box['x'] + 3, box['y'] + 200)
        page.mouse.down()
        page.mouse.move(box['x'] + 200, box['y'] + 200, steps=4)    # stays inside the window
        page.mouse.up()
        check(f'{name}: no narrower than 16rem', abs(width('keyboard') - 16 * rem) <= 2, width('keyboard'))
        grip.dblclick()

        # a panel the model lacks closes and stays closed
        open_model(page, url, '41cx')
        toggle('modules')
        open_model(page, url, '15c')
        check(f'{name}: the 15C has no Modules panel', shown() == ['keyboard'], shown())
        open_model(page, url, '41cx')
        check(f'{name}: it stays closed on the 41', shown() == ['keyboard'], shown())
        page.keyboard.press('Escape')
        for tab in shown():
            page.click(f'.panel[data-panel="{tab}"] .panel-close')
        open_model(page, url, '15c')

        # default widths: no panel scrolls sideways, also on a smaller window
        page.set_viewport_size({'width': 1280, 'height': 800})
        for model in ('15c', '41cx', '97'):
            open_model(page, url, model)
            tabs = page.evaluate("""[...document.querySelectorAll('#tabs button[data-tab]')]
                .filter(b => !b.hidden && b.style.display !== 'none').map(b => b.dataset.tab)""")
            for tab in tabs:
                toggle(tab)
                page.wait_for_timeout(250)
                over = page.evaluate(f"""(() => {{ const t = document.getElementById('tab-{tab}');
                    return t.scrollWidth - t.clientWidth; }})()""")
                check(f'{name}: {model} {tab} does not scroll sideways', over <= 1, over)
                page.screenshot(path=str(OUTPUT / f'panel-{model}-{tab}-{name.split()[0]}.png'))
                page.click(f'.panel[data-panel="{tab}"] .panel-close')
        open_model(page, url, '15c')

    # the HP-41's ports carry their own buttons
    open_model(page, url, '41cx')
    page.click('#tabs button[data-tab="modules"]')
    page.select_option('#module-select', '82143a.mod')
    page.click('#module-load')
    if page.is_visible('#confirm-module'):
        page.click('#confirm-module')
    page.wait_for_selector('.port-row[data-port] .port-unplug')
    row = page.locator('.port-row[data-port]').first
    port = int(row.get_attribute('data-port'))
    check(f'{name}: an installed module has up, down and Unplug on its line',
          all(row.locator(c).is_visible() for c in ('.port-up', '.port-down', '.port-unplug')) and
          page.locator('.port-row .port-unplug').count() == page.locator('.port-row[data-port]').count())
    check(f'{name}: the old buttons are gone', page.is_hidden('#module-remove') and page.is_hidden('#module-up'))
    row.locator('.port-down' if port < 4 else '.port-up').click()
    page.click('#confirm-module')
    moved = port + 1 if port < 4 else port - 1
    page.wait_for_selector(f'.port-row[data-port="{moved}"]')
    check(f'{name}: the arrow moves it', True)
    page.locator(f'.port-row[data-port="{moved}"] .port-unplug').click()
    page.click('#confirm-module')
    page.wait_for_selector(f'.port-row[data-port="{moved}"]', state='detached')
    check(f'{name}: Unplug removes it', True)
    page.click('.panel[data-panel="modules"] .panel-close')
    if not phone:
        check_wand(page, url, OUTPUT)
        check(f'{name}: Wand scans with the module and closes on removal', True)
    open_model(page, url, '15c')

    # messages at the top
    page.click('#tabs button[data-tab="stack"]')
    page.click('#copy-display-text')
    page.wait_for_function("document.getElementById('status').textContent.length > 0")
    box = page.locator('#status').bounding_box()
    # Scrolled controls can have negative coordinates. They are clipped to the workspace.
    visible_top = page.locator('#workspace').bounding_box()['y']
    check(f'{name}: a message has its own row above the tools and keys',
          box['y'] < 8 and box['y'] + box['height'] <= visible_top + 0.5 and
          page.locator('#status').evaluate("""s => {
              const r = s.getBoundingClientRect();
              return document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2) === s;
          }"""), box)
    page.wait_for_function("document.getElementById('status').textContent === ''", timeout=12000)
    check(f'{name}: and leaves again', True)

    # pause lives in the debugger, and shows on its button
    page.click('#tabs button[data-tab="debugger"]')
    page.click('#pause')
    check(f'{name}: paused is marked on the debugger button',
          page.get_attribute('#tabs button[data-tab="debugger"]', 'title') == 'Internal debugger (paused)')
    page.click('#pause')
    check(f'{name}: and cleared on resume',
          page.get_attribute('#tabs button[data-tab="debugger"]', 'title') == 'Internal debugger')
    page.click('.panel:not([hidden]) .panel-close')

    check(f'{name}: at a server\'s root there is no site name', not page.is_visible('#home-link'))
    folder = 'nonpareil-web-0.1-fresh2'
    with tempfile.TemporaryDirectory() as parent:
        (Path(parent) / folder).symlink_to(BUILD)
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0))
            port = s.getsockname()[1]
        server = subprocess.Popen([sys.executable, '-m', 'http.server', str(port), '--bind', '127.0.0.1',
                                   '--directory', parent], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        page.wait_for_timeout(1000)
        open_model(page, f'http://127.0.0.1:{port}/{folder}', '41cx')
        page.evaluate("document.querySelectorAll('.panel:not([hidden]) .panel-close').forEach(b => b.click())")
    link = page.locator('#home-link')
    check(f'{name}: the name is the folder, linking up one level', link.is_visible() and link.text_content() == folder
          and link.get_attribute('href') == '../', link.text_content())
    bar = page.evaluate(BAR)
    check(f'{name}: a long folder name keeps the bar in bounds', bar['outside'] == 0 and max(bar['scroll']) <= 0 and
          bar['height'] <= (80 if phone else 52), bar)
    server.terminate()
    server.wait()
    open_model(page, url, '15c')

    # Expand key hit areas: on unless turned off; a press between two keys then reaches one
    def gap():
        return page.evaluate("""() => { const m = window.nonpareilTest.module(), c = document.getElementById('face');
          m._npw_set_key_gutters(1);
          for (let y = Math.round(c.height * .55); y < c.height * .95; y += 3)
            for (let x = Math.round(c.width * .1); x < c.width * .9; x++)
              if (m._npw_key_at(x - 1, y) && !m._npw_key_at(x, y) && m._npw_control_at(x, y)) return [x + 1, y];
          return null; }""")

    def owners_at(point):
        box = page.locator('#face').bounding_box()
        width, height = page.locator('#face').evaluate('c => [c.width, c.height]')
        page.mouse.move(box['x'] + point[0] * box['width'] / width, box['y'] + point[1] * box['height'] / height)
        page.mouse.down()
        page.wait_for_timeout(80)
        held = page.evaluate('window.nonpareilTest.module()._npw_input_owners()')
        page.mouse.up()
        page.wait_for_timeout(150)
        return held

    def expand(on):
        page.click('#settings-button')
        page.set_checked('#expand-keys', on)
        page.click('[data-panel=settings] .panel-close')

    page.click('#settings-button')
    check(f'{name}: Expand key hit areas is on by default', page.is_checked('#expand-keys') and
          'Expand key hit areas' in page.locator('#tab-settings').inner_text())
    page.click('[data-panel=settings] .panel-close')
    point = gap()
    check(f'{name}: there is a gap between keys to try', point is not None)
    check(f'{name}: on, a press just outside a key holds it', owners_at(point) == 1)
    expand(False)
    check(f'{name}: off, the same press does nothing', owners_at(point) == 0)
    page.reload()
    open_model(page, url, '15c')
    check(f'{name}: off is remembered', owners_at(point) == 0 and not page.evaluate(
        "document.getElementById('expand-keys').checked"))
    expand(True)
    check(f'{name}: and on again works at once', owners_at(point) == 1)

    check(f'{name}: the overlay tooltip fits every model', '41' not in page.get_attribute('#overlay-button', 'title'))

    # the keyboard panel: names on the keys shown unless turned off, on their own line first
    page.click('#tabs button[data-tab="keyboard"]')
    # The page scrolls to the opened panel two frames later: measure both at once, when it has stood still for ten.
    box, scheme = page.evaluate('''async () => {
        const boxes = () => ['keymap-labels-label', 'keymap-scheme'].map(id => {
            const r = document.getElementById(id).getBoundingClientRect();
            return {x: r.x, y: r.y, width: r.width, height: r.height};
        });
        let last = boxes();
        for (let still = 0; still < 10;) {
            await new Promise(requestAnimationFrame);
            const now = boxes();
            still = JSON.stringify(now) === JSON.stringify(last) ? still + 1 : 0;
            last = now;
        }
        return last;
    }''')
    check(f'{name}: Show keyboard mappings is checked, above the map list',
          page.is_checked('#keymap-labels') and box['y'] + box['height'] <= scheme['y'] + 1, (box, scheme))
    check(f'{name}: Keyboard Labels and Back Label', page.get_attribute('#tabs button[data-tab="keyboard"]',
          'title') == 'Keyboard labels' and page.get_attribute('#tabs button[data-tab="back"]', 'title') == 'Back label')
    named = lambda: page.evaluate('!!window.nonpareilTest.module()._npw_keymap_labels()')
    check(f'{name}: the keys carry names while the panel is open', named())
    page.uncheck('#keymap-labels')
    check(f'{name}: unchecked hides them with the panel open', not named())
    page.check('#keymap-labels')
    page.click('.panel[data-panel="keyboard"] .panel-close')
    check(f'{name}: closing the panel turns them off', not named())
    page.reload()
    open_model(page, url, '15c')
    check(f'{name}: and a fresh visit has none', not named())
    page.click('#tabs button[data-tab="keyboard"]')
    check(f'{name}: opening it brings them back', named())
    page.click('#tabs button[data-tab="keyboard"]')
    check(f'{name}: and its button takes them away', not named())

    # a map list only where the two maps differ
    for model, two in (('41cx', False), ('01', False), ('15c', True)):
        open_model(page, url, model)
        if not page.is_visible('#tab-keyboard'):
            page.click('#tabs button[data-tab="keyboard"]')
        check(f'{name} {model}: the map list', page.is_visible('#keymap-scheme') == two)
    page.click('.panel[data-panel="keyboard"] .panel-close')

    # no panel repeats its title
    repeated = page.evaluate("""() => [...document.querySelectorAll('#side-pane .panel')].flatMap(panel => {
      const title = panel.querySelector('h2').textContent.toLowerCase();
      return [...panel.querySelectorAll('.tab :is(h2, h3)')].map(h => h.textContent.toLowerCase())
        .filter(text => text === title);
    })""")
    check(f'{name}: no panel repeats its title', repeated == [], repeated)

    # the file buttons end Stack and Registers, at its foot
    page.click('#tabs button[data-tab="stack"]')
    foot, pane = page.locator('#stack-files').bounding_box(), page.locator('#tab-stack').bounding_box()
    check(f'{name}: copy and paste end the stack panel', page.is_visible('#paste-button') and
          page.locator('#tab-stack #paste-button').count() == 1 and
          (phone or abs(pane['y'] + pane['height'] - foot['y'] - foot['height']) < 20), (foot, pane))
    page.click('.panel[data-panel="stack"] .panel-close')

    # the 41 offers the card library only with a card reader plugged in
    open_model(page, url, '41cx')
    cards = page.locator('#tabs button[data-tab="cards"]')
    check(f'{name}: no card library without the reader', not cards.is_visible())
    page.click('#tabs button[data-tab="modules"]')
    page.select_option('#module-select', 'CARD-RDR.MOD')
    page.select_option('#module-port', '4')
    page.click('#module-load')
    cards.wait_for(timeout=10000)
    page.click('#tabs button[data-tab="cards"]')
    check(f'{name}: the reader brings the card library', page.is_visible('#library-list'))
    zips, pane = page.locator('#library-files').bounding_box(), page.locator('#tab-cards').bounding_box()
    check(f'{name}: library ZIP buttons end the panel', phone or zips['y'] + zips['height'] >= pane['y'] + pane['height'] - 20,
          (zips, pane))
    rows = [page.locator(s).bounding_box()['y'] for s in
            ('label.line:has(#library-all-models)', 'label.line:has(#library-pac)', 'label.line:has(#library-search)')]
    check(f'{name}: all models, pac and search each on a line', rows[0] < rows[1] < rows[2], rows)
    page.locator('#module-ports .port-row[data-port="4"] .port-unplug').click()
    page.click('#confirm-module')
    cards.wait_for(state='hidden', timeout=10000)
    check(f'{name}: unplugging takes it away, open panel too', not page.is_visible('#tab-cards'))
    page.click('.panel[data-panel="modules"] .panel-close')

    # the printer's two options share a line under the buttons, and the paper casts its shadow below
    open_model(page, url, '97')
    page.click('#tabs button[data-tab="printer"]')
    blue, font = (page.locator(f'#paper-checks label:has({s})').bounding_box() for s in ('#blue-print-color', '#paper-font'))
    check(f'{name}: printer options together', blue and font and (phone or abs(blue['y'] - font['y']) < 4), (blue, font))
    shadow = page.evaluate("getComputedStyle(document.getElementById('paper-shadow')).boxShadow")
    check(f'{name}: a drop shadow under the paper', 'inset' not in shadow and shadow != 'none', shadow)
    page.click('.panel[data-panel="printer"] .panel-close')
    open_model(page, url, '15c')

    # a fitted calculator never brings up a scrollbar, at any width
    if not phone:
        bad = []
        for model in ('15c', '67'):
            open_model(page, url, model)
            page.evaluate("document.querySelectorAll('.panel:not([hidden]) .panel-close').forEach(b => b.click())")
            page.select_option('#zoom', 'fit')
            for height in (600, 800):
                for width in range(330, 620):
                    page.set_viewport_size({'width': width, 'height': height})
                    over = page.evaluate("""async () => {
                      for (let i = 0; i < 3; i++) await new Promise(requestAnimationFrame);
                      const a = document.getElementById('calc-pane'), d = document.documentElement;
                      const pane = a.getBoundingClientRect(), face = document.getElementById('face').getBoundingClientRect();
                      return [pane.left - face.left, pane.top - face.top, face.right - pane.right, face.bottom - pane.bottom,
                              d.scrollWidth - innerWidth, d.scrollHeight - innerHeight, getComputedStyle(a).overflowY]; }""")
                    if max(over[:6]) > 0.5 or over[6] != 'hidden':
                        bad.append((model, width, height, over))
        check(f'{name}: fitted, nothing scrolls, 1 px at a time', not bad, bad[:5])
        page.set_viewport_size({'width': 1280, 'height': 800})
        open_model(page, url, '15c')

        # larger than its area, the calculator scrolls to every edge
        page.set_viewport_size({'width': 900, 'height': 600})
        page.select_option('#zoom', '3')
        page.wait_for_timeout(300)
        left = page.evaluate("""() => { const a = document.getElementById('calc-pane'); a.scrollLeft = 0; a.scrollTop = 0;
          const p = a.getBoundingClientRect(), f = document.getElementById('face').getBoundingClientRect();
          return [f.left - p.left, f.top - p.top, f.width - a.clientWidth]; }""")
        check(f'{name}: zoomed past its area, the left and top edges are reachable',
              left[2] > 0 and left[0] >= -0.5 and left[1] >= -0.5, left)
        page.select_option('#zoom', 'fit')
        page.set_viewport_size({'width': 1280, 'height': 800})

        # a size below the smallest preset is still named
        page.select_option('#zoom', 'fit')
        handle = page.locator('#face-resize').bounding_box()
        face = page.locator('#face').bounding_box()
        page.mouse.move(handle['x'] + 9, handle['y'] + 9)
        page.mouse.down()
        page.mouse.move(handle['x'] + 9 - face['width'] * 0.65, handle['y'] + 9 - face['height'] * 0.65, steps=8)
        page.mouse.up()
        shown = page.evaluate("(s => s.options[s.selectedIndex].textContent)(document.getElementById('zoom'))")
        check(f'{name}: the zoom list shows a size below 0.5x', shown.startswith('0.') and float(shown[:-1]) < 0.5, shown)

        # a plain drag after a Ctrl stretch goes back to the calculator's own proportions
        def drag(dx, dy, ctrl=False):
            box = page.locator('#face-resize').bounding_box()
            x, y = box['x'] + 9, box['y'] + 9
            if ctrl:
                page.keyboard.down('Control')
            page.mouse.move(x, y)
            page.mouse.down()
            page.mouse.move(x + dx, y + dy, steps=6)
            page.mouse.up()
            if ctrl:
                page.keyboard.up('Control')
            page.wait_for_timeout(200)

        def shape():
            b = page.locator('#face').bounding_box()
            own = page.evaluate("""(m => m._npw_design_width() / m._npw_design_height())(window.nonpareilTest.module())""")
            return b['width'] / b['height'], own

        for dx, dy, what in ((120, -90, 'wider'), (-380, 260, 'so far that it turns upright')):
            page.select_option('#zoom', '0.5')
            drag(dx, dy, ctrl=True)
            stretched, own = shape()
            check(f'{name}: Ctrl stretches freely, {what}', abs(stretched / own - 1) > 0.05, (stretched, own))
            drag(40, 30)
            after, own = shape()
            check(f'{name}: a plain drag then has its own proportions, {what}', abs(after / own - 1) < 0.01, (after, own))
        page.select_option('#zoom', 'fit')

    # Help
    page.click('#docs-button')
    check(f'{name}: Help lists documentation and About',
          page.is_visible('#docs-menu button:has-text("About")') and
          page.locator('#docs-menu button').count() > 1)
    page.keyboard.press('Escape')


CASE = """() => {
  const names = /Keyboard Labels|Back Label|Stack and Registers|Nut RAM Editor|Program Debugger|Program Memory|Program Library|Card Library|Internal Debugger|Large Screen|Expansion Pod|Nonpareil|New Calculator|DM Style|Text Formatter/g;
  const words = /^(HP\\b.*|PC|RAM|ROM|ALPHA|X-Mem|DM41|V41|LOD|PNG|HP-IL|Panamatik|Caps|Lock|Shift|Ctrl|Tab|Period|Esc|LZ4|JavaScript|WebAssembly)$/;
  const bad = [];
  for (const e of document.querySelectorAll('button, label, summary, legend, h3, h4, th, output')) {
    /* overlays, manuals, modules and fonts go by their own names */
    if (e.closest('#overlay-menu, #docs-menu, #module-browser-rows, #hp41-font-radios')) continue;
    const own = [...e.childNodes].filter(n => n.nodeType === 3).map(n => n.textContent).join(' ')
      .replace(names, 'x').trim().split(/\\s+/).slice(1);
    if (own.some(w => /^[A-Z][a-z]/.test(w) && !words.test(w))) bad.push(e.textContent.trim().slice(0, 60));
  }
  return bad;
}"""
FILL = """([tab, list]) => {
  const t = document.getElementById(tab), l = t.querySelector(list);
  const end = Math.max(...[...t.querySelectorAll('*')].filter(c => c.offsetParent && c.getClientRects().length)
    .map(c => Math.min(c.getBoundingClientRect().bottom, t.getBoundingClientRect().bottom)));
  /* blank space under the panel's last element, and any scrolling of the panel itself */
  return [Math.round(t.getBoundingClientRect().bottom - end + t.scrollHeight - t.clientHeight), Math.round(l.clientHeight)];
}"""


def lists_and_labels(check, page, url, name):
    """Sentence case, lists that fill their panel, the HP-10's labels."""
    size = page.viewport_size
    for model in ('15c', '41cx', '97', '75c'):
        open_model(page, url, model)
        page.wait_for_timeout(200)
        bad = page.evaluate(CASE)
        check(f'{name} {model}: sentence case', not bad, bad)
    if size['width'] >= 720:
        page.set_viewport_size({'width': size['width'], 'height': 1300})
        for model, button, tab, part in (('41cx', 'stack', 'tab-stack', '#storage-values'),
                                         ('15c', 'programs', 'tab-programs', '#progmem-table'),
                                         ('15c', 'program-debugger', 'tab-program-debugger', '.execution-list')):
            open_model(page, url, model)
            page.click(f'button[data-tab="{button}"]')
            page.wait_for_timeout(500)
            gap, height = page.evaluate(FILL, [tab, part])
            check(f'{name}: the {button} list takes the panel height', gap <= 40 and height >= 400, (gap, height))
            if button == 'program-debugger':
                check(f'{name}: no register dump under the Program Debugger',
                      page.locator('#tab-program-debugger .execution-stack').count() == 0)
            page.click(f'.panel[data-panel="{button}"] .panel-close')
        page.set_viewport_size(size)
    open_model(page, url, '10')
    page.click('button[data-tab="stack"]')
    page.wait_for_selector('#stack-levels label')
    cut = page.evaluate("""() => [...document.querySelectorAll('#stack-levels label')].filter(l => {
        const r = document.createRange(); r.selectNodeContents(l.firstChild);
        const boxes = r.getClientRects(), field = l.querySelector('input').getBoundingClientRect();
        return boxes.length !== 1 || boxes[0].right > field.left;
      }).map(l => l.firstChild.textContent)""")
    names = page.locator('#stack-levels label').all_text_contents()
    check(f'{name}: the HP-10 labels are whole', not cut and any('Accumulator' in n for n in names), (cut, names))
    page.click('.panel[data-panel="stack"] .panel-close')


def finish_items(check, page, url, name):
    """Dialogs keep the keys; settings appear at once; no browser boxes; the panels' small points."""
    boxes = []
    page.on('dialog', lambda d: (boxes.append(d.message), d.dismiss()))
    page.evaluate('localStorage.clear()')

    open_model(page, url, '75c')
    page.click('#appearance-button')
    page.get_by_label('Large Screen', exact=True).check()
    page.wait_for_selector('#hp75-screen-grid', state='visible', timeout=15000)
    check(f'{name}: Large Screen settings show as soon as it is chosen', page.is_visible('#hp75-key-hints'))
    check(f'{name}: the choice keeps the focus in the dialog',
          page.evaluate("!!document.activeElement.closest('#appearance-dialog')"))
    check(f'{name}: choosing a face is not announced', 'Skin' not in page.text_content('#status'))
    page.evaluate('document.activeElement.blur()')
    page.keyboard.press('Escape')
    page.wait_for_timeout(300)
    check(f'{name}: Escape closes the dialog even with nothing focused',
          not page.evaluate("document.getElementById('appearance-dialog').open"))
    page.click('#appearance-button')
    page.get_by_label('Default', exact=True).check()
    page.keyboard.press('Escape')

    open_model(page, url, '15c')
    page.click('#firmware-button')
    before = page.input_value('#firmware-select')
    other = page.eval_on_selector_all('#firmware-select option', 'o => o.map(x => x.value)')[-1]
    page.select_option('#firmware-select', other)
    page.wait_for_selector('#confirm-dialog[open]')
    page.click('#confirm-cancel')
    check(f'{name}: firmware asks in the page, Cancel keeps it', page.input_value('#firmware-select') == before)
    page.select_option('#firmware-select', other)
    page.click('#confirm-firmware')
    page.wait_for_function('v => document.getElementById("firmware-select").value === v', arg=other)
    check(f'{name}: firmware switches on Switch', True)
    # The close event of an answered question comes a frame later, when the next question may be open already.
    page.select_option('#firmware-select', before)
    page.wait_for_selector('#confirm-dialog[open]')
    late = page.evaluate('''async value => {
        const dialog = document.getElementById('confirm-dialog'), select = document.getElementById('firmware-select');
        const closed = new Promise(resolve => dialog.addEventListener('close', () => resolve(dialog.open), {once: true}));
        document.getElementById('confirm-cancel').click();
        for (let i = 0; i < 50; i++) await null;   // the page takes the answer; no frame yet
        select.value = value;
        select.dispatchEvent(new Event('change'));
        return closed;
    }''', before)
    check(f'{name}: the first question closes when the second is open', late)
    page.click('#confirm-firmware')
    page.wait_for_function('v => document.getElementById("firmware-select").value === v', arg=before)
    check(f'{name}: and does not answer it', True)
    page.click('#firmware-dialog .title button')

    page.click('#appearance-button')
    check(f'{name}: a Compact box where there is a compact view', page.is_visible('#compact-label'))
    page.get_by_label('Bitmap', exact=True).check()
    page.wait_for_function('() => !nonpareilTest.module()._npw_adaptive()')
    page.wait_for_timeout(300)
    check(f'{name}: no Compact box where there is no compact view', not page.is_visible('#compact-label'))
    page.get_by_label('Adaptive', exact=True).check()
    page.wait_for_function('() => nonpareilTest.module()._npw_adaptive()')
    page.keyboard.press('Escape')

    open_model(page, url, '15c')
    page.click('button[data-tab="keyboard"]')
    text = page.text_content('.panel[data-panel="keyboard"]')
    check(f'{name}: Keyboard Labels names the Map and no Settings', 'Map' in text and 'in Settings' not in text, text[:200])
    page.click('.panel[data-panel="keyboard"] .panel-close')

    page.click('button[data-tab="back"]')
    page.wait_for_selector('#tab-back-scroll canvas')
    page.wait_for_timeout(500)
    panel, label = (page.locator(s).bounding_box()['width']
                    for s in ('.panel[data-panel="back"]', '#tab-back-scroll canvas'))
    if page.viewport_size['width'] >= 720:
        check(f'{name}: the Back Label panel fits its drawing', panel - label <= 60 or panel <= 20 * 16 + 1,
              (panel, label))
    page.click('.panel[data-panel="back"] .panel-close')

    open_model(page, url, '41cx')
    page.click('button[data-tab="modules"]')
    check(f'{name}: no empty message box', not page.is_visible('#files-out'))
    page.click('.panel[data-panel="modules"] .panel-close')
    check(f'{name}: no browser boxes', not boxes, boxes)


def main():
    global OUTPUT
    args = arguments(__doc__, output=OUTPUT)
    OUTPUT = args.output
    OUTPUT.mkdir(parents=True, exist_ok=True)
    check, missing = Checks(), False
    with served(args.url) as url, sync_playwright() as p:
        for engine in (p.chromium, p.firefox):
            if engine is p.firefox and not Path(engine.executable_path).exists():
                print('  SKIP firefox: not installed (python3 -m playwright install firefox)', flush=True)
                missing = True
                continue
            for phone, size in ((False, {'width': 1280, 'height': 800}), (True, {'width': 390, 'height': 844})):
                name = f'{engine.name} {"phone" if phone else "desktop"}'
                browser = engine.launch()
                context = browser.new_context(viewport=size, accept_downloads=True)
                page = context.new_page()
                errors = []
                page.on('pageerror', lambda e: errors.append(str(e)))
                try:
                    run(check, page, url, name, phone)
                    finish_items(check, page, url, name)
                    lists_and_labels(check, page, url, name)
                    if phone:
                        folded_fit(check, browser.new_page(), url, engine.name, OUTPUT)
                        on_top(browser, url)
                        check(f'{name}: On top keeps the calculator and open Settings panel', True)
                except Exception as error:  # report it and go on to the next browser
                    import traceback; traceback.print_exc()
                    page.screenshot(path=str(args.output / (name.replace(' ', '-') + '.png')))
                    check(f'{name}: ran to the end', False, str(error)[:500])
                check(f'{name}: no page errors', not errors, errors[:3])
                browser.close()
    return check.finish() or (77 if missing else 0)


if __name__ == '__main__':
    sys.exit(main())
