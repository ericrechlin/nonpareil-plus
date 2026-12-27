#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Shared harness for the 0.14 browser tests (tools/test_web_*_014.py).

Serves build/wasm (or uses --url), launches the cached Playwright Chromium,
records PASS/FAIL checks and writes screenshots under --output.
"""
import argparse
import contextlib
import functools
import hashlib
import math
import re
import socket
import subprocess
import sys
import time
import urllib.error
import urllib.request
from pathlib import Path
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
from web_assets import original  # noqa: E402
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'build' / 'wasm'
EVIDENCE = ROOT / 'doc' / 'native' / 'evidence' / 'web-0.14-2026-11-14'


def without_hashes(site, runtime=True):
    """Plant a fault in an unpacked web archive: its page asks for every file by its plain name, without
    the hash that makes a browser fetch a changed file. With runtime=False the two runtime files keep
    their hash: a page that gets an old one of those does not start at all."""
    site = Path(site)
    page = (site / 'index.html').read_text()
    script = re.search(r'src="(app-[a-f0-9]{16}\.js)"', page)
    app = site / (script[1] if script else 'app.js')
    text = app.read_text()
    line = "resolved.searchParams.set('v', hash.slice(0, 16));"
    if script:
        # Supply the same plain paths the control asks for, in both versions.
        for row in (site / 'SHA256SUMS').read_text().splitlines():
            name = row.split('  ', 1)[1]
            logical = original(name)
            if name != logical and (runtime or not logical.startswith('nonpareil_js.')):
                (site / logical).write_bytes((site / name).read_bytes())
        line = next(s.strip() for s in text.splitlines() if 'resolved.pathname = resolved.pathname.replace(' in s)
    if text.count(line) != 1:
        raise ValueError('app.js no longer adds the hash in the line this test takes out; adapt without_hashes')
    app.write_text(text.replace(line, '' if runtime else "if (name.startsWith('nonpareil_js.')) " + line))


class Checks:
    def __init__(self):
        self.passes, self.failures = [], []

    def __call__(self, name, condition, detail=''):
        (self.passes if condition else self.failures).append((name, detail))
        print(('  PASS ' if condition else '  FAIL ') + name +
              ('' if condition else ': ' + str(detail)), flush=True)
        return bool(condition)

    def finish(self):
        print(f'{len(self.passes)} passed, {len(self.failures)} failed')
        return 1 if self.failures else 0


def arguments(description, output=EVIDENCE):
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument('--url', help='serve nothing; test this page instead')
    parser.add_argument('--output', type=Path, default=output,
                        help='screenshot directory (default: %(default)s)')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    return args


@contextlib.contextmanager
def served(url=None, build=BUILD):
    if url:
        yield url.rstrip('/')
        return
    if not any(original(p.name) == 'nonpareil_js.wasm' for p in build.glob('nonpareil_js*.wasm')):
        sys.exit(f'{build}/nonpareil_js.wasm missing; see README-web.md')
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        port = s.getsockname()[1]
    server = subprocess.Popen(
        [sys.executable, '-m', 'http.server', str(port), '--bind', '127.0.0.1',
         '--directory', str(build)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        base = f'http://127.0.0.1:{port}'
        for _ in range(50):
            try:
                urllib.request.urlopen(base + '/index.html', timeout=2).close()
                break
            except OSError:
                time.sleep(0.1)
        yield base
    finally:
        server.terminate()
        server.wait()


@contextlib.contextmanager
def chromium():
    from playwright.sync_api import sync_playwright
    with sync_playwright() as playwright:
        cache = Path.home() / '.cache' / 'ms-playwright'
        executable = None
        for candidate in sorted(cache.glob('chromium-*/chrome-linux*/chrome')):
            executable = str(candidate)
        browser = playwright.chromium.launch(executable_path=executable)
        try:
            yield browser
        finally:
            browser.close()


@contextlib.contextmanager
def firefox():
    from playwright.sync_api import sync_playwright
    with sync_playwright() as playwright:
        browser = playwright.firefox.launch()
        try:
            yield browser
        finally:
            browser.close()


def new_page(browser, base, scale=1, width=1400, height=1100, bitmap_skins=False):
    """A fresh page. The suites written against the stock bitmap skins (key
    positions, canvas sizes; the stock-skin inventory, section 2)
    keep opening them with bitmap_skins, as a user's saved bitmap choice does
    (tools/web_bitmap_skins.py); since 0.16 the page itself opens
    every model on its adaptive face (tools/test_web_default_skin.py)."""
    context = browser.new_context(viewport={'width': width, 'height': height},
                                  device_scale_factor=scale)
    if bitmap_skins:
        from web_bitmap_skins import BITMAP_SKINS
        context.add_init_script(BITMAP_SKINS)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda error: errors.append(str(error)))
    page.errors = errors
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel',
                           timeout=90000)
    return page


def open_model(page, model, skin='adaptive'):
    page.evaluate('([m, s]) => window.nonpareilTest.openModel(m, s)', [model, skin])
    page.wait_for_function('m => window.nonpareilTest.currentModel === m', arg=model,
                           timeout=90000)
    page.wait_for_timeout(300)


def past_backups(page, chosen):
    """After Open state…: the page first looks which backups there are. Then it asks, or the file chooser is there."""
    for _ in range(200):
        if chosen.is_done():
            return
        if page.locator('#open-state-file').is_visible():
            page.click('#open-state-file')
            return
        page.wait_for_timeout(50)


def choose_state(page, data, name='carried.nst'):
    """Open state with this file, past the question that also offers the backups."""
    with page.expect_file_chooser() as chosen:
        page.evaluate("document.getElementById('state-restore').click()")
        past_backups(page, chosen)
    chosen.value.set_files({'name': name, 'mimeType': 'application/octet-stream', 'buffer': data})


def display(page):
    return page.evaluate('window.nonpareilTest.module().UTF8ToString('
                         'window.nonpareilTest.module()._npw_display_text())')


def mirror(page):
    return page.locator('#display-text').text_content()


@functools.lru_cache(maxsize=8)
def published_names(base):
    """Resolve logical paths for tests that inspect an installed release directly."""
    with urllib.request.urlopen(base + '/SHA256SUMS', timeout=30) as response:
        paths = [line.split('  ', 1)[1] for line in response.read().decode().splitlines() if '  ' in line]
    return {original(name): name for name in paths}


def fetch(url):
    match = re.fullmatch(r'(.+)/((?:faceplates|calculators)/.+|nonpareil_js\.(?:wasm|js))', url)
    if match:
        base, name = match.groups()
        url = base + '/' + published_names(base).get(name, name)
    with urllib.request.urlopen(url, timeout=30) as response:
        return response.read()


def pin_test_listing(routes, base, path, listing):
    """Serve a consistent test release after intentionally changing a file."""
    digest = hashlib.sha256(listing).hexdigest()
    html, count = re.subn(r'data-assets="[a-f0-9]{64}"', f'data-assets="{digest}"',
                          fetch(base + '/index.html').decode())
    assert count == 1
    routes.route(base + path, lambda r: r.fulfill(body=html, content_type='text/html'))
    routes.route(base + '/assets-' + digest[:16] + '.txt',
                 lambda r: r.fulfill(body=listing, content_type='text/plain'))
    return digest


_FACES = {}


def faces(base, model):
    """The model's adaptive faces as {file: text}, in the order its KML names
    them. The packages ship adaptive faces only and an adaptive
    KML has no button lines: key places are the face's "key" lines."""
    if (base, model) not in _FACES:
        folder = f'{base}/faceplates/{model}-adaptive'
        try:
            kml = fetch(f'{folder}/{model}.kml').decode('latin-1')
        except urllib.error.HTTPError as error:
            if error.code != 404:
                raise
            folder = f'{base}/calculators/{model}-adaptive'
            kml = fetch(f'{folder}/{model}.kml').decode('latin-1')
        _FACES[base, model] = {name: fetch(f'{folder}/{name}').decode('utf-8')
                               for name in re.findall(r'face\s+"([^"]+)"', kml)}
    return _FACES[base, model]


