#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in regressions for model changes with a tool open."""
from test_web_hp41_progmem import import_raws, FIXTURES
from test_web_program_loader import load_listing
from web_test_support import Checks, arguments, choose_state, chromium, new_page, served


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


def register_restore(page, check):
    with page.expect_download() as event:
        page.evaluate("$('state-save').click()")
    page.click('[data-tab="debugger"]')
    page.click('#pause')
    page.get_by_role('button', name='Full register editor').click()
    field = page.locator('#register-rows tr[data-row="0"] input')
    field.fill('123')
    choose_state(page, event.value.path().read_bytes())
    page.wait_for_selector('#register-draft-dialog[open]')
    message = page.text_content('#register-draft-message')
    check('Same-model register question names the restore', 'before restoring calculator state.' in message, message)
    page.click('#register-draft-cancel')
    check('Cancel restore keeps the draft', field.input_value() == '123')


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


def clearing_draft(page, check, action):
    if action == 'hp41-new':
        select_model(page, '41cx')
    page.click('[data-tab="debugger"]')
    page.click('#pause')
    page.get_by_role('button', name='Full register editor').click()
    field = page.locator('#register-rows tr[data-row="0"] input')
    field.fill('123')
    before = page.evaluate('registerView.generation')
    for discard in (False, True):
        if action == 'firmware':
            page.select_option('#firmware-select', '15c-ce')
        else:
            page.click('#' + action)
            if action == 'factory-reset' and page.is_visible('#confirm-new'):
                page.click('#confirm-new')
        page.wait_for_selector('#discard-memory:visible, #register-draft-apply:visible')
        buttons = page.locator('dialog[open] #confirm-buttons button:visible, #register-draft-dialog button:visible')
        labels = buttons.all_text_contents()
        if not check(action + ' offers only Discard edits and Cancel',
                     labels == ['Discard edits', 'Cancel'] and
                     'Full register editor' in page.text_content('#confirm-message') and
                     page.evaluate("document.activeElement.id === 'confirm-cancel'"), labels):
            return
        if not discard:
            page.keyboard.press('Enter')
            page.wait_for_selector('#confirm-dialog', state='hidden')
            check(action + ' Cancel keeps the draft', field.input_value() == '123' and
                  page.evaluate('registerView.generation') == before)
    page.click('#discard-memory')
    if action != 'factory-reset':
        page.click('#confirm-firmware' if action == 'firmware' else '#confirm-new-keep')
    page.wait_for_function('old => registerView.generation !== old', arg=before)
    check(action + ' clears the draft only after confirmation', page.evaluate('!registerDirtyFields().length'))


def firmware_draft(page, check):
    select_model(page, '80')
    page.click('[data-tab="debugger"]')
    page.click('[data-tab="stack"]')
    page.locator('#stack-edit-mode').check()
    y = page.locator('#stack-levels label').filter(has_text='Y').locator('input')
    y.fill('123.5')
    before = page.evaluate('registerView.generation')
    for answer in ('confirm-cancel', 'discard-memory'):
        page.select_option('#firmware-select', '80-regular')
        page.wait_for_selector('#discard-memory')
        assert 'Stack and registers' in page.text_content('#confirm-dialog')
        page.click('#' + answer)
        if answer == 'confirm-cancel':
            page.wait_for_function("$('firmware-select').value === '80'")
            check('Cancel keeps the HP-80 firmware and draft', y.input_value() == '123.5' and
                  page.evaluate("text('firmware_current') === '80' && stackHasEdits()"))
    page.click('#confirm-firmware')
    page.wait_for_function("text('firmware_current') === '80-regular'")
    check('Both tools show the second HP-80 firmware',
          page.is_visible('#tab-debugger') and page.is_visible('#tab-stack') and
          y.evaluate(r"""(field, before) => !stackHasEdits() && field.value !== '123.5' &&
              text('register_fields').split('\n').includes('S\tY\t' + field.value) &&
              registerView.generation !== before && registerView.generation === registerSnapshot().generation""", before))


