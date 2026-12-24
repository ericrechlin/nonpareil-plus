#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""With the adaptive skin on one model (12C), then the
adaptive skin on another (15C), going back to the first drew garbage until
the skin was selected again. This test drives that exact sequence through the
page's model and skin menus and checks, after each step, that the canvas
holds the core's current frame at the current render size. It then compares
the returning 12C with a fresh adaptive 12C opened in a new page at the same
size.

    python3 tools/test_web_adaptive_model_switch.py [--url URL] [--output DIR]
"""
import base64
import io
import sys

import numpy
from PIL import Image

from web_test_support import Checks, arguments, chromium, new_page, served

check = Checks()
# Compared in the page: the canvas as drawn against the core's own frame
# (0xAARRGGBB words) at its current render size, converted as drawFace does.
# Only the counts and a PNG of the canvas come back.
FRAME = '''() => {
  const M = window.nonpareilTest.module(), canvas = document.getElementById('face');
  const w = M._npw_width(), h = M._npw_height();
  const out = {w, h, cw: canvas.width, ch: canvas.height, adaptive: M._npw_adaptive(), differing: -1};
  if (canvas.width === w && canvas.height === h && w && h) {
    const words = new Uint32Array(M.HEAPU8.buffer, M._npw_pixels(), w * h);
    const shown = canvas.getContext('2d').getImageData(0, 0, w, h).data;
    let differing = 0;
    for (let i = 0; i < w * h; i++) {
      const v = words[i];
      /* The rounded corners are transparent or translucent: a canvas keeps no colour for them
         that can be read back exactly, so there only the alpha must be the core's. */
      if (shown[4 * i + 3] !== (v >>> 24)) differing++;
      else if (shown[4 * i + 3] === 255 && (shown[4 * i] !== ((v >>> 16) & 255) ||
          shown[4 * i + 1] !== ((v >>> 8) & 255) || shown[4 * i + 2] !== (v & 255))) differing++;
    }
    out.differing = differing;
  }
  out.png = canvas.toDataURL('image/png');
  return out;
}'''


def frame(page):
    f = page.evaluate(FRAME)
    data = base64.b64decode(f.pop('png').split(',', 1)[1])
    image = numpy.array(Image.open(io.BytesIO(data)).convert('RGB'))
    return f, image


def settle(page, model, skin):
    page.wait_for_function('([m, s]) => window.nonpareilTest.currentModel === m && '
                           'window.nonpareilTest.currentSkin === s', arg=[model, skin], timeout=90000)
    page.wait_for_timeout(1500)   # several animation frames, as a user would wait


def choose_model(page, model, skin):
    page.select_option('#model-select', model)
    page.wait_for_function('m => window.nonpareilTest.currentModel === m', arg=model, timeout=90000)
    page.wait_for_timeout(300)
    if page.evaluate('window.nonpareilTest.currentSkin') != skin:
        page.select_option('#skin-select', skin)
    settle(page, model, skin)


def canvas_matches_core(name, page, output):
    f, shown = frame(page)
    check(name + '-canvas-is-the-core-frame', f['adaptive'] == 1 and f['differing'] == 0,
          {'canvas': (f['cw'], f['ch']), 'core': (f['w'], f['h']), 'differing_pixels': f['differing']})
    page.locator('#face-frame').screenshot(path=str(output / f'item10-{name}.png'))
    return f, shown


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=2)
        choose_model(page, '12c', 'adaptive')
        canvas_matches_core('12c-adaptive', page, args.output)
        choose_model(page, '15c', 'adaptive')
        canvas_matches_core('15c-adaptive', page, args.output)
        choose_model(page, '12c', 'adaptive')          # back: garbage was seen here
        f, back = canvas_matches_core('12c-again', page, args.output)
        check('no-page-errors', not page.errors, page.errors)

        # A fresh page with the same preferences opens the adaptive 12C directly.
        fresh = new_page(browser, base, scale=2)
        choose_model(fresh, '12c', 'adaptive')
        g, first = canvas_matches_core('12c-fresh', fresh, args.output)
        same = back.shape == first.shape
        differing = int((back != first).any(axis=2).sum()) if same else -1
        # The display may differ (state carried over); the faceplate must not.
        check('12c-again-matches-a-fresh-render', same and differing <= 0.02 * back.shape[0] * back.shape[1],
              {'shapes': (back.shape, first.shape), 'differing_pixels': differing})
        check('fresh-no-page-errors', not fresh.errors, fresh.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
