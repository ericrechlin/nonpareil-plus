#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise text transfer and editing through the Programs tab on three ROMs."""
from pathlib import Path
from test_web_hp41_progmem import import_raws, FIXTURES
from test_web_program_loader import load_listing
from web_test_support import arguments, chromium, new_page, open_model, served

def main():
    args = arguments(__doc__)
    args.output.mkdir(parents=True, exist_ok=True)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        page.context.grant_permissions(['clipboard-read','clipboard-write'], origin=base)
        panel = page.locator('#tab-programs')
        rows = page.locator('#progmem-rows tr')
        def tab():
            page.locator('[data-tab="programs"]').click()
        def edit():
            page.click('#pm-edit-text')
            return page.locator('#pm-text')
        def cancel_switch():
            page.evaluate("() => { window.switching = nonpareilTest.openModel('34c', 'adaptive'); }")
            page.wait_for_function("document.querySelector('#confirm-dialog').open || nonpareilTest.currentModel !== '25'")
            assert page.locator('#confirm-dialog').is_visible(), 'Model switch lost a program draft'
            page.click('#confirm-cancel')
            assert not page.evaluate('switching') and page.evaluate('nonpareilTest.currentModel') == '25'
        def accept():
            page.click('#pm-accept')
            assert not page.locator('#pm-editor').is_visible(), page.locator('#pm-error').text_content()
        def import_file(data):
            with page.expect_file_chooser() as chooser:
                page.click('#pm-import')
            chooser.value.set_files({'name': 'listing.txt', 'mimeType': 'text/plain', 'buffer': data})
            page.wait_for_function("!document.querySelector('#progmem-undo').disabled")
        open_model(page,'25')
        tab()
        original = rows.all_text_contents()
        page.click('#pm-copy')
        value = page.evaluate('navigator.clipboard.readText()')
        assert value.startswith('# model: 25\n')
        box = edit()
        assert box.input_value() == value
        box.fill('model: 25\n01  99 99\n')
        cancel_switch()
        assert box.input_value() == 'model: 25\n01  99 99\n'
        page.click('#pm-accept')
        refused = page.locator('#pm-error').text_content()
        assert refused.startswith('Error: ') and refused.count('Error: ') == 1, refused
        dialog = page.locator('#pm-errors-dialog')
        assert not dialog.is_visible()   # one error: the status line holds all of it
        box.fill('model: 25\n01  99 99\n02  07\n03  98 98\n')
        page.click('#pm-accept')
        errors = dialog.locator('li').all_text_contents()
        assert [e.split(':')[0] for e in errors] == ['Line 2', 'Line 4'], errors
        assert page.locator('#pm-error').text_content().startswith('Error: Line 2:')
        page.screenshot(path=args.output / 'listing-errors.png')
        page.click('#pm-errors-close')
        box.fill('model: 55\n01  51\n')
        accept()
        assert rows.first.locator('td').nth(1).text_content() == '41'
        reopened = edit()
        converted = reopened.input_value()
        cancel_switch()
        assert reopened.is_visible() and reopened.input_value() == converted
        page.click('#pm-cancel')
        assert rows.first.locator('td').nth(1).text_content() == '41'
        page.click('#pause')
        page.click('#progmem-apply')
        assert page.locator('#progmem-status').text_content() == (
            'Error: Resume the calculator before applying program memory.')
        page.click('#pause')
        page.click('#progmem-undo')
        page.evaluate("navigator.clipboard.writeText('model: 25\\n01  99 99')")
        page.click('#pm-paste')
        page.wait_for_function("document.querySelector('#progmem-status').textContent.includes('no keycode or mnemonic')")
        assert rows.all_text_contents() == original
        page.evaluate('v => navigator.clipboard.writeText(v)', value)
        page.click('#pm-paste')
        page.wait_for_function("document.querySelector('#progmem-status').textContent.match(/import listing|already contains/)")
        rows.first.click()
        rows.first.press('F2')
        picker = rows.first.locator('input')
        assert picker.is_visible()
        panel.screenshot(path=str(args.output/'in-place-edit.png'))
        picker.fill('73')
        picker.press('Enter')
        assert rows.first.locator('td').nth(2).text_content() == '.'
        cell = rows.first.locator('td').nth(2)
        cell.dblclick()
        cell.get_by_role('searchbox').fill('ENTER')
        choices = cell.locator('select')
        assert 0 < choices.locator('option').count() < 10
        panel.screenshot(path=str(args.output/'web-mnemonic-filter.png'))
        choices.select_option(index=0)
        assert cell.text_content() != '.'
        page.click('#progmem-undo')
        assert cell.text_content() == '.'
        panel.screenshot(path=str(args.output/'program-memory-after.png'))
        with page.expect_download() as event:
            page.click('#pm-export')
        content=Path(event.value.path()).read_bytes()
        assert content.startswith(b'# model: 25\n') and b'01 73        .\n' in content
        rows.first.press('F2')
        rows.first.locator('input').fill('01')
        rows.first.locator('input').press('Enter')
        assert rows.first.locator('td').nth(2).text_content() != '.'
        with page.expect_file_chooser() as chooser:
            page.click('#pm-import')
        chooser.value.set_files({'name':'new.txt','mimeType':'text/plain','buffer':content})
        page.wait_for_function("document.querySelector('#progmem-rows tr').cells[2].textContent === '.'")
        # A calculator that cannot be read: Export, Copy and Edit as text say why.
        page.click('#pause')
        page.click('#progmem-reload')
        for button in ('#pm-export', '#pm-copy', '#pm-edit-text'):
            page.evaluate("document.querySelector('#progmem-status').textContent = ''")
            page.click(button)
            page.wait_for_function("document.querySelector('#progmem-status').textContent")
            assert page.locator('#progmem-status').text_content() == (
                'Could not read any program (the calculator paused, or PRGM step 0 was unreachable).'), button
        panel.screenshot(path=str(args.output/'web-export-unread.png'))
        page.click('#pause')
        page.click('#progmem-reload')
        print('PASS HP-25 file and clipboard round trips, atomic refusal, F2 and decimal point',flush=True)
        def download(button):
            with page.expect_download() as event:
                page.click(button)
            return event.value.suggested_filename, Path(event.value.path()).read_bytes()
        choice = page.locator('#pm-export-format')
        assert choice.locator('option').all_text_contents() == [
            'Program listing (.txt)', 'Torsten Manz format (.25)',
            'Panamatik emulator program (.txt)']
        choice.select_option('panamatik')
        name, data = download('#pm-export')
        assert name == '25.txt' and data.startswith(b'HP25\n\nPROGRAM 1\nNAME '), (name, data[:40])

        open_model(page,'15c')
        tab()
        assert choice.locator('option').evaluate_all('o => o.map(x => x.value)') == [
            'nonpareil', 'nutem', 'manz', 'rlm']
        steps = '# HP-15C Simulator program\n   000 {             } \n   001 {    42 21 11 } f LBL A\n   002 {       43 32 } g RTN\n'
        page.evaluate('v => navigator.clipboard.writeText(v)', steps)
        page.click('#pm-paste')
        page.wait_for_function("document.querySelectorAll('#progmem-rows tr').length === 2")
        choice.select_option('manz')
        name, data = download('#pm-export')
        assert name == '15c.15c' and data.startswith(b'\xff\xfe#\0 \0'), (name, data[:8])
        assert '001 {    42 21 11 } f LBL A' in data.decode('utf-16')
        choice.select_option('nutem')
        name, data = download('#pm-export')
        assert name == '15c.15Clst' and b'001-42,21,11' in data, (name, data)
        # Typed text that is not applied to the steps exports as typed.
        box = edit()
        box.fill('model: 15c\n001 43 32\n')
        choice.select_option('rlm')
        name, data = download('#pm-export')
        assert name == '15c.15c' and b'"001": "43|32"' in data and b'"002"' not in data, (name, data)
        panel.screenshot(path=str(args.output/'web-export-format.png'))
        page.click('#pm-cancel')
        print('PASS export format list: Panamatik, UTF-16 simulator file, NutEm and typed RLM',flush=True)

        page.evaluate("() => { window.switching = nonpareilTest.openModel('41cv', 'adaptive'); }")
        page.click('#discard-program')
        assert page.evaluate('switching') and page.evaluate('nonpareilTest.currentModel') == '41cv'
        page.wait_for_timeout(1500)
        import_raws(page,programs=(FIXTURES/'two-programs.raw').read_bytes())
        tab()
        assert choice.is_hidden()
        page.click('#pm-export')
        name, data = download('#pm-export-hp41uc')
        assert name == '41cv.txt' and data.startswith(b'LBL "') and b'\r\n' in data, (name, data[:60])
        print('PASS HP-41 HP41UC text export',flush=True)

        open_model(page,'95c')
        message, status = load_listing(page,b'model: 95c\nA-001  1\nA-002  62 63 d5\nC-001  7\nD-001  4\n')
        assert status == 0,message
        tab()
        # Exercise the row editor before staging a whole listing.
        def row_history(row, first, second, original, query, screenshot):
            cell = rows.nth(row).locator('td').nth(1)
            for value in [first, second]:
                cell.dblclick()
                field = cell.locator('input')
                field.fill(value)
                field.press('Enter')
                assert cell.text_content() == value
            undo = page.locator('#progmem-undo')
            redo = page.locator('#progmem-redo')
            assert undo.get_attribute('title') == f'Undo replace step {row + 1}'
            undo.focus()
            page.keyboard.press('Control+z')
            assert cell.text_content() == first
            undo.click()
            assert cell.text_content() == original and undo.is_disabled()
            redo.focus()
            page.keyboard.press('Control+y')
            assert cell.text_content() == first
            redo.click()
            assert cell.text_content() == second
            mnemonic = rows.nth(row).locator('td').nth(2)
            mnemonic.dblclick()
            mnemonic.get_by_role('searchbox').fill(query)
            options = mnemonic.locator('select option')
            assert options.count() and all(query in label for label in options.all_text_contents())
            panel.screenshot(path=str(args.output/screenshot))
            mnemonic.locator('select').select_option(index=0)
            page.click('#progmem-remove')
            undo.click()
            assert page.locator('#hp41-programs').is_disabled()
            page.click('#progmem-reload')
            assert cell.text_content() == original and undo.is_disabled() and redo.is_disabled()
        row_history(0,'2','3','1','JUMP','web-95c-rows.png')
        box=edit()
        original=box.input_value()
        assert '62 63 d5' in original.lower()
        box.fill(original.replace('A-001 1         1','A-001 2         2'))
        page.locator('#pm-editor').screenshot(path=str(args.output/'95c-edit.png'))
        accept()
        assert rows.first.locator('td').last.text_content() == '2'
        assert 'd5' in rows.nth(1).inner_text().lower()
        page.click('#progmem-apply')
        assert page.locator('#progmem-undo').is_disabled(), page.locator('#progmem-status').text_content()
        page.select_option('#hp41-programs','3')
        assert rows.first.locator('td').last.text_content() == '4'
        box=edit();box.fill('model: 95c\nA-001  5')
        page.click('#pm-accept');assert page.locator('#pm-error').text_content()
        page.click('#pm-cancel')
        assert rows.first.locator('td').last.text_content() == '4'
        box = edit()
        box.fill('model: 95c\nA-001  5\nD-001  6')
        accept()
        assert rows.first.locator('td').last.text_content() == '6'
        page.click('#progmem-apply')
        assert page.locator('#progmem-undo').is_disabled(), page.locator('#progmem-status').text_content()
        page.select_option('#hp41-programs','0')
        assert rows.count() == 1 and rows.first.locator('td').last.text_content() == '5'
        box = edit()
        box.fill('model: 95c\n')
        accept()
        assert rows.count() == 0
        page.click('#progmem-apply')
        assert page.locator('#progmem-undo').is_disabled(), page.locator('#progmem-status').text_content()
        page.select_option('#hp41-programs','2')
        assert rows.first.locator('td').last.text_content() == '7'
        page.select_option('#hp41-programs', '0')
        import_file(b'model: 95c\nC-001 9\nD-001 8\n')
        assert rows.first.locator('td').first.text_content() == 'C-001'
        panel.screenshot(path=str(args.output/'95c-named-slot-import.png'))
        page.click('#progmem-apply')
        assert page.locator('#hp41-programs').input_value() == '2'
        assert rows.first.locator('td').last.text_content() == '9'
        page.select_option('#hp41-programs', '0')
        assert rows.count() == 0
        page.select_option('#hp41-programs', '3')
        assert rows.first.locator('td').last.text_content() == '8'
        print('PASS HP-95C empty, single and multiple slot replacements, cross-slot JUMP and refusal',flush=True)

        open_model(page, '65')
        tab()
        box = edit()
        box.fill('PROG 2\n23\n11\n')
        accept()
        box = edit()
        listing = box.input_value()
        assert listing.startswith('# model: 65\n01 23') and '\n02 11' in listing, listing
        accept()
        box = edit()
        assert box.input_value() == listing
        box.fill('PROG 2\n23\n99 99')
        page.click('#pm-accept')
        assert page.locator('#pm-error').text_content()
        page.click('#pm-cancel')
        box = edit()
        assert box.input_value() == listing
        page.click('#pm-cancel')
        print('PASS HP-65 card text round trip and invalid code refusal', flush=True)
        page.click('#progmem-reload')

        open_model(page,'41cx')
        page.wait_for_timeout(1500)
        import_raws(page,programs=(FIXTURES/'two-programs.raw').read_bytes())
        tab()
        row_history(1,'12','13',rows.nth(1).locator('td').nth(1).text_content(),'SIN','web-41-rows.png')
        box=edit();source=box.input_value()
        assert '1.5 E-3' in source,source
        assert '05 END' in source and '; END' not in source, source
        box.fill(source.replace('1.5 E-3', '29.5 E-3\nSTO 00'))
        accept()
        assert '29.5 E-3' in rows.all_text_contents()[1]
        assert 'STO 00' in rows.all_text_contents()[2]
        box = edit()
        source = box.input_value()
        assert '06 END' in source, source
        page.locator('#pm-editor').screenshot(path=str(args.output/'41-edit.png'))
        box.fill(source.replace('03 STO 00\n', ''))
        accept()
        assert rows.count() == 5
        box = edit()
        source = box.input_value()
        box.fill(source.replace('29.5 E-3', 'INVALID'))
        page.click('#pm-accept')
        assert page.locator('#pm-error').text_content()
        page.click('#pm-cancel')
        box = edit()
        assert box.input_value() == source
        page.click('#pm-cancel')
        page.click('#progmem-apply')
        assert page.locator('#progmem-undo').is_disabled(), page.locator('#progmem-status').text_content()
        page.select_option('#hp41-programs','1')
        assert 'MSG' in ''.join(rows.all_text_contents())
        import_file(b'LBL "EXTRA"\nPI\nEND\n')
        panel.screenshot(path=str(args.output/'41-listing-import.png'))
        page.click('#progmem-apply')
        programs = page.locator('#hp41-programs')
        assert programs.locator('option').count() == 3
        assert 'EXTRA' in programs.locator('option:checked').inner_text()
        import_file(b'LBL "AA"\nABS\nEND\n')
        page.click('#progmem-apply')
        assert programs.locator('option').count() == 3
        assert 'AA' in programs.locator('option:checked').inner_text()
        assert 'ABS' in ''.join(rows.all_text_contents())
        programs.select_option('1')
        assert 'MSG' in ''.join(rows.all_text_contents())
        assert not page.errors,page.errors
        print('PASS HP-41 selected program edit, import append and same-name replacement',flush=True)

if __name__=='__main__':
    main()
