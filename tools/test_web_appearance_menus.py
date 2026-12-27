#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Browser coverage for the About version, Skin and Variant menus."""
import argparse
from contextlib import contextmanager
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
from threading import Thread
from urllib.parse import urlsplit

from test_web import display_settled, install_helpers, wake_model
from web_test_support import BUILD, Checks, chromium, fetch, served

VOYAGERS = ('10c', '11c', '12c', '15c', '16c')


def options(page, select):
    return page.locator(f'#{select}-select option').evaluate_all(
        'options => options.map(o => [o.value, o.textContent])')


def wait_for_model(page, model):
    page.wait_for_function('id => window.nonpareilTest?.currentModel === id',
                           arg=model, timeout=90000)


def wait_for_skin(page, skin):
    page.wait_for_function('skin => window.nonpareilTest?.currentSkin === skin',
                           arg=skin, timeout=10000)


def menu_escape(page, check):
    """Escape is ON on the 15C, even when Tab has taken us past the menu."""
    for menu in ('docs', 'overlay'):
        before = page.evaluate('window.__np.display().trim()')
        button = page.locator(f'#{menu}-button')
        button.click()
        if menu == 'docs':
            page.locator('#docs-menu > button:last-child').press('Tab')
        else:
            page.focus('#face')
        check(f'{menu}-open-at-keypad', page.is_visible(f'#{menu}-menu') and page.is_visible('#face:focus'))
        page.keyboard.press('Escape', delay=120)
        page.wait_for_timeout(400)
        after = page.evaluate('window.__np.display().trim()')
        check(f'{menu}-escape-keeps-display', before and after == before and page.is_hidden(f'#{menu}-menu')
              and button.evaluate('b => document.activeElement === b'), (before, after))


