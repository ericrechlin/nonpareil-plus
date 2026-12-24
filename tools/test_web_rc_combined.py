#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Extracted RC numeric input, register and real-card gates; no clipboard APIs."""
import argparse,json,re,traceback
from pathlib import Path
from playwright.sync_api import sync_playwright
from test_web import button_center,JS_HELPERS
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
p=argparse.ArgumentParser();p.add_argument('--url',required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True);results=[]
def record(name,fn):
    try: detail=fn();r=dict(name=name,passed=True,detail=detail)
    except Exception as e:r=dict(name=name,passed=False,error=str(e),traceback=traceback.format_exc())
    results.append(r);print(json.dumps(r),flush=True);(a.output/'results.json').write_text(json.dumps(results,indent=2))
def key(page,k):
    page.keyboard.down(k);page.wait_for_timeout(100);page.keyboard.up(k);page.wait_for_timeout(220)
def click(page,m,k):
    x,y=button_center(a.url,m,k,page);f=page.locator('#face');f.scroll_into_view_if_needed();b=f.bounding_box();w,h=f.evaluate('(e)=>[e.width,e.height]');page.evaluate("([x, y]) => { const p = document.getElementById('calc-pane'), b = p.getBoundingClientRect(); p.scrollBy(x - b.x - p.clientWidth / 2, y - b.y - p.clientHeight / 2); }",[b['x']+x*b['width']/w,b['y']+y*b['height']/h]);b=f.bounding_box();page.mouse.move(b['x']+x*b['width']/w,b['y']+y*b['height']/h);page.mouse.down();page.wait_for_timeout(100);page.mouse.up();page.wait_for_timeout(1000)
def start(browser,m):
    c=browser.new_context(viewport={'width':1500,'height':1100});page=c.new_page();page.goto(a.url);page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=60000);page.locator('#model-select').select_option(m);page.wait_for_function('(m)=>window.nonpareilTest.currentModel===m',arg=m);page.locator('#zoom').select_option('0.5' if m=='97' else '1');page.wait_for_timeout(1000);page.evaluate(JS_HELPERS);return c,page
def display(page):return page.locator('#display-text').inner_text()
def expect_number(page, value):
    # HP-41 digit-entry cursor and Voyager radix suffix are display decoration;
    # wait through the 16X firmware LCD flash, retaining exact final DOM text.
    page.wait_for_function(r'''(v)=>{const s=document.querySelector('#display-text').textContent.replace(/[d_\s,]/g,'');return s.length>0 && Number(s)===v;}''',arg=value,timeout=5000)
with sync_playwright() as pw:
    exe=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1];browser=pw.chromium.launch(executable_path=str(exe));(a.output/'browser.json').write_text(json.dumps({'version':browser.version}))
    for m in ['35','41cv','15c','16c','67']:
        def inputs():
            c,page=start(browser,m)
            try:
                if not display(page).strip():click(page,m,'01' if m=='41cv' else 41)
                key(page,'Backspace')
                if m.startswith('16c'):click(page,m,24)
                key(page,'0');key(page,'Enter');key(page,'Backspace')
                samples=[];cdp=c.new_cdp_session(page)
                def pad(k):
                    event={'key':k,'code':'NumpadEnter' if k=='Enter' else 'NumpadAdd' if k=='+' else 'Numpad'+k,'windowsVirtualKeyCode':13 if k=='Enter' else 107 if k=='+' else 96+int(k),'isKeypad':True,'location':3}
                    cdp.send('Input.dispatchKeyEvent',dict(event,type='keyDown'));page.wait_for_timeout(100);cdp.send('Input.dispatchKeyEvent',dict(event,type='keyUp'));page.wait_for_timeout(220)
                for mode in ['keyboard','numpad']:
                    page.locator('#model-select').focus();page.locator('#face').click(position={'x':20,'y':20});assert page.evaluate('document.activeElement.id')=='face'
                    key(page,'Enter');key(page,'Backspace');send=(lambda k:key(page,k)) if mode=='keyboard' else pad
                    for k in '123':send(k)
                    expect_number(page,123);digits=display(page)
                    key(page,'Enter');key(page,'Backspace')
                    for k in ['2','Enter','3','+']:send(k)
                    expect_number(page,5);arithmetic=display(page)
                    assert page.locator('#model-select').input_value()==m
                    samples.append(dict(mode=mode,digits=digits,arithmetic=arithmetic,selector=m))
                return samples
            finally:c.close()
        record('input-'+m,inputs)
    def registers():
        c,page=start(browser,'15c')
        try:
            page.locator('[data-tab="debugger"]').click();page.get_by_role("button",name="Full register editor").click();snap=lambda:page.evaluate('JSON.parse(window.__np.text("register_snapshot"))');row=snap()['rows'][0];element=page.locator(f'#register-rows tr[data-row="{row["id"]}"]')
            element.locator('input').fill('1');element.locator('button').click();assert 'Register written' in page.locator('#register-status').inner_text()
            element.locator('input').fill('123');page.wait_for_timeout(900);assert element.locator('input').input_value()=='123';page.locator('#register-discard').click();page.locator('#pause').click();element.locator('input').fill('2');element.locator('button').click();before=snap();assert int(before['rows'][row['id']]['value'],16)==2
            element.locator('input').fill('xyz');element.locator('button').click();assert 'Write rejected' in page.locator('#register-status').inner_text();assert snap()['rows']==before['rows'];return {'liveWrite':True,'draftPreserved':True,'pausedWrite':2,'invalidWriteUnchanged':True}
        finally:c.close()
    record('register-editor',registers)
    # The status line names a card side as printed (the manifest's <name>).
    printed={'STD08A':'STD 08A','BD19A':'BD1-19A'}
    for m,card in [('65','STD08A'),('67','BD19A'),('97','BD19A')]:
        def cards():
            c,page=start(browser,m)
            try:
                page.locator('[data-tab="cards"]').click();page.evaluate('bundledLoad');page.locator('#library-search').fill(card);page.locator('#library-list').select_option(page.locator('#library-list option').first.get_attribute('value'));page.locator('#library-load').click();assert 'Loaded '+printed[card] in page.locator('#card-out').inner_text()
                if m=='65':
                    for k in [84,73,72,73,13,11]:click(page,m,k)
                    expected='373.15'
                else:
                    for value,k in [('12000',11),('13',12),('6.75',13),('0',15)]:
                        page.locator('#face').click(position={'x':20,'y':20})
                        for digit in value:key(page,digit)
                        click(page,m,k)
                    click(page,m,14);expected='1920.00'
                page.wait_for_function('(s)=>document.querySelector("#display-text").textContent.includes(s)',arg=expected,timeout=30000);r={'display':display(page),'expected':expected};page.screenshot(path=str(a.output/f'{m}-{card}.png'))
                if m=='65':
                    page.locator('#card-label').click()  # Label card… relabels the loaded card
                    for i,label in enumerate(['Kelvin & <K>','Celsius','温度','Line 1\nLine 2','Fahrenheit']):page.locator('#card-lettering textarea').nth(i).fill(label)
                    page.locator('#lettering-save').click();r['labelSaveStatus']=page.locator('#lettering-error').inner_text();(a.output/'label-diagnostic.json').write_text(json.dumps(r,indent=2))
                    def labels_saved():
                        assert r['labelSaveStatus']=='' and page.evaluate("text('card_field',4)")=='温度',r['labelSaveStatus']
                        return 'labelled'
                    record('65-label-save',labels_saved)
                return r
            finally:c.close()
        record(m+'-'+card,cards)
    browser.close()
raise SystemExit(any(not r['passed'] for r in results))
