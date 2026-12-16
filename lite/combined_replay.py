#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Follow and boot every link in a combined index from disk in offline Chromium."""
import argparse
from pathlib import Path

from playwright.sync_api import sync_playwright

from replay import wait_for


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    directory = args.directory.resolve()
    index = (directory / "index.html").as_uri()
    expected = {file.name for file in directory.glob("*.html") if file.name != "index.html"}
    with sync_playwright() as playwright:
        browser = playwright.chromium.launch()
        page = browser.new_page(offline=True)
        errors, requests = [], []
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.on("request", lambda request: requests.append(request.url))
        page.goto(index)
        destinations = page.get_by_role("link").evaluate_all("links => links.map(link => link.getAttribute('href'))")
        assert len(destinations) == len(expected) and set(destinations) == expected, destinations
        for filename in destinations:
            requests.clear()
            errors.clear()
            page.locator(f'a[href="{filename}"]').click()
            assert page.url == (directory / filename).as_uri()
            wait_for(page, """() => {
                if (document.body.dataset.ready === 'true')
                  return engine._lite_render() >= 0 && engine._lite_width() > 0;
                return globalThis.__emuwebReady && C.docAvail() && kmiScancodes && Mod._emuIsAsleep();
            }""", timeout=35)
            assert not errors, (filename, errors)
            assert requests == [page.url], (filename, requests)
            print(filename, "booted offline", flush=True)
            page.goto(index)
        print(f"{len(destinations)} calculator links passed in Chromium {browser.version}.")
        browser.close()


if __name__ == "__main__":
    main()
