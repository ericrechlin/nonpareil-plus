#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check HP-41 program selection and complete editable rows against the running ROM."""
import base64
import sys
from pathlib import Path

from web_test_support import (Checks, arguments, chromium, new_page,
                              open_model, served)

check = Checks()
HERE = Path(__file__).resolve().parent
FIXTURES = HERE.parent / 'tests' / 'fixtures' / 'hp41pm'
def import_raws(page, **files):
    encoded = [[name, base64.b64encode(data).decode('ascii')] for name, data in files.items()]
    return page.evaluate("""files => {
      const m = window.nonpareilTest.module();
      return files.map(([name, data]) => {
        const path = '/' + name + '.raw';
        m.FS.writeFile(path, Uint8Array.from(atob(data), c => c.charCodeAt(0)));
        const pointer = m._malloc(m.lengthBytesUTF8(path) + 1);
        m.stringToUTF8(path, pointer, m.lengthBytesUTF8(path) + 1);
        try { return m.UTF8ToString(m._npw_raw_import(pointer)); }
        finally { m._free(pointer); }
      });
    }""", encoded)


def rows_text(page):
    return page.evaluate("""() => [...document.querySelectorAll('#progmem-rows tr')]
      .map(tr => [Number(tr.cells[0].textContent), tr.cells[2].textContent].join('\\t')).join('\\n')""")


def hold_backup(page):
    page.evaluate("""() => {
      const keep = keepReplacedState;
      keepReplacedState = async (...args) => {
        keepReplacedState = keep;
        const key = await keep(...args);
        await new Promise(resolve => { window.finishBackup = resolve; });
        return key;
      };
    }""")


def open_over_input(browser, base):
    """Typing after Open state took its backup must cancel the replacement."""
    def one(name):
        page = new_page(browser, base, width=1600)
        open_model(page, '41cx')
        page.wait_for_timeout(1500)
        import_raws(page, program=bytes.fromhex('C0 00 F2 00') + name.encode() + bytes.fromhex('25 C0 00 0D'))
        page.click('[data-tab=programs]')
        assert rows_text(page).startswith(f'1\tLBL "{name}"'), rows_text(page)
        return page

    source = one('B')
    with source.expect_download() as file:
        source.click('#state-save')
    state = file.value.path().read_bytes()
    source.context.close()
    for case in ('paste', 'key', 'unchanged'):
        page = one('A')
        page.click('#pm-edit-text')
        page.click('#settings-button')
        assert page.is_visible('#pm-text')
        hold_backup(page)
        with page.expect_file_chooser() as pick:
            page.click('#state-restore')
        pick.value.set_files({'name': 'B.nst', 'mimeType': 'application/octet-stream', 'buffer': state})
        page.wait_for_function('!!window.finishBackup', timeout=10000)
        if case == 'paste':
            page.focus('#pm-text')
            page.keyboard.insert_text('my new draft')
            draft = page.input_value('#pm-text')
            assert 'my new draft' in draft
        if case == 'key':
            page.focus('#face')
            page.keyboard.press('7', delay=120)
            page.wait_for_function("text('display_text').trim().startsWith('7')", timeout=5000)
        page.evaluate('finishBackup()')
        page.wait_for_function("""() => document.querySelector('#status').textContent.includes('cancelled') ||
            document.querySelector('#status').textContent.includes('State restored')""", timeout=5000)
        program = page.text_content('#hp41-programs')[:1]
        backups = page.evaluate("keptStateStore('readonly', store => store.count())")
        if case == 'unchanged':
            check('Open state replaces A with B and keeps a backup', program == 'B' and backups == 1, program)
        else:
            held = (page.input_value('#pm-text') == draft and
                    page.evaluate("!dispatchEvent(new Event('beforeunload', {cancelable: true}))")
                    if case == 'paste' else page.evaluate("text('display_text').trim().startsWith('7')"))
            check('Open state keeps late ' + case, held and program == 'A' and backups == 0,
                  (program, backups, page.text_content('#status')))
        page.context.close()


