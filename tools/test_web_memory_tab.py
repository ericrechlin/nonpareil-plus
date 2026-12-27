#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Raw memory and the HP-41 memory tools close the
Debugger tab, the sidebar's Memory tab is retired, and the Back Label tab
stays in the sidebar as the one way to the back label (the header's button
is gone). Checked on a regular model (HP-15C) and an HP-41 (HP-41CX): the tab
strip, where the moved sections sit, that the tools still work from there,
that the raw memory keeps refreshing while the Debugger tab is on show, tab
switching, keyboard access, a reload with the panel open, and a narrow window.

    python3 tools/test_web_memory_tab.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import (Checks, arguments, chromium, click_key, display,
                              new_page, open_model, served)

check = Checks()
DEBUGGER, OUT = '#tabs button[data-tab="debugger"]', '#mem-out'

STRIP = """() => [...document.querySelectorAll('#tabs button[data-tab]')]
  .filter(b => b.offsetParent !== null).map(b => b.dataset.tab)"""

LAYOUT = """() => {
  const tab = document.getElementById('tab-debugger');
  const kids = [...tab.children];
  const raw = kids.findIndex(e => e.tagName === 'H3' && e.textContent.trim() === 'Raw memory');
  const registers = kids.findIndex(e => e.id === 'register-editor');
  const disassembly = kids.findIndex(e => e.id === 'disassembly');
  const last = kids[kids.length - 1];
  return {raw, registers, disassembly, rawMemoryAfter: raw > registers && raw > disassembly,
          rawIsPre: kids[raw + 1] && kids[raw + 1].id === 'memory',
          lastIsTools: last.id === 'hp41-memory-tools',
          toolsAfterRaw: kids.indexOf(document.getElementById('hp41-memory-tools')) > raw,
          headings: [...tab.querySelectorAll('h3')].map(h => h.textContent.trim())}; }"""


def mem_out(page):
    return page.locator(OUT).text_content()


