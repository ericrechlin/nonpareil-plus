# SPDX-License-Identifier: GPL-2.0-or-later
"""Browser checks for the shared keyboard map.
Run after building and serving build/wasm:
  python3 tools/test_web_keymap.py --url URL
Real Chromium keyboard, mouse and CDP touch events; no mocks or OCR.
"""
import argparse
from pathlib import Path
from playwright.sync_api import sync_playwright
import test_web as suite
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)


def run(page, base):
    suite.install_helpers(page)
    check = suite.check

    def native(name, *args):
        return page.evaluate('([n,a])=>window.__np.M()["_npw_"+n](...a)', [name, list(args)])

    def press(key, hold=120):
        page.keyboard.down(key); page.wait_for_timeout(hold)
        page.keyboard.up(key); page.wait_for_timeout(250)

    def settled(pattern, timeout=8):
        return suite.display_settled(page, pattern, timeout)

    def fresh(model):
        suite.open_model(page, model)
        suite.wake_model(page, base, model, 'voyager')
        page.evaluate('document.activeElement.blur()')  # calculator focus, not a control

    def point(model, key):
        box = page.locator('#face').bounding_box()
        width, height = page.locator('#face').evaluate('(c)=>[c.width,c.height]')
        x, y = suite.button_center(base, model, key, page)
        return box['x'] + x * box['width'] / width, box['y'] + y * box['height'] / height

    # The old hand-written text is gone; the help comes from the table.
    body = page.locator('body').inner_text()
    check('help-old-text-removed', 'KML scancodes' not in body)
    fresh('15c')
    # The help is a tool-panel tab now (it was the expandable
    # section below the calculator).
    page.click('#tabs button[data-tab="keyboard"]')
    rows = page.locator('#keyboard-rows tr')
    check('help-one-row-per-key', rows.count() == 39, str(rows.count()))
    check('keyboard-headings', page.locator('.keyboard-map thead th').all_text_contents() == ['PC key', 'Calculator'])
    intro = page.locator('#keyboard-intro').inner_text()
    check('help-intro-semantic-and-shifts',
          'Semantic' in intro and 'Tab = f' in intro and '` (backtick) = g' in intro, intro)
    sin_row = page.locator('#keyboard-rows tr', has_text='SIN').first.inner_text()
    check('help-sin-is-s', 'S' in sin_row.split('\t')[0].split() and sin_row.endswith('\tSIN'), sin_row)

    # Show keyboard mappings prints each key's computer key on it, on
    # a Default face; remembered per model; the names follow the map. The f key's
    # centre is its orange cap without them and the white Tab box with them.
    labels = page.locator('#keymap-labels')

    def default_face(model):
        page.evaluate('([m, s]) => window.nonpareilTest.openModel(m, s)', [model, 'adaptive'])
        page.wait_for_function('m => window.nonpareilTest.currentModel === m && '
                               'window.nonpareilTest.currentSkin === "adaptive"', arg=model, timeout=90000)
        page.wait_for_timeout(400)

    def f_key():
        x, y = suite.button_center(base, '15c', 42, page)
        return page.locator('#face').evaluate(
            # the lightest pixel near the centre: the box, not a letter of the name in it
            '''(c,[x,y])=>{const d=c.getContext("2d").getImageData(Math.round(x)-6,Math.round(y)-6,13,13).data;
              let best=[0,0,0];
              for(let i=0;i<d.length;i+=4) if(Math.min(d[i],d[i+1],d[i+2])>Math.min(...best)) best=[d[i],d[i+1],d[i+2]];
              return best;}''', [x, y])

    default_face('15c')
    check('labels-on-by-default', labels.is_enabled() and labels.is_checked() and native('keymap_labels') == 1)
    labels.uncheck(); page.wait_for_timeout(300)
    plain = f_key()
    labels.check(); page.wait_for_timeout(300)
    shown = f_key()
    check('labels-on', native('keymap_labels') == 1 and
          page.evaluate("localStorage.getItem('nonpareil.keymap-labels.15c')") == '1', str(shown))
    check('labels-tab-box-on-f', min(shown) > 235 and not min(plain) > 235, f'{plain} -> {shown}')
    check('labels-keys-still-mapped', native('key_mapped', ord('q')) == 1 and native('key_mapped', 9) == 1)
    page.select_option('#keymap-scheme', '1'); page.wait_for_timeout(300)
    check('labels-follow-alphabetic-map', native('keymap_labels') == 1 and min(f_key()) > 235)
    page.select_option('#keymap-scheme', '0'); page.wait_for_timeout(300)
    default_face('41cx'); default_face('15c')
    check('labels-remembered-per-model', native('keymap_labels') == 1 and labels.is_checked())
    labels.uncheck(); page.wait_for_timeout(300)
    check('labels-off-remembered', native('keymap_labels') == 0 and f_key() == plain and
          page.evaluate("localStorage.getItem('nonpareil.keymap-labels.15c')") == '0', str(f_key()))
    fresh('15c')
    page.click('#tabs button[data-tab="keyboard"]')
    page.evaluate('document.activeElement.blur()')

    # Ctrl+Tab belongs to the browser. Only Ctrl+Shift+Period holds 16× here.
    page.select_option('#speed', '2')
    page.locator('#face').focus()
    for chord, expected in ((('Control', 'Tab'), 2), (('Control', 'Shift', 'Period'), 16)):
        for key in chord:
            page.keyboard.down(key)
        check('speed-during-' + '+'.join(chord), native('speed') == expected and native('input_owners') == 0,
              str(native('speed')))
        for key in reversed(chord):
            page.keyboard.up(key)
        check('speed-restored-' + chord[-1], native('speed') == 2, str(native('speed')))
    page.keyboard.down('Control')
    page.keyboard.down('Tab')
    page.keyboard.up('Control')
    check('speed-unchanged-on-control-release', native('speed') == 2)
    page.keyboard.down('Tab')  # repeat of the still-held key
    check('released-chord-repeat-does-not-shift', native('input_owners') == 0)
    page.keyboard.up('Tab')
    for key in ('Control', 'Shift', 'Period'):
        page.keyboard.down(key)
    page.evaluate("window.dispatchEvent(new Event('blur'))")
    check('speed-restored-on-blur', native('speed') == 2)
    for key in ('Period', 'Shift', 'Control'):
        page.keyboard.up(key)
    page.select_option('#speed', '0')
    page.locator('#face').focus()
    for key in ('Control', 'Shift', 'Period'):
        page.keyboard.down(key)
    check('speed-hold-preserves-maximum', native('speed') == 0)
    for key in ('Period', 'Shift', 'Control'):
        page.keyboard.up(key)
    page.select_option('#speed', '1')
    page.locator('#face').focus()

    # Semantic: 9 Q (square root) = 3; Tab 7 2 = f FIX 2; ` Q = g x^2.
    for key in ('9', 'q'): press(key)
    ok, display = settled(r'^\s*3\.0000\s*$')
    check('semantic-q-square-root', ok, display)
    for key in ('Tab', '7', '2'): press(key)
    ok, display = settled(r'^\s*3\.00\s*$')
    check('tab-is-f-shift', ok, display)
    for key in ('Backquote', 'q'): press(key)
    ok, display = settled(r'^\s*9\.00\s*$')
    check('backtick-is-g-shift', ok, display)
    for key in ('2', 's'): press(key)  # SIN of 2 (degrees) is not 2
    ok, display = settled(r'^\s*0\.03\s*$')
    check('semantic-s-sine', ok, display)

    # Alphabetic: A is the top-left key (the 15C's square root).
    page.select_option('#keymap-scheme', '1')
    page.evaluate('document.activeElement.blur()')
    check('alphabetic-help-updates', 'Alphabetic' in page.locator('#keyboard-intro').inner_text())
    for key in ('1', '6', 'a'): press(key)
    ok, display = settled(r'^\s*4\.00\s*$')
    check('alphabetic-a-is-top-left', ok, display)
    check('alphabetic-persisted',
          page.evaluate("localStorage.getItem('nonpareil.keymap')") == '1')
    page.select_option('#keymap-scheme', '0')
    page.evaluate('document.activeElement.blur()')

    # Keyboard: hold Esc (ON), press -, release Esc: Pr Error.
    press('Escape', 300)  # off
    page.keyboard.down('Escape'); page.wait_for_timeout(250)
    page.keyboard.down('-'); page.wait_for_timeout(250)
    check('two-keys-held', native('input_owners') == 2, str(native('input_owners')))
    page.keyboard.up('Escape'); page.wait_for_timeout(250)
    page.keyboard.up('-')
    ok, display = settled(r'Pr Error')
    check('keyboard-on-minus-clears-memory', ok, display)

    # Mouse: right-click ON latches it; left-click - releases ON first.
    fresh('15c')
    on_x, on_y = point('15c', 41)
    page.mouse.click(on_x, on_y); page.wait_for_timeout(400)  # off
    page.mouse.click(on_x, on_y, button='right'); page.wait_for_timeout(300)
    check('right-click-latches', native('latched') == 1, str(native('latched')))
    mx, my = point('15c', 30)
    page.mouse.click(mx, my, delay=250)
    ok, display = settled(r'Pr Error')
    check('right-click-latch-on-minus', ok and native('latched') == 0, display)

    # Touch: long-press ON (about 500 ms) latches it; tap - releases
    # it first.  A touch drag off a key does not latch (swipes belong to the
    # view gestures); the mouse drag-off does.
    fresh('15c')
    cdp = page.context.new_cdp_session(page)
    def touch(kind, points):
        cdp.send('Input.dispatchTouchEvent', {'type': kind, 'touchPoints': points})
    on_x, on_y = point('15c', 41)
    touch('touchStart', [{'id': 1, 'x': on_x, 'y': on_y}]); page.wait_for_timeout(200)
    touch('touchEnd', []); page.wait_for_timeout(400)  # off
    touch('touchStart', [{'id': 2, 'x': on_x, 'y': on_y}]); page.wait_for_timeout(200)
    touch('touchMove', [{'id': 2, 'x': on_x, 'y': on_y - 120}]); page.wait_for_timeout(100)
    touch('touchEnd', []); page.wait_for_timeout(500)
    check('touch-drag-does-not-latch', native('latched') == 0, str(native('latched')))
    touch('touchStart', [{'id': 3, 'x': on_x, 'y': on_y}]); page.wait_for_timeout(200)
    touch('touchEnd', []); page.wait_for_timeout(400)  # the drag turned it on: off again
    touch('touchStart', [{'id': 4, 'x': on_x, 'y': on_y}]); page.wait_for_timeout(700)
    touch('touchEnd', []); page.wait_for_timeout(200)
    check('touch-long-press-latches', native('latched') == 1, str(native('latched')))
    touch('touchStart', [{'id': 5, 'x': mx, 'y': my}]); page.wait_for_timeout(250)
    touch('touchEnd', [])
    ok, display = settled(r'Pr Error')
    check('touch-long-press-on-minus', ok and native('latched') == 0, display)

    # Two fingers: hold ON and - together, lift ON first.
    fresh('15c')
    touch('touchStart', [{'id': 6, 'x': on_x, 'y': on_y}]); page.wait_for_timeout(200)
    touch('touchEnd', []); page.wait_for_timeout(400)  # off
    on, minus = {'id': 7, 'x': on_x, 'y': on_y}, {'id': 8, 'x': mx, 'y': my}
    touch('touchStart', [on]); page.wait_for_timeout(200)
    touch('touchStart', [on, minus]); page.wait_for_timeout(200)
    touch('touchEnd', [on]); page.wait_for_timeout(200)  # lift ON first
    touch('touchEnd', [])
    ok, display = settled(r'Pr Error')
    check('two-finger-on-minus', ok and native('latched') == 0, display)

    # Mouse drag-off: press ON, drag off with the button down, click -.
    fresh('15c')
    page.mouse.click(on_x, on_y); page.wait_for_timeout(400)  # off
    page.mouse.move(on_x, on_y); page.mouse.down(); page.wait_for_timeout(200)
    page.mouse.move(on_x, on_y - 120, steps=4); page.mouse.up(); page.wait_for_timeout(200)
    check('mouse-drag-off-latches', native('latched') == 1, str(native('latched')))
    page.mouse.click(mx, my, delay=250)
    ok, display = settled(r'Pr Error')
    check('mouse-drag-off-on-minus', ok and native('latched') == 0, display)

    # Voyager self-test from the keyboard: hold Esc, press *, release Esc.
    fresh('11c')
    press('Escape', 300)
    page.keyboard.down('Escape'); page.wait_for_timeout(250)
    page.keyboard.down('*'); page.wait_for_timeout(250)
    page.keyboard.up('Escape'); page.wait_for_timeout(250)
    page.keyboard.up('*')
    ok, display = settled(r'-8,8,8,8,8,8,8,8,8,8,', 20)
    check('keyboard-11c-self-test', ok, display)

    # Tab keeps moving focus on page controls (no keyboard trap).
    page.locator('#pause').focus()
    page.keyboard.press('Tab')
    moved = page.evaluate("document.activeElement && document.activeElement.id !== 'pause'")
    check('tab-on-controls-moves-focus', moved and native('input_owners') == 0)

    # Models without shift keys leave Tab to the browser.
    suite.open_model(page, '35'); page.evaluate('document.activeElement.blur()')
    check('help-35-has-no-shift-line',
          'Shift keys' not in page.locator('#keyboard-intro').inner_text())
    check('tab-unmapped-on-35', native('key_mapped', 9) == 0)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--url', default='http://127.0.0.1:8765')
    args = parser.parse_args()
    with sync_playwright() as p:
        executable = sorted((Path.home() / '.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
        browser = p.chromium.launch(executable_path=str(executable))
        context = browser.new_context(viewport={'width': 1400, 'height': 1300}, has_touch=True)
        page = context.new_page()
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(args.url)
        page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel', timeout=90000)
        run(page, args.url)
        suite.check('keymap-no-browser-errors', not errors, str(errors))
        browser.close()
    print(f'{len(suite.PASSES)} passed, {len(suite.FAILURES)} failed')
    for failure in suite.FAILURES:
        print('FAILED', failure)
    raise SystemExit(bool(suite.FAILURES))


if __name__ == '__main__':
    main()
