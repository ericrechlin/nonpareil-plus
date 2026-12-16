#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Use the browser's clipboard shortcuts on hosted and offline calculators."""
import argparse
import functools
import threading
from pathlib import Path

from playwright.sync_api import sync_playwright

from replay import drag_power, press, settle, wait_for
from session_replay import (
    Handler, Server, display, face_geometry, open_page, paste_from_clipboard, ready,
    screen_expression,
)

MODELS = ("35", "25", "97", "41cx", "01", "75c", "16c", "16cce")


def paste_case(page, base, files, assets, lite, model):
    open_page(page, base, files, lite, model, assets)
    _, keys, switches = face_geometry(assets, model)
    screen = screen_expression(lite)
    error = "#status" if lite else "#paste-status"
    if model in ("35", "97", "41cx"):
        settle(page, screen, "#face", keys, switches, model)
    if model == "25" and not page.evaluate(screen).strip():
        drag_power(page, "#face", switches, on=True)
        display(page, lite, r"0[.,]")
    if model in ("16c", "16cce"):
        if not page.evaluate(screen).strip():
            press(page, "#face", keys["41"])
        press(page, "#face", keys["23"])  # HEX
        press(page, "#face", keys["35"])  # clear
        paste_from_clipboard(page, "Z", reload=False)
        wait_for(page, "selector => document.querySelector(selector).textContent.includes('not a HEX digit')", error)
        paste_from_clipboard(page, "AbC h")
        ready(page, lite, model)
        display(page, lite, r"AbC h")
        press(page, "#face", keys["24"])  # DEC
        press(page, "#face", keys["35"])
        paste_from_clipboard(page, "-37 d")
        ready(page, lite, model)
        display(page, lite, r"-37 d")
        return
    if model == "75c":
        display(page, lite, r"\b[AP]M\b|^>$")
        page.keyboard.press("F4", delay=160)
        display(page, lite, "^>$")
        paste_from_clipboard(page, "two\nlines", reload=False)
        wait_for(page, "selector => document.querySelector(selector).textContent.includes('one line')", error)
        paste_from_clipboard(page, 'DISP "abc 37"')
        ready(page, lite, model)
        display(page, lite, r'^>DISP "abc 37"$')
        page.locator("#face").focus()
        page.keyboard.press("Enter", delay=130)
        display(page, lite, "^abc 37$")
        return
    if model == "01":
        paste_from_clipboard(page, "1E3", reload=False)
        wait_for(page, "selector => document.querySelector(selector).textContent.includes('eight digits')", error)
        paste_from_clipboard(page, "-12.5")
        ready(page, lite, model)
        display(page, lite, r"-12[.,]5")
        return
    paste_from_clipboard(page, "37")
    ready(page, lite, model)
    display(page, lite, r"37(?:[.,]0*|_)?")


def message_case(page, base, files, assets, lite):
    """A paste message goes away by itself; a paste takes down no other one."""
    open_page(page, base, files, lite, "35", assets)
    _, keys, switches = face_geometry(assets, "35")
    settle(page, screen_expression(lite), "#face", keys, switches, "35")
    error = "#status" if lite else "#paste-status"
    shows = "([selector, text]) => document.querySelector(selector).textContent === text"
    text = lambda: page.locator(error).text_content()
    paste_from_clipboard(page, "abc", reload=False)
    page.wait_for_function("selector => document.querySelector(selector).textContent", arg=error)
    refusal = text()
    if lite:
        paste_from_clipboard(page, "37", reload=False)
        page.wait_for_function(shows, arg=[error, ""])
        page.evaluate("document.querySelector('#status').textContent = 'Another message.'")
        paste_from_clipboard(page, "37", reload=False)
        assert text() == "Another message.", text()
        return
    page.keyboard.press("Shift")
    assert text() == "", f"after a key press: {text()}"
    paste_from_clipboard(page, "abc", reload=False)
    page.wait_for_function(shows, arg=[error, refusal])
    page.wait_for_function(shows, arg=[error, ""], timeout=10000)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--files", type=Path, required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--models", nargs="+", choices=MODELS, default=MODELS)
    parser.add_argument("--lite-only", action="store_true")
    args = parser.parse_args()
    failures = []
    handler = functools.partial(Handler, directory=args.runtime)
    with Server(("127.0.0.1", 0), handler) as server, sync_playwright() as pw:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        base = f"http://127.0.0.1:{server.server_port}"
        for engine in (pw.chromium, pw.firefox):
            with engine.launch() as browser:
                print(engine.name, browser.version, flush=True)
                for lite in (True,) if args.lite_only else (False, True):
                    for model in args.models:
                        label = f"{engine.name} {'Lite' if lite else 'hosted'} {model}"
                        with browser.new_context(offline=lite, viewport={"width": 1100, "height": 830}) as context:
                            try:
                                paste_case(context.new_page(), base, args.files, args.assets, lite, model)
                                print(f"PASS {label}", flush=True)
                            except Exception as error:
                                failures.append(label)
                                print(f"FAIL {label}: {error}", flush=True)
                    label = f"{engine.name} {'Lite' if lite else 'hosted'} messages"
                    with browser.new_context(offline=lite, viewport={"width": 1100, "height": 830}) as context:
                        try:
                            message_case(context.new_page(), base, args.files, args.assets, lite)
                            print(f"PASS {label}", flush=True)
                        except Exception as error:
                            failures.append(label)
                            print(f"FAIL {label}: {error}", flush=True)
        server.shutdown()
    if failures:
        raise SystemExit(f"{len(failures)} failures: {', '.join(failures)}")


if __name__ == "__main__":
    main()