def press(page, base, model, key):
    """A pointer press on a face key (click_key aims in the viewport, so the
    page goes back to its top first: the tab's clicks scroll it)."""
    page.locator('#workspace').evaluate('el => el.scrollTo(0, 0)')
    click_key(page, base, model, key)


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)

        # The strip: no Memory tab, on a regular model and on an HP-41; the
        # Debugger tab keeps its place after Keyboard, and the Back Label tab
        # stays for a model with a rear plate.
        for model in ('15c', '41cx'):
            open_model(page, model)
            strip = page.evaluate(STRIP)
            check(model + '-no-memory-tab',
                  'memory' not in strip and page.locator('#tab-memory').count() == 0 and
                  page.locator('[data-tab="memory"]').count() == 0, strip)
            check(model + '-debugger-follows-keyboard',
                  strip.index('keyboard') < strip.index('debugger') == len(strip) - 2 and
                  strip[-1] == 'settings', strip)
        check('back-label-tab-stays-in-the-sidebar', 'back' in page.evaluate(STRIP), page.evaluate(STRIP))
        check('header-back-button-gone',
              page.locator('#back-toggle').count() == 0 and page.locator('#back-view').count() == 0)

        # A regular model: Raw memory closes the Debugger tab, the HP-41 tools
        # are hidden, and the dump refreshes while the tab is on show.
        open_model(page, '15c')
        page.click(DEBUGGER)
        page.wait_for_timeout(900)
        layout = page.evaluate(LAYOUT)
        check('15c-raw-memory-closes-the-debugger-tab',
              layout['raw'] > 0 and layout['rawMemoryAfter'] and layout['rawIsPre'] and
              layout['lastIsTools'], layout)
        check('15c-raw-memory-shows', page.locator('#memory').is_visible() and
              'RAM registers' in page.locator('#memory').text_content())
        check('15c-hp41-tools-hidden', not page.locator('#hp41-memory-tools').is_visible())
        check('15c-debugger-tools-still-there',
              page.locator('#disassembly').is_visible() and page.locator('#dbg-run').is_visible() and
              page.locator('#bp-list').is_visible() and page.locator('#register-editor').is_visible() and
              page.locator('#registers').count() == 1)
        # A freshly opened Voyager is off (key 41 is ON), and the key after
        # ON only clears Pr Error without registering (15c-adaptive/15c.kml:
        # 28 is 5, 17 is 7, 36 is ENTER); then 7 ENTER puts 7 in X.
        for key in (41, 28):
            press(page, base, '15c', key)
        page.wait_for_timeout(900)
        before = page.locator('#memory').text_content()
        for key in (17, 36):
            press(page, base, '15c', key)
        page.wait_for_timeout(1500)
        after = page.locator('#memory').text_content()
        check('15c-raw-memory-refreshes-on-the-debugger-tab',
              before != after and 'RAM registers' in after, (before[:80], after[:80]))

        # An HP-41: the memory tools follow Raw memory as the tab's last
        # section and work there.
        open_model(page, '41cx')
        page.click(DEBUGGER)
        page.wait_for_timeout(600)
        layout = page.evaluate(LAYOUT)
        check('41cx-tools-close-the-tab-after-raw-memory',
              layout['rawMemoryAfter'] and layout['lastIsTools'] and layout['toolsAfterRaw'] and
              'HP-41 memory tools' in layout['headings'], layout)
        tools = page.locator('#hp41-memory-tools')
        check('41cx-tools-visible', tools.is_visible() and page.locator('#memory').is_visible())
        page.evaluate("document.getElementById('hp41-memory-tools').scrollIntoView()")
        page.fill('#mem-index', '5')
        page.fill('#mem-value', '00000000000042')
        page.click('#mem-write')
        check('41cx-register-write', mem_out(page) == 'Register written.', mem_out(page))
        page.click('#mem-read')
        check('41cx-register-read', mem_out(page) == '00000000000042', mem_out(page))
        page.fill('#mem-flag', '3')
        page.click('#mem-flag-set')
        check('41cx-flag-set', mem_out(page) == 'Flag set.', mem_out(page))
        page.click('#mem-flag-clear')
        check('41cx-flag-clear', mem_out(page) == 'Flag cleared.', mem_out(page))
        page.fill('#mem-alpha', 'HELLO')
        page.click('#mem-alpha-write')
        check('41cx-alpha-write', mem_out(page) == 'ALPHA written.', mem_out(page))
        page.click('#mem-alpha-read')
        check('41cx-alpha-read', mem_out(page) == 'HELLO', mem_out(page))
        page.click('#mem-report')
        check('41cx-report', mem_out(page).startswith('HP-41 memory report') and
              'ALPHA: "HELLO"' in mem_out(page), mem_out(page)[:80])
        page.locator('#tab-debugger').screenshot(path=str(args.output / 'item262-41cx-debugger.png'))
        # The page scrolls (the panel is taller than the window): its bottom
        # is the end of the Debugger tab, Raw memory and then the HP-41
        # tools, fully in view.
        page.evaluate("for (const e of [document.getElementById('side-pane'), ...document.querySelectorAll('#side-pane *')])"
                      " e.scrollTop = e.scrollHeight")
        page.wait_for_timeout(200)
        page.screenshot(path=str(args.output / 'item262-41cx-debugger-bottom.png'))
        check('41cx-page-bottom-is-the-memory-tools', page.evaluate("""() => {
          const tools = document.getElementById('hp41-memory-tools').getBoundingClientRect();
          const memory = document.getElementById('memory').getBoundingClientRect();
          return tools.bottom <= window.innerHeight + 1 && tools.top > memory.top && tools.height > 100; }"""))

        # Tab switching keeps both where they are, and the tools keep
        # working: a read after the round trip gives the same register.
        page.click('#mem-read')
        read_before = mem_out(page)
        page.click('.panel[data-panel="debugger"] .panel-close')
        page.click('#tabs button[data-tab="stack"]')
        page.wait_for_timeout(200)
        check('switching-away-hides-the-debugger-tab',
              not page.locator('#tab-debugger').is_visible() and
              page.locator('#stack-files').is_visible())
        page.click(DEBUGGER)
        page.wait_for_timeout(200)
        page.click('#mem-read')
        check('back-on-the-debugger-tab-the-tools-work',
              page.locator('#hp41-memory-tools').is_visible() and
              read_before == '000048454C4C4F' and mem_out(page) == read_before,
              (read_before, mem_out(page)))

        # Keyboard access: the strip's buttons are reached in order and Enter
        # opens the Debugger tab (the calculator stays).
        open_model(page, '15c')
        if page.locator('#tab-debugger').is_visible():
            page.click('.panel[data-panel="debugger"] .panel-close')
        page.focus('#tabs button[data-tab="library"]')
        reached = []
        for _ in range(8):
            page.keyboard.press('Tab')
            reached.append(page.evaluate("document.activeElement.dataset.tab || ''"))
            if reached[-1] == 'debugger':
                break
        check('tab-reaches-the-debugger-tab', reached[-1] == 'debugger' and
              'memory' not in reached, reached)
        page.keyboard.press('Enter')
        page.wait_for_timeout(300)
        check('enter-opens-the-debugger-tab',
              page.locator('#tab-debugger.active').count() == 1 and
              page.locator('#face-frame').is_visible())
        check('controls-are-labelled', page.evaluate("""() => {
          const tab = document.getElementById('tab-debugger');
          const labels = [...tab.querySelectorAll('label')].map(l => l.textContent.trim());
          const buttons = [...tab.querySelectorAll('button')].every(b => b.textContent.trim() || b.title);
          return buttons && labels.includes('reg') && labels.includes('flag'); }"""))
        page.click('#tabs button[data-tab="stack"]')

        # A reload with the panel open: the panel is remembered, Files is
        # shown (the selected tab was never saved, so no Memory tab can
        # come back), and the strip is whole.
        page.reload()
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        page.wait_for_timeout(400)
        state = page.evaluate("""() => ({
          open: !document.getElementById('side-pane').classList.contains('collapsed'),
          active: document.querySelector('#tabs button.active').dataset.tab,
          memory: document.querySelectorAll('[data-tab="memory"]').length})""")
        check('reload-panel-open-files-active', state == {'open': True, 'active': 'stack', 'memory': 0}, state)

        # A narrow window: the Debugger tab opens, its last section can be
        # scrolled to, and the moved sections fit the viewport themselves
        # (the page is already wider than 480 px at this base: its face and
        # the header's model menu are, with or without this change).
        page.set_viewport_size({'width': 480, 'height': 800})
        page.click(DEBUGGER)
        page.wait_for_timeout(300)
        page.evaluate("document.getElementById('memory').scrollIntoView()")
        fits = page.evaluate("""() => {
          const vw = document.documentElement.clientWidth;
          const right = id => document.getElementById(id).getBoundingClientRect().right;
          return {seen: document.getElementById('memory').getBoundingClientRect().top < window.innerHeight,
                  memory: right('memory'), tools: right('hp41-memory-tools'), vw}; }""")
        check('narrow-raw-memory-reachable',
              fits['seen'] and fits['memory'] <= fits['vw'] + 1 and fits['tools'] <= fits['vw'] + 1, fits)
        page.set_viewport_size({'width': 1400, 'height': 1100})
        page.wait_for_timeout(200)
        # With the Debugger tab on show (and its memory dump refreshing), the
        # calculator still takes keys: 5 shows in X.
        # The reload brings the model back as it was, switched on. ON toggles, so press it only
        # when the display is dark (and then clear Pr Error), then 5.
        keys = (41, 28, 28) if not (display(page) or '').strip() else (28,)
        for key in keys:
            press(page, base, '15c', key)
        page.wait_for_timeout(400)
        check('calculator-takes-keys-beside-the-debugger-tab', '5' in (display(page) or ''), display(page))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
