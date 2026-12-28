// SPDX-License-Identifier: GPL-2.0-or-later
"use strict";

const payload = JSON.parse(document.querySelector("#payload").textContent);
const context = canvas.getContext("2d");
const status = document.querySelector("#status");
const compact = document.querySelector("#compact");
const keyboard = document.querySelector("#keyboard");
const theme = $("theme");
let singleSidebar, overlaySidebar;
const sidebars = $("sidebars");
const openSidebars = [], sidebarOpened = new Map();
let tabSidebars = [];   // open in the tab while the calculator is in the On top window
let sidebarPending = false;
const settings = $("settings"), programs = $("programs"), about = $("about"), stack = $("stack");
const is41 = Boolean(payload.modules);
const {printer, programs: programmable, watch, card, programSlots, hp75} = payload.features;
const kml = "/" + payload.model + ".kml";
const firmware = (payload.firmware || payload.model) + ".ncd";
const speeds = ["1", "2", "4", "8", "16", "0"];
const themes = ["auto", "light", "dark"];
const defaults = {compact: false, magnify: false, collapsed: false, labels: false, speed: "1", mapping: "0", allowBeep: true, color: "blue", theme: "auto"};
const preferences = {...defaults};
const decoder = new TextDecoder();
const encoder = new TextEncoder();
const keys = new Map();
const pointers = new Map();
let engine, frame, dirty = false, lastEdit = 0, lastTick;
let ready = false, sessionUsed = false, storageWarned = false, storedAt = 0;
let openedSession = null;   // the text of the session to open, when it is not the one that is saved over
let heldBack = false;   // the stored session did not open: it stays, and nothing is saved over it
let moduleFiles = new Map(), lastPaper = 0, stackAt = 0, stackText = "", stackRows = [];
let audio, audioNode, aboutLoaded = false;
let cards;

function call(name, result, ...args) {
  return engine.ccall("lite_" + name, result, args.map(value => typeof value === "string" ? "string" : "number"), args);
}
function drawArgbPixels(target, pointer, width, height) {
  const ctx = target.getContext("2d");
  const frame = ctx.createImageData(width, height);
  const colors = new Uint32Array(engine.HEAPU8.buffer, pointer, width * height);
  const rgba = new Uint32Array(frame.data.buffer);
  for (let i = 0; i < colors.length; i++) {
    const value = colors[i];
    rgba[i] = (value & 0xff00ff00) | ((value >>> 16) & 0xff) | ((value & 0xff) << 16);
  }
  ctx.putImageData(frame, 0, 0);
}

function message() { return engine.UTF8ToString(engine._lite_error()); }
/* A message leaves by itself after a while, as on the other Lite pages (they show errors for 15 seconds).
   One that the user must act on to keep their work stays: pass 0. */
let noticeTimer = 0;
function notice(text, milliseconds = 15000) {
  clearTimeout(noticeTimer);
  status.textContent = text;
  if (text && milliseconds)
    noticeTimer = setTimeout(() => { if (status.textContent === text) status.textContent = ""; }, milliseconds);
}
/* A paste that works takes down a paste's message, not anyone else's. */
let pasteMessage = "";
function pasteNotice(text) {
  if (text || status.textContent === pasteMessage) notice(text);
  pasteMessage = text;
}
function settingsMessage(text) { $("settings-status").textContent = text; }

function bytes(text) {
  return typeof Uint8Array.fromBase64 === "function" ? Uint8Array.fromBase64(text) :
    Uint8Array.from(atob(text), char => char.charCodeAt(0));
}

function base64(data) {
  if (typeof data.toBase64 === "function") return data.toBase64();
  let binary = "";
  for (let offset = 0; offset < data.length; offset += 8192)
    binary += String.fromCharCode(...data.subarray(offset, offset + 8192));
  return btoa(binary);
}

function base85Bytes(text) {
  const alphabet = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz!#$%&()*+-;:=>?@^_`{|}~";
  const digits = new Uint8Array(128);
  for (let i = 0; i < alphabet.length; i++) digits[alphabet.charCodeAt(i)] = i;
  const result = new Uint8Array(Math.floor(text.length * 4 / 5));
  for (let start = 0, out = 0; start < text.length; start += 5) {
    let value = 0;
    for (let i = 0; i < 5; i++)
      value = value * 85 + (start + i < text.length ? digits[text.charCodeAt(start + i)] : 84);
    for (let shift = 24; shift >= 0 && out < result.length; shift -= 8)
      result[out++] = value >>> shift;
  }
  return result;
}

async function gunzip(data) {
  const stream = new Blob([data]).stream().pipeThrough(new DecompressionStream("gzip"));
  return new Uint8Array(await new Response(stream).arrayBuffer());
}

function unpack(text) { return gunzip(bytes(text)); }

function withRom(definition, rom, runs) {
  let offset = 0;
  const locations = runs.map(([start, length]) => {
    let bits = 0, count = 0;
    const tags = [];
    for (let i = 0; i < length; i++) {
      while (count < 10) {
        if (offset >= rom.length) throw new Error("Truncated firmware");
        bits |= rom[offset++] << count;
        count += 8;
      }
      tags.push(`<loc addr="0x${(start + i).toString(16)}" data="0x${(bits & 1023).toString(16)}"/>`);
      bits >>>= 10;
      count -= 10;
    }
    return tags.join("");
  });
  if (offset !== rom.length) throw new Error("Unexpected firmware length");
  return encoder.encode(decoder.decode(definition).replace(/<!--LITE-ROM-(\d+)-->/g, (_, index) => locations[index]));
}

function draw(force = false) {
  const rendered = engine._lite_render();
  const width = engine._lite_width(), height = engine._lite_height();
  const cardChanged = cards?.updateBand(width, height);
  if (!rendered && !force && !cardChanged) return;
  if (canvas.width !== width || canvas.height !== height) {
    canvas.width = width;
    canvas.height = height;
    frame = context.createImageData(width, height);
  }
  const start = engine._lite_pixels();
  frame ??= context.createImageData(width, height);
  // The core emits straight ARGB. ImageData takes RGBA bytes.
  const pixels = new Uint32Array(engine.HEAPU8.buffer, start, width * height);
  const target = new Uint32Array(frame.data.buffer);
  for (let i = 0; i < pixels.length; i++) {
    const value = pixels[i];
    target[i] = (value & 0xff00ff00) | ((value >>> 16) & 0xff) | ((value & 0xff) << 16);
  }
  context.putImageData(frame, 0, 0);
  cards?.drawBand(context);
}

// The tab icon is the face as drawn now, in 16, 32 and 64 pixel squares: a wide face whole, a tall one
// cropped to its top square (body edge, display, first keys). No icon is stored.
function setIcon() {
  const link = document.querySelector('link[rel="icon"]'), {width, height} = canvas;
  const side = Math.min(width, height), wide = width > height;
  for (const size of [64, 32, 16]) {
    const icon = document.createElement("canvas"), paint = icon.getContext("2d");
    const scale = size / (wide ? width : side), shown = height * scale;
    icon.width = icon.height = size;
    paint.imageSmoothingQuality = "high";
    if (wide) paint.drawImage(canvas, 0, (size - shown) / 2, size, shown);
    else paint.drawImage(canvas, 0, 0, side, side, 0, 0, size, size);
    const next = link.cloneNode();
    next.href = icon.toDataURL();
    next.setAttribute("sizes", `${size}x${size}`);
    link.before(next);
  }
  link.remove();
}

