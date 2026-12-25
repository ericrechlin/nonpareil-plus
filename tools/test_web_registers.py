#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Live real-WASM register editor: trusted controls, exact words and stale IDs."""
import argparse, json, re
from pathlib import Path
from playwright.sync_api import sync_playwright
from test_web import button_center, JS_HELPERS
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
p=argparse.ArgumentParser();p.add_argument('--url',default='http://127.0.0.1:8771');p.add_argument('--models',default='41cv,15c,35,25,31e,01,10');p.add_argument('--output',type=Path,default=Path('/tmp/np-web-register-evidence'));a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
SNAP='JSON.parse(window.__np.text("register_snapshot"))'
def snapshot(page):return page.evaluate(SNAP)
def running(page):return page.evaluate('window.__np.M()._npw_running()')
def row_ui(page,row):return page.locator(f'#register-rows tr[data-row="{row["id"]}"]')
def edit(page,row,value):
    element=row_ui(page,row);element.locator('input').fill(value);element.locator('button').click()
def write(page,token,row,value):
    return page.evaluate('([t,r,v])=>window.__np.withPath(t,tp=>window.__np.withPath(v,vp=>window.__np.M()._npw_register_write(tp,r,vp)))',[token,row,value])
def key(page,key):
    page.evaluate('document.activeElement.blur()');page.keyboard.down(key);page.wait_for_timeout(110);page.keyboard.up(key);page.wait_for_timeout(230)
def model(page,name):
    page.locator('#register-filter').fill('')
    page.locator('#model-select').select_option(name)
    try:page.wait_for_function('(m)=>window.nonpareilTest.currentModel===m',arg=name)
    except Exception:
        print('MODEL FAILURE',name,page.evaluate('window.nonpareilTest.currentModel'),page.locator('#status').inner_text(),page.locator('#register-status').inner_text(),page.locator('#register-draft-dialog').is_visible(),flush=True)
        raise
    page.wait_for_timeout(800)
    page.locator('[data-tab="debugger"]').click()
def click_key(page,calc,button):
    x,y=button_center(a.url,calc,button,page);face=page.locator('#face');face.scroll_into_view_if_needed();box=face.bounding_box();w,h=face.evaluate('(e)=>[e.width,e.height]')
    page.evaluate("([x, y]) => { const p = document.getElementById('calc-pane'), b = p.getBoundingClientRect(); p.scrollBy(x - b.x - p.clientWidth / 2, y - b.y - p.clientHeight / 2); }",[box['x']+x*box['width']/w,box['y']+y*box['height']/h]);box=face.bounding_box()
    page.mouse.move(box['x']+x*box['width']/w,box['y']+y*box['height']/h);page.mouse.down();page.wait_for_timeout(110);page.mouse.up();page.wait_for_timeout(350)
def upload(page,data):
    with page.expect_file_chooser() as picker:
        page.locator('#state-restore').click()
        if page.locator('#open-state-file').is_visible():page.locator('#open-state-file').click()   # the list of backups
    picker.value.set_files({'name':'registers.nst','mimeType':'application/xml','buffer':data})

