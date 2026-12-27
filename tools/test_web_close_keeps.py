#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What the HP-75C has just written to its disc and the HP-97 to its paper is still there when the tab is
closed or reloaded right after it, in Chromium and Firefox; and what the released version 1.0 kept opens."""
import base64
import json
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
    # The directory entry can precede the file data. The saved drive must resume the copy.
    for file, delay, how in (('ONEA', 300, 'close'), ('ONEB', 1000, 'close'), ('ONEC', 2000, 'close'),
                             ('TWOA', 300, 'reload'), ('TWOB', 1000, 'reload'), ('TWOC', 2000, 'reload'),
                             ('FAST', 0, 'close')):
        page.keyboard.press('Escape')
        page.wait_for_timeout(400)
        page.keyboard.type(f"COPY 'PROG' TO '{file}:D1'", delay=120)
        if file == 'ONEA':
            page.evaluate(DROP_DISC)  # lose all IndexedDB writes of the first COPY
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


def cut_paper(check, name, browser, base):
    """The calculator save survives, but the final paper transaction does not."""
    context = browser.new_context()

    def opened():
        page = context.new_page()
        page.goto(base + '/#97')
        page.wait_for_function("window.nonpareilTest?.currentModel === '97' && paperKept.model === '97'")
        return page

    page = opened()
    page.evaluate("""async () => {
      stopLoop();
      M.FS.writeFile('/sample', new Uint8Array(168).fill(15));
      cStr('/sample', p => cCall('paper_file', p, 0));
      keepPaper();
      await storedPaper('97');
    }""")
    for lines in (2, 0, 3):
        page.evaluate("""lines => {
          stopLoop();
          if (!lines) cCall('paper_clear');
          else {
            M.FS.writeFile('/sample', new Uint8Array(168 * lines).fill(15));
            cStr('/sample', p => cCall('paper_file', p, 0));
          }
          const method = lines ? 'put' : 'delete', write = IDBObjectStore.prototype[method];
          IDBObjectStore.prototype[method] = function (...args) {
            const request = write.apply(this, args);
            if (this.name === 'rolls') this.transaction.abort();
            return request;
          };
          checkpointSession();
          for (const type of ['beforeunload', 'pagehide', 'visibilitychange'])
            window.addEventListener(type, e => e.stopImmediatePropagation(), true);
        }""", lines)
        page.close()
        if lines == 3:  # Another tab has continued the roll in the meantime.
            other = context.new_page()
            other.goto(base + '/#35')
            other.evaluate(SEED, ['nonpareil-paper', 'rolls', '97', base64.b64encode(bytes([7]) * 168).decode()])
            other.close()
        page = opened()
        roll = tape(page)
        check(f'{name}: {lines} lines after interrupted paper save', roll == bytes([15]) * 168 * lines, len(roll))
    page.evaluate("cCall('paper_clear'); keepPaper()")
    check(f'{name}: recovered paper kept separate from another tab’s printout',
          until(page, lambda: tape(page) == bytes([7]) * 168, 3))
    # The calculator alone fits. Either the roll won't fit or it takes the last space.
    for digit, refuse in (('7', 'paper'), ('8', 'both')):
        denied = page.evaluate("""([digit, refuse]) => {
          stopLoop();
          const tick = () => { for (let i = 0; i < 6; ++i) M._npw_tick(.05); };
          tick(); checkpointSession();
          for (const key of [digit.charCodeAt(0), 13]) {
            M._npw_key(key, 1); tick(); M._npw_release(); tick();
          }
          M.FS.writeFile('/sample', new Uint8Array(168 * 20).fill(15));
          cStr('/sample', p => cCall('paper_file', p, 0));
          const paper = 'nonpareil.paper.close.97', set = Storage.prototype.setItem;
          let denied = false;
          Storage.prototype.setItem = function (key, value) {
            if (refuse === 'paper' ? key === paper : key === 'nonpareil.session.97' && this.getItem(paper)) {
              denied = true;
              throw new DOMException('Full', 'QuotaExceededError');
            }
            set.apply(this, arguments);
          };
          checkpointSession();
          for (const type of ['beforeunload', 'pagehide', 'visibilitychange'])
            window.addEventListener(type, e => e.stopImmediatePropagation(), true);
          return denied;
        }""", [digit, refuse])
        page.close()
        page = opened()
        check(f'{name}: the calculator has priority when storage cannot fit {refuse}',
              denied and until(page, lambda: page.evaluate("text('display_text').trim()").startswith(digit), 3))
    context.close()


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


# Submit the image write but abort its transaction. The page can still save the calculator.
DROP_DISC = """() => {
  const put = IDBObjectStore.prototype.put;
  IDBObjectStore.prototype.put = function (data, key) {
    const request = put.apply(this, arguments);
    if (this.transaction.db.name === 'nonpareil-hp75' && key === 'HDRIVE1.DAT') {
      this.transaction.abort();
      window.dropped = true;
    }
    return request;
  };
}"""
SESSION = "localStorage.getItem('nonpareil.session.75c')"


def refused_drive(check, name, browser, base, output):
    """Warn before losing work in a tab that cannot keep the drive owner's session."""
    context = browser.new_context()
    owner, companion = context.new_page(), context.new_page()
    for tab in (owner, companion):
        tab.goto(base + '/#75c')
        tab.wait_for_function("window.nonpareilTest?.currentModel === '75c'", timeout=90000)
    companion.wait_for_function('hp75Refused && keeper.companion')
    before = owner.evaluate(SESSION)
    warning = companion.locator('#status')
    check(f'{name}: a refused drive warns at open that this HP-75 is not saved',
          warning.is_visible() and 'not saved' in warning.inner_text() and 'Save state as' in warning.inner_text(),
          warning.inner_text())
    companion.screenshot(path=str(output / f'companion-{name}.png'))
    companion.focus('#face')
    companion.keyboard.type('PRINT 84', delay=65)
    leave = "!dispatchEvent(new Event('beforeunload', {cancelable: true}))"
    check(f'{name}: closing before the quiet second asks before losing the line',
          companion.evaluate(leave) and owner.evaluate(SESSION) == before)
    open_model(companion, '35')
    check(f'{name}: the unsaved HP-75 still asks after switching models', companion.evaluate(leave))
    companion.evaluate("dispatchEvent(new Event('pagehide'))")
    check(f'{name}: a companion switching models leaves the drive owner’s session alone',
          owner.evaluate(SESSION) == before)
    context.close()


