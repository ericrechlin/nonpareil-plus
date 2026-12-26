#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Tapping a slide switch's printed position names in the browser (204).

The HP-34C is the own example: instead of the tiny PRGM/RUN slider, a tap
on the printed RUN selects RUN (and PRGM selects PRGM) through the real web
pointer path (npw_pointer_id -> np_pointer_id -> the label's tap target).
The knob itself keeps its click-to-cycle, and a tap on a neighbouring key
still presses the key.

    python3 tools/test_web_switch_labels.py [--model 34c] [--url http://127.0.0.1:8765]

Needs build/wasm (cmake --build build/wasm) and build/wasm/calculators
(tools/prepare_models.py --output build/wasm/calculators --models 34c).
Runs Chromium headless through Playwright.
"""
import argparse
import re
import socket
import subprocess
import sys
import time
from pathlib import Path
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
from web_test_support import fetch as fetch_bytes  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build' / 'wasm'
PASSES, FAILURES = [], []


def check(name, ok, detail=''):
    (PASSES if ok else FAILURES).append((name, detail))
    print(('  PASS ' if ok else ' FAIL ') + name + ('' if ok else ': ' + str(detail)))


def fetch(url):
    return fetch_bytes(url).decode('latin-1')


def parse_face(text):
    """Design size, aspect limits, switch boxes, label rects by position and
    the OFF/ON printed names' anchors (a test taps the printed OFF)."""
    geom = dict(w=0.0, h=0.0, amin=0.45, amax=2.2)
    switches, labels, texts = {}, {}, {}
    for line in text.splitlines():
        t = line.split()
        if not t:
            continue
        if t[0] == 'switch':
            switches[int(t[1])] = tuple(float(v) for v in t[2:6]) + (int(t[6]),)
        elif t[0] == 'switchlabel':
            labels[(int(t[1]), int(t[2]))] = tuple(float(v) for v in t[3:7])
        elif t[0] == 'size':
            geom['w'], geom['h'] = float(t[1]), float(t[2])
        elif t[0] == 'aspect':
            # "aspect free" (native/face.c): unrestricted stretching.
            geom['amin'], geom['amax'] = (0.0, float('inf')) if t[1:] == ['free'] else (float(t[1]), float(t[2]))
        elif t[0] == 'text' and t[-1] in ('"OFF"', '"ON"'):
            texts[t[-1][1:-1]] = (float(t[1]), float(t[2]))
    return geom, switches, labels, texts


def canvas_point(box, geom, x, y, w=0.0, h=0.0):
    """The canvas pixel at the centre of design box (x, y, w, h), laid out as
    native/face.c np_face_resolve lays the face out."""
    sx, sy = box['width'] / geom['w'], box['height'] / geom['h']
    if sx / sy > geom['amax']:
        sx = sy * geom['amax']
    elif sx / sy < geom['amin']:
        sy = sx / geom['amin']
    ox, oy = (box['width'] - geom['w'] * sx) / 2, (box['height'] - geom['h'] * sy) / 2
    return box['x'] + ox + (x + w / 2) * sx, box['y'] + oy + (y + h / 2) * sy


def display(page):
    return page.evaluate('window.nonpareilTest.module().UTF8ToString('
                         'window.nonpareilTest.module()._npw_display_text())')


def run(browser, base, model):
    folder = f'{base}/faceplates/{model}-adaptive'
    kml = fetch(f'{folder}/{model}.kml')
    names = re.findall(r'face\s+"([^"]+)"', kml)
    geom, switches, labels, texts = parse_face(fetch(f'{folder}/{names[0]}'))
    context = browser.new_context(viewport={'width': 900, 'height': 1200}, device_scale_factor=1)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    if page.evaluate('window.nonpareilTest.currentModel') != model:
        page.select_option('#model-select', model)
        page.wait_for_function('m => window.nonpareilTest.currentModel === m', arg=model, timeout=90000)
    if page.evaluate('window.nonpareilTest.currentSkin') != 'adaptive':
        page.select_option('#skin-select', 'adaptive')
    page.wait_for_function('window.nonpareilTest.currentSkin === "adaptive"', timeout=30000)
    page.wait_for_timeout(600)

    def tap(x, y, w, h):
        cx, cy = canvas_point(page.locator('#face').bounding_box(), geom, x, y, w, h)
        page.mouse.click(cx, cy)
        page.wait_for_timeout(350)

    # The 34C: switch 1 is PRGM (0) / RUN (1), default RUN; the display is
    # blank in PRGM and shows 0.00 in RUN, which is how a tap's effect shows.
    check('labels-declared', labels.get((1, 0)) and labels.get((1, 1)), sorted(labels))
    page.wait_for_timeout(1200)
    check('boots-showing-a-display', display(page).strip() != '', repr(display(page)))
    tap(*labels[(1, 0)])                       # the printed PRGM
    check('tap-prgm-enters-prgm', '.' not in display(page), repr(display(page)))
    tap(*labels[(1, 1)])                       # the printed RUN (the example)
    check('tap-run-returns-to-run', '.' in display(page), repr(display(page)))
    # The power switches must still be slid: tapping the printed OFF leaves the power on
    # (some faces still list a target for it; the page refuses it).
    check('off-text-found', 'OFF' in texts, sorted(texts))
    if 'OFF' in texts:
        x, y = texts['OFF']
        tap(x - 2, y, 0, 0)                    # the printed OFF itself
        check('tap-off-leaves-power-on', display(page).strip() != '', repr(display(page)))
    # The knob itself still cycles (RUN -> PRGM).
    tap(*switches[1][:4])
    check('knob-click-still-cycles', '.' not in display(page), repr(display(page)))
    # A neighbouring key still works: back to RUN, a digit keys in.
    tap(*labels[(1, 1)])
    digit = None
    for line in fetch(f'{folder}/{names[0]}').splitlines():
        t = line.split()
        if t and t[0] == 'key' and t[1] == '63':     # the 34C's "2"
            digit = tuple(float(v) for v in t[2:6])
    check('digit-key-found', digit is not None)
    if digit:
        tap(*digit)
        check('key-press-reaches-calculator', display(page).strip().startswith('2'),
              repr(display(page)))
    check('no-page-errors', not errors, errors[:3])
    context.close()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--model', default='34c')
    ap.add_argument('--url', default='')
    args = ap.parse_args()
    server, base = None, args.url
    if not base:
        with socket.socket() as s:
            s.bind(('127.0.0.1', 0))
            port = s.getsockname()[1]
        base = f'http://127.0.0.1:{port}'
        server = subprocess.Popen([sys.executable, '-m', 'http.server', str(port), '--bind',
                                   '127.0.0.1', '--directory', str(BUILD)],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        time.sleep(0.8)
    try:
        from playwright.sync_api import sync_playwright
        with sync_playwright() as playwright:
            exe = sorted((Path.home() / '.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
            browser = playwright.chromium.launch(executable_path=str(exe))
            run(browser, base, args.model)
            browser.close()
    finally:
        if server:
            server.terminate()
    print(f'{args.model}: {len(PASSES)} passed, {len(FAILURES)} failed')
    return 1 if FAILURES else 0


if __name__ == '__main__':
    sys.exit(main())
