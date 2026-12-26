#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A new web release replaces what browsers cached after one normal reload.

The server answers as the portal's Apache host does: scripts, styles, icons and images
with Cache-Control: max-age=604800 (a week without asking), every other file with only
Last-Modified, which a browser keeps for a tenth of the file's age without asking. The
files of the first release are dated 20 days back, as on a host where a release has
been for a while.

1. OLD (an earlier web archive) opens the HP-15C in Chromium with a disk cache.
2. The directory is replaced by CANDIDATE, its 15C faces given a magenta block (and
   their SHA256SUMS lines updated, as a release's would be). After one reload the
   block must show.
3. A second reload keeps the immutable files. Files opened by the script under
   their content hashes stay in the cache. Editable files are fetched again.

4. Files a user adds and then changes are read as they are now: a faceplate pac (the
   candidate's own 15C faces as one) is put beside index.html (and indexed with serve.py --index-pacs, as the
   archive's README says for a static host) and an HP-41 overlay is added to overlays/41/; after a
   reload both appear. Then the pac's 15C faces gain a cyan block and the overlay is
   renamed; after a reload both changes show.

--control takes the hash out of both archives' requests, the runtime's excepted, and expects the stale face: the
fault this guards against. Run it too, or a pass proves nothing.

    python3 tools/test_web_cache_busting.py --old OLD.zip --candidate NEW.zip --work DIR
        [--control]
"""
import argparse
import functools
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import threading
import time
import zipfile
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit

from PIL import Image
from playwright.sync_api import sync_playwright
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
from web_test_support import without_hashes  # noqa: E402
from web_assets import named, original  # noqa: E402

WEEK = ('.js', '.css', '.ico', '.png', '.jpg', '.gif', '.svg', '.webp')
FACES = ('faceplates/15c-adaptive/15c.face', 'faceplates/15c-adaptive/15c-portrait.face')
MARK = b'\n# Cache test: a magenta block over the case.\nrect 0 0 600 400 fill #ff00ff\n'
USER_MARK = b'\n# Cache test: the user changed this pac.\nrect 0 0 600 400 fill #00ffff\n'
PAC = 'faceplate-pacs/user/15c-user'
PAC_FACES = (f'{PAC}/15c.face', f'{PAC}/15c-portrait.face')
AGE = 20 * 86400


class Host(SimpleHTTPRequestHandler):
    log = []

    def end_headers(self):
        if urlsplit(self.path).path.endswith(WEEK):
            self.send_header('Cache-Control', 'max-age=604800, public')
        super().end_headers()

    def log_request(self, code='-', size='-'):
        Host.log.append((urlsplit(self.path).path, urlsplit(self.path).query, int(code)))

    def log_message(self, *args):
        pass


def deploy(archive, site, age, mark, control):
    if site.exists():
        shutil.rmtree(site)
    with zipfile.ZipFile(archive) as z:
        z.extractall(site)
    if mark:
        # Make the changed files a consistent new release, including the pinned list.
        index = site / 'index.html'
        catalog = site / 'models.json'
        digest = json.loads(catalog.read_bytes())['web_assets']
        asset_file = site / f'assets-{digest[:16]}.txt'
        listing = asset_file.read_text()
        paths = {original(n): n for n in z.namelist()}
        for name in FACES:
            path = site / paths[name]
            old = path.read_bytes()
            data = old + MARK
            path.unlink()
            (site / named(name, data)).write_bytes(data)
            listing = listing.replace(hashlib.sha256(old).hexdigest() + '  ' + name,
                                      hashlib.sha256(data).hexdigest() + '  ' + name)
        asset_file.unlink()
        (site / named('assets.txt', listing.encode())).write_text(listing)
        for path in (catalog, index):
            path.write_text(path.read_text().replace(digest, hashlib.sha256(listing.encode()).hexdigest()))
        (site / 'SHA256SUMS').write_text(''.join(
            f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(site).as_posix()}\n'
            for p in sorted(site.rglob('*')) if p.is_file() and p != site / 'SHA256SUMS'))
    if control:
        without_hashes(site, runtime=False)
    stamp = time.time() - age
    for path in site.rglob('*'):
        os.utime(path, (stamp, stamp))


def count(page, shot, test):
    page.locator('#face').screenshot(path=str(shot))
    with Image.open(shot) as image:
        data = image.convert('RGB').tobytes()
    return sum(1 for i in range(0, len(data), 3) if test(data[i], data[i + 1], data[i + 2]))


def magenta(page, shot):
    return count(page, shot, lambda r, g, b: r > 200 and g < 60 and b > 200)


def cyan(page, shot):
    return count(page, shot, lambda r, g, b: r < 60 and g > 200 and b > 200)


def user_files(page, site, args, record):
    def look(step):
        page.reload()
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
        page.evaluate("window.nonpareilTest.openModel('41cx', 'adaptive')")
        page.wait_for_function("window.nonpareilTest.currentModel === '41cx'", timeout=60000)
        page.wait_for_timeout(500)
        menu = page.locator('#overlay-menu').text_content() or ''
        page.evaluate("window.nonpareilTest.openModel('15c', 'pac-user')")
        page.wait_for_function("window.nonpareilTest.currentModel === '15c' && "
                               "window.nonpareilTest.currentSkin === 'pac-user'", timeout=60000)
        page.wait_for_timeout(1500)
        return menu, cyan(page, args.work / f'user-{step}.png')

    shutil.copytree(site / 'faceplates/15c-adaptive', site / PAC)
    for path in (site / PAC).iterdir():
        path.rename(path.with_name(original(path.name)))
    for name in FACES:      # as before the mark
        face = site / PAC / Path(name).name
        face.write_bytes(face.read_bytes().removesuffix(MARK))
    (site / PAC).parent.joinpath('manifest.xml').write_text(
        '<faceplate-pac version="1" id="user" title="User">\n  <face model="15c"/>\n</faceplate-pac>\n')
    # As the archive's README says for a pac other than Classic and Photo on a static host.
    subprocess.run([sys.executable, 'serve.py', '--index-pacs'], cwd=site, check=True,
                   stdout=subprocess.DEVNULL)
    # An HP-41 overlay goes in the 41 family's folder and is listed in that family.
    nov = site / 'overlays' / '41' / 'user-test.nov'
    nov.write_text((site / 'overlays' / '41' / 'alpha.nov').read_text().replace('name "Alpha"', 'name "User Test"', 1))
    index = site / 'overlays' / 'overlays.xml'
    index.write_text(index.read_text().replace('<family name="41">',
                                               '<family name="41">\n    <overlay file="41/user-test.nov"/>', 1))
    menu, shown = look('added')
    record('user-overlay-added', 'User Test' in menu, menu=menu[:120])
    record('user-pac-shown', shown == 0, cyan_pixels=shown)

    time.sleep(1.2)    # a later modification time, to the second
    for name in PAC_FACES:
        with (site / name).open('ab') as stream:
            stream.write(USER_MARK)
    nov.write_text(nov.read_text().replace('name "User Test"', 'name "User Test Changed"', 1))
    menu, shown = look('changed')
    record('user-overlay-change-seen', 'User Test Changed' in menu, menu=menu[:120])
    record('user-pac-change-seen', shown > 10000, cyan_pixels=shown)


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--old', type=Path, required=True)
    parser.add_argument('--candidate', type=Path, required=True)
    parser.add_argument('--work', type=Path, required=True, help='empty scratch directory; results.json is written here')
    parser.add_argument('--control', action='store_true')
    args = parser.parse_args()
    args.work.mkdir(parents=True, exist_ok=True)
    site = args.work / 'site'
    results = []

    def record(name, passed, **detail):
        results.append(dict(name=name, passed=passed, **detail))
        (args.work / 'results.json').write_text(json.dumps(results, indent=2))
        print(('PASS ' if passed else 'FAIL ') + name, json.dumps(detail)[:400], flush=True)

    deploy(args.old, site, AGE, mark=False, control=args.control)
    server = ThreadingHTTPServer(('127.0.0.1', 0), functools.partial(Host, directory=str(site)))
    threading.Thread(target=server.serve_forever, daemon=True).start()
    url = f'http://127.0.0.1:{server.server_port}/'
    try:
        with sync_playwright() as pw, tempfile.TemporaryDirectory() as profile:
            exe = sorted((Path.home() / '.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
            context = pw.chromium.launch_persistent_context(profile, executable_path=str(exe),
                                                            viewport={'width': 1300, 'height': 900})
            page = context.pages[0] if context.pages else context.new_page()
            errors = []
            page.on('pageerror', lambda e: errors.append(str(e)))

            def ready():
                page.wait_for_function("window.nonpareilTest && window.nonpareilTest.currentModel === '15c'",
                                       timeout=60000)
                page.wait_for_timeout(1500)

            page.goto(url)
            page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
            page.locator('#model-select').select_option('15c')
            ready()
            record('old-release-shows-15c', magenta(page, args.work / 'old.png') == 0)

            # A new release with changed 15C faces.
            deploy(args.candidate, site, 0, mark=True, control=args.control)
            requests = []
            page.on("request", lambda request: requests.append(urlsplit(request.url).path[1:]))
            Host.log.clear()
            page.reload()
            ready()
            shown = magenta(page, args.work / 'after-one-reload.png')
            downloaded = sorted(path for path, _query, code in Host.log if code == 200)
            if args.control:
                record('control-without-hashes-keeps-stale-face', shown == 0, magenta_pixels=shown,
                       face_requests=[e for e in Host.log if e[0].endswith('.face')])
                # The change itself is visible: a browser with nothing cached shows it.
                fresh = pw.chromium.launch(executable_path=str(exe))
                other = fresh.new_page(viewport={'width': 1300, 'height': 900})
                other.goto(url)
                other.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
                other.locator('#model-select').select_option('15c')
                other.wait_for_function("window.nonpareilTest.currentModel === '15c'", timeout=60000)
                other.wait_for_timeout(1500)
                fresh_shown = magenta(other, args.work / 'control-uncached.png')
                record('control-change-visible-without-cache', fresh_shown > 10000, magenta_pixels=fresh_shown)
                fresh.close()
            else:
                printer = [path for path in requests if original(path) == 'HPprinter.ttf']
                packaged = next(site.glob('HPprinter-*.ttf'))
                record('printer-font-by-hash', set(printer) == {named('HPprinter.ttf', packaged.read_bytes())} and
                       page.evaluate("Array.from(document.fonts).some(f => f.family === 'HPprinter' && f.status === 'loaded')"),
                       requests=printer)
                record('new-face-after-one-reload', shown > 10000, magenta_pixels=shown,
                       downloaded=len(downloaded))
                record('changed-face-asked-by-hash',
                       any(original(path[1:]) == FACES[0] and path[1:] != FACES[0] and not query and code == 200
                           for path, query, code in Host.log),
                       face_requests=[e for e in Host.log if e[0].endswith('.face')])

                # User-editable files are always fetched. Immutable assets stay in the cache.
                Host.log.clear()
                page.reload()
                ready()
                again = magenta(page, args.work / 'after-second-reload.png')
                record('second-reload-keeps-cached-assets',
                       not [e for e in Host.log if e[2] == 200 and original(e[0][1:]) != e[0][1:]] and again > 10000,
                       requests=Host.log[:], magenta_pixels=again)
                # A URL that carries its hash is answered from the cache without asking the host.
                from_page = ('app.js', 'style.css', 'favicon.ico', 'version.js', 'DejaVuSansMono.ttf')
                asked = [e for e in Host.log if original(e[0][1:]) != e[0][1:] and original(e[0][1:]) not in from_page]
                record('second-reload-hashed-files-not-requested', not asked, hashed_requests=asked)
                user_files(page, site, args, record)
            record('no-page-errors', not errors, errors=errors[:5])
            context.close()
    finally:
        server.shutdown()
        server.server_close()
    failed = [r['name'] for r in results if not r['passed']]
    print(f'{len(results) - len(failed)} passed, {len(failed)} failed')
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