def lost_write(check, name, browser, base, output):
    """A real close with a deterministic loss of the last asynchronous write, even on a fast machine."""
    with zipfile.ZipFile(FIXTURE) as states:
        old = states.read('hp75-disc.dat')
        released_session = json.dumps({'state': base64.b64encode(states.read('75c.nst')).decode(), 'modules': []})
    context = browser.new_context()
    control = context.new_page()
    control.route('**/control', lambda route: route.fulfill(content_type='text/html', body='control'))
    control.goto(base + '/control')  # same storage without a second calculator or drive

    def seed(data):
        control.evaluate(SEED, ['nonpareil-hp75', 'files', 'HDRIVE1.DAT', base64.b64encode(data).decode()])

    def reopen():
        tab = context.new_page()
        tab.goto(base + '/#75c')
        tab.wait_for_function("window.nonpareilTest?.currentModel === '75c'", timeout=90000)
        return tab

    seed(old)
    page = reopen()
    check(f'{name}: mounted the image from 1.0', image(page) == old)
    waiting = context.new_page()
    waiting.goto(base + '/#35')
    waiting.wait_for_function("window.nonpareilTest?.currentModel === '35'")
    page.evaluate(DROP_DISC)
    page.evaluate("""() => {
      const fs = nonpareilTest.module().FS, path = '/hp75/HDRIVE1.DAT', data = fs.readFile(path);
      data[data.length - 1] ^= 1;
      fs.writeFile(path, data);
    }""")
    edited = old[:-1] + bytes([old[-1] ^ 1])
    page.wait_for_function('window.dropped')
    page.wait_for_timeout(300)
    page.close(run_before_unload=True)
    control.wait_for_function(SESSION)
    control.wait_for_timeout(500)
    recovery = "Object.keys(localStorage).filter(k => k.startsWith('nonpareil.hp75.close.'))"
    pair = control.evaluate(SESSION)
    records = control.evaluate(recovery)
    check(f'{name}: one closing copy holds the calculator and changed sector', len(records) == 1 and
          control.evaluate("([k,s]) => JSON.parse(localStorage[k]).session === s", [records[0], pair]))
    if not records:
        page = reopen()
        check(f'{name}: last sector survives a dropped disc write', image(page) == edited)
        context.close()
        return
    key = records[0]
    saved = control.evaluate("k => localStorage[k]", key)

    # A second tab may still own the drive. Closing its companion cannot claim this checkpoint.
    control.evaluate("""() => new Promise(done => navigator.locks.request('nonpareil-hp75-file-HDRIVE1.DAT',
      () => new Promise(release => { window.unlock = release; done(); })))""")
    busy = reopen()
    check(f'{name}: another tab holds the image', not image(busy))
    busy.close(run_before_unload=True)
    control.wait_for_timeout(500)
    control.evaluate("unlock()")
    check(f'{name}: companion left both copies', control.evaluate(SESSION) == pair and
          control.evaluate("k => localStorage[k]", key) == saved)

    # Abort recovery itself. Closing this page must not replace the checkpoint.
    interrupted = context.new_page()
    interrupted.add_init_script('(' + DROP_DISC + ')()')
    interrupted.goto(base + '/#75c')
    interrupted.wait_for_function("window.nonpareilTest?.currentModel === '75c'", timeout=90000)
    check(f'{name}: interrupted recovery keeps the pair', interrupted.evaluate('window.dropped') and
          interrupted.evaluate("k => localStorage[k]", key) == saved)
    interrupted.close(run_before_unload=True)
    control.wait_for_timeout(500)
    check(f'{name}: closing after an abort keeps the calculator', control.evaluate(SESSION) == pair)

    # Same name, size and last sector. A change elsewhere must stop the entire replay.
    foreign = bytearray(old)
    foreign[256] ^= 1
    seed(foreign)
    conflict = reopen()
    check(f'{name}: foreign image reported', conflict.locator('#hp75-save-recovery').is_visible())
    if conflict.locator('#hp75-save-recovery').is_visible():
        conflict.screenshot(path=str(output / f'close-recovery-{name}.png'))
        with conflict.expect_download() as download:
            conflict.click('#hp75-save-recovery')
        check(f'{name}: unresolved pair downloads intact', download.value.path().read_text() == saved)
    conflict.close()
    check(f'{name}: no patch on a foreign image', control.evaluate("""() => new Promise(done => {
      const open = indexedDB.open('nonpareil-hp75', 1);
      open.onsuccess = () => {
        const get = open.result.transaction('files').objectStore('files').get('HDRIVE1.DAT');
        get.onsuccess = () => { done(get.result.at(-1)); open.result.close(); };
      };
    })""") == old[-1] and control.evaluate("k => localStorage[k]", key) == saved)

    # A previous page has saved a different session. Its disc must not receive an old change.
    seed(old)
    control.evaluate("s => localStorage.setItem('nonpareil.session.75c', s)", released_session)
    older = reopen()
    check(f'{name}: an older session detaches the recovery copy',
          image(older) == old and older.evaluate("k => localStorage[k]", key) == saved and
          older.locator('#hp75-save-recovery').is_visible())
    older.close()
    control.evaluate("s => localStorage.setItem('nonpareil.session.75c', s)", pair)
    # This tab was already open on another model when the first one closed.
    open_model(waiting, '75c')
    page = waiting
    check(f'{name}: last sector survives a dropped disc write', image(page) == edited)
    check(f'{name}: replay retired only its own record', control.evaluate(recovery) == [])
    page.close()
    # Crash between the image commit and removing the journal.
    control.evaluate("""([k,v,s]) => { localStorage[k] = v; localStorage.setItem('nonpareil.session.75c', s); }""",
                     [key, saved, pair])
    page = reopen()
    check(f'{name}: a repeated replay is harmless', image(page) == edited and control.evaluate(recovery) == [])
    # The synchronous store is full. An incomplete checkpoint must not replace the previous one.
    page.evaluate(DROP_DISC)
    warned = page.evaluate("""() => {
      const set = Storage.prototype.setItem;
      window.full = 'nonpareil.hp75.close.';
      Storage.prototype.setItem = function (key, value) {
        if (key.startsWith(window.full)) throw new DOMException('full', 'QuotaExceededError');
        set.call(this, key, value);
      };
      const fs = nonpareilTest.module().FS, path = '/hp75/HDRIVE1.DAT', data = fs.readFile(path);
      data[data.length - 1] ^= 2;
      fs.writeFile(path, data);
      return !dispatchEvent(new Event('beforeunload', {cancelable: true}));
    }""")
    check(f'{name}: quota warning and previous session intact', warned and control.evaluate(SESSION) == pair)
    page.evaluate("""() => {
      window.full = 'nonpareil.session.';
      dispatchEvent(new Event('beforeunload'));
      dispatchEvent(new Event('beforeunload'));
    }""")
    check(f'{name}: retry after a failed publication keeps just one draft',
          control.evaluate(SESSION) == pair and len(control.evaluate(recovery)) == 1)
    page.evaluate("window.full = 'none'; dispatchEvent(new Event('beforeunload'))")
    check(f'{name}: retry when space returns publishes that draft', len(control.evaluate(recovery)) == 1 and
          control.evaluate("k => JSON.parse(localStorage[k]).session === " + SESSION, control.evaluate(recovery)[0]))
    context.close()


