#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Load program must list a large HP-75 disc all the way to its last file, and ask about each program that is
already in memory: Replace replaces that one, Keep it keeps it. An image uploaded under the name of the one in
the drive must be a new medium.

Run python3 tools/test_web_hp75_load.py against build/wasm.
"""
from struct import pack_into, unpack_from

from web_test_support import chromium, display, new_page, open_model, served


def disc(count):
    # A 2 MiB LIF volume with the standard 250 directory sectors and
    # one sector per LIF1 text file. Leave unused directory entries at FF.
    first = 2 + 250
    image = bytearray((first + count) * 256)
    pack_into('>H6sIH2xIH2xIII', image, 0, 0x8000, b'SAMPLE', 2, 0x1000, 250, 1, 32, 8, 32)
    image[512:] = b'\xff' * (len(image) - 512)
    for i in range(count):
        name = f'FILE{i:04d}  '.encode('ascii')
        pack_into('>10sHII6sH4x', image, 512 + 32 * i, name, 1, first + i, 1,
                  bytes.fromhex('860312142500'), 0x8001)
    return bytes(image)


def programs(line):
    # Three LIF1 text files of one numbered line each: a record is its length, then the text; FFFF ends the file.
    image = bytearray(disc(3))
    for i in range(3):
        text = f'10 {line}{i}'.encode('ascii')
        text += b' ' * (len(text) % 2)
        at = (2 + 250 + i) * 256
        image[at:at + 256] = bytes(256)
        pack_into(f'>H{len(text)}sH', image, at, len(text), text, 0xffff)
    return bytes(image)


def replace(page):
    def load(line):
        page.set_input_files('#hp75-load-file', {
            'name': 'programs.lif', 'mimeType': 'application/octet-stream', 'buffer': programs(line)})
        page.wait_for_selector('#hp75-load-dialog[open]')
        page.click('#hp75-load-go')

    def question():
        page.wait_for_selector('#confirm-dialog[open]', timeout=10000)
        return page.locator('#confirm-message').inner_text()

    load('FIRST')
    print('  loaded:', question())
    page.click('#confirm-cancel')
    load('SECONDLY')
    for i, answer in enumerate(('#confirm-replace', '#confirm-cancel', '#confirm-replace')):
        asked = question()
        if f'FILE{i:04d} is already' not in asked:
            raise AssertionError(f'question {i + 1} is about another program: {asked}')
        page.wait_for_timeout(300)   # a person reads it
        page.click(answer)
    result = question()
    print('  result:', result)
    page.click('#confirm-cancel')
    if 'FILE0000' not in result or 'FILE0002' not in result or 'FILE0001' in result:
        raise AssertionError(f'not the first and the last were replaced: {result}')
    print('PASS each of three programs in memory is replaced or kept as answered')


def plain_listings(page):
    for name in ('HELLO', 'OTHER'):
        page.set_input_files('#hp75-load-file', {
            'name': name + '.txt', 'mimeType': 'text/plain', 'buffer': b'10 DISP 1\n20 END\n'})
        page.wait_for_selector('#confirm-dialog[open]')
        result = page.locator('#confirm-message').inner_text()
        assert name in result and not page.locator('#confirm-replace').is_visible(), result
        page.click('#confirm-cancel')
    print('PASS plain BASIC listings keep separate names')


def unread_image(page):
    """An aborted lookup of an unmounted disc must not authorize replacing it."""
    def upload(data):
        with page.expect_file_chooser() as chosen:
            page.evaluate("document.getElementById('hp75-upload-1').click()")
        chosen.value.set_files({'name': 'READ.DAT', 'mimeType': 'application/octet-stream', 'buffer': data})
        page.wait_for_timeout(1000)

    upload(disc(2))
    page.evaluate("""() => {
      const select = document.getElementById('hp75-disc-1');
      select.value = '';
      return select.onchange();
    }""")
    page.wait_for_timeout(500)
    page.evaluate("""() => {
      const get = IDBObjectStore.prototype.get;
      IDBObjectStore.prototype.get = function(key) {
        const request = get.call(this, key);
        if (key === 'READ.DAT') {
          IDBObjectStore.prototype.get = get;
          this.transaction.abort();
          window.readAborted = true;
        }
        return request;
      };
    }""")
    upload(disc(1))
    assert page.evaluate('window.readAborted')
    saved = page.evaluate("""() => new Promise(resolve => {
      const open = indexedDB.open('nonpareil-hp75');
      open.onsuccess = () => {
        const get = open.result.transaction('files').objectStore('files').get('READ.DAT');
        get.onsuccess = () => { open.result.close(); resolve([...get.result]); };
      };
    })""")
    assert bytes(saved) == disc(2), 'An unread image was replaced without asking'
    print('PASS an aborted read keeps the saved image')


def new_medium(page):
    """An image of a name that is kept already: a question, unless it is the same. No changes nothing. Once
    replaced, INITIALIZE gives a blank medium its own size, not that of the image before it."""
    def upload(data, answer=None):
        with page.expect_file_chooser() as chosen:
            page.evaluate("document.getElementById('hp75-upload-1').click()")
        chosen.value.set_files({'name': 'D.DAT', 'mimeType': 'application/octet-stream', 'buffer': data})
        page.wait_for_timeout(1500)
        asked = page.locator('#confirm-dialog').is_visible()
        if asked != bool(answer):
            raise AssertionError(f'question: {asked}, expected for {answer}')
        if asked:
            text = page.locator('#confirm-message').text_content()
            if 'D.DAT is already in this browser' not in text or page.evaluate('document.activeElement.id') != 'confirm-cancel':
                raise AssertionError(f'question or its default: {text}')
            page.click(answer)
            page.wait_for_timeout(1000)
        return bytes(page.evaluate("Array.from(window.nonpareilTest.module().FS.readFile('/hp75/D.DAT'))"))
    first, blank = disc(2), bytes(1024)
    for data, answer, kept in ((first, None, first), (first, None, first), (blank, '#confirm-cancel', first),
                               (blank, '#hp75-keep', first),
                               (blank, '#hp75-replace', blank)):
        if upload(data, answer) != kept:
            raise AssertionError(f'the wrong image is kept after {answer}')
    print('PASS an image of a kept name is replaced only after a question')
    page.focus('#face')
    # ASSIGN IO asks for a name for each device; the drive's place among them does not matter.
    for line in ('ASSIGN IO', 'D1', 'D2', 'D3', "INITIALIZE ':D1'", "INITIALIZE ':D2'", "INITIALIZE ':D3'"):
        page.keyboard.type(line, delay=150)
        page.keyboard.press('Enter')
        page.wait_for_timeout(3000)
        print(f'  {line}: {display(page)!r}')
    for _ in range(20):
        head = bytes(page.evaluate("Array.from(window.nonpareilTest.module().FS.readFile('/hp75/D.DAT').subarray(0, 36))"))
        if head[:2] == b'\x80\x00':
            break
        page.wait_for_timeout(500)
    tracks, sides, sectors = unpack_from('>III', head, 24)
    print(f'INITIALIZE: {head[:2].hex()}, {tracks} x {sides} x {sectors}')
    if head[:2] != b'\x80\x00' or tracks * sides * sectors == 8192:
        raise AssertionError('the blank medium has the size of the disc before it')
    print('PASS an image of the same name is a new medium')
    page.click('#appearance-button')
    page.wait_for_function("document.getElementById('hp75-about-1').textContent.includes('0 files')", timeout=4000)
    print('PASS the drive shows the formatted image after INITIALIZE')


def main():
    with served() as base, chromium() as browser:
        page = new_page(browser, base)
        open_model(page, '75c')
        # The two bridges used to cut the list off after 64 KiB.
        for count in (1900, 2):
            page.set_input_files('#hp75-load-file', {
                'name': 'sample.lif', 'mimeType': 'application/octet-stream', 'buffer': disc(count)})
            page.wait_for_selector('#hp75-load-dialog[open]')
            rows = page.locator('#hp75-load-rows tr')
            if rows.count() != count:
                raise AssertionError(f'expected {count} files, got {rows.count()}')
            last = rows.last.locator('td').all_text_contents()
            expected = ['', f'FILE{count - 1:04d}', 'LIF1 text', '256', '03/12/86 14:25', '']
            if last != expected or not rows.last.locator('input').is_checked():
                raise AssertionError(f'incomplete last file: {last}')
            page.click('#hp75-load-cancel')
            print(f'PASS Load program lists all {count} files')
        replace(page)
        plain_listings(page)
        unread_image(page)
        new_medium(page)


if __name__ == '__main__':
    main()
