#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
""""HP-41 memory tools" show only for the HP-41C/CV/CX,
and every model keeps the raw memory view. They moved from the Memory tab to
the bottom of the Debugger tab (the Memory tab
is retired). The 41's module menu (Files tab) lists every module models.json
says was bundled.

    python3 tools/test_web_memory_tools.py [--url URL] [--output DIR]
"""
import json
import sys

from web_test_support import Checks, arguments, chromium, fetch, new_page, open_model, served
from prepare_models import standard_modules

HP_FILES = {file for part, file, name, title in standard_modules() if name.startswith('HP ')}

check = Checks()
MODELS = ['15c', '10', '21', '25', '35', '65', '67', '97', '01', '31e', '41c', '41cv', '41cx']


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        page.locator('[data-tab="debugger"]').click()
        for model in MODELS:
            open_model(page, model)
            tools = page.locator('#hp41-memory-tools').is_visible()
            raw = page.locator('#memory').is_visible()
            hp41 = model.startswith('41')
            check(model + ('-shows' if hp41 else '-hides') + '-hp41-memory-tools', tools == hp41)
            check(model + '-keeps-raw-memory', raw)
            if model in ('15c', '41cv'):
                page.locator('#side-pane').screenshot(
                    path=str(args.output / f'item19-debugger-memory-{model}.png'))
        # The Modules menu lists HP's modules the preparation bundled (third-party
        # ones once used, or through the HP-41 Modules
        # Browser, whose catalog names every bundled module), then "More Third
        # Party Modules…"; every bundled module is served.
        listed = json.loads(fetch(base + '/models.json')).get('modules')
        options = page.locator('#module-select option:not([value=""])').evaluate_all('xs => xs.map(x => x.value)')
        # The menu opens with the Modules browser, then lists HP's bundled modules (the Browser has the rest).
        hp = [n for n in listed or [] if n in HP_FILES]
        check('module-menu-lists-hp-modules', listed and options == ['@browse'] + hp, (options, hp))
        catalog = page.evaluate("JSON.parse(window.nonpareilTest.module().UTF8ToString("
                                "window.nonpareilTest.module()._npw_module_catalog()))"
                                ".filter(m => m.available).map(m => m.file)")
        check('browser-lists-bundled-modules', sorted(catalog) == sorted(listed or []), (catalog, listed))
        check('bundled-modules-served', all(len(fetch(f'{base}/modules/{n}')) > 0 for n in listed))
        open_model(page, '41cx')
        page.locator('#mem-report').click()
        page.wait_for_timeout(200)
        check('hp41-report-still-works', page.locator('#mem-out').text_content().strip() != '')
        open_model(page, '15c')
        check('report-output-hidden-on-15c', not page.locator('#mem-out').is_visible())
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
