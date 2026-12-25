# SPDX-License-Identifier: GPL-2.0-or-later
"""Ctrl+Shift+Period is the page's speed hold: 16x while it is held, the
chosen speed after its release, the release of a modifier or the loss of the
focus. Ctrl+Tab is the browser's: no speed, no calculator key, and the page
does not take it.

Run against a served build/wasm: python3 tools/test_web_speed_hold.py --url URL
"""
import argparse
from pathlib import Path
from playwright.sync_api import sync_playwright
import test_web as suite

TAB = """type => {
  const e = new KeyboardEvent(type, {key: 'Tab', code: 'Tab', ctrlKey: true, bubbles: true, cancelable: true});
  document.querySelector('#face').dispatchEvent(e);
  return e.defaultPrevented;
}"""


def speed(page):
    return page.evaluate('window.nonpareilTest.module()._npw_speed()')


def run(page, base):
    suite.install_helpers(page)
    check = suite.check
    if not check('open-15c', suite.open_model(page, '15c')):
        return
    page.locator('#face').focus()
    suite.wake_model(page, base, '15c', 'voyager')
    page.locator('#face').focus()
    chosen = speed(page)
    check('chosen-speed', chosen not in (0, 16), chosen)
    for name, end in (('period', lambda: page.keyboard.up('Period')), ('shift', lambda: page.keyboard.up('Shift')),
                      ('ctrl', lambda: page.keyboard.up('Control')),
                      ('focus', lambda: page.evaluate("window.dispatchEvent(new Event('blur'))"))):
        for k in ('Control', 'Shift', 'Period'):
            page.keyboard.down(k)
        check(f'held-{name}', speed(page) == 16, speed(page))
        end()
        check(f'{name}-ends-it', speed(page) == chosen, speed(page))
        for k in ('Period', 'Shift', 'Control'):
            page.keyboard.up(k)
        check(f'after-{name}', speed(page) == chosen, speed(page))
    page.keyboard.down('Control')
    taken = page.evaluate(TAB, 'keydown')
    check('ctrl-tab-no-speed', speed(page) == chosen, speed(page))
    taken = page.evaluate(TAB, 'keyup') or taken
    page.keyboard.up('Control')
    check('ctrl-tab-left-to-the-browser', not taken)
    check('after-ctrl-tab', speed(page) == chosen, speed(page))
    for k in ('Backspace', '5', '6'):
        page.keyboard.press(k, delay=120)
        page.wait_for_timeout(250)
    shown = page.evaluate('window.__np.display()')
    check('ctrl-tab-no-shift', ''.join(shown.split()).rstrip('.') == '56', shown)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--url', default='http://127.0.0.1:8765')
    args = parser.parse_args()
    with sync_playwright() as p:
        executable = sorted((Path.home() / '.cache/ms-playwright').glob(
            'chromium-*/chrome-linux*/chrome'))[-1]
        browser = p.chromium.launch(executable_path=str(executable))
        page = browser.new_context(viewport={'width': 1000, 'height': 1200}).new_page()
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(args.url.rstrip('/'))
        page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel', timeout=90000)
        run(page, args.url.rstrip('/'))
        suite.check('no-browser-errors', not errors, str(errors))
        browser.close()
    print(f'{len(suite.PASSES)} passed, {len(suite.FAILURES)} failed')
    for failure in suite.FAILURES:
        print('FAILED', failure)
    raise SystemExit(bool(suite.FAILURES))


if __name__ == '__main__':
    main()
