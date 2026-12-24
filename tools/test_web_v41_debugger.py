# SPDX-License-Identifier: GPL-2.0-or-later
"""V41 parity in headless Chromium: the browser Debugger shows V41
presentation formats from the shared core (native/v41_format.c).

Run against a served build/wasm: python3 tools/test_web_v41_debugger.py --url URL
Real WASM 41CX ROM; the register report must contain the V41 BK/FI/ST
lines, the breakpoint list must show the V41 Help lines (HP dialect), and
the trace Opcode checkbox must switch the numeric opcode column.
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
    suite.open_model(page, '41cx')
    suite.wake_model(page, base, '41cx', 'backspace')
    page.locator('[data-tab="debugger"]').click()
    page.evaluate("() => document.querySelector('#registers').closest('details').open = true")
    page.wait_for_timeout(800)
    report = page.locator('#registers').text_content()
    check('report-bk', 'BK: 11111111 11111111' in report, report[-400:])
    check('report-fi', re.search(r'FI: [-0-9A-D]{14}(?!\S)', report) is not None)
    check('report-st', re.search(r'ST: [-8-9A-D]{6} [-0-7]{8}(?!\S)', report) is not None)
    # HP (VASM) dialect reproduces the V41 Help breakpoint strings exactly.
    hp = page.evaluate('''() => [...document.querySelectorAll('#dialect option')]
        .find(o => /^HP/i.test(o.textContent)).value''')
    page.select_option('#dialect', hp)
    page.dispatch_event('#dialect', 'change')
    for text in ('2#5100', 'DATE'):
        page.fill('#bp-add-text', text)
        page.click('#bp-add')
        page.wait_for_timeout(300)
    listing = page.locator('#bp-list').text_content()
    check('bp-date-line', '5100: 2D9168 [DATE]  GSUBNC 5AB6 (all banks)' in listing, listing)
    check('bp-bank2-line', '2#5100: 0CA   C=B WPT' in listing, listing)
    if shots:
        page.locator('#tab-debugger').screenshot(path=str(Path(shots) / 'debugger.png'))
    page.uncheck('#bp-master')                     # do not stop the traced steps
    # Trace: Opcode checkbox (value 32) default on, switches the opcode column.
    tab = page.evaluate("() => document.querySelector('#trace-flags').closest('.tab').id.slice(4)")
    page.locator(f'[data-tab="{tab}"]').click()
    box = page.locator('#trace-flags input[value="32"]')
    check('trace-in-debugger-only', tab == 'debugger' and not page.locator('#stack-files #trace-start').count())
    check('trace-first-in-debugger', page.locator('#tab-debugger').evaluate(
        "node => node.querySelector('h3').textContent.trim() === 'Trace'"))
    check('trace-opcode-default-on', box.is_checked())
    for opcode in (True, False):
        box.set_checked(opcode)
        page.click('#trace-start')
        # Hold a digit key so the sleeping ROM has work, then press Step N.
        page.locator('[data-tab="debugger"]').click()
        page.fill('#dbg-count', '30')
        page.evaluate("() => window.__np.M()._npw_key(55, 1)")
        page.wait_for_timeout(200)
        page.click('#pause')                    # stepping needs the calculator stopped (and awake: the key is down)
        page.click('#dbg-stepn')
        page.evaluate("() => window.__np.M()._npw_key(55, 0)")
        page.wait_for_timeout(300)
        if page.locator('#pause').inner_text() == 'Resume':
            page.click('#pause')
        page.locator(f'[data-tab="{tab}"]').click()
        with page.expect_download() as info:
            page.click('#trace-stop')
        data = Path(info.value.path()).read_text()
        lines = [l for l in data.splitlines() if re.match(r'^[0-9A-F]{4}  ', l)]
        good = [l for l in lines if (re.match(r'^[0-9A-F]{4}  [0-9A-F]{3}', l) is not None) == opcode]
        check(f'trace-v41-lines-opcode-{opcode}', len(lines) >= 30 and len(good) == len(lines),
              f'{len(lines)} lines, {len(good)} matching; first: {lines[:2]}')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--url', default='http://127.0.0.1:8765')
    parser.add_argument('--screenshots')
    args = parser.parse_args()
    if args.screenshots:
        Path(args.screenshots).mkdir(parents=True, exist_ok=True)
    with sync_playwright() as p:
        executable = sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
        browser = p.chromium.launch(executable_path=str(executable))
        context = browser.new_context(viewport={'width': 1400, 'height': 1300}, accept_downloads=True)
        page = context.new_page()
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(args.url)
        page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel', timeout=90000)
        run(page, args.url, args.screenshots)
        suite.check('v41-debugger-no-browser-errors', not errors, str(errors))
        browser.close()
    print(f'{len(suite.PASSES)} passed, {len(suite.FAILURES)} failed')
    for failure in suite.FAILURES:
        print('FAILED', failure)
    raise SystemExit(bool(suite.FAILURES))


if __name__ == '__main__':
    main()
