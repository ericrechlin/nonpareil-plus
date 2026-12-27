#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The page's
tabs. Check the tool order and keyboard navigation on
programmable and nonprogrammable models, and verify that the Back Label
tab draws beside the live calculator at wide and narrow widths.

    python3 tools/test_web_tabs.py [--url URL] [--output DIR]
"""
import sys

from web_test_support import (Checks, arguments, choose_state, chromium, click_key,
                              display, new_page, open_model, served, until)

check = Checks()

# Program Memory precedes Stack and Registers on programmable models.
WITH_BACK = ['41cx', '15c', '67']
WITHOUT_BACK = ['97', '21']
EXPECTED = {
    '41cx': ['stack', 'nut-ram', 'program-debugger', 'programs', 'library', 'modules', 'back',
             'keyboard', 'debugger', 'settings'],
    '15c': ['stack', 'nut-ram', 'program-debugger', 'programs', 'library', 'back', 'keyboard', 'debugger', 'settings'],
    '67': ['stack', 'program-debugger', 'programs', 'library', 'cards', 'back', 'keyboard', 'debugger', 'settings'],
    '97': ['stack', 'program-debugger', 'programs', 'library', 'cards', 'printer', 'keyboard', 'debugger', 'settings'],
    '21': ['stack', 'keyboard', 'debugger', 'settings'],
}


def visible_tabs(page):
    return [b.get_attribute('data-tab') for b in page.locator('#tabs button[data-tab]').all()
            if b.is_visible()]


INK = """(selector) => {
  const c = document.querySelector(selector + ' canvas');
  if (!c) return 0;
  const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  const first = d[0] + d[1] * 256 + d[2] * 65536;
  let other = 0;
  for (let i = 0; i < d.length; i += 4)
    if (d[i] + d[i + 1] * 256 + d[i + 2] * 65536 !== first) other++;
  return other / (d.length / 4); }"""


def pane_state(page):
    return page.evaluate("""() => ({
      tabActive: document.getElementById('tab-back').classList.contains('active'),
      tabCanvas: !!document.querySelector('#tab-back-scroll canvas'),
      tabCss: (() => { const c = document.querySelector('#tab-back-scroll canvas');
        const r = c && c.getBoundingClientRect();
        return r ? [Math.round(r.width), Math.round(r.height)] : null; })(),
      tabColumn: document.getElementById('tab-back-scroll').clientWidth,
      face: !document.getElementById('face-frame').hidden,
      /* The header's Back Label button and its full-pane
         view are gone; the sidebar tab is the one way to the back label. */
      headerButton: !!document.getElementById('back-toggle'),
      paneView: !!document.getElementById('back-view'),
      memoryTab: !!document.querySelector('[data-tab="memory"]'),
      active: document.querySelector('#tabs button.active').dataset.tab})""")


def no_sideways_scroll(page):
    return page.evaluate("""() => {
      const pane = document.getElementById('side-pane');
      return pane.scrollWidth <= pane.clientWidth + 1; }""")


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)

        follow = new_page(browser, base, width=2400)
        for model in ('15c', '41cx', '35', '12c'):
            open_model(follow, model)
            if model == '15c':
                for name in ('stack', 'programs', 'program-debugger'):
                    if not follow.locator('#tab-' + name).is_visible():
                        follow.click(f'#tabs button[data-tab="{name}"]')
            shown = follow.locator('.panel:visible').evaluate_all('(ps) => ps.map(p => p.dataset.panel).filter(Boolean).sort()')
            wanted = ['program-debugger', 'programs', 'stack'] if model in ('15c', '41cx') else ['stack']
            check('tools-follow-' + model, shown == wanted, shown)
            follow.screenshot(path=str(args.output / ('switch-' + model + '.png')))
        # A state of the same model used to bypass the program draft question.
        if not follow.locator('#tab-programs').is_visible():
            follow.click('#tabs button[data-tab="programs"]')
        with follow.expect_download() as download:
            follow.evaluate("document.getElementById('state-save').click()")
        data = download.value.path().read_bytes()
        follow.click('#pm-edit-text')
        follow.fill('#pm-text', 'unfinished listing')
        choose_state(follow, data)
        follow.wait_for_timeout(300)
        asked = follow.locator('#discard-program').is_visible()
        check('ask-before-same-model-restore', asked)
        if asked:
            follow.keyboard.press('Escape')
            check('cancel-keeps-listing', follow.input_value('#pm-text') == 'unfinished listing')
            choose_state(follow, data)
            follow.click('#discard-program')
            follow.wait_for_selector('#pm-text', state='hidden')
            check('state-keeps-editor', follow.locator('#tab-programs').is_visible())
        check('no-switch-errors', not follow.errors, follow.errors)
        follow.close()

        # The tab order, and the conditional tabs, per model.
        for model, expected in EXPECTED.items():
            open_model(page, model)
            check(model + '-tab-order', visible_tabs(page) == expected,
                  visible_tabs(page))

        # A top-bar button opens its panel.
        open_model(page, '15c')
        page.click('#tabs button[data-tab="stack"]')
        state = page.evaluate("""() => ({
          open: !document.getElementById('side-pane').classList.contains('collapsed'),
          active: document.querySelector('#tabs button.active').dataset.tab,
          pane: document.querySelector('.tab.active').id})""")
        check('panel-opens-on-files',
              state == {'open': True, 'active': 'stack', 'pane': 'tab-stack'}, state)
        page.screenshot(path=str(args.output / 'item217-files-first-15c.png'))

        # The keyboard help is a tab now; the expandable section
        # below the calculator is gone. The table still comes from the core.
        check('keyboard-section-gone', page.locator('#keyboard-help').count() == 0)
        page.click('.panel[data-panel="stack"] .panel-close')
        page.click('#tabs button[data-tab="keyboard"]')
        state = page.evaluate("""() => ({
          pane: document.querySelector('.tab.active').id,
          rows: document.querySelectorAll('#keyboard-rows tr').length,
          intro: document.getElementById('keyboard-intro').textContent,
          scheme: document.getElementById('keymap-scheme') !== null})""")
        check('keyboard-tab-holds-the-help',
              state['pane'] == 'tab-keyboard' and state['rows'] == 39 and
              state['scheme'] and 'Semantic' in state['intro'] and
              'Tab = f' in state['intro'], state)
        page.select_option('#keymap-scheme', '1')
        check('keyboard-tab-scheme-switches',
              'Alphabetic' in page.locator('#keyboard-intro').inner_text())
        page.select_option('#keymap-scheme', '0')
        # The calculator keeps running while the tab is open (only the
        # help moved, not the calculator): a real key click still computes.
        page.evaluate('document.activeElement.blur()')
        if not display(page).strip():
            click_key(page, base, '15c', 41)
        check('keyboard-tab-live-calculator',
              until(page, lambda: display(page).strip(), 5), display(page))
        page.screenshot(path=str(args.output / 'item220-keyboard-tab-15c.png'))

        # The Back Label tab draws the label inside the tab,
        # beside the live calculator; now it is the one
        # way to the label (the header's button is retired).
        for model in WITH_BACK:
            open_model(page, model)
            page.click('#tabs button[data-tab="back"]')
            page.wait_for_timeout(300)
            state = pane_state(page)
            ink = page.evaluate(INK, '#tab-back-scroll')
            fits = state['tabCss'] and state['tabCss'][0] <= state['tabColumn'] + 1
            check(model + '-rear-tab-draws-inside-the-tab',
                  state['tabActive'] and state['tabCanvas'] and
                  0.01 < ink < 0.6 and fits and state['tabCss'][0] >= 100,
                  (state, ink))
            # The live calculator stays, and no other way to the back label
            # remains: no header button, no pane view, no Memory tab.
            check(model + '-calculator-stays-visible',
                  state['face'] and not state['headerButton'] and
                  not state['paneView'] and not state['memoryTab'], state)
            # The tab's paint is the core's render at its own size.
            exact = page.evaluate("""(() => {
              const c = document.querySelector('#tab-back-scroll canvas');
              const M = window.nonpareilTest.module(), scale = parseFloat(c.dataset.scale);
              const p = M._npw_back_view(scale, 0, 0, c.width, c.height);
              let same = !!p;
              if (p) {
                const words = new Uint32Array(M.HEAPU8.buffer, p, c.width * c.height);
                const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
                for (let i = 0; same && i < words.length; i++) {
                  const v = words[i];
                  same = d[4*i] === ((v >>> 16) & 255) && d[4*i+1] === ((v >>> 8) & 255) &&
                         d[4*i+2] === (v & 255);
                }
              }
              M._npw_back_diagram_free();
              return same; })()""")
            check(model + '-tab-pixels-are-the-core-render', exact)
            page.screenshot(path=str(args.output / f'item217-rear-tab-{model}.png'))
            # Switching tabs and back keeps the calculator and re-draws the tab.
            page.click('.panel[data-panel="back"] .panel-close')
            page.click('#tabs button[data-tab="stack"]')
            page.wait_for_timeout(150)
            state = pane_state(page)
            check(model + '-another-tab-keeps-the-calculator',
                  state['face'] and not state['tabActive'], state)
            page.click('#tabs button[data-tab="back"]')
            page.wait_for_timeout(300)
            check(model + '-tab-returns-and-redraws', pane_state(page)['tabCanvas'])
            before_click = pane_state(page)
            page.click('#tab-back-scroll')
            state = pane_state(page)
            check(model + '-click-leaves-the-label-fitted',
                  state['tabActive'] and state['tabCss'] == before_click['tabCss'] and
                  state['tabCss'][0] <= state['tabColumn'] + 1, state)
            # Switching to another tab just shows it (the
            # calculator never left), and the retired header button and
            # Memory tab stay gone after all of the above.
            page.click('.panel[data-panel="back"] .panel-close')
            page.click('#tabs button[data-tab="stack"]')
            page.wait_for_timeout(200)
            state = pane_state(page)
            check(model + '-another-tab-just-shows-it',
                  state['face'] and not state['tabActive'] and
                  state['active'] == 'stack' and not state['headerButton'] and
                  not state['paneView'] and not state['memoryTab'], state)
            # A model change re-points the tab at the new calculator, or
            # takes Files over when the new model has no rear plate.
            open_model(page, '21')
            state = pane_state(page)
            hidden = page.evaluate(
                "document.querySelector('[data-tab=\"back\"]').offsetParent === null")
            check('model-change-releases-the-tab',
                  state['face'] and hidden and state['active'] == 'stack',
                  (state, hidden))
            open_model(page, model)

        # One viewer on one Voyager (15C), without the
        # header's pane view: the tab's size survives a round trip
        # through another tab, and a resize repaints it at its new size
        # (never a hidden fallback width: it stays wider than a thumbnail
        # and fits its column).
        def tab_size():
            return page.evaluate("""() => {
              const r = document.querySelector('#tab-back-scroll canvas').getBoundingClientRect();
              return [Math.round(r.width), Math.round(r.height)]; }""")

        open_model(page, '15c')
        page.click('#tabs button[data-tab="back"]')
        page.wait_for_timeout(350)
        size = tab_size()
        page.click('#tabs button[data-tab="stack"]')
        page.wait_for_timeout(250)
        page.click('#tabs button[data-tab="back"]')
        page.wait_for_timeout(350)
        again = tab_size()
        check('tab-repaint-stable-after-another-tab',
              abs(again[0] - size[0]) <= 1 and abs(again[1] - size[1]) <= 1, (size, again))
        page.set_viewport_size({'width': 760, 'height': 900})
        page.wait_for_timeout(600)
        repainted = page.evaluate("""() => {
          const c = document.querySelector('#tab-back-scroll canvas');
          const r = c && c.getBoundingClientRect();
          return {tab: r ? [Math.round(r.width), Math.round(r.height)] : null,
                  tabColumn: document.getElementById('tab-back-scroll').clientWidth}; }""")
        check('resize-repaints-the-tab',
              repainted['tab'] and repainted['tab'][0] > 100 and
              repainted['tab'][0] <= repainted['tabColumn'] + 1 and
              repainted['tab'] != size, (repainted, size))
        page.set_viewport_size({'width': 1400, 'height': 900})
        page.click('.panel:not([hidden]) .panel-close')  # collapse with the tab active…
        page.set_viewport_size({'width': 480, 'height': 800})
        page.wait_for_timeout(400)
        page.click('#tabs button[data-tab="back"]')  # …open again: the column is measured
        page.wait_for_timeout(400)
        state = pane_state(page)
        check('expand-after-collapse-repaints-at-the-real-width',
              state['tabCanvas'] and state['tabCss'] and
              state['tabCss'][0] > 100 and
              state['tabCss'][0] <= state['tabColumn'] + 1, state)

        # Models without a rear plate have no tab and no way to show a back.
        page.click('#tabs button[data-tab="stack"]')
        for model in WITHOUT_BACK:
            open_model(page, model)
            check(model + '-no-rear-tab',
                  not page.locator('#tabs button[data-tab="back"]').is_visible())

        # The tab strip works from the keyboard: Tab reaches the strip's
        # buttons in order and Enter opens the rear faceplate in the tab
        # (the calculator stays).
        page.click('.panel:not([hidden]) .panel-close')
        page.focus('#tabs button[data-tab="stack"]')
        page.keyboard.press('Tab')
        reached = page.evaluate("document.activeElement.id")
        check('tab-skips-hidden-buttons', reached == 'theme', reached)
        open_model(page, '15c')
        page.evaluate("document.querySelectorAll('.panel:not([hidden]) .panel-close').forEach(b => b.click())")
        page.focus('#tabs button[data-tab="library"]')
        page.keyboard.press('Tab')
        reached = page.evaluate("document.activeElement.dataset.tab")
        check('tab-reaches-rear-faceplate-button', reached == 'back', reached)
        page.keyboard.press('Enter')
        page.wait_for_timeout(400)
        state = pane_state(page)
        check('enter-opens-the-rear-faceplate-in-the-tab',
              state['tabActive'] and state['tabCanvas'] and state['face'] and
              not state['paneView'], state)
        page.keyboard.press('Enter')
        page.wait_for_timeout(200)
        check('enter-again-closes-it', not page.locator('.panel[data-panel="back"]').is_visible() and
              page.locator('#face-frame').is_visible())
        page.keyboard.press('Enter')
        page.wait_for_timeout(200)

        # Wide and narrow widths, models with and without rear plates: every
        # expected tab stays visible, nothing scrolls sideways, the rear tab
        # draws its label inside the tab beside the live calculator, and the
        # keyboard tab opens.
        for width, height in ((1400, 900), (480, 800)):
            for model, expected in (('41cx', EXPECTED['41cx']), ('97', EXPECTED['97'])):
                page.set_viewport_size({'width': width, 'height': height})
                open_model(page, model)
                page.wait_for_timeout(300)
                check(f'{model}-{width}-tabs-visible', visible_tabs(page) == expected,
                      visible_tabs(page))
                check(f'{model}-{width}-no-sideways-scroll', no_sideways_scroll(page))
                if 'back' in expected:
                    page.click('#tabs button[data-tab="back"]')
                    page.wait_for_timeout(400)
                    state = pane_state(page)
                    fits = state['tabCss'] and state['tabCss'][0] > 100 and \
                        state['tabCss'][0] <= state['tabColumn'] + 1
                    check(f'{model}-{width}-rear-drawn-beside-the-calculator',
                          state['tabCanvas'] and state['face'] and fits, state)
                else:
                    page.click('#tabs button[data-tab="stack"]')
                    page.wait_for_timeout(200)
                    check(f'{model}-{width}-no-back-shown',
                          page.evaluate("!document.getElementById('back-view') && "
                                        "!document.getElementById('tab-back').classList.contains('active')"))
                page.click('#tabs button[data-tab="keyboard"]')
                check(f'{model}-{width}-keyboard-tab-opens', page.locator('#tab-keyboard.active').is_visible())
                if (width, model) in ((480, '41cx'), (1400, '97')):
                    page.screenshot(path=str(args.output /
                                             f'item217-{model}-{width}.png'))
        page.set_viewport_size({'width': 1400, 'height': 900})

        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
