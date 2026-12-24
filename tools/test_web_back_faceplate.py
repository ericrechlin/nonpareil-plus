#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The back labels on
the page: models with a back get a Back Label tab in the
sidebar, which draws the back inside the tab, beside the live calculator,
from the shared core as on Win32: the labels np_back_diagram_render draws
for the 41C/CV/CX and (drawn art instead of photographs) every
Voyager: 10C, 11C, 12C, 15C, 15C-192, 16C and 16C-EXTENDED. Other models
have no Back Label tab. An earlier change retired the header's Back button and its
full-pane view, so the tab is the one way to the back label. Since
0.16 the back is vector: the page paints it at the size it is shown,
and the canvas must be exactly the core's paint at the fitted size and
after window resizes at device pixel ratio 1 and 2.

    python3 tools/test_web_back_faceplate.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import (Checks, arguments, chromium, click_key, display,
                              new_page, open_model, served, until)

check = Checks()
# The 35, 65 and 67 have a drawn back now (with the 45, 55, 70, 80 and 19C, which the web does not list).
DIAGRAM = ['41c', '41cv', '41cx', '16c', '10c', '11c', '12c', '15c', '35', '65', '67']
NONE = ['21', '25', '97', '10', '01', '31e']
TAB, SCROLL = '#tabs button[data-tab="back"]', '#tab-back-scroll'


def show_tab(page):
    """The Back Label tab on show (a trusted click also opens the panel)."""
    page.click(TAB)
    page.wait_for_timeout(300)


# The canvas against its CSS size and against the core's paint at its scale,
# compared in the page (only the verdict crosses over).
VECTOR = """() => {
  const c = document.querySelector('#tab-back-scroll canvas'), r = c.getBoundingClientRect();
  const dpr = window.devicePixelRatio || 1, M = window.nonpareilTest.module();
  const scale = parseFloat(c.dataset.scale);
  const p = M._npw_back_view(scale, Number(c.dataset.x || 0), Number(c.dataset.y || 0), c.width, c.height);
  let same = !!p, painted = 0;
  if (p) {
    const words = new Uint32Array(M.HEAPU8.buffer, p, c.width * c.height);
    const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
    // A canvas larger than the label (a free resize) is painted only over the label; the
    // rest stays clear, so the pixels that are painted are the ones that must be the core's.
    for (let i = 0; same && i < words.length; i++) {
      if (d[4 * i + 3] === 0) continue;
      painted++;
      const v = words[i];
      same = d[4 * i] === ((v >>> 16) & 255) && d[4 * i + 1] === ((v >>> 8) & 255) && d[4 * i + 2] === (v & 255);
    }
    same = same && painted > 0;
  }
  M._npw_back_diagram_free();
  return {canvas: [c.width, c.height], css: [r.width, r.height], dpr, scale, same,
          css_match: Math.abs(r.width * dpr - c.width) <= 1 && Math.abs(r.height * dpr - c.height) <= 1};
}"""

INK = """(() => {
  const c = document.querySelector('#tab-back-scroll canvas');
  if (!c) return 0;
  const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  const first = d[0] + d[1] * 256 + d[2] * 65536;
  let other = 0;
  for (let i = 0; i < d.length; i += 4)
    if (d[i] + d[i + 1] * 256 + d[i + 2] * 65536 !== first) other++;
  return other / (d.length / 4);
})()"""

GEOMETRY = """(() => { const s = document.getElementById('tab-back-scroll');
  const c = s.querySelector('canvas'), r = c.getBoundingClientRect();
  const M = window.nonpareilTest.module();
  return {css: [r.width, r.height], design: [M._npw_back_design_width(), M._npw_back_design_height()],
          pane: [s.clientWidth, s.clientHeight], scroll: [s.scrollWidth, s.scrollHeight],
          window: window.innerHeight}; })()"""


