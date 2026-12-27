// SPDX-License-Identifier: GPL-2.0-or-later

function decodeCardArchive(data) {
  const size = new DataView(data.buffer, data.byteOffset, data.byteLength).getUint32(0, true);
  const [keys, catalog] = JSON.parse(decoder.decode(data.subarray(4, 4 + size)));
  const identities = new Map(), pacs = [];
  let offset = 4 + size;
  for (const [name, groups, rows, media] of catalog) {
    const folder = "/cards/" + name;
    const collection = {folder, media, groups, entries: []};
    const groupEntries = new Map(groups.map(([pac, title]) => [pac, {title: title.replace(/^HP-(?:65|67(?:\/97)?|97) /, ""), entries: []}]));
    const names = new Map(groups.map(([pac]) => [pac, new Set()]));
    for (const [pac, id, , printed] of rows) names.get(pac).add(printed || id);
    for (const [index, row] of rows.entries()) {
      const [pac, id, filename, printed, title, mediaSize, artSize, provenance, first, labels, fullTitle] = row;
      const base = printed.replace(/-[1-9]\d{0,2}$/, "");
      const groupNames = names.get(pac);
      const hasFirstSide = groupNames.has(base) || groupNames.has(base + "-1");
      const number = hasFirstSide ? base : printed;
      const display = name.includes("-ul-") ? fullTitle || title : `${number} · ${title}`;
      const entry = {collection, index, pac, id, filename, printed, title, display, provenance, first, labels,
        path: folder + "/" + filename, media: data.subarray(offset, offset + mediaSize),
        art: data.subarray(offset + mediaSize, offset + mediaSize + artSize)};
      offset += mediaSize + artSize;
      identities.set(cardIdentity(pac, id, filename), entry);
      collection.entries.push(entry);
      groupEntries.get(pac).entries.push(entry);
    }
    pacs.push(...groupEntries.values());
  }
  if (offset !== data.length) throw new Error("Invalid card library archive.");
  return {keys, pacs, identities};
}

function cardIdentity(pac, id, file) { return JSON.stringify([pac, id, file]); }

function cardXml(value) {
  return value.replaceAll("&", "&amp;").replaceAll("<", "&lt;").replaceAll('"', "&quot;");
}

function cardManifest(collection) {
  const kind = card.extension === "prog" ? "hp65-prog" : "hp67-xml";
  const groups = collection.groups.map(([id, name]) => `<pac id="${cardXml(id)}" name="${cardXml(name)}"/>`);
  const entries = collection.entries.map(entry => {
    const fields = {pac: entry.pac, id: entry.id, file: entry.filename,
      name: entry.printed, title: entry.title, provenance: entry.provenance, "first-track": entry.first};
    const labels = Object.entries(entry.labels || {}).map(([key, value]) =>
      `<label key="${key}">${cardXml(value || "")}</label>`);
    const nodes = Object.entries(fields).filter(([, value]) => value).map(([tag, value]) =>
      `<${tag}>${cardXml(value)}</${tag}>`);
    return `<card kind="${kind}">${nodes.join("")}${labels.join("")}</card>`;
  });
  const media = collection.media ? ` media="${cardXml(collection.media)}"` : "";
  return `<library version="1"${media}>${groups.join("")}${entries.join("")}</library>`;
}

function decodeCardMedia(data, keys) {
  if (card.extension === "prog") {
    const count = data[1];
    const lines = Array.from(data.subarray(2, 2 + count), code => keys[code]);
    return (data[0] ? "PROTECT\n" : "") + ["PROG " + count, ...lines, ""].join("\n") +
      decoder.decode(data.subarray(2 + count));
  }
  const lines = [`<magcard version="1.0" word-size="28" word-count="34" write-protect="${data[0]}">`];
  for (let i = 1; i < 120; i += 7) {
    const a = (data[i] << 20) | (data[i + 1] << 12) | (data[i + 2] << 4) | (data[i + 3] >> 4);
    const b = ((data[i + 3] & 15) << 24) | (data[i + 4] << 16) | (data[i + 5] << 8) | data[i + 6];
    for (const word of [a, b]) lines.push("<word>" + word.toString(16).padStart(7, "0") + "</word>");
  }
  lines.push(decoder.decode(data.subarray(120)), "</magcard>");
  return lines.join("\n");
}

