#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A Lite page opens what the released version 1.0 of it kept in the browser. A kept session that does
not open stays: the user is told, can save it as a file, and nothing is saved over it until New Calculator."""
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


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--files', required=True, type=Path)
    files = parser.parse_args().files
    with zipfile.ZipFile(FIXTURE) as archive, sync_playwright() as playwright:
        sessions = json.loads(archive.read('lite.json'))
        browser = playwright.chromium.launch()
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
        browser.close()


if __name__ == '__main__':
    main()