function sizeFace(width, height, scale) {
  const [cssWidth, cssHeight] = sizeFaceBox(width, height, scale);
  const pixels = Math.min(surface.devicePixelRatio, 4096 / Math.max(cssWidth, cssHeight));
  engine._lite_resize(Math.max(1, Math.round(cssWidth * pixels)), Math.max(1, Math.round(cssHeight * pixels)));
}

function placeHeaderControl() {
  const face = canvas.getBoundingClientRect(), area = viewport.getBoundingClientRect();
  const scaleX = engine._lite_width() / face.width, scaleY = engine._lite_height() / face.height;
  // Fit the restore arrow into a clear corner of the finished face.
  for (const size of [40, 32, 24, 16, 12]) {
    const width = Math.max(24, size);
    for (const [x, y] of [[area.left, area.top], [area.right - width, area.top],
                          [area.left, area.bottom - size], [area.right - width, area.bottom - size]]) {
      const left = Math.floor((x - face.left) * scaleX);
      const top = Math.floor((y - face.top) * scaleY);
      const right = Math.ceil((x + width - face.left) * scaleX);
      const bottom = Math.ceil((y + size - face.top) * scaleY);
      if (!engine._lite_corner_clear(left, top, right - left, bottom - top)) continue;
      expandHeader.style.left = x + "px";
      expandHeader.style.top = y + "px";
      expandHeader.style.setProperty("--expand-size", size + "px");
      return;
    }
  }
  expandHeader.style.left = area.left + "px";
  expandHeader.style.top = area.top + "px";
  expandHeader.style.setProperty("--expand-size", "12px");
}

function cacheFaceShadow() {
  const shadow = $("face-shadow");
  const width = canvas.clientWidth, height = canvas.clientHeight;
  const margin = 8;
  const bitmap = document.createElement("canvas");
  bitmap.width = width + 2 * margin;
  bitmap.height = height + 2 * margin;
  const paint = bitmap.getContext("2d");
  paint.shadowColor = "#241c1960";
  paint.shadowBlur = 6;
  paint.shadowOffsetY = 2;
  // Draw the face offscreen, so the cached image contains just its shadow.
  paint.shadowOffsetX = bitmap.width;
  paint.drawImage(canvas, margin - bitmap.width, margin, width, height);
  shadow.src = bitmap.toDataURL();
  shadow.hidden = false;
}

function fit() {
  if (!ready) return;
  const width = engine._lite_design_width(), height = engine._lite_design_height();
  sizeFace(width, height, faceFit(width, height));
  if (preferences.collapsed) placeHeaderControl();
  draw(true);
  cacheFaceShadow();
}

function changed() {
  savedForClose = false;
  dirty = true;
  sessionUsed = true;
  lastEdit = performance.now();
}

function storageFailure() {
  if (storageWarned) return;
  storageWarned = true;
  const text = "The browser could not save this session. Use Settings → Save state as to keep a copy.";
  if (settings.open) settingsMessage(text);
  else notice(text, 0);
}

function snapshot() {
  if (!engine._lite_save()) throw new Error("Could not save the calculator state.");
  return engine.FS.readFile("/session.nst");
}

function currentModules(state) {
  if (!is41) return [];
  const doc = new DOMParser().parseFromString(decoder.decode(state), "application/xml");
  const paths = new Set(Array.from(doc.querySelectorAll("state > module"), module => module.getAttribute("path")));
  return [...moduleFiles.values()].filter(file => paths.has(file.path) && !file.builtIn);
}

/* Chromium can show a page that was opened from a file an empty localStorage, although a session is stored: for
   as long as that page is open, and what it writes is not kept. IndexedDB notes that this file has a session. */
let noted;
// Keep only the settings in the note, never a second copy of the state or its files.
function settingsFrom(session) {
  const values = {...defaults};
  for (const [key, value] of Object.entries(defaults))
    if (typeof session?.[key] === typeof value) values[key] = session[key];
  return values;
}
function saveNote(change) {
  return new Promise((resolve, reject) => {
    const request = indexedDB.open("nonpareil-lite-saves", 1);
    request.onupgradeneeded = () => request.result.createObjectStore("saves");
    request.onerror = () => reject(request.error);
    request.onsuccess = () => {
      const database = request.result, transaction = database.transaction("saves", "readwrite", {durability: "strict"});
      const store = transaction.objectStore("saves"), read = store.get(stateKey);
      read.onsuccess = () => {
        const note = change(read.result);
        if (note) store.put(note, stateKey);
        else store.delete(stateKey);
      };
      transaction.oncomplete = () => { database.close(); resolve(read.result); };
      transaction.onabort = () => { database.close(); reject(transaction.error); };
    };
  });
}
// Allow a longer wait for an explicit swap than for starting the page.
function noteInTime(change, timeout = 2000) {
  return Promise.race([saveNote(change), new Promise(resolve => setTimeout(resolve, timeout))]).catch(() => undefined);
}

/* What a note holds of calculators that were set aside. A preview of 1.1 could leave a second one, "swap". Neither is
   ever dropped: it may be the only copy. */
function setAside(note) {
  const kept = {};
  if (note?.aside) kept.aside = note.aside;
  if (note?.swap) kept.swap = note.swap;
  if (note?.earlier) kept.earlier = note.earlier;
  return Object.keys(kept).length ? kept : undefined;
}
function addAside(note, session) {
  return {...note, stored: true, aside: session, ...(note?.aside ? {earlier: [...(note.earlier || []), note.aside]} : {})};
}

/* The calculators that were set aside, as {session, id, at}; a text alone has no id yet. What is opened from here keeps
   its id in the stored session, so that an old copy of the calculator in front is known, also after it was used. */
let asideId, asideShown = [];
const newId = () => Array.from(crypto.getRandomValues(new Uint32Array(4)), word => word.toString(36)).join("-");
const asides = note => [note?.aside, note?.swap, ...(note?.earlier || [])].filter(Boolean)
  .map(entry => typeof entry === "string" ? {session: entry} : entry);
function sessionPart(text, name) {
  try { return JSON.parse(text)[name]; } catch { return undefined; }
}
function showAsides(note) {
  asideShown = asides(note).filter(entry => !(entry.id && entry.id === asideId));
  $("aside-row").hidden = !asideShown.length;
  $("aside-list").replaceChildren(...asideShown.map((entry, index) => new Option((index + 1) + ". " + (entry.at ?
    new Date(entry.at).toLocaleString([], {dateStyle: "medium", timeStyle: "short"}) : "Earlier"), index)));
}

/* What is stored: the session of version 1.0's name and the packed one. Without an answer from the browser it throws, and
   nothing is written. */
const storedNow = () => [localStorage.getItem(stateKey), hp75 ? localStorage.getItem(packedKey) : null];
/* The one place that decides whether a stored calculator may be replaced: only when it is still what the caller knows. */
function mayReplace(known) {
  const [plain, packed] = storedNow();
  return Array.isArray(known) ? plain === known[0] && packed === known[1] : (packed ?? plain) === known;
}