@contextmanager
def served_upgrade(assets, browser, check):
    """Preview a deployment upgrade in a browser with a fresh cached catalog."""
    catalog = json.loads((assets / 'models.json').read_bytes())
    for entry in catalog['models']:
        if entry['id'] in VOYAGERS:
            entry.pop('appearance_variants', None)
    stale = json.dumps(catalog).encode()
    current = (assets / 'models.json').read_bytes()
    catalog_response = stale

    class Handler(SimpleHTTPRequestHandler):
        def do_GET(self):
            if self.path != '/models.json':
                return super().do_GET()
            self.send_response(200)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Cache-Control', 'max-age=3600')
            self.send_header('Content-Length', str(len(catalog_response)))
            self.end_headers()
            self.wfile.write(catalog_response)

    with ThreadingHTTPServer(('127.0.0.1', 0), partial(Handler, directory=assets)) as server:
        thread = Thread(target=server.serve_forever, daemon=True)
        thread.start()
        base = f'http://127.0.0.1:{server.server_port}'
        try:
            context = browser.new_context()
            page = context.new_page()
            page.goto(base + '/index.html?initial#15c')
            wait_for_model(page, '15c')
            check('old-catalog-shows-one-appearance', page.locator('#variant-select').is_disabled())
            catalog_response = current
            page.goto(base + '/index.html?upgraded#15c')
            wait_for_model(page, '15c')
            check('upgraded-catalog-shows-dm-style', ['dmstyle', 'DM Style'] in options(page, 'variant'))
            context.close()
            yield base
        finally:
            server.shutdown()
            thread.join()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    source = parser.add_mutually_exclusive_group()
    source.add_argument('--url', help='test an already served app')
    source.add_argument('--assets', type=Path, default=BUILD,
                        help='serve this build and exercise a cached catalog upgrade')
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    check = Checks()
    with chromium() as browser, (served(args.url) if args.url else
                                  served_upgrade(args.assets, browser, check)) as base:
        models = {m['id']: m for m in json.loads(fetch(base + '/models.json'))['models']}
        context = browser.new_context(viewport={'width': 1600, 'height': 1100})
        page = context.new_page()
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        url = base + '/index.html'
        page.goto(url + '#15c')
        wait_for_model(page, '15c')
        version = page.evaluate('window.NP_VERSION')
        check('version-out-of-header', version and version not in page.locator('header').inner_text())
        about = page.get_by_role('dialog', name='About Nonpareil+')
        help_button = page.locator('#docs-button')
        help_button.click()
        page.get_by_role('menuitem', name='About', exact=True).click()
        check('version-visible-in-about', page.locator('#build-info').is_visible() and
              page.locator('#build-info').inner_text() == f'nonpareil-web {version}')
        check('about-credits-v41', 'V41 by Warren Furlow' in about.inner_text())
        about.screenshot(path=args.output / 'about-desktop.png')
        page.keyboard.press('Escape')
        check('escape-closes-about', not about.is_visible() and
              help_button.evaluate('button => document.activeElement === button'))
        page.set_viewport_size({'width': 390, 'height': 360})
        help_button.press('Enter')
        menu = page.locator('#docs-menu')
        rect = menu.bounding_box()
        check('help-fits-short-window', rect and rect['x'] >= 0 and rect['y'] >= 0 and
              rect['x'] + rect['width'] <= 390 and rect['y'] + rect['height'] <= 360, rect)
        check('help-opens-on-manual', menu.locator('button:focus').count() == 1)
        page.keyboard.press('Escape')
        check('escape-returns-to-help', not menu.is_visible() and
              help_button.evaluate('button => document.activeElement === button'))
        page.set_viewport_size({'width': 360, 'height': 640})
        help_button.click()
        page.get_by_role('menuitem', name='About', exact=True).click()
        with page.expect_popup() as popup:
            about.get_by_role('link', name='Licenses and credits').click()
        licenses = popup.value
        licenses.get_by_text('musl', exact=True).click()
        check('licenses-open-from-about', 'musl' in licenses.locator('details[open] pre').inner_text())
        licenses.close()
        bounds = about.bounding_box()
        check('about-fits-phone', bounds and bounds['x'] >= 0 and
              bounds['x'] + bounds['width'] <= 360 and bounds['height'] <= 640, bounds)
        about.screenshot(path=args.output / 'about-phone-licenses.png')
        about.get_by_role('button', name='Close').click()
        check('close-button-dismisses-about', not about.is_visible())
        page.set_viewport_size({'width': 1600, 'height': 1100})
        page.locator('header').screenshot(path=args.output / 'header-15c-default.png')

        picker = page.locator('#model-select')
        listed = picker.locator('option').evaluate_all('options => options.map(o => o.value)')
        check('every-catalog-model-listed', set(listed) == set(models), sorted(set(models) - set(listed)))
        menus = {}
        for model in listed:
            picker.select_option(model)
            wait_for_model(page, model)
            entry = models[model]
            appearances = entry.get('appearance_variants', [])
            adaptive = entry.get('adaptive')
            skins = []
            if adaptive:
                details = ['Adaptive', adaptive['rotation']]
                if appearances:
                    details.append(f'{len(appearances) + 1} Variants')
                label = 'Default (' + ', '.join(details) + ')'
                skins.append([adaptive['variant'], label])
            if entry.get('stock') is not False:
                skins.append(['', 'stock (bitmap)'])
            skins.extend([v['variant'], v['variant'] + ' (bitmap)'] for v in entry.get('variants', []))
            # "Load skin…" is a button of the dialog, not in this menu.
            expected_skin = skins
            if appearances:
                expected_variant = [['', adaptive.get('display_label') or 'standard']]
                expected_variant.extend([v['variant'], v.get('display_label') or v['variant']]
                                        for v in appearances)
            else:
                expected_variant = [['variant: one appearance', 'variant: one appearance']]
            skin, variant = options(page, 'skin'), options(page, 'variant')
            menus[model] = {'skin': skin, 'variant': variant}
            check(f'{model}-skin-menu', skin == expected_skin and
                  page.locator('#skin-select').evaluate('e => !e.hidden && !e.parentElement.hidden') == (len(skins) > 1), skin)
            check(f'{model}-variant-menu', variant == expected_variant and
                  page.locator('#variant-select').is_enabled() == bool(appearances) and
                  page.locator('#variant-select').evaluate('e => !e.hidden && !e.parentElement.hidden') == bool(appearances), variant)

        for model in VOYAGERS:
            picker.select_option(model)
            wait_for_model(page, model)
            variant = page.locator('#variant-select')
            if not check(f'{model}-offers-dm-style', ['dmstyle', 'DM Style'] in options(page, 'variant')):
                continue
            install_helpers(page)
            wake_model(page, base, model, 'voyager')
            if model == '15c':
                page.locator('#face').focus()
                for key in ('2', 'Enter', '3', '+'):
                    page.keyboard.press(key, delay=100)
                ok, screen = display_settled(page, r'5\.0000')
                check('15c-arithmetic-before-switch', ok, screen)
                page.screenshot(path=args.output / '15c-standard.png')
                menu_escape(page, check)
            variant.select_option('dmstyle')
            wait_for_skin(page, 'dmstyle')
            check(f'{model}-runs-dm-style', page.evaluate(r'''model => {
                const kml = window.nonpareilTest.module().FS.readFile(
                  '/faceplates/' + model + '-dmstyle/' + model + '.kml', {encoding: 'utf8'});
                return /^\s*dmstyle\s*$/m.test(kml);
            }''', model))
            check(f'{model}-skin-still-default', page.locator('#skin-select').input_value() == 'adaptive')
            page.screenshot(path=args.output / f'{model}-dm-style.png')
            if model == '15c':
                ok, screen = display_settled(page, r'5\.0000')
                check('15c-arithmetic-survives-variant-change', ok, screen)
            page.goto(url + '#21')
            wait_for_model(page, '21')
            page.goto(url + '#' + model)
            wait_for_model(page, model)
            check(f'{model}-bookmark-restores-variant', variant.input_value() == 'dmstyle' and
                  urlsplit(page.url).fragment == model)
            if model == '15c':
                ok, screen = display_settled(page, r'5\.0000')
                check('15c-bookmark-restores-calculator-state', ok, screen)
            page.reload()
            wait_for_model(page, model)
            check(f'{model}-reload-restores-variant', variant.input_value() == 'dmstyle')

        (args.output / 'menus.json').write_text(json.dumps(menus, ensure_ascii=False, indent=2) + '\n')
        check('no-page-errors', not errors, errors)
        context.close()
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
