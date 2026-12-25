// SPDX-License-Identifier: GPL-2.0-or-later
const hp75Media = [null, null, null];
const hp75Output = "/hp75-dos-output";
const hp75Stamps = new Map();
// The media as last stored, and the number of that save. The number is also in localStorage, where a
// closing page can still see at once whether another window has saved since.
const hp75RevisionKey = stateKey + ":hp75";
let hp75Kept = {revision: 0, slots: [null, null, null]};
let hp75Database, hp75Revision = 0, hp75StorageBlocked = false, hp75Saving = false;
let hp75Seen = "", hp75SeenAt = 0, hp75ChangedAt = 0;
let hp75Books, hp75Rows = [];
const hp75Text = (name, ...args) => call("hp75_" + name, "string", ...args);
const hp75Notice = text => { $("hp75-status").textContent = text; };
const hp75Fs = () => engine.FS;
const hp75Exists = path => hp75Fs().analyzePath(path).exists;

/* The HP-75C's key codes, for page.js's keyboard handler. */
const hp75Navigation = {
  ArrowLeft: 0x1102, ArrowRight: 0x1103, ArrowUp: 0x1104, ArrowDown: 0x1105,
  Home: 0x1106, End: 0x1107, PageUp: 0x1108, Insert: 0x1109,
};
function hp75Scancode(event) {
  if (event.getModifierState("AltGraph")) return event.key.length === 1 ? event.key.charCodeAt(0) : undefined;
  if (event.altKey) return;
  if (event.ctrlKey && !event.shiftKey) {
    if (event.key === "Backspace") return 0x110a;
    if (event.key === "Delete") return 0x110b;
    if (event.key === "Enter") return 10;
    if (/^Key[A-Z]$/.test(event.code)) return event.code.charCodeAt(3) & 31;
  }
  if (event.key === "Shift") return 0x1300;
  if (event.key === "Control") return 0x1301;
  if (event.key === "CapsLock") return event.getModifierState("CapsLock") ? 0x1302 : 0x1303;
  if (event.ctrlKey) return;
  if (event.code === "Backquote") return 96;
  if (event.key === "Tab" && event.shiftKey) return 0x1101;
  if (/^F([1-9]|1[0-2])$/.test(event.key))
    return (event.shiftKey ? 0x1200 : 0x1000) + Number(event.key.slice(1));
  if (event.key.length === 1) return event.key.charCodeAt(0);
  return hp75Navigation[event.key] ?? namedKeys[event.key];
}

function applyHp75Media() {
  const locks = +!!hp75Media[0]?.locked + 2 * !!hp75Media[1]?.locked;
  call("hp75_devices", null, locks, ...hp75Media.map(media => media?.path || ""));
}

function hp75StorageError(message) {
  hp75StorageBlocked = true;
  hp75Notice(message + " Download any media you want to keep.");
}

async function restoreHp75Media() {
  try {
    hp75Database = await new Promise((resolve, reject) => {
      const request = indexedDB.open("nonpareil-lite-hp75", 1);
      request.onupgradeneeded = () => request.result.createObjectStore("media");
      request.onsuccess = () => resolve(request.result);
      request.onerror = () => reject(request.error);
      request.onblocked = () => reject(new Error("Storage is busy."));
    });
    hp75Database.onversionchange = () => hp75Database.close();
    const saved = await new Promise((resolve, reject) => {
      const request = hp75Database.transaction("media").objectStore("media").get(stateKey);
      request.onsuccess = () => resolve(request.result);
      request.onerror = () => reject(request.error);
    });
    if (saved) {
      hp75Kept = saved;
      hp75Revision = saved.revision;
      saved.slots.forEach((media, index) => {
        if (!media) return;
        const path = "/hp75-slot-" + index;
        hp75Fs().writeFile(path, media.data);
        hp75Media[index] = {path, name: media.name, locked: media.locked};
        hp75Stamps.set(index, hp75Stamp(hp75Media[index]));
      });
      if (saved.output) {
        hp75Fs().writeFile(hp75Output, saved.output);
        hp75Stamps.set(3, hp75Stamp({path: hp75Output}));
      }
    }
  } catch {
    hp75StorageError("The browser could not restore HP-75 media.");
  }
  if (!(hp75NotedRevision() >= hp75Revision)) noteHp75Revision();
  applyHp75Media();
}

