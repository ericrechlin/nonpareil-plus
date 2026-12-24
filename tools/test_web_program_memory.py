#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Verify Program Memory editing and every mnemonic-picker option against the ROM."""
import sys

from test_web_program_loader import load_listing
from web_test_support import Checks, arguments, chromium, new_page, open_model, served


def test_15c(page, check):
    open_model(page, '15c')
    message, status = load_listing(page, b'model: 15c\n01  33\n02  34\n03  43 15\n')
    if not check('load HP-15C instructions', status == 0, message):
        return
    page.locator('[data-tab="programs"]').click()
    picker = page.locator('#progmem-mnemonics')
    rows = page.locator('#progmem-rows tr')
    check('HP-15C shows the picker', picker.is_visible() and
          not page.locator('#progmem-codes').is_visible())
    options = picker.locator('option[value]:not([value=""])').evaluate_all(
        '(options) => options.map(option => [option.value, option.textContent])')
    labels = dict(options)
    check('catalog includes 700 distinct stored instructions', len(options) == len(labels) == 700)
    for code, label in {
        '33': 'R↓', '43 33': 'g R↑', '34': 'X⇄Y', '43 15': 'g ∆%', '11': '√',
        '43 10': 'g x≤y?', '43 30 6': 'g TEST 6 (x≠y?)', '42 20 11': 'f INTEGRATE A',
        '45 23 11': 'RCL DIM A', '44 11 u': 'STO A (USER)',
    }.items():
        check('picker label for ' + code, labels.get(code) == f'{code}: {label}', labels.get(code))
    check('operands required and non-stored keys omitted',
          not any(code in labels for code in ('22', '42 20', '42 33', '43 31', '44')))

    rows.first.click()
    check('row selection matches the picker', picker.input_value() == '33')
    picker.select_option('43 33')
    page.click('#progmem-change')
    picker.select_option('44 11 u')
    page.click('#progmem-insert')
    page.click('#progmem-apply')
    status = page.evaluate('window.nonpareilTest.module()._npw_progmem_status()')
    check('apply verifies both edits on the HP-15C', status == 0,
          page.locator('#progmem-status').text_content())
    page.click('#progmem-reload')
    check('readback preserves the USER step and the Unicode mnemonics',
          rows.locator('td:nth-child(2)').all_text_contents() == ['44 11 u', '43 33', '34', '43 15']
          and rows.locator('td:nth-child(3)').all_text_contents() ==
          ['STO A (USER)', 'g R↑', 'X⇄Y', 'g ∆%'])
    check('reload clears the picker selection', picker.input_value() == '')
    test_catalog_roundtrip(page, check, '15c', list(labels))


def test_catalog_roundtrip(page, check, model, values, title=None):
    # Keep each batch below the original 15C and Woodstock program capacities.
    failed = []
    for offset in range(0, len(values), 32):
        lines = [f'model: {model}'] + [f'{n:02}  {code}'
                                 for n, code in enumerate(values[offset:offset + 32], start=1)]
        result = page.evaluate("""listing => {
          const module = window.nonpareilTest.module();
          const length = module.lengthBytesUTF8(listing) + 1;
          const ptr = module._malloc(length);
          try {
            module.stringToUTF8(listing, ptr, length);
            const message = module.UTF8ToString(module._npw_program_load(ptr, 1));
            return module._npw_program_status() ? message : '';
          } finally {
            module._free(ptr);
          }
        }""", '\n'.join(lines) + '\n')
        if result:
            failed.append(f'Catalog offsets {offset}–{offset + 31}: {result}')
    check(f'every {title or model} picker instruction round-trips through the ROM', not failed,
          '\n'.join(failed))