def close_pair(check, name, browser, base):
    """A frame between beforeunload and pagehide can write another sector."""
    page = browser.new_page()
    page.goto(base + '/#75c')
    page.wait_for_function("window.nonpareilTest?.currentModel === '75c'", timeout=90000)
    stored = page.evaluate("""async () => {
      stopLoop();
      const name = 'HDRIVE1.DAT', path = hp75ImagePath(name);
      const write = n => M.FS.writeFile(path, new Uint8Array(n * 256));
      const count = async () => (await hp75StoreGet(name))?.length / 256;
      write(1);
      dispatchEvent(new Event('beforeunload'));
      write(2);
      await hp75Held.get(name).saving;
      const pending = await count();
      // The normal frame or the status interval can run again even after
      // beforeunload. Stop the next save before it publishes the calculator.
      const save = stagedResult;
      stagedResult = () => null; // Firefox interrupts pagehide during the second save.
      write(3);
      hp75DiscTimer();
      await new Promise(done => setTimeout(done, 110));
      hp75DiscTimer();
      await hp75Held.get(name).saving;
      const timer = await count();
      lastFrame -= 1;
      dispatchEvent(new Event('pagehide'));
      stagedResult = save;
      const interrupted = await count();
      dispatchEvent(new Event('pageshow'));
      dispatchEvent(new Event('beforeunload'));
      await hp75Held.get(name).saving;
      const resumed = await count(), last = localStorage['nonpareil.session.75c'];
      write(4);
      dispatchEvent(new Event('beforeunload'));
      // Lose the last publication before the browser returns to the event loop.
      localStorage['nonpareil.session.75c'] = last;
      await hp75Held.get(name).saving;
      return [pending, timer, interrupted, resumed, await count()];
    }""")
    check(f'{name}: a later sector waits for the matching calculator save', stored == [1, 1, 1, 3, 3], stored)
    page.context.close()


