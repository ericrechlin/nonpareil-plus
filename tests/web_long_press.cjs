/* SPDX-License-Identifier: GPL-2.0-or-later
 * A long press latches a key. A page that stood still runs the overdue timer before it is told of
 * the finger that went up meanwhile. Runs armLongPress and cancelLongPress from web/app.js. */
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync(process.argv[2] || 'web/app.js', 'utf8');
const start = source.indexOf('const LONG_PRESS_MS');
const end = source.indexOf('/* Pointers that went down on an OFF/ON switch. */', start);
assert(start >= 0 && end > start);

/* A finger down at 0 and up at `up`. The page stands still in each [from, to] of `stops`; after one the
 * due timers run first, and the finger's event 5 ms later. Returns when the key latched, or null. */
function press(up, stops) {
  let now = 0, next = 1, latched = null;
  const timers = new Map(), pointers = new Map([[7, 0]]);
  const context = vm.createContext({
    performance: { now: () => now },
    setTimeout: (run, ms) => { timers.set(next, { run, due: now + ms }); return next++; },
    clearTimeout: id => timers.delete(id),
    currentModel: '41cx', pointers,
    cCall: name => { if (name === 'pointer_hold') latched ??= now; }
  });
  vm.runInContext(source.slice(start, end) + 'armLongPress(7, 0, LONG_PRESS_MS, 0);', context);
  const awake = t => { for (const [from, to] of stops) if (t >= from && t < to) return to; return t; };
  const told = awake(up) === up ? up : awake(up) + 5;
  for (; now < 10000; now++) {
    if (awake(now) !== now) continue;
    for (const [id, timer] of [...timers])
      if (timer.due <= now) { timers.delete(id); timer.run(); }
    if (now >= told && pointers.has(7)) { pointers.delete(7); context.cancelLongPress(7); }
  }
  return latched;
}
assert.equal(press(60, []), null, 'a tap');
assert.equal(press(450, []), null, 'a slow tap');
assert.equal(press(1000, []), 500, 'a long press');
assert.equal(press(60, [[20, 620]]), null, 'a tap, the page held for 600 ms');
assert.equal(press(60, [[20, 1520]]), null, 'a tap, the page held for 1.5 s');
const held = press(2000, [[20, 620]]);
assert(held >= 620 && held <= 700, `a long press, the page held for 600 ms: latched at ${held}`);
/* A page that is always late: held 600 ms of every 660. */
const stops = Array.from({ length: 15 }, (_, i) => [20 + 660 * i, 620 + 660 * i]);
assert(press(6000, stops) !== null, 'a long press on a page that is always late');
console.log('PASS long press: a tap on a page that stood still does not latch its key');