function noteHp75Revision(revision = hp75Revision) {
  try { localStorage.setItem(hp75RevisionKey, revision); } catch {
    try { localStorage.removeItem(hp75RevisionKey); } catch {}
  }
}

function hp75NotedRevision() {
  try { return Number(localStorage.getItem(hp75RevisionKey) ?? NaN); } catch { return NaN; }
}

function hp75Stamp(media) {
  if (!media || !hp75Exists(media.path)) return "";
  const stat = hp75Fs().stat(media.path);
  return JSON.stringify([media.path, media.name, media.locked, stat.mtime.getTime(), stat.size]);
}

// What the HP-75 or the user changed since the last save: slot -> its stamp and, for a save, its contents.
function hp75Changes(contents) {
  const changes = new Map();
  [...hp75Media, {path: hp75Output}].forEach((media, index) => {
    const stamp = hp75Stamp(media);
    if (stamp !== (hp75Stamps.get(index) || "")) {
      changes.set(index, {stamp, value: contents && stamp && {
        name: media.name, locked: media.locked, data: hp75Fs().readFile(media.path),
      }});
    }
  });
  return changes;
}

function hp75Record(saved, changes) {
  const record = {...saved, revision: hp75Revision + 1, slots: [...saved.slots]};
  for (const [index, {value}] of changes) {
    if (index === 3) record.output = value?.data;
    else record.slots[index] = value || null;
  }
  return record;
}

// closing: the page has no time left to read the store first, so the whole record goes in one
// committed write, on the word of the number in localStorage. The new number is noted before it: the
// page may never hear that the write arrived, and another window must not take the old one for the last.
// Should the write fail, the number is too high, and every window reads the store first.
function saveHp75Media(closing = false) {
  if (hp75StorageBlocked || !hp75Database) return;
  closing = closing && hp75NotedRevision() === hp75Revision;
  if (hp75Saving && !closing) return;
  const changes = hp75Changes(true);
  if (!changes.size) return;
  hp75Saving = true;
  hp75ChangedAt = 0;
  try {
    const transaction = hp75Database.transaction("media", "readwrite");
    const store = transaction.objectStore("media");
    let record;
    if (closing) {
      record = hp75Record(hp75Kept, changes);
      noteHp75Revision(record.revision);
      store.put(record, stateKey);
      transaction.commit?.();
    } else {
      const request = store.get(stateKey);
      request.onsuccess = () => {
        const saved = request.result || {revision: 0, slots: [null, null, null]};
        if (saved.revision !== hp75Revision) {
          hp75StorageError("Another window saved this HP-75’s media.");
          transaction.abort();
          return;
        }
        record = hp75Record(saved, changes);
        store.put(record, stateKey);
      };
    }
    transaction.oncomplete = () => {
      hp75Kept = record;
      hp75Revision = record.revision;
      noteHp75Revision();
      for (const [index, {stamp}] of changes) hp75Stamps.set(index, stamp);
      hp75Saving = false;
    };
    transaction.onabort = () => {
      hp75Saving = false;
      if (closing) return;   // a page that is still there tries again, and says so if that fails too
      if (!hp75StorageBlocked) hp75StorageError("The browser could not save HP-75 media.");
    };
  } catch {
    hp75Saving = false;
    hp75StorageError("The browser could not save HP-75 media.");
  }
}

