#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Real canvas entry and independently read integer state on stock/extended 16C."""
import argparse
import hashlib
import json
from pathlib import Path
import sys
from playwright.sync_api import sync_playwright

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import test_web as shared

parser = argparse.ArgumentParser()
parser.add_argument("--url", default="http://127.0.0.1:8774")
parser.add_argument("--output", type=Path, required=True)
args = parser.parse_args()
args.output.mkdir(parents=True, exist_ok=True)
rows = []
with sync_playwright() as p:
    executable = sorted((Path.home()/".cache/ms-playwright").glob("chromium-*/chrome-linux*/chrome"))[-1]
    browser = p.chromium.launch(executable_path=str(executable))
    for model in ("16c", "16c-extended"):
        context = browser.new_context(viewport={"width":1500,"height":1200})
        page = context.new_page()
        errors = []
        page.on("pageerror", lambda error: errors.append(str(error)))
        page.goto(args.url)
        page.wait_for_function("window.nonpareilTest && window.nonpareilTest.currentModel", timeout=90000)
        shared.install_helpers(page)
        page.select_option("#zoom", "1")
        page.select_option("#model-select", model)
        page.wait_for_function("m=>window.nonpareilTest.currentModel===m", arg=model)
        page.select_option("#speed", "1")
        page.wait_for_timeout(900)
        def button(number):
            x,y = shared.button_center(args.url, model, number)
            face = page.locator("#face")
            face.scroll_into_view_if_needed()
            box = face.bounding_box()
            w,h = face.evaluate("c=>[c.width,c.height]")
            page.mouse.move(box["x"]+x*box["width"]/w, box["y"]+y*box["height"]/h)
            page.mouse.down(); page.wait_for_timeout(90)
            page.mouse.up(); page.wait_for_timeout(220)
        def expect(want):
            got = page.evaluate("window.__np.display()").strip()
            assert got == want, (model, got, want)
        def y_is(value):
            # Read-only raw register bridge: no PC/register writes or direct key injection.
            got = page.evaluate("window.__np.text('mem_read_register', 0)")
            assert int(got,16) == value, (model,got,value)
        if not page.evaluate("window.__np.display()").strip(): button(41)
        button(35); expect("0 h")
        button(24); expect("0 d")
        for trial in range(6):
            button(43); button(35); expect("0 d")
            for key,want in ((37,"1 d"),(38,"12 d"),(39,"123 d")):
                button(key); expect(want)
            button(36); y_is(123)
            button(43); button(35)
            for key in (38,36): button(key)
            y_is(2)
            button(39); button(40); expect("5 d")
            button(36); y_is(5)
            rows.append({"model":model,"trial":trial,"entry":123,"sum":5,"passed":True})
            print("PASS",model,trial,"123 and 2 ENTER 3 +; integer Y=123/2/5",flush=True)
        page.screenshot(path=str(args.output/(model+".png")))
        assert not errors, errors
        context.close()
    browser.close()
hashes = {path:hashlib.sha256(shared.fetch(args.url+"/"+path)).hexdigest() for path in
          ("nonpareil_js.wasm","nonpareil_js.js","app.js",
           "calculators/16c/16c.ncd","calculators/16c-extended/16c-extended.ncd")}
(args.output/"results.json").write_text(json.dumps({"rows":rows,"served_sha256":hashes},indent=2)+"\n")
