#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The web bridge to the Program Library (native/web.c npw_program_library_*),
in headless Chromium on the bare WASM module (no app.js UI; that is
tools/test_web_program_library_page.py): the staged programs/ tree and the
calculators go into the virtual filesystem, then the bridge must give each
calculator its own listings, key a corrected listing in and verify it, read
back its translated form on the HP-19C, and list
every HP-41 RAW program on an HP-41C, CV and CX with what each lacks of the
memory as it is, importing one that fits and refusing one that does not
before anything changes.

    test_web_program_library.py [--build build/wasm] [--calculators build/all-calculators]
                                [--programs build/programs] [--output DIR]
"""
import argparse
import functools
import http.server
import json
import threading
import xml.etree.ElementTree as ET
from pathlib import Path
from playwright.sync_api import sync_playwright
import sys
sys.path.insert(0, str(__import__("pathlib").Path(__file__).resolve().parent))
import web_ui  # noqa: E402,F401  (opens the dialog or panel that holds a control)

ROOT = Path(__file__).resolve().parents[1]
p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--build', type=Path, default=ROOT / 'build/wasm')
p.add_argument('--calculators', type=Path, default=ROOT / 'build/all-calculators')
p.add_argument('--programs', type=Path, default=ROOT / 'build/programs')
p.add_argument('--output', type=Path, default=Path('/tmp/np-web-program-library'))
a = p.parse_args()
a.output.mkdir(parents=True, exist_ok=True)

files = {'/nonpareil_js.js': a.build / 'nonpareil_js.js', '/nonpareil_js.wasm': a.build / 'nonpareil_js.wasm'}
for model in ('29c', '19c'):
    for path in (a.calculators / f'{model}-adaptive').iterdir():     # the adaptive skin: KML, faces, fonts
        files[f'/calculators/{model}-adaptive/{path.name}'] = path
for model in ('41c', '41cv', '41cx'):                                # the HP-41s as the page can open them
    for path in (a.calculators / model).iterdir():
        if path.is_file():
            files[f'/calculators/{model}/{path.name}'] = path
for path in a.programs.rglob('*'):
    if path.is_file():
        files['/programs/' + path.relative_to(a.programs).as_posix()] = path
files['/index.html'] = None


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        from urllib.parse import unquote
        name = unquote(self.path.split('?')[0])
        if name == '/index.html':
            body, kind = b'<!doctype html><script src="/nonpareil_js.js"></script>', 'text/html'
        elif name in files:
            body = files[name].read_bytes()
            kind = 'application/wasm' if name.endswith('.wasm') else 'application/octet-stream'
        else:
            self.send_error(404)
            return
        self.send_response(200)
        self.send_header('Content-Type', kind)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args):
        pass


server = http.server.ThreadingHTTPServer(('127.0.0.1', 0), Handler)
threading.Thread(target=server.serve_forever, daemon=True).start()
url = f'http://127.0.0.1:{server.server_address[1]}'
names = sorted(n for n in files if n.startswith(('/calculators/', '/programs/')))

SCRIPT = r'''async (names) => {
  const M = await Nonpareil({locateFile: (f) => '/' + f});
  for (const name of names) {
    const data = new Uint8Array(await (await fetch(encodeURI(name))).arrayBuffer());
    M.FS.mkdirTree(name.substring(0, name.lastIndexOf('/')));
    M.FS.writeFile(name, data);
  }
  const str = (s) => { const n = M.lengthBytesUTF8(s) + 1, p = M._malloc(n); M.stringToUTF8(s, p, n); return p; };
  const call = (f, s) => { const p = str(s); try { return f(p); } finally { M._free(p); } };
  const out = {};
  out.open29 = call(M._npw_open, '/calculators/29c-adaptive/29c.kml');
  out.listings = call(M._npw_program_library_open, '/programs/library.xml');
  const j29 = JSON.parse(M.UTF8ToString(M._npw_program_library_json(0)));
  out.model29 = j29.model; out.books29 = j29.books.length;
  out.programs29 = j29.books.reduce((n, b) => n + b.programs.length, 0);
  out.only29 = j29.books.every((b) => b.programs.every((p) => p.model === '29c'));
  const games = j29.books.find((b) => b.id === 'hp19c29c-games');
  const roulette = games.programs.find((p) => p.title === 'Roulette');
  out.rouletteNote = roulette.note.slice(0, 40); out.roulettePage = roulette.page; out.credit = games.credit;
  out.load = M.UTF8ToString(M._npw_program_library_load(roulette.index, 1));
  out.loadStatus = M._npw_program_status();
  out.open19 = call(M._npw_open, '/calculators/19c-adaptive/19c.kml');
  const j19 = JSON.parse(M.UTF8ToString(M._npw_program_library_json(0)));
  out.books19 = j19.books.length; out.programs19 = j19.books.reduce((n, b) => n + b.programs.length, 0);
  out.only19 = j19.books.every((b) => b.programs.every((p) => p.model === '19c'));
  out.translated = M.UTF8ToString(M._npw_program_library_load(roulette.index, 1));
  out.translatedStatus = M._npw_program_status();
  out.translatedReadback = M.UTF8ToString(M._npw_program_readback());

  /* An HP-41 lists every RAW program with what it lacks of the memory
     as it is. The ROM sets its memory layout about a second after power-on; a tick is at most
     0.1 s of calculator time. */
  const hp41 = (model) => {
    const opened = call(M._npw_open, '/calculators/' + model + '/' + model + '.kml');
    let j, all = [], ticks = 0;
    for (; ticks < 100; ticks++) {
      j = JSON.parse(M.UTF8ToString(M._npw_program_library_json(0)));
      all = j.books.reduce((n, b) => n.concat(b.programs), []);
      if (all.length && all[0].room >= 0) break;
      M._npw_tick(0.1);
    }
    return { opened, ticks, model: j.model, books: j.books.length, programs: all.length,
             raw: all.filter((p) => p.format === 'hp41').length, room: all.length ? all[0].room : null, all };
  };
  const read = () => JSON.parse(M.UTF8ToString(M._npw_program_library_json(0))).books.reduce((n, b) => n.concat(b.programs), []);
  const lacking = (all) => all.filter((p) => p.lacking > 0).length;
  const tagged = (all) => all.filter((p) => p.row.startsWith('needs ')).length;
  const view = () => { const p = M._npw_progmem_view(0); return p ? M.UTF8ToString(p) : ''; };
  const c = hp41('41c');
  out.open41c = c.opened; out.model41c = c.model; out.books41c = c.books; out.programs41c = c.programs; out.raw41c = c.raw; out.ticks41c = c.ticks;
  out.room41c = c.room; out.lacking41c = lacking(c.all); out.tagged41c = tagged(c.all);
  out.unmeasured41c = c.all.filter((p) => p.lacking < 0).length;
  out.untagged41c = c.all.filter((p) => (p.lacking > 0) !== (p.row === 'needs ' + p.lacking + ' more bytes')).length;
  const biggest = c.all.reduce((b, p) => p.bytes > b.bytes ? p : b);
  const smallest = c.all.filter((p) => p.lacking === 0).reduce((b, p) => p.bytes < b.bytes ? p : b);
  out.biggest = { bytes: biggest.bytes, lacking: biggest.lacking, room: biggest.room, row: biggest.row, capacity: biggest.capacity };
  out.smallest = { bytes: smallest.bytes, lacking: smallest.lacking, room: smallest.room, row: smallest.row, capacity: smallest.capacity };
  out.loaded = M.UTF8ToString(M._npw_program_library_load(smallest.index, 0));
  out.loadedStatus = M._npw_program_status();
  let now = read();
  out.roomAfterLoad = now[0].room; out.lackingAfterLoad = lacking(now); out.view = view();
  out.biggestAfterLoad = { lacking: now.find((p) => p.index === biggest.index).lacking, capacity: now.find((p) => p.index === biggest.index).capacity };
  out.refused = M.UTF8ToString(M._npw_program_library_load(biggest.index, 0));
  out.refusedStatus = M._npw_program_status();
  now = read();
  out.roomAfterRefusal = now[0].room; out.lackingAfterRefusal = lacking(now); out.viewAfterRefusal = view();
  const v = hp41('41cv');
  out.open41cv = v.opened; out.programs41cv = v.programs; out.raw41cv = v.raw; out.room41cv = v.room;
  out.lacking41cv = lacking(v.all); out.tagged41cv = tagged(v.all);
  out.unmeasured41cv = v.all.filter((p) => p.lacking < 0).length;
  out.capacity41cv = (v.all.find((p) => p.lacking > 0) || { capacity: '' }).capacity;
  const x = hp41('41cx');
  out.open41cx = x.opened; out.programs41cx = x.programs; out.raw41cx = x.raw; out.room41cx = x.room; out.lacking41cx = lacking(x.all);
  out.unmeasured41cx = x.all.filter((p) => p.lacking < 0).length; out.tagged41cx = tagged(x.all);
  out.capacity41cx = (x.all.find((p) => p.lacking > 0) || { capacity: '' }).capacity;
  return out;
}'''

with sync_playwright() as pw:
    exe = sorted((Path.home() / '.cache/ms-playwright').glob('chromium-*/chrome-linux*/chrome'))[-1]
    browser = pw.chromium.launch(executable_path=str(exe))
    page = browser.new_page()
    errors = []
    page.on('pageerror', lambda e: errors.append(str(e)))
    page.goto(url + '/index.html')
    page.wait_for_function('typeof Nonpareil === "function"')
    out = page.evaluate(SCRIPT, names)
    browser.close()
server.shutdown()

(a.output / 'result.json').write_text(json.dumps(out, indent=1) + '\n')
print(json.dumps(out, indent=1))
raws = sorted(int(p.get('bytes')) for p in ET.parse(a.programs / 'library.xml').getroot().iter('program')
              if p.get('format') == 'hp41')
checks = [
    (out['open29'] == 1 and out['open19'] == 1, 'calculators open'),
    (out['listings'] > 0, 'library opens'),
    (out['model29'] == '29c' and out['books29'] == 10 and out['programs29'] == 135 and out['only29'], '29C sees its 10 books, 135 listings'),
    (out['books19'] == 10 and out['programs19'] == 136 and out['only19'], '19C sees its 10 books, 136 listings'),
    (out['rouletteNote'].startswith("Corrected from HP's printed listing") and out['roulettePage'] == '13', 'note and page'),
    (out['credit'] == 'HP program; transcribed by Teenix', 'credit'),
    (out['loadStatus'] == 0 and out['load'].startswith('Loaded and verified'), 'Roulette keyed in and verified on the 29C'),
    (out['translatedStatus'] == 0 and 'Translated HP-29C to HP-19C' in out['translated']
     and len(out['translatedReadback'].splitlines()) == 67, 'the 29C Roulette listing translates and reads back on the 19C'),
    (out['open41c'] == 1 and out['model41c'] == '41c' and out['books41c'] == 40 and out['programs41c'] == out['raw41c'] == len(raws),
     'the 41C lists every HP-41 program in its 40 books, nothing else'),
    (out['room41c'] == 322 and out['unmeasured41c'] == 0 and out['lacking41c'] == sum(b > out['room41c'] for b in raws)
     and out['tagged41c'] == out['lacking41c'] and out['untagged41c'] == 0,
     f"the 41C as it powers on ({out['room41c']} bytes for programs): each program it cannot hold says the bytes it needs"),
    (out['smallest']['lacking'] == 0 and out['loadedStatus'] == 0 and out['loaded'] == 'Loaded into program memory.'
     and out['roomAfterLoad'] < out['room41c'], 'a program the 41C holds is imported and takes memory'),
    (out['biggest']['lacking'] == out['biggest']['bytes'] - out['room41c']
     and out['biggest']['row'] == f"needs {out['biggest']['lacking']} more bytes"
     and out['biggest']['capacity'].startswith(f"Not enough program memory: {out['biggest']['bytes']} bytes; 441 free at most (SIZE 000). "
                                               f"Needs {out['biggest']['lacking']} more bytes")
     and 'Plug HP 82106A memory modules' in out['biggest']['capacity'],
     'the 41C lists its biggest program with the bytes it needs and the remedy (memory modules)'),
    (out['biggestAfterLoad']['lacking'] == out['biggest']['bytes'] - out['roomAfterLoad']
     and out['refusedStatus'] != 0 and out['refused'] == out['biggestAfterLoad']['capacity']
     and out['refused'].startswith(f"Not enough program memory: {out['biggest']['bytes']} bytes; 441 free at most (SIZE 000). "
                                   f"Needs {out['biggestAfterLoad']['lacking']} more bytes ({-(-out['biggestAfterLoad']['lacking'] // 7)} registers)")
     and f"could free up to {441 - out['roomAfterLoad']} bytes" in out['refused']
     and out['roomAfterRefusal'] == out['roomAfterLoad'] and out['viewAfterRefusal'] == out['view'],
     'the biggest program is refused with the reason the list gives, before anything changes'),
    (out['open41cv'] == 1 and out['programs41cv'] == out['raw41cv'] == len(raws) and out['room41cv'] == 322
     and out['unmeasured41cv'] == 0 and out['lacking41cv'] == sum(b > 322 for b in raws)
     and out['tagged41cv'] == out['lacking41cv'] and 'free at SIZE 273' in out['capacity41cv']
     and 'Set SIZE ' in out['capacity41cv'], 'the 41CV as it powers on: every program listed, each one the SIZE leaves no room for says which SIZE would'),
    (out['open41cx'] == 1 and out['programs41cx'] == out['raw41cx'] == len(raws) and out['room41cx'] == 1533
     and out['unmeasured41cx'] == 0 and out['lacking41cx'] == sum(b > 1533 for b in raws)
     and out['tagged41cx'] == out['lacking41cx'] and 'free at SIZE 100' in out['capacity41cx'],
     'the 41CX as it powers on (SIZE 100): every program listed, each one the SIZE leaves no room for says which SIZE would'),
    (not errors, f'page errors: {errors}'),
]
failed = [what for ok, what in checks if not ok]
for what in failed:
    print('FAIL', what)
print('PASS' if not failed else 'FAIL')
raise SystemExit(1 if failed else 0)