def face_text(base, model, aspect=None):
    """(text, W, H) of the model's face to read: of a two-face skin the one
    whose shape is nearest aspect (width / height; the first when None)."""
    best = None
    for text in faces(base, model).values():
        W, H = map(int, re.search(r'^size\s+(\d+)\s+(\d+)', text, re.M).groups())
        score = 0 if aspect is None else abs(math.log((W / H) / aspect))
        if best is None or score < best[0]:
            best = (score, text, W, H)
    return best[1], best[2], best[3]


def button_box(base, model, button, aspect=None):
    """A key's rectangle in face units, with the face's size: (x, y, w, h, W, H).
    Generated faces may write fractions."""
    return statement_box(base, model, 'key', button, aspect=aspect)


def statement_box(base, model, kind, code, position=None, aspect=None):
    """(x, y, w, h, W, H) in face units of one statement of the face on show:
    'key' CODE, 'switch' NUMBER, or a switch position's printed name,
    'switchlabel' NUMBER POSITION (pressing it selects that
    position). Coordinates may be fractions, as the generated faces write
    them."""
    text, W, H = face_text(base, model, aspect)
    tail = rf'\s+{position}' if position is not None else ''
    line = re.search(rf'^{kind}\s+{code}{tail}\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)', text, re.M)
    if not line:
        raise ValueError(f'{model}: no "{kind} {code}{" " + str(position) if position is not None else ""}" in its face')
    x, y, w, h = map(float, line.groups())
    return x, y, w, h, W, H