def import_over_draft(browser, base):
    """A DM41 dump or V41 file replaces A with B. Cancel keeps the draft. Export must name the bytes it saves."""
    import zipfile

    def one(name):
        page = new_page(browser, base)
        open_model(page, '41cx')
        page.wait_for_timeout(1500)
        data = bytes.fromhex('C0 00 F2 00') + name.encode() + bytes.fromhex('25 C0 00 0D')
        import_raws(page, program=data)
        page.click('[data-tab="programs"]')
        assert rows_text(page).startswith(f'1\tLBL "{name}"'), rows_text(page)
        return page

    def raw(page):
        page.click('#pm-export')
        with page.expect_download() as file:
            page.click('#pm-export-raw')
        return file.value.suggested_filename, file.value.path().read_bytes()

    source = one('B')
    expected = raw(source)
    with source.expect_download() as dump:
        source.click('#dump-export')
    with source.expect_download() as bundle:
        source.click('#lod-export')
    with zipfile.ZipFile(bundle.value.path()) as archive:
        lod = archive.read('calculator.lod')
    for kind, name, data in (('dump', 'B.dmp', dump.value.path().read_bytes()), ('lod', 'B.lod', lod),
                             ('lod', 'B.zip', bundle.value.path().read_bytes())):
        page = one('A')
        page.click('#pm-edit-text')

        def bring():
            with page.expect_file_chooser() as chosen:
                page.click('#' + kind + '-import')
            chosen.value.set_files({'name': name, 'mimeType': 'application/octet-stream', 'buffer': data})
            page.wait_for_timeout(750)

        # Start an import with no edits, then paste a listing while the backup waits.
        hold_backup(page)
        bring()
        page.wait_for_function("!!window.finishBackup")
        page.fill('#pm-text', 'my draft')
        page.evaluate('finishBackup()')
        page.wait_for_timeout(300)
        if not check(name + ' protects a new draft during the backup',
                     page.input_value('#pm-text') == 'my draft' and page.text_content('#hp41-programs')[:1] == 'A' and
                     page.evaluate("!dispatchEvent(new Event('beforeunload', {cancelable: true}))") and
                     not page.evaluate("keptStateStore('readonly', store => store.count())")):
            page.context.close()
            continue
        bring()
        if check(name + ' asks about Program Memory', page.locator('#discard-program').is_visible()):
            page.click('#confirm-cancel')
            check(name + ' cancelled', page.input_value('#pm-text') == 'my draft' and
                  page.text_content('#hp41-programs')[:1] == 'A' and not page.evaluate('keptStates.keys.length'))
            bring()
            page.click('#discard-program')
            page.wait_for_timeout(750)
        if page.locator('#confirm-dialog').is_visible():
            page.click('#confirm-cancel')
        if page.evaluate("!document.getElementById('pm-editor').hidden"):
            page.click('#pm-cancel')
        got = raw(page)
        check(name + ' exports B under its own name', got == expected and got[0] == 'B.raw', got)
        page.context.close()
    source.context.close()


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        open_over_input(browser, base)
        import_over_draft(browser, base)
        page = new_page(browser, base)
        open_model(page, '41cx')
        page.click('#tabs button[data-tab="programs"]')
        page.wait_for_timeout(300)

        # Empty memory: the tab is there, read-only, with no programs.
        state = page.evaluate("""() => ({
          editRow: document.getElementById('progmem-edit-row').hidden,
          apply: document.getElementById('progmem-apply').getBoundingClientRect().height > 0,
          selector: document.getElementById('hp41-programs').options.length,
          status: document.getElementById('progmem-status').textContent})""")
        check('empty-memory-editor',
              not state['editRow'] and state['apply'] and state['selector'] == 0
              and 'No programs' in state['status'], state)

        # Import two RAWs through the page's own import path (the same
        # npw_raw_import the Files tab drives), from embedded fixture bytes.
        page.wait_for_timeout(1500)            # let the boot settle first
        imported = import_raws(page, unnamed=(FIXTURES / 'unnamed.raw').read_bytes(),
                               named=(FIXTURES / 'two-programs.raw').read_bytes())
        check('raw-imports', all('mported' in message for message in imported),
              imported)
        page.click('#tabs button[data-tab="programs"]')
        page.wait_for_timeout(300)
        options = page.evaluate(
            """() => [...document.getElementById('hp41-programs').options]
                   .map(o => o.textContent)""")
        check('catalog-lists-every-program',
              len(options) == 3 and options[0].startswith('(unnamed) #1')
              and options[1].startswith('AA') and options[2].startswith('BB'),
              options)

        # The selected program's steps, in the ROM's display forms.
        state_before = page.evaluate("""() => ({
          display: window.nonpareilTest.module().UTF8ToString(
            window.nonpareilTest.module()._npw_display_text()),
          rows: document.getElementById('progmem-rows').children.length})""")
        page.select_option('#hp41-programs', '1')       # AA
        page.wait_for_timeout(200)
        listing = rows_text(page)
        want = '1\tLBL "AA"\n2\t1.5 E-3\n3\tSTO 05\n4\tGTO 03\n5\tEND'
        check('AA-listing', listing == want, listing)
        page.select_option('#hp41-programs', '2')       # BB
        page.wait_for_timeout(200)
        listing = rows_text(page)
        check('BB-listing-text-step',
              '2\t"MSG"' in listing and '3\tRCL IND T' in listing
              and '4\tFIX 4' in listing, listing)

        # Reading is a view: the calculator display and step count did not
        # move (the AA read before BB left state_before's display intact).
        state_after = page.evaluate("""() => window.nonpareilTest.module()
          .UTF8ToString(window.nonpareilTest.module()._npw_display_text())""")
        check('reading-preserves-the-calculator',
              state_after == state_before['display'],
              (state_before['display'], state_after))

        page.click('#progmem-new')
        page.locator('#progmem-new-dialog').get_by_role('button', name='Create').click()
        check('blank-name-starts-with-END', rows_text(page) == '1\tEND', rows_text(page))
        page.click('#progmem-apply')
        check('unnamed-draft-stays-selectable-after-apply',
              page.locator('#hp41-programs option:checked').text_content().startswith('(unnamed) #4')
              and rows_text(page) == '1\tEND', rows_text(page))

        # Keyboard access to the new controls.
        page.click('.panel:not([hidden]) .panel-close')
        page.keyboard.press('Tab')
        focused = page.evaluate(
            '() => document.activeElement.id || document.activeElement.tagName')
        check('program-selector-reaches-focus', focused != 'BODY', focused)
        page.screenshot(path=str(args.output / 'hp41-program-memory-41cx.png'))

        # A non-41 model keeps the editable viewer.
        open_model(page, '15c')
        page.click('#tabs button[data-tab="programs"]')
        page.wait_for_timeout(300)
        state = page.evaluate("""() => ({
          editRow: !document.getElementById('progmem-edit-row').hidden,
          selector: document.getElementById('hp41-programs').options.length,
          header: document.querySelector('#tab-programs thead').textContent})""")
        check('other-models-keep-the-editor',
              state['editRow'] and 'Key code' in state['header'], state)

        # Each stress case starts with empty firmware memory.
        page = new_page(browser, base)
        open_model(page, '41cx')
        page.wait_for_timeout(1500)
        header, end = bytes.fromhex('C0 00 F4 00'), bytes.fromhex('C0 00 0D')
        catalog = b''.join(header + f'P{i:02}'.encode('ascii') + b'\x25' + end
                           for i in range(1, 71))
        imported = import_raws(page, catalog=catalog)
        check('catalog-import', all('mported' in message for message in imported), imported)
        page.click('#tabs button[data-tab="programs"]')
        select = page.locator('#hp41-programs')
        check('catalog-beyond-64-programs', select.locator('option').count() == 70,
              select.locator('option').count())
        if select.locator('option').count() == 70:
            select.select_option('69')
            check('last-program-selectable', rows_text(page).startswith('1\tLBL "P70"'))

        page = new_page(browser, base)
        open_model(page, '41cx')
        page.wait_for_timeout(1500)
        imported = import_raws(page, long=header + b'BIG' + bytes.fromhex('A7 43') * 750 + end)
        check('long-program-import', all('mported' in message for message in imported), imported)
        page.click('#tabs button[data-tab="programs"]')
        rows = rows_text(page)
        check('complete-long-program', len(rows) > 6144 and len(rows.splitlines()) == 752 and
              rows.startswith('1\tLBL "BIG"') and rows.endswith('752\tEND'),
              (len(rows), len(rows.splitlines()), rows[-40:]))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
