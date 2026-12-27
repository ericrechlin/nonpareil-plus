#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What was done on the calculator survives a crash of the browser, a program that runs is
kept once a minute, and a stored session that cannot be opened is reported."""
import base64
import concurrent.futures
import json
import os
import signal
import subprocess
import sys
import time
import zipfile
from pathlib import Path

from web_test_support import Checks, arguments, chromium, display, new_page, open_model, served
from test_web_hidden import count_loop, keys, number

RELEASED = Path(__file__).resolve().parents[1] / 'tests/fixtures/states-1.0.zip'
STORED = "m => localStorage.getItem('nonpareil.session.' + m)"
# Counts the core's saves and the time they take.
COUNT = """() => { const M = nonpareilTest.module(), save = M._npw_state_save_auto; window.saves = [];
  M._npw_state_save_auto = path => { const t = performance.now(), ok = save(path); saves.push(performance.now() - t); return ok; }; }"""

ERRORS = []


def crash(page):
    """Kill the page's process, as a crash does. (CDP's Page.crash never answers, and waiting for it hangs.)"""
    session = page.context.browser.new_browser_cdp_session()
    for process in session.send('SystemInfo.getProcessInfo')['processInfo']:
        if process['type'] == 'renderer':
            os.kill(process['id'], signal.SIGKILL)
    session.detach()
    time.sleep(.3)


def again(page, base):
    """A new page of the same browser profile."""
    fresh = page.context.new_page()
    fresh.set_default_timeout(20000)
    fresh.on('pageerror', lambda error: ERRORS.append(str(error)))
    fresh.goto(base + '/index.html')
    fresh.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    fresh.wait_for_timeout(500)
    return fresh


def opened(browser, base, model):
    page = new_page(browser, base)
    page.set_default_timeout(20000)
    open_model(page, model)
    page.wait_for_timeout(1500)
    if model == '15c':
        switch_on(page)
    page.locator('#face').focus()
    return page


def switch_on(page):
    """A new HP-15C is off: press ON, then clear its Pr Error."""
    face = page.locator('#face').bounding_box()
    page.mouse.move(face['x'] + face['width'] * .1, face['y'] + face['height'] * .87)
    page.mouse.down()
    page.wait_for_timeout(150)
    page.mouse.up()
    page.wait_for_timeout(1000)
    keys(page, 'Backspace')


def survives(model):
    def run(check, browser, base, output):
        page = opened(browser, base, model)
        page.evaluate(COUNT)
        keys(page, '1', '2', '3')
        page.wait_for_timeout(2500)
        shown = display(page).strip()
        check(f'{model}-shows-what-was-typed', '123' in shown, shown)
        print('  saves took', page.evaluate('saves.map(ms => Math.round(ms * 10) / 10)'), 'ms', flush=True)
        crash(page)
        page = again(page, base)
        after = display(page).strip()
        # the HP-01 shows the time, which goes on
        check(f'{model}-survives-a-crash', page.evaluate('nonpareilTest.currentModel') == model and
              (after == shown or model == '01') and page.evaluate(STORED, model), (shown, after))
    return run


def held_key(check, browser, base, output):
    page = opened(browser, base, '15c')
    page.wait_for_timeout(1500)                 # ON is kept
    page.evaluate(COUNT)
    page.keyboard.down('5')
    page.wait_for_timeout(3000)
    held = page.evaluate('saves.length')
    page.keyboard.up('5')
    page.wait_for_timeout(2000)
    after = page.evaluate('saves.length')
    check('not-kept-while-a-key-is-down', held == 0 and after == 1, (held, after))


def program(check, browser, base, output):
    page = opened(browser, base, '41cx')
    count_loop(page)
    keys(page, '0', 'l', '0', '1', 'Tab', 'p', 'F7')
    page.wait_for_timeout(2500)                 # the R/S itself is kept
    page.evaluate(COUNT)
    page.wait_for_timeout(10000)
    running = page.evaluate('saves.length')
    keys(page, 'F7')
    page.wait_for_timeout(2000)
    after = page.evaluate('saves.length')
    check('running-program-is-not-interrupted', running == 0, running)
    check('stopped-program-is-kept', after == running + 1, (running, after))


def running(check, browser, base, output):
    """A program that runs without a key is kept once a minute: a crash costs no more than that."""
    page = opened(browser, base, '41cx')
    count_loop(page)
    keys(page, '0', 'l', '0', '1', 'Tab', 'p', 'F7')
    page.wait_for_timeout(2500)
    page.evaluate(COUNT)
    page.wait_for_timeout(62000)
    kept = page.evaluate('saves.length')
    check('running-program-is-kept-once-a-minute', kept == 1, kept)
    crash(page)
    page = again(page, base)
    page.locator('#face').focus()
    keys(page, 'F7', 'm', '0', '1')             # R/S, RCL 01
    page.wait_for_timeout(300)
    count = number(display(page))
    check('running-program-survives-a-crash', count > 250, count)


def damaged(check, browser, base, output):
    page = opened(browser, base, '15c')
    for stored in ('{not json', '{"state":"PHN0YXRlLz4=","modules":[]}'):
        page.evaluate("d => localStorage.setItem('nonpareil.session.15c', d)", stored)
        page.wait_for_timeout(300)
        crash(page)                             # no pagehide: the damaged copy stays as it is
        page = again(page, base)
        dialog = page.locator('#confirm-dialog')
        if not check('damaged-session-is-reported', dialog.is_visible() and
                     'You are using a new HP-15C, which is not saved' in dialog.text_content(), page.locator('#status').text_content()):
            return
        page.screenshot(path=str(output / 'damaged-session.png'))
        check('not-now-is-the-default', page.evaluate('document.activeElement.id') == 'confirm-cancel')
        with page.expect_download() as saved:
            page.click('#confirm-save-session')
        name = saved.value.suggested_filename
        data = Path(saved.value.path()).read_text(encoding='utf-8')
        check('the-old-one-can-be-saved', (name, data) in (('15c-not-opened.json', stored), ('15c-not-opened.nst', '<state/>')),
              (name, data[:80]))
        check('download-follow-up', page.text_content('#confirm-message') ==
              'Check your downloads. Replace the old calculator in this browser?' and
              page.text_content('#confirm-save-session') == 'Download again' and
              page.evaluate('document.activeElement.id') == 'confirm-cancel')
        page.screenshot(path=str(output / 'damaged-session-download.png'))
        check('it-asks-again', dialog.is_visible())
        page.click('#confirm-cancel')
        page.locator('#face').focus()
        keys(page, '7')
        page.wait_for_timeout(2000)
        check('not-now-leaves-it-alone', page.evaluate(STORED, '15c') == stored)
        status = page.locator('#status').text_content()
        check('not-now-says-what-to-do', 'Factory reset' in status, status)
    page.reload()
    page.click('#confirm-replace-session')
    switch_on(page)
    page.locator('#face').focus()
    keys(page, '4', '2')
    page.wait_for_timeout(2500)
    shown = display(page).strip()
    crash(page)
    page = again(page, base)
    check('replace-keeps-again', '42' in shown and display(page).strip() == shown and
          not page.locator('#confirm-dialog').is_visible(), (shown, display(page)))


def two_tabs(check, browser, base, output):
    """The same model in two tabs: the first to save keeps the session, and the other says why it does not."""
    first = opened(browser, base, '35')
    second = again(first, base)
    keys(first, '1', '1', '1')
    first.wait_for_timeout(2500)
    kept = first.evaluate(STORED, '35')
    second.bring_to_front()
    second.locator('#face').focus()
    keys(second, '2', '2')
    second.wait_for_timeout(2500)
    status = second.locator('#status').text_content()
    check('the-second-tab-says-why', 'Another tab saved this calculator' in status and 'Save state as' in status, status)
    second.close()
    check('the-first-tabs-session-stays', kept and first.evaluate(STORED, '35') == kept)


def released(check, browser, base, output):
    """What version 1.0 kept in the browser: here with a module and an overlay."""
    with zipfile.ZipFile(RELEASED) as archive:
        session, shown = json.loads(archive.read('web.json'))
    page = opened(browser, base, '15c')
    page.evaluate("d => localStorage.setItem('nonpareil.session.41cx', d)", session)
    open_model(page, '41cx')
    page.wait_for_timeout(1000)
    check('what-1.0-kept-opens', display(page).strip() == shown and not page.locator('#confirm-dialog').is_visible(),
          (shown, display(page)))
    check('its-module-is-there', '82143A' in page.text_content('#module-ports'))


def packed(check, browser, base, output):
    """An HP-75C is stored packed: what 1.0 kept opens, and a damaged one stays and is reported."""
    with zipfile.ZipFile(RELEASED) as archive:
        state = base64.b64encode(archive.read('75c.nst')).decode()
    stored = "() => localStorage.getItem('nonpareil.session.75c')"
    page = opened(browser, base, '15c')
    page.evaluate("d => localStorage.setItem('nonpareil.session.75c', d)", json.dumps({'state': state, 'modules': []}))
    open_model(page, '75c')
    page.wait_for_timeout(1000)
    check('packed-1.0-opens', display(page).strip() == '>' and not page.locator('#confirm-dialog').is_visible(), display(page))
    # The memory, address by address; TMBASE is the clock (0394-039A).
    changed = page.evaluate("""state => {
      const lines = data => new Map(Array.from(byteText(data).matchAll(/<loc addr="(\\w+)" data="(\\w+)"/g), m => [m[1], m[2]]));
      const a = lines(sessionBytes(state)), b = lines(sessionBytes(JSON.parse(currentSession()).state));
      return [...new Set([...a.keys(), ...b.keys()])].filter(at => a.get(at) !== b.get(at))
        .filter(at => parseInt(at, 16) < 0x394 || parseInt(at, 16) > 0x39a)
        .map(at => [at, a.get(at), b.get(at)]); }""", state)
    # The web page enables only the first drive. Version 1.0 had no idle flag.
    check('packed-1.0-same-memory', changed == [['9045', '0', '1']], changed[:20])
    page.locator('#face').focus()
    keys(page, '7')
    page.wait_for_timeout(2500)
    kept = page.evaluate(stored)
    check('packed-small', 'packed' in json.loads(kept) and len(kept) < 115000 and kept.isascii(), len(kept))
    copy = page.evaluate("""async () => { const key = await keepReplacedState('75c');
      const text = await keptStateStore('readonly', store => store.get(key)); dropKeptState(key);
      const same = byteText(sessionState(text)) === byteText(sessionState(readPreference('nonpareil.session.75c')));
      return [typeof JSON.parse(text).state, same]; }""")
    check('packed-copy-is-plain', copy == ['string', True], copy)
    crash(page)
    page = again(page, base)
    check('packed-opens-again', display(page).strip().endswith('7'), display(page))
    value = json.loads(kept)
    memory = value['packed'][1]
    value['packed'][1] = memory[:5000] + ('1' if memory[5000] != '1' else '2') + memory[5001:]
    broken = json.dumps(value)
    page.evaluate("d => localStorage.setItem('nonpareil.session.75c', d)", broken)
    crash(page)
    page = again(page, base)
    page.wait_for_selector('#confirm-dialog[open]', timeout=10000)
    check('packed-damaged-said', 'could not be opened' in page.text_content('#confirm-dialog'))
    page.keyboard.press('Escape')
    page.locator('#face').focus()
    keys(page, '8')
    page.wait_for_timeout(2500)
    check('packed-damaged-stays', page.evaluate(stored) == broken)


SCENES = {**{model: survives(model) for model in ('15c', '41cx', '75c', '97', '01')},
          'held-key': held_key, 'program': program, 'running': running, 'damaged': damaged, 'released': released, 'packed': packed, 'two-tabs': two_tabs}
LIMIT = 200         # seconds for one scene


def scene(name, base, output):
    check = Checks()
    with chromium() as browser:
        SCENES[name](check, browser, base, output)
    check('no-page-errors', not ERRORS, ERRORS)
    return check.finish()


def run(name, base, output):
    """A scene in a process of its own: one that hangs is stopped, and the others go on."""
    started = time.time()
    process = subprocess.Popen([sys.executable, __file__, '--url', base, '--output', str(output)],
                               env={**os.environ, 'CRASH_SCENE': name}, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True, start_new_session=True)
    try:
        text, _ = process.communicate(timeout=LIMIT)
    except subprocess.TimeoutExpired:
        os.killpg(process.pid, signal.SIGKILL)  # its browser too
        text = process.communicate()[0] + f'  FAIL {name}: stopped after {LIMIT} s\n'
    print(f'{name}: exit {process.returncode}, {time.time() - started:.0f} s\n{text}', end='', flush=True)
    return process.returncode != 0


def main():
    args = arguments(__doc__)
    name = os.environ.get('CRASH_SCENE')
    if name:
        return scene(name, args.url, args.output)
    with served(args.url) as base, concurrent.futures.ThreadPoolExecutor(3) as pool:
        failed = sum(pool.map(lambda name: run(name, base, args.output), SCENES))
    print(f'{len(SCENES) - failed} scenes passed, {failed} failed')
    return 1 if failed else 0


if __name__ == '__main__':
    raise SystemExit(main())
