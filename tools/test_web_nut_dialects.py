#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Real DOM dialect selection at fixed stock ROM addresses; isolated browser/server."""
import argparse,json,subprocess,sys,time
from pathlib import Path
from playwright.sync_api import sync_playwright
from nut_dialect_fixtures import CASES,validate_rom,position_state,check_listing
from test_web import JS_HELPERS,free_port
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
p=argparse.ArgumentParser(description=__doc__);p.add_argument('--build',type=Path,default=Path('build/wasm'));p.add_argument('--models',type=Path,required=True);p.add_argument('--output',type=Path,required=True);a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
port=free_port();server=subprocess.Popen([sys.executable,'-m','http.server',str(port),'--bind','127.0.0.1','--directory',str(a.build)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
try:
 time.sleep(.5)
 with sync_playwright() as pw:
  exe=next(iter(sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))),None)
  browser=pw.chromium.launch(executable_path=str(exe) if exe else None)
  try:
   context=browser.new_context();page=context.new_page();page.goto(f'http://127.0.0.1:{port}/')
   page.wait_for_function('window.nonpareilTest && window.nonpareilTest.module() && window.nonpareilTest.currentModel',timeout=60000);page.evaluate(JS_HELPERS)
   page.locator('[data-tab="debugger"]').click()  # the tool panel starts collapsed
   rows=[]
   for model,cases in CASES.items():
    validate_rom(a.models/model/(model+'.ncd'),model)
    page.evaluate('(m)=>window.nonpareilTest.openModel(m,"adaptive")',model)
    page.wait_for_function('m=>window.nonpareilTest.currentModel===m',arg=model,timeout=60000)
    if page.locator('#pause').inner_text()=='Pause':page.locator('#pause').click()
    assert page.evaluate('window.__np.M()._npw_running()')==0
    r=page.evaluate("window.__np.withPath('/stage/base.nst',p=>window.__np.M()._npw_state_save(p))");assert r==1
    state=page.evaluate("window.__np.M().FS.readFile('/stage/base.nst',{encoding:'utf8'})")
    for address,word in cases:
     fixture=position_state(state,address)
     assert page.evaluate("s=>{window.__np.M().FS.writeFile('/stage/fixed.nst',s);return window.__np.withPath('/stage/fixed.nst',p=>window.__np.M()._npw_state_restore(p));}",fixture)==1
     for dialect in [1,2,3,0]:
      page.locator('#dialect').select_option(str(dialect))
      text=page.locator('#disassembly').inner_text()
      row=check_listing(text,model,address,word,dialect);rows.append([model,address,word,dialect,row]);print('PASS',model,dialect,row,flush=True)
      assert page.evaluate('window.__np.M()._npw_running()')==0
      page.screenshot(path=str(a.output/f'{model}-{address:04x}-{dialect}.png'))
   (a.output/'rows.json').write_text(json.dumps(rows,indent=2));print('PASS actual DOM selections:',len(rows),flush=True)
  finally:browser.close()
finally:server.terminate();server.wait()
