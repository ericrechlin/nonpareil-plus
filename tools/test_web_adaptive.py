#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Adaptive Voyager faces in the browser (milestone 4 for the 15C).

The face is rendered by the core at the canvas's device-pixel size (no CSS
scaling); the canvas must equal the native np_render frames (np-face-test renders them
at test time; the page's transparent rounded-corner pixels are left out of both) at the six PoC
sizes, the corner handle
stretches it freely, pointer mapping is the identity, and the stock skin
keeps its CSS path.

    python3 tools/test_web_adaptive.py [--model 15c] [--url http://127.0.0.1:8765]
"""
import argparse
import hashlib
import re
import socket
import subprocess
import sys
import tempfile
import time
import urllib.request
from pathlib import Path
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build' / 'wasm'
# Display patterns after 2 ENTER 3 + and then 3 + (FIX 4; the 12C FIX 2; the
# 16C HEX integers).
SHOWN = {'10c': (r'5\.0000', r'8\.0000'), '11c': (r'5\.0000', r'8\.0000'),
         '12c': (r'5\.00', r'8\.00'), '15c': (r'5\.0000', r'8\.0000'), '16c': (r'5 h', r'8 h'),
         '65': (r'5\.00', r'8\.00'), '67': (r'5\.00', r'8\.00'), '10': (r'5\.00', r'8\.00'),
         **{m: (r'5\.0000', r'8\.0000') for m in ('41c', '41cv', '41cx')},
         **{m: (r'5\.00', r'8\.00') for m in ('31e', '32e', '33e', '33c', '34c', '37e', '38e', '38c')},
         '01': (r'^\s*5\.\s*$', r'^\s*8\.\s*$')}
# Keys per model: count, ON (None: the face's OFF/ON switch, on by default),
# CLEAR 2 ENTER 3 +, and 3 +. The Voyagers by default; the adaptive HP-10,
# HP-65 and HP-67 have their own (the HP-10 adds: CE 2 += 3 +=).
VOYAGER = dict(count=39, on=41, five=[35, 38, 36, 39, 40], eight=[39, 40], steady=None)
# Switched on by default: the native frames (tests/test_face_render.py --run)
# show the steady display, which the canvas is compared at.
PROFILE = {'10': dict(count=24, on=None, five=[15, 52, 54, 53, 54], eight=[53, 54], steady=r'^\s*0\.00\s*$'),
           '65': dict(count=35, on=None, five=[44, 73, 41, 74, 61], eight=[74, 61], steady=r'^\s*0\.00\s*$'),
           '67': dict(count=35, on=None, five=[44, 73, 41, 74, 61], eight=[74, 61], steady=r'^\s*0\.00\s*$'),
           # The HP-41s start on with MEMORY LOST; ← clears it (FIX 4).
           **{m: dict(count=39, on=None, five=[44, 73, 41, 74, 61], eight=[74, 61], steady=r'^\s*MEMORY LOST\s*$')
              for m in ('41c', '41cv', '41cx')},
           # The Spice series (CLx 2 ENTER 3 +; FIX 4 or FIX 2 at power-on).
           **{m: dict(count=30, on=None, five=[34, 63, 31, 64, 51], eight=[64, 51], steady=r'^\s*0\.00(00)?\s*$')
              for m in ('31e', '32e', '33e', '33c', '34c', '37e', '38e', '38c')},
           # The HP-01 is algebraic and always on: C 2 + 3 + shows 5., then 3 + 8.
           '01': dict(count=28, on=None, five=[57, 12, 31, 11, 31], eight=[11, 31], steady=r'^\s*0\.\s*$')}
STOCK_SIZE = {**{m: (270, 496) for m in ('41c', '41cv', '41cx')},
              **{m: (290, 550) for m in ('31e', '32e', '33e', '33c', '34c', '37e', '38e', '38c')},
              '01': (466, 430), '65': (340, 667), '67': (324, 609)}
FACE = dict(w=558, h=350, amin=0.45, amax=2.2)      # the face's design size and aspect limits
# Extended-memory variants use their parent's face (and so its frames).
PARENT = {'15c-192': '15c', '16c-extended': '16c'}
MODEL, FIVE, EIGHT = '15c', '', ''
PASSES, FAILURES = [], []


def check(name, ok, detail=''):
    (PASSES if ok else FAILURES).append((name, detail))
    print(('  PASS ' if ok else '  FAIL ') + name + ('' if ok else ': ' + str(detail)))


CANVAS_SHA = """async () => {
  const c = document.getElementById('face');
  const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  const bgra = new Uint8Array(d.length);
  const clear = [];   /* the page keeps the rounded corners transparent: those pixels are left out */
  for (let i = 0; i < d.length; i += 4) {   /* core words 0xAARRGGBB, little-endian */
    if (d[i + 3] !== 255) { clear.push(i / 4); continue; }
    bgra[i] = d[i + 2]; bgra[i + 1] = d[i + 1]; bgra[i + 2] = d[i]; bgra[i + 3] = d[i + 3];
  }
  const h = new Uint8Array(await crypto.subtle.digest('SHA-256', bgra));
  return {w: c.width, h: c.height, cssW: c.getBoundingClientRect().width,
          cssH: c.getBoundingClientRect().height, clear,
          sha: [...h].map(b => b.toString(16).padStart(2, '0')).join('')};
}"""
FACE_TEST = ROOT / 'build' / 'native-small' / 'np-face-test'


def native_sha(got, run):
    """SHA-256 of the native np_render frame at the canvas's size, with the pixels the page
    shows transparent (its rounded corners, where the native frame is flat) left out the same way."""
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / 'frame.bgra'
        kml = BUILD / 'faceplates' / f'{PARENT.get(MODEL, MODEL)}-adaptive' / f'{PARENT.get(MODEL, MODEL)}.kml'
        subprocess.run([str(FACE_TEST), 'render-one', str(kml), str(got['w']), str(got['h']), str(out)]
                       + (['run'] if run else []), check=True, capture_output=True)
        frame = bytearray(out.read_bytes())
    for i in got['clear']:
        frame[4 * i:4 * i + 4] = bytes(4)
    return hashlib.sha256(frame).hexdigest()


def same_as_native(got, run):
    """The canvas equals the native frame; only a few corner pixels may be left out."""
    return len(got['clear']) <= got['w'] * got['h'] // 1000 and got['sha'] == native_sha(got, run)


def ready(page):
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)


def to_adaptive(page):
    page.wait_for_function('window.nonpareilTest.currentModel', timeout=90000)
    if page.evaluate('window.nonpareilTest.currentModel') != MODEL:
        page.select_option('#model-select', MODEL)
    page.wait_for_function('m => window.nonpareilTest.currentModel === m', arg=MODEL, timeout=90000)
    if page.evaluate('window.nonpareilTest.currentSkin') != 'adaptive':
        page.select_option('#skin-select', 'adaptive')
    page.wait_for_function('window.nonpareilTest.currentSkin === "adaptive"', timeout=30000)
    page.wait_for_timeout(400)


def settle(page, w, h):
    page.wait_for_function('([w, h]) => document.getElementById("face").width === w && '
                           'document.getElementById("face").height === h', arg=[w, h], timeout=10000)
    page.wait_for_timeout(250)   # two animation frames: render and putImageData


def display(page):
    return page.evaluate('window.nonpareilTest.module().UTF8ToString('
                         'window.nonpareilTest.module()._npw_display_text())')


def settled(page, pattern, timeout=8.0):
    deadline, text = time.monotonic() + timeout, ''
    while time.monotonic() < deadline:
        text = display(page)
        if re.search(pattern, text):
            return True, text
        page.wait_for_timeout(150)
    return False, text


def parse_face(text):
    rects, geom = {}, dict(w=558, h=350, amin=0.45, amax=2.2)
    for line in text.splitlines():
        t = line.split()
        if t and t[0] == 'key':
            rects[int(t[1])] = tuple(map(float, t[2:6]))
        elif t and t[0] == 'size':
            geom['w'], geom['h'] = float(t[1]), float(t[2])
        elif t and t[0] == 'aspect' and t[1] == 'free':   # the face stretches on both axes
            geom['amin'], geom['amax'] = 0.0, float('inf')
        elif t and t[0] == 'aspect':
            geom['amin'], geom['amax'] = float(t[1]), float(t[2])
    return rects, geom


def keys(base):
    """Every face the model's KML names, as [(key rects, geometry)]: since 0.16
    one skin holds both faces and the page shows the one that fits its shape."""
    folder = f'{base}/faceplates/{MODEL}-adaptive'
    kml = urllib.request.urlopen(f'{folder}/{PARENT.get(MODEL, MODEL)}.kml', timeout=30).read().decode('latin-1')
    out = [parse_face(urllib.request.urlopen(f'{folder}/{name}', timeout=30).read().decode())
           for name in re.findall(r'face\s+"([^"]+)"', kml)]
    FACE.update(out[0][1])
    return out


def click_keys(page, faces, codes):
    for code in codes:
        box = page.locator('#face').bounding_box()
        # The face for the window's shape: the portrait one when taller than square.
        tall = box['height'] > box['width']
        pick = [f for f in faces if (f[1]['h'] > f[1]['w']) == tall] or faces
        rects, geom = pick[0]
        x, y, w, h = rects[code]
        # As native/face.c np_face_resolve lays the face out: stretched
        # within its aspect limits, letterboxed beyond them.
        sx, sy = box['width'] / geom['w'], box['height'] / geom['h']
        if sx / sy > geom['amax']:
            sx = sy * geom['amax']
        elif sx / sy < geom['amin']:
            sy = sx / geom['amin']
        ox, oy = (box['width'] - geom['w'] * sx) / 2, (box['height'] - geom['h'] * sy) / 2
        page.mouse.click(box['x'] + ox + (x + w / 2) * sx, box['y'] + oy + (y + h / 2) * sy)
        page.wait_for_timeout(260)


def run(browser, base):
    key_rects = keys(base)
    keyset = PROFILE.get(PARENT.get(MODEL, MODEL), VOYAGER)
    W, H = round(FACE['w']), round(FACE['h'])          # the first face's design size
    check('face-keys', all(len(r) == keyset['count'] for r, _ in key_rects), [len(r) for r, _ in key_rects])
    context = browser.new_context(viewport={'width': 2600, 'height': 1700}, device_scale_factor=1)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(base + '/index.html')
    ready(page)
    if page.evaluate('window.nonpareilTest.currentModel') != MODEL:
        page.select_option('#model-select', MODEL)
        page.wait_for_function('m => window.nonpareilTest.currentModel === m', arg=MODEL, timeout=90000)
        page.wait_for_timeout(400)
    options = page.evaluate("[...document.querySelectorAll('#skin-select option')].map(o => [o.value, o.textContent])")
    check('skin-menu-lists-adaptive', any(value == 'adaptive' and label.startswith('Default (Adaptive')
                                        for value, label in options), options)
    to_adaptive(page)
    # Make the 2× check independent of the viewport's Fit default.
    page.select_option('#zoom', '2')
    settle(page, 2 * W, 2 * H)
    first = page.evaluate(CANVAS_SHA)
    check('adaptive-preset-2x-device-pixels', first['w'] == 2 * W and first['h'] == 2 * H and
          abs(first['cssW'] - 2 * W) < 1, first)
    # The six sizes: canvas pixels equal the native np_render frames.
    for size in ['558x350', '1116x700', '2232x1400', '900x350', '558x600', '300x188']:
        w, h = map(int, size.split('x'))
        page.evaluate('([w, h]) => window.nonpareilTest.setFaceSize(w, h)', [w, h])
        settle(page, w, h)
        if keyset['steady']:     # switched on: the steady display the native frames show
            settled(page, keyset['steady'])
        got = page.evaluate(CANVAS_SHA)
        check(f'canvas-{size}-equals-native', same_as_native(got, bool(keyset['steady'])) and
              abs(got['cssW'] - w) < 1 and abs(got['cssH'] - h) < 1,
              f"{got['w']}x{got['h']} css {got['cssW']}x{got['cssH']} {got['sha'][:16]} left out {len(got['clear'])}")
    # A real handle drag stretches freely (no aspect lock) and re-renders.
    page.evaluate('() => window.nonpareilTest.setFaceSize(1116, 700)')
    settle(page, 1116, 700)
    handle = page.locator('#face-resize').bounding_box()
    hx, hy = handle['x'] + handle['width'] / 2, handle['y'] + handle['height'] / 2
    page.mouse.move(hx, hy)
    page.keyboard.down('Control')    # Ctrl: any proportions
    page.mouse.down()
    page.mouse.move(hx - 216, hy - 350, steps=10)
    page.mouse.up()
    page.keyboard.up('Control')
    page.wait_for_timeout(400)
    if keyset['steady']:
        settled(page, keyset['steady'])
    dragged = page.evaluate(CANVAS_SHA)
    check('handle-drag-900x350', dragged['w'] == 900 and dragged['h'] == 350 and
          same_as_native(dragged, bool(keyset['steady'])), dragged['sha'])
    # Identity pointer mapping on the stretched faces.
    if keyset['on']:
        click_keys(page, key_rects, [keyset['on']])
        ok, text = settled(page, r'Pr Error|0')
    click_keys(page, key_rects, keyset['five'])
    ok, text = settled(page, FIVE)
    check('mouse-arithmetic-900x350', ok, text)
    page.evaluate('() => window.nonpareilTest.setFaceSize(558, 600)')
    settle(page, 558, 600)
    click_keys(page, key_rects, keyset['eight'])
    ok, text = settled(page, EIGHT)
    check('mouse-arithmetic-558x600', ok, text)
    # (No stock skin to go back to: the package ships adaptive faces only.)
    check('no-page-errors', not errors, errors)
    context.close()

    # devicePixelRatio 2: a 558x350 CSS face renders 1116x700 device pixels.
    context = browser.new_context(viewport={'width': 1400, 'height': 1000}, device_scale_factor=2)
    page = context.new_page()
    page.goto(base + '/index.html')
    ready(page)
    to_adaptive(page)
    page.evaluate('() => window.nonpareilTest.setFaceSize(558, 350)')
    settle(page, 1116, 700)
    if keyset['steady']:
        settled(page, keyset['steady'])
    hd = page.evaluate(CANVAS_SHA)
    check('dpr2-renders-device-pixels', hd['w'] == 1116 and abs(hd['cssW'] - 558) < 1 and
          same_as_native(hd, bool(keyset['steady'])), hd['sha'])
    if keyset['on']:
        click_keys(page, key_rects, [keyset['on']])
        settled(page, r'Pr Error|0')
    click_keys(page, key_rects, keyset['five'])
    ok, text = settled(page, FIVE)
    check('dpr2-mouse-arithmetic', ok, text)
    context.close()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--url')
    parser.add_argument('--model', choices=sorted(set(SHOWN) | set(PARENT)), default='15c')
    args = parser.parse_args()
    global MODEL, FIVE, EIGHT
    MODEL = args.model
    face_model = PARENT.get(MODEL, MODEL)
    FIVE, EIGHT = SHOWN[face_model]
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
            run(browser, base)
            browser.close()
    finally:
        if server:
            server.terminate()
    print(f'{MODEL}: {len(PASSES)} passed, {len(FAILURES)} failed')
    return 1 if FAILURES else 0


if __name__ == '__main__':
    sys.exit(main())
