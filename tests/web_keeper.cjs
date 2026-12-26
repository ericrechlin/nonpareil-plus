/* SPDX-License-Identifier: GPL-2.0-or-later
 * The tab that keeps a model's printed paper, and the HP-75's disc image, when
 * two tabs share the browser's Web Locks. app.js's own functions, without a DOM. */
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync(process.argv[2] || 'web/app.js', 'utf8');
/* Two tabs, one lock manager (the browser's, one per origin). */
function lockManager() {
  const held = new Set(), waiting = [];
  const grant = (name, cb) => { held.add(name); const done = Promise.resolve(cb({ name }));
    done.finally(() => { held.delete(name); const i = waiting.findIndex(w => w.name === name);
      if (i >= 0) { const w = waiting.splice(i, 1)[0]; w.resolve(grant(name, w.cb)); } }).catch(() => {});
    return done; };
  return { request(name, options, cb) {
    if (!held.has(name)) return grant(name, cb);
    if (options.ifAvailable) return Promise.resolve(cb(null));
    return new Promise((resolve, reject) => { const w = { name, cb, resolve };
      waiting.push(w);
      options.signal?.addEventListener('abort', () => { waiting.splice(waiting.indexOf(w), 1); reject(new Error('aborted')); }); });
  } };
}
const locks = lockManager();
const keeperSource = source.slice(source.indexOf('let keeper = {'), source.indexOf('/* The printed paper of each model'));
assert(keeperSource.includes('function keeperFollow('));
const keptAt = source.indexOf('let paperKept = {');
const keptSource = source.slice(keptAt, source.indexOf('\n}\n', keptAt) + 3);
assert(keptAt >= 0 && keptSource.includes('function paperKeptAs('));
function tab() {
  const t = vm.createContext({ globalThis: null, AbortController, Promise, notes: [],
    navigator: { locks }, cCall: () => 7, modelName: id => 'HP-' + id.toUpperCase() });
  t.globalThis = t;
  vm.runInContext(`let currentModel = null; function note(m) { notes.push(m); }
    function keepPaper() {}
    function resumePaper(id) { paperKeptAs(id, cCall('paper_revision')); }`, t);
  vm.runInContext(keptSource, t);
  vm.runInContext(keeperSource, t);
  return code => vm.runInContext(code, t);
}
const settle = () => new Promise(resolve => setTimeout(resolve, 0));
/* Each tab has its own /hp75. Only the IndexedDB records and locks are shared. */
const timesAt = source.indexOf('const KEEP_QUIET_MS =');
assert(timesAt >= 0);
const discSource = source.slice(timesAt, source.indexOf('\n', timesAt) + 1) + source.slice(source.indexOf('const HP75_DIR ='), source.indexOf('/* (Re)start the tick loop')) +
  source.slice(source.indexOf('/* Files > HP-75 HP-IL devices:'), source.indexOf('function selectTab('));