// Save as soon as the HP-75 pauses its writing; while it never does, every 750 ms.
function hp75MediaTimer() {
  if (hp75StorageBlocked || hp75Saving || !hp75Database) return;
  const now = performance.now();
  const seen = JSON.stringify([...hp75Changes(false)].map(([index, {stamp}]) => [index, stamp]));
  if (seen === "[]") { hp75ChangedAt = 0; return; }
  if (seen !== hp75Seen || !hp75ChangedAt) {
    hp75Seen = seen;
    hp75SeenAt = now;
    hp75ChangedAt ||= now;
  }
  if (now - hp75SeenAt >= 100 || now - hp75ChangedAt >= 750) saveHp75Media();
}

function hp75ChangeMedia(index, media) {
  const old = hp75Media[index];
  hp75Media[index] = media;
  applyHp75Media();
  if (old && old.path !== media?.path) hp75Fs().unlink(old.path);
  saveHp75Media();
  changed();
}

function hp75NextPath(index) {
  const base = "/hp75-slot-" + index;
  return hp75Media[index]?.path === base ? base + "-new" : base;
}

async function hp75Pick(input, use) {
  const file = input.files[0];
  input.value = "";
  if (!file) return;
  try {
    if (file.size > 16 * 1024 * 1024) throw new Error("Choose a file of at most 16 MB.");
    use(file.name, new Uint8Array(await file.arrayBuffer()));
  } catch (error) {
    hp75Notice(error.message);
  }
}

function hp75Options(select, options) {
  select.replaceChildren(...options.map(([value, label]) => new Option(label, value)));
}

function hp75ListFiles() {
  const value = hp75Text("directory", 0, "");
  if (value.startsWith("!")) return hp75Notice(value.slice(1));
  const select = $("hp75-resident");
  const previous = select.selectedOptions[0]?.textContent;
  const options = value.trim().split("\n").filter(Boolean).map(line => {
    const [entry, name, type] = line.split("\t");
    return [entry + ":" + name, name + " (" + type + ")"];
  });
  hp75Options(select, options.length ? options : [["", "No exportable files"]]);
  const kept = Array.from(select.options).find(option => option.textContent === previous);
  if (kept) select.value = kept.value;
  $("hp75-export").disabled = !options.length;
}

function hp75Stage(name, data) {
  hp75Fs().mkdirTree("/hp75-import");
  const path = "/hp75-import/" + (name.replace(/[^a-z0-9._-]/gi, "_").slice(-120) || "FILE");
  hp75Fs().writeFile(path, data);
  const result = hp75Text("read", path);
  hp75Fs().unlink(path);
  if (result.startsWith("!")) throw new Error(result.slice(1));
  const [source, ...rows] = result.trimEnd().split("\n");
  return {source, rows: rows.map(row => row.split("\t"))};
}

async function hp75LoadRows(rows, selected) {
  const choice = rows.map((row, index) => selected.includes(index) && row[4] === "1" ? "1" : "0");
  if (!choice.includes("1")) return hp75Notice("Select a file to load.");
  const replace = rows.filter((row, i) => choice[i] === "1" && row[5] === "1");
  if (replace.length && !await confirmChoice("Replace files in calculator memory?",
      replace.map(row => row[0]).join(", "), "Replace")) return;
  const result = hp75Text("load", choice.join(""));
  changed();
  hp75ListFiles();
  hp75Notice(result.replace(/^!/, ""));
  return !result.startsWith("!");
}

