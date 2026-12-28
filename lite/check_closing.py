#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What the HP-75C has just written to a disc in its Lite page is still there when the page is closed or
reloaded right after it, in Chromium and Firefox; a disc that version 1.0 kept opens; and a window that
closes never replaces what another window has saved."""
import argparse
import base64
from pathlib import Path
import time
import zipfile

from playwright.sync_api import sync_playwright

from check_saved import wait_for

FIXTURE = Path(__file__).resolve().parents[1] / 'tests/fixtures/states-1.0.zip'
IMAGE = """() => { let s = ''; if (hp75Media[0]) for (const b of engine.FS.readFile(hp75Media[0].path))
  s += String.fromCharCode(b); return btoa(s); }"""
SEED = """data => new Promise((done, failed) => { const open = indexedDB.open('nonpareil-lite-hp75', 1);
  open.onupgradeneeded = () => open.result.createObjectStore('media');
  open.onerror = () => failed(open.error);
  open.onsuccess = () => { const tx = open.result.transaction('media', 'readwrite');
    const image = {name: 'HDRIVE1.lif', locked: false, data: Uint8Array.from(atob(data), c => c.charCodeAt(0))};
    tx.objectStore('media').put({revision: 3, slots: [image, null, null]}, stateKey);
    tx.oncomplete = () => { open.result.close(); done(); }; }; })"""


def image(page):
    return base64.b64decode(page.evaluate(IMAGE))


def ready(page):
    wait_for(page, "document.body.dataset.ready === 'true'", 90)
    page.wait_for_timeout(700)
    return page


def opened(context, file):
    page = context.new_page()
    page.goto(file.resolve().as_uri())
    return ready(page)


def leave(page, file, delay, how):
    page.wait_for_timeout(delay)
    if how == 'reload':
        page.reload()
        return ready(page)
    context = page.context
    page.close(run_before_unload=True)
    time.sleep(1)
    return opened(context, file)


def typed(page, line, wait=2500):
    page.focus('main canvas')
    page.keyboard.press('Escape')
    page.wait_for_timeout(400)
    page.keyboard.type(line, delay=120)
    page.keyboard.press('Enter')
    page.wait_for_timeout(wait)


def copied(page, name):
    typed(page, f"COPY 'PROG' TO '{name}:D1'", 0)
    stop = time.monotonic() + 20
    while name.encode() not in image(page):
        assert time.monotonic() < stop, 'the disc never held ' + name
        page.wait_for_timeout(20)


def pair(page, file):
    """Two windows with nothing left to write. A calculator closed in the middle of a copy resumes it in every
    window that opens it, and the window that saves first is then the only one that can."""
    page.wait_for_timeout(3000)
    typed(page, 'X=1')
    page = leave(page, file, 1000, 'close')
    second = opened(page.context, file)
    page.wait_for_timeout(1500)
    revisions = [window.evaluate('hp75Revision') for window in (page, second)]
    assert revisions[0] == revisions[1], f'a window saved the disc before the case began: {revisions}'
    return page, second


def drive(page, button, index=0):
    page.click('#hp75-link')
    if not page.locator("#hp75-drives").is_visible():
        page.locator("#hp75 summary", has_text="HDRIVE").click()
    page.locator('#hp75-drives fieldset').nth(index).locator(button).click()
    page.click('#hp75-close')


def reconnect(context, file, check, kind):
    """A lost connection must neither stop later saves nor bypass revision checks."""
    page = opened(context, file)
    other = opened(context, file)
    page.evaluate("hp75Database.close()")  # a closed handle with no close event
    drive(page, '[data-new]')
    wait_for(page, "!hp75Saving", 10)
    saved = image(page)
    check(f'{kind}: save a new disc after losing the connection', saved and page.evaluate('hp75Revision === 1'))
    if page.evaluate('hp75StorageBlocked'):
        return
    # A browser can also notify the page before the next timed write.
    page.evaluate("""() => {
      const db = hp75Database;
      db.close();
      db.dispatchEvent(new Event('close'));
      engine.FS.writeFile(hp75Output, new Uint8Array([65, 66]));
    }""")
    wait_for(page, 'hp75Revision === 2 || hp75StorageBlocked', 10)
    check(f'{kind}: timed save after a close event', page.evaluate('!hp75StorageBlocked'))
    check(f'{kind}: read back after another disconnect', page.evaluate("""async () => {
      hp75Database.close();
      const record = await storedHp75Media();
      return record.revision === 2 && record.output.join() === '65,66';
    }"""))
    other.evaluate("hp75Database.close()")
    drive(other, '[data-new]', 1)
    wait_for(other, "!hp75Saving", 10)
    check(f'{kind}: a stale window still gets the conflict warning after reconnecting',
          other.evaluate('hp75StorageBlocked') and 'Another window' in other.locator('#hp75-status').text_content())
    other.close()
    page.reload()
    ready(page)
    check(f'{kind}: only the first disc survives reload',
          image(page) == saved and page.evaluate('hp75Revision === 2 && !hp75Media[1]'))


def no_timer(context, file):
    """Leave the next write for the page's hide handler."""
    page = context.new_page()
    page.add_init_script("""const start = window.setInterval;
        window.setInterval = (fn, ...args) => fn.name === 'hp75MediaTimer' ? 0 : start(fn, ...args);""")
    page.goto(file.resolve().as_uri())
    return ready(page)


