#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the packaged calculators in headless Chromium against the main Web app."""
import argparse
import base64
import gzip
import hashlib
import functools
import http.server
import io
import json
import re
import shutil
import tempfile
import threading
import time
import xml.etree.ElementTree as XML
from pathlib import Path

from fontTools.ttLib import TTFont
from playwright.sync_api import sync_playwright

from pack import MODELS, face_text_font, number

ROOT = Path(__file__).resolve().parents[1]
LITE = 'engine.UTF8ToString(engine._lite_display())'
MAIN = '(() => {const m=nonpareilTest.module();return m.UTF8ToString(m._npw_display_text());})()'
DESKTOP = {"width": 1050, "height": 820}
PHONE = {"width": 360, "height": 780}
KEYS = {
    "35": ((73, 41, 62, 61), (73, 71), r"6\.", r"12\."),
    "10": ((52, 54, 53, 54), (53, 54), r"5A?\.00", r"8A?\.00"),
    "15c": ((38, 36, 27, 40), (38, 20), r"6\.0000", r"12\.0000"),
    "41cx": ((73, 41, 74, 61), (74, 61), r"5\.0000", r"8\.0000"),
    "01": ((57, 12, 31, 11, 31), (11, 31), r"5\.", r"8\."),
    "29c": ((34, 63, 31, 64, 51), (64, 51), r"5\.00", r"8\.00"),
    "34c": ((34, 63, 31, 64, 51), (64, 51), r"5\.0000", r"8\.0000"),
    "97": ((-51, -53, -21, -54, -55), (-54, -55), r"5\.00", r"8\.00"),
}


def wait_for(page, expression, arg=None, timeout=8):
    # An inspector evaluation avoids the evaluated string used by browser polling.
    stop = time.monotonic() + timeout
    while time.monotonic() < stop:
        if page.evaluate(expression, arg):
            return
        page.wait_for_timeout(65)
    raise AssertionError("Timed out waiting for " + expression)


def shown(page, expr):
    return page.evaluate(expr).strip()


def expect_display(page, expr, pattern):
    stop = time.monotonic() + 6
    while time.monotonic() < stop:
        text = shown(page, expr)
        if re.fullmatch(pattern, text):
            return text
        page.wait_for_timeout(80)
    raise AssertionError(f"{page.url} LCD {text!r}, expected {pattern}")


def reference_face(reference, model):
    base = MODELS[model].get("base", model)
    variant = MODELS[model].get("variant", "adaptive")
    stem = f"{base}-{variant}" if variant != "adaptive" else base
    return reference / "faceplates" / (base + "-" + variant) / (stem + ".face")


def check_cut_font(data, source, face_text):
    """The HP-75's Lite fonts leave out the keyboard overlays' letters, and nothing the face draws."""
    assert data == face_text_font(source, face_text).read(), source.name
    drawn = {ord(c) for line in face_text.splitlines()
             if re.match(r"(?:when key \d+ \d+ )?(?:text|annunciator) ", line)
             for c in re.findall(r'"([^"]*)"', line)[-1]}
    missing = drawn & set(TTFont(source).getBestCmap()) - set(TTFont(io.BytesIO(data)).getBestCmap())
    assert not missing, (source.name, "".join(map(chr, sorted(missing))))


def check_assets(file, reference, model):
    tag = r'<script id="payload" type="application/json">(.*?)</script>'
    payload = json.loads(re.search(tag, file.read_text(), re.S)[1])
    base = MODELS[model].get("base", model)
    firmware = MODELS[model].get("firmware", base)
    assert payload["model"] == base and payload.get("firmware", base) == firmware
    fields = {name: gzip.decompress(base64.b64decode(data)) for name, data in payload["files"].items()}
    face = reference_face(reference, model)
    assert [name for name in fields if name.endswith(".face")] == ["/" + face.name]
    assert fields["/" + face.name] == face.read_bytes()
    for name in fields:
        if name == "/HPprinter.ttf":
            assert MODELS[model].get("printer") and fields[name] == (ROOT / "web/HPprinter.ttf").read_bytes()
        elif name.endswith(".ttf"):
            source = face.with_name(name[1:])
            if MODELS[model].get("hp75") and "Heros" in name:
                check_cut_font(fields[name], source, face.read_text())
            else:
                assert fields[name] == source.read_bytes()
    assert ("/HPprinter.ttf" in fields) == MODELS[model].get("printer", False)
    if MODELS[model].get("modules"):
        bundle = gzip.decompress(base64.b64decode(payload["moduleBytes"]))
        for name, info in payload["modules"].items():
            start, end = info["offset"], info["offset"] + info["length"]
            assert bundle[start:end] == (reference / "modules" / name).read_bytes()
            assert hashlib.sha256(bundle[start:end]).hexdigest() == info["sha256"]
    else:
        assert "modules" not in payload

    offset = words = 0
    rom, definition = fields["/rom"], fields["/firmware.xml"]
    for index, (start, count) in enumerate(payload["romRuns"]):
        end = offset + (count * 10 + 7) // 8
        bits = int.from_bytes(rom[offset:end], "little")
        text = "".join(f'<loc addr="0x{start + i:x}" data="0x{bits >> (i * 10) & 1023:x}"/>'
                       for i in range(count))
        definition = definition.replace(f"<!--LITE-ROM-{index}-->".encode(), text.encode())
        offset, words = end, words + count
    assert offset == len(rom)

    def canonical(data):
        document = XML.fromstring(data)
        for loc in document.iter("loc"):
            for attr in ("addr", "data"):
                loc.set(attr, str(number(loc.get(attr).encode())))
        XML.indent(document)
        return XML.tostring(document)

    stock = reference / "calculators" / base / (firmware + ".ncd")
    assert canonical(definition) == canonical(stock.read_bytes()), model + " ROM and NCD differ"
    return words


def geometry(path):
    text = path.read_text()
    width, height = map(float, re.search(r"^size (\S+) (\S+)", text, re.M).groups())
    def centers(expression):
        return {code: ((float(x) + float(w) / 2) / width, (float(y) + float(h) / 2) / height)
                for code, x, y, w, h in re.findall(expression, text, re.M)}
    switches = centers(r"^switchlabel (\d+ \d+) (\S+) (\S+) (\S+) (\S+)")
    power = re.search(r"^switch 0 (\S+) (\S+) (\S+) (\S+)", text, re.M)
    if power:
        x, y, w, h = map(float, power.groups())
        switches["power-off"] = ((x + w / 8) / width, (y + h / 2) / height)
        switches["power-on"] = ((x + w * 7 / 8) / width, (y + h / 2) / height)
    return (width, height), centers(r"^key (-?\d+) (\S+) (\S+) (\S+) (\S+)"), switches


def press(page, selector, point, touch=False):
    box = page.locator(selector).bounding_box()
    x, y = box["x"] + point[0] * box["width"], box["y"] + point[1] * box["height"]
    if touch:
        page.touchscreen.tap(x, y)
    else:
        page.mouse.move(x, y)
        page.mouse.down()
        page.wait_for_timeout(100)
        page.mouse.up()
    page.wait_for_timeout(145)


def settle(page, expr, selector, keys, switches, model):
    page.wait_for_timeout(380)
    if model == "15c" and not shown(page, expr):
        press(page, selector, keys["41"])
    if model in ("15c", "41cx"):
        clear = "35" if model == "15c" else "44"
        if model == "41cx" and not shown(page, expr):
            press(page, selector, keys["1"])
        press(page, selector, keys[clear])
    if model == "10":
        press(page, selector, switches["2 1"])
        press(page, selector, keys["15"])
    if model == "97":
        press(page, selector, switches["1 0"])
    if model in ("29c", "34c"):
        for _ in range(3):
            if re.fullmatch(r"0\.0+", shown(page, expr)):
                break
            press(page, selector, keys["34"])
    if model not in ("01", "97"):
        expect_display(page, expr, r"0[A.]*(?:\.0+|0+)?")


def arithmetic(page, model, selector, expr, keys, switches, touch=False, first=True):
    initial, second, expected1, expected2 = KEYS[model]
    if first:
        settle(page, expr, selector, keys, switches, model)
    for code in initial if first else second:
        press(page, selector, keys[str(code)], touch)
    return expect_display(page, expr, expected1 if first else expected2)


def offline(context, file):
    page = context.new_page()
    requests, errors = [], []
    page.on("request", lambda r: requests.append((r.resource_type, r.url)))
    page.on("pageerror", lambda e: errors.append(str(e)))
    page.on("console", lambda m: errors.append(m.text) if m.type == "error" else None)
    page.goto(file.as_uri())
    try:
        wait_for(page, "document.body.dataset.ready === 'true'")
    except AssertionError as error:
        raise AssertionError(f"{file.name} failed to open: {errors}") from error
    return page, requests, errors


def clean_offline(requests, errors, file):
    assert not errors, errors
    # blob: and data: scripts are made by the page itself: nothing leaves it
    sent = {request for request in requests if not request[1].startswith(("blob:", "data:"))}
    assert sent == {("document", file.as_uri())}, requests


def capture(page, output, model, size, view):
    page.screenshot(path=output / f"{model}-{size}-{view}.png", animations="disabled")


def settings(page):
    page.locator("#settings-link").click()
    assert page.locator("#settings").is_visible()


def close_settings(page):
    page.locator("#settings").get_by_role("button", name="Close", exact=True).click()


def open_cards(page):
    page.locator("#cards-link").click()
    page.locator("#card-pacs option").first.wait_for(state="attached")


def close_cards(page):
    page.locator("#cards").get_by_role("button", name="Close", exact=True).click()


def open_modules(page):
    page.locator("#modules-link").click()
    assert page.locator("#modules").is_visible()


def close_modules(page):
    page.locator("#modules").get_by_role("button", name="Close", exact=True).click()


def set_speed(page, index):
    slider = page.locator("#speed")
    slider.press("Home")
    for _ in range(index):
        slider.press("ArrowRight")


def choose_install(page, button, file):
    with page.expect_file_chooser() as picker:
        button.click()
    picker.value.set_files(file)