assert(discSource.includes('function claimHp75Disc(') && discSource.includes('function changeHp75Hpil('));
function discTab(store, locks) {
  const files = new Map(), controls = {};
  let time = 0;
  const FS = {
    mkdir() {}, unlink: path => files.delete(path),
    writeFile: (path, data) => files.set(path, { data, mtime: ++time, size: data.length }),
    readFile: path => files.get(path).data, stat: path => files.get(path)
  };
  const t = vm.createContext({ performance, navigator: { locks }, M: { FS }, store, notes: [],
    IDBKeyRange: { bound() {} },
    $: id => controls[id] ||= {}, withStr: (s, fn) => fn(s),
    cCall() {}, text: (cmd, path) => {
      if (cmd === 'hp75_new_image') { FS.writeFile(path, [0]); return ''; }
      return '1 file';
    } });
  const run = code => vm.runInContext(code, t);
  run(`const openDatabase = () => async (mode, fn, update) => {    // IndexedDB, one for both tabs
    const records = {
      get: name => ({result: store.get(name)}), getAllKeys: () => [...store.keys()], getAll: () => [],
      put: (bytes, name) => store.set(name, bytes)
    };
    const result = await fn(records);
    return update ? update(records, result) : result;
  };` + discSource + `
    function note(m) { notes.push(m); }
    let answer = 'replace';                /* an image of a kept name: what the user says */
    async function confirmAction() { return answer; }
    hp75FileUse = { drive: 0 };
    refreshHp75Hpil = async () => {};
    $('hp75-file').files = [{ name: 'HDRIVE1.DAT', arrayBuffer: async () => [8] }];
    $('hp75-medium-1').selectedOptions = [{textContent: '128 KB'}];
  `);
  return run;
}
async function discs() {
  const name = 'HDRIVE1.DAT', store = new Map([[name, [1]]]);
  const a = discTab(store, locks), b = discTab(store, locks);
  await a('applyHp75Hpil()');
  await b('applyHp75Hpil()');
  assert.equal(b('hp75Refused'), 1);
  await b("$('hp75-file').onchange()");
  assert.equal(store.get(name)[0], 1, 'upload respects the other tab');
  a("M.FS.writeFile('/hp75/HDRIVE1.DAT', [2])");
  let finish;
  store.set = (key, bytes) => new Promise(resolve => {
    finish = () => { Map.prototype.set.call(store, key, bytes); resolve(); };
  });
  const leaving = a('changeHp75Hpil(h => h.devices = 0)');
  await settle();
  assert.equal(await b('claimHp75Disc()'), false, 'claim held until the last write finishes');
  finish();
  await leaving;
  delete store.set;
  await settle();
  await b('applyHp75Hpil()');
  assert.equal(b("M.FS.readFile('/hp75/HDRIVE1.DAT')[0]"), 2);
  b("M.FS.writeFile('/hp75/HDRIVE1.DAT', [3])");
  await b('changeHp75Hpil(h => h.readOnly[0] = true)');
  await settle();
  await a('changeHp75Hpil(h => h.devices = 1)');
  assert.equal(a("M.FS.readFile('/hp75/HDRIVE1.DAT')[0]"), 3, 'reclaim reloads the latest bytes');
  await a('changeHp75Hpil(h => h.devices = 0)');
  const c = discTab(store);  // no Web Locks
  await c('applyHp75Hpil()');
  const pending = new Map([[[name, 1], {}], [[name, 2], {}], ['OTHER.DAT', [2]], ['#doslink-in', [3]]]);
  assert.deepEqual(Array.from(await discTab(pending)('hp75StoredImages()')), [name, 'OTHER.DAT'],
    'list a disc whose first save is still pending, once');
  store.set = () => { throw Error('out of space'); };
  await c("M.FS.writeFile('/hp75/HDRIVE1.DAT', [4]); keepHp75Disc('HDRIVE1.DAT')");
  assert.equal(store.get(name)[0], 3);
  delete store.set;
  await c("keepHp75Disc('HDRIVE1.DAT')");
  assert.equal(store.get(name)[0], 4, 'failed saves retry even without Web Locks');
  const full = new Map(), f = discTab(full, locks);
  full.set = async () => { throw Error('out of space'); };
  await f('applyHp75Hpil()');
  await f("M.FS.writeFile('/hp75/HDRIVE1.DAT', [5]); keepHp75Disc()");
  await f("$('hp75-new-1').onclick()");
  assert.equal(f('hp75Hpil.disc[0]'), name, 'do not unmount an unsaved disc');
  assert.equal(f("M.FS.readFile('/hp75/HDRIVE1.DAT')[0]"), 5, 'New keeps the only copy after a failed save');
  delete full.set;
  await f('changeHp75Hpil(h => h.devices = 0)');
  await settle();
  assert.equal(full.get(name)[0], 5);
  const blank = new Map(), d = discTab(blank, locks), e = discTab(blank, locks);
  await d('applyHp75Hpil()');
  await e("$('hp75-new-1').onclick()");
  assert(!blank.has(name), 'New image respects a claimed blank medium');
  await d('changeHp75Hpil(h => h.devices = 0)');
  await settle();
  await e("$('hp75-new-1').onclick()");
  assert.equal(blank.get(name)[0], 0, 'New image writes once the drive is free');
  e('answer = null');
  await e("$('hp75-file').onchange()");
  assert.equal(blank.get(name)[0], 0, 'Cancel keeps the image');
  e("answer = 'replace'");
  await e("$('hp75-file').onchange()");
  assert.equal(blank.get(name)[0], 8, 'the owner can replace its own image');
  await e('changeHp75Hpil(h => h.devices = 0)');
  blank.delete(name);
  await e('changeHp75Hpil(h => h.devices = 1)');
  assert.equal(e("hp75Stamp('/hp75/HDRIVE1.DAT')"), '', 'a missing image reopens blank');
}
(async () => {
  const a = tab(), b = tab();
  a('currentModel = "41cv"; keeperFollow("41cv")'); await settle();
  b('currentModel = "41cv"; keeperFollow("41cv")'); await settle();
  assert.equal(a('keeper.companion'), false);
  assert.equal(b('keeper.companion'), true);
  assert.match(b('notes.at(-1)'), /HP-41CV is also open in another tab.*printed paper/);
  b('keeperFollow("41cv")'); await settle();             /* another face of the same model */
  assert.equal(b('keeper.companion'), true);
  a('keeperLeave()'); await settle();                     /* the keeper tab leaves the model */
  assert.equal(b('keeper.companion'), false);
  assert.match(b('notes.at(-1)'), /now keeps HP-41CV.*printed paper/);
  assert.equal(b('paperKept.model'), '41cv');
  assert.equal(b('paperKept.revision'), 7);
  a('currentModel = "41cv"; keeperFollow("41cv")'); await settle();
  assert.equal(a('keeper.companion'), true);              /* now the companion */
  a('currentModel = "15c"; keeperFollow("15c")'); await settle();  /* another model: its own keeper */
  assert.equal(a('keeper.companion'), false);
  b('currentModel = "15c"; cCall = () => 0; notes.length = 0; keeperFollow("15c")'); await settle();
  assert.equal(b('keeper.companion'), true);
  assert.match(b('notes.at(-1)'), /HP-15C is also open in another tab/);
  assert.doesNotMatch(b('notes.join(" ")'), /paper/);
  a('keeperLeave()'); await settle();
  assert.equal(b('keeper.companion'), false);
  assert.doesNotMatch(b('notes.join(" ")'), /paper/);
  await discs();
  console.log('PASS: one keeper tab per model, takeover, HP-75 disc ownership and persistence');
})().catch(error => { console.error(error); process.exit(1); });
