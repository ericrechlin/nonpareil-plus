#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A Lite page opens what the released version 1.0 of it kept in the browser. A kept session that does
not open stays: the user is told, can save it as a file, and nothing is saved over it until New Calculator.
Open State asks before it replaces a calculator that holds something."""
import argparse
import base64
import json
from pathlib import Path
import time
import zipfile

from playwright.sync_api import sync_playwright

FIXTURE = Path(__file__).resolve().parents[1] / 'tests/fixtures/states-1.0.zip'
STORED = 'localStorage.getItem(stateKey)'


def wait_for(page, expression, timeout):
    # The page's policy refuses the evaluated string that wait_for_function polls with.
    stop = time.monotonic() + timeout
    while not page.evaluate(expression):
        assert time.monotonic() < stop, 'timed out waiting for ' + expression
        page.wait_for_timeout(100)


def load(page):
    page.reload()
    wait_for(page, "document.body.dataset.ready === 'true'", 60)


def display(page):
    return page.evaluate('engine.UTF8ToString(engine._lite_display())').strip()


def released(page, session, shown):
    page.evaluate('text => localStorage.setItem(stateKey, text)', session)
    load(page)
    assert not page.locator('#confirm').is_visible(), page.locator('#confirm-text').text_content()
    assert not page.locator('#status').text_content(), page.locator('#status').text_content()
    assert display(page) == shown, (display(page), shown)


def held_back(page, stored, names):
    page.evaluate("text => { localStorage.setItem(stateKey, text); dirty = false; }", stored)
    load(page)
    assert page.locator('#confirm').is_visible(), 'nothing said'
    assert 'stays stored' in page.locator('#confirm-text').text_content()
    files = []
    keep = lambda file: files.append(file)  # noqa: E731, a built-in method cannot be a handler
    page.on('download', keep)
    page.click('#confirm-action')
    page.wait_for_timeout(800)
    assert sorted(file.suggested_filename for file in files) == names, files
    for file in files:
        if file.suggested_filename.endswith('.json'):
            assert Path(file.path()).read_text(encoding='utf-8') == stored
    page.remove_listener('download', keep)
    assert 'is not saved' in page.locator('#status').text_content()
    page.locator('main canvas').focus()
    page.keyboard.press('7', delay=80)
    page.wait_for_timeout(3000)
    page.evaluate("window.dispatchEvent(new Event('pagehide'))")
    assert page.evaluate(STORED) == stored, 'the old session was overwritten'


def choose(page, data):
    page.evaluate("settingsMessage('')")
    with page.expect_file_chooser() as chosen:
        page.click('#state-open')
    chosen.value.set_files({'name': 'other.nst', 'mimeType': 'application/octet-stream', 'buffer': data})
    page.wait_for_timeout(1500)


def asked(page):
    return page.evaluate("!!document.querySelector('#replace')?.open")


def refused_download(browser, file, session, shown, other):
    """A download refused by the browser must not authorize a replacement."""
    with browser.new_context(accept_downloads=False) as context:
        page = context.new_page()
        page.goto(file.resolve().as_uri())
        load(page)
        released(page, session, shown)
        page.click('#settings-link')
        choose(page, other)
        with page.expect_download():
            page.click('#replace [value=save]')
        page.wait_for_timeout(1500)  # let an unintended replacement autosave
        cancel = page.locator('#confirm [value=cancel]:focus')
        asked_again = cancel.is_visible()
        if asked_again:
            page.keyboard.press('Enter')
            page.wait_for_selector('#confirm', state='hidden')
        before = display(page)
        load(page)
        assert before == display(page) == shown, ('refused download', shown, before, display(page))
        assert asked_again, 'Cancel must be the default after Save as a File'
        print(file.stem, 'refused download, Cancel and reload kept', shown)


def opened_over(browser, file, session, output):
    """Open State over a calculator that came back from the store, without a key pressed since."""
    context = browser.new_context(viewport={'width': 360, 'height': 640}, accept_downloads=True)
    page = context.new_page()
    page.goto(file.resolve().as_uri())
    load(page)
    older = base64.b64decode(json.loads(session)['state'])
    page.click('#settings-link')
    choose(page, older)
    assert not asked(page) and 'State opened.' in page.text_content('#settings-status'), 'a new calculator is asked about'
    first = display(page)
    page.evaluate("document.querySelector('#settings').close()")
    page.locator('main canvas').focus()
    for key in '789':
        page.keyboard.press(key, delay=120)
        page.wait_for_timeout(200)
    newer = display(page)
    assert '789' in newer and newer != first, (first, newer)
    page.wait_for_timeout(1500)
    load(page)
    assert display(page) == newer
    refused_download(browser, file, page.evaluate(STORED), newer, older)
    page.click('#settings-link')
    for name, data in (('no state', b'no state'), ('half a state', older[:len(older) // 2]),
                       ('a state without registers', older.split(b'>', 2)[0] + b'></state>')):
        choose(page, data)
        assert not asked(page) and 'opened.' not in page.text_content('#settings-status'), name
        assert display(page) == newer, name
    for name, leave in (('Escape', lambda: page.keyboard.press('Escape')), ('beside it', lambda: page.mouse.click(5, 5)),
                        ('Cancel', lambda: page.keyboard.press('Enter'))):
        choose(page, older)
        assert asked(page), 'nothing asked before ' + newer + ' is replaced'
        if output and name == 'Escape':
            page.screenshot(path=str(output / 'lite-open-state-360.png'))
        for box in [button.bounding_box() for button in page.locator('#replace button').all()]:
            assert box['x'] >= 0 and box['x'] + box['width'] <= 360 and box['y'] + box['height'] <= 640, box
        leave()
        page.wait_for_timeout(500)
        assert not asked(page) and display(page) == newer, name
    choose(page, older)
    page.keyboard.press('Shift+Tab')
    page.keyboard.press('Shift+Tab')
    with page.expect_download() as saved:
        page.keyboard.press('Enter')
    kept = Path(saved.value.path()).read_bytes()
    page.locator('#confirm').wait_for()
    assert display(page) == newer and 'your downloads' in page.text_content('#confirm-text')
    if output:
        page.screenshot(path=str(output / 'lite-check-download-360.png'))
    page.get_by_role('button', name='Open the Other File').click()
    page.wait_for_timeout(500)
    assert display(page) == first and 'State opened.' in page.text_content('#settings-status')
    choose(page, kept)
    page.locator('#replace').get_by_role('button', name='Open Without Saving').click()
    page.wait_for_timeout(500)
    assert display(page) == newer, 'the saved file'
    page.wait_for_timeout(1500)
    load(page)
    assert display(page) == newer
    context.close()
    print(file.stem, 'asks before a state file replaces', newer)


def on_top(browser, file):
    # Exercise both paths even in headless browsers without a floating window.
    with browser.new_context() as context:
        page = context.new_page()
        page.add_init_script("""Object.defineProperty(window, 'documentPictureInPicture', {
          value: location.hash ? {requestWindow: async () => window.open()} : undefined
        })""")
        page.goto(file.resolve().as_uri())
        wait_for(page, "document.body.dataset.ready === 'true'", 60)
        pin = page.get_by_role('button', name='On top', exact=True)
        assert not pin.is_visible()
        page.evaluate("location.hash = 'supported'")
        load(page)
        assert pin.is_visible() and pin.get_attribute('title') == 'On top'
        assert pin.locator('svg').is_visible()
        page.evaluate("() => { window.original = [canvas, engine]; }")
        with page.expect_popup() as opened:
            pin.click()
        small = opened.value
        small.click('#programs-link')
        small.fill('#program-text', 'UNFINISHED')
        small.click('#program-close')
        small.wait_for_selector('#confirm:modal')
        assert page.evaluate("!dispatchEvent(new Event('beforeunload', {cancelable:true}))")
        small.close()
        page.wait_for_selector('#confirm:modal')
        page.click('#confirm [value=cancel]')
        assert page.locator('#program-text').input_value() == 'UNFINISHED'
        assert page.evaluate("original[0] === document.querySelector('#face') && original[1] === engine")
        print('On top returned the same calculator and kept the pending edit')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--files', required=True, type=Path)
    parser.add_argument('--output', type=Path, help='a folder for a picture of the question')
    arguments = parser.parse_args()
    files = arguments.files
    with zipfile.ZipFile(FIXTURE) as archive, sync_playwright() as playwright:
        sessions = json.loads(archive.read('lite.json'))
        browser = playwright.chromium.launch()
        on_top(browser, files / '15c.html')
        for model, (session, shown) in sessions.items():
            page = browser.new_context().new_page()
            page.goto((files / (model + '.html')).resolve().as_uri())
            load(page)
            released(page, session, shown)
            print(model, 'opens what 1.0 kept:', shown)
        value = json.loads(session)
        broken = base64.b64encode(b'<state/>').decode()
        held_back(page, '{not json', [f'{model}-not-opened.json'])
        held_back(page, json.dumps({**value, 'state': broken, 'modules': []}), [f'{model}-not-opened.nst'])
        page.click('#settings-link')
        page.click('#reset')
        page.click('#confirm-action')
        page.evaluate("document.querySelector('#settings').close()")
        page.locator('main canvas').focus()
        page.keyboard.press('7', delay=80)
        wait_for(page, STORED + ' !== null', 8)
        load(page)
        assert not page.locator('#confirm').is_visible(), 'New Calculator does not end it'
        print(model, 'keeps a session that does not open')
        models = ('15c', '41cx', '35', '12c') if arguments.output else ('15c',)
        kept = []
        for model in models:
            # Each Lite file is one calculator. Open a matching state in that file.
            tools = browser.new_page(viewport={'width': 1550, 'height': 900})
            tools.goto((files / (model + '.html')).resolve().as_uri())
            load(tools)
            if model in sessions:
                data = base64.b64decode(json.loads(sessions[model][0])['state'])
            else:
                data = bytes(tools.evaluate('Array.from(snapshot())'))
            tools.click('#stack-link')
            library = tools.locator('#library-open')
            if tools.locator('#programs-link').is_visible():
                tools.click('#programs-link')
                if model == '15c':
                    listing = tools.locator('#program-text')
                    original = listing.input_value()
                    listing.fill('UNFINISHED')
                    tools.click('#settings-link')
                    choose(tools, data)
                    assert tools.locator('#confirm').is_visible()
                    tools.click('#confirm [value=cancel]')
                    tools.evaluate("document.querySelector('#settings').close()")
                    assert listing.input_value() == 'UNFINISHED'
                    listing.fill(original)
                if library.is_visible():
                    library.click()
            was_open = tools.locator('#program-library').is_visible()
            tools.click('#settings-link')
            choose(tools, data)
            assert 'State opened.' in tools.text_content('#settings-status')
            tools.evaluate("document.querySelector('#settings').close()")
            if arguments.output:
                tools.screenshot(path=str(arguments.output / ('switch-' + model + '.png')))
            assert tools.locator('#stack').is_visible()
            if was_open and tools.locator('#program-library').is_visible():
                kept.append(model)
            print(model, 'library open before:', was_open, 'after:', model in kept, flush=True)
            tools.close()
        assert '15c' in kept, 'Open State closed the Program Library'
        opened_over(browser, files / '15c.html', sessions['15c'][0], arguments.output)
        browser.close()


if __name__ == '__main__':
    main()
