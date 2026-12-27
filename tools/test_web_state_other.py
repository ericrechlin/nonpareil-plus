#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Open State with a file of another calculator opens that calculator; the one in front is kept, and a file that
cannot be read changes nothing. The import of a DM41 dump or a V41
configuration keeps what it replaces in the same way."""
from web_test_support import Checks, arguments, choose_state, chromium, display, new_page, open_model, served


def keys(page, digits):
    page.focus('#face')
    page.keyboard.type(digits, delay=250)
    page.wait_for_timeout(700)


def open_state(page, data):
    choose_state(page, data)
    page.wait_for_timeout(3000)


def conflicted_backup(check, browser, base):
    first = new_page(browser, base)
    open_model(first, '25')
    with first.expect_download() as download:
        first.evaluate("document.getElementById('state-save').click()")
    state = download.value.path().read_bytes()
    second = first.context.new_page()
    second.goto(base + '/#25')
    second.wait_for_function("window.nonpareilTest?.currentModel === '25'")
    keys(first, '22')
    open_model(first, '34c')
    first.close()
    saved = "localStorage.getItem('nonpareil.session.25')"
    original = second.evaluate(saved)
    keys(second, '77')
    before = display(second)
    open_model(second, '34c')
    open_state(second, state)
    second.evaluate("document.getElementById('state-restore').click()")
    second.locator('#confirm-buttons button').nth(1).click()
    second.wait_for_timeout(1000)
    check('A backup after a conflict holds this tab’s calculator', '77' in before and display(second) == before,
          (before, display(second)))
    open_model(second, '34c')
    check('The other tab’s save stays intact', original and second.evaluate(saved) == original)
    second.context.close()


# The page's clock, as many days ahead as this storage says, also after a reload and in every tab.
CLOCK = """(() => { const now = Date.now; Date.now = () => now() + 864e5 * (localStorage.getItem('test-days') || 0); })()"""
THERE = "keptStateStore('readonly', store => store.getAllKeys(keptStateRange('25')))"


def days(page, more):
    page.evaluate("more => localStorage.setItem('test-days', Number(localStorage.getItem('test-days') || 0) + more)", more)


def offered(page):
    page.evaluate("document.getElementById('state-restore').click()")
    page.wait_for_timeout(700)
    return page.locator('#confirm-buttons button').all_inner_texts()


def backups_stay(check, browser, base):
    """What a backup alone holds is not removed: in one tab, with the clock set back, and when another tab opened it."""
    page = new_page(browser, base)
    page.context.add_init_script(CLOCK)
    page.reload()
    page.wait_for_function('window.nonpareilTest?.currentModel', timeout=90000)
    open_model(page, '25')
    page.wait_for_timeout(1500)
    keys(page, '11')
    with page.expect_download() as download:
        page.evaluate("document.getElementById('state-save').click()")
    state = download.value.path().read_bytes()
    def five():
        for number in range(6):
            days(page, 2)
            keys(page, f'2{number}')
            open_state(page, state)
        there = page.evaluate(THERE)
        check('Five backups, each two days after the other', len(there) == 5, there)
    five()
    days(page, -3)
    keys(page, '77')
    held = display(page)
    for _ in range(6):
        open_state(page, state)
    shown = offered(page)
    page.locator('#confirm-buttons button').nth(6).click()
    page.wait_for_timeout(1500)
    check('The clock set back, six states opened: what was keyed in before them is still a backup', '77' in held and display(page) == held,
          (display(page), held, shown, page.evaluate(THERE)))
    days(page, 9)
    five()
    # The oldest one is opened, here and in another tab, and nothing is saved after it, as if the browser ended.
    for where in ('this tab', 'another tab', 'this tab when its new number cannot be written'):
        five()
        tab = page
        if where == 'another tab':
            tab = page.context.new_page()
            tab.goto(base + '/#25')
            tab.wait_for_function("window.nonpareilTest?.currentModel === '25'")
            tab.wait_for_timeout(1500)
        oldest = page.evaluate("async () => { const keys = await %s; return keptStateStore('readonly', store => store.get(keys[0])); }" % THERE)
        days(tab, 2)
        count = len(offered(tab))
        tab.evaluate("window.realKeep = keepSession; keepSession = () => undefined")
        if 'cannot' in where:   # one write is refused
            tab.evaluate('''() => { const put = IDBObjectStore.prototype.put; window.refused = 0;
              IDBObjectStore.prototype.put = function (...given) {
                if (this.transaction.db.name !== 'nonpareil-kept-states') return put.apply(this, given);
                IDBObjectStore.prototype.put = put; window.refused++;
                throw new DOMException('', 'QuotaExceededError'); }; }''')
        tab.locator('#confirm-buttons button').nth(count - 2).click()
        tab.wait_for_timeout(1500)
        if 'cannot' in where:
            check('One write was refused', tab.evaluate('window.refused') == 1)
        if tab is not page:   # and this one keeps something
            page.bring_to_front()
            keys(page, '3')
            open_state(page, state)
        there = page.evaluate("async () => { const keys = await %s; return Promise.all(keys.map(key => keptStateStore('readonly', store => store.get(key)))); }" % THERE)
        check(f'The oldest backup, opened in {where}, is still there', oldest in there, (count, len(there)))
        tab.evaluate("keepSession = realKeep")
        if tab is not page:
            tab.close()
    check('No error on the page of the backups', not page.errors, page.errors)
    page.context.close()


def refused_backup(check, browser, base):
    """The other tab may prune as soon as a backup opens, even if its first change of number failed."""
    page = new_page(browser, base)
    open_model(page, '25')
    keys(page, '77')
    expected = display(page)
    oldest = page.evaluate("""async () => {
      const value = currentSession();
      await keptStateStore('readwrite', store => {
        store.put(value, ['25', 1]);
        for (let n = 2; n <= 4; ++n) store.put(value + ' ', ['25', n]);
        return store.count();
      });
      return value;
    }""")
    tab = page.context.new_page()
    tab.goto(base + '/#25')
    tab.wait_for_function("window.nonpareilTest?.currentModel === '25' && keptStates.keys.length === 4")
    keys(tab, '3')
    offered(tab)
    tab.evaluate("""() => {
      keepSession = () => undefined;
      const put = IDBObjectStore.prototype.put;
      IDBObjectStore.prototype.put = function (...args) {
        if (this.transaction.db.name !== 'nonpareil-kept-states') return put.apply(this, args);
        IDBObjectStore.prototype.put = put;
        throw new DOMException('', 'QuotaExceededError');
      };
    }""")
    tab.click('#open-state-1')
    tab.wait_for_timeout(1000)
    check('Retry opening the backup after one refused write', display(tab) == expected and '77' in expected, display(tab))
    page.evaluate("""async () => listKeptStates('25', await keepReplacedState('25', currentSession() + ' '))""")
    check('A second tab still has the opened backup after pruning',
          oldest in page.evaluate("keptStateStore('readonly', store => store.getAll())"))
    keys(tab, '4')
    before = display(tab)
    offered(tab)
    tab.evaluate("""() => { IDBObjectStore.prototype.put = () => { throw new DOMException('', 'QuotaExceededError'); }; }""")
    tab.click('#open-state-3')
    tab.wait_for_selector('#download-backup')
    with tab.expect_download() as download:
        tab.click('#download-backup')
    import base64
    import json
    check('No room to protect a backup: offer the state and leave the calculator alone',
          display(tab) == before and download.value.path().read_bytes() == base64.b64decode(json.loads(oldest)['state']))
    # Let the other tab make its next backup between the refused write and the retry.
    offered(tab)
    tab.evaluate("""() => {
      const store = keptStateStore;
      keptStateStore = (...args) => store(...args).catch(async error => {
        keptStateStore = store;
        await new Promise(done => { window.retryBackup = done; });
        throw error;
      });
    }""")
    tab.click('#open-state-3')
    tab.wait_for_function('!!window.retryBackup')
    page.evaluate("""async () => listKeptStates('25', await keepReplacedState('25', currentSession()))""")
    check('The other tab retired the selected backup', ['25', 3] not in page.evaluate(THERE))
    tab.evaluate('retryBackup()')
    tab.wait_for_function("""document.querySelector('#download-backup')?.offsetWidth ||
      document.querySelector('#status').textContent.includes('State restore failed')""")
    if check('Offer the backup already read even after pruning', tab.is_visible('#download-backup')):
        with tab.expect_download() as copy:
            tab.click('#download-backup')
        check('The download still holds the selected state', display(tab) == before and
              copy.value.path().read_bytes() == download.value.path().read_bytes())
    page.context.close()


def backup_modules(check, browser, base):
    """A backup may be the only remaining copy of a module. Reopen its download in a new page."""
    from test_web_state_module import RELEASED, answer
    import zipfile

    def fresh():
        page = new_page(browser, base)
        open_model(page, '41cx')
        page.wait_for_timeout(1200)
        return page

    page = fresh()
    with page.expect_download() as saved:
        page.evaluate("document.getElementById('state-save').click()")
    with zipfile.ZipFile(RELEASED) as archive:
        module = archive.read('own-module.mod')
        choose_state(page, archive.read('own-module.nst'))
    answer(page, 'own.mod', module)
    installed = "document.getElementById('module-ports').textContent.includes('OWN MODULE')"
    page.wait_for_function(installed)
    open_state(page, saved.value.path().read_bytes())
    page.reload()
    page.wait_for_function("window.nonpareilTest?.currentModel === '41cx' && keptStates.keys.length === 2")
    full = """() => { IDBObjectStore.prototype.put = () => { throw new DOMException('', 'QuotaExceededError'); }; }"""
    page.evaluate(full)
    offered(page)
    page.locator('#confirm-buttons button').nth(1).click()
    with page.expect_download() as saved:
        page.click('#download-backup')
    if not check('The backup download includes the module', zipfile.is_zipfile(saved.value.path())):
        page.context.close()
        return
    with zipfile.ZipFile(saved.value.path()) as archive:
        state, mod = sorted(archive.namelist(), key=lambda name: name.endswith('.mod'))
        files = archive.read(state), archive.read(mod)
    page.context.close()
    page = fresh()
    page.evaluate(full)
    choose_state(page, files[0], state)
    answer(page, mod, files[1])
    page.click('#open-without-backup')
    page.wait_for_function(installed)
    check('The files alone restore the HP-41 while storage is still full', files[1] == module)
    page.context.close()


def opened_and_closed(check, browser, base):
    """The state that was opened is what comes back, also when no key was pressed after it."""
    page = new_page(browser, base)
    open_model(page, '25')
    page.wait_for_timeout(1500)
    keys(page, '125')
    with page.expect_download() as download:
        page.evaluate("document.getElementById('state-save').click()")
    state = download.value.path().read_bytes()
    for wait in (0, 3000):   # before and after the save that follows an input
        keys(page, '77')
        older = display(page)
        open_model(page, '34c')
        page.wait_for_timeout(1500)
        choose_state(page, state)
        page.wait_for_function("window.nonpareilTest?.currentModel === '25'")
        page.wait_for_timeout(300 + wait)
        opened = display(page)
        page.reload()
        page.wait_for_function("window.nonpareilTest?.currentModel === '25'")
        page.wait_for_timeout(1500)
        check(f'A state opened from another calculator comes back after a reload, {wait} ms later',
              '125' in opened and display(page) == opened, (older, opened, display(page)))
    # The browser has no room when the calculator is left, and has some again later.
    for back, other in ((True, '34c'), (False, '34c'), (False, '75c')):
        keys(page, '4')
        open_model(page, '34c')
        page.wait_for_timeout(1500)
        open_model(page, '25')
        page.wait_for_timeout(1500)
        page.evaluate('''() => {
          const set = Storage.prototype.setItem;
          Storage.prototype.setItem = function (key, value) {
            if (window.noRoom && key.startsWith('nonpareil.session.')) throw new DOMException('no room', 'QuotaExceededError');
            return set.call(this, key, value);
          };
          window.noRoom = true;
        }''')
        keys(page, '9')
        newer = display(page)
        open_model(page, other)
        page.wait_for_timeout(1500)
        page.evaluate('window.noRoom = false')
        if back:
            open_model(page, '25')
            page.wait_for_timeout(300)
        page.reload()
        page.wait_for_function("window.nonpareilTest?.currentModel")
        page.wait_for_timeout(1500)
        open_model(page, '25')
        page.wait_for_timeout(1500)
        check('A save that failed is made up for ' + ('after switching back' if back else 'while the ' + other + ' is in front'),
              '9' in newer and display(page) == newer, (newer, display(page)))
    page.context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    model = 'nonpareilTest.currentModel'
    with served(args.url) as base, chromium() as browser:
        conflicted_backup(check, browser, base)
        refused_backup(check, browser, base)
        backup_modules(check, browser, base)
        backups_stay(check, browser, base)
        opened_and_closed(check, browser, base)
        page = new_page(browser, base)
        page.context.add_init_script(CLOCK)
        page.reload()
        page.wait_for_function('window.nonpareilTest?.currentModel', timeout=90000)
        open_model(page, '25')
        page.wait_for_timeout(1500)
        keys(page, '125')
        with page.expect_download() as download:
            page.evaluate("document.getElementById('state-save').click()")
        state = open(download.value.path(), 'rb').read()
        open_model(page, '34c')
        page.wait_for_timeout(1500)
        keys(page, '534')   # the first key only clears Pr Error of a cold start
        open_state(page, state)
        check('The calculator of the file opens', page.evaluate(model) == '25', page.evaluate(model))
        check('It shows what the file holds', '125' in display(page), repr(display(page)))
        open_model(page, '34c')
        page.wait_for_timeout(1500)
        check('The calculator that was in front is kept', '34' in display(page), repr(display(page)))
        for name, data in (('half a state', state[:len(state) // 2]), ('no state', b'no state')):
            open_state(page, data)
            check(f'{name}: the calculator in front stays', page.evaluate(model) == '34c' and '34' in display(page),
                  (page.evaluate(model), display(page)))
        # What the 25 held before a state file opens it is kept, five at most, and Open state offers it.
        def labels():
            page.evaluate("document.getElementById('state-restore').click()")
            page.wait_for_timeout(500)
            return page.locator('#confirm-buttons button').all_inner_texts()
        open_model(page, '25')
        page.wait_for_timeout(1500)
        for number in range(1, 8):
            keys(page, '%d7' % number)
            open_model(page, '34c')
            page.wait_for_timeout(1000)
            days(page, 2)
            open_state(page, state)
        shown = labels()
        check('Five backups and the file are offered', len(shown) == 7 and shown[0] == 'Choose a file…'
              and all(text.startswith('Backup, ') for text in shown[1:6]) and shown[6] == 'Cancel', shown)
        if shown:
            page.screenshot(path=str(args.output / 'open-state.png'))
        if len(shown) > 1:
            page.locator('#confirm-buttons button').nth(1).click()
            page.wait_for_timeout(1500)
        check('The newest backup holds what the 25 showed', display(page).strip().endswith('77') or '77' in display(page), repr(display(page)))
        with page.expect_file_chooser() as chosen:
            if labels():
                page.locator('#open-state-file').click()
        chosen.value.set_files({'name': 'carried.nst', 'mimeType': 'application/octet-stream', 'buffer': state})
        page.wait_for_timeout(1500)
        check('Choose a file… opens a file', '125' in display(page), repr(display(page)))
        # An older file of the calculator in front replaces newer work: that is kept as well.
        keys(page, '9')
        newer = display(page)
        days(page, 2)
        open_state(page, state)
        check('An older file of the same calculator opens', '125' in display(page) and display(page) != newer, repr(display(page)))
        labels()
        page.locator('#confirm-buttons button').nth(1).click()
        page.wait_for_timeout(1500)
        check('The newer work is the newest backup', display(page) == newer, (display(page), newer))
        page.reload()
        page.wait_for_timeout(4000)
        check('The backups are there after a reload', len(labels()) == 7, page.evaluate(model))
        page.keyboard.press('Escape')
        # The clock was set back: the backup just made is the newest all the same.
        open_model(page, '25')
        page.wait_for_timeout(1000)
        keys(page, '6')
        newer = display(page)
        open_model(page, '34c')
        before = len(labels())
        page.keyboard.press('Escape')
        days(page, -1000)
        open_state(page, state)
        days(page, 1000)
        count = len(labels())
        page.locator('#confirm-buttons button').nth(1).click()
        page.wait_for_timeout(1500)
        check('A backup made with the clock set back is the newest', count == 7 and display(page) == newer, (count, display(page), newer))
        # A DM41 dump or a V41 configuration replaces what the HP-41 in front holds.
        def bring(kind, name, data):
            with page.expect_file_chooser() as chosen:
                page.evaluate("id => document.getElementById(id).click()", kind + '-import')
            chosen.value.set_files({'name': name, 'mimeType': 'application/octet-stream', 'buffer': data})
            page.wait_for_timeout(2000)
        open_model(page, '41cx')
        page.wait_for_timeout(2500)
        for number, kind in enumerate(('dump', 'lod')):
            empty = display(page)
            with page.expect_download() as download:
                page.evaluate("id => document.getElementById(id).click()", kind + '-export')
            name, exported = download.value.suggested_filename, open(download.value.path(), 'rb').read()
            keys(page, '789')
            held = display(page)
            check(f'{kind}: a number is keyed in', held != empty and '789' in held, repr(held))
            there = []
            if number:   # the backup of the dump's row, and what was open when that one was opened
                there = labels()
                page.keyboard.press('Escape')
                check(f'{kind}: opening the backup made one too', len(there) == 4, there)
            for bad in (name, 'bad.' + ('dmp' if kind == 'dump' else 'lod')):
                bring(kind, bad, exported[:len(exported) // 2] if bad == name else b'no import')
            if number:
                shown = labels()
                page.keyboard.press('Escape')
            else:   # no backup, so the page does not ask
                shown = there
                with page.expect_file_chooser():
                    page.evaluate("document.getElementById('state-restore').click()")
            check(f'{kind}: a file that cannot be read changes nothing and leaves no backup',
                  display(page) == held and shown == there, (display(page), shown, there))
            bring(kind, name, exported)
            shown = labels()
            check(f'{kind}: what the HP-41CX held is a backup', len(shown) == (len(there) + 1 if number else 3), (shown, there))
            if len(shown) > 1:
                page.locator('#confirm-buttons button').nth(1).click()
            page.wait_for_timeout(2000)
            check(f'{kind}: and opens', display(page) == held, (display(page), held))
            page.keyboard.press('Backspace')
            page.wait_for_timeout(500)
        # The backup cannot be stored, refused at once or when the browser writes it down: nothing opens.
        for how, body in (('refused at once', "throw new DOMException('no room', 'QuotaExceededError');"),
                          ('refused at the end', "const request = put.call(this, ...given); request.addEventListener('success', () => this.transaction.abort()); return request;")):
            open_model(page, '34c')
            page.wait_for_timeout(1000)
            page.evaluate('''body => {
              const put = IDBObjectStore.prototype.put, refuse = new Function('put', 'given', body);
              window.putRefused = 0;
              window.putAgain = () => { IDBObjectStore.prototype.put = put; };
              IDBObjectStore.prototype.put = function (...given) {
                if (this.transaction.db.name !== 'nonpareil-kept-states') return put.apply(this, given);
                window.putRefused++;
                return refuse.call(this, put, given);
              };
            }''', body)
            open_model(page, '25')
            page.wait_for_timeout(1000)
            before = display(page)
            open_model(page, '34c')
            page.wait_for_timeout(1000)
            open_state(page, state)
            check(f'Backup {how}: the calculator in front stays', page.evaluate(model) == '34c' and page.evaluate('window.putRefused') > 0,
                  (page.evaluate(model), page.evaluate('window.putRefused')))
            open_model(page, '25')
            page.wait_for_timeout(1000)
            open_state(page, state)
            asked = page.locator('#open-without-backup').is_visible()
            check(f'Backup {how}: for the same calculator the page asks first', asked, (display(page), before))
            if asked:
                page.click('#confirm-cancel')
                page.wait_for_timeout(500)
            check(f'Backup {how}: and Cancel changes nothing', display(page) == before, (display(page), before))
            page.evaluate('window.putAgain()')
        # The browser has no room for the backup: nothing opens.
        open_model(page, '34c')
        page.wait_for_timeout(1000)
        storage = page.context.new_cdp_session(page)
        storage.send('Storage.overrideQuotaForOrigin', {'origin': page.evaluate('location.origin'), 'quotaSize': 1})
        # The browser may let writes through for a while after it has last counted the room: until one is refused.
        refused = page.evaluate('''async () => {
          const wait = request => new Promise((done, failed) => { request.onsuccess = () => done(request.result); request.onerror = () => failed(request.error); });
          const open = indexedDB.open('no-room', 1);
          open.onupgradeneeded = () => open.result.createObjectStore('files');
          let base;
          try { base = await wait(open); } catch (error) { return error.name; }
          for (let i = 0; i < 90; i++) {
            const reason = await new Promise(done => {
              const write = base.transaction('files', 'readwrite');
              write.oncomplete = () => done('');
              write.onabort = () => done(write.error ? write.error.name : 'aborted');
              write.objectStore('files').put('x', i);
            });
            if (reason) { base.close(); return reason; }
            await new Promise(done => setTimeout(done, 1000));
          }
          base.close();
          return '';
        }''')
        check('The browser refuses a write', refused == 'QuotaExceededError', repr(refused))
        open_state(page, state)
        opened = page.evaluate(model)
        check('No room for a backup: the calculator in front stays', opened == '34c', opened if opened == '34c' else (opened, 'backups', labels()))
        open_model(page, '25')
        page.wait_for_timeout(1000)
        before = display(page)
        open_state(page, state)
        check('For the same calculator the page asks first', page.locator('#open-without-backup').is_visible())
        page.click('#confirm-cancel')
        page.wait_for_timeout(500)
        check('and Cancel changes nothing', display(page) == before, (display(page), before))
        storage.send('Storage.overrideQuotaForOrigin', {'origin': page.evaluate('location.origin')})
        open_model(page, '25')
        page.wait_for_timeout(1500)
        check('and the backups are as before', len(labels()) == 7)
        page.keyboard.press('Escape')
        check('No error on the page', not page.errors, page.errors)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
