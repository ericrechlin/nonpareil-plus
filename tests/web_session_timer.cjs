/* SPDX-License-Identifier: GPL-2.0-or-later
 * When the page keeps its session: app.js's own sessionTimer, without a DOM. */
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync(process.argv[2] || 'web/app.js', 'utf8');
const a = source.indexOf('const SESSION_QUIET_MS'), b = source.indexOf("window.addEventListener('pagehide'");
assert(a >= 0 && b > a, 'the page keeps its session only when it is hidden or closed');
const t = vm.createContext({
  clock: 5000, saves: [], idle: 1, stored: null, notes: 0, runs: 0, changed: 0,
  performance: { now: () => t.clock }, document: { body: { addEventListener() {} } },
  pointers: new Map(), keyboardOwners: new Map(), SESSION_KEY: 'session.',
  readPreference: () => t.stored, sessionBase: () => null, sessionNotKept: () => { t.notes++; },
  cStr: (s, f) => f(s), stagedResult: (name, produce) => produce(name) ? 'state' : null,
  stateWithCardLibrary: s => s, keepSession: id => !t.full && t.saves.push(id + '@' + t.clock),
  /* the core's rule: with a key down, ten seconds from the first time it is asked (tests/held_key_state.c) */
  cCall: (name, now) => {
    if (name === 'session_changed') return t.changed;
    if (name === 'session_kept') { t.changed = t.runs; return; }   // np_set_saved: a running program goes on changing it
    if (name !== 'state_save_free') return 1;
    if (t.idle) { t.heldFrom = 0; return 1; }
    t.heldFrom ||= now;
    return now - t.heldFrom >= 10000;
  },
});
vm.runInContext("let currentModel = '15c'; const blockedSessions = new Set(), unsavedSessions = new Map(), keepOtherSessions = () => {};" + source.slice(a, b), t);
const run = code => vm.runInContext(code, t);
/* The page's 200 ms timer, for some seconds; show gives the display at each time. */
function pass(seconds, show = () => 'x') {
  const before = t.saves.length;
  for (let n = 0; n < seconds * 5; n++) { t.clock += 200; t.shown = show(t.clock); run('sessionTimer(shown)'); }
  return t.saves.length - before;
}
const key = () => run('sessionInput({isTrusted: true})');

assert.equal(pass(60, String), 0, 'nothing is kept for a calculator nobody touched');
pass(1); key();
assert.equal(pass(0.8), 0, 'not in the middle of an entry');
assert.equal(pass(1), 1, 'kept after a quiet second');
assert.equal(pass(60), 0, 'and only once');
key(); t.idle = 0;
assert.equal(pass(5), 0, 'not while a key is down, is latched or waits to be typed');
t.idle = 1;
assert.equal(pass(1), 1);
key(); t.idle = 0;
assert.equal(pass(10), 0);
assert.equal(pass(2), 1, 'a key whose release was lost: kept after ten seconds all the same');
assert.equal(pass(60), 0, 'and only once');
t.idle = 1;
let n = 0;
for (let i = 0; i < 40; i++) { key(); n += pass(0.4); }
assert.equal(n, 1, 'steady typing is kept every ten seconds');
pass(3); key();
t.runs = 1;
assert.equal(pass(1.2, String), 1, 'a running program: once for its R/S');
assert.equal(pass(299, String), 4, 'then once a minute');
t.runs = 0;
assert.equal(pass(2, () => 'result'), 1, 'its result, at once');
assert.equal(pass(300, () => 'result'), 0, 'then nothing: a stopped program is as it was kept');
t.full = true; t.changed = 1;
assert.equal(pass(60, () => 'result'), 0, 'a transient storage error');
t.full = false;
assert.equal(pass(60, () => 'result'), 1, 'retry the stopped result at the next minute');
assert.equal(pass(300, String), 0, 'a clock on the display is no program');
t.changed = 1; pass(50); key();
assert.equal(pass(60), 1, 'a key shortly before the minute: one save, not two');
key(); pass(1.2, () => 'result');
n = pass(300, now => String(Math.floor(now / 3000)));
assert(n >= 2 && n <= 11, 'a program that pauses to show numbers: twice a minute at most, not ' + n);
pass(40, () => 'end'); key(); t.stored = 'another tab wrote';
assert.equal(pass(3, () => 'end'), 0); assert.equal(t.notes, 1, 'another tab keeps this calculator');
t.stored = null; run("blockedSessions.add('15c')"); key();
assert.equal(pass(3, () => 'end'), 0, 'a stored session that did not open is left alone');
key(); run("currentModel = '41cx'");
assert.equal(pass(3, () => 'end'), 0, "a key pressed on another calculator is not this one's");
run("unsavedSessions.set('34c', 'opened'); currentModel = '34c'"); t.full = true;
assert.equal(pass(3, () => 'opened'), 0);
t.full = false;
assert.equal(pass(60, () => 'opened'), 1, 'what is not stored is tried again without a key');
run("unsavedSessions.delete('34c')");
assert.equal(pass(120, () => 'opened'), 0, 'and is kept once');
run("unsavedSessions.set('35', 'opened'); currentModel = '35'");
assert.equal(pass(3, () => 'opened'), 1, 'a state the user opened is kept without a key');
console.log('web session timer: ok');