def press_face_point(page, x_fraction, y_fraction, hold_ms):
    """Scroll the target into view and mouse-press it on the canvas."""
    px, py = page.locator('#face').evaluate("""(face, [fx, fy]) => {
      const rect = face.getBoundingClientRect();
      const x = rect.left + rect.width * fx, y = rect.top + rect.height * fy;
      // in view means inside the window and inside the calculator's pane, which scrolls where there is one
      const pane = document.getElementById('calc-pane');
      const view = () => {
        const r = pane ? pane.getBoundingClientRect() : {left: 0, top: 0, right: innerWidth, bottom: innerHeight};
        return {left: Math.max(0, r.left), top: Math.max(0, r.top),
                right: Math.min(innerWidth, r.right), bottom: Math.min(innerHeight, r.bottom)};
      };
      const off = (px, py, v) => [px < v.left || px >= v.right - 16 ? px - (v.left + v.right) / 2 : 0,
                                  py < v.top || py >= v.bottom - 16 ? py - (v.top + v.bottom) / 2 : 0];
      let dx, dy, v = view();
      [dx, dy] = off(x, y, v);
      if (!dx && !dy) return [x, y];
      if (pane) pane.scrollBy(dx, dy);
      const after = face.getBoundingClientRect();
      let px = after.left + after.width * fx, py = after.top + after.height * fy;
      if (px < 0 || px >= innerWidth || py < 0 || py >= innerHeight) {
        const beforeX = scrollX, beforeY = scrollY;
        scrollBy(px < 0 || px >= innerWidth ? px - innerWidth / 2 : 0, py < 0 || py >= innerHeight ? py - innerHeight / 2 : 0);
        px += beforeX - scrollX;
        py += beforeY - scrollY;
      }
      return [px, py];
    }""", [x_fraction, y_fraction])
    page.mouse.move(px, py)
    page.mouse.down()
    page.wait_for_timeout(hold_ms)
    page.mouse.up()