def download_state(page):
    with page.expect_download() as result:
        page.locator("#state-save").click()
    return Path(result.value.path()).read_bytes()


def restore_main_modules(page, state):
    generation = "nonpareilTest.module()._npw_core_generation()"
    before = page.evaluate(generation)
    page.locator("#settings-button").click()
    choose_install(page, page.locator("#state-restore"),
                   {"name": "lite-modules.nst", "mimeType": "application/xml", "buffer": state})
    wait_for(page, f"before => {generation} > before", before, timeout=16)
    page.wait_for_selector('#tab-settings', state='hidden')
    desired = XML.fromstring(state).findall("module")
    restored = XML.fromstring(main_state(page)).findall("module")
    module_key = lambda module: (module.get("port"), module.get("sha256"))
    assert desired and sorted(map(module_key, restored)) == sorted(map(module_key, desired))


def replace_state(page):
    """Open State, up to its message or the choice of a module; a calculator in use is replaced."""
    wait_for(page, """() => document.querySelector('#replace')?.open || document.querySelector('#missing')?.open ||
        document.querySelector('#settings-status').textContent""")
    if page.locator("#replace").is_visible():
        page.locator("#replace").get_by_role("button", name="Open Without Saving").click()


def open_state(page, data):
    page.evaluate("settingsMessage('')")
    choose_install(page, page.locator("#state-open"),
                   {"name": "exchange.nst", "mimeType": "application/xml", "buffer": data})
    replace_state(page)


MAIN_STATE = """({save,data}) => {
  const m = nonpareilTest.module(), path = "/lite-exchange.nst";
  if (!save) m.FS.writeFile(path, Uint8Array.from(data));
  const p = m._malloc(path.length + 1);
  try {
    m.stringToUTF8(path, p, path.length + 1);
    const ok = save ? m._npw_state_save(p) : m._npw_state_restore(p);
    if (!ok) throw Error("Main Web app rejected the state");
    return save ? [...m.FS.readFile(path)] : true;
  } finally { m._free(p); }
}"""

MAIN_LISTING = """([model, source, index = 0]) => {
  const m=nonpareilTest.module();
  function string(s, f) {
    const len=m.lengthBytesUTF8(s)+1, p=m._malloc(len);
    try {m.stringToUTF8(s,p,len); return f(p);} finally {m._free(p);}
  }
  const text=p=>p ? m.UTF8ToString(p) : "";
  if (model==="15c" && source) {
    const result=string(source, p=>text(m._npw_program_load(p,1)));
    if (m._npw_program_status()) throw Error(result);
  } else if (model.startsWith("41") && source) {
    m.FS.writeFile("/lite.raw", Uint8Array.from([0xc0,0,0xf5,0,84,69,83,84,0x11,0xc0,0,0x0d]));
    const result=string("/lite.raw",p=>text(m._npw_raw_import(p)));
    if (!text(m._npw_programs()).includes("TEST")) throw Error(result);
  }
  const opened=string("open",cmd=>string("",v=>m._npw_editor(cmd,index,v)));
  if (!opened) throw Error("Could not open Program Memory");
  const listing = string("edit-text",cmd=>string("",v=>text(m._npw_editor(cmd,index,v))));
  if (model.startsWith("41"))
    return listing.replace(/^(?:# Nonpareil program listing 1\\n)?# model:[^\\n]*\\n/, "");
  return listing.replace(/^model:[^\\n]*\\n/, "");
}"""


def main_state(page):
    return bytes(page.evaluate(MAIN_STATE, {"save": True, "data": []}))


def lite_state(page):
    return bytes(page.evaluate("""() => {
        if (!engine._lite_save()) throw Error("Could not save Lite state");
        return [...engine.FS.readFile("/session.nst")];
    }"""))


def state_switch(state, number):
    return XML.fromstring(state).find(f"./ui/switch[@number='{number:x}']").get("position")


def check_watch(page, selector, expr, save):
    page.locator(selector).focus()
    page.keyboard.press("t", delay=150)
    page.wait_for_timeout(160)

    def clock():
        return int(XML.fromstring(save(page)).find(".//reg[@name='last_second']").get("data"), 16)
    assert shown(page, expr)
    before = clock()
    page.wait_for_timeout(1200)
    assert clock() > before


def drag_power(page, selector, switches, on):
    box = page.locator(selector).bounding_box()
    off_point, on_point = switches["power-off"], switches["power-on"]
    start, end = (off_point, on_point) if on else (on_point, off_point)
    def move(point):
        page.mouse.move(box["x"] + point[0] * box["width"], box["y"] + point[1] * box["height"],
                        steps=5)
    move(start)
    page.mouse.down()
    move(end)
    page.mouse.up()
    page.wait_for_timeout(350)


def enter_program(page, selector, model, keys, switches, save):
    mode = MODELS[model].get("card", {}).get("switch", 1)
    press(page, selector, switches[f"{mode} 0"])
    assert state_switch(save(page), mode) == "0"
    codes = (-53, -54, -55) if model == "97" else (63, 64, 51)
    for code in codes:
        press(page, selector, keys[str(code)])
    press(page, selector, switches[f"{mode} 1"])
    assert state_switch(save(page), mode) == "1"


def card_words(data):
    return [int(word.text, 16) for word in XML.fromstring(data).findall("word")]


def download_card(page):
    with page.expect_download() as result:
        page.locator("#card-save").click()
    return Path(result.value.path()).read_bytes()


def compare_paper(page, main):
    wait_for(page, "() => engine._lite_paper_lines() > 0")
    wait_for(main, "() => nonpareilTest.module()._npw_paper_lines() > 0")
    lite_paper = page.evaluate("""() => {
        if (!engine._lite_paper(1)) throw Error("Paper save failed");
        return [...engine.FS.readFile("/paper")];
    }""")
    main_paper, width = main.evaluate("""() => {
        const m = nonpareilTest.module();
        const path = m._malloc(7);
        try {
            m.stringToUTF8("/paper", path, 7);
            if (!m._npw_paper_file(path, 1)) throw Error("Paper save failed");
        } finally { m._free(path); }
        return [[...m.FS.readFile("/paper")], m._npw_paper_width()];
    }""")
    assert any(lite_paper[-width:]) and lite_paper[-width:] == main_paper[-width:]


def check_hp97(page, main, keys, switches, output):
    for target, selector, save in ((page, "main canvas", lite_state), (main, "#face", main_state)):
        for position in (1, 2, 0):
            press(target, selector, switches[f"1 {position}"])
            assert state_switch(save(target), 1) == str(position)
        arithmetic(target, "97", selector, LITE if target == page else MAIN, keys, switches)
        press(target, selector, keys["-14"])
    compare_paper(page, main)
    capture(page, output, "97", "desktop", "paper")

    card = ROOT / "pacs/cards-hp67-97-business/BD-19A.xml"
    read_with_editor(page, card, draft=True)
    assert card_words(download_card(page)) == card_words(card.read_bytes())
    close_cards(page)

    press(page, "main canvas", switches["2 0"])
    open_cards(page)
    page.locator("#card-record").click()
    wait_for(page, "() => document.querySelector('#card-status').textContent === 'Card recorded.'")
    recorded = card_words(download_card(page))
    assert len(recorded) == 34 and any(recorded)
    close_cards(page)
    press(page, "main canvas", switches["2 1"])
    return recorded


def check_programs(page, source, model, output):
    before = shown(page, LITE)
    page.locator("#programs-link").click()
    area = page.locator("#program-text")
    if model == "41cx":
        page.locator("#program-select").select_option("-1")
        page.locator("#program-name").fill("LITE")
    initial = area.input_value()
    area.fill(source)
    area.press("End")
    area.press("Enter")
    area.press_sequentially("bad instruction")
    assert shown(page, LITE) == before
    page.locator("#program-apply").click()
    assert re.search(r"line|step", page.locator("#program-status").inner_text(), re.I)
    assert page.evaluate("listingBody(call('program_text','string',programIndex))") == (initial if model == "15c" else "")
    page.locator("#program-close").click()
    capture(page, output, model, "desktop", "discard-program")
    page.locator("#confirm").get_by_role("button", name="Cancel").click()
    apply = page.locator("#confirm [value=apply]")
    apply.wait_for(state="detached")
    assert "bad instruction" in area.input_value()
    for valid in (False, True):
        if valid:
            area.fill(source)
        page.locator("#program-close").click()
        assert page.locator("#confirm button").all_text_contents() == ["Cancel", "Apply", "Discard edits"]
        assert page.locator("#confirm [value=cancel]").evaluate("b => b === document.activeElement")
        apply.click()
        apply.wait_for(state="detached")
        if not valid:
            assert area.is_visible() and "bad instruction" in area.input_value()
    page.locator("#programs").wait_for(state="hidden")
    assert page.locator("#program-status").text_content() == "Program applied."
    page.locator("#programs-link").click()
    accepted = area.input_value()
    assert accepted.strip() and "bad instruction" not in accepted
    if model == "41cx":
        assert page.locator("#program-select option:checked").inner_text() == "LITE"
        one_program = lite_state(page)
        page.locator("#program-select").select_option("-1")
        page.locator("#program-name").fill("A")
        page.locator("#program-apply").click()
        assert "reserved" in page.locator("#program-status").inner_text()
        page.locator("#program-select").select_option(label="LITE")
        page.locator("#confirm-action").click()
        page.locator("#program-name-row").wait_for(state="hidden")
        page.locator("#program-select").select_option("-1")
        area.fill("73\nEND\n")
        page.locator("#program-apply").click()
        assert page.locator("#program-select option:checked").inner_text() == "(unnamed) #2"
        assert re.search(r"01\s+73\s+02\s+END", area.input_value())
        page.locator("#settings-link").click()
        open_state(page, one_program)
        wait_for(page, "() => document.querySelector('#settings-status').textContent === 'State opened.'")
        page.locator("#settings").get_by_role("button", name="Close").click()
        assert page.locator("#program-select option:checked").inner_text() == "LITE"
        assert area.input_value() == accepted
        page.locator("#program-delete").click()
        assert "LITE" in page.locator("#confirm-text").inner_text()
        page.locator("#confirm").get_by_role("button", name="Cancel").click()
    area.fill("another unapplied edit")
    page.locator("#program-close").click()
    page.locator("#confirm-action").click()
    page.locator("#programs").wait_for(state="hidden")
    page.locator("#programs-link").click()
    assert "another unapplied edit" not in area.input_value()
    assert area.input_value() == accepted
    page.locator("#program-close").click()
    return accepted