function decodeCardArt(data) {
  const lines = [];
  let i = 0;
  while (i < data.length) {
    const start = i;
    while (i < data.length && data[i] && data[i] !== 10) i++;
    const head = decoder.decode(data.subarray(start, i));
    if (data[i++] === 10) {
      lines.push(head);
      continue;
    }
    const path = [head];
    const point = [0, 0];
    let axis = 0;
    for (;;) {
      let byte = data[i++], value = byte & 127, shift = 7;
      while (byte & 128) {
        byte = data[i++];
        value |= (byte & 127) << shift;
        shift += 7;
      }
      if (value === 0) break;
      if (value <= 3) path.push("MLZ"[value - 1]);
      else {
        const delta = value - 4;
        point[axis] += delta & 1 ? -(delta + 1) / 2 : delta / 2;
        path.push(point[axis]);
        axis ^= 1;
      }
    }
    lines.push(path.join(" "));
  }
  return lines.join("\n") + "\n";
}

const cardPanel = $("cards"), labelDialog = $("card-label-dialog"), cardPacs = $("card-pacs");
const cardList = $("card-list"), cardPreview = $("card-preview");
const cardLabelMeasure = document.createElement("canvas").getContext("2d");
const cardGraphemes = new Intl.Segmenter();
const cardNameOrder = new Intl.Collator("en", {numeric: true});
const eraseCardLabel = payload.model === "65" ? "Erase program" : "Erase steps";
const cardLines = payload.model === "65" ? 3 : 2;
const labelKeys = [..."ABCDE"].map(key => {
  const label = document.createElement("label"), input = document.createElement("textarea");
  label.append(key, input);
  input.className = "card-label-key";
  input.rows = cardLines;
  input.maxLength = 39;
  $("card-label-fields").append(label);
  return input;
});
const bandImage = document.createElement("canvas");
let bundledCards, archivePromise, selectedCards = [], cardBandKey, cardBandRect, pendingCard;
let selectCurrentOnOpen = false, labelEntry;

const cardText = text => { $("card-status").textContent = text; };
const currentField = index => call("card_field", "string", index) || "";
function currentCardEntry() {
  return bundledCards?.identities.get(cardIdentity(currentField(7), currentField(8), currentField(9)));
}

async function openCardArchive() {
  return archivePromise ??= gunzip(base85Bytes(payload.cards)).then(data => {
    bundledCards = decodeCardArchive(data);
    bundledCards.pacs.sort((a, b) => cardNameOrder.compare(a.title, b.title));
    for (const [index, {title, entries}] of bundledCards.pacs.entries()) {
      entries.sort((a, b) => cardNameOrder.compare(a.printed, b.printed) || cardNameOrder.compare(a.id, b.id));
      cardPacs.add(new Option(title, index));
    }
    return bundledCards;
  });
}

function stageCardArt(entry) {
  if (!entry) return "";
  const path = entry.path + ".vector";
  if (entry.art.length && !engine.FS.analyzePath(path).exists) {
    engine.FS.mkdirTree(entry.collection.folder);
    engine.FS.writeFile(path, decodeCardArt(entry.art));
  }
  return entry.path;
}

function stageCardCollection(collection) {
  const manifest = collection.folder + "/manifest.xml";
  if (!engine.FS.analyzePath(manifest).exists) {
    engine.FS.mkdirTree(collection.folder);
    for (const entry of collection.entries)
      engine.FS.writeFile(entry.path, decodeCardMedia(entry.media, bundledCards.keys));
    engine.FS.writeFile(manifest, cardManifest(collection));
  }
  return manifest;
}

function offerCurrentCard() {
  if (!cardPacs.querySelector('option[value="current"]'))
    cardPacs.add(new Option("Current Card", "current"));
}

function useCurrentCard() {
  offerCurrentCard();
  cardPacs.value = "current";
  refreshCardList();
}

function fitCardLabels() {
  const first = cardList.options[0];
  if (!first || !cardList.clientWidth) return;
  const style = getComputedStyle(first);
  cardLabelMeasure.font = style.font;
  // Native list boxes can draw an overlay scrollbar inside the options' width.
  const width = first.clientWidth - parseFloat(style.paddingLeft) - parseFloat(style.paddingRight) - 18;
  const fits = label => cardLabelMeasure.measureText(label).width <= width;
  const used = new Set(selectedCards.filter(entry => fits(entry.display)).map(entry => entry.display));
  for (const [index, entry] of selectedCards.entries()) {
    let label = entry.display;
    if (!fits(label)) {
      // Keep the entire side description and trim between the start and end of the title.
      const suffix = label.match(/ \((?:card \d+ )?side [^()]+\)$/i)?.[0] || "";
      const title = suffix ? label.slice(0, -suffix.length) : label;
      const letters = Array.from(cardGraphemes.segment(title), part => part.segment);
      for (let keep = letters.length - 1; keep >= 1; keep--) {
        const prefix = Math.ceil(keep * 2 / 3);
        const ending = letters.slice(letters.length - (keep - prefix)).join("").trimStart();
        const shortened = letters.slice(0, prefix).join("").trimEnd() + "…" + ending + suffix;
        if (fits(shortened) && !used.has(shortened)) {
          label = shortened;
          break;
        }
      }
    }
    used.add(label);
    if (cardList.options[index].text !== label) cardList.options[index].text = label;
  }
}

