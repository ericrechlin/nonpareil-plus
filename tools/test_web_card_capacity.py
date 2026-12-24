#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Real WASM/DOM/IndexedDB capacity; duplicated unchanged card bytes are metadata fixtures."""
import argparse,base64,copy,hashlib,io,json,zipfile,xml.etree.ElementTree as ET
from pathlib import Path
from playwright.sync_api import sync_playwright
from test_web import button_center
ROOT=Path(__file__).resolve().parents[1]
import re
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
COLLECTIONS=int(re.search(r'^#define NP_CARD_CATALOG_COLLECTIONS (\d+)$',(ROOT/'native/card_catalog_limits.h').read_text(),re.M).group(1))
p=argparse.ArgumentParser();p.add_argument('--url',default='http://127.0.0.1:8876');p.add_argument('--output',type=Path,default=Path('/tmp/np-card-capacity-browser'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
manifests=list((ROOT/'pacs').glob('*/manifest.xml'));expected_count=sum(len(ET.parse(p).getroot().findall('card')) for p in manifests);expected_collections=len(manifests)
results=[]
def record(name,**evidence):
    results.append({'check':name,**evidence});(a.output/'results.json').write_text(json.dumps(results,indent=2));print('PASS',name,flush=True)
def upload(page,blob):
    page.evaluate("cardMessage('Waiting for import')")
    with page.expect_file_chooser() as chosen:page.locator('#library-import').click()
    chosen.value.set_files({'name':'capacity.zip','mimeType':'application/zip','buffer':blob})
    page.wait_for_function("/Library imported|Import rejected/.test(document.querySelector('#card-out').textContent)")
def bundle(count):
    source=ROOT/'pacs/cards-hp65-standard';doc=ET.parse(source/'manifest.xml').getroot();sample=next(c for c in doc.findall('card') if c.findtext('id')=='STD08A');payload=(source/sample.findtext('file')).read_bytes()
    library=ET.Element('library',{'version':'1'});library.extend(copy.deepcopy(doc.findall('pac')))
    z=io.BytesIO()
    with zipfile.ZipFile(z,'w',compression=zipfile.ZIP_DEFLATED) as archive:
        for i in range(count):
            card=copy.deepcopy(sample);card.find('id').text=f'META{i:03}';card.find('file').text=f'META{i:03}.prog';library.append(card);archive.writestr(card.findtext('file'),payload)
        archive.writestr('manifest.xml',ET.tostring(library))
    return z.getvalue(),hashlib.sha256(payload).hexdigest()
def state(page):
    return page.evaluate("""() => ({libraries:cardLibraries.length,cards:allCards().length,
      handles:cardLibraries.map(l=>l.handle),checksums:cardLibraries.map(l=>crc32(new TextEncoder().encode(l.files.map(n=>n+':'+crc32(M.FS.readFile(l.dir+'/'+n))).join(';')))),nativeLabels:selectedCard?Array.from({length:5},(_,i)=>text('library_field',selectedCard.lib.handle,selectedCard.index,6+i)):[],sizes:cardLibraries.map(l=>stagedLibraryBytes(l)),
      dirs:M.FS.readdir('/card-libraries'),
      selected:selectedCard&&cardIdentity(selectedCard)})""")
def click(page,key):
    x,y=button_center(a.url,'65',key,page);face=page.locator('#face');face.scroll_into_view_if_needed();w,h=face.evaluate('(e)=>[e.width,e.height]');box=face.bounding_box();page.evaluate("([x, y]) => { const p = document.getElementById('calc-pane'), b = p.getBoundingClientRect(); p.scrollBy(x - b.x - p.clientWidth / 2, y - b.y - p.clientHeight / 2); }",[box['x']+x*box['width']/w,box['y']+y*box['height']/h]);box=face.bounding_box();page.mouse.move(box['x']+x*box['width']/w,box['y']+y*box['height']/h);page.mouse.down();page.wait_for_timeout(100);page.mouse.up();page.wait_for_timeout(1000)
with sync_playwright() as pw:
    exe=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
    browser=pw.chromium.launch(executable_path=str(exe));context=browser.new_context(viewport={'width':1400,'height':1100});page=context.new_page();errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
    page.goto(a.url);page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=60000)
    assert page.evaluate('Array.from({length:7},(_,i)=>M._npw_library_limit(i))')==[512,COLLECTIONS,8192,16777216,134217728,1048576,1024]
    record('Actual WASM exports authoritative limits and error function',errorExport=page.evaluate('typeof M._npw_library_error'))
    page.locator('#model-select').select_option('65');page.wait_for_function('currentModel==="65"');page.locator('#zoom').select_option('1');page.locator('[data-tab="cards"]').click()
    page.locator('#library-all-models').check()  # count every card, not only the HP-65's
    page.evaluate('addBundledLibraries()');page.wait_for_function("/Bundled executable|Library not added/.test($('card-out').textContent)",timeout=60000);assert 'Bundled executable' in page.locator('#card-out').inner_text(),page.locator('#card-out').inner_text()
    assert page.locator('#library-list option').count()==expected_count
    sources=page.evaluate('cardLibraries.map(l=>l.source)');assert len(sources)==expected_collections and any('stat' in s for s in sources)
    record('All real packaged collections including Statistics visible',collections=sources,cards=expected_count)
    page.locator('#library-search').fill('STD08A');page.locator('#library-list').select_option(page.locator('#library-list option').first.get_attribute('value'));page.locator('#library-load').click();assert 'Loaded STD 08A' in page.locator('#card-out').inner_text()
    for key in [84,73,72,73,13,11]:click(page,key)
    page.wait_for_function("$('display-text').textContent.includes('373.15')",timeout=20000)
    record('Existing real STD08A numeric regression',input='212 F -> Kelvin',display=page.locator('#display-text').inner_text())
    page.locator('#library-search').fill('');before=state(page)
    blob,payload_hash=bundle(513);upload(page,blob);assert '512' in page.locator('#card-out').inner_text();assert state(page)==before
    record('513-card library rejected without losing prior handles/files',status=page.locator('#card-out').inner_text())
    blob,_=bundle(512);upload(page,blob);assert 'Library imported.'==page.locator('#card-out').inner_text();assert page.locator('#library-list option').count()==expected_count+512
    record('Real ZIP import with 513 entries accepts 512 metadata cards; aggregate exceeds 512',cards=expected_count+512,unchangedSTD08Asha256=payload_hash)
    page.evaluate('cardStoreQueue');page.reload();page.wait_for_function('(n)=>allCards().length===n',arg=expected_count+512,timeout=60000);page.locator('[data-tab="cards"]').click();page.locator('#library-all-models').check();assert page.locator('#library-list option').count()==expected_count+512
    record('Real IndexedDB reload restores all collections and cards',state=state(page))
    # Inject an over-capacity saved snapshot through real IndexedDB. Restore
    # must report the exact limit, preserve the DB value and the current UI.
    before=state(page)
    page.evaluate("""async()=>{const db=await cardDatabase();await new Promise((resolve,reject)=>{const tx=db.transaction('libraries','readwrite');tx.objectStore('libraries').put(Array.from({length:"""+str(COLLECTIONS+1)+"""},()=>({source:'overflow',files:exportLibrary(cardLibraries[0])})),'snapshot');tx.oncomplete=resolve;tx.onerror=()=>reject(tx.error);});db.close();await restoreCardLibraries();}""")
    assert state(page)==before;assert f'{COLLECTIONS} collections' in page.locator('#card-out').inner_text()
    saved=page.evaluate("""async()=>{const db=await cardDatabase();try{return await new Promise(r=>{const q=db.transaction('libraries').objectStore('libraries').get('snapshot');q.onsuccess=()=>r(q.result.length);});}finally{db.close();}}""");assert saved==COLLECTIONS+1
    record('Real IndexedDB over-capacity restore leaves live state and saved snapshot intact',status=page.locator('#card-out').inner_text(),savedCollections=saved)
    # A late invalid member rolls back earlier members of the same restore,
    # using actual native manifests, WASM files and a real IndexedDB snapshot.
    before=state(page)
    invalid,_=bundle(513)
    page.evaluate("""async encoded=>{const raw=Uint8Array.from(atob(encoded),c=>c.charCodeAt(0));
      const files=await zipExtract(raw,cardLimits().files,cardLimits().bytes,cardLimits().fileBytes);
      const snapshot=[{source:'valid',files:exportLibrary(cardLibraries[0])},{source:'invalid',files}];
      const db=await cardDatabase();await new Promise((resolve,reject)=>{const tx=db.transaction('libraries','readwrite');tx.objectStore('libraries').put(snapshot,'snapshot');tx.oncomplete=resolve;tx.onerror=()=>reject(tx.error);});db.close();await restoreCardLibraries();}""",base64.b64encode(invalid).decode())
    assert state(page)==before;assert '512' in page.locator('#card-out').inner_text()
    record('Real IndexedDB late-invalid-member rollback preserves existing state',status=page.locator('#card-out').inner_text())
    before=state(page)
    outcome=page.evaluate("""()=>{const refresh=refreshLibrary;try{
      refreshLibrary=()=>{selectedCard=cardLibraries.at(-1).cards[0];$('library-list').replaceChildren();throw Error('Injected refresh failure');};
      try{installLibrary(exportLibrary(cardLibraries[0]),'refresh-failure');return 'unexpected success';}catch(e){return e.message;}
    }finally{refreshLibrary=refresh;}}""")
    assert outcome=='Injected refresh failure';assert state(page)==before
    record('Real WASM import thrown-refresh rollback preserves handles/files/native labels',status=outcome)
    # Cleanup is confined to this disposable browser context.
    assert not errors,errors;context.close();browser.close()
