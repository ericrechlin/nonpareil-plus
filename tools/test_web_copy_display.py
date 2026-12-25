#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Copy Display as Text / as Image on the web page (as
Win32's Edit menu): two buttons under the display text, Ctrl+Shift+C for the
text and Ctrl+Alt+C for the image. Ctrl alone, Ctrl+Shift+Alt+C and AltGr+C
copy nothing (Ctrl+C is the browser's copy event: lite/clipboard_replay.py), and the shortcuts never reach the calculator. The text is the
shared decoder's; the image is the display's rectangle of the faceplate, as a
PNG, pixel for pixel. Checked on the 15C, an adaptive 12C and an HP-21.

The page's clipboard is replaced by a recorder before the page loads: this
test never touches a real clipboard.

    python3 tools/test_web_copy_display.py [--url URL] [--output DIR]
"""
import base64
import io
import sys

import numpy
from PIL import Image

from web_test_support import (ROOT, Checks, arguments, chromium, click_key, display,
                              open_model, served, until)

check = Checks()
RECORDER = '''
  window.__copies = [];
  const toBase64 = buffer => { let s = ''; const bytes = new Uint8Array(buffer);
    for (let i = 0; i < bytes.length; i++) s += String.fromCharCode(bytes[i]); return btoa(s); };
  Object.defineProperty(navigator, 'clipboard', {configurable: true, value: {
    writeText: async text => { window.__copies.push({type: 'text', text}); },
    write: async items => { for (const item of items) for (const type of item.types)
      window.__copies.push({type, data: toBase64(await (await item.getType(type)).arrayBuffer())}); },
  }});
'''


def copies(page, clear=True):
    out = page.evaluate('() => { const c = window.__copies.slice(); return c; }')
    if clear:
        page.evaluate('() => { window.__copies = []; }')
    return out


def png(entry):
    return numpy.array(Image.open(io.BytesIO(base64.b64decode(entry['data']))).convert('RGB'))


def canvas_crop(page):
    box = [int(v) for v in page.evaluate("window.nonpareilTest.module().UTF8ToString("
                                         "window.nonpareilTest.module()._npw_display_box())").split()]
    data = page.evaluate('''([x, y, w, h]) => Array.from(document.getElementById('face')
      .getContext('2d').getImageData(x, y, w, h).data)''', box)
    return box, numpy.array(data, dtype=numpy.uint8).reshape(box[3], box[2], 4)[..., :3]


def image_matches(name, page, entry):
    box, crop = canvas_crop(page)
    got = png(entry)
    check(name + '-image-is-the-display', got.shape == crop.shape and (got == crop).all(),
          {'box': box, 'png': got.shape, 'crop': crop.shape})


def focus_face(page):
    page.evaluate("document.getElementById('face').focus()")


def main():
    args = arguments(__doc__, ROOT / 'doc' / 'native' / 'evidence' / 'web-0.15-2026-11-15')
    with served(args.url) as base, chromium() as browser:
        context = browser.new_context(viewport={'width': 1400, 'height': 1100}, device_scale_factor=2)
        context.add_init_script(RECORDER)
        page = context.new_page()
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(base + '/index.html')
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)

        open_model(page, '15c')
        if not display(page).strip():
            click_key(page, base, '15c', 41)
        until(page, lambda: display(page).strip(), 5)
        click_key(page, base, '15c', 35)               # as test_web_reset_confirm.py
        for key in (37, 38, 39):                       # 1 2 3
            click_key(page, base, '15c', key)
        until(page, lambda: '123' in display(page), 5)
        page.wait_for_timeout(400)
        copies(page)

        page.click('#copy-display-text')
        got = until(page, lambda: copies(page, clear=False), 5)
        copies(page)
        check('button-copies-text', len(got) == 1 and got[0]['type'] == 'text' and
              got[0]['text'] == display(page) and '123' in got[0]['text'], got)
        page.click('#copy-display-image')
        got = until(page, lambda: copies(page, clear=False), 5)
        copies(page)
        check('button-copies-one-png', len(got) == 1 and got[0]['type'] == 'image/png', [g['type'] for g in got])
        if got:
            image_matches('15c', page, got[0])
            Image.fromarray(png(got[0])).save(args.output / 'copy-display-image-15c.png')
        page.locator('#display-copy').screenshot(path=str(args.output / 'copy-display-buttons.png'))

        # Shortcuts, with the calculator focused.
        before = display(page)
        focus_face(page)
        page.keyboard.press('Control+Shift+KeyC')
        got = until(page, lambda: copies(page, clear=False), 5)
        copies(page)
        check('ctrl-shift-c-copies-text', len(got) == 1 and got[0]['type'] == 'text' and '123' in got[0]['text'], got)
        page.keyboard.press('Control+Alt+KeyC')
        got = until(page, lambda: copies(page, clear=False), 5)
        copies(page)
        check('ctrl-alt-c-copies-image', len(got) == 1 and got[0]['type'] == 'image/png', [g['type'] for g in got])
        for chord in ('Control', 'Control+Shift+Alt+KeyC'):
            page.keyboard.press(chord)
        page.evaluate('''() => document.getElementById('face').dispatchEvent(new KeyboardEvent('keydown',
          {code: 'KeyC', key: '©', ctrlKey: true, altKey: true, modifierAltGraph: true, bubbles: true}))''')
        page.wait_for_timeout(500)
        check('other-chords-copy-nothing', copies(page) == [])
        check('shortcuts-do-not-reach-the-calculator', display(page) == before, (before, display(page)))
        page.keyboard.down('Control')
        page.keyboard.down('Alt')
        page.keyboard.down('KeyC')
        page.keyboard.down('KeyC')                    # auto-repeat
        page.keyboard.up('KeyC')
        page.keyboard.up('Alt')
        page.keyboard.up('Control')
        page.wait_for_timeout(400)
        check('held-chord-copies-once', len(copies(page)) == 1)

        # Two adaptive faces: a 12C and an LED (Woodstock) 21.
        for model, skin in (('12c', 'adaptive'), ('21', 'adaptive')):
            page.evaluate('([m, s]) => window.nonpareilTest.openModel(m, s)', [model, skin])
            page.wait_for_function('([m, s]) => window.nonpareilTest.currentModel === m && '
                                   'window.nonpareilTest.currentSkin === s', arg=[model, skin], timeout=90000)
            page.wait_for_timeout(1200)
            copies(page)
            page.click('#copy-display-image')
            got = until(page, lambda: copies(page, clear=False), 5)
            copies(page)
            if got:
                image_matches(model + (('-' + skin) if skin else ''), page, got[0])
                Image.fromarray(png(got[0])).save(args.output / f'copy-display-image-{model}.png')
            else:
                check(model + '-image-copied', False, 'nothing copied')
            page.click('#copy-display-text')
            got = until(page, lambda: copies(page, clear=False), 5)
            copies(page)
            check(model + '-text-copied', len(got) == 1 and got[0]['text'] == display(page), got)
        check('tooltip-mentions-devtools', 'developer tools' in page.get_attribute('#copy-display-text', 'title'))
        check('no-page-errors', not errors, errors)
        context.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