def panamatik_draft(page, check):
    select_model(page, '25')
    page.select_option('#firmware-select', '25-lp')
    page.click('#confirm-firmware')
    page.wait_for_function("text('firmware_current') === '25-lp'")
    # The LP board has too many raw registers for the full register
    # editor. Use Program Memory, which really can have a draft here.
    page.evaluate("""() => {
        window.boardTick = n => { for (let i = 0; i < n; ++i) cCall('tick', 0.01); };
        window.boardKey = (key, ticks) => {
            cCall('key', key, 1); boardTick(ticks); cCall('key', key, 0); boardTick(40);
            return text('display_text');
        };
        cCall('pause', 0);
        boardTick(250);
        // Clear the power-up message with CLx (Backspace).
        boardKey(8, 18);
        boardKey(8, 18);
    }""")
    page.click('[data-tab="programs"]')
    page.click('#pm-edit-text')
    page.fill('#pm-text', 'UNFINISHED')
    trace = page.evaluate("""() => {
        cCall('pause', 0);
        // Hold 1, press + for the HP-27, then ENTER.
        const trace = [text('display_text'), boardKey(49, 390), boardKey(43, 18), boardKey(13, 18)];
        boardTick(400);
        return trace.concat([text('active_model'), text('display_text')]);
    }""")
    print('LP switch', trace, flush=True)
    assert '25E LP' in trace[1] and '27E LP' in trace[2] and trace[-2] == '27', trace
    page.wait_for_function("panelModel === '27'", timeout=8000)
    page.wait_for_timeout(500)
    value = page.input_value('#pm-text')
    check('LP switch keeps the earlier calculator draft read-only',
          value == 'UNFINISHED' and page.is_visible('#pm-text') and
          not page.is_editable('#pm-text') and page.is_disabled('#pm-accept') and
          '25' in page.text_content('#tab-programs'), value)
    discard = page.locator('#tab-programs').get_by_role('button', name='Discard edits')
    if discard.is_visible():
        discard.click()
        check('Discard closes the unsupported editor', not page.is_visible('#tab-programs'))


def module_draft(page, check):
    select_model(page, '41cx')
    page.wait_for_timeout(1500)
    import_raws(page, programs=(FIXTURES / 'two-programs.raw').read_bytes())
    page.click('[data-tab="programs"]')
    page.click('#pm-edit-text')
    source = page.input_value('#pm-text')
    assert '1.5 E-3' in source, source
    page.fill('#pm-text', source.replace('1.5 E-3', '29.5 E-3\nSTO 00'))
    page.click('#pm-accept')
    rows = page.locator('#progmem-rows tr')
    before = rows.all_text_contents()
    assert 'STO 00' in before[2], before
    page.evaluate("""async () => {
        const name = '82143a.mod', data = await fetchModule(name);
        $('module-port').value = '1';
        window.installed = false;
        plugModule(name, data, modelGeneration).then(note => window.installed = note);
    }""")
    page.wait_for_function("window.installed !== false || $('confirm-dialog').open", timeout=8000)
    if page.is_visible('#confirm-module'):
        page.click('#confirm-module')
    page.wait_for_function("!!window.installed", timeout=8000)
    check('HP-41 steps survive installing a printer', rows.all_text_contents() == before, rows.all_text_contents())


def navigation_only(page, check):
    select_model(page, '41cx')
    page.click('[data-tab="debugger"]')
    page.evaluate("""() => {
        for (const id of ['mem-index', 'mem-flag', 'mem-xm', 'bp-add-text', 'inspect-address',
                          'dbg-count', 'trace-first', 'trace-bank', 'trace-last']) {
            $(id).value = '1';
            $(id).dispatchEvent(new Event('input', {bubbles:true}));
        }
        $('inspect-ram').click();
        $('mem-read').click();
        nonpareilTest.openModel('35', 'adaptive');
    }""")
    page.wait_for_function("$('confirm-dialog').open || nonpareilTest.currentModel === '35'")
    check('Looking up a location does not ask about edits', not page.is_visible('#confirm-dialog'))


