# SPDX-License-Identifier: GPL-2.0-or-later
"""V41 parity in headless Chromium: HP-41 keyboard map, and where the ALPHA
reference was.

Run against a served build/wasm: python3 tools/test_web_keys_copy.py --url URL
Trusted Playwright keyboard events into the real WASM 41C/CV/CX ROMs:
Tab is the gold shift, ' and " multiply, Esc is backarrow, , < > are the
decimal point; Tab on a toolbar control still moves focus. The ALPHA keys
reference was removed in 0.16: the back label shows
the ALPHA keyboard, in the sidebar's Back Label tab (the header has no
button for it). Never touches any clipboard.
"""
import argparse
import re
from pathlib import Path
from playwright.sync_api import sync_playwright
import test_web as suite
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)


def run(page, base, shots):
    suite.install_helpers(page)
    check = suite.check
    def press(key):
        page.keyboard.press(key, delay=120); page.wait_for_timeout(220)
    def expect(name, pattern):
        ok, display = suite.display_settled(page, pattern)
        check(name, ok, display)
    for model in ('41c', '41cv', '41cx'):
        suite.open_model(page, model)
        suite.wake_model(page, base, model, 'backspace')
        page.evaluate('document.activeElement.blur()')
        press('Backspace'); press('Backspace')
        for key in ('9', 'Tab', 'c'): press(key)
        expect(f'{model}-tab-gold-shift-x2', r'^\s*81\.0000')
        for key in ('6', 'Enter', '7', "'"): press(key)
        expect(f'{model}-apostrophe-multiply', r'^\s*42\.0000')
        for key in ('6', 'Enter', '8', '"'): press(key)
        expect(f'{model}-quotedbl-multiply', r'^\s*48\.0000')
        # Backspace is the back arrow; Esc is ON (keyboard-mapping.md, a
        # deliberate change from Esc = back arrow).
        for key in ('1', '2', 'Backspace'): press(key)
        expect(f'{model}-backspace-backarrow', r'^\s*1_')
        press('Enter')
        press('Escape')
        expect(f'{model}-escape-is-on-off', r'^\s*$')
        press('Escape')
        expect(f'{model}-escape-is-on-on', r'^\s*1\.0000')
        for sep, value in ((',', '1.5'), ('<', '2.5'), ('>', '3.5')):
            whole, frac = value.split('.')
            for key in (whole, sep, frac, 'Enter'): press(key)
            expect(f'{model}-{"comma" if sep == "," else "less" if sep == "<" else "greater"}-decimal',
                   r'^\s*' + re.escape(value) + '000')
        # Tab on a toolbar control keeps browser focus navigation.
        owners = page.evaluate('() => window.__np.M()._npw_input_owners()')
        page.locator('#pause').focus(); page.keyboard.press('Tab')
        moved = page.evaluate('() => document.activeElement && document.activeElement.id')
        check(f'{model}-toolbar-tab-moves-focus', moved != 'pause' and
              page.evaluate('() => window.__np.M()._npw_input_owners()') == owners == 0,
              f'focus {moved}, owners {owners}')

        # The sidebar's Back Label tab is the one way
        # to the back (the header's button is retired); the calculator stays.
        button = page.locator('#tabs button[data-tab="back"]')
        check(f'{model}-back-label-tab-visible', button.is_visible() and
              page.locator('#back-toggle').count() == 0 and page.locator('#back-view').count() == 0)
        check(f'{model}-no-alpha-tab', page.locator('#tab-alpha').count() == 0 and
              page.locator('[data-tab="alpha"]').count() == 0 and
              page.locator('#alpha-back').count() == 0)
        button.click(); page.wait_for_timeout(300)
        check(f'{model}-back-label-tab-shows-back',
              page.locator('#tab-back').is_visible() and
              page.locator('#tab-back-scroll canvas').count() == 1 and
              page.locator('#face-frame').is_visible())
        if shots:
            page.locator('#tab-back').screenshot(path=str(Path(shots) / f'alpha-back-{model}.png'))
        page.click('.panel[data-panel="back"] .panel-close')
        page.locator('#tabs button[data-tab="stack"]').click(); page.wait_for_timeout(200)
        check(f'{model}-calculator-stays', page.locator('#face-frame').is_visible() and
              not page.locator('#tab-back').is_visible())
        page.evaluate('document.activeElement.blur()')
    # Non-HP-41: no ALPHA tab; the core no longer exports the reference.
    suite.open_model(page, '15c')
    page.wait_for_timeout(300)
    check('15c-alpha-keys-button-absent', page.locator('#alpha-back').count() == 0)
    check('reference-export-removed', page.evaluate('() => typeof window.__np.M()._npw_alpha_reference') == 'undefined')

def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--url', default='http://127.0.0.1:8765')
    parser.add_argument('--screenshots')
    args = parser.parse_args()
    if args.screenshots: Path(args.screenshots).mkdir(parents=True, exist_ok=True)
    with sync_playwright() as p:
        executable = sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
        browser = p.chromium.launch(executable_path=str(executable))
        context = browser.new_context(viewport={'width': 1400, 'height': 1300})
        page = context.new_page()
        errors = []; page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(args.url)
        page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel', timeout=90000)
        run(page, args.url, args.screenshots)
        suite.check('keys-copy-no-browser-errors', not errors, str(errors))
        browser.close()
    print(f'{len(suite.PASSES)} passed, {len(suite.FAILURES)} failed')
    for failure in suite.FAILURES: print('FAILED', failure)
    raise SystemExit(bool(suite.FAILURES))


if __name__ == '__main__':
    main()
