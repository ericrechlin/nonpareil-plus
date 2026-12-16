#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the HP-97 retaining edges in the rendered standalone page."""
import argparse
import base64
import io
from pathlib import Path

from PIL import Image
from playwright.sync_api import sync_playwright

SIZES = ((480, 550), (950, 850), (1400, 1250))


def frame(page):
    canvas = page.locator("main canvas")
    canvas.evaluate("async () => { await new Promise(requestAnimationFrame);"
                    " await new Promise(requestAnimationFrame); }")
    data = canvas.evaluate("el => el.toDataURL().split(',')[1]")
    return Image.open(io.BytesIO(base64.b64decode(data))).convert("RGB")


def loaded(page):
    page.wait_for_function("""() => typeof engine !== 'undefined' &&
        engine?._lite_card_current() && document.querySelector('main canvas').width > 100""")
    return page.evaluate("""() => Array.from(new Int32Array(engine.HEAPU8.buffer,
        engine._lite_card_band_rect(), 4))""")


def check_edges(empty, card, band):
    assert card.size == empty.size, (card.size, empty.size)
    x, y, w, h = band
    assert w > 0 and h > 0, band

    def sample(fx, fy):
        return x + int(fx * w), y + int(fy * h)

    # Probe well inside the lip, where antialiasing cannot account for a
    # difference. Cover both long rails, the right wall and the notch step.
    # The upper bevel can be less than one pixel high on the smallest
    # canvas, so its first row legitimately mixes the card with the tray.
    rails = (.003, .992) if h >= 36 else (.992,)
    covered = [(fx, fy) for fx in (.14, .18, .35, .5, .65, .82) for fy in rails]
    covered += [(.995, fy) for fy in (.2, .5, .8)]
    failures = [point for point in covered
                if empty.getpixel(sample(*point)) != card.getpixel(sample(*point))]
    # A missing card also leaves the covered pixels unchanged.
    assert empty.getpixel(sample(.5, .48)) != card.getpixel(sample(.5, .48)), "empty card interior"
    # The left end of the stock protrudes beyond the tray and remains visible.
    assert empty.getpixel(sample(.06, .48)) != card.getpixel(sample(.06, .48)), "missing exposed end"
    assert not failures, f"card painted over the tray at {failures}"


def close_cards(page):
    if page.locator("#cards").is_visible():
        page.locator("#cards").get_by_role("button", name="Close", exact=True).click()


def open_card(page, action):
    page.locator("#cards-link").click()
    pacs = page.locator("#card-pacs")
    pacs.locator("option").first.wait_for(state="attached")
    pacs.select_option(label="E.E. Pac I")
    listing = page.locator("#card-list")
    name = next(label for label in listing.locator("option").all_text_contents() if "EE1-13A" in label)
    listing.select_option(label=name)
    page.locator("#card-" + action).click()
    close_cards(page)


def run(args):
    failures = []
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        for scale in (1, 1.5, 2):
            for width, height in SIZES:
                context = browser.new_context(offline=True, viewport={"width": width, "height": height},
                                              device_scale_factor=scale)
                page = context.new_page()
                page.goto(args.file.resolve().as_uri())
                page.wait_for_function("""() => typeof engine !== 'undefined' &&
                    engine?._lite_card_current && document.querySelector('main canvas').width > 100""")
                empty = frame(page)
                for action in ("show", "load", "reopen"):
                    if action == "reopen":
                        page.reload()
                    else:
                        open_card(page, action)
                    if action != "reopen":
                        page.wait_for_function("typeof engine !== 'undefined' && engine?._lite_card_current()")
                    # Let resize, card painting and the deferred session save run.
                    page.wait_for_timeout(350)
                    band = loaded(page)
                    card = frame(page)
                    label = f"{width}x{height} @{scale} {action}"
                    try:
                        check_edges(empty, card, band)
                    except AssertionError as error:
                        failures.append(f"{label}: {error}")
                    else:
                        print(f"PASS {label}", flush=True)
                    if args.output and scale == 2 and (width, height) == SIZES[-1]:
                        args.output.mkdir(parents=True, exist_ok=True)
                        empty.save(args.output / "empty.png")
                        card.save(args.output / f"{action}.png")
                        (args.output / "band.txt").write_text(" ".join(map(str, band)) + "\n")
                context.close()
    if failures:
        raise SystemExit("\n".join(failures))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("file", type=Path)
    parser.add_argument("--output", type=Path)
    run(parser.parse_args())
