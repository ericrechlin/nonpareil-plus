#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in regressions for model changes with a tool open."""
from test_web_program_loader import load_listing
from web_test_support import Checks, arguments, chromium, new_page, served


def select_model(page, model):
    page.select_option('#model-select', model)
    page.wait_for_function('m => nonpareilTest.currentModel === m', arg=model)


def programs(page, check):
    listing = b'model: 15c\n01  33\n02  34\n03  43 15\n'
    expected = ['33', '34', '43 15']
    msg, status = load_listing(page, listing)
    assert status == 0, msg
    page.click('[data-tab="programs"]')
    codes = page.locator('#progmem-rows tr td:nth-child(2)')
    assert codes.all_text_contents() == expected
    select_model(page, '11c')
    select_model(page, '15c')
    before = codes.all_text_contents()
    # Append the digit 7 and read the entire resulting listing back from the ROM.
    page.select_option('#progmem-mnemonics', '7')
    page.click('#progmem-insert')
    page.click('#progmem-apply')
    page.click('#progmem-reload')
    after = codes.all_text_contents()
    check('Append after revisiting the 15C preserves its program', after == expected + ['7'],
          f'original={expected}, visible on return={before}, ROM readback after append={after}')


def bookmark_back(page, check):
    page.click('[data-tab="debugger"]')
    page.click('#pause')
    page.get_by_role("button",name="Full register editor").click()
    page.locator('#register-rows tr[data-row="0"] input').fill('123')
    # Observe completion of the open initiated by the first hash change.
    page.evaluate("""() => {
        const original = openModel;
        openModel = (...args) => (window.pendingOpen = original(...args));
        location.hash = '35';
    }""")
    page.locator('#register-draft-dialog').wait_for()
    page.evaluate("""() => new Promise(resolve => {
        window.addEventListener('hashchange', resolve, {once:true});
        history.back();
    })""")
    assert page.evaluate('location.hash') == '#15c'
    page.click('#register-draft-discard')
    page.evaluate('window.pendingOpen')
    actual = page.evaluate('[nonpareilTest.currentModel, location.hash]')
    check('Back while deciding a register draft keeps the latest bookmark',
          actual == ['15c', '#15c'], f'after Back=#15c, after Discard={actual}')


def restore_firmware(page, check):
    page.click('[data-tab="stack"]')
    with page.expect_download() as event:
        page.click('#state-save')
    stock = event.value.path().read_bytes()
    page.select_option('#firmware-select', '15c-192')
    page.click('#confirm-firmware')
    assert page.evaluate("text('firmware_current')") == '15c-192'
    with page.expect_file_chooser() as chooser:
        page.click('#state-restore')
    chooser.value.set_files({'name': 'stock.nst', 'mimeType': 'application/xml', 'buffer': stock})
    page.wait_for_function("text('firmware_current') === '15c'")
    selected = page.input_value('#firmware-select')
    check('Restoring stock firmware updates the visible firmware selector',
          selected == '15c', f'core=15c, firmware selector={selected}')


def cards_tab(page, check):
    select_model(page, '65')
    page.click('[data-tab="cards"]')
    select_model(page, '35')
    stale = page.evaluate('''[...document.querySelectorAll('#tabs button.active')]
        .filter(b => !b.checkVisibility()).map(b => b.dataset.tab)''')
    check('No tool stays selected after leaving a card reader',
          not stale and not page.locator('#tab-cards').is_visible(), f'HP-35 stale tools={stale}')


def panamatik_toggles(page, check):
    select_model(page, '34c')
    page.select_option('#firmware-select', '34c-lp')
    page.click('#confirm-firmware')
    page.wait_for_function("text('firmware_current') === '34c-lp'")
    boxes = ('#lp-sleep-toggle', '#lp-guise-toggle')
    on_34c = [page.is_visible(box) for box in boxes]
    select_model(page, '41cx')
    on_41cx = [page.is_visible(box) for box in boxes]
    check('The Panamatik checkboxes hide on a calculator without Panamatik (34C Panamatik, then 41CX)',
          on_34c == [True, True] and on_41cx == [False, False],
          f'Disable sleep, Panamatik keys visible: 34C Panamatik={on_34c}, 41CX={on_41cx}')


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        for test in (programs, bookmark_back, restore_firmware, cards_tab, panamatik_toggles):
            page = new_page(browser, base)
            try:
                test(page, check)
            finally:
                page.context.close()
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