/* A calculator that was set aside and the one that is stored change places. First the note gets what is stored now, whoever
   stored it; it is read while no other window can change the note. Only when that is on the disk, and the same is still
   stored, the other one is written. The note loses an entry only together with getting a later save of the same. */
async function openAside() {
  const wanted = asideShown[$("aside-list").value];
  if (!wanted || !await confirmChoice("Set-Aside Calculator", "Open the calculator that was set aside? The one you " +
      "have now is set aside in its place.", "Open")) return;
  if (programs && !programs.hidden && !await allowDiscard()) return;
  // An edit made during the wait has not been offered for discard.
  const draft = () => programs && !programs.hidden && programHasDraft() ?
    JSON.stringify([programIndex, $("program-name").value, $("program-text").value]) : "";
  const accepted = draft();
  dirty ||= sessionUsed;
  save();
  if (dirty || storageWarned) {
    settingsMessage("The calculator you have now is not saved, so it stays. Use Save state as first, then New Calculator.");
    return;
  }
  const failed = "The browser could not open the calculator that was set aside. Your current calculator is still open.";
  let opened;
  try { opened = JSON.parse(wanted.session); } catch { /* damaged */ }
  if (!opened?.state && !opened?.packed) {
    downloadStored("-set-aside", wanted.session);
    settingsMessage("The calculator that was set aside is damaged. It is saved as a file and stays set aside.");
    return;
  }
  const id = wanted.id || newId();
  let known, waiting = true;
  const before = await noteInTime(note => {
    if (!waiting || draft() !== accepted) return note;
    const all = asides(note), entry = all.find(entry => entry.id === wanted.id && entry.session === wanted.session);
    if (!entry) throw new Error("Another window opened it.");
    entry.id = id;
    const now = storedNow(), [plain, packed] = now, front = packed ?? plain;
    const old = front && sessionPart(front, "asideId");
    if (old === id) throw new Error("It is the one that is stored.");
    const kept = all.filter(entry => !old || entry.id !== old);
    // Version 1.0 was used since the packed session was saved: nobody has seen that one here.
    const unseen = packed !== null && plain !== null && hp75Mark(plain) !== sessionPart(packed, "older") ? plain : null;
    for (const session of [front, unseen])
      if (session && !kept.some(entry => entry.session === session))
        kept.push({session, at: Date.now(), id: newId()});
    known = now;
    return {stored: true, settings: note.settings, earlier: kept};
  }, 10000);
  waiting = false;
  try {
    if (!before || !known || dirty || storageWarned || draft() !== accepted)
      throw new Error("The calculators could not be swapped safely.");
    const session = {...opened, asideId: id};
    const text = hp75 ? asciiJson({...session, older: hp75Mark(known[0])}) : JSON.stringify(session);
    if (!mayReplace(known)) throw new Error("Another window saved this file.");
    localStorage.setItem(hp75 ? packedKey : stateKey, text);
  } catch {
    showAsides(await noteInTime(note => note) || before);
    settingsMessage(failed);
    return;
  }
  heldBack = true;   // this page writes nothing more
  reloadSession();
}

function reloadSession() {
  window.onbeforeunload = null;
  location.reload();
}

// Retry startup once in ten minutes, then ask.
async function findSession() {
  if (storageBase === null) {
    if (storageBlocked) return true;
    const now = Date.now();
    const note = await noteInTime(note => {
      if (note?.startNew) return {...setAside(note), settings: note.settings};
      return note?.stored ? {...note, reloaded: now} : note;
    });
    if (!note?.stored || note.startNew) {
      if (note?.settings) Object.assign(preferences, settingsFrom(note.settings));
      showAsides(note);
      return true;
    }
    if (Math.abs(now - note.reloaded) < 600000 && await confirmChoice("Saved Calculator",
        "Your saved calculator could not be read. Reloading the page usually brings it back.", "Start New", "Reload"))
      await noteInTime(note => ({...note, startNew: true}));
    reloadSession();
    return false;
  }
  const values = settingsFrom(saved);
  const note = await noteInTime(note => {
    if (storageBlocked) return {...note, stored: true};
    return mayReplace(storageBase) ? {stored: true, settings: values, ...setAside(note)} : note;
  });
  if (note) noted = values;
  asideId = saved?.asideId;
  showAsides(note);
  if (note?.startNew && (saved?.state || saved?.packed) && await confirmChoice("Saved Calculator",
      "Your saved calculator can be read again. Save it as a file and start a new one, or open it.",
      "Save It as a File", "Open It")) {
    downloadStored("-before");
    const before = await noteInTime(note => addAside(note, storageBase));
    if (!before) return true;   // not set aside: it is opened
    saved = asideId = undefined;
    showAsides(addAside(before, storageBase));
  }
  return true;
}

function save() {
  if (!ready || !dirty || heldBack || cards?.pending) return;
  dirty = false;
  storedAt = performance.now();
  try {
    const state = snapshot();
    const modules = currentModules(state).map(file => ({name: file.name, data: base64(file.data)}));
    let paper;
    if (printer && engine._lite_paper(1) && engine.FS.analyzePath("/paper").exists)
      paper = base64(engine.FS.readFile("/paper"));
    const session = {...preferences, modules, paper, asideId};
    if (!mayReplace(storageBase)) {
      if (!storageWarned) {
        storageWarned = true;
        const text = "Another window saved this file. Use Settings → Save state as to keep this session.";
        if (settings.open) settingsMessage(text);
        else notice(text, 0);
      }
      return;
    }
    if (hp75) storageBase = storeHp75(state, session);
    else {
      const value = JSON.stringify({state: base64(state), ...session});
      localStorage.setItem(stateKey, value);
      storageBase = value;
    }
    engine._lite_kept();
    if (!noted || Object.keys(defaults).some(key => noted[key] !== preferences[key])) {
      const values = noted = {...preferences};
      saveNote(note => noted === values && mayReplace(storageBase) ? {...note, stored: true, settings: values} : note)
        .catch(() => { if (noted === values) noted = undefined; });
    }
  } catch {
    storageFailure();
  }
}

function advanceTo(now) {
  if (lastTick !== undefined) {
    if (now <= lastTick) return;
    engine._lite_tick((now - lastTick) / 1000);
  }
  lastTick = now;
}

// A program that runs changes the calculator without a key: once a minute that is saved, too.
function noticeRunning(now) {
  if (dirty || !sessionUsed || now - storedAt < 60000) return;
  storedAt = now;
  dirty = Boolean(engine._lite_changed());
}

// A hidden page gets no animation frames and slowed timers. A worker's timer
// keeps a running program or an alarm going; nothing is drawn.
let hiddenClock;
function hiddenTick() {
  const now = performance.now();
  // The core runs at most 0.1 s per tick: make up a late one in slices.
  for (let n = 0; n < 50 && now - lastTick > 100; n++) advanceTo(lastTick + 50);
  advanceTo(now);
  noticeRunning(now);
  save();
}
function syncHiddenClock() {
  hiddenClock?.terminate();
  hiddenClock = undefined;
  if (!surface.document.hidden) return;
  try {
    const url = URL.createObjectURL(new Blob(["setInterval(() => postMessage(0), 50)"]));
    hiddenClock = new Worker(url);
    hiddenClock.onmessage = hiddenTick;
    URL.revokeObjectURL(url);
  } catch {}
}