new ResizeObserver(fitCardLabels).observe(cardList);

function refreshCardList() {
  const group = bundledCards?.pacs[Number(cardPacs.value)];
  selectedCards = cardPacs.value === "current" ? [] : group?.entries || [];
  cardList.replaceChildren();
  for (const [index, entry] of selectedCards.entries()) {
    const option = new Option(entry.display, index);
    option.title = entry.display;
    option.setAttribute("aria-label", entry.display);
    cardList.add(option);
  }
  fitCardLabels();
  if (cardList.length) cardList.selectedIndex = 0;
  refreshCardControls();
}

function selectedCard() { return selectedCards[cardList.selectedIndex]; }

function refreshCardControls() {
  const busy = Boolean(engine._lite_card_busy());
  const current = engine._lite_card_current();
  const active = cardPacs.value === "current";
  const entry = selectedCard();
  $("card-record").disabled = $("card-open").disabled = busy;
  $("card-label").disabled = $("card-save").disabled = busy || !(entry || (active && current));
  $("card-show").disabled = $("card-load").disabled = busy || !entry;
  if (cardPanel.hidden) return;
  const {width, height} = cardPreview;
  const ctx = cardPreview.getContext("2d");
  ctx.clearRect(0, 0, width, height);
  const visible = active ? Boolean(current) : Boolean(entry);
  $("card-title").textContent = (active ? currentCardEntry() : entry)?.display || (active ? currentField(0) : "");
  if (visible) {
    const path = stageCardArt(active ? currentCardEntry() : entry);
    const pointer = call("card_preview", "number", path, +active, width, height);
    if (pointer) drawArgbPixels(cardPreview, pointer, width, height);
  }
}

function performCardAction(entry, show) {
  const manifest = stageCardCollection(entry.collection);
  stageCardArt(entry);
  const ok = call("card_action", "number", manifest, entry.index, +show);
  cardText(message());
  changed();
  return ok;
}

async function refreshCardPanel() {
  cardText("");
  refreshCardControls();
  try {
    await openCardArchive();
    if (engine._lite_card_current()) offerCurrentCard();
    if (selectCurrentOnOpen) useCurrentCard();
    else {
      if (cardPacs.selectedIndex < 0) cardPacs.selectedIndex = 0;
      refreshCardList();
    }
    selectCurrentOnOpen = false;
  } catch (error) {
    cardText(error.message);
  }
}
sidebar("cards", refreshCardPanel);
cardPacs.addEventListener("change", refreshCardList);
cardList.addEventListener("change", refreshCardControls);

$("card-show").addEventListener("click", () => {
  const entry = selectedCard();
  if (entry && performCardAction(entry, true)) {
    if (overlaySidebar.matches) closeSidebar("cards");
    else focusCalculator();
  }
});
function cardRead() {
  if (!programs.hidden && !programHasDraft()) selectProgram(programIndex);
}
$("card-load").addEventListener("click", async () => {
  const entry = selectedCard();
  if (!entry) return;
  stageCardCollection(entry.collection);
  const warning = call("card_erase_warning", "string", entry.path);
  if (warning && !await confirmChoice("Blank Card", warning, eraseCardLabel)) return;
  if (performCardAction(entry, false)) {
    cardRead();
    if (overlaySidebar.matches) closeSidebar("cards");
    else focusCalculator();
  }
});

function insertCard(path, blank) {
  if (!call("card_insert", "number", path, +blank)) {
    cardText(blank ? "The reader could not record a card." :
      `The reader could not open this card. Choose a .${card.extension} file for ${document.title}.`);
    return;
  }
  pendingCard = blank ? "record" : "read";
  cardText(blank ? "Recording card…" : "Reading card…");
  useCurrentCard();
  changed();
}

$("card-file").accept = "." + card.extension;
$("card-open").addEventListener("click", async () => {
  const file = await chooseFile($("card-file"));
  if (!file) return;
  if (!file.size || file.size > 65536) {
    cardText(`Choose a .${card.extension} card file up to 64 KB.`);
    return;
  }
  if (engine._lite_card_record_mode(card.switch, card.write)) {
    cardText("Set the calculator’s switch to RUN before opening a card.");
    return;
  }
  try {
    engine.FS.writeFile("/card-input", new Uint8Array(await file.arrayBuffer()));
    const warning = call("card_erase_warning", "string", "/card-input");
    if (warning && !await confirmChoice("Blank Card", warning, eraseCardLabel)) return;
    insertCard("/card-input", false);
  } catch (error) {
    cardText(error.message);
  } finally {
    if (engine.FS.analyzePath("/card-input").exists) engine.FS.unlink("/card-input");
  }
});