def click_key(page, base, model, button, hold_ms=120):
    """Press a calculator key with the mouse at its place in the face on show."""
    box = page.locator('#face').bounding_box()
    x, y, w, h, W, H = button_box(base, model, button, box['width'] / box['height'])
    press_face_point(page, (x + w / 2) / W, (y + h / 2) / H, hold_ms)
    page.wait_for_timeout(120)


def until(page, predicate, timeout=8.0, step=100):
    deadline = time.monotonic() + timeout
    value = predicate()
    while not value and time.monotonic() < deadline:
        page.wait_for_timeout(step)
        value = predicate()
    return value


# ---- The six printing models: HP-10, 19C, 91, 92, 95C and 97 ---------------
# The switch position that makes each model print on demand, the one the host
# tests set (tests/peripherals.c, tests/paper_text.c): MAN for the PICK
# printers, ALL for the HP-10. (switch, position).
PRINTER_MODE = {'97': (1, 0), '91': (1, 0), '92': (1, 0), '19c': (2, 0), '10': (2, 1), '95c': (1, 0)}


class Printer:
    """One of the six printing models open on the page, driven as a user
    drives it: calculator keys, switches and their printed position names
    with the mouse at their place in the face on show, host keys through the
    page's own key path (a keyboard event's), and the core's clock run by
    hand (npw_tick, the call the page's loop makes) where the printer is
    slower than a test wants to wait: an HP-95C listing takes about 15
    simulated seconds a line."""

    def __init__(self, page, base, model, skin='adaptive'):
        self.page, self.base, self.model = page, base, model
        page.evaluate('([m, s]) => window.nonpareilTest.openModel(m, s)', [model, skin])
        page.wait_for_function('m => window.nonpareilTest.currentModel === m', arg=model, timeout=90000)
        page.wait_for_timeout(300)

    def value(self, name, *args):
        """An exported core function by name, e.g. value('_npw_paper_lines')."""
        return self.page.evaluate('([name, args]) => window.nonpareilTest.module()[name](...args)',
                                  [name, list(args)])

    def lines(self):
        return self.value('_npw_paper_lines')

    def clear(self):
        self.value('_npw_paper_clear')

    def run(self, seconds):
        """Advance the core's clock by `seconds` without waiting for them."""
        self.page.evaluate('''seconds => { const M = window.nonpareilTest.module();
          for (let t = 0; t < seconds; t += 0.05) M._npw_tick(0.05); }''', seconds)

    def press(self, kind, code, position=None, hold=120):
        """Mouse-press the centre of one statement of the face on show."""
        box = self.page.locator('#face').bounding_box()
        x, y, w, h, W, H = statement_box(self.base, self.model, kind, code, position,
                                         box['width'] / box['height'])
        press_face_point(self.page, (x + w / 2) / W, (y + h / 2) / H, hold)
        self.page.wait_for_timeout(80)

    def key(self, code):
        """A calculator key at its place in the face."""
        self.press('key', code)

    def label(self, switch, position):
        """Select a switch position by pressing its printed name."""
        self.press('switchlabel', switch, position)

    def host(self, code):
        """A host key (keyboard-map code: ord('2'), 13 for ENTER, ...)."""
        self.page.evaluate('''code => new Promise(resolve => { const M = window.nonpareilTest.module();
          M._npw_key(code, 1);
          setTimeout(() => { M._npw_release(); setTimeout(resolve, 150); }, 100); })''', code)

    def ready(self):
        """A fresh calculator set to print on demand, as tests/paper_text.c
        prepares it on the host, its tape cleared."""
        self.clear()
        if self.model == '95c':
            # its printer is a reconstruction: the start-up key (SEE 1) first,
            # and the line it prints is dropped; then PRGM for the listing
            self.key(55)
            self.run(12.0)
            self.clear()
            self.label(2, 0)
        self.label(*PRINTER_MODE[self.model])
        if self.model == '19c':
            self.host(ord('2'))            # a cold 19C shows Error until a key clears it
        if self.model in ('97', '91', '92', '19c'):
            for code in (ord('2'), 13, ord('3'), ord('+')):
                self.host(code)
        elif self.model == '10':
            self.key(52)                   # 2: a digit does not print, the first + does
        self.clear()
        self.run(0.5)

    def print_line(self, settle=1.5):
        """One more line on the tape: returns the line count after it."""
        before = self.lines()
        if self.model == '95c':
            # No print-on-demand key: f A lists program A. As shipped, A
            # holds one step, so a listing is one line and f A is pressed
            # again for the next.
            self.run(3.0)                     # the last listing has finished
            self.key(61)
            self.key(31)
            for _ in range(12):               # up to 60 simulated seconds
                self.run(5.0)
                if self.lines() > before:
                    break
            return self.lines()
        self.key({'97': -14, '91': -14, '92': -14, '19c': 65, '10': 54}[self.model])
        self.run(settle)
        return self.lines()


