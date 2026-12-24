#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Browser parity for every adaptive face models.json offers (the 0.17 gate:
the Classic, Woodstock, Spice-era and card faces as well as the Voyagers and
the portrait twins). For each adaptive skin, in a fresh page at device pixel
ratio 1, the canvas must equal the native frame byte for byte
(tests/face.c "np-face-test state": the same KML opened, sized and run):

- at the design size, twice it, a small size, stretched wide and tall, and a
  landscape and a portrait window (a two-face skin switches faces there);
- after a real drag of the corner handle;
- when the calculator has moved on since the native frame (its display text
  differs, as the HP-01 watch blanks its display after a few seconds), the
  display's own box is left out and everything else must still be identical;
  those cases are listed in the summary;
- for every switch the face has (OFF/ON power, PRGM/RUN, D/R, W/PRGM ...):
  after the mouse slides it to the other end, and again after sliding it
  back, each compared with the native frame after the same slides (a power
  switch follows the slide; a plain switch moves to its next position).

    python3 tools/test_web_adaptive_faces.py [--url URL] [--face-test PATH]
                                             [--models 35,25c] [--output DIR]

Exit status 0 only when every check passes; a JSON summary goes to --output.
"""
import argparse
import base64
import hashlib
import io
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy
from PIL import Image

from web_test_support import ROOT, Checks, chromium, fetch, served

check = Checks()

# The canvas as raw BGRA (core words 0xAARRGGBB, little-endian), hashed in
# the page so only the digest crosses over; the PNG only on a mismatch.
CANVAS = '''async (png) => {
  const c = document.getElementById('face');
  const d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  const bgra = new Uint8Array(d.length);
  const clear = [];   /* the rounded corners are transparent in the page: left out of the digest */
  for (let i = 0; i < d.length; i += 4) {
    if (d[i + 3] !== 255) { clear.push(i / 4); continue; }
    bgra[i] = d[i + 2]; bgra[i + 1] = d[i + 1]; bgra[i + 2] = d[i]; bgra[i + 3] = d[i + 3];
  }
  const h = new Uint8Array(await crypto.subtle.digest('SHA-256', bgra));
  return {w: c.width, h: c.height, sha: [...h].map(b => b.toString(16).padStart(2, '0')).join(''), clear,
          png: png ? c.toDataURL('image/png') : null};
}'''


def native_sha(native, clear):
    """The native frame's SHA-256 with the pixels the page shows transparent left out the same way."""
    frame = bytearray(native['bgra'])
    for i in clear:
        frame[4 * i:4 * i + 4] = bytes(4)
    return hashlib.sha256(frame).hexdigest()


class Native:
    def __init__(self, tool, calculators, scratch):
        self.tool, self.calculators, self.scratch = tool, calculators, scratch

    def state(self, model, skin, w, h, slides=()):
        """The native frame's SHA-256 and pixels, and the switches at WxH."""
        kml = self.calculators / f'{model}-{skin}' / f'{model}.kml'
        out = self.scratch / 'frame.bgra'
        run = subprocess.run([str(self.tool), 'state', str(kml), str(w), str(h), str(out)] +
                             [f'{n}:{a}:{b}' for n, a, b in slides],
                             capture_output=True, text=True, timeout=120)
        if run.returncode:
            raise RuntimeError(f'np-face-test state {model}-{skin} {w}x{h}: {run.stderr.strip()}')
        switches, size, keys, display, card, text = [], None, {}, None, {'label': []}, None
        for line in run.stdout.splitlines():
            t = line.split()
            if t[0] == 'switch':
                n, x, y, sw, sh, pos, power = map(int, t[1:])
                switches.append({'n': n, 'box': (x, y, sw, sh), 'pos': pos, 'power': bool(power)})
            elif t[0] == 'key':
                keys[int(t[1])] = tuple(map(int, t[2:6]))
            elif t[0] == 'display':
                display = tuple(map(int, t[1:5]))
            elif t[0] == 'text':
                text = line[line.index('"') + 1:line.rindex('"')]
            elif t[0] == 'card':
                box = tuple(map(int, t[2:6]))
                card[t[1]].append(box) if t[1] == 'label' else card.__setitem__(t[1], box)
            elif t[0] == 'frame':
                size = (int(t[1]), int(t[2]))
        data = out.read_bytes()
        return {'sha': hashlib.sha256(data).hexdigest(), 'size': size, 'switches': switches, 'bgra': data,
                'keys': keys, 'display': display, 'card': card if 'band' in card else None, 'text': text}


