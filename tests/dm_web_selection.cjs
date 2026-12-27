// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the web variant menu and staging code with host-side DOM and WASM adapters.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const [appFile, assets] = process.argv.slice(2);
const source = fs.readFileSync(appFile, 'utf8');
const models = JSON.parse(fs.readFileSync(path.join(assets, 'models.json'))).models;
function frontendFunction(name) {
  const match = source.match(new RegExp(`^(?:async )?function ${name}\\([^]*?^}`, 'm'));
  assert.ok(match, `Missing frontend function ${name}`);
  return match[0];
}
class Option {
  constructor(text, value) { Object.assign(this, {text, value}); }
}
const menu = {replaceChildren(...options) { this.options = options; }};
const preferences = new Map();
const staged = new Map();
const calls = [];
const failures = [];
let backRepaints = 0;
const context = vm.createContext({
  $, document: {createElement: () => ({})}, Option, TextDecoder,
  modelFiles: models, splitLayout: true, modelGeneration: 0, currentModel: '', currentSkin: '',
  writePreference: (key, value) => preferences.set(key, value),
  removePreference: key => preferences.delete(key),
  readPreference: key => preferences.get(key) ?? null,
  M: {FS: {mkdirTree() {}, analyzePath: target => ({exists: staged.has(target)}), writeFile: (target, bytes) => staged.set(target, bytes)}},
  fetchCalculatorAsset: async url => fs.readFileSync(path.join(assets, decodeURIComponent(url))),
  text: name => {
    assert.equal(name, 'title');
    return models.find(model => model.id === context.currentModel).title;
  },
  cStr: (value, call) => call(value),
  cCall: (name, value) => { calls.push([name, value]); return 1; },
  releaseInputs() {}, applyCompact() {}, applyOrientationLock() {}, applyZoom() {}, drawFace() {},
  configureOverlayMenu() {}, configureSkinSelector() {}, updateStatusLine() {}, refreshHp75Screen() {},
  requestAnimationFrame: task => task(), renderBackTab: () => { backRepaints++; },
  note: message => { if (message.includes('failed')) failures.push(message); },
  openModel: async (id, skin) => {
    await context.switchSkin(id, skin);
    return context.currentModel === id && context.currentSkin === skin;
  }
});
context.surface = context;  // The page owns the view until On top moves it.
function $(id) {
  if (id === 'model-short') return {};   // the model's short name in the top bar
  assert.equal(id, 'variant-select');
  return menu;
}
const firmware = source.match(/^const FIRMWARE_NCDS = [^]*?};$/m);
const variantPreference = source.match(/^const VARIANT_CHOICE = .*;$/m);
assert.ok(firmware);
assert.ok(variantPreference);
assert.ok(source.includes("$('variant-select').onchange = selectVariant;"));
const functions = ['manifestEntry', 'appearanceVariants', 'pacFamily', 'adaptiveSkins', 'knownSkin', 'skinFiles',
  'skinDirectory', 'stageFace', 'switchSkin', 'stockShipped', 'defaultSkin', 'skinFor', 'variantFor',
  'configureVariantSelector', 'selectVariant', 'modelTitle', 'modelName', 'updateModelTitle'];
const skinPreference = source.match(/^const SKIN_CHOICE = .*;$/m);
assert.ok(skinPreference);
vm.runInContext([firmware[0], variantPreference[0], skinPreference[0],
  ...functions.map(frontendFunction)].join('\n'), context);

async function main() {
  const voyagers = ['10c', '11c', '12c', '15c', '16c'];
  const styled = [...voyagers, '41cx'];   // the models with DM Style
  assert.deepEqual(models.filter(m => m.appearance_variants?.some(v => v.variant === 'dmstyle'))
    .map(m => m.id).sort(), [...styled].sort());
  for (const id of styled) {
    const entry = models.find(m => m.id === id);
    context.currentModel = id;
    context.currentSkin = context.defaultSkin(id);
    assert.equal(context.currentSkin, 'adaptive');
    context.configureVariantSelector();
    assert.equal(menu.disabled, false);
    assert.ok(menu.options.find(option => option.value === '' && option.selected));
    assert.ok(menu.options.find(option => option.value === 'dmstyle' && option.text === 'DM Style'));
    assert.equal(context.variantFor(id), null);

    menu.value = 'dmstyle';
    const repaintsBefore = backRepaints;
    await context.selectVariant();
    assert.deepEqual(failures, []);
    assert.equal(backRepaints, repaintsBefore + 1, 'a face switch repaints an open back label');
    assert.equal(context.document.title, 'HP-' + entry.title + ' — nonpareil-web');
    const directory = `/faceplates/${id}-dmstyle`;
    const kml = `${directory}/${id}.kml`;
    assert.deepEqual(calls.at(-1), ['select_skin', kml]);
    assert.match(staged.get(kml).toString(), /^\s*dmstyle$/m);
    for (const name of entry.firmware)
      assert.ok(staged.has(`/calculators/${id}/${name}`), `Missing shared firmware ${name}`);
    // The Voyagers' DM Style keeps the default faces; the HP-41CX's has its own.
    const dm = entry.appearance_variants.find(v => v.variant === 'dmstyle');
    for (const name of dm.files.filter(name => name !== id + '.kml' && !name.endsWith('.ncd')))
      assert.ok(staged.has(`${directory}/${name}`), `Missing ${id} asset ${name}`);
    assert.equal(context.variantFor(id), 'dmstyle');
    assert.ok(menu.options.find(option => option.value === 'dmstyle' && option.selected));

    menu.value = '';
    await context.selectVariant();
    assert.deepEqual(failures, []);
    assert.equal(context.currentSkin, 'adaptive');
    assert.equal(context.document.title, 'HP-' + entry.title + ' — nonpareil-web');
    assert.equal(context.variantFor(id), null);
  }
  console.log('Web DM Style menu and skin staging: PASS');
}
main().catch(error => { console.error(error); process.exitCode = 1; });
