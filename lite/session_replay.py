#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Hosted and Lite state-file and browser-session regressions."""
import argparse
import functools
import http.server
import tempfile
import threading
from pathlib import Path

from playwright.sync_api import sync_playwright

from replay import drag_power, expect_display, geometry, hp75_type, model_keys, press, settle, wait_for

MODELS = ("35", "25", "34c", "15c", "41cx", "97", "01", "75c", "16cce")
HELD = """async ({lite, hp75}) => {
  const save = () => lite ? snapshot() :
    stagedResult('replay.nst', path => cStr(path, p => cCall('state_save', p)));
  const original = save();
  const xml = data => new DOMParser().parseFromString(new TextDecoder().decode(data), 'application/xml');
  const registers = data => [...xml(data).querySelectorAll('reg[name="key_down"], reg[name="key_flag"], reg[name="held_keys"]')]
    .filter(r => Number.parseInt(r.getAttribute('data'), 16)).map(r => r.outerHTML);
  const ram = data => xml(data).querySelector('memory[as="ram"]');
  const locations = data => new Map([...ram(data).children].map(loc =>
    [loc.getAttribute('addr'), loc.getAttribute('data')]));
  const differences = (first, second) => {
    const a = locations(first), b = locations(second);
    return [...new Set([...a.keys(), ...b.keys()])].filter(addr => a.get(addr) !== b.get(addr));
  };
  if (lite) {
    if (!await restoreState(original, [])) throw Error('Lite restore failed');
  } else if (!withStaged('replay.nst', original, path => cStr(path, p => cCall('state_restore', p)))) {
    throw Error('Hosted restore failed');
  }
  const reopened = save();
  return {before: registers(original).length, after: registers(reopened).length,
          sameRAM: ram(original).outerHTML === ram(reopened).outerHTML,
          changedAddresses: hp75 ? differences(original, reopened) : []};
}"""
# P/R, LBL A, 1, +, GTO A, P/R, f A.
LOOP_KEYS = (43, 31, 42, 21, 11, 37, 40, 22, 11, 43, 31, 42, 11)


class Server(http.server.ThreadingHTTPServer):
    def handle_error(self, request, client_address):
        pass


