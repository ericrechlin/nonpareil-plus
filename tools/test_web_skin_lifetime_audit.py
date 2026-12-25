#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in loaded-skin tests for normal KML and repeated removals."""
import io
import zipfile

from web_test_support import ROOT, Checks, arguments, chromium, new_page, served


def skin_zip(compact=False, title=None):
    folder = ROOT / 'nui/woodstock/21'
    kml = (folder / '21.kml').read_bytes()
    if title:
        kml = kml.replace(b'title "21 Scientific Calculator"', b'title "' + title.encode() + b'"')
    if compact:
        # KML permits adjacent directives on one line and mixed-case keywords.
        kml = kml.replace(b'\n\tmodel "21"', b' MODEL "21"')
    data = io.BytesIO()
    with zipfile.ZipFile(data, 'w', zipfile.ZIP_DEFLATED) as archive:
        archive.writestr('21.kml', kml)
        for file in sorted(folder.glob('*.png')):
            archive.write(file, file.name)
    return {'name': '21.zip', 'mimeType': 'application/zip', 'buffer': data.getvalue()}


def upload(page, compact=False, title=None):
    # "Load skin…" is in the Appearance dialog only.
    page.click('[data-tab="stack"]')
    with page.expect_file_chooser() as chooser:
        page.click('#skin-load')
    chooser.value.set_files(skin_zip(compact, title))
    page.wait_for_function('window.skinUpload !== null')
    page.evaluate('window.skinUpload')
    page.evaluate('window.skinUpload = null')


def observe_upload(page):
    # Wait for the file input's real asynchronous importer, including refusals.
    page.evaluate("""() => {
        window.skinUpload = null;
        const load = loadSkinFiles;
        loadSkinFiles = files => (window.skinUpload = load(files));
    }""")


def tab_imports(browser, base, check):
    context = browser.new_context()
    tabs = []
    for _ in range(2):
        page = context.new_page()
        page.goto(base + '/index.html#21')
        page.wait_for_function("window.nonpareilTest?.currentModel === '21'")
        observe_upload(page)
        tabs.append(page)
    for page, title in zip(tabs, ('Bench A', 'Bench B')):
        # Wait for the import's actual IndexedDB commit without depending on its schema.
        page.evaluate("""() => {
            window.skinCommit = new Promise(resolve => {
                const open = IDBDatabase.prototype.transaction;
                IDBDatabase.prototype.transaction = function (...args) {
                    const tx = open.apply(this, args);
                    if (tx.mode === 'readwrite') {
                        IDBDatabase.prototype.transaction = open;
                        tx.addEventListener('complete', resolve, {once: true});
                    }
                    return tx;
                };
            });
        }""")
        upload(page, title=title)
        page.evaluate('window.skinCommit.then(() => true)')
    page.reload()
    page.wait_for_function("window.nonpareilTest?.currentSkin?.startsWith('loaded:')")
    options = page.locator('#skin-select option[value^="loaded:"]').all_text_contents()
    check('Imports in separate tabs both survive reload', len(options) == 2
          and all(any(title in option for option in options) for title in ('Bench A', 'Bench B')),
          f'restored imported skins={options!r}')
    context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        page.select_option('#model-select', '21')
        page.wait_for_function("nonpareilTest.currentModel === '21'")
        observe_upload(page)
        for _ in range(3):
            upload(page)
            assert page.evaluate("nonpareilTest.currentSkin.startsWith('loaded:')")
            page.click('#skin-remove')
            page.wait_for_function("nonpareilTest.currentSkin === 'adaptive'")
        dirs, size = page.evaluate("""() => {
            const fs = nonpareilTest.module().FS, root = '/loaded-skins';
            if (!fs.analyzePath(root).exists) return [0, 0];
            const entries = d => fs.readdir(d).filter(s => s !== '.' && s !== '..');
            const dirs = entries(root);
            let bytes = 0;
            for (const dir of dirs) {
                const path = root + '/' + dir;
                for (const name of entries(path)) bytes += fs.stat(path + '/' + name).size;
            }
            return [dirs.length, bytes];
        }""")
        check('Removed skins release their staged files', size == 0,
              f'after 3 removals: {dirs} directories, {size} bytes still in MEMFS')
        upload(page, compact=True)
        actual = page.evaluate('nonpareilTest.currentSkin')
        check('Load accepts a model directive after the author on the same line',
              actual.startswith('loaded:'), f'skin after upload={actual}')
        page.context.close()
        tab_imports(browser, base, check)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
