#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""0.16 on the web page: the packages ship only the adaptive faces,
and an old Nonpareil skin loads with the "Load skin…" button: a ZIP, or several
files. It dresses the running calculator
(np_select_skin, with the calculator's own ROM), is kept in this browser
across reloads, and goes with the "Remove skin" button. A skin for another model is refused. A
saved choice of a skin that no longer ships opens the adaptive face with a
one-line notice. Skins come read-only from the upstream repository
(upstream/main nui/, the unreleased skins; tools/external_skins.py loads
every skin of 0.78, 0.79 and upstream on the host).

    python3 tools/test_web_load_skin.py [--url URL] [--output DIR]
"""
import io
import json
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path

from web_test_support import ROOT, Checks, arguments, chromium, fetch, served

check = Checks()

FRAME = '''() => {
  const M = window.nonpareilTest.module(), c = document.getElementById('face');
  const w = M._npw_width(), h = M._npw_height();
  const words = new Uint32Array(M.HEAPU8.buffer, M._npw_pixels(), w * h);
  const shown = c.getContext('2d').getImageData(0, 0, c.width, c.height).data;
  let differing = c.width === w && c.height === h ? 0 : -1;
  for (let i = 0; differing >= 0 && i < w * h; i++) {
    const v = words[i];
    if (shown[4 * i] !== ((v >>> 16) & 255) || shown[4 * i + 1] !== ((v >>> 8) & 255) || shown[4 * i + 2] !== (v & 255))
      differing++;
  }
  return {w, h, differing, title: M.UTF8ToString(M._npw_title())};
}'''


def upstream_zip(folder, model):
    """A ZIP of upstream/main nui/<family>/<model>/ with its family's shared
    images, as a user would zip the upstream folder."""
    archive = subprocess.run(['git', 'archive', 'upstream/main', 'nui'], cwd=ROOT, check=True,
                             capture_output=True).stdout
    with tempfile.TemporaryDirectory() as scratch:
        subprocess.run(['tar', '-x', '-C', scratch], input=archive, check=True)
        home = Path(scratch) / folder / model
        shared = {home.parent, *home.parent.parents}    # the family's and nui/'s own files
        out = io.BytesIO()
        with zipfile.ZipFile(out, 'w') as z:
            for path in sorted(Path(scratch).rglob('*')):
                if path.is_file() and (home in path.parents or path.parent in shared):
                    z.write(path, path.relative_to(scratch).as_posix())
        return out.getvalue()


def upstream_files(folder, kml):
    """The KML and the images it names, as separate files."""
    archive = subprocess.run(['git', 'archive', 'upstream/main', folder], cwd=ROOT, check=True,
                             capture_output=True).stdout
    with tempfile.TemporaryDirectory() as scratch:
        subprocess.run(['tar', '-x', '-C', scratch], input=archive, check=True)
        sys.path.insert(0, str(ROOT / 'tools'))
        from verify_android_assets import kml_references
        path = Path(scratch) / folder / kml
        files = [{'name': kml, 'mimeType': 'text/plain', 'buffer': path.read_bytes()}]
        for name in sorted(kml_references(path.read_text(encoding='latin-1'))):
            for where in (path.parent, *path.parent.parents):
                if (where / name).is_file():
                    files.append({'name': Path(name).name, 'mimeType': 'image/png', 'buffer': (where / name).read_bytes()})
                    break
        return files


def menu(page):
    return page.locator('#skin-select option').evaluate_all('os => os.map(o => o.value)')


def state(page):
    return page.evaluate('[window.nonpareilTest.currentModel, window.nonpareilTest.currentSkin]')


def choose_model(page, model):
    page.select_option('#model-select', model)
    page.wait_for_function('m => window.nonpareilTest.currentModel === m', arg=model, timeout=90000)
    page.wait_for_timeout(500)


def notes(page):
    return page.evaluate("() => window.__notes.join('\\n')")


def removable(page):
    """Whether the page offers "Remove skin" (its dialog may be closed)."""
    return page.locator('#skin-remove').evaluate('button => !button.hidden')


def load(page, files):
    with page.expect_file_chooser() as chooser:
        page.click('#skin-load')
    chooser.value.set_files(files)
    page.wait_for_timeout(1500)


def open_page(browser, base, init=''):
    context = browser.new_context(viewport={'width': 1400, 'height': 1100})
    context.add_init_script('''window.__notes = []; document.addEventListener('DOMContentLoaded', () => {
      const s = document.getElementById('status');
      new MutationObserver(() => window.__notes.push(s.textContent))
        .observe(s, {childList: true, characterData: true, subtree: true}); });''' + init)
    page = context.new_page()
    page.errors = []
    page.on('pageerror', lambda e: page.errors.append(str(e)))
    page.goto(base + '/index.html')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    page.wait_for_timeout(500)
    return page


def main():
    args = arguments(__doc__)
    with served(args.url) as base, chromium() as browser:
        page = open_page(browser, base)
        choose_model(page, '21')
        check('21-opens-adaptive', state(page) == ['21', 'adaptive'], state(page))
        check('default-menu', menu(page)[0] == 'adaptive' and
              not any(v.startswith(('loaded:', '__')) for v in menu(page)), menu(page))
        check('nothing-to-remove', removable(page) is False)
        page.select_option('#variant-select', 'old')
        page.wait_for_function("window.nonpareilTest.currentSkin === 'old'")

        load(page, [{'name': 'upstream-21.zip', 'mimeType': 'application/zip',
                     'buffer': upstream_zip('nui/woodstock', '21')}])
        model, skin = state(page)
        check('upstream-21-loaded', model == '21' and skin.startswith('loaded:'), (state(page), notes(page)[-300:]))
        f = page.evaluate(FRAME)
        check('loaded-skin-size-as-native', (f['w'], f['h']) == (290, 524), f)   # np-skin-load: ok 290 524
        check('loaded-skin-canvas-is-the-core-frame', f['differing'] == 0, f)
        check('loaded-skin-title', f['title'] == '21 Scientific Calculator', f['title'])
        check('loaded-skin-clears-appearance-selection', page.locator('#variant-select').input_value() == '')
        check('menu-lists-it-and-remove', any(v.startswith('loaded:') for v in menu(page)) and removable(page),
              menu(page))
        page.locator('#face-frame').screenshot(path=str(args.output / 'loaded-upstream-21.png'))

        # Kept across a reload, and the calculator runs on it.
        page.reload()
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        page.wait_for_timeout(1500)
        check('loaded-skin-kept-across-reload', state(page)[0] == '21' and state(page)[1].startswith('loaded:'),
              state(page))
        check('restored-canvas-is-the-core-frame', page.evaluate(FRAME)['differing'] == 0)

        # Another model's skin is refused; nothing changes.
        before = state(page)
        page.evaluate('() => { window.__notes = []; }')
        load(page, [{'name': 'upstream-41.zip', 'mimeType': 'application/zip',
                     'buffer': upstream_zip('nui/nut', '41c')}])
        check('other-model-skin-refused', state(page) == before and 'not the HP-21' in notes(page), notes(page))

        # Several files at once (a KML and its images), on the 41CX.
        choose_model(page, '41cx')
        load(page, upstream_files('nui/nut', '41c/41cx.kml'))
        check('41cx-loaded-from-files', state(page)[0] == '41cx' and state(page)[1].startswith('loaded:'),
              (state(page), notes(page)[-300:]))
        check('41cx-canvas-is-the-core-frame', page.evaluate(FRAME)['differing'] == 0)
        # Remove it: back to the adaptive face, the choice gone.
        page.click('#skin-remove')
        page.wait_for_function("window.nonpareilTest.currentSkin === 'adaptive'", timeout=30000)
        check('removed-back-to-adaptive', state(page) == ['41cx', 'adaptive'], state(page))
        check('removed-from-menu', not any(v.startswith('loaded:') for v in menu(page)) and not removable(page),
              menu(page))
        check('removed-choice-cleared', page.evaluate("localStorage.getItem('nonpareil.skinChoice.41cx')") is None)
        check('no-page-errors', not page.errors, page.errors)
        page.context.close()

        # A package without bitmap skins: a saved choice of one, or of the face of a pac
        # that is no longer there, falls back.
        manifest = json.loads(fetch(base + '/models.json'))
        for m in manifest['models']:
            m['stock'] = False
            m['variants'] = []
        for choice in ('landscape', 'pac-other'):
            context = browser.new_context(viewport={'width': 1400, 'height': 1100})
            context.route('**/models.json*', lambda route: route.fulfill(
                status=200, content_type='application/json', body=json.dumps(manifest)))
            context.add_init_script('''window.__notes = []; if (!sessionStorage.getItem('seeded')) {
              sessionStorage.setItem('seeded', '1'); localStorage.setItem('nonpareil.model', '25');
              localStorage.setItem('nonpareil.skinChoice.25', 'CHOICE'); }
              document.addEventListener('DOMContentLoaded', () => { const s = document.getElementById('status');
              new MutationObserver(() => window.__notes.push(s.textContent))
                .observe(s, {childList: true, characterData: true, subtree: true}); });'''.replace('CHOICE', choice))
            page = context.new_page()
            page.goto(base + '/index.html')
            page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
            page.wait_for_timeout(800)
            check(f'unshipped-choice-falls-back-{choice}', state(page) == ['25', 'adaptive'], state(page))
            check(f'fallback-notice-{choice}', 'no longer ships' in notes(page) and '"Load skin…" in Appearance' in notes(page), notes(page))
            check(f'fallback-choice-cleared-{choice}', page.evaluate("localStorage.getItem('nonpareil.skinChoice.25')") is None)
            check(f'no-bitmap-in-menu-{choice}', menu(page) == ['adaptive'], menu(page))
            context.close()
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
