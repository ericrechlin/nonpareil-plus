#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The drawn card on the browser card band, and its click toggle.

Loads real bundled cards (and one ZIP-imported library carrying its drawing) on
the adaptive HP-65/67/97 skins. Checks that:
- a saved legacy pictures-off preference still starts cards as artwork;
- the drawing (<card>.vector) is fetched lazily, only for the loaded card;
- a card with a drawing shows it by default: one complete card painted by the core,
  no text labels; the heading is the card side's printed name, "[BD1-19A]";
- clicking the card on the faceplate switches it to its labels as text (the
  white-on-black text band) and clicking again brings the drawing back;
- a card with no drawing shows its text and cannot be switched;
- eject frees the drawing and the fetched sidecar leaves MEMFS.
There is no scanned art any more: no .art file is requested.
Contact screenshots of the faceplate go to --output.
"""
import argparse
import io
import json
import re
import traceback
import zipfile
from pathlib import Path
from urllib.request import urlopen

import numpy as np
from PIL import Image
from playwright.sync_api import sync_playwright
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

ROOT = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--url', required=True)
p.add_argument('--output', type=Path, default=ROOT / 'build/card-art/frontends/web')
p.add_argument('--quick', action='store_true', help='stock and one alternate skin per model, fewer cards')
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)

CARDS = {'65': ['STD08A', 'Stat1-03A'], '67': ['CL01', 'CL02', 'BD19A'], '97': ['CL02', 'BD19A']}
inventory = json.loads(urlopen(a.url + '/models.json').read())['card_pacs']['collections']


def card_record(card_id, model):
    for collection in inventory:
        for card in collection['cards']:
            kind_ok = (card['kind'] == 'hp65-prog') == (model == '65')
            if card['id'] == card_id and kind_ok:
                return collection, card
    raise AssertionError('card not in bundled inventory: ' + card_id)


def has_vector(collection, card):
    """The card side has a drawn card: <file>.vector beside it."""
    return card['file'] + '.vector' in collection['files']


def canvas_rgba(page, rect):
    data = page.locator('#face').evaluate('(e,r)=>Array.from(e.getContext("2d").getImageData(...r).data)', rect)
    return np.array(data, dtype=np.float64).reshape(rect[3], rect[2], 4)


def check_drawn(page, band):
    """The complete card occupies one drawable at the band origin."""
    geometry = band['geometry']
    assert band['originalArt'] and band.get('drawn') and not band['cells']
    assert [band['drawn']['x'], band['drawn']['y']] == geometry[0][:2]
    painted = 0
    for k in range(5):
        cell = canvas_rgba(page, geometry[2 + k])[..., :3]
        painted += int(cell.std() > 8)
    assert painted >= 1, 'no drawn label in any cell'
    return painted


def check_text(page, band, labels):
    geometry = band['geometry']
    assert not band['originalArt'] and not band.get('drawn') and len(band['cells']) == 7
    pixels = canvas_rgba(page, geometry[0])[..., :3]
    end = max(1, int(np.ceil(pixels.shape[1] * .065)))
    pixels = pixels[:, end:-end]  # paper and ink between the two perforations
    # The 67/97 text band puts the shifted function on top in gold, so a pixel is grey or gold (r >= g >= b).
    assert (pixels[..., 0] >= pixels[..., 1]).all() and (pixels[..., 1] >= pixels[..., 2]).all(), 'text band with a colour that is not grey or gold'
    for k in range(5):
        if labels[k].strip():
            assert band['cells'][2 + k]['runs'], 'text label missing for ' + 'ABCDE'[k]
    return ''.join(run['text'] for run in band['cells'][1]['runs'])


def wait_art(page):
    page.wait_for_function('(()=>{const s=window.nonpareilTest.cardArt();return !s||s.state!=="loading";})()', timeout=30000)
    page.wait_for_timeout(50)
    return page.evaluate('window.nonpareilTest.cardArt()')


def click_card(page, band):
    """A real click (the browser's own, headless) in the middle of the card band."""
    x, y, w, h = band['geometry'][0]
    # Locator clicks scroll their target point into view after the settings
    # panel has scrolled a large landscape skin offscreen.
    face = page.locator('#face')
    point = face.evaluate("""(e, r) => ({
        x: (r[0] + r[2]/2) * e.clientWidth / e.width,
        y: (r[1] + r[3]/2) * e.clientHeight / e.height
    })""", [x, y, w, h])
    face.click(position=point)
    page.wait_for_timeout(100)


def card_name(collection, card):
    """The printed name the manifest gives this card side (<name>, else the id),
    read from the served pac independently of the page."""
    manifest = urlopen(f"{a.url}/cards/{collection['id']}/manifest.xml").read().decode()
    block = [b for b in re.findall(r'<card\b.*?</card>', manifest, re.S)
             if '<file>' + card['file'] + '</file>' in b]
    assert len(block) == 1, card
    name = re.search(r'<name>([^<]*)</name>', block[0])
    return name.group(1) if name else card['id']


def load_card(page, name, last=False):
    """Select and load the card listed under its printed name."""
    options = page.locator('#library-list option').evaluate_all(
        '(xs,name)=>xs.filter(x=>x.textContent.includes(" · "+name+" — ")).map(x=>x.value)', name)
    assert options, name
    page.select_option('#library-list', options[-1] if last else options[0])
    page.click('#library-load')
    assert 'Loaded ' + name in page.locator('#card-out').inner_text()


def preview_pixels(page):
    return page.locator('#library-preview').evaluate("""(c)=>{const d=c.getContext('2d')
      .getImageData(0,0,c.width,c.height).data;let h=0;for(let i=0;i<d.length;i+=97)h=(h*31+d[i])>>>0;
      const colors=new Set();for(let i=0;i<d.length;i+=4)colors.add(d[i]<<16|d[i+1]<<8|d[i+2]);
      return {w:c.width,h:c.height,hash:h,colors:colors.size};}""")


def check_preview(page, name):
    """The library's preview of the selected card (as Win32's): its drawing; a click
    shows its labels as text, another click the drawing again."""
    page.wait_for_function('previewCard === selectedCard && previewDrawn', timeout=30000)
    drawn = preview_pixels(page)
    aspect = page.evaluate('window.nonpareilTest.module()._npw_card_vector_aspect()')
    assert abs(drawn['w'] / drawn['h'] - aspect) < .1, drawn
    assert drawn['colors'] > 8, drawn
    page.locator('#library-preview').screenshot(path=str(a.output / (name + '-preview-drawn.png')))
    page.click('#library-preview')
    text = preview_pixels(page)
    assert page.evaluate('previewText') is True and text['hash'] != drawn['hash'], text
    page.locator('#library-preview').screenshot(path=str(a.output / (name + '-preview-text.png')))
    page.click('#library-preview')
    assert preview_pixels(page)['hash'] == drawn['hash']
    return drawn


def check_preview_resize(page):
    """Keep the rendered preview through a resize burst, then sharpen it once."""
    result = page.locator('#library-preview').evaluate("""async canvas => {
      const context = canvas.getContext('2d'), put = context.putImageData;
      let paints = 0;
      context.putImageData = function(...args) { paints++; return put.apply(this, args); };
      const width = canvas.width, cssWidth = canvas.clientWidth;
      try {
        for (let i = 1; i <= 6; i++) {
          canvas.style.width = (cssWidth - 8 * i) + 'px';
          window.dispatchEvent(new Event('resize'));
        }
        const during = [paints, canvas.width];
        const deadline = performance.now() + 1000;
        while (canvas.width === width && performance.now() < deadline)
          await new Promise(requestAnimationFrame);
        return {during, width, after: paints, finalWidth: canvas.width,
                expectedWidth: Math.round(canvas.clientWidth * devicePixelRatio)};
      } finally {
        context.putImageData = put;
        canvas.style.width = '';
      }
    }""")
    assert result['during'] == [0, result['width']], result
    assert result['after'] == 1 and result['finalWidth'] == result['expectedWidth'], result


def shot(page, name):
    page.locator('#face').screenshot(path=str(a.output / (name + '.png')))
    return str(a.output / (name + '.png'))


def open_model(page, model, skin):
    # Re-selecting the open model reopens it asynchronously (and ejects the
    # card when that finishes), while currentModel already matches; with the
    # bundled pacs loading in the background that reopen can land after the
    # next card load. Select only a different model.
    if page.evaluate('window.nonpareilTest.currentModel') != model:
        page.select_option('#model-select', model)
        page.wait_for_function('(m)=>window.nonpareilTest.currentModel===m', arg=model)
    # 2x, the page's default.
    page.select_option('#zoom', '2')
    if skin != page.evaluate('window.nonpareilTest.currentSkin'):
        page.select_option('#skin-select', skin)
        page.wait_for_function('(s)=>window.nonpareilTest.currentSkin===s', arg=skin)
    page.wait_for_timeout(300)
    page.click('#pause')


def library_zip(collection, card):
    """A one-card library carrying its drawing, from the bundled pac."""
    base = f"{a.url}/cards/{collection['id']}/"
    manifest = urlopen(base + 'manifest.xml').read().decode()
    blocks = re.findall(r'\s*<card\b.*?</card>', manifest, re.S)
    keep = [b for b in blocks if re.search(r'<file>' + re.escape(card['file']) + r'</file>', b)]
    assert len(keep) == 1
    for block in blocks:
        if block not in keep:
            manifest = manifest.replace(block, '', 1)
    out = io.BytesIO()
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_STORED) as z:
        z.writestr('manifest.xml', manifest)
        for name in [card['file'], card['file'] + '.vector']:
            z.writestr(name, urlopen(base + name).read())
    path = a.output / 'zip-library.zip'
    path.write_bytes(out.getvalue())
    return path


