#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Opt-in HP-41 tests for downloaded sessions and destructive confirmations."""
import xml.etree.ElementTree as ET

from web_test_support import Checks, arguments, chromium, new_page, served


def navigate(page, model):
    page.evaluate('m => { location.hash = m; }', model)
    page.wait_for_function('m => nonpareilTest.currentModel === m', arg=model)


def install_printer(page):
    page.click('[data-tab="stack"]')
    page.select_option('#module-select', '82143a.mod')
    page.select_option('#module-port', '1')
    page.click('#module-load')
    page.wait_for_function("document.querySelector('#module-ports').textContent.includes('82143A')")


def upload_state(page, data):
    with page.expect_file_chooser() as chooser:
        page.click('#state-restore')
    chooser.value.set_files({'name': '41cv.nst', 'mimeType': 'application/xml', 'buffer': data})
    page.wait_for_function('window.restoreNotes.some(s => /^State restore(d| failed)/.test(s))')
    return page.evaluate('window.restoreNotes.find(s => /^State restore(d| failed)/.test(s))')


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        page = new_page(browser, base)
        navigate(page, '41cv')
        install_printer(page)
        with page.expect_download() as event:
            page.click('#state-save')
        data = event.value.path().read_bytes()
        module_path = ET.fromstring(data).find('.//module').attrib['path']
        page.reload()
        page.wait_for_function("window.nonpareilTest?.currentModel === '41cv'")
        page.click('[data-tab="stack"]')
        page.evaluate("""() => {
            window.restoreNotes = [];
            const status = document.querySelector('#status');
            new MutationObserver(() => restoreNotes.push(status.textContent))
                .observe(status, {childList: true});
        }""")
        note = upload_state(page, data)
        restored = page.inner_text('#module-ports').splitlines()[0]
        check('Downloaded state restores its bundled printer after reload', '82143A' in restored,
              f'saved path={module_path}, {note}, {restored}')

        page.context.close()
        page = new_page(browser, base)
        navigate(page, '41cv')
        install_printer(page)
        page.click('[data-tab="debugger"]')
        page.fill('#mem-alpha', 'CV NOTES')
        page.click('#mem-alpha-write')
        assert page.inner_text('#mem-out') == 'ALPHA written.'
        page.click('[data-tab="stack"]')
        navigate(page, '41cx')
        page.click('#hp41-new')
        assert page.locator('#confirm-new-remove').is_visible()
        page.evaluate('history.back()')
        page.wait_for_function("nonpareilTest.currentModel === '41cv'")
        before = page.text_content('#module-ports').splitlines()[0]
        assert '82143A' in before, before
        alpha_before = page.evaluate("latin1('mem_alpha_read')")
        assert alpha_before == 'CV NOTES', alpha_before
        # Auto-cancelling the obsolete dialog also preserves the other session.
        if page.locator('#confirm-new-remove').is_visible():
            page.click('#confirm-new-remove')
        after = page.text_content('#module-ports').splitlines()[0]
        alpha_after = page.evaluate("latin1('mem_alpha_read')")
        check('A New session prompt opened on the CX preserves the CV',
              (after, alpha_after) == (before, alpha_before),
              f'HP-41CV before={(before, alpha_before)!r}, after={(after, alpha_after)!r}')
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
