#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check program pointer navigation, command focus and listing columns in a running Web build."""
import re

from web_test_support import arguments, chromium, click_key, display, new_page, open_model, served, until
from test_web_program_loader import load_listing


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '15c')
        if not display(page).strip():
            click_key(page, base, '15c', 41)
        until(page, lambda: display(page).strip(), 5)
        click_key(page, base, '15c', 35)
        listing = b'model: 15c\n001  2  02\n002  ENTER  36\n003  3  03\n004  +  40\n005  ReIm  42 30\n006  R/S  31\n'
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
        print('15C program columns, Unicode mnemonic, breakpoint stop and debugger shortcut focus passed.')


if __name__ == '__main__':
    main()
