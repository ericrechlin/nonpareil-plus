#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The On top window opens with the calculator alone, never scrolls, and gives the tab its panels back: no question,
and an edit not yet applied stays as it is. Chromium (visible scroll bars) and Firefox."""
import argparse
import sys
from pathlib import Path

from playwright.sync_api import sync_playwright

from check_saved import wait_for

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from test_web_on_top_panels import FACE, OPENS, SCROLLS, SIZE  # noqa: E402

SHOWN = "() => [...document.querySelectorAll('#sidebars aside')].filter(e => e.getClientRects().length).map(e => e.id)"
LITE_SCROLLS = SCROLLS.replace("'.panel, ", "'aside, #status, ")
ASKED = "() => !!document.querySelector('dialog[open]')"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--file', type=Path, required=True)
    parser.add_argument('--cards', type=Path, required=True, help='the page of a calculator with a card reader')
    args = parser.parse_args()
    failures = []

    def check(ok, *what):
        print('PASS' if ok else 'FAIL', *what)
        if not ok:
            failures.append(what)

    def on_top(page):
        with page.context.expect_page() as opened:
            page.click('#on-top')
        small = opened.value
        small.wait_for_selector('#face')
        small.set_viewport_size(SIZE)
        small.wait_for_timeout(600)
        return small

    def back(page):
        page.evaluate('small.close()')
        page.wait_for_selector('#face')
        page.wait_for_timeout(400)

    with sync_playwright() as playwright:
        for kind in (playwright.chromium, playwright.firefox):
            name = kind.name
            options = {} if name == 'firefox' else {'ignore_default_args': ['--hide-scrollbars'],
                'args': ['--disable-features=OverlayScrollbar,FluentOverlayScrollbar']}
            browser = kind.launch(**options)
            page = browser.new_context(viewport={'width': 1400, 'height': 900}).new_page()
            page.add_init_script(OPENS)
            page.goto(args.file.resolve().as_uri())
            wait_for(page, "document.body.dataset.ready === 'true'", 90)

            small = on_top(page)
            alone = small.evaluate(FACE)
            back(page)
            page.click('#stack-link')
            page.click('#programs-link')
            page.fill('#program-text', 'UNFINISHED')
            small = on_top(page)
            check(small.evaluate(SHOWN) == [], name, 'the calculator opens alone', small.evaluate(SHOWN))
            check(small.evaluate(FACE) == alone, name, 'in the same size and place', alone, small.evaluate(FACE))
            check(not small.evaluate(ASKED), name, 'without a question')
            check(not small.evaluate(LITE_SCROLLS), name, 'nothing scrolls', small.evaluate(LITE_SCROLLS))
            small.click('#collapse-header')
            small.wait_for_timeout(300)
            check(not small.evaluate(LITE_SCROLLS), name, 'nor without the toolbar', small.evaluate(LITE_SCROLLS))
            small.click('#expand-header')
            back(page)
            check(page.evaluate(SHOWN) == ['stack', 'programs'] and not page.evaluate(ASKED), name,
                  'the tab shows its panels again', page.evaluate(SHOWN))
            check(page.locator('#program-text').input_value() == 'UNFINISHED', name, 'with the edit')

            small = on_top(page)
            face = small.evaluate(FACE)
            small.click('#programs-link')
            small.wait_for_timeout(300)
            check(small.evaluate(SHOWN) == ['programs'] and not small.evaluate(ASKED) and
                  small.locator('#program-text').input_value() == 'UNFINISHED', name, 'opened there, the edit is there too',
                  small.evaluate(SHOWN))
            check(small.evaluate(FACE) == face and not small.evaluate(LITE_SCROLLS), name,
                  'the panel lies over the calculator, which keeps its size', face, small.evaluate(FACE))
            small.click('#programs-link')
            small.click('#confirm [value=accept]')
            small.wait_for_timeout(300)
            check(small.evaluate(SHOWN) == [], name, 'and closes after its question', small.evaluate(SHOWN))
            small.click('#stack-link')
            check(small.evaluate(SHOWN) == ['stack'], name, 'another opens', small.evaluate(SHOWN))
            small.keyboard.press('Escape')
            small.wait_for_timeout(200)
            check(small.evaluate(SHOWN) == [] and small.evaluate('document.activeElement.id') == 'face', name,
                  'Escape closes it', small.evaluate(SHOWN), small.evaluate('document.activeElement.id'))
            back(page)
            check(sorted(page.evaluate(SHOWN)) == ['programs', 'stack'] and
                  page.locator('#program-text').input_value() != 'UNFINISHED', name,
                  'the tab has both again, the discarded edit is gone', page.evaluate(SHOWN))
            page.context.close()

            page = browser.new_context(viewport={'width': 1400, 'height': 900}).new_page()
            page.add_init_script(OPENS)
            page.goto(args.cards.resolve().as_uri())
            wait_for(page, "document.body.dataset.ready === 'true'", 90)
            page.click('#cards-link')
            chosen = "() => cardList.selectedIndex"
            wait_for(page, 'cardList.length > 3', 30)
            page.evaluate("() => { cardList.selectedIndex = 3; cardList.dispatchEvent(new Event('change')); }")
            small = on_top(page)
            small.click('#cards-link')
            small.wait_for_timeout(500)
            check(small.evaluate(SHOWN) == ['cards'] and page.evaluate(chosen) == 3, name,
                  'a card stays selected when its panel is opened there', page.evaluate(chosen))
            back(page)
            check(page.evaluate(SHOWN) == ['cards'] and page.evaluate(chosen) == 3, name, 'and in the tab',
                  page.evaluate(chosen))
            browser.close()
    print('FAIL' if failures else 'PASS', 'on top')
    return bool(failures)


if __name__ == '__main__':
    raise SystemExit(main())
