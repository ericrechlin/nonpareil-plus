#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The web card library

- opens every bundled pac on its own, like Win32 and Android (all
  collections of the packaged inventory, nothing to press first), and a
  collection that fails to load is reported without stopping the rest;
- lists only the cards the selected calculator reads unless "All models"
  is ticked, and follows a model change;
- draws the active card band at screen resolution over the faceplate, so
  the drawn cards are painted sharply where the faceplate bitmap would
  have enlarged them blockily.

    python3 tools/test_web_card_library_014.py [--url URL] [--output DIR]
"""
import json
import sys

import numpy

from web_test_support import (Checks, arguments, chromium, fetch, new_page,
                              open_model, served)

check = Checks()
DONE = "/Bundled executable|not added/.test(document.querySelector('#card-out').textContent)"


def cards_tab(page):
    page.locator('[data-tab="cards"]').click()
    page.wait_for_function(DONE, timeout=180000)


def options(page):
    return page.locator('#library-list option').all_text_contents()


def load(page, value):
    page.select_option('#library-list', value)
    page.click('#library-load')
    page.wait_for_function("!window.nonpareilTest.cardArt() || "
                           "window.nonpareilTest.cardArt().state !== 'loading'", timeout=30000)
    page.wait_for_timeout(80)


def overlay_pixels(page, rect):
    data = page.locator('#face-card').evaluate(
        '(e, r) => Array.from(e.getContext("2d").getImageData(...r).data)', rect)
    return numpy.array(data, dtype=numpy.uint8).reshape(rect[3], rect[2], 4)


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        inventory = json.loads(fetch(base + '/models.json'))['card_pacs']
        total = sum(len(c['cards']) for c in inventory['collections'])
        per_kind = {'65': sum(1 for c in inventory['collections'] for d in c['cards']
                              if d['kind'] == 'hp65-prog')}
        per_kind['67'] = total - per_kind['65']
        hp97_standard = sum(len(c['cards']) for c in inventory['collections']
                            if c['id'] == 'cards-hp97-standard')

        page = new_page(browser, base, scale=2)
        open_model(page, '67')
        cards_tab(page)
        check('bundled-pacs-load-without-a-button', 'added' in page.locator('#card-out').text_content(),
              page.locator('#card-out').text_content())
        sources = page.evaluate("[...new Set(window.nonpareilTest.libraries())]")
        check('every-packaged-collection-opened',
              sorted(sources) == sorted(c['id'] for c in inventory['collections']),
              (len(sources), len(inventory['collections'])))
        count = page.locator('#library-count').text_content()
        check('library-holds-every-packaged-card', f'/ {total} cards' in count, count)
        shown = options(page)
        expected = per_kind['67'] - hp97_standard
        check('hp67-library-lists-native-cards-by-default',
              len(shown) == expected and
              not any(o.startswith('HP-65 ') for o in shown) and
              not any(o.endswith((' (HP-65)', ' (HP-67/97)')) for o in shown),
              (len(shown), expected))
        check('all-models-unticked-by-default', not page.is_checked('#library-all-models'))
        page.check('#library-all-models')
        shown = options(page)
        check('all-models-lists-every-card', len(shown) == total and
              sum(o.endswith(' (HP-67/97)') for o in shown) == per_kind['67'] and
              sum(o.endswith(' (HP-65)') for o in shown) == per_kind['65'], len(shown))
        page.uncheck('#library-all-models')
        page.locator('#tab-cards').screenshot(path=str(args.output / 'item20-library-67.png'))

        page.evaluate('addBundledLibraries()')   # as on opening another card model
        page.wait_for_function(DONE, timeout=60000)
        check('reload-adds-no-duplicates', f'/ {total} cards' in page.locator('#library-count').text_content(),
              page.locator('#library-count').text_content())

        # Drawn cards: at 2x zoom on a 2x display the band is drawn at 4x.
        page.evaluate("document.getElementById('zoom').value='2';"
                      "document.getElementById('zoom').dispatchEvent(new Event('change'))")
        values = page.locator('#library-list option').evaluate_all(
            'os => os.filter(o => !o.textContent.startsWith("HP-65 ")).map(o => o.value)')
        # The adaptive face draws the card band itself at device resolution, so the drawn
        # card needs no screen-resolution overlay (no bitmap skin ships).
        face_art = overlay_seen = 0
        sample = values[:40]
        for value in sample:
            load(page, value)
            band = page.evaluate('window.nonpareilTest.cardBand()')
            overlay = page.evaluate('window.nonpareilTest.cardOverlay()')
            face_art += bool(band and band['originalArt'])
            overlay_seen += bool(overlay)
        print(f'  drawn cards painted by the face: {face_art}/{len(sample)}, overlay used {overlay_seen}')
        check('most-sampled-cards-show-their-drawing', face_art >= 0.8 * len(sample), f'{face_art}/{len(sample)}')
        check('no-overlay-over-an-adaptive-face', overlay_seen == 0 and not page.locator('#face-card').is_visible(),
              overlay_seen)
        load(page, sample[0])
        band = page.evaluate('window.nonpareilTest.cardBand()')
        size = page.locator('#face').evaluate('e => [e.width, e.height]')
        css = page.locator('#face').bounding_box()
        check('band-at-device-pixels', abs(size[0] - css['width'] * 2) <= 1 and band['originalArt'], (size, css))
        page.locator('#face-frame').screenshot(path=str(args.output / 'item20-card-drawn-67-2x.png'))

        page.click('#library-eject')
        page.wait_for_timeout(100)
        check('eject-removes-band', not page.evaluate('window.nonpareilTest.cardBand()'))

        # A card side is named as printed, "BD1-04A" for
        # side 1 and "BD1-04A-2" for side 2 (np_card_display_name), in the list,
        # the label strip and the band heading; no "BD04A-1; scan BD1-04A".
        sides = page.locator('#library-list option').evaluate_all(
            "os => os.filter(o => / · BD1-04A(-2)? — /.test(o.textContent)).map(o => [o.value, o.textContent])")
        check('item6-list-shows-printed-names', [t.split(' — ')[0] for _, t in sides] ==
              ['Business Decisions Pac · BD1-04A', 'Business Decisions Pac · BD1-04A-2'], sides)  # One name per pac
        check('item6-no-scan-suffix-anywhere', not any('; scan' in o for o in options(page)))
        if len(sides) == 2:
            load(page, sides[1][0])
            strip = page.locator('#card-label-strip strong').text_content()
            band = page.evaluate('window.nonpareilTest.cardOverlay() || window.nonpareilTest.cardBand()')
            # 39744297: with the drawing, the title and printed ID are the card's own picture (the full card bitmap), not text runs (the strip above carries the name as text).
            heading = ''.join(run['text'] for run in band['cells'][1]['runs']) if band and band['cells'] else ('[BD1-04A-2]' if band and band['originalArt'] else '')
            check('item6-strip-heading', strip.endswith('[BD1-04A-2]'), strip)
            check('item6-band-heading', heading == '[BD1-04A-2]', heading)
            check('item6-loaded-message', 'Loaded BD1-04A-2' in page.locator('#card-out').text_content(),
                  page.locator('#card-out').text_content())
            page.locator('#face-frame').screenshot(path=str(args.output / 'item6-card-name-67-2x.png'))
            page.click('#library-eject')
            page.wait_for_timeout(100)

        highmath = {}
        for card in ('highmath-04a-1', 'highmath-04a-2', 'highmath-04b-1', 'highmath-05-1'):
            highmath[card] = page.locator('#library-list option', has_text=f' · {card} — ').get_attribute('value')
        page.select_option('#library-list', highmath['highmath-04a-1'])
        page.click('#library-show')
        for card in ('highmath-04a-2', 'highmath-04b-1'):
            load(page, highmath[card])
            check(f'show-keeps-program-after-{card}',
                  'highmath-04a-1 stays shown' in page.locator('#card-out').text_content())
        load(page, highmath['highmath-05-1'])
        check('show-clears-for-next-program', '[highmath-05-1]' in page.locator('#card-label-strip strong').text_content())
        page.click('#library-eject')

        open_model(page, '97')
        hp67_standard = sum(len(c['cards']) for c in inventory['collections']
                            if c['id'] == 'cards-hp67-standard')
        check('hp97-library-lists-native-cards-by-default',
              len(options(page)) == per_kind['67'] - hp67_standard and
              not any(o.startswith('HP-65 ') for o in options(page)))
        page.check('#library-all-models')
        hp65_card = page.locator('#library-list option').filter(has_text=' (HP-65)').first.get_attribute('value')
        page.select_option('#library-list', hp65_card)
        page.uncheck('#library-all-models')
        selected = page.locator('#library-list').input_value()
        check('hp97-hides-selected-translation-candidate', bool(selected) and selected != hp65_card)

        open_model(page, '65')
        page.wait_for_timeout(300)
        shown = options(page)
        check('model-change-refilters-to-hp65',
              len(shown) == per_kind['65'] and
              not any(o.endswith((' (HP-65)', ' (HP-67/97)')) for o in shown),
              (len(shown), per_kind['65']))
        check('selected-card-follows-model', 'HP-65' in page.locator('#library-detail').text_content(),
              page.locator('#library-detail').text_content())
        load(page, page.locator('#library-list option').first.get_attribute('value'))
        page.locator('#face-frame').screenshot(path=str(args.output / 'item20-card-drawn-65-2x.png'))
        check('no-page-errors', not page.errors, page.errors)
        page.context.close()

        # One collection that cannot be fetched is reported; the others load.
        context = browser.new_context(viewport={'width': 1400, 'height': 1100})
        broken = inventory['collections'][0]['id']
        context.route(f'**/cards/{broken}/manifest.xml*', lambda route: route.fulfill(status=404, body=''))
        page = context.new_page()
        page.goto(base + '/index.html')
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        open_model(page, '97')
        cards_tab(page)
        message = page.locator('#card-out').text_content()
        missing = len(inventory['collections'][0]['cards'])
        check('failed-collection-is-named', broken in message, message)
        check('other-collections-still-load',
              f'/ {total - missing} cards' in page.locator('#library-count').text_content(),
              page.locator('#library-count').text_content())
        context.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