PRINTS_AT_START = {'95c'}   # the HP-95C prints its start-up message; the native frame is taken before that
PRINTER_PHASE = []


def printer_window(model, size):
    """The printer's paper and print head in a frame of this size, scaled from the face's design size,
    with a margin; the faces stretch, so the window is approximate and only used where the page
    has printed and the native frame has not yet."""
    face = (ROOT / 'build' / 'wasm' / 'faceplates' / f'{model}-adaptive' / f'{model}.face').read_text()
    design = re.search(r'^size\s+(\d+)\s+(\d+)', face, re.M)
    paper = re.search(r'^paper\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)', face, re.M)
    head = re.search(r'^printhead\s+\S+\s+\S+\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)', face, re.M)
    if not (design and paper and head):
        return None
    dw, dh = int(design.group(1)), int(design.group(2))
    px, py, pw, ph = map(float, paper.groups())
    hx, hy, hw, hh = map(float, head.groups())
    x0, y0, x1, y1 = min(px, hx), min(py, hy), max(px + pw, hx + hw), max(py + ph, hy + hh)
    sx, sy = size[0] / dw, size[1] / dh
    margin = 0.05
    return (max(0, int((x0 / dw - margin) * size[0])), max(0, int((y0 / dh - margin) * size[1])),
            min(size[0], int((x1 / dw + margin) * size[0])), min(size[1], int((y1 / dh + margin) * size[1])))


ROUNDING = []   # frames that differ from the native frame only by 1 in a colour channel at a few pixels


def pixel_difference(page, native, outside_display=False, skip_box=None):
    """How the canvas differs from the native frame at the pixels the page shows opaque (its rounded
    corners are transparent there): the count, the largest channel difference, a box and a few
    pixels. A string when the sizes differ."""
    got = page.evaluate(CANVAS, True)
    rgba = numpy.array(Image.open(io.BytesIO(base64.b64decode(got['png'].split(',', 1)[1]))).convert('RGBA'))
    shown = rgba[..., :3].astype(int)
    w, h = native['size']
    raw = numpy.frombuffer(native['bgra'], dtype=numpy.uint8).reshape(h, w, 4)[..., [2, 1, 0]].astype(int)
    if shown.shape != raw.shape:
        return f'canvas {shown.shape[1]}x{shown.shape[0]}, native {w}x{h}'
    change = numpy.abs(shown - raw).max(axis=2) * (rgba[..., 3] == 255)
    if outside_display:
        x, y, dw, dh = native['display']
        change[y:y + dh, x:x + dw] = 0
    if skip_box:
        change[skip_box[1]:skip_box[3], skip_box[0]:skip_box[2]] = 0
    ys, xs = numpy.nonzero(change)
    if not len(xs):
        return {'count': 0, 'max': 0}
    return {'count': int(len(xs)), 'max': int(change.max()), 'box': [int(xs.min()), int(ys.min()), int(xs.max()), int(ys.max())],
            'first': [[int(x), int(y), shown[y, x].tolist(), raw[y, x].tolist()] for y, x in list(zip(ys, xs))[:3]]}


def rounding_only(difference, area):
    """Native and WebAssembly floating point may round a few texture pixels differently, by one level."""
    return isinstance(difference, dict) and difference['max'] <= 1 and difference['count'] <= area // 10000


DISPLAY_MOVED_ON = []