with sync_playwright() as pw:
    exe=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
    browser=pw.chromium.launch(executable_path=str(exe));context=browser.new_context(viewport={'width':1600,'height':1100},permissions=['clipboard-read','clipboard-write']);page=context.new_page();errors=[]
    page.on('pageerror',lambda e:errors.append(str(e)));page.goto(a.url);page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=60000);page.evaluate(JS_HELPERS);page.locator('#zoom').select_option('1')
    page.locator('[data-tab="debugger"]').click()  # the tool panel starts collapsed
    evidence=[]
    page.get_by_role("button",name="Full register editor").click()
    for calc in a.models.split(','):
        model(page,calc);s=snapshot(page);assert running(page)==1
        if calc in ['01','10']:
            assert s['rows'][0]['label']=='Display (algebraic; no RPN stack)'
            assert not any(r['label'] in ['T','Z','Y','X','Last X'] for r in s['rows'])
            row=next(r for r in s['rows'] if (': m[0]' if calc=='01' else ': t[0]') in r['label'])
        else:
            assert [r['label'] for r in s['rows'][:3]]==['T','Z','Y']
            assert s['rows'][3]['label'].startswith('X')
            if any(r['label']=='Last X' for r in s['rows']):assert s['rows'][4]['gap']
            row=s['rows'][0]
        assert any('(return)' in r['label'] for r in s['rows'])
        original=row['value'];value='1' if int(original,16)!=1 else '2'
        edit(page,row,value);assert 'Register written' in page.locator('#register-status').inner_text();assert running(page)==1
        field=row_ui(page,row).locator('input');field.fill('123');page.wait_for_timeout(900);assert field.input_value()=='123'
        # The live column never substitutes the pending text for actual state.
        current=snapshot(page)['rows'][row['id']]['value']
        assert row_ui(page,row).locator('output').inner_text()==current
        page.locator('#register-filter').fill(row['label']);assert field.input_value()=='123'
        page.locator('#register-copy').click();copied=page.evaluate('navigator.clipboard.readText()')
        assert row['label']+' = '+current in copied
        assert s['rows'][-1]['label']+' = ' in copied
        page.locator('#register-discard').click()
        page.locator('#pause').click();assert running(page)==0
        edit(page,row,'1');assert snapshot(page)['rows'][row['id']]['value'].lstrip('0')=='1';assert running(page)==0
        token=snapshot(page)['generation'];before=snapshot(page)
        for invalid in ['-1',' 1','0x','xyz','10000000000000000',format(1<<row['bits'],'x')]:
            edit(page,row,invalid)
            assert 'Write rejected' in page.locator('#register-status').inner_text()
            assert snapshot(page)['rows']==before['rows']
        page.locator('#register-discard').click()
        assert write(page,token,-1,'0')==0 and write(page,token,len(before['rows']),'0')==0
        for ro in [r for r in before['rows'] if not r['editable']]:
            assert row_ui(page,ro).locator('input').get_attribute('readonly') is not None
            assert write(page,token,ro['id'],'0')==0
        constrained=next((r for r in before['rows'] if re.search(r': p\[0\]$',r['label'])),None)
        if constrained and calc in ['41cv','15c','25','01']:
            # In-width but invalid CPU pointer: existing shared validator must reject it.
            assert write(page,token,constrained['id'],'f')==0
        # Persist an actually edited CPU/RAM value through the real state UI.
        page.locator('[data-tab="stack"]').click()
        with page.expect_download() as per_model_saved:page.locator('#state-save').click()
        per_model_state=per_model_saved.value.path().read_bytes()
        page.locator('[data-tab="debugger"]').click();edit(page,row,'2')
        state_token=snapshot(page)['generation']
        page.locator('[data-tab="stack"]').click();upload(page,per_model_state)
        page.wait_for_function('(t)=>JSON.parse(window.__np.text("register_snapshot")).generation!==t',arg=state_token)
        assert snapshot(page)['rows'][row['id']]['value'].lstrip('0')=='1'
        assert running(page)==0
        page.locator('[data-tab="debugger"]').click()
        edit(page,row,original)
        page.locator('#pause').click();page.locator('#register-filter').fill('')
        if calc=='15c' and not page.locator('#display-text').inner_text().strip():click_key(page,calc,41)
        if calc=='01':sequence=['c','7','*','6','='];expected=r'42\.?\s*$'
        elif calc=='10':sequence=['c','2','+','3','+'];expected=r'5A?\.00'
        else:sequence=['Backspace','0','Backspace','2','Enter','3','+'];expected=r'5\.'
        for k in sequence:key(page,k)
        page.wait_for_function('(pattern)=>new RegExp(pattern).test(document.querySelector("#display-text").textContent)',arg=expected,timeout=10000)
        assert running(page)==1
        page.screenshot(path=str(a.output/f'{calc}-live.png'))
        evidence.append({'model':calc,'rows':len(s['rows']),'arithmetic':page.locator('#display-text').inner_text()})
        print('PASS',calc,'live edits, focused drafts, validation, readonly, Copy, state roundtrip, arithmetic',flush=True)
    # Values above 2^53 remain exact through typing, native write, display and state files.
    model(page,'01');page.locator('#pause').click();s=snapshot(page)
    row=next(r for r in s['rows'] if ': frozen_start_us[0]' in r['label'])
    edit(page,row,'0020000000000001');assert snapshot(page)['rows'][row['id']]['value']=='0020000000000001'
    page.locator('[data-tab="stack"]').click()
    with page.expect_download() as saved:page.locator('#state-save').click()
    state=saved.value.path().read_bytes();oldtoken=snapshot(page)['generation']
    page.locator('[data-tab="debugger"]').click();edit(page,row,'0')
    page.locator('[data-tab="stack"]').click();upload(page,state)
    page.wait_for_function('(t)=>JSON.parse(window.__np.text("register_snapshot")).generation!==t',arg=oldtoken)
    assert snapshot(page)['rows'][row['id']]['value']=='0020000000000001'
    assert write(page,oldtoken,row['id'],'0')==0
    assert snapshot(page)['rows'][row['id']]['value']=='0020000000000001'
    print('PASS exact 64-bit word above 2^53 survives state export/import; pre-restore handle rejected',flush=True)
    page.locator('[data-tab="debugger"]').click();page.wait_for_timeout(600)
    field=row_ui(page,row).locator('input');field.fill('123')
    page.locator('#model-select').select_option('35');page.locator('#register-draft-cancel').click()
    assert page.evaluate('window.nonpareilTest.currentModel')=='01';assert field.input_value()=='123'
    page.locator('#model-select').select_option('35');page.locator('#register-draft-apply').click()
    page.wait_for_function('window.nonpareilTest.currentModel==="35"')
    assert write(page,oldtoken,row['id'],'0')==0
    model(page,'01');assert snapshot(page)['rows'][row['id']]['value'].lstrip('0')=='123'
    row_ui(page,row).locator('input').fill('456')
    page.locator('#model-select').select_option('41cv');page.locator('#register-draft-discard').click()
    page.wait_for_function('window.nonpareilTest.currentModel==="41cv"');page.wait_for_timeout(600)
    print('PASS Apply/Discard/Cancel model changes and edited state continuity',flush=True)
    # Validate every pending input before applying any during a transition.
    page.locator('#pause').click();s=snapshot(page)
    row_ui(page,s['rows'][0]).locator('input').fill('123')
    row_ui(page,s['rows'][1]).locator('input').fill('-1')
    page.locator('#model-select').select_option('35');page.locator('#register-draft-apply').click()
    assert page.locator('#register-draft-dialog').is_visible()
    assert snapshot(page)['rows']==s['rows']
    page.locator('#register-draft-cancel').click();page.locator('#register-discard').click()
    page.locator('#pause').click()
    print('PASS multi-field transition preflight rejects invalid input without partial writes',flush=True)
    # Module topology invalidates old tokens even when the calculator identity stays 41CV.
    page.locator('#pause').click();s=snapshot(page);token=s['generation'];row=s['rows'][0]
    row_ui(page,row).locator('input').fill('123')
    page.locator('[data-tab="stack"]').click();page.locator('#module-select').select_option('82143a.mod');page.locator('#module-load').click()
    page.locator('#register-draft-cancel').click();assert snapshot(page)['generation']==token
    page.locator('#module-load').click();page.locator('#register-draft-discard').click()
    page.wait_for_function('(t)=>JSON.parse(window.__np.text("register_snapshot")).generation!==t',arg=token)
    after=snapshot(page);assert len(after['rows'])>len(s['rows']);assert write(page,token,0,'1')==0
    assert snapshot(page)['rows']==after['rows']
    print('PASS module-change draft decision, metadata rebuild and stale-token rejection',flush=True)
    page.locator('[data-tab="debugger"]').click();page.wait_for_timeout(600)
    fresh=snapshot(page);field=row_ui(page,fresh['rows'][0]).locator('input');field.fill('77')
    page.evaluate('window.__np.M()._npw_reset()')  # simulate a change outside this UI
    page.wait_for_function('document.querySelector("#register-status").textContent.includes("configuration changed")')
    assert field.input_value()=='77'
    assert row_ui(page,fresh['rows'][0]).locator('button').is_disabled()
    after=snapshot(page);assert write(page,fresh['generation'],0,'1')==0
    assert snapshot(page)['rows']==after['rows']
    page.locator('#register-discard').click()
    assert row_ui(page,after['rows'][0]).locator('button').is_enabled()
    print('PASS unexpected generation change preserves pending text and disables stale Apply',flush=True)
    assert not errors,errors
    (a.output/'results.json').write_text(json.dumps({'models':evidence,'page_errors':errors,'passed':True},indent=2))
    browser.close()