def vector_exact(page):
    return page.evaluate(VECTOR)


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        for model in DIAGRAM:
            open_model(page, model)
            check(model + '-has-back-label-tab', page.locator(TAB).is_visible())
            show_tab(page)
            check(model + '-back-shown-beside-the-calculator',
                  page.locator('#tab-back').is_visible() and page.locator('#face-frame').is_visible())
            ink = page.evaluate(INK)
            check(model + '-diagram-drawn', 0.01 < ink < 0.6, ink)
            # 0.16: the back is vector, painted at the size it is
            # shown. The canvas has as many pixels as it covers on screen (no
            # browser scaling), and they are exactly the core's paint of the
            # label at that scale (np_back_diagram_render_view).
            exact = vector_exact(page)
            check(model + '-painted-at-its-shown-size', exact['css_match'], exact)
            check(model + '-pixels-are-the-core-render', exact['same'], exact)
            check(model + '-only-the-drawn-label', page.evaluate(
                "document.querySelectorAll('#tab-back-scroll > *').length === 1 && "
                "!document.querySelector('#tab-back-scroll img') && !document.getElementById('back-caption')"))
            # Fitted, the whole label shows in the tab's column at its own
            # proportions, and clicking leaves the label at that size.
            fit = page.evaluate(GEOMETRY)
            ratio_kept = abs(fit['css'][1] / fit['css'][0] - fit['design'][1] / fit['design'][0]) < 0.01
            whole = fit['scroll'][0] <= fit['pane'][0] + 1 and fit['scroll'][1] <= fit['pane'][1] + 1
            check(model + '-fitted-whole-and-in-proportion',
                  ratio_kept and whole and fit['css'][0] <= fit['pane'][0] + 1 and
                  fit['css'][1] <= fit['window'] * 0.8 + 1, fit)
            page.click(SCROLL)
            check(model + '-click-keeps-fitted-size', page.evaluate(GEOMETRY) == fit)
            check(model + '-pixels-still-match-after-click', vector_exact(page)['same'])
            if model in ('15c', '41cx', '16c', '10c', '11c', '12c'):
                page.locator('#tab-back').screenshot(path=str(args.output / f'item25-back-{model}.png'))
            # The tab is the one way; the header's button and its
            # full-pane view are gone, and another tab just shows itself.
            page.click('.panel[data-panel="back"] .panel-close')    # panels stay open beside each other
            page.click('#tabs button[data-tab="stack"]')
            page.wait_for_timeout(200)
            check(model + '-the-tab-is-the-one-way',
                  page.locator('#back-toggle').count() == 0 and
                  page.locator('#back-view').count() == 0 and
                  page.locator('#face-frame').is_visible() and
                  not page.locator('#tab-back').is_visible())
        for model in NONE:
            open_model(page, model)
            check(model + '-no-back-label-tab', not page.locator(TAB).is_visible())

        # The Web-only ALPHA Keys tab is removed (it
        # was confusing to leave the back view from); the Back Label tab is
        # the one way in. Checked on an HP-41 and a non-HP-41.
        for model in ('41cv', '15c'):
            open_model(page, model)
            check(model + '-alpha-tab-removed',
                  page.locator('#alpha-back').count() == 0 and
                  not [b for b in page.locator('#tabs button').all_text_contents()
                       if 'ALPHA' in b],
                  page.locator('#tabs button').all_text_contents())
            show_tab(page)
            check(model + '-back-shown-in-the-tab', page.evaluate(INK) > 0.01)
            page.click('#tabs button[data-tab="stack"]')
            page.wait_for_timeout(200)
            show_tab(page)
            check(model + '-back-shown-again', page.evaluate(INK) > 0.01)

        # A window resize repaints the back at its new size, sharp, on
        # a standard and a high-density display (DPR 1 and 2); the tab keeps
        # fitting its column and the window's height.
        for dpr in (1, 2):
            other = new_page(browser, base, scale=dpr, width=1400, height=1100)
            for model in ('15c', '41cx'):
                other.set_viewport_size({'width': 1400, 'height': 1100})
                open_model(other, model)
                other.click(TAB)
                other.locator(f'{SCROLL} canvas[data-scale][aria-label="Back label of the HP-{model.upper()}"]').wait_for()
                sizes = []
                for width, height in ((1400, 1100), (760, 900), (1800, 1300)):
                    other.set_viewport_size({'width': width, 'height': height})
                    if sizes:
                        # The resize handler repaints after a debounce. Wait
                        # for the next canvas size before reading its pixels.
                        other.wait_for_function(
                            f"""([w, h]) => {{
                                const canvas = document.querySelector('{SCROLL} canvas');
                                return canvas && (canvas.width !== w || canvas.height !== h);
                            }}""",
                            arg=sizes[-1], timeout=5000)
                    exact = vector_exact(other)
                    fit = other.evaluate(GEOMETRY)
                    sizes.append(exact['canvas'])
                    check(f'{model}-dpr{dpr}-{width}x{height}-repainted-at-its-size',
                          exact['css_match'] and exact['same'] and exact['dpr'] == dpr and
                          fit['css'][0] <= fit['pane'][0] + 1 and
                          fit['css'][1] <= height * 0.8 + 1, (exact, fit))
                    if (width, height) == (760, 900):
                        other.locator('#tab-back').screenshot(path=str(args.output / f'back-label-{model}-dpr{dpr}-narrow.png'))
                # Each window shape gives the label its own size (the repaint
                # really happened); a wider, taller window shows it larger.
                check(f'{model}-dpr{dpr}-follows-the-window',
                      len({tuple(size) for size in sizes}) == 3 and
                      sizes[2][0] >= sizes[0][0] and sizes[2][1] >= sizes[0][1], sizes)
            check(f'dpr{dpr}-no-page-errors', not other.errors, other.errors)
            other.context.close()

        # Findable, as it stands: the Back Label
        # tab is named for what it shows, says so in its tooltip, and is
        # reached and used from the keyboard (Tab, then Enter or Space).
        open_model(page, '15c')
        button = page.locator(TAB)
        check('tab-named-back-label', button.get_attribute('aria-label') == 'Back Label' and
              button.get_attribute('title') == 'Back Label', button.get_attribute('title'))
        page.evaluate("document.querySelectorAll('.panel:not([hidden]) .panel-close').forEach(b => b.click())")
        page.focus('#tabs button[data-tab="library"]')    # the button before it on a 15C
        page.keyboard.press('Tab')
        check('tab-reaches-the-back-label-tab',
              page.evaluate("document.activeElement.dataset.tab") == 'back',
              page.evaluate("document.activeElement.id || document.activeElement.dataset.tab"))
        page.keyboard.press('Enter')
        page.wait_for_timeout(200)
        check('enter-shows-the-back', page.evaluate(INK) > 0.01 and
              page.locator('#face-frame').is_visible())
        page.locator('#side-pane').screenshot(path=str(args.output / 'back-label-tab-15c.png'))
        page.evaluate("document.querySelectorAll('.panel:not([hidden]) .panel-close').forEach(b => b.click())")
        page.focus('#tabs button[data-tab="library"]')
        page.keyboard.press('Tab')
        page.keyboard.press('Space')
        page.wait_for_timeout(200)
        check('space-opens-the-back-label-too', page.locator('#tab-back').is_visible() and page.evaluate(INK) > 0.01)
        open_model(page, '41cx')
        page.locator('[data-tab="stack"]').click()
        # There is no Web-only ALPHA Keys tab: the Back
        # Label tab is the one way to the HP-41's back keyboard (its ALPHA
        # reference), checked on the Files tab that used to hold it.
        check('hp41-alpha-tab-gone-files-tab-open', page.locator('#alpha-back').count() == 0)
        show_tab(page)
        check('hp41-back-label-tab-shows-the-back', page.evaluate(INK) > 0.01)

        # The calculator keeps running beside the back label.
        open_model(page, '11c')
        show_tab(page)
        page.click(SCROLL)
        open_model(page, '15c')
        show_tab(page)
        page.evaluate('window.scrollTo(0, 0)')   # the clicks above scrolled the page; click_key aims in the viewport
        if not display(page).strip():
            click_key(page, base, '15c', 41)
        check('calculator-still-running', until(page, lambda: display(page).strip(), 5), display(page))
        check('no-separate-js-drawing', page.evaluate("typeof NonpareilBack === 'undefined'"))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
