/* SPDX-License-Identifier: GPL-2.0-or-later */
// @ts-check
/* Nonpareil WASM frontend.  See web/index.html for the GPL-2 notice.
 *
 * The page loads the Emscripten module (nonpareil_js.js, EXPORT_NAME
 * Nonpareil), stages calculator assets into MEMFS and drives the same
 * C core as the Win32 and Android frontends through native/web.c. */

'use strict';
// The About dialog shows the release version (version.js, generated from ./VERSION).
{ const b = document.getElementById('build-info'); if (b && window.NP_VERSION) b.textContent = 'nonpareil-web ' + window.NP_VERSION; }

let M = null;             // Emscripten module instance
let currentModel = null;  // model id string
let currentSkin = '';     // '' = stock skin, else variant name
let bundledCardInventory = null; // models.json card_pacs runtime inventory
let modelFiles = [];      // prepared model manifest entries
let lastFrame = 0;
let audio = { ctx: null, node: null, gain: null, buffer: 0, on: false, module: null, turn: 0 };

// Only the view changes windows. Storage, downloads and the emulator belong
// to the tab, even while another document supplies input and animation frames.
let surface = window;
const viewBindings = [];
function bindView(start) {
  viewBindings.push({start, stop: start()});
}
function onResize(callback) {
  bindView(() => {
    surface.addEventListener('resize', callback);
    return () => surface.removeEventListener('resize', callback);
  });
}
function observeSize(callback, ...elements) {
  bindView(() => {
    const observer = new surface.ResizeObserver(callback);
    for (const element of elements) observer.observe(element);
    return () => observer.disconnect();
  });
}
function viewInterval(callback, ms) {
  bindView(() => {
    const timer = surface.setInterval(callback, ms);
    return () => surface.clearInterval(timer);
  });
}
function inputTime(event) {
  return event.timeStamp + (surface.performance.timeOrigin - performance.timeOrigin);
}

/** The page's elements are looked up by id and used as the input, canvas, select or dialog they are
 *  in index.html; `any` keeps the checker from demanding a cast at each of the ~200 uses.
 *  @param {string} id @returns {any} */
const $ = (id) => surface.document.getElementById(id);
const onTop = $('on-top');
onTop.hidden = window !== top || !window.documentPictureInPicture?.requestWindow;

/* Preferences are optional: private/embedded contexts can deny storage,
 * and writes can exhaust quota. Neither may interrupt a core transaction. */
function readPreference(key) {
  try { return window.localStorage.getItem(key); }
  catch (error) { return null; }
}
function writePreference(key, value) {
  try { window.localStorage.setItem(key, value); return true; }
  catch (error) { return false; }
}
function removePreference(key) {
  try { window.localStorage.removeItem(key); }
  catch (error) { /* as writePreference */ }
}

/* ---- Bridge helpers -------------------------------------------------- */

function cCall(name, ...args) {
  const fn = M['_npw_' + name];
  if (!fn)
    throw new Error('bridge function npw_' + name + ' missing');
  return fn(...args);
}

/* Allocate a UTF-8 string for the duration of one call. */
function withStr(text, fn) {
  const bytes = M.lengthBytesUTF8(text) + 1;
  const ptr = M._malloc(bytes);
  try {
    M.stringToUTF8(text, ptr, bytes);
    return fn(ptr);
  } finally {
    M._free(ptr);
  }
}

const cStr = (text, fn) => withStr(text, fn);

/* Text-returning bridge calls copy out immediately (bridge storage is
 * only valid until the next call). */
function text(name, ...args) {
  return M.UTF8ToString(cCall(name, ...args));
}

/* Module titles, program labels and the ALPHA register hold calculator
 * character bytes (Latin-1 range), not UTF-8.  Like the Android
 * bridge's latin1_string(), every byte maps to exactly one code unit:
 * no UTF-8 heuristic, so adjacent high bytes (e.g. 0xC2 0xA3) stay
 * two characters instead of collapsing into one. */
function latin1FromPointer(ptr) {
  if (!ptr)
    return '';
  let end = ptr;
  while (M.HEAPU8[end])
    end++;
  let out = '';
  for (let i = ptr; i < end; i++)
    out += String.fromCharCode(M.HEAPU8[i]);
  return out;
}

function latin1(name, ...args) {
  return latin1FromPointer(cCall(name, ...args));
}

/* Write a byte string (one char per byte, <= 0xff) for register-style
 * APIs that take raw bytes rather than UTF-8. */
function withBytes(string, fn) {
  const bytes = new Uint8Array(string.length + 1);
  for (let i = 0; i < string.length; i++) {
    const code = string.charCodeAt(i);
    if (code > 0xff)
      throw new Error('character out of byte range');
    bytes[i] = code;
  }
  const ptr = M._malloc(bytes.length);
  try {
    M.HEAPU8.set(bytes, ptr);
    return fn(ptr);
  } finally {
    M._free(ptr);
  }
}

function download(name, bytes, mime) {
  const url = URL.createObjectURL(new Blob([bytes], { type: mime || 'application/octet-stream' }));
  const a = document.createElement('a');
  a.href = url;
  a.download = name;
  document.body.appendChild(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 5000);
}

/* Size is checked from File.size BEFORE any read, and a failed read
 * resolves null instead of leaving the promise pending. */
function pickFile(accept, maxBytes) {
  return new Promise((resolve) => {
    const input = document.createElement('input');
    input.type = 'file';
    if (accept)
      input.accept = accept;
    input.oncancel = () => resolve(null);
    input.onchange = () => {
      const file = input.files && input.files[0];
      if (!file)
        return resolve(null);
      if (maxBytes && file.size > maxBytes) {
        note('File is larger than ' + (maxBytes >> 10) + ' KiB; not read.');
        return resolve(null);
      }
      file.arrayBuffer().then(
        (buffer) => resolve({ name: file.name, data: new Uint8Array(buffer) }),
        () => {
          note('Could not read ' + file.name + '.');
          resolve(null);
        });
    };
    input.click();
  });
}

/* pickFile plus per-artifact size limits and a model-generation guard:
 * a file chosen while another model was active is never applied to the
 * new calculator after the await. */
const UPLOAD_LIMITS = {
  '.nst,.xml': 64 * 1024 * 1024,  /* states: RAM images grow large */
  '.crd,.card,.prog,.txt,.dat,.xml': 1024 * 1024,
  '.txt,.lst,.prog,.11c,.12c,.15c,.16c': 256 * 1024,               /* program listings */
  '.mod,.mod1,.bin': 8 * 1024 * 1024,
  '.mod,.mod1,.bin,.rom': 8 * 1024 * 1024,   /* From file…: a module or a ROM image */
  '.raw': 8 * 1024 * 1024,
  '.dmp,.bin': 8 * 1024 * 1024,
  '.lod,.zip': 128 * 1024 * 1024,
};
async function pickModelFile(accept) {
  const generation = modelGeneration;
  const file = await pickFile(accept, UPLOAD_LIMITS[accept] || 1024 * 1024);
  if (!file)
    return null;
  if (generation !== modelGeneration) {
    note('Calculator changed while the file was selected; not applied.');
    return null;
  }
  return file;
}

/* ---- MEMFS staging --------------------------------------------------- */
/* Created at boot so the first export or trace works before any upload.
 * Every helper removes what it wrote, so repeated imports cannot leak
 * staged files or generated sidecars. */

const STAGE = '/stage';

function ensureStage() {
  try { M.FS.mkdir(STAGE); } catch (e) { /* exists */ }
}

function stagePath(name) {
  return STAGE + '/' + name.replace(/[^\w.\-]+/g, '_');
}

function stageUnlink(path) {
  try { M.FS.unlink(path); } catch (e) { /* already gone */ }
}

function stageWrite(name, data) {
  ensureStage();
  const path = stagePath(name);
  M.FS.writeFile(path, data);
  return path;
}

/* Stage data, run fn(path), always remove the file afterwards. */
function withStaged(name, data, fn) {
  const path = stageWrite(name, data);
  try {
    return fn(path);
  } finally {
    stageUnlink(path);
  }
}

/* Imported module sources remain available to native XML snapshots. Unique
 * directories prevent a later upload from changing an earlier saved session.
 * Bound retained bytes explicitly; failed imports remove their entire batch. */
let dependencySerial = 0;
let dependencyBytes = 0;
const DEPENDENCY_LIMIT = 256 * 1024 * 1024;
/* A file's own name, without a folder; spaces and brackets are common in the names of modules. */
const DEPENDENCY_NAME = /^[^./\\\x00-\x1f\x7f][^/\\\x00-\x1f\x7f]*$/;
function retainDependencies(files, use) {
  const names = new Set();
  let bytes = 0;
  for (const file of files) {
    if (!DEPENDENCY_NAME.test(file.name) ||
        names.has(file.name.toLowerCase()))
      throw new Error('Unsafe or duplicate bundle filename: ' + file.name);
    names.add(file.name.toLowerCase());
    bytes += file.data.length;
  }
  if (dependencyBytes + bytes > DEPENDENCY_LIMIT)
    throw new Error('Session module storage is full; export your session before reloading.');
  const dir = '/dependencies/' + (++dependencySerial);
  M.FS.mkdirTree(dir);
  let kept = false;
  try {
    for (const file of files) M.FS.writeFile(dir + '/' + file.name, file.data);
    kept = !!use(dir);
    if (kept) dependencyBytes += bytes;
    return kept;
  } finally {
    if (!kept) {
      for (const file of files) stageUnlink(dir + '/' + file.name);
      M.FS.rmdir(dir);
    }
  }
}
/* 0.16 HP-41 module changes (doc/native/hp41-module-memory.md) are made with
 * the calculator off, as on a real HP-41: Continuous Memory is kept except
 * what a removed or moved module held. The shared core words what a change
 * loses (np_module_change_preview) and applies the port rules
 * (hp41_ports.c); the page only asks. */
const MODULE_INSTALL = 0, MODULE_REMOVE = 1, MODULE_MOVE = 2;
const NOTHING_LOST = 'Nothing in memory is lost.';
const POWER_CYCLE = 'The calculator is turned off for the change and on again, as on a real HP-41.';
function modulePreview(op, port, to, path) {
  const ok = path ? cStr(path, p => cCall('module_preview', op, port, to, p))
                  : cCall('module_preview', op, port, to, 0);
  return {ok: !!ok, text: text('module_message')};
}
/* Port n's module name, or null when it is empty (npw_module_names). */
function modulePorts() {
  const ports = [null, null, null, null];
  for (const line of latin1('module_names').split('\n')) {
    const match = /^Port ([1-4]): (.*)$/.exec(line);
    if (match && match[2] !== 'empty') ports[Number(match[1]) - 1] = match[2];
  }
  return ports;
}
/* One line a port, with the buttons for the module in it. The buttons carry no text of their own,
 * so the list still reads as the core's report. */
function showModulePorts(report) {
  const ports = modulePorts();
  const lines = report.split('\n').filter(Boolean).map(line => {
    const row = document.createElement('div');
    row.className = 'port-row';
    const name = document.createElement('span');
    name.textContent = line + '\n';
    row.append(name);
    const match = /^Port ([1-4]):/.exec(line), port = match ? Number(match[1]) : 0;
    if (port && ports[port - 1]) {
      row.dataset.port = String(port);
      for (const [kind, label, target] of [['up', 'Move up', 'module-up'], ['down', 'Move down', 'module-down'],
                                           ['unplug', 'Unplug', 'module-remove']]) {
        const button = document.createElement('button');
        button.type = 'button';
        button.className = 'port-' + kind;
        button.setAttribute('aria-label', label + ' ' + ports[port - 1] + ' (port ' + port + ')');
        button.title = label;
        button.onclick = () => { $('module-port').value = String(port); fillModuleSelect(); $(target).click(); };
        row.append(button);
      }
    }
    return row;
  });
  $('module-ports').replaceChildren(...lines);
}
/* Show the core's reason in a dialog that persists across status refreshes. */
async function moduleRefused(title, message) {
  const generation = modelGeneration;
  const dialog = $('confirm-dialog');
  // A module download can finish while another confirmation is open.
  while (dialog.open)
    await new Promise(resolve => dialog.addEventListener('close', resolve, {once: true}));
  if (generation !== modelGeneration) return;
  await confirmAction(title,
    (message || 'The module change failed.') +
    '\n\nYour current port configuration was preserved.', [], 'OK');
}

/* A module file's name as this page stores it. */
function moduleFileName(name) {
  return name.replace(/[^A-Za-z0-9_.-]+/g, '_').replace(/^[^A-Za-z0-9_]/, '_') || 'module';
}
/** What the core reads in a module's file, as a state names it, or null.
 * @returns {{digest: string, title: string} | null} */
function moduleIdentity(path) {
  const [digest, title = ''] = cStr(path, p => text('module_identity', p)).split('\n');
  return digest ? {digest, title} : null;
}
/* Plug name into the port chosen in #module-port, replacing what is there.
 * A plug into an empty port asks only when something is lost; a replace
 * always asks. Resolves to the note to show, or null when nothing changed. */
async function plugModule(name, data, generation) {
  const port = parseInt($('module-port').value, 10);
  const current = modulePorts()[port - 1];
  let preview;
  try {
    preview = withStaged(name, data, p => modulePreview(MODULE_INSTALL, port, 0, p));
  } catch (error) { await moduleRefused('Cannot load ' + name, error.message); return null; }
  if (!preview.ok) { await moduleRefused('Cannot load ' + name + ' into port ' + port, preview.text); return null; }
  if (current || preview.text !== NOTHING_LOST) {
    const title = current ? 'Replace ' + current + ' in port ' + port + ' with ' + name + '?'
                          : 'Plug ' + name + ' into port ' + port + '?';
    if (!await confirmAction(title, preview.text + '\n\n' + POWER_CYCLE,
        [{id: 'confirm-module', label: current ? 'Replace' : 'Plug in', value: true}])) return null;
    if (generation !== modelGeneration) { note('Calculator changed; ' + name + ' not loaded.'); return null; }
  }
  let ok = false;
  /* The file keeps its own name in the messages; the page's copy has a plain one ("ZENROM (1).mod"
   * is ZENROM_1_.mod), which the kept session takes back after a reload. */
  const stored = moduleFileName(name);
  try {
    ok = retainDependencies([{name: stored, data}], dir =>
      cStr(dir + '/' + stored, p => cCall('module_install', p, port)));
  } catch (error) { await moduleRefused('Cannot load ' + name, error.message); return null; }
  if (!ok) { await moduleRefused('Cannot load ' + name + ' into port ' + port, text('module_message')); return null; }
  refreshCapabilities();
  const free = modulePorts().indexOf(null);
  if (free >= 0) $('module-port').value = String(free + 1);
  return 'Module ' + name + ' loaded into port ' + port + '.';
}
/* Report adaptations after a restore or V41 import, as on Win32. */
function showStateNotice(title) {
  const notice = text('state_notice');
  if (notice) confirmAction(title, notice, [], 'OK');
}

/* Run an export-producing operation, read the result, remove it. */
function stagedResult(name, produce) {
  ensureStage();
  const path = stagePath(name);
  try {
    if (!produce(path))
      return null;
    return M.FS.readFile(path);
  } finally {
    stageUnlink(path);
  }
}

/* ---- Bounded ZIP bundles --------------------------------------------- */
/* Minimal, dependency-free ZIP support for portable V41 LOD bundles:
 * stored entries for export, stored+deflate extraction for import, with
 * hard entry/count/size bounds. */

const ZIP_MAX_ENTRIES = 256;
const ZIP_MAX_TOTAL = 128 * 1024 * 1024;
const ZIP_MAX_ENTRY = 64 * 1024 * 1024;

const CRC_TABLE = (() => {
  const table = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++)
      c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
    table[n] = c >>> 0;
  }
  return table;
})();

function crc32(bytes) {
  let crc = 0xffffffff;
  for (let i = 0; i < bytes.length; i++)
    crc = CRC_TABLE[(crc ^ bytes[i]) & 0xff] ^ (crc >>> 8);
  return (crc ^ 0xffffffff) >>> 0;
}

/* files: [{name, data}] -> ZIP bytes (all entries stored). */
function zipCreate(files) {
  const encoder = new TextEncoder();
  const chunks = [];
  const central = [];
  let offset = 0;
  for (const file of files) {
    if (file.name.length > 255 || file.data.length > ZIP_MAX_ENTRY)
      throw new Error('ZIP entry too large: ' + file.name);
    const nameBytes = encoder.encode(file.name);
    const crc = crc32(file.data);
    const header = new DataView(new ArrayBuffer(30));
    header.setUint32(0, 0x04034b50, true);
    header.setUint16(4, 20, true);      /* version needed */
    header.setUint16(6, 0, true);       /* flags */
    header.setUint16(8, 0, true);       /* method: stored */
    header.setUint16(10, 0, true);      /* time */
    header.setUint16(12, 0x21, true);   /* date: 1980-01-01 */
    header.setUint32(14, crc, true);
    header.setUint32(18, file.data.length, true);
    header.setUint32(22, file.data.length, true);
    header.setUint16(26, nameBytes.length, true);
    header.setUint16(28, 0, true);
    chunks.push(new Uint8Array(header.buffer), nameBytes, file.data);
    const entry = new DataView(new ArrayBuffer(46));
    entry.setUint32(0, 0x02014b50, true);
    entry.setUint16(4, 20, true);
    entry.setUint16(6, 20, true);
    entry.setUint16(8, 0, true);
    entry.setUint16(10, 0, true);
    entry.setUint16(12, 0, true);
    entry.setUint16(14, 0x21, true);
    entry.setUint32(16, crc, true);
    entry.setUint32(20, file.data.length, true);
    entry.setUint32(24, file.data.length, true);
    entry.setUint16(28, nameBytes.length, true);
    entry.setUint32(42, offset, true);
    central.push(new Uint8Array(entry.buffer), nameBytes);
    offset += 30 + nameBytes.length + file.data.length;
  }
  const eocd = new DataView(new ArrayBuffer(22));
  eocd.setUint32(0, 0x06054b50, true);
  eocd.setUint16(8, files.length, true);
  eocd.setUint16(10, files.length, true);
  const centralSize = central.reduce((sum, chunk) => sum + chunk.length, 0);
  /* EOCD layout: offset 12 = central directory SIZE, offset 16 = its
   * start offset (the two were previously swapped, producing archives
   * no standard reader accepts). */
  eocd.setUint32(12, centralSize, true);
  eocd.setUint32(16, offset, true);
  const total = offset + centralSize + 22;
  const out = new Uint8Array(total);
  let position = 0;
  for (const chunk of [...chunks, ...central, new Uint8Array(eocd.buffer)]) {
    out.set(chunk, position);
    position += chunk.length;
  }
  return out;
}

/* Streaming inflate capped at the declared size: chunks are consumed
 * as they arrive, the reader is cancelled as soon as the budget is
 * exceeded, and the result must match the declared size exactly, so a
 * zip bomb never materializes in memory before rejection. */
async function inflateRaw(data, expectedSize) {
  if (expectedSize > ZIP_MAX_ENTRY)
    throw new Error('decompressed size exceeds budget');
  const stream = new Blob([data]).stream().pipeThrough(
    new DecompressionStream('deflate-raw'));
  const reader = stream.getReader();
  const chunks = [];
  let produced = 0;
  try {
    for (;;) {
      const { done, value } = await reader.read();
      if (done)
        break;
      produced += value.length;
      if (produced > expectedSize)
        throw new Error('decompressed data exceeds declared size');
      chunks.push(value);
    }
  } finally {
    reader.cancel().catch(() => {});
  }
  if (produced !== expectedSize)
    throw new Error('decompressed data shorter than declared size');
  const out = new Uint8Array(produced);
  let position = 0;
  for (const chunk of chunks) {
    out.set(chunk, position);
    position += chunk.length;
  }
  return out;
}

/* ZIP bytes -> [{name, data}] with hard bounds; rejects encrypted and
 * ZIP64 archives and any entry that would exceed the budget. */
async function zipExtract(bytes, maxEntries = ZIP_MAX_ENTRIES, maxTotal = ZIP_MAX_TOTAL, maxEntry = ZIP_MAX_ENTRY) {
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const findEocd = () => {
    for (let i = bytes.length - 22; i >= Math.max(0, bytes.length - 66000); i--)
      if (view.getUint32(i, true) === 0x06054b50 &&
          i + 22 + view.getUint16(i + 20, true) === bytes.length)
        return i;
    return -1;
  };
  const eocd = findEocd();
  if (eocd < 0)
    throw new Error('not a ZIP archive');
  const count = view.getUint16(eocd + 10, true);
  if (view.getUint16(eocd + 4, true) || view.getUint16(eocd + 6, true) ||
      count !== view.getUint16(eocd + 8, true))
    throw new Error('spanned ZIP archives are not supported');
  if (count > maxEntries)
    throw new Error('too many ZIP entries');
  let position = view.getUint32(eocd + 16, true);
  const centralEnd = position + view.getUint32(eocd + 12, true);
  if (centralEnd !== eocd) throw new Error('Invalid ZIP central directory extent');
  const files = [];
  let total = 0;
  for (let i = 0; i < count; i++) {
    if (position + 46 > centralEnd || view.getUint32(position, true) !== 0x02014b50)
      throw new Error('corrupt ZIP central directory');
    const flags = view.getUint16(position + 8, true);
    if (flags & 1)
      throw new Error('encrypted ZIP entries are not supported');
    const method = view.getUint16(position + 10, true);
    const compressedSize = view.getUint32(position + 20, true);
    const size = view.getUint32(position + 24, true);
    const nameLength = view.getUint16(position + 28, true);
    const extraLength = view.getUint16(position + 30, true);
    const commentLength = view.getUint16(position + 32, true);
    const localOffset = view.getUint32(position + 42, true);
    if (position + 46 + nameLength + extraLength + commentLength > centralEnd ||
        localOffset + 30 > view.getUint32(eocd + 16, true))
      throw new Error('ZIP header exceeds archive bounds');
    const name = new TextDecoder().decode(
      bytes.subarray(position + 46, position + 46 + nameLength));
    if (name.endsWith('/')) {
      position += 46 + nameLength + extraLength + commentLength;
      continue;
    }
    if (size > maxEntry || compressedSize > ZIP_MAX_ENTRY ||
        (total += size) > maxTotal)
      throw new Error('ZIP entry exceeds size budget: ' + name);
    if (view.getUint32(localOffset, true) !== 0x04034b50)
      throw new Error('corrupt ZIP local header');
    /* The local header must agree with the central directory on the
     * name, sizes and CRC, so entries cannot be swapped or aliased
     * between the two views of the archive. */
    if (view.getUint16(localOffset + 6, true) !== flags ||
        view.getUint16(localOffset + 8, true) !== method)
      throw new Error('ZIP local flags/method mismatch');
    if (!(flags & 8) && (view.getUint32(localOffset + 14, true) !==
            view.getUint32(position + 16, true) ||
        view.getUint32(localOffset + 18, true) !== compressedSize ||
        view.getUint32(localOffset + 22, true) !== size))
      throw new Error('ZIP local header disagrees with directory: ' + name);
    const localName = view.getUint16(localOffset + 26, true);
    const localExtra = view.getUint16(localOffset + 28, true);
    if (localName !== nameLength ||
        new TextDecoder().decode(bytes.subarray(
          localOffset + 30, localOffset + 30 + localName)) !== name)
      throw new Error('ZIP entry name mismatch: ' + name);
    if (files.some((file) => file.name === name))
      throw new Error('duplicate ZIP entry: ' + name);
    const start = localOffset + 30 + localName + localExtra;
    if (start + compressedSize > view.getUint32(eocd + 16, true) ||
        (method === 0 && compressedSize !== size))
      throw new Error('ZIP entry exceeds data bounds');
    let data;
    if (method === 0)
      data = bytes.slice(start, start + size);
    else if (method === 8)
      data = await inflateRaw(bytes.subarray(start, start + compressedSize),
                              size);
    else
      throw new Error('unsupported ZIP compression for ' + name);
    if (data.length !== size)
      throw new Error('ZIP entry size mismatch: ' + name);
    if (crc32(data) !== view.getUint32(position + 16, true))
      throw new Error('ZIP entry CRC mismatch: ' + name);
    files.push({ name, data });
    position += 46 + nameLength + extraLength + commentLength;
  }
  if (position !== centralEnd) throw new Error('ZIP directory count mismatch');
  return files;
}

/* ---- Model manifest and asset staging -------------------------------- */

function cardAssetReference(path) {
  if (typeof path !== 'string') return null;
  // A copied absolute URL belongs to this deployment only if it is under
  // the app's base directory. Relative paths are package-root references.
  if (/^https?:\/\//i.test(path)) {
    const base = new URL('.', document.baseURI);
    let url;
    try { url = new URL(path); } catch (_) { return null; }
    if (url.origin !== base.origin || !url.pathname.startsWith(base.pathname)) return null;
    path = url.pathname.slice(base.pathname.length) + url.search + url.hash;
  }
  const match = /^(?:\.?\/)?cards\/([A-Za-z0-9_][A-Za-z0-9_.-]*)\/([A-Za-z0-9_][A-Za-z0-9_.-]*)([?#].*)?$/.exec(path);
  if (!match) return null;
  return {collection: match[1], file: match[2], suffix: match[3] || ''};
}

function cardAssetUrl(collection, file) {
  return 'cards/' + encodeURIComponent(collection) + '/' + encodeURIComponent(file);
}

/* A release page pins its own list of files, even when the host has moved on.
 * Only their URLs change. KML, modules and saved sessions keep using the original names.
 * An ordinary CMake build has just the runtime checksums in SHA256SUMS. */
const assetList = document.currentScript?.getAttribute('data-assets');
let assetVersions = new Map();   // logical path -> SHA-256 hex
const USER_FOLDERS = /^(?:overlays|faceplate-pacs)\//;
function integrityOf(hash) {
  return 'sha256-' + btoa(String.fromCharCode(...hash.match(/../g).map(byte => parseInt(byte, 16))));
}
/** @param {string} url @returns {{url: string, init: RequestInit, hashed: boolean}} */
function assetRequest(url) {
  const base = new URL('.', document.baseURI);
  const resolved = new URL(url, base);
  if (resolved.origin === base.origin && resolved.pathname.startsWith(base.pathname) && !resolved.search) {
    let name = null;
    try { name = decodeURIComponent(resolved.pathname.slice(base.pathname.length)); } catch (_) { /* unlisted */ }
    const hash = name && !USER_FOLDERS.test(name) ? assetVersions.get(name) : undefined;
    if (hash) {
      if (!assetList) resolved.searchParams.set('v', hash.slice(0, 16));
      else if (/^(?:modules|cards|programs)\//.test(name)) {
        // Published libraries can also be read directly, under their canonical names.
        return {url, init: {cache: 'no-store', integrity: integrityOf(hash)}, hashed: false};
      } else {
        resolved.pathname = resolved.pathname.replace(/(\.[^./]+)?$/, '-' + hash.slice(0, 16) + '$1');
      }
      return {url: resolved.href, init: {cache: 'force-cache'}, hashed: true};
    }
  }
  return {url, init: {cache: 'no-store'}, hashed: false};
}

/** check(bytes) returns why the bytes are unusable, or null.
 *  @param {string} url @param {(bytes: Uint8Array) => (string|null)} [check] */
async function fetchBinary(url, check = () => null) {
  const request = assetRequest(url);
  let response = await fetch(request.url, request.init);
  let bytes = response.ok ? new Uint8Array(await response.arrayBuffer()) : null;
  if (request.hashed && (!bytes || check(bytes))) {
    response = await fetch(request.url, {cache: 'reload'});
    bytes = response.ok ? new Uint8Array(await response.arrayBuffer()) : null;
  }
  if (!bytes)
    throw new Error(url + ': HTTP ' + response.status);
  const reason = check(bytes);
  if (reason)
    throw new Error(url + ': ' + reason + ' Check that the complete web archive is served from this directory.');
  return bytes;
}

/* Deployment fallbacks and stale asset responses can return HTTP 200 with
 * HTML or an empty body. Identify the source before handing it to the core;
 * actual KML/NCD interpretation remains with the existing native parsers. */
async function fetchCalculatorAsset(url, kind) {
  return fetchBinary(url, bytes => {
    if (!bytes.length) return 'empty ' + kind + ' response.';
    if (kind === 'PNG') {
      const signature = [137, 80, 78, 71, 13, 10, 26, 10];
      if (bytes.length < 33 || signature.some((byte, i) => bytes[i] !== byte))
        return 'expected PNG image; received invalid image bytes (possibly an HTML fallback).';
    } else {
      const prefix = new TextDecoder().decode(bytes.subarray(0, 256)).trimStart();
      if (/^<(?:!doctype\s+html\b|html\b)/i.test(prefix))
        return 'received HTML instead of ' + kind + '.';
    }
    return null;
  });
}

let splitLayout = false;

/* Known pacs can also be discovered when the static host has no catalog. */
async function discoverStaticPac(models, searched, id, title, archiveName) {
  const probed = new Set();
  const indexed = models.flatMap(m => m.variants || []).find(v => v.pac === id);
  function safeComponent(encoded) {
    try { return /^[\p{L}\p{N}_ -][\p{L}\p{N}_. -]*$/u.test(decodeURIComponent(encoded)); }
    catch { return false; }
  }
  async function probe(dir) {
    const path = dir + '/manifest.xml';
    if (probed.has(path)) return null;
    probed.add(path);
    searched.add(path);
    try {
      const response = await fetch(path, {cache: 'no-store'});
      if (response.status === 404 || response.status === 410) return null;
      if (!response.ok) throw new Error('HTTP ' + response.status);
      const xml = await response.text();
      if (xml.length > 65536) throw new Error('manifest exceeds 64 KiB');
      const manifest = new DOMParser().parseFromString(xml, 'application/xml').documentElement;
      if (manifest.localName !== 'faceplate-pac' || manifest.getAttribute('id') !== id ||
          manifest.getAttribute('version') !== '1') throw new Error('expected a version 1 ' + title + ' manifest');
      return {dir, manifest};
    } catch (error) {
      console.warn('Cannot discover ' + title + ' faceplates from ' + path, error);
      return null;
    }
  }
  async function children(dir) {
    // SimpleHTTPRequestHandler and ordinary autoindexes expose relative
    // links. Only descend into immediate directories on this host.
    try {
      searched.add(dir + '/');
      const response = await fetch(dir + '/', {cache: 'no-store'});
      if (response.status === 403)
        return [id, title, id.toUpperCase()].map(name => dir + '/' + name);
      if (!response.ok || !response.headers.get('Content-Type')?.includes('text/html')) return [];
      const listing = new DOMParser().parseFromString(await response.text(), 'text/html');
      const directories = Array.from(listing.querySelectorAll('a[href]'), link => link.getAttribute('href'))
        .filter(name => /^[^/?#:]+\/$/.test(name) && safeComponent(name.slice(0,-1)))
        .slice(0,64).map(name => name.slice(0,-1));
      const prefix = archiveName + '-';
      const versions = new Map();
      for (const name of directories) {
        const decoded = decodeURIComponent(name);
        const suffix = decoded.slice(prefix.length);
        if (decoded.startsWith(prefix) && /^\d+(?:\.\d+)+$/.test(suffix))
          versions.set(name, suffix.split('.').map(Number));
      }
      const newest = [...versions.keys()].sort((a, b) => {
        const left = versions.get(a), right = versions.get(b);
        for (let i = 0; i < Math.min(left.length, right.length); i++)
          if (left[i] !== right[i]) return right[i] - left[i];
        return right.length - left.length;
      });
      return directories.map(name => dir + '/' + (versions.has(name) ? newest.shift() : name));
    } catch (error) { return []; }
  }
  const canonical = 'faceplate-pacs/' + id;
  const override = new URLSearchParams(location.search).get(id);
  const safePath = path => !!path && path.split('/').every(safeComponent);
  const dirs = [canonical];
  if (indexed?.pac_path && safePath(indexed.pac_path)) dirs.unshift(indexed.pac_path);
  if (override && safePath(override)) dirs.unshift(override.split('/').map(encodeURIComponent).join('/'));
  // Fixed paths also work when the static host suppresses directory indexes. A ZIP extracted
  // into a folder of its own name puts the pac in nonpareil-faceplates-ID-VERSION/.
  const version = (window.NP_PAC_VERSIONS || {})[id];
  dirs.push((version ? archiveName + '-' + version : archiveName) + '/' + canonical, 'nonpareil/' + canonical);
  if (new URL('.', document.baseURI).pathname !== '/') dirs.push('../' + canonical);
  let found;
  for (const dir of dirs) if ((found = await probe(dir))) break;
  if (!found) {
    for (const root of ['faceplate-pacs', 'Faceplate-Pacs', 'Faceplate-PACS', 'FACEPLATE-PACS']) {
      for (const dir of await children(root)) {
        found = await probe(dir) || await probe(dir + '/' + canonical);
        if (found) break;
      }
      if (found) break;
    }
  }
  const faces = new Set(Array.from(found?.manifest.children || [])
    .filter(e => e.localName === 'face').map(e => e.getAttribute('model')));
  for (const model of models) {
    if (!faces.has(model.id)) {
      model.variants = (model.variants || []).filter(v => v.pac !== id);
    } else {
      let variant = model.variants?.find(v => v.variant === 'pac-' + id);
      if (!variant) {
        variant = {variant: 'pac-' + id, pac: id, folder: model.id + '-' + id};
        (model.variants ||= []).push(variant);
      }
      variant.pac_path = found.dir;
      variant.display_label = found.manifest.getAttribute('title') || title;
    }
  }
}

async function loadManifest() {
  // A catalog edited by --index-pacs may have the same date as the previous one.
  let response = await fetch('models.json', {cache: 'no-store'});
  if (!response.ok && !assetList) response = await fetch('calculators/models.json', {cache: 'no-store'});
  if (!response.ok)
    throw new Error('models.json: HTTP ' + response.status);
  const manifest = await response.json();
  if (assetList && manifest.web_assets !== assetList)
    throw new Error('The calculator list belongs to another version. Reload the page.');
  splitLayout = manifest.layout_version === 1;
  /* Every model that can open here: its adaptive face, or a stock skin that
   * this deployment carries (listed by its adaptive folder, never
   * depending on a stock folder). */
  modelFiles = (manifest.models || []).filter(m => m.adaptive || m.stock !== false);
  const searched = new Set();
  const bundled = response.headers.has('X-Nonpareil-Pacs-Scanned');
  if (bundled) {
    for (const root of manifest.faceplate_search || ['faceplate-pacs/']) searched.add(root);
  }
  const params = new URLSearchParams(location.search);
  const embedded = new URL('.', document.baseURI).pathname !== '/';
  const knownPacs = [['classic', 'Classic', 'nonpareil-faceplates-classic'],
                     ['photo', 'Photo', 'nonpareil-faceplates-photo']];
  await Promise.all(knownPacs.filter(([id]) => !bundled || params.has(id) ||
      ((!manifest.faceplate_search || embedded) &&
       !modelFiles.some(m => m.variants?.some(v => v.pac === id))))
    .map(([id, title, archiveName]) =>
      discoverStaticPac(modelFiles, searched, id, title, archiveName)));
  if (new URLSearchParams(location.search).get('debug') === 'pacs') {
    $('faceplate-pac-info').hidden = false;
    const pacs = new Map();
    const installed = new Set();
    for (const model of modelFiles)
      for (const variant of model.variants || [])
        if (variant.pac) {
          pacs.set(variant.pac, variant.display_label || variant.pac);
          installed.add((variant.pac_path || 'faceplate-pacs/' + variant.pac) + '/manifest.xml');
        }
    $('faceplate-pac-info').textContent = 'Discovered faceplate pacs: ' +
      (Array.from(pacs.values()).sort().join(', ') || 'none') + '. ' +
      (bundled ? 'Bundled server' : 'Static web host') + (installed.size ? ' found ' : ' searched ') +
      Array.from(installed.size ? installed : searched, path => new URL(path, document.baseURI).href).join(', ') + '.' +
      (manifest.faceplate_hint ? ' ' + manifest.faceplate_hint : '') +
      (!installed.size ? ' Extract the pac beside this copy of index.html.' : '') +
      (!installed.size && !bundled ? ' For a renamed folder, use ?classic=path/to/pac or ?photo=path/to/pac (the folder containing manifest.xml).' : '');
  }
  bundledCardInventory = manifest.card_pacs || null;
  if (Array.isArray(manifest.modules) && manifest.modules.length &&
      manifest.modules.every(name => typeof name === 'string' && /^[A-Za-z0-9_][A-Za-z0-9_.+-]*$/.test(name)))
    BUNDLED_MODULES = manifest.modules;
}

/* Match KML's quoted strings before # comments (quotes have no escapes).
 * Tokenizing also avoids treating words inside titles as image directives. */
function imageReferences(kmlText) {
  const tokens = (kmlText.match(/"[^"\n]*"|#[^\n]*|[A-Za-z]+|[^\s]/g) || [])
    .filter(token => !token.startsWith('#'));
  const images = new Set();
  for (let i = 0; i + 1 < tokens.length; i++)
    if (['image', 'bitmap'].includes(tokens[i].toLowerCase()) &&
        tokens[i + 1].startsWith('"'))
      images.add(tokens[i + 1].slice(1, -1));
  return images;
}

/* Product family for the model menu: the NCD platform (Spice, Woodstock,
 * Topcat, Voyager, Coconut...), not the CPU architecture, which labels the
 * Spice and Topcat calculators "Woodstock" because they share its ACT. */
function modelFamily(model) {
  const family = model.platform || model.architecture || '';
  return family ? family.charAt(0).toUpperCase() + family.slice(1) : '';
}

function manifestEntry(id) {
  return modelFiles.find((model) => model.id === id) || null;
}

/* Firmware choice (the Q2; native/firmware.c): a model's other firmware are
 * NCDs beside its own in every prepared folder.  The 15C-192 and 16C Extended
 * are firmware of the 15C and 16C now, not models of their own; the 35-early
 * and 45-early are firmware of the 35 and 45 the same way.
 * The 01's is the patent
 * microcode. */
const FIRMWARE_NCDS = {'21': ['21-lp'], '22': ['22-lp'], '25': ['25-lp'], '25c': ['25c-lp'],
  '27': ['27-lp'], '29c': ['29c-lp'], '31e': ['31e-lp'], '32e': ['32e-lp'], '33e': ['33e-lp'], '33c': ['33c-lp'],
  '34c': ['34c-lp'], '37e': ['37e-lp'], '38e': ['38e-lp'], '38c': ['38c-lp'], '01': ['01-patent'], '12c': ['12c-improved'], '15c': ['15c-ce', '15c-192'], '16c': ['16c-extended', '16c-plus'],
  '35': ['35-early'], '45': ['45-early'], '80': ['80-regular']};
const DEFAULT_MODEL = '15c';

// Keep bookmark normalization in sync with Emu Web.
function normalizeModelHash(value) {
  return value.toLowerCase().replace(/[^a-z0-9]/g, '');
}

function bookmarkedModel(fragment, models) {
  let id;
  try {
    id = normalizeModelHash(decodeURIComponent(fragment.slice(1)));
  } catch (error) {
    return DEFAULT_MODEL;
  }
  // Prefer the canonical ID, then the first matching model in catalog order.
  return models.find((model) => model.id === id)?.id ||
    models.find((model) => normalizeModelHash(model.id) === id)?.id || DEFAULT_MODEL;
}

function replaceModelHash(id) {
  const hash = '#' + normalizeModelHash(id);
  if (location.hash === hash) return;
  const url = new URL(location.href);
  url.hash = hash;
  history.replaceState(history.state, '', url);
}

/* Stage the model's other firmware next to the NCD just written to dir. */

/* Every async operation captures the current model generation; after an
 * await it must not apply its result if the calculator changed underneath
 * (rapid model switching, slow uploads).  The simulation loop owns a
 * separate lifetime token (see startLoop), so async generations never
 * freeze or duplicate the tick chain. */
let modelGeneration = 0;
let panelModel = '';

/* Per-model state continuity: switching away saves to MEMFS; switching
 * back applies the saved state inside the open transaction itself
 * (npw_open_skin), before the previous calculator is replaced.  State
 * files are shared between the stock skin and every variant (the KML
 * and NCD basenames match), so switching skins preserves the session. */
function statePath(id) {
  return '/states/' + id + '.nst';
}

/* Keep one checkpoint per model across page lifetimes. Unlike an async
 * write, a localStorage write can finish inside pagehide. Keep the same
 * compare-before-write rule as Lite so a second tab cannot overwrite a
 * session it did not open. */
const SESSION_KEY = 'nonpareil.session.';
const storedSessions = new Map();
const blockedSessions = new Set();
const checkpointWarning = new Set();
/* What this tab holds of a model and has not stored: the browser refused the write, or the user opened a state file.
 * Only a write that went through takes a model out. Until then it counts as used and every save tries it again. */
const unsavedSessions = new Map();
function keepOtherSessions() {
  for (const [id, state] of [...unsavedSessions]) if (id !== currentModel) keepSession(id, state);
}

function sessionBase(id) {
  if (!storedSessions.has(id)) storedSessions.set(id, readPreference(SESSION_KEY + id));
  return storedSessions.get(id);
}

function sessionNotKept(id) {
  if (checkpointWarning.has(id)) return;
  checkpointWarning.add(id);
  if (id === '75c' && hp75Refused) return note(HP75_NO_SAVE);
  note((readPreference(SESSION_KEY + id) !== sessionBase(id) ? 'Another tab saved this calculator, so this tab does not. ' :
    'The browser could not keep this session. ') + 'Use Save state as to keep a copy.' +
    (id === '75c' ? ' Download any changed discs and DOSLINK output too.' : ''));
}

/* A state as it is stored: with the files of the modules the user gave. */
function sessionValue(state, packs = false) {
  // Do not build a DOM for a large HP-75 checkpoint while the page is closing.
  // Only the core's module elements can refer to uploaded files.
  const xml = new TextDecoder().decode(state);
  const modules = [];
  if (xml.includes('<module')) {
    const doc = new DOMParser().parseFromString(xml, 'application/xml');
    const paths = new Set(Array.from(doc.querySelectorAll('state > module[path]'), entry => entry.getAttribute('path')));
    for (const path of paths) {
      if (!path.startsWith('/dependencies/')) continue;
      modules.push({path, data: sessionBase64(M.FS.readFile(path))});
    }
  }
  const packed = packs && packState(state);
  return packed ? asciiJson({packed, modules}) : JSON.stringify({state: sessionBase64(state), modules});
}

/* BEGIN FLOATING: shared with Lite pages */
// A browser may also report :focus-visible on returning to a tab or window.
function showTabFocus(face) {
  const body = document.body;
  let tab = false;
  const clear = () => { tab = false; face.classList.remove("tab-focus"); };
  body.addEventListener("keydown", e => {
    clear();
    tab = e.isTrusted && e.key === "Tab" && !e.altKey && !e.ctrlKey && !e.metaKey && e.target !== face;
  }, true);
  body.addEventListener("keyup", () => { tab = false; }, true);
  body.addEventListener("pointerdown", clear, true);
  body.addEventListener("focusin", e => {
    if (e.target === face) face.classList.toggle("tab-focus", tab);
    tab = false;
  }, true);
  face.addEventListener("blur", clear);
}

// Move the live page, never load a second copy. The opener owns the scripts,
// downloads and saved state. The adapter binds the view to its current window.
function offerFloating(button, size, move, report) {
  if (button.hidden) return;
  const body = document.body;
  button.disabled = false;
  button.onclick = async () => {
    if (button.disabled) return;
    button.disabled = true;
    const parked = document.createElement("body");
    const back = document.createElement("button");
    back.textContent = "Return calculator to this tab";
    parked.style.cssText = "display:grid;grid-template:auto auto/auto;place-content:center;gap:.75rem;text-align:center";
    parked.append(back, "Closing this tab also closes the calculator.");
    let child;
    function restore() {
      button.hidden = button.disabled = false;
      if (!parked.isConnected) return;
      // Adoption drops the top layer. Reopen dialogs in order without
      // resolving pending questions or throwing away edits.
      const dialogs = [...body.querySelectorAll("dialog")].filter(d => d.open);
      parked.replaceWith(body);
      for (const dialog of dialogs) {
        dialog.removeAttribute("open");
        dialog.showModal();
      }
      move(window);
    }
    try {
      child = await window.documentPictureInPicture.requestWindow(size());
      const dest = child.document;
      dest.documentElement.lang = document.documentElement.lang;
      dest.title = document.title;
      for (const style of document.querySelectorAll("head style"))
        dest.head.append(style.cloneNode(true));
      for (const font of document.fonts)
        if (font.family === "HPprinter") dest.fonts.add(font);
      child.addEventListener("pagehide", restore, {once: true});
      back.onclick = () => child.close();
      button.hidden = true;
      body.replaceWith(parked);
      dest.body.replaceWith(body);
      move(child);
    } catch (error) {
      child?.removeEventListener("pagehide", restore);
      restore();
      child?.close();
      report("Cannot open On top. " + error.message);
    }
  };
}
/* END FLOATING */

/* BEGIN PACKED STATE: lite/pack.py puts this part into the HP-75C's Lite page as well. */
/* An HP-75C's state file has a line for each byte of its memory, 1.3 million characters. Chromium writes
 * at most about 10 million an hour to the disk, so a session of that size waits there for minutes. Packed,
 * the memory is a row of stretches in base64: " ADDRESS:BYTES", or " ADDRESS.BYTES" where a byte that is 0
 * has no line, as in the electronic disc of the Expansion Pod. The other text stays as it is. Null when
 * unpacking would not give back every byte of the state. */
function packState(state) {
  const text = byteText(state), start = '<memory as="ram">\n', head = text.indexOf(start) + start.length;
  const line = / {4}<loc addr="([0-9a-f]+)" data="([0-9a-f]{1,2})"\/>\n/y;
  let memory = '', from = '', kind = ':', bytes = '', next = 0, end = head;
  const close = () => { if (bytes) memory += ' ' + from + kind + btoa(bytes); };
  line.lastIndex = head;
  for (let match = line.exec(text); match; match = line.exec(text)) {
    const address = parseInt(match[1], 16), value = parseInt(match[2], 16), gap = address - next;
    const goesOn = kind === '.' ? value && gap >= 0 && gap < 12 : gap === 0;
    if (bytes && goesOn) bytes += '\0'.repeat(gap);
    else {
      close();
      kind = bytes && value ? '.' : ':';
      from = match[1];
      bytes = '';
    }
    bytes += String.fromCharCode(value);
    next = address + 1;
    end = line.lastIndex;
  }
  close();
  const packed = [text.slice(0, head), memory, text.slice(end)];
  return packedText(packed) === text ? [...packed, text.length, textSum(text)] : null;
}
function packedText(packed) {
  const [head, memory, tail] = packed;
  let text = head;
  for (const stretch of memory.split(' ').slice(1)) {
    const [, start, kind, data] = /^([0-9a-f]+)([:.])(.*)$/.exec(stretch), bytes = atob(data);
    for (let i = 0, address = parseInt(start, 16); i < bytes.length; i++, address++) {
      const value = bytes.charCodeAt(i);
      if (value || kind === ':')
        text += '    <loc addr="' + address.toString(16) + '" data="' + value.toString(16) + '"/>\n';
    }
  }
  return text + tail;
}
/* Throws when the packed state is damaged. */
function unpackState(packed) {
  const text = packedText(packed);
  if (text.length !== packed[3] || textSum(text) !== packed[4]) throw new Error('The stored session is damaged.');
  const state = new Uint8Array(text.length);
  for (let i = 0; i < text.length; i++) state[i] = text.charCodeAt(i);
  return state;
}
function byteText(data) {
  let text = '';
  for (let i = 0; i < data.length; i += 16384) text += String.fromCharCode(...data.subarray(i, i + 16384));
  return text;
}
function textSum(text) {
  let sum = 0x811c9dc5;
  for (let i = 0; i < text.length; i++) sum = Math.imul(sum ^ text.charCodeAt(i), 0x01000193);
  return sum >>> 0;
}
/* The browser stores text that is not all ASCII with two bytes a character. */
function asciiJson(value) {
  return JSON.stringify(value).replace(/[\x7f-\uffff]/g, c => '\\u' + c.charCodeAt(0).toString(16).padStart(4, '0'));
}
/* END PACKED STATE */

function keepSession(id, state) {
  if (blockedSessions.has(id)) return;
  unsavedSessions.set(id, state);
  const key = SESSION_KEY + id;
  const previous = sessionBase(id);
  if (readPreference(key) !== previous) return sessionNotKept(id);
  try {
    const value = sessionValue(state, id === '75c');
    const publish = () => {
      if (id === '75c') return keepHp75Pair(key, previous, value);
      if (readPreference(key) !== previous) throw new Error('Session changed');
      localStorage.setItem(key, value);
      return value;
    };
    if (id === currentModel) checkpointPaper();
    try { storedSessions.set(id, publish()); }
    catch (error) {
      // The temporary roll may have used the space needed by the calculator.
      // Retry without our own copy. Leave the ordinary paper write running.
      if (error.name !== 'QuotaExceededError' || id !== currentModel || !paperWrites.copy ||
          readPreference(key) !== previous || readPreference(PAPER_CLOSE + id) !== paperWrites.copy) throw error;
      removePreference(PAPER_CLOSE + id);
      paperWrites.copy = null;
      try { storedSessions.set(id, publish()); }
      finally { checkpointPaper(); }
    }
    unsavedSessions.delete(id);
    return true;
  } catch (error) {
    sessionNotKept(id);
  }
}

function sessionBase64(data) {
  if (data.toBase64) return data.toBase64();
  return btoa(byteText(data));
}

function sessionBytes(data) {
  return Uint8Array.from(atob(data), c => c.charCodeAt(0));
}

/* The state in a stored session, packed or not. */
function storedState(value) {
  return value.packed ? unpackState(value.packed) : sessionBytes(value.state);
}

function loadSession(id) {
  try {
    const saved = sessionBase(id);
    return saved ? sessionState(saved) : null;
  } catch (error) {
    blockedSessions.add(id);
    return null;
  }
}
/* The state in a stored session, its module files staged; throws when it is damaged. */
function sessionState(saved) {
  const value = JSON.parse(saved);
  if (!(value.packed || typeof value.state === 'string') || !Array.isArray(value.modules) || value.modules.length > 4)
    throw new Error('Invalid session');
  const state = storedState(value);
  if (!value.modules.length) return state;

  const doc = new DOMParser().parseFromString(new TextDecoder().decode(state), 'application/xml');
  const files = new Map();
  for (const {path, data} of value.modules) {
    const match = typeof path === 'string' && /^\/dependencies\/[1-9][0-9]*\/([^/]+)$/.exec(path);
    if (!match || !DEPENDENCY_NAME.test(match[1]) || typeof data !== 'string' || files.has(path)) throw new Error('Invalid session module');
    let name = match[1];
    for (let prefix = files.size; [...files.values()].some(file => file.name.toLowerCase() === name.toLowerCase()); prefix++)
      name = prefix + '-' + match[1];
    files.set(path, {name, data: sessionBytes(data)});
  }
  // A file with the same upload path may already belong to another model's
  // checkpoint. Give this checkpoint's sidecars their own MEMFS directory.
  let restored;
  retainDependencies([...files.values()], dir => {
    for (const entry of doc.querySelectorAll('state > module[path]')) {
      const file = files.get(entry.getAttribute('path'));
      if (file) entry.setAttribute('path', dir + '/' + file.name);
    }
    restored = new TextEncoder().encode(new XMLSerializer().serializeToString(doc));
    return true;
  });
  return restored;
}

/* What a calculator held before a state file opened it, for Open state: the newest five of each
 * calculator, as the stored session was. In IndexedDB, because five of an HP-75 would leave no
 * room for the sessions. A copy's key is [calculator, number], and [calculator, number, time] when the number is not its
 * time: each copy has a higher number than the one before it, also when the clock was set back. One that is opened gets the
 * highest. The numbers alone decide what goes, so that every tab knows what another one has just kept or opened.
 * keptStates lists the keys of the current calculator's, newest first. */
const KEPT_STATES = 5, KEPT_AT_LEAST = 864e5;
let keptStates = {model: '', keys: []};
async function keptStateStore(mode, act) {
  const db = await new Promise((resolve, reject) => {
    const request = indexedDB.open('nonpareil-kept-states', 1);
    request.onupgradeneeded = () => request.result.createObjectStore('states');
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
    request.onblocked = () => reject(new Error('State storage blocked.'));
  });
  try {
    return await new Promise((resolve, reject) => {
      const tx = db.transaction('states', mode), request = act(tx.objectStore('states'));
      tx.oncomplete = () => resolve(request.result);
      tx.onerror = tx.onabort = () => reject(tx.error);
    });
  } finally { db.close(); }
}
const keptStateRange = id => IDBKeyRange.bound([id, 0], [id, Infinity]);
/* Writes what act returns for the key it gets, the newest one: read and taken in this transaction. */
function putNewest(store, id, time, act) {
  const newest = store.openKeyCursor(keptStateRange(id), 'prev');
  newest.onsuccess = () => {
    const number = Math.max(Date.now(), (newest.result?.key[1] || 0) + 1), key = number === time ? [id, number] : [id, number, time];
    try { store.put(act(key), key); } catch (error) { store.transaction.abort(); }
  };
  return newest;
}
/* Opening a backup moves it to the front in every tab. If the move fails, another tab could
 * still prune it before this one saves. Keep what we read for download even if another
 * tab removes the backup before the retry. Only a successful move allows opening it. */
async function openKeptState(key, retry = true, copy = null) {
  let held;
  try {
    await keptStateStore('readwrite', store => {
      const read = store.get(key);
      read.onsuccess = () => {
        held = read.result;
        if (held) putNewest(store, key[0], key[2] ?? key[1], () => { store.delete(key); return held; });
      };
      return read;
    });
    return {saved: held, copy};
  } catch (error) {
    if (retry) return openKeptState(key, false, held);
    return {saved: null, copy: held || copy || await keptStateStore('readonly', store => store.get(key))};
  }
}
/* The key of the new copy, or null when the calculator held nothing. */
async function keepReplacedState(id, held = readPreference(SESSION_KEY + id)) {
  if (!held) return null;
  let key;
  try {
    const value = JSON.parse(held);
    if (value.packed) held = JSON.stringify({state: sessionBase64(storedState(value)), modules: value.modules});
  } catch (error) { /* damaged: kept as it is */ }
  await keptStateStore('readwrite', store => putNewest(store, id, Date.now(), newest => { key = newest; return held; }));
  return key;
}
function dropKeptState(key) {
  keptStateStore('readwrite', store => store.delete(key)).catch(() => {});
}
/* The calculator in front, as a session. */
function currentSession() {
  const state = stagedResult('backup.nst', path => cStr(path, p => cCall('state_save', p)));
  if (!state) throw new Error('State save failed.');
  return sessionValue(stateWithCardLibrary(state));
}
/* What the calculator in front holds is kept before a file replaces it: the key of the copy, null when the user goes
 * on without one, or undefined to stop. */
async function keepFrontState(generation, act, replaces) {
  let key = null;
  try { key = await keepReplacedState(currentModel, currentSession()); } catch (error) {
    if (generation !== modelGeneration) return undefined;
    if (await confirmAction(act + ' without a backup?', 'The browser cannot keep a backup of what the ' +
        modelName(currentModel) + ' holds now. ' + replaces,
        [{id: 'open-without-backup', label: act, value: true}]) !== true) return undefined;
  }
  if (generation === modelGeneration) return key;
  if (key) dropKeptState(key);
  return undefined;
}
/* Permission to replace the current calculator does not cover a new draft or
 * key pressed while its backup is being written. The page body can receive
 * calculator keys too. Leave the backup question's own buttons alone. */
async function backupBeforeReplace(generation, act, replaces) {
  const body = surface.document.body, area = faceCanvas.closest('main');
  const events = ['input', 'pointerdown', 'keydown', 'paste', 'drop'];
  let interrupted = false;
  const stop = event => {
    if (event.target === body || area.contains(event.target)) interrupted = true;
  };
  for (const event of events) body.addEventListener(event, stop, true);
  const copy = await keepFrontState(generation, act, replaces).finally(() => {
    for (const event of events) body.removeEventListener(event, stop, true);
  });
  if (!interrupted || copy === undefined) return copy;
  if (copy) dropKeptState(copy);
  note(act + ' cancelled because you used the calculator while it was saving.');
  return undefined;
}
/* An import into the calculator in front; undefined when the user stopped it. */
async function importOverFront(generation, replaces, run) {
  if (!await allowToolSwitch(generation, {action: 'importing calculator memory'})) return undefined;
  const copy = await backupBeforeReplace(generation, 'Import', replaces);
  if (copy === undefined) return undefined;
  let ok = false;
  try { ok = run(); } finally { if (!ok && copy) dropKeptState(copy); }
  if (ok) {
    ++modelGeneration;
    listKeptStates(currentModel, copy);
    followCalculator();
  }
  return ok;
}
/* Only a new copy (made) makes older ones go: those over the five that are also a day of numbers behind it. */
async function listKeptStates(id, made = null) {
  let keys = [];
  try {
    await keptStateStore(made ? 'readwrite' : 'readonly', store => {
      const all = store.getAllKeys(keptStateRange(id));
      all.onsuccess = () => {
        keys = all.result.reverse();
        const old = made ? keys.slice(KEPT_STATES).filter(key => key[1] < keys[0][1] - KEPT_AT_LEAST) : [];
        for (const key of old) store.delete(key);
        keys = keys.filter(key => !old.includes(key));
      };
      return all;
    });
  } catch (error) { /* no storage: nothing to offer */ }
  if (currentModel === id) keptStates = {model: id, keys};
}

/* A stored session as a file: its state, and all of it when that is damaged or has modules with it. */
function downloadStoredSession(id, backup = null) {
  const stored = backup ?? sessionBase(id);
  let whole = true;
  try {
    const value = JSON.parse(stored), bytes = storedState(value);
    if (backup && bytes.length && value.modules?.length) {
      const files = [{name: id + '.nst', data: bytes}];
      for (const {path, data} of value.modules) {
        const name = moduleFileName(path.split('/').pop()).replace(/\.mod$/i, '').slice(0, 200);
        files.push({name: files.length + '-' + name + '.mod', data: sessionBytes(data)});
      }
      download(id + '-backup.zip', zipCreate(files), 'application/zip');
      return;
    }
    if (bytes.length) {
      download(id + '-not-opened.nst', bytes);
      whole = value.modules?.length > 0;
    }
  } catch (error) { /* the whole of it, then */ }
  if (whole) download(id + '-not-opened.json', new TextEncoder().encode(stored), 'application/json');
}
/* The kept session of a calculator did not open: it stays stored, and nothing
 * new is kept over it, until the user says so. */
async function askBlockedSession(id) {
  if (!blockedSessions.has(id) || checkpointWarning.has(id)) return;
  if ($('confirm-dialog').open) return sessionNotKept(id);
  checkpointWarning.add(id);
  const name = modelName(id);
  const ask = (downloaded = false) => confirmAction('The saved ' + name + ' could not be opened',
    downloaded ? 'Check your downloads. Replace the old calculator in this browser?' :
    'The ' + name + ' saved in this browser is damaged, or a file it needs is missing. You are using a new ' +
    name + ', which is not saved as long as the old one is still there. To try the old one again, reload the ' +
    'page. To delete the old one and save the new one from now on, choose Replace.',
    [{id: 'confirm-save-session', label: downloaded ? 'Download again' : 'Save the old one as a file', value: 'file'},
      {id: 'confirm-replace-session', label: 'Replace', value: 'replace'}], 'Not now');
  let choice = await ask();
  while (choice === 'file') {
    downloadStoredSession(id);
    choice = await ask(true);
  }
  if (!blockedSessions.has(id)) return;                    // a Factory reset came first
  if (choice !== 'replace' || currentModel !== id) {
    note('This ' + name + ' is not kept. Use Save state as to keep a copy, or Factory reset to replace the stored one.');
    return;
  }
  dropSession(id);
  checkpointSession();
}
/* Forget a stored session, unless another tab wrote it since. */
function dropSession(id) {
  if (readPreference(SESSION_KEY + id) === sessionBase(id)) {
    removePreference(SESSION_KEY + id);
    storedSessions.delete(id);
    // An explicit Factory reset replaces the calculator only. The disc
    // recovery file remains available even after the session key is gone.
    if (id === '75c' && hp75RecoveryBlocked && !readPreference(SESSION_KEY + id)) {
      hp75RecoveryBlocked = false;
      hp75Changes = hp75Changes.then(() => applyHp75Hpil()).then(refreshHp75Hpil)
        .catch(error => note('HP-75 HP-IL: ' + error.message));
    }
  }
  blockedSessions.delete(id);
  unsavedSessions.delete(id);
  checkpointWarning.delete(id);
}

/* Every way of leaving the page ends here: what is in front, then what of the others is not stored yet. */
function checkpointSession() {
  checkpointFront();
  keepOtherSessions();
}
function checkpointFront() {
  if (!currentModel) { keepHp75Disc(); return; }
  releaseInputs();
  const now = performance.now();
  cCall('tick', Math.max(0, now - lastFrame) / 1000);
  lastFrame = now;
  if (currentModel !== '75c') keepHp75Disc();
  const state = stagedResult('checkpoint.nst', path => cStr(path, p => cCall('state_save', p)));
  unkept.storedAt = now;
  // A frame after beforeunload can write another sector. Publish the state
  // and its recovery sectors before IndexedDB can get ahead of them.
  const kept = state && keepSession(currentModel, stateWithCardLibrary(state));
  if (currentModel === '75c' && kept) keepHp75Disc();
  if (!state) return sessionNotKept(currentModel);
  if (kept) cCall('session_kept');
}

/* A crash sends neither event below, so the session is also kept after each quiet
 * moment: a second without a key, click or change (or ten seconds into steady typing).
 * What a program or a clock does is noticed by the display, which must have changed and
 * then stood still for a second. One that pauses now and then to show a number is kept
 * once, then twice a minute at most. A program that only runs is kept once a minute. */
const SESSION_QUIET_MS = 1000, SESSION_TYPING_MS = 10000, SESSION_SHOWN_MS = 30000, SESSION_RUNNING_MS = 60000;
let unkept = { model: null, shown: '', used: false, inputAt: 0, inputFrom: 0, shownAt: 0, keptAt: 0, storedAt: 0 };
function sessionInput(event) {
  if (!event.isTrusted || unkept.model !== currentModel) return;
  const now = performance.now();
  unkept.inputFrom ||= now;
  unkept.inputAt = now;
  unkept.used = true;
}
for (const type of ['keydown', 'keyup', 'pointerdown', 'pointerup', 'change', 'paste', 'drop'])
  document.body.addEventListener(type, sessionInput, true);
function sessionTimer(display) {
  const now = performance.now();
  if (unkept.model !== currentModel) {
    const unsaved = unsavedSessions.has(currentModel), from = unsaved ? now : 0;
    unkept = { model: currentModel, shown: display, used: unsaved, inputAt: from, inputFrom: from, shownAt: 0, keptAt: 0, storedAt: now };
    if (!unsaved) cCall('session_kept');         // opened as it is stored; a program in it runs on
  }
  if (display !== unkept.shown) {
    unkept.shown = display;
    if (unkept.used) unkept.shownAt = now;       // a calculator nobody touched is as it was kept
  }
  const input = unkept.inputAt && (now - unkept.inputAt >= SESSION_QUIET_MS || now - unkept.inputFrom >= SESSION_TYPING_MS);
  const shown = unkept.shownAt && now - unkept.shownAt >= SESSION_QUIET_MS && now - unkept.keptAt >= SESSION_SHOWN_MS;
  const minute = !unkept.inputAt && now - unkept.storedAt >= SESSION_RUNNING_MS, runs = minute && (unsavedSessions.has(currentModel) || cCall('session_changed'));
  if (minute) keepOtherSessions();
  if (minute && !runs) unkept.storedAt = now;
  if (!input && !shown && !runs) return;
  /* While a key is down it waits, but ten seconds at most: a release can get lost. */
  if (!cCall('state_save_free', now)) return;
  unkept.inputAt = unkept.inputFrom = unkept.shownAt = 0;
  if (input) unkept.keptAt = -Infinity;          // the first result after a key is kept at once
  else if (shown) unkept.keptAt = now;
  unkept.storedAt = now;
  if (blockedSessions.has(currentModel)) return;
  if (readPreference(SESSION_KEY + currentModel) !== sessionBase(currentModel)) return sessionNotKept(currentModel);
  const state = stagedResult('checkpoint.nst', path => cStr(path, p => cCall('state_save_auto', p)));
  if (!state) return sessionNotKept(currentModel);
  if (keepSession(currentModel, stateWithCardLibrary(state))) cCall('session_kept');
}

// Firefox can stop a pagehide handler between the disc and the calculator save.
// Start earlier on the HP-75. A cancelled navigation leaves the clock running.
let pageClosing = false, savedFrame = -1;
/* A calculator that nobody touched is as it is stored, or new: nothing to write, and nothing of another tab to
 * replace. Those with a clock go on by themselves: an alarm that has rung is over. */
function checkpointUsed() {
  if (currentModel && unkept.model === currentModel && !unkept.used && !unsavedSessions.has(currentModel) && !/^(01|41|75)/.test(currentModel) &&
      !cCall('session_changed')) return keepOtherSessions();
  checkpointSession();
}
function leavingHp75(event) {
  checkpointUsed();
  // A refused drive or a newer session in another tab can stop a save
  // before it even reaches storage. The failed session still needs a warning.
  if (unsavedSessions.has('75c')) {
    event.preventDefault();
    event.returnValue = true;
  }
  savedFrame = lastFrame;
}
window.addEventListener('pagehide', () => {
  pageClosing = true;
  if (savedFrame !== lastFrame) checkpointUsed();
});
window.addEventListener('pageshow', () => { pageClosing = false; savedFrame = -1; });
document.addEventListener('visibilitychange', () => {
  if (document.hidden && !pageClosing) checkpointUsed();
});

/* Save the outgoing calculator's state.  Returns false when nothing
 * could be saved; callers must abort the switch so a failed save can
 * never silently discard the session. */
function saveCurrentModelState(outgoing) {
  /* Reloading the same model discards its continuity state; only a
   * real switch to another calculator keeps per-model memory. */
  if (!currentModel || currentModel === outgoing)
    return true;
  try {
    try { M.FS.mkdir('/states'); } catch (e) { /* exists */ }
    const path = statePath(currentModel);
    if (!cStr(path, p => cCall('state_save', p))) return false;
    const state = stateWithCardLibrary(M.FS.readFile(path));
    if (activeCard?.importKey) M.FS.writeFile(path, state);
    keepSession(currentModel, state);
    return true;
  } catch (e) {
    return false;
  }
}

/* One tab keeps each model's printed paper in IndexedDB, the keeper, holding the
 * Web Lock 'nonpareil-keeper-<model>'. Another tab on the same model is a companion: it runs
 * as usual and keeps its paper for its own session only, says so, and takes over when the
 * keeper tab closes or switches to another model. Without Web Locks every tab keeps, as before.
 * The HP-75's disc image has a lock of its own (restoreHp75Disc). */
let keeper = { model: '', companion: false, release: null, abort: null };
function keeperLeave() {
  if (keeper.release) keeper.release();
  if (keeper.abort) keeper.abort.abort();
  keeper = { model: '', companion: false, release: null, abort: null };
}
function keeperFollow(id) {
  if (keeper.model === id) return;  /* a skin or variant of the same model: nothing changes */
  keeperLeave();
  const state = { model: id, companion: false, release: null, abort: null };
  keeper = state;
  const locks = globalThis.navigator?.locks;
  if (!locks) return;
  const name = 'nonpareil-keeper-' + id;
  const hold = () => new Promise(resolve => { state.release = resolve; });
  locks.request(name, { ifAvailable: true }, lock => {
    if (lock) return keeper === state ? hold() : null;
    if (keeper !== state) return null;
    state.companion = true;
    note(id === '75c' && hp75Refused ? HP75_NO_SAVE : cCall('has_printer')
      ? `${modelName(id)} is also open in another tab, which keeps its printed paper. This tab's paper stays in this tab.`
      : `${modelName(id)} is also open in another tab.`);
    state.abort = new AbortController();
    locks.request(name, { signal: state.abort.signal }, () => {
      if (keeper !== state) return null;
      keepPaper(); // keep any lines printed as a companion separate
      state.companion = false;
      state.abort = null;
      if (currentModel === id) {
        paperKeptAs('', -1);
        resumePaper(id);
      }
      if (cCall('has_printer')) note(`This tab now keeps ${modelName(id)}'s printed paper.`);
      return hold();
    }).catch(() => { /* aborted: this tab left the model */ });
    return null;
  }).catch(() => { /* no lock: this tab keeps, as before */ });
}

/* A database of the page that stays open once used. A closing page has no time left to open
 * one: a write that begins in pagehide arrives only when it is sent whole, in that moment,
 * and committed without waiting for an answer. A browser can drop the connection without
 * telling the page; a write or read that finds it gone is made once more on a new one. */
function openDatabase(name, store) {
  let db = null, opening = null;
  const forget = () => { db = opening = null; };
  const open = () => opening ||= new Promise((resolve, reject) => {
    const request = indexedDB.open(name, 1);
    request.onupgradeneeded = () => request.result.createObjectStore(store);
    request.onsuccess = () => {
      db = request.result;
      db.onclose = forget;
      db.onversionchange = () => { db.close(); forget(); };
      resolve();
    };
    request.onerror = () => reject(request.error);
    request.onblocked = () => reject(new Error('Browser storage blocked.'));
  }).catch(error => { forget(); throw error; });
  const run = (mode, action, update) => new Promise((resolve, reject) => {
    const tx = db.transaction(store, mode);
    let result;
    const records = tx.objectStore(store), request = action(records);
    request.onsuccess = () => {
      if (!update) { result = request.result; return; }
      // Compare and write before this transaction can yield to another tab.
      try { result = update(records, request.result); }
      catch (error) { tx.abort(); reject(error); }
    };
    tx.oncomplete = () => resolve(result);
    tx.onerror = tx.onabort = () => reject(tx.error);
    if (mode === 'readwrite' && !update && tx.commit) tx.commit();
  });
  return (mode, action, update = null) => {
    if (!db) return open().then(() => run(mode, action, update));
    const used = db;
    return run(mode, action, update).catch(error => {
      if (error?.name !== 'InvalidStateError' && error?.name !== 'UnknownError') throw error;
      if (db === used) { forget(); used.close(); }
      return open().then(() => run(mode, action, update));
    });
  };
}
/* What a calculator writes is stored once it has been still for this long; what never
 * stands still, every KEEP_BUSY_MS. */
const KEEP_QUIET_MS = 100, KEEP_BUSY_MS = 2000;

/* The printed paper of each model is kept between sessions, as on Windows
 * and Android: in IndexedDB, one record per model holding the retained lines (np_paper_file's
 * bytes), written when another calculator opens, as soon as the printer pauses and when
 * the page is hidden or closed, and read back whenever the model opens, whichever state it resumes.
 * Tearing the paper off empties the record. Only unsaved paper belongs in paperRolls:
 * once stored, the roll may be continued by a different tab. */
const PAPER_FILE = '/paper-roll';
const paperRolls = new Map();
const paperStore = openDatabase('nonpareil-paper', 'rolls');
const PAPER_CLOSE = 'nonpareil.paper.close.';
let paperWrites = {base: null, pending: new Set(), copy: null};
/* The calculator can outlive the last IndexedDB transaction. While the roll
 * is outstanding, keep enough to recover from any of our pending writes. */
function checkpointPaper() {
  try {
    keepPaper();
    const model = currentModel, roll = paperRolls.get(model);
    if (!roll || paperKept.model !== model || paperKept.local || keeper.companion) return;
    const key = PAPER_CLOSE + model;
    if (readPreference(key) !== paperWrites.copy) return;
    const bases = [paperWrites.base, ...paperWrites.pending].map(paperDigest);
    const copy = JSON.stringify({bases, result: paperDigest(roll.bytes), data: roll.bytes ? sessionBase64(roll.bytes) : null});
    localStorage.setItem(key, copy);
    paperWrites.copy = copy;
  } catch (error) {
    note('The browser could not keep a backup of the printer paper. Save a copy before closing.');
  }
}
const paperDigest = bytes => bytes ? hp75Digest(bytes) : null;
/* Compare and repair in one transaction. A later roll from another tab
 * stays in the database. Offer our printout separately in that case. */
async function recoverPaper(model, copy) {
  const key = PAPER_CLOSE + model, {bases, result, data} = JSON.parse(copy);
  const bytes = data === null ? null : sessionBytes(data);
  if (!Array.isArray(bases) || paperDigest(bytes) !== result ||
      (bytes && (!bytes.length || bytes.length % 168 || bytes.length > 1024 * 168))) throw Error('Invalid paper');
  const stored = await paperStore('readwrite', rolls => rolls.get(model), (rolls, previous) => {
    if (readPreference(key) !== copy || keeper.companion || currentModel !== model) return previous || null;
    const before = paperDigest(previous);
    if (before === result) return bytes;
    if (!bases.includes(before)) return previous || null;
    if (bytes) rolls.put(bytes, model);
    else rolls.delete(model);
    return bytes;
  });
  if (readPreference(key) === copy && currentModel === model && !keeper.companion) {
    if (stored !== bytes && bytes) paperRolls.set(model, {bytes, copy});
    else removePreference(key);
  }
  return stored;
}
/* The roll last stored or read back; no model while the kept one is still being read, and
 * nothing may be written over it then. */
let paperKept = { model: '', revision: -1, seen: -1, seenAt: 0, changedAt: 0, failed: false, local: false };
function paperKeptAs(model, revision, local = false) {
  paperKept = { model, revision, seen: revision, seenAt: 0, changedAt: 0, failed: false, local };
}
/* The current calculator's roll: its bytes, null when it is empty, undefined on failure. */
function paperBytes() {
  if (!cStr(PAPER_FILE, p => cCall('paper_file', p, 1))) return undefined;
  if (!M.FS.analyzePath(PAPER_FILE).exists) return null;
  const bytes = M.FS.readFile(PAPER_FILE);
  M.FS.unlink(PAPER_FILE);
  return bytes;
}
function keepPaper() {
  if (!currentModel || !M || paperKept.model !== currentModel) return;
  const model = currentModel, revision = cCall('paper_revision');
  if (revision === paperKept.revision && !paperKept.failed) return;
  const bytes = paperBytes();
  if (bytes === undefined) return;
  const roll = {bytes, copy: paperRolls.get(model)?.copy};
  paperRolls.set(model, roll);
  paperKeptAs(model, revision, paperKept.local);
  if (paperKept.local) {
    if (!bytes && roll.copy && readPreference(PAPER_CLOSE + model) === roll.copy) removePreference(PAPER_CLOSE + model);
    if (!bytes) { paperRolls.delete(model); resumePaper(model); }
    return;
  }
  if (keeper.companion && keeper.model === model) return;  /* the keeper tab's roll is not ours */
  const kept = paperKept, writes = paperWrites;
  writes.pending.add(bytes);
  paperStore('readwrite', rolls => bytes ? rolls.put(bytes, model) : rolls.delete(model)).then(() => {
    writes.base = bytes;
    if (paperRolls.get(model) !== roll) return;
    paperRolls.delete(model);
    if (writes.copy && readPreference(PAPER_CLOSE + model) === writes.copy) removePreference(PAPER_CLOSE + model);
    writes.copy = null;
  }).catch(() => {
    kept.failed = true;
    note('The printed paper stays in this session; the browser would not store it.');
  }).finally(() => writes.pending.delete(bytes));
}
async function storedPaper(model) {
  try {
    const copy = readPreference(PAPER_CLOSE + model);
    if (copy && !paperRolls.has(model) && !keeper.companion) return await recoverPaper(model, copy);
    return await paperStore('readonly', rolls => rolls.get(model)) || null;
  }
  catch (error) { return undefined; }
}
/* After model `id` opened: its kept roll, unless it has printed or another model opened since. */
async function resumePaper(id) {
  const revision = cCall('paper_revision'), reading = paperKept;
  const stored = await storedPaper(id);
  if (currentModel !== id || paperKept !== reading) return;
  paperWrites = {base: stored, pending: new Set(), copy: null};
  const local = paperRolls.get(id), bytes = local ? local.bytes : stored;
  if (stored === undefined && !local) {
    paperKeptAs(id, revision, true);
    note('The kept paper could not be read. New paper stays in this tab.');
    return;
  }
  if (cCall('paper_revision') !== revision) {   /* it has printed: that roll is the one to keep */
    paperKeptAs(id, revision, !!local || !!stored);
    return;
  }
  if (bytes && bytes.length) {
    M.FS.writeFile(PAPER_FILE, bytes);
    const ok = cStr(PAPER_FILE, p => cCall('paper_file', p, 0));
    M.FS.unlink(PAPER_FILE);
    if (!ok) {
      paperKeptAs(id, revision, true);
      note('The kept printer paper could not be restored. New paper stays in this tab.');
      return;
    }
  } else if (cCall('paper_lines')) cCall('paper_clear');
  paperKeptAs(id, cCall('paper_revision'), !!local);
  if (local) note('This tab’s unsaved paper stays separate. Save it and tear it off to resume the stored roll.');
}
/* With every frame: keep the roll once the printer pauses. */
function paperKeepTimer() {
  if (!currentModel || paperKept.model !== currentModel) return;
  const revision = cCall('paper_revision'), now = performance.now();
  if (revision === paperKept.revision) return;
  if (revision !== paperKept.seen) {
    paperKept.seen = revision;
    paperKept.seenAt = now;
    paperKept.changedAt ||= now;
  }
  if (now - paperKept.seenAt >= KEEP_QUIET_MS || now - paperKept.changedAt >= KEEP_BUSY_MS) keepPaper();
}
window.addEventListener('pagehide', keepPaper);
document.addEventListener('visibilitychange', () => { if (document.hidden) keepPaper(); });

/* The HP-75C's HP-IL devices (doc/native/hp75.md), in loop order: the drives HDRIVE1
 * and HDRIVE2, the printer (on the paper) and DOSLINK. The page keeps each drive's
 * image by name in IndexedDB ('nonpareil-hp75', store 'files', HDRIVE1.DAT the first
 * drive's from the start); the HP-75 uses copies in /hp75, read back before the
 * first HP-75 opens and written as soon as the HP-75 pauses its writing and when the
 * page is hidden or closed. DOSLINK's input is kept too. Its output travels with the saved calculator.
 * The choices are kept in localStorage. */
const HP75_DIR = '/hp75', HP75_DOS_IN = HP75_DIR + '/doslink/EMU_IN.DAT', HP75_DOS_OUT = HP75_DIR + '/doslink/EMU_OUT.DAT';
const HP75_HPIL_KEY = 'nonpareil-hp75-hpil', HP75_DOS_IN_KEY = '#doslink-in';
const HP75_DISC = 1, HP75_PRINTER = 2, HP75_DOSLINK = 4, HP75_DISC2 = 8;
let hp75Hpil = { devices: HP75_DISC | HP75_PRINTER, readOnly: [false, false], disc: ['HDRIVE1.DAT', ''], dosIn: '' };
let hp75Refused = 0;        /* the drives another tab holds */
const HP75_NO_SAVE = 'Another tab is using a drive. That drive is off here and this HP-75 is not saved. Use Save state as and download any changed discs.';
/* One tab at a time writes a stored image, the one holding the Web Lock
 * 'nonpareil-hp75-file-<name>' while the image is in one of its drives. An HP-75
 * in another tab gets no drive for it, so it can never replace that tab's image. */
/* Keep the last saved stamp with the claim. A new claimant always reads
 * from storage, even if /hp75 still has a copy from an earlier mount. */
const hp75Held = new Map();
function claimHp75Disc(name = 'HDRIVE1.DAT') {
  const locks = globalThis.navigator?.locks;
  if (hp75Held.has(name)) return Promise.resolve(true);
  const hold = release => hp75Held.set(name, { release, stamp: null, sent: '', seen: '', seenAt: 0, changedAt: 0, retryAt: 0,
    pending: new Set() });
  if (!locks) {
    hold(() => {});
    hp75Held.get(name).compare = true;
    return Promise.resolve(true);
  }
  return new Promise(resolve => {
    locks.request('nonpareil-hp75-file-' + name, { ifAvailable: true }, lock => {
      if (!lock) { resolve(false); return null; }
      return new Promise(release => { hold(release); resolve(true); });
    }).catch(() => resolve(false));
  });
}
/* Whether another tab has that image in a drive, without taking it. */
async function hp75DiscElsewhere(name) {
  const locks = globalThis.navigator?.locks;
  if (!locks || hp75Held.has(name)) return false;
  try { return (await locks.query()).held.some(lock => lock.name === 'nonpareil-hp75-file-' + name); } catch (e) { return false; }
}
function releaseHp75Disc(name) {
  const held = hp75Held.get(name);
  hp75Held.delete(name);
  if (held) held.release();
}

/* The browser can drop an IndexedDB commit at close. Keep the sectors needed to
 * reach this exact checkpoint from the last confirmed image OR an outstanding
 * write (including a sector subsequently put back the way it was). */
const HP75_CLOSE = 'nonpareil.hp75.close.';
let hp75OwnCopy = '', hp75Draft = '', hp75RecoveryBlocked = false;
const hp75Unrecovered = new Map();
function hp75Digest(data) {
  if (data === undefined) return null; // no file, distinct from a zero-length file
  if (!(data instanceof Uint8Array) || data.length > 65536 * 256) throw new Error('Invalid HP-75 image');
  const ptr = M._malloc(data.length || 1);
  if (!ptr) throw new Error('No memory for HP-75 image');
  try {
    M.HEAPU8.set(data, ptr);
    return text('hp75_digest', ptr, data.length);
  } finally { M._free(ptr); }
}
function hp75SectorDiffers(base, data, at, end) {
  if (!base || end > base.length) return true;
  for (let i = at; i < end; i++) if (base[i] !== data[i]) return true;
  return false;
}
function hp75DiscChanges() {
  const changes = [];
  for (const [name, held] of hp75Held) {
    if (held.stamp === null) continue;
    const stamp = hp75Stamp(hp75ImagePath(name));
    if (held.unread && held.stamp === stamp) continue;
    if (held.conflict || held.unread) throw new Error('HP-75 image unavailable');
    if (!stamp && !held.base) continue;
    const data = M.FS.readFile(hp75ImagePath(name)), bases = [held.base, ...held.pending];
    const sectors = [];
    for (let at = 0; at < data.length; at += 256) {
      const end = Math.min(at + 256, data.length);
      if (!bases.some(base => hp75SectorDiffers(base, data, at, end))) continue;
      // 16K encoded sectors alone exceed the browsers' 5 MiB localStorage limit.
      if (sectors.length === 16384) throw new Error('Disc changes too large');
      sectors.push([at, sessionBase64(data.subarray(at, end))]);
    }
    if (sectors.length || bases.some(base => base?.length !== data.length))
      changes.push({name, size: data.length, bases: bases.map(hp75Digest), result: hp75Digest(data), sectors});
  }
  return changes;
}

/* Publish only after one synchronous write holds BOTH halves. An older page can
 * replace its session key but cannot erase the private recovery file. Only the
 * page that made a copy may supersede it with another checkpoint. */
function keepHp75Pair(key, previous, session) {
  // A retry after a model switch still needs the drives. The printer lock
  // now belongs to a different calculator and says nothing about them.
  if (hp75RecoveryBlocked || hp75Refused) throw new Error('Disc unavailable');
  if (M.FS.analyzePath(HP75_DOS_OUT).exists)
    session = asciiJson({...JSON.parse(session), dosOut: sessionBase64(M.FS.readFile(HP75_DOS_OUT))});
  let copy = '';
  const changes = hp75DiscChanges();
  if (changes.length) {
    // A failed publication must not fill the remaining space with a new file on every retry.
    const discClose = hp75Draft ||= crypto.getRandomValues(new Uint32Array(4)).join('-');
    copy = HP75_CLOSE + discClose;
    session = asciiJson({...JSON.parse(session), discClose, discSum: textSum(JSON.stringify(changes))});
    localStorage.setItem(copy, JSON.stringify({session, changes}));
  }
  if (localStorage.getItem(key) !== previous) throw new Error('Session changed');
  localStorage.setItem(key, session);
  if (hp75OwnCopy) removePreference(hp75OwnCopy);
  if (hp75Draft && !copy) removePreference(HP75_CLOSE + hp75Draft);
  hp75Draft = '';
  hp75OwnCopy = copy;
  return session;
}

function hp75Replay(change, image) {
  const {size, bases, result, sectors} = change, current = hp75Digest(image);
  if (current !== null && current === result) return image;
  const invalid = () => { throw new Error('HP-75 disc or recovery copy changed'); };
  if (!Array.isArray(bases) || !bases.includes(current) || !Number.isInteger(size) ||
      size < 0 || size > 65536 * 256 || !Array.isArray(sectors)) invalid();
  const data = new Uint8Array(size);
  if (image) data.set(image.subarray(0, size));
  let next = 0;
  for (const [at, encoded] of sectors) {
    if (!Number.isInteger(at) || at < next || at >= size || at % 256 || typeof encoded !== 'string' ||
        encoded.length > 344) invalid();
    const bytes = sessionBytes(encoded);
    if (bytes.length !== Math.min(256, size - at)) invalid();
    data.set(bytes, at);
    next = at + 256;
  }
  if (hp75Digest(data) !== result) invalid();
  return data;
}

/* Run before attaching either drive. Compare and patch both images in the same
 * transaction. A close after commit but before cleanup replays as a no-op. */
async function recoverHp75Discs() {
  const key = SESSION_KEY + '75c', saved = sessionBase('75c');
  let copy;
  try {
    for (const k of Object.keys(localStorage))
      if (k.startsWith(HP75_CLOSE)) hp75Unrecovered.set(k, localStorage.getItem(k));
    if (!hp75Unrecovered.size) return;
    copy = HP75_CLOSE + JSON.parse(saved)?.discClose;
  } catch (error) { return; } // loadSession handles an unreadable calculator
  if (!hp75Unrecovered.has(copy)) return;
  const claims = [];
  try {
    const {session, changes} = JSON.parse(hp75Unrecovered.get(copy));
    if (session !== saved || !Array.isArray(changes) || !changes.length ||
        JSON.parse(session).discSum !== textSum(JSON.stringify(changes)))
      throw new Error('Invalid disc recovery copy');
    for (const {name} of changes) {
      if (typeof name !== 'string' || !/^[a-zA-Z0-9._-]{1,62}$/.test(name) || claims.includes(name) ||
          !await claimHp75Disc(name)) throw new Error('Disc unavailable');
      claims.push(name);
    }
    let reads;
    await hp75Store('readwrite', store => {
      reads = claims.map(name => hp75ReadImage(store, name));
      return reads[reads.length - 1].queued;
    }, store => {
      if (localStorage.getItem(key) !== session) throw new Error('Session changed');
      changes.forEach((change, i) => {
        const image = reads[i].finish(), data = hp75Replay(change, image);
        if (image !== data) store.put(data, change.name);
      });
    });
    removePreference(copy);
    hp75Unrecovered.delete(copy);
  } catch (error) {
    hp75RecoveryBlocked = true;
    for (const name of claims) releaseHp75Disc(name);
  }
}

function reportHp75Recovery() {
  if (!hp75Unrecovered.size || $('confirm-dialog').open) return;
  const message = hp75RecoveryBlocked ?
    'A disc changed, is in use or could not be restored. Both drives are off and this calculator is not being saved. Close other tabs and reload to retry.' :
    'The saved calculator changed. Its earlier disc changes were kept separately and were not applied.';
  confirmAction('HP-75 disc changes kept separately', message,
    [{id: 'hp75-save-recovery', label: 'Save recovery file', value: true}], 'Not now').then(save => {
      if (!save) return;
      const files = [...hp75Unrecovered.values()];
      download('hp75-recovery.json', new TextEncoder().encode(files.length === 1 ? files[0] : JSON.stringify(files)), 'application/json');
    });
}

const hp75Store = openDatabase('nonpareil-hp75', 'files');
// A closing tab without Web Locks can submit a whole write, but cannot wait
// for a read. Fold those copies into the image under the same transaction as
// a normal save. Accept only the mounted bytes or this tab's preceding write.
function hp75ReadImage(store, name) {
  const range = IDBKeyRange.bound([name], [name, []]);
  const current = store.get(name), queued = store.getAll(range);
  function finish(pending = queued.result) {
    let bytes = current.result;
    for (const entry of pending) {
      if (sameHp75Image(bytes, entry.base) || entry.after && sameHp75Image(bytes, entry.after))
        bytes = entry.bytes;
    }
    if (pending.length) store.delete(range);
    if (bytes !== current.result) store.put(bytes, name);
    return bytes;
  }
  return {queued, finish};
}
function hp75ImageStore(name, change = null) {
  let read;
  return hp75Store('readwrite', store => {
    read = hp75ReadImage(store, name);
    return read.queued;
  }, (store, pending) => {
    const bytes = read.finish(pending);
    if (!change || !sameHp75Image(bytes, change.base)) return bytes;
    store.put(change.bytes, name);
    return change.bytes;
  });
}
const hp75StoreGet = key => key === HP75_DOS_IN_KEY ? hp75Store('readonly', s => s.get(key)) : hp75ImageStore(key);
const hp75StorePut = (key, bytes) => hp75Store('readwrite', s => s.put(bytes, key));
const hp75StoreDelete = key => hp75Store('readwrite', s => s.delete(key));
async function hp75StoredImages() {
  try {
    const keys = await hp75Store('readonly', s => s.getAllKeys());
    const names = (keys || []).map(key => Array.isArray(key) ? key[0] : key);
    return [...new Set(names.filter(k => typeof k === 'string' && !k.startsWith('#')))].sort();
  } catch (e) {
    return [];
  }
}
const hp75ImagePath = name => HP75_DIR + '/' + name;
function hp75Stamp(path) {
  try {
    const st = M.FS.stat(path);
    return st.size + ':' + (st.mtime instanceof Date ? st.mtime.getTime() : st.mtime);
  } catch (e) {
    return '';
  }
}
/* An image's copy in /hp75 from the store (or none: a blank medium the HP-75's
   INITIALIZE prepares). */
async function hp75Fetch(name) {
  const path = hp75ImagePath(name);
  let bytes;
  try { bytes = await hp75StoreGet(name); }
  catch (e) {
    // A failed read is not permission to overwrite the stored image.
    const held = hp75Held.get(name);
    if (held) held.unread = true;
    note('Could not read ' + name + '. The stored image will not be replaced.');
    return;
  }
  const held = hp75Held.get(name);
  if (held) held.base = bytes;
  if (bytes) M.FS.writeFile(path, bytes);
  else if (hp75Stamp(path)) M.FS.unlink(path);
}
/* Put the chosen devices on the loop of the HP-75 open now and every one opened
   after: each drive's image is claimed first; one another tab holds is left off. */
async function applyHp75Hpil(emptied) {
  const h = hp75Hpil;
  try { M.FS.mkdir(HP75_DIR); } catch (e) { /* exists */ }
  try { M.FS.mkdir(HP75_DIR + '/doslink'); } catch (e) { /* exists */ }
  const bits = [HP75_DISC, HP75_DISC2];
  let devices = hp75RecoveryBlocked ? h.devices & ~(HP75_DISC | HP75_DISC2) : h.devices;
  hp75Refused = 0;
  const wanted = new Set();
  for (let i = 0; i < 2; i++) {
    const name = h.disc[i];
    if (!(devices & bits[i]) || !name) continue;
    // Keep the lock from replay through mounting. Its claim still needs the bytes.
    const mounted = hp75Held.has(name) && hp75Held.get(name).stamp !== null;
    if (!h.readOnly[i]) {
      if (!await claimHp75Disc(name)) { hp75Refused |= bits[i]; devices &= ~bits[i]; continue; }
      wanted.add(name);
    }
    if (!mounted) {
      await hp75Fetch(name);
      if (!h.readOnly[i]) hp75Held.get(name).stamp = hp75Stamp(hp75ImagePath(name));
    }
  }
  if (hp75Refused) note(HP75_NO_SAVE);
  const ro = (h.readOnly[0] ? 1 : 0) | (h.readOnly[1] ? 2 : 0);
  const disc = h.disc.map((name, i) => devices & bits[i] && name ? hp75ImagePath(name) : '');
  const set = (one, two) => withStr(one, d1 => withStr(two, d2 =>
    withStr(h.dosIn ? HP75_DOS_IN : '', dosIn => withStr(HP75_DOS_OUT, dosOut =>
      cCall('hp75_hpil_set', devices, ro, d1, d2, dosIn, dosOut)))));
  /* Another image under the name of the one in the drive is a new medium only after an empty drive. */
  if (emptied >= 0) set(...disc.map((path, i) => i === emptied ? '' : path));
  set(...disc);
  /* Disconnect the previous writer before taking its last snapshot. */
  for (const [name, held] of hp75Held) {
    held.leaving = !wanted.has(name);
    if (held.leaving && held.stamp === null) releaseHp75Disc(name);
    else if (held.leaving) await keepHp75Disc(name);
  }
}
function saveHp75Hpil() {
  try { localStorage.setItem(HP75_HPIL_KEY, JSON.stringify(hp75Hpil)); } catch (e) { /* private mode */ }
}
let hp75Ready;
async function restoreHp75Disc() {
  await recoverHp75Discs();
  try {
    const saved = JSON.parse(localStorage.getItem(HP75_HPIL_KEY) || 'null');
    if (saved && Array.isArray(saved.disc) && saved.disc.length === 2) hp75Hpil = Object.assign(hp75Hpil, saved);
  } catch (e) { /* the defaults */ }
  try { M.FS.mkdir(HP75_DIR); } catch (e) { /* exists */ }
  try { M.FS.mkdir(HP75_DIR + '/doslink'); } catch (e) { /* exists */ }
  try {
    const output = JSON.parse(sessionBase('75c'))?.dosOut;
    if (output !== undefined) M.FS.writeFile(HP75_DOS_OUT, sessionBytes(output));
  } catch (e) { blockedSessions.add('75c'); }
  try {
    const input = await hp75StoreGet(HP75_DOS_IN_KEY);
    // Version 1.0 kept just the bytes and used the name in the settings.
    hp75Hpil.dosIn = input?.name ?? (input ? hp75Hpil.dosIn : '');
    if (hp75Hpil.dosIn) M.FS.writeFile(HP75_DOS_IN, input.bytes ?? input);
  } catch (e) { hp75Hpil.dosIn = ''; }
  await applyHp75Hpil();
}
/* The image as it is now, sent to the store at once. Writes finish in the order they were
 * sent, so one never waits for the one before it. */
async function storeHp75Disc(name, held, stamp, closing) {
  if (held.unread || held.conflict) return false;
  held.sent = stamp;
  held.changedAt = 0;
  let bytes;
  try {
    bytes = M.FS.readFile(hp75ImagePath(name));
    held.pending.add(bytes);
    if (closing && hp75OwnCopy) {
      // Give the browser the end of this task to publish localStorage.
      // If the tab ends here the matching session and sectors are enough.
      // Keep these exact bytes pending across the yield, even if COPY goes on.
      await new Promise(done => setTimeout(done, 0));
      if (held.sent !== stamp || readPreference(SESSION_KEY + '75c') !== sessionBase('75c')) return false;
    }
    if (held.compare) {
      const change = {base: held.base, bytes, after: held.writing};
      held.writing = bytes;
      let saved;
      if (closing) {
        held.order = (held.order || 0) + 1;
        await hp75Store('readwrite', store => store.add(change, [name, held.order]));
        saved = await hp75ImageStore(name);
      } else saved = await hp75ImageStore(name, change);
      if (sameHp75Image(saved, bytes)) held.base = bytes;
      if (held.sent !== stamp) return false; // a later closing copy was already submitted
      held.writing = null;
      if (!sameHp75Image(saved, bytes)) {
        held.conflict = true;
        note('Another tab saved ' + name + '. Download this tab’s image to keep its changes.');
        return false;
      }
    } else {
      await hp75StorePut(name, bytes);
      held.base = bytes;
    }
    held.stamp = stamp;
    return true;
  } catch (e) {
    if (held.sent !== stamp) return false;
    held.sent = '';
    held.writing = null;
    if (e?.name === 'ConstraintError') {
      held.conflict = true;
      note('Another tab saved ' + name + '. Download this tab’s image to keep its changes.');
      return false;
    }
    held.retryAt = performance.now() + KEEP_BUSY_MS;
    note('The HP-75 disc ' + name + ' stays in this session; the browser would not store it.');
    return false; // keep the dirty stamp and claim for the next retry
  } finally { held.pending.delete(bytes); }
}
/* Only a disconnected drive must drain later edits before releasing its claim.
 * On a live drive the next timer or checkpoint owns any later sector. */
async function flushHp75Disc(name, held, closing) {
  do {
    const stamp = hp75Stamp(hp75ImagePath(name));
    if (!stamp || stamp === held.stamp) break;
    if (!await storeHp75Disc(name, held, stamp, closing)) return;
  } while (held.leaving);
  if (held.leaving) releaseHp75Disc(name);
}
function keepHp75Disc(only) {
  if (!M) return;
  const writes = [];
  for (const [name, held] of hp75Held) {
    if (typeof only === 'string' && name !== only) continue;
    if (held.stamp === null) continue; // still fetching
    const stamp = hp75Stamp(hp75ImagePath(name));
    const closing = typeof only !== 'string';
    const submitted = held.compare ? held.queued : held.sent;
    if (!held.saving || closing && stamp && stamp !== held.stamp && stamp !== submitted) {
      // Even a normal save of the same stamp might still be waiting for its read.
      if (closing) held.queued = stamp;
      const saving = flushHp75Disc(name, held, closing).finally(() => {
        if (held.saving === saving) { held.saving = null; held.queued = ''; }
      });
      held.saving = saving;
    }
    writes.push(held.saving);
  }
  return Promise.all(writes);
}
/* With every frame: keep an image once the HP-75 has finished writing it. */
function hp75DiscTimer() {
  if (!M) return;
  const now = performance.now();
  for (const [name, kept] of hp75Held) {
    if (kept.stamp === null || kept.unread || kept.conflict || kept.saving || now < kept.retryAt) continue;
    const stamp = hp75Stamp(hp75ImagePath(name));
    if (!stamp || stamp === kept.stamp) { kept.changedAt = 0; continue; }
    if (stamp !== kept.seen || !kept.changedAt) {
      kept.seen = stamp;
      kept.seenAt = now;
      kept.changedAt ||= now;
    }
    if (now - kept.changedAt < KEEP_BUSY_MS) {
      if (now - kept.seenAt < KEEP_QUIET_MS) continue;
      // A pause between sectors is not the end of a COPY.
      const drive = hp75Hpil.disc.indexOf(name);
      if (currentModel === '75c' && drive >= 0 && !cCall('hp75_disc_stamp', drive)) continue;
    }
    if (currentModel !== '75c') { keepHp75Disc(name); continue; }
    // A frame or the status timer can still run after beforeunload. Take
    // the same paired checkpoint here, without advancing time or releasing keys.
    const state = stagedResult('checkpoint.nst', path => cStr(path, p => cCall('state_save_auto', p)));
    if (!state || !keepSession('75c', stateWithCardLibrary(state))) {
      kept.retryAt = now + KEEP_BUSY_MS;
      if (!state) sessionNotKept('75c');
      continue;
    }
    keepHp75Disc();
    return;
  }
}

/* (Re)start the tick loop only when none is running, so failure paths
 * can revive a preserved calculator without double-speed rAF chains. */
function ensureLoop() {
  if (statusTimer)
    return;
  startLoop();
}

/* Appearance variants: models with more than one look — the
 * HP-35's four versions, the silver HP-01, the blanknut HP-41s — as faces of
 * the same model, listed in models.json appearance_variants and chosen like
 * the skin; the choice is remembered per model. */
function appearanceVariants(entry) {
  return (entry && entry.appearance_variants) || [];
}
/* The pac face a skin belongs to and that face's variants (serve.py lists each
 * pac <variant> as another KML beside the base one, as Win32 does), or none. */
function pacFamily(entry, skin) {
  const chosen = ((entry && entry.variants) || []).find(v => v.variant === skin && v.pac);
  if (!chosen) return [];
  const base = chosen.pac_base || chosen.variant;
  const family = entry.variants.filter(v => v.pac && (v.variant === base || v.pac_base === base));
  return family.length > 1 ? family : [];
}

/* Skins of a model: '' (stock), its orientation variants, and its adaptive
 * vector face when the manifest lists it (adaptive-skins-poc.md):
 * "adaptive", one skin that is portrait when the canvas is taller than square
 * and landscape when wider (the core picks the face; 0.16 retired
 * the separate "portrait-adaptive" twins). */
function adaptiveSkins(entry) {
  return entry ? [entry.adaptive].filter(Boolean) : [];
}
/* 0.16: "Lock orientation" keeps a model in the orientation it
 * shows when locked (it used to lock the core's
 * np_standard_orientation), stored per model as
 * nonpareil.orientationLock.<id> = "L" or "P" (absent: the shape chooses). */
const ORIENTATION_LOCK = 'nonpareil.orientationLock.';
/* The orientation a model was last shown in, locked or not (Rotate, or a canvas dragged to the
 * other shape), remembered like its size and Compact: nonpareil.orientation.<id> = "L" or "P"
 * (absent: the model's standard one). A lock, when set, wins. */
const ORIENTATION_SHOWN = 'nonpareil.orientation.';
let orientationReady = '';
function applyOrientationLock() {
  if (!M || !currentModel) return;
  const saved = readPreference(ORIENTATION_LOCK + currentModel);
  cCall('set_orientation_lock', saved === 'L' ? 76 : saved === 'P' ? 80 : 0);
  if (!saved && isAdaptive() && cCall('two_orientations')) {
    const shown = readPreference(ORIENTATION_SHOWN + currentModel);
    if (shown === 'L' || shown === 'P') cCall('show_orientation', shown.charCodeAt(0));
  }
  orientationReady = currentModel;
  syncOrientationControl();
}
function rememberOrientation() {
  if (!currentModel || orientationReady !== currentModel || !isAdaptive() || !cCall('two_orientations')) return;
  writePreference(ORIENTATION_SHOWN + currentModel, String.fromCharCode(cCall('shown_orientation')));
}
function syncOrientationControl() {
  const box = $('orientation-lock');
  if (!box) return;
  const two = isAdaptive() && !!cCall('two_orientations');
  box.disabled = !two;
  box.checked = two && cCall('orientation_lock') !== 0;
  $('orientation-lock-label').hidden = !two;
}
/* A Rotate button after the skin menu, as in emu-web: it turns
 * the calculator to its other orientation. An adaptive face with a landscape
 * and a portrait face turns in place at the same scale, as Windows' Rotate
 * Orientation does; a bitmap skin with a paired orientation skin (its
 * "landscape" or "portrait" variant) switches to that skin. A faceplate with
 * one orientation shows no button. With Lock orientation on it turns the
 * calculator all the same and the lock follows (as Android). */
const ROTATIONS = { L: 'Landscape', P: 'Portrait' };
function bitmapRotationPartner() {
  const entry = manifestEntry(currentModel);
  if (!entry || isAdaptive()) return null;
  const paired = (entry.variants || []).find(v => !v.pac && (v.variant === 'landscape' || v.variant === 'portrait'));
  if (!paired) return null;
  if (currentSkin === '') return paired.variant;
  return currentSkin === paired.variant && stockShipped(entry) ? '' : null;
}
function shownOrientation() {
  if (isAdaptive()) return String.fromCharCode(cCall('shown_orientation'));
  return cCall('width') >= cCall('height') ? 'L' : 'P';
}
function otherOrientation() { return shownOrientation() === 'L' ? 'P' : 'L'; }
function syncRotateControl() {
  const button = $('rotate-button');
  const two = !!currentModel && (isAdaptive() ? !!cCall('two_orientations') : bitmapRotationPartner() !== null);
  button.hidden = !two;
  if (!two) return;
  button.disabled = false;
  button.title = 'Rotate to ' + ROTATIONS[otherOrientation()].toLowerCase() +
    (isAdaptive() && cCall('orientation_lock') !== 0 ? ' (the orientation lock follows)' : '');
}
async function rotateTo(orientation) {
  const model = currentModel;
  if (!model || orientation === shownOrientation()) return;
  if (isAdaptive()) {
    if (!cCall('two_orientations')) return;
    /* As on Android: a locked calculator turns all the
     * same, and the lock follows it to the new orientation. */
    if (cCall('orientation_lock')) {
      cCall('set_orientation_lock', orientation.charCodeAt(0));
      writePreference(ORIENTATION_LOCK + model, orientation);
    }
    /* The other shape picks the other face; its own proportions at the
     * current scale (or fitted) follow. */
    cCall('set_render_size', cCall('height'), cCall('width'));
    imageData = null;
    adaptiveSize = null;
    applyZoom();
    drawFace();
    return;
  }
  const partner = bitmapRotationPartner();
  if (partner === null) return;
  try {
    if (await openModel(model, partner)) {
      writePreference(SKIN_CHOICE + model, partner);
      removePreference(VARIANT_CHOICE + model);
    }
  } catch (error) {
    note('Rotate failed: ' + error.message);
  } finally {
    if (currentModel === model) configureSkinSelector();
  }
}
/* Compact mode, after Rotate: the default face's compact
 * view (the display, keys and switches without the case, nameplate and
 * margins), remembered per model as nonpareil.compact.<id> = "1". Disabled
 * for a faceplate without one (Photo, Classic and loaded skins). */
const COMPACT_PREFERENCE = 'nonpareil.compact.';
function applyCompact() {
  if (!M || !currentModel) return;
  if (isAdaptive() && cCall('has_compact'))
    cCall('set_compact', readPreference(COMPACT_PREFERENCE + currentModel) === '1' ? 1 : 0);
  syncCompactControl();
  applyMagnify();
  applyKeymapLabels();
}
/* Magnify display, in Appearance: larger digits in the same glass, as View > Magnify Display in
 * Nonpareil+; off by default, remembered per model and orientation as
 * nonpareil.magnify.<id>.L or .P = "1". */
function magnifyPreference(orientation) { return 'nonpareil.magnify.' + currentModel + '.' + orientation; }
function applyMagnify() {
  if (cCall('has_magnify'))
    for (const orientation of ['L', 'P'])
      cCall('set_magnify_orientation', orientation.charCodeAt(0), readPreference(magnifyPreference(orientation)) === '1' ? 1 : 0);
  syncMagnifyControl();
}
function syncMagnifyControl() {
  const has = !!currentModel && !!cCall('has_magnify');
  $('magnify-label').hidden = !has;
  /** @type {HTMLInputElement} */ ($('magnify-display')).checked = has && !!cCall('magnify');
}
/* Show keyboard mappings, in the Keyboard tab: each key of a
 * default face shows the computer keys that press it, remembered per model as
 * nonpareil.keymap-labels.<id> = "0" once turned off. Disabled for the other faceplates. */
const KEYMAP_LABELS_PREFERENCE = 'nonpareil.keymap-labels.';
/* On unless turned off, as the Android app always has it. */
const EXPAND_KEYS_PREFERENCE = 'nonpareil.expand-keys';
function applyKeyHitAreas() {
  const on = readPreference(EXPAND_KEYS_PREFERENCE) !== '0';
  /** @type {HTMLInputElement} */ ($('expand-keys')).checked = on;
  if (M && currentModel) cCall('set_key_gutters', on ? 1 : 0);
}
function applyKeymapLabels() {
  if (!M || !currentModel) return;
  applyKeyHitAreas();
  showKeymapLabels();
  syncKeymapLabelsControl();
}
function keymapLabelsWanted() {
  return readPreference(KEYMAP_LABELS_PREFERENCE + currentModel) !== '0';
}
/* The names are on the keys only while the Keyboard Labels panel is open. */
function showKeymapLabels() {
  if (!M || !currentModel || !isAdaptive() || !cCall('has_keymap_labels')) return;
  const on = shownPanels().includes('keyboard') && keymapLabelsWanted() ? 1 : 0;
  if (on === (cCall('keymap_labels') ? 1 : 0)) return;
  cCall('set_keymap_labels', on);
  drawFace();
}
function syncKeymapLabelsControl() {
  const box = $('keymap-labels');
  if (!box) return;
  const has = !!currentModel && isAdaptive() && !!cCall('has_keymap_labels');
  box.disabled = !has;
  box.checked = has && keymapLabelsWanted();
  $('keymap-labels-label').title = has ?
    'While this panel is open, print on each key the computer key that presses it (remembered per model)' :
    'Keyboard mappings show on the Default faces; this faceplate has none';
}
function syncCompactControl() {
  const box = $('compact-mode');
  const has = !!currentModel && isAdaptive() && !!cCall('has_compact');
  $('compact-label').hidden = !has;
  box.disabled = !has;
  box.checked = has && !!cCall('compact');
  $('compact-label').title = 'Show only the display, keys and switches, without the case, nameplate and margins (remembered per model)';
}
function knownSkin(entry, skin) {
  if (entry && typeof skin === 'string' && skin.startsWith('loaded:'))
    return loadedSkins.has(skin) && loadedSkins.get(skin).model === entry.id;
  return !!entry && ((entry.variants || []).some((v) => v.variant === skin) ||
    appearanceVariants(entry).some((v) => v.variant === skin) ||
    adaptiveSkins(entry).some((a) => a.variant === skin));
}
/* Files to stage beside the KML and NCD: the KML's images, or the adaptive
 * face's manifest list (face descriptions and fonts). */
function skinFiles(entry, id, skin, kmlText) {
  const adaptive = adaptiveSkins(entry).find((a) => a.variant === skin) ||
    appearanceVariants(entry).find((v) => v.variant === skin) ||
    (entry.variants || []).find(v => v.variant === skin && v.pac);
  if (adaptive?.pac && !adaptive.files) {
    // The published Classic manifest lists models. Its bitmap KML names
    // the assets, so a static server need not expose directory listings.
    const files = [...imageReferences(kmlText)];
    if (!files.length || files.some(name => !/^[A-Za-z0-9_-][A-Za-z0-9_.-]{0,123}\.png$/i.test(name)))
      throw new Error('Invalid Classic faceplate image list');
    return files;
  }
  if (adaptive)
    return adaptive.files.filter((f) => f !== id + '.kml' && f !== id + '.ncd');
  return imageReferences(kmlText);
}

/* Directory serving a model id + skin ('' stock, else variant).  The
 * variant directory name is <model>-<variant> and the KML basename
 * always equals the model id. */
function skinDirectory(id, skin) {
  return '/faceplates/' + (skin ? id + '-' + skin : id);
}

async function stageFace(id, skin) {
  const entry = manifestEntry(id);
  const pac = (entry.variants || []).find(v => v.variant === skin && v.pac);
  const folder = skin ? id + '-' + skin : id;
  const dir = pac ? '/faceplate-pacs/' + pac.pac + '/' + (pac.folder || folder) +
    (pac.pac_variant ? '-' + pac.pac_variant : '') : skinDirectory(id, skin);
  const source = pac ? (pac.pac_path || 'faceplate-pacs/' + pac.pac) + '/' + (pac.folder || folder) :
    (splitLayout ? 'faceplates/' : 'calculators/') + folder;
  const firmware = 'calculators/' + (splitLayout ? id : folder);
  const romDir = '/calculators/' + id;
  M.FS.mkdirTree(dir);
  M.FS.mkdirTree(romDir);
  const kml = await fetchCalculatorAsset(source + '/' + encodeURIComponent(pac?.kml || id + '.kml'), 'KML');
  M.FS.writeFile(dir + '/' + id + '.kml', kml);
  for (const name of skinFiles(entry, id, skin, new TextDecoder('latin1').decode(kml))) {
    M.FS.writeFile(dir + '/' + name, await fetchCalculatorAsset(source + '/' + encodeURIComponent(name), 'face file'));
  }
  const firmwareNames = splitLayout ? entry.firmware.map(file => file.slice(0, -4)) : [id, ...(FIRMWARE_NCDS[id] || [])];
  for (const name of firmwareNames) {
    const path = romDir + '/' + name + '.ncd';
    if (M.FS.analyzePath(path).exists) continue;
    try {
      M.FS.writeFile(path, await fetchCalculatorAsset(firmware + '/' + name + '.ncd', 'NCD'));
    } catch (error) {
      if (name === id) throw error;
    }
  }
  /* the ROMs the firmware loads beside its NCD (the HP-75C's roms/, models.json "roms") */
  if (entry.roms?.length) M.FS.mkdirTree(romDir + '/roms');
  for (const name of entry.roms || []) {
    const path = romDir + '/roms/' + name;
    if (M.FS.analyzePath(path).exists) continue;
    M.FS.writeFile(path, await fetchCalculatorAsset('calculators/' + id + '/roms/' + encodeURIComponent(name), 'ROM'));
  }
  const path = dir + '/' + id + '.kml';
  if (pac && (!cStr(path, p => cCall('skin_preflight', p)) || text('skin_preflight_model') !== id))
    throw new Error(text('skin_preflight_error') || 'Faceplate model differs from the pac manifest.');
  return path;
}

/* Stage a bundled variant beside the current model and select it with
 * the native presentation-only skin transaction. */
async function switchSkin(id, skin, retry) {
  if (skin.startsWith('loaded:')) return switchLoadedSkin(id, skin);
  const generation = ++modelGeneration;
  try {
    const entry = manifestEntry(id);
    if (skin && !knownSkin(entry, skin))
      throw new Error('unknown skin ' + skin + ' for ' + id);
    const kmlPath = await stageFace(id, skin);
    if (generation !== modelGeneration)
      return;
    const ok = cStr(kmlPath, (p) => cCall('select_skin', p));
    if (!ok)
      throw new Error(text('select_skin_error') || 'np_select_skin failed');
    releaseInputs();
    currentSkin = skin;
    updateModelTitle();
    imageData = null;      /* canvas size may change with the layout */
    adaptiveSize = null;
    applyCompact();
    applyOrientationLock();
    faviconPending = true;
    applyZoom();
    drawFace();
    configureVariantSelector();
    configureOverlayMenu();
    configureSkinSelector();
    updateStatusLine();
    /* A face can have a back label of its own (the Collector's Editions'). */
    surface.requestAnimationFrame(renderBackTab);
    refreshHp75Screen();
  } catch (error) {
    if (generation !== modelGeneration) return;   /* another choice came between */
    loadFailed('Skin switch failed: ' + error.message + ' (previous skin kept).',
               'This faceplate could not be loaded. ' + loadProblem(error), retry || (() => openModel(id, skin)));
  }
}

/* Fetch one prepared model directory (KML, NCD and every referenced
 * skin image) into MEMFS, then open it through the bridge.  The active
 * calculator keeps running until the candidate is fully staged and
 * npw_open_skin has succeeded (transactional swap in native/web.c); on any
 * failure the previous calculator stays current and its tick loop is
 * revived.
 * options.fresh (the New): open a genuinely new core of the same
 * model instead of the presentation-only skin shortcut, and report the
 * outcome — true when this call's model and skin are the ones running,
 * false when a newer selection superseded it; failures throw and leave the
 * previous calculator running.  With a loaded skin, fresh hands the skin
 * to the native open transaction (attachSkin/attachKey): it is validated
 * on the candidate core before any swap. */
async function openModel(id, skin = defaultSkin(id), options = {}) {
  return showLoading(() => stageAndOpen(id, skin, options));
}
async function stageAndOpen(id, skin, options) {
  /* Same calculator, different skin: swap presentation only through
   * np_select_skin.  The simulator, state, peripherals and run flag
   * keep their identity, and a failed selection leaves both the old
   * skin and the core untouched (no state save/restore churn). */
  if (!options.fresh && id === currentModel && skin !== currentSkin) {
    await switchSkin(id, skin, options.retry);
    return currentModel === id && currentSkin === skin;
  }
  /* A loaded skin dresses the model's packaged face: a fresh
   * open (the New) attaches it inside the NATIVE transaction
   * (options.attachSkin below), which validates the skin on the
   * candidate core before any swap; an ordinary switch dresses the
   * running calculator afterwards. */
  if (skin.startsWith('loaded:')) {
    const loaded = loadedSkins.get(skin);
    if (!loaded || loaded.model !== id) return false;
    if (options.fresh)
      return stageAndOpen(id, defaultSkin(id),
                          {...options, attachSkin: loaded.kml, attachKey: skin});
    const opened = await stageAndOpen(id, defaultSkin(id), options);
    if (opened && currentModel === id) {
      await switchSkin(id, skin);
      /* True only when the loaded skin really reattached: a failed
       * switch keeps the packaged face running and must not read as
       * success (New reports the outcome). */
      return currentModel === id && currentSkin === skin;
    }
    return false;
  }
  const generation = ++modelGeneration;
  try {
    const entry = manifestEntry(id);
    if (skin && !knownSkin(entry, skin))
      throw new Error('unknown skin ' + skin + ' for ' + id);
    const kmlPath = await stageFace(id, skin);
    if (generation !== modelGeneration) return false;
    if (OVERLAY_MODELS.test(id)) {          /* the overlay library, before the state names an overlay */
      await ensureOverlayLibrary();
      if (generation !== modelGeneration) return false;
    }

    // A tab opened on another model may predate the HP-75's closing copy.
    // Read its session and claim its drives together, once, at first use.
    if (id === '75c') {
      await (hp75Ready ||= restoreHp75Disc());
      if (generation !== modelGeneration) return false;
    }

    /* The candidate applies its own saved state, and — when New carries a
     * loaded skin — that skin, inside the ONE native transaction
     * (npw_open_skin); a rejected state or skin discards only the
     * candidate and leaves the previous calculator, skin and prefs
     * running.  A fresh open (the New) skips the saved state as an
     * input: the file itself is only deleted at New's commit point, after
     * this open succeeded, so an aborted or superseded open leaves it
     * untouched. */
    const path = statePath(id);
    sessionBase(id);
    let given = options.state || null;   /* Open State: this file instead of the kept session */
    if (given && id.startsWith('41')) {
      given = await stageStateModules(given);
      if (generation !== modelGeneration) return false;
    }
    let saved = currentModel !== id && !options.fresh && !given && !M.FS.analyzePath(path).exists ? loadSession(id) : null;
    if (saved) {
      saved = await stageStateModules(saved);
      if (generation !== modelGeneration) return false;
      M.FS.mkdirTree('/states');
      M.FS.writeFile(path, saved);
    }
    if (!await allowToolSwitch(generation, {clearing: !!options.fresh})) {
      if (generation !== modelGeneration) return false;
      $('model-select').value = currentModel || '';
      return false;
    }
    if (generation !== modelGeneration) return false;

    /* Abort on a failed save: destroying the old calculator without
     * persisting it would silently discard the session. */
    if (!saveCurrentModelState(id)) {
      note('State save for ' + currentModel +
           ' failed; switch aborted, calculator kept.');
      throw new Error('State save failed; calculator kept.');
    }
    let hasState = !!given || (!options.fresh && M.FS.analyzePath(path).exists);
    const open = (kml, state, attach) =>
      cStr(kml, (k) => cStr(state || '', (s) => cStr(attach || '',
        (a) => cCall('open_skin', k, s, a))));
    keepPaper();   /* the outgoing calculator's roll, before it closes */
    let ok = given ? withStaged('state.nst', given, p => open(kmlPath, p, options.attachSkin)) :
      open(kmlPath, hasState ? path : null, options.attachSkin);
    if (!ok && saved) {
      stageUnlink(path);
      blockedSessions.add(id);
      hasState = false;
      ok = open(kmlPath, null, options.attachSkin);
    }
    if (generation !== modelGeneration) {
      /* A newer model won the race: close only the candidate we opened. */
      if (ok)
        cCall('close'); /* npw_open_skin swapped it in; newest re-opens */
      return false;
    }
    /* A rejected state or skin discards only the candidate (the note
     * above) and throws here: the previous calculator keeps running. */
    if (!ok)
      throw new Error(text('error') || 'np_open failed');

    releaseInputs();
    activeCard = null;
    adaptiveSize = null;
    // Each label has its own size. A width and height set for the last one stay only while the
    // tab is open and this label can be rearranged to them too.
    if (currentModel !== id && !(Array.isArray(backSizing) && shownPanels().includes('back') &&
        cCall('back_diagram_reflowable'))) loadBackSizing(id);
    currentModel = id;
    if (given) unsavedSessions.set(id, given);
    savedFrame = -1;
    if (id === '75c' || unsavedSessions.has('75c')) window.addEventListener('beforeunload', leavingHp75);
    else window.removeEventListener('beforeunload', leavingHp75);
    faceRecovered();
    orientationReady = '';
    pasteNotice('');
    keeperFollow(id);
    paperKeptAs('', -1);
    resumePaper(id);
    if (id === '75c' && hp75Refused) note(HP75_NO_SAVE);
    restoreInsertedCard(null, hasState && cCall('card_flags') ? given || M.FS.readFile(statePath(id)) : null);
    faviconPending = true;   /* showActiveCard paints the first frame */
    applyCompact();
    applyOrientationLock();
    $('model-select').value = id;
    showActiveCard();
    currentSkin = options.attachKey || skin;
    writePreference('nonpareil.model', id);
    /* No plain-text duplicate beside the dropdown;
     * the full name lives in the dropdown and the document title. */
    updateModelTitle();
    $('display-text').textContent = '';
    configureVariantSelector();
    configureHp41Font();
    configureOverlayMenu();
    configureSkinSelector();
    applyFirmwarePreference(id, hasState);
    configureFirmwareSelector();
    renderKeyboardHelp();
    /* Size the face before its first frame (an adaptive face is laid out
     * at the canvas's device size), as switchSkin does. */
    imageData = null;
    faviconPending = true;
    applyZoom();
    followCalculator();
    /* Restored calculators keep running; a state saved while paused
     * would otherwise resume frozen and look dead. The speed is this
     * model's remembered choice, defaulting to 1x. */
    cCall('set_speed', parseFloat(applySpeedPreference(id)));
    cCall('start');
    updateStatusLine();
    startLoop();
    replaceModelHash(id);
    if (hasState) showStateNotice('Saved state restored');
    askBlockedSession(id).then(() => {
      if (id === '75c' && currentModel === id) reportHp75Recovery();
    });
    listKeptStates(id, options.backup);
    return true;
  } catch (error) {
    /* The preserved calculator must keep ticking after a failed load. */
    ensureLoop();
    throw error;
  }
}

function closeModel() {
  modelGeneration++;
  cancelHp41CardCheck();
  stopLoop();
  releaseInputs();
  keepPaper();
  keeperLeave();
  if (currentModel)
    cCall('close');
  currentModel = null;
  window.removeEventListener('beforeunload', leavingHp75);
  orientationReady = '';
  currentSkin = '';
  configureBeepSetting();
  faviconPending = false;
  if (faviconLink)
    faviconLink.href = FAVICON_DEFAULT;
}

/* ---- Tab icon ---------------------------------------------------------- */
/* The tab shows the calculator that is running, as
   a PNG of its face, centred with transparent padding. Without a calculator
   (before the first one opens, or
   when none can) the page's own favicon.ico, the HP-35, stays. The face is
   taken from the frames painted as a calculator or a skin opens; the last
   of them shows the adaptive face laid out at the canvas's size. */
const faviconLink = /** @type {HTMLLinkElement|null} */ (document.querySelector('link[rel="icon"]'));
const FAVICON_DEFAULT = faviconLink?.getAttribute('href') || 'favicon.ico';
let faviconPending = false;
let faviconUpdates = 0;
function updateFavicon() {
  if (!faviconLink || !currentModel || !faceCanvas.width || !faceCanvas.height)
    return;
  const size = 128, inset = size * 7 / 8;
  const icon = document.createElement('canvas');
  icon.width = icon.height = size;
  const g = icon.getContext('2d');
  const k = inset / Math.max(faceCanvas.width, faceCanvas.height);
  g.imageSmoothingQuality = 'high';
  g.drawImage(faceCanvas, (size - faceCanvas.width * k) / 2, (size - faceCanvas.height * k) / 2,
              faceCanvas.width * k, faceCanvas.height * k);
  faviconLink.href = icon.toDataURL('image/png');
  faviconUpdates++;
}

/* ---- Rendering and simulation loop ----------------------------------- */

const faceCanvas = $('face');
faceCanvas.tabIndex = 0; // Calculator input needs a focus target outside toolbar controls.
showTabFocus(faceCanvas);
let imageData = null;

// Only measurement and painting live here. The portable native fitter owns
// wrapping, font selection, title/ID reservation and glyph containment.
let cardBandCache = null;
const cardBandFont = px => `${px}px Arial, sans-serif`;
const cardMeasureContext = document.createElement('canvas').getContext('2d');
function measureCardText(value, px) {
  cardMeasureContext.font = cardBandFont(px);
  cardMeasureContext.textAlign = 'left';
  cardMeasureContext.textBaseline = 'alphabetic';
  const m = cardMeasureContext.measureText(value);
  return [m.width, -m.actualBoundingBoxLeft, m.actualBoundingBoxRight,
    Math.max(0, m.actualBoundingBoxAscent), Math.max(0, m.actualBoundingBoxDescent),
    Math.max((m.fontBoundingBoxAscent ?? m.actualBoundingBoxAscent) +
      (m.fontBoundingBoxDescent ?? m.actualBoundingBoxDescent),
      m.actualBoundingBoxAscent + m.actualBoundingBoxDescent)];
}
/* ---- The drawn card ---------------------------------------------------
 * A card is shown as its drawn diagram (<card>.vector, painted by the core),
 * fetched beside the staged card when it is
 * loaded. Clicking the card on the faceplate switches it between the diagram
 * and its labels as text. A new card starts with its diagram when available. */
const CARD_ART_FILE_BYTES = 4 * 1024 * 1024; // native np_card_vector_load bound
/* A click switches the active card to text until it is toggled or replaced. */
let cardPictureText = false;
// {card, serial, state: 'loading'|'ready'|'none', written, drawn}
let cardArt = null;
let cardArtSerial = 0;
// The Card Library's selected card (showCardPreview).
let previewCard = null;
let previewDrawn = false;
let previewText = false;
let previewSerial = 0;
let previewWritten = [];
function releaseCardArt() {
  cardArtSerial++;
  if (cardArt) {
    cCall('card_drawn_free'); // idempotent; native state is single
    // Fetched sidecars live only while their card is loaded (or selected); imported ones stay.
    for (const path of cardArt.written) if (!previewWritten.includes(path)) dropFetchedSidecar(path);
  }
  cardArt = null;
}
function cardArtTarget() {
  return activeCard && activeCard.model.split('/').includes(currentModel) ? activeCard : null;
}
/* Load once per card load; free on card change or eject. */
function syncCardArt() {
  const card = cardArtTarget();
  if ((cardArt ? cardArt.card : null) === card) return;
  releaseCardArt();
  if (!card) return;
  const serial = cardArtSerial;
  cardArt = {card, serial, state: 'loading', written: [], drawn: false};
  if (!card.lib || card.labelled) {
    cardArt.drawn = !!cCall('card_drawn_load', 0);
    cardArt.state = cardArt.drawn ? 'ready' : 'none';
    return;
  }
  const art = cardArt;
  stageCardSidecar(card, '.vector', () => serial === cardArtSerial, art.written).catch(() => false).then(drawn => {
    if (serial !== cardArtSerial) return;
    cardArt.drawn = drawn ? cStr(card.lib.dir + '/' + card.file, p => cCall('card_drawn_load', p)) === 1 :
      card.sourceModel === '65' && currentModel !== '65' && !!cCall('card_drawn_load', 0);
    cardArt.state = cardArt.drawn ? 'ready' : 'none';
    cardBandCache = null;
    if (currentModel) drawFace();
  });
}
function memfsFileSize(path) {
  try { return M.FS.stat(path).size; } catch (_) { return 0; }
}
async function sha256Hex(bytes) {
  const digest = await crypto.subtle.digest('SHA-256', bytes);
  return Array.from(new Uint8Array(digest), b => b.toString(16).padStart(2, '0')).join('');
}
/* The drawn card's .vector beside the staged card, fetched and checked
 * against the inventory digest. The loaded card's band and the library's
 * preview share a fetched file: each lists it in `written`,
 * and it goes when neither needs it. Files that came with a library stay. */
const fetchedSidecars = new Set();
function dropFetchedSidecar(path) {
  if (!fetchedSidecars.delete(path)) return;
  stageUnlink(path);
}
async function stageCardSidecar(card, suffix, current, written) {
  const lib = card.lib, name = card.file + suffix, path = lib.dir + '/' + name;
  if (memfsFileSize(path)) {
    if (fetchedSidecars.has(path)) written.push(path);
    return true;
  }
  const collections = bundledCardInventory && Array.isArray(bundledCardInventory.collections) ?
    bundledCardInventory.collections : [];
  const collection = collections.find(c => c && c.id === lib.source);
  if (!collection || !collection.files || typeof collection.files !== 'object' ||
      !Object.hasOwn(collection.files, name)) return false;
  const data = await fetchBinary(cardAssetUrl(collection.id, name));
  if (!data.length || data.length > CARD_ART_FILE_BYTES) return false;
  if (globalThis.crypto && crypto.subtle &&
      await sha256Hex(data) !== String(collection.files[name]).toLowerCase()) return false;
  if (!current() || !cardLibraries.includes(lib)) return false;
  if (!memfsFileSize(path)) { // the other user may have staged it meanwhile
    M.FS.writeFile(path, data);
    fetchedSidecars.add(path);
  }
  if (fetchedSidecars.has(path)) written.push(path);
  return true;
}
function paintDrawnCard(geometry, insets, contour) {
  const [x, y, w, h] = geometry[0];
  const center = cell => cell[0] + cell[2] / 2 - x;
  const count = contour?.length ?? 0;
  const points = count ? M._malloc(count * 16) : 0;
  if (count && !points) return null;
  let pointer;
  try {
    if (points) {
      const coords = new Float64Array(M.HEAPU8.buffer, points, count * 2);
      contour.forEach(([px, py], i) => {
        coords[2 * i] = px - x;
        coords[2 * i + 1] = py - y;
      });
    }
    pointer = cCall('card_drawn_picture', w, h, center(geometry[2]), center(geometry[6]),
      ...(insets ?? [0, 0, 0, 0]), points, count);
  } finally {
    if (points) M._free(points);
  }
  if (!pointer) return null;
  const source = new Uint32Array(M.HEAPU8.buffer, pointer, w * h);
  const image = new ImageData(w, h);
  const target = new Uint32Array(image.data.buffer);
  for (let j = 0; j < source.length; j++) {
    const v = source[j];
    target[j] = (v & 0xff000000) | ((v & 0xff) << 16) | (v & 0xff00) | ((v >>> 16) & 0xff);
  }
  const canvas = document.createElement('canvas');
  canvas.width = w;
  canvas.height = h;
  canvas.getContext('2d').putImageData(image, 0, 0);
  return {canvas, x, y};
}
function cardBandHeading(geometry, id) {
  return cStr(activeCard.title, name => cStr(id, p =>
    JSON.parse(text('card_text_heading', name, p, ...geometry[1],
      Math.max(6, Math.min(128, geometry[1][3] - 1)), 6))));
}
/* Lay out the band for one geometry: skin pixels for the faceplate bitmap,
 * or device pixels for the sharp overlay below. Admission of the original
 * art, and the text fit, depend on that size, so both are decided here. */
function buildCardBand(geometry, insets = geometry?.[12]) {
  const contour = geometry?.[13];
  const band = {geometry, insets, contour, cells: [], originalArt: false, drawn: null};
  if (!geometry) return band;
  if (cardArt && cardArt.drawn && !cardPictureText)
    band.drawn = paintDrawnCard(geometry, insets, contour);
  band.originalArt = !!band.drawn;
  if (!band.drawn) {
    M.cardTextMeasure = measureCardText;
    const heading = cardBandHeading(geometry, activeCard.name ? '[' + activeCard.name + ']' : '');
    if (!heading) return band;
    band.cells.push(...heading);
    for (let i = 0; i < 5; i++) {
      const cell = geometry[2 + i];
      const layout = cStr(activeCard.labels[i], p => JSON.parse(text('card_text_fit',
        p, ...cell, Math.max(6, Math.min(128, Math.round(geometry[1][3] * 1.2))), 6, 8, 1)));
      if (!layout) { band.cells = []; return band; }
      band.cells.push(layout);
    }
  }
  return band;
}
/* False when drawing the drawn card failed; the caller falls back to text. */
function paintCardBand(context, band) {
  const art = band.originalArt;
  if (!band.geometry || band.cells.length !== (art ? 0 : 7)) return true;
  context.save();
  try {
    if (band.contour && !art) {
      context.beginPath();
      context.moveTo(...band.contour[0]);
      for (const point of band.contour.slice(1)) context.lineTo(...point);
      context.closePath();
      context.clip();
    } else if (band.insets) {
      const [x, y, w, h] = band.geometry[0];
      const [tl, tr, br, bl] = band.insets;
      context.beginPath();
      context.moveTo(x + tl, y);
      context.lineTo(x + w - tr, y);
      context.lineTo(x + w - br, y + h);
      context.lineTo(x + bl, y + h);
      context.closePath();
      context.clip();
    }
    if (art) {
      context.drawImage(band.drawn.canvas, band.drawn.x, band.drawn.y);
    } else {
      const [x,y,w,h] = band.geometry[0];
      cardOutline(context, x, y, w, h, activeCard.sourceModel === '65', activeCard.clipped ?? 3);
      context.fillStyle = '#' + cCall('card_stock').toString(16);
      context.fill();
      context.clip();
    }
    const yellow = '#' + cCall('card_yellow').toString(16);
    context.textAlign = 'left';
    context.textBaseline = 'alphabetic';
    // Do not use a clip rectangle to hide fitter errors: every painted glyph
    // must already fit its cell, independently verified by the browser tests.
    for (const cell of band.cells) {
      context.font = cardBandFont(cell.font);
      for (const run of cell.runs) {
        // A shifted function (67/97 labels) is printed in gold, the unshifted in white.
        context.fillStyle = run.gold ? yellow : '#fff';
        context.fillText(run.text, run.x, run.baseline);
      }
    }
  } catch (error) {
    context.restore();
    if (!art) throw error;
    // Any drawing failure means text for this card; repaint the whole band.
    cCall('card_drawn_free');
    cardArt.state = 'none';
    cardArt.drawn = false;
    cardBandCache = null;
    faceCardKey = '';
    return false;
  }
  context.restore();
  return true;
}
function drawCardBand(context) {
  syncCardArt();
  if (!activeCard || !activeCard.model.split('/').includes(currentModel)) return;
  const identity = JSON.stringify([currentModel, currentSkin, faceCanvas.width,
    faceCanvas.height, activeCard.id, activeCard.title, activeCard.labels,
    cardArt && cardArt.drawn ? cardArt.serial : 0, cardPictureText]);
  if (!cardBandCache || cardBandCache.identity !== identity) {
    cardBandCache = buildCardBand(JSON.parse(text('card_band_geometry')));
    cardBandCache.identity = identity;
  }
  if (!paintCardBand(context, cardBandCache)) drawCardBand(context);
}

/* ---- The selected card in the Card Library -------------
 * As in the Win32 library: the card selected in the list, whole and as wide
 * as the pane, drawn from its .vector when available. A click switches it
 * between drawing and text. Its drawing is
 * the core's second one (npw_card_preview_*), apart from the loaded card's. */
function releaseCardPreview() {
  previewSerial++;
  if (M) cCall('card_preview_free');
  // Fetched drawings live only while their card is selected, unless the faceplate's card uses them too.
  for (const path of previewWritten)
    if (!(cardArt && cardArt.written.includes(path))) dropFetchedSidecar(path);
  previewWritten = [];
  previewDrawn = false;
}
function showCardPreview() {
  if (selectedCard === previewCard) return paintCardPreview();
  releaseCardPreview();
  previewCard = selectedCard;
  previewText = false;
  paintCardPreview();
  const card = previewCard, serial = previewSerial;
  if (!card || !card.lib) return;
  stageCardSidecar(card, '.vector', () => serial === previewSerial, previewWritten).catch(() => false).then(staged => {
    if (serial !== previewSerial) return;
    previewDrawn = staged && cStr(card.lib.dir + '/' + card.file, p => cCall('card_preview_load', p)) === 1;
    paintCardPreview();
  });
}
function cardOutline(context, x, y, w, h, hp65, clipped) {
  const pointer = cCall('card_outline', w, h, Number(hp65), clipped);
  const points = new Float64Array(M.HEAPU8.buffer, pointer);
  context.beginPath();
  context.moveTo(x + points[1], y + points[2]);
  for (let i = 1; i < points[0]; i++) context.lineTo(x + points[2*i+1], y + points[2*i+2]);
  context.closePath();
}

let previewResizeTimer = 0;

function paintCardPreview(sizeOnly = false) {
  if (!M) return;
  const canvas = $('library-preview');
  const card = previewCard;
  canvas.hidden = !card;
  canvas.style.cursor = previewDrawn ? 'pointer' : 'default';
  if (!card) return;
  const ratio = surface.devicePixelRatio || 1;
  const w = Math.max(64, Math.round((canvas.clientWidth || 645) * ratio));
  const h = Math.max(10, Math.round(w / cCall('card_vector_aspect')));
  if (canvas.width !== w || canvas.height !== h) {
    canvas.width = w;
    canvas.height = h;
  } else if (sizeOnly) return;
  const context = canvas.getContext('2d');
  context.clearRect(0, 0, w, h);
  if (previewDrawn && !previewText) {
    const pointer = cCall('card_preview_picture', w, h, 0);
    if (pointer) {
      const source = new Uint32Array(M.HEAPU8.buffer, pointer, w * h);
      const image = new ImageData(w, h);
      const target = new Uint32Array(image.data.buffer);
      for (let j = 0; j < source.length; j++) {
        const v = source[j];
        target[j] = (v & 0xff000000) | ((v & 0xff) << 16) | (v & 0xff00) | ((v >>> 16) & 0xff);
      }
      context.putImageData(image, 0, 0);
      return;
    }
  }
  // The text preview uses the same stock outline as the artwork.
  context.save();
  cardOutline(context, 0, 0, w, h, card.model === '65', 3);
  context.fillStyle = '#' + cCall('card_stock').toString(16);
  context.fill();
  context.clip();
  const pad = w / 60, title = [2 * pad + .061 * w, h / 10, w - 4 * pad - .061 * w, h / 5];
  M.cardTextMeasure = measureCardText;
  const cells = [];
  const heading = cStr(card.title, name => cStr('[' + card.name + ']', id =>
    JSON.parse(text('card_text_heading', name, id, ...title, Math.max(6, Math.min(128, title[3] - 1)), 6))));
  if (heading) cells.push(...heading);
  const top = title[1] + title[3] + h / 10;
  for (let i = 0; i < 5; i++) {
    const cell = [pad + i * (w - 2 * pad) / 5, top, (w - 2 * pad) / 5 - pad / 2, h - pad - top];
    const layout = cStr(card.labels[i] || '', p => JSON.parse(text('card_text_fit',
      p, ...cell, Math.max(6, Math.min(128, Math.round(title[3] * 1.2))), 6, 8, 1)));
    if (layout) cells.push(layout);
  }
  const yellow = '#' + cCall('card_yellow').toString(16);
  context.textAlign = 'left';
  context.textBaseline = 'alphabetic';
  for (const cell of cells) {
    context.font = cardBandFont(cell.font);
    for (const run of cell.runs) {
      context.fillStyle = run.gold ? yellow : '#fff';
      context.fillText(run.text, run.x, run.baseline);
    }
  }
  context.restore();
}
$('library-preview').onclick = () => {
  if (!previewDrawn) return;
  previewText = !previewText;
  paintCardPreview();
};
function scheduleCardPreviewResize() {
  if (!previewCard || !$('library-preview').clientWidth) return;
  // CSS scales the previous drawing until the pane settles.
  clearTimeout(previewResizeTimer);
  previewResizeTimer = setTimeout(() => {
    if ($('library-preview').clientWidth) paintCardPreview(true);
  }, 100);
}
observeSize(scheduleCardPreviewResize, $('library-preview'));
onResize(scheduleCardPreviewResize); // device-pixel ratio can change at the same CSS width

/* The faceplate bitmap is enlarged by CSS, so a band
 * drawn into it at skin resolution is blurred or blocky, and the original
 * card art is often refused because its lines would be under 8 skin pixels
 * tall. Win32 and Android draw the band at screen resolution. The page does
 * the same here: the band is laid out again at device pixels on a canvas
 * over the faceplate (like the printer paper), so the art is admitted and
 * drawn from the scan at the size it is seen. The bitmap band underneath
 * stays as it was; adaptive faces are already rendered at device pixels. */
var faceCardKey = '';
var faceCardBand = null;
function drawCardOverlay() {
  const overlay = $('face-card');
  if (!overlay) return;
  const hide = () => {
    overlay.style.display = 'none';
    faceCardKey = '';
    faceCardBand = null;
  };
  const W = faceCanvas.width, H = faceCanvas.height;
  if (!M || !currentModel || !W || !H || !activeCard || !cardBandCache ||
      !cardBandCache.geometry || isAdaptive()) return hide();
  const rect = faceCanvas.getBoundingClientRect();
  const scale = rect.width * (surface.devicePixelRatio || 1) / W;
  if (!(scale > 1.05)) return hide(); // the bitmap band is already at screen size
  const [bx, by, bw, bh] = cardBandCache.geometry[0];
  overlay.style.left = (bx / W * 100) + '%';
  overlay.style.top = (by / H * 100) + '%';
  overlay.style.width = (bw / W * 100) + '%';
  overlay.style.height = (bh / H * 100) + '%';
  const key = cardBandCache.identity + '|' + scale.toFixed(4);
  if (key === faceCardKey) return;
  const local = cardBandCache.geometry.slice(0, 12).map(([x, y, w, h]) => [
    Math.round((x - bx) * scale), Math.round((y - by) * scale),
    Math.round(w * scale), Math.round(h * scale)]);
  if (cardBandCache.contour) local[13] = cardBandCache.contour.map(([x, y]) => [
    (x - bx) * scale, (y - by) * scale]);
  const band = buildCardBand(local, cardBandCache.insets?.map(value => value * scale));
  const cw = local[0][2], ch = local[0][3];
  if (overlay.width !== cw || overlay.height !== ch) {
    overlay.width = cw;
    overlay.height = ch;
  }
  const context = overlay.getContext('2d');
  context.clearRect(0, 0, cw, ch);
  if (band.cells.length !== (band.originalArt ? 0 : 7)) return hide();
  if (!paintCardBand(context, band)) { drawFace(); return; }
  overlay.style.display = 'block';
  band.scale = scale;
  faceCardKey = key;
  faceCardBand = band;
}
onResize(() => drawCardOverlay());

function drawFace() {
  const width = cCall('width'), height = cCall('height');
  if (!width || !height)
    return;
  if (faceCanvas.width !== width || faceCanvas.height !== height) {
    faceCanvas.width = width;
    faceCanvas.height = height;
    imageData = null;
    applyZoom();
    /* For an adaptive face applyZoom sets the core's
     * render size, which re-lays out the face. Draw that frame, not this
     * size's: copying the new buffer at the old size drew garbage, and a
     * calculator whose display does not change was never redrawn. */
    if (cCall('width') !== width || cCall('height') !== height) {
      cCall('render');
      drawFace();
      return;
    }
  }
  const context = faceCanvas.getContext('2d');
  if (!imageData || imageData.width !== width || imageData.height !== height)
    imageData = context.createImageData(width, height);
  const pixels = cCall('pixels');
  if (!pixels)
    return;
  /* Core stores 0xAARRGGBB words; ImageData wants RGBA bytes.  Both
   * views share endianness, so a word swap moves the channels. */
  const source = new Uint32Array(M.HEAPU8.buffer, pixels, width * height);
  const target = new Uint32Array(imageData.data.buffer);
  for (let i = 0; i < width * height; i++) {
    const value = source[i];
    target[i] = (value & 0xff00ff00) |
      ((value >>> 16) & 0x000000ff) | ((value & 0x000000ff) << 16);
  }
  context.putImageData(imageData, 0, 0);
  if (faceStarting()) {   /* the first complete picture */
    $('face-frame').removeAttribute('data-loading');
    $('face-loading').hidden = !currentLoad;
  }
  if (faviconPending) {
    faviconPending = false;
    updateFavicon();
  }
  drawCardBand(context);
  drawCardOverlay();
  drawEmbeddedPaper();
}

/* Fit, the fixed presets and the resize handle share the viewer's saved zoom. */
const ZOOM_PREFERENCE = 'nonpareil.zoom';
const ZOOM_MIN = 0.5, ZOOM_MAX = 16;
const savedZoom = parseFloat(readPreference(ZOOM_PREFERENCE));
let fitFace = !(savedZoom > 0 && savedZoom <= ZOOM_MAX);
let faceScale = fitFace ? 1 : savedZoom;

/* A free-stretched adaptive face has no single factor, so
 * the zoom shown is its width as a multiple of the design width. Without this
 * the dropdown kept the last preset, and re-picking that preset fired no change. */
function syncZoomToAdaptive() {
  if (!adaptiveSize) return;
  fitFace = false;
  faceScale = Math.min(ZOOM_MAX, Math.max(0.01,
    Math.round(adaptiveSize.w / cCall('design_width') * 100) / 100));
  syncZoomSelect();
}

/* The zoom select's sizes, as Windows' View > Zoom: 0.5x, 0.75x,
 * 1x, then every 0.5x up to the largest at which the face fits the screen,
 * and at least to 3x. Rebuilt when the face or the screen changes. */
function zoomSizes() {
  const sizes = [0.5, 0.75];
  let largest = 0;
  if (M && currentModel) {
    const adaptive = isAdaptive(), unit = adaptive ? 1 : bitmapZoomUnit();
    const w = (adaptive ? cCall('design_width') : cCall('width')) * unit;
    const h = (adaptive ? cCall('design_height') : cCall('height')) * unit;
    if (w > 0 && h > 0) largest = Math.min(screen.availWidth / w, screen.availHeight / h);
  }
  const last = Math.min(ZOOM_MAX, Math.max(3, largest));
  for (let zoom = 1; zoom <= last + 1e-4; zoom += 0.5) sizes.push(zoom);
  return sizes;
}
function syncZoomSizes() {
  const select = $('zoom'), sizes = zoomSizes();
  if (M && currentModel) {
    select.title = isAdaptive()
      ? 'Zoom. At 1× the face is ' + cCall('design_width') + ' × ' + cCall('design_height') + ' CSS pixels.'
      : 'Zoom. At 1× each pixel in the picture occupies one ' + (bitmapPac() ? 'device' : 'CSS') + ' pixel.';
  }
  const presets = [...select.options].filter(option => option.value !== 'fit' && !option.dataset.custom);
  if (presets.length === sizes.length && presets.every((option, i) => parseFloat(option.value) === sizes[i]))
    return;
  const chosen = select.value;
  presets.forEach(option => option.remove());
  for (const zoom of sizes) {
    const option = document.createElement('option');
    option.value = String(zoom);
    option.textContent = (Number.isInteger(zoom) ? zoom : zoom === 0.75 ? '3/4' : (2 * zoom) + '/2') + '×';
    select.appendChild(option);
  }
  select.value = chosen;
}

/* The select shows the size shown, as Windows' View > Zoom does.
 * A size within 0.5% of one of the sizes is that one, selected (with Fit,
 * Fit stays selected). Another, as after a drag of the corner handle or with
 * Fit, is named where it falls between two of them ("0.83×"), and selected as
 * the others are (with Fit, Fit stays selected); choosing it
 * zooms to the size it names. */
function syncZoomSelect() {
  const select = $('zoom');
  syncZoomSizes();
  let shown = select.querySelector('option[data-custom]');
  const presets = [...select.options].filter(option => option.value !== 'fit' && !option.dataset.custom);
  const preset = presets.find(option => Math.abs(parseFloat(option.value) / faceScale - 1) <= 0.005);
  if (preset || !(faceScale > 0)) {
    if (shown) shown.remove();
    select.value = fitFace || !preset ? 'fit' : preset.value;
    return;
  }
  if (!shown) {
    shown = document.createElement('option');
    shown.dataset.custom = '1';
  }
  const scale = Math.round(faceScale * 100) / 100;
  shown.value = String(scale);
  shown.textContent = scale + '\u00D7';
  select.insertBefore(shown, presets.find(option => parseFloat(option.value) > faceScale) || null);
  select.value = fitFace ? 'fit' : shown.value;
}

/* Adaptive faces (doc/native/adaptive-skins-poc.md) are not scaled by
 * CSS: the core re-lays them out and renders them at the canvas's device-pixel
 * size, so they stay sharp and pointer mapping is the identity. adaptiveSize
 * is their CSS size; presets scale the design size uniformly and the corner
 * handle stretches them freely. Bitmap skins keep the CSS path below. */
var adaptiveSize = null;
function isAdaptive() {
  return !!(M && currentModel && cCall('adaptive'));
}

/* Bitmap pac zoom is measured in physical pixels per source pixel. */
function bitmapPac() {
  return currentSkin && currentSkin.startsWith('pac-');
}
function bitmapZoomUnit() {
  return bitmapPac() ? 1 / (surface.devicePixelRatio || 1) : 1;
}

/* At high DPI Chromium can round the CSS canvas bounds before painting.
 * Keep the canvas layer at an integer multiple of its intrinsic size, and
 * composite the frame (including its overlays) at a device-pixel origin. */
function alignBitmapFrame(frame, width, height, dpr) {
  frame.style.width = faceCanvas.style.width;
  frame.style.height = faceCanvas.style.height;
  const rect = frame.getBoundingClientRect();
  const x = rect.left + surface.scrollX, y = rect.top + surface.scrollY;
  frame.style.left = -x + 'px';
  frame.style.top = -y + 'px';
  frame.style.transform = `translate3d(${Math.round(x * dpr) / dpr}px, ${Math.round(y * dpr) / dpr}px, 0)`;
  faceCanvas.style.width = width * faceScale + 'px';
  faceCanvas.style.height = height * faceScale + 'px';
  faceCanvas.style.transform = `translateZ(0) scale(${1 / dpr})`;
  frame.classList.add('pixel-aligned');
}

function fittedFaceScale(width, height) {
  const area = $('calc-pane');
  const inset = Math.min(surface.innerWidth, surface.innerHeight) * 0.007;
  const strip = $('card-label-strip');
  const across = area.clientWidth - 2 * inset;
  const down = area.clientHeight - 2 * inset -
    (strip.hidden ? 0 : strip.offsetHeight + (parseFloat(surface.getComputedStyle(area).rowGap) || 0));
  const scale = Math.min(Math.max(1, across) / width, Math.max(1, down) / height);
  /* Keep the face centered. Fit the restore arrow in the wider margin,
   * or over the corner of the case if neither margin can hold it. */
  const button = $('expand-header');
  if (!button.hidden) {
    const {left, top} = button.getBoundingClientRect();
    const beside = Math.floor((area.clientWidth - width * scale) / 2 - left);
    const above = Math.floor((area.clientHeight - height * scale) / 2 - top);
    if (beside > above) button.style.maxWidth = Math.max(12, beside) + 'px';
    else button.style.maxHeight = Math.max(8, above) + 'px';
  }
  return scale;
}

function syncAdaptiveSize() {
  if (!isAdaptive()) {
    adaptiveSize = null;
    return false;
  }
  const dpr = surface.devicePixelRatio || 1;
  let renderScale = dpr;
  if (fitFace) {
    let w = cCall('design_width'), h = cCall('design_height');
    const orientation = cCall('orientation_lock');
    if (orientation && cCall('two_orientations') && (w >= h) !== (orientation === 76)) {
      /* Select the target face first so Fit uses its own design proportions. */
      cCall('set_render_size', h, w);
      w = cCall('design_width');
      h = cCall('design_height');
    }
    const min = 64 / (Math.min(w, h) * dpr), max = 8192 / (Math.max(w, h) * dpr);
    faceScale = Math.min(max, fittedFaceScale(w, h));
    adaptiveSize = { w: w * faceScale, h: h * faceScale };
    /* At very small sizes, keep the raster within the native size limits. */
    renderScale *= Math.max(1, min / faceScale);
  } else if (!adaptiveSize) {
    adaptiveSize = { w: cCall('design_width') * faceScale, h: cCall('design_height') * faceScale };
  }
  const width = Math.round(adaptiveSize.w * renderScale), height = Math.round(adaptiveSize.h * renderScale);
  if (width !== cCall('width') || height !== cCall('height'))
    cCall('set_render_size', width, height); /* refused sizes keep the last one */
  return true;
}

function setFaceScale(scale, remember) {
  if (!(scale > 0)) return;
  fitFace = false;
  faceScale = Math.min(ZOOM_MAX, Math.max(0.1, Math.round(scale * 100) / 100));
  if (isAdaptive())
    adaptiveSize = { w: cCall('design_width') * faceScale, h: cCall('design_height') * faceScale };
  applyZoom();
  syncZoomSelect();
  if (remember) writePreference(ZOOM_PREFERENCE, String(faceScale));
}

/* A direction scrolls only when the calculator itself is too big for it. Its shadow and the handle at its corner reach
 * past it, and give way where there is no room for them. */
function syncFaceBars() {
  const pane = $('calc-pane'), {width, height} = $('face-frame').getBoundingClientRect();
  const wide = () => width > pane.clientWidth + 0.5, tall = () => height > pane.clientHeight + 0.5;
  pane.style.overflow = 'hidden';
  let across = !fitFace && wide(), down = !fitFace && tall();
  if (across !== down) {   // the bar of one direction takes room from the other
    pane.style.overflow = across ? 'scroll hidden' : 'hidden scroll';
    if (across) down = tall();
    else across = wide();
  }
  pane.style.overflow = (across ? 'auto ' : 'hidden ') + (down ? 'auto' : 'hidden');
  if (!across) pane.scrollLeft = 0;
  if (!down) pane.scrollTop = 0;
}

function applyZoom() {
  if (!currentModel) return;
  const handle = $('face-resize');
  const frame = $('face-frame');
  $('expand-header').style.maxWidth = $('expand-header').style.maxHeight = '';
  if (frame.classList.contains('pixel-aligned')) {
    frame.classList.remove('pixel-aligned');
    for (const property of ['width', 'height', 'left', 'top', 'transform'])
      frame.style.removeProperty(property);
    faceCanvas.style.removeProperty('transform');
  }
  if (syncAdaptiveSize()) {
    const width = cCall('width'), height = cCall('height');
    if (faceCanvas.width !== width || faceCanvas.height !== height) {
      faceCanvas.width = width;
      faceCanvas.height = height;
      imageData = null;
    }
    const dpr = surface.devicePixelRatio || 1;
    const cssWidth = fitFace ? Math.min(width / dpr, adaptiveSize.w) : width / dpr;
    const cssHeight = fitFace ? Math.min(height / dpr, adaptiveSize.h) : height / dpr;
    faceCanvas.style.width = cssWidth + 'px';
    faceCanvas.style.height = cssHeight + 'px';
    faceCanvas.classList.toggle('smooth', width - cssWidth * dpr > 1 || height - cssHeight * dpr > 1);
    handle.setAttribute('aria-valuetext', (fitFace ? 'Fit, ' : '') +
      Math.round(cssWidth) + ' by ' + Math.round(cssHeight) + ' pixels');
  } else {
    const width = cCall('width'), height = cCall('height');
    const unit = bitmapZoomUnit();
    if (fitFace) faceScale = fittedFaceScale(width, height) / unit;
    faceCanvas.style.width = width * faceScale * unit + 'px';
    faceCanvas.style.height = height * faceScale * unit + 'px';
    const dpr = surface.devicePixelRatio || 1;
    if (unit !== 1 && !fitFace && Number.isInteger(faceScale))
      alignBitmapFrame(frame, width, height, dpr);
    /* Fractional scales are smoothed so skin pixels are duplicated evenly. */
    faceCanvas.classList.toggle('smooth', !Number.isInteger(faceScale));
    handle.setAttribute('aria-valuetext', fitFace ? 'Fit' : faceScale + ' times');
  }
  handle.setAttribute('aria-valuenow', String(Math.min(ZOOM_MAX, faceScale)));
  syncRotateControl();    /* a drag to the other shape turns the face */
  rememberOrientation();
  syncZoomSelect();       /* The sizes this face and screen allow; The size shown */
  syncCompactControl();
  syncMagnifyControl();   /* each orientation has its own choice */
  syncKeymapLabelsControl();
  $('calc-pane').classList.toggle('fit', fitFace);
  syncFaceBars();
  scheduleFaceShadow();
  drawEmbeddedPaper();
  drawCardOverlay();
}

(() => {
  const handle = $('face-resize');
  let drag = null;
  handle.addEventListener('pointerdown', (event) => {
    if (!faceCanvas.width) return;
    const rect = faceCanvas.getBoundingClientRect();
    drag = { id: event.pointerId, x: event.clientX, y: event.clientY,
      width: rect.width, height: rect.height };
    handle.setPointerCapture(event.pointerId);
    event.preventDefault();
  });
  handle.addEventListener('pointermove', (event) => {
    if (!drag || event.pointerId !== drag.id) return;
    if (isAdaptive()) { /* the face re-lays itself out at any size */
      const clamp = (v) => Math.min(4096, Math.max(64, v));
      let w = drag.width + event.clientX - drag.x, h = drag.height + event.clientY - drag.y;
      /* A plain drag keeps the face's own proportions; Ctrl stretches it
       * freely. Read on every move, so it can change mid-drag. The axis the
       * pointer moved further leads. */
      if (!event.ctrlKey) {
        const ratio = cCall('design_width') / cCall('design_height');
        if (Math.abs(w - drag.width) / drag.width >= Math.abs(h - drag.height) / drag.height)
          h = w / ratio;
        else
          w = h * ratio;
        const fit = Math.max(64 / Math.min(w, h), 1) * Math.min(4096 / Math.max(w, h), 1);
        w *= fit; h *= fit;
      }
      adaptiveSize = { w: clamp(w), h: clamp(h) };
      syncZoomToAdaptive();
      applyZoom();
      return;
    }
    /* Keep the skin's aspect ratio: follow whichever axis the pointer
     * moved further, relative to the size at the start of the drag. */
    const unit = bitmapZoomUnit();
    const start = drag.width / (faceCanvas.width * unit);
    const byWidth = (drag.width + event.clientX - drag.x) / (faceCanvas.width * unit);
    const byHeight = (drag.height + event.clientY - drag.y) / (faceCanvas.height * unit);
    setFaceScale(Math.abs(byWidth - start) >= Math.abs(byHeight - start)
      ? byWidth : byHeight, false);
  });
  const end = (event) => {
    if (!drag || event.pointerId !== drag.id) return;
    drag = null;
    if (!fitFace) writePreference(ZOOM_PREFERENCE, String(faceScale));
  };
  handle.addEventListener('pointerup', end);
  handle.addEventListener('pointercancel', end);
  handle.addEventListener('keydown', (event) => {
    const step = { ArrowRight: 0.1, ArrowUp: 0.1, ArrowLeft: -0.1, ArrowDown: -0.1 }[event.key];
    if (step === undefined && event.key !== 'Home') return;
    event.preventDefault();
    event.stopPropagation(); /* not a calculator key */
    if (event.key === 'Home') fitToWindow();
    else setFaceScale(faceScale + step, true);
  });
  handle.addEventListener('dblclick', fitToWindow);
  function fitToWindow() {
    $('zoom').value = 'fit';
    $('zoom').dispatchEvent(new Event('change'));
  }
})();
syncZoomSelect();
/* Browser zoom and moving between displays change devicePixelRatio. */
onResize(() => {
  if (currentModel) applyZoom();
});
observeSize(() => {
  if (fitFace || $('face-frame').classList.contains('pixel-aligned')) applyZoom();
  else if (currentModel) syncFaceBars();
}, $('calc-pane'), $('card-label-strip'));

/* The core bakes the paper into the skin with nearest sampling at
 * skin resolution (168 dots onto e.g. 222 px on the HP-97, so every third
 * dot doubles), and the face is enlarged pixelated. Redraw the paper
 * rectangle from the unscaled dot image at device resolution with the
 * browser's high-quality smoothing, at every zoom including 1x. The face's
 * own pixels (np_paper_render) are unchanged underneath. */
/* var, not let/const: applyZoom may run before this part of the script. */
var facePaperKey = '';
var facePaperSource = null;
function drawEmbeddedPaper() {
  const facePaper = $('face-paper');
  if (!facePaper)
    return;
  const x = currentModel ? cCall('paper_rect', 0) : -1;
  const W = faceCanvas.width, H = faceCanvas.height;
  if (x < 0 || !W || !H) {
    facePaper.style.display = 'none';
    facePaperKey = '';
    return;
  }
  const paperY = cCall('paper_rect', 1), w = cCall('paper_rect', 2), paperH = cCall('paper_rect', 3);
  /* The paper grows from one line at the bottom of the rectangle;
   * only its visible part (rows from the bottom of the tape) is drawn. */
  const rows = cCall('paper_visible_rows'), dotsWide = cCall('paper_width');
  const visibleTop = cCall('paper_visible_top');
  const y = paperY + visibleTop, h = paperH - visibleTop;
  facePaper.style.left = (x / W * 100) + '%';
  facePaper.style.top = (y / H * 100) + '%';
  facePaper.style.width = (w / W * 100) + '%';
  facePaper.style.height = (h / H * 100) + '%';
  facePaper.style.display = 'block';
  const ratio = surface.devicePixelRatio || 1;
  const cw = Math.max(1, Math.round(faceCanvas.getBoundingClientRect().width * w / W * ratio));
  const ch = Math.max(1, Math.round(faceCanvas.getBoundingClientRect().height * h / H * ratio));
  const font = paperFontOn() && paperFontFace !== undefined && paperFontFace;
  const key = [cCall('core_generation'), currentModel, cCall('paper_revision'), cCall('paper_lines'),
               cw, ch, rows, x, y, w, h, font ? 1 : 0, bluePrintColor].join();
  if (key === facePaperKey)
    return;
  const pointer = rows > 0 ? cCall('paper_dots') : 0;
  if (!pointer)
    return;
  facePaperKey = key;
  if (facePaper.width !== cw || facePaper.height !== ch) {
    facePaper.width = cw;
    facePaper.height = ch;
  }
  if (!facePaperSource || facePaperSource.width !== dotsWide || facePaperSource.height !== rows) {
    facePaperSource = document.createElement('canvas');
    facePaperSource.width = dotsWide;
    facePaperSource.height = rows;
  }
  const sourceContext = facePaperSource.getContext('2d');
  const image = sourceContext.createImageData(dotsWide, rows);
  const words = new Uint32Array(M.HEAPU8.buffer, pointer, dotsWide * rows);
  const target = new Uint32Array(image.data.buffer);
  for (let i = 0; i < words.length; i++) {
    const value = words[i];
    target[i] = bluePrintColor && value === 0xff202020 ? paperBluePixel(255) :
      (value & 0xff00ff00) | ((value >>> 16) & 0xff) | ((value & 0xff) << 16);
  }
  /* With the font on, the cells it draws are
   * emptied from the dots first, so the ROM glyphs the font replaces are not
   * drawn at all (paperWithoutFontCells), in the dots' own paper, the core's
   * 0xfffffff8 as the little-endian RGBA word the conversion above writes. */
  if (font)
    paperWithoutFontCells(target, dotsWide, rows, paperText(), 0xfff8ffff);
  sourceContext.putImageData(image, 0, 0);
  const context = facePaper.getContext('2d');
  context.imageSmoothingEnabled = true;
  context.imageSmoothingQuality = 'high';
  /* One dot is w/168 skin pixels in both axes; the visible rows are bottom
   * anchored, so the image fills the visible part of the paper rectangle. */
  context.clearRect(0, 0, cw, ch);
  context.drawImage(facePaperSource, 0, 0, dotsWide, rows, 0, 0, cw, ch);
  /* With the font on, the decoded text is drawn in the HP
   * printer font over the tape, the layer opaque paper on every cell the
   * font draws; the dots remain visible only where the decoder does not
   * reach (a line that is not text, a cell without a glyph), exactly as
   * native composites (win32 paint_paper_text). */
  if (font) {
    const layer = paperFontLayer(cw, ch, cw / dotsWide, ch / rows, rows);
    if (layer)
      context.drawImage(layer, 0, 0);
  }
}

const BLUE_PRINT_PREFERENCE = 'blue-print-color';
// Same thermal ink as NP_PAPER_BLUE_RGB in native/paper_render.h.
const NAVY_INK = 0x000080;
// Blue unless the user turned it off.
let bluePrintColor = readPreference(BLUE_PRINT_PREFERENCE) !== '0';

function paperBluePixel(coverage, paperLevel = 255) {
  const r = paperLevel + Math.round(((NAVY_INK >> 16) - paperLevel) * coverage / 255);
  const g = paperLevel + Math.round((((NAVY_INK >> 8) & 255) - paperLevel) * coverage / 255);
  const b = paperLevel + Math.round(((NAVY_INK & 255) - paperLevel) * coverage / 255);
  return (0xff000000 | (b << 16) | (g << 8) | r) >>> 0;
}

/* ---- HP printer font --------------------------------
 * Settings > Style > Printer paper "HP printer font (smooth)" on Windows
 * and "Printer paper font" on Android: the tape decoded to text cells
 * (npw_paper_text) drawn in HPprinter.ttf, density-matched per cell, as
 * native/win32.c composites it: a decoded cell's dots are REPLACED by the
 * font on the paper colour, and only what the decoder does not reach — a
 * line that is not text, a cell without a font glyph — keeps the ROM dots
 * the caller drew beneath the layer.
 *
 * The font is exclusive. The caller empties the
 * cells the layer draws from the dots first (paperWithoutFontCells), so the
 * ROM glyphs the font replaces are not drawn at all; they used to be scaled
 * and covered afterwards, and zoomed in their blurred edges showed half a
 * dot beyond the cover.
 *
 * The font is the default on every platform. The
 * preference keeps only an explicit choice: '0' is the dot matrix, and
 * anything else (absent, or '1') is the font.
 *
 * On the
 * 82143A the HP-41's thermal 82143A has its own preference, where the font is an
 * option off by default: absent is the dot matrix, and only '1' the font.
 * paperFontEnabled() is the built-in printers' style; paperFontOn() is what
 * the open calculator's paper is drawn in. */
const PAPER_FONT_PREFERENCE = 'paper-font';
const PAPER_FONT_41_PREFERENCE = 'paper-font-41';
let paperFontFace;                   // undefined: not asked for; null: unavailable
let paperFontOptional = false;       // the open printer takes the font only when chosen (the 82143A)

function paperFontEnabled() {
  return readPreference(PAPER_FONT_PREFERENCE) !== '0';
}

function paperFontOn() {
  return paperFontOptional ? readPreference(PAPER_FONT_41_PREFERENCE) === '1' : paperFontEnabled();
}

async function loadPaperFont() {
  if (paperFontFace !== undefined)
    return paperFontFace;
  try {
    const face = new FontFace('HPprinter', await fetchBinary('HPprinter.ttf'));
    await face.load();
    document.fonts.add(face);
    if (surface !== window) surface.document.fonts.add(face);
    paperFontFace = face;
  } catch (error) {
    paperFontFace = null;
  }
  return paperFontFace;
}

function paperFontArrived() {
  /* The font loads asynchronously: once it is here, the cached paper images
   * are stale (they were drawn without it). Before the first calculator is
   * open there is nothing to redraw; its own first draw includes the font. */
  syncCorePaperFont();
  if (!currentModel)
    return;
  facePaperKey = '';
  lastPaperKey = "";
  drawEmbeddedPaper();
  drawPaper();
}

function setPaperFont(on, remember) {
  if (remember)
    writePreference(paperFontOptional ? PAPER_FONT_41_PREFERENCE : PAPER_FONT_PREFERENCE, on ? '1' : '0');
  $('paper-font').checked = on;
  syncCorePaperFont();
  facePaperKey = '';
  lastPaperKey = "";
  if (on)
    loadPaperFont().then(paperFontArrived);
  drawEmbeddedPaper();
  drawPaper();
}

/* The decoded tape: kind (1 PICK, 2 HP-10, 3 82143A; 0 none) and, per line,
 * null for a line that is not text at all, else [column, glyph, ROM dot
 * count] triples. Cached per core generation and paper revision: revisions
 * are per-core and repeat across opens and state restores. */
let paperTextCache = { key: '', kind: 0, lines: 0, cells: null };

function paperText() {
  const key = cCall('core_generation') + '/' + currentModel + '/' +
              cCall('paper_revision') + '/' + cCall('paper_lines');
  if (paperTextCache.key === key)
    return paperTextCache;
  const pointer = cCall('paper_text');
  const words = pointer ? cCall('paper_text_length') : 0;
  const cells = [];
  let kind = 0, lines = 0;
  if (pointer && words >= 2) {
    const flat = new Int32Array(M.HEAPU8.buffer, pointer, words);
    kind = flat[0];
    lines = flat[1];
    let at = 2;
    for (let line = 0; line < lines; line++) {
      const count = flat[at++];
      if (count < 0) {
        cells.push(null);            // not text: the dots show
        continue;
      }
      const triples = [];
      for (let i = 0; i < count; i++) {
        triples.push(flat[at], flat[at + 1], flat[at + 2]);
        at += 3;
      }
      cells.push(triples);
    }
  }
  paperTextCache = { key, kind, lines, cells };
  return paperTextCache;
}
/* The paper image as the font style, over a w x h area whose dot pitch is
 * px by py showing the last `rows` dot rows of the tape: OPAQUE paper with
 * the density-matched glyphs in every decoded cell (replacing that cell's
 * dots), transparent everywhere the decoder does not reach — a line that is
 * not text, a cell without a glyph — so the caller's ROM dots show through
 * there unchanged, exactly as native/win32.c composites (paint_paper_text).
 * Null when the font is unavailable or nothing decodes. The glyphs are
 * supersampled, box filtered to coverage and density matched, ported from
 * Android's PaperFont (win32's paper_text_render). */
function paperFontCover(w, h, px, py, rows, topRow = undefined) {
  if (!paperFontFace || w <= 0 || h <= 0 || px <= 0 || py <= 0 || rows <= 0)
    return null;
  const decoded = paperText();
  const { lines, cells } = decoded;
  if (!lines)
    return null;
  /* The image shows the last `rows` dot rows of the roll (native/paper_render.h):
   * one blank lead line, then each line's slot of ten
   * rows, so line `line`'s slot starts at roll row (line + 1) * 10, and
   * `first` is the roll row at the top of the image. */
  const first = topRow ?? (lines + 1) * 10 - rows;
  const slotRow = line => (line + 1) * 10 - first;
  const firstLine = Math.max(0, Math.floor(first / 10) - 1);
  let S = 8;
  while (S > 2 && w * h * S * S > 8e6)
    S--;
  const supers = document.createElement('canvas');
  supers.width = w * S;
  supers.height = h * S;
  const context = supers.getContext('2d', { willReadFrequently: true });
  context.fillStyle = '#fff';
  context.textBaseline = 'alphabetic';
  /* The font is itself a slanted 5x7 dot design whose dot centres sit 107
   * font units apart horizontally (column 0 at x=53) and 86 vertically
   * (bottom row centre at y=37). */
  const PX = px * S, PY = py * S, sx = PX / 107, sy = PY / 86;
  const k = sx / sy;
  context.setTransform(k, 0, 0, 1, 0, 0);
  context.font = `${1024 * sy}px HPprinter`;
  for (let line = firstLine; line < lines; line++) {
    const lineTop = slotRow(line) * PY;
    if (lineTop > supers.height)
      break;
    if (lineTop + 10 * PY < 0)
      continue;
    const triples = cells[line];
    if (!triples)
      continue;                       // not text: no glyphs there
    context.save();
    context.beginPath();
    context.rect(0, lineTop + 2 * PY, supers.width / k, 8 * PY);
    context.clip();
    for (let i = 0; i < triples.length; i += 3) {
      if (!triples[i + 1] || triples[i + 1] === 0x20)
        continue;                    // no glyph or a space: no ink to draw
      const x0 = ((triples[i] + 0.5) * PX - 53 * sx) / k;   // font column 0 centre -> data column 0 centre
      const baseline = lineTop + 2 * PY + 6.5 * PY + 37 * sy;  // +2: the ink rows start two feed rows down
      context.fillText(String.fromCharCode(triples[i + 1]), x0, baseline);
    }
    context.restore();
  }
  /* Box filter down to coverage. */
  const alpha = context.getImageData(0, 0, supers.width, supers.height).data;
  const cover = new Float32Array(w * h);
  for (let y = 0; y < h; y++)
    for (let x = 0; x < w; x++) {
      let dark = 0;
      for (let j = 0; j < S; j++) {
        const base = ((y * S + j) * w * S + x * S) * 4 + 3;
        for (let i = 0; i < S; i++)
          dark += alpha[base + i * 4];
      }
      cover[y * w + x] = dark / (255 * S * S);
    }
  /* Density match each drawn cell so it carries the ink of its ROM dots. */
  for (let line = firstLine; line < lines; line++) {
    const lineTop = slotRow(line) * py;
    if (lineTop > h)
      break;
    if (lineTop + 10 * py < 0)
      continue;
    const triples = cells[line];
    if (!triples)
      continue;
    for (let i = 0; i < triples.length; i += 3) {
      if (!triples[i + 1] || triples[i + 1] === 0x20)
        continue;
      let x0 = Math.round((triples[i] - 2) * px), x1 = Math.round((triples[i] + 5) * px);
      let y0 = Math.floor(lineTop + 2 * py), y1 = Math.ceil(lineTop + 10 * py);  /* The cell's ink rows */
      const clipped = y0 < 0 || y1 > h;  // a cell cut by the image edge scales by its whole-cell ink
      if (x0 < 0) x0 = 0;
      if (y0 < 0) y0 = 0;
      if (x1 > w) x1 = w;
      if (y1 > h) y1 = h;
      if (clipped || x0 >= x1 || y0 >= y1)
        continue;
      let have = 0;
      for (let y = y0; y < y1; y++)
        for (let x = x0; x < x1; x++)
          have += cover[y * w + x];
      const want = triples[i + 2] * px * py;
      if (have <= 0 || want <= have)
        continue;
      let lo = 1, hi = 8;
      for (let k2 = 0; k2 < 24; k2++) {
        const gain = (lo + hi) / 2;
        let sum = 0;
        for (let y = y0; y < y1; y++)
          for (let x = x0; x < x1; x++) {
            const c = cover[y * w + x] * gain;
            sum += c > 1 ? 1 : c;
          }
        if (sum < want) lo = gain; else hi = gain;
      }
      for (let y = y0; y < y1; y++)
        for (let x = x0; x < x1; x++) {
          const c = cover[y * w + x] * lo;
          cover[y * w + x] = c > 1 ? 1 : c;
        }
    }
  }
  return { cover, decoded, firstLine, slotRow };
}

function paperFontLayer(w, h, px, py, rows, paperLevel = 0xf8, topRow = undefined) {
  const covered = paperFontCover(w, h, px, py, rows, topRow);
  if (!covered)
    return null;
  const { cover, decoded, firstLine, slotRow } = covered;
  const { lines, cells } = decoded;
  /* A cell's glyph starts `offset` blank columns into its 7-column cell
   * (paper_text.c: PICK leaves two, the HP-10 and 82143A one). */
  const offset = decoded.kind === 1 ? 2 : 1;
  const layer = document.createElement('canvas');
  layer.width = w;
  layer.height = h;
  const layerContext = layer.getContext('2d');
  const image = layerContext.createImageData(w, h);
  const target = new Uint32Array(image.data.buffer);
  /* The surface's own paper colour (the tape paints pure white, the
   * embedded paper 0xf8 like the core's dots), the ink 0x20. */
  const ink = 0x20;
  for (let i = 0; i < w * h; i++) {
    const c = Math.round(cover[i] * 255);
    if (bluePrintColor) {
      target[i] = paperBluePixel(c, paperLevel);
    } else {
      const level = paperLevel + (((ink - paperLevel) * c) >> 8);
      target[i] = (0xff000000 | (level << 16) | (level << 8) | level) >>> 0;
    }
  }
  layerContext.putImageData(image, 0, 0);
  /* Punch out everything the decoder does not cover, so the caller's dots
   * show through there unchanged: whole not-text line bands, and each
   * without-glyph cell (7 columns by the line's 10 rows). */
  layerContext.globalCompositeOperation = 'destination-out';
  for (let line = firstLine; line < lines; line++) {
    const y0 = slotRow(line) * py;
    if (y0 > h)
      break;
    if (y0 + 10 * py < 0)
      continue;
    const triples = cells[line];
    if (!triples) {
      layerContext.fillRect(0, y0, w, 10 * py);       // not text: the whole band keeps its dots
      continue;
    }
    for (let i = 0; i < triples.length; i += 3)
      if (!triples[i + 1])
        layerContext.fillRect((triples[i] - offset) * px, y0, 7 * px, 10 * py);
  }
  layerContext.globalCompositeOperation = 'source-over';
  return layer;
}

/* The font's coverage (0-255) for the core's printhead paper on a Default
 * face (np_paper_render, through web.c's web_paper_font): lines first to first + lines - 1
 * of the tape at `samples` pixels a dot, each line its ten-row slot, as Android's
 * paperFontBand. Null without the font. */
function paperFontCoverage(first, lines, samples) {
  const dotsWide = cCall('paper_width');
  const w = dotsWide * samples, h = lines * 10 * samples;
  const covered = paperFontFace ? paperFontCover(w, h, samples, samples, lines * 10, (first + 1) * 10) : null;
  if (!covered)
    return null;
  const out = new Uint8Array(w * h);
  for (let i = 0; i < out.length; i++)
    out[i] = Math.round(covered.cover[i] * 255);
  return out;
}

/* The core draws the moving paper of a Default face itself; it takes the
 * font once the font is here and while this printer's paper is drawn in it. */
function syncCorePaperFont() {
  if (M)
    cCall('set_paper_font', Number(!!(paperFontOn() && paperFontFace)));
}

/* The ROM dots with every cell the font draws
 * emptied (set to `paper`), one pixel per dot, before they are scaled. The
 * font layer is opaque paper over each cell it draws, but scaled dots blur
 * by half a dot about their edges, and zoomed in that blur of the ROM glyphs
 * the font replaces showed beyond the cell (right of it, where the next cell
 * keeps its dots, and under a line that is not text). dots: the words over
 * an ImageData's pixels (little-endian RGBA), dotsWide x rows, the last
 * `rows` dot rows of the roll; decoded: paperText()'s {kind, lines, cells}.
 * A cell's dots lie on its seven columns and eight ink rows; a line that is
 * not text, and a cell without a glyph, keep theirs: the layer shows the
 * dots there. Returns the number of cells emptied. */
function paperWithoutFontCells(dots, dotsWide, rows, decoded, paper) {
  const { lines, cells } = decoded;
  if (!lines || rows <= 0 || dots.length < dotsWide * rows)
    return 0;
  /* The image shows the last `rows` dot rows of the roll (native/paper_render.h):
   * one blank lead line, then each line's slot of ten rows, so line L's slot
   * starts at roll row (L + 1) * 10, and `first` is the roll row at the top
   * of the image. */
  const first = (lines + 1) * 10 - rows;
  const slotRow = line => (line + 1) * 10 - first;
  let emptied = 0;
  for (let line = Math.max(0, Math.floor(first / 10) - 1); line < lines; line++) {
    const triples = cells[line];
    if (!triples)
      continue;
    const slot = slotRow(line);
    for (let i = 0; i < triples.length; i += 3) {
      if (!triples[i + 1] || triples[i + 1] === 0x20)
        continue;                   // no glyph: that cell's dots show; a space has none
      const x0 = Math.max(0, triples[i] - 2), x1 = Math.min(dotsWide, triples[i] + 5);  // the 7-column cell
      for (let y = Math.max(0, slot + 2); y < Math.min(rows, slot + 10); y++)
        for (let x = x0; x < x1; x++)
          dots[y * dotsWide + x] = paper;
      emptied++;
    }
  }
  return emptied;
}
onResize(() => drawEmbeddedPaper());

/* The simulation loop owns its own lifetime token, separate from the
 * model-generation guard used by async staging operations: opening a
 * model must never leave a retired rAF chain behind with a live status
 * interval (frozen display), nor accumulate intervals across switches.
 * startLoop always clears the previous chain first; a failed model
 * open simply leaves the current chain untouched and ticking. */
let loopToken = 0;
let statusTimer = 0;

/* A hidden page gets no animation frames and has its own timers slowed to one a
 * second or less, which would stop a running program or an alarm. A worker's
 * timer keeps its pace, so it clocks the calculator while the page is hidden.
 * Nothing is drawn; the first frame back draws what changed. */
const HIDDEN_TICK_MS = 50;
let hiddenClock = null;

function hiddenTick() {
  if (!surface.document.hidden || !statusTimer || !currentModel) return;
  const now = performance.now();
  let seconds = Math.max(0, now - lastFrame) / 1000;
  lastFrame = now;
  /* The core runs at most 0.1 s of calculator time per tick: make up a late
   * one in slices, up to 2.5 s; past that (a sleeping computer) only the
   * clocks catch up, as on the screen. */
  for (let n = 0; n < 50 && seconds > 0.1; n++, seconds -= 0.05) cCall('tick', 0.05);
  cCall('tick', seconds);
}

function syncHiddenClock() {
  if (!surface.document.hidden) {
    hiddenClock?.stop();
    hiddenClock = null;
  } else if (!hiddenClock) {
    try {
      const url = URL.createObjectURL(new Blob([`setInterval(() => postMessage(0), ${HIDDEN_TICK_MS});`],
        { type: 'text/javascript' }));
      const worker = new Worker(url);
      URL.revokeObjectURL(url);
      worker.onmessage = hiddenTick;
      hiddenClock = { stop: () => worker.terminate() };
    } catch {
      const timer = setInterval(hiddenTick, HIDDEN_TICK_MS);   // slowed, but not stopped
      hiddenClock = { stop: () => clearInterval(timer) };
    }
  }
}

function startLoop(from = performance.now()) {
  stopLoop();
  const token = ++loopToken;
  lastFrame = from;
  surface.requestAnimationFrame(() => tickFrame(performance.now(), token));
  statusTimer = surface.setInterval(updateStatusLine, 200);
  syncHiddenClock();                  // a page opened in a background tab
}

function stopLoop() {
  loopToken++; /* retires any in-flight frame chain */
  if (statusTimer) {
    surface.clearInterval(statusTimer);
    statusTimer = 0;
  }
}

/* Revive the loop after a failure path, and only when none is running. */
function ensureLoop() {
  if (!statusTimer)
    startLoop();
}

function keepWritten() {
  paperKeepTimer();
  hp75DiscTimer();
}

function tickFrame(now, token) {
  if (token !== loopToken || !currentModel)
    return;
  /* The core caps CPU work itself while the HP-41 Time Module catches up
   * elapsed oscillator time. Do not discard a throttled/blocked rAF interval. */
  const seconds = Math.max(0, (now - lastFrame) / 1000);
  if (Number.isFinite(now)) lastFrame = now;
  cCall('tick', Number.isFinite(seconds) ? seconds : 0);
  // On the HP-67 and HP-97 the ROM reads a card over several ticks.
  if (currentModel === '67' || currentModel === '97') programCardChanged();
  if (cCall('hp75_doslink_error'))
    note('DOSLINK could not write the complete output file. Use Clear pointer and send again.');
  guiseTick();
  if (cCall('lp_present') && panelModel !== text('active_model')) {
    ++modelGeneration;
    followCalculator(panelModel);
    renderKeyboardHelp();
    if (!$('docs-menu').hidden) buildDocsMenu();
    refreshStack();
  }
  keepWritten();
  if (cCall('render'))
    drawFace();
  /* The generation is part of the key: paper revisions are per-core and
   * repeat across opens and state restores. */
  const paperKey = cCall('core_generation') + '/' + cCall('paper_revision');
  if (paperKey !== lastPaperKey) {
    lastPaperKey = paperKey;
    drawPaper();
  }
  surface.requestAnimationFrame(() => tickFrame(performance.now(), token));
}

function updateStatusLine() {
  if (!currentModel)
    return;
  keepWritten();            // a hidden page has no frames
  const display = text('display_text');
  $('display-text').textContent = display;
  sessionTimer(display);
  const running = !!cCall('running');
  const paused = !running;
  $('pause').dataset.paused = paused ? '1' : '0';
  $('pause').textContent = paused ? 'Resume' : 'Pause';
  const debuggerButton = /** @type {HTMLElement} */ (surface.document.querySelector('#tabs button[data-tab="debugger"]'));
  const debuggerName = 'Internal debugger' + (paused ? ' (paused)' : '');
  if (debuggerButton.title !== debuggerName) {
    debuggerButton.title = debuggerName;
    debuggerButton.setAttribute('aria-label', debuggerName);
    debuggerButton.classList.toggle('paused', paused);
  }
  $('machine-state').textContent =
    (paused ? 'paused' : running ? 'running' : 'stopped') +
    (currentSkin ? ' · ' + currentSkin : '') +
    (audio.on ? ' · sound on' : '') +
    (cCall('breakpoint_count') ? ' · ' + cCall('breakpoint_count') + ' bp' : '');
}

/* ---- Pointer and keyboard input -------------------------------------- */

function canvasPoint(event) {
  const rect = faceCanvas.getBoundingClientRect();
  const x = Math.round((event.clientX - rect.left) *
    faceCanvas.width / rect.width);
  const y = Math.round((event.clientY - rect.top) *
    faceCanvas.height / rect.height);
  return { x, y };
}

/* Browser pointer IDs are arbitrary, while the shared core accepts slots
 * 0..31. Allocate slots only for active pointers; keyboard owners use a
 * separate positive namespace and retain event.code across modifier changes. */
const pointers = new Map();
const keyboardOwners = new Map();
const keyboardIdentities = new Map();
let speedHoldKey = '';
let speedHeld = false;
function applySelectedSpeed() {
  if (!currentModel) return;
  const selected = Number($('speed').value);
  cCall('set_speed', speedHeld && selected !== 0 ? 16 : selected);
}
/* Touch long-press latches a key (keyboard-mapping.md); one timer per finger. */
const LONG_PRESS_MS = 500;
const longPressTimers = new Map();
function cancelLongPress(pointerId) {
  clearTimeout(longPressTimers.get(pointerId));
  longPressTimers.delete(pointerId);
}
/* A page that stood still runs an overdue timer before it is told of a finger
 * lifted meanwhile, so a tap would latch its key. A late timer proves nothing
 * about the finger: wait a moment for its events, twice at most, so that
 * a real long press latches on a page that is always late too. */
const LONG_PRESS_LATE_MS = 50;
function armLongPress(pointerId, slot, ms, waits) {
  const due = performance.now() + ms;
  longPressTimers.set(pointerId, setTimeout(() => {
    longPressTimers.delete(pointerId);
    if (!currentModel || pointers.get(pointerId) !== slot) return;
    if (performance.now() - due > LONG_PRESS_LATE_MS && waits < 2)
      armLongPress(pointerId, slot, LONG_PRESS_LATE_MS, waits + 1);
    else
      cCall('pointer_hold', slot);
  }, ms));
}
/* Pointers that went down on an OFF/ON switch. */
const sliders = new Set();
const paperPresses = new Set();
function releaseInputs() {
  if (currentModel) cCall('release');
  for (const id of [...longPressTimers.keys()]) cancelLongPress(id);
  pointers.clear();
  sliders.clear();
  paperPresses.clear();
  keyboardOwners.clear();
  speedHoldKey = '';
  if (speedHeld) {
    speedHeld = false;
    applySelectedSpeed();
  }
}
faceCanvas.addEventListener('pointerdown', event => {
  if (!currentModel || pointers.has(event.pointerId)) return;
  if (event.pointerType === 'mouse' && event.button === 2) {
    /* Emu48-style right click: latch the key down (keyboard-mapping.md). */
    const point = canvasPoint(event);
    cCall('input_time', inputTime(event));
    if (cCall('pointer_latch', point.x, point.y)) event.preventDefault();
    return;
  }
  if (event.pointerType === 'mouse' && event.button !== 0) return;
  if (!cCall('rollover') && pointers.size) return;
  let slot = 0;
  while ([...pointers.values()].includes(slot)) slot++;
  if (slot >= 32) return;
  event.preventDefault();
  faceCanvas.focus({preventScroll: true});
  faceCanvas.setPointerCapture(event.pointerId);
  pointers.set(event.pointerId, slot);
  const point = canvasPoint(event);
  /* An OFF/ON switch moves only by a slide: every move
     of this pointer, touch included, goes to the core. */
  if (cCall('printed_paper_at', point.x, point.y)) {
    paperPresses.add(event.pointerId);
    return;
  }
  if (cCall('power_switch_at', point.x, point.y)) sliders.add(event.pointerId);
  cCall('input_time', inputTime(event));
  const key = cCall('pointer_id', slot, point.x, point.y, 1);
  if (event.pointerType !== 'mouse')
    armLongPress(event.pointerId, slot, LONG_PRESS_MS, 0);
  if (key && event.pointerType === 'touch') faceCanvas.ownerDocument.defaultView?.navigator.vibrate?.(8);
});
function pointerEnd(event) {
  sliders.delete(event.pointerId);
  cancelLongPress(event.pointerId);
  const slot = pointers.get(event.pointerId);
  if (slot === undefined) return;
  pointers.delete(event.pointerId);
  if (paperPresses.delete(event.pointerId)) {
    if (currentModel && event.type === 'pointerup') {
      const point = canvasPoint(event);
      if (cCall('printed_paper_at', point.x, point.y)) confirmPaperTear();
    }
    return;
  }
  if (currentModel) cCall('pointer_id', slot, 0, 0, 0);
}
faceCanvas.addEventListener('pointermove', event => {
  /* Mouse: dragging off a key with the button down leaves it latched.
     Touch drags are left alone (swipes belong to the view gestures), except
     the slide of an OFF/ON switch. */
  const slot = pointers.get(event.pointerId);
  if (slot === undefined || !currentModel) return;
  if (event.pointerType !== 'mouse' && !sliders.has(event.pointerId)) return;
  const point = canvasPoint(event);
  cCall('pointer_move', slot, point.x, point.y);
});
/* 0.16: a hand pointer over the keys and switches (the core's own
 * hit test, np_hover_control_at), the default pointer everywhere else on the face. */
faceCanvas.addEventListener('pointermove', event => {
  if (event.pointerType !== 'mouse' || !currentModel) return;
  const point = canvasPoint(event);
  const cursor = (cCall('control_at', point.x, point.y) || cCall('printed_paper_at', point.x, point.y)) ? 'pointer' : 'default';
  if (faceCanvas.style.cursor !== cursor) faceCanvas.style.cursor = cursor;
});
faceCanvas.addEventListener('pointerleave', () => { faceCanvas.style.cursor = 'default'; });
faceCanvas.addEventListener('contextmenu', event => {
  /* Right clicks on keys latch them; keep the browser menu elsewhere. */
  if (!currentModel) return;
  const point = canvasPoint(event);
  if (cCall('key_at', point.x, point.y) || cCall('control_at', point.x, point.y)) event.preventDefault();
});
faceCanvas.addEventListener('pointerup', pointerEnd);
faceCanvas.addEventListener('pointercancel', pointerEnd);
faceCanvas.addEventListener('lostpointercapture', pointerEnd);
function visibilityChanged() {
  releaseInputs();
  syncHiddenClock();                  // sound stays on: an alarm is to be heard
}
bindView(() => {
  surface.addEventListener('blur', releaseInputs);
  surface.document.addEventListener('visibilitychange', visibilityChanged);
  return () => {
    surface.removeEventListener('blur', releaseInputs);
    surface.document.removeEventListener('visibilitychange', visibilityChanged);
  };
});

/* Host key codes shared with native/keymap.h: single characters are their
 * character code, F1..F11 become 0x1000+n, Page Down 0x1100, Shift+Tab
 * 0x1101.  The shift prefixes use physical keys: Tab and the key left of 1
 * (event.code Backquote, a dead key on many non-US layouts). */
const NAMED_KEYS = {
  Backspace: 8, Tab: 9, Enter: 13, Escape: 27, ' ': 32, Delete: 127,
  PageDown: 0x1100,
  /* the HP-75C's cursor and editing keys (native/keymap.h); a model that
     does not map them leaves them to the page */
  ArrowLeft: 0x1102, ArrowRight: 0x1103, ArrowUp: 0x1104, ArrowDown: 0x1105,
  Home: 0x1106, End: 0x1107, PageUp: 0x1108, Insert: 0x1109,
};
/* The HP-75C's Emu75/DOS chords (doc/native/hp75.md): Ctrl+E, F, R, T and Enter,
   Ctrl+Backspace and Ctrl+Delete, Shift+F1 to F12. Null for anything else;
   the caller sends one only when the model maps it (key_mapped). */
function hp75Chord(event) {
  if (event.metaKey || event.altKey) return null;
  if (event.ctrlKey && !event.shiftKey) {
    if (event.key === 'Backspace') return 0x110a;
    if (event.key === 'Delete') return 0x110b;
    if (event.key === 'Enter') return 10;
    const letter = /^Key([A-Z])$/.exec(event.code);
    if (letter) return letter[1].charCodeAt(0) & 31;
    return null;
  }
  const f = !event.ctrlKey && event.shiftKey && /^F([1-9]|1[0-2])$/.exec(event.key);
  return f ? 0x1200 + parseInt(f[1], 10) : null;
}
const HOST_BACKTAB = 0x1101;
/* the HP-75C's SHIFT, CTL and LOCK: the PC's modifiers on their own
   (native/keymap.h); a model that does not map them never hears them */
const HOST_MODIFIERS = {Shift: 0x1300, Control: 0x1301, CapsLock: 0x1302};
const HOST_CAPS_LOCK_OFF = 0x1303;   /* Caps Lock turned off */

function eventToScancode(event) {
  if (event.code === 'Backquote') return 96;
  if (event.key === 'Tab' && event.shiftKey) return HOST_BACKTAB;
  const key = event.key;
  if (key.length === 1) {
    let code = key.charCodeAt(0);
    /* KML scancodes use lowercase letters; the HP-75C takes the text as typed */
    if (code >= 65 && code <= 90 && !(currentModel && cCall('types_text')))
      code += 32;
    return code;
  }
  if (NAMED_KEYS[key] !== undefined)
    return NAMED_KEYS[key];
  if (/^F([1-9]|1[0-2])$/.test(key))
    return 0x1000 + parseInt(key.slice(1), 10);
  return null;
}

/* Copy Display as Text / as Image (as Win32's Edit menu):
 * buttons under the display text, and Ctrl+Shift+C / Ctrl+Alt+C. Ctrl alone
 * copies nothing, and Ctrl+C is the browser's copy event (below); AltGr (which browsers report with Ctrl and Alt)
 * types as usual. The text is the shared decoder's (np_display_text); the
 * image is the display's rectangle of the faceplate canvas, as a PNG. */
async function copyDisplayText() {
  if (!currentModel) return note('Open a calculator first.');
  const value = text('display_text');
  try {
    await surface.navigator.clipboard.writeText(value);
    note('Display copied as text: ' + value.trim());
  } catch (error) {
    note('Could not copy the display text (the browser refused the clipboard).');
  }
}
async function copyDisplayImage() {
  if (!currentModel) return note('Open a calculator first.');
  const box = text('display_box').split(' ').map(Number);
  if (box.length !== 4 || faceCanvas.width !== cCall('width') || faceCanvas.height !== cCall('height'))
    return note('Could not copy the display image.');
  const [x, y, w, h] = box;
  const crop = document.createElement('canvas');
  crop.width = w;
  crop.height = h;
  crop.getContext('2d').putImageData(faceCanvas.getContext('2d').getImageData(x, y, w, h), 0, 0);
  try {
    const blob = await new Promise((resolve, reject) =>
      crop.toBlob(b => b ? resolve(b) : reject(new Error('no PNG')), 'image/png'));
    await surface.navigator.clipboard.write([new ClipboardItem({'image/png': blob})]);
    note('Display copied as an image (' + w + ' by ' + h + ' pixels).');
  } catch (error) {
    note('Could not copy the display image (the browser refused the clipboard).');
  }
}
$('copy-display-text').onclick = copyDisplayText;
$('copy-display-image').onclick = copyDisplayImage;
document.body.addEventListener('keydown', event => {
  if (event.code !== 'KeyC' || !event.ctrlKey || event.metaKey || event.repeat ||
      event.getModifierState('AltGraph')) return;
  const action = event.shiftKey && !event.altKey ? copyDisplayText :
    event.altKey && !event.shiftKey ? copyDisplayImage : null;
  if (!action) return;
  event.preventDefault();
  event.stopPropagation();
  action();
}, true);

function keyboardIdentity(event) {
  return event.code || event.key + ':' + event.location;
}
document.body.addEventListener('keydown', event => {
  /* AltGr (Ctrl+Alt on Windows) types characters on European layouts. */
  const altGraph = event.getModifierState && event.getModifierState('AltGraph');
  if (!currentModel || surface.document.querySelector('dialog[open]')) return;
  const target = /** @type {HTMLElement} */ (event.target);
  if (target.isContentEditable || (target.closest &&
      target.closest('input, select, textarea, button, a, dialog, [role="dialog"]'))) return;
  const identity = keyboardIdentity(event);
  const calculatorFocused = surface.document.activeElement === faceCanvas || surface.document.activeElement === surface.document.body;
  const speedChord = event.ctrlKey && !event.altKey && !event.metaKey && event.shiftKey && event.code === 'Period';
  if (calculatorFocused && (identity === speedHoldKey || speedChord)) {
    event.preventDefault();
    if (!event.repeat && !speedHoldKey) {
      speedHoldKey = identity;
      speedHeld = true;
      applySelectedSpeed();
    }
    return;
  }
  const chord = altGraph ? null : hp75Chord(event);
  if (chord !== null && calculatorFocused && cCall('key_mapped', chord)) {
    event.preventDefault();
    if (event.repeat || keyboardOwners.has(identity)) return;
    if (!keyboardIdentities.has(identity))
      keyboardIdentities.set(identity, keyboardIdentities.size + 1);
    const source = keyboardIdentities.get(identity);
    keyboardOwners.set(identity, source);
    cCall('input_time', inputTime(event));
    cCall('key_identity', source, chord, 1);
    return;
  }
  let modifier = altGraph ? undefined : HOST_MODIFIERS[event.key];
  if (modifier === HOST_MODIFIERS.CapsLock && event.getModifierState && !event.getModifierState('CapsLock'))
    modifier = HOST_CAPS_LOCK_OFF;
  if (modifier !== undefined) {
    if (!calculatorFocused || !cCall('key_mapped', modifier)) return;
    if (event.repeat || keyboardOwners.has(identity)) return;
    if (!keyboardIdentities.has(identity))
      keyboardIdentities.set(identity, keyboardIdentities.size + 1);
    const source = keyboardIdentities.get(identity);
    keyboardOwners.set(identity, source);
    cCall('input_time', inputTime(event));
    cCall('key_identity', source, modifier, 1);
    return;
  }
  if ((event.ctrlKey || event.metaKey || event.altKey) && !altGraph) return;
  const key = eventToScancode(event);
  if (key === null) return;
  /* Tab is a calculator shift only while the calculator has focus. */
  if ((key === 9 || key === HOST_BACKTAB) && !calculatorFocused) return;
  if (!keyboardOwners.has(identity) && !cCall('key_mapped', key)) return;
  event.preventDefault();
  if (event.repeat || keyboardOwners.has(identity)) return;
  if (!keyboardIdentities.has(identity))
    keyboardIdentities.set(identity, keyboardIdentities.size + 1);
  const source = keyboardIdentities.get(identity);
  keyboardOwners.set(identity, source);
  cCall('input_time', inputTime(event));
  cCall('key_identity', source, key, 1);
});
/* A paste message goes away at the next key press, or after the time the
 * other short notices stay up. */
let pasteNoticeTimer = 0;
function pasteNotice(message) {
  clearTimeout(pasteNoticeTimer);
  $('paste-status').textContent = message;
  if (message) pasteNoticeTimer = setTimeout(() => pasteNotice(''), cCall('pause_notice_ms'));
}
function dismissPasteNotice() {
  if ($('paste-status').textContent) pasteNotice('');
}
document.body.addEventListener('keydown', dismissPasteNotice, true);
faceCanvas.addEventListener('pointerdown', dismissPasteNotice, true);
/* Ctrl+C and Ctrl+V (Cmd on a Mac) are the browser's own copy and paste events, which
 * ask for no permission. Text fields and open dialogs keep them. */
function clipboardIsForCalculator(event) {
  const target = /** @type {HTMLElement} */ (event.target);
  return !!currentModel && !surface.document.querySelector('dialog[open]') && !target?.isContentEditable &&
    !target?.closest?.('input, select, textarea');
}
/* Copy Display as Value; selected text on the page is copied as always. */
document.body.addEventListener('copy', event => {
  if (!clipboardIsForCalculator(event) || String(surface.document.getSelection())) return;
  const value = text('copy_value');
  if (!value) return note('The display is blank. Nothing was copied.');
  event.clipboardData.setData('text/plain', value);
  event.preventDefault();
  note('Display copied as a value: ' + value);
});
document.body.addEventListener('paste', event => {
  if (!clipboardIsForCalculator(event)) return;
  if (pasteText(event.clipboardData?.getData('text/plain'))) event.preventDefault();
});
/* Type the clipboard's text; false when there is nothing to type. */
function pasteText(clipboard) {
  const value = /^75/.test(currentModel) ? clipboard : clipboard?.trim();
  if (!value || value.includes('\0')) {
    pasteNotice('Copy plain text before pasting.');
    return false;
  }
  if (value.length > 4096) {
    pasteNotice('Copy a shorter number or line of text before pasting.');
    return false;
  }
  const error = cStr(value, p => text('paste_number', p));
  pasteNotice(error);
  drawFace();
  if (!error) checkpointSession();
  return true;
}
document.body.addEventListener('keyup', event => {
  const identity = keyboardIdentity(event);
  if (speedHoldKey && (identity === speedHoldKey || !event.ctrlKey || !event.shiftKey)) {
    if (identity === speedHoldKey) {
      event.preventDefault();
      speedHoldKey = '';
    }
    if (speedHeld) {
      speedHeld = false;
      applySelectedSpeed();
    }
  }
  const source = keyboardOwners.get(identity);
  if (source === undefined) return;
  keyboardOwners.delete(identity);
  if (currentModel) cCall('key_identity', source, 0, 0);
});

/* ---- Keyboard help: generated from native/keymaps.txt ------ */

const KEYMAP_PREFERENCE = 'nonpareil.keymap';
function renderKeyboardHelp() {
  const holder = $('tab-keyboard');
  if (!holder || !M) return;
  const select = $('keymap-scheme');
  if (select) select.value = String(cCall('keymap_scheme'));
  $('keymap-scheme-row').hidden = !!currentModel && !cCall('keymap_two_schemes');
  /* the map list is right above: the desktop's pointer to its Settings does not apply */
  $('keyboard-intro').textContent = currentModel ? text('keymap_intro').replace(' (change it in Settings)', '') : '';
  const rows = $('keyboard-rows');
  rows.textContent = '';
  if (!currentModel) return;
  for (const line of text('keymap_help').split('\n')) {
    if (!line) continue;
    const [legend, keys] = line.split('\t');
    const tr = document.createElement('tr');
    const th = document.createElement('th');
    th.scope = 'row';
    const td = document.createElement('td');
    td.textContent = legend;
    for (const name of (keys || '').split(' ').filter(Boolean)) {
      const kbd = document.createElement('kbd');
      kbd.textContent = name;
      th.append(kbd, ' ');
    }
    tr.append(th, td);
    rows.append(tr);
  }
}
/* The HP-75C Large Screen's font, remembered by its name. */
const HP75_SCREEN_FONT_PREFERENCE = 'nonpareil.hp75.screenFont';
function setupHp75ScreenFont() {
  const select = $('hp75-screen-font');
  const stored = readPreference(HP75_SCREEN_FONT_PREFERENCE);
  for (let i = 0; ; i++) {
    const name = text('hp75_screen_font_name', i);
    if (!name) break;
    const option = document.createElement('option');
    option.value = String(i);
    option.textContent = name;
    select.appendChild(option);
    if (name === stored) cCall('hp75_screen_font', i);
  }
}
/* The HP-41's display font, remembered by its name; shown while an HP-41 is open. */
const HP41_FONT_PREFERENCE = 'nonpareil.hp41.displayFont';
function setupHp41Font() {
  const select = $('hp41-font-select');
  const stored = readPreference(HP41_FONT_PREFERENCE);
  for (let i = 0; ; i++) {
    const name = text('hp41_font_name', i);
    if (!name) break;
    select.add(new Option(name + ' font', String(i)));
    if (name === stored) cCall('hp41_font', i);
  }
  select.onchange = () => {
    const font = parseInt(select.value, 10);
    cCall('hp41_font', font);
    writePreference(HP41_FONT_PREFERENCE, text('hp41_font_name', font));
  };
}
function configureHp41Font() {
  const font = cCall('hp41_font', -1);
  $('hp41-font-select').hidden = font < 0;
  if (font >= 0) $('hp41-font-select').value = String(font);
  syncAppearance();
}
function setupKeyboardHelp() {
  setupHp41Font();
  setupHp75ScreenFont();
  const stored = readPreference(KEYMAP_PREFERENCE);
  cCall('set_keymap_scheme', stored === '1' ? 1 : 0);
  const select = $('keymap-scheme');
  if (select)
    select.addEventListener('change', () => {
      releaseInputs();
      cCall('set_keymap_scheme', select.value === '1' ? 1 : 0);
      writePreference(KEYMAP_PREFERENCE, select.value === '1' ? '1' : '0');
      renderKeyboardHelp();
      drawFace();          /* the names on the keys follow the map */
    });
  renderKeyboardHelp();
}

/* ---- Back label ---------------------------- */

/* The models with a back get a Back Label tab, the one
 * way to the label as the header has no button for it: the
 * label the shared core draws (np_back_diagram_render, as on Win32 and
 * Android; every back is drawn art since 0.16, and prints its own
 * sources), beside the live calculator. */
function hasBack() {
  return !!(M && currentModel && cCall('back_diagram_available'));
}
/* Paint the vector label at device resolution. Fixed art has a saved scale;
 * labels with two region layouts can also have a saved width and height. */
const BACK_SCALE_PREFERENCE = 'nonpareil.backScale.';
const BACK_SCALE_MIN = 0.05, BACK_SCALE_MAX = 4;
const BACK_SIZE_MIN = 64, BACK_SIZE_MAX = 4096;
let backSizing = null;

function loadBackSizing(model) {
  const saved = readPreference(BACK_SCALE_PREFERENCE + model);
  const dimensions = saved?.split(',').map(Number);
  const scale = Number(saved);
  backSizing = dimensions?.length === 2 &&
    dimensions.every(n => n >= BACK_SIZE_MIN && n <= BACK_SIZE_MAX) ? dimensions :
    scale >= BACK_SCALE_MIN && scale <= BACK_SCALE_MAX ? scale : null;
  $('side-pane').style.removeProperty('--back-width');
}

function backDesign(portrait) {
  cCall('back_set_portrait', portrait ? 1 : 0);
  return { width: cCall('back_design_width'), height: cCall('back_design_height') };
}

/* The height a label at its default size fits in: what the window shows below the top of the
 * tab, so that its lower edge and the resize handle hanging below it (6 px) are on screen without
 * scrolling, as on a short window; at most 80% of the window. A panel the page wraps below the
 * calculator, reached by scrolling, takes 80% of the window as before. */
const BACK_HANDLE_ROOM = 16;
function backFitHeight(frame) {
  const tall = surface.innerHeight * 0.8;
  const top = frame.getBoundingClientRect().top + surface.scrollY;
  const below = surface.innerHeight - top - BACK_HANDLE_ROOM;
  return top < surface.innerHeight / 2 ? Math.max(BACK_SIZE_MIN, Math.min(tall, below)) : tall;
}

function drawBackLabel(canvas = document.createElement('canvas')) {
  const pane = $('side-pane');
  const frame = $('tab-back-frame');
  pane.style.removeProperty('--back-fit');
  if (backSizing === null) { pane.style.removeProperty('--back-width'); layoutPanels(); }
  const customSize = Array.isArray(backSizing);
  const [across, down] = customSize ? backSizing : [frame.clientWidth, backFitHeight(frame)];
  const fit = ({width, height}) => Math.min(across / width, down / height);
  const fittedArea = design => design.width * design.height * fit(design) ** 2;
  let design = backDesign(false);
  if (cCall('back_diagram_reflowable')) {
    const portrait = backDesign(true);
    /* Pick the region arrangement that uses the most space at uniform scale. */
    if (fittedArea(portrait) > fittedArea(design)) design = portrait;
    else cCall('back_set_portrait', 0);
  }
  const {width: dw, height: dh} = design;
  if (!dw || !dh) return canvas;

  const dpr = surface.devicePixelRatio || 1;
  const requested = typeof backSizing === 'number' ? backSizing : fit(design);
  const renderRatio = customSize
    ? Math.min(Math.max(dpr, 1 / (64 * requested)), BACK_SIZE_MAX / Math.max(across, down))
    : dpr;
  const scale = Math.max(1 / 64, Math.min(16, requested * renderRatio, BACK_SIZE_MAX / Math.max(dw, dh)));
  const paintedWidth = Math.round(dw * scale), paintedHeight = Math.round(dh * scale);
  const width = Math.max(1, customSize ? Math.round(across * renderRatio) : paintedWidth);
  const height = Math.max(1, customSize ? Math.round(down * renderRatio) : paintedHeight);
  const x = -Math.floor((width - paintedWidth) / 2), y = -Math.floor((height - paintedHeight) / 2);
  const pointer = cCall('back_view', scale, x, y, width, height);
  try {
    if (!pointer) return canvas;
    canvas.width = width;
    canvas.height = height;
    const cssWidth = customSize ? across : width / dpr;
    const cssHeight = customSize ? down : height / dpr;
    canvas.style.width = cssWidth + 'px';
    canvas.style.height = cssHeight + 'px';
    canvas.dataset.scale = String(scale);
    canvas.dataset.x = String(x);
    canvas.dataset.y = String(y);
    frame.style.setProperty('--back-canvas-width', canvas.style.width);
    pane.style.setProperty(backSizing === null ? '--back-fit' : '--back-width', canvas.style.width);
    layoutPanels();
    const handle = $('back-resize');
    handle.setAttribute('aria-valuenow', String(Math.max(BACK_SCALE_MIN,
      Math.min(BACK_SCALE_MAX, scale / renderRatio))));
    handle.setAttribute('aria-valuetext', Math.round(cssWidth) + ' by ' +
      Math.round(cssHeight) + ' pixels');
    const context = canvas.getContext('2d');
    const image = context.createImageData(width, height);
    /* Core 0xAARRGGBB words to RGBA bytes, as drawFace does. */
    const source = new Uint32Array(M.HEAPU8.buffer, pointer, width * height);
    const target = new Uint32Array(image.data.buffer);
    for (let i = 0; i < source.length; i++) {
      const value = source[i];
      target[i] = (value & 0xff00ff00) | ((value >>> 16) & 0xff) | ((value & 0xff) << 16);
    }
    // A custom viewport may be wider or taller than the printed label.
    context.putImageData(image, 0, 0, -x, -y, paintedWidth, paintedHeight);
    return canvas;
  } finally {
    cCall('back_diagram_free');
  }
}

/* The Back Label tab draws the label inside the tool panel,
 * in its own column beside the live calculator — the calculator never
 * leaves the pane, so switching to any other tab (or none) needs no way
 * back. */
/* Painted only while the tab is really on show: a collapsed panel or a
 * hidden tab has no measurable column, and a fallback minimum width there
 * would draw a thumbnail nobody can read (the resize handler repaints it
 * once it is shown again). */
function backTabOnShow() {
  return !$('side-pane').classList.contains('collapsed') &&
         surface.document.getElementById('tab-back').classList.contains('active') &&
         hasBack() && $('tab-back-frame').clientWidth >= 100;
}
function renderBackTab() {
  const scroll = $('tab-back-scroll');
  if (!scroll || !backTabOnShow()) return;
  const canvas = drawBackLabel();
  canvas.setAttribute('role', 'img');
  canvas.setAttribute('aria-label', 'Back label of the HP-' + currentModel.toUpperCase());
  scroll.replaceChildren(canvas);
}
function repaintBackTab() {
  const scroll = $('tab-back-scroll');
  const canvas = scroll.querySelector('canvas');
  if (canvas && backTabOnShow()) drawBackLabel(canvas);
}

(() => {
  const handle = $('back-resize');
  const scroll = $('tab-back-scroll');
  let drag = null;
  const shownScale = () => parseFloat(scroll.querySelector('canvas').style.width) /
    cCall('back_design_width');
  const clampSize = size => Math.max(BACK_SIZE_MIN, Math.min(BACK_SIZE_MAX, size));
  const resize = sizing => {
    backSizing = sizing === null ? null : Array.isArray(sizing) ? sizing.map(clampSize) :
      Math.max(BACK_SCALE_MIN, Math.min(BACK_SCALE_MAX, sizing));
    repaintBackTab();
  };
  const remember = () => {
    const key = BACK_SCALE_PREFERENCE + currentModel;
    if (backSizing === null) removePreference(key);
    else writePreference(key, String(backSizing));
  };
  handle.addEventListener('pointerdown', (event) => {
    const canvas = scroll.querySelector('canvas');
    if (!canvas || !backTabOnShow()) return;
    const {width, height} = canvas.getBoundingClientRect();
    drag = { id: event.pointerId, model: currentModel, x: event.clientX, y: event.clientY,
      width, height, scale: shownScale(), free: !!cCall('back_diagram_reflowable') };
    handle.setPointerCapture(event.pointerId);
    event.preventDefault();
  });
  handle.addEventListener('pointermove', (event) => {
    if (!drag || event.pointerId !== drag.id || drag.model !== currentModel) return;
    const dx = event.clientX - drag.x;
    const dy = event.clientY - drag.y;
    if (drag.free) resize([drag.width + dx, drag.height + dy]);
    else {
      const wx = dx / drag.width, hy = dy / drag.height;
      resize(drag.scale * (1 + (Math.abs(wx) >= Math.abs(hy) ? wx : hy)));
    }
  });
  const end = (event) => {
    if (!drag || event.pointerId !== drag.id) return;
    if (drag.model === currentModel) remember();
    drag = null;
  };
  handle.addEventListener('pointerup', end);
  handle.addEventListener('pointercancel', end);
  handle.addEventListener('keydown', (event) => {
    const step = { ArrowRight: 0.1, ArrowUp: 0.1, ArrowLeft: -0.1, ArrowDown: -0.1 }[event.key];
    if ((!step && event.key !== 'Home') || !scroll.querySelector('canvas')) return;
    event.preventDefault();
    event.stopPropagation();
    if (event.key === 'Home') resize(null);
    else if (Array.isArray(backSizing)) resize(backSizing.map(n => n * (1 + step)));
    else resize(shownScale() + step);
    remember();
  });
})();

let backResize = 0;
onResize(() => {
  /* $() is getElementById: the canvas is a descendant, so query for it. */
  if (!surface.document.querySelector('#tab-back-scroll canvas'))
    return;
  clearTimeout(backResize);
  backResize = setTimeout(repaintBackTab, 150);
});

/* ---- Keyboard overlays ------------------------------- */

/* View > Overlay: Default, the open calculator's overlays with their submenus, then
 * Browse... for a file in the overlay format (doc/native/overlay-format.md). The core
 * relabels the faceplate round the keys; the page only picks. The menu is shown while an
 * adaptive face of a calculator with overlays (an HP-41, a Voyager) is open.
 *
 * The library is files beside the page: overlays/overlays.xml
 * lists the .nov files, a family per keyboard. Before the first such calculator opens (its
 * saved state may name an overlay)
 * the index and every file it lists are fetched into the core's file system, and the core
 * reads the index; a file that cannot be fetched stays in the menu and is refused, with
 * the reason, when chosen. */
let overlayLibrary = null;           // null: not tried; Promise: loading or loaded
/* The calculators with overlay families load the library before restoring their state. */
const OVERLAY_MODELS = /^(41|10c|11c|12c|15c|16c|75c)/;
function overlayFiles(xml) {
  const doc = new DOMParser().parseFromString(xml, 'application/xml');
  if (doc.getElementsByTagName('parsererror').length) return [];
  /* Only plain relative names below overlays/ (the core refuses the others too). */
  return [...doc.getElementsByTagName('overlay')].map(o => o.getAttribute('file') || '')
    .filter(f => /\.nov$/.test(f) && !/^[\\/]|:/.test(f) &&
                 f.split(/[\\/]/).every(part => part && part !== '.' && part !== '..'));
}
function ensureOverlayLibrary() {
  if (!overlayLibrary)
    overlayLibrary = (async () => {
      const index = await fetchBinary('overlays/overlays.xml');
      M.FS.mkdirTree('/overlays');
      M.FS.writeFile('/overlays/overlays.xml', index);
      const files = overlayFiles(new TextDecoder().decode(index));
      await Promise.all(files.map(async (file) => {
        try {
          const data = await fetchBinary('overlays/' + file.replace(/\\/g, '/'));
          const path = '/overlays/' + file.replace(/\\/g, '/');
          M.FS.mkdirTree(path.slice(0, path.lastIndexOf('/')));
          M.FS.writeFile(path, data);
        } catch (error) { /* listed, and refused with the reason when chosen */ }
      }));
      const count = cStr('/overlays/overlays.xml', p => cCall('overlay_library_open', p));
      if (count < 0) throw new Error(text('overlay_error'));
      return count;
    })().catch(error => { note('Overlays: ' + error.message); return 0; });
  return overlayLibrary;
}
function keepMenuOnScreen(menu) {
  menu.style.marginRight = '';
  const left = menu.getBoundingClientRect().left;
  if (left < 0) menu.style.marginRight = left + 'px';
}

function overlayMenuOpen(open) {
  const menu = $('overlay-menu');
  menu.hidden = !open;
  if (open) keepMenuOnScreen(menu);
  $('overlay-button').setAttribute('aria-expanded', open ? 'true' : 'false');
}
function configureOverlayMenu() {
  const wrap = $('overlay-wrap'), menu = $('overlay-menu');
  const available = !!(M && currentModel && cCall('overlay_available') && isAdaptive());
  wrap.hidden = !available;
  overlayMenuOpen(false);
  menu.replaceChildren();
  if (!available) return;
  const choice = cCall('overlay_choice');
  const item = (label, checked, action, parent) => {
    const b = document.createElement('button');
    b.type = 'button';
    b.setAttribute('role', 'menuitemradio');
    b.setAttribute('aria-checked', checked ? 'true' : 'false');
    b.textContent = label;
    b.onclick = () => { overlayMenuOpen(false); action(); };
    (parent || menu).append(b);
  };
  item('Default', choice === -1, () => chooseOverlay(-1));
  const count = cCall('overlay_count');
  const grouped = cCall('overlay_menu_grouped');
  /* The open calculator's overlays only: its keyboard's family, its model. */
  const fits = i => !!cCall('overlay_fits', i);
  for (let i = 0; i < count; i++)
    if ((!grouped || !text('overlay_group', i)) && fits(i)) item(text('overlay_name', i), choice === i, () => chooseOverlay(i));
  for (let g = 0; grouped && g < cCall('overlay_group_count'); g++) {
    if (!cCall('overlay_group_fits', g)) continue;
    const group = text('overlay_group_name', g);
    const members = [];
    for (let i = 0; i < count; i++) if (text('overlay_group', i) === group && fits(i)) members.push(i);
    if (!members.length) continue;
    const head = document.createElement('button');
    head.type = 'button';
    head.setAttribute('role', 'menuitem');
    head.setAttribute('aria-haspopup', 'true');
    head.setAttribute('aria-expanded', members.includes(choice) ? 'true' : 'false');
    head.textContent = group + ' \u25B8';
    const sub = document.createElement('div');
    sub.className = 'overlay-sub';
    sub.setAttribute('role', 'menu');
    sub.setAttribute('aria-label', group);
    sub.hidden = !members.includes(choice);
    head.onclick = () => {
      sub.hidden = !sub.hidden;
      head.setAttribute('aria-expanded', sub.hidden ? 'false' : 'true');
    };
    for (const i of members) item(text('overlay_name', i), choice === i, () => chooseOverlay(i), sub);
    menu.append(head, sub);
  }
  /* The plugged-in modules' overlays, at the top level, in a section of their own before Browse. */
  const modules = [];
  for (let k = 0, i; (i = cCall('overlay_module_entry', k)) >= 0; k++) modules.push(i);
  if (modules.length) menu.append(document.createElement('hr'));
  for (const i of modules) item(text('overlay_name', i), choice === i, () => chooseOverlay(i));
  menu.append(document.createElement('hr'));
  const browse = document.createElement('button');
  browse.type = 'button';
  browse.setAttribute('role', 'menuitem');
  browse.textContent = 'Browse\u2026';
  browse.onclick = () => { overlayMenuOpen(false); $('overlay-file').click(); };
  menu.append(browse);
}
function overlayShown(ok) {
  if (!ok) note('Overlay: ' + (text('overlay_error') || 'cannot be shown') + '.');
  imageData = null;
  drawFace();
  configureOverlayMenu();
}
function chooseOverlay(index) {
  overlayShown(cCall('overlay_choose', index));
}
$('overlay-button').onclick = () => {
  const open = $('overlay-menu').hidden;
  if (open) configureOverlayMenu();   /* built again: the modules plugged in may have changed */
  overlayMenuOpen(open);
};

/* Help > HP documentation: HP's manuals for the open
 * calculator, then its applications books (a submenu when there are more
 * than three) and Users' Library Solutions, then the books of the card in the
 * reader and of the installed modules. The core builds the list from
 * doc/hp-documentation.tsv for every frontend (native/hp_docs.c); it is
 * read each time the menu opens, so it follows cards and modules. */
function docsMenuOpen(open) {
  const menu = $('docs-menu');
  if (open) buildDocsMenu();
  menu.hidden = !open;
  if (open) placeDocsMenu();
  $('docs-button').setAttribute('aria-expanded', open ? 'true' : 'false');
}
/* The toolbar can wrap, leaving the button in the middle of the last row. */
function placeDocsMenu() {
  const menu = $('docs-menu');
  if (menu.hidden) return;
  const button = $('docs-wrap').getBoundingClientRect(), bar = $('toolbar').getBoundingClientRect();
  menu.style.maxWidth = 'min(34em, ' + (bar.width - 8) + 'px)';
  menu.style.maxHeight = 'calc(100dvh - ' + (button.bottom + 8) + 'px - var(--safe-bottom, 0px))';
  const width = menu.getBoundingClientRect().width;
  const left = Math.max(bar.left + 4, Math.min(button.right - width, bar.right - 4 - width));
  menu.style.left = (left - button.left) + 'px';
}
observeSize(placeDocsMenu, $('toolbar'), $('toasts'));
onResize(placeDocsMenu);
function buildDocsMenu() {
  const menu = $('docs-menu');
  menu.replaceChildren();
  const heading = document.createElement('div');
  heading.className = 'docs-heading';
  heading.textContent = 'HP documentation';
  menu.append(heading);
  const lines = M && currentModel ? text('docs').split('\n').filter(Boolean) : [];
  if (!lines.length) {
    const none = document.createElement('button');
    none.type = 'button';
    none.disabled = true;
    none.textContent = 'No calculator is open';
    menu.append(none);
  }
  const subs = {0: menu};
  for (const line of lines) {
    const [where, submenu, separator, title, url] = line.split('\t');
    const parent = subs[where] || menu;
    if (separator === '1') parent.append(document.createElement('hr'));
    const b = document.createElement('button');
    b.type = 'button';
    b.setAttribute('role', 'menuitem');
    if (+submenu > 0) {
      const sub = document.createElement('div');
      sub.className = 'docs-sub';
      sub.setAttribute('role', 'menu');
      sub.setAttribute('aria-label', title);
      sub.hidden = true;
      b.setAttribute('aria-haspopup', 'true');
      b.setAttribute('aria-expanded', 'false');
      b.textContent = title + ' \u25B8';
      b.onclick = () => {
        sub.hidden = !sub.hidden;
        b.setAttribute('aria-expanded', sub.hidden ? 'false' : 'true');
        placeDocsMenu();
      };
      subs[submenu] = sub;
      parent.append(b, sub);
    } else {
      b.textContent = title;
      b.title = url;
      b.onclick = () => { docsMenuOpen(false); window.open(url, '_blank', 'noopener'); };
      parent.append(b);
    }
  }
  const about = document.createElement('button');
  about.type = 'button';
  about.setAttribute('role', 'menuitem');
  about.textContent = 'About';
  about.onclick = () => {
    docsMenuOpen(false);
    $('docs-button').focus();
    $('about-dialog').showModal();
  };
  menu.append(document.createElement('hr'), about);
}
$('docs-button').onclick = event => {
  docsMenuOpen($('docs-menu').hidden);
  if (!event.detail && !$('docs-menu').hidden) $('docs-menu').querySelector('button:enabled').focus();
};
document.body.addEventListener('click', (e) => {
  if (!$('docs-wrap').contains(e.target)) docsMenuOpen(false);
});
document.body.addEventListener('click', (e) => {
  if (!$('overlay-wrap').contains(e.target)) overlayMenuOpen(false);
});
/* Tab can reach the keypad while a menu is still open. Catch Escape before
 * the calculator sees it as a key (ON on the 15C). */
document.body.addEventListener('keydown', (e) => {
  if (e.key !== 'Escape' || surface.document.querySelector('dialog[open]')) return;
  if (!$('docs-menu').hidden) { docsMenuOpen(false); $('docs-button').focus(); }
  else if (!$('overlay-menu').hidden) { overlayMenuOpen(false); $('overlay-button').focus(); }
  /* A panel over the calculator goes first. With the focus inside, it handles Escape itself. */
  else if (panelsOver() && shownPanels().length && !$('side-pane').contains(/** @type {Node} */ (e.target)))
    closePanel(shownPanels()[0]);
  else return;
  e.preventDefault();
  e.stopPropagation();
}, true);
$('overlay-file').onchange = async () => {
  const file = $('overlay-file').files[0];
  $('overlay-file').value = '';
  if (!file) return;
  if (file.size > 8 * 1024 * 1024) { note('Overlay: ' + file.name + ' is over 8 MB.'); return; }
  const bytes = new Uint8Array(await file.arrayBuffer());
  const ptr = M._malloc(bytes.length + 1);
  try {
    M.HEAPU8.set(bytes, ptr);
    M.HEAPU8[ptr + bytes.length] = 0;
    overlayShown(cCall('overlay_choose_text', ptr, bytes.length));
  } finally {
    M._free(ptr);
  }
};

/* ---- Paused notice ------------------------------- */

/* A calculator key pressed while the emulator is paused does nothing
 * visible, so say why in a short notice above the toolbar. It is not
 * modal and does not take focus. The rule, words and duration are the ones
 * Win32 and Android use (native/pause_notice.h): only presses on a
 * calculator key, or keyboard keys the skin maps, while paused. These
 * listeners are registered after the input handlers above and only read. */
let pausedNoticeTimer = 0;
function showPausedNotice() {
  const notice = $('paused-notice');
  notice.textContent = text('pause_notice_text') + ': press ';
  const resume = document.createElement('b');
  resume.textContent = 'Resume';
  notice.append(resume, ' in the Internal debugger to run it');
  notice.hidden = false;
  $('pause').classList.add('attention');
  clearTimeout(pausedNoticeTimer);
  pausedNoticeTimer = setTimeout(() => {
    notice.hidden = true;
    $('pause').classList.remove('attention');
  }, cCall('pause_notice_ms'));
}
/* Clicking the card on the faceplate switches its drawn diagram and its text
 *. Only a card with a drawing can switch. */
function toggleCardPicture() {
  if (!currentModel || !activeCard || !cardArt || !cardArt.drawn) return false;
  cardPictureText = !cardPictureText;
  cardBandCache = null;
  faceCardKey = '';
  drawFace();
  return true;
}
faceCanvas.addEventListener('pointerdown', event => {
  if (!cardBandCache || !cardBandCache.geometry || !cardArt || !cardArt.drawn) return;
  if (event.pointerType === 'mouse' && event.button !== 0) return;
  const point = canvasPoint(event), [x, y, w, h] = cardBandCache.geometry[0];
  if (point.x >= x && point.x < x + w && point.y >= y && point.y < y + h) toggleCardPicture();
});
faceCanvas.addEventListener('pointerdown', event => {
  if (!currentModel) return;
  const point = canvasPoint(event);
  if (cCall('pause_notice_pointer', point.x, point.y)) showPausedNotice();
});
/* Only keys the calculator handler above accepted (it prevents their default
 * action: the shared keymap, AltGr and Tab-focus rules); then the shared rule. */
document.body.addEventListener('keydown', event => {
  if (!currentModel || event.repeat || !event.defaultPrevented) return;
  const key = eventToScancode(event);
  if (key !== null && cCall('pause_notice_key', key)) showPausedNotice();
});
/* Resuming hides the notice at once, as on Win32. */
$('pause').addEventListener('click', () => setTimeout(() => {
  if (currentModel && cCall('running')) {
    clearTimeout(pausedNoticeTimer);
    $('paused-notice').hidden = true;
    $('pause').classList.remove('attention');
  }
}));

/* ---- Audio ----------------------------------------------------------- */

const ALLOW_BEEP = 'nonpareil.allowBeep';
/* An AudioWorklet plays blocks the page renders for it, three ahead: short
 * enough for HP-75 beeps to stay responsive, long enough to cover other work on
 * the main thread. A page without AudioWorklet (plain HTTP from another
 * computer is not a secure context) uses a ScriptProcessorNode. */
const AUDIO_BLOCK = 1024, SCRIPT_BLOCK = 2048;
const AUDIO_PROCESSOR = `registerProcessor('nonpareil-audio', class extends AudioWorkletProcessor {
  constructor() {
    super();
    this.blocks = []; this.at = 0; this.asked = 0; this.live = true;
    this.port.onmessage = ({data}) => {
      if (data) { this.blocks.push(data); this.asked--; } else this.live = false;
    };
  }
  process(inputs, [[out]]) {
    for (let i = 0; i < out.length && this.blocks.length;) {
      const block = this.blocks[0], n = Math.min(out.length - i, block.length - this.at);
      out.set(block.subarray(this.at, this.at + n), i);
      i += n;
      this.at += n;
      if (this.at === block.length) { this.blocks.shift(); this.at = 0; }
    }
    while (this.blocks.length + this.asked < 3) { this.asked++; this.port.postMessage(0); }
    return this.live;
  }
});`;
function beepSupported() {
  /* the HP-01's alarm sounds through the same output */
  return !!currentModel && (cCall('beep_supported') !== 0 || currentModel === '01');
}
function configureBeepSetting() {
  const supported = beepSupported();
  $('beep-settings').hidden = !supported;
  const allowed = readPreference(ALLOW_BEEP) !== '0';
  $('allow-beep').checked = allowed;
  const audible = !supported || allowed;
  if (M) cCall('allow_beep', audible ? 1 : 0);
  if (audio.gain) audio.gain.gain.value = audible ? 1 : 0;
}
$('host-clock').onchange = () => {
  const on = $('host-clock').checked;
  writePreference(HOST_CLOCK_PREFERENCE, on ? '1' : '0');
  setHostClock(on);
};
$('allow-beep').onchange = () => {
  writePreference(ALLOW_BEEP, $('allow-beep').checked ? '1' : '0');
  configureBeepSetting();
};
/* A browser starts sound only from a click or a key: the first one does, on a
 * calculator that can sound, unless Play calculator beeps is off. A finger going down is not
 * such a gesture (its lifting is), and a phone suspends the sound for a call or a
 * locked screen: sound that is on but not running is started again at the next one. */
function startAudio(event) {
  if (!event.isTrusted || !M || !beepSupported() || readPreference(ALLOW_BEEP) === '0') return;
  if (!audio.on) setAudio(true);
  else if (audio.ctx && audio.ctx.state !== 'running') Promise.resolve(audio.ctx.resume()).catch(() => {});
}
for (const type of ['pointerdown', 'pointerup', 'click', 'keydown']) document.body.addEventListener(type, startAudio, true);

function setAudio(on) {
  audio.on = on;
  const turn = ++audio.turn;          // retires a worklet still loading
  if (!on) {
    if (audio.node) {
      audio.node.disconnect();
      if (audio.node.port) {
        audio.node.port.onmessage = null;
        audio.node.port.postMessage(null);
      } else
        audio.node.onaudioprocess = null;
      audio.node = null;
    }
    if (M)
      cCall('audio_silence');
    return;
  }
  if (!audio.ctx) {
    audio.ctx = new (window.AudioContext || window.webkitAudioContext)();
    audio.gain = audio.ctx.createGain();
    configureBeepSetting();
    audio.gain.connect(audio.ctx.destination);
  }
  Promise.resolve(audio.ctx.resume()).catch(() => {});   // pending until a gesture the browser accepts
  if (!audio.buffer)
    audio.buffer = M._malloc(SCRIPT_BLOCK * 2);
  const rate = Math.round(audio.ctx.sampleRate);
  const render = (count) => {
    cCall('audio_render', audio.buffer, count, rate);
    return Float32Array.from(new Int16Array(M.HEAPU8.buffer, audio.buffer, count), v => v / 32768);
  };
  const connect = (node) => {
    audio.node = node;
    node.connect(audio.gain);
  };
  const useScript = () => {
    if (turn !== audio.turn) return;
    const node = audio.ctx.createScriptProcessor(SCRIPT_BLOCK, 0, 1);
    node.onaudioprocess = (event) => event.outputBuffer.getChannelData(0).set(render(SCRIPT_BLOCK));
    connect(node);
  };
  if (!audio.ctx.audioWorklet) return useScript();
  audio.module ||= audio.ctx.audioWorklet.addModule('data:text/javascript,' + encodeURIComponent(AUDIO_PROCESSOR));
  audio.module.then(() => {
    if (turn !== audio.turn) return;
    const node = new AudioWorkletNode(audio.ctx, 'nonpareil-audio', { numberOfInputs: 0, outputChannelCount: [1] });
    node.port.onmessage = () => {
      const block = render(AUDIO_BLOCK);
      node.port.postMessage(block, [block.buffer]);
    };
    connect(node);
  }, useScript);
}

/* ---- Debugger panel -------------------------------------------------- */

/* The CPU can remain awake at the keyboard while a user program is idle.
 * Take command availability and the displayed position from the simulator. */
const codeHeading = hp41 => hp41 ? 'Opcode (hex)' : 'Key code'; /* also in Program Memory */
function executionPanel(program) {
  const tab = $(program ? 'tab-program-debugger' : 'tab-debugger');
  const panel = tab.querySelector('.execution');
  const body = panel.querySelector('tbody'), programs = panel.querySelector('select');
  const master = panel.querySelector('.execution-master');
  const stack = panel.querySelector('.execution-stack');
  let origin = -1;
  const shortcuts = ['F5','F11','F7','F8','F9','F6','F2'];
  let generation = -1, scope = 0, cursor = -1, cursorBank = 0;
  let version = '', position = '', rendered = '', rows = [], listingError = false;
  const report = (kind) => {
    const ptr = cCall('debug_view', +program, kind, scope, cursor, +!!rows.length);
    return ptr ? M.UTF8ToString(ptr) : null;
  };
  const split = value => (value || '').split('\n').filter(Boolean).map(line => line.split('\t'));
  function execute(action, address = cursor) {
    const bank = program ? scope : cursorBank;
    if (!cCall('debug_action', +program, action, bank, address)) note('Debugger command unavailable.');
    lastFrame = performance.now();
    updateStatusLine();
    update();
  }
  const buttons = ['Run','Break','Into','Over','Out','To cursor','Breakpoint'].map((label,i) => {
    const b = document.createElement('button');
    b.textContent = label + ' ' + shortcuts[i];
    b.onclick = () => execute(i);
    panel.querySelector('.execution-actions').append(b);
    return b;
  });
  if (!program) {
    for (const b of $('inspect-tools').children) b.onclick = () => {
      const target = $(b.dataset.target);
      const pane = target.closest('.tab');
      selectTab(surface.document.querySelector('[data-tab="' + pane.id.slice(4) + '"]'));
      target.scrollIntoView({block:'start'});
    };
    /* hex, or on the HP-75 a name the debugger knows (EDFILE, DISP) */
    const addr = () => cStr($('inspect-address').value.trim(), p => cCall('debug_resolve', p));
    const output = message => { $('inspect-report').textContent = message; };
    const browse = address => { origin = address; cursor = -1; rendered = ''; update(); };
    $('inspect-browse').onclick = () => addr()<0 ? output('Enter a hexadecimal address or a known name.') : browse(addr());
    $('inspect-pc').onclick = () => { position=''; browse(-1); };
    $('inspect-follow').onclick = () => {
      const row = rows.find(r => +r[0]===cursor && +r[5]===cursorBank);
      if (row && +row[7]>=0) browse(+row[7]);
    };
    $('inspect-set').onclick = () => { if (cCall('debug_action',0,8,cursorBank,cursor)) { position=''; browse(-1); } };
    const memory = () => output(addr()<0 ? 'Enter a hexadecimal address or a known name.' :
      text('debug_view',0,8,addr(),$('inspect-format').selectedIndex,1));
    $('inspect-ram').onclick = memory;
    /* a page is 16 words, or the HP-75's 256 bytes */
    const pageSize = () => +text('debug_view',0,9,0,-1,1).split('\t')[4] || 16;
    function showPage(page) {
      const limit = +text('debug_view',0,9,0,-1,1).split('\t')[3], size = pageSize();
      if (!Number.isInteger(page) || page < 1 || page > Math.ceil(limit / size))
        return output('Page outside data memory.');
      if (toolInputs.has('inspect-value')) return output('Finish the RAM edit before changing pages.');
      $('inspect-page').value = page;
      $('inspect-address').value = ((page - 1) * size).toString(16).toUpperCase();
      memory();
    }
    $('inspect-page').onchange = e => showPage(+e.target.value);
    $('inspect-prev').onclick = () => showPage(Math.floor(Math.max(addr(),0) / pageSize()));
    $('inspect-next').onclick = () => showPage(Math.floor(Math.max(addr(),0) / pageSize()) + 2);
    $('inspect-format').onchange = () => {
      $('register-format').selectedIndex = $('inspect-format').selectedIndex;
      refreshRegisterEditor(); memory();
    };
    $('inspect-write').onclick = () => {
      if (frozenPanels.has('debugger')) return;
      if (!cStr($('inspect-value').value, p=>cCall('debug_write_ram',addr(),p)))
        output(pageSize() > 16 ? 'Write rejected. Enter hexadecimal bytes for installed RAM (8000 up), with the calculator stopped.' :
          'Write rejected. Check the address and hexadecimal word.');
      else { toolInputs.delete('inspect-value'); memory(); }
    };
    /* the HP-75's write watches, from the address box */
    $('inspect-watch').onclick = () => output(cStr($('inspect-address').value.trim(), p => text('debug_watch', p)));
    $('inspect-unwatch').onclick = () => output(cStr('clear', p => text('debug_watch', p)));
    for (const [id,kind] of [['returns',11],['profile',7]])
      $('inspect-'+id).onclick = () => output(text('debug_view',0,kind,0,-1,1));
    for (const [id,kind] of [['history',5],['transfers',6]]) {
      $('inspect-'+id).onclick = () => {
        if (cCall('running')) cCall('debug_action',0,1,0,-1);
        const snapshot=text('debug_view',0,kind,0,-1,1);
        const lines=snapshot.trimEnd().split('\n');
        $('inspect-report').replaceChildren(...lines.map((line,i)=>{
          const b=document.createElement('button'); b.textContent=line;
          b.onclick=()=>{
            const address=text('debug_view',0,10,+(kind===6),i,1);
            if (address && snapshot===text('debug_view',0,kind,0,-1,1)) browse(+address);
            else output('Recorded instruction is outside the current mapping.');
          };
          return b;
        }));
        update();
      };
    }
    $('inspect-record').onclick = () => {
      const recording = text('debug_view',0,9,0,-1,1).split('\t')[2]==='1';
      cCall('debug_action',0,9,0,+!recording); update();
    };
    for (const [i,name] of ['41 interval timer','41 clock alarm','Watch alarm','Watch wake'].entries()) {
      const label = document.createElement('label'), input = document.createElement('input');
      input.type='checkbox'; input.onchange=()=>cCall('debug_action',0,10,1<<i,+input.checked);
      label.append(input,name); $('inspect-events').append(label);
    }
  }
  programs.onchange = () => { scope = +programs.value; cursor = -1; rendered = ''; update(); };
  master.onchange = () => execute(7,+master.checked);
  if (stack) stack.ontoggle = () => { if (stack.open && currentModel) stack.querySelector('pre').textContent = text('user_registers'); };
  tab.addEventListener('keydown', event => {
    if (event.defaultPrevented) return;
    if (!program && (event.target === panel || event.target.closest('.execution-list')) && !event.repeat &&
        !event.altKey && !event.ctrlKey && !event.metaKey && !event.shiftKey && ['Home','Enter'].includes(event.key)) {
      event.preventDefault(); event.stopPropagation();
      $(event.key === 'Home' ? 'inspect-pc' : 'inspect-follow').click();
      return;
    }
    const i = shortcuts.indexOf(event.key);
    if (i < 0 || event.altKey || event.ctrlKey || event.metaKey || event.shiftKey) return;
    event.preventDefault(); event.stopPropagation();
    if (!buttons[i].disabled && !event.repeat) execute(i);
  });
  function setDisabled(button, disabled) {
    // Keep keyboard focus in the debugger when an action disables its button.
    if (disabled && surface.document.activeElement === button) panel.focus({preventScroll:true});
    button.disabled = disabled;
  }
  function update() {
    if (!currentModel || !tab.classList.contains('active') || (!program && frozenPanels.has('debugger'))) return;
    const nextGeneration = cCall('core_generation');
    if (generation !== nextGeneration) {
      generation = nextGeneration; origin = -1; scope = 0; cursor = -1; position = version = rendered = ''; rows = [];
    }
    const state = report(0);
    if (!state) return;
    const [bank, pc, storage, , enabled, active, , cycles, delta, reason, elapsed] = state.split('\t');
    const location = program ? '' : elapsed;  /* the Internal Debugger's PC, as its listing shows it */
    const here = bank + '/' + pc, moved = position !== here;
    if (moved && !program) origin = -1;
    if (moved) { scope = +bank; cursor = +pc; cursorBank = +bank; position = here; }
    if (program && version !== storage) {
      const catalog = split(report(2));
      programs.replaceChildren(...catalog.map(([key,name]) => new Option(name,key)));
      programs.hidden = !catalog.length;
    }
    version = storage;
    programs.value = String(scope);
    if (program) panel.querySelector('thead th:nth-child(3)').textContent = codeHeading(currentModel.startsWith('41'));
    if (!program && $('machine-inspect').open) {
      for (const b of $('inspect-tools').children) {
        const target = $(b.dataset.target);
        b.hidden = b.dataset.target === 'tab-programs' ? surface.document.querySelector('[data-tab="programs"]').hasAttribute('hidden') :
          b.dataset.target === 'module-pages' || b.dataset.target === 'hp41-memory-tools' ? !currentModel.startsWith('41') :
          /* the RAM listing is of register words; the HP-75's bytes are in Show RAM */
          b.dataset.target === 'memory' && ((f => !+f[3] || +f[4] > 16)(text('debug_view',0,9,0,-1,1).split('\t')));
      }
    }
    const key = program ? scope + '/' + version : here + '/' + version + '/' + cycles;
    if (key !== rendered || !program) {
      const data = !program && origin>=0 ? text('debug_view',0,4,origin,-1,1) : report(1);
      listingError = data === null;
      const identity = program ? key : data;
      if (identity !== rendered) {
        rows = split(data);
        const fragment = document.createDocumentFragment();
        for (const [id,location,op,code,boundary,rowBank] of rows) {
          const tr = document.createElement('tr');
          tr.dataset.id = id; tr.dataset.bank = rowBank || String(scope);
          const markers = tr.insertCell();
          for (const cls of ['execution-pc','execution-mark']) {
            const marker = document.createElement('span'); marker.className = cls; markers.append(marker);
          }
          for (const value of program ? [location,code,op] : [location,op,code]) tr.insertCell().textContent = value;
          tr.onclick = () => {
            cursor = boundary === '1' ? +id : -1; cursorBank = +tr.dataset.bank;
            panel.focus({preventScroll:true}); update();
          };
          fragment.append(tr);
        }
        body.replaceChildren(fragment); rendered = identity;
      }
    }
    const marks = program ? new Map(split(report(3))) : null;
    let valid = false;
    for (let i=0; i<rows.length; i++) {
      const [id,,,,boundary,rowBank,mark] = rows[i], tr = body.rows[i];
      const current = +id === +pc && (program ? scope : +rowBank) === +bank;
      const selected = +id === cursor && boundary === '1' && (program || +rowBank === cursorBank);
      tr.setAttribute('aria-selected',String(selected)); valid ||= selected;
      const m = marks ? marks.get(id) : mark;
      tr.cells[0].children[0].textContent = current ? '▶︎' : '';
      tr.cells[0].children[1].textContent = m === '*' ? '⬤' : m === '-' ? '◯' : '';
      if (current && moved && (tr.offsetTop < body.parentNode.parentNode.scrollTop ||
          tr.offsetTop > body.parentNode.parentNode.scrollTop + body.parentNode.parentNode.clientHeight))
        body.parentNode.parentNode.scrollTop = tr.offsetTop;
    }
    if (!valid) cursor = -1;
    const mask = Number(report(0).split('\t')[3]);
    buttons.forEach((b,i) => setDisabled(b, !(mask & (1<<i))));
    if (!program) {
      setDisabled($('dbg-step'), buttons[2].disabled);
      setDisabled($('dbg-stepn'), buttons[2].disabled);
      $('dbg-run').textContent = active === '1' ? 'Stop' : 'Run';
    }
    if (!program && $('machine-inspect').open) {
      const [available,events,recording,limit] = text('debug_view',0,9,0,-1,1).split('\t').map(Number);
      const address = parseInt($('inspect-address').value,16);
      const page = Math.floor(address / 16) + 1;
      const pages = Math.ceil(limit / 16);
      $('inspect-page').max = pages;
      $('inspect-pages').textContent = pages ? `of ${pages}` : '';
      if (surface.document.activeElement !== $('inspect-page')) $('inspect-page').value = page;
      $('inspect-prev').disabled = !(page > 1 && page <= pages);
      $('inspect-next').disabled = !(page >= 1 && page < pages);
      $('inspect-ram').disabled = !limit;
      $('inspect-record').textContent = recording ? 'Stop profile' : 'Start profile';
      $('inspect-set').disabled = !valid || active==='1';
      $('inspect-write').disabled = frozenPanels.has('debugger') || active==='1' || !limit;
      $('inspect-follow').disabled = !valid || !rows.some(r=>+r[0]===cursor && +r[5]===cursorBank && +r[7]>=0);
      [...$('inspect-events').children].forEach((label,i)=>{
        label.hidden=!(available & (1<<i)); label.firstChild.checked=!!(events & (1<<i));
      });
    }
    master.checked = enabled === '1';
    setDisabled(master, !(mask & (1 << 7)));
    panel.querySelector('.execution-status').textContent = listingError ? 'Program listing unavailable' :
      program && !rows.length ? 'No stored steps' : (active === '1' ? 'Running' : 'Stopped') +
      (program ? ' · Step ' + pc.padStart(rows.length ? /\d+$/.exec(rows[0][1])[0].length : 1,'0') + (+pc ? '' : ' (top of program)') + ' · ' + elapsed :
                 ' · ' + (location || (+bank+1) + '#' + (+pc).toString(16).toUpperCase().padStart(4,'0')) + ' · Cycle ' + cycles + ' (+' + delta + ')') + (reason ? ' · ' + reason : '');
    if (stack?.open) stack.querySelector('pre').textContent = text('user_registers');
  }
  return update;
}
const updateProgramDebugger = executionPanel(true);
const updateInternalDebugger = executionPanel(false);
let stopGeneration=-1, previousStop=0;
viewInterval(() => {
  if (!currentModel) return;
  const generation=cCall('core_generation'), stop=cCall('debug_stop_event');
  if (generation===stopGeneration && (stop>>>1)!==(previousStop>>>1) && !cCall('running')) {
    updateStatusLine();
    showPanel(stop&1?'program-debugger':'debugger');
  }
  stopGeneration=generation; previousStop=stop;
  if ($('side-pane').classList.contains('collapsed')) return;
  updateProgramDebugger(); updateInternalDebugger();
}, 250);

function refreshBreakpoints() {
  const list = text('breakpoint_list');
  $('bp-list').textContent = list || 'No breakpoints.';
  $('bp-master').checked = !!cCall('breakpoints_enabled', -1);
}

function refreshDebugger() {
  if (!currentModel || frozenPanels.has('debugger'))
    return;
  $('disassembly').textContent = text('disassembly');
  $('registers').textContent = text('debug');
  refreshRegisterEditor();
  $('dbg-run').textContent = cCall('running') ? 'Stop' : 'Run';
  refreshBreakpoints();
}

/* Structured register values never pass through Number: only metadata indices
 * are numeric. Each input keeps its original row/generation and pending text. */
/* addresses from the start: a page that opens on a calculator whose register table is
 * refused (a Panamatik board, generation '') never rebuilds the view, and its chip
 * pages still look fields up. */
let registerView = {generation: '', rows: [], fields: new Map(), addresses: new Map(), stale: false};
let registerDialogPending = false;
function registerMessage(message) {
  $('register-status').textContent = registerDraftOwner
    ? 'Unapplied edits for ' + modelName(registerDraftOwner) + '. Copy the text or discard edits to see current registers.'
    : message;
}
function registerDirtyFields() { return [...registerView.fields.values()].filter(f => f.dirty); }
function registerSnapshot() { return JSON.parse(text('register_snapshot')); }
let registerChip = 0;
function selectRegisterPage(chip) {
  if (registerDraftOwner) return;
  registerChip = chip;
  for (const button of $('register-chips').children)
    button.setAttribute('aria-pressed', String(+button.dataset.chip === chip));
  $('register-all').parentElement.hidden = chip !== 0;
  registerView.layout = null;
  refreshRegisterEditor();
}
function filterRegisterRows() {
  const query = $('register-filter').value.toLowerCase();
  for (const element of $('register-rows').children)
    element.hidden = !element.cells[0].textContent.toLowerCase().includes(query);
}
let registerDraftOwner = '';
function displayRegisterPage() {
  if (registerDraftOwner) return;
  const fields = registerView.fields;
  const physical = registerChip >= 0;
  const data = physical ? text('debug_view', 0, 13, registerChip, $('register-format').selectedIndex, +$('register-all').checked) : '';
  const items = physical ? data.trimEnd().split('\n').filter(Boolean).map(line => line.split('\t')) : [];
  const layout = physical ? items.map(([id, name]) => id + '/' + name).join(',') : 'full';
  if (layout !== registerView.layout) {
    const rows = [];
    if (physical) {
      for (const [id, label] of items) {
        const field = registerView.addresses.get(registerChip + '/' + id);
        if (field) {
          field.element.cells[0].textContent = label;
          field.input.setAttribute('aria-label', label);
          rows.push(field.element);
        } else {
          const tr = document.createElement('tr');
          tr.insertCell().textContent = label;
          tr.insertCell().colSpan = 3;
          rows.push(tr);
        }
      }
      if (!rows.length) {
        const tr = document.createElement('tr');
        tr.insertCell().textContent = 'No exposed registers';
        rows.push(tr);
      }
    } else for (const field of fields.values()) {
      field.element.cells[0].textContent = field.row.label;
      field.input.setAttribute('aria-label', field.row.label);
      rows.push(field.element);
    }
    $('register-rows').replaceChildren(...rows);
    registerView.layout = layout;
    filterRegisterRows();
  }
  const running = physical && cCall('running');
  for (const [i, [id, label, value]] of items.entries()) {
    const field = registerView.addresses.get(registerChip + '/' + id);
    if (field) {
      field.current.textContent = value;
      field.input.readOnly = !field.row.editable || running || label === 'FI';
      field.apply.disabled = field.input.readOnly;
    } else $('register-rows').children[i].cells[1].textContent = value;
  }
  if (!physical) for (const field of fields.values()) {
    field.input.readOnly = !field.row.editable;
    field.apply.disabled = !field.row.editable;
  }
}
function rebuildRegisterEditor(snapshot) {
  registerView = {generation: snapshot.generation, rows: snapshot.rows, fields: new Map(), addresses: new Map(), stale: false};
  const formats = ['Raw hex','Nibbles','Bytes','BCD fields','ASCII (HP-41)'].slice(0, +text('debug_view',0,14,0,0,0));
  const previous = $('register-format').selectedIndex;
  for (const select of [$('register-format'), $('inspect-format')]) {
    select.replaceChildren(...formats.map(name => new Option(name)));
    select.selectedIndex = previous >= 0 && previous < formats.length ? previous : 0;
  }
  const chips = text('debug_view', 0, 12, 0, 0, 0).trimEnd().split('\n');
  if (registerChip >= 0) registerChip = 0;
  $('register-all').parentElement.hidden = registerChip !== 0;
  $('register-chips').replaceChildren(...[...chips, 'Full register editor'].map((name, i) => {
    const chip = i === chips.length ? -1 : i;
    const b = document.createElement('button');
    /* the chips' names, in sentence case like the other buttons */
    b.textContent = name.replace(/ (Reader|Driver|Memory)$/, word => word.toLowerCase()); b.dataset.chip = String(chip);
    b.setAttribute('aria-pressed', String(chip === registerChip));
    b.onclick = () => selectRegisterPage(chip);
    return b;
  }));
  for (const row of snapshot.rows) {
    const element = document.createElement('tr');
    element.dataset.row = row.id;
    element.classList.toggle('register-gap', row.gap);
    const name = document.createElement('th'); name.scope = 'row'; name.textContent = row.label;
    const editCell = document.createElement('td');
    const input = document.createElement('input'); input.type = 'text'; input.spellcheck = false;
    input.setAttribute('aria-label', row.label); input.value = row.value;
    input.readOnly = !row.editable; input.maxLength = 128;
    input.title = row.editable ? row.bits + '-bit hexadecimal value' : 'Read-only display value';
    editCell.appendChild(input);
    const currentCell = document.createElement('td');
    const current = document.createElement('output');
    const decoded = document.createElement('small');
    currentCell.append(current, decoded);
    const actionCell = document.createElement('td');
    const apply = document.createElement('button'); apply.textContent = 'Apply'; apply.disabled = !row.editable;
    actionCell.appendChild(apply); element.append(name, editCell, currentCell, actionCell);
    const field = {row, element, input, current, decoded, apply, dirty: false};
    input.oninput = () => { field.dirty = true; element.classList.add('register-dirty'); };
    input.onkeydown = event => {
      if (event.key === 'Enter') { event.preventDefault(); applyRegisterField(field); }
    };
    apply.onclick = () => applyRegisterField(field);
    registerView.fields.set(row.id, field);
    if (row.kind === 0)
      registerView.addresses.set(row.chip + '/' + ((row.index << 16) | row.reg), field);
  }

}
function refreshRegisterEditor() {
  if (!currentModel || registerDraftOwner || frozenPanels.has('debugger')) return;
  const snapshot = registerSnapshot();
  if (snapshot.generation !== registerView.generation) {
    if (registerDirtyFields().length) {
      registerView.stale = true;
      for (const field of registerView.fields.values()) field.apply.disabled = true;
      registerMessage('Calculator configuration changed. Pending text is retained, but cannot be applied. Discard edits to show current registers.');
      return;
    }
    rebuildRegisterEditor(snapshot);
  }
  registerView.rows = snapshot.rows;
  for (const row of snapshot.rows) {
    const field = registerView.fields.get(row.id);
    field.row = row;
    field.current.textContent = row.value;
    field.decoded.textContent = row.decoded;
    if (!field.dirty && surface.document.activeElement !== field.input) field.input.value = row.value;
  }
  displayRegisterPage();
}
function applyRegisterField(field) {
  if (field.input.readOnly) return false;
  if (field.row.separateApply && registerDirtyFields().some(other => other !== field)) {
    registerMessage('HEPAX relocation must be applied separately. Apply or discard the other pending edits first.');
    return false;
  }
  if (registerView.stale) { registerMessage('Stale register identity; discard pending edits to refresh.'); return false; }
  const ok = cStr(registerView.generation, generation => cStr(field.input.value,
    value => cCall('register_write', generation, field.row.id, value)));
  if (!ok) { registerMessage('Write rejected: stale identity, read-only register, or invalid hexadecimal/range. Pending text retained.'); return false; }
  field.dirty = false; field.element.classList.remove('register-dirty');
  registerMessage('Register written. Run/Pause unchanged.');
  refreshRegisterEditor();
  return true;
}
function discardRegisterEdits() {
  if (registerDraftOwner) {
    registerDraftOwner = '';
    rebuildRegisterEditor(registerSnapshot());
  }
  for (const field of registerView.fields.values()) {
    field.dirty = false;
    field.element.classList.remove('register-dirty');
    field.input.value = field.row.value;
  }
  refreshRegisterEditor();
  registerMessage('Pending register edits discarded.');
}
async function resolveRegisterDrafts(action) {
  if (!registerDirtyFields().length) return true;
  if (registerDialogPending) return false;
  registerDialogPending = true;
  const dialog = $('register-draft-dialog');
  $('register-draft-message').textContent = 'Apply or discard pending register edits before ' + action + '.';
  $('register-draft-apply').disabled = registerView.stale;
  return new Promise(resolve => {
    const finish = ok => { dialog.close(); registerDialogPending = false; resolve(ok); };
    $('register-draft-apply').onclick = () => {
      const pending = registerDirtyFields();
      if (pending.length > 1 && pending.some(field => field.row.separateApply)) {
        registerMessage('HEPAX relocation must be applied separately; no pending edits were written. Cancel and apply or discard the other edits first.');
        return;
      }
      for (const field of pending) {
        const valid = cStr(registerView.generation, generation => cStr(field.input.value,
          value => cCall('register_validate', generation, field.row.id, value)));
        if (!valid) {
          registerMessage('Pending edits not applied: invalid or stale ' + field.row.label + '.');
          return;
        }
      }
      for (const field of pending) if (!applyRegisterField(field)) return;
      finish(true);
    };
    $('register-draft-discard').onclick = () => { discardRegisterEdits(); finish(true); };
    $('register-draft-cancel').onclick = () => finish(false);
    dialog.oncancel = event => { event.preventDefault(); finish(false); };
    dialog.showModal();
  });
}
$('register-format').onchange = () => {
  $('inspect-format').selectedIndex = $('register-format').selectedIndex;
  refreshRegisterEditor();
};
$('register-all').onchange = () => selectRegisterPage(0);
$('register-filter').oninput = filterRegisterRows;
$('register-discard').onclick = discardRegisterEdits;
$('register-copy').onclick = async () => {
  const snapshot = registerSnapshot();
  const report = snapshot.rows.map(row => (row.gap ? '\n' : '') + row.label + ' = ' + row.value +
    (row.decoded ? '  ' + row.decoded : '')).join('\n');
  $('register-copy-text').textContent = report;
  try { await surface.navigator.clipboard.writeText(report); registerMessage('All register values copied as plaintext.'); }
  catch (_) {
    $('register-copy-text').closest('details').open = true;
    registerMessage('Clipboard unavailable; select the full plaintext report below to copy.');
  }
};

function resetDebuggerView() {
  if (frozenPanels.has('debugger')) return;
  $('disassembly').textContent = '';
  $('registers').textContent = '';
  $('bp-list').textContent = 'No breakpoints.';
  $('memory').textContent = '';
  $('mem-out').textContent = '';
  $('files-out').textContent = '';
  /* the HP-75's memory is bytes, found by address or by name */
  const bytes = +text('debug_view',0,9,0,-1,1).split('\t')[4] > 16;
  $('inspect-address-label').textContent = bytes ? 'Address (hex or name)' : 'Address (hex)';
  $('inspect-format').disabled = bytes;
  $('inspect-watch').hidden = $('inspect-unwatch').hidden = !bytes;
  fillDialects();
  refreshDebugger();
}

function fillDialects() {
  const select = $('dialect');
  select.innerHTML = '';
  const count = cCall('dialect_count');
  const active = cCall('dialect_get');
  for (let d = 0; d < count; d++) {
    const option = document.createElement('option');
    option.value = String(d);
    option.textContent = text('dialect_description', d);
    option.disabled = !cCall('dialect_supported', d);
    option.selected = d === active;
    select.appendChild(option);
  }
}

/* Raw memory and the HP-41 memory tools close
 * the Debugger tab (the Memory tab that held them is retired), so the raw
 * memory refreshes while that tab is on show, live or not, as it did. */
viewInterval(() => {
  if (!currentModel || !$('tab-debugger').classList.contains('active'))
    return;
  if ($('dbg-live').checked || !cCall('running'))
    refreshDebugger();
  $('memory').textContent = text('memory_debug');
}, 500);

/* ---- Memory tools (the Debugger tab's last section) ------------------- */

function memOut(message) {
  $('mem-out').textContent = message;
}

/* ---- Printer paper --------------------------------------------------- */

const paperCanvas = $('paper');
const paperHolder = $('paper-holder');
const paperRoll = $('paper-roll');
const paperFrame = $('paper-frame');
const paperShadow = $('paper-shadow');
const paperHandle = $('paper-resize');
const paperSizeKey = 'paper-view-size';
const paperDefaultSize = [336, 480];
let lastPaperKey = "";
let paperSourceKey = '';
let paperSource = 0;
let paperLayout = { width: 0, height: 0, cssWidth: 0, cssHeight: 0, rows: 0, columns: 0, font: false };
let paperFrameRequest = 0;
let paperBand = { key: '', top: 0, bottom: 0 };

function setPaperSize(width, height) {
  const size = [Math.max(168, Math.min(1600, Math.round(width))),
    Math.max(160, Math.min(1200, Math.round(height)))];
  $('side-pane').style.setProperty('--paper-width', size[0] + 'px');
  paperFrame.style.setProperty('--paper-height', size[1] + 'px');
  paperHandle.setAttribute('aria-valuenow', String(size[0]));
  paperHandle.setAttribute('aria-valuetext', size[0] + ' by ' + size[1] + ' pixels');
  return size;
}

const savedPaperSize = readPreference(paperSizeKey)?.split(',').map(Number);
let paperSize = setPaperSize(...(savedPaperSize?.length === 2 && savedPaperSize.every(Number.isFinite)
  ? savedPaperSize : paperDefaultSize));

function renderPaperBand() {
  const { width, height, cssWidth, cssHeight, rows, columns, font } = paperLayout;
  const ratio = width / cssWidth;
  const pitch = width / columns;
  // Keep a whole text cell outside each viewport edge for font density matching.
  const margin = Math.ceil(10 * pitch);
  const scroll = Math.round(paperHolder.scrollTop * ratio);
  let top = Math.max(0, scroll - margin);
  let bottom = Math.min(height, scroll + Math.ceil(cssHeight * ratio) + margin);
  const key = [paperSourceKey, width, ratio, bluePrintColor].join('/');
  if (bottom <= top || (key === paperBand.key && paperBand.top <= top && paperBand.bottom >= bottom))
    return;
  top = Math.max(0, top - 128);
  bottom = Math.min(height, bottom + 128);
  const bandHeight = bottom - top;
  const context = paperCanvas.getContext('2d');
  const image = context.createImageData(width, bandHeight);
  const output = M._malloc(image.data.length);
  if (!output) return;
  try {
    if (!cCall('paper_scale', paperSource, rows, output, width, top, bandHeight)) return;
    image.data.set(M.HEAPU8.subarray(output, output + image.data.length));
  } finally {
    M._free(output);
  }
  if (bluePrintColor) {
    const pixels = new Uint32Array(image.data.buffer);
    for (let i = 0; i < pixels.length; i++)
      pixels[i] = paperBluePixel(255 - (pixels[i] & 255));
  }
  paperCanvas.width = width;
  paperCanvas.height = bandHeight;
  paperCanvas.style.width = cssWidth + 'px';
  paperCanvas.style.height = bandHeight / ratio + 'px';
  paperCanvas.style.top = top / ratio + 'px';
  context.putImageData(image, 0, 0);
  if (font) {
    const layer = paperFontLayer(width, bandHeight, pitch, pitch, rows, 0xff, top / pitch);
    if (layer) context.drawImage(layer, 0, 0);
  }
  paperBand = { key, top, bottom };
}

function schedulePaperDraw() {
  if (paperFrameRequest) return;
  paperFrameRequest = surface.requestAnimationFrame(() => {
    paperFrameRequest = 0;
    drawPaper();
  });
}

function drawPaper() {
  if (!M) return;
  const available = !!currentModel && !!cCall('has_printer');
  paperFrame.classList.toggle('empty', !available);
  const cssWidth = paperHolder.clientWidth;
  const cssHeight = paperHolder.clientHeight;
  if (!available || !cssWidth || !cssHeight) return;
  const lines = cCall('paper_lines');
  const columns = cCall('paper_width');
  const rows = (lines + 1) * 10;
  const font = !!(paperFontOn() && paperFontFace);
  const sourceKey = [cCall('core_generation'), cCall('paper_revision'), lines, font].join('/');
  if (sourceKey !== paperSourceKey) {
    const source = M._malloc(rows * columns * 4);
    if (!source) return;
    if (paperSource) M._free(paperSource);
    paperSource = source;
    /* Either call may grow the memory, which detaches views: make those after. */
    const dots = cCall('paper_data'), cells = font ? paperText() : null;
    const pixels = new Uint32Array(M.HEAPU8.buffer, source, rows * columns);
    pixels.fill(0xffffffff);
    const data = new Uint8Array(M.HEAPU8.buffer, dots, lines * columns);
    for (let line = 0; line < lines; line++)
      for (let y = 2; y < 10; y++)
        for (let x = 0; x < columns; x++)
          if (data[line * columns + x] & (1 << (y - 2)))
            pixels[((line + 1) * 10 + y) * columns + x] = 0xff000000;
    if (font) paperWithoutFontCells(pixels, columns, rows, cells, 0xffffffff);
    paperSourceKey = sourceKey;
  }
  const oldCssWidth = paperLayout.cssWidth;
  const oldCssHeight = paperLayout.cssHeight;
  const oldScroll = paperHolder.scrollTop;
  const oldRollHeight = oldCssWidth ? paperLayout.height * oldCssWidth / paperLayout.width : 0;
  const follow = oldRollHeight - oldCssHeight - oldScroll < 12;
  const width = Math.min(8192, Math.round(cssWidth * (surface.devicePixelRatio || 1)));
  const ratio = width / cssWidth;
  const height = Math.round(rows * width / columns);
  paperLayout = { width, height, cssWidth, cssHeight, rows, columns, font };
  const rollHeight = height / ratio + 'px';
  if (paperRoll.style.height !== rollHeight || oldCssHeight !== cssHeight) {
    paperRoll.style.height = rollHeight;
    paperHolder.scrollTop = follow ? paperHolder.scrollHeight :
      oldCssWidth ? oldScroll * cssWidth / oldCssWidth : oldScroll;
  }
  paperShadow.style.width = cssWidth + 'px';
  paperShadow.style.height = Math.min(height / ratio, cssHeight) + 'px';
  renderPaperBand();
}

observeSize(schedulePaperDraw, paperHolder);
paperHolder.addEventListener('scroll', schedulePaperDraw, { passive: true });
onResize(schedulePaperDraw);
let paperDrag = null;
paperHandle.addEventListener('pointerdown', event => {
  if (event.button !== 0) return;
  const frame = paperFrame.getBoundingClientRect();
  paperDrag = { id: event.pointerId, x: event.clientX, y: event.clientY,
    width: frame.width, height: frame.height };
  paperHandle.setPointerCapture(event.pointerId);
  event.preventDefault();
});
paperHandle.addEventListener('pointermove', event => {
  if (!paperDrag || event.pointerId !== paperDrag.id) return;
  paperSize = setPaperSize(paperDrag.width + event.clientX - paperDrag.x,
    paperDrag.height + event.clientY - paperDrag.y);
  layoutPanels();
});
function endPaperDrag(event) {
  if (!paperDrag || event.pointerId !== paperDrag.id) return;
  writePreference(paperSizeKey, paperSize.join(','));
  paperDrag = null;
}
paperHandle.addEventListener('lostpointercapture', endPaperDrag);
paperHandle.addEventListener('keydown', event => {
  const step = { ArrowRight: [16, 0], ArrowLeft: [-16, 0],
    ArrowUp: [0, 16], ArrowDown: [0, -16] }[event.key];
  if (!step && event.key !== 'Home') return;
  event.preventDefault();
  event.stopPropagation();
  if (step) paperSize = setPaperSize(paperSize[0] + step[0], paperSize[1] + step[1]);
  else paperSize = setPaperSize(...paperDefaultSize);
  layoutPanels();
  writePreference(paperSizeKey, paperSize.join(','));
});

/* ---- Capability-driven panels ---------------------------------------- */

/* The HP-41 modules prepare_models.py staged (models.json "modules"); assets
 * prepared before the list existed carry these three. */
let BUNDLED_MODULES = ['82143a.mod', 'HPIL.MOD', 'IR-PRINT.MOD'];
/* The module list and the HP-41 Modules browser (below, at fillModuleSelect). */
const MODULE_RECENTS_KEY = 'nonpareil.hp41ModuleRecents';
const MODULE_BROWSE = '@browse', MODULE_IN_PORT = '@in-port';
const MODULE_SPLIT_KEY = 'nonpareil.hp41ModuleBrowserSplit';
/** @typedef {{file: string, hp: boolean, available: boolean, name: string, author: string, date: string,
 *   description: string, manual: string, manual_url: string}} ModuleInfo */
/** @type {ModuleInfo[] | null} */
let moduleCatalog = null;
let moduleBrowserRow = -1, moduleBrowserPort = 1;
/** The module picked in the browser, for its port, until it is loaded. @type {{port: number, file: string, generation: number} | null} */
let moduleBrowserPick = null;

function wandPanel(host, catalog, scan) {
  host.classList.add('wand');
  const entry = document.createElement('input');
  entry.id = 'wand-entry';
  entry.type = 'search';
  const label = document.createElement('label');
  label.htmlFor = entry.id;
  label.textContent = 'Search, or type your own data';
  entry.maxLength = 128;
  const actions = document.createElement('div');
  actions.className = 'wand-actions';
  const hint = document.createElement('div');
  hint.textContent = 'Choose a key or function below to scan it.';
  const bar = document.createElement('div');
  bar.setAttribute('role', 'group');
  const prompt = document.createElement('span');
  prompt.id = 'wand-prompt';
  prompt.textContent = 'Scan what you typed as:';
  bar.setAttribute('aria-labelledby', prompt.id);
  actions.append(hint, bar);
  const status = document.createElement('div');
  status.setAttribute('role', 'status');
  const tree = document.createElement('div');
  tree.className = 'wand-tree';
  const heading = document.createElement('div');
  heading.className = 'wand-heading';
  heading.append(status, label);
  host.append(heading, entry, actions, tree);
  let clearTimer = 0;
  function clearStatus() {
    clearTimeout(clearTimer);
    status.textContent = '';
  }
  function action(name, token) {
    const button = document.createElement('button');
    button.type = 'button';
    button.textContent = name;
    button.disabled = token === '!';
    button.onclick = () => {
      clearStatus();
      const error = scan(token, entry.value);
      status.textContent = error || 'Scanned ' + name;
      if (!error) clearTimer = window.setTimeout(clearStatus, 3000);
    };
    return button;
  }
  const number = action('Number', 'number');
  bar.append(prompt, number, action('ALPHA text', 'text'), action('Append to ALPHA', 'append'));
  let previous = null, query = '', expandMatches = false;
  const unfiltered = new Map();
  let scroll = 0;
  function refresh() {
    const rows = catalog(entry.value);
    if (previous === rows && query === entry.value) return;
    const expanded = entry.value ? new Map() : unfiltered;
    if (!query) scroll = tree.scrollTop;
    if (!query || query === entry.value) {
      const saved = query ? expanded : unfiltered;
      saved.clear();
      for (const group of tree.querySelectorAll('details')) saved.set(group.dataset.key, group.open);
    }
    const top = !entry.value ? scroll : query === entry.value ? tree.scrollTop : 0;
    previous = rows;
    query = entry.value;
    actions.classList.toggle('has-input', !!query);
    number.disabled = !query || !withStr(query, q => cCall('wand_number_valid', q));
    tree.replaceChildren();
    if (!rows) { tree.textContent = 'No matches'; return; }
    /** @type {HTMLElement[]} */
    const parents = [tree];
    for (const line of rows.trimEnd().split('\n')) {
      const [level, name, detail, token] = line.split('\t');
      const depth = Number(level);
      let item;
      if (token === '-') {
        const group = document.createElement('details');
        group.dataset.key = level + name;
        group.open = expanded.get(group.dataset.key) ?? (!!query && expandMatches);
        item = document.createElement('summary');
        item.textContent = name;
        item.onclick = clearStatus;
        group.append(item);
        parents[depth].append(group);
        parents[depth + 1] = group;
      } else {
        item = action(name, token);
        parents[depth].append(item);
      }
      if (detail) {
        const info = document.createElement('small');
        info.textContent = detail;
        item.append(info);
      }
    }
    tree.scrollTop = top;
  }
  entry.addEventListener('input', () => {
    clearStatus();
    expandMatches = !!entry.value;
    refresh();
  });
  // The page keeps the draft between visits, but each opening starts collapsed.
  refresh.close = () => {
    clearStatus();
    previous = null;
    query = '';
    expandMatches = false;
    scroll = 0;
    unfiltered.clear();
    tree.replaceChildren();
  };
  return refresh;
}

const refreshWand = wandPanel($('tab-wand'),
  query => withStr(query, q => text('wand_tree', q)),
  (action, data) => withStr(action, a => withStr(data, s => text('wand_send', a, s))));

/* Module configuration, restore and removal all change which panels
 * apply, so every such path re-runs this. */
function refreshCapabilities() {
  configureModelPanels();
  refreshRegisterEditor();
}

function refreshModulePages() {
  const report = text('module_report', 0); // UTF-8 (V41 R9N)
  const pages = $('module-pages');
  if (pages.textContent !== report) pages.textContent = report;
}

function modulePagesVisible() {
  return currentModel && $('hp41-files').style.display !== 'none' &&
    $('tab-modules').classList.contains('active') && !$('side-pane').classList.contains('collapsed');
}

/* The report follows the active banks, which the ROM can change while running. */
viewInterval(() => {
  if (modulePagesVisible()) refreshModulePages();
  if (currentModel && $('tab-wand').classList.contains('active')) refreshWand();
}, 1000);

/* A successful state restore can keep the model, skin and WebAssembly instance.
 * Leave nothing in a live editor that could be applied to its replacement. */
const frozenPanels = new Map();
// Remember what was typed separately from values displayed or already written.
// A value and its destination are reset together. Only typing the
// value creates a draft. An address used for reading is just navigation.
const toolFields = [
  ['Inspect execution and memory', 'inspect-value', 'inspect-address'],
  ['HP-41 Memory Editor RAM', 'mem-value', 'mem-index'],
  ['HP-41 Memory Editor ALPHA', 'mem-alpha'],
  ['Card library', 'card-title'],
  ['Program memory', 'progmem-codes'],
  ['', 'mem-flag', 'mem-xm', 'bp-add-text', 'dbg-count', 'trace-bank', 'trace-first', 'trace-last']
];
const toolInputs = new Set();
for (const [name, value] of toolFields) if (name)
  $(value).addEventListener('input', () => toolInputs.add(value));
function resetToolFields(panel) {
  for (const [, ...ids] of toolFields) for (const id of ids) {
    const field = /** @type {HTMLInputElement} */ ($(id));
    if (!panel.contains(field)) continue;
    toolInputs.delete(id);
    field.value = field.defaultValue;
  }
}
function holdPanel(name, owner) {
  if (frozenPanels.has(name)) return;
  const panel = $('tab-' + name);
  const restore = [];
  const controls = panel.querySelectorAll('button, input, textarea, select');
  for (const field of controls) {
    const property = field.matches('input[type=text], input:not([type]), textarea') ? 'readOnly' : 'disabled';
    const value = field[property];
    restore.push(() => { field[property] = value; });
    field[property] = true;
  }
  const notice = document.createElement('p'), discard = document.createElement('button');
  notice.textContent = 'Unapplied edits for ' + modelName(owner) + '. Copy them before discarding. ';
  discard.textContent = 'Discard edits';
  notice.append(discard);
  panel.prepend(notice);
  frozenPanels.set(name, () => {
    notice.remove();
    for (const reset of restore) reset();
    frozenPanels.delete(name);
  });
  discard.onclick = () => {
    frozenPanels.get(name)();
    if (name === 'stack') {
      stackShape = stackReport = null;
      refreshStack();
    } else if (name === 'debugger') {
      resetToolFields(panel);
      if (!registerDraftOwner) rebuildRegisterEditor(registerSnapshot());
      resetDebuggerView();
    } else {
      toolInputs.delete('progmem-codes');
      $('progmem-codes').value = '';
      configureModelPanels(true);
    }
  };
}

function followCalculator(previous = '') {
  // An LP key sequence has already changed the board. Keep earlier input
  // available for copying without giving it a write path to the new model.
  if (previous) {
    if ([...toolInputs].some(id => $('tab-debugger').contains($(id)))) holdPanel('debugger', previous);
    if (stackHasEdits()) holdPanel('stack', previous);
    if (programHasEdits()) holdPanel('programs', previous);
  } else {
    for (const release of frozenPanels.values()) release();
  }
  for (const id of ['progmem-new-dialog', 'pm-errors-dialog', 'pm-export-dialog', 'module-browser',
                    'card-lettering', 'hp75-load-dialog']) $(id).close();
  hp75FileUse = moduleBrowserPick = null;
  nutRamEditing = false;
  if (!frozenPanels.has('stack')) {
    stackReport = stackShape = null;
    matrixDirty = storageDirty = false;
    matrixSelected = '';
  }
  for (const panel of surface.document.querySelectorAll('.tab'))
    if (!frozenPanels.has(panel.id.slice(4))) resetToolFields(panel);
  if (!frozenPanels.has('programs')) $('pm-text').value = '';
  $('inspect-report').textContent = $('register-copy-text').textContent = '';
  if (previous && registerDirtyFields().length) {
    registerDraftOwner ||= previous;
    registerView.stale = true;
    for (const field of registerView.fields.values()) {
      field.input.readOnly = true;
      field.apply.disabled = true;
    }
    registerMessage('');
  } else {
    registerDraftOwner = '';
    registerMessage('');
    if (!frozenPanels.has('debugger')) rebuildRegisterEditor(registerSnapshot());
  }
  resetDebuggerView();
  configureModelPanels(true);
  if (backTabOnShow()) renderBackTab();
}

function programHasEdits() {
  return frozenPanels.has('programs') || toolInputs.has('progmem-codes') ||
    !!$('progmem-rows').querySelector('[data-dirty]') ||
    ($('progmem-new-dialog').open && !!$('progmem-new-name').value) ||
    (progmemState.ready && editorCommand('unapplied') === 'yes') ||
    pmTextChanged();
}

async function allowToolSwitch(generation, {clearing = false, action = 'changing calculators'} = {}) {
  const drafts = [];
  if (registerDirtyFields().length) drafts.push('Full register editor');
  if (programHasEdits()) drafts.push('Program memory');
  if (stackHasEdits()) drafts.push('Stack and registers');
  if (nutRamEditing) drafts.push('Nut RAM editor');
  for (const [name, value] of toolFields)
    if (name && !drafts.includes(name) && toolInputs.has(value)) drafts.push(name);
  if (drafts.length) {
    // Applying registers just before clearing the calculator would lose them too.
    if (!clearing && drafts.length === 1 && registerDirtyFields().length) {
      if (!await resolveRegisterDrafts(action)) return false;
    } else if (!await confirmAction('Discard edits?', 'Discard unapplied edits in ' + drafts.join(', ') + '?',
        [{id: programHasEdits() ? 'discard-program' : 'discard-memory', label: 'Discard edits', value: true}])) return false;
  }
  return generation === modelGeneration;
}

function stackHasEdits() {
  return storageDirty || matrixDirty || !!$('stack-levels').querySelector('[data-dirty="1"]');
}

function configureModelPanels(replaced = false) {
  if (!M || !currentModel)
    return;
  panelModel = text('active_model');
  const programTab = /** @type {HTMLButtonElement} */ (surface.document.querySelector('[data-tab="program-debugger"]'));
  programTab.hidden = !cCall('debug_program_supported');
  const hasActCard = !!cCall('has_card');
  const hasHp41Card = !!cCall('has_hp41_card');
  const hasPrinter = !!cCall('has_printer');
  const isHp41 = !!cCall('has_module_ports');
  const hasWand = isHp41 && !!cCall('has_wand');
  panelButton('wand').hidden = !hasWand;
  if (!hasWand && putAway.delete('wand')) refreshWand.close();
  if (!hasWand && openPanels.includes('wand')) {
    openPanels = openPanels.filter(name => name !== 'wand');
    savePanels();
  }
  const hasCard = hasActCard || hasHp41Card;
  /* The Back Label tab is offered only while the model has a rear plate to show. */
  const backTab = /** @type {HTMLElement} */ (surface.document.querySelector('[data-tab="back"]'));
  backTab.hidden = !hasBack();
  if (!backTab.hidden && backTab.classList.contains('active'))
    surface.requestAnimationFrame(renderBackTab);
  const cardsTab = /** @type {HTMLElement} */ (surface.document.querySelector('[data-tab="cards"]'));
  cardsTab.style.display = hasCard ? '' : 'none';
  /* Card-reader models open every bundled pac automatically, like Win32
   * and Android, and the library follows the calculator. */
  if (hasCard && bundledLibrariesMissing()) addBundledLibraries();
  else refreshLibrary();
  const printerTab = /** @type {HTMLElement} */ (surface.document.querySelector('[data-tab="printer"]'));
  printerTab.style.display = hasPrinter ? '' : 'none';
  /* The tab sits right after the Back Label tab,
   * and attaching or detaching a printer (an HP-41's module) only adds or
   * removes it. A printer that goes while its tab is the one in use leaves
   * the tab to Files, as a model without a back label does for that tab. */
  /* The HP printer font is offered only while the
     setting is for this model's printer: a built-in one (the 19C, 91, 92,
     95C, 97 and HP-10), where it is the default, and now
     the HP-41's thermal 82143A, where it is an option off by default with a
     preference of its own (npw_paper_font_optional). The 82240A/B, which
     have no on-screen tape, leave the row out. The box shows the open
     printer's own choice. */
  paperFontOptional = cCall('paper_font_optional') === 1;
  $('paper-font-row').style.display = cCall('has_paper_text') ? '' : 'none';
  $('paper-font').checked = paperFontOn();
  syncCorePaperFont();
  if (paperFontOn())
    loadPaperFont().then(paperFontArrived);
  $('hp41-files').style.display = isHp41 ? '' : 'none';
  refreshHp75Modules();
  showModulePorts(isHp41 ? latin1('module_names') : '');
  if (isHp41) refreshModulePages();
  else $('module-pages').textContent = '';
  for (const id of ['hp41-transfer', 'hp41-new']) $(id).hidden = !isHp41;
  const isHp75 = cCall('hp75_pod') !== -1;
  /** @type {HTMLElement} */ (surface.document.querySelector('[data-tab="modules"]')).hidden = !isHp41 && !isHp75;
  /** @type {HTMLElement} */ (surface.document.querySelector('[data-tab="library"]')).hidden = !cCall('program_library_supported');
  $('hp75-key-hints-label').hidden = !isHp75;
  $('hp41-data-tracks').hidden = !hasHp41Card;
  $('act-card-controls').hidden = !hasActCard;
  /* Programmable models without cards or modules. */
  /* The Programs tab, the friendly program-memory
   * viewer/editor (native/program_memory.h), on the loader's models. */
  const programsTab = /** @type {HTMLElement} */ (surface.document.querySelector('[data-tab="programs"]'));
  const catalog = text("progmem_catalog_model");
  programsTab.hidden = !frozenPanels.has('programs') && !cCall('progmem_supported') && !catalog;
  if (!frozenPanels.has('programs') && (replaced || !programHasEdits())) {
    programReset(catalog);
    if ((programsTab.classList.contains('active') || putAway.has('programs')) && !programsTab.hidden) progmemReload();
  }
  /* The Program Library also offers the HP-41 RAW programs (native/program_library.h). */
  $('program-library-panel').hidden = !cCall('program_library_supported');
  $('program-hp65').hidden = currentModel !== '65';
  if (!$('program-library-panel').hidden) {
    $('program-all-models').checked = currentModel === '65' ? showAllProgramsOn65 : showAllPrograms;
    refreshProgramLibrary();
  }
  $('program-library-out').textContent = '';
  /* The Nut RAM Editor, on the 41 series and the Voyagers. */
  const nutRamTab = /** @type {HTMLElement} */ (surface.document.querySelector('[data-tab="nut-ram"]'));
  nutRamTab.hidden = !cCall('nut_ram_supported');
  nutRamText = '';
  nutRamOpen.clear();
  $('nut-ram-tree').replaceChildren();
  if (nutRamTab.classList.contains('active') && !nutRamTab.hidden) refreshNutRam();
  /* The HP-41 memory tools apply only to a 41. */
  $('hp41-memory-tools').hidden = !isHp41;
  /* The 82143A mode is the HP-41's 82143A printer's own
     physical switch: offered with that printer, hidden on every other
     printing calculator. */
  refreshHp75Screen();
  const printerMode = cCall('printer_mode', -1);
  $('printer-mode-row').style.display = printerMode < 0 ? 'none' : '';
  $('printer-mode').disabled = printerMode < 0;
  if (printerMode >= 0) $('printer-mode').value = String(printerMode);
  const ports = $('module-port');
  ports.innerHTML = '';
  for (let port = 1; port <= 4; port++) {
    const option = document.createElement('option');
    option.value = String(port);
    option.textContent = 'Port ' + port;
    ports.appendChild(option);
  }
  /* Load goes into the chosen port: start at the first empty one. */
  const free = modulePorts().indexOf(null);
  if (free >= 0) ports.value = String(free + 1);
  fillModuleSelect();
  lastPaperKey = "";
  drawPaper();
  /* Close unavailable panels for good, including in the saved layout.
   * Do not evict a neighbor because a new back label has a different default width. */
  const shown = shownPanels();
  if (shown.length !== openPanels.length) {
    openPanels = shown;
    savePanels();
  }
  layoutPanels();
  for (const name of shownPanels()) refreshPanel(name);
}

/* 0.16: every model opens on its adaptive face (models.json
 * default_skin) unless the user chose another skin for it. The skin menu
 * lists the adaptive skin first, then any development bitmap skins or
 * loaded skins. A choice is kept per model under nonpareil.skinChoice.<id>. A
 * chosen skin that no longer ships opens the adaptive face with a one-line
 * notice. Old Nonpareil skins (0.78, 0.79, upstream) load with "Load skin…"
 * in the Appearance dialog:
 * they dress the running calculator (np_select_skin, its own ROM) and are
 * kept in this browser. */
const SKIN_CHOICE = 'nonpareil.skinChoice.';
/* The face a model opens on: models.json default_skin when it names a face
 * that is here, else the model's adaptive face, else its stock skin. */
function defaultSkin(id) {
  const entry = manifestEntry(id);
  if (!entry) return '';

  const named = entry.default_skin;
  if (typeof named === 'string' && (named ? knownSkin(entry, named) : stockShipped(entry)))
    return named;
  return entry.adaptive && knownSkin(entry, entry.adaptive.variant) ? entry.adaptive.variant : '';
}
/* The stock bitmap skin is in this deployment (development trees keep it). */
function stockShipped(entry) { return !!entry && entry.stock !== false; }
/* The skin a model opens on: the user's choice, else its default. A choice
 * that is not here any more falls back, with a notice. */
function skinFor(id) {
  const choice = readPreference(SKIN_CHOICE + id);
  if (choice === null) return defaultSkin(id);
  const entry = manifestEntry(id);
  if (choice === '' ? stockShipped(entry) : knownSkin(entry, choice)) return choice;
  removePreference(SKIN_CHOICE + id);
  note('The skin you chose for the ' + modelName(id) + ' no longer ships; it opens on its adaptive face. ' +
       '"Load skin…" in Appearance loads an old Nonpareil skin.');
  return defaultSkin(id);
}
function modelTitle(title) {
  return /^[0-9]/.test(title) ? 'HP-' + title : title;
}
function modelName(id) {
  return modelTitle(/^[0-9]/.test(id) ? id.toUpperCase() : id);
}
function updateModelTitle() {
  $('model-short').textContent = modelName(currentModel);
  surface.document.title = document.title = (modelTitle(text('title')) || modelName(currentModel)) + ' — nonpareil-web';
}

/* The Variant select beside the skin menu. A variant is a
 * face of the same model (models.json appearance_variants); picking one
 * switches the face without touching the machine, like a skin, and the
 * choice is remembered per model. The first entry returns the model to its
 * default appearance. */
const VARIANT_CHOICE = 'nonpareil.variant.';
function variantFor(id) {
  const wanted = readPreference(VARIANT_CHOICE + id);
  return wanted && appearanceVariants(manifestEntry(id)).some((v) => v.variant === wanted) ? wanted : null;
}

/* The emulation speed is remembered per model, like the
 * variant choice: each model keeps its own speed (the page's local storage),
 * and a model with no saved speed runs at the default 1x. Only values the
 * select offers are remembered; anything else is the default. */
const SPEED_CHOICE = 'nonpareil.speed.';
const SPEED_VALUES = ['0.25', '0.5', '1', '2', '4', '8', '16', '0'];
function savedSpeed(id) {
  const wanted = readPreference(SPEED_CHOICE + id);
  return SPEED_VALUES.includes(wanted) ? wanted : '1';
}
/* Point the select at the model's speed and return it (option text form). */
function applySpeedPreference(id) {
  const value = savedSpeed(id);
  $('speed').value = value;
  syncSpeedControl();
  return value;
}
function configureVariantSelector() {
  const select = $('variant-select');
  const family = currentModel ? pacFamily(manifestEntry(currentModel), currentSkin) : [];
  if (family.length) {
    /* A pac face's variants: its base KML's label (else "Default"), then each variant's. */
    select.disabled = select.hidden = false;
    select.replaceChildren(...family.map((v) => {
      const option = new Option(v.pac_base ? v.display_label : v.variant_label || 'Default', v.variant);
      option.selected = v.variant === currentSkin;
      return option;
    }));
    return;
  }
  const variants = currentModel ? appearanceVariants(manifestEntry(currentModel)) : [];
  select.disabled = !variants.length || (currentSkin !== defaultSkin(currentModel) &&
    !variants.some(v => v.variant === currentSkin));
  select.hidden = select.disabled;
  if (!variants.length) {
    const none = document.createElement('option');
    none.textContent = 'variant: one appearance';
    select.replaceChildren(none);
    return;
  }
  /* The default face's short name ("Gold", "Default"; 150), not the model's number. */
  const entry = manifestEntry(currentModel);
  const standardLabel = (entry && entry.adaptive && entry.adaptive.display_label) || 'standard';
  const active = variants.some((v) => v.variant === currentSkin) ? currentSkin : '';
  const options = [['', standardLabel]]
    .concat(variants.map((v) => [v.variant, v.display_label || v.variant]));
  select.replaceChildren(...options.map(([value, label]) => {
    const option = new Option(label, value);
    option.selected = value === active;
    return option;
  }));
}
async function selectVariant() {
  const model = currentModel;
  if (!model) return;
  const value = $('variant-select').value;
  const retry = () => { $('variant-select').value = value; selectVariant(); };
  if (pacFamily(manifestEntry(model), currentSkin).length) {
    try {
      if (currentSkin === value || await openModel(model, value, {retry})) writePreference(SKIN_CHOICE + model, value);
    } catch (error) {
      note('Variant switch failed: ' + error.message);
    } finally {
      if (currentModel === model) { configureVariantSelector(); configureSkinSelector(); }
    }
    return;
  }
  const target = value || skinFor(model);
  try {
    if (currentSkin !== target && !await openModel(model, target, {retry})) return;
    if (value) writePreference(VARIANT_CHOICE + model, value);
    else removePreference(VARIANT_CHOICE + model);
  } catch (error) {
    note('Variant switch failed: ' + error.message);
  } finally {
    if (currentModel === model) configureVariantSelector();
  }
}
function configureSkinSelector() {
  const select = $('skin-select');
  select.innerHTML = '';
  if (!currentModel)
    return;
  const entry = manifestEntry(currentModel);
  const variants = appearanceVariants(entry);
  let active = variants.some((v) => v.variant === currentSkin) ? defaultSkin(currentModel) : currentSkin;
  /* A pac variant is chosen under Variant; Skin shows its pac. */
  active = ((entry && entry.variants) || []).find(v => v.variant === active && v.pac_base)?.pac_base || active;
  const skins = [];
  for (const face of adaptiveSkins(entry)) {
    const parts = ['Adaptive'];
    if (face.rotation) parts.push(face.rotation);
    else if (face.files.filter(name => name.endsWith('.face')).length > 1) parts.push('Follows rotation');
    if (variants.length) parts.push((variants.length + 1) + ' Variants');
    skins.push([face.variant, 'Default', parts.join(', ')]);
  }
  /* The bitmap skins this deployment carries, after the adaptive faces. A
   * package without them (tools/adaptive_only.py: "stock": false, no
   * variants) lists none. */
  if (stockShipped(entry)) skins.push(['', 'stock', 'bitmap']);
  for (const variant of (entry && entry.variants) || []) {
    if (variant.pac_base) continue;
    const count = pacFamily(entry, variant.variant).length;
    skins.push([variant.variant, variant.pac ?
      variant.display_label : variant.variant, variant.pac ?
      [variant.adaptive_face ? 'Adaptive' : 'Bitmap', variant.rotation, count && count + ' Variants']
        .filter(Boolean).join(', ') : 'bitmap']);
  }
  for (const [key, loaded] of loadedSkins)
    if (loaded.model === currentModel) skins.push([key, modelTitle(loaded.title), 'loaded']);
  /* Shown whenever there is a choice: a pac's face beside the built-in one. */
  $('skin-control').hidden = skins.length < 2;
  $('skin-name').textContent = (skins.find(([value]) => value === active) || skins[0])?.[1] || '';
  const options = skins.map(([value, name, description]) =>
    new Option(name + ' (' + description + ')', value, false, value === active));
  /* No "Load skin…" here; the dialog has its own button. */
  if (currentSkin.startsWith('loaded:'))
    options.push(new Option('Remove this loaded skin', '__remove__'));
  select.replaceChildren(...options);
}

/* ---- Loaded skins --------------------------------------------- */
const loadedSkins = new Map();   /* 'loaded:<n>' -> {model, title, dir, kml, files} */
const LOADED_SKIN_LIMIT = 32 * 1024 * 1024;
/* Image names a KML uses (as verify_android_assets.kml_references). */
function kmlImageNames(text) {
  const names = new Set();
  const tokens = text.match(/"[^"\n]*"|#[^\n]*|[A-Za-z]+|[^\s]/g) || [];
  for (let i = 0; i < tokens.length; i++) {
    const t = tokens[i].toLowerCase();
    if (t !== 'image' && t !== 'bitmap') continue;
    let j = i + 1;
    while (j < tokens.length && tokens[j].startsWith('#')) j++;
    if (j < tokens.length && /^[a-z]+$/i.test(tokens[j]) && tokens[j].toLowerCase() === 'credit') continue;
    while (j < tokens.length && /^[a-z]+$/i.test(tokens[j])) j++;
    if (j < tokens.length && tokens[j].startsWith('"')) names.add(tokens[j].slice(1, -1));
  }
  return [...names];
}
function removeSkinDirectory(dir) {
  for (const name of M.FS.readdir(dir)) {
    if (name === '.' || name === '..') continue;
    const path = dir + '/' + name;
    if (M.FS.isDir(M.FS.stat(path).mode)) removeSkinDirectory(path);
    else M.FS.unlink(path);
  }
  M.FS.rmdir(dir);
}
function stageLoadedSkin(key, skin) {
  const dir = '/loaded-skins/' + key.slice(7);
  M.FS.mkdirTree(dir);
  for (const file of skin.files) {
    const path = dir + '/' + file.name;
    M.FS.mkdirTree(path.substring(0, path.lastIndexOf('/')));
    M.FS.writeFile(path, file.data);
  }
  loadedSkins.set(key, {...skin, dir, kml: dir + '/' + skin.kmlName});
}
async function switchLoadedSkin(id, key) {
  const skin = loadedSkins.get(key);
  if (!skin || skin.model !== id) return note('That loaded skin is not here any more.');
  const ok = cStr(skin.kml, p => cCall('select_skin', p));
  if (!ok) {
    note('Skin not loaded: ' + (text('select_skin_error') || 'the calculator refused it') + ' (previous skin kept).');
    configureSkinSelector();
    return;
  }
  releaseInputs();
  currentSkin = key;
  updateModelTitle();
  imageData = null;
  adaptiveSize = null;
  applyCompact();
  applyOrientationLock();
  applyZoom();
  drawFace();
  configureVariantSelector();
  configureSkinSelector();
  updateStatusLine();
  surface.requestAnimationFrame(renderBackTab);
  note('Skin: ' + modelTitle(skin.title) + ' (loaded).');
}
/* A ZIP, or several files at once (a KML and its images). The KML for the
 * current calculator is taken; each image it names is found beside it, in a
 * parent folder of the ZIP (the upstream nui/ layout), or by name anywhere. */
async function loadSkinFiles(files) {
  let entries = [];
  for (const file of files) {
    if (/\.zip$/i.test(file.name)) entries.push(...await zipExtract(file.data));
    else entries.push({name: file.name, data: file.data});
  }
  const kmls = entries.filter(e => /\.kml$/i.test(e.name));
  const modelOf = e => {
    const tokens = (new TextDecoder('latin1').decode(e.data).match(/"[^"\n]*"|#[^\n]*|\w+|[^\s]/g) || [])
      .filter(token => !token.startsWith('#'));
    const i = tokens.findIndex(token => token.toLowerCase() === 'model');
    if (i >= 0 && tokens[i + 1]?.startsWith('"')) return tokens[i + 1].slice(1, -1);
    return null;
  };
  const kml = kmls.find(e => modelOf(e) === currentModel);
  if (!kml) {
    const models = [...new Set(kmls.map(modelOf).filter(Boolean))];
    return note(kmls.length ? 'This skin is for the ' + models.map(modelName).join(', ') +
      ', not the HP-' + currentModel.toUpperCase() + ': open that calculator first.'
      : 'No KML skin file in what was chosen.');
  }
  const text = new TextDecoder('latin1').decode(kml.data);
  const base = kml.name.includes('/') ? kml.name.slice(0, kml.name.lastIndexOf('/') + 1) : '';
  const byPath = new Map(entries.map(e => [e.name, e]));
  const found = [], missing = [];
  for (const name of kmlImageNames(text)) {
    let hit = null;
    for (let dir = base; ; ) {
      if (byPath.has(dir + name)) { hit = byPath.get(dir + name); break; }
      if (!dir) break;
      dir = dir.slice(0, -1).includes('/') ? dir.slice(0, dir.slice(0, -1).lastIndexOf('/') + 1) : '';
    }
    if (!hit) hit = entries.find(e => e.name.split('/').pop() === name.split('/').pop());
    if (hit) found.push({name, data: hit.data}); else missing.push(name);
  }
  if (missing.length) return note('Skin not loaded: missing ' + missing.join(', ') + '.');
  const kmlName = kml.name.split('/').pop();
  const skin = {model: currentModel, title: (/^\s*title\s+"([^"]+)"/m.exec(text) || [])[1] || kmlName,
                kmlName, files: [{name: kmlName, data: kml.data}, ...found]};
  if (skin.files.reduce((n, f) => n + f.data.length, 0) > LOADED_SKIN_LIMIT)
    return note('Skin not loaded: it is larger than 32 MB.');
  const key = 'loaded:' + Array.from(crypto.getRandomValues(new Uint32Array(4)), n => n.toString(16).padStart(8, '0')).join('');
  stageLoadedSkin(key, skin);
  await switchLoadedSkin(currentModel, key);
  if (currentSkin !== key) {
    removeSkinDirectory(loadedSkins.get(key).dir);
    loadedSkins.delete(key);
    configureSkinSelector();
    return;
  }
  writePreference(SKIN_CHOICE + currentModel, key);
  removePreference(VARIANT_CHOICE + currentModel);
  persistLoadedSkin(key);
}
async function removeLoadedSkin(key) {
  const id = currentModel;
  const skin = loadedSkins.get(key);
  if (!skin || !await openModel(id, defaultSkin(id)) || currentSkin === key) return;
  removeSkinDirectory(skin.dir);
  loadedSkins.delete(key);
  if (readPreference(SKIN_CHOICE + id) === key) removePreference(SKIN_CHOICE + id);
  persistLoadedSkin(key);
  configureSkinSelector();
}
function skinDatabase() {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open('nonpareil-loaded-skins', 1);
    request.onupgradeneeded = () => request.result.createObjectStore('skins');
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
    request.onblocked = () => reject(new Error('Skin storage blocked.'));
  });
}
function persistLoadedSkin(key) {
  const skin = loadedSkins.get(key);
  const change = skin && {key, model: skin.model, title: skin.title, kmlName: skin.kmlName, files: skin.files};
  skinDatabase().then(db => new Promise((resolve, reject) => {
    const tx = db.transaction('skins', 'readwrite');
    const store = tx.objectStore('skins');
    const read = store.get('snapshot');
    read.onsuccess = () => {
      const others = (read.result || []).filter(s => s.key !== key);
      if (change) others.push(change);
      store.put(others, 'snapshot');
    };
    tx.oncomplete = () => { db.close(); resolve(); };
    tx.onerror = tx.onabort = () => { db.close(); reject(tx.error); };
  })).catch(() => note('The loaded skin works in this session; the browser would not store it.'));
}
async function restoreLoadedSkins() {
  try {
    const db = await skinDatabase();
    const snapshot = await new Promise((resolve, reject) => {
      const request = db.transaction('skins').objectStore('skins').get('snapshot');
      request.onsuccess = () => resolve(request.result || []);
      request.onerror = () => reject(request.error);
    });
    db.close();
    for (const skin of snapshot) stageLoadedSkin(skin.key, skin);
  } catch (error) { /* no stored skins */ }
}

/* The firmware select, beside the skin select: shown when the open model has
 * a choice.  A state restored into a model runs the firmware it names. */
function configureFirmwareSelector() {
  const select = $('firmware-select');
  select.innerHTML = '';
  /* The Panamatik checkboxes follow the open calculator's firmware, whatever ran before: a model
   * with one firmware (the 41CX) hides them too. */
  configureSleepToggle();
  configureBeepSetting();
  const count = currentModel ? cCall('firmware_count') : 0;
  select.hidden = count < 2;
  select.disabled = count < 2;
  if (count < 2) return;
  const current = text('firmware_current');
  for (let i = 0; i < count; i++) {
    const option = document.createElement('option');
    option.value = text('firmware_name', i);
    option.textContent = 'firmware: ' + text('firmware_label', i);
    option.selected = option.value === current;
    select.appendChild(option);
  }
  writePreference('nonpareil.firmware.' + currentModel, current);
}
/* Settings, "Clock from the computer", one for the HP-41 and the HP-75: an HP-41 sets its time and
 * date at a cold start or when a Time module is plugged in, an HP-75C at a cold start. On unless
 * cleared. Until it is stored, the two earlier preferences decide: off if either was turned off. */
const HOST_CLOCK_PREFERENCE = 'nonpareil.hostClock';
function setHostClock(on) {
  cCall('hp41_host_clock', on ? 1 : 0);
  cCall('hp75_host_clock', on ? 1 : 0);
  $('host-clock').checked = on;
}
function applyHostClock() {
  let stored = readPreference(HOST_CLOCK_PREFERENCE);
  if (stored === null) {
    const off = ['nonpareil.hp41.hostClock', 'nonpareil.hp75.hostClock'].some(key => readPreference(key) === '0');
    stored = off ? '0' : '1';
    writePreference(HOST_CLOCK_PREFERENCE, stored);
  }
  setHostClock(stored !== '0');
}
/* With a Panamatik firmware the calculator can be kept from
 * sleeping (the firmware's own Sleep mode flag stays off). One setting for
 * every Panamatik calculator, shown while one runs. */
const LP_NO_SLEEP = 'nonpareil.panamatik.no-sleep';
function applySleepPreference() {
  cCall('lp_set_keep_awake', readPreference(LP_NO_SLEEP) !== '0' ? 1 : 0);
}
function configureSleepToggle() {
  const shown = !!currentModel && cCall('lp_present') !== 0;
  $('lp-sleep-toggle').hidden = !shown;
  $('lp-no-sleep').checked = readPreference(LP_NO_SLEEP) !== '0';
  $('lp-guise-toggle').hidden = !shown;
  $('lp-guise').checked = readPreference(LP_GUISE) !== '0';
}
/* Panamatik: the default face shows the keys of the calculator picked on
 * the firmware's menu, from that model's default face (staged the first time it is needed),
 * and its name under the keys. On unless turned off. */
const LP_GUISE = 'nonpareil.panamatik.show-keys';
let guiseStaging = null;
const guiseFailed = new Set();
function applyGuisePreference() {
  cCall('lp_set_guise', readPreference(LP_GUISE) === '0' ? 0 : 1);
}
async function stageGuiseFace(id) {
  const entry = manifestEntry(id);
  if (!entry) throw new Error('no calculator ' + id);
  const folder = id + '-adaptive';
  const dir = '/faceplates/' + folder;
  const source = (splitLayout ? 'faceplates/' : 'calculators/') + folder;
  M.FS.mkdirTree(dir);
  for (const name of skinFiles(entry, id, 'adaptive', '')) {
    if (!/\.(face|ttf)$/.test(name) || M.FS.analyzePath(dir + '/' + name).exists) continue;
    M.FS.writeFile(dir + '/' + name, await fetchCalculatorAsset(source + '/' + encodeURIComponent(name), 'face file'));
  }
}
function guiseTick() {
  cCall('lp_guise_update');          /* a new layout marks the face dirty: render draws it */
  const missing = text('lp_guise_missing');
  if (!missing || guiseStaging || guiseFailed.has(missing))
    return;
  guiseStaging = stageGuiseFace(missing)
    .catch((error) => { guiseFailed.add(missing); note('Panamatik keys unavailable: ' + error.message); })
    .finally(() => { guiseStaging = null; cCall('lp_guise_retry'); });
}
/* A restored state keeps its firmware. A fresh open honors a skin's
 * declared default before consulting the saved model preference. */
function applyFirmwarePreference(id, restored) {
  const wanted = readPreference('nonpareil.firmware.' + id);
  if (restored || cCall('skin_sets_firmware_default') || !wanted ||
      wanted === text('firmware_current'))
    return;
  if (cCall('firmware_count') > 1)
    cStr(wanted, (n) => cCall('firmware_select', n));
}
async function chooseFirmware(name) {
  if (!currentModel || name === text('firmware_current'))
    return;
  const label = $('firmware-select').selectedOptions[0].textContent.replace(/^firmware: /, '');
  const model = currentModel;
  if (!await allowToolSwitch(modelGeneration, {clearing: true})) { configureFirmwareSelector(); return; }
  if (!await confirmAction('Switch to ' + label + '?',
      'This clears the calculator\'s memory (as a battery change) and starts it afresh.',
      [{id: 'confirm-firmware', label: 'Switch', value: true}]) || model !== currentModel) {
    configureFirmwareSelector();
    return;
  }
  if (!cStr(name, (n) => cCall('firmware_select', n))) {
    configureFirmwareSelector();
    note('Firmware switch failed; calculator unchanged.');
    return;
  }
  releaseInputs();
  configureFirmwareSelector();
  ++modelGeneration;
  followCalculator();
  updateStatusLine();
  drawFace();
  note('Firmware: ' + label + '.');
}

/* ---- Boot ------------------------------------------------------------ */

function note(message, container = $('toasts')) {
  const status = $('status');
  if (container !== status.parentElement) container.append(status);
  status.textContent = message;
}

/* The ring turns in the middle of the page from the start until the first complete picture
 * (data-loading), and over the running calculator while the files of another one are on their way.
 * Only the newest load counts: a later choice replaces the one before, whose answer may still come. */
/** @type {object | null} */
let currentLoad = null;
function faceStarting() { return $('face-frame').hasAttribute('data-loading'); }
function endLoading() {
  currentLoad = null;
  if (!faceStarting()) $('face-loading').hidden = true;
}
/** @param {() => Promise<boolean>} work */
async function showLoading(work) {
  const load = currentLoad = {};
  faceRecovered();
  $('face-loading').hidden = false;
  try { return await work(); }
  catch (error) {
    if (load !== currentLoad) return false;
    throw error;
  } finally {
    if (load === currentLoad) endLoading();
  }
}
/* What fetch itself throws says only "Failed to fetch" or "network error". */
function loadProblem(error) { return error instanceof TypeError ? 'The server could not be reached.' : error.message; }
/* A calculator or faceplate did not come. The one that runs goes on; without one, or without a
 * retry, Try again loads the page again. The message at the top (status) would say it twice. */
let failureShown = '';
function loadFailed(status, message, retry) {
  failureShown = status;
  note(status);
  faceFailed(message, retry, !!currentModel);
}

const WEB_BRIDGE_ABI = 0x4e505719; // native/web.c npw_bridge_abi
const RUNTIME_MISMATCH = 'Web runtime files do not match this frontend. Reload the page and deploy nonpareil_js.js and nonpareil_js.wasm from the same complete web archive.';
async function loadWebRuntime() {
  // The package's checksum file binds the generated wrapper and WASM. Verify
  // both BEFORE instantiation or any minified export (including the ABI probe).
  // It also lists every other packaged file, for assetRequest.
  if (typeof Request !== 'function' || typeof new Request(document.baseURI).integrity !== 'string' ||
      !('integrity' in document.createElement('script')))
    throw new Error('This browser cannot verify web runtime integrity. Use a browser supporting Fetch integrity and script SRI.');
  let response;
  if (assetList) {
    const path = 'assets-' + assetList.slice(0, 16) + '.txt';
    const integrity = integrityOf(assetList);
    response = await fetch(path, {cache: 'force-cache', integrity}).catch(() => null);
    if (!response?.ok) response = await fetch(path, {cache: 'reload', integrity}).catch(() => null);
    if (!response?.ok) throw new Error(RUNTIME_MISMATCH + ' Cannot verify ' + path + '.');
  } else {
    response = await fetch(new URL('SHA256SUMS', document.baseURI).href, {cache: 'no-cache'});
  }
  if (!response.ok) throw new Error('Cannot verify web runtime: SHA256SUMS HTTP ' + response.status +
    '. Serve the complete web archive, including SHA256SUMS.');
  const manifest = await response.text();
  const versions = new Map(), duplicated = new Set();
  for (const match of manifest.matchAll(/^([a-f0-9]{64}) [ *](\S(?:.*\S)?)\r?$/gm)) {
    if (versions.has(match[2])) duplicated.add(match[2]);
    versions.set(match[2], match[1]);
  }
  for (const name of duplicated) versions.delete(name);   // ambiguous: asked for by name, revalidated
  const hashes = new Map();
  for (const name of ['nonpareil_js.js', 'nonpareil_js.wasm']) {
    if (duplicated.has(name)) throw new Error('Cannot verify web runtime: duplicate SHA256SUMS entry for ' + name);
    if (!versions.has(name)) throw new Error('Cannot verify web runtime: SHA256SUMS is missing ' + name + '.');
    hashes.set(name, integrityOf(versions.get(name)));
  }
  assetVersions = versions;
  const runtimeURL = name => assetRequest(name).url;

  let compiled;
  try {
    // Fetch integrity works without requiring crypto.subtle or a secure origin.
    // Pass these exact verified bytes to Emscripten, avoiding a second fetch.
    const integrity = hashes.get('nonpareil_js.wasm');
    let wasm = await fetch(runtimeURL('nonpareil_js.wasm'), {cache: 'force-cache', integrity})
      .catch(() => null);
    if (!wasm?.ok)   // a cached copy that is an error or fails integrity: ask the host once more
      wasm = await fetch(runtimeURL('nonpareil_js.wasm'), {cache: 'reload', integrity});
    if (!wasm.ok) throw new Error('HTTP ' + wasm.status);
    // Streaming requires the exact WASM media type. Some hosts serve a generic binary file.
    compiled = typeof WebAssembly.compileStreaming === 'function' &&
      wasm.headers.get('Content-Type')?.toLowerCase() === 'application/wasm'
      ? await WebAssembly.compileStreaming(wasm)
      : await WebAssembly.compile(await wasm.arrayBuffer());
  } catch (error) {
    throw new Error(RUNTIME_MISMATCH + ' Cannot verify nonpareil_js.wasm against SHA256SUMS: ' + error.message);
  }
  window.Nonpareil = undefined;
  await new Promise((resolve, reject) => {
    const script = document.createElement('script');
    script.src = runtimeURL('nonpareil_js.js');
    script.integrity = hashes.get('nonpareil_js.js');
    script.onload = () => { script.remove(); resolve(); };
    script.onerror = () => { script.remove(); reject(new Error(RUNTIME_MISMATCH +
      ' Cannot verify nonpareil_js.js against SHA256SUMS.')); };
    document.head.appendChild(script);
  });
  if (typeof window.Nonpareil !== 'function') throw new Error(RUNTIME_MISMATCH);
  let module, timer, rejectInstantiation;
  const instantiationFailure = new Promise((resolve, reject) => { rejectInstantiation = reject; });
  try {
    const factory = window.Nonpareil({instantiateWasm: (imports, receive) => {
      try {
        const instance = new WebAssembly.Instance(compiled, imports);
        receive(instance, compiled);
        return instance.exports;
      } catch (error) {
        // Also report factories that invoke this callback asynchronously and
        // otherwise leave their own initialization promise unresolved.
        rejectInstantiation(error);
        return {};
      }
    }});
    module = await Promise.race([factory, instantiationFailure, new Promise((resolve, reject) => {
      timer = setTimeout(() => reject(new Error('Runtime initialization timed out.')), 5000);
    })]);
    if (typeof module._npw_bridge_abi !== 'function' || module._npw_bridge_abi() !== WEB_BRIDGE_ABI)
      throw new Error('Frontend bridge version is incompatible.');
  } catch (error) {
    throw new Error(RUNTIME_MISMATCH + ' (' + error.message + ')');
  } finally {
    clearTimeout(timer);
  }
  return module;
}
async function boot() {
  if (location.protocol === 'file:') {
    const path = new URL('faceplate-pacs/classic/manifest.xml', document.baseURI).href;
    const message = 'Opened from disk. The browser blocks local runtime and faceplate requests, including ' +
      path + '. Run python serve.py in the folder containing index.html and open the HTTP address it prints.';
    if (new URLSearchParams(location.search).get('debug') === 'pacs') {
      $('faceplate-pac-info').hidden = false;
      $('faceplate-pac-info').textContent = message;
    }
    throw new Error(message);
  }
  M = await loadWebRuntime();
  M.paperFontCoverage = paperFontCoverage;   /* The printhead paper's font */
  // The runtime has now read the packaged filename of the printer font.
  if (paperFontOn())
    loadPaperFont().then(paperFontArrived);
  cCall('set_paper_blue', Number(bluePrintColor));
  syncCorePaperFont();
  applySleepPreference();
  applyGuisePreference();
  applyHostClock();   /* before the first calculator opens: its cold start sets the clock */
  setupKeyboardHelp();
  ensureStage();
  await loadManifest();
  await restoreCardLibraries();
  const fragment = location.hash;
  const saved = fragment ? null : readPreference('nonpareil.model');
  await restoreLoadedSkins();
  const select = $('model-select');
  select.innerHTML = '';
  const selectableModels = modelFiles;
  for (const model of selectableModels) {
    const option = document.createElement('option');
    option.value = model.id;
    const family = modelFamily(model);
    /* Friendly name from the shared catalog, e.g.
     * "01 Calculator Watch"; older assets without one show the id. */
    option.textContent = (model.title ? modelTitle(model.title) : modelName(model.id)) + (family ? ' (' + family + ')' : '');
    select.appendChild(option);
  }
  const initial = fragment ? bookmarkedModel(fragment, selectableModels) :
    selectableModels.find((model) => model.id === saved)?.id || DEFAULT_MODEL;
  select.value = initial;
  let pointerModelSelection = false, modelSelectionRequest = 0, modelSelectionPending = false;
  select.addEventListener('pointerdown', () => { pointerModelSelection = true; });
  select.addEventListener('keydown', () => { pointerModelSelection = false; });
  function selectModel(requestedModel, returnToFace, fragment = null) {
    const request = ++modelSelectionRequest;
    if (requestedModel === currentModel) {
      if (modelSelectionPending) {
        ++modelGeneration;
        endLoading();
      }
      modelSelectionPending = false;
      select.value = currentModel;
      replaceModelHash(currentModel);
      return;
    }
    modelSelectionPending = true;
    const requestedSkin = variantFor(requestedModel) || skinFor(requestedModel);
    function restoreSelection() {
      select.value = currentModel || '';
      if (currentModel && fragment === location.hash) replaceModelHash(currentModel);
    }
    openModel(requestedModel, requestedSkin).then((opened) => {
      if (request !== modelSelectionRequest) return;
      modelSelectionPending = false;
      if (!opened) restoreSelection();
      // Preserve deliberate keyboard navigation and never steal focus from an
      // editor the user entered while assets were loading.
      if (returnToFace && currentModel === requestedModel &&
          currentSkin === requestedSkin && surface.document.activeElement === select)
        faceCanvas.focus({preventScroll: true});
    }).catch((error) => {
      if (request !== modelSelectionRequest) return;
      modelSelectionPending = false;
      restoreSelection();
      loadFailed('Load failed: ' + error.message, 'The ' + modelName(requestedModel) + ' could not be loaded. ' + loadProblem(error),
                 () => selectModel(requestedModel, returnToFace));
    });
  }
  select.onchange = () => {
    const returnToFace = pointerModelSelection;
    pointerModelSelection = false;
    selectModel(select.value, returnToFace);
  };
  window.addEventListener('hashchange', () => {
    const fragment = location.hash;
    const model = fragment ? bookmarkedModel(fragment, selectableModels) : currentModel || initial;
    selectModel(model, false, fragment);
  });
  $('firmware-select').onchange = () => chooseFirmware($('firmware-select').value);
  $('lp-guise').onchange = () => {
    writePreference(LP_GUISE, $('lp-guise').checked ? '1' : '0');
    applyGuisePreference();
    if (cCall('lp_guise_update') && cCall('render'))
      drawFace();
  };
  $('lp-no-sleep').onchange = () => {
    writePreference(LP_NO_SLEEP, $('lp-no-sleep').checked ? '1' : '0');
    applySleepPreference();
    note($('lp-no-sleep').checked ? 'Panamatik: sleep mode off; the calculator stays on.' :
      'Panamatik: sleep mode on.');
  };
  const browseSkin = () => {
    $('skin-file').value = '';
    $('skin-file').click();
  };
  $('skin-load').onclick = browseSkin;
  $('skin-select').onchange = async () => {
    const model = currentModel, skin = $('skin-select').value;
    if (skin === '__remove__') {
      removeLoadedSkin(currentSkin).catch((error) => note('Skin switch failed: ' + error.message));
      return;
    }
    try {
      const retry = () => { $('skin-select').value = skin; $('skin-select').dispatchEvent(new Event('change')); };
      if (currentSkin === skin || await openModel(model, skin, {retry})) {
        writePreference(SKIN_CHOICE + model, skin);
        removePreference(VARIANT_CHOICE + model);
      }
    } catch (error) {
      note('Skin switch failed: ' + error.message);
    } finally {
      if (currentModel === model) configureSkinSelector();
    }
  };
  $('variant-select').onchange = selectVariant;
  $('skin-file').onchange = async () => {
    const files = [];
    for (const file of $('skin-file').files)
      files.push({name: file.webkitRelativePath || file.name, data: new Uint8Array(await file.arrayBuffer())});
    if (files.length) loadSkinFiles(files).catch((error) => note('Skin not loaded: ' + error.message));
  };
  const savedSkin = variantFor(initial) || skinFor(initial);
  try {
    await openModel(initial, savedSkin);
  } catch (error) {
    note('Load failed: ' + error.message);
    if (savedSkin !== defaultSkin(initial))
      await openModel(initial, defaultSkin(initial)).catch(() => {}); /* fall back to the default face */
    if (!currentModel)
      loadFailed('Load failed: ' + error.message, 'The ' + modelName(initial) + ' could not be loaded. ' + loadProblem(error));
  }
}

/* ---- Control wiring -------------------------------------------------- */

$('pause').onclick = () => {
  if (!currentModel) return;
  const nowPaused = !!cCall('running');
  $('pause').dataset.paused = nowPaused ? '1' : '0';
  $('pause').textContent = nowPaused ? 'Resume' : 'Pause';
  /* Intentional pause time is not a host stall, including hidden tabs. */
  lastFrame = performance.now();
  cCall('pause', nowPaused ? 1 : 0);
  updateStatusLine();
};

/* Confirmation before actions that can wipe calculator memory: a stray click on Reset or
 * New must not lose programs. Cancel has the focus, and Escape cancels.
 * choices: [{id, label, value}]; resolves to the chosen value, or null. */
function confirmAction(title, message, choices, dismissLabel = 'Cancel', focusId = '') {
  const dialog = $('confirm-dialog');
  const owner = modelGeneration;
  $('confirm-title').textContent = title;
  $('confirm-message').textContent = message;
  return new Promise(resolve => {
    /* A button answers at once: the dialog's close event comes in a later
     * task, and the action (reset, module change) must follow the click
     * without that gap. That late event must not answer a question asked in
     * the meantime: it finds the dialog open again, and is not its own.
     * Escape still closes through the close event, as Cancel. */
    const answer = value => {
      if (!dialog.open || dialog.onclose !== closed) return;
      dialog.onclose = null;
      dialog.close();
      resolve(owner === modelGeneration ? value : null);
    };
    const closed = () => { if (!dialog.open) { dialog.onclose = null; resolve(null); } };
    const buttons = choices.map(choice => {
      const button = document.createElement('button');
      button.id = choice.id;
      button.textContent = choice.label;
      button.onclick = () => answer(choice.value);
      return button;
    });
    const cancel = document.createElement('button');
    cancel.id = 'confirm-cancel';
    cancel.textContent = dismissLabel;
    cancel.onclick = () => answer(null);
    $('confirm-buttons').replaceChildren(...buttons, cancel);
    dialog.onclose = closed;
    dialog.showModal();
    (buttons.find(button => button.id === focusId) || cancel).focus();
  });
}

$('reset').onclick = async () => {
  if (!await resolveRegisterDrafts('resetting the calculator')) return;
  if (!currentModel) return;
  const name = modelName(currentModel);
  if (!await confirmAction('Reset the ' + name + '?',
      'This is a power-on reset. Programs and data in calculator memory may be lost. ' +
      'Save the state first (Settings) to keep them.',
      [{id: 'confirm-reset', label: 'Reset', value: true}])) return;
  if (currentModel)
    cCall('reset');
  $('reset-dialog').close();
  activeCard = null;
  restoreInsertedCard();
  showActiveCard();
};

/* New clears the current model's continuous memory and
 * starts it fresh, as emu-web's New does — distinct from Reset, which only
 * presses the back-panel reset button and keeps continuous memory (the
 * Voyagers show "Pr Error" only when memory is actually lost).
 *
 * The saved session file stays in place while the fresh core is staged
 * asynchronously: the fresh open simply does not read it (openModel's
 * fresh option).  Only at the commit point — a native open that succeeded
 * and is still current, with the skin (a loaded skin included) really
 * reattached — is the old file deleted, synchronously.  A failed or
 * superseded open, or a model switched while the dialog was up, leaves
 * the file and the running calculator untouched. */
$('new').onclick = async () => {
  if (!currentModel) return;
  surface.document.body.dataset.newOutcome = 'pending';
  const model = currentModel, skin = currentSkin;
  const name = modelName(model);
  const ok = await confirmAction('Factory reset the ' + name + '?',
    'This clears the calculator\u2019s continuous memory: every program, register and ' +
    'setting on the ' + name + ' is lost. Reset only presses the back-panel reset ' +
    'button; it does not clear continuous memory. Save the state first (Settings) ' +
    'to keep them.',
    [{id: 'confirm-new', label: 'Factory reset', value: true}]);
  if (!ok) {
    surface.document.body.dataset.newOutcome = 'cancelled';
    note('Factory reset cancelled \u2014 memory kept');
    return;
  }
  if (currentModel !== model) {
    /* The dialog outlived a model switch (or the calculator closed). */
    surface.document.body.dataset.newOutcome = 'model-changed';
    note('Factory reset cancelled \u2014 the calculator changed; memory kept');
    return;
  }
  let opened = false;
  try {
    opened = await openModel(model, skin, {fresh: true});
  } catch (error) {
    surface.document.body.dataset.newOutcome = 'failed';
    note('Factory reset failed: ' + error.message + ' (memory kept).');
    return;
  }
  /* Superseded, or the skin did not reattach: another flow owns the page,
   * and the saved session is left untouched. The outcome is recorded for
   * the browser tests: the status line note is transient by design. */
  if (!opened) { surface.document.body.dataset.newOutcome = 'not-current'; return; }
  /* Commit point: delete the old saved session, here and now. */
  try {
    const path = statePath(model);
    if (M.FS.analyzePath(path).exists) M.FS.unlink(path);
  } catch (error) { /* already gone */ }
  dropSession(model);
  surface.document.body.dataset.newOutcome = 'cleared';
  if (openPanels.includes('settings')) closePanel('settings');
  $('reset-dialog').close();
  note('Factory reset: the ' + name + '\u2019s continuous memory is cleared.');
};
function syncSpeedControl() {
  const select = $('speed'), label = select.selectedOptions[0].textContent;
  $('speed-range').value = String(select.selectedIndex);
  $('speed-range').setAttribute('aria-valuetext', label);
  $('speed-value').textContent = label;
}
$('speed-range').addEventListener('input', () => {
  $('speed').value = SPEED_VALUES[Number($('speed-range').value)];
  $('speed').dispatchEvent(new Event('change'));
});
$('speed').onchange = () => {
  syncSpeedControl();
  if (!currentModel)
    return;
  /* The choice is this model's, kept per model. */
  applySelectedSpeed();
  writePreference(SPEED_CHOICE + currentModel, $('speed').value);
};

$('zoom').onchange = () => {
  const value = $('zoom').value;
  if (value === 'fit') {
    fitFace = true;
    writePreference(ZOOM_PREFERENCE, value);
    applyZoom();
    syncZoomSelect();
  } else {
    setFaceScale(parseFloat(value), true);
  }
};


/* The side panels. Each top-bar button opens and closes its panel; several stand side by side
 * while the calculator keeps room, the newest at the right. Which are open, in that order, and a
 * width dragged by hand are remembered. A panel is open when its .tab has the class "active". */
const PANEL_PREFERENCE = 'nonpareil.panel';
const PANEL_TAB_PREFERENCE = 'nonpareil.panel.tab';
const PANELS_PREFERENCE = 'nonpareil.panels';
const PANEL_WIDTH_PREFERENCE = 'nonpareil.panel.width.';
/* default widths in rem */
const PANEL_REM = { stack: 20, 'nut-ram': 30, 'program-debugger': 30, programs: 28, library: 26, cards: 28,
  modules: 28, wand: 27, printer: 23, back: 40, keyboard: 18, debugger: 40, settings: 23 };
const PANEL_MIN_REM = 16;
/** @type {Map<string, HTMLElement>} */
const panels = new Map();
/* The tab's panels while the calculator is in the On top window, and those of them not opened there since. A panel only
 * put away keeps what it shows and what it is doing, as if it were open. One opened in that window goes on in the tab
 * when something typed into it is not used yet. */
let tabPanels = [];
const putAway = new Set(), openedOnTop = new Set();
/* Only panels still open on the current calculator. */
let openPanels = (() => {
  let names = null;
  try { names = JSON.parse(readPreference(PANELS_PREFERENCE)); } catch (error) { /* none saved */ }
  if (!Array.isArray(names))
    names = readPreference(PANEL_PREFERENCE) === 'open' ? [readPreference(PANEL_TAB_PREFERENCE) || 'stack'] : [];
  /* the Files panel is now the foot of Stack and Registers */
  names = names.map(name => (name === 'files' ? 'stack' : name));
  return names.filter((name, i) => Object.prototype.hasOwnProperty.call(PANEL_REM, name) && names.indexOf(name) === i);
})();
function panelButton(name) {
  return /** @type {HTMLElement} */ (surface.document.querySelector('#tabs button[data-tab="' + name + '"]'));
}
function panelApplies(name) {
  const button = panelButton(name);
  return !button.hidden && button.style.display !== 'none';
}
function shownPanels() { return openPanels.filter(panelApplies); }
function narrowWindow() { return surface.matchMedia('(max-width: 719px)').matches; }
function panelsStacked() { return surface === window && narrowWindow(); }
/* In a narrow On top window one panel at a time lies over the calculator, which keeps its size. */
function panelsOver() { return surface !== window && narrowWindow(); }
function remPixels() { return parseFloat(surface.getComputedStyle(surface.document.documentElement).fontSize); }
/* The calculator keeps at least 360 px, and 30% of the window. */
function panelRoom() { return surface.innerWidth - Math.max(360, 0.3 * surface.innerWidth); }
function panelWidth(name) {
  const least = PANEL_MIN_REM * remPixels(), most = Math.max(least, panelRoom());
  const stored = Number(readPreference(PANEL_WIDTH_PREFERENCE + name));
  let width = stored > 0 ? stored : Math.min(PANEL_REM[name] * remPixels(), 0.45 * surface.innerWidth);
  const content = property => parseFloat($('side-pane').style.getPropertyValue(property)) || 0;
  if (name === 'back' && !(stored > 0) && content('--back-fit'))
    width = Math.max(20 * remPixels(), Math.min(width, content('--back-fit') + 36));
  /* a label or a paper the user has sized larger takes its column with it */
  if (name === 'back' && content('--back-width'))
    width = Math.max(width, Math.min(0.8 * surface.innerWidth, content('--back-width') + 36));
  if (name === 'printer' && !(stored > 0))
    width = Math.max(width, Math.min(0.8 * surface.innerWidth, (content('--paper-width') || 336) + 42));
  return Math.round(Math.min(most, Math.max(least, width)));
}
/* A panel with an edit not yet applied is never closed to make room. */
function panelHoldsEdit(name) {
  return frozenPanels.has(name) || (name === 'programs' && (programHasEdits() || pmEditing())) ||
    (name === 'stack' && stackHasEdits()) || (name === 'nut-ram' && nutRamEditing) ||
    registerDirtyFields().some(field => $('tab-' + name).contains(field.input));
}
function panelHoldsText(name) {
  return panelHoldsEdit(name) || [...toolInputs].some(id => $('tab-' + name).contains($(id))) ||
    (name === 'wand' && !!$('tab-wand').querySelector('input').value);
}
function layoutPanels() {
  const shown = shownPanels(), stacked = panelsStacked();
  for (const [name, panel] of panels) {
    const on = shown.includes(name), button = panelButton(name);
    if (name === 'wand' && !on && !panel.hidden && !putAway.has(name)) refreshWand.close();
    panel.hidden = !on;
    /* A long open library must not separate Settings from the keypad.
     * Keep the saved order for when the panels go side by side again. */
    panel.style.order = stacked && name === 'settings' ? '-1' : String(shown.indexOf(name));
    panel.style.width = on && !stacked ? panelWidth(name) + 'px' : '';
    $('tab-' + name).classList.toggle('active', on);
    button.classList.toggle('active', on);
    button.setAttribute('aria-expanded', String(on));
  }
  $('side-pane').classList.toggle('collapsed', !shown.length);
  if (!shown.includes('program-debugger') && currentModel) cCall('debug_hide_program');
  showKeymapLabels();
}
/* Lay the panels out, first closing the oldest ones the window has no room for; `keep` stays. */
function syncPanels(keep) {
  if (panelsOver()) openPanels = shownPanels().slice(-1);
  while (!panelsStacked()) {
    const shown = shownPanels();
    if (shown.length < 2 || shown.reduce((sum, name) => sum + panelWidth(name), 0) <= panelRoom()) break;
    const oldest = shown.find(name => name !== keep && !panelHoldsEdit(name));
    if (!oldest) break;
    openPanels.splice(openPanels.indexOf(oldest), 1);
  }
  layoutPanels();
}
function savePanels() {
  if (surface !== window) return;   // the tab's own panels come back with the calculator
  writePreference(PANELS_PREFERENCE, JSON.stringify(openPanels));
  writePreference(PANEL_PREFERENCE, openPanels.length ? 'open' : 'closed');
  if (openPanels.length) writePreference(PANEL_TAB_PREFERENCE, openPanels[openPanels.length - 1]);
}
/* What only an open panel draws. */
function refreshPanel(name) {
  if (!M || !currentModel) return;
  if (name === 'program-debugger') updateProgramDebugger();
  if (name === 'debugger') updateInternalDebugger();
  if (name === 'stack') refreshStack();
  if (name === 'keyboard') refreshHp75Screen();
  if (name === 'nut-ram') { nutRamText = ''; refreshNutRam(); }
  if (name === 'back') surface.requestAnimationFrame(renderBackTab);
  if (name === 'printer') drawPaper();
  if (name === 'modules' && modulePagesVisible()) refreshModulePages();
  if (name === 'wand') refreshWand();
  if (name === 'programs' && !progmemState.history && !pmEditing() && !programHasEdits()) progmemReload();
  /* An HP-41 sets its memory layout within a second of
   * opening (a 41CV or CX: SIZE 273, 322 bytes for programs), and every SIZE
   * change or import changes what each listed program lacks: read it again
   * whenever the library is shown. */
  if (name === 'library' && !$('program-library-panel').hidden && programBooks.length)
    refreshProgramCapacity();
}
function showPanel(name) {
  if (!openPanels.includes(name) || panelsOver()) openPanels = [...openPanels.filter(other => other !== name), name];
  const kept = putAway.delete(name);
  if (surface !== window) openedOnTop.add(name);
  syncPanels(name);
  savePanels();
  if (!kept || name !== 'programs') refreshPanel(name);   // the listing keeps its place and message
  if (name === 'settings' && panelsStacked()) {
    $('tab-settings').scrollTop = 0;
    $('toolbar').scrollIntoView({block: 'start'});
    return;
  }
  /* after the panel has drawn: a back label or a paper gives it its height only then */
  if (panelsStacked()) surface.requestAnimationFrame(() => surface.requestAnimationFrame(() =>
    panels.get(name).scrollIntoView({ block: 'nearest' })));
}
/* After a click or tap on a toolbar button what is typed goes to the calculator. From the keyboard (detail 0) the focus stays. */
function typeAfterClick(event) {
  if (!event.detail) return false;
  faceCanvas.focus({preventScroll: true});
  return true;
}
function closePanel(name) {
  openedOnTop.delete(name);
  openPanels = openPanels.filter(other => other !== name);
  syncPanels();
  /* The next tap can precede the resize observer. */
  if (name === 'settings' && currentModel && fitFace) applyZoom();
  savePanels();
  faceCanvas.focus({ preventScroll: true });
}
let stackReport = null;
let stackShape = null;
let stackControls = [];
let stackRows = [];
let stackButtons = [];
let stackWritable = '';
let storageSelected = -1;
let storageDirty = false;

/* The Nut RAM Editor, a tree of the calculator's RAM
 * grouped by use (native/nut_ram.h).  Clicking a register edits its bytes:
 * Enter or clicking away saves, Escape cancels.  Runs of empty registers
 * start collapsed; the open state of each branch survives a refresh.
 * Module RAM pages ('M') follow, collapsed, in rows of
 * eight words ('W', address "block:address"), edited the same way. */
let nutRamText = '';
let nutRamEditing = false;
/** @type {Map<string, boolean>} */
const nutRamOpen = new Map();
function nutRamEdit(row, address, bytes) {
  if (nutRamEditing) return;
  const owner = cCall('core_generation');
  nutRamEditing = true;
  const [block, shown] = address.includes(':') ? address.split(':') : ['', address];
  const input = document.createElement('input');
  input.value = bytes;
  input.maxLength = 64;
  input.setAttribute('aria-label', (block ? 'Module RAM ' : 'Register ') + shown);
  const head = /** @type {HTMLElement} */ (row.querySelector('.nut-value'));
  head.replaceChildren(shown + ': ', input);
  let done = false;
  const finish = (/** @type {boolean} */ save) => {
    if (done || owner !== cCall('core_generation')) return;
    done = true;
    let why = '';
    if (save && input.value.trim() !== bytes)
      why = withStr(input.value, v => M.UTF8ToString(block
        ? cCall('nut_ram_set_words', +block, parseInt(shown, 16), v)
        : cCall('nut_ram_set', parseInt(shown, 16), v)));
    nutRamEditing = false;
    nutRamText = '';
    refreshNutRam();
    if (why) note('Not saved: ' + why);
  };
  input.addEventListener('keydown', e => {
    if (e.key === 'Enter') { e.preventDefault(); finish(true); }
    else if (e.key === 'Escape') { e.preventDefault(); finish(false); }
  });
  input.addEventListener('blur', () => finish(true));
  input.focus();
  input.select();
}
function refreshNutRam() {
  if (!currentModel || nutRamEditing || !cCall('nut_ram_supported')) return;
  const data = text('nut_ram_text');
  if (data === nutRamText) return;
  nutRamText = data;
  const tree = $('nut-ram-tree');
  for (const d of tree.querySelectorAll('details'))
    nutRamOpen.set(/** @type {HTMLElement} */ (d).dataset.key || '', /** @type {HTMLDetailsElement} */ (d).open);
  const fragment = document.createDocumentFragment();
  /** @type {(HTMLElement|DocumentFragment)[]} */
  const parents = [fragment];
  let group = '';
  for (const line of data.split('\n')) {
    if (!line) continue;
    const [depthText, kind, address, bytes, ...rest] = line.split('\t');
    const depth = +depthText, label = rest.join('\t');
    const parent = parents[Math.min(depth, parents.length - 1)];
    if (kind === 'G' || kind === 'M' || kind === 'E') {
      const details = document.createElement('details');
      const key = kind !== 'E' ? label : group + '/' + label.replace(/^\d+ /, '');
      if (kind !== 'E') group = label;
      details.dataset.key = key;
      details.className = kind !== 'E' ? 'nut-group' : 'nut-empty';
      details.open = nutRamOpen.get(key) ?? kind === 'G';
      const summary = document.createElement('summary');
      summary.textContent = label;
      details.append(summary);
      parent.append(details);
      parents.length = depth + 1;
      parents.push(details);
    } else {
      const row = document.createElement('div');
      row.className = 'nut-row';
      row.setAttribute('role', 'treeitem');
      row.dataset.address = address;
      const value = document.createElement('span');
      value.className = 'nut-value';
      value.textContent = address.replace(/^\d+:/, '') + ': ' + bytes;
      row.append(value);
      if (label) {
        const tag = document.createElement('span');
        tag.className = 'nut-tag';
        tag.textContent = label;
        row.append(tag);
      }
      row.addEventListener('click', () => nutRamEdit(row, address, bytes));
      parent.append(row);
    }
  }
  const scroll = tree.scrollTop;
  tree.replaceChildren(fragment);
  tree.scrollTop = scroll;
}
viewInterval(() => {
  if ($('tab-nut-ram').classList.contains('active') && !$('side-pane').classList.contains('collapsed'))
    refreshNutRam();
}, 250);

/* What each flag is for (the tooltip) and the Yes/No
 * question asked before changing one with side effects (native/flag_info.h).
 * @returns {Map<number, {tip: string, set: string, clear: string}>} */
function flagTable() {
  const table = new Map();
  for (const line of text('flag_table').split('\n')) {
    if (!line) continue;
    const [flag, , tip, set, clear] = line.split('\t');
    table.set(Number(flag), {tip, set: set.replace(/\r/g, '\n'), clear: clear.replace(/\r/g, '\n')});
  }
  return table;
}
/* Set writes a value the calculator accepts in its
 * current mode, or shows why not; the field then rereads the calculator. */
function stackSet(kind, label, value) {
  const why = withStr(label, l => withStr(value, v => M.UTF8ToString(cCall('register_set', kind.charCodeAt(0), l, v))));
  if (why) note('Not set: ' + why);
  return !why;
}
function stackReread() {
  stackReport = null;
  refreshStack();
}
/* Stack and Registers changes the calculator only in
 * Edit mode (off by default, remembered). Leaving it drops an edit not yet
 * Set. */
let stackEditMode = readPreference('nonpareil.stackEditMode') === '1';
function applyStackEditMode() {
  $('tab-stack').classList.toggle('edit-mode', stackEditMode);
  $('stack-edit-mode').checked = stackEditMode;
}
$('stack-edit-mode').addEventListener('change', () => {
  stackEditMode = $('stack-edit-mode').checked;
  writePreference('nonpareil.stackEditMode', stackEditMode ? '1' : '0');
  if (!stackEditMode) {
    for (const control of stackControls)
      if (control instanceof HTMLInputElement && control.type !== 'checkbox') control.dataset.dirty = '';
    storageDirty = false;
    matrixDirty = false;
  }
  applyStackEditMode();
  stackReread();
});
applyStackEditMode();
function storageShow() {
  const indexes = stackRows.map((row, i) => i).filter(i => stackRows[i][0] === 'R');
  const editor = /** @type {HTMLInputElement} */ ($('storage-edit'));
  const at = storageSelected >= 0 ? indexes[storageSelected] : undefined;
  const row = at === undefined ? null : stackRows[at];
  const writable = stackEditMode && !!row && stackWritable[at] === '1';
  if (!storageDirty) editor.value = row ? row[2] : '';
  editor.disabled = !writable;
  $('storage-set').disabled = !writable;
  for (const element of $('storage-values').children)
    element.classList.toggle('selected', +(/** @type {HTMLElement} */ (element)).dataset.index === storageSelected);
}
$('storage-edit').addEventListener('input', () => { storageDirty = true; });
$('storage-edit').addEventListener('keydown', event => {
  if (event.key === 'Enter') $('storage-set').click();
  if (event.key === 'Escape') { storageDirty = false; storageShow(); }
});
$('storage-set').onclick = () => {
  const row = stackRows.filter(([kind]) => kind === 'R')[storageSelected];
  if (row && stackSet('R', row[1], (/** @type {HTMLInputElement} */ ($('storage-edit'))).value)) {
    storageDirty = false;
    stackReread();
  }
};
$('storage-values').addEventListener('click', event => {
  const index = (/** @type {HTMLElement} */ (event.target)).dataset.index;
  if (index === undefined) return;
  storageSelected = +index;
  storageDirty = false;
  storageShow();
  /* In Edit mode the value is selected in the box, ready to be typed over. */
  const editor = /** @type {HTMLInputElement} */ ($('storage-edit'));
  if (stackEditMode && !editor.disabled) { editor.focus(); editor.select(); }
});
$('stack-copy').onclick = async () => {
  const report = currentModel ? text('register_clipboard') : '';
  if (!report) return;
  try { await surface.navigator.clipboard.writeText(report.replace(/\r\n/g, '\n')); }
  catch (error) { note('Could not copy to the clipboard: ' + error.message); }
};

/* The HP-15C's matrices, one grid each, with one editor
 * for the selected element. */
let matrixSelected = '', matrixDirty = false;
function matrixShow() {
  const at = stackRows.findIndex(([kind, name]) => kind === 'E' && name === matrixSelected);
  const editor = /** @type {HTMLInputElement} */ ($('matrix-edit'));
  const writable = stackEditMode && at >= 0 && stackWritable[at] === '1';
  if (at < 0) matrixDirty = false;
  if (!matrixDirty) editor.value = at < 0 ? '' : stackRows[at][2];
  editor.disabled = !writable;
  $('matrix-name').textContent = at < 0 ? 'Element' : matrixSelected;
  /** @type {HTMLButtonElement} */ ($('matrix-set')).disabled = !writable;
  /** @type {HTMLButtonElement} */ ($('matrix-undo')).disabled = !matrixDirty;
  for (const cell of $('stack-matrices').querySelectorAll('button'))
    cell.classList.toggle('selected', cell.dataset.element === matrixSelected);
}
function matrixRevert() { matrixDirty = false; matrixShow(); }
$('matrix-edit').addEventListener('input', () => {
  matrixDirty = true;
  /** @type {HTMLButtonElement} */ ($('matrix-undo')).disabled = false;
});
$('matrix-edit').addEventListener('keydown', event => {
  if (event.key === 'Enter') $('matrix-set').click();
  if (event.key === 'Escape') matrixRevert();
});
$('matrix-undo').onclick = matrixRevert;
$('matrix-set').onclick = () => {
  if (matrixSelected && stackSet('E', matrixSelected, (/** @type {HTMLInputElement} */ ($('matrix-edit'))).value)) {
    matrixDirty = false;
    stackReread();
  }
};
$('stack-matrices').addEventListener('click', event => {
  const cell = (/** @type {HTMLElement} */ (event.target)).closest('button');
  if (!cell) return;
  matrixSelected = cell.dataset.element || '';
  matrixDirty = false;
  matrixShow();
  const editor = /** @type {HTMLInputElement} */ ($('matrix-edit'));
  if (stackEditMode && !editor.disabled) { editor.focus(); editor.select(); }
});
/* A grid for one M record; its E records fill it row by row. */
function matrixGrid(columns) {
  const block = document.createElement('div'), title = document.createElement('h5');
  title.className = 'matrix-title';
  const scroll = document.createElement('div');
  scroll.className = 'matrix-scroll';
  const table = document.createElement('table');
  const head = table.createTHead().insertRow();
  for (let column = 0; column <= columns; column++) {
    const heading = document.createElement('th');
    if (column) heading.textContent = String(column);
    head.append(heading);
  }
  const body = table.createTBody();
  scroll.append(table);
  block.append(title, scroll);
  $('stack-matrices').append(block);
  let filled = 0;
  return {title, add(name) {
    if (filled % columns === 0) {
      const heading = document.createElement('th');
      heading.textContent = String(filled / columns + 1);
      body.insertRow().append(heading);
    }
    filled++;
    const cell = document.createElement('button');
    cell.type = 'button';
    cell.dataset.element = name;
    cell.title = name;
    body.rows[body.rows.length - 1].insertCell().append(cell);
    return cell;
  }};
}

function refreshStack() {
  if (frozenPanels.has('stack')) return;
  const report = currentModel ? text('register_fields') : '';
  if (report === stackReport) return;
  const rows = report.split('\n').filter(Boolean).map(line => line.split('\t'));
  const shape = rows.map(([kind, name]) => kind + name).join('\n');
  if (stackShape !== null && shape !== stackShape && stackHasEdits()) return;
  stackReport = report;
  stackWritable = currentModel ? text('register_writable') : '';
  if (shape !== stackShape) {
    stackShape = shape;
    const flagInfo = currentModel ? flagTable() : new Map();
    stackControls = [];
    stackButtons = [];
    storageSelected = -1;
    storageDirty = false;
    const levels = $('stack-levels'), flags = $('stack-flags'), storage = $('storage-values');
    levels.replaceChildren();
    flags.replaceChildren();
    storage.replaceChildren();
    $('stack-matrices').replaceChildren();
    let grid = null;
    const matrix = rows.some(([kind, name]) => kind === 'F' && name.length === 2);
    flags.classList.toggle('matrix', matrix);
    if (matrix) {
      for (const label of ['', '0','1','2','3','4','5','6','7','8','9']) {
        const heading = document.createElement('span');
        heading.textContent = label;
        flags.append(heading);
      }
    }
    $('stack-note').hidden = true;
    let registers = 0;
    rows.forEach(([kind, name], i) => {
      const writable = stackWritable[i] === '1';
      let control, button = null;
      if (kind === 'S') {
        const label = document.createElement('label');
        label.textContent = name;
        control = document.createElement('input');
        control.readOnly = !writable;
        /* Undo is always there in Edit mode, enabled while the
           field differs from the calculator. */
        const undo = document.createElement('button');
        undo.textContent = 'Undo';
        undo.disabled = true;
        const set = document.createElement('button');
        set.textContent = 'Set';
        set.disabled = !writable;
        button = set;
        const field = control;
        field.dataset.dirty = '';
        field.addEventListener('input', () => { field.dataset.dirty = '1'; undo.disabled = false; });
        undo.onclick = event => {
          event.preventDefault();
          field.dataset.dirty = '';
          undo.disabled = true;
          stackReread();
        };
        set.onclick = event => {
          event.preventDefault();
          if (stackSet('S', name, field.value)) {
            field.dataset.dirty = '';
            undo.disabled = true;
            stackReread();
          }
        };
        field.addEventListener('keydown', event => {
          if (event.key === 'Enter' && stackEditMode) set.click();
          if (event.key === 'Escape' && !undo.disabled) undo.click();
        });
        if (name === 'Alpha') {
          undo.hidden = set.hidden = true;
        }
        label.append(control, undo, set);
        levels.append(label);
      } else if (kind === 'F') {
        if (matrix && name.endsWith('0')) {
          const heading = document.createElement('span');
          heading.textContent = name;
          flags.append(heading);
        }
        const label = document.createElement('label');
        control = document.createElement('input');
        control.type = 'checkbox';
        control.disabled = !writable;
        control.setAttribute('aria-label', 'Flag ' + name);
        const box = control;
        const info = flagInfo.get(Number(name));
        if (info) label.title = info.tip;
        box.onchange = async () => {
          const set = box.checked;
          const question = info ? (set ? info.set : info.clear) : '';
          if (question) {
            box.checked = !set; /* unchanged until the answer */
            const yes = await confirmAction('Stack and registers', question,
              [{id: 'confirm-yes', label: 'Yes', value: true}], 'No');
            if (!yes) return;
          }
          stackSet('F', name, set ? '1' : '0');
          stackReread();
        };
        label.append(control);
        if (!matrix) label.append(name);
        flags.append(label);
      } else if (kind === 'M') {
        grid = matrixGrid(Number(name));
        control = grid.title;
      } else if (kind === 'E') {
        control = grid.add(name);
      } else if (kind === 'R') {
        const term = document.createElement('dt');
        term.textContent = name;
        control = document.createElement('dd');
        term.dataset.index = control.dataset.index = String(registers++);
        storage.append(term, control);
      } else {
        control = $('stack-note');
        control.hidden = false;
      }
      stackControls.push(control);
      stackButtons.push(button);
    });
    $('stack-flag-section').hidden = !flags.childElementCount;
    $('storage-section').hidden = !storage.childElementCount;
    $('stack-matrix-section').hidden = !$('stack-matrices').childElementCount;
  }
  stackRows = rows;
  rows.forEach(([kind, , value], i) => {
    const control = stackControls[i];
    const writable = stackWritable[i] === '1';
    if (kind === 'F') {
      control.checked = value === '1';
      control.disabled = !writable;
    } else if (kind === 'S') {
      /* The HP-41's X is the display, not a register, during entry. */
      control.readOnly = !writable || !stackEditMode;
      stackButtons[i].disabled = !writable;
      /** @type {HTMLButtonElement} */ (control.nextElementSibling).disabled = !control.dataset.dirty;
      if (!control.dataset.dirty && control.value !== value) control.value = value;
    } else if (control.textContent !== value) control.textContent = value;
  });
  storageShow();
  matrixShow();
}
viewInterval(() => {
  if ($('tab-stack').classList.contains('active') && !$('side-pane').classList.contains('collapsed'))
    refreshStack();
  if ($('appearance-dialog').open && !$('hp75-hpil').hidden)
    for (const n of [1, 2]) refreshHp75Count(n, false);
}, 250);

/* Choosing the Back Label tab draws the back label inside
 * the tab, beside the live calculator (renderBackTab); switching to any
 * other tab just shows that tab — the calculator never left, so there is
 * no way back to need. */
/* the HP-75C's Large Screen: its grids and key hints (doc/native/hp75.md); a
 * restored state brings its own, so the Keyboard tab reads them again */
function refreshHp75Screen() {
  const grid = currentModel ? cCall('hp75_screen_grid', -1) : -1;
  $('hp75-screen-row').hidden = grid < 0;
  if (grid >= 0) {
    $('hp75-screen-grid').value = String(grid);
    $('hp75-screen-font').value = String(cCall('hp75_screen_font', -1));
    $('hp75-key-hints').checked = cCall('hp75_key_hints', -1) === 1;
  }
}

/* The HP-75C's modules (doc/native/hp75.md): its three front ports, the
 * memory slot and the Expansion Pod, which takes port 3. Each change turns
 * the HP-75 off and on again (np_hp75_port_change and the rest). */
function refreshHp75Modules() {
  const pod = currentModel ? cCall('hp75_pod') : -1;
  $('hp75-modules').hidden = pod === -1;
  refreshHp75Hpil();
  if (pod === -1) return;
  const bundled = text('hp75_module_list').split('\n').filter(Boolean).map(line => line.split('\t'));
  for (let port = 1; port <= 3; port++) {
    const select = $('hp75-port-' + port);
    const file = text('hp75_port', port);
    const options = [new Option('Empty', '')];
    for (const [f, name] of bundled) options.push(new Option(name, f));
    if (file && !bundled.some(([f]) => f === file)) options.push(new Option(file.replace(/^.*[\\/]/, ''), file));
    if (port === 3 && pod > 0) options.splice(0, options.length, new Option('Expansion Pod', '@pod'));
    select.replaceChildren(...options);
    select.value = port === 3 && pod > 0 ? '@pod' : file;
    select.disabled = port === 3 && pod > 0;
  }
  $('hp75-ram').value = String(cCall('hp75_ram'));
  $('hp75-pod').value = String(Math.max(pod, 0));
  $('hp75-pod').disabled = pod === -2;
  $('hp75-pod').title = pod === -2 ? 'The Expansion Pod\'s ROM (EXPPOD.BIN) is not on this page.'
    : 'The Expansion Pod (HP 82718A) takes port 3: its ROM and its electronic disc, ":XMEM"';
}
async function hp75ModuleChange(title, loss, apply, done) {
  if (loss && await confirmAction(title, loss, [{id: 'confirm-hp75-module', label: 'Change', value: true}]) !== true) {
    refreshHp75Modules();
    return;
  }
  const why = apply();
  refreshHp75Modules();
  if (why) await confirmAction(title, why, [], 'OK');
  else note(done);
}
for (let port = 1; port <= 3; port++)
  $('hp75-port-' + port).onchange = () => {
    const file = $('hp75-port-' + port).value;
    hp75ModuleChange('HP-75 port ' + port,
      file === 'DIAG75.BIN' ? 'The Diagnostic ROM takes over the calculator and uses its memory for tests. Removing it restores the memory from before the tests.' : '',
      () => withStr(file, f => M.UTF8ToString(cCall('hp75_port_set', port, f))),
      file ? $('hp75-port-' + port).selectedOptions[0].textContent + ' is in port ' + port + '.' : 'Port ' + port + ' is empty.');
  };
$('hp75-ram').onchange = () => {
  const into = $('hp75-ram').value === '1';
  hp75ModuleChange('HP-75 memory module',
    into ? '' : 'Take the 8 KB memory module out? The HP-75 loses its memory, as a real one does: its programs and files are cleared.',
    () => M.UTF8ToString(cCall('hp75_ram_set', into ? 1 : 0)),
    into ? 'The 8 KB memory module is in: 24 KB of memory.' : 'The memory module is out: 16 KB of memory, cleared.');
};
$('hp75-pod').onchange = () => {
  const kb = parseInt($('hp75-pod').value, 10), had = cCall('hp75_pod') > 0;
  hp75ModuleChange('HP-75 Expansion Pod',
    had ? 'Change the Expansion Pod? The files on its electronic disc (":XMEM") are lost. The HP-75\'s own memory is kept.' : '',
    () => M.UTF8ToString(cCall('hp75_pod_set', kb)),
    kb ? 'The Expansion Pod is attached with ' + kb + ' KB: INITIALIZE ":XMEM" prepares its disc.' : 'The Expansion Pod is away: port 3 is empty.');
};

/* Files > HP-75 HP-IL devices: the drives' images (stored in this browser, by
 * name), the printer, DOSLINK (applyHp75Hpil). A change applies at once, to this
 * HP-75 and every one opened after. */
const hp75Media = () => text('hp75_media').split('\n').filter(Boolean);
let hp75FileUse = null;
const hp75Seen = [0, 0];
function refreshHp75Count(n, opening) {
  const i = n - 1, stamp = cCall('hp75_disc_stamp', i);
  if (!opening && (!stamp || hp75Seen[i] === stamp)) return;
  hp75Seen[i] = stamp;
  const name = hp75Hpil.disc[i], bit = n === 1 ? HP75_DISC : HP75_DISC2;
  let about;
  if (hp75RecoveryBlocked) about = 'Disc recovery is pending. Reload to retry.';
  else if (hp75Refused & bit) about = 'In use by another tab: this HP-75 has no HDRIVE' + n + '.';
  else if (!(hp75Hpil.devices & bit)) about = 'Off the loop.';
  else if (!name) about = 'No image: the HP-75 finds no medium.';
  else if (!stamp) about = 'Drive busy';
  else {
    const line = withStr(hp75ImagePath(name), p => text('hp75_check_image', p));
    about = line.startsWith('!') ? line.slice(1) : line;
  }
  $('hp75-about-' + n).textContent = about;
}
async function refreshHp75Hpil() {
  const on = currentModel ? cCall('hp75_pod') !== -1 : false;
  $('hp75-hpil').hidden = !on;
  $('hp75-load').hidden = !on;
  if (!on) return;
  const owner = cCall('core_generation');
  const h = hp75Hpil, images = await hp75StoredImages();
  if (owner !== cCall('core_generation')) return;
  const media = hp75Media();
  for (const n of [1, 2]) {
    const i = n - 1, name = h.disc[i], select = $('hp75-disc-' + n);
    const names = [...new Set([...images, ...(name ? [name] : [])])].sort();
    select.replaceChildren(new Option('No image', ''), ...names.map(f => new Option(f, f)));
    select.value = name;
    $('hp75-ro-' + n).checked = h.readOnly[i];
    if (!$('hp75-medium-' + n).options.length)
      $('hp75-medium-' + n).replaceChildren(...media.map((m, k) =>
        Object.assign(new Option(m.replace(/^\*/, ''), String(k)), { selected: m.startsWith('*') })));
    refreshHp75Count(n, true);
    $('hp75-download-' + n).disabled = !name;
  }
  $('hp75-on-1').checked = (h.devices & HP75_DISC) !== 0;
  $('hp75-on-2').checked = (h.devices & HP75_DISC2) !== 0;
  $('hp75-printer').checked = (h.devices & HP75_PRINTER) !== 0;
  $('hp75-doslink').checked = (h.devices & HP75_DOSLINK) !== 0;
  $('hp75-dos-in-name').textContent = 'Input: ' + (h.dosIn || 'none');
  for (const id of ['hp75-dos-in', 'hp75-dos-in-none', 'hp75-dos-out', 'hp75-dos-clear'])
    $(id).disabled = !(h.devices & HP75_DOSLINK);
  $('hp75-dos-in-none').disabled ||= !h.dosIn;
}
/* Serialize changes while the previous drive is mounting or saving. */
let hp75Changes = Promise.resolve();
function changeHp75Hpil(change, done, emptied) {
  if (hp75RecoveryBlocked) { reportHp75Recovery(); return; }
  hp75Changes = hp75Changes.then(async () => {
    if (await change(hp75Hpil) === false) return;
    saveHp75Hpil();
    await applyHp75Hpil(emptied);
    await refreshHp75Hpil();
    if (done) note(done);
  }).catch(error => note('HP-75 HP-IL: ' + error.message));
  return hp75Changes;
}
/* A failed write can leave the only copy of a disc in this tab. */
function hp75CanReplace(name) {
  const held = hp75Held.get(name);
  if (!held) return true;
  const path = hp75ImagePath(name), stamp = hp75Stamp(path);
  if (stamp === held.stamp || (held.downloaded && stamp && sameHp75Image(held.downloaded, M.FS.readFile(path)))) return true;
  note(name + ' has not been saved. Download the image before changing discs.');
  return false;
}
/* New image and Upload both write before mounting, even on a drive that
 * is off the loop or write protected. Take the same claim as a writer. */
function replaceHp75Disc(i, name, medium, bytes, done, expected = undefined) {
  return changeHp75Hpil(async h => {
    if (h.disc[1 - i] === name) { note(name + ' is in the other drive.'); return false; }
    const mounted = hp75Held.has(name);
    if (!await claimHp75Disc(name)) { note(name + ' is in use by another tab.'); return false; }
    const held = hp75Held.get(name), path = hp75ImagePath(name);
    try {
      held.leaving = false;
      if (held.saving) await held.saving;
      // Verify what the user saw, under the claim. A failed lookup stops the change.
      const current = mounted ? await hp75KeptImage(name) : await hp75StoreGet(name);
      if (!sameHp75Image(current, expected)) {
        note(name + ' changed in the meantime. Choose the image again.');
        return false;
      }
      if (h.disc[i] !== name && !hp75CanReplace(h.disc[i])) return false;
      if (mounted && !hp75CanReplace(name)) return false;
      if (!mounted) held.base = current;
      if (bytes) {
        M.FS.writeFile(path, bytes);
      } else {
        const why = withStr(path, p => text('hp75_new_image', p, medium));
        if (why) { await confirmAction('New HP-75 image', why, [], 'OK'); return false; }
        h.readOnly[i] = false;
      }
      held.stamp = ''; // even a same-size replacement in the same millisecond
      h.disc[i] = name;
      await keepHp75Disc(name);
      return true;
    } finally {
      if (!mounted && held.stamp === null) releaseHp75Disc(name);
    }
  }, done, i);
}
/* The image kept in this browser under that name, with what the HP-75 has written to it. */
async function hp75KeptImage(name) {
  const held = hp75Held.get(name);
  if (!held) return hp75StoreGet(name);
  if (held.unread || held.stamp === null) throw new Error('Could not read ' + name + '.');
  const path = hp75ImagePath(name);
  return hp75Stamp(path) ? M.FS.readFile(path) : undefined;
}
function sameHp75Image(a, b) {
  return a === b || !!(a && b && a.length === b.length && a.every((byte, at) => byte === b[at]));
}
/* A name for an image that the other drive does not use. */
function hp75FreeName(name, drive) {
  const other = hp75Hpil.disc[1 - drive];
  name = name.replace(/[^A-Za-z0-9._-]/g, '_').slice(0, 60) || 'IMAGE.DAT';
  if (name !== other) return name;
  const dot = name.lastIndexOf('.');
  return dot > 0 ? name.slice(0, dot) + '-2' + name.slice(dot) : name + '-2';
}
for (const n of [1, 2]) {
  const i = n - 1;
  $('hp75-disc-' + n).onchange = () => {
    const name = $('hp75-disc-' + n).value;
    if (name && name === hp75Hpil.disc[1 - i]) {
      note(name + ' is in the other drive already.');
      refreshHp75Hpil();
      return;
    }
    changeHp75Hpil(h => {
      if (!hp75CanReplace(h.disc[i])) { $('hp75-disc-' + n).value = h.disc[i]; return false; }
      h.disc[i] = name;
    }, name ? name + ' is in HDRIVE' + n + '.' : 'HDRIVE' + n + ' is empty.');
  };
  $('hp75-ro-' + n).onchange = () => changeHp75Hpil(h => { h.readOnly[i] = $('hp75-ro-' + n).checked; });
  $('hp75-upload-' + n).onclick = () => { hp75FileUse = { drive: i }; $('hp75-file').value = ''; $('hp75-file').click(); };
  $('hp75-new-' + n).onclick = async () => {
    const medium = parseInt($('hp75-medium-' + n).value, 10);
    const images = await hp75StoredImages();
    let k = 1, name;
    do name = 'HDRIVE' + n + (k > 1 ? '-' + k : '') + '.DAT';
    while ((images.includes(name) || hp75Held.has(name) && hp75Stamp(hp75ImagePath(name)) ||
            name === hp75Hpil.disc[1 - i]) && ++k);
    return replaceHp75Disc(i, name, medium, null,
      'HDRIVE' + n + ' has a new ' + $('hp75-medium-' + n).selectedOptions[0].textContent + ' image, ' + name + '.');
  };
  $('hp75-download-' + n).onclick = async () => {
    const name = hp75Hpil.disc[i];
    const saving = keepHp75Disc(name);
    try {
      const held = hp75Held.get(name);
      const path = hp75ImagePath(name);
      const stamp = held && hp75Stamp(path);
      const bytes = stamp ? M.FS.readFile(path) : await hp75StoreGet(name);
      if (!bytes) { note(name + ' is a blank medium: INITIALIZE prepares it.'); return; }
      download(name, bytes);
      await saving;
      // Starting a download does not tell us whether the browser kept the file.
      if (stamp && hp75Held.get(name) === held && stamp !== held.stamp && !$('confirm-dialog').open &&
          await confirmAction('Did you get ' + name + '?',
            'This browser could not save the disc. Check your downloads before changing discs.',
            [{id: 'hp75-downloaded', label: 'I have the file', value: true}]))
        held.downloaded = bytes;
    }
    catch (e) { note('Could not read ' + name + ' for download.'); }
  };
}
for (const n of [1, 2]) {
  const bit = n === 1 ? HP75_DISC : HP75_DISC2;
  $('hp75-on-' + n).onchange = () => changeHp75Hpil(h => { h.devices ^= bit; });
}
$('hp75-printer').onchange = () => changeHp75Hpil(h => { h.devices ^= HP75_PRINTER; });
$('hp75-doslink').onchange = () => changeHp75Hpil(h => { h.devices ^= HP75_DOSLINK; });
$('hp75-dos-in').onclick = () => { hp75FileUse = { dos: true }; $('hp75-file').value = ''; $('hp75-file').click(); };
$('hp75-dos-in-none').onclick = () => changeHp75Hpil(async h => {
  await hp75StoreDelete(HP75_DOS_IN_KEY);
  try { M.FS.unlink(HP75_DOS_IN); } catch (e) { /* none */ }
  h.dosIn = '';
}, 'DOSLINK has no input file.');
$('hp75-dos-out').onclick = () => {
  let bytes;
  try { bytes = M.FS.readFile(HP75_DOS_OUT); } catch (e) { bytes = new Uint8Array(0); }
  if (!bytes.length) { note('The HP-75 has sent nothing to DOSLINK yet.'); return; }
  download('EMU_OUT.DAT', bytes, 'text/plain');
};
$('hp75-dos-clear').onclick = () => { cCall('hp75_doslink_clear'); note('DOSLINK starts its files again.'); };
$('hp75-file').onchange = async () => {
  const file = $('hp75-file').files[0], use = hp75FileUse;
  if (!file || !use) return;
  const bytes = new Uint8Array(await file.arrayBuffer());
  if (use !== hp75FileUse) return;
  if (use.dos) {
    return changeHp75Hpil(async h => {
      await hp75StorePut(HP75_DOS_IN_KEY, {name: file.name, bytes});
      M.FS.writeFile(HP75_DOS_IN, bytes);
      h.dosIn = file.name;
    }, 'DOSLINK reads ' + file.name + '.');
  }
  const n = use.drive + 1, name = hp75FreeName(file.name, use.drive);
  const scratch = HP75_DIR + '/doslink/.upload';
  M.FS.writeFile(scratch, bytes);
  const line = withStr(scratch, p => text('hp75_check_image', p));
  M.FS.unlink(scratch);
  if (line.startsWith('!')) { await confirmAction('HDRIVE' + n, file.name + ': ' + line.slice(1), [], 'OK'); return; }
  const done = name + ' (' + line + ') is in HDRIVE' + n + '.';
  let kept;
  try { kept = await hp75KeptImage(name); }
  catch (error) { note('Could not read ' + name + '. The stored image was not replaced.'); return; }
  if (use !== hp75FileUse) return;
  if (kept) {
    const same = sameHp75Image(kept, bytes);
    if (!same && await hp75DiscElsewhere(name)) { note(name + ' is in use by another tab.'); return; }
    const answer = same ? 'keep' : await confirmAction('HDRIVE' + n, name + ' is already in this browser, and the HP-75 may have written to it. ' +
        'Replace it with the file you chose?', [{ id: 'hp75-replace', label: 'Replace', value: 'replace' }, { id: 'hp75-keep', label: 'Keep it', value: 'keep' }]);
    if (!answer) return;
    if (answer === 'keep') return changeHp75Hpil(h => {
      if (!hp75CanReplace(h.disc[use.drive])) return false;
      h.disc[use.drive] = name;
    }, same ? done : name + ' is in HDRIVE' + n + '.');
  }
  return replaceHp75Disc(use.drive, name, null, bytes, done, kept);
};

function selectTab(button) { showPanel(button.dataset.tab); }
/* Load program, from the Files tab or a file dropped on the
 * HP-75 (native/hp75_load.h). A LIF image lists its files to choose from; a
 * name already in the HP-75 asks Replace?, Keep it by default. */
function hp75LoadChoose(fileName, source, files) {
  const dialog = $('hp75-load-dialog');
  $('hp75-load-about').textContent = fileName + ', ' + source + ': check the files to load into the HP-75\'s memory.';
  const boxes = files.map(f => {
    const box = document.createElement('input');
    box.type = 'checkbox';
    box.checked = f.loadable;
    box.disabled = !f.loadable;
    box.setAttribute('aria-label', f.name);
    return box;
  });
  $('hp75-load-rows').replaceChildren(...files.map((f, i) => {
    const row = document.createElement('tr');
    row.classList.toggle('unloadable', !f.loadable);
    const cells = ['', f.name, f.type, f.loadable || f.bytes ? String(f.bytes) : '', f.date, f.note].map((value, k) => {
      const cell = document.createElement('td');
      if (k === 0) cell.append(boxes[i]); else cell.textContent = value;
      if (k === 3) cell.className = 'number';
      return cell;
    });
    row.append(...cells);
    return row;
  }));
  return new Promise(resolve => {
    const answer = value => { dialog.onclose = null; dialog.close(); resolve(value); };
    $('hp75-load-go').onclick = () => answer(boxes.map(b => b.checked));
    $('hp75-load-cancel').onclick = () => answer(null);
    dialog.onclose = () => { if (dialog.open) return; dialog.onclose = null; resolve(null); };
    dialog.showModal();
    $('hp75-load-go').focus();
  });
}
async function hp75LoadFile(file) {
  if (!currentModel || cCall('hp75_pod') === -1 || !file) return;
  const owner = modelGeneration;
  const bytes = new Uint8Array(await file.arrayBuffer());
  if (owner !== modelGeneration) return;
  // A plain BASIC listing takes its name from the file when it has no name header.
  const listing = withStaged(file.name, bytes, path => withStr(path, p => text('hp75_load_read', p)));
  if (listing.startsWith('!')) { await confirmAction('Load program', file.name + ': ' + listing.slice(1), [], 'OK'); return; }
  const [source, ...lines] = listing.split('\n').filter(Boolean);
  const files = lines.map(line => {
    const [name, type, size, date, loadable, present, why] = line.split('\t');
    return { name, type, bytes: parseInt(size, 10), date, loadable: loadable === '1', present: present === '1', note: why || '' };
  });
  let chosen = files.map(f => f.loadable);
  if (files.length > 1 || files.some(f => !f.loadable)) {
    const picked = await hp75LoadChoose(file.name, source, files);
    if (!picked || owner !== modelGeneration) return;
    chosen = picked;
  }
  for (let i = 0; i < files.length; i++)
    if (chosen[i] && files[i].present)
      chosen[i] = !!await confirmAction('Load program', files[i].name + ' is already in the HP-75\'s memory. Replace it?',
                                        [{ id: 'confirm-replace', label: 'Replace', value: true }], 'Keep it');
  if (!chosen.some(Boolean) || owner !== modelGeneration) return;
  const result = withStr(chosen.map(c => (c ? '1' : '0')).join(''), p => text('hp75_load', p));
  await confirmAction('Load program', result.replace(/^!/, ''), [], 'OK');
}
$('hp75-load-button').onclick = () => { $('hp75-load-file').value = ''; $('hp75-load-file').click(); };
$('hp75-load-file').onchange = () => hp75LoadFile($('hp75-load-file').files[0]);
$('face').addEventListener('dragover', event => {
  if (currentModel && cCall('hp75_pod') !== -1 && event.dataTransfer?.types.includes('Files')) {
    event.preventDefault();
    event.dataTransfer.dropEffect = 'copy';
  }
});
$('face').addEventListener('drop', event => {
  if (!currentModel || cCall('hp75_pod') === -1 || !event.dataTransfer?.files.length) return;
  event.preventDefault();
  hp75LoadFile(event.dataTransfer.files[0]);
});
/* A width dragged or stepped by hand: within 16rem and the room the other panels leave. */
function setPanelWidth(name, width) {
  const least = PANEL_MIN_REM * remPixels();
  const others = shownPanels().filter(other => other !== name).reduce((sum, other) => sum + panelWidth(other), 0);
  const most = Math.max(least, panelRoom() - others);
  writePreference(PANEL_WIDTH_PREFERENCE + name, String(Math.round(Math.min(most, Math.max(least, width)))));
  /* the label fits its column again */
  if (name === 'back') { backSizing = null; $('side-pane').style.removeProperty('--back-width'); }
  layoutPanels();
}
function panelResized(name) { if (name === 'back' || name === 'printer') refreshPanel(name); }
for (const button of /** @type {NodeListOf<HTMLElement>} */ (surface.document.querySelectorAll('#tabs button[data-tab]'))) {
  const name = button.dataset.tab, title = button.title, tab = $('tab-' + name);
  const panel = document.createElement('section');
  panel.className = 'panel';
  panel.dataset.panel = name;
  panel.hidden = true;
  panel.setAttribute('aria-label', title);
  const grip = document.createElement('div');
  grip.className = 'panel-grip';
  grip.tabIndex = 0;
  grip.setAttribute('role', 'separator');
  grip.setAttribute('aria-orientation', 'vertical');
  grip.setAttribute('aria-label', 'Width of ' + title);
  grip.title = 'Drag to resize; arrow keys step; double-click restores the width';
  const bar = document.createElement('div');
  bar.className = 'panel-bar';
  const heading = document.createElement('h2');
  heading.textContent = title;
  const close = document.createElement('button');
  close.type = 'button';
  close.className = 'panel-close';
  close.textContent = 'Close';
  close.onclick = () => closePanel(name);
  bar.append(heading, close);
  panel.append(grip, bar, tab);
  $('side-pane').append(panel);
  panels.set(name, panel);
  button.setAttribute('aria-expanded', 'false');

  let drag = null;
  grip.addEventListener('pointerdown', event => {
    drag = { id: event.pointerId, x: event.clientX, width: panel.getBoundingClientRect().width };
    grip.setPointerCapture(event.pointerId);
    event.preventDefault();
  });
  grip.addEventListener('pointermove', event => {
    if (drag && event.pointerId === drag.id) setPanelWidth(name, drag.width + drag.x - event.clientX);
  });
  const end = event => {
    if (!drag || event.pointerId !== drag.id) return;
    drag = null;
    panelResized(name);
  };
  grip.addEventListener('pointerup', end);
  grip.addEventListener('pointercancel', end);
  const restore = () => {
    removePreference(PANEL_WIDTH_PREFERENCE + name);
    layoutPanels();
    panelResized(name);
  };
  grip.addEventListener('dblclick', restore);
  grip.addEventListener('keydown', event => {
    const step = { ArrowLeft: 16, ArrowRight: -16 }[event.key];
    if (step === undefined && event.key !== 'Home') return;
    event.preventDefault();
    event.stopPropagation(); /* not a calculator key */
    if (step === undefined) restore();
    else { setPanelWidth(name, panel.getBoundingClientRect().width + step); panelResized(name); }
  });
  panel.addEventListener('keydown', event => {
    if (event.key !== 'Escape' || event.defaultPrevented) return;
    if (name !== 'settings' && /** @type {Element} */ (event.target).closest('dialog, input, textarea, select')) return;
    event.preventDefault();
    if (name === 'settings') event.stopPropagation();
    closePanel(name);
  });

  button.addEventListener('click', (/** @type {MouseEvent} */ event) => {
    /* Opening the Internal Debugger leaves the calculator
     * running; Break (F6) or Pause stops it. */
    if (event.isTrusted && shownPanels().includes(name)) {
      closePanel(name);
      if (!event.detail) button.focus();
      return;
    }
    /* a page script's click never opens the first panel */
    if (!event.isTrusted && !openPanels.length) return;
    showPanel(name);
    if (!typeAfterClick(event) && name === 'settings') $('speed-range').focus();
  });
}
onResize(() => syncPanels());

$('dbg-run').onclick = () => {
  lastFrame = performance.now();
  if (cCall('running'))
    cCall('stop');
  else
    cCall('start');
  refreshDebugger();
};

$('dbg-step').onclick = () => {
  cCall('step');
  refreshDebugger();
};

$('dbg-stepn').onclick = () => {
  const done = cCall('steps', Math.max(1,
    Math.min(100000, parseInt($('dbg-count').value, 10) || 100)));
  refreshDebugger();
  note('Executed ' + done + ' instruction(s).');
};

$('bp-add').onclick = () => {
  const value = $('bp-add-text').value.trim();
  const ok = cStr(value, (p) => cCall('breakpoint_set', p));
  note(ok ? 'Breakpoint set.' : 'Invalid breakpoint text.');
  refreshBreakpoints();
};

$('bp-master').onchange = () => {
  cCall('breakpoints_enabled', $('bp-master').checked ? 1 : 0);
  refreshBreakpoints();
};

$('bp-list').onclick = (event) => {
  const line = event.target.closest('[data-index]');
  if (!line)
    return;
  const index = parseInt(line.dataset.index, 10);
  if (event.target.dataset.action === 'remove')
    cCall('breakpoint_action', index, 1);
  else
    cCall('breakpoint_action', index, 0);
  refreshBreakpoints();
};

/* Breakpoint lines are plain text from the bridge; render an
 * interactive list on top of that representation. */
const bpObserver = new MutationObserver(() => {
  const list = $('bp-list');
  if (!list.textContent || list.querySelector('button'))
    return;
  const lines = list.textContent.split('\n').filter(Boolean);
  list.innerHTML = '';
  lines.forEach((line, index) => {
    const row = document.createElement('div');
    row.className = 'bp-row';
    row.dataset.index = String(Math.floor(index));
    const label = document.createElement('span');
    label.textContent = line;
    row.appendChild(label);
    const toggle = document.createElement('button');
    toggle.textContent = '±';
    toggle.title = 'Enable or disable';
    row.appendChild(toggle);
    const remove = document.createElement('button');
    remove.textContent = '×';
    remove.title = 'Remove';
    remove.dataset.action = 'remove';
    row.appendChild(remove);
    list.appendChild(row);
  });
});
bpObserver.observe($('bp-list'), { childList: true });

$('dialect').onchange = () => {
  cCall('dialect_set', parseInt($('dialect').value, 10));
  refreshDebugger();
};

$('mem-report').onclick = () => memOut(text('mem_report'));
$('mem-blocks').onclick = () => memOut(text('mem_blocks', 0));
$('mem-blocks-zero').onclick = () => memOut(text('mem_blocks', 1));
$('mem-read').onclick = () =>
  memOut(text('mem_read_register', parseInt($('mem-index').value, 10) || 0));
$('mem-write').onclick = () => {
  const index = parseInt($('mem-index').value, 10) || 0;
  const ok = cStr($('mem-value').value.trim(),
    (p) => cCall('mem_write_register', index, p));
  if (ok) toolInputs.delete('mem-value');
  memOut(ok ? 'Register written.' : 'Register write rejected.');
};
$('mem-flag-set').onclick = () => {
  const ok = cCall('mem_flag_write', parseInt($('mem-flag').value, 10) || 0, 1);
  memOut(ok ? 'Flag set.' : 'Flag write rejected.');
};
$('mem-flag-clear').onclick = () => {
  const ok = cCall('mem_flag_write', parseInt($('mem-flag').value, 10) || 0, 0);
  memOut(ok ? 'Flag cleared.' : 'Flag write rejected.');
};
/* The ALPHA register is written one byte per character; like the
 * Android bridge, characters beyond the byte range are rejected. */
$('mem-alpha-write').onclick = () => {
  const value = $('mem-alpha').value;
  if ([...value].some((ch) => ch.charCodeAt(0) > 0x7f)) {
    memOut('ALPHA accepts ASCII characters only (Android bridge parity).');
    return;
  }
  let ok = false;
  try {
    ok = withBytes(value, (p) => cCall('mem_alpha_write', p));
  } catch (e) {
    memOut('ALPHA write rejected: ' + e.message);
    return;
  }
  if (ok) toolInputs.delete('mem-alpha');
  memOut(ok ? 'ALPHA written.' : 'ALPHA write rejected.');
};
$('mem-alpha-read').onclick = () => memOut(latin1('mem_alpha_read'));
$('mem-xm-repair').onclick = () => {
  const ok = cCall('mem_xm_repair', parseInt($('mem-xm').value, 10) || 0);
  memOut(ok ? 'Checksum repaired.' : 'Repair rejected.');
};

/* ---- Files panel ----------------------------------------------------- */

$('state-save').onclick = () => {
  if (!currentModel)
    return;
  const bytes = stagedResult('state.nst',
    (p) => cStr(p, (q) => cCall('state_save', q)));
  if (!bytes) {
    note('State save failed.');
    return;
  }
  download(currentModel + '.nst', stateWithCardLibrary(bytes));
};

function decodeProgramListing(bytes) {
  const encoding = bytes[0] === 0xff && bytes[1] === 0xfe ? 'utf-16le' :
    bytes[0] === 0xfe && bytes[1] === 0xff ? 'utf-16be' : 'utf-8';
  return new TextDecoder(encoding, {fatal: true}).decode(bytes);
}
/* The Program Library's own result panel (it stays when the listing loader is hidden). */
function showLibraryResult(message) {
  const status = cCall('program_status');
  const ok = status === 0;
  const modelMismatch = 2;  // NP_PROG_MODEL_MISMATCH in program_loader.h
  if (status !== modelMismatch) releaseInputs();
  const readback = ok ? '' : text('program_readback');
  $('program-library-out').textContent = message +
    (readback ? '\n\nRead back from the calculator:\n' + readback : '');
  $('program-library-out').classList.toggle('failed', !ok);
  drawFace();
}
/* The Programs tab, a friendly program-memory viewer and
 * editor (native/program_memory.h), as Win32's Tools > Program Memory and
 * Android's Debug > Program memory. Every step in memory is read back
 * through the calculator's program display; edits stay in the page until
 * Apply, which clears program memory and keys every step in through the
 * keyboard, verifying each one. A failed apply restores the snapshot, so
 * the running program survives. */
const progmemState = { steps: [], selected: -1, history: false, ready: false, index: 0, mode: "", choices: [],
  reads: null, changedUnderDraft: false };

function progmemParseRows(rows) {
  const steps = [];
  for (const line of rows.split('\n')) {
    if (!line) continue;
    const f = line.split('\t');
    if (f.length < 2) continue;
    const number = Number(f[0]);
    if (!Number.isInteger(number) || number !== steps.length + 1) break;
    steps.push({ number, codes: f[1].split(/[ ,]+/).filter(Boolean),
      mnemonic: f[2] || '', user: f[3] === 'u' });
  }
  return steps;
}

function editorCommand(command, at = 0, value = '') {
  if (frozenPanels.has('programs')) return null;
  const ptr = withStr(command, c => withStr(value, v => cCall('editor', c, at, v)));
  return ptr ? M.UTF8ToString(ptr) : null;
}

function progmemCodesText(step) { return step.codes.join(' ') + (step.user ? ' u' : ''); }
function progmemHasMnemonicPicker() { return progmemState.choices.length > 0; }
function progmemMnemonicText(step, previous) {
  if (currentModel === '55' && previous?.codes.length === 1)
    return hp55MnemonicText(progmemCodesText(step), previous.codes[0], step.mnemonic);
  return step.mnemonic;
}
function hp55MnemonicText(code, shift, mnemonic) {
  if (shift !== '31' && shift !== '32') return mnemonic;
  return withStr(code, p => withStr(shift, q => text('progmem_hp55_shift_label', p, q))) || mnemonic;
}

function progmemPickerSetup() {
  const picker = $('progmem-mnemonics');
  picker.hidden = !progmemHasMnemonicPicker();
  $('progmem-codes').hidden = !picker.hidden;
  const options = [new Option('Choose an instruction…', '')];
  for (const step of progmemState.choices) {
    const value = progmemCodesText(step);
    const option = new Option(value + ': ' + step.mnemonic, value);
    if (currentModel === '55') option.dataset.mnemonic = step.mnemonic;
    options.push(option);
  }
  picker.replaceChildren(...options);
}

function progmemSelectPickerStep(step) {
  const picker = $('progmem-mnemonics');
  picker.querySelector('[data-current-step]')?.remove();
  const at = step ? step.number - 1 : progmemState.steps.length;
  const previous = progmemState.steps[at - 1];
  if (currentModel === '55') {
    for (const option of picker.options)
      if (option.value)
        option.textContent = option.value + ': ' +
          hp55MnemonicText(option.value, previous?.codes.length === 1 ? previous.codes[0] : '', option.dataset.mnemonic);
  }
  picker.value = step ? progmemCodesText(step) : '';
  if (step && picker.selectedIndex < 0) {
    const value = progmemCodesText(step);
    const label = progmemMnemonicText(step, previous);
    const option = new Option(label ? value + ': ' + label : value, value);
    option.dataset.currentStep = '';
    picker.add(option, 1);
    picker.value = value;
  }
}

function progmemMessage(text) {
  $('progmem-status').textContent = text;
}

function progmemRender() {
  if (frozenPanels.has('programs')) return;
  const tbody = $('progmem-rows');
  const numbers = progmemState.steps.length ? (editorCommand('numbers') || '').split('\n') : [];
  const fragment = document.createDocumentFragment();
  for (const step of progmemState.steps) {
    const row = document.createElement('tr');
    const number = document.createElement('td');
    number.textContent = numbers[step.number - 1];
    const codes = document.createElement('td');
    codes.textContent = step.codes.join(' ') + (step.user ? ' u' : '');
    const mnemonic = document.createElement('td');
    const at = step.number - 1;
    mnemonic.textContent = progmemMnemonicText(step, progmemState.steps[at - 1]);
    row.append(number, codes, mnemonic);
    row.onclick = () => {
      progmemState.selected = at;
      if (progmemHasMnemonicPicker()) progmemSelectPickerStep(step);
      else $('progmem-codes').value = progmemCodesText(step);
      progmemButtons();
      for (const other of tbody.children) other.classList.remove('selected');
      row.classList.add('selected');
    };
    row.tabIndex = 0;
    const editHere = (cell = codes) => {
      if (row.querySelector('select,input')) return;
      row.click();
      const picking = cell === mnemonic && progmemHasMnemonicPicker();
      const source = $(picking ? 'progmem-mnemonics' : 'progmem-codes');
      const editor = source.cloneNode(true);
      editor.removeAttribute('id');
      editor.hidden = false;
      editor.value = progmemCodesText(step);
      editor.oninput = () => { editor.dataset.dirty = '1'; };
      cell.replaceChildren(editor);
      if (cell === mnemonic && editor.tagName === 'SELECT') {
        const filter = document.createElement('input');
        filter.type = 'search';
        filter.setAttribute('aria-label', 'Filter instructions');
        filter.placeholder = 'Filter instructions';
        cell.prepend(filter);
        editor.size = 5;
        filter.onclick = event => event.stopPropagation();
        filter.oninput = () => {
          const term = filter.value.toLowerCase();
          editor.replaceChildren(...Array.from(source.options)
            .filter(o => o.value && !o.hasAttribute('data-current-step') && o.text.toLowerCase().includes(term))
            .map(o => o.cloneNode(true)));
          editor.size = Math.min(5, Math.max(2, editor.options.length));
          editor.selectedIndex = -1;
        };
        filter.onkeydown = event => {
          if (event.key === 'Escape') progmemRender();
          if (event.key === 'ArrowDown') { event.preventDefault(); editor.focus(); }
          if (event.key === 'Enter' && !editor.options.length && progmemState.mode === 'hp41')
            editProgram('replace', at, '=' + filter.value);
          if (event.key === 'Enter' && editor.options.length === 1) {
            editProgram('replace', at, editor.options[0].value);
          }
        };
        filter.focus();
      }
      const finish = () => {
        if (!editor.isConnected) return;
        editProgram('replace', at, editor.value);
      };
      editor.onchange = editor.tagName === 'SELECT' ? finish : null;
      editor.onkeydown = event => {
        if (event.key === 'Enter') { event.preventDefault(); finish(); }
        if (event.key === 'Escape') progmemRender();
      };
      editor.onclick = event => event.stopPropagation();
      cell.addEventListener('focusout', event => {
        if (editor.isConnected && !editor.dataset.dirty && !(event.relatedTarget instanceof Node && cell.contains(event.relatedTarget))) progmemRender();
      });
      if (!cell.querySelector('input[type=search]')) editor.focus();
    };
    row.ondblclick = event => editHere(event.target instanceof Node && mnemonic.contains(event.target) ? mnemonic : codes);
    row.onkeydown = event => { if (event.key === 'F2') { event.preventDefault(); editHere(); } };
    if (at === progmemState.selected) row.classList.add('selected');
    fragment.append(row);
  }
  tbody.replaceChildren(fragment);
  progmemButtons();
}

function progmemButtons() {
  if (frozenPanels.has('programs')) return;
  const any = progmemState.ready && progmemState.selected >= 0;
  progmemState.history = false;
  for (const action of ['undo', 'redo']) {
    const label = progmemState.ready ? editorCommand(action + '-label') : '';
    const button = $('progmem-' + action);
    if (label) progmemState.history = true;
    button.disabled = !label;
    button.title = button.textContent + (label ? ' ' + label : '');
  }
  const pending = programHasEdits();
  const programs = $('hp41-programs');
  const draftName = progmemState.mode === 'hp41' && progmemState.ready ? editorCommand('new-name') : '';
  const draftOption = programs.querySelector('[data-draft]');
  if (draftName && !draftOption) {
    const option = new Option(draftName, 'draft', false, true);
    option.dataset.draft = '';
    programs.add(option);
    programs.value = option.value;
  } else if (!draftName && draftOption) {
    draftOption.remove();
    programs.value = String(progmemState.index);
  }
  programs.disabled = pending || !programs.options.length;
  $('hp41-programs').title = !pending ? 'Select a program or slot' :
    'Apply or reload the current draft to switch programs';
  const editing = pmEditing();
  $('progmem-new').disabled = editing || !progmemState.ready || pending;
  if (editing) $('progmem-undo').disabled = $('progmem-redo').disabled = $('hp41-programs').disabled = true;
  $('progmem-change').disabled = editing || !any;
  $('progmem-remove').disabled = editing || !any;
  $('progmem-insert').disabled = editing || !progmemState.ready;
  $('progmem-apply').disabled = editing || !progmemState.ready || progmemState.changedUnderDraft;
  $('progmem-reload').disabled = editing;
  $('progmem-mnemonics').disabled = $('progmem-codes').disabled = editing;
}

function showEditorRows(result, selected) {
  progmemMessage(editorCommand('message'));
  if (result === null) return false;
  progmemState.steps = progmemParseRows(result);
  progmemState.selected = Math.min(selected, progmemState.steps.length - 1);
  progmemSelectPickerStep(progmemState.steps[progmemState.selected]);
  progmemRender();
  return true;
}
function editProgram(command, row, value = '') {
  const ok = showEditorRows(editorCommand(command, row, value), row);
  if (ok && (command === 'replace' || command === 'insert')) toolInputs.delete('progmem-codes');
  if (ok && surface.document.activeElement === surface.document.body)
    ($('progmem-rows').children[progmemState.selected] || $('progmem-insert')).focus();
  return ok;
}
function progmemReload(discard = false) {
  if (frozenPanels.has('programs') || (!discard && programHasEdits())) return;
  progmemState.reads = cCall('programs_read');
  progmemState.changedUnderDraft = false;
  toolInputs.delete('progmem-codes');
  if (progmemState.mode === 'hp41' || progmemState.mode === 'hp95c') refreshProgramNames();
  const result = editorCommand('open', progmemState.index);
  progmemState.ready = result !== null;
  progmemState.choices = progmemParseRows(editorCommand('choices') || '');
  pmExportChoices();
  progmemPickerSetup();
  showEditorRows(result || '', -1);
}
const programInput = () => $(progmemHasMnemonicPicker() ? 'progmem-mnemonics' : 'progmem-codes').value;
$('progmem-insert').onclick = () => editProgram('insert', progmemState.selected < 0
  ? progmemState.steps.length : progmemState.selected, programInput());
$('progmem-change').onclick = () => editProgram('replace', progmemState.selected, programInput());
$('progmem-remove').onclick = () => editProgram('delete', progmemState.selected);
for (const action of ['undo','redo'])
  $('progmem-' + action).onclick = () => editProgram(action, progmemState.selected);
$('tab-programs').addEventListener('keydown', event => {
  if (event.target.closest('input,textarea,[contenteditable=true]') || !event.ctrlKey) return;
  const key = event.key.toLowerCase();
  if (key === 'z' || key === 'y') {
    event.preventDefault();
    event.stopPropagation();
    $('progmem-' + (key === 'z' ? 'undo' : 'redo')).click();
  }
});
$('progmem-reload').onclick = () => progmemReload(true);
const newProgramDialog = $('progmem-new-dialog');
$('progmem-new').onclick = () => {
  $('progmem-new-name').value = '';
  $('progmem-new-error').textContent = '';
  newProgramDialog.showModal();
};
$('progmem-new-cancel').onclick = () => newProgramDialog.close();
newProgramDialog.querySelector('form').onsubmit = event => {
  event.preventDefault();
  const result = editorCommand('new', 0, $('progmem-new-name').value);
  if (result === null) {
    $('progmem-new-error').textContent = editorCommand('message');
    return;
  }
  newProgramDialog.close();
  showEditorRows(result, 1);
  $('progmem-mnemonics').value = '';
  $('progmem-rows').children[1]?.focus();
};
$('progmem-apply').onclick = () => {
  if (editProgram('apply', -1) && progmemState.mode) {
    progmemState.index = Number(editorCommand('index'));
    refreshProgramNames();
    progmemButtons();
  }
  drawFace();
};

const PROGRAM_FILLER = {
  '25': 'GTO 00', '25c': 'GTO 00', '33e': 'GTO 00', '33c': 'GTO 00', '55': 'GTO 00',
  '19c': 'R/S', '29c': 'R/S', '67': 'R/S', '97': 'R/S',
};

function programReset(mode) {
  Object.assign(progmemState, {steps: [], choices: [], selected: -1, ready: false, index: 0, mode,
    reads: null, changedUnderDraft: false});
  progmemRender();
  pmEditorShow(false);
  $('pm-export-dialog').close();
  $('pm-export-all').disabled = mode !== 'hp41';
  $('pm-file').accept = '.txt,.lst,.prog,.10c,.11c,.12c,.15c,.16c,.19c,.25,.25c,.29c,.33c,.33e,.34c,.38c,.38e,.55,.65,.67,.95c,.97,.10clst,.11clst,.12clst,.15clst,.16clst,text/plain' +
    (mode === 'hp41' ? ',.raw' : '');
  $('pm-export-format').hidden = true;
  $('pm-export-format').length = 0;
  const filler = PROGRAM_FILLER[panelModel];
  const fillerHint = $('progmem-filler-hint');
  const startsFull = panelModel === '55'
    ? 'The HP-55 starts with every program step set to '
    : 'On the ' + modelName(panelModel) + ', clearing program memory fills every step with ';
  fillerHint.textContent = filler ? startsFull + filler +
    '. Remove a filler step before inserting a new instruction.' : '';
  fillerHint.hidden = !!mode || !filler;
  $('hp41-program-row').hidden = !['hp41','hp95c'].includes(mode);
  $('progmem-new').hidden = mode !== 'hp41';
  $('hp41-hint').hidden = mode !== 'hp41';
  $('hp95c-progmem-hint').hidden = mode !== 'hp95c';
  $('hp65-progmem-hint').hidden = mode !== 'hp65';
  $('progmem-program-picker').hidden = mode === 'hp65';
  $('hp41-programs').replaceChildren();
  progmemMessage('');
  const codeHeader = surface.document.querySelector('#tab-programs thead th:nth-child(2)');
  codeHeader.textContent = codeHeading(mode === 'hp41');
}

function refreshProgramNames() {
  const programs = text('progmem_catalog').split('\n').flatMap(line => {
    const fields = line.split('\t');
    if (fields.length !== 2) return [];
    const bytes = Number(fields[0]);
    return [fields[1] + (bytes ? '  (' + bytes + ' bytes)' : '')];
  });
  const select = $('hp41-programs');
  select.replaceChildren(...programs.map((name, index) => new Option(name, String(index))));
  if (progmemState.index >= programs.length) progmemState.index = 0;
  select.value = String(progmemState.index);
}

$('hp41-programs').onchange = () => {
  progmemState.index = Number($('hp41-programs').value) || 0;
  progmemReload();
};

function programListingText(editing = false) {
  const value = editorCommand(editing ? 'edit-text' : 'export');
  if (value === null) throw new Error(editorCommand('message'));
  return value;
}

function importProgramText(value, editing = false) {
  if (value.includes('\0')) throw new Error((editing ? 'Error: ' : '') + 'Invalid listing.');
  if (editProgram(editing ? 'convert-text' : 'import', -1, value)) return;
  const message = editorCommand('message');
  showProgramErrors(editorCommand('errors'));   // every bad line; the status line holds the first
  throw new Error(message);
}
function showProgramErrors(errors) {
  if (!errors) return;
  $('pm-errors-list').replaceChildren(...errors.trimEnd().split('\n').map(line => {
    const item = document.createElement('li');
    item.textContent = line;
    return item;
  }));
  $('pm-errors-dialog').showModal();
}
function programTarget() {
  return [modelGeneration, progmemState.index, $('hp41-programs').selectedOptions[0]?.text].join('/');
}
let programFileTarget;
/* The listing is edited in place of the steps, under a Cancel / Convert text to steps
   bar; Edit as text and the step editing below are disabled until either is picked. */
function pmEditorShow(editing) {
  $('pm-editor').hidden = !editing;
  $('pm-hint').hidden = progmemState.mode !== 'hp41';
  $('progmem-table').hidden = editing;
  $('pm-edit-text').disabled = editing;
  progmemButtons();
  if (editing) {
    $('pm-text').focus();
    $('pm-text').setSelectionRange(0, 0);
    $('pm-text').scrollTop = 0;
  } else window.removeEventListener('beforeunload', leavingListing);
}
function pmEditing() { return !$('pm-editor').hidden; }
let originalListing = '';
function pmTextChanged() { return pmEditing() && $('pm-text').value !== originalListing; }
function leavingListing(event) {
  event.preventDefault();
  event.returnValue = true;
}
$('pm-text').addEventListener('input', () => {
  if (pmTextChanged()) window.addEventListener('beforeunload', leavingListing);
  else window.removeEventListener('beforeunload', leavingListing);
});
function pmPendingRaw(what) {
  if (!progmemState.changedUnderDraft && !programHasEdits()) return false;
  progmemMessage('Apply or Reload first: ' + what + ' holds the programs as they are in calculator memory.');
  return true;
}
$('pm-import').onclick = () => { programFileTarget = programTarget(); $('pm-file').click(); };
$('pm-file').onchange = async event => {
  const file = event.target.files[0];
  event.target.value = '';
  if (!file) return;
  try {
    if (progmemState.mode === 'hp41' && /\.raw$/i.test(file.name)) {
      if (programFileTarget !== programTarget()) throw new Error('Program selection changed.');
      if (programHasEdits() && !await confirmAction('Import the .raw file?',
          'Its programs are added to calculator memory, and the unapplied edits here are discarded.',
          [{id: 'confirm-raw', label: 'Import', value: true}]))
        return;
      if (programFileTarget !== programTarget()) throw new Error('Program selection changed.');
      /* Imported programs go to the bottom of memory: the first is listed after the old ones. */
      const before = $('hp41-programs').options.length;
      const data = new Uint8Array(await file.arrayBuffer());
      if (programFileTarget !== programTarget()) return;
      const message = withStaged(file.name, data, p => cStr(p, q => M.UTF8ToString(cCall('raw_import', q))));
      refreshProgramNames();
      if ($('hp41-programs').options.length > before) progmemState.index = before;
      progmemReload(true);
      progmemMessage(message);
      drawFace();
      return;
    }
    if (file.size > 262144) throw new Error('Listing exceeds 256 KiB.');
    const value = decodeProgramListing(new Uint8Array(await file.arrayBuffer()));
    if (programFileTarget !== programTarget()) throw new Error('Program selection changed.');
    importProgramText(value);
    pmEditorShow(false);
  } catch (e) { progmemMessage(e.message); }
};
/* Each format of this calculator: its id, name, extension and whether it is UTF-16. */
function pmExportFormats() {
  return (editorCommand('formats') || '').split('\n').filter(Boolean).map(line => {
    const [id, label, extension, utf16] = line.split('\t');
    return {id, label, extension, utf16: utf16 === '1'};
  });
}
/* The HP-41 offers its formats in the Export dialog instead of a list beside the button. */
function pmExportChoices() {
  const select = $('pm-export-format'), formats = pmExportFormats(), chosen = select.value;
  select.replaceChildren(...formats.map(f => new Option(f.label + ' (.' + f.extension + ')', f.id)));
  if (formats.some(f => f.id === chosen)) select.value = chosen;
  select.hidden = progmemState.mode === 'hp41' || formats.length < 2;
}
function pmUtf16(value) {
  const bytes = new Uint8Array(2 + 2 * value.length), view = new DataView(bytes.buffer);
  view.setUint16(0, 0xfeff, true);
  for (let i = 0; i < value.length; i++) view.setUint16(2 + 2 * i, value.charCodeAt(i), true);
  return bytes;
}
function pmExportText(id = 'nonpareil') {
  try {
    const format = pmExportFormats().find(f => f.id === id);
    let value;
    if (id !== 'nonpareil') {
      value = pmEditing() ? editorCommand('export-edited-as', 0, id + '\n' + $('pm-text').value)
                          : editorCommand('export-as', 0, id);
      if (value === null || !format) throw new Error(editorCommand('message') || 'Could not export the listing.');
      download(panelModel + '.' + format.extension, format.utf16 ? pmUtf16(value) : value, 'text/plain');
      return;
    }
    value = pmEditing() ? editorCommand('export-edited-text', 0, $('pm-text').value) : programListingText();
    if (value === null) throw new Error('Could not export the listing. Check the edited steps.');
    download(panelModel + '.txt', value, 'text/plain');
  } catch (e) { progmemMessage(e.message); }
}
$('pm-export').onclick = () => {
  if (progmemState.mode === 'hp41') $('pm-export-dialog').showModal();
  else pmExportText($('pm-export-format').value || 'nonpareil');
};
$('pm-export-text').onclick = () => { $('pm-export-dialog').close(); pmExportText(); };
$('pm-export-hp41uc').onclick = () => { $('pm-export-dialog').close(); pmExportText('hp41uc'); };
$('pm-export-close').onclick = () => $('pm-export-dialog').close();
$('pm-errors-close').onclick = () => $('pm-errors-dialog').close();
$('pm-export-raw').onclick = () => {
  $('pm-export-dialog').close();
  if (pmPendingRaw('a .raw file')) return;
  const index = progmemState.index;
  const name = ($('hp41-programs').options[index]?.text || 'program').replace(/\s*\(\d+ bytes\)$/, '');
  const bytes = stagedResult('program.raw', p => cStr(p, q => cCall('export_program', q, index)));
  if (!bytes) { progmemMessage('This program cannot be exported: it needs a label or an END.'); return; }
  download(name.replace(/[^\w.\-]+/g, '_') + '.raw', bytes);
};
$('pm-export-all').onclick = () => {
  if (pmPendingRaw('Export all')) return;
  const bytes = stagedResult('programs.raw', p => cStr(p, q => cCall('raw_export', q)));
  if (!bytes) { progmemMessage('No HP-41 programs to export.'); return; }
  download(currentModel + '.raw', bytes);
};
$('pm-copy').onclick = async () => {
  try {
    await surface.navigator.clipboard.writeText(pmEditing() ? $('pm-text').value : programListingText(true));
    progmemMessage('Listing copied.');
  } catch (e) { progmemMessage(e.message); }
};
$('pm-paste').onclick = async () => {
  const target = programTarget();
  try {
    const value = await surface.navigator.clipboard.readText();
    if (target !== programTarget()) throw new Error('Program selection changed.');
    importProgramText(value, true);
    pmEditorShow(false);
  } catch (e) { progmemMessage(e.message); }
};
$('pm-edit-text').onclick = () => {
  try {
    $('pm-text').value = programListingText(true);
    originalListing = $('pm-text').value;
    $('pm-error').textContent = '';
    pmEditorShow(true);
  } catch (e) { progmemMessage(e.message); }
};
$('pm-accept').onclick = () => {
  try { importProgramText($('pm-text').value, true); pmEditorShow(false); }
  catch (e) { $('pm-error').textContent = e.message; }
};
$('pm-cancel').onclick = () => pmEditorShow(false);

/* Program Library (native/program_library.h; Win32 Tools >
 * Program Library): HP's application books, book then program, for the
 * current calculator only. library.xml is fetched once; a listing is fetched
 * when it is loaded, and the core checks its SHA-256 against the manifest
 * before keying it in. */
let programLibrary = null;           // null: not tried; Promise: opening
let programBooks = [];
let showAllPrograms = false;
// The HP-65's native programs are in the Card Library. Browse source listings
// for translation by default on this model.
let showAllProgramsOn65 = true;
function ensureProgramLibrary() {
  if (!programLibrary)
    programLibrary = (async () => {
      const data = await fetchBinary('programs/library.xml');
      M.FS.mkdirTree('/programs');
      M.FS.writeFile('/programs/library.xml', data);
      const count = cStr('/programs/library.xml', p => cCall('program_library_open', p));
      if (!count) throw new Error('library.xml could not be read');
      return count;
    })().catch(error => { programLibrary = null; throw error; });
  return programLibrary;
}
async function refreshProgramLibrary() {
  const generation = modelGeneration;
  const every = $('program-all-models').checked;
  const books = $('program-book');
  books.replaceChildren();
  $('program-entry').replaceChildren();
  $('program-details').textContent = '';
  programBooks = [];
  try {
    await ensureProgramLibrary();
  } catch (error) {
    $('program-details').textContent = 'The Program library is not available: ' + error.message;
    return;
  }
  if (generation !== modelGeneration || !currentModel) return;
  const listed = JSON.parse(text('program_library_json', every ? 1 : 0));
  programBooks = listed.books;
  for (const [i, book] of programBooks.entries()) {
    const option = document.createElement('option');
    option.value = i;
    option.textContent = book.title;
    books.appendChild(option);
  }
  $('program-library-load').disabled = !programBooks.length;
  showProgramBook();
  if (!programBooks.length)
    $('program-details').textContent =
      currentModel === '65' ? 'Select Show programs for all models to browse compatible listings.' :
        'The library has no listings for this calculator.';
}
/* After a load the calculator's memory may have changed (an HP-41 with another
 * program in it, another SIZE): read again what each listed program lacks,
 * keeping the book and program chosen. */
async function refreshProgramCapacity() {
  const generation = modelGeneration;
  const book = $('program-book').value, entry = $('program-entry').value;
  try {
    await ensureProgramLibrary();
  } catch (error) {
    return;
  }
  if (generation !== modelGeneration || !currentModel) return;
  programBooks = JSON.parse(text('program_library_json', $('program-all-models').checked ? 1 : 0)).books;
  $('program-book').value = book;
  showProgramBook();
  if (entry && $('program-entry').value !== entry) {
    $('program-entry').value = entry;
    showProgramEntry();
  }
}
function showProgramBook() {
  const book = programBooks[$('program-book').value];
  const entries = $('program-entry');
  entries.replaceChildren();
  for (const program of book ? book.programs : []) {
    const option = document.createElement('option');
    option.value = program.index;
    /* The program's length in its own unit - a listing's
     * stored steps, a RAW program's bytes - so the user can see whether it
     * fits in memory. A program the calculator cannot hold
     * now is listed all the same, saying what it needs. */
    const size = ['hp41', 'raw', 'hp75raw'].includes(program.format)
      ? (program.bytes ? program.bytes + ' bytes' : '')
      : (program.steps ? program.steps + (program.format === 'hp75' ? ' lines' : ' steps') : '');
    option.textContent = program.title + (size ? ' — ' + size : '') +
      (program.row ? ' (' + program.row + ')' : '') +
      (program.page ? ' (p. ' + program.page + ')' : '') + (program.note ? ' *' : '');
    entries.appendChild(option);
  }
  showProgramEntry();
}
function selectedProgram() {
  const book = programBooks[$('program-book').value];
  const index = parseInt($('program-entry').value, 10);
  const program = book && book.programs.find(p => p.index === index);
  return program ? {book, program} : null;
}
let programPreviewSerial = 0;
let programPreview = '';
/* The translation of the chosen listing while it is prepared (null when
 * none is); Load into HP-41 waits for it if it is clicked first. */
let programPreviewPending = null;
const readerSource = new Map();
function stageReaderSource(model) {
  if (!readerSource.has(model)) {
    readerSource.set(model, (async () => {
      const entry = manifestEntry(model);
      // The core opens the HP-67/97 from faceplates/<model>-adaptive/
      // (np_hp41_card_record_listing), so stage the default face there even
      // when a stock face is shipped too. Opening it for
      // keyboard input still needs its faces and fonts.
      if (!entry || !entry.adaptive) throw new Error('No HP-' + model + ' face to read the card with.');
      await stageFace(model, entry.adaptive.variant);
    })().catch(error => { readerSource.delete(model); throw error; }));
  }
  return readerSource.get(model);
}
async function stageProgramListing(program) {
  const file = text('program_library_file', program.index);
  const path = '/programs/' + file;
  if (M.FS.analyzePath(path).exists) return;
  const data = await fetchBinary('programs/' + file.split('/').map(encodeURIComponent).join('/'));
  M.FS.mkdirTree(path.substring(0, path.lastIndexOf('/')));
  M.FS.writeFile(path, data);
}
function translatedProgram(program) {
  return !!currentModel && cCall('has_module_ports') && !['hp41', 'raw', 'hp75', 'hp75raw'].includes(program.format);
}
async function showProgramPreview(program, serial) {
  const generation = modelGeneration;
  const button = $('program-library-load');
  try {
    await stageProgramListing(program);
    if (['67', '97'].includes(program.model) && cCall('has_hp41_card'))
      await stageReaderSource(program.model);
    /* Translating runs in the core and takes a few hundred milliseconds
     * with the card reader (it records the listing on an HP-67/97 card),
     * so let the page paint the list and the button first. */
    await new Promise(painted => {
      surface.requestAnimationFrame(() => setTimeout(painted, 0));
      setTimeout(painted, 100);
    });
    if (serial !== programPreviewSerial || generation !== modelGeneration) return;
    const result = text('program_library_preview', program.index);
    if (result[0] === '1') {
      programPreview = result.slice(1);
    } else {
      button.hidden = true;
      $('program-details').textContent += '\n' + result.slice(1);
    }
  } catch (error) {
    if (serial === programPreviewSerial && generation === modelGeneration) {
      button.hidden = true;
      $('program-details').textContent += '\nCould not prepare this listing. ' + error.message;
    }
  }
}
function showProgramEntry() {
  const chosen = selectedProgram();
  const serial = ++programPreviewSerial;
  const button = $('program-library-load');
  programPreview = '';
  programPreviewPending = null;
  /* Shown with the list, not after the translation; it is
   * hidden again if the listing cannot be translated. */
  const translated = !!chosen && translatedProgram(chosen.program);
  button.hidden = false;
  button.disabled = !chosen;
  button.textContent = translated ? 'Load into HP-41' : 'Load';
  if (!chosen) { $('program-details').textContent = ''; return; }
  const {book, program} = chosen;
  $('program-details').textContent = [
    book.title + ', HP ' + book.part + (book.edition ? ', ' + book.edition : ''),
    ['hp41', 'raw'].includes(program.format) ? 'HP-41 program, imported into program memory. SIZE ' +
      (program.size || 'none') + (program.bytes ? '. Length: ' + program.bytes + ' bytes' : '') +
      (program.modules ? '. Modules: ' + program.modules : '') :
      program.format === 'hp75' ? 'HP-75 BASIC program, typed in as the file ' + program.name +
      '. Lines: ' + program.steps :
      program.format === 'hp75raw' ? 'HP-75 LEX file, loaded as the file ' + program.name +
      '. Length: ' + program.bytes + ' bytes' :
      program.steps ? 'Steps: ' + program.steps : '',
    /* What a program the calculator cannot hold now lacks; "" when it fits. */
    program.capacity,
    /* An HP-75 LEX file is HP's file itself: its book's link is the manual, and it has no example. */
    program.format === 'hp75raw' ? '' :
      program.page ? 'Worked example: page ' + program.page : 'No worked example in the book',
    'Credit: ' + book.credit,
    (program.format === 'hp75raw' ? 'Manual: ' : 'Transcription: ') + book.source,
    'Listing for the ' + program.model.toUpperCase(),
    program.remark ? 'Remark: ' + program.remark : '',
    /* Only a real note is listed. The old fallback appended
     * "As transcribed by Teenix" to every entry without one, miscrediting the
     * 96 rows of the nine books with other credits (the HP-12C Black-Scholes
     * book is Peter Carr's, packaged by Tony Hutchins); the Credit line above
     * already names each book's own transcriber. */
    program.note ? '* ' + program.note : '',
  ].filter(Boolean).join('\n');
  if (translated) programPreviewPending = showProgramPreview(program, serial);
}
$('program-card-library').onclick = () => selectTab(surface.document.querySelector('#tabs button[data-tab="cards"]'));
$('program-book').onchange = showProgramBook;
$('program-all-models').onchange = () => {
  const checked = $('program-all-models').checked;
  if (currentModel === '65') showAllProgramsOn65 = checked;
  else showAllPrograms = checked;
  refreshProgramLibrary();
};
$('program-entry').onchange = showProgramEntry;
$('program-library-load').onclick = async () => {
  const chosen = selectedProgram();
  if (!chosen || !currentModel) return;
  const generation = modelGeneration;
  const {program} = chosen;
  const raw = ['hp41', 'raw'].includes(program.format);
  /* The 41 takes two programs of one name but runs only the last: a RAW program whose global label is
   * already in program memory asks first. Its listing is staged now, for the core to read the labels. */
  let duplicates = '';
  /* A program too large for an empty memory is refused without a fetch: nothing replaced could make it fit. */
  if (raw && (program.lacking <= 0 || cCall('hp41_program_count') > 0)) {
    try {
      await stageProgramListing(program);
      duplicates = text('program_library_duplicates', program.index);
    } catch (error) { /* the load below says what could not be read */ }
    if (generation !== modelGeneration) return;
  }
  /* A program the calculator cannot hold now is refused
   * here, with the core's reason, before the question: nothing changes. The core refuses the same way if it is
   * asked. A program whose name is already in memory may fit once that one is replaced, so it is asked about
   * first and the core says what is still missing. */
  if (program.lacking > 0 && !duplicates) {
    $('program-library-out').textContent = program.capacity;
    $('program-library-out').classList.add('failed');
    return;
  }
  /* A RAW program imports into program memory; CLEAR PRGM does not apply (125). */
  const conversion = translatedProgram(program);
  if (conversion && !programPreview && programPreviewPending) {
    const serial = programPreviewSerial;
    await programPreviewPending;
    if (serial !== programPreviewSerial || generation !== modelGeneration) return;
  }
  const reviewed = programPreview;
  if (conversion && !reviewed) return;
  const clear = conversion ?
    await confirmAction('Load into HP-41', reviewed,
      [{id: 'program-import', label: 'Load into HP-41', value: 'top'}]) :
    program.format === 'hp75' ?
    await confirmAction('Type "' + program.title + '" into the HP-75 as the file ' + program.name + '?',
      'A file named ' + program.name + ' in the HP-75 is replaced.',
      [{id: 'program-type', label: 'Type it in', value: 'top'}]) :
    program.format === 'hp75raw' ?
    await confirmAction('Load "' + program.title + '" into the HP-75 as the file ' + program.name + '?',
      'A file named ' + program.name + ' in the HP-75 is replaced.',
      [{id: 'program-type', label: 'Load it', value: 'top'}]) :
    currentModel === '65' && !raw ?
    await confirmAction('Load "' + program.title + '" on the HP-65?',
      'Set the calculator to RUN. Loading replaces its entire program memory.',
      [{id: 'program-clear', label: 'Replace program', value: 'clear'}]) :
    raw && duplicates ? await confirmAction(duplicates + (duplicates.includes(',') ? ' are' : ' is') +
      ' already in program memory',
      'The HP-41 runs only one of two programs with the same name. Replace it with "' + program.title +
      '", or keep both?',
      [{id: 'program-replace', label: 'Replace', value: 'replace'},
       {id: 'program-keep-both', label: 'Keep both', value: 'top'}], 'Cancel', 'program-replace') :
    raw ? await confirmAction('Import "' + program.title + '" into program memory?',
    'SIZE ' + (program.size || 'none') + '; the program is appended to the catalog.',
    [{id: 'program-import', label: 'Import', value: 'top'}]) :
    await confirmAction('Key in "' + program.title + '"?',
    'Clear program memory before keying in the listing?',
    [{id: 'program-clear', label: 'Clear first', value: 'clear'},
     {id: 'program-top', label: 'Key in at the top', value: 'top'}]);
  if (!clear || generation !== modelGeneration) return;
  try {
    await stageProgramListing(program);
  } catch (error) {
    $('program-library-out').textContent = 'The listing could not be fetched: ' + error.message;
    $('program-library-out').classList.add('failed');
    return;
  }
  if (generation !== modelGeneration) return;
  if (conversion && text('program_library_preview', program.index) !== '1' + reviewed) {
    $('program-library-out').textContent = 'Calculator memory or modules changed. Review the listing again.';
    showProgramEntry();
    return;
  }
  $('program-library-out').textContent = (program.format === 'hp75' ? 'Typing in ' :
    program.format === 'hp75raw' ? 'Loading ' : 'Keying in ') +
    program.title + '…';
  await new Promise(resolve => setTimeout(resolve, 0));    // let the page show it
  if (generation !== modelGeneration) return;
  showLibraryResult(raw ? text('program_library_load_dup', program.index, clear === 'replace' ? 1 : 0) :
    text('program_library_load', program.index, clear === 'clear' ? 1 : 0));
  await refreshProgramCapacity();
};

/* The files of the modules the user gave this page. */
function givenModules() {
  if (!M.FS.analyzePath('/dependencies').exists) return [];
  const names = path => M.FS.readdir(path).filter(name => name !== '.' && name !== '..').map(name => path + '/' + name);
  return names('/dependencies').flatMap(names);
}
/* Puts the modules a state needs where the core finds them. A saved path may belong to an earlier
 * page's MEMFS or to another computer: a module that ships with the page is fetched into the
 * core's modules folder, and one of the user's is found among this page's files by its SHA-256,
 * whatever its name and folder. With ASK, the user is asked for a file that is still missing.
 * Returns the state, with the paths that changed, or null when the user did not give the file. */
async function stageStateModules(data, ask = false) {
  const doc = new DOMParser().parseFromString(new TextDecoder().decode(data), 'application/xml');
  const modules = doc.querySelectorAll('state > module[path]');
  if (!modules.length || modules.length > 4 || doc.querySelector('parsererror')) return data;
  const generation = modelGeneration;
  let changed = false;
  for (const module of modules) {
    const path = module.getAttribute('path'), name = path.split(/[\\/]/).pop();
    const digest = module.getAttribute('sha256'), title = module.getAttribute('name');
    const matches = file => {
      const found = moduleIdentity(file);
      return !!found && (digest ? found.digest === digest : !title || found.title === title);
    };
    if (digest && matches(path)) continue;
    const shipped = '/modules/' + name;
    if (BUNDLED_MODULES.includes(name) && !M.FS.analyzePath(shipped).exists) {
      const bytes = await fetchModule(name);
      if (bytes) {
        M.FS.mkdirTree('/modules');
        M.FS.writeFile(shipped, bytes);
      }
    }
    if (matches(shipped)) continue;
    /* States of the original Nonpareil have no digest: there the file's name must be the same too. */
    let file = givenModules().find(given => matches(given) &&
      (digest || given.split('/').pop().toLowerCase() === name.toLowerCase())) || '';
    if (!file && ask) {
      const wanted = title ? '"' + title + '" (' + name + ')' : name;
      if (await confirmAction('Module needed', 'This state needs the module ' + wanted +
          '. Choose its .MOD file to continue.',
          [{id: 'choose-state-module', label: 'Choose .MOD file…', value: true}]) !== true) {
        note('State not opened: it needs the module ' + wanted + '. Calculator unchanged.');
        return null;
      }
      if (generation !== modelGeneration) return null;
      const chosen = await pickModelFile('.mod,.mod1,.bin');
      if (!chosen) return null;
      const stored = moduleFileName(chosen.name);
      try {
        retainDependencies([{name: stored, data: chosen.data}], dir => {
          if (matches(dir + '/' + stored)) file = dir + '/' + stored;
          return file;
        });
      } catch (error) {
        note(error.message);
        return null;
      }
      if (!file) {
        note(chosen.name + ' is not the module ' + wanted + '. Calculator unchanged.');
        return null;
      }
    }
    if (!file) continue;                         // the core refuses the state
    module.setAttribute('path', file);
    module.setAttribute('sha256', moduleIdentity(file).digest);
    changed = true;
  }
  return changed ? new TextEncoder().encode(new XMLSerializer().serializeToString(doc)) : data;
}
/** The calculator of ours that a state file was saved on, or ''. */
function stateCalculator(file) {
  let name = withStaged(file.name, file.data, p => cStr(p, q => text('state_firmware', q)));
  while (name && !manifestEntry(name))   // "15c", or a calculator's other firmware: "15c-192"
    name = name.slice(0, Math.max(0, name.lastIndexOf('-')));
  return name;
}
let stateRestoreSerial = 0;
$('state-restore').onclick = async () => {
  const generation = modelGeneration;
  let kept = null;
  if (keptStates.model === currentModel && keptStates.keys.length) {
    await listKeptStates(currentModel);   // another tab can have opened or kept one
    if (generation !== modelGeneration) return;
    kept = await confirmAction('Open state', '', [{id: 'open-state-file', label: 'Choose a file…', value: 0},
      ...keptStates.keys.map(key => ({id: 'open-state-' + key[1], value: key,
        label: 'Backup, ' + new Date(key[2] ?? key[1]).toLocaleString([], {dateStyle: 'medium', timeStyle: 'short'})}))]);
    if (kept === null || generation !== modelGeneration) return;
  }
  let file = null;
  if (kept) {
    try {
      const {saved, copy} = await openKeptState(kept);
      if (generation !== modelGeneration) return;
      if (!saved) {
        if (!copy) throw new Error('Backup unavailable');
        if (await confirmAction('Backup not opened',
            'The browser could not keep this backup safe. Your calculator has not changed. Save a copy and open the .nst file ' +
            'with Open state. If you get a ZIP, extract it first and choose the .mod files when asked.',
            [{id: 'download-backup', label: 'Save as a file', value: true}]))
          downloadStoredSession(kept[0], copy);
        return;
      }
      file = {name: 'the backup', data: sessionState(saved)};
    } catch (error) {
      note('State restore failed; calculator unchanged.');
      return;
    }
  } else file = await pickModelFile('.nst,.xml');
  if (!file || !currentModel)
    return;
  if (generation !== modelGeneration) return;
  const other = stateCalculator(file);
  if ((other || currentModel).startsWith('41')) {
    const data = await stageStateModules(file.data, true);
    if (!data || generation !== modelGeneration) return;
    file.data = data;
  }
  /* What the calculator holds now is kept before a state of its own replaces it. */
  let replaced = null;
  if (!other || other === currentModel) {
    if (!await allowToolSwitch(generation, {action: 'restoring calculator state'})) return;
    replaced = await backupBeforeReplace(generation, 'Open', 'Opening the state replaces it.');
    if (replaced === undefined) return;
  }
  const ok = (!other || other === currentModel) && withStaged(file.name, file.data,
    (p) => cStr(p, (q) => cCall('state_restore', q)));
  let changed = false;
  if (ok) {
    ++modelGeneration;
    listKeptStates(currentModel, replaced);
  } else {
    if (replaced) dropKeptState(replaced);
    /* A state of another calculator opens that one; the one in front is kept as at every change. */
    if (other && other !== currentModel) {
      let copy;
      try {
        // A normal switch would resume this tab's file, even if another tab won the save.
        const path = statePath(other);
        const local = M.FS.analyzePath(path).exists ? sessionValue(M.FS.readFile(path)) : undefined;
        copy = await keepReplacedState(other, local);
      } catch (error) {
        note('Cannot keep the state of the ' + modelName(other) + '; calculator unchanged.');
        return;
      }
      const first = generation === modelGeneration;
      try {
        changed = first && await openModel(other, variantFor(other) || skinFor(other), {state: file.data, backup: copy});
      } catch (error) { /* the calculator in front runs on */ }
      if (!changed && copy) dropKeptState(copy);
      if (!changed && (!first || generation + 1 !== modelGeneration)) return;   // another choice came between
    }
    if (!changed) {
      note('State restore failed; calculator unchanged.');
      return;
    }
  }
  const shown = modelGeneration;
  configureFirmwareSelector();
  configureOverlayMenu();
  if (!changed) followCalculator();
  activeCard = null;
  restoreInsertedCard(null, file.data);
  showActiveCard();
  const restore = ++stateRestoreSerial;
  const card = activeCard ? null : await restoreStateCard(file.data);
  if (shown !== modelGeneration || restore !== stateRestoreSerial) return;
  if (card && !activeCard) {
    activeCard = card;
    cardPictureText = false;
    showActiveCard();
  }
  if (openPanels.includes('settings')) closePanel('settings');
  note('State restored from ' + file.name + '.');
  if (!changed) showStateNotice('State restored');   // openModel has shown it
};

function traceFlags() {
  let flags = 0;
  for (const box of /** @type {NodeListOf<HTMLInputElement>} */ (surface.document.querySelectorAll('#trace-flags input')))
    if (box.checked)
      flags |= parseInt(box.value, 10);
  return flags;
}

$('trace-start').onclick = () => {
  ensureStage();
  const path = stagePath('trace.txt');
  const first=$('trace-first').value, last=$('trace-last').value, bank=$('trace-bank').value;
  if (![first,last].every(v=>/^[0-9a-f]{1,4}$/i.test(v)) || parseInt(first,16)>parseInt(last,16) ||
      (bank && !/^[1-4]$/.test(bank))) {note('Enter a valid bank and hexadecimal range.');return;}
  if (!cStr(path, p => cCall('trace_filtered',p,+$('trace-append').checked,
      traceFlags() | ($('trace-symbols').checked?64:0),bank?+bank-1:-1,parseInt(first,16),parseInt(last,16)))) {
    note('Trace start failed.');
    return;
  }
  $('trace-start').disabled = true;
  $('trace-stop').disabled = false;
  $('trace-status').textContent = 'tracing…';
};

$('trace-stop').onclick = () => {
  const status = text('trace_stop');
  $('trace-start').disabled = false;
  $('trace-stop').disabled = true;
  $('trace-status').textContent = status;
  const bytes = M.FS.analyzePath(stagePath('trace.txt')).exists ? M.FS.readFile(stagePath('trace.txt')) : null;
  if (!bytes) {
    note('No trace file was produced.');
    return;
  }
  download(currentModel + '-trace.txt', bytes);
};

async function fetchModule(name) {
  try {
    return await fetchBinary((splitLayout ? 'modules/' : 'calculators/modules/') + name);
  } catch (error) {
    return null;
  }
}

/* Loading a module rebuilds the configuration; the generation guard
 * keeps a slow fetch from installing a module into a different
 * calculator that was selected mid-download. */
/* ---- The module list and the HP-41 Modules browser ----
 * The list (#module-select) is for the port chosen in #module-port:
 * "Browse modules…", which opens the browser (#module-browser), then HP's
 * modules, the third-party module in that port and the ten third-party
 * modules used most recently (np_module_menu). It shows blank until a module
 * is picked: its placeholder is a hidden, disabled empty entry, which cannot
 * be picked (it was a "Choose..." entry that did nothing). The browser's
 * Select puts the module in the list, picked, and makes it the most recent;
 * Plug in puts it there. A splitter sizes the browser's list and details;
 * the list's share is kept in localStorage. The recents are kept in localStorage. A module in the port that was
 * uploaded (not a bundled one) is listed but cannot be loaded again from here:
 * the page keeps no copy of its file. */
function moduleRecents() { return readPreference(MODULE_RECENTS_KEY) || ''; }
/** @param {string} file a bundled third-party module was used (others are ignored) */
function moduleRecentUse(file) {
  const list = withStr(moduleRecents(), r => withStr(file, f => M.UTF8ToString(cCall('module_recents_add', r, f))));
  writePreference(MODULE_RECENTS_KEY, list);
}
/** Fill #module-select for the chosen port. @param {string} [pick] the file to show picked */
function fillModuleSelect(pick) {
  const select = $('module-select');
  const port = parseInt($('module-port').value, 10) || 1;
  if (moduleBrowserPick && (moduleBrowserPick.generation !== modelGeneration)) moduleBrowserPick = null;
  const pending = moduleBrowserPick && moduleBrowserPick.port === port ? moduleBrowserPick.file : '';
  const blank = new Option('', '');
  blank.hidden = blank.disabled = true;
  select.replaceChildren(blank, new Option('Browse modules\u2026', MODULE_BROWSE));
  const menu = currentModel ? withStr(moduleRecents(), r => latin1FromPointer(cCall('module_menu', port, r))) : '';
  const listed = new Set();
  for (const line of menu.split('\n')) {
    if (!line) continue;
    const [value, label] = line.split('\t');
    if (value === MODULE_IN_PORT) {
      const option = new Option(label + ' (in this port)', MODULE_IN_PORT);
      option.disabled = true;
      select.appendChild(option);
      continue;
    }
    if (!BUNDLED_MODULES.includes(value)) continue;   /* not shipped with this page */
    select.appendChild(new Option(label, value));
    listed.add(value);
  }
  if (pending && !listed.has(pending)) {
    const info = (moduleCatalog || []).find(m => m.file === pending);
    select.appendChild(new Option(info ? info.name : pending, pending));
  }
  select.value = pick || pending || '';
  if (select.selectedIndex < 0) select.value = '';
  $('module-load').disabled = !select.value || select.value.startsWith('@');
}
/* Another port: its own list, keeping the module picked when it lists it too. */
$('module-port').addEventListener('change', () => {
  const value = $('module-select').value;
  fillModuleSelect(value && !value.startsWith('@') ? value : undefined);
});
$('module-select').addEventListener('change', () => {
  if ($('module-select').value === MODULE_BROWSE) {
    $('module-select').value = '';
    openModuleBrowser();
  }
  const value = $('module-select').value;
  $('module-load').disabled = !value || value.startsWith('@');
});
function moduleBrowserRows() {
  return /** @type {HTMLTableRowElement[]} */ (Array.from($('module-browser-list').children));
}
/** @param {number} i the catalog row to select, or -1 */
function moduleBrowserSelectRow(i) {
  moduleBrowserRow = i;
  for (const row of moduleBrowserRows()) {
    const selected = Number(row.dataset.index) === i;
    row.setAttribute('aria-selected', String(selected));
    if (selected) row.scrollIntoView({block: 'nearest'});
  }
  const m = i >= 0 && moduleCatalog ? moduleCatalog[i] : null;
  $('module-browser-details').textContent = m ? text('module_details', i) : '';
  const manual = $('module-browser-manual');
  manual.hidden = !(m && m.manual_url);
  if (m && m.manual_url) {
    manual.href = m.manual_url;
    /* literature.hpcalc.org's manual when there is one, else the module's page on hp41.org,
       or its manual on systemyde.com or calc.fjk.ch */
    const site = new URL(m.manual_url).hostname.replace(/^www\./, '');
    manual.textContent = site === 'literature.hpcalc.org' ? 'Manual: ' + m.manual + ' (literature.hpcalc.org)' :
      'Open manual (' + site + ')';
  }
  /* a module of hp41.org's list with no file yet: shown, not selectable */
  $('module-browser-select').disabled = !(m && m.available);
}
function moduleBrowserFill() {
  const list = $('module-browser-list');
  const filter = parseInt($('module-browser-filter').value, 10);
  const search = $('module-browser-search').value;
  list.replaceChildren();
  let keep = -1, first = -1;
  (moduleCatalog || []).forEach((m, i) => {
    if (!withStr(search, s => cCall('module_browser_shows', i, filter, s))) return;
    const row = document.createElement('tr');
    row.dataset.index = String(i);
    if (!m.available) row.classList.add('unavailable');
    for (const value of [m.name, m.author, m.date, m.description]) {
      const cell = document.createElement('td');
      cell.textContent = value;
      row.appendChild(cell);
    }
    row.onclick = () => moduleBrowserSelectRow(i);
    row.ondblclick = () => { moduleBrowserSelectRow(i); moduleBrowserChoose(); };
    list.appendChild(row);
    if (first < 0) first = i;
    if (i === moduleBrowserRow) keep = i;
  });
  moduleBrowserSelectRow(keep >= 0 ? keep : first);
}
function openModuleBrowser() {
  if (!currentModel) return;
  if (!moduleCatalog) moduleCatalog = /** @type {ModuleInfo[]} */ (JSON.parse(text('module_catalog')));
  moduleBrowserPort = parseInt($('module-port').value, 10) || 1;
  $('module-browser-filter').value = '2';
  $('module-browser-search').value = '';
  moduleBrowserRow = -1;
  moduleBrowserFill();
  $('module-browser').showModal();
  $('module-browser-rows').focus();
}
/* Select: the module goes in the port's list, picked, and is the most recent. */
function moduleBrowserChoose() {
  const m = moduleBrowserRow >= 0 && moduleCatalog ? moduleCatalog[moduleBrowserRow] : null;
  if (!m || !m.available) return;
  moduleRecentUse(m.file);
  moduleBrowserPick = {port: moduleBrowserPort, file: m.file, generation: modelGeneration};
  $('module-browser').close();
  $('module-port').value = String(moduleBrowserPort);
  fillModuleSelect(m.file);
  note(m.name + ' is picked for port ' + moduleBrowserPort + ': Plug in puts it there.');
  $('module-load').focus();
}
/* The splitter between the list and the details: the list's share of their
 * height, 0.1 to 0.9, set by dragging (pointer events, so touch too) or by
 * Up and Down, and remembered. */
/** @param {number} share @param {boolean} [save] */
function moduleBrowserSplit(share, save) {
  const value = Math.min(0.9, Math.max(0.1, share));
  $('module-browser').style.setProperty('--module-split', value.toFixed(3));
  $('module-browser-splitter').setAttribute('aria-valuenow', String(Math.round(value * 100)));
  if (save) writePreference(MODULE_SPLIT_KEY, value.toFixed(3));
  return value;
}
moduleBrowserSplit(parseFloat(readPreference(MODULE_SPLIT_KEY) || '') || 0.56);
{
  const splitter = $('module-browser-splitter');
  /** @type {{y: number, list: number, both: number} | null} */
  let drag = null;
  /* the panes' CSS heights, which add up to --module-panes */
  const height = (/** @type {string} */ id) => parseFloat(surface.getComputedStyle($(id)).height) || 0;
  splitter.addEventListener('pointerdown', (/** @type {PointerEvent} */ event) => {
    const list = height('module-browser-rows');
    drag = {y: event.clientY, list, both: list + height('module-browser-details')};
    splitter.setPointerCapture(event.pointerId);
    event.preventDefault();
  });
  splitter.addEventListener('pointermove', (/** @type {PointerEvent} */ event) => {
    if (drag && drag.both > 0) moduleBrowserSplit((drag.list + event.clientY - drag.y) / drag.both);
  });
  const end = () => {
    if (!drag) return;
    drag = null;
    const share = parseFloat($('module-browser').style.getPropertyValue('--module-split'));
    if (share) moduleBrowserSplit(share, true);
  };
  splitter.addEventListener('pointerup', end);
  splitter.addEventListener('pointercancel', end);
  splitter.addEventListener('keydown', (/** @type {KeyboardEvent} */ event) => {
    if (event.key !== 'ArrowUp' && event.key !== 'ArrowDown') return;
    const share = parseFloat($('module-browser').style.getPropertyValue('--module-split')) || 0.56;
    moduleBrowserSplit(share + (event.key === 'ArrowDown' ? 0.05 : -0.05), true);
    event.preventDefault();
    event.stopPropagation();   /* not the rows' Up and Down */
  });
}
$('module-browser-filter').addEventListener('change', moduleBrowserFill);
$('module-browser-search').addEventListener('input', moduleBrowserFill);
$('module-browser-select').onclick = moduleBrowserChoose;
$('module-browser-cancel').onclick = () => $('module-browser').close();
/* Up and Down move through the rows, Enter selects; Escape closes the dialog. */
$('module-browser').addEventListener('keydown', (/** @type {KeyboardEvent} */ event) => {
  if (event.key !== 'ArrowDown' && event.key !== 'ArrowUp' && event.key !== 'Enter') return;
  if (event.target instanceof HTMLSelectElement || event.target instanceof HTMLButtonElement ||
      event.target instanceof HTMLAnchorElement) return;
  const rows = moduleBrowserRows().map(row => Number(row.dataset.index));
  if (event.key === 'Enter') { moduleBrowserChoose(); event.preventDefault(); return; }
  if (!rows.length) return;
  const at = rows.indexOf(moduleBrowserRow);
  const next = event.key === 'ArrowDown' ? Math.min(rows.length - 1, at + 1) : Math.max(0, at - 1);
  moduleBrowserSelectRow(rows[next]);
  event.preventDefault();
});
/* Keep confirmation with the ports. Its expiry must not move an adjacent
 * tool, such as the Wand opened just after plugging in its module. */
function moduleInstalled(message) {
  const field = $('module-load').closest('fieldset');
  note(message, field.offsetWidth ? field : $('toasts'));
}
$('module-load').onclick = async () => {
  const name = $('module-select').value;
  if (!currentModel || !name) return;
  const generation = modelGeneration;
  const data = await fetchModule(name);
  if (generation !== modelGeneration) {
    note('Calculator changed while fetching ' + name + '; not loaded.');
    return;
  }
  if (!data) {
    note('Module ' + name + ' is not available.');
    return;
  }
  if (!await resolveRegisterDrafts('loading a module') || generation !== modelGeneration) return;
  const port = parseInt($('module-port').value, 10);
  const done = await plugModule(name, data, generation);
  if (done) {
    /* a third-party module used: the most recent in the list */
    moduleRecentUse(name);
    if (moduleBrowserPick && moduleBrowserPick.port === port) moduleBrowserPick = null;
    fillModuleSelect();
    moduleInstalled(done);
  }
};

$('hp41-data-read').onclick = async () => {
  const generation = modelGeneration;
  const file = await pickModelFile('.xml');
  if (!file || generation !== modelGeneration) return;
  const result = withStaged(file.name, file.data,
    p => cStr(p, path => text('hp41_data_track', path, 0)));
  $('files-out').textContent = result.slice(1);
};
$('hp41-data-write').onclick = () => {
  let result = '';
  const bytes = stagedResult('data-track.xml', p => cStr(p, path => {
    result = text('hp41_data_track', path, 1);
    return result[0] === '1';
  }));
  if (bytes) download('data-track.xml', bytes, 'application/xml');
  $('files-out').textContent = result.slice(1);
};

/* A .ROM image picked with "From file…" is converted to a module
 * file (native/hp41_rom.h) in ROM_MODULES, the page's file system for this
 * session, and then plugged in as an uploaded .MOD is. When the image does
 * not say whether its pages are separate pages or banks, the page asks.
 * Resolves to {name, data} of the module file, or null when nothing is to be
 * loaded (refused, or the question cancelled). */
const ROM_MODULES = '/ConvertedROMs';
async function convertRom(/** @type {{name: string, data: Uint8Array}} */ file, /** @type {number} */ generation) {
  try { M.FS.mkdirTree(ROM_MODULES); } catch (e) { /* exists */ }
  for (let hint = 0; ;) {
    const result = withStaged(file.name, file.data,
      path => cStr(path, p => cStr(file.name, n => cStr(ROM_MODULES, d => cCall('rom_convert', p, n, d, hint)))));
    const message = text('module_message');
    if (result === 1)
      return {name: message.slice(message.lastIndexOf('/') + 1), data: M.FS.readFile(message)};
    if (result === 2 && !hint) {
      const [question, pages, banks] = message.split('\n');
      const answer = await confirmAction('Load ' + file.name, question,
        [{id: 'rom-pages', label: pages, value: 1}, {id: 'rom-banks', label: banks, value: 2}]);
      if (!answer || generation !== modelGeneration) return null;
      hint = answer;
      continue;
    }
    await moduleRefused('Cannot load ' + file.name, message);
    return null;
  }
}
$('module-upload').onclick = async () => {
  const picked = await pickModelFile('.mod,.mod1,.bin,.rom');
  if (!picked || !currentModel)
    return;
  const generation = modelGeneration;
  if (!await resolveRegisterDrafts('loading a module') || generation !== modelGeneration) return;
  const file = /\.rom$/i.test(picked.name) ? await convertRom(picked, generation) : picked;
  if (!file || generation !== modelGeneration) return;
  const done = await plugModule(file.name, file.data, generation);
  if (done) moduleInstalled(done);
};

$('module-remove').onclick = async () => {
  if (!await resolveRegisterDrafts('removing a module')) return;
  const generation = modelGeneration;
  const port = parseInt($('module-port').value, 10);
  const preview = modulePreview(MODULE_REMOVE, port, 0, null);
  if (!preview.ok) { await moduleRefused('Cannot remove port ' + port + "'s module", preview.text); return; }
  if (!await confirmAction('Remove ' + modulePorts()[port - 1] + ' from port ' + port + '?',
      preview.text + '\n\n' + POWER_CYCLE,
      [{id: 'confirm-module', label: 'Remove', value: true}]) || generation !== modelGeneration) return;
  if (cCall('module_remove_checked', port)) {
    note('Port ' + port + ' is empty.');
    refreshCapabilities();
  } else
    await moduleRefused('Cannot remove port ' + port + "'s module", text('module_message'));
};

/* Module order with physical-port placement (see
 * doc/native/v41-module-configuration.md). */
async function moveModule(delta) {
  if (!await resolveRegisterDrafts('reordering modules')) return;
  const generation = modelGeneration;
  const port = parseInt($('module-port').value, 10), to = port + delta;
  if (to < 1 || to > 4) {
    note('Cannot move this module: port ' + port + ' is at the end. Nothing changed.');
    return;
  }
  const preview = modulePreview(MODULE_MOVE, port, to, null);
  if (!preview.ok) { await moduleRefused('Cannot move this module', preview.text); return; }
  const ports = modulePorts();
  if (!await confirmAction('Move ' + ports[port - 1] + ' from port ' + port + ' to port ' + to +
      (ports[to - 1] ? ' (it swaps with ' + ports[to - 1] + ')' : '') + '?',
      preview.text + '\n\n' + POWER_CYCLE,
      [{id: 'confirm-module', label: 'Move', value: true}]) || generation !== modelGeneration) return;
  if (cCall('module_move_to', port, to)) {
    $('module-port').value = String(to);
    note('Module moved to port ' + to + '.');
    refreshCapabilities();
  } else
    await moduleRefused('Cannot move this module', text('module_message'));
}
$('module-up').onclick = () => moveModule(-1);
$('module-down').onclick = () => moveModule(1);

$('hp41-new').onclick = async () => {
  const generation = modelGeneration;
  if (!await allowToolSwitch(generation, {clearing: true})) return;
  const choice = await confirmAction('Start a new HP-41 session?',
    'Calculator memory will be cleared. Remove the plug-in modules too?',
    [{id: 'confirm-new-keep', label: 'Clear memory, keep modules', value: 'keep'},
     {id: 'confirm-new-remove', label: 'Clear memory and remove modules', value: 'remove'}]);
  if (!choice || generation !== modelGeneration) return;
  const remove = choice === 'remove';
  if (cCall('hp41_new', remove ? 1 : 0)) {
    note('New HP-41 session' + (remove ? '; plug-in modules removed.' : '; plug-in modules kept.'));
    ++modelGeneration;
    followCalculator();
  } else
    note('Cannot start a new session: a module file is unavailable. Nothing changed.');
};

$('dump-import').onclick = async () => {
  const generation = modelGeneration;
  const file = await pickModelFile('.dmp,.bin');
  if (!file || !currentModel)
    return;
  const ok = await importOverFront(generation, 'The dump replaces it.', () => withStaged(file.name, file.data,
    (p) => cStr(p, (q) => cCall('dump_import', q))));
  if (ok === undefined) return;
  note(ok ? 'Dump imported; press ON.'
          : 'Dump import rejected; calculator unchanged.');
};

$('dump-export').onclick = () => {
  const bytes = stagedResult('calculator.dmp',
    (p) => cStr(p, (q) => cCall('dump_export', q)));
  if (!bytes) {
    note('Dump export failed.');
    return;
  }
  download(currentModel + '.dmp', bytes);
};

/* Each export gets its own directory: native exporters can reuse existing
 * sidecars, so collecting only newly created files in /stage loses dependencies.
 * ZIP imports retain their sidecars separately for subsequent state restores. */
let exportSerial = 0;
$('lod-export').onclick = () => {
  if (!currentModel) return;
  const dir = '/exports/' + (++exportSerial);
  M.FS.mkdirTree(dir);
  try {
    if (!cStr(dir + '/calculator.lod', p => cCall('lod_export', p))) {
      note('LOD export failed.');
      return;
    }
    const files = M.FS.readdir(dir).filter(name => name !== '.' && name !== '..')
      .map(name => ({name, data: M.FS.readFile(dir + '/' + name)}));
    download(currentModel + '-lod.zip', zipCreate(files), 'application/zip');
    note('Exported LOD bundle with ' + (files.length - 1) + ' module sidecar(s).');
  } catch (error) {
    note('LOD bundle failed: ' + error.message);
  } finally {
    for (const name of M.FS.readdir(dir))
      if (name !== '.' && name !== '..') stageUnlink(dir + '/' + name);
    M.FS.rmdir(dir);
  }
};

$('lod-import').onclick = async () => {
  const generation = modelGeneration;
  const file = await pickModelFile('.lod,.zip');
  if (!file || !currentModel)
    return;
  const isZip = file.data.length > 4 && file.data[0] === 0x50 &&
      file.data[1] === 0x4b && file.data[2] === 0x03 && file.data[3] === 0x04;
  if (isZip) {
    let entries;
    try {
      /* A bundle zipped by hand can have its files in a folder; the Mac adds hidden ones. */
      entries = (await zipExtract(file.data))
        .map(entry => ({name: entry.name.replace(/^.*[/\\]/, ''), data: entry.data}))
        .filter(entry => !entry.name.startsWith('.'));
    } catch (error) {
      note('ZIP rejected: ' + error.message);
      return;
    }
    /* Decompression awaited: the calculator may have changed while the
     * bundle inflated; never apply it to the newer selection. */
    if (generation !== modelGeneration) {
      note('Calculator changed while extracting the bundle; not applied.');
      return;
    }
    try {
      const lods = entries.filter(entry => /\.lod$/i.test(entry.name));
      if (lods.length !== 1) throw new Error('ZIP must contain exactly one LOD document.');
      const ok = await importOverFront(generation, 'The configuration replaces it.', () => retainDependencies(entries, dir =>
        cStr(dir + '/' + lods[0].name, p => cCall('lod_import', p))));
      if (ok === undefined) return;
      note(ok ? 'LOD bundle imported.' : 'LOD import rejected; calculator unchanged.' + lodReason());
      if (ok) showStateNotice('V41 configuration imported');
    } catch (error) { note('ZIP rejected: ' + error.message); }
    return;
  }
  const ok = await importOverFront(generation, 'The configuration replaces it.', () => withStaged(file.name, file.data,
    (p) => cStr(p, (q) => cCall('lod_import', q))));
  if (ok === undefined) return;
  note(ok ? 'LOD imported.'
          : 'LOD import rejected; calculator unchanged.' + lodReason());
  if (ok) showStateNotice('V41 configuration imported');
};

function lodReason() {
  const reason = text('lod_error');
  return reason ? ' ' + reason : '';
}

/* ---- Cards panel ----------------------------------------------------- */

const cardLibraries = [];
/* Values come from the authoritative native/card_catalog_limits.h. */
function cardLimits() {
  const values = Array.from({length: 7}, (_, i) => cCall('library_limit', i));
  if (values.some(v => !Number.isSafeInteger(v) || v <= 0)) throw new Error('Card capacity policy unavailable.');
  const [cards, collections, totalCards, bytes, totalBytes, fileBytes, files] = values;
  return {cards, collections, totalCards, bytes, totalBytes, fileBytes, files};
}
function stagedLibraryBytes(lib) {
  return lib.files.reduce((total, name) => total + M.FS.stat(lib.dir + '/' + name).size, 0);
}
function cardAdmission(collections, cards, bytes) {
  const limits = cardLimits();
  if (cardLibraries.length + collections > limits.collections)
    throw new Error('Session limit: ' + limits.collections + ' collections.');
  if (allCards().length + cards > limits.totalCards)
    throw new Error('Session limit: ' + limits.totalCards + ' cards.');
  if (cardLibraries.reduce((total, lib) => total + stagedLibraryBytes(lib), 0) + bytes > limits.totalBytes)
    throw new Error('Session staged-file limit: ' + limits.totalBytes / (1024 * 1024) + ' MiB.');
}
function libraryFileBytes(files) {
  const limits = cardLimits();
  if (!Array.isArray(files) || files.length > limits.files) throw new Error('Card Library file-count limit exceeded.');
  let total = 0;
  for (const file of files) {
    if (!(file.data instanceof Uint8Array) || file.data.length > limits.fileBytes ||
        (total += file.data.length) > limits.bytes) throw new Error('Card Library exceeds size limit.');
  }
  return total;
}
let librarySerial = 0;
let selectedCard = null;
let activeCard = null;
const cardKeys = ['A', 'B', 'C', 'D', 'E'];
/* Separate database: card persistence never changes calculator state stores. */
let cardStoreQueue = Promise.resolve(true);
function cardDatabase() {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open('nonpareil-card-libraries', 1);
    request.onupgradeneeded = () => request.result.createObjectStore('libraries');
    request.onsuccess = () => resolve(request.result);
    request.onerror = () => reject(request.error);
    request.onblocked = () => reject(new Error('Card storage blocked.'));
  });
}
// Saved libraries keep their order. Imported libraries with the same ZIP
// filename are independent, while a bundled collection has a shared stable key.
function bundledLibraryKey(id) { return 'pac:' + id; }
function cardLabelKey(pac, id) { return JSON.stringify([pac, id]); }

function mergeManifestLabels(files, edits) {
  if (!Object.keys(edits).length) return files;
  const manifest = files.find(f => f.name === 'manifest.xml');
  const xml = new DOMParser().parseFromString(new TextDecoder().decode(manifest.data), 'application/xml');
  if (xml.querySelector('parsererror')) throw new Error('Invalid saved card manifest.');
  for (const card of xml.querySelectorAll('library > card')) {
    const key = cardLabelKey(card.querySelector('pac')?.textContent, card.querySelector('id')?.textContent);
    const labels = edits[key];
    if (!labels) continue;
    for (const node of card.querySelectorAll('label')) node.remove();
    cardKeys.forEach((letter, i) => {
      const node = xml.createElement('label');
      node.setAttribute('key', letter);
      node.textContent = labels[i];
      card.appendChild(node);
    });
  }
  const data = new TextEncoder().encode(new XMLSerializer().serializeToString(xml));
  return files.map(f => f === manifest ? {name: f.name, data} : f);
}
function persistCardLibraries(libraries, editedCard = null) {
  let changes;
  const failed = error => {
    // Keep the staged files and selection, so even a failed snapshot can be exported.
    const advice = libraries.some(lib => lib.storageKey?.startsWith('pac:')) ?
      'The bundled cards are available in this tab.' : 'Use Export my library ZIP to keep a copy.';
    cardMessage('Card library was not saved. ' + advice + (error?.message ? ' ' + error.message : ''));
    return false;
  };
  const edits = editedCard && {[cardLabelKey(editedCard.pac, editedCard.id)]: editedCard.labels.slice()};
  try { changes = libraries.map(lib => {
    if (!lib.storageKey) lib.storageKey = 'import:' + Date.now().toString(36) + '-' + Math.random().toString(36).slice(2);
    return {source: lib.source, key: lib.storageKey, files: exportLibrary(lib), count: lib.cards.length,
      overrides: {...lib.labelEdits}, packageVersion: lib.packageVersion};
  }); }
  catch (error) { return failed(error); }
  cardMessage('Saving card library…');
  const save = cardStoreQueue.then(async () => {
    const db = await cardDatabase();
    try {
      await new Promise((resolve, reject) => {
        const tx = db.transaction('libraries', 'readwrite');
        const store = tx.objectStore('libraries');
        const request = store.get('snapshot');
        request.onsuccess = () => {
          try {
            const saved = request.result || [];
            for (const change of changes) {
              const i = saved.findIndex(r => r.key === change.key);
              if (i < 0) saved.push(change);
              else {
                const prior = saved[i];
                const overrides = {...prior.overrides};
                if (edits) {
                  prior.files = mergeManifestLabels(prior.files, edits);
                  prior.overrides = {...overrides, ...edits};
                } else {
                  change.overrides = {...change.overrides, ...overrides};
                  change.files = mergeManifestLabels(change.files, change.overrides);
                  saved[i] = change;
                }
              }
            }
            const limits = cardLimits();
            if (saved.length > limits.collections ||
                saved.reduce((n, r) => n + libraryFileBytes(r.files), 0) > limits.totalBytes ||
                saved.reduce((n, r) => n + r.count, 0) > limits.totalCards)
              throw new Error('Combined saved collections exceed card limits.');
            store.put(saved, 'snapshot');
          } catch (error) { reject(error); tx.abort(); }
        };
        tx.oncomplete = resolve;
        tx.onerror = tx.onabort = () => reject(tx.error || new Error('Card storage failed.'));
      });
    } finally { db.close(); }
    // Do not announce success over the next pending save.
    return cardStoreQueue === save;
  }).catch(failed);
  cardStoreQueue = save;
  return save;
}
async function restoreCardLibraries() {
  const restored = [];
  let rollbackView = null;
  try {
    const db = await cardDatabase();
    const snapshot = await new Promise((resolve, reject) => {
      const request = db.transaction('libraries').objectStore('libraries').get('snapshot');
      request.onsuccess = () => resolve(request.result || []);
      request.onerror = () => reject(request.error);
    }).finally(() => db.close());
    if (!Array.isArray(snapshot)) throw new Error('Invalid saved library snapshot.');
    cardAdmission(snapshot.length, 0, 0);
    const bytes = snapshot.reduce((total, saved) => total + libraryFileBytes(saved.files), 0);
    cardAdmission(snapshot.length, 0, bytes);
    for (const saved of snapshot) {
      const lib = installLibrary(saved.files, saved.source, null, false);
      lib.storageKey = saved.key;
      lib.packageVersion = saved.packageVersion;
      lib.labelEdits = saved.overrides || {};
      restored.push(lib);
    }
    rollbackView = cardViewCheckpoint();
    refreshLibrary();
  } catch (error) {
    for (const lib of restored) {
      cardLibraries.splice(cardLibraries.indexOf(lib), 1);
      cCall('library_close', lib.handle);
      removeLibraryFiles(lib.dir, lib.files.map(name => ({name})));
    }
    if (rollbackView) rollbackView();
    cardMessage('Saved cards not restored: ' + error.message + ' Existing libraries and saved snapshot preserved.');
  }
}
function cardMessage(message) { $('card-out').textContent = message; }
function cardFields(lib, index) {
  const fields = Array.from({length: 14}, (_, f) => text('library_field', lib.handle, index, f));
  /* name: the card side as printed (np_card_display_name):
   * "BD1-04A" for side 1, "BD1-04A-2" for side 2; the id stays the key. */
  return {lib, index, pac: fields[0], pacName: fields[12] || fields[0], id: fields[1], title: fields[2], file: fields[3],
    provenance: fields[4], model: fields[5], labels: fields.slice(6, 11), name: fields[11] || fields[1],
    pacSearchName: fields[13]};
}
function allCards() { return cardLibraries.flatMap(lib => lib.cards); }
function cardIdentity(card) { return card.lib.serial + ':' + card.index; }
function restoreInsertedCard(preferred = null, state = null) {
  const flags = cCall('card_flags');
  if (!flags) return;
  const fields = Array.from({length: 11}, (_, i) => text('card_field', i));
  const [title, name, a, b, c, d, e, pac, id, file, sourceModel] = fields;
  // Several libraries may contain the same card side and different artwork.
  const savedKey = state && new DOMParser().parseFromString(new TextDecoder().decode(state),
    'application/xml').documentElement.getAttribute('web-card-library');
  const key = preferred?.lib?.storageKey || preferred?.importKey || savedKey;
  const importKey = key?.startsWith('import:') ? key : null;
  const matches = row => row.pac === pac && row.id === id && row.file === file;
  const entry = preferred?.lib && matches(preferred) && cardCanShow(preferred) ? preferred :
    allCards().find(row => (!importKey || row.lib.storageKey === importKey) && matches(row) && cardCanShow(row));
  activeCard = {...entry, importKey, title, name, labels: [a,b,c,d,e], pac, id, file, model: currentModel,
    sourceModel, clipped: (flags >> 1) & 3, labelled: !!(flags & 8)};
  cardPictureText = false;
  if (!entry && !importKey && id && !activeCard.labelled && bundledCardInventory)
    attachRestoredCardArt(activeCard, matches);
}
async function attachRestoredCardArt(card, matches) {
  try {
    const collection = bundledCardCollections().find(group => group.cards.some(matches));
    if (!collection) return;
    const lib = await loadBundledCollection(collection);
    const entry = lib.cards.find(row => matches(row) && cardCanShow(row));
    if (activeCard !== card || !entry) return;
    activeCard = {...card, lib, index: entry.index};
    showActiveCard();
  } catch (_) { /* Keep the state's own lettering when the pac is unavailable. */ }
}
function showActiveCard() {
  const strip = $('card-label-strip');
  strip.replaceChildren();
  strip.hidden = !activeCard || activeCard.model.split('/').indexOf(currentModel) < 0;
  $('library-eject').disabled = strip.hidden;
  $('card-blank').textContent = strip.hidden ? 'Insert blank card' : 'Remove card';
  $('card-record').disabled = strip.hidden || !(cCall('card_flags') & 16);
  $('card-label').disabled = strip.hidden || !cCall('card_flags');
  cardBandCache = null;
  drawFace();
  if (strip.hidden) return;
  const heading = document.createElement('strong');
  heading.textContent = activeCard.title + (activeCard.name ? ' [' + activeCard.name + ']' : '');
  strip.appendChild(heading);
  for (let i = 0; i < 5; i++) {
    const cell = document.createElement('span');
    const key = document.createElement('b');
    key.textContent = cardKeys[i];
    cell.append(key, document.createTextNode(activeCard.labels[i] || '—'));
    strip.appendChild(cell);
  }
}
function editableCardLabel(text) {
  // Older 67/97 libraries separate the shifted row with "; f:".
  return text.includes('\n') ? text : text.replace('; f:', '\nf:');
}
function cardLineHint(model) {
  return 'A–E labels allow ' + (model === '65' ? 3 : 2) + ' lines each. Press Enter for a new line.';
}
let hp41CardCheck = null;

function cancelHp41CardCheck() {
  hp41CardCheck?.worker?.terminate();
  hp41CardCheck = null;
}

function ownedHp41Check(card) {
  const reader = text('library_hp41_reader');
  if (!reader) return null;
  if (hp41CardCheck?.card === card && hp41CardCheck.reader === reader &&
      hp41CardCheck.generation === modelGeneration) return hp41CardCheck;
  cancelHp41CardCheck();
  const check = {card, reader, generation: modelGeneration, pending: true, proof: '', worker: null};
  hp41CardCheck = check;
  validateHp41Card(check);
  return check;
}

async function validateHp41Card(check) {
  const finish = proof => {
    check.worker?.terminate();
    check.worker = null;
    if (check !== hp41CardCheck || check.card !== selectedCard ||
        check.generation !== modelGeneration || check.reader !== text('library_hp41_reader')) return;
    check.proof = proof;
    check.pending = false;
    showCardSelection();
  };
  try {
    const model = currentModel;
    const skin = manifestEntry(model).adaptive.variant;
    await Promise.all([stageReaderSource('67'), stageFace(model, skin)]);
    if (check !== hp41CardCheck || check.generation !== modelGeneration) return;
    const card = text('library_hp41_file', check.card.lib.handle, check.card.index);
    const sourceSkin = manifestEntry('67').adaptive.variant;
    const target = skinDirectory(model, skin);
    const dirs = [target, skinDirectory('67', sourceSkin), '/calculators/' + model, '/calculators/67'];
    const paths = new Set([card, check.reader]);
    for (const dir of dirs)
      for (const name of M.FS.readdir(dir))
        if (name !== '.' && name !== '..' && M.FS.isFile(M.FS.stat(dir + '/' + name).mode))
          paths.add(dir + '/' + name);
    const files = [...paths].map(path => [path, M.FS.readFile(path)]);
    check.worker = new Worker(assetRequest('card-reader-worker.js').url);
    check.worker.onmessage = event => finish(event.data);
    check.worker.onerror = () => finish('\rThe card reader preview could not start.');
    check.worker.postMessage({files, kml: target + '/' + model + '.kml', reader: check.reader, card,
      glue: assetRequest('nonpareil_js.js').url, wasm: assetRequest('nonpareil_js.wasm').url});
  } catch {
    finish('\rThe card reader preview could not start.');
  }
}

function showCardSelection() {
  const own = !!selectedCard && !selectedCard.lib.storageKey?.startsWith('pac:');
  $('library-export').disabled = !own;
  $('library-export').title = own ? 'Save a copy of this library, with its recorded card data' :
    'Bundled pacs ship with Nonpareil+; export is for your own libraries (imported, or added from a card snapshot)';
  showCardAction();
  showCardPreview();
}

let hp41CardEnvironment = '';
let hp41CardRefresh = 0;
function showCardAction() {
  const load = $('library-load');
  const native = !!selectedCard && cardFitsModel(selectedCard);
  const hp41 = currentModel?.startsWith('41');
  const bundled = selectedCard?.lib.storageKey?.startsWith('pac:');
  const owned = hp41 && selectedCard?.model === '65' && !bundled && cCall('has_hp41_card');
  if (!owned) cancelHp41CardCheck();
  const check = owned ? ownedHp41Check(selectedCard) : null;
  const offer = selectedCard && (hp41 || translationCandidate(selectedCard)) && !check?.pending ?
    translationOffer(selectedCard, check?.proof) : null;
  const translate = hp41 && selectedCard ?
    cCall('library_is_program', selectedCard.lib.handle, selectedCard.index) : !!offer?.ticket;
  const ready = hp41 ? offer?.status === 'R' : native || !!offer?.ticket;
  load.textContent = check?.pending ? 'Validating...' : offer?.status === 'I' ||
    (!hp41 && selectedCard && !ready) ? 'Incompatible' : translate ? 'Translate card' : 'Load card';
  load.disabled = !ready;
  load.title = offer?.detail || (selectedCard && !ready && !check?.pending ?
    'This card is incompatible with the current calculator.' : '');
  const card = selectedCard;
  $('library-detail').textContent = card ?
    card.name + ' · ' + card.title + '\nHP-' + card.model + '\n' + card.provenance +
      (load.disabled && load.title ? '\n' + load.title : '') : 'Select a card.';
  $('library-show').disabled = !cardCanShow(selectedCard);

  if (hp41 && selectedCard) {
    hp41CardEnvironment = text('library_hp41_environment');
    if (!hp41CardRefresh) hp41CardRefresh = window.setInterval(() => {
      if (currentModel?.startsWith('41') && selectedCard &&
          $('tab-cards').classList.contains('active') &&
          text('library_hp41_environment') !== hp41CardEnvironment)
        showCardAction();
    }, 500);
  } else {
    window.clearInterval(hp41CardRefresh);
    hp41CardRefresh = 0;
  }
}
function selectLibraryCard() {
  const next = allCards().find(c => cardIdentity(c) === $('library-list').value) || null;
  if (next === selectedCard) return;
  cancelHp41CardCheck();
  selectedCard = next;
  $('library-list').value = next ? cardIdentity(next) : '';
  showCardSelection();
}
/* Like the Win32 library, list only the cards this
 * calculator can read unless "All models" is ticked. */
function cardFitsModel(card) {
  return !!currentModel && (card.model.split('/').includes(currentModel) ||
    (card.model === '67/97' && !!cCall('has_hp41_card')));
}
function translationCandidate(card) {
  return card?.model === '65' && (currentModel === '67' || currentModel === '97' || currentModel?.startsWith('41'));
}
function cardCanShow(card) {
  return !!card && !currentModel?.startsWith('41') && (cardFitsModel(card) || translationCandidate(card));
}
function translationOffer(card, proof = '') {
  const bundled = card.lib.storageKey?.startsWith('pac:') ? 1 : 0;
  const response = currentModel?.startsWith('41') ?
    withStr(proof, ptr => text('library_hp41_offer', card.lib.handle, card.index, bundled, ptr)) :
    text('library_translation', card.lib.handle, card.index, bundled);
  const separator = response.indexOf('\n');
  const hp41 = currentModel?.startsWith('41');
  return {bundled, status: hp41 ? response[0] : '',
    ticket: response.slice(hp41 ? 1 : 0, separator), detail: response.slice(separator + 1)};
}
/* 130: one name per pac, and cards in natural order by printed name within it. */
const cardCollator = new Intl.Collator('en', {numeric: true});
function refreshLibrary() {
  const previous = selectedCard && cardIdentity(selectedCard);
  const everyModel = $('library-all-models').checked;
  const catalog = allCards();
  const pacLabels = new Map();
  const pacLabel = card => {
    if (everyModel) return card.pacName;
    const key = card.lib.handle + ':' + card.model + ':' + card.pac;
    if (!pacLabels.has(key)) pacLabels.set(key, text('library_pac_label', card.lib.handle, card.index));
    return pacLabels.get(key);
  };
  const usable = everyModel ? catalog : catalog.filter(c =>
    (currentModel?.startsWith('41') || cardFitsModel(c) || translationCandidate(c)) && pacLabel(c));
  const pac = $('library-pac').value;
  const pacs = [...new Map(usable.map(c => [c.pac, pacLabel(c)])).entries()]
    .sort((a, b) => cardCollator.compare(a[1], b[1]));
  $('library-pac').replaceChildren(new Option('All pacs', ''), ...pacs.map(([id, name]) => new Option(name, id)));
  $('library-pac').value = pacs.some(([id]) => id === pac) ? pac : '';
  const query = $('library-search').value.trim().toLowerCase();
  const cards = usable.filter(c => (!$('library-pac').value || c.pac === $('library-pac').value) &&
    (c.pacName + ' ' + c.pacSearchName + ' ' + c.id + ' ' + c.name + ' ' + c.title).toLowerCase().includes(query))
    .sort((a, b) => cardCollator.compare(pacLabel(a), pacLabel(b)) ||
      cardCollator.compare(a.name, b.name) || cardCollator.compare(a.id, b.id));
  $('library-list').replaceChildren(...cards.map(c => new Option(
    pacLabel(c) + ' · ' + c.name + ' — ' + c.title + (everyModel ? ' (HP-' + c.model + ')' : ''), cardIdentity(c))));
  if (cards.some(c => cardIdentity(c) === previous)) $('library-list').value = previous;
  $('library-count').textContent = cards.length + ' shown / ' + catalog.length + ' cards' +
    (!everyModel && catalog.length && !usable.length ?
      ' (none for this calculator; tick All models to see every card)' : '');
  /* A card another model reads is not kept selected after a model change. */
  if (selectedCard && !everyModel && (!pacLabel(selectedCard) ||
      (!cardFitsModel(selectedCard) && !translationCandidate(selectedCard)))) {
    selectedCard = null;
    showCardSelection();
  }
  if (!selectedCard && cards.length) {
    selectedCard = cards[0];
    $('library-list').value = cardIdentity(selectedCard);
    showCardSelection();
  } else {
    $('library-list').value = selectedCard ? cardIdentity(selectedCard) : '';
    showCardSelection();
  }
  showActiveCard();
}
$('library-list').onchange = selectLibraryCard;
$('library-pac').onchange = refreshLibrary;
$('library-all-models').onchange = refreshLibrary;
$('library-search').oninput = refreshLibrary;
/* Refresh can fail after changing several controls. Keep the existing view
 * bound to its original libraries until publication and refresh both succeed. */
function cardViewCheckpoint() {
  const selected = selectedCard, active = activeCard;
  /** @type {[string, any[]][]} */
  const nodes = ['library-list', 'library-pac', 'card-label-strip'].map(id =>
    [id, Array.from($(id).childNodes || [])]);
  const values = ['library-list', 'library-pac', 'library-search'].map(id => [id, $(id).value]);
  const texts = ['library-count', 'library-detail'].map(id => [id, $(id).textContent]);
  const hidden = $('card-label-strip').hidden;
  return () => {
    selectedCard = selected; activeCard = active;
    for (const [id, children] of nodes) $(id).replaceChildren(...children);
    for (const [id, value] of values) $(id).value = value;
    for (const [id, value] of texts) $(id).textContent = value;
    $('card-label-strip').hidden = hidden;
    cardBandCache = null;
    drawFace();
    $('library-eject').disabled = hidden;
  };
}
function removeLibraryFiles(dir, files) {
  for (const file of files) stageUnlink(dir + '/' + file.name);
  try { M.FS.rmdir(dir); } catch (_) { /* owned directory only */ }
}
function installLibrary(files, source, expectedCards = null, refresh = true) {
  const bytes = libraryFileBytes(files);
  cardAdmission(1, 0, bytes);
  const names = new Set();
  for (const f of files) {
    if (!/^[A-Za-z0-9_][A-Za-z0-9_.-]*$/.test(f.name) || names.has(f.name.toLowerCase()))
      throw new Error('Unsafe or duplicate filename: ' + f.name);
    names.add(f.name.toLowerCase());
  }
  if (!files.some(f => f.name === 'manifest.xml')) throw new Error('Library needs manifest.xml.');
  const serial = ++librarySerial;
  const dir = '/card-libraries/' + serial;
  M.FS.mkdirTree(dir);
  let handle = 0, published = null;
  const rollbackView = refresh ? cardViewCheckpoint() : null;
  try {
    for (const f of files) M.FS.writeFile(dir + '/' + f.name, f.data);
    handle = cStr(dir + '/manifest.xml', p => cCall('library_open', p));
    if (!handle) throw new Error(text('library_error') || 'Invalid card manifest.');
    const lib = {handle, serial, dir, source, files: files.map(f => f.name), cards: []};
    lib.cards = Array.from({length: cCall('library_count', handle)}, (_, i) => cardFields(lib, i));
    if (expectedCards && (expectedCards.length !== lib.cards.length ||
        lib.cards.some((card, i) => {
          const expected = expectedCards[i];
          return card.id !== expected.id || card.pac !== expected.pac || card.file !== expected.file ||
            card.model !== (expected.kind === 'hp65-prog' ? '65' : '67/97');
        }))) throw new Error('Card manifest does not match the packaged inventory; regenerate assets.');
    if (lib.cards.length > cardLimits().cards) throw new Error('Per-library card limit exceeded.');
    cardAdmission(1, lib.cards.length, bytes);
    for (const card of lib.cards)
      if (card.file.toLowerCase() === 'manifest.xml' || !files.some(f => f.name === card.file))
        throw new Error('Missing or invalid card data: ' + card.file);
    cardLibraries.push(lib);
    published = lib;
    if (refresh) refreshLibrary();
    return lib;
  } catch (error) {
    if (published) {
      cardLibraries.splice(cardLibraries.indexOf(published), 1);
      if (rollbackView) rollbackView();
    }
    if (handle) cCall('library_close', handle);
    removeLibraryFiles(dir, files);
    throw error;
  }
}
function bundledCardCollections() {
  const inventory = bundledCardInventory;
  if (!inventory)
    throw new Error('Bundled card inventory is missing. Regenerate packaged calculator assets or import a library ZIP.');
  if (inventory.version !== 1 || !Array.isArray(inventory.collections) ||
      !inventory.collections.length || inventory.collections.length > cardLimits().collections)
    throw new Error('Unsupported or invalid bundled card inventory; regenerate packaged assets.');
  const ids = new Set();
  let count = 0;
  const flat = name => typeof name === 'string' && name.length <= 255 &&
    /^[A-Za-z0-9_][A-Za-z0-9_.-]*$/.test(name);
  for (const collection of inventory.collections) {
    if (!collection || !flat(collection.id) || ids.has(collection.id.toLowerCase()) ||
        !Array.isArray(collection.cards) || !collection.cards.length ||
        collection.cards.length > cardLimits().cards ||
        (count += collection.cards.length) > cardLimits().totalCards ||
        !collection.files || typeof collection.files !== 'object' ||
        !Object.hasOwn(collection.files, 'manifest.xml'))
      throw new Error('Invalid or duplicate bundled collection; regenerate packaged assets.');
    ids.add(collection.id.toLowerCase());
    for (const card of collection.cards) {
      if (!card || !flat(card.file) || card.file.toLowerCase() === 'manifest.xml' ||
          typeof card.id !== 'string' || !card.id || typeof card.pac !== 'string' || !card.pac ||
          !['hp65-prog', 'hp67-xml'].includes(card.kind) ||
          !Object.hasOwn(collection.files, card.file))
        throw new Error('Invalid bundled card reference; regenerate packaged assets.');
    }
  }
  return inventory.collections;
}
/* A library restored from browser storage that no longer lists exactly the
 * cards this build packages (an older release's snapshot) is replaced. */
function bundledPackageVersion(collection) {
  return JSON.stringify(Object.keys(collection.files).sort().map(name => [name, collection.files[name]]));
}
function bundledLibraryCurrent(lib, collection) {
  return lib.packageVersion === bundledPackageVersion(collection) && lib.cards.length === collection.cards.length &&
    lib.cards.every((card, i) => card.id === collection.cards[i].id &&
      card.pac === collection.cards[i].pac && card.file === collection.cards[i].file);
}
function bundledLibrariesMissing() {
  if (!bundledCardInventory) return false;
  try {
    return bundledCardCollections().some(collection => !cardLibraries.some(lib =>
      lib.storageKey === bundledLibraryKey(collection.id) && bundledLibraryCurrent(lib, collection)));
  } catch (_) { return false; } /* reported when the button is pressed */
}
function dropLibrary(lib) {
  cardLibraries.splice(cardLibraries.indexOf(lib), 1);
  if (selectedCard && selectedCard.lib === lib) selectedCard = null;
  if (activeCard && activeCard.lib === lib) { activeCard = null; restoreInsertedCard(); }
  cCall('library_close', lib.handle);
  removeLibraryFiles(lib.dir, lib.files.map(name => ({name})));
}
async function fetchBundledLibrary(collection) {
  const manifest = await fetchBinary(cardAssetUrl(collection.id, 'manifest.xml'));
  if (manifest.length > cardLimits().fileBytes) throw new Error('Bundled manifest exceeds size limit.');
  const xml = new DOMParser().parseFromString(new TextDecoder().decode(manifest), 'application/xml');
  if (xml.querySelector('parsererror') || xml.doctype) throw new Error('Invalid bundled manifest.');
  const names = [...new Set([...xml.querySelectorAll('card > file')].map(n => n.textContent))];
  const expectedNames = new Set(collection.cards.map(card => card.file));
  if (names.length > cardLimits().cards || names.length !== expectedNames.size || names.some(name => !expectedNames.has(name)))
    throw new Error('Bundled manifest file references do not match inventory; regenerate assets.');
  let total = manifest.length;
  const files = [{name: 'manifest.xml', data: manifest}];
  if (names.some(name => !/^[A-Za-z0-9_][A-Za-z0-9_.-]*$/.test(name)))
    throw new Error('Unsafe card filename.');
  const contents = await Promise.all(names.map(name => fetchBinary(cardAssetUrl(collection.id, name))));
  names.forEach((name, i) => {
    const data = contents[i];
    if (data.length > cardLimits().fileBytes || (total += data.length) > cardLimits().bytes)
      throw new Error('Bundled Card Library exceeds size limit.');
    files.push({name, data});
  });
  return files;
}
const pendingBundledCollections = new Map();

async function installBundledCollection(collection, key) {
  let files = await fetchBundledLibrary(collection);
  const stale = cardLibraries.filter(l => l.storageKey === key);
  const overrides = Object.assign({}, ...stale.map(l => l.labelEdits || {}));
  files = mergeManifestLabels(files, overrides);
  const lib = installLibrary(files, collection.id, collection.cards, false);
  lib.labelEdits = overrides;
  stale.forEach(dropLibrary);
  lib.packageVersion = bundledPackageVersion(collection);
  lib.storageKey = key;
  return lib;
}

function loadBundledCollection(collection) {
  const key = bundledLibraryKey(collection.id);
  const pending = pendingBundledCollections.get(key);
  if (pending) return pending;
  const existing = cardLibraries.find(l => l.storageKey === key);
  if (existing && bundledLibraryCurrent(existing, collection)) return Promise.resolve(existing);
  const loading = installBundledCollection(collection, key).finally(() => pendingBundledCollections.delete(key));
  pendingBundledCollections.set(key, loading);
  return loading;
}

const STATE_CARD_PATH = 'web-card-path';

function stateWithCardLibrary(bytes) {
  if (!activeCard?.importKey && !activeCard?.lib?.storageKey?.startsWith('pac:')) return bytes;
  const xml = new DOMParser().parseFromString(new TextDecoder().decode(bytes), 'application/xml');
  if (xml.documentElement.localName !== 'state') return bytes;
  if (activeCard.importKey) xml.documentElement.setAttribute('web-card-library', activeCard.importKey);
  else xml.documentElement.setAttribute(STATE_CARD_PATH, cardAssetUrl(activeCard.lib.source, activeCard.file));
  return new TextEncoder().encode(new XMLSerializer().serializeToString(xml));
}

async function restoreStateCard(bytes) {
  if (!bundledCardInventory) return null;
  const xml = new DOMParser().parseFromString(new TextDecoder().decode(bytes), 'application/xml');
  const asset = cardAssetReference(xml.documentElement.getAttribute(STATE_CARD_PATH));
  if (!asset) return null;
  try {
    const collection = bundledCardCollections().find(c => c.id === asset.collection);
    if (!collection?.cards.some(card => card.file === asset.file)) return null;
    const lib = await loadBundledCollection(collection);
    // The state already restored program memory. Restore the card's label and
    // art only, so a later package version cannot overwrite that saved memory.
    return lib.cards.find(card => card.file === asset.file && cardFitsModel(card)) || null;
  } catch (error) {
    return null; // The calculator state is still usable if the card is unavailable.
  }
}

/* Every bundled collection, as Win32 and Android open them. One collection
 * that fails to fetch or validate is reported and skipped; the rest load. */
let bundledLoad = null;
function addBundledLibraries() {
  if (!bundledLoad) bundledLoad = loadBundledLibraries().finally(() => { bundledLoad = null; });
  return bundledLoad;
}
async function loadBundledLibraries() {
  const failed = [];
  const added = [];
  try {
    for (const collection of bundledCardCollections()) {
      const key = bundledLibraryKey(collection.id);
      const existing = cardLibraries.find(l => l.storageKey === key);
      if (existing && bundledLibraryCurrent(existing, collection)) continue;
      try {
        added.push(await loadBundledCollection(collection));
      } catch (error) {
        failed.push(collection.id + ' (' + error.message + ')');
      }
    }
    if (added.length && !await persistCardLibraries(added)) return;
    cardMessage(failed.length ? 'Library not added: ' + failed.join('; ') +
      (added.length ? '. The other bundled pacs were added.' : '') :
      added.length ? 'Bundled executable cards added. Manual-only programs are not included.' :
      'Bundled executable cards already loaded. Manual-only programs are not included.');
  } catch (error) { cardMessage('Library not added: ' + error.message); }
  finally {
    refreshLibrary();
    if (activeCard && !activeCard.lib && activeCard.id) { restoreInsertedCard(activeCard); showActiveCard(); }
  }
}
$('library-import').onclick = async () => {
  const generation = modelGeneration;
  const file = await pickFile('.zip', cardLimits().bytes + cardLimits().fileBytes);
  if (!file) return;
  try {
    const files = await zipExtract(file.data, cardLimits().files, cardLimits().bytes, cardLimits().fileBytes);
    if (generation !== modelGeneration) throw new Error('Calculator changed; import not applied.');
    const lib = installLibrary(files, file.name);
    if (await persistCardLibraries([lib])) cardMessage('Library imported.');
  } catch (error) { cardMessage('Import rejected: ' + error.message); }
};
function exportLibrary(lib) {
  // Export exactly the admitted staged bytes. Label edits rewrite their staged
  // manifest transactionally, so export/reimport and IndexedDB use one budget.
  return lib.files.map(name => ({name, data: M.FS.readFile(lib.dir + '/' + name)}));
}
$('library-export').onclick = () => {
  if (!selectedCard) return cardMessage('Select a card first.');
  if (selectedCard.lib.storageKey?.startsWith('pac:')) return cardMessage('Bundled pacs ship with Nonpareil+; export is for your own libraries.');
  try { download('card-library.zip', zipCreate(exportLibrary(selectedCard.lib)), 'application/zip');
    cardMessage('Library exported with its recorded card data and labels.');
  } catch (error) { cardMessage(error.message); }
};
/* A snapshot takes the A–E labels of the card in the calculator,
 * set with Label card…; a card with none is added with none. */
function insertedCardLabels() {
  return cCall('card_flags') ? cardKeys.map((_, i) => text('card_field', 2 + i)) : ['', '', '', '', ''];
}
function withCardLabels(labels, use, pointers = []) {
  if (pointers.length === 5) return use(...pointers);
  return cStr(labels[pointers.length], p => withCardLabels(labels, use, [...pointers, p]));
}
function programCardChanged() {
  if (progmemState.reads === null || frozenPanels.has('programs')) return;
  const reads = cCall('programs_read');
  if (reads === progmemState.reads) return;
  if (programHasEdits()) {
    progmemState.reads = reads;
    progmemState.changedUnderDraft = true;
    progmemButtons();
    progmemMessage('Program memory changed. Copy your edits before choosing Reload.');
    return;
  }
  if (pmEditing()) pmEditorShow(false);
  progmemReload();
}
function cardToolsChanged() {
  programCardChanged();
  for (const name of shownPanels()) if (name !== 'programs') refreshPanel(name);
}
async function confirmBlankCard(warning) {
  const generation = modelGeneration;
  return await confirmAction('Blank card', warning,
    [{id: 'confirm-blank-card', label: currentModel === '65' ? 'Erase program' : 'Erase steps', value: true}]) && generation === modelGeneration;
}

$('library-load').onclick = async () => {
  if (!selectedCard || !currentModel) return cardMessage('Select a card first.');
  if (translationCandidate(selectedCard)) {
    const card = selectedCard, generation = modelGeneration;
    const hp41 = currentModel.startsWith('41');
    const check = hp41CardCheck;
    if (hp41 && check?.pending) return;
    const proof = hp41 && check?.card === card ? check.proof : '';
    const {bundled, ticket, detail} = translationOffer(card, proof);
    if (!ticket) return cardMessage(detail);
    if (!await confirmAction('Translate ' + card.name, detail,
      [{id: 'confirm-translate-card', label: 'Translate card', value: true}])) return;
    if (generation !== modelGeneration || selectedCard !== card || (hp41 && check !== hp41CardCheck)) return;
    releaseInputs();
    const applied = cStr(ticket, value => hp41 ?
      cStr(proof, bytes => cCall('library_hp41_load', card.lib.handle, card.index, bundled, bytes, value)) :
      cCall('library_translate', card.lib.handle, card.index, bundled, value));
    if (applied) {
      activeCard = null;
      restoreInsertedCard(card);
      showActiveCard();
      cardToolsChanged();
    }
    return cardMessage(text('library_message'));
  }
  if (!cardFitsModel(selectedCard)) return cardMessage('Card is incompatible with this calculator.');
  if (cCall('has_hp41_card')) {
    const card = selectedCard;
    const generation = modelGeneration;
    const preview = text('library_card_preview', card.lib.handle, card.index);
    if (preview[0] !== '1') return cardMessage(preview.slice(1));
    const program = cCall('library_is_program', card.lib.handle, card.index);
    if (!await confirmAction((program ? 'Translate ' : 'Read ') + card.name, preview.slice(1),
      [{id: 'confirm-hp41-card', label: program ? 'Translate card' : 'Load card', value: true}])) return;
    if (generation !== modelGeneration || selectedCard !== card) return;
    if (text('library_card_preview', card.lib.handle, card.index) !== preview)
      return cardMessage('Calculator memory or modules changed. Select the card again.');
  } else {
    const card = selectedCard;
    const warning = cStr(card.lib.dir + '/' + card.file, p => text('card_erase_warning', p));
    if (warning && (!await confirmBlankCard(warning) || selectedCard !== card)) return;
  }
  releaseInputs();
  if (!cCall('library_load', selectedCard.lib.handle, selectedCard.index)) {
    activeCard = null;
    restoreInsertedCard();
    showActiveCard();
    return cardMessage(text('library_message'));
  }
  activeCard = selectedCard;
  if (cCall('card_flags')) restoreInsertedCard(selectedCard);
  cardPictureText = false;
  showActiveCard();
  cardToolsChanged();
  cardMessage(text('library_message'));
};

/* The selected card above A–E without a read. It stays while the
 * cards loaded are from the same program (restoreInsertedCard follows the band). */
$('library-show').onclick = () => {
  if (!selectedCard || !currentModel) return cardMessage('Select a card first.');
  if (!cardCanShow(selectedCard)) return cardMessage('This calculator cannot show that card.');
  if (cCall('library_show', selectedCard.lib.handle, selectedCard.index)) {
    restoreInsertedCard(selectedCard);
    showActiveCard();
  }
  cardMessage(text('library_message'));
};

$('keymap-labels').onchange = () => {
  if (!currentModel || !isAdaptive() || !cCall('has_keymap_labels')) return syncKeymapLabelsControl();
  const on = $('keymap-labels').checked;
  writePreference(KEYMAP_LABELS_PREFERENCE + currentModel, on ? '1' : '0');
  showKeymapLabels();
  syncKeymapLabelsControl();
};
$('rotate-button').onclick = event => {
  typeAfterClick(event);
  rotateTo(otherOrientation()).finally(syncRotateControl);
};
$('magnify-display').onchange = () => {
  if (!currentModel || !cCall('has_magnify')) return syncMagnifyControl();
  const orientation = shownOrientation();
  const on = /** @type {HTMLInputElement} */ ($('magnify-display')).checked;
  if (on) writePreference(magnifyPreference(orientation), '1');
  else removePreference(magnifyPreference(orientation));
  cCall('set_magnify_orientation', orientation.charCodeAt(0), on ? 1 : 0);
  drawFace();
};
$('compact-mode').onchange = () => {
  if (!currentModel || !isAdaptive() || !cCall('has_compact')) return syncCompactControl();
  const on = $('compact-mode').checked;
  if (on) writePreference(COMPACT_PREFERENCE + currentModel, '1');
  else removePreference(COMPACT_PREFERENCE + currentModel);
  cCall('set_compact', on ? 1 : 0);
  cCall('set_orientation_lock', cCall('orientation_lock'));   /* a locked face: its new design size */
  imageData = null;
  adaptiveSize = null;      /* the keys keep their size; a fitted face fills the room again */
  applyZoom();
  drawFace();
};
$('orientation-lock').onchange = () => {
  if (!currentModel || !isAdaptive() || !cCall('two_orientations')) return;
  /* Lock the orientation shown, not the model's standard one. */
  const lock = $('orientation-lock').checked ? cCall('shown_orientation') : 0;
  if (lock) writePreference(ORIENTATION_LOCK + currentModel, String.fromCharCode(lock));
  else removePreference(ORIENTATION_LOCK + currentModel);
  cCall('set_orientation_lock', lock);
  imageData = null;
  adaptiveSize = null;      /* the face's own proportions at the current scale */
  applyZoom();
  drawFace();
  syncOrientationControl();
  syncRotateControl();
};
$('library-eject').onclick = () => {
  releaseInputs();
  if (cCall('card_flags') && !cCall('card_remove')) return cardMessage('Card reader is busy.');
  activeCard = null;
  showActiveCard();
  cardMessage('Card ejected. Default legends restored; the loaded program remains in memory.');
};

$('card-author').onclick = async () => {
  if (!currentModel) return;
  let dir = null, captured = null, rollbackView = null, published = false;
  try {
    cardAdmission(1, 1, 0);
    const labels = insertedCardLabels();
    const title = $('card-title').value.trim();
    if (!title || new TextEncoder().encode(title).length >= 80)
      throw new Error('Title must contain 1–79 UTF-8 bytes.');
    const serial = ++librarySerial;
    dir = '/card-libraries/' + serial;
    M.FS.mkdirTree(dir);
    const handle = cStr(dir + '/manifest.xml', path => cStr(title, titlePtr =>
      withCardLabels(labels, (...p) => cCall('library_capture', path, titlePtr, ...p))));
    if (!handle) throw new Error(text('library_error') || 'No completed card snapshot, or card publication rejected. Record a blank card first.');
    const lib = {handle, serial, dir, source: 'user-created', cards: []};
    lib.cards = [cardFields(lib, 0)];
    lib.files = ['manifest.xml', lib.cards[0].file];
    captured = lib;
    const bytes = libraryFileBytes(exportLibrary(lib));
    cardAdmission(1, 1, bytes);
    rollbackView = cardViewCheckpoint();
    cardLibraries.push(lib);
    published = true;
    $('library-search').value = '';
    $('library-pac').value = '';
    selectedCard = lib.cards[0];
    refreshLibrary();
    captured = null;
    toolInputs.delete('card-title');
    if (await persistCardLibraries([lib]))
      cardMessage('Card snapshot added with the card\'s labels. Export my library ZIP keeps a copy.');
  } catch (error) {
    if (captured) {
      if (published) cardLibraries.splice(cardLibraries.indexOf(captured), 1);
      if (rollbackView) rollbackView();
      cCall('library_close', captured.handle);
      removeLibraryFiles(captured.dir, captured.files.map(name => ({name})));
    } else if (dir) { try { M.FS.rmdir(dir); } catch (_) { /* never remove other files */ } }
    cardMessage(error.message);
  }
};

$('card-insert').onclick = async () => {
  const file = await pickModelFile('.crd,.card,.prog,.txt,.dat,.xml');
  if (!file || !currentModel)
    return;
  const protect = $('card-protect').checked ? 1 : 0;
  const warning = withStaged(file.name, file.data, p => cStr(p, q => text('card_erase_warning', q)));
  if (warning && !await confirmBlankCard(warning)) return;
  const ok = withStaged(file.name, file.data,
    (p) => cStr(p, q => cCall('card_insert', q, 0, protect)));
  if (!ok) {
    $('card-out').textContent = 'Card insert failed: ' + text('error');
    return;
  }
  restoreInsertedCard();
  showActiveCard();
  cardToolsChanged();
  $('card-out').textContent =
    'Inserted ' + file.name + (protect ? ' (write-protected).' : '.');
};

$('card-blank').onclick = async () => {
  if (!currentModel)
    return;
  if (activeCard) {
    if (cCall('card_flags') && !cCall('card_remove')) {
      $('card-out').textContent = 'Card reader is busy.';
      return;
    }
    activeCard = null;
    $('card-out').textContent = 'Card removed.';
  } else {
    const warning = text('card_erase_warning', 0);
    if (warning && (!await confirmBlankCard(warning) || activeCard)) return;
    if (!cCall('card_insert', 0, 1, 0)) {
      $('card-out').textContent = 'Blank card insert failed.';
      return;
    }
    restoreInsertedCard();
    cardToolsChanged();
    $('card-out').textContent = 'Blank card inserted.';
  }
  showActiveCard();
};

$('card-record').onclick = () => {
  $('card-out').textContent = cCall('card_record') ? 'Card sent to writer.' :
    'Set W/PRGM and use a writable card with the reader idle.';
};
$('card-label').onclick = () => {
  if (!activeCard) return;
  const editing = activeCard;
  const dialog = $('card-lettering');
  const inputs = Array.from(dialog.querySelectorAll('input, textarea'));
  $('lettering-lines').textContent = cardLineHint(currentModel);
  inputs.forEach((input,i) => {
    if (input instanceof HTMLTextAreaElement) input.rows = currentModel === '65' ? 3 : 2;
    input.value = i ? editableCardLabel(editing.labels[i-1]) : editing.title;
  });
  $('lettering-error').textContent = '';
  $('lettering-save').onclick = () => {
    if (editing !== activeCard) { dialog.close(); return; }
    const labels = inputs.slice(1).map(input => input.value);
    if (!cStr(inputs[0].value, title => withCardLabels(labels, (...p) => cCall('card_label', title,...p)))) {
      $('lettering-error').textContent = cardLineHint(currentModel) + ' Use at most 79 UTF-8 bytes for the title and 39 for each key.';
      return;
    }
    restoreInsertedCard(editing);
    showActiveCard();
    dialog.close();
  };
  dialog.showModal();
};
$('lettering-cancel').onclick = () => $('card-lettering').close();

$('card-save').onclick = () => {
  if (!currentModel)
    return;
  /* An HP-65 card is a .prog program card; the 67/97 cards are magnetic-card XML. */
  const hp65 = currentModel === '65';
  const bytes = stagedResult(hp65 ? 'card.prog' : 'card.xml',
    (p) => cStr(p, (q) => cCall('card_save', q)));
  if (!bytes) {
    $('card-out').textContent = 'Card save failed.';
    return;
  }
  download(currentModel + (hp65 ? '-card.prog' : '-card.xml'), bytes, hp65 ? 'text/plain' : 'application/xml');
};

/* ---- Printer panel --------------------------------------------------- */

async function confirmPaperTear() {
  const model = currentModel;
  if (!model || !cCall('paper_lines') || !await confirmAction('Tear off the printed paper?',
      'The paper on screen is cleared. Save it first to keep it.',
      [{id: 'confirm-tear', label: 'Tear off', value: true}]) || model !== currentModel) return;
  cCall('paper_clear');
  drawPaper();
  drawFace();
}
$('paper-clear').onclick = confirmPaperTear;
paperRoll.addEventListener('click', confirmPaperTear);

/* Use the same core PNG encoder as the Win32 export; the file is always
 * black, whatever the print color. */
$('paper-save-png').onclick = () => {
  if (!currentModel)
    return;
  const bytes = stagedResult('paper.png',
    (p) => cStr(p, (q) => cCall('paper_save_png', q)));
  if (!bytes) {
    note('Paper save failed.');
    return;
  }
  download(currentModel + '-paper.png', bytes, 'image/png');
};

/* Printer paper as plain text (the core's np_paper_text, as Win32's Copy
 * Printer Paper as Text and Android's; doc/native/printer-text.md): the
 * printed characters in Unicode at their printed positions, LF line ends.
 * body.dataset.paperText keeps the outcome for the browser tests (the
 * status line is the page's to rewrite). */
function paperTextOutcome(outcome, message) {
  surface.document.body.dataset.paperText = outcome;
  note(message);
}
function paperPlainText() {
  if (!currentModel) { paperTextOutcome('none', 'Open a calculator first.'); return null; }
  const ptr = cCall('paper_plain_text');
  if (!ptr) {
    if (cCall('paper_lines')) paperTextOutcome('unreadable', 'This paper cannot be read as text.');
    else paperTextOutcome('empty', 'There is no printed paper.');
    return null;
  }
  return M.UTF8ToString(ptr);
}
$('paper-copy-text').onclick = async () => {
  const value = paperPlainText();
  if (value === null) return;
  try {
    await surface.navigator.clipboard.writeText(value);
    paperTextOutcome('copied', 'Printer paper copied as text.');
  } catch (error) {
    paperTextOutcome('refused', 'Could not copy the paper text (the browser refused the clipboard).');
  }
};
$('paper-save-text').onclick = () => {
  const value = paperPlainText();
  if (value === null) return;
  download(currentModel + '-paper.txt', new TextEncoder().encode(value), 'text/plain;charset=utf-8');
  paperTextOutcome('saved', 'Printer paper saved as text.');
};

$('hp75-screen-grid').onchange = () => {
  cCall('hp75_screen_grid', parseInt($('hp75-screen-grid').value, 10));
};
$('hp75-screen-font').onchange = () => {
  const font = parseInt($('hp75-screen-font').value, 10);
  cCall('hp75_screen_font', font);
  writePreference(HP75_SCREEN_FONT_PREFERENCE, text('hp75_screen_font_name', font));
};
$('hp75-key-hints').onchange = () => {
  cCall('hp75_key_hints', $('hp75-key-hints').checked ? 1 : 0);
};

$('printer-mode').onchange = () => {
  cCall('printer_mode', parseInt($('printer-mode').value, 10));
};

/* The HP printer font paper style, remembered like the
 * other preferences; the font loads on first use and redraws when ready. */
$('paper-font').checked = paperFontOn();
$('paper-font').onchange = () => setPaperFont($('paper-font').checked, true);
const bluePrintCheckbox = /** @type {HTMLInputElement} */ ($('blue-print-color'));
bluePrintCheckbox.checked = bluePrintColor;
bluePrintCheckbox.onchange = () => {
  bluePrintColor = bluePrintCheckbox.checked;
  writePreference(BLUE_PRINT_PREFERENCE, bluePrintColor ? '1' : '0');
  cCall('set_paper_blue', Number(bluePrintColor));
  drawEmbeddedPaper();
  drawPaper();
};

/* ---- Go -------------------------------------------------------------- */

/* Test hook for the headless browser suite (tools/test_web.py); not
 * used by the UI itself. */
Object.defineProperty(window, 'nonpareilTest', {
  value: {
    module: () => M,
    /* Tests name the skin; without one, the stock bitmap skin where this tree
     * carries it (development), else the model's default face. */
    openModel: (id, skin) => openModel(id, skin !== undefined ? skin :
      stockShipped(manifestEntry(id)) ? '' : defaultSkin(id)),
    get currentModel() { return currentModel; },
    /* No calculator running: the tab icon falls back to the page's. */
    closeModel: () => closeModel(),
    get favicon() { return faviconLink ? faviconLink.href : ''; },
    get faviconUpdates() { return faviconUpdates; },
    /* The last New outcome ('pending' ... 'cleared'), a durable signal for
     * the browser tests; the status note lives under 200 ms. */
    newOutcome: () => surface.document.body.dataset.newOutcome || '',
    get currentSkin() { return currentSkin; },
    /* A loaded skin's staged KML path, for the fault tests. */
    loadedSkinKml: (key) => (loadedSkins.get(key) || {}).kml || '',
    /* Adaptive face CSS size, exactly as the corner handle sets it. */
    setFaceSize: (width, height) => { adaptiveSize = { w: width, h: height }; syncZoomToAdaptive(); applyZoom(); },
    cardBand: () => activeCard ? cardBandCache : null,
    cardOverlay: () => activeCard && faceCardBand ? faceCardBand : null,
    libraries: () => cardLibraries.map(lib => lib.source),
    cardArt: () => cardArt && {state: cardArt.state, id: cardArt.card.id, drawn: cardArt.drawn, text: cardPictureText},
    toggleCardPicture: () => toggleCardPicture(),
    zipCreate,
    zipExtract,
    crc32,
    /* Decode raw calculator bytes exactly as the UI does; used by the
     * byte-pair Latin-1 regression. */
    latin1Bytes: (bytes) => {
      const ptr = M._malloc(bytes.length + 1);
      try {
        M.HEAPU8.set([...bytes, 0], ptr);
        return latin1FromPointer(ptr);
      } finally {
        M._free(ptr);
      }
    },
    loopState: () => ({
      loopToken,
      intervalActive: statusTimer !== 0,
      modelGeneration,
    }),
  },
});

boot().then(() => offerFloating(onTop, floatingSize, moveView, note)).catch((error) => {
  loadFailed('Boot failed: ' + error.message, 'The calculator could not be started. ' + loadProblem(error),
             location.protocol === 'file:' ? null : undefined);
  console.error(error);
});

/* ---- Top bar, dialogs and messages ------------------------------------- */

/* The face's shadow is drawn once per size, not filtered on the live canvas. */
let shadowPending = false;
function scheduleFaceShadow() {
  if (shadowPending) return;
  shadowPending = true;
  surface.requestAnimationFrame(() => surface.requestAnimationFrame(() => {
    shadowPending = false;
    const shadow = $('face-shadow');
    const width = faceCanvas.clientWidth, height = faceCanvas.clientHeight, margin = 10;
    if (!width || !height || !faceCanvas.width) { shadow.hidden = true; return; }
    const bitmap = document.createElement('canvas');
    bitmap.width = width + 2 * margin;
    bitmap.height = height + 2 * margin;
    const paint = bitmap.getContext('2d');
    paint.shadowColor = '#241c1960';
    paint.shadowBlur = 6;
    paint.shadowOffsetY = 2;
    paint.shadowOffsetX = bitmap.width;   /* draw off the canvas: only the shadow stays */
    paint.drawImage(faceCanvas, margin - bitmap.width, margin, width, height);
    shadow.src = bitmap.toDataURL();
    shadow.hidden = false;
  }));
}

/* Messages drop in at the top and leave again; errors stay longer. An open
 * dialog shows them inside itself, where they can be read. */
const TOAST_MS = 4000, TOAST_ERROR_MS = 8000;
let toastTimer = 0;
function showToast() {
  const toast = $('status'), message = toast.textContent;
  clearTimeout(toastTimer);
  const host = surface.document.querySelector('dialog[open]') || surface.document.body;
  if ($('toasts').parentElement !== host) host.append($('toasts'));
  const error = /fail|could not|not loaded|not saved|not set|refused|cannot|boot/i.test(message);
  toast.classList.toggle('error', error);
  toast.classList.toggle('in-face', message === failureShown && !$('face-failed').hidden);
  if (message && !/^Boot failed/.test(message))
    toastTimer = setTimeout(() => note(''), error ? TOAST_ERROR_MS : TOAST_MS);
}
new MutationObserver(showToast).observe($('status'), {childList: true, characterData: true, subtree: true});

function openDialog(id) {
  releaseInputs();
  overlayMenuOpen(false);
  docsMenuOpen(false);
  $(id).showModal();
}
for (const dialog of surface.document.querySelectorAll('dialog')) {
  dialog.addEventListener('close', () => {
    (surface.document.querySelector('dialog[open]') || surface.document.body).append($('toasts'));
    if (dialog.classList.contains('panel-dialog') && !surface.document.querySelector('dialog[open]'))
      faceCanvas.focus({preventScroll: true});
  });
}
$('appearance-button').onclick = () => { refreshHp75Screen(); syncAppearance(); syncMagnifyControl(); openDialog('appearance-dialog'); };
$('firmware-button').onclick = () => openDialog('firmware-dialog');
$('reset-button').onclick = () => openDialog('reset-dialog');
$('factory-reset').onclick = () => $('new').click();

/* The firmware button is there while the firmware list is. */
new MutationObserver(() => { $('firmware-button').hidden = $('firmware-select').hidden; })
  .observe($('firmware-select'), {attributes: true, attributeFilter: ['hidden']});

/* Appearance shows the faceplate and variant lists as radio buttons; the
 * (unshown) selects remain the lists themselves. */
function radioGroup(holder, name, select, choices) {
  const held = holder.contains(surface.document.activeElement) ? /** @type {HTMLInputElement} */ (surface.document.activeElement).value : null;
  holder.replaceChildren(...choices.map(option => {
    const label = document.createElement('label'), input = document.createElement('input');
    label.className = 'check';
    input.type = 'radio';
    input.name = name;
    input.value = option.value;
    input.checked = option.selected;
    input.disabled = choices.length < 2;
    input.onchange = () => {
      select.value = input.value;
      select.dispatchEvent(new Event('change'));
    };
    label.append(input, ' ', option.textContent);
    return label;
  }));
  /* the lists are rebuilt when the face changes: the keyboard stays where it was */
  if (held !== null)
    /** @type {HTMLElement} */ ((holder.querySelector('input[value="' + CSS.escape(held) + '"]')))?.focus();
}
function syncAppearance() {
  const skins = $('skin-select'), variants = $('variant-select');
  const only = (text) => [Object.assign(new Option(text, ''), {selected: true})];
  /* A bitmap skin's other orientation is Rotate's business, not a faceplate. */
  const turned = ['portrait', 'landscape'].includes(skins.value);
  const faces = [...skins.options].filter(option => !['__remove__', 'portrait', 'landscape'].includes(option.value))
    .map(option => {
      const kind = option.textContent.replace(/^.*?\(|\)$/g, '').split(',')[0];
      let name = option.textContent.replace(/ \([^()]*\)$/, '');
      if (name === 'stock') name = 'Bitmap';
      else if (name === 'Default' && kind === 'Adaptive') name = 'Adaptive';
      return Object.assign(new Option(name, option.value), {selected: option.selected || (turned && option.value === '')});
    });
  radioGroup($('faceplate-radios'), 'faceplate', skins, faces.length ? faces : only('Adaptive'));
  const list = [...variants.options];
  radioGroup($('variant-radios'), 'variant', variants,
    list.length > 1 && !variants.disabled ? list : only('Default'));
  const fonts = $('hp41-font-select');
  $('hp41-font-group').hidden = fonts.hidden;
  radioGroup($('hp41-font-radios'), 'hp41-font', fonts, [...fonts.options]);
  $('skin-remove').hidden = !currentSkin.startsWith('loaded:');
}
for (const id of ['skin-select', 'variant-select'])
  new MutationObserver(() => syncAppearance()).observe($(id), {childList: true});
$('skin-remove').onclick = () => {
  removeLoadedSkin(currentSkin).catch(error => note('Skin switch failed: ' + error.message));
};

$('paste-button').onclick = async () => {
  if (!currentModel) return;
  let value;
  try { value = await surface.navigator.clipboard.readText(); }
  catch (error) { pasteNotice('The browser did not give the clipboard. Press Ctrl+V with the calculator focused.'); return; }
  pasteText(value);
};

/* Theme: the system's, light or dark. */
const THEME_PREFERENCE = 'nonpareil.theme';
const THEMES = ['auto', 'light', 'dark'];
function applyTheme(choice) {
  for (const root of new Set([document.documentElement, surface.document.documentElement])) {
    if (choice === 'auto') delete root.dataset.theme;
    else root.dataset.theme = choice;
  }
  const label = 'Theme: ' + choice[0].toUpperCase() + choice.slice(1);
  $('theme').title = label;
  $('theme').setAttribute('aria-label', label);
}
let themeChoice = THEMES.includes(readPreference(THEME_PREFERENCE)) ? readPreference(THEME_PREFERENCE) : 'auto';
applyTheme(themeChoice);
$('theme').onclick = event => {
  themeChoice = THEMES[(THEMES.indexOf(themeChoice) + 1) % THEMES.length];
  writePreference(THEME_PREFERENCE, themeChoice);
  applyTheme(themeChoice);
  typeAfterClick(event);
};

/* The top bar folds away; a small triangle brings it back. */
const HEADER_PREFERENCE = 'nonpareil.header.collapsed';
function setHeaderCollapsed(collapsed) {
  $('toolbar').hidden = collapsed;
  $('expand-header').hidden = !collapsed;
  if (currentModel) applyZoom();
}
setHeaderCollapsed(readPreference(HEADER_PREFERENCE) === '1');
for (const [id, collapsed] of /** @type {[string, boolean][]} */ ([['collapse-header', true], ['expand-header', false]]))
  $(id).onclick = event => {
    writePreference(HEADER_PREFERENCE, collapsed ? '1' : '0');
    setHeaderCollapsed(collapsed);
    if (!typeAfterClick(event)) $(collapsed ? 'expand-header' : 'collapse-header').focus({preventScroll: true});
  };

/* Restore the saved layout. The first open checks which panels apply. */
syncPanels();

$('expand-keys').onchange = () => {
  writePreference(EXPAND_KEYS_PREFERENCE, /** @type {HTMLInputElement} */ ($('expand-keys')).checked ? '1' : '0');
  applyKeyHitAreas();
};
applyKeyHitAreas();

/* The top-left name is the folder the page is served from; at a server's root there is none. */
function homeTarget() {
  // Going up leaves the app's scope. Keep the calculator open in its own window.
  return surface !== window || matchMedia('(display-mode: standalone)').matches ? '_blank' : '';
}
{
  const folder = location.pathname.replace(/[^/]*$/, '').split('/').filter(Boolean).pop() || '';
  let name = folder;
  try { name = decodeURIComponent(folder); } catch { /* shown as written */ }
  $('home-link').textContent = name;
  $('home-link').hidden = !name;
  $('home-link').target = homeTarget();
}

function floatingSize() {
  const ratio = faceCanvas.width / faceCanvas.height;
  const width = Math.max(360, Math.min(560, Math.round(600 * ratio)));
  return {width, height: Math.min(610, Math.round(width / ratio)) + ($('toolbar').hidden ? 6 : 86)};
}

function moveView(next) {
  if (next === surface) return;
  const running = statusTimer !== 0;
  stopLoop();
  if (paperFrameRequest) surface.cancelAnimationFrame(paperFrameRequest);
  paperFrameRequest = 0;
  shadowPending = false;
  for (const binding of viewBindings) binding.stop();
  if (surface === window) {   // On top opens with the calculator alone
    tabPanels = openPanels;
    openPanels = [];
    for (const name of tabPanels) putAway.add(name);
  }
  surface = next;
  if (surface === window) {
    openPanels = [...tabPanels, ...[...openedOnTop].filter(name => !tabPanels.includes(name) && panelHoldsText(name))]
      .filter(panelApplies);
    for (const name of openPanels) if (openedOnTop.has(name)) putAway.add(name);   // it stays open, now in the tab
    openedOnTop.clear();
  }
  surface.document.body.classList.toggle('on-top', surface !== window);
  releaseInputs();
  function layout() {
    if (surface !== next) return;
    syncPanels();
    applyZoom();
    for (const name of shownPanels()) if (name !== 'programs' || !putAway.has(name)) refreshPanel(name);
    if (surface === window) putAway.clear();
    repaintBackTab();
    schedulePaperDraw();
  }
  if (surface !== window) {
    // Until the style sheet is there the page is several windows long. Only the calculator's own area ever scrolls.
    surface.document.documentElement.style.overflow = 'hidden';
    const link = surface.document.createElement('link');
    link.rel = 'stylesheet';
    link.href = /** @type {HTMLLinkElement} */ (document.querySelector('link[rel="stylesheet"]')).href;
    link.onload = layout;
    link.onerror = () => {
      if (surface !== next) return;
      next.close();
      note('Could not load the style sheet for On top.');
    };
    surface.document.head.append(link);
  }
  $('home-link').target = homeTarget();
  applyTheme(themeChoice);
  for (const binding of viewBindings) binding.stop = binding.start();
  layout();
  if (running) startLoop(lastFrame);
  if (!pageClosing && lastFrame !== savedFrame) checkpointUsed();
  if (!surface.document.querySelector('dialog[open]')) faceCanvas.focus({preventScroll: true});
}