def check_clock_visibility(page):
    page.locator("main canvas").focus()
    for key in ("k", "F5", "c", "l", "o", "c", "k", "F5"):
        page.keyboard.press(key, delay=95)
        page.wait_for_timeout(100)
    expect_display(page, LITE, r"\d{1,2}:\d{2}:\d{2}(?:\s*[AP]M)?")
    elapsed = page.evaluate("""async () => {
        function hundredths() {
            const doc = new DOMParser().parseFromString(decoder.decode(snapshot()), "application/xml");
            return Number(doc.querySelector('chip[name="Phineas clock"] reg[name="clock"][index="0"]')
                .getAttribute("data"));
        }
        // Headless tabs stay visible. Deliver the visibility event and suspend
        // the frame callbacks as a browser does when it backgrounds a tab.
        const raf = window.requestAnimationFrame;
        let resume;
        window.requestAnimationFrame = callback => { resume = callback; return 0; };
        await new Promise(resolve => raf(resolve));
        const before = hundredths();
        Object.defineProperty(document, "hidden", {configurable: true, value: true});
        document.dispatchEvent(new Event("visibilitychange"));
        await new Promise(resolve => setTimeout(resolve, 1500));
        delete document.hidden;
        document.dispatchEvent(new Event("visibilitychange"));
        window.requestAnimationFrame = raf;
        raf(resume);
        await new Promise(resolve => raf(resolve));
        return hundredths() - before;
    }""")
    assert elapsed >= 130, f"HP-41CX clock advanced only {elapsed} hundredths while hidden"
    page.keyboard.press("Backspace", delay=100)
    page.wait_for_timeout(150)


def check_views(page, model, output, size, dimension):
    box = page.locator("main canvas").bounding_box()
    area = page.locator("main").bounding_box()
    inset = page.evaluate("Math.min(innerWidth, innerHeight) * .007")
    scale = min((area["width"] - 2 * inset) / dimension[0], (area["height"] - 2 * inset) / dimension[1])
    assert box["x"] >= area["x"] + inset - 1 and box["y"] >= area["y"] + inset - 1
    assert box["x"] + box["width"] <= area["x"] + area["width"] - inset + 1
    assert box["y"] + box["height"] <= area["y"] + area["height"] - inset + 1
    if model in ("35", "15c", "41cx", "97", "01") and size == "phone":
        assert page.locator("main canvas").evaluate(
            "el => el.getContext('2d').getImageData(0, 0, 1, 1).data[3] < 255")
    assert abs(box["width"] - dimension[0] * scale) <= 2, (box, area)
    assert abs(box["height"] - dimension[1] * scale) <= 2, (box, area)
    if size == "phone":
        canvas = page.locator("main canvas")
        assert canvas.evaluate("el => getComputedStyle(el).outlineStyle") == "none"
    if model != "97" or size == "phone":
        capture(page, output, model, size, "calculator")
    spec = MODELS[model]
    assert page.title() == spec["title"]
    assert page.locator("#programs-link").is_visible() == spec.get("programs", False)
    assert page.evaluate("""() => {
        const header = document.getElementById("toolbar").getBoundingClientRect();
        return Array.from(document.querySelectorAll("#toolbar button:not([hidden])")).every(button => {
            const box = button.getBoundingClientRect();
            return box.right <= header.right && box.top >= header.top && box.bottom <= header.bottom;
        });
    }""")
    page.locator("#collapse-header").press("Enter")
    restore = page.get_by_role("button", name="Restore header")
    assert restore.evaluate("el => el === document.activeElement && el.offsetWidth >= 24")
    assert page.locator("header").bounding_box() is None
    assert page.locator("main").bounding_box()["y"] == 0
    folded = page.locator("#face").bounding_box()
    for side in ("width", "height"):
        assert folded[side] >= box[side], (box, folded)
    capture(page, output, model, size, "collapsed")
    restore.press("Space")
    assert page.locator("#face").bounding_box() == box
    assert page.locator("#collapse-header").evaluate("el => el === document.activeElement")
    assert page.locator("#stack-link").is_visible() == (model != "10")
    if model != "10":
        page.locator("#stack-link").click()
        assert page.locator("#stack-link").get_attribute("aria-expanded") == "true"
        assert page.locator("#stack-values dd").count()
        assert not page.locator("#stack input").count()
        if model == "01":
            assert page.locator('#stack dd[data-row="RStopwatch"]').inner_text() == "00:00:00.00"
            assert page.locator('#stack dd[data-row="RAlarm"]').inner_text().endswith(" (off)")
            clock = page.locator('#stack dd[data-row="RClock"]').inner_text()
            assert re.fullmatch(r"\d\d:\d\d:\d\d", clock)
            wait_for(page, """before => document.querySelector('#stack dd[data-row="RClock"]')
                     .textContent !== before""", clock)
        if size == "desktop":
            wait_for(page, """() => document.querySelector('canvas').getBoundingClientRect().right
                <= document.querySelector('#stack').getBoundingClientRect().left + 1""")
            main = page.locator("main").bounding_box()
            assert main["width"] < area["width"], (main, area)
        else:
            assert page.locator("main").bounding_box() == area
        if model == "41cx":
            flags = page.locator("#stack .flags > div")
            assert flags.count() == 56
            assert flags.evaluate_all("""cells => cells[0].offsetTop === cells[7].offsetTop
                && cells[7].offsetTop < cells[8].offsetTop""")
            assert re.fullmatch(r"00\s+[01]", flags.first.inner_text().strip())
        assert page.locator("#stack dl").evaluate_all("""lists => {
            function baseline(element) {
                const mark = document.createElement("span");
                mark.style.display = "inline-block";
                element.prepend(mark);
                const y = mark.getBoundingClientRect().top;
                mark.remove();
                return y;
            }
            return lists.every(list => Array.from(list.querySelectorAll("dt"))
                .every(label => Math.abs(baseline(label) - baseline(label.nextElementSibling)) <= 1));
        }""")
        capture(page, output, model, size, "stack")
        if size == "phone":
            page.locator("#stack-close").press("Escape")
            assert not page.locator("#stack").is_visible()
        else:
            page.locator("#stack-close").click()
    page.locator("#about-link").focus()
    page.keyboard.press("Tab")
    assert page.locator("main canvas").evaluate(
        "el => document.activeElement === el && getComputedStyle(el).outlineStyle === 'solid'")
    page.locator("#about-link").focus()
    page.locator("#face").focus()
    assert page.locator("#face").evaluate("el => getComputedStyle(el).outlineStyle === 'none'")
    settings(page)
    assert page.locator("#settings").evaluate("el => el.scrollWidth <= el.clientWidth + 1")
    assert page.locator("#modules-link").is_visible() == bool(spec.get("modules"))
    assert not page.locator("#modules").is_visible()
    assert page.locator("#beep-row").is_visible() == (model == "41cx" or spec.get("watch", False))
    assert page.locator('#settings input[type=checkbox]').evaluate_all(
        'boxes => boxes.length && boxes.every(box => box.parentNode.firstChild === box)')
    assert page.locator("#print-row").is_visible() == spec.get("printer", False)
    assert page.locator("#cards-link").is_visible() == ("card" in spec)
    assert not page.locator("#cards").is_visible()
    for index, value in ((1, "2×"), (3, "8×"), (5, "Maximum"), (0, "1× real time")):
        set_speed(page, index)
        assert page.locator("#speed-value").inner_text() == value
    page.locator("#mapping").select_option("1")
    page.locator("#mapping").select_option("0")
    capture(page, output, model, size, "settings")
    page.locator("#reset").click()
    capture(page, output, model, size, "new-calculator")
    page.locator("#confirm").get_by_role("button", name="Cancel").click()
    close_settings(page)
    if spec.get("programs"):
        page.locator("#programs-link").click()
        capture(page, output, model, size, "programs")
        if size == "phone":
            page.locator("#program-text").fill("unapplied edit")
            page.locator("#program-close").click()
            capture(page, output, model, size, "discard-program")
            page.locator("#confirm-action").click()
        else:
            page.locator("#program-close").click()
    page.locator("#about-link").click()
    page.locator("#notices summary").first.wait_for()
    notice_summaries = page.locator("#notices summary")
    fonts = ("Heros", "Termes") if spec.get("card") else ("Heros",)
    labels = ["GPL-2.txt", "GPL-3.0.txt", *(f"TeX Gyre {font}" for font in fonts)]
    assert all(notice_summaries.get_by_text(label, exact=True).is_visible() for label in labels)
    for font in fonts:
        title = page.get_by_text(f"TeX Gyre {font}", exact=True)
        detail = page.locator("#notices details").filter(has=title)
        source = ROOT / f"third_party/tex-gyre-{font.lower()}/README-TeX-Gyre-{font}.txt"
        assert detail.locator("pre").text_content() == source.read_bytes().decode("utf-8")
    simulator = page.locator("#notices details").filter(has_text="Simulator and renderer").locator("pre").text_content()
    assert "Copyright 2026 Nonpareil+ contributors." in simulator
    assert "Code from Nonpareil: GPL version 3 only. New code of Nonpareil+: GPL version 2 or later." in simulator
    assert ("HP-41 program decoding" in simulator) == bool(spec.get("modules"))
    assert "Nut instruction mnemonics" not in simulator
    assert not re.search(r"Emu75|Blinky|ILPer", simulator)
    assert page.locator("#notices").get_by_text("Artwork by the Nonpareil+ contributors.", exact=True).count() == 1
    assert not page.locator("#notices").get_by_text("CREDITS", exact=True).count()
    about = page.locator("#about")
    assert about.locator(":scope > p").all_text_contents() == [
        "Based on Nonpareil by Eric Smith and Nonpareil+ by Eric Rechlin.",
        "This emulator is a single self-contained file. Save it to a .html file and use it anywhere, "
        "offline or online, and it will remember the calculator's state as long as you always access it from the same path."]
    capture(page, output, model, size, "about")
    page.locator("#about").get_by_role("button", name="Close").click()


