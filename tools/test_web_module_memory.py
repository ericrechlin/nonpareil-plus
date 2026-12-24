#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""HP-41 module changes keep Continuous Memory on the web page (0.16,
doc/native/hp41-module-memory.md). The Files tab's Load, Remove and Move
go through the shared port rules and power cycle, and each confirmation
says what the change loses in the core's words (np_module_change_preview).
A saved state marks its module RAM as port-addressed.

Inputs are the V41 LODs made on the real 41C ROM for the Windows run
(doc/native/evidence/hp41-module-memory/inputs, make_inputs.c): an 82106A
in port 1 and an 82143A in port 2, 7 STO 05 and 70 STO 70, SIZE 081 and
the same after SIZE 010 (the partition in the module).

    python3 tools/test_web_module_memory.py [--url URL] [--output DIR]
"""
import io
import re
import sys
import zipfile

from web_test_support import (ROOT, Checks, arguments, chromium, display, fetch, mirror,
                              new_page, open_model, served, until)

check = Checks()
INPUTS = ROOT / 'doc' / 'native' / 'evidence' / 'hp41-module-memory' / 'inputs'
OUTPUT = ROOT / 'doc' / 'native' / 'evidence' / 'hp41-module-memory' / 'web'
SEVEN, SEVENTY = '07000000000000', '07000000000001'   # 7 and 70 in HP-41 BCD


def files_tab(page):
    page.locator('[data-tab="stack"]').click()


def dialog_open(page):
    return page.evaluate("document.getElementById('confirm-dialog').open")


def wait_dialog(page):
    """Load fetches the module first; the confirmation follows."""
    try:
        page.wait_for_function("document.getElementById('confirm-dialog').open", timeout=10000)
        return True
    except Exception:
        return False


def dialog_text(page):
    return page.locator('#confirm-title').text_content() + '\n' + \
        page.locator('#confirm-message').text_content()


def status(page):
    """Every note since the last choose(): #status also shows the run state."""
    return page.evaluate("() => window.__notes.join('\\n')")


def record_notes(page):
    page.evaluate("""() => { window.__notes = []; const s = document.getElementById('status');
      new MutationObserver(() => window.__notes.push(s.textContent))
        .observe(s, {childList: true, characterData: true, subtree: true}); }""")


def ports(page):
    out = page.evaluate("window.nonpareilTest.module().UTF8ToString("
                        "window.nonpareilTest.module()._npw_module_names())")
    return dict((int(n), name) for n, name in re.findall(r'Port ([1-4]): (.*)', out))


def ram(page, address):
    return page.evaluate("a => window.nonpareilTest.module().UTF8ToString("
                         "window.nonpareilTest.module()._npw_mem_read_register(a))", address)


def registers(page):
    """SIZE, R05 and R70 as the ROM keeps them: R00 at the partition in
    status register c (bits 12-21), up to the top of contiguous RAM."""
    curtain = (int(ram(page, 0x00d), 16) >> 12) & 0x3ff
    top = 0x0bf
    while top < 0x1ff and ram(page, top + 1) != 'error':
        top += 1
    size = top + 1 - curtain
    reg = lambda r: ram(page, curtain + r) if r < size else None
    return size, reg(5), reg(70)


def import_lod(page, base, name):
    buffer = io.BytesIO()
    with zipfile.ZipFile(buffer, 'w') as z:
        z.writestr(name, (INPUTS / name).read_bytes())
        for module in ('MEM.MOD', '82143a.mod'):
            z.writestr(module, fetch(f'{base}/modules/{module}'))
    files_tab(page)
    with page.expect_file_chooser() as chooser:
        page.click('#lod-import')
    chooser.value.set_files({'name': name + '.zip', 'mimeType': 'application/zip',
                             'buffer': buffer.getvalue()})
    page.wait_for_function("window.__notes.some(n => n.includes('LOD'))", timeout=30000)
    page.wait_for_timeout(1500)


def choose(page, module=None, port=None):
    page.evaluate('() => { window.__notes = []; }')
    if port:            # first: another port brings its own list, which keeps the picked module only if it lists it too
        page.select_option('#module-port', str(port))
    if module:
        page.select_option('#module-select', module)