class Handler(http.server.SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


def open_page(page, base, files, lite, model, assets):
    if lite:
        page.goto((files / f"{model}.html").resolve().as_uri())
    else:
        if model == "16cce":
            page.add_init_script("localStorage.setItem('nonpareil.firmware.16c', '16c-extended')")
        page.goto(base + "/#" + ("16c" if model == "16cce" else model))
    ready(page, lite, model)
    page.locator("#face").focus()
    screen = screen_expression(lite)
    if model == "34c" and not page.evaluate(screen).strip():
        _, _, switches = face_geometry(assets, model)
        drag_power(page, "#face", switches, on=True)
    if model in ("15c", "16cce", "41cx"):
        _, keys, _ = face_geometry(assets, model)
        if not page.evaluate(screen).strip():
            press(page, "#face", keys["1" if model == "41cx" else "41"])
        display(page, lite, r"\S")
        if "MEMORY LOST" in page.evaluate(screen):
            press(page, "#face", keys["44"])


def face_geometry(assets, model):
    base = "16c" if model == "16cce" else model
    return geometry(assets / f"faceplates/{base}-adaptive/{base}.face")


def ready(page, lite, model):
    if lite:
        wait_for(page, 'document.body.dataset.ready === "true"', timeout=20)
    else:
        ident = "16c" if model == "16cce" else model
        wait_for(page, "id => currentModel === id", ident, timeout=20)
        if model == "16cce":
            wait_for(page, "text('firmware_current').includes('extended')")


def screen_expression(lite):
    return "call('display', 'string')" if lite else "text('display_text')"


def display(page, lite, pattern):
    return expect_display(page, screen_expression(lite), f".*(?:{pattern}).*")


def clear_voyager(page, lite):
    page.keyboard.press("Backspace", delay=100)
    display(page, lite, "0")


def held_key(page, base, files, lite, assets, model):
    open_page(page, base, files, lite, model, assets)
    if model == "75c":
        screen = screen_expression(lite)
        display(page, lite, r"\b[AP]M\b|^>$")
        if page.evaluate(screen).strip() != ">":
            page.keyboard.press("F4", delay=160)
        display(page, lite, "^>$")
        hp75_type(page, "main canvas" if lite else "#face", "A=37\n")
        if not lite:
            # Lite always keeps the HP-75 on the host clock.
            page.evaluate("cCall('hp75_host_clock', 0)")
    if model in ("15c", "16cce"):
        clear_voyager(page, lite)
    _, keys, switches = face_geometry(assets, model)
    if model == "41cx":
        settle(page, screen_expression(lite), "#face", keys, switches, model)
    page.locator("#face").focus()
    page.keyboard.down("2")
    # Give the calculator time to see the physical key down.
    page.wait_for_timeout(170)
    result = page.evaluate(HELD, {"lite": lite, "hp75": model == "75c"})
    page.keyboard.up("2")
    print(model, result, flush=True)
    if model == "41cx":
        assert result["before"] == 1, "did not save an asserted host key"
    assert result["after"] == 0, "saved host key remained asserted"
    if model == "75c":
        page.keyboard.press("Backspace", delay=100)
        display(page, lite, "^>$")
        hp75_type(page, "main canvas" if lite else "#face", "DISP A+5\n")
        display(page, lite, "^42$")
    else:
        if model == "01":
            page.keyboard.press("c", delay=100)
        if model == "41cx" and "MEMORY LOST" in page.evaluate(screen_expression(lite)):
            press(page, "#face", keys["44"])
        base_model = "16c" if model == "16cce" else model
        press(page, "#face", keys[model_keys(base_model)["7"]])
        display(page, lite, "7")
    if model == "75c" and lite:
        # The WASM host clock updates TMBASE (8394–839A on the HP-75,
        # saved at 0394–039A). All other locations must match byte for byte.
        assert all(0x394 <= int(address, 16) <= 0x39A for address in result["changedAddresses"]), (
            "HP-75 RAM outside TMBASE changed across restore"
        )
    else:
        assert result["sameRAM"], "RAM changed across restore"


def held_reload(page, base, files, lite, assets):
    open_page(page, base, files, lite, "41cx", assets)
    _, keys, switches = face_geometry(assets, "41cx")
    stop = screen_expression(lite)
    settle(page, stop, "#face", keys, switches, "41cx")
    page.locator("#face").focus()
    page.keyboard.down("2")
    display(page, lite, "2")
    with page.expect_event("load"):
        page.evaluate("location.reload()")
    ready(page, lite, "41cx")
    assert page.evaluate("sessionUsed" if lite else
                         "M.FS.analyzePath('/states/41cx.nst').exists"), "session was not restored"
    page.keyboard.up("2")
    press(page, "#face", keys[model_keys("41cx")["7"]])
    display(page, lite, "7")


def layout(page, base, files, lite, assets):
    open_page(page, base, files, lite, "41cx", assets)
    selector = "#compact" if lite else "#compact-mode"
    with page.expect_event("load"):
        page.evaluate("""selector => {
          const input = document.querySelector(selector);
          input.checked = true;
          input.dispatchEvent(new Event('change', {bubbles:true}));
          location.reload();
        }""", selector)
    ready(page, lite, "41cx")
    assert page.locator(selector).is_checked(), "compact mode was lost on reload"


def paste_from_clipboard(page, value, reload=True):
    source = page.evaluate_handle("""text => {
      const input = document.createElement('textarea');
      input.value = text;
      document.body.append(input);
      input.focus();
      return input;
    }""", value)
    page.keyboard.press("Control+a")
    page.keyboard.press("Control+c")
    source.evaluate("input => input.remove()")
    page.locator("#face").focus()
    page.evaluate("""reload => {
      sessionStorage.removeItem('clipboard-replay');
      window.addEventListener('paste', event => {
        sessionStorage.setItem('clipboard-replay', JSON.stringify({
          trusted: event.isTrusted, text: event.clipboardData.getData('text/plain'),
        }));
        if (reload) location.reload();
      }, {once: true});
    }""", reload)
    if reload:
        with page.expect_event("load"):
            page.keyboard.press("Control+v")
    else:
        page.keyboard.press("Control+v")
        wait_for(page, "Boolean(sessionStorage.getItem('clipboard-replay'))")
    assert page.evaluate("JSON.parse(sessionStorage.getItem('clipboard-replay'))") == {
        "trusted": True, "text": value
    }


def paste_number(page, base, files, lite, assets):
    open_page(page, base, files, lite, "15c", assets)
    clear_voyager(page, lite)
    paste_from_clipboard(page, "37")
    ready(page, lite, "15c")
    display(page, lite, "37")


def running(browser, base, files, lite, assets, directory):
    profile = directory / ("lite-profile" if lite else "web-profile")
    def launch():
        return browser.launch_persistent_context(profile, offline=lite, viewport={"width": 1100, "height": 830})

    context = launch()
    try:
        page = context.pages[0]
        open_page(page, base, files, lite, "15c", assets)
        clear_voyager(page, lite)
        _, keys, _ = face_geometry(assets, "15c")
        for code in LOOP_KEYS:
            press(page, "#face", keys[str(code)])
        display(page, lite, "running")
        print("  counter running before close", flush=True)
        with page.expect_event("close"):
            page.close(run_before_unload=True)
    finally:
        context.close()
    context = launch()
    try:
        page = context.pages[0]
        open_page(page, base, files, lite, "15c", assets)
        display(page, lite, "running")
        print("  counter running after reopen", flush=True)
        press(page, "#face", keys["31"])
        display(page, lite, r"[1-9]\d*[.,]")
    finally:
        context.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--files", type=Path, required=True)
    parser.add_argument("--assets", type=Path, required=True)
    parser.add_argument("--models", nargs="+", choices=MODELS, default=MODELS)
    parser.add_argument("--only", choices=("held", "session"))
    args = parser.parse_args()
    handler = functools.partial(Handler, directory=args.runtime)
    with Server(("127.0.0.1", 0), handler) as server, sync_playwright() as pw, tempfile.TemporaryDirectory() as profiles:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        base = f"http://127.0.0.1:{server.server_port}"
        browser = pw.chromium.launch()
        failures = []

        def check(label, test):
            try:
                test()
                print(f"PASS {label}", flush=True)
            except Exception as exc:
                failures.append(label)
                print(f"FAIL {label}: {type(exc).__name__}: {exc}", flush=True)

        for lite in (False, True):
            platform = "Lite" if lite else "Web"
            cases = []
            if args.only != "session":
                cases.extend((f"held {model}", held_key, (model,)) for model in args.models)
            if args.only != "held":
                cases.extend((fn.__name__, fn, ()) for fn in (layout, paste_number, held_reload))
            for name, test, extra in cases:
                context = browser.new_context(offline=lite, viewport={"width": 1100, "height": 830})
                try:
                    page = context.new_page()
                    check(f"{platform} {name}", lambda: test(page, base, args.files, lite, args.assets, *extra))
                finally:
                    context.close()
            if args.only != "held":
                check(f"{platform} running", lambda: running(pw.chromium, base, args.files, lite, args.assets, Path(profiles)))
        browser.close()
        server.shutdown()
    if failures:
        raise SystemExit(f"{len(failures)} failures: {', '.join(failures)}")


if __name__ == "__main__":
    main()
