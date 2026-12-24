#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""On the Web: the HP-41 module list and the HP-41 Modules
Browser. On an HP-41CV the list offers "Browse modules…" first, then HP's
modules, and shows blank: its placeholder is hidden and cannot be picked (no
"Choose..."). Browse modules… opens the browser: third-party modules first,
an HP / third party / all filter, a search, the details of the selected module
and a link to its manual on literature.hpcalc.org, else to the module's page
on hp41.org ("Open manual (hp41.org)"); the modules that need
hardware Nonpareil+ does not emulate are not listed. A splitter sizes the
list and the details, by dragging or Up and Down, and is remembered. Select puts the module in the list,
picked, and remembers it (localStorage) as the most recent; Plug in plugs
it in and one of its functions runs (SandBox's SINH). Cancel changes nothing.

    python3 tools/test_web_module_browser.py [--url URL] [--output DIR]
"""
import re
import sys

from web_test_support import Checks, arguments, chromium, display, new_page, open_model, served, until
from prepare_models import standard_modules

check = Checks()
MODULES = standard_modules()
HP = [file for part, file, name, title in MODULES if name.startswith('HP ')]
F5 = 0x1005   # ALPHA (native/keymaps.txt; NP_HOST_F1 + 4)


def options(page):
    return page.evaluate("[...document.querySelectorAll('#module-select option')].map(o => [o.value, o.textContent, o.disabled, o.hidden])")


def rows(page):
    return page.evaluate("[...document.querySelectorAll('#module-browser-list tr')].map(r => r.children[0].textContent)")


def more(page, port):
    page.select_option('#module-port', str(port))
    page.select_option('#module-select', '@browse')
    page.locator('#module-browser[open]').wait_for()


def pick(page, name):   # the row with that name (a description may mention another module's name)
    page.locator('#module-browser-list tr').filter(
        has=page.locator('td:first-child', has_text=re.compile('^' + re.escape(name) + '$'))).first.click()


def host(page, code):
    page.evaluate('''code => new Promise(resolve => { const M = window.nonpareilTest.module();
      M._npw_key(code, 1); setTimeout(() => { M._npw_key(code, 0); setTimeout(resolve, 250); }, 120); })''', code)


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        page.evaluate("() => { localStorage.removeItem('nonpareil.hp41ModuleRecents'); "
                      "localStorage.removeItem('nonpareil.hp41ModuleBrowserSplit'); }")
        open_model(page, '41cv')
        page.click('[data-tab=stack]')
        listed = options(page)
        check('list-offers-browse-then-hp-modules',
              [v for v, t, d, h in listed] == ['', '@browse'] + HP and listed[1][1] == 'Browse modules…' and
              not any('Choose' in t or 'More Third Party' in t for v, t, d, h in listed), listed)
        check('blank-placeholder-not-pickable', listed[0][1:] == ['', True, True] and
              page.locator('#module-select').input_value() == '' and
              page.evaluate("document.querySelector('#module-select').selectedOptions[0].textContent") == '',
              listed[0])

        more(page, 3)
        check('browse-opens-browser-and-list-goes-back', page.locator('#module-select').input_value() == '')
        third = rows(page)
        page.select_option('#module-browser-filter', '1')
        hp = rows(page)
        page.select_option('#module-browser-filter', '0')
        every = rows(page)
        total = page.evaluate("JSON.parse(window.nonpareilTest.module().UTF8ToString("
                              "window.nonpareilTest.module()._npw_module_catalog())).length")
        check('filter-third-party-hp-all', len(hp) == len(HP) and
              len(third) == len(MODULES) - len(HP) and len(every) == len(MODULES) == total,
              (len(third), len(hp), len(every), total))
        page.fill('#module-browser-search', 'hepax')
        check('hepax-variants-listed', {'HEPAX Advanced', 'HEPAX Memory Module 8K',
                                        'HEPAX Memory Module 16K'}.issubset(rows(page)))
        pick(page, 'HEPAX Memory Module 8K')
        hepax_details = page.locator('#module-browser-details').text_content()
        check('hepax-8k-source', 'V41R9/MOD/HEP-MEM.MOD' in hepax_details and '8K RAM' in hepax_details,
              hepax_details)
        page.fill('#module-browser-search', 'zenrom')
        found = rows(page)
        page.fill('#module-browser-search', '')
        check('search-narrows', 'ZENROM' in found and len(found) < 63, found)
        # the modules of hp41.org's list that need hardware Nonpareil+ does not emulate are not listed
        page.fill('#module-browser-search', 'zeprom')
        check('hardware-modules-not-listed', 'Zeprom' not in rows(page) and 'Assembler 3 (ZEPROM)' in rows(page) and
              page.locator('#module-browser-list tr.unavailable').count() == 0, rows(page))
        page.fill('#module-browser-search', '')
        # the splitter: dragged 80 pixels up, the list is shorter and the details taller; Down moves it back
        box = page.locator('#module-browser-splitter').bounding_box()
        size = lambda: page.evaluate("['#module-browser-rows', '#module-browser-details'].map("
                                     "s => document.querySelector(s).getBoundingClientRect().height)")
        before = size()
        page.mouse.move(box['x'] + box['width'] / 2, box['y'] + box['height'] / 2)
        page.mouse.down()
        page.mouse.move(box['x'] + box['width'] / 2, box['y'] + box['height'] / 2 - 80, steps=4)
        page.mouse.up()
        after = size()
        saved = page.evaluate("localStorage.getItem('nonpareil.hp41ModuleBrowserSplit')")
        check('splitter-drags', abs((before[0] - after[0]) - 80) <= 2 and abs((after[1] - before[1]) - 80) <= 2 and
              saved is not None and 0.1 <= float(saved) < 0.56, (before, after, saved))
        page.focus('#module-browser-splitter')
        page.keyboard.press('ArrowDown')
        check('splitter-keys', size()[0] > after[0] and
              page.locator('#module-browser-splitter').get_attribute('aria-valuenow') ==
              str(round(float(page.evaluate("localStorage.getItem('nonpareil.hp41ModuleBrowserSplit')")) * 100)),
              size())
        page.keyboard.press('ArrowUp')
        dragged = size()
        page.select_option('#module-browser-filter', '2')
        pick(page, 'CCD')
        details = page.locator('#module-browser-details').text_content()
        manual = page.locator('#module-browser-manual')
        check('details-say-all-known', 'CCD (third party)' in details and 'W&W' in details and 'Functions: XROM 9' in details,
              details[:300])
        check('manual-link', manual.is_visible() and manual.get_attribute('href') == 'https://literature.hpcalc.org/items/1187'
              and manual.get_attribute('target') == '_blank' and 'noopener' in (manual.get_attribute('rel') or ''))
        page.locator('#module-browser').screenshot(path=str(args.output / 'web-module-browser.png'))
        pick(page, 'Forth-41')     # a manual only hp41.org has: the module's page there
        check('manual-hp41org', manual.is_visible() and manual.text_content() == 'Open manual (hp41.org)' and
              manual.get_attribute('href') == 'http://www.hp41.org/LibView.cfm?Command=View&ItemID=637',
              manual.text_content())
        page.locator('#module-browser').screenshot(path=str(args.output / 'web-module-browser-hp41org.png'))
        pick(page, 'Contour')      # a manual on systemyde.com
        check('manual-systemyde', manual.text_content() == 'Open manual (systemyde.com)' and
              manual.get_attribute('href') == 'https://www.systemyde.com/pdf/CONTOUR_Manual.pdf', manual.text_content())
        page.locator('#module-browser').screenshot(path=str(args.output / 'web-module-browser-systemyde.png'))
        pick(page, 'Fun Stuff')
        check('no-manual-no-link', not manual.is_visible())
        pick(page, 'Mahjong')
        listed = rows(page)
        page.keyboard.press('ArrowDown')
        check('arrow-keys-move', page.locator('#module-browser-list tr[aria-selected="true"] td').first.inner_text() ==
              listed[listed.index('Mahjong') + 1], listed[listed.index('Mahjong') + 1])

        # Cancel: nothing changes
        page.click('#module-browser-cancel')
        check('cancel-closes', not page.locator('#module-browser[open]').count() and
              page.evaluate("localStorage.getItem('nonpareil.hp41ModuleRecents')") is None)

        # Select SandBox for port 3: picked in the list, remembered
        more(page, 3)
        check('splitter-kept-when-reopened', abs(size()[0] - dragged[0]) <= 1, (size(), dragged))
        pick(page, 'SandBox')
        page.click('#module-browser-select')
        check('select-picks-in-list', page.locator('#module-select').input_value() == 'SANDBOX.MOD' and
              page.locator('#module-load').is_enabled())
        check('select-remembers', page.evaluate("localStorage.getItem('nonpareil.hp41ModuleRecents')") == 'SANDBOX.MOD\n')

        # Plug in plugs it in; SINH runs
        page.click('#module-load')
        names = until(page, lambda: 'SandBox' in page.evaluate("window.nonpareilTest.module().UTF8ToString(window.nonpareilTest.module()._npw_module_names())") or None, 10)
        check('load-plugs-it-in', bool(names))
        page.wait_for_timeout(500)
        host(page, ord('2'))
        host(page, ord('K'))      # XEQ
        host(page, F5)            # ALPHA
        for c in 'SINH':
            host(page, ord(c))
        host(page, F5)
        shown = until(page, lambda: '3.6269' in display(page) or None, 10)
        check('sinh-runs', bool(shown), display(page))

        # Port 3 lists the SandBox it holds; port 1 lists it as recent
        page.select_option('#module-port', '3')
        held = options(page)
        check('in-port-module-listed', any(v == 'SANDBOX.MOD' for v, t, d, h in held), held)
        page.select_option('#module-port', '1')
        one = [v for v, t, d, h in options(page)]
        check('recent-listed-after-hp', one == ['', '@browse'] + HP + ['SANDBOX.MOD'], one)
        page.locator('#hp41-files').screenshot(path=str(args.output / 'web-module-list.png'))
        check('no-page-errors', not page.errors, page.errors)
    sys.exit(check.finish())


if __name__ == '__main__':
    main()