def model_keys(model):
    """Read the shared key legends so the same coordinates can drive both frontends."""
    table = (ROOT / "native/keymap_table.h").read_text()
    for members, array in re.findall(r'\{"[^"]+", "([^"]+)", [01], sizeof (np_keymap_\w+)', table):
        if model in members.split():
            rows = re.search(rf"{array}\[\] = \{{(.*?)\n\}};", table, re.S)[1]
            return {name: code for code, name in re.findall(r'\{(-?\d+), "([^"]+)"', rows)}
    raise AssertionError(f"No shared key map for {model}")


def check_rear(page, main, model, output, collector=False):
    available = main.evaluate("Boolean(nonpareilTest.module()._npw_back_diagram_available())")
    assert page.locator("#rear-link").is_visible() == available
    if not available:
        return 0
    page.locator("#rear-link").click()
    page.locator("#rear-picture").wait_for()
    # A Collector's Edition face has a back label of its own, black on silver.
    label = page.evaluate('call("back_model", "string")')
    assert label == (model + "-ce" if collector else model), label
    if collector:
        page.wait_for_function("""() => {
            const picture = document.querySelector("#rear-picture");
            if (picture.hidden || picture.width < 2) return false;
            const data = picture.getContext("2d").getImageData(0, 0, picture.width, picture.height).data;
            let sum = 0;
            for (let i = 1; i < data.length; i += 4) sum += data[i];
            return sum / (data.length / 4) > 140;
        }""")
    if model in ("35", "12c", "41cx"):
        capture(page, output, model, "desktop", "rear")
    layouts = 1 + main.evaluate("nonpareilTest.module()._npw_back_diagram_reflowable()")
    for portrait in range(layouts):
        for width in (325, 650):
            ratio = page.evaluate("([label, portrait]) => call('back_ratio', 'number', label, portrait)",
                                  [label, portrait])
            height = round(width / ratio)
            args = [label, portrait, width, height]
            lite_pixels = page.evaluate("""async ([label, portrait, width, height]) => {
                const pointer = call("back_render", "number", label, portrait, width, height);
                if (!pointer) throw new Error("Lite rear label rendering failed");
                const pixels = engine.HEAPU8.slice(pointer, pointer + 4 * width * height);
                return Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256", pixels)));
            }""", args)
            plus_pixels = main.evaluate("""async ([label, portrait, width, height]) => {
                const m = nonpareilTest.module();
                m._npw_back_set_portrait(portrait);
                const scale = Math.min(width / m._npw_back_design_width(), height / m._npw_back_design_height());
                const pointer = m._npw_back_view(scale, 0, 0, width, height);
                if (!pointer) throw new Error("Nonpareil+ rear label rendering failed");
                const pixels = m.HEAPU8.slice(pointer, pointer + 4 * width * height);
                m._npw_back_diagram_free();
                return Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256", pixels)));
            }""", args)
            assert lite_pixels == plus_pixels, (model, portrait, width, height)
    main.evaluate("nonpareilTest.module()._npw_back_set_portrait(0)")
    page.locator("#rear-close").click()
    return 2 * layouts


def check_listing(page, main, model):
    page.locator("#programs-link").click()
    area = page.locator("#program-text")
    initial = area.input_value()
    spec = MODELS[model]
    if spec.get("modules"):
        page.locator("#program-select").select_option("-1")
        page.locator("#program-name").fill("LITE")
        sample = "73\nEND\n"
    elif model == "11c":
        sample = "model: 11c\n01 42 21 0\n02 2\n"
    else:
        sample = f"model: {spec.get('firmware', model)}\n01 2\n02 3\n"
    area.fill(sample)
    page.locator("#program-apply").click()
    assert page.locator("#program-status").inner_text() == "Program applied.", (
        model, page.locator("#program-status").inner_text())
    listing = area.input_value()
    assert listing != initial
    # A failed Apply says so, once, and keeps the text.
    area.fill("NOT-A-KEY 99 99\n")
    page.locator("#program-apply").click()
    refused = page.locator("#program-status").inner_text()
    assert refused.startswith("Error: ") and refused.count("Error: ") == 1, (model, refused)
    area.fill(listing)
    page.locator("#program-apply").click()
    assert page.locator("#program-status").inner_text() == "Program applied."
    listing = area.input_value()
    pattern = r"(?m)^0?01[ \t]+0?2[ \t]+2[ \t]*$"
    if spec.get("modules"):
        pattern = r"(?m)^01\s+LBL.*LITE"
    elif model == "11c":
        pattern = r"(?m)^0?01[ \t]+(?:[\d, ]+[ \t]+)?(?:f )?LBL"
    assert re.search(pattern, listing), (model, listing,
        page.locator("#program-select option").all_text_contents(),
        page.evaluate("typeof programIndex === 'number' ? programIndex : null"))
    page.locator("#program-close").click()
    main.evaluate(MAIN_STATE, {"save": False, "data": list(lite_state(page))})
    actual = main.evaluate(MAIN_LISTING, [spec.get("base", model), ""])
    assert actual == listing, (model, actual, listing)
    return listing


def compare_switches(page, main, switches):
    def position(target, number):
        return state_switch(lite_state(target) if target == page else main_state(target), number)
    labels = sorted(label for label in switches if " " in label and label != "0 0")
    initial = {int(label.split()[0]): position(page, int(label.split()[0])) for label in labels}
    for target, selector in ((page, "main canvas"), (main, "#face")):
        for label in labels:
            number, expected = map(int, label.split())
            press(target, selector, switches[label])
            assert position(target, number) == str(expected), (target.url, label)
        for number, old in initial.items():
            press(target, selector, switches[f"{number} {old}"])


def check_slots(page, main=None):
    page.locator("#programs-link").click()
    select = page.locator("#program-select")
    area = page.locator("#program-text")
    letters = "ABCD"
    assert select.locator("option").all_text_contents() == list(letters)
    if main:
        area.fill("model: 95c\n" + "".join(f"{letter}-001  {i + 1}\n" for i, letter in enumerate(letters)))
        page.locator("#program-apply").click()
        assert page.locator("#program-status").inner_text() == "Program applied.", (
            page.locator("#program-status").inner_text())
    for i, letter in enumerate(letters):
        select.select_option(str(i))
        assert re.search(rf"(?m)^{letter}-001[ \t]+(?:0?{i + 1}[ \t]+)?{i + 1}[ \t]*$", area.input_value()), area.input_value()
    page.locator("#program-close").click()
    if main:
        main.evaluate(MAIN_STATE, {"save": False, "data": list(lite_state(page))})
        for i, letter in enumerate(letters):
            text = main.evaluate(MAIN_LISTING, ["95c", "", i])
            assert re.search(rf"(?m)^{letter}-001[ \t]+(?:0?{i + 1}[ \t]+)?{i + 1}[ \t]*$", text), text


def cancel_blank_card(page, is_prog):
    blank = b"PROG 0\n" if is_prog else (
        b'<magcard version="1.0" word-size="28" word-count="34"><word>3100000</word>' +
        b'<word>0</word>' * 33 + b'</magcard>')
    choose_install(page, page.locator("#card-open"),
                   {"name": "blank.prog" if is_prog else "blank.xml", "mimeType": "text/plain", "buffer": blank})
    page.locator("#confirm").wait_for(state="visible", timeout=5000)
    warning = page.locator("#confirm-text").inner_text()
    assert page.locator("#confirm-action").inner_text() == ("Erase program" if is_prog else "Erase steps")
    assert all(word in warning for word in ("RUN", "erase", "W/PRGM", "record")), warning
    assert page.evaluate("document.activeElement.value") == "cancel"
    page.keyboard.press("Enter")
    page.locator("#confirm").wait_for(state="hidden")


def read_with_editor(page, fixture, draft=False):
    # Phone width permits only one sidebar. Open the editor beside the reader.
    viewport = page.viewport_size
    page.set_viewport_size(DESKTOP)
    page.locator("#programs-link").click()
    listing = page.locator("#program-text")
    before = listing.input_value()
    open_cards(page)
    assert listing.is_visible()
    if draft:
        listing.fill("UNFINISHED")
    revision = page.evaluate("engine._lite_card_revision()")
    choose_install(page, page.locator("#card-open"), fixture)
    wait_for(page, """rev => engine._lite_card_revision() !== rev &&
        document.querySelector('#card-status').textContent === 'Card read.'""", revision)
    if draft:
        assert listing.input_value() == "UNFINISHED"
        listing.fill(before)
    else:
        assert listing.input_value() != before, "stale Program Memory after card read"
    page.locator("#program-close").click()
    page.locator("#programs").wait_for(state="hidden")
    page.set_viewport_size(viewport)


