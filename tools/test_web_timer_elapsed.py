#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Private real-WASM OFF timer/stall test; no device, Windows or clipboard APIs.
Runs its own ephemeral HTTP server and Chromium context. Uses Time ROM key input,
reads debugger metadata only, and blocks its own page to simulate a host stall.
"""
import argparse, functools, http.server, json, re, threading
from pathlib import Path
from playwright.sync_api import sync_playwright
import test_web as suite
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--build',type=Path,required=True)
p.add_argument('--time-module',type=Path,required=True)
p.add_argument('--output',type=Path,required=True)
a=p.parse_args(); a.output.mkdir(parents=True,exist_ok=False)
class Quiet(http.server.SimpleHTTPRequestHandler):
 def log_message(self,*args): pass
server=http.server.ThreadingHTTPServer(('127.0.0.1',0),functools.partial(Quiet,directory=str(a.build.resolve())))
threading.Thread(target=server.serve_forever,daemon=True).start()
base=f'http://127.0.0.1:{server.server_port}'
results=[]
try:
 with sync_playwright() as pw:
  exe=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
  browser=pw.chromium.launch(headless=True,executable_path=str(exe))
  for model in ('41cv','41cx'):
   context=browser.new_context(); page=context.new_page()
   page.goto(base);page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=90000)
   suite.install_helpers(page); assert suite.open_model(page,model)
   if model=='41cv':
    ok=page.evaluate('(bytes)=>window.__np.withStaged("TIME.MOD",new Uint8Array(bytes),p=>window.__np.withPath(p,q=>window.nonpareilTest.module()._npw_module_load(q)))',list(a.time_module.read_bytes()))
    assert ok
   def rows():return page.evaluate('JSON.parse(window.__np.text("register_snapshot")).rows')
   def value(label):
    found=[r['value'] for r in rows() if r['label']==label]
    assert len(found)==1,(label,[(r['label'],r['value']) for r in rows()])
    return found[0]
   def physical(key):
    x,y=suite.button_center(base,model,key,page)   # the key's place in the face, in canvas pixels
    page.evaluate('([x,y])=>window.nonpareilTest.module()._npw_pointer(x,y,1)',[x,y])
    page.wait_for_timeout(90);page.evaluate('window.nonpareilTest.module()._npw_release()');page.wait_for_timeout(180)
   def text(s):
    for c in s:page.evaluate('(c)=>window.__np.key(c,150)',ord(c))
   def alpha(s):physical(4);text(s);physical(4)
   def xeq(s):
    physical(32);alpha(s)
    page.wait_for_function('!window.__np.text("display_text").trim().startsWith("XEQ")',timeout=10000)
    page.wait_for_timeout(250)
   page.wait_for_timeout(1000); physical(44)
   xeq('STOPSW');text('0');xeq('SETSW');xeq('RUNSW');physical(1)
   # Discover exact labels from chip metadata, never write raw timer values.
   sample=rows(); (a.output/(model+'-rows.json')).write_text(json.dumps(sample,indent=2))
   clocks=[r['label'] for r in sample if re.search(r'clock\[1\]',r['label'])]
   assert len(clocks)==1,clocks
   clock=clocks[0]; assert int(value('Nut: awake[0]'),16)==0
   before=int(value(clock)); wall=page.evaluate('performance.now()')
   page.evaluate('()=>{const end=performance.now()+3000;while(performance.now()<end){}}')
   page.wait_for_timeout(250); elapsed=(page.evaluate('performance.now()')-wall)/1000
   after=int(value(clock)); delta=(after-before)/100
   assert abs(delta-elapsed)<.35,(model,delta,elapsed)
   # Both explicit resume paths must exclude time spent intentionally paused.
   paused=[]
   for control in ('pause','dbg-run'):
    page.evaluate('(id)=>document.getElementById(id).click()',control)
    b=int(value(clock));page.evaluate('()=>{const end=performance.now()+1200;while(performance.now()<end){}}')
    assert int(value(clock))==b
    page.evaluate('(id)=>document.getElementById(id).click()',control);page.wait_for_timeout(150)
    d=(int(value(clock))-b)/100;assert d<.5,(control,d);paused.append(d)
   print(model, 'OFF stopwatch and paused controls passed',delta,elapsed,paused,flush=True)
   # Published Time Module message-alarm workflow; 30-second deadline leaves
   # time for ordinary ROM key entry, then a real 35-second page stall crosses it.
   physical(1); text('9'); xeq('SETIME'); alpha('ALARM'); text('0')
   physical(41);physical(41);text('9.0030');xeq('XYZALM');xeq('CLA');physical(1)
   (a.output/(model+'-alarm-setup.json')).write_text(json.dumps(dict(rows=rows(),display=page.evaluate('window.__np.text("display_text")')),indent=2))
   assert int(value('Nut: awake[0]'),16)==0
   assert 'ALARM' not in page.evaluate('window.__np.text("display_text")')
   page.evaluate('()=>{const end=performance.now()+35000;while(performance.now()<end){}}')
   page.wait_for_function('window.__np.text("display_text").includes("ALARM")',timeout=10000)
   alarm=page.evaluate('window.__np.text("display_text")')
   results.append(dict(model=model,stall_seconds=elapsed,timer_seconds=delta,paused_resume_seconds=paused,alarm=alarm))
   context.close()
  browser.close()
finally:
 server.shutdown();server.server_close()
 (a.output/'results.json').write_text(json.dumps(results,indent=2))
print(json.dumps(results,indent=2))
