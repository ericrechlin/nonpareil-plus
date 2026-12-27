#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install and remove a pac in a temporary extracted web distribution."""
import argparse
from contextlib import contextmanager
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
import io
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from threading import Thread
import xml.etree.ElementTree as ET
import zipfile

from PIL import Image

from faceplate_pac import pac_version
from web_test_support import chromium


def classic_zoom(browser, base, photo):
    # Compare screen pixels after browser compositing, including a fractional
    # DPR. This opaque area covers the HP-35 keyboard, clear of the live LCD.
    keys = (24, 140, 291, 555)
    reference = photo.convert('RGB').crop(keys)
    for dpr in (1, 1.25, 2):
        page = browser.new_page(viewport={'width': 1400, 'height': 1500},
                                device_scale_factor=dpr)
        try:
            page.goto(base + '/#35')
            page.wait_for_function("window.nonpareilTest?.currentModel === '35'")
            page.select_option('#skin-select', 'pac-classic')
            page.wait_for_function("window.nonpareilTest.currentSkin === 'pac-classic'")
            for zoom in (1, 2):
                page.select_option('#zoom', str(zoom))
                assert 'one device pixel' in page.get_attribute('#zoom', 'title')
                rect = page.locator('#face').bounding_box()
                assert round(rect['width'] * dpr) == photo.width * zoom
                assert round(rect['height'] * dpr) == photo.height * zoom
                x, y = round(rect['x'] * dpr), round(rect['y'] * dpr)
                clip = (x + keys[0] * zoom, y + keys[1] * zoom,
                        x + keys[2] * zoom, y + keys[3] * zoom)
                screen = Image.open(io.BytesIO(page.screenshot())).convert('RGB').crop(clip)
                expected = reference.resize(screen.size, Image.Resampling.NEAREST)
                assert screen.tobytes() == expected.tobytes(), (dpr, zoom)
        finally:
            page.close()


class QuietStaticHandler(SimpleHTTPRequestHandler):
    def log_message(self, *args):
        pass


@contextmanager
def pac_server(root, static):
    if static:
        handler = partial(QuietStaticHandler, directory=root.parent)
        with ThreadingHTTPServer(('127.0.0.1', 0), handler) as server:
            thread = Thread(target=server.serve_forever)
            thread.start()
            try:
                yield f'http://127.0.0.1:{server.server_port}/{root.name}'
            finally:
                server.shutdown()
                thread.join()
    else:
        server = subprocess.Popen([sys.executable, 'serve.py', '0'], cwd=root,
                                  stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
        try:
            yield server.stdout.readline().split()[-1].rstrip('/')
        finally:
            server.terminate()
            server.wait()
            server.stdout.close()


def test(main, pac, static=False):
    with tempfile.TemporaryDirectory() as tmp, zipfile.ZipFile(main) as app, zipfile.ZipFile(pac) as package:
        root = Path(tmp) / "nonpareil"
        app.extractall(root)
        manifest_path, = [n for n in package.namelist() if n.endswith('/manifest.xml')]
        manifest = ET.fromstring(package.read(manifest_path))
        models = [face.attrib['model'] for face in manifest.findall('face')]
        # A face with <variant> entries offers them under Variant, as on Win32; others hide Variant.
        pac_variants = {face.attrib['model']: [v.attrib['id'] for v in face.findall('variant')]
                        for face in manifest.findall('face')}
        variant = 'pac-' + manifest.attrib['id']
        with pac_server(root, static) as base, chromium() as browser:
            page = browser.new_page()
            errors = []
            page.on('pageerror', lambda e: errors.append(str(e)))
            page.goto(base + '/?debug=pacs#' + models[0])
            def ready(model):
                page.wait_for_function('m => window.nonpareilTest?.currentModel === m', arg=model)
            ready(models[0])
            option = page.locator('#skin-select option[value="' + variant + '"]')
            assert option.count() == 0
            package.extractall(root)
            page.reload()
            ready(models[0])
            assert manifest.attrib['title'] in page.locator('#faceplate-pac-info').inner_text()
            for model in models:
                page.select_option('#model-select', model)
                ready(model)
                assert option.count() == 1
                assert manifest.attrib['title'] in option.inner_text()
                page.select_option('#skin-select', variant)   # picks it in Appearance, where it must show
                page.wait_for_function('v => window.nonpareilTest.currentSkin === v', arg=variant)
                if pac_variants[model]:
                    listed = page.eval_on_selector_all('#variant-select option', 'os => os.map(o => o.value)')
                    assert listed == [variant] + [variant + '-' + v for v in pac_variants[model]], listed
                else:
                    assert page.locator('#variant-radios input').count() == 1   # only Default
                assert page.locator('canvas').first.evaluate('(c) => c.width > 0 && c.height > 0')
                print(model, 'opened', variant, flush=True)
            page.reload()
            ready(models[-1])
            page.wait_for_function('v => window.nonpareilTest.currentSkin === v', arg=variant)
            if variant == 'pac-classic' and '35' in models:
                photo, = (root / manifest_path).parent.glob('35-*/35.png')
                with Image.open(photo) as image:
                    classic_zoom(browser, base, image)
                print('PASS Classic HP-35 keyboard pixels at 1x and 2x, DPR 1, 1.25 and 2')
            pac_dir = (root / manifest_path).parent
            if variant == 'pac-classic':
                # An archive extracted into a wrapper must supply the artwork
                # from that wrapper when a saved selection is reopened.
                # The folder Extract All names after nonpareil-faceplates-classic-VERSION.zip.
                folder = 'nonpareil-faceplates-classic-' + pac_version('classic')[0]
                wrapper = root / folder / 'faceplate-pacs'
                wrapper.mkdir(parents=True)
                pac_dir = pac_dir.rename(wrapper / 'classic')
                page.reload()
                ready(models[-1])
                page.wait_for_function('v => window.nonpareilTest.currentSkin === v', arg=variant)
                assert base + '/' + folder + '/faceplate-pacs/classic/manifest.xml' in page.locator('#faceplate-pac-info').inner_text()
            shutil.rmtree(pac_dir)
            page.reload()
            ready(models[-1])
            assert option.count() == 0
            assert manifest.attrib['title'] not in page.locator('#faceplate-pac-info').inner_text()
            if page.locator('#skin-select option').count() == 1:  # only the built-in style
                assert page.locator('#faceplate-radios input').count() == 1
            assert page.evaluate('window.nonpareilTest.currentSkin') == 'adaptive'
            if variant == 'pac-classic':
                package.extractall(root.parent)
                page.reload()
                ready(models[-1])
                page.select_option('#skin-select', variant)
                page.wait_for_function('v => window.nonpareilTest.currentSkin === v', arg=variant)
                assert '/faceplate-pacs/classic/manifest.xml' in page.locator('#faceplate-pac-info').inner_text()
            assert not errors, errors
            print('PASS install, discover, open, restart, uninstall and nested extraction')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('web', type=Path)
    parser.add_argument('pac', type=Path)
    args = parser.parse_args()
    test(args.web, args.pac)
    with zipfile.ZipFile(args.pac) as archive:
        if "faceplate-pacs/classic/manifest.xml" in archive.namelist():
            test(args.web, args.pac, static=True)