def check_family_card(page, main, model, switches):
    card = MODELS[model]["card"]
    is_prog = card["extension"] == "prog"
    fixture = ROOT / "pacs" / ("cards-hp65-standard/STD-08A.prog" if is_prog else
                              "cards-hp67-97-business/BD-19A.xml")
    def content(data):
        if is_prog:
            header, *lines = data.splitlines()
            count = int(header.split()[1])
            steps = [b" ".join(re.sub(rb"^\d+:\s*", b"", line).split()) for line in lines[:count]]
            while steps and steps[-1] == b"35 01":
                steps.pop()
            return steps
        return card_words(data)
    read_with_editor(page, fixture)
    media = download_card(page)
    assert content(media) and content(media) == content(fixture.read_bytes())
    cancel_blank_card(page, is_prog)
    assert download_card(page) == media
    close_cards(page)
    settings(page)
    main.evaluate(MAIN_STATE, {"save": False, "data": list(download_state(page))})
    close_settings(page)
    page.locator("#programs-link").click()
    listing = page.locator("#program-text").input_value()
    assert listing.strip() and listing == main.evaluate(MAIN_LISTING, [model, ""])
    page.locator("#program-close").click()
    press(page, "main canvas", switches[f'{card["switch"]} {card["write"]}'])
    open_cards(page)
    page.locator("#card-record").click()
    wait_for(page, "() => document.querySelector('#card-status').textContent === 'Card recorded.'")
    recorded = download_card(page)
    assert any(content(recorded))
    if is_prog:
        assert content(recorded) == content(media)
    close_cards(page)
    press(page, "main canvas", switches[f'{card["switch"]} {1 - card["write"]}'])
    settings(page)
    state = download_state(page)
    close_settings(page)
    for target, selector in ((page, "main canvas"), (main, "#face")):
        drag_power(target, selector, switches, on=False)
        drag_power(target, selector, switches, on=True)
    page.locator("#programs-link").click()
    assert page.locator("#program-text").input_value() != listing, model
    assert main.evaluate(MAIN_LISTING, [model, ""]) != listing, model
    page.locator("#program-close").click()
    settings(page)
    open_state(page, state)
    wait_for(page, "() => document.querySelector('#settings-status').textContent === 'State opened.'")
    close_settings(page)
    return recorded, listing


def check_timer(target, selector, expr, model, keys, switches, labels):
    if model == "45":
        press(target, selector, keys[labels["CLx"]])
        press(target, selector, keys[labels["RCL"]])
        target.locator(selector).focus()
        target.evaluate("""async () => {
            const keys = [["n", "KeyN"], ["7", "Digit7"], ["8", "Digit8"]];
            function dispatch(type) {
                for (const [key, code] of keys)
                    document.activeElement.dispatchEvent(new KeyboardEvent(type, {key, code, bubbles: true}));
            }
            dispatch("keydown");
            await new Promise(resolve => setTimeout(resolve, 300));
            dispatch("keyup");
        }""")
        clock_pattern = r"\d\d\.\d\d\s*\d\d\s*\d\d"
        expect_display(target, expr, r"00\.00\s*00\s*00")
        toggle = labels["CHS"]
    else:
        press(target, selector, keys[labels["CLx"]])
        press(target, selector, switches["1 0"])
        toggle = labels["R/S"]
        clock_pattern = r"[0-9. ]{7,}"
    before = expect_display(target, expr, clock_pattern)
    press(target, selector, keys[toggle])
    target.wait_for_timeout(400)
    press(target, selector, keys[toggle])
    after = expect_display(target, expr, clock_pattern)
    assert after != before
    target.wait_for_timeout(250)
    assert expect_display(target, expr, clock_pattern) == after
    if model == "45":
        press(target, selector, keys[labels["."]])
    else:
        press(target, selector, switches["1 2"])


def compare_model_functions(page, main, model, keys, labels, enter):
    # Use model-specific controls where generic RPN arithmetic would miss them.
    samples = {
        "12c": (("3", "n", "RCL", "n"), r"3\.0+"),
        "22": (("2", enter, "5", "%"), r"0\.10*"),
        "27": (("2", enter, "5", "%"), r"0\.10*"),
        "31e": (("9", "√x"), r"3\.0+"),
        "32e": (("2", "Σ+", "3", "Σ+"), r"2\.0+"),
        "37e": (("3", "n", "RCL", "n"), r"3\.0+"),
        "70": (("2", enter, "5", "%"), r"0\.10*"),
        "80": (("2", enter, "5", "%"), r"0\.10*"),
    }
    if model in samples:
        sequence, pattern = samples[model]
    elif model == "16c":
        sequence = ("DEC", "8", "f", "STO", "2", "5", "5", enter, "1", "+")
        pattern = r"0\s*[dD]"
    else:
        return
    results = []
    for target, selector, expr in ((page, "main canvas", LITE), (main, "#face", MAIN)):
        for key in sequence:
            press(target, selector, keys[labels.get(key, key)])
        results.append(expect_display(target, expr, pattern))
        if model == "16c":
            press(target, selector, keys[labels["HEX"]])
    assert results[0] == results[1]


def compare_feed(page, main, model, keys, labels):
    for target, selector, lines in (
            (page, "main canvas", "engine._lite_paper_lines()"),
            (main, "#face", "nonpareilTest.module()._npw_paper_lines()")):
        count = target.evaluate(lines)
        if model == "19c":
            press(target, selector, keys[labels["g"]])
            press(target, selector, keys[labels["PRTx"]])
        else:
            target.locator(selector).press("PageDown", delay=125)
        wait_for(target, f"before => {lines} > before", count)


def replay_family(browser, playwright, base, file, reference, output, model):
    spec = MODELS[model]
    words = check_assets(file, reference, model)
    face = reference_face(reference, model)
    _, keys, switches = geometry(face)
    base_model = spec.get("base", model)
    labels = model_keys(base_model)
    on = labels.get("ON", "41" if spec["family"] == "Voyager" else None)
    enter = next(code for label, code in labels.items() if label.startswith(("ENTER", "SAVE")))
    number_pattern = r"5(?:\.0*|\s*[hH])?"
    main = browser.new_page(viewport=DESKTOP)
    if base_model == "80":
        main.add_init_script(f"localStorage.setItem('nonpareil.firmware.80', '{spec.get('firmware', base_model)}')")
    if "variant" in spec:
        main.add_init_script(f"""localStorage.setItem('nonpareil.variant.{base_model}', '{spec['variant']}');
                                localStorage.setItem('nonpareil.firmware.{base_model}', '{base_model}');""")
    main.goto(base + "/#" + base_model)
    wait_for(main, "model => nonpareilTest.currentModel === model", base_model, timeout=16)
    if base_model == "80":
        assert main.locator("#firmware-select option").count() == 2
        assert main.locator("#firmware-select").input_value() == spec.get("firmware", base_model)
    if "variant" in spec:
        assert main.locator("#variant-select").input_value() == spec["variant"]
    if spec.get("variant") == "ce":
        assert main.locator("#firmware-select").input_value() == spec["firmware"]
        assert main.locator("#variant-select option:checked").inner_text() == spec["title"]
        assert main.locator("#firmware-select option").count() == 3
        assert main.evaluate("nonpareilTest.module()._npw_two_orientations()") == 1

    def arithmetic(target, selector, expr, touch=False):
        target.wait_for_timeout(250)
        if on and not shown(target, expr):
            press(target, selector, keys[on], touch)
        clear = labels.get("CLx") or labels.get("←")
        if not clear:
            clear = "35" if spec["family"] == "Voyager" else labels["0"]
        for _ in range(3):
            press(target, selector, keys[clear], touch)
            if re.fullmatch(r"0(?:\.0*|\s*[hH])?", shown(target, expr)):
                break
        for code in (labels["2"], enter, labels["3"], labels["+"]):
            press(target, selector, keys[code], touch)
        return expect_display(target, expr, number_pattern)

    first = arithmetic(main, "#face", MAIN)
    options = dict(headless=True, offline=True, viewport=PHONE, has_touch=True,
                   is_mobile=True, accept_downloads=True)
    listing = None
    recorded = None
    with tempfile.TemporaryDirectory(prefix="profile-", dir=output) as profile:
        context = playwright.chromium.launch_persistent_context(profile, **options)
        page, requests, errors = offline(context, file)
        rear_pixel_comparisons = check_rear(page, main, base_model, output, spec.get("variant") == "ce")
        assert arithmetic(page, "main canvas", LITE, touch=True) == first
        capture(page, output, model, "phone", "calculator")
        state = main_state(main)
        if spec.get("variant") == "ce" or base_model == "80":
            assert page.title() == spec["title"]
            assert Path(XML.fromstring(state).get("ncd")).name == spec.get("firmware", base_model) + ".ncd"
        settings(page)
        open_state(page, state)
        wait_for(page, "() => document.querySelector('#settings-status').textContent === 'State opened.'")
        assert shown(page, LITE) == first
        close_settings(page)
        compare_switches(page, main, switches)
        compare_model_functions(page, main, base_model, keys, labels, enter)
        if model in ("45", "55"):
            check_timer(page, "main canvas", LITE, model, keys, switches, labels)
            check_timer(main, "#face", MAIN, model, keys, switches, labels)
        assert page.locator("#programs-link").is_visible() == spec.get("programs", False)
        if spec.get("programSlots"):
            check_slots(page, main)
        elif spec.get("programs") and "card" not in spec:
            listing = check_listing(page, main, model)
        if on:
            for target, selector, expr in ((page, "main canvas", LITE), (main, "#face", MAIN)):
                press(target, selector, keys[on])
                assert not shown(target, expr)
                press(target, selector, keys[on])
        elif "power-on" in switches:
            for target, selector, expr in ((page, "main canvas", LITE), (main, "#face", MAIN)):
                save = lite_state if target == page else main_state
                drag_power(target, selector, switches, on=False)
                assert not shown(target, expr) and state_switch(save(target), 0) == "0", target.url
                drag_power(target, selector, switches, on=True)
        if spec.get("modules"):
            wait_for(page, "() => audio?.state === 'running'")
            events = page.evaluate("engine._lite_audio_events()")
            page.locator("main canvas").focus()
            for key in ("k", "F5", "b", "e", "e", "p", "F5"):
                page.keyboard.press(key, delay=160)
                page.wait_for_timeout(140)
            wait_for(page, "before => engine._lite_audio_events() > before", events)
            open_modules(page)
            page.locator("#module-choice").select_option("ADVANTAGE.MOD")
            page.locator("#plug").click()
            wait_for(page, "() => document.querySelector('#ports').textContent.includes('Advantage')")
            close_modules(page)
            settings(page)
            restore_main_modules(main, download_state(page))
            close_settings(page)
        if model == "12c":
            for target, selector, expr in ((page, "main canvas", LITE), (main, "#face", MAIN)):
                for key in ("RCL", "n"):
                    press(target, selector, keys[labels[key]])
                expect_display(target, expr, r"3\.0+")
        if listing and "continuous" in spec:
            page.locator("#programs-link").click()
            current = page.locator("#program-text").input_value()
            assert (current == listing) == spec["continuous"], (model, current)
            assert main.evaluate(MAIN_LISTING, [base_model, ""]) == current
            listing = current
            page.locator("#program-close").click()
        if "card" in spec:
            recorded, listing = check_family_card(page, main, model, switches)
        if spec.get("printer"):
            print_key = keys[labels.get("PRINTx") or labels["PRTx"]]
            for target, selector, expr in ((page, "main canvas", LITE), (main, "#face", MAIN)):
                assert arithmetic(target, selector, expr) == first
                press(target, selector, print_key)
            compare_paper(page, main)
            capture(page, output, model, "phone", "paper")
            compare_feed(page, main, model, keys, labels)
        else:
            assert arithmetic(page, "main canvas", LITE, touch=True) == first
        page.locator("#collapse-header").click()
        wait_for(page, "() => JSON.parse(localStorage.getItem(storageKey))?.collapsed")
        clean_offline(requests, errors, file)
        context.close()
        context = playwright.chromium.launch_persistent_context(profile, **options)
        page, requests, errors = offline(context, file)
        assert page.evaluate("sessionUsed")
        assert shown(page, LITE) == first
        assert page.get_by_role("button", name="Restore header").is_visible()
        assert page.locator("header").bounding_box() is None
        page.get_by_role("button", name="Restore header").click()
        if spec.get("modules"):
            open_modules(page)
            assert "Advantage" in page.locator("#ports").inner_text()
            close_modules(page)
        if spec.get("printer"):
            assert page.evaluate("engine._lite_paper_lines()") > 0
        if spec.get("programSlots"):
            check_slots(page)
        if recorded:
            open_cards(page)
            assert download_card(page) == recorded
            close_cards(page)
        if listing:
            page.locator("#programs-link").click()
            assert page.locator("#program-text").input_value() == listing
        clean_offline(requests, errors, file)
        context.close()
    main.close()
    return {"rear_pixel_comparisons": rear_pixel_comparisons, "arithmetic": first, "rom_words_compared": words,
            "program_listing": bool(listing or spec.get("programSlots")),
            "phone_touch": True, "network_requests": 0, "session_reopened": True,
            "card_roundtrip": bool(recorded), "paper": spec.get("printer", False),
            "program_slots": spec.get("programSlots", False)}


