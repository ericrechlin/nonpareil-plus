#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The page's layout in a real
Chromium page.

456 the 0.5x and 0.75x zoom presets, on every model;
22 model menu shows the product family (Spice, not Woodstock);
23 tool panel collapsed by default, opened by a tab, remembered per viewer;
24 arbitrary scale through the resize handle, with correct hit-testing;
25 printer paper never scrolls horizontally and scrolls vertically only
   past the printer tab's height;
299 the Printer tab right after the Back Label tab, its place and the
   others' order stable as an HP-41's printer is attached and detached.

    python3 tools/test_web_layout.py [--url http://127.0.0.1:8765]
"""
import argparse
import json
import re
import subprocess
import sys
import time
import urllib.request
from pathlib import Path
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build' / 'wasm'
PASSES, FAILURES = [], []


def check(name, condition, detail=''):
    (PASSES if condition else FAILURES).append((name, detail))
    print(('  PASS ' if condition else '  FAIL ') + name +
          ('' if condition else ': ' + str(detail)))
    return bool(condition)


def fetch(url):
    with urllib.request.urlopen(url, timeout=30) as response:
        return response.read()


def button_box(base, model, button):
    """A key's rectangle in the first adaptive face's units, and the face's
    size (adaptive KMLs have no button lines)."""
    folder = f'{base}/faceplates/{model}-adaptive'
    kml = fetch(f'{folder}/{model}.kml').decode('latin-1')
    text = fetch(f'{folder}/' + re.search(r'face\s+"([^"]+)"', kml).group(1)).decode('utf-8')
    W, H = map(int, re.search(r'^size\s+(\d+)\s+(\d+)', text, re.M).groups())
    # Key rectangles may have fractional coordinates.
    key = re.search(rf'^key\s+{button}\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)', text, re.M)
    return (*map(float, key.groups()), W, H)


def ready(page):
    page.wait_for_function(
        'window.nonpareilTest && window.nonpareilTest.currentModel',
        timeout=90000)


def open_model(page, model, skin=None):
    page.evaluate('([model, skin]) => window.nonpareilTest.openModel(model, skin ?? undefined)',
                  [model, skin])
    page.wait_for_function(
        '([model, skin]) => window.nonpareilTest.currentModel === model && '
        '(skin === null || window.nonpareilTest.currentSkin === skin)',
        arg=[model, skin], timeout=90000)
    page.wait_for_timeout(300)


def display(page):
    return page.evaluate(
        'window.nonpareilTest.module().UTF8ToString('
        'window.nonpareilTest.module()._npw_display_text())')


def settled(page, pattern, timeout=8.0):
    deadline = time.monotonic() + timeout
    text = ''
    while time.monotonic() < deadline:
        text = display(page)
        if re.search(pattern, text):
            return True, text
        page.wait_for_timeout(150)
    return False, text


def test_family_labels(page, base):
    print('22: model menu families')
    manifest = json.loads(fetch(base + '/models.json'))
    labels = page.evaluate("""() => Object.fromEntries(
      [...document.querySelectorAll('#model-select option')]
        .map(o => [o.value, o.textContent]))""")
    # The label is the catalog title (the id for older assets)
    # followed by the product family.
    name = {m['id']: 'HP-' + (m.get('title') or m['id']) for m in manifest['models']}
    spice = [m['id'] for m in manifest['models'] if m.get('platform') == 'Spice']
    check('spice-models-present', len(spice) >= 8, spice)
    check('spice-labelled-spice',
          all(labels.get(m) == f'{name[m]} (Spice)' for m in spice),
          {m: labels.get(m) for m in spice})
    check('no-spice-labelled-woodstock',
          not any('Woodstock' in labels.get(m, '') for m in spice))
    expected = {'21': 'Woodstock', '25c': 'Woodstock', '97': 'Topcat',
                '15c': 'Voyager', '41cv': 'Coconut', '35': 'Classic',
                '01': 'Cricket'}
    check('other-families',
          all(labels.get(m) == f'{name[m]} ({f})' for m, f in expected.items()),
          {m: labels.get(m) for m in expected})
    mismatched = [m['id'] for m in manifest['models']
                  if labels.get(m['id']) != name[m['id']] + ' (' +
                  m['platform'][:1].upper() + m['platform'][1:] + ')']
    check('every-label-is-platform', not mismatched, mismatched)
    check('friendly-names', labels.get('01') == 'HP-01 Calculator Watch (Cricket)' and
          '15c-192' not in labels and '16c-extended' not in labels,   # the extended memories are firmware now
          {m: labels.get(m) for m in ('01', '15c-192', '16c-extended')})


def test_panel(browser, base):
    print('23: collapsible tool panel')
    context = browser.new_context(viewport={'width': 1400, 'height': 1000})
    page = context.new_page()
    page.goto(base + '/index.html')
    ready(page)
    state = lambda: page.evaluate("""() => ({
      collapsed: document.getElementById('side-pane').classList.contains('collapsed'),
      expanded: document.querySelector('#tabs button[data-tab="keyboard"]').getAttribute('aria-expanded'),
      debugger: getComputedStyle(document.getElementById('tab-debugger')).display,
      keyboard: getComputedStyle(document.getElementById('tab-keyboard')).display,
      tabs: getComputedStyle(document.getElementById('tabs')).display,
      height: document.getElementById('side-pane').getBoundingClientRect().height})""")
    s = state()
    check('collapsed-by-default', s['collapsed'] and s['debugger'] == 'none' and s['tabs'] != 'none', s)
    page.click('#tabs button[data-tab="keyboard"]')   # any tab but the debugger (the Memory tab is retired)
    s = state()
    check('tab-opens-panel',
          not s['collapsed'] and
          s['keyboard'] != 'none' and s['debugger'] == 'none', s)
    page.reload()
    ready(page)
    s = state()
    check('open-remembered', not s['collapsed'], s)
    page.click('.panel:not([hidden]) .panel-close')
    s = state()
    check('toggle-collapses', s['collapsed'] and s['height'] == 0, s)
    page.reload()
    ready(page)
    check('collapsed-remembered', state()['collapsed'])
    page.focus('#tabs button[data-tab="keyboard"]')  # keyboard users open it from the top bar
    page.keyboard.press('Enter')
    check('keyboard-toggle', not state()['collapsed'])
    # Programmatic tab changes never open it: the page leaves a tab the next
    # model does not have (the Printer tab, on the 97 and not the 15C; the
    # HP-41 ALPHA tab this used was removed in 0.16).
    page.click('.panel:not([hidden]) .panel-close')
    open_model(page, '97')
    page.evaluate("document.querySelector('[data-tab=\"printer\"]').click()")
    open_model(page, '15c')
    s = state()
    check('model-switch-keeps-collapsed', s['collapsed'], s)
    context.close()
    # Storage denied: still collapsed by default and still usable.
    context = browser.new_context(viewport={'width': 1400, 'height': 1000})
    context.add_init_script("""
      Object.defineProperty(window, 'localStorage', { get() {
        throw new DOMException('denied', 'SecurityError'); } });""")
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(base + '/index.html')
    ready(page)
    page.click('#tabs button[data-tab="stack"]')
    s = page.evaluate("""() => ({
      collapsed: document.getElementById('side-pane').classList.contains('collapsed'),
      files: getComputedStyle(document.getElementById('tab-stack')).display})""")
    check('storage-denied-panel', not s['collapsed'] and s['files'] != 'none'
          and not errors, (s, errors))
    context.close()


def click_keys(page, base, model, buttons):
    natural = page.evaluate("""() => ({w: document.getElementById('face').width,
      h: document.getElementById('face').height})""")
    for button in buttons:
        x, y, w, h, W, H = button_box(base, model, button)
        box = page.locator('#face').bounding_box()
        sx = box['width'] / W
        sy = box['height'] / H
        # Aim near the key's corner area (25% in) so a scale error of a few
        # percent would miss: the centre would tolerate it.
        page.mouse.click(box['x'] + (x + w * 0.3) * sx,
                         box['y'] + (y + h * 0.3) * sy)
        page.wait_for_timeout(220)


def test_scale(browser, base):
    print('24: arbitrary scale with resize handle')
    # Wide enough for the handle of the 2x and 3x faces (the 15C's design is 1289 pixels wide).
    context = browser.new_context(viewport={'width': 4400, 'height': 2800})
    page = context.new_page()
    page.goto(base + '/index.html')
    ready(page)
    open_model(page, '15c', 'adaptive')
    # The adaptive canvas is drawn at device pixels (2x its CSS size), so the
    # natural size is the face's design size, not the canvas's.
    def design():
        page.wait_for_function('window.nonpareilTest.module()._npw_design_width() > 0')
        w, h = page.evaluate('[window.nonpareilTest.module()._npw_design_width(), window.nonpareilTest.module()._npw_design_height()]')
        return {'w': w, 'h': h}   # the face on show (a portrait or a landscape one)
    natural = design()
    box = page.locator('#face').bounding_box()
    across = page.evaluate("document.getElementById('calc-pane').clientWidth - "
                           "0.014 * Math.min(innerWidth, innerHeight)")
    check('default-fit', page.input_value('#zoom') == 'fit' and abs(box['width'] - across) < 1.5, (box, across))
    page.select_option('#zoom', '2')
    box = page.locator('#face').bounding_box()
    check('preset-2x', abs(box['width'] - 2 * natural['w']) < 1.5, box)
    handle = page.locator('#face-resize').bounding_box()
    hx, hy = handle['x'] + handle['width'] / 2, handle['y'] + handle['height'] / 2
    page.mouse.move(hx, hy)
    page.keyboard.down('Control')    # Ctrl: any proportions
    page.mouse.down()
    page.mouse.move(hx - 0.63 * natural['w'], hy - 10, steps=8)
    page.mouse.up()
    page.keyboard.up('Control')
    box = page.locator('#face').bounding_box()
    natural = design()
    scale = box['width'] / natural['w']
    check('drag-sets-fractional-scale', 1.3 < scale < 1.45 and
          abs(scale - round(scale)) > 0.05, scale)
    # A handle drag stretches the adaptive face freely (no aspect lock).
    check('free-stretch-no-aspect-lock',
          abs(box['height'] / natural['h'] - scale) > 0.05, box)
    # Hit-testing at a preset scale, where the face is a pure enlargement:
    # ON, then 2 ENTER 3 + by mouse.
    page.select_option('#zoom', '3')
    page.wait_for_timeout(500)
    click_keys(page, base, '15c', [41])
    ok, text = settled(page, r'Pr Error|0\.0000')
    check('mouse-on-at-scale', ok, text)
    click_keys(page, base, '15c', [35, 38, 36, 39, 40])  # <- 2 ENTER 3 + (the face's key codes)
    ok, text = settled(page, r'5\.0000')
    check('mouse-arithmetic-at-scale', ok, text)
    # Keyboard on the handle; persisted per viewer; presets still work.
    page.select_option('#zoom', '2')
    page.wait_for_timeout(300)
    natural = design()
    scale = page.locator('#face').bounding_box()['width'] / natural['w']
    page.focus('#face-resize')
    page.keyboard.press('ArrowRight')
    after = page.locator('#face').bounding_box()['width'] / natural['w']
    check('arrow-key-grows', abs(after - (round(scale, 2) + 0.1)) < 0.011,
          (scale, after))
    check('arrow-not-a-calculator-key', settled(page, r'5\.0000', 1)[0])
    page.reload()
    ready(page)
    open_model(page, '15c', 'adaptive')
    natural = design()
    again = page.locator('#face').bounding_box()['width'] / natural['w']
    check('scale-remembered', abs(again - after) < 0.011, (after, again))
    page.select_option('#zoom', '3')
    box = page.locator('#face').bounding_box()
    check('preset-3x', abs(box['width'] - 3 * natural['w']) < 1.5 and
          page.evaluate("document.querySelector('#zoom option[data-custom]')") is None, box)
    page.focus('#face-resize')
    for _ in range(60):
        page.keyboard.press('ArrowLeft')
    natural = design()
    small = page.locator('#face').bounding_box()['width'] / natural['w']
    check('clamped-minimum', abs(small - 0.1) < 0.011, small)
    context.close()


def test_small_presets(browser, base):
    print('Zoom presets 0.5x to 3x, as the Windows View menu, and 0.5x and 0.75x on every model')
    context = browser.new_context(viewport={'width': 1400, 'height': 1000})
    page = context.new_page()
    page.goto(base + '/index.html')
    ready(page)
    # (the size shown, when it is none of the presets, is a data-custom option of its own)
    values = page.evaluate("[...document.querySelectorAll('#zoom option:not([data-custom])')].map(o => o.value)")
    check('zoom-presets', values == ['fit', '0.5', '0.75', '1', '1.5', '2', '2.5', '3'], values)
    models = page.evaluate("[...document.querySelectorAll('#model-select option')].map(o => o.value)")
    wrong = {}
    for model in models:
        open_model(page, model)
        page.select_option('#zoom', '1')
        one = page.locator('#face').bounding_box()
        for zoom in ('0.75', '0.5'):
            page.select_option('#zoom', zoom)
            box = page.locator('#face').bounding_box()
            f = float(zoom)
            if (page.input_value('#zoom') != zoom or
                    abs(box['width'] - f * one['width']) > 1.5 or
                    abs(box['height'] - f * one['height']) > 1.5):
                wrong[f'{model}@{zoom}'] = (one, box, page.input_value('#zoom'))
    check('small-presets-every-model', models and not wrong, wrong)
    # The in-between sizes the Windows View menu has: 1.5x and 2.5x.
    open_model(page, '15c')
    page.select_option('#zoom', '1')
    one = page.locator('#face').bounding_box()
    middle = {}
    for zoom in ('1.5', '2.5'):
        page.select_option('#zoom', zoom)
        box = page.locator('#face').bounding_box()
        middle[zoom] = (page.input_value('#zoom'), round(box['width'] / one['width'], 3),
                        round(box['height'] / one['height'], 3))
    check('middle-presets', all(v[0] == z and abs(v[1] - float(z)) < 0.01 and abs(v[2] - float(z)) < 0.01
                                for z, v in middle.items()), middle)
    page.select_option('#zoom', '0.75')
    page.reload()
    ready(page)
    check('small-preset-remembered', page.input_value('#zoom') == '0.75')
    context.close()


def test_paper(browser, base):
    print('25: printer paper scrolling')
    context = browser.new_context(viewport={'width': 1400, 'height': 1000})
    page = context.new_page()
    page.goto(base + '/index.html')
    ready(page)
    open_model(page, '41cv')
    page.click('#tabs button[data-tab="stack"]')
    page.select_option('#module-select', '82143a.mod')
    page.click('#module-load')
    page.wait_for_function(
        "getComputedStyle(document.querySelector('#tabs [data-tab=printer]'))"
        ".display !== 'none'", timeout=30000)
    check('printer-module-loaded',
          page.evaluate('window.nonpareilTest.module()._npw_has_printer()') == 1)
    page.click('#tabs button[data-tab="printer"]')
    page.select_option('#printer-mode', '1')  # TRACE prints every key
    geometry = """() => {
      const h = document.getElementById('paper-holder');
      const tab = document.getElementById('tab-printer');
      const t = tab.getBoundingClientRect(), r = h.getBoundingClientRect();
      const style = getComputedStyle(tab);
      return {scrollW: h.scrollWidth, clientW: h.clientWidth,
        scrollH: h.scrollHeight, clientH: h.clientHeight,
        overflowX: getComputedStyle(h).overflowX,
        holderBottom: r.bottom, holderRight: r.right,
        tabBottom: t.bottom - parseFloat(style.paddingBottom),
        tabRight: t.right - parseFloat(style.paddingRight),
        tabScroll: tab.scrollHeight - tab.clientHeight,
        page: document.documentElement.scrollWidth - document.documentElement.clientWidth};
    }"""
    # In TRACE mode the 82143A prints each ENTER; stop once there is plenty.
    lines = page.evaluate("""async () => {
      const M = window.nonpareilTest.module();
      const press = (code) => new Promise(r => { M._npw_key(code, 1);
        setTimeout(() => { M._npw_release(); setTimeout(r, 150); }, 80); });
      await press(8);  /* clear MEMORY LOST */
      M._npw_paper_clear();
      for (let i = 0; i < 120 && M._npw_paper_lines() < 70; i++) await press(13);
      return M._npw_paper_lines();
    }""")
    page.wait_for_timeout(500)
    g = page.evaluate(geometry)
    check('paper-has-many-lines', lines >= 60, lines)
    check('no-horizontal-scroll', g['scrollW'] <= g['clientW'] and
          g['overflowX'] == 'hidden' and g['page'] <= 0, g)
    check('vertical-scroll-only-past-tab',
          g['scrollH'] > g['clientH'] and g['holderBottom'] <= g['tabBottom'] + 2   # the panel runs the pane's height
          and g['tabScroll'] <= 1, g)
    check('paper-within-tab-width', g['holderRight'] <= g['tabRight'] + 1, g)
    # Narrow panel: the paper shrinks to fit instead of scrolling sideways.
    page.set_viewport_size({'width': 560, 'height': 900})
    page.wait_for_timeout(300)
    g = page.evaluate(geometry)
    check('narrow-no-horizontal-scroll', g['scrollW'] <= g['clientW'], g)
    # Few lines: no vertical scrollbar yet.
    page.set_viewport_size({'width': 1400, 'height': 1000})
    page.evaluate("""async () => { const M = window.nonpareilTest.module();
      M._npw_paper_clear();
      M._npw_key(13, 1); await new Promise(r => setTimeout(r, 80));
      M._npw_release(); await new Promise(r => setTimeout(r, 400)); }""")
    page.wait_for_timeout(500)
    g = page.evaluate(geometry)
    check('short-paper-no-vertical-scroll', g['scrollH'] <= g['clientH'], g)
    context.close()


TABS = """() => [...document.querySelectorAll('#tabs button[data-tab]')]
  .filter(b => !b.hidden && getComputedStyle(b).display !== 'none').map(b => b.dataset.tab)"""
ACTIVE_TAB = "() => document.querySelector('#tabs button[data-tab].active')?.dataset.tab ?? null"


def test_printer_tab(browser, base):
    """The Printer tab sits right after the model's
    Back Label tab for every printing calculator, and attaching or detaching
    a printer during a session only adds or removes that tab: the others keep
    their order and the tab in use stays in use (Files takes over when the
    Printer's own tab was the one in use)."""
    print('299: Printer tab after Back Label')
    context = browser.new_context(viewport={'width': 1400, 'height': 1000})
    page = context.new_page()
    page.goto(base + '/index.html')
    ready(page)
    order = lambda: page.evaluate(TABS)
    active = lambda: page.evaluate(ACTIVE_TAB)

    def printer_after_back_label(model):
        tabs = order()
        # after the model's own panels, before Keyboard Labels
        check(f'{model}-printer-right-before-the-general-buttons',
              'printer' in tabs and tabs[tabs.index('printer') + 1] in ('back', 'keyboard'), tabs)

    for model in ('97', '19c', '10'):
        open_model(page, model)
        printer_after_back_label(model)
    open_model(page, '15c')
    check('15c-has-no-printer-tab', 'printer' not in order(), order())

    # The HP-41: its printer is a module, attached and detached in the session.
    open_model(page, '41cv')
    before = order()
    check('41cv-without-a-printer-has-no-printer-tab', 'printer' not in before, before)
    page.click('#tabs button[data-tab="keyboard"]')
    page.wait_for_timeout(200)
    page.evaluate("""() => {
      document.getElementById('module-port').value = '1';
      const select = document.getElementById('module-select');
      select.value = '82143a.mod';
      select.dispatchEvent(new Event('change'));
      document.getElementById('module-load').click();
    }""")
    page.wait_for_function('window.nonpareilTest.module()._npw_has_printer() === 1', timeout=30000)
    page.wait_for_timeout(300)
    attached = order()
    at = before.index('back')
    check('41cv-printer-attached-right-before-back-label',
          attached == before[:at] + ['printer'] + before[at:], attached)
    check('41cv-attaching-keeps-the-tab-in-use', active() == 'keyboard', active())
    page.click('#tabs button[data-tab="printer"]')
    page.wait_for_timeout(200)
    check('41cv-printer-tab-opens', active() == 'printer', active())
    page.evaluate("""() => {
      document.getElementById('module-port').value = '1';
      document.getElementById('module-remove').click();
    }""")
    page.click('#confirm-module')
    page.wait_for_function('window.nonpareilTest.module()._npw_has_printer() === 0', timeout=30000)
    page.wait_for_timeout(300)
    check('41cv-printer-detached-order-as-before', order() == before, order())
    check('41cv-detaching-the-printer-closes-its-panel-only',
          active() == 'keyboard' and
          page.evaluate("document.getElementById('tab-printer').classList.contains('active')") is False,
          active())
    context.close()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--url')
    args = parser.parse_args()
    server, base = None, args.url
    if not base:
        if not (BUILD / 'nonpareil_js.wasm').is_file():
            sys.exit('build/wasm/nonpareil_js.wasm missing; see README-web.md')
        import socket
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0))
            port = s.getsockname()[1]
        base = f'http://127.0.0.1:{port}'
        server = subprocess.Popen(
            [sys.executable, '-m', 'http.server', str(port), '--bind',
             '127.0.0.1', '--directory', str(BUILD)],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.7)
    try:
        from playwright.sync_api import sync_playwright
        with sync_playwright() as playwright:
            cache = Path.home() / '.cache' / 'ms-playwright'
            executable = None
            for candidate in sorted(cache.glob('chromium-*/chrome-linux*/chrome'),
                                    reverse=True):
                executable = str(candidate)
            browser = playwright.chromium.launch(executable_path=executable)
            context = browser.new_context(viewport={'width': 1400, 'height': 1000})
            page = context.new_page()
            page.goto(base + '/index.html')
            ready(page)
            test_family_labels(page, base)
            context.close()
            test_panel(browser, base)
            test_scale(browser, base)
            test_small_presets(browser, base)
            test_paper(browser, base)
            test_printer_tab(browser, base)
            browser.close()
    finally:
        if server:
            server.terminate()
    print(f'{len(PASSES)} passed, {len(FAILURES)} failed')
    return 1 if FAILURES else 0


if __name__ == '__main__':
    sys.exit(main())