def test_voyager_catalogs(page, check):
    cases = {
        '10c': (232, {
            '4': '4', '5': '5', '6': '6', '20': '×', '22 79': 'GTO 79', '26': 'EEX', '33': 'R↓', '34': 'X⇄Y',
            '42 4': 'f DEG', '42 5': 'f RAD', '42 6': 'f GRD', '42 26': 'f n!',
            '42 10': 'f x≤y?', '42 20': 'f x=0?', '44 20 9': 'STO × 9',
        }, ('22 80', '43 33', '45 .1')),
        '11c': (255, {
            '22 11': 'GTO A', '42 21 15': 'f LBL E', '42 30': 'f x≠y?',
            '43 30': 'g x≠0?', '43 33': 'g R↑', '44 10 24': 'STO ÷ (i)',
            '44 36': 'STO RAN#', '45 .9': 'RCL .9',
        }, ('22 79', '42 8 8', '43 4 2', '44 10 .9')),
        '12c': (255, {
            '24': '∆%', '42 2': 'f FIX 2', '42 21': 'f BOND PRICE', '42 48': 'f SCI',
            '43 21': 'g √', '43 26': 'g ∆DYS', '43 33 99': 'g GTO 99',
            '44 11': 'STO n', '44 48 9': 'STO .9', '45 48 0': 'RCL .0',
            '45 43 11': 'RCL 12×', '45 43 12': 'RCL 12÷', '45 43 14': 'RCL CFj', '45 43 15': 'RCL Nj',
        }, ('43 33', '44 40 5', '45 20 0')),
        '16c': (243, {
            'b': 'B', '21 32': 'GSB I', '42 b': 'f SR', '42 36 7': 'f WINDOW 7',
            '43 22 d': 'g LBL D', '43 25': 'g √', '43 33': 'g R↑', '43 48': 'g x≠0?',
            '44 .b': 'STO .B', '45 .F': 'RCL .F',
        }, ('42 36 8', '43 22 32', '43 4 6')),
    }
    variants = {'12c': ['12c-improved'], '16c': ['16c-extended', '16c-plus']}
    picker = page.locator('#progmem-mnemonics')
    firmware = page.locator('#firmware-select')
    for model, (total, expected, omitted) in cases.items():
        open_model(page, model)
        for variant in [model, *variants.get(model, [])]:
            if variant != model:
                firmware.select_option(variant)
                page.click('#confirm-firmware')
                check(f'{variant} firmware is active', firmware.input_value() == variant)
            page.locator('[data-tab="programs"]').click()
            options = picker.locator('option[value]:not([value=""])').evaluate_all(
                '(options) => options.map(option => [option.value, option.textContent])')
            labels = dict(options)
            check(f'{variant} shows {total} distinct instructions',
                  picker.is_visible() and len(options) == len(labels) == total)
            check(f'{variant} displays its own codes, labels and operand ranges',
                  all(labels.get(code) == f'{code}: {label}' for code, label in expected.items())
                  and all(code not in labels for code in omitted),
                  {code: labels.get(code) for code in expected})
            test_catalog_roundtrip(page, check, model, list(labels), title=variant)


def test_16c_hex_edit(page, check):
    open_model(page, '16c')
    message, status = load_listing(page, b'model: 16c\n01  44 .D\n')
    if not check('16c loads a dotted hexadecimal register in uppercase', status == 0, message):
        return
    page.locator('[data-tab="programs"]').click()
    row = page.locator('#progmem-rows tr').first
    row.click()
    picker = page.locator('#progmem-mnemonics')
    check('16c selects the ROM spelling of the register', picker.input_value() == '44 .d')
    picker.select_option('44 .b')
    page.click('#progmem-change')
    page.click('#progmem-apply')
    status = page.evaluate('window.nonpareilTest.module()._npw_progmem_status()')
    check('16c applies the picker edit and reads back the dotted register',
          status == 0 and row.locator('td').all_text_contents()[1:] == ['44 .b', 'STO .B'],
          page.locator('#progmem-status').text_content())


def test_19c_catalog(page, check):
    open_model(page, '19c')
    page.locator('[data-tab="programs"]').click()
    picker = page.locator('#progmem-mnemonics')
    options = picker.locator('option[value]:not([value=""])').evaluate_all(
        '(options) => options.map(option => [option.value, option.textContent])')
    labels = dict(options)
    check('19c shows 237 distinct instructions',
          picker.is_visible() and len(options) == len(labels) == 237)
    formats = {'16 13 02': 'f FIX 2', '16 14 02': 'f SCI 2', '16 15 02': 'f ENG 2'}
    check('19c picker names the ROM display formats',
          all(labels.get(code) == f'{code}: {label}' for code, label in formats.items()),
          {code: labels.get(code) for code in formats})
    expected = {'11': 'X⇄Y', '12': 'R↓', '13 12': 'GSB i', '16 31': 'f x≤y?',
                '16 45': 'f PRT Σ', '16 53': 'f √x', '16 65': 'f PRT STK',
                '25 65': 'g SPACE', '45 31 .5': 'STO − .5', '45 51 12': 'STO × i',
                '55 35': 'RCL Σ+', '65': 'PRT X'}
    check('19c displays printer instructions, Unicode and arithmetic register operands',
          all(labels.get(code) == f'{code}: {label}' for code, label in expected.items())
          and all(code not in labels for code in ('45 31 .6', '45 51', '25 14')),
          {code: labels.get(code) for code in expected})
    test_catalog_roundtrip(page, check, '19c', list(labels))


