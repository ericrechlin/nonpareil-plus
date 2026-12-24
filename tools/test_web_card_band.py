#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Real-WASM card-band geometry, glyph containment and default restoration.

Uses real archived cards. Edited labels are presentation fixtures, not new
program claims. The default art or text fallback is recorded, then drawn
cards are clicked to verify the text band.
"""
import argparse
import hashlib
import json
import re
import traceback
from pathlib import Path
from urllib.request import urlopen

from playwright.sync_api import sync_playwright
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--url', required=True)
p.add_argument('--output', type=Path, required=True)
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)
results = []


def faces(model):
    """The model's adaptive faces in KML order: [(size, control rectangles)]. An adaptive
    KML has no button lines: the controls are the face's key, switch and
    display lines. One skin holds both orientations since 0.16."""
    folder = a.url + '/faceplates/' + model + '-adaptive/'
    kml = urlopen(folder + model + '.kml').read().decode('latin1')
    out = []
    for name in re.findall(r'face\s+"([^"]+)"', kml):
        text = urlopen(folder + name).read().decode('utf-8')
        size = tuple(map(int, re.search(r'^size\s+(\d+)\s+(\d+)', text, re.M).groups()))
        rectangles = [[*map(lambda v: int(float(v)), m.groups())] for m in re.finditer(
            r'^(?:key\s+-?\d+|switch\s+\d+|display)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)\s+([\d.]+)', text, re.M)]
        assert len(rectangles) > 30
        out.append((size, rectangles))
    assert out, 'no face'
    return out


def show(page, face):
    """The face at its design size (what the stock skins' 1:1 pixels were)."""
    (w, h), _ = face
    page.evaluate('([w, h]) => window.nonpareilTest.setFaceSize(w, h)', [w, h])
    page.wait_for_function('([w, h]) => {const c = document.getElementById("face"); return c.width === w && c.height === h;}',
                           arg=[w, h], timeout=10000)
    page.wait_for_timeout(300)


def overlap(a, b):
    return a[0] < b[0]+b[2] and b[0] < a[0]+a[2] and a[1] < b[1]+b[3] and b[1] < a[1]+a[3]


def face_bounds(page):
    return page.locator('#face').evaluate('(e)=>{const r=e.getBoundingClientRect();return {x:r.x+scrollX,y:r.y+scrollY,width:r.width,height:r.height};}')


def band_pixels(page, band):
    return bytes(page.locator('#face').evaluate('(e,r)=>Array.from(e.getContext("2d").getImageData(...r).data)', band))


def show_card_text(page):
    page.wait_for_function('window.nonpareilTest.cardBand()?.geometry && '
                           'window.nonpareilTest.cardArt()?.state !== "loading"')
    band = page.evaluate('window.nonpareilTest.cardBand()')
    if band['originalArt']:
        face = page.locator('#face')
        point = face.evaluate("""(e, [x, y, w, h]) => ({
            x: (x + w/2) * e.clientWidth / e.width,
            y: (y + h/2) * e.clientHeight / e.height
        })""", band['geometry'][0])
        face.click(position=point)
    page.wait_for_function('window.nonpareilTest.cardBand()?.cells.length === 7')


# Independent browser measurement, not a comparison against the fitter's own
# returned ink boxes. Check advance, actual ink and every allocated line box.
MEASURE = r'''()=>{
  const result=window.nonpareilTest.cardBand();
  if (!result || !result.geometry || result.cells.length!==7) throw Error('No complete band');
  const ctx=document.createElement('canvas').getContext('2d'), runs=[];
  const inside=(r,b)=>r[0]>=b[0]-1e-5&&r[1]>=b[1]-1e-5&&r[0]+r[2]<=b[0]+b[2]+1e-5&&r[1]+r[3]<=b[1]+b[3]+1e-5;
  for(let i=0;i<result.cells.length;i++){
    const cell=result.cells[i], outer=result.geometry[i<2?1:i];
    ctx.font=`${cell.font}px Arial, sans-serif`;ctx.textAlign='left';ctx.textBaseline='alphabetic';
    for(const run of cell.runs){
      const m=ctx.measureText(run.text), ink=[run.x-m.actualBoundingBoxLeft,run.baseline-m.actualBoundingBoxAscent,m.actualBoundingBoxLeft+m.actualBoundingBoxRight,m.actualBoundingBoxAscent+m.actualBoundingBoxDescent];
      if(!inside(ink,outer)||!inside(ink,run.box)||!inside(run.box,outer)||run.x<outer[0]-1e-5||run.x+m.width>outer[0]+outer[2]+1e-5)
        throw Error(JSON.stringify({cell:i,run,ink,outer,advance:m.width}));
      runs.push({cell:i,text:run.text,font:cell.font,ink,box:run.box,advance:m.width});
    }
  }
  return {geometry:result.geometry,cells:result.cells,runs,originalArt:result.originalArt};
}'''

with sync_playwright() as pw:
    exe = sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
    browser = pw.chromium.launch(executable_path=str(exe))
    for model in ['65', '67', '97']:
        for alternate in [False, True]:
            if alternate and len(faces(model)) < 2:
                continue                  # the desk-top 97 has one face
            context = browser.new_context(viewport={'width':2400, 'height':2100})
            page = context.new_page()
            errors = []
            page.on('pageerror', lambda error: errors.append(str(error)))
            case = {'model':model, 'alternate':alternate, 'browser':browser.version}
            try:
                page.goto(a.url)
                page.wait_for_function('window.nonpareilTest && window.nonpareilTest.currentModel', timeout=60000)
                page.select_option('#model-select', model)
                page.wait_for_function('(m)=>window.nonpareilTest.currentModel===m', arg=model)
                page.select_option('#zoom', '1')
                both = faces(model)
                mine = both[1 if alternate else 0]
                other_face = both[0 if alternate else -1]
                skin = 'second-face' if alternate else 'first-face'
                show(page, mine)
                case['skin'] = skin
                page.wait_for_timeout(500)
                page.click('#pause')
                geometry = page.evaluate('JSON.parse(text("card_band_geometry"))')
                assert geometry
                band = geometry[0]
                key_rects = mine[1]
                assert not any(overlap(band, key) for key in key_rects)
                assert not page.evaluate('window.nonpareilTest.cardBand()')
                before = band_pixels(page, band)
                page.click('[data-tab="cards"]')   # the panel narrows the calculator: measure with it open
                page.wait_for_timeout(300)
                size = face_bounds(page)
                dimensions = page.locator('#face').evaluate('(e)=>[e.width,e.height]')
                page.evaluate('bundledLoad')
                card = 'STD08A' if model=='65' else 'BD19A'
                printed = 'STD 08A' if model=='65' else 'BD1-19A'  # its <name>
                page.fill('#library-search', card)
                page.select_option('#library-list', page.locator('#library-list option').first.get_attribute('value'))
                page.click('#library-load')
                assert 'Loaded '+printed in page.locator('#card-out').inner_text()
                page.wait_for_function('(()=>{const s=window.nonpareilTest.cardArt();return s&&s.state!=="loading";})()', timeout=30000)
                default_art = page.evaluate('window.nonpareilTest.cardBand().originalArt')
                page.locator('#face').screenshot(path=str(a.output/((model+'-'+skin)+'-default.png')))
                show_card_text(page)
                fitted = page.evaluate(MEASURE)
                assert ''.join(x['text'] for x in fitted['cells'][1]['runs']) == '['+printed+']'
                assert not fitted['cells'][1]['ellipsized'] and fitted['originalArt'] is False
                after = band_pixels(page, band)
                assert before != after
                colors = set(zip(after[::4], after[1::4], after[2::4]))
                assert (36, 36, 35) in colors and (255, 255, 255) in colors, 'card stock and white glyphs required'
                # The 67/97 text band puts the shifted function on top in gold.
                assert ((208, 191, 27) in colors) == (model != '65'), 'incorrect gold ink in the text band'
                assert face_bounds(page) == size
                assert page.locator('#face').evaluate('(e)=>[e.width,e.height]') == dimensions
                assert page.locator('#card-label-strip').bounding_box()['height'] == 1
                name = model + '-' + skin
                page.screenshot(path=str(a.output/(name+'-real.png')))
                # Include narrow 97 cells, explicit lines, descenders, wide glyphs,
                # UTF-8, blanks, and near-limit ASCII without changing card bytes.
                # Label card… allows three lines on the HP-65 and two on the 67/97.
                labels = ['Temperature conversion from Fahrenheit', 'gjpq\nLine 2' + ('\nLine 3' if model=='65' else ''), '温度 °C → K', '', 'WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW']
                page.click('#card-label')   # Label card… (the library's label boxes are gone)
                for i, label in enumerate(labels):
                    page.locator('#card-lettering textarea').nth(i).fill(label)
                page.click('#lettering-save')
                assert page.locator('#lettering-error').inner_text() == ''
                # Applying labels rebuilds the card from its new lettering.
                show_card_text(page)
                stress = page.evaluate(MEASURE)
                assert stress['cells'][5]['runs']==[]
                assert any('温' in run['text'] for run in stress['cells'][4]['runs']), 'UTF-8 serialization corrupted'
                assert face_bounds(page) == size
                page.screenshot(path=str(a.output/(name+'-stress.png')))
                # Recompute through the shared fitter while a card stays active,
                # then return to the original orientation without losing labels.
                show(page, other_face)       # the window's other shape: the other face
                switched = page.evaluate(MEASURE)
                assert ''.join(x['text'] for x in switched['cells'][1]['runs']) == '['+printed+']'
                show(page, mine)
                assert page.evaluate(MEASURE)['geometry'] == geometry
                # Eject clears only the presentation: CPU/RAM register rows and
                # calculator program contents must remain unchanged while paused.
                registers = page.evaluate('JSON.parse(text("register_snapshot")).rows')
                page.click('#library-eject')
                assert page.evaluate('JSON.parse(text("register_snapshot")).rows') == registers
                assert not page.evaluate('window.nonpareilTest.cardBand()')
                restored = band_pixels(page, band)
                assert restored == before, 'default skin band not restored byte-for-byte'
                assert face_bounds(page) == size
                assert page.locator('#library-eject').is_disabled()
                page.screenshot(path=str(a.output/(name+'-ejected.png')))
                assert not errors, errors
                case.update(passed=True, default_original_art=default_art, controls=len(key_rects), dimensions=dimensions,
                            canvas_bounds=size, real=fitted, stress=stress, active_skin_switch=True, eject_registers_unchanged=True,
                            defaults_sha256=hashlib.sha256(before).hexdigest(),
                            loaded_sha256=hashlib.sha256(after).hexdigest(),
                            restored_sha256=hashlib.sha256(restored).hexdigest(), page_errors=errors)
            except Exception as error:
                case.update(passed=False, error=str(error), traceback=traceback.format_exc(), page_errors=errors)
                page.screenshot(path=str(a.output/(model+('-second-face' if alternate else '-first-face')+'-failure.png')))
            finally:
                context.close()
            results.append(case)
            (a.output/'results.json').write_text(json.dumps(results, indent=2))
            print(json.dumps({k:v for k,v in case.items() if k not in ['real','stress']}), flush=True)
    browser.close()
raise SystemExit(any(not case['passed'] for case in results))
