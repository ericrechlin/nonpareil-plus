#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Use the browser's clipboard shortcuts on hosted and offline calculators."""
import argparse
import functools
import re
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


def clipboard(page):
    """What a text field gets from the clipboard. The field is gone again afterwards."""
    page.evaluate("""() => {
      const input = Object.assign(document.createElement('textarea'), {id: 'clipboard-reader'});
      document.body.append(input);
      input.focus();
    }""")
    page.keyboard.press("Control+v")
    value = page.locator("#clipboard-reader").input_value()
    page.evaluate("document.querySelector('#clipboard-reader').remove()")
    page.locator("#face").focus()
    return value


def put_on_clipboard(page, value):
    """By the browser's own copy, in a text field."""
    page.evaluate("""text => {
      const input = Object.assign(document.createElement('textarea'), {id: 'clipboard-writer', value: text});
      document.body.append(input);
      input.select();
    }""", value)
    page.keyboard.press("Control+c")
    page.evaluate("document.querySelector('#clipboard-writer').remove()")
    page.locator("#face").focus()


COPIED = {"01": r"-12\.5", "16c": "-37 d", "16cce": "-37 d", "75c": "abc 37"}


def copy_case(page, lite, model):
    """After paste_case: Ctrl+C copies the display as a value and presses no key."""
    screen = screen_expression(lite)
    put_on_clipboard(page, "kept")
    assert clipboard(page) == "kept"
    page.locator("#face").focus()
    before = page.evaluate(screen)
    page.keyboard.press("Control+c")
    got = clipboard(page)
    assert re.fullmatch(COPIED.get(model, r"37(\.0*)?"), got), f"copied {got!r} of {before!r}"
    page.wait_for_timeout(300)
    assert page.evaluate(screen) == before, f"{before!r} became {page.evaluate(screen)!r}"
    # Cmd, which only a Mac gives as copy and paste: no key of the calculator either.
    for chord in ("Meta+c", "Meta+v"):
        page.keyboard.press(chord)
    page.wait_for_timeout(300)
    assert page.evaluate(screen) == before, f"Cmd: {before!r} became {page.evaluate(screen)!r}"


def ctl_case(page, lite, assets):
    """The HP-75C's CTL is held while Ctrl is. Ctrl+C copies and leaves it up; CTL C is F11, or C clicked with CTL."""
    _, keys, _ = face_geometry(assets, "75c")
    screen = screen_expression(lite)
    down, up = page.keyboard.down, page.keyboard.up
    b, c, ctl = keys["49"], keys["55"], keys["129"]

    def clear():
        page.locator("#face").focus()
        page.keyboard.press("F6", delay=160)
        display(page, lite, "^>$")

    def shown_by(action):
        clear()
        action()
        page.wait_for_timeout(500)
        return page.evaluate(screen).strip()

    def ctrl_and_click():
        down("Control")
        press(page, "#face", c)
        up("Control")

    def ctl_and_click():
        press(page, "#face", ctl)
        press(page, "#face", c)
    ctl_c = shown_by(lambda: page.keyboard.press("F11", delay=160))
    assert shown_by(lambda: press(page, "#face", c)) == ">c", "a click on C"
    assert ctl_c != ">c", "F11 typed a plain c"
    for name, action in (("C clicked with Ctrl held", ctrl_and_click), ("CTL, then C, clicked", ctl_and_click)):
        got = shown_by(action)
        assert got == ctl_c, f"{name}: {got!r}, F11 gives {ctl_c!r}"

    def c_first():
        down("Control"), down("c"), up("c"), up("Control")

    def ctrl_first():
        down("Control"), down("c"), up("Control"), up("c")

    def focus_lost():
        """The window hears neither key let go."""
        down("Control"), down("c")
        page.evaluate("""() => {
          window.deaf = event => event.stopImmediatePropagation();
          window.addEventListener('keyup', window.deaf, true);
          window.dispatchEvent(new Event('blur'));
        }""")
        up("c"), up("Control")
        page.evaluate("window.removeEventListener('keyup', window.deaf, true)")
    for name, action in (("C let go first", c_first), ("Ctrl let go first", ctrl_first), ("focus lost", focus_lost)):
        put_on_clipboard(page, "kept")
        clear()
        action()
        assert clipboard(page) == ">", f"{name}: copied {clipboard(page)!r}"
        display(page, lite, "^>$")
        press(page, "#face", b)
        page.keyboard.press("a", delay=100)
        display(page, lite, "^>ba$")


def browser_case(page, base, files, assets, lite):
    """Selected text, text fields and open dialogs keep the browser's copy and paste; a blank display copies nothing."""
    open_page(page, base, files, lite, "25", assets)
    _, _, switches = face_geometry(assets, "25")
    screen = screen_expression(lite)
    if not page.evaluate(screen).strip():
        drag_power(page, "#face", switches, on=True)
    display(page, lite, r"0[.,]")
    paste_from_clipboard(page, "37", reload=False)
    display(page, lite, r"37[.,]?")
    before = page.evaluate(screen)
    page.evaluate("""() => {
      const words = Object.assign(document.createElement('p'), {id: 'words', textContent: 'chosen words'});
      document.body.append(words);
      getSelection().selectAllChildren(words);
    }""")
    page.keyboard.press("Control+c")
    page.evaluate("getSelection().removeAllRanges(); document.querySelector('#words').remove()")
    got = clipboard(page)
    assert got == "chosen words", f"selected text: {got!r}"
    put_on_clipboard(page, "55")   # by a text field, and read by one
    assert clipboard(page) == "55"
    page.evaluate("""() => {
      const dialog = Object.assign(document.createElement('dialog'), {id: 'open-one', innerHTML: '<button>Close</button>'});
      document.body.append(dialog);
      dialog.showModal();
    }""")
    for place in ("button", "nothing"):
        if place == "nothing":
            page.evaluate("document.activeElement.blur()")
        page.keyboard.press("Control+v")
        page.keyboard.press("Control+c")
        page.wait_for_timeout(300)
        assert page.evaluate(screen) == before, f"pasted behind a dialog: {page.evaluate(screen)!r}"
    page.evaluate("document.querySelector('#open-one').remove()")
    got = clipboard(page)
    assert got == "55", f"copied behind a dialog: {got!r}"
    drag_power(page, "#face", switches, on=False)
    wait_for(page, f"!{screen}.trim()")
    page.keyboard.press("Control+c")
    message = page.locator("#status").text_content()
    got = clipboard(page)
    assert got == "55" and "blank" in message, f"a blank display: {got!r}, {message!r}"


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
                                page = context.new_page()
                                paste_case(page, base, args.files, args.assets, lite, model)
                                copy_case(page, lite, model)
                                if model == "75c":
                                    ctl_case(page, lite, args.assets)
                                print(f"PASS {label}", flush=True)
                            except Exception as error:
                                failures.append(label)
                                print(f"FAIL {label}: {error}", flush=True)
                    for name, case in (("messages", message_case), ("text, dialogs and a blank display", browser_case)):
                        label = f"{engine.name} {'Lite' if lite else 'hosted'} {name}"
                        with browser.new_context(offline=lite, viewport={"width": 1100, "height": 830}) as context:
                            try:
                                case(context.new_page(), base, args.files, args.assets, lite)
                                print(f"PASS {label}", flush=True)
                            except Exception as error:
                                failures.append(label)
                                print(f"FAIL {label}: {error}", flush=True)
        server.shutdown()
    if failures:
        raise SystemExit(f"{len(failures)} failures: {', '.join(failures)}")


if __name__ == "__main__":
    main()
