#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""An HP-75 image that another tab has in its drive: uploading a file of that name is refused at once, without
first asking whether to replace it."""
from web_test_support import Checks, arguments, chromium, new_page, open_model, served
from test_web_hp75_load import disc


def upload(page, data):
    with page.expect_file_chooser() as chosen:
        page.evaluate("document.getElementById('hp75-upload-1').click()")
    chosen.value.set_files({'name': 'D.DAT', 'mimeType': 'application/octet-stream', 'buffer': data})
    page.wait_for_timeout(2000)


def main():
    args = arguments(__doc__)
    check = Checks()
    with served(args.url) as base, chromium() as browser:
        first = new_page(browser, base)
        open_model(first, '75c')
        upload(first, disc(2))
        second = first.context.new_page()
        second.goto(base + '/index.html')
        second.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=90000)
        open_model(second, '75c')
        second.evaluate("""() => { window.notes = []; const status = document.querySelector('#status');
            new MutationObserver(() => notes.push(status.textContent)).observe(status, {childList: true}); }""")
        upload(second, bytes(1024))
        asked = second.locator('#confirm-dialog').is_visible()
        check('No question about an image that another tab holds', not asked,
              second.locator('#confirm-message').text_content() if asked else '')
        notes = second.evaluate('notes')
        check('The page says that another tab uses it', any('D.DAT is in use by another tab' in n for n in notes), notes)
        if asked:
            second.click('#confirm-cancel')
        first.close()
        second.wait_for_timeout(500)
        upload(second, bytes(1024))
        check('The question comes once the other tab has gone', second.locator('#hp75-replace').is_visible())
    return check.finish()


if __name__ == '__main__':
    raise SystemExit(main())