$("card-record").addEventListener("click", () => {
  if (!engine._lite_card_record_mode(card.switch, card.write)) {
    cardText("Set the calculator’s switch to W/PRGM before recording a card.");
    return;
  }
  insertCard("", true);
});

$("card-save").addEventListener("click", () => {
  const entry = selectedCard();
  let data, filename;
  if (entry) {
    data = decodeCardMedia(entry.media, bundledCards.keys);
    filename = entry.filename;
  } else {
    const shown = engine._lite_card_current() === 2;
    const original = shown ? currentCardEntry() : undefined;
    if (original) stageCardCollection(original.collection);
    const ok = shown ? original && call("card_save_shown", "number", original.path) : engine._lite_card_save();
    if (!ok) {
      cardText("Could not save the magnetic card.");
      return;
    }
    data = engine.FS.readFile("/saved-card");
    filename = original?.filename || `${payload.model}-card.${card.extension}`;
  }
  download(filename, data, card.extension === "prog" ? "text/plain" : "application/xml");
  cardText("Card saved.");
});

$("card-label").addEventListener("click", () => {
  const entry = selectedCard();
  labelEntry = entry && currentCardEntry() !== entry ? entry : undefined;
  $("card-label-title").value = labelEntry?.title ?? currentField(0);
  for (const [index, input] of labelKeys.entries())
    input.value = labelEntry ? labelEntry.labels?.["ABCDE"[index]] || "" : currentField(index + 2);
  $("card-label-status").textContent = "";
  labelDialog.showModal();
  $("card-label-title").focus();
});
$("card-label-cancel").addEventListener("click", () => labelDialog.close());
$("card-label-form").addEventListener("submit", event => {
  event.preventDefault();
  const fields = [$("card-label-title").value, ...labelKeys.map(input => input.value)];
  if (!call("card_label", "number", 1, ...fields)) {
    $("card-label-status").textContent =
      `Shorten the title or key labels. The limits are 79 characters for the title and 39 per key. Some characters count as more than one. Each key can have up to ${cardLines} lines.`;
    return;
  }
  if (labelEntry && !performCardAction(labelEntry, true)) {
    $("card-label-status").textContent = message();
    return;
  }
  if (!call("card_label", "number", 0, ...fields)) {
    $("card-label-status").textContent = "Could not label this card.";
    return;
  }
  labelDialog.close();
  useCurrentCard();
  cardText("Label saved.");
  changed();
});

cards = {
  get pending() { return Boolean(pendingCard); },
  reset() {
    pendingCard = undefined;
    cardBandKey = undefined;
    selectCurrentOnOpen = Boolean(engine._lite_card_current());
    if (currentField(8)) openCardArchive().catch(error => notice(error.message));
    if (!selectCurrentOnOpen && cardPacs.value === "current") {
      cardPacs.querySelector('option[value="current"]')?.remove();
      if (cardPacs.length) cardPacs.selectedIndex = 0;
      refreshCardList();
    }
    if (!cardPanel.hidden) refreshCardPanel();
  },
  tick() {
    if (!pendingCard || engine._lite_card_busy()) return;
    const text = pendingCard === "record"
      ? engine._lite_card_written() ? "Card recorded." : "Recording failed. The card is blank."
      : "Card read.";
    cardText(text);
    if (pendingCard === "read") cardRead();
    pendingCard = undefined;
    refreshCardControls();
    changed();
  },
  updateBand(width, height) {
    const key = [engine._lite_card_revision(), width, height, !!bundledCards].join("/");
    if (key === cardBandKey) return false;
    cardBandKey = key;
    cardBandRect = undefined;
    if (!engine._lite_card_current()) return true;
    const path = stageCardArt(currentCardEntry());
    const pixels = call("card_band", "number", path);
    if (pixels) {
      const rect = engine._lite_card_band_rect();
      const [x, y, w, h] = new Int32Array(engine.HEAPU8.buffer, rect, 4);
      bandImage.width = w;
      bandImage.height = h;
      drawArgbPixels(bandImage, pixels, w, h);
      cardBandRect = [x, y];
    }
    return true;
  },
  drawBand(ctx) {
    if (cardBandRect) ctx.drawImage(bandImage, ...cardBandRect);
  }
};
