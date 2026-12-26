#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check program pointer navigation, command focus and listing columns in a running Web build."""
import re

from web_test_support import arguments, chromium, click_key, display, new_page, open_model, served, until
from test_web_program_loader import load_listing


LISTING_15C = b'model: 15c\n001  2  02\n002  ENTER  36\n003  3  03\n004  +  40\n005  ReIm  42 30\n006  R/S  31\n'


def tables(page, name, output, hp41=False):
    """Program Memory and the Program Debugger list the same steps, under the same header row and in the same fonts."""
    read = """selector => [...document.querySelectorAll(selector + ' tr')].map(row => [...row.cells].slice(-3)
        .map(cell => [cell.textContent, getComputedStyle(cell).fontFamily, getComputedStyle(cell).textAlign]))"""
    size = """selector => [...document.querySelectorAll(selector + ' tr')].map(row => {
        const cell = row.cells[row.cells.length - 1], style = getComputedStyle(cell), box = row.getBoundingClientRect();
        return [Math.round(box.height * 100) / 100, style.padding, style.verticalAlign, style.fontSize, style.fontWeight]; })"""
    page.locator('[data-tab="programs"]').click()
    page.locator('#progmem-rows tr').first.wait_for()
    memory_size = page.evaluate(size, '#progmem-table')
    memory = page.evaluate(read, '#progmem-table')
    page.locator('#tab-programs').screenshot(path=str(output / f'web-program-memory-{name}.png'))
    page.locator('[data-tab="program-debugger"]').click()
    page.locator('#tab-program-debugger tbody tr').first.wait_for()
    debugger = page.evaluate(read, '#tab-program-debugger')
    # A breakpoint's mark does not make its row higher.
    page.locator('#tab-program-debugger tbody tr').nth(1).click()
    toggle = page.locator('#tab-program-debugger .execution-actions').get_by_role('button', name='Breakpoint')
    toggle.click()
    mark = page.locator('#tab-program-debugger .execution-mark').nth(1)
    until(page, lambda: mark.text_content() == '⬤', 5)
    debugger_size = page.evaluate(size, '#tab-program-debugger')
    page.locator('#tab-program-debugger').screenshot(path=str(output / f'web-program-debugger-{name}.png'))
    toggle.click()
    toggle.click()
    until(page, lambda: not mark.text_content(), 5)
    code = 'Opcode (hex)' if hp41 else 'Key code'
    assert [cell[0] for cell in memory[0]] == [cell[0] for cell in debugger[0]] == ['Step', code, 'Mnemonic'], (memory[0], debugger[0])
    assert len(memory) == len(debugger) > 1, (len(memory), len(debugger))
    assert memory_size == debugger_size, [pair for pair in zip(memory_size, debugger_size) if pair[0] != pair[1]]
    for left, right in zip(memory[1:], debugger[1:]):
        # The debugger shows an HP-41's bytes with the links and distances in memory, the editor what Apply writes.
        same = [0, 2] if hp41 else [0, 1, 2]
        assert [left[i][0] for i in same] == [right[i][0] for i in same], (left, right)
        assert [cell[1:] for cell in left] == [cell[1:] for cell in right], (left, right)
        assert all(cell[2] in ('left', 'start') for cell in left), left
        assert 'monospace' in left[0][1] and left[0][1] == left[1][1] != left[2][1], left
    return memory[1:]


def listed_15c(browser, base, output):
    page = new_page(browser, base)
    open_model(page, '15c')
    if not display(page).strip():
        click_key(page, base, '15c', 41)
    until(page, lambda: display(page).strip(), 5)
    message, status = load_listing(page, LISTING_15C)
    assert status == 0, message
    tables(page, '15c', output)
    page.emulate_media(color_scheme='dark')
    tables(page, '15c-dark', output)
    page.emulate_media(color_scheme='light')
    page.set_viewport_size({'width': 360, 'height': 740})
    tables(page, '15c-narrow', output)
    assert not page.errors, page.errors
    page.close()