def hold_completion(page):
    """Let the database commit, withholding only the page's notification."""
    page.evaluate("""() => {
      const transaction = IDBDatabase.prototype.transaction;
      IDBDatabase.prototype.transaction = function(...args) {
        const tx = transaction.apply(this, args);
        if (this.name === 'nonpareil-lite-hp75' && tx.mode === 'readwrite') {
          IDBDatabase.prototype.transaction = transaction;
          tx.addEventListener('complete', event => {
            event.stopImmediatePropagation();
            window.finishSave = () => tx.oncomplete(event);
          });
        }
        return tx;
      };
    }""")


def hidden_then_closed(context, file):
    page = no_timer(context, file)
    typed(page, "COPY 'PROG' TO 'HIDDEN:D1'", 3500)
    assert b'HIDDEN' in image(page)
    hold_completion(page)
    page.evaluate("""() => {
      Object.defineProperty(document, "hidden", {value: true, configurable: true});
      document.dispatchEvent(new Event("visibilitychange"));
      delete document.hidden;
    }""")
    wait_for(page, "window.finishSave !== undefined", 10)
    typed(page, "COPY 'PROG' TO 'CLOSED:D1'", 3500)
    before = image(page)
    assert b'CLOSED' in before
    # Chromium can run a frame after beforeunload. The closing page must keep
    # one calculator and disc pair even if it gets both events.
    kept = page.evaluate("""() => {
      const put = Storage.prototype.setItem;
      let writes = 0;
      Storage.prototype.setItem = function(key, value) {
        put.call(this, key, value);
        if (key === stateKey || key === packedKey) writes++;
      };
      try {
        window.dispatchEvent(new Event('beforeunload'));
        if (writes !== 1) return false;
        advanceTo(lastTick + 50);
        window.dispatchEvent(new Event('pagehide'));
        return writes === 1;
      } finally {
        Storage.prototype.setItem = put;
        window.dispatchEvent(new Event('pageshow'));
      }
    }""")
    page = leave(page, file, 0, 'close')
    after = image(page)
    page.close(run_before_unload=True)
    return kept and after == before


def delayed_save(context, file):
    first = opened(context, file)
    second = no_timer(context, file)
    assert first.evaluate('hp75Media[0] && !!hp75Media[1]')
    hold_completion(first)
    typed(first, "COPY 'PROG' TO 'EARLY:D1'", 3000)
    wait_for(first, "window.finishSave !== undefined", 10)
    assert b'EARLY' in image(first)
    typed(second, "COPY 'PROG' TO 'LATER:D2'", 3000)
    assert second.evaluate("new TextDecoder().decode(engine.FS.readFile(hp75Media[1].path)).includes('LATER')")
    second.close(run_before_unload=True)
    time.sleep(1)
    first.evaluate("finishSave()")
    first.close(run_before_unload=True)
    time.sleep(1)
    page = opened(context, file)
    return b'EARLY' in image(page), page.evaluate("new TextDecoder().decode(engine.FS.readFile(hp75Media[1].path)).includes('LATER')")


