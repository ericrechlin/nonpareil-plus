#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What a page shows while a calculator loads over a slow line (1 Mbit/s, 200 ms), and when a
file does not come.

The files come from a server of its own with that delay and speed. The check fails when the
ring is missing, comes in the first 0.3 seconds, stays after the calculator is there, or when a
failure, or a file that stands still, leaves the page without a message and Try again. --lite checks the Lite pages of a
folder instead of the website (build/wasm).

    python3 tools/test_web_loading.py [--web DIR] [--lite DIR] [--output DIR]
"""
import argparse
import functools
import gzip
import http.server
import re
import sys
import threading
import time
from pathlib import Path

from web_assets import original
from web_test_support import BUILD, Checks, chromium, firefox

check = Checks()
LATENCY = .2
WAIT = 150000
LOOK = """() => {
  const seen = e => !!e && getComputedStyle(e).display !== 'none' && getComputedStyle(e).visibility !== 'hidden';
  const failed = document.getElementById('face-failed');
  return {ring: seen(document.getElementById('face-loading')), failed: seen(failed) ? failed.querySelector('p').textContent : '',
    toast: seen(document.getElementById('status')) ? document.getElementById('status').textContent : '',
    buttons: seen(failed) ? [...failed.querySelectorAll('button')].filter(seen).map(b => b.textContent) : []};
}"""
RECORD = """
  new MutationObserver((_, watch) => {
    if (!document.getElementById('face-loading')) return;
    watch.disconnect();
    const began = performance.now(), seen = globalThis.ringSeen = [];
    seen.began = began;
    (function look() {
      const ring = document.getElementById('face-loading');
      const on = !!ring && getComputedStyle(ring).display !== 'none' && getComputedStyle(ring).visibility !== 'hidden';
      if (seen.at(-1)?.on !== on) seen.push({on, at: performance.now() - began});
      requestAnimationFrame(look);
    })();
  }).observe(document, {childList: true, subtree: true});
