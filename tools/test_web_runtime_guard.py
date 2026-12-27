#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The web runtime guard and the model selector's focus rules, in a real browser.

The page checks nonpareil_js.js and nonpareil_js.wasm against its file list before it
runs them (web/app.js RUNTIME_MISMATCH): a stale or mixed pair, a missing or
duplicated manifest, an unverified wrapper, a malformed or hung factory must each end
in a "Web runtime files do not match" or "Cannot verify web runtime" boot message,
with no calculator fetched and no wasm instance made (except the one a bad import list
makes). A good page loads from the root, from a subdirectory, and over plain HTTP (no
secure context), asking for each runtime file under its hash. The selector cases: a
pointer selection that loses to a later keyboard choice must not steal focus back, and
a pointer selection returns focus to the face.

Rewritten onto the nonpareilTest API for the 0.19 consolidation; it needs no archived
runtime (a mismatched pair is the current files with a byte appended).

    python3 tools/test_web_runtime_guard.py [--url URL] [--output DIR]
"""
import hashlib
import sys
import time
from pathlib import Path
from urllib.parse import urlparse
from web_assets import named
from web_test_support import Checks, arguments, fetch, pin_test_listing, published_names, served

check = Checks()
BOOT = ("(window.nonpareilTest && window.nonpareilTest.currentModel) || "
        "document.getElementById('status').textContent.startsWith('Boot failed:')")
MODEL = 'window.nonpareilTest.currentModel'
REFUSED = ('Web runtime files do not match', 'Cannot verify web runtime')
HOSTS = ['--host-resolver-rules=MAP np-plain.test 127.0.0.1', '--no-proxy-server']
CASES = ['fresh-root', 'fresh-subdirectory', 'generic-mime', 'mismatched-glue', 'mismatched-wasm', 'mismatched-pair',
         'stale-manifest', 'missing-manifest', 'duplicate-manifest', 'plain-http', 'plain-http-mixed',
         'unverified-sentinel', 'bad-imports', 'hung-factory', 'missing-factory',
         'selector-race', 'pointer-selection']
# Cases that must be refused at boot.
REFUSE = {'mismatched-glue', 'mismatched-wasm', 'mismatched-pair', 'stale-manifest', 'missing-manifest',
          'duplicate-manifest', 'plain-http-mixed', 'unverified-sentinel', 'bad-imports', 'hung-factory',
          'missing-factory'}


def sha(data):
    return hashlib.sha256(data).hexdigest()


def run_case(browser, base, case, glue, wasm):
    names = published_names(base)
    packed = 'assets.txt' in names
    manifest_url = '**/' + names.get('assets.txt', 'SHA256SUMS') + '*'
    context = browser.new_context(viewport={'width': 1300, 'height': 1000})
    context.add_init_script(
        "window.__wasmInstances=0;WebAssembly.Instance=new Proxy(WebAssembly.Instance,"
        "{construct(t,a){window.__wasmInstances++;return Reflect.construct(t,a);}});")
    if case == 'fresh-subdirectory':
        context.add_init_script('delete WebAssembly.compileStreaming')
    elif case in ('fresh-root', 'generic-mime'):
        context.add_init_script("""window.streams = 0;
          const stream = WebAssembly.compileStreaming;
          WebAssembly.compileStreaming = response => { streams++; return stream(response); };""")
    page = context.new_page()
    errors, requests = [], []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.on('request', lambda r: requests.append(r.url))
    started = time.monotonic()
    path = '/'

    def serve(pattern, body, kind):
        page.route(pattern, lambda route: route.fulfill(body=body, content_type=kind))

    if case == 'generic-mime':
        serve('**/nonpareil_js*.wasm*', wasm, 'application/octet-stream')
    if case in ('mismatched-glue', 'mismatched-pair', 'plain-http-mixed'):
        serve('**/nonpareil_js*.js*', glue + b'\n//changed', 'application/javascript')
    if case in ('mismatched-wasm', 'mismatched-pair'):
        serve('**/nonpareil_js*.wasm*', wasm + b'\0', 'application/wasm')
    if case in ('stale-manifest', 'duplicate-manifest'):
        manifest = sha(b'old glue') + '  nonpareil_js.js\n' + sha(b'old wasm') + '  nonpareil_js.wasm\n'
        listing = (manifest * (2 if case == 'duplicate-manifest' else 1)).encode()
        if packed and case == 'duplicate-manifest':
            pin_test_listing(page, base, '/', listing)
        else:
            serve(manifest_url, listing, 'text/plain')
    if case == 'missing-manifest':
        page.route(manifest_url, lambda route: route.fulfill(status=404, body='missing'))
    if case in ('unverified-sentinel', 'bad-imports', 'hung-factory', 'missing-factory'):
        wrapper = {
            'unverified-sentinel': b'window.__unexpectedWrapperEvaluated=true;' + glue,
            'bad-imports': b'var Nonpareil=o=>new Promise(r=>setTimeout(()=>o.instantiateWasm({invalid:{}},()=>r({})),0));',
            'hung-factory': b'var Nonpareil=()=>new Promise(()=>{});',
            'missing-factory': b'window.__verifiedMalformedFactory=true;'}[case]
        serve('**/nonpareil_js*.js*', wrapper, 'application/javascript')
        if case != 'unverified-sentinel':       # a manifest that vouches for the odd wrapper
            listing = (sha(wrapper) + '  nonpareil_js.js\n' + sha(wasm) + '  nonpareil_js.wasm\n').encode()
            if packed:
                pin_test_listing(page, base, '/', listing)
            else:
                serve(manifest_url, listing, 'text/plain')
    if case == 'fresh-subdirectory':
        path = '/nested/release/'

        def nested(route):
            target = urlparse(route.request.url)
            rest = target.path.split('/nested/release/', 1)[1]
            route.fulfill(response=route.fetch(url=base + '/' + rest + ('?' + target.query if target.query else '')))
        page.route('**/nested/release/**', nested)
    host = base.replace('127.0.0.1', 'np-plain.test') if case.startswith('plain-http') else base
    page.goto(host + path)
    page.wait_for_function(BOOT, timeout=30000)
    state = page.evaluate("({model: " + MODEL + ", status: document.getElementById('status').textContent,"
                          " instances: window.__wasmInstances, secure: isSecureContext,"
                          " sentinel: !!window.__unexpectedWrapperEvaluated})")
    runtime = [u for u in requests if '/nonpareil_js' in u]
    if case in REFUSE:
        check(case + '-refused', state['model'] is None and any(m in state['status'] for m in REFUSED), state)
        check(case + '-no-instance', state['instances'] == (1 if case == 'bad-imports' else 0), state)
        check(case + '-no-sentinel', not state['sentinel'])
        check(case + '-fast', time.monotonic() - started < 15, round(time.monotonic() - started, 1))
        check(case + '-no-calculator-fetched', not any('/calculators/' in u for u in requests), requests[-4:])
    elif case in ('fresh-root', 'fresh-subdirectory', 'generic-mime', 'plain-http'):
        check(case + '-loads', state['model'] == '15c', state)
        if case in ('fresh-root', 'generic-mime'):
            check(case + '-stream-only-wasm', page.evaluate('streams') == int(case == 'fresh-root'))
        # Each runtime file is asked for by its own hash (app.js assetRequest), so the browser
        # cache can keep it until a release changes it.
        expected = {named(name, data) if packed else name: '' if packed else 'v=' + sha(data)[:16]
                    for name, data in [('nonpareil_js.js', glue), ('nonpareil_js.wasm', wasm)]}
        check(case + '-runtime-urls-carry-their-hash',
              sorted((urlparse(u).path.rsplit('/', 1)[-1], urlparse(u).query) for u in runtime) ==
              sorted(expected.items()), runtime)
        if case == 'fresh-subdirectory':
            assets = [u for u in requests if '/calculators/' in u]
            check(case + '-assets-under-the-subdirectory',
                  bool(assets) and all('/nested/release/' in u for u in assets), assets[:3])
        if case == 'plain-http':
            check(case + '-is-not-secure', not state['secure'], state)
    if case == 'selector-race':
        selector = page.locator('#model-select')
        selector.focus()
        blocked = []
        page.route('**/faceplates/16c-adaptive/16c*.kml*', lambda route: blocked.append(route))
        selector.click()
        selector.select_option('16c')                # a pointer selection that is held up...
        for _ in range(200):
            if blocked:
                break
            page.wait_for_timeout(10)
        check(case + '-pointer-selection-started', bool(blocked))
        page.keyboard.press('Escape')
        selector.focus()
        page.keyboard.press('Home')                  # ...and a keyboard choice that wins
        page.wait_for_function("window.nonpareilTest.currentModel === '01'", timeout=15000)
        check(case + '-keyboard-winner-keeps-focus', page.evaluate('document.activeElement.id') == 'model-select')
        blocked[0].continue_()
        page.wait_for_timeout(500)
        check(case + '-late-pointer-neither-wins-nor-steals-focus',
              page.evaluate(MODEL) == '01' and page.evaluate('document.activeElement.id') == 'model-select',
              page.evaluate(MODEL))
    if case == 'pointer-selection':
        selector = page.locator('#model-select')
        selector.focus()
        selector.click()
        selector.select_option('16c')
        page.wait_for_function("window.nonpareilTest.currentModel === '16c'", timeout=15000)
        page.wait_for_function("document.activeElement.id === 'face'")
        check(case + '-returns-focus-to-the-face', True)
    check(case + '-no-page-errors', not errors, errors)
    # The subdirectory case forwards every request through route.fetch; closing the context while one is still in
    # flight disposes its response and Playwright raises that in the next call. Let the handlers finish first.
    page.unroute_all(behavior='wait')
    context.close()


def main():
    args = arguments(__doc__)
    from playwright.sync_api import sync_playwright
    with served(args.url) as base, sync_playwright() as pw:
        exe = sorted((Path.home() / '.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
        browser = pw.chromium.launch(executable_path=str(exe), args=HOSTS)
        glue = fetch(base + '/nonpareil_js.js')
        wasm = fetch(base + '/nonpareil_js.wasm')
        for case in CASES:
            run_case(browser, base, case, glue, wasm)
        browser.close()
    sys.exit(check.finish())


if __name__ == '__main__':
    main()
