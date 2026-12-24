#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The web's Rotate button and Compact mode checkbox.

A Rotate button right after the skin menu, as in emu-web, turns the
calculator to its other orientation: a Default face with a landscape and a
portrait face turns in place, and a bitmap skin with a paired orientation
skin switches to it. A faceplate with one orientation shows no button (and
no "rotate" label); Lock orientation disables it. A "Compact mode"
checkbox after Rotate shows the Default face's compact view (cropped to the
innermost panel), unchecked by
default and remembered per model; the keys keep their size; it is disabled
for a faceplate without one (the bitmap skins).

    python3 tools/test_web_rotate_compact.py [--url URL] [--output DIR]
"""
import sys
import urllib.error

from web_test_support import ROOT, Checks, arguments, chromium, fetch, new_page, open_model, served, until

check = Checks()


def call(page, name, *args):
    return page.evaluate('([n, a]) => window.nonpareilTest.module()["_npw_" + n](...a)', [name, list(args)])


def canvas(page):
    return page.evaluate("() => { const r = document.getElementById('face').getBoundingClientRect(); "
                         "return [r.width, r.height]; }")


def packaged(base, model, skin):
    """Whether the page's build has this bitmap skin; it says so when not. Only "not found" counts as that."""
    folder = f'{model}-{skin}' if skin else model
    for root in 'calculators', 'faceplates':
        try:
            fetch(f'{base}/{root}/{folder}/{model}.kml')
            return True
        except urllib.error.HTTPError as error:
            if error.code != 404:
                raise
    print(f'  NOT CHECKED: this build has no bitmap skin {folder}', flush=True)
    return False


