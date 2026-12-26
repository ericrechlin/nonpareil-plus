#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A program that runs without a key is saved once a minute in the HP-41CX's Lite page, also while the page is hidden:
when the browser crashes, at most the last minute of it is lost. One that has ended is not saved again and again."""
import argparse
import os
from pathlib import Path
import signal
import time

from playwright.sync_api import sync_playwright

from check_saved import display, wait_for

HIDE = """hidden => { Object.defineProperty(document, 'hidden', {configurable: true, get: () => hidden});
  document.dispatchEvent(new Event('visibilitychange')); }"""


def keys(page, *sequence):
    for key in sequence:
        page.keyboard.press(key, delay=120)
        page.wait_for_timeout(200)


def opened(context, file):
    page = context.new_page()
    page.goto(file.resolve().as_uri())
    wait_for(page, "document.body.dataset.ready === 'true'", 90)
    page.wait_for_timeout(1000)
    page.focus('main canvas')
    page.evaluate("""() => { const save = engine._lite_save; window.saves = 0;
      engine._lite_save = () => { saves++; return save(); }; }""")
    return page


def crash(page):
    session = page.context.browser.new_browser_cdp_session()
    for process in session.send('SystemInfo.getProcessInfo')['processInfo']:
        if process['type'] == 'renderer':
            os.kill(process['id'], signal.SIGKILL)
    session.detach()
    time.sleep(.3)


def passes(page):
    """R/S, RCL 01."""
    keys(page, 'F7', 'm', '0', '1')
    page.wait_for_timeout(300)
    return float(display(page).replace(',', ''))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--file', type=Path, required=True)
    file = parser.parse_args().file
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        context = browser.new_context()
        page = opened(context, file)
        keys(page, 'Backspace', 'F4')              # clear MEMORY LOST, PRGM
        page.wait_for_timeout(1000)
        keys(page, 'Tab', 'l', '0', '0', 'Tab', 'o', '0', '1', 'Tab', 'l', '0', '1', 'Tab', 'm', '0', '0', 'F4',
             'Tab', 'p', '0', 'l', '0', '1', 'Tab', 'p', 'F7')
        page.wait_for_timeout(1500)
        kept = page.evaluate('saves')
        page.wait_for_timeout(62000)
        shown = page.evaluate('saves') - kept
        assert shown == 1, f'{shown} saves in a minute of a running program'
        crash(page)
        page = opened(context, file)
        count = passes(page)
        print(f'after a crash the program has made {count:.0f} passes')
        assert count > 250, 'the minute before the crash is lost'

        page.wait_for_timeout(2000)
        settled = page.evaluate('saves')
        page.wait_for_timeout(125000)
        still = page.evaluate('saves') - settled
        assert still == 0, f'{still} saves of a calculator that stands still'

        keys(page, 'F7')
        page.wait_for_timeout(1500)
        page.evaluate(HIDE, True)
        kept = page.evaluate('saves')
        page.wait_for_timeout(62000)
        hidden = page.evaluate('saves') - kept
        assert hidden == 1, f'{hidden} saves in a minute of a running program in a hidden page'
        browser.close()
    print('Lite, a running program: ok')


if __name__ == '__main__':
    main()
