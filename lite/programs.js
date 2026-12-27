// SPDX-License-Identifier: GPL-2.0-or-later

let programIndex = 0, programBaseline = "";
const oldListingComment = /^\uFEFF?# Nonpareil program listing 1(?:\r?\n|$)/;
const modelLine = /^[\t ]*model:[\t ]*([^\r\n]*)\r?\n?/im;

function listingBody(text) {
  return text.replace(oldListingComment, "").replace(/^\uFEFF/, "").replace(modelLine, (header, model) => {
    const id = model.split("#", 1)[0].trim().toLowerCase().replace(/^hp-?/, "");
    return id === (payload.firmware || payload.model) ? "" : header;
  });
}

function listingText(text) {
  if (text.includes("\0") || text.length > 262144)
    throw new Error("The listing contains an invalid character or is too large.");
  return text;
}

function selectProgram(index) {
  programIndex = index;
  $("program-select").value = String(index);
  $("program-name-row").hidden = index >= 0 || !is41;
  $("program-name").value = "";
  programBaseline = listingBody(call("program_text", "string", index) || "");
  const listing = $("program-text");
  listing.value = programBaseline;
  listing.setSelectionRange(0, 0);
  listing.scrollTop = 0;
  $("program-status").textContent = "";
  refreshProgramButtons();
}

function refreshProgramButtons() {
  $("program-revert").disabled = $("program-text").value === programBaseline;
  $("program-delete").hidden = !is41;
  $("program-delete").disabled = programIndex < 0;
}

$("program-text").addEventListener("input", refreshProgramButtons);

$("program-revert").addEventListener("click", async () => {
  if ($("program-revert").disabled ||
      !await confirmChoice("Revert Program?", "Discard the listing edits and reload the program from the calculator?", "Revert")) return;
  const name = $("program-name").value;
  selectProgram(programIndex);
  $("program-name").value = name;
  $("program-text").focus();
});

$("program-delete").addEventListener("click", async () => {
  const index = programIndex;
  if (!is41 || index < 0) return;
  const name = $("program-select").selectedOptions[0].text;
  const draft = programHasDraft() ? " Unapplied edits will also be discarded." : "";
  if (!await confirmChoice("Delete Program?", `Delete “${name}” from the calculator?${draft}`, "Delete")) return;
  if (!call("program_delete", "number", index)) {
    $("program-status").textContent = "Error: " + (message() || "Could not delete this program.");
    return;
  }
  programMenu();
  selectProgram(Math.min(index, engine._lite_program_count() - 1));
  $("program-status").textContent = "Program deleted.";
  changed();
});

function programMenu() {
  if (!is41 && !programSlots) return;
  const names = call("program_names", "string").split("\n").filter(Boolean);
  const options = names.map((name, i) => new Option(name, i));
  if (is41) options.push(new Option("New program…", -1));
  $("program-select").replaceChildren(...options);
}

function programHasDraft() {
  return $("program-text").value !== programBaseline || Boolean($("program-name").value);
}

function allowDiscard() {
  return !programHasDraft() ||
    confirmChoice("Discard Program Changes?", "Program Memory has unapplied edits.", "Discard Changes");
}

// Closing the editor alone can apply a program. Opening a state or
// starting fresh would immediately erase it, so keep allowDiscard separate.
async function closeProgram() {
  if (!programHasDraft()) return true;
  const apply = document.createElement("button");
  apply.value = "apply";
  apply.textContent = "Apply";
  $("confirm-action").before(apply);
  const discard = await confirmChoice("Program Memory", "Apply your edits before closing?", "Discard edits");
  apply.remove();
  return discard || ($("confirm").returnValue === "apply" && applyProgram());
}

function refreshProgramEditor(replaced = false) {
  if (!replaced && programHasDraft()) return;
  $("library-status").textContent = "";
  programMenu();
  selectProgram(is41 && !engine._lite_program_count() ? -1 : 0);
}

sidebar("programs", () => {
  // Closing the sidebar already settled its edits.
  $("program-editor").hidden = false;
  $("program-library").hidden = true;
  refreshProgramEditor(true);
  $("program-text").focus();
}, "program-close");

$("program-select").addEventListener("change", async event => {
  const next = Number(event.target.value);
  event.target.value = String(programIndex);
  if (await allowDiscard()) selectProgram(next);
});

$("program-apply").addEventListener("click", applyProgram);
function applyProgram() {
  const out = $("program-status");
  const showError = text => { out.textContent = text.startsWith("Error: ") ? text : `Error: ${text}`; };
  let text;
  try {
    text = listingText($("program-text").value);
  } catch (error) {
    showError(error.message);
    return;
  }
  const name = $("program-name").value.trim();
  const applied = call("program_apply", "number", programIndex, text, name);
  if (!applied) {
    showError(message() || "Could not apply this program.");
    return;
  }
  programMenu();
  selectProgram(applied - 1);
  out.textContent = "Program applied.";
  changed();
  return true;
}

$("program-open").addEventListener("click", async () => {
  try {
    const file = await chooseFile($("program-file"));
    if (!file) return;
    if (file.size > 262144) throw new Error("This program is too large.");
    const text = await file.text();
    listingText(text);
    if (await allowDiscard()) {
      $("program-text").value = listingBody(text);
      refreshProgramButtons();
    }
  } catch (error) {
    $("program-status").textContent = error.message;
  }
});
$("program-save").addEventListener("click", () => {
  try {
    let text = listingText($("program-text").value).replace(oldListingComment, "");
    if (!is41) {
      text = call("program_export", "string", programIndex, text);
      if (!text) throw new Error(message() || "Invalid program listing.");
    }
    download(`hp-${payload.model}.${payload.model === "65" ? "prog" : "txt"}`, text, "text/plain");
  } catch (error) {
    $("program-status").textContent = error.message;
  }
});
