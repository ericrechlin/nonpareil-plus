#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Smoke-test Photo discovery and bitmap input in the web app."""
import argparse
from pathlib import Path
import re
import tempfile
import zipfile

from test_web_faceplate_pac import pac_server
from web_test_support import chromium
from web_ui import close_dialogs


def select_photo(page, base, model, query='?debug=pacs'):
    page.goto(f'{base}/index.html{query}#{model}')
    page.wait_for_function(f'nonpareilTest.currentModel === "{model}"')
    assert page.locator('#skin-select option[value="pac-photo"]').inner_text().startswith('Photo')
    page.select_option('#skin-select', 'pac-photo')
    page.wait_for_function('nonpareilTest.currentSkin === "pac-photo"')
    close_dialogs(page)   # the list is in Appearance; press_key needs the calculator


def press_key(page, kml, code):
    x, y, w, h = map(int, re.search(rf'^button {code} offset (\d+) (\d+) size (\d+) (\d+)', kml, re.M).groups())
    canvas = page.locator('#face')
    canvas.scroll_into_view_if_needed()
    box = canvas.bounding_box()
    width, height = canvas.evaluate('(el) => [el.width, el.height]')
    page.mouse.move(box['x']+(x+w/2)*box['width']/width, box['y']+(y+h/2)*box['height']/height)
    page.mouse.down()
    page.wait_for_timeout(180)
    page.mouse.up()


def check_card_clip(page, base, model, args):
    select_photo(page, base, model)
    geometry = page.evaluate("JSON.parse(text('card_band_geometry'))")
    x, y, w, h = geometry[0]
    insets = geometry[12] if len(geometry) > 12 else [0, 0, 0, 0]
    points = [(x+w//2, y+h//2)]
    if model in ('65', '67'):
        # Both chrome edges sit inside the card rectangle and outside its
        # clip. An inserted card must preserve those pixels.
        tl, tr, br, bl = insets
        assert tl > 2 and tr > 2 and br == bl == 0
        points.extend(((x+1, y+1), (x+w-2, y+1)))
    else:
        assert insets == [0, 0, 0, 0]

    def sample():
        return page.locator('#face').evaluate(
            '(face, points) => points.map(([x,y]) => '
            'Array.from(face.getContext("2d").getImageData(x,y,1,1).data))', points)

    before = sample()
    page.click('[data-tab="cards"]')
    page.click('#card-blank')
    page.wait_for_function('nonpareilTest.cardBand() !== null')
    after = sample()
    assert after[0] != before[0] and after[1:] == before[1:], (before, after)
    if args.screens:
        page.screenshot(path=args.screens / f'web-hp{model}-card.png')
    print(f'PASS HP-{model} inserted blank card, corner insets {insets}', flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('web', type=Path)
    parser.add_argument('pack', type=Path)
    parser.add_argument('--screens', type=Path)
    args = parser.parse_args()
    if args.screens:
        args.screens.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory() as directory, chromium() as browser:
        root = Path(directory) / 'nonpareil'
        root.mkdir()
        for file in (args.web, args.pack):
            with zipfile.ZipFile(file) as archive:
                archive.extractall(root)
        photo = root / 'faceplate-pacs/photo'
        with pac_server(root, False) as base:
            for model in ('35', '15c', '97'):
                page = browser.new_page(viewport={'width': 1200, 'height': 890})
                select_photo(page, base, model)
                kml = (photo / f'{model}-photo/{model}.kml').read_text(encoding='latin1')
                if model == '15c':
                    if not page.evaluate("text('display_text').trim()"):
                        press_key(page, kml, 41)  # ON
                    press_key(page, kml, 35)  # CLx clears the firmware's boot prompt.
                    page.wait_for_function("text('display_text').includes('0.0000')")
                code = re.search(r'^scancode "7"\s+map 0 (-?\d+)', kml, re.M)[1]
                press_key(page, kml, code)
                page.wait_for_function("text('display_text').includes('7')")
                if model == '35':
                    canvas = page.locator('#face')
                    for scheme in ('light', 'dark'):
                        page.emulate_media(color_scheme=scheme)
                        assert canvas.evaluate('face => getComputedStyle(face).backgroundColor') == 'rgba(0, 0, 0, 0)'
                        assert canvas.evaluate(
                            'face => face.getContext("2d").getImageData(0, 0, 1, 1).data[3]'
                        ) == 0
                        if args.screens:
                            canvas.screenshot(path=args.screens / f'web-hp35-{scheme}.png')
                    print('PASS transparent face background follows browser theme', flush=True)
                if args.screens:
                    page.screenshot(path=args.screens / f'web-hp{model}-photo.png')
                page.reload()
                page.wait_for_function('nonpareilTest.currentSkin === "pac-photo"')
                page.close()
                print(f'PASS bundled discovery, key input, and preference for HP-{model.upper()}', flush=True)
            for model in ('65', '67', '97'):
                page = browser.new_page(viewport={'width': 1600, 'height': 1000})
                check_card_clip(page, base, model, args)
                page.close()
        with pac_server(root, True) as base:
            page = browser.new_page()
            select_photo(page, base, '41cx')
            page.close()
            print('PASS canonical Photo discovery on a static host', flush=True)

        # Both the override and the version-one manifest must survive a renamed directory.
        moved = root / 'renamed-photo'
        photo.rename(moved)
        with pac_server(root, True) as base:
            page = browser.new_page()
            select_photo(page, base, '95c', '?photo=renamed-photo&debug=pacs')
            assert '/renamed-photo/manifest.xml' in page.locator('#faceplate-pac-info').inner_text()
            page.close()
            print('PASS renamed Photo path override on a static host', flush=True)


if __name__ == '__main__':
    main()
