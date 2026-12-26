#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What the HP-75C has just written to its disc and the HP-97 to its paper is still there when the tab is
closed or reloaded right after it, in Chromium and Firefox; and what the released version 1.0 kept opens."""
import base64
import time
import zipfile

from web_test_support import ROOT, Checks, Printer, arguments, chromium, firefox, new_page, open_model, served, until

FIXTURE = ROOT / 'tests/fixtures/states-1.0.zip'
IMAGE = """() => { let s = ''; try { for (const b of window.nonpareilTest.module().FS.readFile('/hp75/HDRIVE1.DAT'))
  s += String.fromCharCode(b); } catch (e) { /* no medium yet */ } return btoa(s); }"""
TAPE = """() => { const m = window.nonpareilTest.module(), data = m._npw_paper_data(); let s = '';
  for (const b of m.HEAPU8.subarray(data, data + m._npw_paper_lines() * 168)) s += String.fromCharCode(b); return btoa(s); }"""
SEED = """([name, store, key, data]) => new Promise((done, failed) => { const open = indexedDB.open(name, 1);
  open.onupgradeneeded = () => open.result.createObjectStore(store);
  open.onerror = () => failed(open.error);
  open.onsuccess = () => { const tx = open.result.transaction(store, 'readwrite');
    tx.objectStore(store).put(Uint8Array.from(atob(data), c => c.charCodeAt(0)), key);
    tx.oncomplete = () => { open.result.close(); done(); }; }; })"""


def image(page):
    return base64.b64decode(page.evaluate(IMAGE))


def disc_file(raw, name):
    """The complete run of 256-byte sectors described by a LIF directory entry."""
    start = int.from_bytes(raw[8:12], 'big') * 256
    size = int.from_bytes(raw[16:20], 'big') * 256
    for offset in range(start, start + size, 32):
        if raw[offset:offset + 10].rstrip() == name.encode():
            first = int.from_bytes(raw[offset + 12:offset + 16], 'big') * 256
            length = int.from_bytes(raw[offset + 16:offset + 20], 'big') * 256
            return raw[first:first + length]
    return b''


def tape(page):
    return base64.b64decode(page.evaluate(TAPE))


def leave(page, base, model, delay, how):
    """The tab closed (or reloaded) `delay` ms from now; the page as it opens next time."""
    page.wait_for_timeout(delay)
    if how == 'reload':
        page.reload()
    else:
        context = page.context
        page.close(run_before_unload=True)
        time.sleep(1)
        page = context.new_page()
        page.goto(base + '/#' + model)
    page.wait_for_function('m => window.nonpareilTest && window.nonpareilTest.currentModel === m', arg=model,
                           timeout=90000)
    page.wait_for_timeout(1500)
    return page


def typed(page, *lines):
    page.focus('#face')
    page.keyboard.press('Escape')
    page.wait_for_timeout(400)
    for line in lines:
        page.keyboard.type(line, delay=120)
        page.keyboard.press('Enter')
        page.wait_for_timeout(2500)


def disc(check, name, browser, base, output):
    page = new_page(browser, base)
    open_model(page, '75c')
    page = leave(page, base, '75c', 1500, 'close')
    typed(page, "EDIT 'PROG'", *(f"{n * 10} PRINT '{chr(64 + n) * 52}'" for n in range(1, 10)),
          "ASSIGN IO ':D1,:PR'", "INITIALIZE ':D1'")
    until(page, lambda: image(page)[:2] == b'\x80\x00', 20)
    page.wait_for_timeout(4000)
    typed(page, "COPY 'PROG' TO 'TEST:D1'")
    page.wait_for_timeout(3000)
    reference = disc_file(image(page), 'TEST')
    check(f'{name}: the uninterrupted copy spans three sectors', len(reference) == 768)
    # IndexedDB cannot guarantee a write when the page closes in the same instant that the file appears.
    for file, delay, how in (('ONEA', 300, 'close'), ('ONEB', 1000, 'close'), ('ONEC', 2000, 'close'),
                             ('TWOA', 300, 'reload'), ('TWOB', 1000, 'reload'), ('TWOC', 2000, 'reload'),
                             ('FAST', 0, 'close')):
        page.keyboard.press('Escape')
        page.wait_for_timeout(400)
        page.keyboard.type(f"COPY 'PROG' TO '{file}:D1'", delay=120)
        page.keyboard.press('Enter')
        until(page, lambda: file.encode() in image(page), 20, 20)
        if file == 'FAST':
            # Firefox can interrupt pagehide. Check what beforeunload alone saves.
            check(f'{name}: the closing calculator was kept before pagehide', page.evaluate("""() => {
              const previous = localStorage.getItem('nonpareil.session.75c');
              window.dispatchEvent(new Event('beforeunload'));
              return localStorage.getItem('nonpareil.session.75c') !== previous;
            }"""))
        page = leave(page, base, '75c', delay, how)
        check(f'{name}: HP-75C, {how} {delay} ms later, {file} and the original are complete',
              reference and until(page, lambda: disc_file(image(page), file) == reference, 12) and
              disc_file(image(page), 'TEST') == reference)
    typed(page, "CAT ':D1'")
    page.screenshot(path=str(output / f'close-keeps-75c-{name}.png'))
    (output / f'disc-{name}.dat').write_bytes(image(page))
    page.context.close()


def pass_paper(check, name, browser, base):
    page = new_page(browser, base)
    def print_digit(tab, digit):
        printer = Printer(tab, base, '97')
        printer.label(1, 0)
        before = printer.lines()
        tab.focus('#face')
        tab.keyboard.press(digit, delay=80)
        tab.keyboard.press('Enter', delay=80)
        printer.key(-14)
        until(tab, lambda: printer.lines() > before, 8, 20)
        tab.wait_for_timeout(500)
        return tape(tab)

    one = print_digit(page, '1')
    open_model(page, '35')
    other = page.context.new_page()
    other.goto(base + '/#35')
    other.wait_for_function("window.nonpareilTest?.currentModel === '35'")
    two = print_digit(other, '2')
    other.close()
    three = print_digit(page, '3')
    page = leave(page, base, '97', 500, 'reload')
    check(f'{name}: taking turns at the printer keeps all three lines',
          two.startswith(one) and len(two) > len(one) and three.startswith(two) and len(three) > len(two)
          and tape(page) == three, [len(t) // 168 for t in (one, two, three, tape(page))])
    open_model(page, '35')
    page.evaluate("""() => {
      const get = IDBObjectStore.prototype.get;
      IDBObjectStore.prototype.get = function (key) {
        const request = get.call(this, key);
        if (this.name === 'rolls' && key === '97') {
          IDBObjectStore.prototype.get = get;
          window.readFailed = true;
          this.transaction.abort();
        }
        return request;
      };
    }""")
    four = print_digit(page, '4')
    failed = page.evaluate('window.readFailed')
    page = leave(page, base, '97', 500, 'reload')
    check(f'{name}: printing after a failed read leaves the stored paper intact',
          failed and four and tape(page) == three)
    page.context.close()


def paper(check, name, browser, base, output):
    pass_paper(check, name, browser, base)
    page = new_page(browser, base)
    printer = Printer(page, base, '97')
    printer.label(1, 0)
    for delay, how in ((0, 'close'), (300, 'close'), (1000, 'close'), (2000, 'close'), (300, 'reload')):
        printer.page, before = page, printer.lines()
        page.focus('#face')
        for key in '2', 'Enter':
            page.keyboard.press(key, delay=80)
            page.wait_for_timeout(100)
        printer.key(-14)
        until(page, lambda: printer.lines() > before, 8, 20)
        printed = tape(page)
        page = printer.page = leave(page, base, '97', delay, how)
        check(f'{name}: HP-97, a line printed, {how} {delay} ms later: it is on the paper',
              printed and tape(page) == printed, (len(printed) // 168, len(tape(page)) // 168))
    (output / f'paper-{name}.dat').write_bytes(tape(page))
    # Closed while the kept roll is still being read: it stays.
    open_model(page, '35')
    page.reload()
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    page.wait_for_timeout(1000)
    printed = printed and page.evaluate(
        """async () => { await window.nonpareilTest.openModel('97', 'adaptive'); dispatchEvent(new Event('pagehide')); return true; }""")
    page = printer.page = leave(page, base, '97', 1000, 'reload')
    check(f'{name}: HP-97, left before its kept paper was read back: the paper is there', printed and tape(page))
    for delay in (300, 0):
        if not tape(page):
            printer.key(-14)
            page.wait_for_timeout(4000)
        page.evaluate("document.getElementById('paper-clear').click()")
        page.click('#confirm-tear')
        until(page, lambda: not tape(page), 5, 20)
        page = printer.page = leave(page, base, '97', delay, 'close')
        check(f'{name}: HP-97, paper torn off, closed {delay} ms later: it stays torn off', not tape(page),
              len(tape(page)) // 168)
    page.context.close()


def dropped(check, name, browser, base):
    """The browser drops the page's connections to its storage without an event."""
    page = new_page(browser, base)
    page.context.add_init_script("""{ window.connections = []; const open = IDBFactory.prototype.open;
      IDBFactory.prototype.open = function (...args) { const request = open.apply(this, args);
        request.addEventListener('success', () => window.connections.push(request.result)); return request; }; }""")
    page.reload()
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    printer = Printer(page, base, '97')
    page.wait_for_timeout(1000)
    for line in 1, 2:
        before = printer.lines()
        printer.key(-14)
        until(page, lambda: printer.lines() > before, 8, 20)
        page.wait_for_timeout(3000)
        if line == 1:
            closed = page.evaluate('connections.map(db => db.close()).length')
    printed = tape(page)
    page = leave(page, base, '97', 0, 'reload')
    check(f'{name}: HP-97, a line printed after the browser dropped its storage connection: it is on the paper',
          closed and printed and tape(page) == printed, (closed, len(printed) // 168, len(tape(page)) // 168))
    page.context.close()


def released(check, name, browser, base):
    """The records as version 1.0 wrote them, put into the store where it kept them."""
    with zipfile.ZipFile(FIXTURE) as states:
        if 'hp75-disc.dat' not in states.namelist():
            return check(f'{name}: the fixture holds the disc and the paper of 1.0', False)
        kept = {n: states.read(n) for n in ('hp75-disc.dat', '97-paper.dat')}
    page = new_page(browser, base)
    seeds = (('nonpareil-hp75', 'files', 'HDRIVE1.DAT', kept['hp75-disc.dat']),
             ('nonpareil-paper', 'rolls', '97', kept['97-paper.dat']))
    for database, store, key, data in seeds:
        page.evaluate(SEED, [database, store, key, base64.b64encode(data).decode()])
    page = leave(page, base, page.evaluate('window.nonpareilTest.currentModel'), 0, 'reload')
    open_model(page, '97')
    page.wait_for_timeout(1000)
    check(f'{name}: the HP-97 paper kept by 1.0 is there', tape(page) == kept['97-paper.dat'])
    open_model(page, '75c')
    page.wait_for_timeout(1000)
    check(f'{name}: the HP-75C disc kept by 1.0 is in the drive', image(page) == kept['hp75-disc.dat'])
    page.context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base:
        for name, launch in (('chromium', chromium), ('firefox', firefox)):
            with launch() as browser:
                released(check, name, browser, base)
                paper(check, name, browser, base, args.output)
                dropped(check, name, browser, base)
                disc(check, name, browser, base, args.output)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