def run_model(browser, playwright, base, file, reference, output, model):
    spec = MODELS[model]
    words = check_assets(file, reference, model)
    dimension, keys, switches = geometry(reference / "faceplates" / (model + "-adaptive") / (model + ".face"))
    main = browser.new_page(viewport=DESKTOP)
    main.goto(base + "/#" + model)
    wait_for(main, "model => nonpareilTest.currentModel === model", model, timeout=16)
    first = arithmetic(main, model, "#face", MAIN, keys, switches)
    state = main_state(main)
    second = arithmetic(main, model, "#face", MAIN, keys, switches, first=False)

    with tempfile.TemporaryDirectory(prefix="profile-", dir=output) as profile:
        options = dict(headless=True, offline=True, viewport=DESKTOP, accept_downloads=True)
        context = playwright.chromium.launch_persistent_context(profile, **options)
        page, requests, errors = offline(context, file)
        rear_pixel_comparisons = check_rear(page, main, model, output)
        assert arithmetic(page, model, "main canvas", LITE, keys, switches) == first
        if model == "97":
            capture(page, output, model, "desktop", "calculator")
        if model in ("35", "15c"):
            page.keyboard.press("2", delay=100)
            page.wait_for_timeout(160)
            press(page, "main canvas", keys[str(KEYS[model][1][1])])
            assert expect_display(page, LITE, KEYS[model][3]) == second
        else:
            assert arithmetic(page, model, "main canvas", LITE, keys, switches, first=False) == second

        if model in ("35", "15c", "41cx"):
            page.locator("#stack-link").click()
            page.locator("main canvas").focus()
            if model == "15c":
                wait_for(page, """() => document.querySelector('canvas').getBoundingClientRect().right
                    <= document.querySelector('#stack').getBoundingClientRect().left + 1""")
                press(page, "main canvas", keys["38"])
            else:
                page.keyboard.press("2", delay=170)
            wait_for(page, r"""row => /^2(?:[._ ]|$)/.test(document.querySelector(
                '#stack-values [data-row="' + row + '"]')?.textContent.trim())""",
                     "SX")
            if model == "41cx":
                alpha = page.locator('#stack dd[data-row="SAlpha"]')
                assert alpha.locator("xpath=preceding-sibling::dd[1]").get_attribute("data-row") == "SLast X"
                for key in ("F5", "a", "F5"):
                    page.keyboard.press(key, delay=160)
                    page.wait_for_timeout(150)
                wait_for(page, """() => document.querySelector('#stack dd[data-row="SAlpha"]')
                    ?.textContent.includes('A')""")
            page.locator("#stack-close").click()
        settings(page)
        open_state(page, state)
        wait_for(page, "() => document.querySelector('#settings-status').textContent === 'State opened.'")
        assert expect_display(page, LITE, KEYS[model][2]) == first
        close_settings(page)
        assert arithmetic(page, model, "main canvas", LITE, keys, switches, first=False) == second
        settings(page)
        saved = download_state(page)
        main.evaluate(MAIN_STATE, {"save": False, "data": list(saved)})
        assert expect_display(main, MAIN, KEYS[model][3]) == second
        close_settings(page)
        main_listing = None
        if model in ("15c", "41cx"):
            main_listing = main.evaluate(MAIN_LISTING, [model, "model: 15c\n01 33\n02 34\n03 43 15\n"])
            assert main_listing
            check_programs(page, main_listing, model, output)

        if model in ("29c", "34c", "97"):
            for target, selector, save in ((page, "main canvas", lite_state), (main, "#face", main_state)):
                expr = LITE if target == page else MAIN
                if model != "97":
                    enter_program(target, selector, model, keys, switches, save)
                press(target, selector, switches["0 0"])
                assert state_switch(save(target), 0) == "1"
                drag_power(target, selector, switches, on=False)
                assert not shown(target, expr)
                assert state_switch(save(target), 0) == "0"
                drag_power(target, selector, switches, on=True)
                assert state_switch(save(target), 0) == "1"
                if model == "97":
                    enter_program(target, selector, model, keys, switches, save)
            main_listing = main.evaluate(MAIN_LISTING, [model, ""])
            page.locator("#programs-link").click()
            assert re.search(r"(?m)^0?01[ \t]+0?2[ \t]+2[ \t]*\n0?02[ \t]+0?3[ \t]+3[ \t]*"
                             r"\n0?03[ \t]+(?:-?\d+[ \t]+)?\+", main_listing), main_listing
            assert page.locator("#program-text").input_value() == main_listing
            page.locator("#program-close").click()

        recorded = check_hp97(page, main, keys, switches, output) if model == "97" else None
        if spec.get("watch"):
            check_watch(page, "main canvas", LITE, lite_state)
            check_watch(main, "#face", MAIN, main_state)


        if model == "10":
            press(page, "main canvas", keys["52"])
            press(page, "main canvas", keys["54"])
            wait_for(page, "() => engine._lite_paper_lines() > 0")
            before = page.locator("main canvas").screenshot()
            settings(page)
            page.locator("#print-color").select_option("black")
            close_settings(page)
            assert before != page.locator("main canvas").screenshot()

        module_state = None
        if model == "41cx":
            check_clock_visibility(page)
            wait_for(page, "() => audio?.state === 'running'")
            events = page.evaluate("engine._lite_audio_events()")
            page.locator("main canvas").focus()
            for key in ("k", "F5", "b", "e", "e", "p", "F5"):
                page.keyboard.press(key, delay=180)
                page.wait_for_timeout(150)
            try:
                wait_for(page, "before => engine._lite_audio_events() > before", events, timeout=4)
            except AssertionError as error:
                raise AssertionError("HP-41CX beep was not dispatched. LCD: " + shown(page, LITE)) from error
            settings(page)
            page.locator("#allow-beep").uncheck()
            assert page.evaluate("""() => new Int16Array(engine.HEAPU8.buffer,
                engine._lite_audio(44100), 1024).every(x => x === 0)""")
            close_settings(page)
            open_modules(page)
            page.locator("#plug").click()
            wait_for(page, "() => document.querySelector('#ports').textContent.includes('Extended Memory')")
            page.locator("#module-choice").select_option("ADVANTAGE.MOD")
            page.locator("#plug").click()
            wait_for(page, "() => document.querySelector('#ports').textContent.includes('Advantage')")
            close_modules(page)
            settings(page)
            bundled_state = download_state(page)
            restore_main_modules(main, bundled_state)
            close_settings(page)
            open_modules(page)
            page.locator("#module-choice").select_option("file")
            choose_install(page, page.locator("#plug"), ROOT / "roms/41-modules/AECROM-II.mod")
            wait_for(page, "() => document.querySelector('#ports').textContent.includes('AECROM-II')")
            close_modules(page)
            settings(page)
            module_state = download_state(page)
            close_settings(page)

        check_views(page, model, output, "desktop", dimension)
        page.locator("#keyboard").click()
        settings(page)
        has_compact = page.locator("#compact-row").is_visible()
        if has_compact:
            page.locator("#compact").check()
        has_magnify = page.locator("#magnify-row").is_visible()
        assert has_magnify == (not spec.get("hp75"))
        if has_magnify:
            page.locator("#magnify").check()
        set_speed(page, 3)
        page.locator("#mapping").select_option("1")
        close_settings(page)
        page.locator("#collapse-header").click()
        wait_for(page, """() => {
            const saved = JSON.parse(localStorage.getItem(storageKey));
            return saved?.collapsed && saved.speed === '8';
        }""")
        final = shown(page, LITE)
        clean_offline(requests, errors, file)
        context.close()

        context = playwright.chromium.launch_persistent_context(profile, **options)
        page, requests, errors = offline(context, file)
        assert page.locator("#expand-header").is_visible()
        assert page.evaluate("sessionUsed")
        if spec.get("watch"):
            check_watch(page, "main canvas", LITE, lite_state)
        else:
            assert shown(page, LITE) == final, (shown(page, LITE), final)
        page.locator("#expand-header").click()
        assert page.locator("#keyboard").get_attribute("aria-pressed") == "true"
        settings(page)
        assert page.locator("#compact").is_checked() == has_compact
        assert page.locator("#magnify").is_checked() == has_magnify
        assert page.locator("#speed-value").inner_text() == "8×"
        assert page.locator("#mapping").input_value() == "1"
        if model == "41cx":
            assert not page.locator("#allow-beep").is_checked()
            close_settings(page)
            open_modules(page)
            assert "Advantage" in page.locator("#ports").inner_text()
            close_modules(page)
            settings(page)
        if spec.get("printer"):
            assert page.evaluate("engine._lite_paper_lines()") > 0
        if model == "10":
            assert page.locator("#print-color").input_value() == "black"
        if recorded:
            close_settings(page)
            open_cards(page)
            assert card_words(download_card(page)) == recorded
            close_cards(page)
            settings(page)
        page.locator("#reset").click()
        page.locator("#confirm-action").click()
        wait_for(page, "() => !localStorage.getItem(storageKey)")
        assert not page.locator("#compact").is_checked()
        assert not page.locator("#magnify").is_checked()
        assert page.locator("#speed-value").inner_text() == "1× real time"
        assert page.locator("#mapping").input_value() == "0"
        if model == "41cx":
            assert page.locator("#ports").inner_text().count("Empty") == 4
            open_state(page, bundled_state)
            wait_for(page, "() => document.querySelector('#ports').textContent.includes('Advantage')")
            open_state(page, module_state)
            page.locator("#missing").wait_for()
            capture(page, output, model, "desktop", "missing-module")
            page.locator("#missing").get_by_role("button", name="Cancel", exact=True).click()
            assert page.locator("#ports").inner_text().count("Empty") == 2
            open_state(page, module_state)
            page.locator("#missing").wait_for()
            choose_install(page, page.locator("#missing").get_by_role("button", name="Choose .MOD File"),
                           ROOT / "roms/41-modules/AECROM-II.mod")
            replace_state(page)
            wait_for(page, "() => document.querySelector('#ports').textContent.includes('AECROM-II')")
            close_settings(page)
            open_modules(page)
            page.locator("#ports button").last.click()
            capture(page, output, model, "desktop", "unplug-module")
            page.locator("#confirm-action").click()
            wait_for(page, "() => !document.querySelector('#ports').textContent.includes('AECROM-II')")
            page.locator("#module-choice").select_option("SMATH44_4x4.MOD")
            page.locator("#plug").click()
            assert "Library 4" in page.locator("#confirm-text").inner_text()
            page.locator("#confirm-action").click()
            wait_for(page, """() => ["SandMath", "Library 4"].every(name =>
                document.querySelector('#ports').textContent.includes(name))""")
        if spec.get("watch"):
            close_settings(page)
            page.locator("main canvas").focus()
            wait_for(page, "() => audio?.state === 'running'")
            events = page.evaluate("engine._lite_audio_events()")
            for key in ("c", "t", "+", ";", ";", "3", "^", "a"):
                page.keyboard.press(key, delay=100)
                page.wait_for_timeout(200)
            wait_for(page, "before => engine._lite_audio_events() > before", events)
        clean_offline(requests, errors, file)
        context.close()

    phone = browser.new_context(viewport=PHONE, has_touch=True, is_mobile=True, offline=True)
    page, requests, errors = offline(phone, file)
    assert arithmetic(page, model, "main canvas", LITE, keys, switches, touch=True) == first
    if model == "15c":
        page.evaluate("() => { window.buzz = []; navigator.vibrate = ms => buzz.push(ms); }")
        press(page, "main canvas", (.01, .01), touch=True)
        assert page.evaluate("buzz") == []
        press(page, "main canvas", keys["41"], touch=True)
        assert page.evaluate("buzz") == [8]
        assert page.locator("main canvas").evaluate(
            "e => getComputedStyle(e).webkitTapHighlightColor") == "rgba(0, 0, 0, 0)"
        press(page, "main canvas", keys["41"])
        assert page.evaluate("buzz") == [8]
    check_views(page, model, output, "phone", dimension)
    if model == "97":
        press(page, "main canvas", keys["-14"], touch=True)
        wait_for(page, "() => engine._lite_paper_lines() > 0")
        capture(page, output, model, "phone", "paper")
    if module_state:
        settings(page)
        open_state(page, module_state)
        page.locator("#missing").wait_for()
        capture(page, output, model, "phone", "missing-module")
        page.locator("#missing").get_by_role("button", name="Cancel", exact=True).click()
        close_settings(page)
        open_modules(page)
        page.locator("#module-choice").select_option("ADVT_1.MOD")
        page.locator("#port").select_option("4")
        page.locator("#plug").click()
        assert "2 consecutive ports" in page.locator("#modules-status").inner_text()
        page.locator("#port").select_option("1")
        page.locator("#plug").click()
        wait_for(page, """() => document.querySelector('#ports').textContent.includes('Used by port 1')""")
        page.locator("#ports button").first.click()
        page.locator("#confirm-action").click()
        wait_for(page, """() => !document.querySelector('#ports').textContent.includes('Used by port 1')""")
        page.locator("#module-choice").select_option("EXT-MEM.MOD")
        page.locator("#plug").click()
        wait_for(page, "() => document.querySelector('#ports').textContent.includes('Extended Memory')")
        page.locator("#ports button").first.click()
        capture(page, output, model, "phone", "unplug-module")
        page.locator("#confirm").get_by_role("button", name="Cancel", exact=True).click()
    clean_offline(requests, errors, file)
    phone.close()
    main.close()
    return {"rear_pixel_comparisons": rear_pixel_comparisons, "arithmetic": [first, second], "rom_words_compared": words,
            "state_bytes": len(saved), "paper": spec.get("printer", False),
            "card_roundtrip": bool(recorded), "watch_clock_and_alarm": spec.get("watch", False),
            "power_and_program_switches": model in ("29c", "34c", "97"),
            "program_text_from_main": bool(main_listing), "modules_and_beep_preference": model == "41cx",
            "phone_touch": True, "network_requests": 0}


