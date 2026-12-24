/* SPDX-License-Identifier: GPL-2.0-or-later
 * "Clock from the computer": one setting for the HP-41 and the HP-75. Runs the production
 * functions and change handler from web/app.js, without a DOM. */
const fs = require('node:fs');
const vm = require('node:vm');
const assert = require('node:assert/strict');
const source = fs.readFileSync(process.argv[2] || 'web/app.js', 'utf8');
const start = source.indexOf('const HOST_CLOCK_PREFERENCE');
const end = source.indexOf('/* With a Panamatik', start);
assert(start >= 0 && end > start);
const change = source.indexOf("$('host-clock').onchange");
assert(change >= 0);
const code = source.slice(start, end) + source.slice(change, source.indexOf('\n};', change) + 3);

/* One page load over the stored preferences; the core starts with both clocks on. */
function load(store) {
  const box = {}, clocks = { hp41_host_clock: 1, hp75_host_clock: 1 };
  const context = vm.createContext({
    $: () => box,
    cCall: (name, arg) => { if (arg >= 0) clocks[name] = arg; return clocks[name]; },
    readPreference: key => (key in store ? store[key] : null),
    writePreference: (key, value) => { store[key] = value; }
  });
  vm.runInContext(code + 'applyHostClock();', context);
  return { box, clocks };
}
function check(page, on) {
  assert.equal(page.clocks.hp41_host_clock, on ? 1 : 0);
  assert.equal(page.clocks.hp75_host_clock, on ? 1 : 0);
  assert.equal(page.box.checked, on);
}
for (const hp41 of [null, '0', '1']) {
  for (const hp75 of [null, '0', '1']) {
    const store = {};
    if (hp41 !== null) store['nonpareil.hp41.hostClock'] = hp41;
    if (hp75 !== null) store['nonpareil.hp75.hostClock'] = hp75;
    const on = hp41 !== '0' && hp75 !== '0';
    check(load(store), on);
    assert.equal(store['nonpareil.hostClock'], on ? '1' : '0');
  }
}
/* The stored choice wins over an earlier one. */
check(load({ 'nonpareil.hostClock': '1', 'nonpareil.hp41.hostClock': '0' }), true);
/* The checkbox reaches both clocks, and the next load keeps the choice. */
const store = {};
for (const on of [false, true, false]) {
  const page = load(store);
  page.box.checked = on;
  page.box.onchange();
  check(page, on);
  check(load(store), on);
}
console.log('PASS clock from the computer: one setting, earlier values carried over');