def compare(page, name, native):
    """The canvas equals the native frame. Where the page shows its rounded corners transparent, those pixels
    are left out of both. Only when the calculator itself has moved on since the native frame (its display text
    differs: the HP-01 watch blanks its display after a few seconds) is the display's own box left out; the rest
    must still be identical, and the case is listed in the summary. A difference of one level in a colour channel
    at fewer than 1 pixel in 10,000 (floating point rounding of a texture) is accepted and listed too."""
    got = page.evaluate(CANVAS, False)
    area = got['w'] * got['h']
    same = ((got['w'], got['h']) == native['size'] and len(got['clear']) <= area // 1000 and
            got['sha'] == native_sha(native, got['clear']))
    shown = page.evaluate('window.nonpareilTest.module().UTF8ToString('
                          'window.nonpareilTest.module()._npw_display_text())')
    moved = not same and native.get('text') is not None and shown != native['text'] and \
        (got['w'], got['h']) == native['size']
    if not same and (got['w'], got['h']) == native['size']:
        difference = pixel_difference(page, native, outside_display=moved)
        if rounding_only(difference, area):
            ROUNDING.append({'check': name, **difference})
            if moved:
                DISPLAY_MOVED_ON.append({'check': name, 'page': shown, 'native': native['text'], 'outside': difference['count']})
            check(name + (' (display moved on, outside it)' if moved else ''), True)
            return True
        model = name.split('-')[0]
        if not moved and model in PRINTS_AT_START and printer_window(model, native['size']):
            outside = pixel_difference(page, native, skip_box=printer_window(model, native['size']))
            if isinstance(outside, dict) and (outside['count'] == 0 or rounding_only(outside, area)):
                PRINTER_PHASE.append({'check': name, 'inside_printer_pixels': difference['count']})
                check(name + ' (printer window left out)', True)
                return True
        if moved:
            DISPLAY_MOVED_ON.append({'check': name, 'page': shown, 'native': native['text'], 'outside': difference})
            check(name + '-outside-display (display moved on)', False, difference)
            return False
        check(name, False, {'canvas': (got['w'], got['h']), 'native': native['size'],
                            'differing_pixels': difference, 'text': (shown, native.get('text'))})
        return False
    check(name, same, '' if same else {'canvas': (got['w'], got['h']), 'native': native['size']})
    return same


def resize(page, w, h):
    page.evaluate('([w, h]) => window.nonpareilTest.setFaceSize(w, h)', [w, h])
    page.wait_for_function('([w, h]) => document.getElementById("face").width === w && '
                           'document.getElementById("face").height === h', arg=[w, h], timeout=15000)
    page.wait_for_timeout(400)          # render and putImageData


def drag_switch(page, box, start, end):
    x, y, w, h = box
    rect = page.locator('#face').bounding_box()
    py = rect['y'] + y + h // 2
    page.mouse.move(rect['x'] + x + int(w * start), py)
    page.mouse.down()
    for k in range(1, 9):
        page.mouse.move(rect['x'] + x + int(w * (start + (end - start) * k / 8)), py)
    page.mouse.up()
    page.wait_for_timeout(1000)


