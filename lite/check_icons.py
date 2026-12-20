#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check that every Lite page sets its tab icon at load, and draw a sheet of the icons."""
import argparse
import base64
import io
from pathlib import Path

from PIL import Image, ImageDraw
from playwright.sync_api import sync_playwright

ICONS = """() => Array.from(document.querySelectorAll('link[rel="icon"]'),
  link => [link.getAttribute('sizes') || '', link.href])"""
SIZES = ("16x16", "32x32", "64x64")


def decode(href):
    prefix = "data:image/png;base64,"
    assert href.startswith(prefix), href[:40]
    return Image.open(io.BytesIO(base64.b64decode(href[len(prefix):]))).convert("RGBA")


def check_page(page, path):
    page.goto(path.resolve().as_uri())
    page.wait_for_function("() => document.body.dataset.ready === 'true'")
    icons = dict(page.evaluate(ICONS))
    assert sorted(icons, key=lambda size: int(size.split("x")[0] or 0)) == list(SIZES), sorted(icons)
    images = {}
    for size in SIZES:
        image = decode(icons[size])
        side = int(size.split("x")[0])
        assert image.size == (side, side), (size, image.size)
        assert len({pixel for pixel in image.getdata() if pixel[3]}) > 3, f"{size} icon is blank"
        images[size] = image
    return images


def sheet(rows, path):
    zoom, cell = 4, 90 + (16 + 32) * 4 + 8
    columns = 4
    height = ((len(rows) + columns - 1) // columns) * (cell + 18) + 6
    out = Image.new("RGB", (columns * (cell + 12) + 6, height), "#d9d9d9")
    draw = ImageDraw.Draw(out)
    for index, (model, images) in enumerate(rows):
        x, y = 6 + (index % columns) * (cell + 12), 6 + (index // columns) * (cell + 18)
        draw.text((x, y), model, fill="black")
        # Actual size, then enlarged four times; 16 and 32 pixels next to each other.
        for size, left in (("16x16", 0), ("32x32", 40)):
            out.paste(images[size], (x + left, y + 14), images[size])
        for size, left in (("16x16", 90), ("32x32", 90 + 16 * zoom + 8)):
            big = images[size].resize((images[size].width * zoom, images[size].height * zoom), Image.NEAREST)
            out.paste(big, (x + left, y + 14), big)
    path.parent.mkdir(parents=True, exist_ok=True)
    out.save(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--files", type=Path, required=True)
    parser.add_argument("--models", nargs="*")
    parser.add_argument("--sheet", type=Path)
    args = parser.parse_args()
    pages = sorted(path for path in args.files.glob("*.html") if path.name != "index.html")
    if args.models:
        pages = [path for path in pages if path.stem in args.models]
    assert pages, "no pages"
    failures, rows = [], []
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        for path in pages:
            page = browser.new_context(offline=True, viewport={"width": 900, "height": 900}).new_page()
            try:
                rows.append((path.stem, check_page(page, path)))
                print(f"PASS {path.stem}", flush=True)
            except AssertionError as error:
                failures.append(f"{path.stem}: {error}")
            page.context.close()
    if args.sheet and rows:
        sheet(rows, args.sheet)
    if failures:
        raise SystemExit("\n".join(failures))


if __name__ == "__main__":
    main()
