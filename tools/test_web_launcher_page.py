#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The standalone launcher page for the planned
emulators.hpcalc.org root (launcher/index.html), verified in a local staging
directory — the page plus placeholder nonpareil/ and saturn/ app folders,
served from a nested path so only relative references can work. Checks the
two links, the exact application names, the graphics, keyboard access, a
responsive layout at wide and narrow widths, and the generated model lists.

    python3 tools/test_web_launcher_page.py [--output DIR]
"""
import contextlib
import shutil
import socket
import subprocess
import sys
import tempfile
import urllib.request
from pathlib import Path

from web_test_support import Checks, chromium

check = Checks()
ROOT = Path(__file__).resolve().parents[1]
LAUNCHER = ROOT / 'launcher'


@contextlib.contextmanager
def serve(directory):
    with socket.socket() as s:
        s.bind(('127.0.0.1', 0))
        port = s.getsockname()[1]
    server = subprocess.Popen(
        [sys.executable, '-m', 'http.server', str(port), '--bind', '127.0.0.1',
         '--directory', str(directory)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        base = f'http://127.0.0.1:{port}'
        for _ in range(50):
            try:
                urllib.request.urlopen(base + '/', timeout=2).close()
                break
            except OSError:
                import time
                time.sleep(0.1)
        yield base
    finally:
        server.terminate()
        server.wait()


def main():
    import argparse
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--output', type=Path,
                        default=ROOT / 'doc' / 'native' / 'evidence' /
                        'web-launcher-page')
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp) / 'staging'
        root = stage / 'root'
        (stage / 'root').mkdir(parents=True)
        for item in LAUNCHER.iterdir():
            if item.is_file() or item.is_dir():
                shutil.copytree(item, root / item.name,
                                dirs_exist_ok=True) if item.is_dir() \
                    else shutil.copyfile(item, root / item.name)
        for app, marker in (('nonpareil', 'nonpareil-web placeholder'),
                            ('saturn', 'emu-web placeholder')):
            (root / app).mkdir()
            (root / app / 'index.html').write_text(
                f'<!DOCTYPE html><title>{app}</title>{marker}')
        with serve(stage) as base:
            url = base + '/root/'
            with chromium() as browser:
                page = browser.new_context(
                    viewport={'width': 1400, 'height': 900}).new_page()
                errors = []
                page.on('pageerror', lambda e: errors.append(str(e)))
                page.goto(url)
                check('title', 'HP calculator emulators' in page.title(),
                      page.title())
                # The exact names, and the two relative links only.
                names = page.locator('section.app h2').all_text_contents()
                links = page.locator('a.open').evaluate_all(
                    'as => as.map(a => [a.textContent.trim(), a.getAttribute("href")])')
                check('exact-names-and-relative-links',
                      names == ['nonpareil-web', 'emu-web'] and
                      links == [['Open nonpareil-web', 'nonpareil/'],
                                ['Open emu-web', 'saturn/']], (names, links))
                # The graphics are the project's own screenshots, and they
                # load through relative paths from the nested mount.
                images = page.locator('img').evaluate_all(
                    'is => is.map(i => [i.getAttribute("src"), i.naturalWidth > 0])')
                check('screenshots-load-relatively',
                      len(images) == 5 and all(ok for _src, ok in images), images)
                # The model lists are present and complete enough to be the
                # generated ones (36 nonpareil models, 27 emu-web models at
                # the time of writing; counts are read from the page itself).
                totals = page.locator('p.total').all_text_contents()
                check('model-lists-present',
                      len(totals) == 2 and
                      all(t.endswith('models') and
                          int(t.split()[0]) >= 20 for t in totals), totals)
                chips = page.locator('.chip').count()
                check('models-listed-as-chips', chips >= 60, chips)
                # Page resources and same-site navigation stay relative; the
                # only absolute URLs are the deliberate external credits.
                urls = page.evaluate("""() => ({
                  resources: [...document.querySelectorAll('[src]')]
                    .map(e => e.getAttribute('src')),
                  local: [...document.links]
                    .filter(a => !a.closest('ul.credits, footer'))
                    .map(a => a.getAttribute('href')),
                  credit: [...document.querySelectorAll('ul.credits a, footer a')]
                    .map(a => a.getAttribute('href'))})""")
                check('same-origin-page',
                      all(not u.startswith(('/', 'http:', 'https:'))
                          for u in urls['resources'] + urls['local']) and
                      urls['credit'] and
                      all(u.startswith('https://') for u in urls['credit']), urls)
                # Keyboard access: Tab reaches both open links, and Enter
                # follows each (the placeholders answer). The second open
                # link is no longer the second tab stop — the downloads and
                # credits sit between — so walk to it.
                page.keyboard.press('Tab')
                first = page.evaluate("""(() => {
                  const a = document.activeElement;
                  return a && a.classList.contains('open') ?
                    a.textContent.trim() : (a.id || a.tagName); })()""")
                check('tab-reaches-the-first-open-link',
                      first == 'Open nonpareil-web', first)
                page.keyboard.press('Enter')
                page.wait_for_url('**/root/nonpareil/')
                page.wait_for_load_state()
                check('enter-opens-nonpareil-web',
                      page.url.endswith('/root/nonpareil/') and
                      'nonpareil-web placeholder' in page.content(), page.url)
                page.goto(url)
                page.wait_for_timeout(150)
                page.keyboard.press('Tab')
                for _ in range(20):
                    if page.evaluate(
                            'document.activeElement.getAttribute("href")'
                            ' === "saturn/"'):
                        break
                    page.keyboard.press('Tab')
                second = page.evaluate(
                    'document.activeElement.textContent.trim()')
                check('tab-reaches-the-second-open-link',
                      second == 'Open emu-web', second)
                page.keyboard.press('Enter')
                page.wait_for_url('**/root/saturn/')
                page.wait_for_load_state()
                check('enter-opens-emu-web',
                      page.url.endswith('/root/saturn/') and
                      'emu-web placeholder' in page.content(), page.url)
                page.goto(url)
                page.wait_for_timeout(150)
                # Wide: the two applications sit side by side; narrow: they
                # stack, nothing overflows the viewport, images shrink.
                for width, height in ((1400, 900), (900, 1000), (480, 800)):
                    page.set_viewport_size({'width': width, 'height': height})
                    page.wait_for_timeout(200)
                    state = page.evaluate("""() => ({
                      columns: getComputedStyle(document.querySelector('main'))
                        .gridTemplateColumns.split(' ').length,
                      overflow: document.documentElement.scrollWidth >
                        document.documentElement.clientWidth + 1,
                      imageFits: [...document.images]
                        .every(i => i.getBoundingClientRect().right <=
                          document.documentElement.clientWidth + 1)})""")
                    check(f'{width}-responsive',
                          state['columns'] == (2 if width >= 1000 else 1) and
                          not state['overflow'] and state['imageFits'], state)
                page.set_viewport_size({'width': 1400, 'height': 900})
                page.screenshot(path=str(args.output / 'launcher-wide.png'))
                page.set_viewport_size({'width': 480, 'height': 800})
                page.screenshot(path=str(args.output / 'launcher-narrow.png'))
                check('no-page-errors', not errors, errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