def test_spice_catalogs(page, check):
    cases = [
        (('33e', '33c'), 250, {
            '13 00': 'GTO 00', '13 49': 'GTO 49', '12 01': 'GSB 01',
            '14 0': 'f √x', '14 41': 'f x≤y?', '15 22': 'g RAD', '24 25': 'RCL Σ+',
        }, ('12 00', '13 50', '23 8')),
        (('34c',), 255, {
            '13 14 23': 'GSB I', '22 14 23': 'GTO I', '14 72 11': 'f INTEGRATE A',
            '14 73 12': 'f SOLVE B', '15 7': 'g SIN⁻¹', '23 .9': 'STO .9',
            '23 51 24': 'STO + (i)', '24 14 74': 'RCL Σ+', '25 51 3': 'h SF 3',
        }, ('14 72 4', '23 51 .0', '25 51 4')),
        (('38e', '38c'), 256, {
            '25 7 00': 'g GTO 00', '25 7 99': 'g GTO 99', '24 4': 'f FIX 4',
            '24 21': 'f √x', '25 5': 'g x≤y?', '21 11': 'STO n', '22 73 9': 'RCL .9',
        }, ('25 7 100', '21 41 7', '21 .9')),
    ]
    picker = page.locator('#progmem-mnemonics')
    for models, total, expected, omitted in cases:
        for model in models:
            open_model(page, model)
            page.locator('[data-tab="programs"]').click()
            options = picker.locator('option[value]:not([value=""])').evaluate_all(
                '(options) => options.map(option => [option.value, option.textContent])')
            labels = dict(options)
            check(f'{model} shows {total} distinct instructions',
                  picker.is_visible() and len(options) == len(labels) == total)
            check(f'{model} displays the ROM’s operands and their mnemonics',
                  all(labels.get(code) == f'{code}: {label}' for code, label in expected.items())
                  and all(code not in labels for code in omitted),
                  {code: labels.get(code) for code in expected})
            test_catalog_roundtrip(page, check, model, list(labels))


def test_spice_branch_edits(page, check):
    cases = {'33c': (['13 05', '12 04'], ['13 04', '12 03'], ['GTO 04', 'GSB 03']),
             '38c': (['25 7 05', '25 7 04'], ['25 7 04', '25 7 03'], ['g GTO 04', 'g GTO 03'])}
    for model, (initial, shifted, labels) in cases.items():
        open_model(page, model)
        lines = [f'model: {model}', f'01  {initial[0]}', f'02  {initial[1]}', '03  3', '04  4', '05  5']
        message, status = load_listing(page, ('\n'.join(lines) + '\n').encode())
        if not check(f'{model} loads a program with absolute branches', status == 0, message):
            continue
        page.locator('[data-tab="programs"]').click()
        rows = page.locator('#progmem-rows tr')
        rows.nth(2).click()
        page.click('#progmem-remove')
        check(f'{model} structural deletion updates both target codes and labels',
              rows.locator('td:nth-child(2)').all_text_contents()[:2] == shifted
              and rows.locator('td:nth-child(3)').all_text_contents()[:2] == labels)
        page.click('#progmem-apply')
        status = page.evaluate('window.nonpareilTest.module()._npw_progmem_status()')
        check(f'{model} writes back both new absolute targets',
              status == 0 and rows.locator('td:nth-child(2)').all_text_contents()[:2] == shifted
              and rows.locator('td:nth-child(3)').all_text_contents()[:2] == labels,
              page.locator('#progmem-status').text_content())


