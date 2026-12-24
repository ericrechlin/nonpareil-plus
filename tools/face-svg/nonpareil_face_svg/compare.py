# SPDX-License-Identifier: GPL-2.0-or-later
"""Pixel comparison against the app's own renderer.

native: `np-face-test render-one KML W H OUT.bgra` on a prepared adaptive
calculator directory whose face is replaced by the face under test.
svg: headless Chromium (Playwright) at the same size.
"""
import re
import shutil
import subprocess
import tempfile
from pathlib import Path


def native_frame(face_text, prepared_dir, model, np_face_test, W, H, fonts_from=None):
    """-> (bgra bytes, W, H). prepared_dir: e.g. build/runtime/faceplates/15c-adaptive."""
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        for p in Path(prepared_dir).iterdir():
            if p.is_file() and not p.name.endswith('.face'):
                shutil.copy(p, d / p.name)
        if not (d / (model + '.ncd')).exists():
            rom = Path(prepared_dir).parents[1] / 'calculators' / model / (model + '.ncd')
            shutil.copyfile(rom, d / rom.name)
        for p in Path(fonts_from or prepared_dir).glob('*.ttf'):
            shutil.copy(p, d / p.name)
        (d / 'under-test.face').write_text(face_text, encoding='utf-8')
        kml = (Path(prepared_dir) / (model + '.kml')).read_text(encoding='latin-1')
        kml = re.sub(r'^\s*face\s+"[^"]+"\s*$', '', kml, flags=re.M)
        kml = kml.replace('global\n', 'global\n\tface "under-test.face"\n', 1)
        (d / (model + '.kml')).write_text(kml, encoding='latin-1')
        out = d / 'frame.bgra'
        r = subprocess.run([str(np_face_test), 'render-one', str(d / (model + '.kml')), str(W), str(H), str(out)],
                           capture_output=True, text=True)
        if r.returncode:
            raise RuntimeError('render-one failed: ' + r.stdout[-200:] + r.stderr[-200:])
        return out.read_bytes(), W, H


class SvgRenderer:
    """Headless Chromium, kept open across frames."""

    def __enter__(self):
        from playwright.sync_api import sync_playwright
        self._pw = sync_playwright().start()
        exe = sorted((Path.home() / '.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))
        self._browser = self._pw.chromium.launch(executable_path=str(exe[-1])) if exe else self._pw.chromium.launch()
        return self

    def __exit__(self, *exc):
        self._browser.close()
        self._pw.stop()

    def frame(self, svg_path, W, H):
        """-> RGBA bytes of the SVG drawn at W x H."""
        from io import BytesIO
        from PIL import Image
        page = self._browser.new_page(viewport={'width': W, 'height': H})
        page.goto(Path(svg_path).resolve().as_uri())
        page.wait_for_timeout(300)
        png = page.screenshot(clip={'x': 0, 'y': 0, 'width': W, 'height': H})
        page.close()
        return Image.open(BytesIO(png)).convert('RGBA').tobytes()


def svg_frame(svg_path, W, H):
    with SvgRenderer() as r:
        return r.frame(svg_path, W, H)


def difference(native_bgra, svg_rgba, W, H, skip=(), block=8):
    """Both frames are averaged over block x block pixels first (8: a legend is a few blocks), so the hinting and
    anti-aliasing of text (the two renderers differ there) do not count, while a
    box, a stroke or a legend in the wrong place does."""
    try:
        import numpy as np
    except ImportError:
        return _difference_slow(native_bgra, svg_rgba, W, H, skip)
    n = np.frombuffer(native_bgra, np.uint8).reshape(H, W, 4)[..., [2, 1, 0]].astype(int)
    v = np.frombuffer(svg_rgba, np.uint8).reshape(H, W, 4)[..., :3].astype(int)
    keep = np.ones((H, W), bool)
    for x, y, w, h in skip:
        keep[max(y, 0):y + h, max(x, 0):x + w] = False
    rows, cols = np.arange(0, H, block), np.arange(0, W, block)
    areas = np.minimum(H - rows, block)[:, None] * np.minimum(W - cols, block)

    def block_sums(a):
        return np.add.reduceat(np.add.reduceat(a, rows, axis=0), cols, axis=1)

    k = block_sums(keep) == areas  # blocks wholly outside the skipped boxes
    d = np.abs(block_sums(n - v)).mean(axis=2)[k] / areas[k]
    weights = areas[k]
    if not weights.size:
        return float('nan'), float('nan')
    return float(np.average(d, weights=weights)), float(np.average(d > 40, weights=weights))


def _difference_slow(native_bgra, svg_rgba, W, H, skip=()):
    """-> (mean absolute difference per channel 0..255, fraction of pixels over 40).
    skip: boxes (x, y, w, h) left out (the LED glass, which the SVG draws bare)."""
    n = W * H
    total = big = counted = 0
    mask = bytearray(b'\x01' * n)
    for x, y, w, h in skip:
        for yy in range(max(y, 0), min(y + h, H)):
            for xx in range(max(x, 0), min(x + w, W)):
                mask[yy * W + xx] = 0
    for i in range(n):
        if not mask[i]:
            continue
        b, g, r = native_bgra[4 * i], native_bgra[4 * i + 1], native_bgra[4 * i + 2]
        R, G, B = svg_rgba[4 * i], svg_rgba[4 * i + 1], svg_rgba[4 * i + 2]
        d = abs(r - R) + abs(g - G) + abs(b - B)
        total += d / 3
        big += d / 3 > 40
        counted += 1
    return total / counted, big / counted
