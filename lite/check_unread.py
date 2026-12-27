#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A Lite page that finds localStorage empty although it has a session: it loads itself again once, then
asks, and writes nothing over a session it has not read. Without a session it starts as always."""
import argparse
import base64
import json
from pathlib import Path
import re
import time
from xml.etree import ElementTree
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


def digits(session):
    """Register A of an HP-15C: what was keyed in. None: no session."""
    try:
        state = base64.b64decode(json.loads(session)['state']).decode()
    except (ValueError, KeyError):
        return None
    return re.search(r'<reg name="a" data="(\w+)"', state).group(1)


def differences(one, other):
    """The entries of two stored states that are not the same: what was only saved again, or another calculator."""
    parts = []
    for session in (one, other):
        root, found = ElementTree.fromstring(base64.b64decode(json.loads(session)['state'])), {}
        def walk(element, path):
            name = path + '/' + element.tag + ''.join(f'[{element.get(key)}]' for key in ('name', 'index', 'addr', 'number') if element.get(key))
            found[name] = (sorted(element.attrib.items()), (element.text or '').strip())
            for child in element:
                walk(child, name)
        walk(root, '')
        parts.append(found)
    return sorted(name for name in {*parts[0], *parts[1]} if parts[0].get(name) != parts[1].get(name))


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

    def held(self, text):
        """Whether this calculator is anywhere: stored, or set aside. The page saves it again before it leaves, so it is
        known by the digits in its display, not by the whole text."""
        note = self.note() or {}
        texts = [self.stored(), note.get('aside'), note.get('swap'), *note.get('earlier', [])]
        texts = [entry['session'] if isinstance(entry, dict) else entry for entry in texts]
        return digits(text) in [digits(entry) for entry in texts if entry]

    def open_aside(self, number=0, settles=True):
        """The button in Settings; several are listed."""
        if not self.page.locator('#settings').is_visible():
            self.page.click('#settings-link')
        if number:
            self.page.select_option('#aside-list', index=number)
        self.page.click('#aside-open')
        self.page.click('#confirm-action')
        self.page.wait_for_timeout(1500)
        if settles:
            self.settle()

    def choose(self, button):
        self.page.locator('#confirm').get_by_role('button', name=button).click()
        self.page.wait_for_timeout(300)
        self.settle()

    def expect(self, loads, shown=None, asked=''):
        assert asked in self.asked() and bool(asked) == bool(self.asked()), f'asked: {self.asked()!r}, expected {asked!r}'
        assert self.loads() == loads, f'{self.loads()} loads, expected {loads}'
        assert shown is None or self.shown() == shown, f'shows {self.shown()!r}, expected {shown!r}'


UNREAD, READABLE = 'could not be read. Reloading the page', 'can be read again'
# All that may differ when a page saves the same calculator again: the counter that blinks its display.
BLINK = '/state/chip[Voyager LCD]/registers/reg[count]'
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
def settings_without_session(browser, file, session, output):
    """Only localStorage is lost. Start New keeps the speed. New Calculator clears it."""
    c = with_session(browser, file, session)
    c.page.click('#settings-link')
    c.page.locator('#speed').fill('3')
    c.page.evaluate('save()')
    assert json.loads(c.stored())['speed'] == '8'
    settings = c.note()['settings']
    assert settings['speed'] == '8' and not {'state', 'packed', 'modules', 'paper'}.intersection(settings)
    c.page.evaluate('localStorage.removeItem(stateKey)')
    c.again()
    c.expect(2, asked=UNREAD)
    c.choose('Start New')
    c.expect(3)
    assert c.page.input_value('#speed') == '3', 'lost 8x speed'
    assert c.stored() is None
    c.again()
    assert c.page.input_value('#speed') == '3', 'lost speed on the next visit'
    c.page.click('#settings-link')
    c.page.click('#reset')
    c.page.click('#confirm-action')
    c.page.wait_for_timeout(500)
    c.again()
    assert c.page.input_value('#speed') == '0' and c.note() is None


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
def set_aside_stays(browser, file, session, output):
    """What was set aside is never dropped: not by a load, a key, New Calculator or an empty store"""
    c = with_session(browser, file, session)
    kept = {'aside': json.dumps({**json.loads(session), 'speed': 2}), 'swap': session, 'earlier': [session]}
    c.note(kept)
    held = lambda: {name: c.note().get(name) for name in kept}
    c.again()
    assert held() == kept, 'dropped at a load'
    c.key()
    c.again()
    assert held() == kept, 'dropped after a key'
    c.page.click('#settings-link')
    c.page.click('#reset')
    c.page.click('#confirm-action')
    c.page.wait_for_timeout(500)
    assert c.stored() is None and held() == kept and not c.note().get('stored'), 'dropped by New Calculator'
    c.again()
    c.expect(1)
    assert held() == kept, 'dropped by a load with nothing stored'


def another(c):
    """A second calculator, 427 in the display, as this page stores it; the first one is stored again."""
    first = c.stored()
    c.key()
    second = c.stored()
    assert digits(second) != digits(first) and '7' in c.shown(), c.shown()
    c.page.evaluate('text => { dirty = false; heldBack = true; localStorage.setItem(stateKey, text); }', first)
    c.again()
    return first, second


@case
def set_aside_and_back(browser, file, session, output):
    """What was set aside opens again and changes places with the one in front, each time, and the list does not grow"""
    c = with_session(browser, file, session)
    c.page.click('#settings-link')
    assert not c.page.locator('#aside-open').is_visible(), 'offered with nothing set aside'
    c.page.evaluate("document.querySelector('#settings').close()")
    front, other = another(c)
    c.note({'aside': other})
    c.again()
    for turn in range(4):
        shown = c.shown()
        c.open_aside()
        assert c.shown() != shown, 'the same one again'
        assert c.held(front) and c.held(other), f'lost at turn {turn}'
        if not turn:
            aside = [entry if isinstance(entry, str) else entry['session'] for entry in c.note().get('earlier') or [c.note()['aside']]]
            again = next(text for text in aside if digits(text) == digits(front))
            print('  the calculator in front, saved again before it was set aside, differs in:', differences(front, again))
            assert set(differences(front, again)) <= {BLINK}, 'it is not the same calculator'
            print('  the two calculators differ in:', differences(front, other), flush=True)
        c.page.click('#settings-link')
        assert c.page.locator('#aside-list option').count() == 1, 'the one in front is offered as well'
        if output and not turn:
            c.page.screenshot(path=str(output / 'lite-aside.png'))
    c.page.evaluate("document.querySelector('#settings').close()")
    c.key()   # another state of the one in front
    used, shown = c.stored(), c.shown()
    c.open_aside()
    c.open_aside()
    assert c.shown() == shown and c.held(used) and len(c.note()['earlier']) == 2, 'its later state does not come back'


@case
def slow_swap(browser, file, session, output):
    """Allow three seconds for the swap, but protect drafts entered while waiting"""
    c = with_session(browser, file, session)
    front, other = another(c)
    c.note({'aside': other})
    c.again()
    delay = """() => {
      const save = saveNote;
      saveNote = change => {
        saveNote = save;
        return new Promise(resolve => setTimeout(() => resolve(save(change)), 3000));
      };
    }"""
    c.page.evaluate(delay)
    c.open_aside(settles=False)
    finished = "JSON.parse(window.name).loads > 1 || document.querySelector('#settings-status').textContent"
    wait_for(c.page, finished)
    c.settle()
    assert c.shown() == '427' and c.held(front), (c.shown(), c.page.text_content('#settings-status'))
    c.again()
    c.page.click('#programs-link')
    c.page.evaluate(delay)
    c.open_aside(settles=False)
    c.page.keyboard.press('Escape')
    c.page.fill('#program-text', '001 1 1')
    wait_for(c.page, finished)
    c.settle()
    assert c.page.input_value('#program-text') == '001 1 1', 'lost the new draft while waiting'
    assert c.page.evaluate("!dispatchEvent(new Event('beforeunload', {cancelable: true}))"), 'draft unprotected'
    assert c.shown() == '427' and c.held(front)


@case
def set_aside_note_hangs(browser, file, session, output):
    """The change of places, a load without an answer from IndexedDB, a key, a load: both are still there"""
    c = with_session(browser, file, session)
    front, other = another(c)
    c.note({'aside': other})
    c.again()
    c.context.add_init_script("""if (location.protocol === 'file:' && localStorage.getItem('hang')) {
      localStorage.removeItem('hang'); %s; }""" % HANGS)
    c.page.evaluate("localStorage.setItem('hang', 1)")
    c.open_aside()
    assert c.page.evaluate("Object.hasOwn(window, 'indexedDB') && indexedDB.open().readyState === undefined"), 'IndexedDB answers'
    c.key()
    c.again()
    assert c.held(front), 'the calculator that was in front is lost'


@case
def set_aside_two_tabs(browser, file, session, output):
    """A tab that read the storage before the change of places, and handles the note after it"""
    c = with_session(browser, file, session)
    front, other = another(c)
    c.note({'aside': other})
    c.again()
    late = c.context.new_page()
    late.add_init_script("""(() => { const open = IDBFactory.prototype.open; const waiting = [];
      window.goOn = () => { IDBFactory.prototype.open = open; for (const go of waiting) go(); };
      IDBFactory.prototype.open = function (...name) {
        const stand = {}; waiting.push(() => { const real = open.apply(this, name);
          for (const on of ['onupgradeneeded', 'onerror', 'onsuccess']) real[on] = event => {
            Object.defineProperty(stand, 'result', {value: real.result, configurable: true}); stand[on]?.(event); }; });
        return stand; }; window.setTimeout = (real => (run, time, ...rest) => real(run, time === 2000 ? 1e6 : time, ...rest))(setTimeout);
    })()""")
    late.goto(c.url)
    late.wait_for_timeout(1500)
    c.page.bring_to_front()
    c.open_aside()
    c.key()
    late.evaluate('goOn()')
    wait_for(late, "document.body.dataset.ready === 'true' || document.querySelector('#confirm').open")
    late.wait_for_timeout(500)
    assert c.held(front), 'the calculator that was in front is lost'
    late.close()
    c.again()
    assert c.held(front)


@case
def set_aside_cut_short(browser, file, session, output):
    """A change of places of a preview that did not end: both are offered, neither is dropped"""
    c = with_session(browser, file, session)
    front, other = another(c)
    for stored in (front, other):
        c.page.evaluate('text => { dirty = false; heldBack = true; localStorage.setItem(stateKey, text); }', stored)
        c.note({'aside': other, 'swap': front, 'earlier': []})
        c.again()
        assert c.page.locator('#aside-list option').count() == 2, 'not both are offered'
        assert c.note()['aside'] == other and c.note()['swap'] == front
        for number in (0, 1):
            c.open_aside(number)
            c.page.wait_for_timeout(500)
            assert c.held(front) and c.held(other), 'one of the two is lost'


@case
def set_aside_refused(browser, file, session, output):
    """A store that is full, cannot be read or was changed at the last moment, and a damaged one: nothing is replaced"""
    c = with_session(browser, file, session)
    front, other = another(c)
    for fault in ("Storage.prototype.setItem = () => { throw new DOMException('', 'QuotaExceededError'); }",
                  "Storage.prototype.getItem = () => { throw new DOMException('', 'UnknownError'); }",
                  "(save => { saveNote = change => save(change).then(note => { if (!window.once) { once = 1;"
                  " localStorage.setItem(stateKey, localStorage.getItem(stateKey) + ' '); } return note; }); })(saveNote)",
                  HANGS):
        c.note({'aside': other, 'earlier': []})
        c.again()
        stored = c.stored()
        settings = c.note()['settings']
        c.page.evaluate('code => { (0, eval)(code); }', fault)
        c.open_aside(settles=False)
        end = time.monotonic() + 15   # ten seconds to swap, two to refresh the list
        while not c.page.evaluate("document.querySelector('#settings-status').textContent"):
            assert time.monotonic() < end, 'nothing said: ' + fault
            c.page.wait_for_timeout(100)
        c.page.wait_for_timeout(500)
        now = differences(stored, c.stored())
        print('  after the refusal the stored one differs in:', now, flush=True)
        assert set(now) <= {BLINK}, 'replaced: ' + fault
        if fault != HANGS:
            assert c.note().get('settings') == settings, 'lost the second copy of settings: ' + fault
        c.page.evaluate('() => { heldBack = true; }')
        c.again()
        assert c.held(front) and c.held(other), 'lost: ' + fault


@case
def damaged_aside(browser, file, session, output):
    """An unsuccessful swap preserves the draft and its warning"""
    c = with_session(browser, file, session)
    c.note({'aside': 'not a session', 'earlier': []})
    c.again()
    stored = c.stored()
    c.page.click('#programs-link')
    c.page.fill('#program-text', '001 1 1')
    with c.page.expect_download() as saved:
        c.open_aside(settles=False)
        c.page.click('#confirm-action')
    assert c.page.input_value('#program-text') == '001 1 1', 'failed swap lost the draft'
    assert c.page.evaluate("!dispatchEvent(new Event('beforeunload', {cancelable: true}))"), 'failed swap unprotected'
    assert Path(saved.value.path()).read_text(encoding='utf-8') == 'not a session'
    assert set(differences(stored, c.stored())) <= {BLINK}, 'a damaged one replaced the stored one'
    assert c.note()['aside'] == 'not a session', 'the damaged one is dropped'


@case
def set_aside_program_draft(browser, file, session, output):
    """A listing that is not applied: asked before the calculator that was set aside opens, as Open State does"""
    c = with_session(browser, file, session)
    front, other = another(c)
    c.note({'aside': other})
    c.again()
    dialogs = []

    def dismiss(dialog):
        dialogs.append(dialog.type)
        dialog.dismiss()

    c.page.on('dialog', dismiss)
    c.page.click('#programs-link')
    c.page.fill('#program-text', '001 1 1')
    stored = c.stored()
    for answer in ('Cancel', 'Discard Changes'):
        if not c.page.locator('#settings').is_visible():
            c.page.click('#settings-link')
        c.page.click('#aside-open')
        c.page.click('#confirm-action')
        c.page.wait_for_timeout(1000)
        assert c.page.locator('#confirm-title').is_visible(), 'the draft is gone without a question'
        assert c.page.text_content('#confirm-title') == 'Discard Program Changes?', c.page.text_content('#confirm-title')
        c.page.locator('#confirm').get_by_role('button', name=answer).click()
        c.page.wait_for_timeout(1500)
        c.settle()
        if answer == 'Cancel':
            assert c.page.input_value('#program-text') == '001 1 1' and c.stored() == stored, 'not left alone'
            assert c.page.evaluate("!dispatchEvent(new Event('beforeunload', {cancelable: true}))"), 'draft unprotected'
    assert not dialogs, f'asked again after Discard Changes: {dialogs}'
    assert c.shown() != '42', 'not opened'
    assert c.held(front) and c.held(other), 'one of the two is lost'
    before = c.shown()
    c.key()
    shown = c.shown()
    assert shown != before, 'the new key was not entered'
    c.again()
    c.expect(1, shown)


@case
def set_aside_then_version_1(browser, file, session, output):
    """Version 1.0 stores its session without the mark: what was set aside is all there, and a copy of the one it used"""
    c = with_session(browser, file, session)
    front, other = another(c)
    c.note({'aside': other})
    c.again()
    c.open_aside()
    opened = json.loads(c.stored())
    c.page.evaluate('text => { dirty = false; heldBack = true; localStorage.setItem(stateKey, text); }',
                    json.dumps({'state': opened['state'], 'modules': []}))
    c.again()
    assert c.held(front) and c.held(other), 'one of the two is lost'
    offered = c.page.locator('#aside-list option').count()
    assert offered == 2, f'{offered} offered'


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