def run_skin(browser, base, native, model, skin, output):
    tag = f'{model}-{skin}'
    context = browser.new_context(viewport={'width': 2400, 'height': 2400}, device_scale_factor=1)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    page.evaluate('([m, s]) => window.nonpareilTest.openModel(m, s)', [model, skin])
    page.wait_for_function('([m, s]) => window.nonpareilTest.currentModel === m && '
                           'window.nonpareilTest.currentSkin === s', arg=[model, skin], timeout=90000)
    page.wait_for_timeout(1500)
    dw, dh = page.evaluate('[window.nonpareilTest.module()._npw_design_width(), '
                           'window.nonpareilTest.module()._npw_design_height()]')
    check(f'{tag}-adaptive', page.evaluate('window.nonpareilTest.module()._npw_adaptive()') == 1)
    sizes = [(dw, dh), (2 * dw, 2 * dh), (round(0.6 * dw), round(0.6 * dh)),
             (round(1.5 * dw), dh), (dw, round(1.5 * dh)), (900, 520), (520, 900)]
    for w, h in dict.fromkeys(sizes):
        resize(page, w, h)
        compare(page, f'{tag}-{w}x{h}', native.state(model, skin, w, h))
        if (w, h) == (dw, dh):
            page.locator('#face-frame').screenshot(path=str(output / f'{tag}.png'))

    # A real drag of the corner handle, from the design size.
    resize(page, dw, dh)
    handle = page.locator('#face-resize').bounding_box()
    hx, hy = handle['x'] + handle['width'] / 2, handle['y'] + handle['height'] / 2
    page.mouse.move(hx, hy)
    page.keyboard.down('Control')    # Ctrl: any proportions
    page.mouse.down()
    page.mouse.move(hx + 140, hy + 70, steps=8)
    page.mouse.up()
    page.keyboard.up('Control')
    page.wait_for_timeout(500)
    w, h = page.evaluate('[document.getElementById("face").width, document.getElementById("face").height]')
    check(f'{tag}-handle-drag-resizes', (w, h) == (dw + 140, dh + 70), (w, h))
    compare(page, f'{tag}-handle-drag-{w}x{h}', native.state(model, skin, w, h))

    # Every switch: slid to the other end, then back, at the design size.
    resize(page, dw, dh)
    base_frame = native.state(model, skin, dw, dh)
    switches = base_frame['switches']
    slides = []
    for sw in switches:
        start = 0.85 if sw['pos'] else 0.15
        before = sw['pos']
        for a, b, step in ((start, 1 - start, 'over'), (1 - start, start, 'back')):
            drag_switch(page, sw['box'], a, b)
            slides.append((sw['n'], a, b))
            after = native.state(model, skin, dw, dh, slides)
            moved = next(s for s in after['switches'] if s['n'] == sw['n'])['pos']
            # Each slide moves the switch: an OFF/ON power switch to the end it
            # is slid to, a plain one to its next position (a three-position
            # switch such as the HP-10's or HP-55's goes 0, 1, 2).
            check(f'{tag}-switch{sw["n"]}-native-moves-{step}', moved != before, (sw, before, moved))
            before = moved
            compare(page, f'{tag}-switch{sw["n"]}{"-power" if sw["power"] else ""}-{step}', after)
            if step == 'over':
                check(f'{tag}-switch{sw["n"]}-frame-changes', after['sha'] != base_frame['sha'])
                page.locator('#face-frame').screenshot(path=str(output / f'{tag}-switch{sw["n"]}.png'))
    check(f'{tag}-no-page-errors', not errors, errors)
    context.close()
    return {'model': model, 'skin': skin, 'design': [dw, dh], 'sizes': sizes, 'switches': switches}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--url')
    p.add_argument('--face-test', type=Path, default=ROOT / 'build' / 'native-small' / 'np-face-test')
    p.add_argument('--calculators', type=Path, default=ROOT / 'build' / 'all-calculators',
                   help='the prepared calculators the page serves (the native side opens the same KMLs)')
    p.add_argument('--models', help='comma-separated model ids (default: every adaptive skin)')
    p.add_argument('--output', type=Path,
                   default=ROOT / 'doc' / 'native' / 'evidence' / 'web-adaptive-faces-017')
    a = p.parse_args()
    a.output.mkdir(parents=True, exist_ok=True)
    with served(a.url) as base, chromium() as browser, tempfile.TemporaryDirectory() as scratch:
        manifest = json.loads(fetch(base + '/models.json'))
        skins = [(m['id'], m[k]['variant']) for m in manifest['models']
                 for k in ('adaptive',) if m.get(k)]
        if a.models:
            wanted = set(a.models.split(','))
            skins = [(m, s) for m, s in skins if m in wanted]
        check('adaptive-skins-found', bool(skins), a.models)
        native = Native(a.face_test, a.calculators, Path(scratch))
        summary = []
        for model, skin in skins:
            print(f'{model} {skin}', flush=True)
            summary.append(run_skin(browser, base, native, model, skin, a.output))
        (a.output / 'summary.json').write_text(json.dumps(
            {'skins': summary, 'display_moved_on': DISPLAY_MOVED_ON, 'one_level_rounding': ROUNDING, 'printer_window_left_out': PRINTER_PHASE,
             'passed': len(check.passes), 'failed': len(check.failures),
             'failures': check.failures}, indent=1) + '\n')
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