def test_55_catalog(page, check):
    open_model(page, '55')
    listing = b'model: 55\n01.  31\n02.  12\n03.  32\n04.  12\n05.  31\n06.  -09\n07.  84\n'
    message, status = load_listing(page, listing)
    if not check('55 loads the separate shifts and conditional branch', status == 0, message):
        return
    page.locator('[data-tab="programs"]').click()
    picker = page.locator('#progmem-mnemonics')
    options = picker.locator('option[value]:not([value=""])').evaluate_all(
        '(options) => options.map(option => [option.value, option.textContent])')
    labels = dict(options)
    check('55 shows 82 distinct stored instructions',
          picker.is_visible() and len(options) == len(labels) == 82)
    check('55 offers one choice per stored step',
          labels.get('31') == '31: f' and labels.get('32') == '32: g'
          and labels.get('-49') == '-49: GTO 49'
          and all(code not in labels for code in ('15', '25', '35', '-50', '31 42')))
    rows = page.locator('#progmem-rows tr')
    check('55 mnemonic column accounts for preceding shifts',
          rows.locator('td:nth-child(3)').all_text_contents()[:6] ==
          ['f', 'f sin', 'g', 'g sin⁻¹', 'f', 'f x≤y? GTO 09'])
    rows.nth(5).click()
    check('55 picker names branches using the preceding shift',
          picker.locator('option[value="-01"]').text_content() == '-01: f x≤y? GTO 01')
    rows.nth(3).click()
    check('55 picker names the active g function',
          picker.locator('option[value="13"]').text_content() == '13: g cos⁻¹')
    rows.nth(1).click()
    check('55 picker names the active f function',
          picker.locator('option[value="42"]').text_content() == '42: f √x')
    picker.select_option('42')
    page.click('#progmem-change')
    page.click('#progmem-apply')
    status = page.evaluate('window.nonpareilTest.module()._npw_progmem_status()')
    check('55 applies the shift and selected key as separate steps',
          status == 0 and rows.nth(1).locator('td').all_text_contents()[1:] == ['42', 'f √x'],
          page.locator('#progmem-status').text_content())
    test_catalog_roundtrip(page, check, '55', list(labels))


def test_woodstock_catalogs(page, check):
    picker = page.locator('#progmem-mnemonics')
    for model, total in (('25', 193), ('25c', 193), ('29c', 232)):
        open_model(page, model)
        page.locator('[data-tab="programs"]').click()
        options = picker.locator('option[value]:not([value=""])').evaluate_all(
            '(options) => options.map(option => [option.value, option.textContent])')
        labels = dict(options)
        check(f'{model} shows {total} distinct instructions',
              picker.is_visible() and len(options) == len(labels) == total)
        expected = {'21': 'X⇄Y', '22': 'R↓'}
        if model == '29c':
            expected.update({'14 63': 'f √x', '15 13 05': 'g LBL 5',
                             '23 51 .5': 'STO + .5', '23 61 22': 'STO × i',
                             '13 22': 'GTO i', '24 25': 'RCL Σ+'})
            bad = ('14 02', '13 49', '24 .6')
        else:
            expected.update({'14 02': 'f √x', '14 51': 'f x≥y?',
                             '23 51 07': 'STO + 7', '13 49': 'GTO 49'})
            bad = ('14 63', '13 50', '23 08')
        check(f'{model} displays its own codes, labels and operand ranges',
              all(labels.get(code) == f'{code}: {label}' for code, label in expected.items())
              and all(code not in labels for code in bad),
              {code: labels.get(code) for code in expected})
        test_catalog_roundtrip(page, check, model, list(labels))
    open_model(page, '35')
    check('model switch hides the picker on a non-programmable calculator',
          not picker.is_visible() and not page.locator('[data-tab="programs"]').is_visible())


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '25c')
        listing = b'''model: 25c
01  GTO 05  13 05
02  GTO 03  13 03
03  3  3
04  4  4
05  5  5
'''
        message, status = load_listing(page, listing)
        if not check('load a program with absolute branches', status == 0, message):
            return check.finish()

        page.locator('[data-tab="programs"]').click()
        rows = page.locator('#progmem-rows tr')
        rows.nth(4).wait_for()
        before = rows.all_text_contents()
        rows.nth(2).click()
        page.click('#progmem-remove')
        message = page.locator('#progmem-status').text_content()
        check('refuse to remove a branch target', 'branches to step 3' in message, message)
        check('refused deletion preserves all draft rows and earlier branches',
              rows.all_text_contents() == before)

        rows.first.click()
        page.locator('#progmem-mnemonics').select_option('07')
        page.click('#progmem-change')
        check('change the first step', rows.first.locator('td').nth(1).text_content() == '07')
        page.click('#progmem-apply')
        status = page.evaluate('window.nonpareilTest.module()._npw_progmem_status()')
        check('apply verifies the edited program', status == 0,
              page.locator('#progmem-status').text_content())
        page.click('#progmem-reload')
        code = rows.first.locator('td').nth(1).text_content()
        check('applied program reads back as the HP-25C displays it', code == '07', repr(code))
        check('other steps remained intact', rows.all_text_contents()[1:] == before[1:])
        test_15c(page, check)
        test_voyager_catalogs(page, check)
        test_16c_hex_edit(page, check)
        test_19c_catalog(page, check)
        test_55_catalog(page, check)
        test_spice_catalogs(page, check)
        test_spice_branch_edits(page, check)
        test_woodstock_catalogs(page, check)
        check('no browser errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
