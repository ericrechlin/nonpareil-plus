/* SPDX-License-Identifier: GPL-2.0-or-later
 * Execute production frame/loop functions and pause handlers, without a DOM. */
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync(process.argv[2] || 'web/app.js', 'utf8');
const elements = new Map();
let clock = 1000, running = true, ticks = [], looked = [], scheduled = [], cleared = [];
const context = vm.createContext({ Number, Math,
  performance: { now: () => clock },
  document: { hidden: false },
  requestAnimationFrame: fn => scheduled.push(fn),
  setInterval: () => 12, clearInterval: id => cleared.push(id),
  updateStatusLine() {}, drawFace() {}, drawPaper() {}, refreshDebugger() {}, guiseTick() {},
  paperKeepTimer: () => looked.push('paper'), hp75DiscTimer: () => looked.push('disc'),
  $: id => { if (!elements.has(id)) elements.set(id, {dataset:{}}); return elements.get(id); },
  cCall: (name, arg) => {
    if (name === 'tick') ticks.push({seconds:arg,running});
    if (name === 'running') return running;
    if (name === 'pause') running = !arg;
    if (name === 'start') running = true;
    if (name === 'stop') running = false;
    return 0;
  }
});
vm.runInContext('let lastFrame=0, currentModel="41cx", lastPaperRevision=0, lastPaperKey="";',context);
context.surface = context;
const loop = source.slice(source.indexOf('let loopToken = 0;'), source.indexOf('function updateStatusLine()'));
assert(loop.includes('function tickFrame('));
vm.runInContext(loop, context);
for (const id of ['pause','dbg-run']) {
  const start = source.indexOf(`$('${id}').onclick = () => {`);
  const end = source.indexOf('\n};', start);
  assert(start >= 0 && end > start);
  vm.runInContext(source.slice(start,end+3),context);
}
function run(code) { return vm.runInContext(code,context); }
run('startLoop()');
run('tickFrame(11000,loopToken)'); assert.equal(ticks.at(-1).seconds,10);
assert.deepEqual(looked, ['paper','disc'], 'each frame looks for printed paper and a written disc to keep');
run('tickFrame(11016,loopToken)'); assert.equal(ticks.at(-1).seconds,.016);
run('tickFrame(NaN,loopToken)'); assert.equal(ticks.at(-1).seconds,0);
run('tickFrame(Infinity,loopToken)'); assert.equal(ticks.at(-1).seconds,0);
run('tickFrame(11032,loopToken)'); assert.equal(ticks.at(-1).seconds,.016);
run('tickFrame(11000,loopToken)'); assert.equal(ticks.at(-1).seconds,0);
run('lastFrame=-Number.MAX_VALUE; tickFrame(Number.MAX_VALUE,loopToken)');
assert.equal(ticks.at(-1).seconds,0);
for (const id of ['pause','dbg-run']) {
  clock=20000; running=true; elements.get(id).onclick(); assert.equal(running,false);
  // No animation callbacks while hidden/paused; resume must start a new baseline.
  clock=80000; elements.get(id).onclick(); assert.equal(running,true);
  run('tickFrame(80016,loopToken)'); assert.equal(ticks.at(-1).seconds,.016);
}
let count=ticks.length; looked=[];
run('tickFrame(90000,loopToken-1)'); assert.equal(ticks.length,count); assert.equal(looked.length,0);
run('currentModel=null;tickFrame(90000,loopToken)'); assert.equal(ticks.length,count);
run('currentModel="41cv";stopLoop()');
clock=150000; run('ensureLoop();tickFrame(150016,loopToken)');
assert.equal(ticks.at(-1).seconds,.016); assert(cleared.includes(12));
const timer=run('statusTimer');run('ensureLoop()');assert.equal(run('statusTimer'),timer);
// Hidden: a late worker tick is made up in slices the core takes whole.
run('currentModel="41cv"; document.hidden=true; lastFrame=200000');
clock=200400; count=ticks.length; run('hiddenTick()');
const slices=ticks.slice(count).map(t=>t.seconds);
assert(slices.every(x=>x<=.1+1e-9)); assert(Math.abs(slices.reduce((a,b)=>a+b)-.4)<1e-9);
run('document.hidden=false'); count=ticks.length; run('hiddenTick()'); assert.equal(ticks.length,count);
console.log('PASS: production elapsed frames, invalid timestamps, pause/debug resume, retired/model loops');
