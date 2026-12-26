/* SPDX-License-Identifier: GPL-2.0-or-later
 * A module file picked from the computer keeps whatever name it has there ("ZENROM (1).mod",
 * "HP-41 Advantage.mod"). The page stores it under a plain name of its own, one that the kept
 * session accepts again after a reload. app.js's own functions, without a DOM. */
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync(process.argv[2] || 'web/app.js', 'utf8');
const slice = (from, to) => {
  const a = source.indexOf(from), b = source.indexOf(to, a);
  assert(a >= 0 && b > a, from);
  return source.slice(a, b);
};
const code = slice('let dependencySerial = 0;', '/* 0.16 HP-41 module changes') +
  slice('function moduleFileName(', '\n}\n') + '\n}\n' +
  slice('async function plugModule(', '/* Report adaptations after a restore');
const kept = /const match = typeof path === 'string' && (\/.*\/)\.exec\(path\);/.exec(source);
assert(kept, 'the kept session\'s module path rule');
const sessionPath = vm.runInNewContext(kept[1]);
const rule = /^const DEPENDENCY_NAME = (\/.*\/[a-z]*);/m.exec(source);
assert(rule && source.includes('!DEPENDENCY_NAME.test(match[1])'), 'the kept session\'s file name rule');
const sessionName = vm.runInNewContext(rule[1]);

async function plug(name) {
  const files = new Map(), installed = [], refused = [];
  const t = vm.createContext({
    M: { FS: { mkdirTree() {}, rmdir() {}, writeFile: (path, data) => files.set(path, data) } },
    $: () => ({ value: '1' }), files, installed, refused,
    modulePorts: () => [null, null, null, null],
    withStaged: (n, data, fn) => fn('/stage/x'),
    modulePreview: () => ({ ok: true, text: 'Nothing in memory is lost.' }),
    MODULE_INSTALL: 0, NOTHING_LOST: 'Nothing in memory is lost.',
    cStr: (s, fn) => fn(s),
    cCall: (what, path, port) => { installed.push(path); return files.has(path) ? 1 : 0; },
    stageUnlink: path => files.delete(path),
    moduleRefused: async (title, message) => { refused.push(title + ': ' + message); },
    refreshCapabilities() {}, text: () => 'refused by the core',
  });
  const note = await vm.runInContext(code + `\nplugModule(${JSON.stringify(name)}, new Uint8Array(4), 0)`, t);
  return { note, installed, refused, files };
}

(async () => {
  for (const name of ['ZENROM.MOD', 'ZENROM (1).mod', 'HP-41 Advantage.mod', 'M\u00f3dulo.mod', '.hidden.mod', '-x.mod']) {
    const r = await plug(name);
    assert.deepEqual(r.refused, [], name);
    assert.equal(r.note, 'Module ' + name + ' loaded into port 1.');
    assert.equal(r.installed.length, 1);
    assert.match(r.installed[0], sessionPath, name + ' is stored as ' + r.installed[0]);
    assert.match(sessionPath.exec(r.installed[0])[1], sessionName, name + ' is stored as ' + r.installed[0]);
    assert(r.files.has(r.installed[0]));
  }
  /* A plain name is stored as it is. */
  assert.match((await plug('ZENROM.MOD')).installed[0], /\/ZENROM\.MOD$/);
  console.log('web module names: ok');
})().catch(error => { console.error(error); process.exit(1); });
