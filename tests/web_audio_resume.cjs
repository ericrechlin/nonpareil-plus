/* SPDX-License-Identifier: GPL-2.0-or-later
 * A phone's browser does not take a finger going down as the gesture that may start sound, and it
 * suspends sound for a call or a locked screen. The page's sound, once on, must be started again
 * at the next click or key while it is not running. app.js's own startAudio, without a DOM. */
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync(process.argv[2] || 'web/app.js', 'utf8');
const a = source.indexOf('function startAudio(event) {'), b = source.indexOf('function setAudio(on) {');
assert(a >= 0 && b > a);
const listened = [];
const t = vm.createContext({
  M: {}, Promise, listened, resumes: 0, state: 'suspended', allow: '1', supported: true,
  document: { body: { addEventListener: type => listened.push(type) } },
  readPreference: () => t.allow, beepSupported: () => t.supported,
});
vm.runInContext(`const ALLOW_BEEP = 'nonpareil.allowBeep';
  let audio = { ctx: null, on: false };
  /* the browser's context: created suspended, running only once resume() is allowed */
  function setAudio(on) { audio.on = on; audio.ctx = { get state() { return state; }, resume() { resumes++; return Promise.resolve(); } }; }
` + source.slice(a, b), t);
const run = code => vm.runInContext(code, t);
const event = { isTrusted: true };
t.event = event;

run('startAudio(event)');                       /* the finger goes down: sound is set up, not yet running */
assert.equal(run('audio.on'), true);
assert.equal(t.resumes, 0);
run('startAudio(event)');                       /* the finger lifts: a gesture, so the sound is started */
assert.equal(t.resumes, 1, 'sound that is on but suspended is resumed at the next gesture');
t.state = 'running';
run('startAudio(event)');
assert.equal(t.resumes, 1, 'running sound is left alone');
t.state = 'interrupted';                        /* a call, or the screen locked */
run('startAudio(event)');
assert.equal(t.resumes, 2);
t.allow = '0';                                  /* Allow beep off: nothing is started */
run('startAudio(event)');
assert.equal(t.resumes, 2);
t.allow = '1';
t.event = { isTrusted: false };                 /* a scripted event is no gesture */
run('startAudio(event)');
assert.equal(t.resumes, 2);
assert(listened.includes('pointerup') && listened.includes('click') && listened.includes('keydown'), listened.join());
console.log('web audio resume: ok');
