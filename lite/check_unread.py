#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A Lite page that finds localStorage empty although it has a session: it loads itself again once, then
asks, and writes nothing over a session it has not read. Without a session it starts as always."""
import argparse
import base64
import json
from pathlib import Path
import time
import zipfile

from playwright.sync_api import Error, sync_playwright

FIXTURE = Path(__file__).resolve().parents[1] / 'tests/fixtures/states-1.0.zip'
# Keep the fault counter on the tab itself. A local file can reload with an
# empty sessionStorage, which would silently disable the planned read failure.
HIDE = """(() => {
  if (location.protocol !== 'file:') return;
  const {hide, loads} = JSON.parse(window.name || '{"hide":0,"loads":0}');
  window.name = JSON.stringify({hide: Math.max(0, hide - 1), loads: loads + 1});
  const read = Storage.prototype.getItem;
  window.reallyStored = () => read.call(localStorage, stateKey);
  if (!hide) return;
  Storage.prototype.getItem = function (key) {
    return this === localStorage && key.startsWith('nonpareil-lite:v1:') ? null : read.call(this, key);
  };
})()"""
OFF = "Object.defineProperty(window, 'localStorage', {get() { throw new DOMException('', 'SecurityError'); }})"
HANGS = "Object.defineProperty(window, 'indexedDB', {value: {open: () => ({})}})"
NOTE = """change => new Promise((done, failed) => {
  const open = indexedDB.open('nonpareil-lite-saves', 1);
  open.onupgradeneeded = () => open.result.createObjectStore('saves');
  open.onerror = () => failed(open.error);
  open.onsuccess = () => {
    const tx = open.result.transaction('saves', 'readwrite'), store = tx.objectStore('saves'), get = store.get(stateKey);
    get.onsuccess = () => {
      if (change === 'delete') store.delete(stateKey);
      else if (change) store.put({...get.result, ...change}, stateKey);
    };
    tx.oncomplete = () => { open.result.close(); done(get.result ?? null); };
  };
})"""


def wait_for(page, expression, timeout=60):
    stop = time.monotonic() + timeout
    while True:
        try:
            if page.evaluate(expression):
                return
        except Error:   # the page is just loading itself again
            pass
        assert time.monotonic() < stop, 'timed out waiting for ' + expression
        page.wait_for_timeout(50)


class Calculator:
    def __init__(self, browser, file, *scripts):
        self.url = file.resolve().as_uri()
        self.context = browser.new_context(accept_downloads=True)
        for script in (HIDE, *scripts):
            self.context.add_init_script(script)
        self.open()

    def open(self):
        self.page = self.context.new_page()
        self.page.goto(self.url)
        self.settle()

    def settle(self):
        """The calculator is there, or a question is."""
        wait_for(self.page, "document.body.dataset.ready === 'true' || document.querySelector('#confirm').open")
        self.page.wait_for_timeout(300)
        wait_for(self.page, "document.body.dataset.ready === 'true' || document.querySelector('#confirm').open")

    def loads(self):
        return self.page.evaluate("JSON.parse(window.name).loads")

    def from_now(self, hidden=0):
        self.page.evaluate("hide => { window.name = JSON.stringify({hide, loads: 0}); }", hidden)

    def again(self, hidden=0):
        self.from_now(hidden)
        self.page.reload()
        self.settle()

    def close_and_open(self):
        """An ordinary close: the tab goes, the next one is new."""
        empty = self.context.new_page()
        self.page.close(run_before_unload=True)
        empty.wait_for_timeout(1000)
        self.open()

    def note(self, change=None):
        return self.page.evaluate(NOTE, change)

    def stored(self):
        """What is there, also when the page cannot see it. A page saves its calculator anew when it is left."""
        return self.page.evaluate('reallyStored()')

    def shown(self):
        return self.page.evaluate('engine.UTF8ToString(engine._lite_display())').strip()

    def asked(self):
        return self.page.locator('#confirm-text').text_content() if self.page.locator('#confirm').is_visible() else ''

    def key(self):
        self.page.locator('main canvas').focus()
        self.page.keyboard.press('7', delay=120)
        self.page.wait_for_timeout(2000)
        self.page.evaluate("window.dispatchEvent(new Event('pagehide'))")

    def new_key(self):
        """A 7 on a new HP-15C, which is off: ON, and a key for its Pr Error. The display with the 7."""
        face = self.page.locator('main canvas').bounding_box()
        self.page.mouse.click(face['x'] + face['width'] * .1, face['y'] + face['height'] * .87, delay=150)
        self.page.wait_for_timeout(1000)
        self.page.keyboard.press('Backspace', delay=120)
        self.page.wait_for_timeout(300)
        self.key()
        assert self.shown().startswith('7'), f'the new calculator shows {self.shown()!r}, not the 7'
        return self.shown()

    def choose(self, button):
        self.page.locator('#confirm').get_by_role('button', name=button).click()
        self.page.wait_for_timeout(300)
        self.settle()

    def expect(self, loads, shown=None, asked=''):
        assert asked in self.asked() and bool(asked) == bool(self.asked()), f'asked: {self.asked()!r}, expected {asked!r}'
        assert self.loads() == loads, f'{self.loads()} loads, expected {loads}'
        assert shown is None or self.shown() == shown, f'shows {self.shown()!r}, expected {shown!r}'


UNREAD, READABLE = 'could not be read. Reloading the page', 'can be read again'
CASES = []


def case(function):
    CASES.append(function)
    return function


def with_session(browser, file, session, *scripts):
    """A page that has opened the session, as the released version 1.0 stored it."""
    c = Calculator(browser, file, *scripts)
    c.page.evaluate('text => localStorage.setItem(stateKey, text)', session)
    c.again()
    c.expect(1, '42')
    return c


@case
def unread_once(browser, file, session, output):
    """Unread once: loaded again without a word, and the session is there"""
    c = with_session(browser, file, session)
    c.again(hidden=1)
    c.key()
    c.expect(2)
    assert c.stored() != session, 'one key in it is not saved'
    c.again()
    c.expect(1)
    assert '7' in c.shown(), c.shown()   # a new HP-15C is switched off and shows nothing


@case
def unread_and_a_key(browser, file, session, output):
    """Unread at every load: a key and a close write nothing over the session"""
    c = with_session(browser, file, session)
    c.again(hidden=99)
    session = c.stored()
    if not c.asked():
        c.key()
    c.page.evaluate("window.dispatchEvent(new Event('pagehide'))")
    c.close_and_open()
    assert c.stored() == session, 'the session was replaced by a new calculator'
    c.expect(1, '42')


@case
def unread_twice(browser, file, session, output):
    """Unread twice: Reload is the default, Escape reloads too"""
    c = with_session(browser, file, session)
    for leave in ('Enter', 'Escape'):
        c.again(hidden=2)
        c.expect(2 if leave == 'Enter' else 1, asked=UNREAD)   # by itself only once in ten minutes
        if output and leave == 'Enter':
            c.page.screenshot(path=str(output / 'lite-unread.png'))
        c.from_now()
        session = c.stored()
        c.page.keyboard.press(leave)
        c.page.wait_for_timeout(300)
        c.settle()
        c.expect(1, '42')
        assert c.stored() == session
        c.note({'reloaded': 0 if leave == 'Escape' else int(time.time() * 1000)})


@case
def unread_a_week_later(browser, file, session, output):
    """A reload of last week does not use up today's"""
    c = with_session(browser, file, session)
    c.note({'reloaded': int((time.time() - 7 * 86400) * 1000)})
    c.again(hidden=1)
    c.expect(2, '42')


