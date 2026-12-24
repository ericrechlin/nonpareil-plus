#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A running HP-41CX program and an alarm keep going while the page is hidden.

A headless browser never hides a page, so this takes the page's animation frames
away as a hidden page loses them. --real uses a really hidden tab instead, with
its throttled timers; it needs a desktop or a virtual X server (DISPLAY).
--lite DIR checks the Lite page in DIR too."""
import json
import pathlib
import subprocess
import sys
import tempfile
import time
from contextlib import contextmanager

from web_test_support import Checks, arguments, chromium, display, new_page, open_model, served
from playwright.sync_api import sync_playwright

# Frames stop and visibility changes, as on a hidden page.
SIMULATE = """(() => {
  let hidden = false;
  Object.defineProperty(Document.prototype, 'hidden', {get: () => hidden});
  Object.defineProperty(Document.prototype, 'visibilityState', {get: () => hidden ? 'hidden' : 'visible'});
  const frame = window.requestAnimationFrame.bind(window), held = [];
  window.requestAnimationFrame = callback => frame(now => hidden ? held.push(callback) : callback(now));
  window.testHide = on => {
    hidden = on;
    document.dispatchEvent(new Event('visibilitychange'));
    if (!on) held.splice(0).forEach(callback => window.requestAnimationFrame(callback));
  };
})();"""
LITE_DISPLAY = 'engine.UTF8ToString(engine._lite_display())'


@contextmanager
def real_browser():
    """A Chromium that Playwright does not keep visible."""
    with sync_playwright() as playwright, tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as profile:
        process = subprocess.Popen([playwright.chromium.executable_path, '--remote-debugging-port=0',
            '--user-data-dir=' + profile, '--no-first-run', '--no-sandbox', '--password-store=basic',
            '--window-size=1400,1100', 'about:blank'], stderr=subprocess.DEVNULL)
        try:
            port = pathlib.Path(profile, 'DevToolsActivePort')
            while not port.exists() or not port.read_text().strip():
                time.sleep(.1)
            yield playwright.chromium.connect_over_cdp(
                'http://127.0.0.1:' + port.read_text().split()[0], no_defaults=True)
        finally:
            process.kill()
            process.wait()


def hide(page, real, on):
    if not real:
        page.evaluate('on => window.testHide(on)', on)
    elif on:
        page.context.new_cdp_session(page).send('Target.createTarget', {'url': 'about:blank', 'newWindow': False})
        page.wait_for_timeout(300)
        assert page.evaluate('document.hidden'), 'the tab did not hide'
    else:
        page.bring_to_front()


def keys(page, *sequence):
    for key in sequence:
        page.keyboard.press(key, delay=120)
        page.wait_for_timeout(200)


def count_loop(page):
    """LBL 00, ISG 01, LBL 01, GTO 00: register 01 counts the passes."""
    keys(page, 'Backspace', 'F4')              # clear MEMORY LOST, PRGM
    page.wait_for_timeout(1000)                # empty memory is slow to take the first key
    keys(page, 'Tab', 'l', '0', '0', 'Tab', 'o', '0', '1', 'Tab', 'l', '0', '1',
         'Tab', 'm', '0', '0', 'F4', 'Tab', 'p')


def number(text):
    return float(''.join(c for c in text if c.isdigit() or c == '.') or 0)


def run_count(page, real, read, seconds, hidden):
    """Run the loop from zero for some seconds and return how far it got."""
    keys(page, '0', 'l', '0', '1', 'Tab', 'p', 'F7')       # STO 01, RTN, R/S
    if hidden:
        hide(page, real, True)
    page.wait_for_timeout(seconds * 1000)
    if hidden:
        hide(page, real, False)
        page.wait_for_timeout(100)
    keys(page, 'F7', 'm', '0', '1')                        # R/S, RCL 01
    page.wait_for_timeout(300)
    return number(read())


def check_program(check, name, page, real, read):
    count_loop(page)
    shown = run_count(page, real, read, 4, False)
    away = run_count(page, real, read, 8, True)
    check(f'{name}-program-runs-while-hidden', shown > 20 and away > 1.5 * shown,
          f'{shown} passes in 4 s shown, {away} in 8 s hidden')


def check_alarm(check, page, real, read):
    """An alarm eight seconds off comes while the page is hidden."""
    keys(page, 'Backspace', 'F5', 'h', 'i', 'F5')
    due = page.evaluate("""() => { const d = new Date(Date.now() + 12000);
      return [d.getHours(), d.getMinutes(), d.getSeconds()].map(n => String(n).padStart(2, '0')); }""")
    keys(page, '0', 'Enter', '0', 'Enter', *due[0], '.', *due[1], *due[2], 'k', 'F5', *'xyzalm', 'F5')
    before = read()
    hide(page, real, True)
    seen = []
    for _ in range(36):                 # read while hidden: it must not wait for the page to show
        page.wait_for_timeout(500)
        seen.append(read().strip())
        if 'HI' in seen[-1]:
            break
    hide(page, real, False)
    check('alarm-comes-while-hidden', 'HI' not in before and 'HI' in seen[-1], (before, seen[-3:]))


def main():
    real, lite = '--real' in sys.argv, None
    if real:
        sys.argv.remove('--real')
    if '--lite' in sys.argv:
        at = sys.argv.index('--lite')
        lite = pathlib.Path(sys.argv[at + 1]).resolve()
        del sys.argv[at:at + 2]
    args = arguments(__doc__)
    check, errors = Checks(), []
    with served(args.url) as base, (real_browser() if real else chromium()) as browser:
        def fresh():
            if real:
                page = browser.contexts[0].new_page()     # the window a new tab hides it in
                page.goto(base + '/')
                page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
            else:
                page = new_page(browser, base)
                page.add_init_script(SIMULATE)
                page.reload()
                page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
            page.on('pageerror', lambda error: errors.append(str(error)))
            open_model(page, '41cx')
            page.wait_for_timeout(1500)     # a calculator still starting can miss a key
            page.locator('#face').focus()
            return page

        page = fresh()
        check_program(check, 'web', page, real, lambda: display(page))
        check_alarm(check, page, real, lambda: display(page))
        if lite:
            page = browser.contexts[0].new_page() if real else browser.new_page()
            if not real:
                page.add_init_script(SIMULATE)
            page.on('pageerror', lambda error: errors.append(str(error)))
            page.goto((lite / '41cx.html').as_uri())
            page.wait_for_selector('body[data-ready="true"]', state='attached')
            page.wait_for_timeout(1500)
            page.locator('canvas').first.focus()
            check_program(check, 'lite', page, real, lambda: page.evaluate(LITE_DISPLAY))
    check('no-page-errors', not errors, errors)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
