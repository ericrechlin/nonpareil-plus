#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""In-place upgrade from the last release's web archive (--old) to a new one (--candidate), in one browser
with its HTTP cache on disk (the one in memory does not keep a file as large as the runtime), on a host
that lets browsers keep the runtime for an hour.

--control takes the hash out of both archives' requests and expects the browser to answer with the kept
old runtime first, and the page, which checks it, to start with the new one or to refuse it: the fault this
guards against. Run it too, or a pass proves nothing."""
import argparse,hashlib,json,tempfile,threading,zipfile,functools
from http.server import ThreadingHTTPServer,SimpleHTTPRequestHandler
from pathlib import Path
from urllib.parse import urlparse
from playwright.sync_api import sync_playwright
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)
from web_test_support import without_hashes  # noqa: E402
from web_assets import original  # noqa: E402
p=argparse.ArgumentParser();p.add_argument('--old',type=Path,required=True);p.add_argument('--candidate',type=Path,required=True);p.add_argument('--directory',type=Path,required=True);p.add_argument('--output',type=Path,required=True);p.add_argument('--port',type=int,default=8878);p.add_argument('--control',action='store_true');a=p.parse_args();a.directory.mkdir(parents=True,exist_ok=False);a.output.parent.mkdir(parents=True,exist_ok=True)
RUNTIME=['nonpareil_js.js','nonpareil_js.wasm'];asked=[]
def runtime_name(url):
    return original(Path(urlparse(url).path).name)

def versions(manifest):
    files = {}
    for line in manifest.decode().splitlines():
        digest, path = line.split('  ', 1)
        files[original(path)] = (digest, path)
    return files

class Handler(SimpleHTTPRequestHandler):
    def log_request(self,code='-',size='-'):
        if runtime_name(self.path) in RUNTIME:asked.append(self.path)
    def end_headers(self):
        self.send_header('Cache-Control','public, max-age=3600' if runtime_name(self.path) in RUNTIME else 'no-store');super().end_headers()
    def log_message(self,*args):pass
def deploy(archive):
    with zipfile.ZipFile(archive) as z:z.extractall(a.directory);manifest=z.read('SHA256SUMS')
    if a.control:without_hashes(a.directory)
    return manifest
oldmanifest=deploy(a.old)
server=ThreadingHTTPServer(('127.0.0.1',a.port),functools.partial(Handler,directory=str(a.directory)));thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start();results=[]
def save(name,**kw):
    results.append(dict(name=name,**kw));a.output.write_text(json.dumps(results,indent=2));print(json.dumps(results[-1]),flush=True)
try:
    with sync_playwright() as pw,tempfile.TemporaryDirectory() as profile:
        exe=sorted((Path.home()/'.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1];c=pw.chromium.launch_persistent_context(profile,executable_path=str(exe));page=c.new_page();cdp=c.new_cdp_session(page);cdp.send('Network.enable');responses=[];cdp.on('Network.responseReceived',lambda e:responses.append({k:e['response'].get(k) for k in ['url','fromDiskCache','fromServiceWorker','status']}));url=f'http://127.0.0.1:{a.port}/'
        def ready(page=page):page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel',timeout=60000)
        page.goto(url);ready();page.locator('#model-select').select_option('16c');page.wait_for_function('window.nonpareilTest.currentModel==="16c"');asked.clear();page.reload();ready()
        # The browser holds the old runtime now, or the upgrade would prove nothing.
        assert not asked,asked
        save('old-load-and-cache',passed=True,model=page.evaluate('window.nonpareilTest.currentModel'),runtime=[r for r in responses if runtime_name(r['url']) in RUNTIME]);responses.clear()
        newmanifest=deploy(a.candidate)
        old,new=versions(oldmanifest),versions(newmanifest)
        changed={n for n in RUNTIME if old[n][0]!=new[n][0]}
        assert changed,'both archives have the same runtime: nothing to test'
        page.reload()
        if a.control:page.wait_for_function('window.nonpareilTest&&window.nonpareilTest.currentModel||document.querySelector("#status").textContent.startsWith("Boot failed:")',timeout=60000)
        else:ready()
        runtime=[r for r in responses if runtime_name(r['url']) in RUNTIME]
        kept=[r['url'] for r in runtime if r['fromDiskCache'] and runtime_name(r['url']) in changed]
        if a.control:
            started=page.evaluate('!!(window.nonpareilTest&&window.nonpareilTest.currentModel)');status=page.locator('#status').inner_text()
            assert kept,runtime;assert started or 'Cannot verify nonpareil_js.js against SHA256SUMS' in status,status
            save('control-without-hashes-old-runtime-comes-first',passed=True,kept=kept,started=started,status=status);c.close();raise SystemExit(0)
        # Each changed runtime file is asked for once, under its new hash; an unchanged one stays in the cache.
        expected=['/'+new[n][1] for n in RUNTIME if old[n]!=new[n]]
        assert not kept and sorted(asked)==sorted(expected),(asked,runtime)
        assert page.evaluate('window.nonpareilTest.currentModel')=='16c'
        save('same-context-in-place-upgrade',passed=True,model='16c',runtime=runtime)
        # A visitor without the kept old runtime: the last release's list with the new files is refused.
        visitor=pw.chromium.launch(executable_path=str(exe)).new_page()
        listing=a.directory/new['assets.txt'][1]
        correct=listing.read_bytes()
        listing.write_bytes(oldmanifest)
        visitor.goto(url)
        visitor.wait_for_function('document.querySelector("#status").textContent.startsWith("Boot failed:")')
        status=visitor.locator('#status').inner_text()
        assert 'Web runtime files do not match' in status,status
        save('stale-manifest-after-upgrade',passed=True,status=status)
        listing.write_bytes(correct)
        visitor.reload()
        ready(visitor)
        save('restored-manifest-recovery',passed=True,model=visitor.evaluate('window.nonpareilTest.currentModel'))
        # A catalog from the previous deployment must not select files from this release.
        catalog=a.directory/'models.json'
        correct=catalog.read_bytes()
        with zipfile.ZipFile(a.old) as previous:
            catalog.write_bytes(previous.read('models.json'))
        visitor.reload()
        visitor.wait_for_function('document.querySelector("#status").textContent.startsWith("Boot failed:")')
        status=visitor.locator('#status').inner_text()
        assert 'calculator list belongs to another version' in status,status
        save('stale-catalog-after-upgrade',passed=True,status=status)
        catalog.write_bytes(correct)
        visitor.reload()
        ready(visitor)
        save('restored-catalog-recovery',passed=True,model=visitor.evaluate('window.nonpareilTest.currentModel'))
        verified=0
        for line in newmanifest.decode().splitlines():
            digest,name=line.split('  ',1);assert hashlib.sha256((a.directory/name).read_bytes()).hexdigest()==digest,name;verified+=1
        save('candidate-files-restored',passed=True,checksums=verified);c.close();visitor.context.browser.close()
except Exception as e:save('exception',passed=False,error=str(e));raise
finally:server.shutdown();server.server_close()
