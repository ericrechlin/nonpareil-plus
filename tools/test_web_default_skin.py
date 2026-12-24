#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""0.16 on the web page (step 1): every model opens on its
adaptive face (models.json default_skin) unless the user chose another skin
for it, and the page does not need the stock bitmap skins. The skin menu lists
what models.json offers, the adaptive faces first. A choice is saved only when
picked from the skin menu (nonpareil.skinChoice.<id>).

The adaptive-only half serves models.json as a package without bitmaps would
(tools/adaptive_only.shipped_models) and refuses every request into a stock or
bitmap variant folder: the page must list every model by its adaptive folder,
open the default 15C and other models, and run, with no such request made.

    python3 tools/test_web_default_skin.py [--url URL] [--output DIR]
"""
import json
import re
import sys

from web_test_support import Checks, arguments, chromium, fetch, served

sys.path.insert(0, __import__('os').path.dirname(__file__))
from adaptive_only import shipped_models  # noqa: E402

check = Checks()


def menu(page):
    return page.locator('#skin-select option').evaluate_all('os => os.map(o => o.value)')


def state(page):
    return page.evaluate('[window.nonpareilTest.currentModel, window.nonpareilTest.currentSkin]')


def fresh(browser, base, init='', route=None):
    context = browser.new_context(viewport={'width': 1400, 'height': 1100})
    if route:
        context.route('**/faceplates/**', route)
        context.route('**/models.json', route)
    context.add_init_script('''window.__notes = []; document.addEventListener('DOMContentLoaded', () => {
      const s = document.getElementById('status');
      new MutationObserver(() => window.__notes.push(s.textContent))
        .observe(s, {childList: true, characterData: true, subtree: true}); });''' + init)
    page = context.new_page()
    page.errors = []
    page.on('pageerror', lambda e: page.errors.append(str(e)))
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    page.wait_for_timeout(500)
    return page


def choose_model(page, model):
    page.select_option('#model-select', model)
    page.wait_for_function('m => window.nonpareilTest.currentModel === m', arg=model, timeout=90000)
    page.wait_for_timeout(500)


def expected_menu(entry):
    """The skin menu of a model: its adaptive face first, then the stock bitmap skin and the
    bitmap variants the build ships (a package without bitmaps lists the adaptive face alone)."""
    values = [entry['adaptive']['variant']]
    if entry.get('stock') is not False:
        values.append('')
    return values + [v['variant'] for v in entry.get('variants', [])]


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        document = json.loads(fetch(base + '/models.json'))
        manifest = {m['id']: m for m in document['models']}
        check('every-model-defaults-to-its-adaptive-face',
              all(m.get('default_skin') == m['adaptive']['variant'] for m in manifest.values() if m.get('adaptive')))

        page = fresh(browser, base)
        check('fresh-page-opens-the-adaptive-15c', state(page) == ['15c', 'adaptive'], state(page))
        check('menu-lists-the-adaptive-faces-first',
              menu(page) == expected_menu(manifest['15c']), menu(page))
        page.locator('#faceplate-radios').screenshot(path=str(args.output / 'skin-menu-15c.png'))
        choose_model(page, '21')
        check('another-model-opens-adaptive', state(page) == ['21', 'adaptive'], state(page))
        check('21-menu', menu(page) == expected_menu(manifest['21']), menu(page))
        check('no-choice-saved-by-opening', page.evaluate(
            "Object.keys(localStorage).filter(k => k.startsWith('nonpareil.skin'))") == [])
        check('no-page-errors', not page.errors, page.errors)
        page.context.close()

        # Picking the adaptive face is a choice.
        page = fresh(browser, base)
        choose_model(page, '25')
        page.select_option('#skin-select', 'adaptive')
        page.wait_for_function("window.nonpareilTest.currentSkin === 'adaptive'", timeout=30000)
        page.wait_for_timeout(300)
        check('picked-adaptive-saved', page.evaluate("localStorage.getItem('nonpareil.skinChoice.25')") == 'adaptive')
        check('choice-no-page-errors', not page.errors, page.errors)
        page.context.close()

        # Step 1: no dependence on a stock folder.
        shipped = json.dumps(shipped_models(document))
        adaptive_folders = {f"{m['id']}-{k}" for m in document['models']
                            for k in ('adaptive',)}   # one adaptive skin per model
        refused = []

        def route(r):
            path = r.request.url.split('/faceplates/', 1)[-1].split('?')[0]
            if path.endswith('/models.json'):
                return r.fulfill(status=200, content_type='application/json', body=shipped)
            folder = path.split('/', 1)[0]
            if '/' in path and folder not in adaptive_folders and folder != 'modules':
                refused.append(path)
                return r.fulfill(status=404, body='no bitmap skins in this package')
            return r.continue_()

        page = fresh(browser, base, route=route)
        check('adaptive-only-opens-15c', state(page) == ['15c', 'adaptive'], state(page))
        check('adaptive-only-menu-has-no-bitmap',
              menu(page) == ['adaptive'], menu(page))
        listed = page.locator('#model-select option').evaluate_all('os => os.map(o => o.value)')
        check('adaptive-only-lists-every-model', sorted(listed) == sorted(manifest), sorted(set(manifest) - set(listed)))
        for model in ('21', '41cx', '97', '12c', '01'):
            choose_model(page, model)
            check(f'adaptive-only-opens-{model}', state(page) == [model, 'adaptive'], state(page))
            if model in ('01', '12c', '41cx', '97'):
                # The face has both clear pixels and an opaque body at its fitted size.
                check(f'adaptive-surround-alpha-{model}', page.locator('#face').evaluate('''canvas => {
                    const {width, height} = canvas;
                    const rgba = canvas.getContext('2d').getImageData(0, 0, width, height).data;
                    let clear = false, opaque = false;
                    for (let i = 3; i < rgba.length && !(clear && opaque); i += 4) {
                        clear ||= rgba[i] === 0;
                        opaque ||= rgba[i] === 255;
                    }
                    return clear && opaque;
                }'''))
        check('adaptive-only-runs', page.evaluate('window.nonpareilTest.module()._npw_width()') > 0)
        check('adaptive-only-no-stock-request', refused == [], refused[:5])
        check('adaptive-only-no-page-errors', not page.errors, page.errors)
        check('adaptive-only-no-load-failure',
              not re.search(r'Load failed|failed', page.evaluate("window.__notes.join('\\n')")),
              page.evaluate("window.__notes.join('\\n')")[-300:])
        page.context.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