def listing(context, file, check, name):
    page = opened(context, file)
    page.click('#programs-link')
    text = page.locator('#program-text')
    original = text.input_value()
    leave = "!dispatchEvent(new Event('beforeunload', {cancelable: true}))"
    check(f'{name}: unchanged listing leaves quietly', not page.evaluate(leave))
    text.fill('bad instruction')
    page.click('#program-apply')
    check(f'{name}: failed Apply still warns on leaving', page.evaluate(leave))
    text.fill(original)
    check(f'{name}: restoring the text clears the warning', not page.evaluate(leave))
    text.fill('01  07\n02  03\n03  40')
    page.click('#program-apply')
    check(f'{name}: no warning after Apply', not page.evaluate(leave))
    text.fill('01  09')
    check(f'{name}: leaving with typed lines warns', page.evaluate(leave))
    page.click('#program-close')
    page.click('#confirm-action')
    page.locator('#programs').wait_for(state='hidden')
    check(f'{name}: no warning after discarding', not page.evaluate(leave))
    page.close()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--files', type=Path, required=True)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    file, failures = args.files / '75c.html', []

    def check(label, good):
        print('PASS' if good else 'FAIL', label, flush=True)
        if not good:
            failures.append(label)

    with sync_playwright() as pw:
        for kind in (pw.chromium, pw.firefox):
            browser = kind.launch()
            context = browser.new_context()
            listing(context, args.files / '15c.html', check, kind.name)
            context.close()
            context = browser.new_context(viewport={'width': 1300, 'height': 850})
            reconnect(context, file, check, kind.name)
            context.close()
            context = browser.new_context(viewport={'width': 1300, 'height': 850})
            page = opened(context, file)
            drive(page, '[data-new]')
            for line in "EDIT 'PROG'", '10 PRINT 12345', "ASSIGN IO ':D1,:D2,:DL'", "INITIALIZE ':D1'":
                typed(page, line)
            page.wait_for_timeout(4000)
            for name, delay, how in (('A0', 0, 'close'), ('B300', 300, 'close'), ('C1000', 1000, 'close'),
                                     ('D2000', 2000, 'close'), ('E300', 300, 'reload'), ('F0', 0, 'reload')):
                copied(page, name)
                page = leave(page, file, delay, how)
                check(f'{kind.name}: {name} copied to the disc, {how} {delay} ms later: the file is on it',
                      name.encode() in image(page))
            if args.output:
                (args.output / f'lite-disc-{kind.name}.dat').write_bytes(image(page))
            page, second = pair(page, file)
            copied(page, 'QUICK')
            page.close(run_before_unload=True)
            time.sleep(1)
            copied(second, 'LATE')
            second.close(run_before_unload=True)
            time.sleep(1)
            page = opened(context, file)
            check(f'{kind.name}: a window that closed 0 ms after its copy keeps it, although another open one closes later',
                  b'QUICK' in image(page) and b'LATE' not in image(page))
            page, second = pair(page, file)
            copied(page, 'FIRST')
            page.wait_for_timeout(1500)
            wait_for(page, 'hp75StorageBlocked || (!hp75Saving && !hp75Changes(false).size)', 20)
            check(f'{kind.name}: the first of two windows saves its disc', not page.evaluate('hp75StorageBlocked'))
            copied(second, 'SECOND')
            second.close(run_before_unload=True)
            time.sleep(1)
            page = leave(page, file, 0, 'close')
            check(f'{kind.name}: a second window that closes leaves the disc the first one saved', b'FIRST' in image(page))
            check(f'{kind.name}: and puts nothing of its own on it', b'SECOND' not in image(page))
            drive(page, "[data-new]", 1)
            typed(page, "INITIALIZE ':D2'")
            page.wait_for_timeout(2000)
            page.close(run_before_unload=True)
            time.sleep(1)
            check(f"{kind.name}: a close while the hidden save is awaiting completion keeps the latest disc",
                  hidden_then_closed(context, file))
            early, later = delayed_save(context, file)
            check(f"{kind.name}: closing the second window before the first hears of its save leaves D1 intact",
                  early and not later)
            context.close()

            with zipfile.ZipFile(FIXTURE) as states:
                kept = states.read('hp75-disc.dat') if 'hp75-disc.dat' in states.namelist() else b''
            context = browser.new_context()
            page = opened(context, file)
            page.evaluate(SEED, base64.b64encode(kept).decode())
            page = leave(page, file, 0, 'reload')
            check(f'{kind.name}: the disc kept by 1.0 is in the drive', kept and image(page) == kept)
            context.close()
            browser.close()
    if failures:
        raise SystemExit(f'{len(failures)} failures')


if __name__ == '__main__':
    main()
