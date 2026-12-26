#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Closing or hiding the page writes a calculator that was used and leaves the others as they are stored, and Settings
asks the browser to keep what is stored."""
from web_test_support import Checks, arguments, chromium, firefox, new_page, open_model, served

WATCH = """window.writes = []; { const set = Storage.prototype.setItem;
  Storage.prototype.setItem = function (key, value) { if (key.startsWith('nonpareil.session.')) writes.push(key);
    return set.call(this, key, value); }; }"""
LEAVE = "() => { writes.length = 0; for (const type of ['beforeunload', 'pagehide']) dispatchEvent(new Event(type)); return writes.length; }"
STORED = "m => localStorage.getItem('nonpareil.session.' + m)"
ASKED = """window.answer = null; window.asked = 0; Object.defineProperty(navigator, 'storage', {value: {
  persisted: async () => window.answer === true, persist: async () => { window.asked++; return window.answer; }}});"""


def ready(page):
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
    page.wait_for_timeout(1500)


def closing(check, name, browser, base):
    page = new_page(browser, base)
    page.context.add_init_script(WATCH)
    open_model(page, '25')
    page.reload()
    ready(page)
    check(f'{name}: a new calculator is not written at closing', page.evaluate(LEAVE) == 0)
    page.reload()
    ready(page)
    page.locator('#face').focus()
    page.keyboard.press('7', delay=120)
    check(f'{name}: a key pressed just before closing is written', page.evaluate(LEAVE) > 0)
    page.reload()
    ready(page)
    stored = page.evaluate(STORED, '25')
    check(f'{name}: opened again and not used, it is not written', stored and page.evaluate(LEAVE) == 0)
    # What another page stored in the meantime stays.
    page.evaluate("text => localStorage.setItem('nonpareil.session.25', text)", stored + ' ')
    page.evaluate(LEAVE)
    check(f'{name}: and what another page stored since stays', page.evaluate(STORED, '25') == stored + ' ')
    page.evaluate("text => localStorage.setItem('nonpareil.session.25', text)", stored)
    page.reload()
    ready(page)
    open_model(page, '41cx')
    page.reload()
    ready(page)
    check(f'{name}: an HP-41CX, whose clock goes on, is written', page.evaluate(LEAVE) > 0)
    page.context.close()


def keep(check, name, browser, base, output):
    page = new_page(browser, base)
    page.context.add_init_script(ASKED)
    page.reload()
    ready(page)
    show = "document.getElementById('settings-button').click()"
    text = page.locator('#keep-storage-text')
    ask = page.locator('#keep-storage-ask')
    page.evaluate(show)
    page.wait_for_timeout(300)
    check(f'{name}: Settings offers to ask, and nothing was asked before', ask.is_visible() and page.evaluate('asked') == 0)
    ask.scroll_into_view_if_needed()
    page.screenshot(path=str(output / f'keep-storage-{name}.png'))
    page.evaluate('() => { answer = false; }')
    ask.click()
    page.wait_for_timeout(300)
    check(f'{name}: a refusal is said', 'did not agree' in text.text_content() and ask.is_visible() and page.evaluate('asked') == 1)
    page.evaluate('() => { answer = true; }')
    ask.click()
    page.wait_for_timeout(300)
    check(f'{name}: so is the consent, and the button goes', 'keeps the saved' in text.text_content() and not ask.is_visible())
    page.evaluate("() => { document.getElementById('settings-dialog').close(); delete navigator.storage.persist; navigator.storage.persisted = undefined; }")
    page.evaluate(show)
    page.wait_for_timeout(300)
    check(f'{name}: a browser that cannot be asked shows nothing of it', not page.locator('#keep-storage').is_visible())
    page.context.close()


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base:
        for name, launch in (('chromium', chromium), ('firefox', firefox)):
            with launch() as browser:
                closing(check, name, browser, base)
                keep(check, name, browser, base, args.output)
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