function hp75Drive(index, mediaSizes) {
  const field = $("hp75-drive-template").content.firstElementChild.cloneNode(true);
  const get = selector => field.querySelector(selector);
  const label = "HDRIVE" + (index + 1);
  get("legend").textContent = label;
  const input = get('input[type="file"]');
  const size = get("[data-size]");
  const lock = get("[data-lock]");
  hp75Options(size, mediaSizes.map((name, index) => [index, name]));
  function refresh() {
    const media = hp75Media[index];
    get("[data-media]").textContent = media?.name || "No image mounted";
    get("[data-save]").disabled = get("[data-eject]").disabled = lock.disabled = !media;
    lock.checked = !!media?.locked;
  }
  function mount(name, path) {
    hp75ChangeMedia(index, {path, name, locked: false});
    refresh();
  }
  async function replace() {
    return !hp75Media[index] || await confirmChoice("Replace " + label + " media?",
      "Download the mounted image first if you want to keep it.", "Replace image");
  }
  get("[data-mount]").onclick = () => input.click();
  input.onchange = async () => {
    if (!await replace()) { input.value = ""; return; }
    await hp75Pick(input, (name, data) => {
      const path = hp75NextPath(index);
      hp75Fs().writeFile(path, data);
      const error = hp75Text("image", path, -1);
      if (error) { hp75Fs().unlink(path); throw new Error(error); }
      mount(name, path);
    });
  };
  get("[data-new]").onclick = async () => {
    if (!await replace()) return;
    const path = hp75NextPath(index);
    const error = hp75Text("image", path, Number(size.value));
    if (error) return hp75Notice(error);
    mount(label + ".lif", path);
  };
  get("[data-save]").onclick = () => {
    const {name, path} = hp75Media[index];
    download(name, hp75Fs().readFile(path), "application/octet-stream");
  };
  get("[data-eject]").onclick = async () => {
    if (!await confirmChoice("Eject " + label + "?", "Download the image first if you want to keep it.", "Eject")) return;
    hp75ChangeMedia(index, null);
    refresh();
  };
  lock.onchange = () => {
    hp75ChangeMedia(index, {...hp75Media[index], locked: lock.checked});
  };
  refresh();
  $("hp75-drives").append(field);
}