// Frame and event timestamps in a new window have a different time origin.
let animation;
function inputTime(event) {
  return event.timeStamp + (surface.performance.timeOrigin - performance.timeOrigin);
}
function animate() {
  const now = performance.now();
  advanceTo(now);
  draw();
  cards?.tick();
  if (printer && engine._lite_paper_revision() !== lastPaper) {
    lastPaper = engine._lite_paper_revision();
    changed();
  }
  if (!stack.hidden && now >= stackAt) {
    refreshStack();
    stackAt = now + 150;
  }
  noticeRunning(now);
  if (dirty && !keys.size && !pointers.size && now - lastEdit > 250) save();
  animation = surface.requestAnimationFrame(animate);
}

function point(event) {
  const box = canvas.getBoundingClientRect();
  return [Math.floor((event.clientX - box.left) * canvas.width / box.width),
    Math.floor((event.clientY - box.top) * canvas.height / box.height)];
}

function releasePointer(event) {
  const pointer = pointers.get(event.pointerId);
  if (!pointer) return;
  pointers.delete(event.pointerId);
  if (pointer.paper) {
    if (event.type === "pointerup" && engine._lite_printed_paper_at(...point(event))) {
      // Let the click finish before opening a dialog that supports light dismissal.
      setTimeout(tearPaper, 0);
    }
    return;
  }
  engine._lite_pointer(pointer.source, 0, 0, 0);
  changed();
}

async function tearPaper() {
  if ($("confirm").open || !engine._lite_paper_lines()) return;
  if (!await confirmChoice("Tear Off Paper", "Tear off the printed paper?", "Tear Off")) return;
  engine._lite_paper_clear();
  lastPaper = engine._lite_paper_revision();
  draw(true);
  changed();
  save();
}

showTabFocus(canvas);
function focusCalculator() {
  canvas.focus({preventScroll: true});
}

canvas.addEventListener("pointerdown", event => {
  if (!ready || event.button !== 0) return;
  const used = new Set(Array.from(pointers.values(), pointer => pointer.source));
  let source = 0;
  while (used.has(source)) source++;
  if (source >= 32) return;
  const [x, y] = point(event);
  const paper = printer && engine._lite_printed_paper_at(x, y);
  pointers.set(event.pointerId, {source, paper, slide: !paper && engine._lite_power_switch(x, y)});
  focusCalculator();
  canvas.setPointerCapture(event.pointerId);
  event.preventDefault();
  if (paper) return;
  engine._lite_input_time(inputTime(event));
  const key = engine._lite_pointer(source, x, y, 1);
  changed();
  if (key && event.pointerType === "touch") canvas.ownerDocument.defaultView?.navigator.vibrate?.(8);
});

canvas.addEventListener("pointermove", event => {
  if (!ready) return;
  const position = point(event);
  if (event.pointerType !== "touch")
    canvas.style.cursor = (engine._lite_hover(...position) ||
      (printer && engine._lite_printed_paper_at(...position))) ? "pointer" : "";
  const pointer = pointers.get(event.pointerId);
  if (pointer?.slide) engine._lite_move(pointer.source, ...position);
});
canvas.addEventListener("pointerleave", () => { canvas.style.cursor = ""; });
for (const event of ["pointerup", "pointercancel", "lostpointercapture"])
  canvas.addEventListener(event, releasePointer);

const namedKeys = {Backspace: 8, Tab: 9, Enter: 13, Escape: 27, Delete: 127, PageDown: 0x1100};
function scancode(event) {
  if (event.code === "Backquote") return 96;
  if (event.key === "Tab" && event.shiftKey) return 0x1101;
  if (event.key.length === 1) return event.key.toLowerCase().charCodeAt(0);
  if (/^F([1-9]|1[0-2])$/.test(event.key)) return 0x1000 + Number(event.key.slice(1));
  return namedKeys[event.key];
}

document.body.addEventListener("keydown", event => {
  if (!ready || surface.document.querySelector("dialog[open]") || event.defaultPrevented || event.metaKey ||
      event.target.isContentEditable || event.target.closest?.("button, input, a, select, textarea, aside") ||
      (!hp75 && (event.ctrlKey || event.altKey) && !event.getModifierState("AltGraph"))) return;
  if (event.key === "Tab" && surface.document.activeElement !== canvas) return;
  if (event.key === "Escape" && surface !== window && overlaySidebar.matches && openSidebars.length) {
    $(openSidebars.at(-1) + "-link").click();   // closes the panel over the calculator
    event.preventDefault();
    return;
  }
  if (event.key === "Escape" && (!hp75 || event.shiftKey) && surface.document.activeElement === canvas) {
    (preferences.collapsed ? expandHeader : $(hp75 ? "hp75-link" : "stack-link")).focus();
    event.preventDefault();
    return;
  }
  const code = hp75 ? hp75Scancode(event) : scancode(event);
  if (code === undefined || !engine._lite_mapped(code)) return;
  event.preventDefault();
  if (keys.has(event.code) || event.repeat) return;
  const used = new Set(Array.from(keys.values(), key => key.source));
  let source = 1;
  while (used.has(source)) source++;
  keys.set(event.code, {source, code});
  engine._lite_input_time(inputTime(event));
  engine._lite_key(source, code, 1);
  changed();
});

document.body.addEventListener("keyup", event => {
  const key = keys.get(event.code);
  if (!key) return;
  keys.delete(event.code);
  event.preventDefault();
  engine._lite_key(key.source, key.code, 0);
  changed();
});

function releaseInputs() {
  for (const [pointerId] of pointers) releasePointer({pointerId});
  for (const {source, code} of keys.values()) engine._lite_key(source, code, 0);
  if (keys.size) changed();
  keys.clear();
}

function checkpoint() {
  releaseInputs();
  if (!ready) return;
  if (sessionUsed) advanceTo(performance.now());
  if (hp75) saveHp75Media(true);
  if (sessionUsed) {
    dirty = true;
    save();
  }
}

// Ctrl+C and Ctrl+V (Cmd on a Mac) are the browser's own copy and paste events, which ask for no
// permission. Text fields and open dialogs keep them.
const clipboardIsForCalculator = event => ready && !surface.document.querySelector("dialog[open]") &&
  !event.target?.isContentEditable && !event.target?.closest?.("input, textarea, select");
// The display as a value, as Windows' Ctrl+C; selected text on the page is copied as always.
document.body.addEventListener("copy", event => {
  if (!clipboardIsForCalculator(event) || String(surface.document.getSelection())) return;
  const value = call("copy_value", "string");
  pasteNotice(value ? "" : "The display is blank. Nothing was copied.");
  if (!value) return;
  event.clipboardData.setData("text/plain", value);
  event.preventDefault();
});
document.body.addEventListener("paste", event => {
  if (!clipboardIsForCalculator(event)) return;
  const clipboard = event.clipboardData?.getData("text/plain");
  const text = hp75 ? clipboard : clipboard?.trim();
  if (!text || text.includes("\0")) {
    pasteNotice("Copy plain text before pasting.");
    return;
  }
  if (text.length > 4096) {
    pasteNotice("Copy a shorter number or line of text before pasting.");
    return;
  }
  event.preventDefault();
  advanceTo(performance.now());
  const error = call("paste_number", "string", text);
  changed();
  pasteNotice(error);
  draw();
});