@case
def gone_for_good(browser, file, session, output):
    """Only localStorage is lost: Start New, a key, an ordinary close, and nothing is asked"""
    c = with_session(browser, file, session)
    c.page.evaluate('localStorage.removeItem(stateKey)')
    c.again()
    c.expect(2, asked=UNREAD)
    c.choose('Start New')
    c.expect(3)
    shown = c.new_key()
    assert c.stored(), 'the new calculator is not saved'
    assert c.note()['stored'] is True
    c.close_and_open()
    c.expect(1, shown)


@case
def readable_again(browser, file, session, output):
    """After Start New the old session can be read: opened, or a file and set aside, never just replaced"""
    c = with_session(browser, file, session)
    for button in ('Open It', 'Save It as a File'):
        c.note({'reloaded': int(time.time() * 1000)})
        c.again(hidden=1)
        c.expect(1, asked=UNREAD)
        session = c.stored()
        c.choose('Start New')
        c.expect(2, asked=READABLE)
        assert c.stored() == session
        if button == 'Open It':
            c.choose(button)
            c.expect(2, '42')
            continue
        with c.page.expect_download() as file_saved:
            c.choose(button)
        c.expect(2)
        assert file_saved.value.suggested_filename == '15c-before.nst'
        assert Path(file_saved.value.path()).read_bytes() == base64.b64decode(json.loads(session)['state'])
        assert c.shown() != '42' and c.stored() == session
        shown = c.new_key()
        assert c.stored() != session and c.note()['aside'] == session, 'the old session is not kept'
        c.close_and_open()
        c.expect(1, shown)
        assert c.stored() != session and c.note()['aside'] == session


