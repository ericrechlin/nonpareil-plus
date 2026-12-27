#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The HP-75C's Lite page keeps its session packed, under a name of its own: the session of version 1.0 opens
and stays as it is. When both were used since, the page asks which one to open, and neither is lost."""
import argparse
import base64
import json
from pathlib import Path
import zipfile

from playwright.sync_api import sync_playwright

from check_saved import FIXTURE, display, load, wait_for

OLD, NEW = 'localStorage.getItem(stateKey)', 'localStorage.getItem(packedKey)'
# The memory of the open calculator and of a state, address by address; TMBASE is the clock (0394-039A).
CHANGED = """state => {
  const lines = data => new Map(Array.from(byteText(data).matchAll(/<loc addr="(\\w+)" data="(\\w+)"/g), m => [m[1], m[2]]));
  const a = lines(bytes(state)), b = lines(snapshot());
  return {count: a.size, changed: [...new Set([...a.keys(), ...b.keys()])].filter(at => a.get(at) !== b.get(at))
    .filter(at => parseInt(at, 16) < 0x394 || parseInt(at, 16) > 0x39a)
    .map(at => [at, a.get(at), b.get(at)])};
}"""
SAME = """() => { const state = snapshot(), packed = JSON.parse(asciiJson(packState(state)));
  return byteText(unpackState(packed)) === byteText(state); }"""


class Page:
    def __init__(self, browser, file, downloads=True):
        self.context = browser.new_context(accept_downloads=downloads)
        self.page = self.open(file)

    def open(self, file):
        page = self.context.new_page()
        self.errors, self.files = [], []
        page.on('pageerror', lambda error: self.errors.append(str(error)))
        page.on('download', lambda file: self.files.append(file))
        page.goto(file.resolve().as_uri())
        wait_for(page, "document.body.dataset.ready === 'true'", 60)
        return page

    def store(self, **entries):
        """Puts these in the place of what is stored, and opens the page again."""
        self.page.evaluate("""entries => { dirty = false; for (const [key, text] of Object.entries(entries)) {
          const name = key === 'old' ? stateKey : packedKey;
          if (text === null) localStorage.removeItem(name); else localStorage.setItem(name, text); } }""", entries)
        self.page.reload()

    def ready(self):
        wait_for(self.page, "document.body.dataset.ready === 'true'", 60)

    def key(self, key, saves=True):
        self.page.locator('main canvas').focus()
        before = self.page.evaluate(NEW)
        self.page.keyboard.press(key, delay=80)
        if saves:
            wait_for(self.page, f'{NEW} !== null && !dirty', 8)
            self.page.wait_for_timeout(500)
            wait_for(self.page, '!dirty', 8)
            assert self.page.evaluate(NEW) != before, 'nothing saved'
        else:
            self.page.wait_for_timeout(2500)

    def stored(self):
        return self.page.evaluate(OLD), self.page.evaluate(NEW)

    def question(self):
        return self.page.locator('#confirm').is_visible() and self.page.locator('#confirm-title').text_content()

    def names(self):
        self.page.wait_for_timeout(800)
        return sorted(file.suggested_filename for file in self.files)

    def done(self):
        assert not self.errors, self.errors
        self.context.close()


def opens(t, old, state):
    t.store(old=old)
    t.ready()
    assert not t.question() and display(t.page) == '>', display(t.page)
    result = t.page.evaluate(CHANGED, state)
    # Lite enables both drives. Only their new idle flags may differ from 1.0.
    assert result == {'count': 38583, 'changed': [['9045', '0', '1'], ['9261', '0', '1']]}, result
    assert t.page.evaluate(SAME), 'packing changes the state'
    assert t.stored() == (old, None), 'saved without a change'
    t.key('7')
    kept, new = t.stored()
    assert kept == old, "the session of 1.0 was touched"
    assert new.isascii() and len(new) < 115000 and json.loads(new)['packed'], len(new)
    load(t.page)
    assert not t.question() and display(t.page).endswith('7'), display(t.page)
    assert t.page.evaluate(OLD) == old
    print('opens what 1.0 kept, and keeps it packed:', len(old), '->', len(new))
    return new


def asks(browser, file, old, new):
    """1.0 was used again: its session is another one than the packed one knows."""
    value = json.loads(old)
    newer = json.dumps({**value, 'theme': 'dark'})
    for name, click, shown, files in (('Escape', None, '7', []), ("This Version's", '[value=cancel]', '7', ['75c-1.0.nst']),
                                      ('The One from 1.0', '#confirm-action', '>', ['75c-before.nst'])):
        t = Page(browser, file)
        t.store(old=newer, new=new)
        wait_for(t.page, "document.querySelector('#confirm').open", 60)
        assert t.question() == 'Two Saved Calculators' and 'last saved' in t.page.text_content('#confirm-text')
        if click:
            t.page.click('#confirm ' + click if click[0] == '[' else click)
        else:
            t.page.keyboard.press('Escape')
        t.ready()
        assert display(t.page).endswith(shown), (name, display(t.page))
        assert t.names() == files, (name, t.names())
        t.page.wait_for_timeout(1500)
        assert t.page.evaluate(OLD) == newer, name + ': the session of 1.0 was touched'
        if click:
            assert t.page.evaluate(NEW) != new, name + ': the answer is not kept'
            load(t.page)
            assert not t.question() and display(t.page).endswith(shown), name + ': asked again'
        else:
            assert t.page.evaluate(NEW) == new, 'saved without an answer'
            t.key('8')
            t.page.reload()
            wait_for(t.page, "document.querySelector('#confirm').open", 60)
        t.done()
        print('asks which one to open:', name)
    # Neither a refused download nor a failed set-aside keeps the packed calculator.
    t = Page(browser, file, downloads=False)
    t.page.add_init_script("""const openStore = indexedDB.open.bind(indexedDB);
        indexedDB.open = (name, version) => {
          if (name === 'nonpareil-lite-saves') throw new DOMException('Storage refused', 'SecurityError');
          return openStore(name, version);
        };""")
    t.store(old=newer, new=new)
    wait_for(t.page, "document.querySelector('#confirm').open", 60)
    t.page.click('#confirm-action')
    t.ready()
    t.page.wait_for_timeout(1500)
    assert display(t.page).endswith('7') and t.stored() == (newer, new), (
        'failed set-aside', display(t.page), 'packed copy changed', t.page.evaluate(NEW) != new)
    assert 'could not set' in t.page.text_content('#status')
    t.key('8')
    t.page.reload()
    wait_for(t.page, "document.querySelector('#confirm').open", 60)
    assert t.question() == 'Two Saved Calculators' and t.page.evaluate(OLD) == newer
    t.page.keyboard.press('Escape')
    t.ready()
    assert display(t.page).endswith('78'), display(t.page)
    t.done()
    print('failed set-aside keeps both calculators and asks again after reload')
    t = Page(browser, file)
    t.store(old=None, new=new)
    t.ready()
    assert not t.question() and display(t.page).endswith('7'), 'the session of 1.0 is gone'
    t.done()


def damaged(browser, file, old, new):
    value = json.loads(new)
    head, memory, tail, length, total = value['packed']
    other = '1' if memory[5000] != '1' else '2'
    for name, text in (('cut off', new[:-900]), ('missing state', '{"modules":[]}'), ('a digit changed', json.dumps(
            {**value, 'packed': [head, memory[:5000] + other + memory[5001:], tail, length, total]}))):
        t = Page(browser, file)
        t.store(old=old, new=text)
        t.ready()
        wait_for(t.page, "document.querySelector('#confirm').open", 8)
        assert 'could not be opened' in t.question(), t.question()
        t.page.click('#confirm-action')
        assert t.names() == ['75c-not-opened.json'], t.names()
        assert Path(t.files[0].path()).read_text(encoding='utf-8') == text
        t.key('8', saves=False)
        t.page.evaluate("window.dispatchEvent(new Event('pagehide'))")
        assert t.stored() == (old, text), name + ': overwritten'
        t.done()
        print('damaged,', name + ': said, and nothing saved over it')


FILL = """left => { let size = 1 << 20; localStorage.setItem('filler', '');
  for (let text = ''; size >= 1000; ) { try { localStorage.setItem('filler', text + 'x'.repeat(size)); text += 'x'.repeat(size); }
    catch { size >>= 1; } }
  localStorage.setItem('filler', localStorage.getItem('filler').slice(left)); }"""


def full(browser, file, old, new):
    t = Page(browser, file)
    t.store(old=old)
    t.ready()
    t.page.evaluate(FILL, 60000)
    t.page.locator('main canvas').focus()
    t.page.keyboard.press('7', delay=80)
    wait_for(t.page, OLD + '.length > 0 && !dirty', 8)
    t.page.wait_for_timeout(1500)
    kept, packed = t.stored()
    assert packed is None and kept != old and json.loads(kept)['state'], 'not saved as 1.0 does'
    assert not t.page.text_content('#status'), t.page.text_content('#status')
    t.page.evaluate("localStorage.removeItem('filler')")
    load(t.page)
    assert not t.question() and display(t.page).endswith('7')
    t.key('8')
    assert t.page.evaluate(OLD) == kept
    load(t.page)
    assert not t.question() and display(t.page).endswith('78'), 'asks about its own session'
    t.done()
    t = Page(browser, file)
    t.store(old=old, new=new)
    t.ready()
    t.page.evaluate("""() => {
      Storage.prototype.setItem = () => { throw new DOMException('', 'QuotaExceededError'); };
    }""")
    t.key('8', saves=False)
    assert 'could not save' in t.page.text_content('#status') and t.stored() == (old, new)
    t.done()
    print('no room: as 1.0 while there is no packed session, then said, and the last one stays')


def tabs(browser, file, old, new):
    t = Page(browser, file)
    t.store(old=old, new=None)
    t.ready()
    first = t.page
    second = t.open(file)
    first.bring_to_front()
    t.page = first
    t.key('7')
    second.bring_to_front()
    second.wait_for_timeout(500)
    kept = first.evaluate(NEW)   # a page saves once more when it is hidden
    t.page = second
    t.key('8', saves=False)
    assert 'Another window saved' in second.text_content('#status') and second.evaluate(NEW) == kept
    second.close()
    t.page = first
    first.bring_to_front()
    first.click('#settings-link')
    first.click('#reset')
    first.click('#confirm-action')
    wait_for(first, f'{OLD} === null && {NEW} === null', 8)
    first.evaluate("document.querySelector('#settings').close()")
    t.key('5')
    load(first)
    assert not t.question(), 'New Calculator does not end it'
    t.done()
    print('two windows: the second one says why it does not save; New Calculator forgets both sessions')


def aside(browser, file, old, new):
    """Two windows start with nothing stored but a calculator set aside. One is used and saves; the other, untouched, opens
    the one set aside. Then a session of 1.0 that nobody has seen here: it is set aside, too."""
    texts = """async () => { const note = await noteInTime(note => note) || {};
      return [note.aside, note.swap, ...(note.earlier || [])].filter(Boolean).map(entry => entry.session || entry); }"""
    def opens_aside(page):
        page.click('#settings-link')
        page.click('#aside-open')
        page.click('#confirm-action')
        page.wait_for_timeout(1500)
        wait_for(page, "document.body.dataset.ready === 'true'", 60)
        page.wait_for_timeout(500)
    t = Page(browser, file)
    t.page.evaluate('session => noteInTime(note => ({aside: session}))', old)
    load(t.page)
    first = t.page
    second = t.open(file)
    first.bring_to_front()
    t.page = first
    t.key('7')
    first.wait_for_timeout(500)
    used = first.evaluate(NEW)
    first.close()
    second.bring_to_front()
    second.wait_for_timeout(500)
    t.page = second
    closed = second.evaluate(NEW)   # the first window saved once more when it closed
    print('  the other window at its close, addresses changed since its key:', second.evaluate("""([one, other]) => {
      const lines = text => new Map(Array.from(byteText(unpackState(JSON.parse(text).packed)).matchAll(/<loc addr="(\\w+)" data="(\\w+)"/g), m => [m[1], m[2]]));
      const a = lines(one), b = lines(other);
      return [...new Set([...a.keys(), ...b.keys()])].filter(at => a.get(at) !== b.get(at)); }""", [used, closed]))
    opens_aside(second)
    kept = [json.loads(text) for text in second.evaluate(texts)]
    assert any(session.get('packed') == json.loads(closed)['packed'] for session in kept), 'the calculator of the other window is lost'
    assert json.loads(second.evaluate(NEW))['state'] == json.loads(old)['state'], 'the one set aside is not stored'
    t.done()
    t = Page(browser, file)
    t.page.evaluate('session => noteInTime(note => ({stored: true, aside: session}))', new)
    t.store(old=old, new=new)
    t.ready()
    newer = json.dumps({**json.loads(old), 'theme': 'dark'})
    t.page.evaluate('text => localStorage.setItem(stateKey, text)', newer)
    opens_aside(t.page)
    assert newer in t.page.evaluate(texts) and t.page.evaluate(OLD) == newer and not t.question(), 'the session of 1.0 is hidden'
    t.done()
    print('the calculator set aside takes the place of one that another window, or 1.0, saved: that one is set aside')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--file', required=True, type=Path, help='75c.html')
    parser.add_argument('--browser', choices=('chromium', 'firefox'), default='chromium')
    arguments = parser.parse_args()
    file = arguments.file
    with zipfile.ZipFile(FIXTURE) as archive, sync_playwright() as playwright:
        state = base64.b64encode(archive.read('75c.nst')).decode()
        old = json.dumps({'state': state, 'collapsed': False, 'speed': '1', 'modules': []})
        browser = getattr(playwright, arguments.browser).launch()
        t = Page(browser, file)
        new = opens(t, old, state)
        t.done()
        asks(browser, file, old, new)
        damaged(browser, file, old, new)
        full(browser, file, old, new)
        tabs(browser, file, old, new)
        aside(browser, file, old, new)
        browser.close()
    print('6 parts passed')


if __name__ == '__main__':
    main()