// Chromium may run more frames between beforeunload and pagehide. A second
// calculator save can reach storage without its disc. Keep the first pair
// unless a cancelled navigation led to more input or another media save.
let pageClosing = false, savedForClose = false;
window.addEventListener("pagehide", () => {
  pageClosing = true;
  if (!savedForClose) checkpoint();
});
window.addEventListener("pageshow", () => { pageClosing = savedForClose = false; });
document.addEventListener("visibilitychange", () => {
  if (document.hidden && !pageClosing && !savedForClose) checkpoint();
});
canvas.addEventListener("blur", releaseInputs);

// HP-15C matrices: an M row names the columns and title, and the E rows that
// follow are its elements, row by row. Rows stay in report order.
function matrixGrids(rows, panel) {
  let body, columns, filled, matrix = 0;
  for (const [kind, name, value] of rows) {
    if (kind === "M") {
      if (!body) panel.append(Object.assign(document.createElement("h3"), {textContent: "Matrices"}));
      const title = document.createElement("h4"), scroll = document.createElement("div");
      title.dataset.row = kind + matrix++; // two matrices may have the same width
      title.textContent = value;
      const table = document.createElement("table");
      body = table.createTBody();
      columns = Number(name);
      filled = 0;
      const head = body.insertRow();
      for (let column = 0; column <= columns; column++)
        head.append(Object.assign(document.createElement("th"), {textContent: column || ""}));
      scroll.className = "matrix";
      scroll.append(table);
      panel.append(title, scroll);
      stackRows.push(title);
    } else if (kind === "E") {
      if (filled % columns === 0)
        body.insertRow().append(Object.assign(document.createElement("th"), {textContent: filled / columns + 1}));
      filled++;
      const cell = body.rows[body.rows.length - 1].insertCell();
      cell.dataset.row = kind + name;
      cell.title = name;
      stackRows.push(cell);
    }
  }
}

function refreshStack() {
  const report = call("registers", "string");
  if (report === stackText) return;
  const parse = text => text.split("\n").filter(Boolean).map(line => line.split("\t"))
    .filter(([, , value]) => !value?.startsWith("Unavailable"));
  const rows = parse(report);
  const signature = rows.map(([kind, label]) => kind + label).join("\n");
  if (signature !== parse(stackText).map(([kind, label]) => kind + label).join("\n")) {
    const panel = $("stack-values");
    panel.replaceChildren();
    stackRows = [];
    const groups = [["S", "Stack"], ["F", "Flags"], ["M", "Matrices"], ["R", "Registers"]];
    for (const [kind, title] of groups) {
      if (kind === "M") {
        matrixGrids(rows, panel);
        continue;
      }
      const items = rows.filter(row => row[0] === kind);
      if (!items.length) continue;
      const heading = document.createElement("h3");
      heading.textContent = title;
      const list = document.createElement("dl");
      if (kind === "F") list.className = "flags";
      for (const [, name] of items) {
        const label = document.createElement("dt"), value = document.createElement("dd");
        label.textContent = name;
        value.dataset.row = kind + name;
        if (kind === "F") {
          const flag = document.createElement("div");
          flag.append(label, " ", value);
          list.append(flag);
        } else {
          list.append(label, value);
        }
        stackRows.push(value);
      }
      if (kind !== "S" || $("stack-title").textContent !== "Stack") panel.append(heading);
      panel.append(list);
    }
    for (const [, label, value] of rows.filter(row => row[0] === "N")) {
      const note = document.createElement("p");
      note.textContent = value || label;
      note.dataset.row = "N" + label;
      stackRows.push(note);
      panel.append(note);
    }
  }
  let matrix = 0;
  const values = new Map(rows.map(([kind, name, value]) => [kind + (kind === "M" ? matrix++ : name), value]));
  for (const row of stackRows) {
    const value = values.get(row.dataset.row) ?? "";
    if (row.textContent !== value) row.textContent = value;
    if (row.dataset.row.startsWith("F"))
      row.toggleAttribute("data-set", value === "1");
  }
  stackText = report;
}

function applyTheme() {
  const choice = preferences.theme;
  for (const root of new Set([document.documentElement, surface.document.documentElement])) {
    if (choice === "auto") delete root.dataset.theme;
    else root.dataset.theme = choice;
  }
  const label = "Theme: " + choice[0].toUpperCase() + choice.slice(1);
  theme.setAttribute("aria-label", label);
  theme.title = label;
}

function applyPreferences() {
  applyTheme();
  compact.checked = preferences.compact;
  $("magnify").checked = preferences.magnify;
  toolbar.hidden = preferences.collapsed;
  expandHeader.hidden = !preferences.collapsed;
  keyboard.setAttribute("aria-pressed", String(preferences.labels));
  const label = preferences.speed === "0" ? "Maximum" : preferences.speed === "1" ? "1× real time" : preferences.speed + "×";
  $("speed").value = String(speeds.indexOf(preferences.speed));
  $("speed").setAttribute("aria-valuetext", label);
  $("speed-value").value = label;
  $("mapping").value = preferences.mapping;
  $("allow-beep").checked = preferences.allowBeep;
  $("print-color").value = preferences.color;
  engine._lite_compact(+preferences.compact);
  if (!hp75) engine._lite_magnify(+preferences.magnify);
  engine._lite_labels(+preferences.labels);
  engine._lite_speed(Number(preferences.speed));
  engine._lite_mapping(Number(preferences.mapping));
  engine._lite_allow_beep(+preferences.allowBeep);
  if (printer) engine._lite_print_color(+(preferences.color === "blue"));
}

function bindPreference(id, key) {
  $(id).addEventListener("change", event => {
    if (!ready) return;
    const input = $(id);
    preferences[key] = input.type === "checkbox" ? input.checked : input.value;
    applyPreferences();
    if (id === "compact" || id === "magnify") fit();
    if (id === "allow-beep") setUpAudio(event);
    changed();
  });
}
for (const [id, key] of [["compact", "compact"], ["magnify", "magnify"], ["mapping", "mapping"],
                         ["allow-beep", "allowBeep"], ["print-color", "color"]]) bindPreference(id, key);

$("speed").addEventListener("input", event => {
  if (!ready) return;
  preferences.speed = speeds[Number(event.target.value)];
  applyPreferences();
  changed();
});

function collapseHeader(collapsed, event) {
  if (!ready) return;
  preferences.collapsed = collapsed;
  applyPreferences();
  fit();
  if (event.detail) focusCalculator();   // a click or tap; from the keyboard the focus stays on the triangle
  else (collapsed ? expandHeader : $("collapse-header")).focus({preventScroll: true});
  changed();
}
$("collapse-header").addEventListener("click", event => collapseHeader(true, event));
expandHeader.addEventListener("click", event => collapseHeader(false, event));

keyboard.addEventListener("click", event => {
  if (!ready) return;
  preferences.labels = !preferences.labels;
  applyPreferences();
  if (event.detail) focusCalculator();
  changed();
});
theme.addEventListener("click", event => {
  if (!ready) return;
  preferences.theme = themes[(themes.indexOf(preferences.theme) + 1) % themes.length];
  applyTheme();
  if (event.detail) focusCalculator();
  changed();
});

