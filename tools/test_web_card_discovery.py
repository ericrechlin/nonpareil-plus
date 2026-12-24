#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Packaged inventory discovery, including pinned Standard cards and error paths."""
import argparse,copy,json,urllib.request,io,zipfile
from pathlib import Path
from playwright.sync_api import sync_playwright
from test_web import button_center
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
p=argparse.ArgumentParser();p.add_argument('--url',default='http://127.0.0.1:8771');p.add_argument('--output',type=Path,default=Path('/tmp/np-web-card-discovery-evidence'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
with urllib.request.urlopen(a.url+'/models.json') as r:document=json.load(r)
inventory=document['card_pacs'];standard=next(c for c in inventory['collections'] if c['id']=='cards-hp67-97-standard')
assert len(standard['cards'])==29,'Use the pinned cea831e Standard fixture (15 programs, 29 sides).'

def new_page(browser,override=None,routes=()):
    context=browser.new_context(viewport={'width':1400,'height':1100});page=context.new_page();errors=[]
    page.on('pageerror',lambda e:errors.append(str(e)))
    if override is not None:
        page.route('**/models.json',lambda route:route.fulfill(json=override))
    # Card models open the bundled pacs as they load, so
    # fault injection must be in place before the page opens the model.
    for pattern,handler in routes:
        page.route(pattern,handler)
    page.goto(a.url);page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=60000)
    page.locator('#model-select').select_option('67');page.wait_for_function('window.nonpareilTest.currentModel==="67"');page.locator('#zoom').select_option('1');page.locator('#speed').select_option('16');page.locator('[data-tab="cards"]').click()
    # The library lists the current model's cards by default;
    # these checks count every discovered card.
    page.locator('#library-all-models').check()
    return context,page,errors

def add(page,success=True):
    page.evaluate('addBundledLibraries()')   # what opening a card model does (the reload button is gone)
    page.wait_for_function('(ok)=>document.querySelector("#card-out").textContent.includes(ok?"Bundled executable":"Library not added:")',arg=success,timeout=60000)

def physical(page,calc,button):
    x,y=button_center(a.url,calc,button,page);face=page.locator('#face');face.scroll_into_view_if_needed();w,h=face.evaluate('(e)=>[e.width,e.height]');box=face.bounding_box();page.evaluate("([x, y]) => { const p = document.getElementById('calc-pane'), b = p.getBoundingClientRect(); p.scrollBy(x - b.x - p.clientWidth / 2, y - b.y - p.clientHeight / 2); }",[box['x']+x*box['width']/w,box['y']+y*box['height']/h]);box=face.bounding_box()  # bring the key itself into view
    page.mouse.move(box['x']+x*box['width']/w,box['y']+y*box['height']/h);page.mouse.down();page.wait_for_timeout(100);page.mouse.up();page.wait_for_timeout(700)

with sync_playwright() as pw:
    exe=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1];browser=pw.chromium.launch(executable_path=str(exe))
    context,page,errors=new_page(browser);add(page)
    total=sum(len(c['cards']) for c in inventory['collections'])
    assert page.locator('#library-list option').count()==total
    assert total>=100
    page.locator('#library-pac').select_option('standard67');assert page.locator('#library-list option').count()==29
    page.locator('#library-search').fill('SD12A-2');page.locator('#library-list').select_option(page.locator('#library-list option').first.get_attribute('value'))
    identity=page.locator('#library-list').input_value()
    add(page);assert page.locator('#library-list').input_value()==identity
    for calc in ['67','97']:
        if calc=='97':
            page.locator('#model-select').select_option(calc);page.wait_for_function('window.nonpareilTest.currentModel==="97"');page.locator('[data-tab="cards"]').click()
        page.locator('#library-load').click();assert 'Loaded SD-12A-2' in page.locator('#card-out').inner_text()
        page.evaluate('document.activeElement.blur()')
        for key in '212':
            page.keyboard.down(key);page.wait_for_timeout(100);page.keyboard.up(key);page.wait_for_timeout(200)
        physical(page,calc,11)
        page.wait_for_function('document.querySelector("#display-text").textContent.includes("100.00")')
        page.screenshot(path=str(a.output/f'{calc}-standard-conversion.png'))
        print('PASS inventory-discovered Standard SD12A-2 on HP-'+calc+': 212 F -> 100.00 C',flush=True)
    page.locator('#library-pac').select_option('');page.locator('#library-search').fill('');assert page.locator('#library-list option').count()==total
    assert not errors,errors;context.close()
    print('PASS',total,'real card sides across',len(inventory['collections']),'collections; dedup and selection preserved',flush=True)
    cases=[]
    missing=copy.deepcopy(document);missing.pop('card_pacs');cases.append(('missing inventory',missing,'inventory is missing'))
    version=copy.deepcopy(document);version['card_pacs']['version']=2;cases.append(('unsupported version',version,'invalid bundled card inventory'))
    unsafe=copy.deepcopy(document);unsafe['card_pacs']['collections'][0]['id']='../escape';cases.append(('unsafe collection',unsafe,'Invalid or duplicate'))
    duplicate=copy.deepcopy(document);duplicate['card_pacs']['collections'].append(copy.deepcopy(duplicate['card_pacs']['collections'][0]));cases.append(('duplicate collection',duplicate,'Invalid or duplicate'))
    excessive=copy.deepcopy(document);excessive['card_pacs']['collections']=[copy.deepcopy(standard)];excessive['card_pacs']['collections'][0]['cards']*=20;cases.append(('over-limit card inventory',excessive,'Invalid or duplicate'))
    for name,model_doc,message in cases:
        context,page,errors=new_page(browser,model_doc);requests=[];page.on('request',lambda request:requests.append(request.url));add(page,False)
        assert message in page.locator('#card-out').inner_text()
        assert page.locator('#library-list option').count()==0
        assert not any('/cards/' in url for url in requests)
        assert page.evaluate('window.nonpareilTest.module()._npw_running()')==1
        assert not errors,errors;context.close();print('PASS',name,'rejected before asset fetch; calculator remains usable',flush=True)
    only_standard=copy.deepcopy(document);only_standard['card_pacs']['collections']=[copy.deepcopy(standard)]
    context,page,errors=new_page(browser,only_standard,[('**/cards/cards-hp67-97-standard/SD-12A-2.xml*',lambda route:route.fulfill(status=404,body='missing'))])
    add(page,False);assert page.locator('#library-list option').count()==0;assert 'HTTP 404' in page.locator('#card-out').inner_text();context.close()
    print('PASS missing referenced card bytes reject the collection without partial publication',flush=True)
    mismatched=copy.deepcopy(only_standard);mismatched['card_pacs']['collections'][0]['cards'][0]['id']='WRONG-ID'
    context,page,errors=new_page(browser,mismatched);add(page,False)
    assert 'does not match the packaged inventory' in page.locator('#card-out').inner_text()
    assert page.locator('#library-list option').count()==0;context.close()
    print('PASS native manifest metadata must match packaged inventory',flush=True)
    # Adding a genuinely new bundled collection must keep the selection in
    # an already imported library, including through list rebuilds.
    archived=next(c for c in inventory['collections'] if c['id']=='cards-hp65-ee1')
    bundle=io.BytesIO()
    with zipfile.ZipFile(bundle,'w') as z:
        for name in ['manifest.xml']+list(dict.fromkeys(c['file'] for c in archived['cards'])):
            with urllib.request.urlopen(a.url+'/cards/'+archived['id']+'/'+name) as response:z.writestr(name,response.read())
    context,page,errors=new_page(browser,only_standard)
    with page.expect_file_chooser() as chooser:page.locator('#library-import').click()
    chooser.value.set_files({'name':'prior.zip','mimeType':'application/zip','buffer':bundle.getvalue()})
    page.wait_for_function('document.querySelector("#card-out").textContent==="Library imported."')
    identity=page.locator('#library-list').input_value()
    add(page);assert page.locator('#library-list option').count()==len(standard['cards'])+len(archived['cards'])
    assert page.locator('#library-list').input_value()==identity
    assert not errors,errors;context.close()
    print('PASS newly discovered collection rebuild preserves the selection in the imported library',flush=True)
    # Bundled pacs load automatically when a card model opens
    # and do not depend on the calculator, so a model change during the
    # fetch no longer discards them: the delayed collection is installed
    # once, the calculator switch completes, and the list follows the model.
    context,page,errors=new_page(browser,{**only_standard,'card_pacs':{**only_standard['card_pacs'],'collections':[]}})
    page.unroute('**/models.json');page.route('**/models.json',lambda route:route.fulfill(json=only_standard))
    page.evaluate('loadManifest()')
    def delayed_manifest(route):
        page.locator('#model-select').select_option('35')
        page.wait_for_function('window.nonpareilTest.currentModel==="35"')
        route.continue_()
    page.route('**/cards/cards-hp67-97-standard/manifest.xml*',delayed_manifest)
    page.evaluate('addBundledLibraries()')
    page.wait_for_function('document.querySelector("#card-out").textContent.includes("Bundled executable cards added")',timeout=60000)
    assert page.evaluate('window.nonpareilTest.currentModel')=='35'
    assert page.locator('#library-list option').count()==29
    assert page.evaluate('cardLibraries.length')==1
    assert not errors,errors;context.close()
    print('PASS model change during bundled fetch completes both, with one copy of the collection',flush=True)
    # A future collection ID needs no frontend code change: serve identical
    # pinned Standard bytes under an arbitrary new runtime collection path.
    renamed=copy.deepcopy(only_standard);renamed['card_pacs']['collections'][0]['id']='future-collection'
    context,page,errors=new_page(browser,renamed)
    def future(route):
        suffix=route.request.url.split('/cards/future-collection/',1)[1]
        response=route.fetch(url=a.url+'/cards/cards-hp67-97-standard/'+suffix)
        route.fulfill(response=response)
    page.route('**/cards/future-collection/**',future);add(page)
    assert page.locator('#library-list option').count()==29
    assert not errors,errors;context.close()
    print('PASS arbitrary inventory collection ID discovers identical pinned assets without hardcoding',flush=True)
    (a.output/'result.json').write_text(json.dumps({'real_sides':total,'standard_sides':29,'fixture_commit':'cea831e','passed':True},indent=2))
    browser.close()
