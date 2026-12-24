#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A deployment that serves the wrong thing must say so, not hang or half-load.

For the model the page opens first (the 15C's adaptive skin: KML, NCD, faces and
fonts), each file in turn is answered with a 404, with an empty body and with an HTML
page (a host's fallback page, status 200): the page must stop with a "Load failed:"
message naming the folder, open no model, and raise no page error. A broken saved card
library (a snapshot that is not a library) must not stop the page loading a model.

Rewritten onto the nonpareilTest API for the 0.19 consolidation.

    python3 tools/test_web_release_failures.py [--url URL] [--output DIR]
"""
import re
import sys

from web_test_support import Checks, arguments, chromium, fetch, new_page, served

check = Checks()
READY = ("(window.nonpareilTest && window.nonpareilTest.currentModel) || "
         "document.getElementById('status').textContent.startsWith('Load failed')")
MODEL = 'window.nonpareilTest.currentModel'
HTML = '<html>Deployment fallback</html>'


def files_of(base, model):
    """The files the page fetches to open a model's adaptive skin: KML, NCD, faces, fonts."""
    folder = f'{base}/faceplates/{model}-adaptive'
    kml = fetch(f'{folder}/{model}.kml').decode('latin-1')
    names = {f'{model}.kml'} | set(re.findall(r'face\s+"([^"]+)"', kml))
    names.add(f'{model}.ncd')
    faces = [fetch(f'{folder}/{n}').decode('utf-8') for n in re.findall(r'face\s+"([^"]+)"', kml)]
    for text in faces:
        names |= set(re.findall(r'^font\s+\w+\s+"([^"]+)"', text, re.M))
    return sorted(names)


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        names = files_of(base, '15c')
        check('files-found', len(names) >= 4 and any(n.endswith('.kml') for n in names) and
              any(n.endswith('.ttf') for n in names), names)
        page = new_page(browser, base)
        check('fresh-loads', page.evaluate(MODEL) == '15c', page.evaluate(MODEL))
        page.context.close()
        for name in names:
            for how in ('404', 'empty', 'html'):
                context = browser.new_context()
                page = context.new_page()
                errors = []
                page.on('pageerror', lambda e: errors.append(str(e)))
                answer = {'404': dict(status=404, body='missing'), 'empty': dict(status=200, body=''),
                          'html': dict(status=200, content_type='text/html', body=HTML)}[how]
                page.route(('**/calculators/15c/' if name.endswith('.ncd') else '**/faceplates/15c-adaptive/') + name + '*', (lambda a: lambda route: route.fulfill(**a))(answer))
                page.goto(base + '/index.html')
                page.wait_for_function(READY, timeout=60000)
                page.wait_for_timeout(300)
                state = page.evaluate("({model: " + MODEL + ", status: document.getElementById('status').textContent})")
                check(f'{name}-{how}-stops-with-a-message',
                      state['model'] is None and state['status'].startswith('Load failed:'), state)
                check(f'{name}-{how}-no-page-error', not errors, errors)
                context.close()
        # A saved card library that is not a library.
        context = browser.new_context()
        context.add_init_script("""
          if (!sessionStorage.getItem('broke')) { sessionStorage.setItem('broke', '1');
            const open = indexedDB.open('nonpareil-card-libraries', 1);
            open.onupgradeneeded = () => open.result.createObjectStore('libraries');
            open.onsuccess = () => { const tx = open.result.transaction('libraries', 'readwrite');
              tx.objectStore('libraries').put([{source: 'broken', files: [{name: 'manifest.xml',
                data: new TextEncoder().encode('not XML')}]}], 'snapshot'); }; }""")
        page = context.new_page()
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(base + '/index.html')
        page.wait_for_function(READY, timeout=60000)
        page.reload()
        page.wait_for_function(READY, timeout=60000)
        check('broken-saved-library-still-loads-a-model', page.evaluate(MODEL) == '15c', page.evaluate(MODEL))
        check('broken-saved-library-no-page-error', not errors, errors)
        context.close()
    sys.exit(check.finish())


if __name__ == '__main__':
    main()
