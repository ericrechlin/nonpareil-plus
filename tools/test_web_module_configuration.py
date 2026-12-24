# SPDX-License-Identifier: GPL-2.0-or-later
"""V41 parity in headless Chromium: module Up/Down, New HP-41 session,
UTF-8 Module Info report and the clear rejection of a V41 configuration whose
explicit pages collide. Real WASM 41CV; synthetic MOD2 fixtures generated here.
Run against a served build/wasm: python3 tools/test_web_module_configuration.py --url URL
"""
import argparse
import io
import struct
import tempfile
import zipfile
from pathlib import Path
from playwright.sync_api import sync_playwright
import test_web as suite
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

HEADER = 729


def mod2(title, pages, fat_name=None):
    """MOD2 bytes: title is Latin-1; pages = [(page_code, group, bank)]."""
    h = bytearray(HEADER)
    h[0:4] = b'MOD2'
    t = title.encode('latin-1')
    h[5:5 + len(t)] = t
    h[696] = len(pages)
    out = bytes(h)
    for i, (page, group, bank) in enumerate(pages):
        meta = bytearray(36)
        name = f'{title.encode("ascii", "replace").decode()[:10]}{i}'.encode()
        meta[0:len(name)] = name
        meta[29], meta[30], meta[31] = page, group, bank
        rom = [0] * 0x1000
        if fat_name:
            # FAT: XROM 5, one MCODE function at 0x100 named by LCD tytes.
            rom[0], rom[1], rom[2], rom[3] = 5, 1, 0x001, 0x00
            for k, tyte in enumerate(fat_name):
                rom[0x100 - 1 - k] = tyte
            rom[0x100] = 0x3e0
        out += bytes(meta) + b''.join(struct.pack('>H', w) for w in rom) + bytes(32)
    return out