function setupHp75() {
  sidebar("hp75", hp75ListFiles);
  const input = $("hp75-file"), checklist = $("hp75-checklist"), library = $("hp75-library");
  const books = $("hp75-books"), programs = $("hp75-programs");
  $("hp75-import").onclick = () => input.click();
  $("hp75-import-cancel").onclick = () => { checklist.hidden = true; $("hp75-import").focus(); };
  input.onchange = () => hp75Pick(input, (name, data) => {
    const {source, rows} = hp75Stage(name, data);
    hp75Rows = rows;
    $("hp75-import-source").textContent = source;
    $("hp75-import-choices").replaceChildren(...rows.map(([name, type, size, , ok, exists, note], index) => {
      const label = document.createElement("label"), checkbox = document.createElement("input");
      checkbox.type = "checkbox";
      checkbox.value = index;
      checkbox.disabled = ok !== "1";
      checkbox.checked = !checkbox.disabled;
      label.append(checkbox, [name, type, size && size + " bytes", exists === "1" && "replaces existing file", note]
        .filter(Boolean).join(" · "));
      return label;
    }));
    $("hp75-load").disabled = !rows.some(row => row[4] === "1");
    library.hidden = true;
    checklist.hidden = false;
    $("hp75-import-choices").querySelector("input:enabled")?.focus();
  });
  $("hp75-load").onclick = async () => {
    const selected = Array.from($("hp75-import-choices").querySelectorAll("input:checked"), box => +box.value);
    if (await hp75LoadRows(hp75Rows, selected)) {
      checklist.hidden = true;
      $("hp75-import").focus();
    }
  };
  $("hp75-refresh").onclick = hp75ListFiles;
  $("hp75-export").onclick = () => {
    const [index, name] = $("hp75-resident").value.split(":");
    const error = hp75Text("directory", Number(index), name);
    if (error) return hp75Notice(error.replace(/^!/, ""));
    download(name + ".75", hp75Fs().readFile("/hp75-export"), "application/octet-stream");
  };
  function bookChanged() {
    const [title, url, credit, entries] = hp75Books[+books.value];
    hp75Options(programs, entries.map(([entry, file], index) => [index, entry + " (" + file + ")"]));
    const source = $("hp75-book-source");
    source.href = url;
    source.textContent = title;
    $("hp75-book-credit").textContent = credit;
  }
  $("hp75-library-open").onclick = async () => {
    try {
      if (!hp75Books) {
        hp75Books = JSON.parse(decoder.decode(await gunzip(base85Bytes(payload.hp75Library))));
        hp75Options(books, hp75Books.map(([title], index) =>
          [index, title.replace("HP-75 Users' Library Solutions: ", "")]));
        bookChanged();
      }
      checklist.hidden = true;
      library.hidden = false;
      books.focus();
    } catch (error) {
      hp75Notice(error.message);
    }
  };
  books.onchange = bookChanged;
  $("hp75-library-close").onclick = () => { library.hidden = true; $("hp75-library-open").focus(); };
  $("hp75-library-load").onclick = async () => {
    const [, name, extension, data] = hp75Books[+books.value][3][+programs.value];
    try {
      const {rows} = hp75Stage(name + extension, bytes(data));
      await hp75LoadRows(rows, [0]);
    } catch (error) {
      hp75Notice(error.message);
    }
  };
  const mediaSizes = hp75Text("media").trim().split("\n");
  hp75Drive(0, mediaSizes);
  hp75Drive(1, mediaSizes);

  const dosInput = $("hp75-dos-file");
  function refreshDos() {
    $("hp75-input-name").textContent = hp75Media[2]?.name || "No input file";
    $("hp75-dos-remove").disabled = !hp75Media[2];
  }
  $("hp75-dos-input").onclick = () => dosInput.click();
  dosInput.onchange = () => hp75Pick(dosInput, (name, data) => {
    const path = hp75NextPath(2);
    hp75Fs().writeFile(path, data);
    hp75ChangeMedia(2, {name, path});
    refreshDos();
  });
  $("hp75-dos-remove").onclick = () => { hp75ChangeMedia(2, null); refreshDos(); };
  $("hp75-dos-rewind").onclick = () => { call("hp75_rewind", null); hp75Notice("DOSLINK pointers reset."); };
  $("hp75-dos-output").onclick = () => {
    if (!hp75Exists(hp75Output)) return hp75Notice("The HP-75 has sent no output to DOSLINK.");
    download("DOSLINK.bin", hp75Fs().readFile(hp75Output), "application/octet-stream");
  };
  refreshDos();

  const modules = hp75Text("modules").trim().split("\n").map(row => row.split("\t"));
  const ports = [1, 2, 3].map(port => {
    const label = document.createElement("label"), select = document.createElement("select");
    select.id = "hp75-port-" + port;
    select.setAttribute("aria-label", "Port " + port);
    label.append("Port " + port, select);
    hp75Options(select, [["", "Empty"], ...modules]);
    select.onchange = () => configure(port, select.value, 0);
    $("hp75-rom-ports").append(label);
    return select;
  });
  function refreshPorts() {
    const pod = call("hp75_memory", "number", 1);
    $("hp75-ram").value = call("hp75_memory", "number", 0);
    $("hp75-pod").value = pod;
    ports.forEach((select, index) => { select.value = hp75Text("port", index + 1); });
    ports[2].disabled = !!pod;
  }
  async function configure(port, file, size) {
    const removingRam = port === 0 && !size;
    const replacingPod = port === -1 && call("hp75_memory", "number", 1);
    if (!(removingRam || replacingPod) || await confirmChoice(
        removingRam ? "Remove the RAM module?" : "Change the Expansion Pod?",
        removingRam ? "Removing the module clears calculator memory." : "The current electronic disc will be erased.",
        "Continue")) {
      hp75Notice(hp75Text("configure", port, file, size));
      changed();
      hp75ListFiles();
    }
    refreshPorts();
  }
  $("hp75-ram").onchange = event => configure(0, "", Number(event.target.value));
  $("hp75-pod").onchange = event => configure(-1, "", Number(event.target.value));
  $("hp75-link").addEventListener("click", refreshPorts);
  refreshPorts();
  setInterval(hp75MediaTimer, 50);
  document.addEventListener("visibilitychange", () => { if (document.hidden) saveHp75Media(true); });
  window.addEventListener("pagehide", () => saveHp75Media(true));
}
