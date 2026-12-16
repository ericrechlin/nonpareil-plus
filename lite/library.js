// SPDX-License-Identifier: GPL-2.0-or-later
"use strict";

const library = $("program-library");
const libraryBooks = $("library-books");
const libraryEntries = $("library-entries");
const libraryLoad = $("library-load");
const libraryStatus = $("library-status");
let libraryPromise;

function titleOption(text, full = text) {
  const option = new Option(text);
  option.title = full;
  return option;
}

function bookLabel(title) {
  return title.replace(/^HP-41 Users' Library Solutions: |^HP-19C\/HP-29C Solutions: |^HP-(?:19C\/HP-29C|33E|34C|55|25|37E & HP-38E\/38C|38E\/38C) /, "");
}

async function unpackLibrary() {
  const data = await gunzip(base85Bytes(payload.library));
  const length = new DataView(data.buffer, data.byteOffset).getUint32(0, true);
  const [dictionary, books] = JSON.parse(decoder.decode(data.subarray(4, 4 + length)));
  let offset = 4 + length;
  for (const [, , entries] of books) {
    for (const entry of entries) {
      const end = offset + entry[1];
      entry[1] = data.subarray(offset, end);
      offset = end;
    }
  }
  if (offset !== data.length) throw new Error("The Program Library could not be read.");
  return [dictionary, books];
}

function libraryListing(codes, dictionary) {
  const rows = [];
  let row = [];
  let step = 0, slot = "";
  for (const code of codes) {
    if (code) {
      row.push(dictionary[code - 1]);
      continue;
    }
    if (programSlots) {
      const next = row.shift();
      if (next !== slot) {
        slot = next;
        step = 0;
      }
    }
    const number = String(++step).padStart(programSlots ? 3 : 2, "0");
    rows.push((programSlots ? slot + "-" : "") + number + "  " + row.join(" "));
    row = [];
  }
  return "model: " + (payload.firmware || payload.model) + "\n" + rows.join("\n") + "\n";
}

function showLibrary(open) {
  library.hidden = !open;
  $("program-editor").hidden = open;
  (open ? libraryBooks : $("library-open")).focus();
}

async function chooseBook() {
  const [, books] = await libraryPromise;
  const [title, url, entries, credit] = books[libraryBooks.selectedIndex];
  const source = $("library-source");
  source.hidden = !url;
  if (url) source.href = url;
  source.textContent = title;
  $("library-credit").textContent = credit;
  libraryEntries.replaceChildren(...entries.map(([title]) => titleOption(title)));
  libraryEntries.selectedIndex = 0;
  showProgramTitle();
  libraryLoad.disabled = false;
  libraryStatus.textContent = "";
}

$("library-open").hidden = false;
$("library-open").addEventListener("click", async () => {
  showLibrary(true);
  if (libraryPromise) return;
  libraryStatus.textContent = "Opening Program Library…";
  try {
    libraryPromise = unpackLibrary();
    const [, books] = await libraryPromise;
    libraryBooks.replaceChildren(...books.map(([title]) => titleOption(bookLabel(title), title)));
    libraryBooks.selectedIndex = 0;
    await chooseBook();
  } catch (error) {
    libraryPromise = undefined;
    libraryStatus.textContent = error.message;
  }
});
$("library-back").addEventListener("click", () => showLibrary(false));
libraryBooks.addEventListener("change", chooseBook);
function showProgramTitle() {
  $("library-program-title").textContent = libraryEntries.selectedOptions[0]?.text || "";
  libraryStatus.textContent = "";
}
libraryEntries.addEventListener("change", showProgramTitle);

const moduleNames = {
  "82143a.mod": "HP 82143A printer", "TIME.MOD": "HP Time module",
  "EXT-FUNS.MOD": "HP Extended Functions module", "CARD-RDR.MOD": "HP card reader",
  "WAND.MOD": "HP bar-code wand"
};

libraryLoad.addEventListener("click", async () => {
  libraryLoad.disabled = true;
  try {
    const [dictionary, books] = await libraryPromise;
    const [title, data, size = 0, modules = []] = books[libraryBooks.selectedIndex][2][libraryEntries.selectedIndex];
    const missing = modules.filter(name => !call("library_has_module", "number", name));
    const append = check => engine.ccall("lite_library_append", "number",
      ["array", "number", "number", "number"], [data, data.length, size, check]);
    const warnings = [];
    if (is41) {
      const capacity = append(1);
      if (!capacity) throw new Error(message());
      if (missing.length)
        warnings.push("This program requires " + missing.map(name => moduleNames[name] || name).join(", ") + ".");
      if (capacity === 2) warnings.push(message());
    }

    if (warnings.length) {
      if ($("program-text").value !== programBaseline || $("program-name").value)
        warnings.push("Loading discards your unapplied edits.");
      if (!await confirmChoice("Load Program?", warnings.join(" "), "Load Anyway")) return;
    } else if (is41 || payload.model === "55") {
      if (!await allowDiscard()) return;
    } else {
      const edited = $("program-text").value !== programBaseline || $("program-name").value;
      const question = edited ? "Loading this program discards unapplied edits and replaces the programs in memory." :
        "Loading this program replaces the programs in memory.";
      if (!await confirmChoice("Load Program?", question, "Load")) return;
    }
    let loaded;
    if (is41) {
      loaded = append(0);
    } else {
      loaded = call("library_keyin", "number", libraryListing(data, dictionary));
    }
    if (!loaded) throw new Error(message());
    programMenu();
    selectProgram(loaded - 1);
    showLibrary(false);
    $("program-text").focus();
    $("program-status").textContent = title + " loaded.";
    changed();
  } catch (error) {
    libraryStatus.textContent = error.message;
  } finally {
    libraryLoad.disabled = false;
  }
});