@case
def set_aside_and_back(browser, file, session, output):
    """The calculator set aside can be opened again, and the one in front takes its place, each time"""
    c = with_session(browser, file, session)
    assert not c.page.locator('#aside-open').is_visible()
    c.page.click('#settings-link')
    assert not c.page.locator('#aside-open').is_visible(), 'offered with nothing set aside'
    c.note({'aside': session})
    c.page.evaluate('localStorage.removeItem(stateKey)')
    c.note({'stored': False})
    c.again()
    shown = c.new_key()
    for expected, other in (('42', shown), (shown, '42'), ('42', shown)):
        front, aside = c.stored(), c.note()['aside']
        c.page.click('#settings-link')
        if output and expected == '42':
            c.page.screenshot(path=str(output / 'lite-aside.png'))
        # The one in front is saved once more before the change: what counts is the last text written for it.
        c.page.evaluate("""() => {
          const set = Storage.prototype.setItem;
          sessionStorage.removeItem('writes');
          Storage.prototype.setItem = function (key, value) {
            if (this === localStorage && key === stateKey)
              set.call(sessionStorage, 'writes', JSON.stringify([...JSON.parse(sessionStorage.getItem('writes') || '[]'), value]));
            return set.call(this, key, value);
          };
        }""")
        c.page.click('#aside-open')
        c.from_now()
        c.page.click('#confirm-action')
        c.page.wait_for_timeout(500)
        c.settle()
        c.expect(1, expected)
        writes = [front, *c.page.evaluate("JSON.parse(sessionStorage.getItem('writes'))")]
        assert writes.pop() == aside, 'the last thing written is not the calculator that was set aside'
        front = writes.pop()
        assert c.stored() == aside, 'another calculator is stored than the one that was set aside'
        assert c.note()['aside'] == front and 'swap' not in c.note(), 'the one in front is not set aside'
    # New Calculator deletes the one in front only.
    aside = c.note()['aside']
    c.page.click('#settings-link')
    c.page.click('#reset')
    c.page.click('#confirm-action')
    c.page.wait_for_timeout(500)
    assert c.stored() is None and c.note()['aside'] == aside
    c.again()
    assert c.note()['aside'] == aside
    c.page.click('#settings-link')
    assert c.page.locator('#aside-open').is_visible()


@case
def set_aside_cut_short(browser, file, session, output):
    """The browser ends between the two writes of that change: both calculators are still there"""
    c = with_session(browser, file, session)
    front = c.stored()
    other = json.dumps({**json.loads(session), 'speed': 2})
    for stored, aside in ((front, other), (other, front)):   # before and after the second write
        c.note({'aside': other, 'swap': front})
        c.page.evaluate("text => { heldBack = true; localStorage.setItem(stateKey, text); }", stored)
        c.again()
        assert c.stored() == stored and c.note()['aside'] == aside and 'swap' not in c.note()
    # A store that takes nothing more: nothing changes.
    c.page.evaluate("() => { Storage.prototype.setItem = () => { throw new Error('full'); }; }")
    before, aside = c.stored(), c.note()['aside']
    c.page.click('#settings-link')
    c.page.click('#aside-open')
    c.page.click('#confirm-action')
    c.page.wait_for_timeout(500)
    assert c.stored() == before and c.note()['aside'] == aside and c.page.locator('#settings-status').text_content()


@case
def new_calculator(browser, file, session, output):
    """New Calculator takes the note along"""
    c = with_session(browser, file, session)
    c.page.click('#settings-link')
    c.page.click('#reset')
    c.page.click('#confirm-action')
    c.page.wait_for_timeout(500)
    assert c.stored() is None and c.note() is None
    c.page.evaluate("document.querySelector('#settings').close()")
    shown = c.new_key()
    assert c.stored() and c.note()['stored'] is True, 'the new calculator is not noted'
    c.again()
    c.expect(1, shown)


@case
def nothing_stored(browser, file, session, output):
    """The first start ever, and a deleted store: one load, no question"""
    c = Calculator(browser, file)
    c.expect(1)
    c.new_key()
    assert c.stored() and c.note()['stored'] is True, 'the first save is not noted'
    c.page.evaluate('localStorage.removeItem(stateKey)')
    c.note('delete')
    c.again()
    c.expect(1)


@case
def storage_off(browser, file, session, output):
    """Local Storage refused: as always, one load and no question"""
    c = Calculator(browser, file, OFF)
    c.expect(1)


@case
def database_hangs(browser, file, session, output):
    """IndexedDB never answers: the calculator starts all the same, with and without a session"""
    c = Calculator(browser, file, HANGS)
    c.expect(1)
    c.page.evaluate('text => localStorage.setItem(stateKey, text)', session)
    c.again()
    c.expect(1, '42')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--file', required=True, type=Path, help='the page of the HP-15C')
    parser.add_argument('--browser', default='chromium', choices=('chromium', 'firefox'))
    parser.add_argument('--output', type=Path, help='a folder for a picture of the question')
    arguments = parser.parse_args()
    with zipfile.ZipFile(FIXTURE) as archive:
        session = json.loads(archive.read('lite.json'))['15c'][0]
    red = 0
    with sync_playwright() as playwright:
        browser = getattr(playwright, arguments.browser).launch()
        for function in CASES:
            try:
                function(browser, arguments.file, session, arguments.output)
                print('PASS', function.__name__ + ':', function.__doc__, flush=True)
            except (AssertionError, Error, KeyError, TypeError) as error:
                red += 1
                print('FAIL', function.__name__ + ':', (str(error) or repr(error)).splitlines()[0][:200], flush=True)
            for context in browser.contexts:
                context.close()
        browser.close()
    raise SystemExit(f'{red} of {len(CASES)} failed' if red else 0)


if __name__ == '__main__':
    main()