def ran_41(browser, base, output):
    """A GTO that has run keeps its name, also after the page is loaded again."""
    page = new_page(browser, base)
    open_model(page, '41cx')
    until(page, lambda: display(page).strip(), 10)
    listing = 'LBL "GCD"\nLBL 00\nX=0?\nGTO 01\nMOD\nLASTX\nX<>Y\nGTO 00\nLBL 01\n+\nEND\n'
    page.wait_for_timeout(1500)  # MEMORY LOST
    page.locator('[data-tab="programs"]').click()
    page.click('#progmem-new')
    page.locator('#progmem-new-dialog').get_by_role('button', name='Create').click()
    page.click('#pm-edit-text')
    page.fill('#pm-text', listing)
    page.click('#pm-accept')
    page.click('#progmem-apply')
    chosen = page.locator('#hp41-programs option:checked').text_content()
    assert chosen.startswith('GCD'), (chosen, page.locator('#progmem-status').text_content())
    page.locator('#face').focus()
    def press(key):
        if isinstance(key, int):
            click_key(page, base, '41cx', key)
            return
        for down in (1, 0):
            page.evaluate('([code, down]) => window.nonpareilTest.module()._npw_key(code, down)', [ord(key), down])
            page.wait_for_timeout(120)

    def report():
        return page.evaluate("""() => { const m = window.nonpareilTest.module();
            return m.UTF8ToString(m._npw_debug_view(1, 1, 0, -1, 1)); }""")
    # 91 ENTER 35 XEQ ALPHA GCD ALPHA
    for key in ('9', '1', 41, '3', '5', 32, 4, 'G', 'C', 'D', 4):
        press(key)
    until(page, lambda: 'B2 5' in report() and '7.0000' in display(page), 10)
    assert '7.0000' in display(page), display(page)
    rows = tables(page, '41cx', output, hp41=True)
    assert [row[2][0] for row in rows] == listing.replace('\nEND\n', '\nEND').split('\n'), rows
    assert [rows[3][0][0], rows[7][2][0]] == ['04', 'GTO 00'], rows
    assert not page.errors, page.errors
    page.close()


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '15c')
        if not display(page).strip():
            click_key(page, base, '15c', 41)
        until(page, lambda: display(page).strip(), 5)
        click_key(page, base, '15c', 35)
        listing = LISTING_15C
        message, status = load_listing(page, listing)
        assert status == 0, message
        for key in (43, 32):  # g GSB (RTN)
            click_key(page, base, '15c', key)
        page.locator('[data-tab="program-debugger"]').click()
        panel = page.locator('#tab-program-debugger .execution')
        rows = panel.locator('tbody tr')
        rows.nth(4).wait_for()
        assert 'Re⇄Im' in rows.nth(4).inner_text()
        assert rows.evaluate_all("""rows => [1, 2, 3].every(i => {
            const edges = rows.map(r => r.cells[i].getBoundingClientRect());
            return edges.every(e => e.left === edges[0].left && e.right === edges[0].right);
        })""")
        assert panel.get_by_role('button', name='Break F11').is_disabled()
        rows.nth(2).click()
        panel.press('F2')
        assert rows.nth(2).locator('.execution-mark').inner_text() == '⬤'
        page.locator('#face').focus()
        page.keyboard.press('F2')
        assert rows.nth(2).locator('.execution-mark').inner_text() == '⬤'
        panel.press('F5')
        page.wait_for_function("""() => document.querySelector('#tab-program-debugger .execution-status')
            .textContent.includes('Breakpoint hit')""")
        status_line = panel.locator('.execution-status')
        stopped = status_line.inner_text()
        match = re.fullmatch(r'Stopped · Step 003 · ([0-9.]+) ms \((\d+) cycles\) · Breakpoint hit', stopped)
        assert match and float(match[1]) > 0 and int(match[2]) > 0, stopped
        page.wait_for_timeout(400)
        assert status_line.inner_text() == stopped
        assert panel.get_by_role('button', name='Run F5').is_enabled()

        page.locator('[data-tab="debugger"]').click()
        internal = page.locator('#tab-debugger .execution')
        run = internal.get_by_role('button', name='Run F5')
        stop = internal.get_by_role('button', name='Break F11')
        if stop.is_enabled():
            stop.click()
        run.press('F5')
        assert stop.is_enabled()
        assert internal.evaluate('(panel) => document.activeElement === panel')
        page.locator('#dbg-count').press('F11')
        assert run.is_enabled()
        assert not page.errors, page.errors
        page.close()
        listed_15c(browser, base, args.output)
        ran_41(browser, base, args.output)
        print('15C program columns, Unicode mnemonic, breakpoint stop and debugger shortcut focus passed.')


if __name__ == '__main__':
    main()