"""


class SlowServer(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, folder, rate=125000):
        self.lock, self.free, self.packed, self.rate = threading.Lock(), 0.0, {}, rate
        self.asked, self.crawl = [], None   # crawl: which file comes steadily, but in how many seconds
        self.refuse = self.cut = self.stall = self.resumed = None   # stall: which file, after how many bytes, seconds
        super().__init__(('127.0.0.1', 0), functools.partial(SlowHandler, directory=str(folder)))
        threading.Thread(target=self.serve_forever, daemon=True).start()
        self.base = f'http://127.0.0.1:{self.server_port}/'

    def wait(self, size):
        with self.lock:
            now = time.monotonic()
            self.free = max(now, self.free) + size / self.rate
            delay = self.free - now
        time.sleep(delay)


class SlowHandler(http.server.SimpleHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      '.js': 'text/javascript', '.wasm': 'application/wasm'}

    def log_message(self, *args):
        pass

    def do_GET(self):
        server, path = self.server, Path(self.translate_path(self.path))
        path = path / 'index.html' if (path / 'index.html').is_file() else path
        server.asked.append(self.path)
        time.sleep(LATENCY)
        refused = server.refuse and re.search(server.refuse, self.path)
        if refused or not path.is_file():
            self.send_response(503 if refused else 404)
            self.send_header('Content-Length', '0')
            self.end_headers()
            return
        if path not in server.packed:
            server.packed[path] = gzip.compress(path.read_bytes(), 6)
        body = server.packed[path]
        self.send_response(200)
        self.send_header('Content-Type', self.guess_type(str(path)))
        self.send_header('Content-Encoding', 'gzip')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        if server.cut and re.search(server.cut, self.path):
            body = body[:len(body) // 2]
            self.close_connection = True
        try:
            if server.stall and re.search(server.stall[0], self.path):   # once: a worker may ask for the file again
                (at, seconds), server.stall = server.stall[1:], None
                self.wfile.write(body[:at])
                time.sleep(seconds)
                server.resumed, body = time.monotonic(), body[at:]
            pause = server.crawl[1] / (len(body) / 1024) if server.crawl and re.search(server.crawl[0], self.path) else 0
            for at in range(0, len(body) if pause else 0, 1024):
                time.sleep(pause)
                self.wfile.write(body[at:at + 1024])
            for at in range(len(body) if pause else 0, len(body), 4096):
                server.wait(len(body[at:at + 4096]))
                self.wfile.write(body[at:at + 4096])
        except (BrokenPipeError, ConnectionResetError):
            pass


def fresh(browser):
    page = browser.new_context(viewport={'width': 1100, 'height': 800}).new_page()
    page.set_default_timeout(WAIT)
    page.errors = []
    page.on('pageerror', lambda error: page.errors.append(str(error)))
    page.add_init_script(RECORD)
    return page


def ring(page, name):
    """It waited 0.3 seconds, turned once, and went."""
    page.wait_for_timeout(300)
    seen = page.evaluate('ringSeen')
    on = [entry for entry in seen if entry['on']]
    check(f'{name}: the ring turned until the calculator was there', len(on) == 1 and not seen[-1]['on'], seen)
    if on:
        check(f'{name}: no ring in the first 0.3 seconds', on[0]['at'] - (seen[0]['at'] if len(seen) > 1 else 0) >= 250, seen)
        print(f"       from {on[0]['at'] / 1000:.1f} to {seen[-1]['at'] / 1000:.1f} s", flush=True)


def failure(page, name, text, buttons, output):
    page.wait_for_function("() => { const f = document.getElementById('face-failed'); return f && !f.hidden; }")
    page.wait_for_timeout(400)
    state = page.evaluate(LOOK)
    page.screenshot(path=output / f'loading-{name}.png')
    check(f'{name}: the message says what is missing', re.search(text, state['failed']) and not state['ring'], state)
    check(f'{name}: its buttons', state['buttons'] == buttons, state)
    check(f'{name}: it is said once', state['toast'] == '', state)
    box = page.locator('#face-failed').bounding_box()
    check(f'{name}: inside the page', box['x'] >= 0 and box['y'] >= 0 and box['x'] + box['width'] <= 1100, box)


CURRENT = 'window.nonpareilTest && window.nonpareilTest.currentModel'
AGAIN, BOTH = ['Try again'], ['Try again', 'Dismiss']


def running(model, more='true'):
    return f"() => {CURRENT} === '{model}' && {more} && !document.getElementById('face-frame').hasAttribute('data-loading')"


def choose(page, control, value):
    page.evaluate("""([id, value]) => { const list = document.getElementById(id); list.value = value;
      if (list.value !== value) throw new Error(value + ' is not in ' + id);
      list.dispatchEvent(new Event('change', {bubbles: true})); }""", [control, value])


def website(browser, folder, output):
    server = SlowServer(folder)
    page = fresh(browser)
    page.goto(server.base + '#15c', wait_until='commit')
    page.wait_for_function("() => globalThis.ringSeen?.some(entry => entry.on)")
    page.screenshot(path=output / 'loading-start.png')
    page.wait_for_function(running('15c'))
    ring(page, 'start')

    page.evaluate('ringSeen.length = 0')
    choose(page, 'model-select', '41cx')
    page.wait_for_function("() => globalThis.ringSeen?.some(entry => entry.on)")
    page.screenshot(path=output / 'loading-change.png')
    check('change: the old calculator runs on meanwhile', page.evaluate(CURRENT) == '15c')
    page.wait_for_function(running('41cx', "document.getElementById('face-loading').hidden"))
    ring(page, 'change')

    server.refuse = r'faceplates/97.*\.face'
    choose(page, 'model-select', '97')
    failure(page, 'change-fails', r'^The HP-97 could not be loaded\. .*97.*\.face: HTTP 503', BOTH, output)
    check('change-fails: the old calculator is still there', page.evaluate(CURRENT) == '41cx')
    check('change-fails: and named in the list', page.evaluate("document.getElementById('model-select').value") == '41cx')
    server.refuse = None
    page.locator('#face-failed button').first.click()
    page.wait_for_function(running('97'))
    check('change-fails: Try again opens it', page.locator('#face-failed').is_hidden())

    server.refuse = r'16c.*\.ncd'
    choose(page, 'model-select', '16c')
    failure(page, 'rom-fails', r'^The HP-16C could not be loaded\. .*16c\.ncd: HTTP 503', BOTH, output)
    page.locator('#face-failed button').last.press('Enter')
    check('rom-fails: Dismiss goes back to the calculator', page.locator('#face-failed').is_hidden() and
          page.evaluate(CURRENT) == '97' and page.evaluate("document.activeElement.id") == 'face')
    server.refuse = None

    server.rate = 1000000
    choose(page, 'model-select', '15c')
    page.wait_for_function(running('15c'))
    other = other_face(page)
    server.refuse = re.escape(f'15c-{other}/')
    choose(page, 'variant-select', other)
    failure(page, 'faceplate-fails', r'^This faceplate could not be loaded\. ', BOTH, output)
    server.refuse = None
    page.locator('#face-failed button').first.click()
    page.wait_for_function('skin => window.nonpareilTest.currentSkin === skin', arg=other)
    check('faceplate-fails: Try again puts it on', page.locator('#face-failed').is_hidden())
    check('no page errors', not page.errors, page.errors)
    page.context.close()


MESSAGE = """() => [document.getElementById('page-failed'), document.getElementById('face-failed')]
  .filter(box => box && !box.hidden).map(box => box.innerText).join()"""
WHERE = """() => ({state: document.readyState, elements: document.getElementsByTagName('*').length, body: !!document.body,
  sheet: !!document.querySelector('link[rel="stylesheet"]')?.sheet, script: typeof faceFailed, end: !!document.getElementById('page-end'),
  shown: document.body?.innerText.slice(0, 200), finished: performance.getEntriesByType('resource').map(e => e.name.split('/').pop())})"""
RING = """() => { const ring = document.getElementById('face-loading');
  return !!ring && getComputedStyle(ring).display !== 'none' && getComputedStyle(ring).visibility !== 'hidden'; }"""
# The ring stays hidden for its first 0.3 seconds. Before the page's first frame Firefox calls it visible
# all the same, so it turns only when it has been there in every frame for half a second.
TURNS = """() => { const last = globalThis.ringSeen?.at(-1);
  return !!last?.on && performance.now() - ringSeen.began - last.at > 500; }"""


HASH = '#15c'
RUNS = running('15c')


def slow_pages(browser, folder):
    """A line that is only slow, and pages that stop for a while and go on, all at once: 3500 bytes
    end before the script beside the ring, 9000 behind it."""
    began, pages = time.monotonic(), []
    for name, rate, stall in (('slow line', 5000, None), ('early stop', 125000, 3500), ('later stop', 125000, 9000)):
        server = SlowServer(folder, rate)
        if stall:
            server.stall = (r'^/(index\.html)?$', stall, 24 if stall == 3500 else 28)
        page = fresh(browser)
        page.goto(server.base + '#15c', wait_until='commit')
        pages.append((name, server, page))
    for name, server, page in pages[1:]:
        page.wait_for_function(f"() => ({MESSAGE})().includes('the connection was interrupted')")
        early = page.locator('#page-failed').count()
        check(f'{name}: the message comes while it stands', server.resumed is None and early == (name == 'early stop') and
              not page.evaluate(RING), (server.resumed, early))
        page.wait_for_function(f"() => !({MESSAGE})() && ({RING})()")
        took = time.monotonic() - server.resumed
        check(f'{name}: it goes when the page goes on, and the ring turns', took < 4, took)
    page = pages[0][2]
    while time.monotonic() - began < 45:
        page.wait_for_timeout(500)
        if page.evaluate(MESSAGE):
            break
    check('slow line: the ring, no message', not page.evaluate(MESSAGE) and page.evaluate(RING), page.evaluate(MESSAGE))
    page.context.close()
    for name, server, page in pages[1:]:
        page.wait_for_function(running('15c'))
        page.wait_for_timeout(400)
        check(f'{name}: then the calculator, without a message', not page.evaluate(MESSAGE) and not page.evaluate(RING))
        page.evaluate('ringSeen.length = 0')
        choose(page, 'model-select', '41cx')
        page.wait_for_function('() => ringSeen.some(entry => entry.on)')
        check(f'{name}: the ring turns at the next change', True)
        page.context.close()


def late(browser, folder):
    """The answer to a choice that another one has replaced: no message, no ring."""
    server = SlowServer(folder, 5000000)
    page = fresh(browser)
    page.goto(server.base + '#15c', wait_until='commit')
    page.wait_for_function(running('15c'))
    held = []

    def under_way():
        page.wait_for_function(RING)
        until = time.monotonic() + 30
        while not held and time.monotonic() < until:
            page.wait_for_timeout(50)

    def hold(pattern):
        held.clear()
        page.route(re.compile(pattern), lambda route: held.append(route))

    def answer(name):
        check(f'{name}: no ring once the choice is made', page.locator('#face-loading').is_hidden())
        check(f'{name}: something was under way', len(held) > 0)
        for route in held:
            route.fulfill(status=503, body='')
        page.wait_for_timeout(700)
        check(f'{name}: the late failure says nothing', not page.evaluate(MESSAGE), page.evaluate(MESSAGE))
        page.unroute_all()

    face = other_face(page)
    hold(re.escape(f'15c-{face}/'))
    choose(page, 'variant-select', face)
    under_way()
    choose(page, 'model-select', '16c')
    page.wait_for_function(running('16c'))
    answer('faceplate, then another calculator')

    hold(r'calculators/12c/')
    choose(page, 'model-select', '12c')
    under_way()
    choose(page, 'model-select', '16c')
    answer('another calculator, then back')
    check('late: the calculator is still there', page.evaluate(CURRENT) == '16c')
    check('late: no page errors', not page.errors, page.errors)
    page.context.close()


def other_face(page):
    """A second faceplate of the calculator that runs; the check needs one."""
    faces = page.evaluate("[...document.getElementById('variant-select').options].map(o => o.value)")
    current = page.evaluate('window.nonpareilTest.currentSkin')
    return next(face for face in faces if face and face != current and not face.startswith('__'))


def starts(browser, folder, output):
    """Each file whose absence stops the start."""
    server = SlowServer(folder, 2000000)
    for name, pattern, text in (
            ('script', r'/app(?:-[a-f0-9]{16})?\.js', r'app(?:-[a-f0-9]{16})?\.js could not be loaded'),
            ('checksums', r'SHA256SUMS|assets-[a-f0-9]{16}\.txt', r'SHA256SUMS|assets-[a-f0-9]{16}\.txt'),
            ('engine', r'\.wasm', r'^The calculator could not be started\. .*nonpareil_js\.wasm'),
            ('models', r'models\.json', r'models\.json: HTTP 503'),
            ('face', r'15c.*\.face', r'^The HP-15C could not be loaded\. .*\.face: HTTP 503'),
            ('rom', r'15c.*\.ncd', r'^The HP-15C could not be loaded\. .*\.ncd: HTTP 503')):
        page = fresh(browser)
        server.refuse = pattern
        page.goto(server.base + '#15c', wait_until='commit')
        failure(page, f'start-{name}', text, AGAIN, output)
        if name in ('script', 'rom'):
            server.refuse = None
            page.locator('#face-failed button').first.click()
            page.wait_for_function(running('15c'))
            check(f'start-{name}: Try again starts the calculator', page.locator('#face-failed').is_hidden())
        page.context.close()
    server.refuse, server.cut = None, r'^/(index\.html)?$'
    page = fresh(browser)
    page.goto(server.base + '#15c', wait_until='commit')
    # It breaks off before the stylesheet has come: Chromium then runs none of the scripts behind that.
    box = page.locator('#page-failed, #face-failed:not([hidden])')
    box.wait_for()
    page.screenshot(path=output / 'loading-start-cut.png')
    check('start-cut: the message says so', 'the connection was interrupted' in box.inner_text(), box.inner_text())
    check('start-cut: in place of the ring', page.locator('#face-loading').is_hidden())
    server.cut = None
    box.locator('button', has_text='Try again').click()
    page.wait_for_function(running('15c'))
    check('start-cut: Try again starts the calculator', page.locator('#page-failed, #face-failed:not([hidden])').count() == 0)
    page.context.close()


STANDS = 75   # seconds a file stands still; the page may turn its ring for 60


def every_file(browser, folder, output):
    """Everything the page asks for before the first picture, each missing, cut in the middle and standing
    still: the calculator comes, or a message with Try again in place of the ring; and a file that comes
    late after all takes the message back. Prints what is shown and after how many seconds."""
    first = SlowServer(folder, 5000000)
    page = fresh(browser)
    page.goto(first.base + HASH, wait_until='commit')
    page.wait_for_function(RUNS)
    page.context.close()
    asked = list(dict.fromkeys(path.split('?')[0] for path in first.asked))
    check(f'files: the page asks for {len(asked)} before the first picture', len(asked) > 5, asked)
    # The overlays and the places where a faceplate pac may be are many alike: the first of each kind.
    kinds = {}
    for path in asked:
        many = re.match(r'/(overlays)/.*\.nov$|/.*(faceplate-pacs)/', path, re.I)
        kinds.setdefault((many.group(1) or 'pac', path.endswith('/')) if many else path, path)
    asked = list(kinds.values())
    print(f'       {len(asked)} of them are tried', flush=True)

    def group(cases):
        """[(name, server, page, opened, ends)], all at the same time; then what each shows first."""
        waiting, shown = [], {}
        for name, path, how in cases:
            server = SlowServer(folder, 5000000)
            pattern = rf'^{re.escape(path)}(\?|$)'
            if how == 'missing':
                server.refuse = pattern
            elif how == 'cut':
                server.cut = pattern
            else:
                server.stall = (pattern, 3500 if path == '/' else 0, STANDS)
                if how == 'still, page cut':
                    server.cut = r'^/$'
            page = fresh(browser)
            page.goto(server.base + HASH, wait_until='commit')
            waiting.append((name, server, page, time.monotonic()))
        pages, until = list(waiting), time.monotonic() + 100
        while waiting and time.monotonic() < until:
            for case in list(waiting):
                name, server, page, opened = case
                message = page.evaluate(MESSAGE)
                if message or page.evaluate(RUNS):
                    shown[name] = (' '.join(message.split()) or 'the calculator', time.monotonic() - opened, server.resumed)
                    waiting.remove(case)
            time.sleep(.25)
        for name, server, page, opened in waiting:
            check(f'{name}: a message or the calculator', False, page.evaluate(WHERE))
        return [(name, server, page) for name, server, page, _ in pages if name in shown], shown

    for how in ('missing', 'cut', 'still'):
        # The page itself missing is the server's answer; no script of ours is there to show anything.
        cases = [(f'{how} {path}', path, how) for path in asked if (how, path) != ('missing', '/')]
        if how == 'still':
            cases.append(('still /style.css, page cut', '/style.css', 'still, page cut'))
        for start in range(0, len(cases), 12):
            pages, shown = group(cases[start:start + 12])
            for name, server, page in pages:
                text, seconds, resumed = shown[name]
                message = text != 'the calculator'
                if message:
                    page.wait_for_timeout(100)
                # Only the message that something is missing takes the ring's place.
                right = page.evaluate(RING) == ('unusually long' in text) or 'style.css' in name
                check(f'{name}: {text} ({seconds:.0f} s)', not message or 'Try again' in text and right, text)
                if how == 'still':
                    check(f'{name}: while it stands', resumed is None, resumed)
            for name, server, page in pages:
                if shown[name][0] != 'the calculator' and how == 'still' and not server.cut:
                    try:
                        page.wait_for_function(f"() => ({RUNS})() && !({MESSAGE})() && !({RING})()", timeout=60000)
                        check(f'{name}: it comes after all, the message goes', True)
                    except Exception:
                        check(f'{name}: it comes after all, the message goes', False, page.evaluate(WHERE))
                elif server.cut and how == 'still':
                    page.wait_for_function(f"() => ({MESSAGE})().includes('the connection was interrupted')")
                    check(f'{name}: and a message at the end', True)
                page.context.close()

    largest = max(first.packed, key=lambda path: len(first.packed[path]))
    server = SlowServer(folder, 5000000)
    server.crawl = (rf'/{re.escape(largest.name)}(\?|$)', 90)
    page = fresh(browser)
    page.goto(server.base + HASH, wait_until='commit')
    page.wait_for_function(TURNS)
    texts, began = set(), time.monotonic()
    while page.evaluate(RING) and time.monotonic() - began < 150:
        texts.add(' '.join(page.evaluate(MESSAGE).split()))
        page.wait_for_timeout(500)
    took = time.monotonic() - began
    check(f'slow {largest.name}: the ring turns all the {took:.0f} s and nothing false is said', took > 80 and
          all(not text or 'If the connection is only slow, it goes on by itself.' in text for text in texts), texts)
    page.wait_for_function(RUNS)
    page.wait_for_timeout(600)
    check(f'slow {largest.name}: then the calculator alone', not page.evaluate(MESSAGE) and not page.evaluate(RING))
    page.context.close()


def lite(browser, folder, output):
    server = SlowServer(folder)
    names = [name for name in ('15c', '41cx', '75c') if (folder / f'{name}.html').is_file()]
    for name in names:
        page = fresh(browser)
        page.goto(f'{server.base}{name}.html', wait_until='commit')
        page.wait_for_function("() => document.body?.dataset.ready === 'true'")
        ring(page, f'lite {name}')
        check(f'lite {name}: no page errors', not page.errors, page.errors)
        page.context.close()
    server.cut = r'\.html'
    page = fresh(browser)
    page.goto(f'{server.base}{names[0]}.html', wait_until='commit')
    failure(page, 'lite-cut', 'the connection was interrupted', AGAIN, output)
    page.context.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--web', type=Path, default=BUILD)
    parser.add_argument('--lite', type=Path)
    parser.add_argument('--part', choices=('changes', 'starts', 'slow', 'files'), help="only this part of the website's check")
    parser.add_argument('--browser', choices=('chromium', 'firefox'), help='for --part files; both without it')
    parser.add_argument('--output', type=Path, default=BUILD / 'loading-pictures')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with chromium() as browser:
        if args.lite:
            lite(browser, args.lite, args.output)
        else:
            if not any(original(p.name) == 'nonpareil_js.wasm' for p in args.web.glob('nonpareil_js*.wasm')):
                sys.exit(f'{args.web}/nonpareil_js.wasm missing; see README-web.md')
            if args.part in (None, 'starts'):
                starts(browser, args.web, args.output)
            if args.part in (None, 'changes'):
                website(browser, args.web, args.output)
                late(browser, args.web)
            if args.part in (None, 'slow'):
                slow_pages(browser, args.web)
            if args.part in (None, 'files') and args.browser != 'firefox':
                every_file(browser, args.web, args.output)
    if not args.lite and args.part in (None, 'files') and args.browser != 'chromium':
        with firefox() as browser:
            print('Firefox', flush=True)
            every_file(browser, args.web, args.output)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