def hp75_type(page, face, value):
    lcd = LITE if face == "main canvas" else MAIN
    page.locator(face).focus()

    def keypress(key):
        page.keyboard.press(key, delay=55)
        if lcd == LITE:
            page.evaluate("engine._lite_tick(0.1)")

    if shown(page, lcd) != ">":
        keypress("Escape")
        expect_display(page, lcd, r">")
    # The prompt can appear before ROM command cleanup is complete.
    if lcd == LITE:
        page.evaluate("engine._lite_tick(0.1); engine._lite_tick(0.1); engine._lite_tick(0.1)")
    page.wait_for_timeout(200)
    prefix = ">"
    for key in value.removesuffix("\n"):
        keypress(key)
        prefix += key
        # The HP-75 has a small keyboard FIFO. Let the ROM echo the
        # character before sending the next one on a busy Chromium host.
        expect_display(page, lcd, re.escape(prefix.rstrip()))
    if value.endswith("\n"):
        keypress("Enter")


def run_hp75(browser, playwright, base, file, reference, output, model):
    check_assets(file, reference, model)
    main = browser.new_page(viewport=DESKTOP)
    main.goto(base + "/#75c")
    wait_for(main, "nonpareilTest.currentModel === '75c'", timeout=20)
    expect_display(main, MAIN, r">")
    hp75_type(main, "#face", "DISP 3+4\n")
    expect_display(main, MAIN, r"7")
    main.close()

    def import_file(page, name, data):
        page.locator("#hp75-file").set_input_files(
            {"name": name, "mimeType": "application/octet-stream", "buffer": data})
        page.locator("#hp75-checklist").wait_for()
        page.locator("#hp75-load").click()
        wait_for(page, "() => document.querySelector('#hp75-checklist').hidden")

    def download_file(page, button):
        with page.expect_download() as event:
            button.click()
        return Path(event.value.path()).read_bytes()

    with tempfile.TemporaryDirectory(prefix="profile-", dir=output) as profile:
        options = dict(headless=True, offline=True, viewport=DESKTOP, accept_downloads=True)
        context = playwright.chromium.launch_persistent_context(profile, **options)
        page, requests, errors = offline(context, file)
        expect_display(page, LITE, r">")
        hp75_type(page, "main canvas", "DISP 3+4\n")
        expect_display(page, LITE, r"7")
        capture(page, output, model, "desktop", "calculator")
        page.locator("#about-link").click()
        about = page.locator("#about")
        assert "This emulator is a single self-contained file." in about.locator(":scope > p").last.inner_text()
        about.get_by_text("HP-75 LEX file provenance", exact=True).wait_for()
        about.get_by_role("button", name="Close").click()
        page.locator("#hp75-link").click()
        # The list stays open across an edit made on the calculator.
        page.locator("#hp75-file").set_input_files(
            {"name": "HELLO.txt", "mimeType": "text/plain", "buffer": b"10 DISP 1\n20 END\n"})
        page.locator("#hp75-checklist").wait_for()
        page.locator("#hp75-close").click()
        for line in ("EDIT 'HELLO'", "10 DISP 12345", "20 END"):
            hp75_type(page, "main canvas", line + "\n")
            page.wait_for_timeout(500)  # EDIT shows the directory entry until ATTN.
        hp75_type(page, "main canvas", "")
        page.locator("#hp75-link").click()
        page.locator("#hp75-load").click()
        assert page.locator("#confirm").is_visible(), "No question before replacing HELLO"
        assert page.locator("#confirm-text").inner_text() == "HELLO"
        page.locator("#confirm").get_by_role("button", name="Cancel").click()
        page.locator("#hp75-import-cancel").click()
        page.locator("#hp75-close").click()
        hp75_type(page, "main canvas", "RUN 'HELLO'\n")
        expect_display(page, LITE, r"12345")
        hp75_type(page, "main canvas", "PURGE 'HELLO'\n")
        expect_display(page, LITE, r">")
        page.locator("#hp75-link").click()
        import_file(page, "HELLO.txt", b'10 DISP "HELLO LITE"\n20 END\n')
        resident = page.locator("#hp75-resident")
        resident.select_option(label="HELLO (BASIC)")
        raw = download_file(page, page.locator("#hp75-export"))
        assert raw[5:6] == b"B" and raw[10:18].rstrip() == b"HELLO"
        page.locator("#hp75-close").click()
        hp75_type(page, "main canvas", "RUN 'HELLO'\n")
        expect_display(page, LITE, r"HELLO LITE")
        hp75_type(page, "main canvas", "PURGE 'HELLO'\n")
        expect_display(page, LITE, r">")
        page.locator("#hp75-link").click()
        import_file(page, "HELLO.75", raw)

        page.locator("#hp75-library-open").click()
        books, programs = page.locator("#hp75-books"), page.locator("#hp75-programs")
        wait_for(page, "() => document.querySelector('#hp75-books').options.length === 15")
        books.select_option(index=0)
        capture(page, output, model, "desktop", "program-library")
        page.locator("#hp75-library-load").click()
        wait_for(page, "() => Array.from(document.querySelector('#hp75-resident').options).length >= 2")
        for name in ("HPILCMDS", "MCOPY", "INSTALL"):
            books.select_option(label="HP-75 I/O Utilities" if name == "HPILCMDS" else "HP-75 Mass Media Duplication/Privacy")
            programs.select_option(label=next(label for label in programs.locator("option").all_text_contents()
                                              if label.endswith("(" + name + ")")))
            page.locator("#hp75-library-load").click()
            wait_for(page, """name => [...document.querySelector('#hp75-resident').options]
                     .some(option => option.textContent.startsWith(name + ' '))""", name)
        page.locator("#hp75-library-close").click()

        panel = page.locator("#hp75")
        panel.get_by_text("HDRIVE", exact=True).click()
        drives = page.locator("#hp75-drives fieldset")
        for drive in (drives.nth(0), drives.nth(1)):
            drive.get_by_role("button", name="Create").click()
            assert drive.get_by_role("button", name="Download").is_enabled()
        panel.get_by_text("DOSLINK", exact=True).click()
        page.locator("#hp75-dos-file").set_input_files(
            {"name": "input.txt", "mimeType": "text/plain", "buffer": b"FROM HOST\r\n"})
        page.get_by_text("input.txt", exact=True).wait_for()
        panel.get_by_text("ROM and memory ports", exact=True).click()
        page.locator("#hp75-port-1").select_option("IOROM.BIN")
        page.locator("#hp75-ram").select_option("1")
        page.locator("#hp75-pod").select_option("32")
        assert not page.locator("#hp75-status").inner_text()
        panel.evaluate("el => el.scrollTop = 0")
        capture(page, output, model, "desktop", "files-and-ports")
        page.locator("#hp75-close").click()
        hp75_type(page, "main canvas", "ASSIGN IO ':D1,:D2,:DL'\n")
        expect_display(page, LITE, r">")
        hp75_type(page, "main canvas", "COPY 'HELLO' TO 'HELLO:D1'\n")
        expect_display(page, LITE, r">")
        hp75_type(page, "main canvas", "COPY 'HELLO:D1' TO 'HELLO:D2'\n")
        expect_display(page, LITE, r">")
        hp75_type(page, "main canvas", "PRINTER IS ':DL'\n")
        expect_display(page, LITE, r">")
        hp75_type(page, "main canvas", 'PRINT "TO HOST"\n')
        wait_for(page, "() => engine.FS.analyzePath('/hp75-dos-output').exists")
        hp75_type(page, "main canvas", "PRINTER IS *\n")
        expect_display(page, LITE, r">")
        hp75_type(page, "main canvas", "ENTER ':DL' ; A$\n")
        expect_display(page, LITE, r">")
        hp75_type(page, "main canvas", "DISP A$\n")
        expect_display(page, LITE, r"FROM HOST")
        page.locator("#hp75-link").click()
        assert download_file(page, page.locator("#hp75-dos-output")) == b"TO HOST\r\n"
        image = download_file(page, drives.nth(1).get_by_role("button", name="Download"))
        assert image[:2] == b"\x80\x00" and b"HELLO" in image
        page.locator("#hp75-close").click()
        settings(page)
        saved = download_state(page)
        assert XML.fromstring(saved).get("ncd", "").endswith("/75c.ncd")
        close_settings(page)
        page.wait_for_timeout(900)
        clean_offline(requests, errors, file)
        context.close()

        context = playwright.chromium.launch_persistent_context(profile, **options)
        page, requests, errors = offline(context, file)
        page.locator("#hp75-link").click()
        assert "HELLO (BASIC)" in page.locator("#hp75-resident option").all_text_contents()
        page.locator("#hp75").get_by_text("HDRIVE", exact=True).click()
        assert download_file(page, page.locator("#hp75-drives fieldset").nth(1)
                             .get_by_role("button", name="Download")) == image
        page.locator("#hp75-close").click()
        hp75_type(page, "main canvas", "COPY 'HELLO:D2' TO 'CHECK'\n")
        expect_display(page, LITE, r">")
        hp75_type(page, "main canvas", "RUN 'CHECK'\n")
        expect_display(page, LITE, r"HELLO LITE")
        clean_offline(requests, errors, file)
        context.close()

    phone = browser.new_context(offline=True, viewport=PHONE, is_mobile=True, has_touch=True)
    page, requests, errors = offline(phone, file)
    expect_display(page, LITE, r">")
    capture(page, output, model, "phone", "calculator")
    page.locator("#hp75-link").tap()
    assert page.locator("#hp75").evaluate("el => el.scrollWidth <= el.clientWidth + 1")
    capture(page, output, model, "phone", "files-and-ports")
    clean_offline(requests, errors, file)
    phone.close()
    return {"native_lcd": "7", "basic_and_raw_import": True, "lex_files": 3,
            "lif_read_write_and_restore": True, "doslink_input_and_output": True,
            "state_bytes": len(saved), "network_requests": 0}