def main():
    args = arguments(__doc__, ROOT / 'build' / 'test-web-rotate-compact')
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base, scale=2)
        open_model(page, '15c')
        rotate, compact = page.locator('#rotate-button'), page.locator('#compact-mode')
        check('controls-shown', rotate.is_visible() and page.locator('#compact-label').get_attribute('hidden') is None)
        check('rotate-is-a-button', rotate.evaluate('b => b.tagName') == 'BUTTON' and
              rotate.get_attribute('aria-label') == 'Rotate' and
              page.locator('#rotate-select, #rotate-label').count() == 0)
        w, h = canvas(page)
        check('opens-landscape', w > h and not rotate.is_disabled() and 'portrait' in rotate.get_attribute('title'),
              (w, h, rotate.get_attribute('title')))
        page.locator('header').screenshot(path=str(args.output / 'header-15c.png'))

        # Turn the Default face in place, and back.
        rotate.click()
        until(page, lambda: canvas(page)[1] > canvas(page)[0], 5)
        w, h = canvas(page)
        check('rotated-portrait', h > w and chr(call(page, 'shown_orientation')) == 'P' and
              'landscape' in rotate.get_attribute('title'), (w, h))
        page.locator('#face').screenshot(path=str(args.output / '15c-portrait.png'))
        rotate.click()
        until(page, lambda: canvas(page)[0] > canvas(page)[1], 5)
        check('rotated-back', canvas(page)[0] > canvas(page)[1] and chr(call(page, 'shown_orientation')) == 'L')
        page.check('#orientation-lock')
        page.wait_for_timeout(200)
        check('rotate-offered-while-locked', not rotate.is_disabled(), rotate.get_attribute('title'))
        page.uncheck('#orientation-lock')
        page.wait_for_timeout(200)
        check('rotate-offered-unlocked', not rotate.is_disabled())

        # Lock orientation locks the orientation shown (portrait here, the 15C's other one);
        # Rotate while locked turns the calculator and the lock follows (as on Android); and no
        # cycle of rotating, locking and unlocking changes either orientation's canvas size.
        sizes = {}
        for cycle in range(4):
            for side in ('P', 'L'):
                rotate.click()
                until(page, lambda: chr(call(page, 'shown_orientation')) == side, 5)
                page.wait_for_timeout(200)
                size = sizes.setdefault(side, canvas(page))
                check(f'cycle-{cycle}-{side}-size-kept', canvas(page) == size, (canvas(page), size))
                page.check('#orientation-lock')
                page.wait_for_timeout(200)
                check(f'cycle-{cycle}-locks-{side}', chr(call(page, 'orientation_lock')) == side and
                      chr(call(page, 'shown_orientation')) == side and canvas(page) == size and not rotate.is_disabled(),
                      (chr(call(page, 'orientation_lock') or 45), canvas(page), size))
                for to in ('L' if side == 'P' else 'P', side):
                    rotate.click()
                    until(page, lambda: chr(call(page, 'shown_orientation')) == to, 5)
                    page.wait_for_timeout(200)
                    stored = page.evaluate("localStorage.getItem('nonpareil.orientationLock.15c')")
                    check(f'cycle-{cycle}-locked-rotate-to-{to}', chr(call(page, 'orientation_lock')) == to and
                          stored == to and canvas(page) == sizes.setdefault(to, canvas(page)),
                          (chr(call(page, 'orientation_lock') or 45), stored, canvas(page), sizes.get(to)))
                page.uncheck('#orientation-lock')
                page.wait_for_timeout(200)
                check(f'cycle-{cycle}-unlocked-{side}', call(page, 'orientation_lock') == 0 and canvas(page) == size,
                      (canvas(page), size))

        # Compact mode at 1x: the keys keep their size.
        page.select_option('#zoom', '1')
        page.wait_for_timeout(300)
        whole = (call(page, 'design_width'), call(page, 'design_height'))
        before = canvas(page)
        check('compact-off-and-enabled', not compact.is_checked() and not compact.is_disabled())
        page.locator('#face').screenshot(path=str(args.output / '15c-whole.png'))
        compact.check()
        page.wait_for_timeout(400)
        small = (call(page, 'design_width'), call(page, 'design_height'))
        after = canvas(page)
        check('compact-smaller', call(page, 'compact') == 1 and small[0] < whole[0] and small[1] < whole[1],
              (whole, small))
        check('compact-keys-keep-size', abs(after[0] - small[0]) <= 1 and abs(after[1] - small[1]) <= 1 and
              abs(before[0] - whole[0]) <= 1, (before, after, whole, small))
        check('compact-remembered', page.evaluate("localStorage.getItem('nonpareil.compact.15c')") == '1')
        page.locator('#face').screenshot(path=str(args.output / '15c-compact.png'))
        rotate.click()
        until(page, lambda: canvas(page)[1] > canvas(page)[0], 5)
        pw, ph = call(page, 'design_width'), call(page, 'design_height')
        check('compact-portrait', call(page, 'compact') == 1 and ph > pw, (pw, ph))
        page.locator('#face').screenshot(path=str(args.output / '15c-portrait-compact.png'))
        rotate.click()
        until(page, lambda: canvas(page)[0] > canvas(page)[1], 5)

        # Per model: the 41CX opens whole, the 15C compact again.
        open_model(page, '41cx')
        check('other-model-whole', not compact.is_checked() and call(page, 'compact') == 0)
        open_model(page, '15c')
        check('reopened-compact', compact.is_checked() and call(page, 'compact') == 1)
        compact.uncheck()
        page.wait_for_timeout(300)
        check('compact-off-restores', call(page, 'compact') == 0 and
              (call(page, 'design_width'), call(page, 'design_height')) == whole and
              page.evaluate("localStorage.getItem('nonpareil.compact.15c')") is None)

        # The HP-01 watch: one orientation; its compact view is the crystal alone.
        open_model(page, '01')
        check('hp01-no-rotate', rotate.is_hidden() and 'rotate' not in page.locator('header').inner_text().lower())
        check('hp01-compact-offered', compact.is_visible() and not compact.is_checked())

        # The old bitmap skins, where the build has them (a release has none).
        if packaged(base, '15c', ''):
            # No compact view; Rotate switches to the paired skin.
            open_model(page, '15c', '')
            check('bitmap-no-compact', compact.is_hidden() and not compact.is_checked())
            if page.evaluate('window.nonpareilTest.currentSkin') == '':
                check('bitmap-rotate-shown', rotate.is_visible() and not rotate.is_disabled())
                rotate.click()
                until(page, lambda: page.evaluate('window.nonpareilTest.currentSkin') == 'portrait', 30)
                check('bitmap-rotated', page.evaluate('window.nonpareilTest.currentSkin') == 'portrait' and
                      canvas(page)[1] > canvas(page)[0] and rotate.is_visible())
        if packaged(base, '35', 'later'):
            # No paired orientation skin: no button.
            open_model(page, '35', 'later')
            check('bitmap-one-orientation-no-rotate', page.evaluate('window.nonpareilTest.currentSkin') == 'later' and
                  rotate.is_hidden())
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
