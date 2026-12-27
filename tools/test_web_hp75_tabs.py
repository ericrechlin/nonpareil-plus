#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An HP-75 image that another tab has in its drive: uploading a file of that name is refused at once, without
first asking whether to replace it."""
from web_test_support import Checks, arguments, chromium, new_page, open_model, served
from test_web_hp75_load import disc


def upload(page, data):
    with page.expect_file_chooser() as chosen:
        page.evaluate("document.getElementById('hp75-upload-1').click()")
    chosen.value.set_files({'name': 'D.DAT', 'mimeType': 'application/octet-stream', 'buffer': data})
    page.wait_for_timeout(2000)


def other_tab(page, base):
    other = page.context.new_page()
    other.goto(base + '/#75c')
    other.wait_for_function("window.nonpareilTest?.currentModel === '75c'", timeout=90000)
    return other


def without_locks(check, browser, base):
    context = browser.new_context()
    context.add_init_script("Object.defineProperty(navigator, 'locks', {value: undefined})")
    first = context.new_page()
    first.goto(base + '/#75c')
    first.wait_for_function("window.nonpareilTest?.currentModel === '75c'", timeout=90000)
    upload(first, disc(1))
    second = other_tab(first, base)
    # Stand in for two different writes by the ROM, using the real mounted files and database.
    for tab, count in ((first, 2), (second, 3)):
        tab.evaluate("""data => {
          nonpareilTest.module().FS.writeFile('/hp75/D.DAT', Uint8Array.from(data));
          dispatchEvent(new Event('pagehide'));
        }""", list(disc(count)))
        tab.wait_for_timeout(500)
    kept = other_tab(first, base)
    image = "Array.from(nonpareilTest.module().FS.readFile('/hp75/D.DAT'))"
    check('Without Web Locks the first edit survives', bytes(kept.evaluate(image)) == disc(2))
    # Starting the download alone proves nothing. Simulate a blocked download and dismiss the question.
    second.evaluate("""() => {
      const original = HTMLAnchorElement.prototype.click;
      HTMLAnchorElement.prototype.click = () => { HTMLAnchorElement.prototype.click = original; };
      document.getElementById('hp75-download-1').click();
    }""")
    second.wait_for_timeout(500)
    if second.locator('#hp75-downloaded').is_visible():
        second.keyboard.press('Escape')
    change = """async () => {
      const select = document.getElementById('hp75-disc-1');
      select.value = ''; select.onchange();
      await hp75Changes;
      return hp75Hpil.disc[0];
    }"""
    if not check('A cancelled download leaves the conflicting image in the drive', second.evaluate(change) == 'D.DAT'):
        context.close()
        return
    with second.expect_download() as saved:
        second.evaluate("document.getElementById('hp75-download-1').click()")
    check('The conflicting copy can be downloaded', saved.value.path().read_bytes() == disc(3))
    second.click('#hp75-downloaded')
    original = first.evaluate("localStorage.getItem('nonpareil-hp75-hpil')")
    check('A confirmed download allows the disc change', second.evaluate(change) == '')
    first.evaluate("s => localStorage.setItem('nonpareil-hp75-hpil', s)", original)
    # An earlier save has reached IndexedDB, but its completion has not reached the page.
    kept.evaluate("""data => {
      const proto = IDBTransaction.prototype;
      const complete = Object.getOwnPropertyDescriptor(proto, 'oncomplete');
      Object.defineProperty(proto, 'oncomplete', {...complete, set(callback) {
        if (this.db.name === 'nonpareil-hp75' && this.mode === 'readwrite') {
          Object.defineProperty(proto, 'oncomplete', complete);
          complete.set.call(this, () => { window.committed = true; });
        } else complete.set.call(this, callback);
      }});
      nonpareilTest.module().FS.writeFile('/hp75/D.DAT', Uint8Array.from(data));
    }""", list(disc(3)))
    kept.wait_for_function("window.committed", timeout=10000)
    kept.evaluate("""data => nonpareilTest.module().FS.writeFile('/hp75/D.DAT', Uint8Array.from(data))""",
                  list(disc(4)))
    kept.close(run_before_unload=True)
    first.wait_for_timeout(1000)
    reopened = other_tab(first, base)
    check('Without Web Locks close during a save keeps the final image',
          bytes(reopened.evaluate(image)) == disc(4))
    # A first save at close may still be pending when another drive is selected.
    settings = first.evaluate("localStorage.getItem('nonpareil-hp75-hpil')")
    first.evaluate("localStorage.removeItem('nonpareil-hp75-hpil')")
    blank = other_tab(first, base)
    first.evaluate("s => localStorage.setItem('nonpareil-hp75-hpil', s)", settings)
    blank.evaluate("""data => {
      nonpareilTest.module().FS.writeFile('/hp75/HDRIVE1.DAT', Uint8Array.from(data));
      dispatchEvent(new Event('pagehide'));
    }""", list(disc(1)))
    blank.close(run_before_unload=True)
    first.wait_for_timeout(500)
    selected = other_tab(first, base)
    selected.wait_for_timeout(500)
    names = selected.locator('#hp75-disc-1 option').all_text_contents()
    check('A pending first save is listed once beside the selected image',
          names.count('HDRIVE1.DAT') == 1 and 'D.DAT' in names, names)
    if 'HDRIVE1.DAT' in names:
        selected.select_option('#hp75-disc-1', 'HDRIVE1.DAT', force=True)
        selected.wait_for_timeout(500)
        check('The pending image mounts intact', bytes(selected.evaluate(image.replace('D.DAT', 'HDRIVE1.DAT'))) == disc(1))
    context.close()


def off_loop(check, browser, base):
    first = new_page(browser, base)
    open_model(first, '75c')
    upload(first, disc(1))
    toggle = "document.getElementById('hp75-on-1').click()"
    first.evaluate(toggle)
    first.wait_for_timeout(500)
    second = other_tab(first, base)
    second.evaluate(toggle)
    second.wait_for_timeout(500)
    second.evaluate("""data => nonpareilTest.module().FS.writeFile('/hp75/D.DAT', Uint8Array.from(data))""",
                    list(disc(2)))
    second.evaluate(toggle)
    second.wait_for_timeout(500)
    second.close()
    with first.expect_download() as saved:
        first.evaluate("document.getElementById('hp75-download-1').click()")
    check('Download off the loop uses the latest image', saved.value.path().read_bytes() == disc(2))
    first.context.close()


def doslink_resume(check, browser, base):
    """Taking DOSLINK off the loop does not select another output file."""
    page = new_page(browser, base)
    open_model(page, '75c')
    send = """async ([toggles, lines]) => {
      stopLoop();
      for (let i = 0; i < toggles; i++) {
        document.getElementById('hp75-doslink').click();
        await hp75Changes;
      }
      const tick = n => { for (let i = 0; i < n; i++) M._npw_tick(.07); };
      const key = k => { M._npw_key(k, 1); tick(1); M._npw_key(k, 0); tick(1); };
      tick(60); key(27); tick(8);
      for (const line of lines) {
        for (const c of line) key(c.charCodeAt(0));
        key(13); tick(28);
      }
      lastFrame = performance.now();
      checkpointSession();
      return M.FS.analyzePath(HP75_DOS_OUT).exists && M.FS.readFile(HP75_DOS_OUT, {encoding:'utf8'});
    }"""
    before = page.evaluate(send, [1, ["ASSIGN IO ':D1,:PR,:DL'", "PRINTER IS ':DL'", "PRINT 'AB';"]])
    page.reload()
    page.wait_for_function("window.nonpareilTest?.currentModel === '75c'")
    after = page.evaluate(send, [2, ["PRINT 'C';"]])
    check('DOSLINK continues the same output after reload and off/on',
          before == 'AB' and after == 'ABC', [before, after])
    page.context.close()


def doslink(check, browser, base):
    def choose(page, text):
        with page.expect_file_chooser() as chosen:
            page.evaluate("document.getElementById('hp75-dos-in').click()")
        chosen.value.set_files({'name': text + '.txt', 'mimeType': 'text/plain', 'buffer': text.encode()})
        page.wait_for_timeout(500)

    first = new_page(browser, base)
    open_model(first, '75c')
    first.evaluate("document.getElementById('hp75-doslink').click()")
    first.wait_for_timeout(300)
    first.evaluate("M.FS.writeFile(HP75_DOS_OUT, new Uint8Array([65, 0, 255])); checkpointSession()")
    first.reload()
    first.wait_for_function("window.nonpareilTest?.currentModel === '75c'")
    check('DOSLINK output comes back with the calculator',
          first.evaluate("M.FS.analyzePath(HP75_DOS_OUT).exists && Array.from(M.FS.readFile(HP75_DOS_OUT))") == [65, 0, 255])
    choose(first, 'OLD')
    second = other_tab(first, base)
    choose(first, 'NEW')
    second.evaluate("document.getElementById('hp75-printer').click()")
    second.wait_for_timeout(300)
    first.close()
    second.reload()
    second.wait_for_function("window.nonpareilTest?.currentModel === '75c'")
    second.wait_for_timeout(500)
    label = second.locator('#hp75-dos-in-name').text_content()
    data = second.evaluate("nonpareilTest.module().FS.readFile('/hp75/doslink/EMU_IN.DAT', {encoding:'utf8'})")
    check('DOSLINK input keeps its own name with its contents',
          label == 'Input: NEW.txt' and data == 'NEW', [label, data])
    second.context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        without_locks(check, browser, base)
        off_loop(check, browser, base)
        doslink_resume(check, browser, base)
        doslink(check, browser, base)
        first = new_page(browser, base)
        open_model(first, '75c')
        upload(first, disc(2))
        second = first.context.new_page()
        second.goto(base + '/index.html')
        second.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        open_model(second, '75c')
        second.evaluate("""() => { window.notes = []; const status = document.querySelector('#status');
            new MutationObserver(() => notes.push(status.textContent)).observe(status, {childList: true}); }""")
        upload(second, bytes(1024))
        asked = second.locator('#confirm-dialog').is_visible()
        check('No question about an image that another tab holds', not asked,
              second.locator('#confirm-message').text_content() if asked else '')
        notes = second.evaluate('notes')
        check('The page says that another tab uses it', any('D.DAT is in use by another tab' in n for n in notes), notes)
        if asked:
            second.click('#confirm-cancel')
        first.close()
        second.wait_for_timeout(500)
        upload(second, bytes(1024))
        check('The question comes once the other tab has gone', second.locator('#hp75-replace').is_visible())
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
