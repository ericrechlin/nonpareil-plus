// SPDX-License-Identifier: GPL-2.0-or-later

function stageModule(data, originalName) {
  let name = originalName.replace(/[^a-zA-Z0-9_. -]/g, "_").slice(-96);
  if (!/\.mod$/i.test(name)) throw new Error("Choose a .MOD file.");
  engine.FS.writeFile("/candidate.mod", data);
  try {
    const digest = call("module_digest", "string", "/candidate.mod");
    if (!digest) throw new Error(message());
    const builtinName = modulesByDigest.get(digest);
    if (builtinName) name = builtinName;
    const title = call("module_title", "string");
    const path = "/modules/" + digest + "/" + name;
    engine.FS.mkdirTree(path.slice(0, path.lastIndexOf("/")));
    engine.FS.writeFile(path, data);
    return {digest, path, name, title, data, builtIn: Boolean(builtinName)};
  } finally {
    engine.FS.unlink("/candidate.mod");
  }
}

const builtInModules = new Map();
const modulesByDigest = new Map(Object.entries(payload.modules || {}).map(([name, info]) => [info.sha256, name]));
let moduleBundle;
async function builtin(name) {
  if (!builtInModules.has(name)) {
    const info = payload.modules[name];
    const data = await (moduleBundle ??= unpack(payload.moduleBytes));
    builtInModules.set(name, stageModule(data.subarray(info.offset, info.offset + info.length), name));
  }
  return builtInModules.get(name);
}

function populateModules() {
  const fileChoice = $("module-choice").options[0];
  const groups = new Map();
  for (const [name, info] of Object.entries(payload.modules)) {
    if (!groups.has(info.group)) {
      const group = document.createElement("optgroup");
      group.label = info.group;
      $("module-choice").insertBefore(group, fileChoice);
      groups.set(info.group, group);
    }
    groups.get(info.group).append(new Option(info.label, name));
  }
  $("module-choice").value = "EXT-MEM.MOD";
}

async function readModule(file) {
  if (file.size > 2 * 1024 * 1024) throw new Error("This .MOD file is too large.");
  return stageModule(new Uint8Array(await file.arrayBuffer()), file.name);
}

function refreshPorts() {
  if (!is41) return;
  $("wand-link").hidden = !engine._lite_has_wand();
  if ($("wand-link").hidden) closeSidebar("wand", false);
  else if (!$("wand").hidden) refreshWand();
  const names = call("ports", "string").split("\n").slice(0, 4);
  $("ports").replaceChildren();
  let next = 0;
  for (const [index, name] of names.entries()) {
    const port = index + 1, owner = engine._lite_port_owner(port);
    const item = document.createElement("li"), label = document.createElement("span");
    const content = name || (owner ? "Used by port " + owner : "Empty");
    label.textContent = "Port " + port + " · " + content;
    item.append(label);
    $("port").options[index].disabled = owner > 0 && owner !== port;
    if (!owner && !next) next = port;
    if (name) {
      const button = document.createElement("button");
      button.type = "button";
      button.textContent = "Unplug";
      button.setAttribute("aria-label", "Unplug port " + (index + 1));
      button.onclick = async () => {
        if (!await confirmChoice("Unplug Module", "Memory in " + name + " will be cleared.", "Unplug")) return;
        changeModule(index + 1, "");
        $("port").focus();
      };
      item.append(button);
    }
    $("ports").append(item);
  }
  if (next) $("port").value = String(next);
  else if (!$("port").value || $("port").selectedOptions[0].disabled)
    $("port").selectedIndex = Array.from($("port").options).findIndex(option => !option.disabled);
}

function moduleMessage(text) { $("modules-status").textContent = text; }

function changeModule(port, path) {
  if (!call("module_change", "number", port, path)) {
    moduleMessage(message() || "Could not change this port.");
    return false;
  }
  moduleMessage(path ? "Module plugged in." : "Module unplugged.");
  refreshPorts();
  changed();
  return true;
}

$("plug").addEventListener("click", async () => {
  const port = Number($("port").value);
  const button = $("plug");
  button.disabled = true;
  try {
    let module;
    const choice = $("module-choice").value;
    if (choice !== "file") module = await builtin(choice);
    else {
      const file = await chooseFile($("module-file"));
      if (!file) return;
      module = await readModule(file);
    }
    const info = module.builtIn ? payload.modules[module.name] : null;
    const owners = [1, 2, 3, 4].map(i => engine._lite_port_owner(i));
    const width = info?.ports || 1;
    if (port + width > 5 || owners.slice(port - 1, port + width - 1).some(owner => owner && owner !== port)) {
      const needed = width === 1 ? "a free port" : width + " consecutive ports";
      throw new Error((info?.label || module.name) + " needs " + needed + " starting at the selected port.");
    }
    const dependencies = [];
    for (const name of info?.requires || []) {
      const required = payload.modules[name];
      if (call("installed_module", "string", port) === required.sha256)
        throw new Error(info.label + " needs " + required.label + ". Choose a port that keeps it installed.");
      if (owners.some((owner, i) => owner === i + 1 && owner !== port &&
                      call("installed_module", "string", owner) === required.sha256))
        continue;
      const index = owners.findLastIndex((owner, i) => !owner && (i < port - 1 || i >= port + width - 1));
      if (index < 0) throw new Error(info.label + " needs " + required.label + " and a free port for it.");
      owners[index] = index + 1;
      dependencies.push({port: index + 1, module: await builtin(name)});
    }
    if (dependencies.length) {
      const additions = dependencies.map(({port, module}) => payload.modules[module.name].label + " in port " + port);
      if (!await confirmChoice("Plug In Required Modules", info.label + " also needs " + additions.join(" and ") + ".", "Plug In")) return;
    }
    if (call("ports", "string").split("\n")[port - 1] &&
        !await confirmChoice("Replace Module", "Memory in the module in port " + port + " will be cleared.", "Replace")) return;
    if (!dependencies.length) {
      if (!changeModule(port, module.path)) return;
      moduleFiles.set(module.path, module);
    } else {
      const [first, second] = dependencies;
      if (!call("install_with_dependencies", "number", port, module.path, first.port, first.module.path,
                second?.port || 0, second?.module.path || ""))
        throw new Error(message());
      moduleFiles.set(module.path, module);
      for (const {module: needed} of dependencies) moduleFiles.set(needed.path, needed);
      moduleMessage("Module and its required modules plugged in.");
      refreshPorts();
      changed();
    }
    focusCalculator();
  } catch (error) {
    moduleMessage(error.message);
  } finally {
    button.disabled = false;
  }
});

async function askForModule(name) {
  const dialog = $("missing");
  $("missing-text").textContent = "This state needs " + name + ". Choose its .MOD file to continue.";
  dialog.returnValue = "";
  dialog.showModal();
  await new Promise(resolve => dialog.addEventListener("close", resolve, {once: true}));
  if (dialog.returnValue !== "choose") return null;
  const file = await chooseFile($("module-file"));
  return file ? readModule(file) : null;
}

sidebar("modules", refreshPorts);

const refreshWand = wandPanel($("wand-host"), query => call("wand_tree", "string", query),
  (action, data) => {
    const error = call("wand_send", "string", action, data);
    if (!error) changed();
    return error;
  }, file => payload.modules[file]?.description || file);
sidebar("wand", refreshWand, "wand-entry");
setInterval(() => { if (ready && !$("wand").hidden) refreshWand(); }, 1000);