def canvas_ink(page, element_id, threshold=128):
    """(width, height, rows) of a canvas: each row a list of booleans, true
    where the pixel's red channel is below threshold (ink). The canvas's own
    pixels, not the page's CSS size."""
    width, height, ink = page.locator('#' + element_id).evaluate('''(canvas, threshold) => {
      const {width, height} = canvas, data = canvas.getContext('2d').getImageData(0, 0, width, height).data;
      const ink = new Array(height);
      for (let y = 0; y < height; y++) {
        const row = new Array(width);
        for (let x = 0; x < width; x++) row[x] = data[(y * width + x) * 4] < threshold;
        ink[y] = row;
      }
      return [width, height, ink];
    }''', threshold)
    return width, height, ink


def paper_window(page, base, model):
    """The region of the face canvas where printed paper shows, in canvas pixels: (x, y, w, h).
    The adaptive faces draw the printed paper in the face itself (the core's own frame): the
    face's "paper" rectangle, and below it, where a "printhead" is drawn, the tape coming out
    of the print mechanism."""
    canvas = page.evaluate("() => [document.getElementById('face').width, document.getElementById('face').height]")
    text, W, H = face_text(base, model, canvas[0] / canvas[1])
    x, y, w, h = map(float, re.search(r'^paper ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+)', text, re.M).groups())
    head = re.search(r'^printhead [\d.]+ [\d.]+ ([\d.]+) ([\d.]+) ([\d.]+) ([\d.]+)', text, re.M)
    if head:
        hx, hy, hw, hh = map(float, head.groups())
        h = max(h, hy + hh - y)
    return x * canvas[0] / W, y * canvas[1] / H, w * canvas[0] / W, h * canvas[1] / H


def paper_ink(page, base, model, threshold=150):
    """What the face canvas shows in its paper window: {'rows': the canvas rows (relative to the
    window top) with ink, 'ink': number of ink pixels, 'window': (x, y, w, h)}. Ink is any pixel darker
    than `threshold` (luma) that is not part of the grey case behind the paper."""
    x, y, w, h = paper_window(page, base, model)
    got = page.evaluate("""([x, y, w, h, threshold]) => {
      const c = document.getElementById('face');
      const d = c.getContext('2d').getImageData(Math.round(x), Math.round(y), Math.round(w), Math.round(h));
      const rows = [], width = d.width; let ink = 0;
      for (let r = 0; r < d.height; r++) {
        let any = false;
        for (let q = 0; q < width; q++) {
          const i = (r * width + q) * 4, red = d.data[i], green = d.data[i + 1], blue = d.data[i + 2];
          // printed dots are blue-ish (blue clearly above red), dark; the case and shadow are neutral
          if (blue - red > 40 && red < threshold) { ink++; any = true; }
        }
        if (any) rows.push(r);
      }
      return {rows, ink};
    }""", [x, y, w, h, threshold])
    got['window'] = (x, y, w, h)
    return got
