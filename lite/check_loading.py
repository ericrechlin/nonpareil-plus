#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Capture and verify Lite's first paint over a throttled HTTP connection."""
import argparse
import asyncio
import functools
import http.server
import json
import math
import threading
from pathlib import Path

from playwright.async_api import async_playwright


class FileServer(http.server.SimpleHTTPRequestHandler):
    def log_message(self, format, *args):
        pass


BOXES = """() => ['main', '#face'].map(selector => {
  const {x, y, width, height} = document.querySelector(selector).getBoundingClientRect();
  return [x, y, width, height];
})"""


async def check(browser, url, pictures, model, viewport, reduced=False, saved=False):
    context = await browser.new_context(viewport=viewport, reduced_motion="reduce" if reduced else "no-preference")
    try:
        page = await context.new_page()
        page.set_default_timeout(60000)
        if saved:
            # Let the calculator save a real session. A preferences-only
            # record is damaged and would put a warning over the loaded face.
            await page.goto(f"{url}/{model}.html")
            await page.locator('body[data-ready="true"]').wait_for(state="attached")
            for control in ("compact", "theme", "theme", "collapse-header"):
                await page.locator("#" + control).evaluate("node => node.click()")
            await page.goto("about:blank")
        session = await context.new_cdp_session(page)
        await session.send("Network.enable")
        await session.send("Network.setCacheDisabled", {"cacheDisabled": True})
        await session.send("Network.emulateNetworkConditions", {
            "offline": False, "latency": 400, "downloadThroughput": 50000,
            "uploadThroughput": 50000, "connectionType": "cellular3g",
        })
        await page.goto(f"{url}/{model}.html", wait_until="commit")
        loading = page.locator("#face-loading")
        await page.locator("#face").wait_for(state="attached")
        appears = await loading.evaluate("""async (node) => {
          const {animationName, animationDuration} = getComputedStyle(node);
          while (getComputedStyle(node).visibility === "hidden") await new Promise(requestAnimationFrame);
          return [animationName, animationDuration]; }""")
        assert appears == ["face-loading-wait", "0.3s"], (model, appears)
        await loading.wait_for(state="visible")
        for _ in range(200):
            if await page.evaluate("performance.getEntriesByName('first-contentful-paint').length > 0"):
                break
            await asyncio.sleep(.05)
        else:
            raise AssertionError(f"{model} did not paint the loading screen")
        label = loading.locator("span")
        assert await label.inner_text() == "Loading..."
        assert await page.locator("#face").evaluate("(face) => face.inert")
        before = await page.evaluate(BOXES)
        indicator = await loading.bounding_box()
        assert [indicator[key] for key in ("x", "y", "width", "height")] == before[1]
        ring = await loading.locator("svg").bounding_box()
        assert ring["width"] == ring["height"] == 56
        assert ring["x"] == indicator["x"] + (indicator["width"] - 56) / 2
        assert ring["y"] == indicator["y"] + (indicator["height"] - 56) / 2
        style = await loading.evaluate("""(node) => {
          const track = getComputedStyle(node.querySelector('circle'));
          const arc = getComputedStyle(node.querySelector('path'));
          return {animation: arc.animationName, trackWidth: track.strokeWidth, arcWidth: arc.strokeWidth,
            trackOpacity: track.opacity, arcOpacity: arc.opacity, trackInk: track.stroke, arcInk: arc.stroke,
            pivot: arc.transformOrigin, length: node.querySelector('path').getTotalLength(),
            textInk: getComputedStyle(node).color, clip: getComputedStyle(node.querySelector('span')).clipPath};
        }""")
        assert (style["animation"] == "none") == reduced
        assert style["trackWidth"] == style["arcWidth"] == "5px"
        assert style["pivot"] == "28px 28px"
        assert math.isclose(style["length"], 25.5 * math.pi / 2, abs_tol=.1)
        assert float(style["trackOpacity"]) == .2 and float(style["arcOpacity"]) == 1
        assert style["trackInk"] == style["arcInk"] == style["textInk"]
        assert (style["clip"] == "none") == reduced
        if reduced:
            label_box = await label.bounding_box()
            assert label_box["y"] > ring["y"] + ring["height"]
        await page.screenshot(path=pictures / f"{model}-slow-3g-loading.png")

        await page.locator('body[data-ready="true"]').wait_for(state="attached")
        assert await loading.count() == 0
        assert await page.locator("dialog[open]").count() == 0, model
        if saved:
            assert await page.locator("#compact").is_checked()
            assert await page.locator("#toolbar").is_hidden()
            assert await page.locator("html").get_attribute("data-theme") == "dark"
        assert await page.locator("#face").evaluate("(face) => !face.inert")
        after = await page.evaluate(BOXES)
        assert before == after, (model, before, after)
        await page.screenshot(path=pictures / f"{model}-slow-3g-loaded.png")
        return {"first_paint": True, "reduced_motion": reduced, "saved_preferences": saved,
                "calculator_box": after[1], "layout_change": False}
    finally:
        await context.close()


async def replay(url, pictures):
    async with async_playwright() as playwright:
        browser = await playwright.chromium.launch()
        try:
            models = [
                ("35", {"width": 1050, "height": 820}, False, False),
                ("15cce", {"width": 390, "height": 780}, False, False),
                ("97", {"width": 1050, "height": 920}, True, False),
                ("16cce", {"width": 880, "height": 548}, False, True),
            ]
            checks = await asyncio.gather(*(check(browser, url, pictures, *sample) for sample in models))
            return {"chromium": browser.version, "pages": dict(zip((sample[0] for sample in models), checks))}
        finally:
            await browser.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--files", type=Path, required=True)
    parser.add_argument("--pictures", type=Path, required=True)
    args = parser.parse_args()
    args.pictures.mkdir(parents=True, exist_ok=True)
    handler = functools.partial(FileServer, directory=str(args.files.resolve()))
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            print(json.dumps(asyncio.run(replay(f"http://127.0.0.1:{server.server_port}", args.pictures)), indent=2))
        finally:
            server.shutdown()
            thread.join()


if __name__ == "__main__":
    main()
