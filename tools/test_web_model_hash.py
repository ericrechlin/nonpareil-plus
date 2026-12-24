#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bookmarkable model URLs and in-session continuity."""
from urllib.parse import urlsplit

from test_web import display_settled, install_helpers, wake_model
from web_test_support import Checks, arguments, chromium, served


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        context = browser.new_context()
        page = context.new_page()
        errors = []
        page.on('pageerror', lambda error: errors.append(str(error)))
        query = '?model=35&return=%2Ftools%3Fmode%3Dfull'

        def load(fragment, model):
            page.goto('about:blank')
            page.goto(base + '/index.html' + query + fragment, wait_until='domcontentloaded')
            page.wait_for_function('window.nonpareilTest?.currentModel', timeout=90000)
            check('startup-' + (fragment or 'bare'),
                  page.evaluate('window.nonpareilTest.currentModel') == model and
                  urlsplit(page.url).fragment == model and
                  urlsplit(page.url).query == query[1:], page.url)

        load('', '15c')  # a fresh browser has no saved model
        load('#95c', '95c')
        load('#01', '01')
        load('#41c', '41c')
        load('#41CX', '41cx')
        load('#19-c', '19c')
        load('#19%20-C', '19c')
        load('#%41%ZZ', '15c')
        load('#unknown', '15c')
        load('#41cv', '41cv')
        load('', '41cv')  # the saved model wins on a bare URL
        load('#15c', '15c')

        install_helpers(page)
        wake_model(page, base, '15c', 'voyager')
        page.locator('#face').focus()
        for key in ('2', 'Enter', '3', '+'):
            page.keyboard.press(key, delay=100)
        ok, screen = display_settled(page, r'5\.0000')
        check('15c-state-ready', ok, screen)

        history_length = page.evaluate('history.length')
        page.evaluate("history.replaceState({bookmarkTest: 315}, '')")
        page.select_option('#model-select', '35')
        page.wait_for_function("window.nonpareilTest.currentModel === '35'")
        check('picker-replaces-history', urlsplit(page.url).fragment == '35' and
              urlsplit(page.url).query == query[1:] and page.evaluate('history.length') == history_length and
              page.evaluate('history.state.bookmarkTest') == 315, page.url)
        page.select_option('#variant-select', 'v1')
        page.wait_for_function("window.nonpareilTest.currentSkin === 'v1'")
        check('35-appearance-shares-model-hash', urlsplit(page.url).fragment == '35')

        page.evaluate("location.hash = '15c'")
        page.wait_for_function("window.nonpareilTest.currentModel === '15c'")
        ok, screen = display_settled(page, r'5\.0000')
        check('hash-navigation-restores-target-session', ok, screen)
        page.select_option('#variant-select', 'dmstyle')
        page.wait_for_function("window.nonpareilTest.currentSkin === 'dmstyle'")
        check('dm-style-shares-model-hash', urlsplit(page.url).fragment == '15c')
        page.reload(wait_until='domcontentloaded')
        page.wait_for_function("window.nonpareilTest?.currentSkin === 'dmstyle'")
        check('bookmark-keeps-saved-appearance', urlsplit(page.url).fragment == '15c')
        # The run loop refreshes the status line. Record the firmware notice
        # when it appears, even if the next refresh beats the browser poll.
        page.evaluate("""() => {
            const status = document.querySelector('#status');
            window.firmwareNotice = '';
            const observer = new MutationObserver(() => {
                if (!status.textContent.includes('Firmware:')) return;
                window.firmwareNotice = status.textContent;
                observer.disconnect();
            });
            observer.observe(status, {childList: true});
        }""")
        page.select_option('#firmware-select', '15c-192')
        page.click('#confirm-firmware')
        page.wait_for_function('window.firmwareNotice')
        check('15c-192-shares-model-hash', urlsplit(page.url).fragment == '15c' and
              page.locator('#firmware-select').input_value() == '15c-192')
        check('no-browser-errors', not errors, errors)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