def run(page, work, screenshots):
    suite.install_helpers(page)
    check = suite.check
    dialogs = []
    answers = []
    def on_dialog(d):
        dialogs.append(d.message)
        d.accept() if (answers.pop(0) if answers else True) else d.dismiss()
    page.on('dialog', on_dialog)
    suite.open_model(page, '41cv')
    # #status also shows the run state; record every message it displays.
    page.evaluate('''() => { window.__notes = []; const s = document.getElementById('status');
      new MutationObserver(() => window.__notes.push(s.textContent))
        .observe(s, {childList: true, characterData: true, subtree: true}); }''')
    notes = lambda: page.evaluate('() => window.__notes.join(\"\\n\")')
    tab = page.evaluate("() => document.querySelector('#module-up').closest('.tab').id.slice(4)")
    page.locator(f'[data-tab="{tab}"]').click()

    def upload(name, data):
        path = work / name
        path.write_bytes(data)
        with page.expect_file_chooser() as fc:
            page.click('#module-upload')
        fc.value.set_files(str(path))
        page.wait_for_timeout(500)

    def ports():
        return page.locator('#module-ports').text_content()

    def report():
        return page.locator('#module-pages').text_content()

    assert page.locator('#module-ports, #module-pages').count() == 2, (
        'The Files tab must render both the ports and page report on open')
    check('ports-visible-by-default', page.locator('#module-ports').is_visible() and
          ports().count('empty') == 4, ports())
    check('page-report-visible-by-default', page.locator('#module-pages').is_visible() and
          '(built-in operating system)' in report(), report())
    check('no-module-refresh-buttons', not page.locator('#module-names, #module-report').count())
    if screenshots:
        page.screenshot(path=str(screenshots / 'files-initial.png'))

    upload('ANYA.MOD', mod2('ANYA', [(0x1f, 0, 1)]))
    upload('ANYB.MOD', mod2('ANYB', [(0x1f, 0, 1)]))
    text = ports()
    check('two-modules-in-ports-1-2', 'Port 1: ANYA' in text and 'Port 2: ANYB' in text, text)
    pages_view = report()
    check('physical-ports-pages-8-and-A', ' [ ANYA]' in pages_view.split('08:')[1].split('\n')[0]
          and ' [ ANYB]' in pages_view.split('10:')[1].split('\n')[0], pages_view)
    page.select_option('#module-port', '2')
    page.click('#module-up')
    # 0.16: the move confirmation says what it loses (np_module_change_preview).
    page.wait_for_function("document.getElementById('confirm-dialog').open")
    check('move-up-says-what-is-lost', 'Nothing in memory is lost.' in
          page.locator('#confirm-message').text_content(), page.locator('#confirm-message').text_content())
    page.click('#confirm-module')
    page.wait_for_timeout(500)
    text = ports()
    check('move-up-swaps-ports', 'Port 1: ANYB' in text and 'Port 2: ANYA' in text, text)
    pages_view = report()
    check('move-up-lower-memory', ' [ ANYB]' in pages_view.split('08:')[1].split('\n')[0], pages_view)
    check('an-empty-port-has-no-buttons', page.locator('.port-row[data-port="4"]').count() == 0 and
          'Port 4: empty' in ports(), ports())
    page.click('#factory-reset')
    check('top-bar-new-offers-only-fresh-start', page.locator('#confirm-new').is_visible() and
          not page.locator('#confirm-new-keep, #confirm-new-remove').count())
    page.click('#confirm-cancel')
    # New HP-41 session: one confirmation dialog (keep / remove modules / cancel).
    page.click('#hp41-new')
    check('new-session-asked-about-modules',
          'Remove the plug-in modules' in page.locator('#confirm-message').text_content())
    page.click('#confirm-cancel')
    page.wait_for_timeout(300)
    text = ports()
    check('new-session-cancel-changes-nothing', 'Port 1: ANYB' in text and 'Port 2: ANYA' in text, text)
    page.click('#hp41-new')
    page.click('#confirm-new-keep')
    page.wait_for_timeout(500)
    text = ports()
    check('new-session-keeps-modules', 'Port 1: ANYB' in text and 'Port 2: ANYA' in text, text)
    page.click('#hp41-new')
    page.click('#confirm-new-remove')
    page.wait_for_timeout(500)
    text = ports()
    check('new-session-removes-modules', text.count('empty') == 4, text)
    check('new-session-clears-module-pages', 'ANYA' not in report() and 'ANYB' not in report(), report())
    # UTF-8 Module Info: Latin-1 header and LCD Unicode FAT name ΣAµ↑BCDE.
    upload('UNI.MOD', mod2('Caf\xe9 \xa9', [(0x1f, 0, 1)],
                          fat_name=[0x4E, 0x01, 0x4C, 0x1E, 0x02, 0x03, 0x04, 0x05 | 0x80]))
    view = report()
    if screenshots:
        page.screenshot(path=str(screenshots / 'files-with-module.png'))
        page.click('#tabs button[data-tab="modules"]')
        page.locator('#tab-modules').screenshot(path=str(screenshots / 'modules.png'))
    check('page-view-utf8-name-padded', '08: ΣAµ↑BCDE    [ Café ©]' in view, view)
    full = page.evaluate("() => window.__np.M().UTF8ToString(window.__np.M()._npw_module_report(1))")
    check('report-utf8-fat-name', '05,00 8100 ΣAµ↑BCDE 4K MCODE' in full, full[-600:])
    check('report-utf8-title', 'module: Café ©' in full, full[:300])
    unicode_ports = ports()
    # V41 configuration with colliding explicit pages: rejected, with the reason.
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as z:
        z.writestr('conflict.lod', '$MODULE NUT-CV\n$MODULE FIXC\n$MODULE FIXC2\n')
        z.writestr('FIXC.MOD', mod2('FIXC', [(0x0c, 0, 1)]))
        z.writestr('FIXC2.MOD', mod2('FIXC2', [(0x0c, 0, 1)]))
    (work / 'conflict.zip').write_bytes(buf.getvalue())
    with page.expect_file_chooser() as fc:
        page.click('#lod-import')
    fc.value.set_files(str(work / 'conflict.zip'))
    page.wait_for_timeout(1500)
    note = notes()
    check('lod-explicit-page-conflict-explained',
          'Module FIXC2 needs its fixed page C (bank 1), which is already occupied by FIXC' in note, note)
    check('rejected-import-preserves-report', ports() == unicode_ports and report() == view)
    with page.expect_download() as download:
        page.click('#state-save')
    saved_state = work / 'modules.nst'
    download.value.save_as(saved_state)
    page.select_option('#module-port', '1')
    page.click('#module-remove')
    page.click('#confirm-module')
    check('removal-updates-ports-and-pages', ports().count('empty') == 4 and 'Café ©' not in report())
    with page.expect_file_chooser() as fc:
        page.click('#state-restore')
    fc.value.set_files(str(saved_state))
    page.wait_for_function("document.getElementById('module-pages').textContent.includes('Café ©')")
    check('state-restore-updates-ports-and-pages', ports() == unicode_ports and report() == view)
    if page.locator('#confirm-dialog').is_visible():
        page.click('#confirm-cancel')
    # A successful LOD import also restores the ports and their pages.
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as z:
        z.writestr('ports.lod', '$MODULE NUT-CV\n$MODULE FIXC\n')
        z.writestr('FIXC.MOD', mod2('FIXC', [(0x0c, 0, 1)]))
    (work / 'ports.zip').write_bytes(buf.getvalue())
    with page.expect_file_chooser() as fc:
        page.click('#lod-import')
    fc.value.set_files(str(work / 'ports.zip'))
    page.wait_for_function("document.getElementById('module-pages').textContent.includes('FIXC')")
    check('lod-import-updates-ports-and-pages', 'FIXC' in ports() and 'FIXC' in report())
    if page.locator('#confirm-dialog').is_visible():
        page.click('#confirm-cancel')
    # Zipped by hand: a folder, the Mac's hidden files, and a module's own name with a space and brackets.
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, 'w') as z:
        z.writestr('My 41/ports.lod', '$MODULE NUT-CV\n$MODULE Games%20(2)\n')
        z.writestr('My 41/Games (2).mod', mod2('GAMES', [(0x0c, 0, 1)]))
        z.writestr('__MACOSX/My 41/._ports.lod', b'hidden')
    (work / 'folder.zip').write_bytes(buf.getvalue())
    with page.expect_file_chooser() as fc:
        page.click('#lod-import')
    fc.value.set_files(str(work / 'folder.zip'))
    page.wait_for_timeout(1500)
    check('lod-import-takes-folders-spaces-brackets', 'GAMES' in ports(), notes()[-300:])
    if page.locator('#confirm-dialog').is_visible():
        page.click('#confirm-cancel')
    page.wait_for_timeout(3000)                     # the session is kept
    page.reload(wait_until='networkidle')
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    suite.install_helpers(page)
    suite.open_model(page, '41cv')
    page.wait_for_timeout(1000)
    check('and-the-kept-session-opens-with-it', 'GAMES' in ports() and
          not page.locator('#confirm-dialog').is_visible(), ports())
    page.click('#factory-reset')
    page.click('#confirm-new')
    page.wait_for_function("document.body.dataset.newOutcome === 'cleared'")
    check('top-bar-new-opens-empty-ports', ports().count('empty') == 4 and 'FIXC' not in report())
    suite.open_model(page, '15c')
    check('module-info-hidden-on-other-models', not page.locator('#module-ports').is_visible() and
          not page.locator('#module-pages').is_visible())
    if screenshots:
        page.screenshot(path=str(screenshots / 'files-voyager.png'))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--url', default='http://127.0.0.1:8765')
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix='np-web-wp7-'))
    with sync_playwright() as p:
        executable = sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
        browser = p.chromium.launch(executable_path=str(executable))
        context = browser.new_context(viewport={'width': 1400, 'height': 1300})
        page = context.new_page()
        errors = []
        page.on('pageerror', lambda e: errors.append(str(e)))
        page.goto(args.url)
        page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel', timeout=90000)
        run(page, work, args.output)
        suite.check('modules-no-browser-errors', not errors, str(errors))
        browser.close()
    print(f'{len(suite.PASSES)} passed, {len(suite.FAILURES)} failed')
    for failure in suite.FAILURES:
        print('FAILED', failure)
    raise SystemExit(bool(suite.FAILURES))


if __name__ == '__main__':
    main()