results = []
with sync_playwright() as pw:
    exe = sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
    browser = pw.chromium.launch(executable_path=str(exe))
    for model, cards in CARDS.items():
        probe = browser.new_page()
        probe.goto(a.url)
        probe.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
        probe.select_option('#model-select', model)
        probe.wait_for_function('(m)=>window.nonpareilTest.currentModel===m', arg=model)
        skins = [s for s in probe.locator('#skin-select option').evaluate_all('(xs)=>xs.map(x=>x.value)') if s and s != '__load__']   # adaptive only
        probe.close()
        if a.quick:
            skins, cards = skins[:2], cards[:2]
        for skin in skins:
            context = browser.new_context(viewport={'width': 2000, 'height': 2000})
            page = context.new_page()
            errors, art_requests, vector_requests = [], [], []
            page.on('pageerror', lambda error: errors.append(str(error)))
            page.on('request', lambda r: '.art' in r.url and art_requests.append(r.url.rsplit('/', 1)[-1]))
            page.on('request', lambda r: r.url.split('?')[0].endswith('.vector') and
                    vector_requests.append(r.url.split('?')[0].rsplit('/', 1)[-1]))
            skin_name = model + '-' + (skin or 'stock')
            case = {'model': model, 'skin': skin or 'stock', 'cards': []}
            try:
                page.goto(a.url)
                page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
                open_model(page, model, skin)
                page.click('[data-tab="cards"]')
                assert page.locator('#card-art').count() == 0
                assert page.locator('#card-scan').count() == 0, 'the scanned-art setting is gone'
                page.evaluate('bundledLoad')
                page.wait_for_function('document.querySelectorAll("#library-list option").length > 0', timeout=120000)
                # Only the selected card's drawing is fetched (for its preview), never the whole pac's.
                page.wait_for_timeout(500)
                assert len(set(vector_requests)) <= 1, 'drawings fetched for unselected cards: ' + str(vector_requests[:3])
                for card_id in cards:
                    collection, card = card_record(card_id, model)
                    name = card_name(collection, card)
                    vector_requests.clear()
                    load_card(page, name)
                    state = wait_art(page)
                    band = page.evaluate('window.nonpareilTest.cardBand()')
                    labels = page.evaluate('selectedCard.labels.map(editableCardLabel)')
                    drawing = has_vector(collection, card)
                    entry = {'card': card_id, 'collection': collection['id'], 'has_drawing': drawing,
                             'band': band['geometry'][0]}
                    assert not art_requests, 'a scan was requested: ' + str(art_requests)
                    if drawing:
                        # The preview (on selection) and the band share one fetched file.
                        assert set(vector_requests) <= {card['file'] + '.vector'}, vector_requests
                        assert state['state'] == 'ready' and state['drawn'] and not state['text'], state
                        entry['drawn_cells'] = check_drawn(page, band)
                        assert band.get('drawn') is not None and not band['cells']   # The heading is the picture
                        entry['drawn_png'] = shot(page, f'{skin_name}-{card_id}-drawn')
                        # A click on the card: its labels as text; another click: the drawing again.
                        click_card(page, band)
                        assert page.evaluate('window.nonpareilTest.cardArt().text') is True
                        assert check_text(page, page.evaluate('window.nonpareilTest.cardBand()'), labels) == f'[{name}]'
                        entry['text_png'] = shot(page, f'{skin_name}-{card_id}-text')
                        click_card(page, band)
                        assert page.evaluate('window.nonpareilTest.cardArt().text') is False
                        assert check_drawn(page, page.evaluate('window.nonpareilTest.cardBand()')) == entry['drawn_cells']
                        entry['preview'] = check_preview(page, name)
                        if model == '65' and skin == 'adaptive' and card_id == 'STD08A':
                            check_preview_resize(page)
                    else:
                        # No drawing (a side with no .vector beside it): text, and a click does nothing.
                        assert not vector_requests and state['state'] == 'none', (vector_requests, state)
                        assert check_text(page, band, labels) == f'[{name}]'
                        click_card(page, band)
                        assert check_text(page, page.evaluate('window.nonpareilTest.cardBand()'), labels) == f'[{name}]'
                        entry['text_png'] = shot(page, f'{skin_name}-{card_id}-text-only')
                    case['cards'].append(entry)
                page.click('#library-eject')
                assert page.evaluate('window.nonpareilTest.cardArt()') is None
                # The fetched drawing lives only while its card is loaded.
                staged = page.evaluate('''(()=>{const FS=window.nonpareilTest.module().FS,out=[];
                  for(const d of FS.readdir('/card-libraries'))if(!d.startsWith('.'))
                    for(const f of FS.readdir('/card-libraries/'+d))if(f.endsWith('.vector'))out.push(d+'/'+f);
                  return out;})()''')
                # Only the selected card's drawing stays, for its preview.
                assert len(staged) <= 1, 'fetched drawings left in MEMFS: ' + str(staged[:3])
                assert not page.evaluate('window.nonpareilTest.cardBand()')
                assert not errors, errors
                case['passed'] = True
            except Exception as error:
                case.update(passed=False, error=str(error), traceback=traceback.format_exc())
                page.screenshot(path=str(a.output / (skin_name + '-failure.png')))
            finally:
                case['page_errors'] = errors
                context.close()
            results.append(case)
            print(json.dumps({'model': model, 'skin': case['skin'], 'passed': case['passed'],
                              'cards': [(c['card'], c['has_drawing']) for c in case['cards']],
                              **({'error': case['error']} if not case['passed'] else {})}), flush=True)

    # A legacy pictures-off preference and a ZIP-imported library carrying its drawing
    # (no network fetch: the drawing comes from the imported file).
    context = browser.new_context(viewport={'width': 2000, 'height': 2000})
    page = context.new_page()
    errors, vector_requests = [], []
    page.on('pageerror', lambda error: errors.append(str(error)))
    page.on('request', lambda r: r.url.split('?')[0].endswith('.vector') and vector_requests.append(r.url.split('?')[0]))
    case = {'model': '65', 'skin': '65-adaptive', 'zip_and_persistence': True}
    try:
        page.goto(a.url)
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
        page.evaluate("""localStorage.setItem('nonpareil.cardArt', '0')""")
        page.reload()
        page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
        open_model(page, '65', 'adaptive')
        page.click('[data-tab="cards"]')
        assert page.locator('#card-art').count() == 0
        collection, card = card_record('STD08A', '65')
        archive = library_zip(collection, card)
        with page.expect_file_chooser() as chooser:
            page.click('#library-import')
        chooser.value.set_files(str(archive))
        page.wait_for_function('document.querySelector("#card-out").textContent.includes("Library imported")', timeout=30000)
        # The bundled pacs are open too; the imported library
        # is the last one added, so its STD08A is the last match.
        load_card(page, card_name(collection, card), last=True)
        assert page.evaluate("activeCard.lib.source") != 'cards-hp65-standard'
        state = wait_art(page)
        assert state['state'] == 'ready' and state['drawn'] and not state['text'], state
        # The imported card's drawing comes from its ZIP. (The library's preview may
        # fetch a bundled card's drawing when that card is selected.)
        own = lambda: [u for u in vector_requests if u.endswith('/' + card['file'] + '.vector')]
        assert not own(), vector_requests
        for model in ('67', '65'):
            page.select_option('#model-select', model)
            page.wait_for_function('m => window.nonpareilTest.currentModel === m', arg=model)
        state = wait_art(page)
        assert page.evaluate("activeCard.lib.source") == archive.name
        assert state['drawn'] and not own(), (state, vector_requests)
        band = page.evaluate('window.nonpareilTest.cardBand()')
        case.update(drawn_cells=check_drawn(page, band), drawn_png=shot(page, '65-landscape-STD08A-zip-drawn'))
        assert not errors, errors
        case['passed'] = True
    except Exception as error:
        case.update(passed=False, error=str(error), traceback=traceback.format_exc())
        page.screenshot(path=str(a.output / 'zip-failure.png'))
    finally:
        case['page_errors'] = errors
        context.close()
    results.append(case)
    print(json.dumps({k: case.get(k) for k in ('zip_and_persistence', 'passed', 'error')}), flush=True)
    browser.close()

(a.output / 'results.json').write_text(json.dumps(results, indent=2))
passed = sum(c['passed'] for c in results)
print(f'{passed}/{len(results)} cases passed')
raise SystemExit(passed != len(results))
