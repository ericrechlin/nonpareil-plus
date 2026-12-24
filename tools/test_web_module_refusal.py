#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Web: a refused HP-41 module load is actionable.

Drives the real Files-tab workflow on the 41CV: the bundled 82104A card
reader submitted for port 1 (the core refuses it: the card reader fits
only in port 4) must produce a modal that names the reason and says
nothing changed, the port configuration must be untouched afterwards, a
junk .mod upload is refused the same way, and the allowed case (HP-IL
into an empty port) still loads. The modal matters because a status-line
note is overwritten by the periodic status refresh within 200 ms, which
read as a silent failure.

    python3 tools/test_web_module_refusal.py [--url URL] [--output DIR]
"""
import sys
from xml.etree import ElementTree as ET

from web_test_support import BUILD, Checks, arguments, chromium, new_page, open_model, served

check = Checks()


def ports(page):
    return page.evaluate("window.nonpareilTest.module().UTF8ToString("
                         "window.nonpareilTest.module()._npw_module_names())")


def show_files(page):
    page.evaluate("() => { const pane = document.getElementById('side-pane');"
                  " pane.classList.remove('collapsed');"
                  " document.querySelector('[data-tab=stack]').click(); }")
    page.wait_for_timeout(300)


def modal_text(page):
    return page.text_content('#confirm-message') or ''


def save_state(page, path):
    result = page.evaluate("""path => {
      const M = window.nonpareilTest.module();
      const p = M._malloc(path.length + 1);
      try {
        M.stringToUTF8(path, p, path.length + 1);
        if (!M._npw_state_save(p)) throw new Error('Could not save test state');
        return Array.from(M.FS.readFile(path));
      } finally { M._free(p); }
    }""", path)
    return ET.fromstring(bytes(result))


def restore_legacy_peripherals(page, base, output):
    """The file and continuity restore paths both publish the adapted state."""
    infrared = page.request.get(base + '/modules/IR-PRINT.MOD')
    assert infrared.ok
    page.evaluate("""bytes => {
      const M = window.nonpareilTest.module();
      M.FS.mkdirTree('/modules');
      M.FS.writeFile('/modules/IR-PRINT.MOD', Uint8Array.from(bytes));
      // LBL "NPTEST", 2 ENTER 3 + END (tests/hp41_program.c).
      M.FS.writeFile('/legacy-peripheral.raw', Uint8Array.of(
        0xc0, 0, 0xf7, 0, 78, 80, 84, 69, 83, 84, 0x12, 0x83, 0x13, 0x40, 0xc0, 0, 0x0d));
      const p = M._malloc(64);
      try {
        M.stringToUTF8('/legacy-peripheral.raw', p, 64);
        const message = M.UTF8ToString(M._npw_raw_import(p));
        if (!M.UTF8ToString(M._npw_programs()).includes('NPTEST'))
          throw new Error(message);
      } finally { M._free(p); }
    }""", list(infrared.body()))
    saved = save_state(page, '/legacy-base.nst')
    ram = saved.find("memory[@as='ram']")
    r00 = (int(ram.find("loc[@addr='d']").get('data'), 16) >> 12) & 0x3ff
    address = f'{r00:x}'
    value = '12345000000002'
    ram.find(f"loc[@addr='{address}']").set('data', value)
    # The original Nonpareil wrote no digest. A state must now name the module by file name, and
    # the module is found in the modules folder (never opened at an arbitrary stored path).
    # Save order differs from port order. HP-IL in port 1 wins over IR in port 2.
    saved.insert(0, ET.Element('module', port='2', path='/old-nonpareil/IR-PRINT.MOD'))
    fixture = ET.tostring(saved, encoding='utf-8', xml_declaration=True)
    kept = ports(page)

    def verify(surface):
        dialog = page.locator('#confirm-dialog[open]')
        dialog.wait_for()
        message = modal_text(page)
        check(surface + '-shows-adaptation',
              'restored' in page.locator('#confirm-title').inner_text() and
              '82160A HP-IL Module in port 1' in message and
              '82242A Infrared Printer Module from port 2' in message and
              'cannot be installed together' in message,
              repr(message))
        check(surface + '-keeps-lowest-port', ports(page) == kept, ports(page))
        check(surface + '-keeps-program', page.evaluate(
            "(() => { const m = window.nonpareilTest.module(); "
            "return m.UTF8ToString(m._npw_programs()).includes('NPTEST'); })()"))
        actual = save_state(page, '/legacy-restored.nst')
        check(surface + '-keeps-r00',
              actual.find(f"memory[@as='ram']/loc[@addr='{address}']").get('data') == value)
        dialog.screenshot(path=str(output / (surface + '.png')))
        page.click('#confirm-cancel')

    with page.expect_file_chooser() as chooser:
        page.click('#state-restore')
    chooser.value.set_files({'name': 'legacy-peripherals.nst', 'mimeType': 'application/xml', 'buffer': fixture})
    verify('legacy-state-file')

    open_model(page, '35')
    page.evaluate("bytes => window.nonpareilTest.module().FS.writeFile('/states/41cv.nst', Uint8Array.from(bytes))",
                  list(fixture))
    page.evaluate("window.nonpareilTest.openModel('41cv', 'adaptive').catch(error => { window.restoreError = error.message; })")
    verify('legacy-session-resume')
    original = bytes(page.evaluate("Array.from(window.nonpareilTest.module().FS.readFile('/states/41cv.nst'))"))
    check('legacy-session-file-bytes-preserved', original == fixture)


def main():
    args = arguments(__doc__, output=BUILD / "module-refusal-evidence")
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '41cv')
        show_files(page)

        # ---- the card reader is refused for port 1 ----------------------
        page.select_option('#module-select', 'CARD-RDR.MOD')
        page.select_option('#module-port', '1')
        before = ports(page)
        # Hold the download while Reset opens the shared confirmation dialog.
        reader_url = '**/modules/CARD-RDR.MOD*'
        pending = []
        page.route(reader_url, lambda route: pending.append(route))
        with page.expect_request(reader_url):
            page.click('#module-load')
        page.click('#reset')
        page.locator('#confirm-reset').wait_for()
        pending[0].continue_()
        page.wait_for_timeout(500)
        check('module-refusal-preserves-open-confirmation',
              page.locator('#confirm-reset').is_visible() and 'Reset the HP-41CV?' in
              page.locator('#confirm-title').inner_text())
        page.click('#confirm-cancel')
        page.unroute(reader_url)
        page.wait_for_selector('#confirm-dialog[open]', timeout=10000)
        page.wait_for_timeout(500)
        check('card-reader-refused-dialog',
              page.locator('#confirm-dialog[open]').is_visible() and
              'fits only in port 4' in modal_text(page),
              repr(modal_text(page)[:80]))
        check('card-reader-dialog-says-nothing-changed',
              'port configuration was preserved' in modal_text(page),
              repr(modal_text(page)[:120]))
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'item198-card-reader-refused-dialog.png'))
        page.click('#confirm-cancel')
        page.wait_for_timeout(300)
        check('card-reader-ports-preserved', ports(page) == before,
              'before %r after %r' % (before, ports(page)))
        # Long after the click: the refusal is not just a transient note.
        page.wait_for_timeout(1000)
        check('card-reader-no-late-status-noise',
              'port 4' not in (page.text_content('#status') or ''),
              repr((page.text_content('#status') or '')[:60]))

        # ---- an allowed load still works, then protects its state -------
        page.select_option('#module-select', 'HPIL.MOD')
        page.select_option('#module-port', '1')
        page.click('#module-load')
        page.wait_for_timeout(800)
        loaded = ports(page)
        check('hpil-loads-into-port-1',
              loaded.split('\n')[0].startswith('Port 1:') and 'empty' not in loaded.split('\n')[0],
              repr(loaded.split('\n')[0]))
        # The card reader refused for port 2 must not disturb the HP-IL.
        page.select_option('#module-select', 'CARD-RDR.MOD')
        page.select_option('#module-port', '2')
        page.click('#module-load')
        page.wait_for_selector('#confirm-dialog[open]', timeout=10000)
        check('card-reader-port-2-refused',
              page.locator('#confirm-dialog[open]').is_visible() and
              'fits only in port 4' in modal_text(page),
              repr(modal_text(page)[:80]))
        page.click('#confirm-cancel')
        page.wait_for_timeout(300)
        check('hpil-survives-refusal', ports(page) == loaded,
              'loaded %r after %r' % (loaded, ports(page)))

        # Upload the actual card reader through the transient chooser.
        reader = page.request.get(base + '/modules/CARD-RDR.MOD')
        assert reader.ok
        page.select_option('#module-port', '1')
        with page.expect_file_chooser() as chooser:
            page.click('#module-upload')
        chooser.value.set_files({'name': 'CARD-RDR.MOD', 'mimeType': 'application/octet-stream',
                                 'buffer': reader.body()})
        page.locator('#confirm-dialog[open]').wait_for()
        check('uploaded-card-reader-refused', 'fits only in port 4' in modal_text(page))
        page.click('#confirm-cancel')
        check('uploaded-card-reader-ports-preserved', ports(page) == loaded)

        with page.expect_file_chooser() as chooser:
            page.click('#module-upload')
        chooser.value.set_files({'name': 'not-a-module.mod', 'mimeType': 'application/octet-stream',
                                 'buffer': b'this is not an HP-41 module'})
        page.locator('#confirm-dialog[open]').wait_for()
        check('junk-mod-refused-dialog', 'not an HP-41 module' in modal_text(page))
        page.click('#confirm-cancel')
        check('junk-mod-ports-preserved', ports(page) == loaded)
        # Both conflicting peripherals are named, even
        # when the selected module came from the bundled picker.
        for name, label in (('82143a.mod', '82143A Printer'),
                            ('IR-PRINT.MOD', '82242A Infrared Printer Module')):
            page.select_option('#module-select', name)
            page.select_option('#module-port', '2')
            page.click('#module-load')
            page.locator('#confirm-dialog[open]').wait_for()
            message = modal_text(page)
            check('peripheral-conflict-' + name,
                  label in message and '82160A HP-IL Module' in message and
                  'cannot be installed together' in message,
                  repr(message))
            page.locator('#confirm-dialog').screenshot(path=str(args.output / (name + '-refused.png')))
            page.click('#confirm-cancel')
            check('ports-preserved-' + name, ports(page) == loaded)
        restore_legacy_peripherals(page, base, args.output)
        check('no-page-errors', not page.errors, page.errors)

        sys.exit(check.finish())


if __name__ == '__main__':
    main()
