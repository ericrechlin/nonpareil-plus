#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Real WASM card library acceptance, trusted Playwright inputs and stock ROMs.
Serve the built frontend with packaged pacs on port 8771 before running.
Synthetic 120-entry catalog uses unchanged archived STD08A bytes; it tests
scrolling/metadata only and never claims 120 distinct executable programs.
"""
import argparse
import io
import json
import zipfile
from pathlib import Path
from playwright.sync_api import sync_playwright
from test_web import button_center, face_key, JS_HELPERS
from web_test_support import press_face_point
import re
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

ROOT = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--url', default='http://127.0.0.1:8771')
p.add_argument('--output', type=Path, default=Path('/tmp/np-web-cards-evidence'))
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)


def upload(page, button, data, name='library.zip'):
    with page.expect_file_chooser() as chosen:
        page.locator(button).click()
    chosen.value.set_files({'name': name, 'mimeType': 'application/zip', 'buffer': data})


def click_key(page, model, key):
    x, y = button_center(a.url, model, key, page)
    face = page.locator('#face')
    face.scroll_into_view_if_needed()
    width = face.evaluate('(e)=>e.width')
    height = face.evaluate('(e)=>e.height')
    box = face.bounding_box()
    # The face is taller than the window: bring the key itself into view.
    page.evaluate("""([x, y]) => { const p = document.getElementById('calc-pane'), b = p.getBoundingClientRect(); p.scrollBy(x - b.x - p.clientWidth / 2, y - b.y - p.clientHeight / 2); }""",
                  [box['x'] + x * box['width'] / width, box['y'] + y * box['height'] / height])
    box = face.bounding_box()
    page.mouse.move(box['x'] + x * box['width'] / width, box['y'] + y * box['height'] / height)
    page.mouse.down()
    page.wait_for_timeout(100)
    page.mouse.up()
    page.wait_for_timeout(1000)


def click_switch(page, calc, switch):
    (cx, cy), (W, H) = face_key(a.url, calc, switch, 'switch')    # the face's switch line
    press_face_point(page, cx / W, cy / H, 60)
    page.wait_for_timeout(600)


def model(page, name):
    page.locator('#model-select').select_option(name)
    page.wait_for_function('(m)=>window.nonpareilTest.currentModel===m', arg=name)
    page.wait_for_timeout(500)
    page.locator('[data-tab="cards"]').click()


def select(page, id):
    page.locator('#library-search').fill(id)
    options = page.locator('#library-list option')
    assert options.count() >= 1, id
    page.locator('#library-list').select_option(options.first.get_attribute('value'))


def numeric(page, value):
    # DOM keyboard is intentionally used, with focus on the calculator pane.
    page.locator('#face').focus()
    for key in value:
        page.keyboard.down(key)
        page.wait_for_timeout(90)
        page.keyboard.up(key)
        page.wait_for_timeout(100)


with sync_playwright() as pw:
    exe = next(iter(sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))), None)
    browser = pw.chromium.launch(executable_path=str(exe) if exe else None)
    context = browser.new_context(viewport={'width': 1400, 'height': 1000}, accept_downloads=True)
    page = context.new_page()
    errors = []
    page.on('pageerror', lambda error: errors.append(str(error)))
    page.goto(a.url)
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
    page.evaluate(JS_HELPERS)
    page.locator('#zoom').select_option('1')
    model(page, '65')
    page.evaluate('bundledLoad')
    page.wait_for_function('document.querySelectorAll("#library-list option").length >= 50', timeout=60000)
    count = page.locator('#library-list option').count()
    assert count >= 50
    select(page, 'STD08A')
    page.locator('#library-load').click()
    assert 'Loaded STD 08A' in page.locator('#card-out').inner_text()
    for key in [84, 73, 72, 73, 13, 11]:
        click_key(page, '65', key)
    page.wait_for_function('document.querySelector("#display-text").textContent.includes("373.15")')
    assert page.locator('#card-label-strip span').count() == 5
    page.screenshot(path=str(a.output/'65-STD08A.png'))
    print('PASS STD08A real ROM 212 F = 373.15 K and visible A–E', flush=True)

    # A blank file and Insert blank card both clear the HP-65 in RUN.
    upload(page, '#card-insert', b'PROG 0\n', 'empty.prog')
    page.wait_for_function("document.querySelector('#confirm-dialog').open || document.querySelector('#card-out').textContent.includes('empty.prog')")
    assert page.locator('#confirm-dialog').is_visible(), 'blank file must ask before erasing the program'
    warning = page.locator('#confirm-message').inner_text()
    assert page.locator('#confirm-blank-card').inner_text() == 'Erase program'
    assert all(word in warning for word in ('RUN', 'erase', 'W/PRGM', 'record')), warning
    assert page.evaluate('document.activeElement.id') == 'confirm-cancel'
    page.keyboard.press('Enter')
    assert page.locator('#card-label-strip span').count() == 5
    page.locator('#card-blank').click()  # remove
    page.locator('#card-blank').click()
    assert page.locator('#confirm-dialog').is_visible()
    page.screenshot(path=str(a.output/'65-blank-card.png'))
    page.keyboard.press('Escape')
    page.locator('#confirm-dialog').wait_for(state='hidden')
    print('PASS Cancel retains program for recording', flush=True)

    labels = ['Kelvin & <K>', 'Celsius', '温度', 'Line 1\nLine 2', 'Fahrenheit']
    # Bundled pacs ship with the program; only your own libraries export.
    assert page.locator('#library-export').is_disabled()

    def label_card(values):
        page.locator('#card-label').click()
        boxes = page.locator('#card-lettering textarea')
        for i, value in enumerate(values):
            boxes.nth(i).fill(value)
        page.locator('#lettering-save').click()
        return page.locator('#lettering-error').inner_text()

    def selected_labels():
        return page.evaluate('selectedCard.labels.map(editableCardLabel)')

    # Record real program memory onto blank HP-65 media, capture via create/add,
    # download, reimport, and execute the resulting recorded program again.
    click_switch(page, '65', 1)  # W/PRGM
    page.locator('#card-blank').click()
    if page.locator('#card-out').inner_text() == 'Card removed.':  # STD08A was still in the reader
        page.locator('#card-blank').click()
    assert 'Blank card inserted' in page.locator('#card-out').inner_text(), page.locator('#card-out').inner_text()
    # The snapshot takes its labels from the card (Label card…), which keeps each under 40 bytes.
    assert '39' in label_card(['', '', '温' * 14, '', ''])
    page.locator('#lettering-cancel').click()
    assert label_card(labels) == ''
    click_switch(page, '65', 1)  # RUN
    page.locator('#card-title').fill('Recorded temperature conversion')
    page.locator('#card-author').click()
    page.evaluate('cardStoreQueue')
    assert 'Card snapshot added' in page.locator('#card-out').inner_text(), page.locator('#card-out').inner_text()
    with page.expect_download() as recorded:
        page.locator('#library-export').click()
    recorded_zip = recorded.value.path().read_bytes()
    with zipfile.ZipFile(io.BytesIO(recorded_zip)) as z:
        assert b'Kelvin &amp; &lt;K&gt;' in z.read('manifest.xml')
    upload(page, '#library-import', recorded_zip)
    page.wait_for_function('document.querySelector("#card-out").textContent==="Library imported."')
    select(page, 'USER001')
    page.locator('#library-list').select_option(page.locator('#library-list option').last.get_attribute('value'))
    assert selected_labels() == labels, selected_labels()
    page.locator('#reset').click()
    page.locator('#confirm-reset').click()  # confirmation before reset
    page.wait_for_timeout(700)
    page.locator('#library-load').click()
    assert 'Loaded USER001' in page.locator('#card-out').inner_text()
    for key in [84, 73, 72, 73, 13, 11]:
        click_key(page, '65', key)
    page.wait_for_function('document.querySelector("#display-text").textContent.includes("373.15")')
    page.screenshot(path=str(a.output/'65-recorded-reimport.png'))
    print('PASS blank-card recording labelled with Label card…, snapshot with Unicode/XML labels, '
          'export/reimport and ROM execution', flush=True)
    # Collection order is not an API: the expanded catalog starts with Aviation.
    # Resolve the actual bundled STD08A file and prove it exists before testing
    # exclusive export. A hard-coded /1/STD-08A.prog would be a fresh path.
    target = page.evaluate("""()=>{
      const lib=cardLibraries.find(l=>l.source==='cards-hp65-standard');
      const card=lib.cards.find(c=>c.id==='STD08A');
      return {handle:lib.handle,path:lib.dir+'/'+card.file};
    }""")
    archived = (ROOT/'pacs/cards-hp65-standard/STD-08A.prog').read_bytes()
    def staged_card():
        return bytes(page.evaluate('(p)=>Array.from(window.__np.M().FS.readFile(p))', target['path']))
    assert staged_card() == archived
    assert page.evaluate('([h,path])=>window.__np.withPath(path,p=>window.__np.M()._npw_library_write(h,p))', [target['handle'],target['path']]) == 0
    assert staged_card() == archived
    print('PASS native manifest export refuses existing card data path', target, flush=True)

    # Wrong model, malformed import, and native exclusive-write defenses.
    # An HP-65 card now translates on the HP-67 and HP-97; an HP-67/97 card does not run on the
    # HP-65, so the Load guard is shown for one of those.
    model(page, '65')
    # The list hides other models' cards by default; show
    # them to reach the Load guard for an HP-67/97 card on the HP-65.
    page.locator('#library-all-models').check()
    select(page, 'BD1-01A')
    page.locator('#pause').click()
    assert page.locator('#library-load').inner_text() == 'Incompatible'
    assert page.locator('#library-load').is_disabled()
    assert 'incompatible' in page.locator('#library-load').get_attribute('title')
    assert page.evaluate('window.__np.M()._npw_running()') == 0
    upload(page, '#library-import', b'bad zip')
    page.wait_for_function('document.querySelector("#card-out").textContent.includes("Import rejected")')
    page.locator('#pause').click()
    for calc in ['67', '97']:
        model(page, calc)
        select(page, 'BD19A')
        page.locator('#pause').click()
        page.locator('#library-load').click()
        assert 'Loaded BD1-19A' in page.locator('#card-out').inner_text(), page.locator('#card-out').inner_text()
        assert page.evaluate('window.__np.M()._npw_running()') == 0
        page.locator('#pause').click()
        for value, key in [('12000', 11), ('13', 12), ('6.75', 13), ('0', 15)]:
            numeric(page, value)
            click_key(page, calc, key)
        click_key(page, calc, 14)
        page.wait_for_function('document.querySelector("#display-text").textContent.includes("1920.00")', timeout=30000)
        assert page.locator('#card-label-strip span').count() == 5
        page.screenshot(path=str(a.output/f'{calc}-BD19A.png'))
        blank = (b'<magcard version="1.0" word-size="28" word-count="34"><word>3100000</word>' +
                 b'<word>0</word>' * 33 + b'</magcard>')
        upload(page, '#card-insert', blank, 'empty.xml')
        page.locator('#confirm-blank-card').wait_for()
        assert page.locator('#confirm-blank-card').inner_text() == 'Erase steps'
        page.locator('#confirm-cancel').click()
        print('PASS', calc, 'BD19A real ROM 1920.00; paused load stays paused', flush=True)

    # HP-97 ROM writes blank media asynchronously; capture only after completion.
    page.locator('#speed').select_option('16')
    page.locator('#settings-dialog .title button').click()   # the face is behind the dialog
    before = page.evaluate('window.__np.M()._npw_card_completed()')
    click_switch(page, '97', 2)
    page.locator('#card-blank').click()
    if page.locator('#card-out').inner_text() == 'Card removed.':  # BD19A was still in the reader
        page.locator('#card-blank').click()
    page.wait_for_function('(n)=>window.__np.M()._npw_card_completed()>n', arg=before, timeout=30000)
    click_switch(page, '97', 2)
    page.locator('#card-title').fill('Recorded BD19A')
    page.locator('#card-author').click()
    page.evaluate('cardStoreQueue')
    assert 'Card snapshot added' in page.locator('#card-out').inner_text()
    with page.expect_download() as recorded97:
        page.locator('#library-export').click()
    upload(page, '#library-import', recorded97.value.path().read_bytes())
    page.wait_for_function('document.querySelector("#card-out").textContent==="Library imported."')
    select(page, 'Recorded BD19A')
    page.locator('#library-list').select_option(page.locator('#library-list option').last.get_attribute('value'))
    page.locator('#reset').click()
    page.locator('#confirm-reset').click()  # confirmation before reset
    page.wait_for_timeout(500)
    page.locator('#library-load').click()
    assert 'Loaded USER001' in page.locator('#card-out').inner_text()
    for value, key in [('12000', 11), ('13', 12), ('6.75', 13), ('0', 15)]:
        numeric(page, value)
        click_key(page, '97', key)
    click_key(page, '97', 14)
    page.wait_for_function('document.querySelector("#display-text").textContent.includes("1920.00")')
    print('PASS HP-97 ROM-written blank card, capture/export/reimport and 1920.00 result', flush=True)

    # A pending chooser belongs to the model that opened it.
    total_before = page.locator('#library-count').inner_text().split(' / ')[-1]
    with page.expect_file_chooser() as pending:
        page.locator('#library-import').click()
    model(page, '65')
    pending.value.set_files({'name':'stale.zip','mimeType':'application/zip','buffer':recorded_zip})
    page.wait_for_function('document.querySelector("#card-out").textContent.includes("Calculator changed")')
    assert page.locator('#library-count').inner_text().split(' / ')[-1] == total_before
    print('PASS delayed import rejected after model identity changes', flush=True)
    missing = io.BytesIO()
    with zipfile.ZipFile(missing, 'w') as z:
        with zipfile.ZipFile(io.BytesIO(recorded_zip)) as source:
            z.writestr('manifest.xml', source.read('manifest.xml'))
    upload(page, '#library-import', missing.getvalue())
    page.wait_for_function('document.querySelector("#card-out").textContent.includes("Missing or invalid card data")')
    assert page.locator('#library-count').inner_text().split(' / ')[-1] == total_before
    print('PASS missing program bytes rejected without partial library publication', flush=True)

    # Existing raw-card chooser still marshals its MEMFS path as a C string.
    raw = (ROOT/'pacs/cards-hp65-standard/STD-08A.prog').read_bytes()
    upload(page, '#card-insert', raw, 'STD-08A.txt')
    page.wait_for_function('document.querySelector("#card-out").textContent.includes("Inserted STD-08A.txt")')
    # The raw card is in the reader (so Label card… can label it), with no labels left from the last card.
    assert page.locator('#card-label-strip span').all_inner_texts() == [k + '—' for k in 'ABCDE']
    print('PASS existing raw-card file chooser and stale-label clearing', flush=True)

    page.evaluate("showPanel('programs')")
    first = page.locator('#progmem-rows tr').first.locator('td')
    assert first.all_text_contents() != ['01', '35 01', 'NOP']
    blank = io.BytesIO()
    with zipfile.ZipFile(blank, 'w') as z:
        z.writestr('manifest.xml', '<library version="1"><pac id="empty"/><card><pac>empty</pac>'
                   '<id>NOPONLY</id><title>No steps</title><file>empty.prog</file>'
                   '<provenance>Test fixture</provenance></card></library>')
        z.writestr('empty.prog', 'PROG 1\n35 01\n')
    upload(page, '#library-import', blank.getvalue())
    page.wait_for_function('document.querySelector("#card-out").textContent==="Library imported."')
    select(page, 'NOPONLY')
    page.locator('#library-load').click()
    assert page.locator('#confirm-dialog').is_visible()
    page.locator('#confirm-cancel').click()
    page.locator('#library-load').click()
    page.locator('#confirm-blank-card').click()
    assert 'Loaded' in page.locator('#card-out').inner_text()
    assert first.all_text_contents() == ['01', '35 01', 'NOP'], 'stale Program Memory after library read'
    page.locator('#pm-edit-text').click()
    page.locator('#pm-text').fill('UNFINISHED')
    page.locator('#library-load').click()
    assert not page.locator('#confirm-dialog').is_visible()
    assert page.locator('#pm-text').input_value() == 'UNFINISHED'
    assert 'Reload' in page.locator('#progmem-status').text_content()
    page.locator('#pm-cancel').click()
    assert page.locator('#progmem-apply').is_disabled()
    page.locator('#progmem-reload').click()
    page.evaluate("closePanel('programs')")
    print('PASS empty library card, Cancel, erase and read again with empty memory', flush=True)

    # 120 selectable metadata entries with archived bytes; no fabricated pac data.
    cards = ''.join(f'<card><pac>scroll-{i // 60}</pac><id>SCROLL{i:03}</id><title>Scroll fixture {i}</title><file>STD-08A.prog</file><provenance>Test fixture; unchanged archived STD08A</provenance></card>' for i in range(120))
    manifest = '<library version="1"><pac id="scroll-0"/><pac id="scroll-1"/>' + cards + '</library>'
    out = io.BytesIO()
    with zipfile.ZipFile(out, 'w') as z:
        z.writestr('manifest.xml', manifest)
        z.writestr('STD-08A.prog', (ROOT/'pacs/cards-hp65-standard/STD-08A.prog').read_bytes())
    upload(page, '#library-import', out.getvalue())
    page.wait_for_function('document.querySelector("#card-out").textContent==="Library imported."')
    page.locator('#library-search').fill('SCROLL')
    assert page.locator('#library-list option').count() == 120
    page.locator('#library-list').focus()
    page.keyboard.press('End')
    assert 'SCROLL119' in page.locator('#library-detail').inner_text()
    # Chromium scrolls a native <select size> list asynchronously after End.
    page.wait_for_function('document.querySelector("#library-list").scrollTop > 0', timeout=5000)
    page.screenshot(path=str(a.output/'120-scroll.png'))
    print('PASS 120-entry scroll and stable last-card selection', flush=True)
    page.wait_for_timeout(700)
    page.reload()
    page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
    page.locator('[data-tab="cards"]').click()
    page.locator('#library-search').fill('SCROLL')
    assert page.locator('#library-list option').count() == 120
    assert not errors, errors
    (a.output/'result.json').write_text(json.dumps({'bundled_cards':count,'scroll_fixture_cards':120,'page_errors':errors,'passed':True},indent=2))
    print('PASS IndexedDB library persistence; no page errors', flush=True)
    browser.close()