def listing(check, name, browser, base):
    page = new_page(browser, base)
    open_model(page, '15c')
    page.click('[data-tab="programs"]')
    page.click('#pm-edit-text')
    text = page.locator('#pm-text')
    original = text.input_value()
    leave = "!dispatchEvent(new Event('beforeunload', {cancelable: true}))"
    check(f'{name}: unchanged listing leaves quietly', not page.evaluate(leave))
    text.fill('bad instruction')
    page.click('#pm-accept')
    check(f'{name}: failed conversion still warns on leaving', page.evaluate(leave))
    text.fill(original)
    check(f'{name}: restoring the text clears the warning', not page.evaluate(leave))
    for button in ('cancel', 'accept'):
        text.fill('01  07\n02  03\n03  40')
        check(f'{name}: leaving with typed lines warns', page.evaluate(leave))
        page.click('#pm-' + button)
        check(f'{name}: no warning after {button}', not page.evaluate(leave))
        if button == 'cancel':
            page.click('#pm-edit-text')
    page.context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base:
        for name, launch in (('chromium', chromium), ('firefox', firefox)):
            with launch() as browser:
                listing(check, name, browser, base)
                refused_drive(check, name, browser, base, args.output)
                lost_write(check, name, browser, base, args.output)
                close_pair(check, name, browser, base)
                released(check, name, browser, base)
                cut_paper(check, name, browser, base)
                paper(check, name, browser, base, args.output)
                dropped(check, name, browser, base)
                disc(check, name, browser, base, args.output)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