def main():
    args = arguments(__doc__, OUTPUT)
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        page.on('dialog', lambda d: (check('no-browser-confirm', False, d.message), d.dismiss()))

        # SIZE 081: a ROM module comes and goes without loss; the 82106A
        # removed with the partition below it takes R17-R80 with it.
        record_notes(page)
        open_model(page, '41c')
        import_lod(page, base, '41c-mem-size81.lod')
        check('size81-imported', ports(page).get(1) == 'HP 82106A Memory Module' and registers(page) == (81, SEVEN, SEVENTY),
              (ports(page), registers(page), status(page)))
        check('hint-says-memory-is-kept', 'memory is kept' in page.locator('#module-hint').text_content())
        choose(page, port=2)
        page.click('#module-remove')
        check('remove-printer-asks', wait_dialog(page))
        check('remove-printer-loses-nothing', 'Nothing in memory is lost.' in dialog_text(page)
              and 'turned off for the change and on again' in dialog_text(page), dialog_text(page))
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'web-confirm-remove-printer.png'))
        page.click('#confirm-module')
        page.wait_for_timeout(1500)
        check('printer-removed-memory-kept', 2 not in [p for p, n in ports(page).items() if n != 'empty']
              and registers(page) == (81, SEVEN, SEVENTY), (ports(page), registers(page)))
        check('remove-note', 'Port 2 is empty.' in status(page), status(page))

        choose(page, '82143a.mod')                     # the list starts on Browse: pick the printer again
        page.click('#module-load')                     # 82143a.mod back into port 2
        page.wait_for_timeout(1500)
        check('plug-into-empty-port-asks-nothing', not dialog_open(page), dialog_text(page))
        check('printer-plugged-memory-kept', ports(page).get(2) != 'empty'
              and registers(page) == (81, SEVEN, SEVENTY), (ports(page), registers(page), status(page)))
        check('port-select-moves-to-first-empty', page.input_value('#module-port') == '3',
              page.input_value('#module-port'))

        choose(page, 'TIME.MOD', 2)
        page.click('#module-load')
        check('replace-always-asks', wait_dialog(page) and 'Replace' in dialog_text(page), dialog_text(page))
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'web-confirm-replace-printer-with-time.png'))
        page.click('#confirm-cancel')
        page.wait_for_timeout(300)
        check('replace-cancel-changes-nothing', ports(page).get(2) == 'HP 82143A Printer', ports(page))

        # 82106A order: a second one fills port 2 only, and the lower one
        # cannot be removed first.
        choose(page, 'MEM.MOD', 3)
        page.click('#module-load')
        check('memory-module-gap-refused', wait_dialog(page) and ports(page).get(3) == 'empty'
              and 'no gap' in dialog_text(page), dialog_text(page))
        page.click('#confirm-cancel')
        choose(page, port=1)
        page.click('#module-up')
        page.wait_for_timeout(300)
        check('move-up-from-port-1-refused', 'Cannot move this module' in status(page) and not dialog_open(page),
              status(page))

        choose(page, port=1)
        page.click('#module-remove')
        check('remove-82106a-asks', wait_dialog(page))
        text = dialog_text(page)
        check('remove-82106a-names-lost-registers', 'R17 to R80' in text and 'SIZE becomes 017' in text, text)
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'web-confirm-remove-82106A.png'))
        page.keyboard.press('Escape')
        page.wait_for_timeout(300)
        check('remove-82106a-cancel-keeps-all', ports(page).get(1) == 'HP 82106A Memory Module'
              and registers(page) == (81, SEVEN, SEVENTY), (ports(page), registers(page)))
        page.click('#module-remove')
        page.click('#confirm-module')
        page.wait_for_timeout(2000)
        size, r05, r70 = registers(page)
        check('82106a-removed-size-017-r05-kept', (size, r05, r70) == (17, SEVEN, None), (size, r05, r70))
        check('no-memory-lost-shown', 'MEMORY LOST' not in display(page), display(page))
        page.locator('#calc-pane').screenshot(path=str(args.output / 'web-after-remove-82106A.png'))

        # SIZE 010: the partition is in the module, so unplugging it is
        # MEMORY LOST, shown by the ROM.
        open_model(page, '15c')
        open_model(page, '41c')
        import_lod(page, base, '41c-mem-size10.lod')
        check('size10-imported', registers(page)[0] == 10, registers(page))
        choose(page, port=1)
        page.click('#module-remove')
        wait_dialog(page)
        text = dialog_text(page)
        check('remove-with-partition-warns-memory-lost', 'MEMORY LOST' in text and 'SIZE 064' in text, text)
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'web-confirm-remove-82106A-memory-lost.png'))
        page.click('#confirm-module')
        shown = until(page, lambda: 'MEMORY LOST' in display(page) and display(page), 10)
        check('rom-shows-memory-lost', shown, display(page))
        check('mirror-shows-memory-lost', until(page, lambda: 'MEMORY LOST' in mirror(page), 5), mirror(page))
        page.locator('#calc-pane').screenshot(path=str(args.output / 'web-memory-lost.png'))

        # Corrected 82181A rule (41CX, Extended Functions built in): two
        # Extended Memory modules must not be stacked (ports 1+3, 2+4).
        open_model(page, '41cx')
        files_tab(page)
        for port in (1, 2, 3, 4):
            if ports(page).get(port, 'empty') != 'empty':
                choose(page, port=port)
                page.click('#module-remove')
                page.click('#confirm-module')
                page.wait_for_timeout(800)
        choose(page, 'EXT-MEM.MOD', 1)
        page.click('#module-load')
        page.wait_for_timeout(1000)
        if dialog_open(page):
            page.click('#confirm-module')
            page.wait_for_timeout(1000)
        check('xm-port-1', ports(page).get(1) == 'HP 82181A Extended Memory Module', ports(page))
        choose(page, 'EXT-MEM.MOD', 3)
        page.click('#module-load')
        check('xm-stacked-1-3-refused', wait_dialog(page) and ports(page).get(3) == 'empty'
              and 'one above the other' in dialog_text(page), dialog_text(page))
        page.locator('#confirm-dialog').screenshot(path=str(args.output / 'web-82181A-stacked-refused.png'))
        page.click('#confirm-cancel')
        choose(page, 'EXT-MEM.MOD', 2)
        page.click('#module-load')
        page.wait_for_timeout(1000)
        if dialog_open(page):
            page.click('#confirm-module')
            page.wait_for_timeout(1000)
        check('xm-pair-1-2-accepted', ports(page).get(2) != 'empty', (ports(page), status(page)))
        choose(page, port=2)
        page.click('#module-down')
        check('xm-move-2-to-3-refused', wait_dialog(page) and 'one above the other' in dialog_text(page)
              and ports(page).get(3) == 'empty', dialog_text(page))
        page.click('#confirm-cancel')

        # A saved state marks its module RAM as port-addressed.
        open_model(page, '15c')
        open_model(page, '41c')
        files_tab(page)
        for module, port, name in (('MEM.MOD', 1, 'HP 82106A Memory Module'), ('82143a.mod', 2, 'HP 82143A Printer')):
            if ports(page).get(port) == name:   # the page keeps a model's modules when it is reopened; the menu then omits it
                continue
            choose(page, module, port)
            page.click('#module-load')
            page.wait_for_timeout(1200)
            if dialog_open(page):
                page.click('#confirm-module')
                page.wait_for_timeout(1200)
        check('fresh-modules', ports(page).get(1) == 'HP 82106A Memory Module' and ports(page).get(2) == 'HP 82143A Printer',
              ports(page))
        xml = page.evaluate("""() => { const M = window.nonpareilTest.module();
            const path = M._malloc(64); M.stringToUTF8('/tmp/m016.nst', path, 64);
            const ok = M._npw_state_save(path);
            M._free(path);
            const text = ok ? new TextDecoder().decode(M.FS.readFile('/tmp/m016.nst')) : '';
            try { M.FS.unlink('/tmp/m016.nst'); } catch (e) {}
            return text; }""")
        check('state-marks-port-addressing', ' hp41_ram="port"' in xml)
        files_tab(page)
        page.locator('#hp41-files').screenshot(path=str(args.output / 'web-modules-41c.png'))
        check('no-page-errors', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    sys.exit(main())