// An AudioWorklet plays blocks the page renders for it, three ahead. A page
// without AudioWorklet (plain HTTP is not a secure context) uses a
// ScriptProcessorNode.
const soundProcessor = `registerProcessor('nonpareil-audio', class extends AudioWorkletProcessor {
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
function startSound(context) {
  const render = () => {
    const start = engine._lite_audio(Math.round(context.sampleRate));
    return Float32Array.from(new Int16Array(engine.HEAPU8.buffer, start, 1024), v => v / 32768);
  };
  const connect = node => {
    audioNode = node;
    node.connect(context.destination);
  };
  const useScript = () => {
    const node = context.createScriptProcessor(1024, 0, 1);
    node.onaudioprocess = event => event.outputBuffer.getChannelData(0).set(render());
    connect(node);
  };
  if (!context.audioWorklet) return useScript();
  context.audioWorklet.addModule("data:text/javascript," + encodeURIComponent(soundProcessor)).then(() => {
    const node = new AudioWorkletNode(context, "nonpareil-audio", {numberOfInputs: 0, outputChannelCount: [1]});
    node.port.onmessage = () => {
      const block = render();
      node.port.postMessage(block, [block.buffer]);
    };
    connect(node);
  }, useScript);
}

function setUpAudio(event) {
  if (!ready || !(watch || engine._lite_beep_supported()) || !preferences.allowBeep || !event.isTrusted) return;
  try {
    if (!audio) {
      const Audio = window.AudioContext || window.webkitAudioContext;
      if (!Audio) return;
      audio = new Audio();
      startSound(audio);
    }
    if (audio.state === "suspended") audio.resume().catch(() => {});
  } catch {
    // The calculator still works when the browser does not provide audio.
  }
}
document.body.addEventListener("pointerdown", setUpAudio);
document.body.addEventListener("click", setUpAudio);
document.body.addEventListener("keydown", setUpAudio);

function link(id, action) {
  $(id + "-link").addEventListener("click", event => {
    event.preventDefault();
    if (ready || id === "about") action(event);
  });
}
function setSidebar(id, open) {
  const panel = $(id);
  panel.hidden = !open;
  panel.removeAttribute("data-away");
  $(id + "-link").setAttribute("aria-expanded", String(open));
  if (open) {
    openSidebars.push(id);
    sidebars.append(panel);
  } else {
    openSidebars.splice(openSidebars.indexOf(id), 1);
  }
}

/* The On top window opens with the calculator alone. What is open in the tab is put away as it is, edits included, and
   comes back with the calculator. */
function moveSidebars() {
  if (surface !== window) {
    tabSidebars = openSidebars.splice(0);
    for (const id of tabSidebars) {
      $(id).setAttribute("data-away", "");
      $(id + "-link").setAttribute("aria-expanded", "false");
    }
    return;
  }
  for (const id of [...openSidebars])
    if (!tabSidebars.includes(id) && !(id === "programs" && programHasDraft())) setSidebar(id, false);
  for (const id of tabSidebars) {
    if (openSidebars.includes(id)) continue;
    const closed = $(id).hidden;
    setSidebar(id, true);
    if (closed) sidebarOpened.get(id)?.();
  }
  if (openSidebars.length > 2) setSidebar(openSidebars.find(id => id !== "programs"), false);
}

function closeSidebar(id, focus = true) {
  if ($(id).hidden) return;
  setSidebar(id, false);
  fit();
  if (focus) focusCalculator();
}

function sidebar(id, opened, focusId = id + "-close") {
  const panel = $(id);
  sidebarOpened.set(id, opened);
  async function close() {
    if (sidebarPending || panel.hidden) return;
    sidebarPending = true;
    try {
      if (id !== "programs" || await closeProgram()) closeSidebar(id);
    } finally {
      sidebarPending = false;
    }
  }
  link(id, async event => {
    const away = panel.hasAttribute("data-away");
    if (!panel.hidden && !away) return close();
    if (sidebarPending) return;
    sidebarPending = true;
    try {
      const oldest = openSidebars.length >= (singleSidebar.matches ? 1 : 2) && openSidebars[0];
      if (oldest === "programs" && !await closeProgram()) return;
      if (oldest) setSidebar(oldest, false);
      setSidebar(id, true);
      fit();
      if (focusId) $(focusId).focus();
      else if (event.detail) focusCalculator();
      if (!away || id !== "programs" || !programHasDraft()) opened?.();
    } finally {
      sidebarPending = false;
    }
  });
  panel.querySelector(".title button").addEventListener("click", close);
  panel.addEventListener("keydown", event => {
    if (event.key === "Escape") {
      event.preventDefault();
      close();
    }
  });
}

function reduceSidebars(event) {
  if (event.matches && openSidebars.length > 1) {
    const oldest = openSidebars[0];
    // Resizing cannot discard a draft. Keep its editor visible until the user closes it.
    const id = oldest === "programs" && programHasDraft() ? openSidebars[1] : oldest;
    closeSidebar(id, $(id).contains(surface.document.activeElement));
  }
}

sidebar("stack", refreshStack, null);
link("settings", () => settings.showModal());
link("about", async () => {
  about.showModal();
  if (!aboutLoaded) {
    $("notices").innerHTML = decoder.decode(await gunzip(base85Bytes(payload.notices)));
    aboutLoaded = true;
  }
});

function chooseFile(input) {
  input.value = "";
  return new Promise(resolve => {
    function done() {
      input.removeEventListener("change", done);
      input.removeEventListener("cancel", done);
      resolve(input.files[0]);
    }
    input.addEventListener("change", done);
    input.addEventListener("cancel", done);
    input.click();
  });
}

function download(name, data, type = "application/xml") {
  const url = URL.createObjectURL(new Blob([data], {type}));
  const a = document.createElement("a");
  a.href = url;
  a.download = name;
  a.click();
  setTimeout(() => URL.revokeObjectURL(url), 1000);
}

$("state-save").addEventListener("click", () => {
  try {
    download(payload.model + ".nst", snapshot());
    settingsMessage("State saved.");
  } catch (error) {
    settingsMessage(error.message);
  }
});

function openCore(restore) {
  const opened = call("open", "number", kml, +restore);
  if (opened) cards?.reset();
  return opened;
}

function paperFontCoverage(first, lines, samples, columns, output) {
  const scale = 3;
  const width = columns * samples, height = lines * 10 * samples;
  const mask = document.createElement("canvas");
  mask.width = width * scale;
  mask.height = height * scale;
  const ink = mask.getContext("2d", {willReadFrequently: true});
  const pitch = samples * scale;
  const sx = pitch / 107, sy = pitch / 86;
  ink.setTransform(sx / sy, 0, 0, 1, 0, 0);
  ink.font = `${1024 * sy}px HPprinter`;
  for (let line = 0; line < lines; line++) {
    const pointer = engine._lite_paper_cells(first + line);
    const count = new Int32Array(engine.HEAPU8.buffer, pointer, 1)[0];
    if (count <= 0) continue;
    const cells = new Int32Array(engine.HEAPU8.buffer, pointer + 4, count * 2);
    for (let i = 0; i < cells.length; i += 2) {
      const column = cells[i], glyph = cells[i + 1];
      if (!glyph || glyph === 32) continue;
      const x = ((column + 0.5) * pitch - 53 * sx) * sy / sx;
      const baseline = (line * 10 + 8.5) * pitch + 37 * sy;
      ink.fillText(String.fromCodePoint(glyph), x, baseline);
    }
  }
  const pixels = ink.getImageData(0, 0, mask.width, mask.height).data;
  const coverage = engine.HEAPU8.subarray(output, output + width * height);
  for (let y = 0; y < height; y++) {
    for (let x = 0; x < width; x++) {
      let alpha = 0;
      for (let dy = 0; dy < scale; dy++)
        for (let dx = 0; dx < scale; dx++)
          alpha += pixels[4 * ((y * scale + dy) * mask.width + x * scale + dx) + 3];
      coverage[y * width + x] = Math.round(alpha / (scale * scale));
    }
  }
  return 1;
}

async function confirmChoice(title, text, action, other = "Cancel") {
  const dialog = $("confirm");
  $("confirm-title").textContent = title;
  $("confirm-text").textContent = text;
  $("confirm-action").textContent = action;
  dialog.querySelector("[value=cancel]").textContent = other;
  dialog.returnValue = "";
  dialog.showModal();
  await new Promise(resolve => dialog.addEventListener("close", resolve, {once: true}));
  return dialog.returnValue === "accept";
}

// The state in a stored session. Only the HP-75C's can be packed.
function storedState(session) {
  return session.packed ? unpackState(session.packed) : bytes(session.state);
}

// A stored session as a file: its state, and all of it when that is damaged or has modules with it.
function downloadStored(name, stored = openedSession ?? storageBase) {
  let whole = true;
  try {
    const session = JSON.parse(stored), state = storedState(session);
    if (state.length) {
      download(payload.model + name + ".nst", state);
      whole = session.modules?.length > 0;
    }
  } catch { /* the whole of it, then */ }
  if (whole) download(payload.model + name + ".json", stored, "application/json");
}

async function offerHeldBack(reason) {
  if (await confirmChoice("The saved calculator could not be opened", reason + " It stays stored, and this new " +
      "calculator is not saved as long as it is there. Reload the page to try again.", "Save It as a File"))
    downloadStored("-not-opened");
  notice("This new calculator is not saved. Settings → New Calculator deletes the old one and saves again.", 0);
}

let followHp75;
function followCalculator() {
  if (stack && !stack.hidden) refreshStack();
  if (programs && !programs.hidden) refreshProgramEditor(true);
  if (is41) {
    moduleMessage("");
    refreshPorts();
  }
  if (hp75) followHp75();
  fit();
}

async function resetSession() {
  if (programs && !programs.hidden && !await allowDiscard()) return;
  if (!await confirmChoice("New Calculator", "This clears this file’s state, programs, modules and settings.", "Start Fresh")) return;
  // First: a note without a session would ask about one. What was set aside stays.
  const note = await noteInTime(setAside);
  noted = undefined;
  if (!openCore(false)) {
    settingsMessage(message() || "Could not start a new calculator.");
    return;
  }
  for (const file of moduleFiles.values()) if (!file.builtIn) engine.FS.unlink(file.path);
  moduleFiles.clear();
  Object.assign(preferences, defaults);
  applyPreferences();
  try {
    localStorage.removeItem(stateKey);
    if (hp75) {
      localStorage.removeItem(packedKey);
      hp75Older = null;
    }
    storageBase = openedSession = null;
    storageKey = stateKey;
    storageWarned = heldBack = false;
    asideId = undefined;
    if (note) showAsides(note);
    notice("");
    settingsMessage("New calculator started.");
  } catch {
    storageFailure();
  }
  sessionUsed = dirty = false;
  lastPaper = 0;
  followCalculator();
}
$("reset").addEventListener("click", resetSession);
$("aside-open").addEventListener("click", openAside);

function fileName(path) {
  return path.split(/[\\/]/).pop();
}

// Starting a download does not tell us whether the user kept the file.
async function askReplace() {
  const dialog = $("replace");
  dialog.returnValue = "";
  dialog.showModal();
  await new Promise(resolve => dialog.addEventListener("close", resolve, {once: true}));
  if (dialog.returnValue !== "save") return dialog.returnValue === "open";
  download(payload.model + ".nst", snapshot());
  return confirmChoice("Open state", "Check that the file is in your downloads before replacing this calculator.",
    "Open the Other File");
}

async function restoreState(data, supplied = [], interactive = false) {
  const doc = new DOMParser().parseFromString(decoder.decode(data), "application/xml");
  const root = doc.documentElement;
  if (root.localName !== "state" || doc.querySelector("parsererror"))
    throw new Error("Choose a valid .nst state file.");
  const rom = fileName(root.getAttribute("ncd") || "").toLowerCase();
  if (rom !== firmware)
    throw new Error("Choose a state for this calculator and its firmware.");
  root.removeAttribute("overlay");
  root.removeAttribute("overlay_text");
  const modules = [];
  for (const child of [...root.children]) {
    if (child.localName === "breakpoints" ||
        (!card && child.localName === "card-slot")) child.remove();
    if (child.localName === "module") modules.push(child);
  }
  if (modules.length > (is41 ? 4 : 0))
    throw new Error("This state has modules the calculator cannot use.");
  const available = [...supplied, ...moduleFiles.values()];
  const restored = new Map();
  for (const entry of modules) {
    const path = entry.getAttribute("path") || "";
    const name = fileName(path);
    const digest = entry.getAttribute("sha256")?.toLowerCase();
    const title = entry.getAttribute("name");
    const matches = file => digest ? file.digest === digest : !title || file.title === title;
    let file = available.find(file => matches(file) && (digest || file.name.toLowerCase() === name.toLowerCase()));
    const bundled = digest ? modulesByDigest.get(digest) :
      Object.keys(payload.modules || {}).find(candidate => candidate.toLowerCase() === name.toLowerCase());
    if (bundled && !file) {
      const builtIn = await builtin(bundled);
      if (matches(builtIn)) file = builtIn;
    }
    if (!file) {
      if (!interactive) throw new Error("The saved session needs " + (name || "a module") + ".");
      file = await askForModule(name || entry.getAttribute("name") || "a module");
      if (!file) return false;
      if (!matches(file))
        throw new Error("That file does not match " + (name || "the required module") + ".");
      available.push(file);
    }
    entry.setAttribute("path", file.path);
    entry.setAttribute("sha256", file.digest);
    restored.set(file.path, file);
  }
  const state = encoder.encode(new XMLSerializer().serializeToString(doc));
  engine.FS.writeFile("/session.nst", state);
  if (interactive && sessionUsed) {
    if (!call("open", "number", kml, 2)) throw new Error(message() || "This state could not be opened.");
    if (!await askReplace()) return false;
    engine.FS.writeFile("/session.nst", state);   // a save came between
  }
  const hadPaper = interactive && printer && engine._lite_paper_lines() > 0 && engine._lite_paper(1);
  if (!openCore(true)) throw new Error(message() || "This state could not be opened.");
  if (hp75 && message()) notice(message(), 0);
  if (hadPaper) engine._lite_paper(0);
  for (const file of moduleFiles.values())
    if (!file.builtIn && !restored.has(file.path)) engine.FS.unlink(file.path);
  moduleFiles = restored;
  return true;
}

$("state-open").addEventListener("click", async () => {
  const button = $("state-open");
  button.disabled = true;
  try {
    const file = await chooseFile($("state-file"));
    if (!file) return;
    if (file.size > 8 * 1024 * 1024) throw new Error("This state file is too large.");
    if (programs && !programs.hidden && !await allowDiscard()) return;
    const opened = await restoreState(new Uint8Array(await file.arrayBuffer()), [], true);
    if (!opened) return;
    asideId = undefined;   // a copy of the one before it is offered again
    applyPreferences();
    followCalculator();
    changed();
    settingsMessage(hp75 && message() || "State opened.");
  } catch (error) {
    settingsMessage(error.message);
  } finally {
    button.disabled = false;
  }
});

const resizeBindings = [];
function trackSize(callback, ...elements) {
  let observer;
  resizeBindings.push(() => {
    observer?.disconnect();
    observer = new surface.ResizeObserver(callback);
    for (const element of elements) observer.observe(element);
  });
}
trackSize(() => {
  surface.document.body.style.setProperty("--header-height", toolbar.offsetHeight + "px");
  fit();
}, viewport, toolbar);

function floatingSize() {
  const ratio = canvas.width / canvas.height;
  const width = Math.max(360, Math.min(560, Math.round(600 * ratio)));
  return {width, height: Math.min(610, Math.round(width / ratio)) + toolbar.offsetHeight + 6};
}

// The view supplies frames, measurements and input. The original window
// keeps the emulator, audio, storage and closing handlers for its lifetime.
let mediaTimer;
function bindView() {
  surface.addEventListener("blur", releaseInputs);
  surface.document.addEventListener("visibilitychange", syncHiddenClock);
  singleSidebar = surface.matchMedia("(max-width: 1039px)");
  overlaySidebar = surface.matchMedia("(max-width: 719px)");
  singleSidebar.addEventListener("change", reduceSidebars);
  reduceSidebars(singleSidebar);
  for (const observe of resizeBindings) observe();
  if (hp75) mediaTimer = surface.setInterval(hp75MediaTimer, 50);
  applyTheme();
  fit();
  syncHiddenClock();
  animation = surface.requestAnimationFrame(animate);
}

function moveView(next) {
  if (next === surface) return;
  surface.cancelAnimationFrame(animation);
  surface.removeEventListener("blur", releaseInputs);
  surface.document.removeEventListener("visibilitychange", syncHiddenClock);
  singleSidebar.removeEventListener("change", reduceSidebars);
  if (hp75) surface.clearInterval(mediaTimer);
  surface = next;
  moveSidebars();
  if (!pageClosing && !savedForClose) checkpoint();
  bindView();
  if (!surface.document.querySelector("dialog[open]")) focusCalculator();
}

for (const dialog of document.querySelectorAll("dialog")) {
  dialog.addEventListener("close", () => {
    if (!surface.document.querySelector("dialog[open]")) focusCalculator();
  });
  if ("closedBy" in dialog) {
    dialog.closedBy = "any";
  } else {
    // Older browsers send backdrop pointer events to the dialog itself.
    function onBackdrop(event) {
      const bounds = dialog.getBoundingClientRect();
      return event.target === dialog && (event.clientX < bounds.left || event.clientX >= bounds.right ||
        event.clientY < bounds.top || event.clientY >= bounds.bottom);
    }
    let startedOutside = false;
    dialog.addEventListener("pointerdown", event => { startedOutside = onBackdrop(event); });
    dialog.addEventListener("click", event => {
      if (startedOutside && onBackdrop(event)) dialog.close();
      startedOutside = false;
    });
  }
}

async function start() {
  if (!await findSession()) return;
  const stackLink = $("stack-link");
  if (programmable) $("program-picker").hidden = !is41 && !programSlots;
  if (is41) populateModules();
  $("print-row").hidden = !printer;
  const assets = Promise.all(Object.entries(payload.files).map(async ([name, data]) => [name, await unpack(data)]));
  const wasm = await gunzip(base85Bytes(payload.wasm));
  engine = await new Promise((resolve, reject) => {
    LiteEngine({paperFontCoverage, printErr(message) {
      if (message.startsWith("warning:")) console.warn(message);
      else console.error(message);
    }, instantiateWasm(imports, receive) {
      WebAssembly.instantiate(wasm, imports).then(({instance, module}) => receive(instance, module)).catch(reject);
      return {};
    }}).then(resolve, reject);
  });
  const files = new Map(await assets);
  if (printer) {
    const font = new FontFace("HPprinter", files.get("/HPprinter.ttf"));
    document.fonts.add(await font.load());
    engine._lite_enable_printer_font();
    files.delete("/HPprinter.ttf");
  }
  engine.FS.writeFile("/" + firmware,
    withRom(files.get("/firmware.xml"), files.get("/rom"), payload.romRuns));
  for (const [path, data] of files) {
    if (path === "/firmware.xml" || path === "/rom") continue;
    engine.FS.mkdirTree(path.slice(0, path.lastIndexOf("/")) || "/");
    engine.FS.writeFile(path, data);
  }

  notice("");
  let unopened = "";
  if (storageBlocked && storageBase !== null) unopened = "The stored session is damaged.";
  else if (storageBlocked) storageFailure();
  if (hp75) await restoreHp75Media();
  const answered = hp75 && !storageBlocked && await findOlderHp75();
  if (saved?.state || saved?.packed) {
    try {
      const modules = is41 ? (saved.modules || []).map(file => stageModule(bytes(file.data), file.name)) : [];
      sessionUsed = await restoreState(storedState(saved), modules);
      if (printer && saved.paper) {
        engine.FS.writeFile("/paper", bytes(saved.paper));
        if (!engine._lite_paper(0)) notice("Could not restore the saved paper roll.");
      }
    } catch (error) {
      unopened = error.message;
    }
  }
  heldBack = unopened !== "";
  if (!sessionUsed && !openCore(false)) throw new Error(message() || "Could not open calculator.");
  if (saved) Object.assign(preferences, settingsFrom(saved));
  if (!speeds.includes(preferences.speed)) preferences.speed = defaults.speed;
  if (!["0", "1"].includes(preferences.mapping)) preferences.mapping = defaults.mapping;
  if (!["blue", "black"].includes(preferences.color)) preferences.color = defaults.color;
  if (!themes.includes(preferences.theme)) preferences.theme = defaults.theme;
  if (!stackLink.hidden && !/^R\t/m.test(call("registers", "string"))) {
    stackLink.setAttribute("aria-label", "Stack");
    stackLink.title = "Stack";
    $("stack-title").textContent = "Stack";
  }
  $("compact-row").hidden = !engine._lite_has_compact();
  $("magnify-row").hidden = hp75;
  $("beep-row").hidden = !(watch || engine._lite_beep_supported());
  applyPreferences();
  lastPaper = engine._lite_paper_revision();
  if (hp75) setupHp75();
  ready = true;
  bindView();
  setIcon();
  finishLoading();
  canvas.inert = false;
  document.body.dataset.ready = "true";
  offerFloating(onTop, floatingSize, moveView, notice);
  if (heldBack) offerHeldBack(unopened);
  else if (answered) dirty = true;
}