def check_index(browser, files, models):
    context = browser.new_context(offline=True, viewport=PHONE, is_mobile=True)
    page = context.new_page()
    index = (files / "index.html").as_uri()
    page.goto(index)
    links = page.get_by_role("link")
    destinations = set(links.evaluate_all("links => links.map(link => link.getAttribute('href'))"))
    assert {f"{model}.html" for model in models} <= destinations
    assert all((files / name).is_file() for name in destinations)
    assert page.evaluate("document.documentElement.scrollWidth <= innerWidth")
    links.first.click()
    wait_for(page, "document.body.dataset.ready === 'true'")
    assert page.url.startswith(files.as_uri())
    context.close()


def check_storage(browser, files):
    context = browser.new_context(offline=True)
    a, _, _ = offline(context, files / "35.html")
    b, _, _ = offline(context, files / "15c.html")
    for page in (a, b):
        page.locator("#collapse-header").click()
        wait_for(page, "() => Boolean(localStorage.getItem(storageKey))")
    keys = b.evaluate("Object.keys(localStorage)")
    assert len(keys) == 2 and "35:stock" in keys[0] + keys[1] and "15c:stock" in keys[0] + keys[1]
    context.close()

    context = browser.new_context(offline=True)
    context.add_init_script("""Storage.prototype.setItem = () => {
      throw new DOMException("Storage is disabled", "QuotaExceededError");
    };""")
    a, requests, errors = offline(context, files / "35.html")
    a.locator("#collapse-header").click()
    wait_for(a, "() => document.querySelector('#status').textContent.includes('could not save')")
    a.locator("#expand-header").click()
    settings(a)
    assert download_state(a).startswith(b"<?xml")
    clean_offline(requests, errors, files / "35.html")
    context.close()
    return {"separate_keys": len(keys), "storage_refusal_download": True}


class QuietServer(http.server.SimpleHTTPRequestHandler):
    def log_message(self, format, *args):
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--files", type=Path, required=True)
    parser.add_argument("--reference", type=Path, required=True)
    parser.add_argument("--runtime", type=Path)
    parser.add_argument("--models", nargs="+", choices=MODELS, default=list(MODELS))
    args = parser.parse_args()
    files, reference = args.files.resolve(), args.reference.resolve()
    if args.runtime and args.runtime.resolve() != reference:
        for name in ("nonpareil_js.wasm", "nonpareil_js.js", "SHA256SUMS", "app.js",
                     "index.html", "style.css", "version.js", "HPprinter.ttf", "favicon.ico"):
            shutil.copyfile(args.runtime / name, reference / name)
    handler = functools.partial(QuietServer, directory=str(reference))
    with http.server.ThreadingHTTPServer(("127.0.0.1", 0), handler) as server, sync_playwright() as p:
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        try:
            browser = p.chromium.launch(headless=True)
            report = {"chromium": browser.version}
            for model in args.models:
                print("Replaying " + MODELS[model]["title"], flush=True)
                replay = run_hp75 if model == "75c" else run_model if model in KEYS else replay_family
                report[model] = replay(browser, p, f"http://127.0.0.1:{server.server_port}",
                                          files / f"{model}.html", reference, files, model)
                (files / "replay.json").write_text(json.dumps(report, indent=2) + "\n")
            check_index(browser, files, args.models)
            report["offline_index"] = True
            if {"35", "15c"}.issubset(args.models):
                report["storage"] = check_storage(browser, files)
            browser.close()
        finally:
            server.shutdown()
            thread.join()
    (files / "replay.json").write_text(json.dumps(report, indent=2) + "\n")


if __name__ == "__main__":
    main()