def inspect_draft(page, check):
    page.click('[data-tab="debugger"]')
    with page.expect_download() as event:
        page.evaluate("$('state-save').click()")
    data = event.value.path().read_bytes()
    page.evaluate("$('machine-inspect').open = true")
    page.fill('#inspect-address', '002A')
    page.fill('#inspect-value', '123')
    def pair():
        return [page.input_value('#inspect-' + id_) for id_ in ('address', 'value')]
    page.evaluate('refreshCapabilities()')
    choose_state(page, data)
    page.wait_for_function("$('confirm-dialog').open || $('inspect-address').value === '0000'")
    if not check('Restore asks about Inspect execution and memory',
                 'Inspect execution and memory' in page.text_content('#confirm-dialog') and
                 page.is_visible('#discard-memory'), pair()):
        return
    page.click('#confirm-cancel')
    check('Cancel keeps RAM address and value together', pair() == ['002A', '123'], pair())
    choose_state(page, data)
    page.click('#discard-memory')
    page.wait_for_function("$('inspect-address').value === '0000'")
    check('Discard clears RAM value with its address', pair() == ['0000', ''], pair())


def all_tool_drafts(page, check):
    select_model(page, '41cx')
    for name in ('debugger', 'stack', 'programs'):
        if not page.is_visible('#tab-' + name):
            page.click('[data-tab="' + name + '"]')
    page.evaluate("""() => {
        document.getElementById('pm-edit-text').click();
        selectRegisterPage(-1);
    }""")
    fields = [('#pm-text', 'UNFINISHED', 'Program memory'),
              ('#mem-alpha', 'BENCH NOTES', 'Memory Editor ALPHA'),
              ('#mem-index', '12', 'Memory Editor RAM'),
              ('#inspect-address', '002A', 'Inspect execution and memory'),
              ('#inspect-value', '123', 'Inspect execution and memory'),
              ('#mem-value', '456', 'Memory Editor RAM'),
              ('#register-rows tr[data-row="0"] input', '123', 'Full register editor'),
              ('#stack-levels input', '987', 'Stack and registers')]
    for selector, value, _ in fields:
        page.locator(selector).first.evaluate("""(field, value) => {
            field.value = value;
            field.dispatchEvent(new Event('input', {bubbles:true}));
        }""", value)
    # X hides a panel. Reopen it once, then switch with the panel hidden.
    for name in ('programs', 'stack', 'debugger'):
        page.evaluate("n => { closePanel(n); showPanel(n); closePanel(n); }", name)
    page.evaluate('refreshCapabilities()')
    page.evaluate("() => { window.switching = nonpareilTest.openModel('35', 'adaptive'); }")
    page.wait_for_selector('#confirm-dialog[open]')
    message = page.text_content('#confirm-dialog')
    page.click('#confirm-cancel')
    assert not page.evaluate('switching')
    for selector, value, name in fields:
        actual = page.locator(selector).first.input_value()
        check(name + ' survives refresh and Cancel', name in message and actual == value, (message, actual))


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
        for test in ('firmware', 'factory-reset', 'hp41-new', inspect_draft, navigation_only, module_draft, panamatik_draft, all_tool_drafts,
                     programs, register_restore, bookmark_back, restore_firmware, firmware_draft, cards_tab, panamatik_toggles):
            page = new_page(browser, base, width=2500 if test in (all_tool_drafts, firmware_draft) else 1400)
            try:
                page.set_default_timeout(10000)
                if isinstance(test, str):
                    clearing_draft(page, check, test)
                else:
                    test(page, check)
                assert not page.errors, page.errors
            except Exception as error:
                check(test if isinstance(test, str) else test.__name__, False, (repr(error), page.errors))
            finally:
                page.context.close()
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
