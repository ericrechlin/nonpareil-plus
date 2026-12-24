#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The bundled HP-41 modules on the Web: an HP-41CX's module list offers HP's
modules under their display names, in the order of native/hp41_ports.c
np_standard_modules ("HP 82160A HP-IL Module" among them),
after "Browse modules…", first (the third-party modules
are in the HP-41 Modules browser, tools/test_web_module_browser.py), and loading HPIL.MOD into port 3 plugs in the
82160A, named the same way: the shared label Win32 and Android show, for
every bundled module. With HP-IL in place, the 82143A printer is refused:
both put a printer ROM at page 6.

    python3 tools/test_web_hpil_module.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import Checks, arguments, chromium, new_page, open_model, served, until

from prepare_models import standard_modules

check = Checks()
# The display names, in the table's order (tests/hp41_ports.c).
# The list offers HP's modules (third-party ones once used,
# or through the HP-41 Modules browser), after "Browse modules…", first.
LABELS = {file: name for part, file, name, title in standard_modules() if name.startswith('HP ')}
BROWSE = ('@browse', 'Browse modules\u2026')


def names(page):
    return page.evaluate('(() => { const M = window.nonpareilTest.module();'
                         ' return M.UTF8ToString(M._npw_module_names()); })()')


def load(page, module, port):
    page.select_option('#module-port', str(port))
    page.select_option('#module-select', module)
    page.click('#module-load')


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '41cx')
        page.click('[data-tab=stack]')
        offered = dict(page.evaluate("[...document.querySelectorAll('#module-select option')].map(o => [o.value, o.textContent])"))
        check('41cx-offers-HPIL.MOD', offered.get('HPIL.MOD') == 'HP 82160A HP-IL Module', offered)
        check('module-placeholder-blank', offered.pop('') == '')
        browse = next(iter(offered.items()))
        check('browse-modules-first', browse == BROWSE, browse)
        offered.pop(BROWSE[0])
        check('bundled-list-shows-labels', offered == LABELS and list(offered) == list(LABELS), offered)
        before = names(page)
        check('no-hpil-before', 'HP-IL' not in before, before)
        load(page, 'HPIL.MOD', 3)
        after = until(page, lambda: 'HP-IL' in names(page) and names(page), 8)
        lines = (after or names(page)).split('\n')
        check('port3-holds-82160A', len(lines) >= 3 and lines[2] == 'Port 3: HP 82160A HP-IL Module', lines)
        load(page, '82143a.mod', 1)
        page.locator('#confirm-dialog[open]').wait_for()
        page.click('#confirm-cancel')
        lines = names(page).split('\n')
        check('page6-printer-refused', lines[0] == 'Port 1: empty' and lines[2] == 'Port 3: HP 82160A HP-IL Module', lines)
        check('no-page-errors', not page.errors, page.errors)
    sys.exit(check.finish())


if __name__ == '__main__':
    main()
