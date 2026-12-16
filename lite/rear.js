// SPDX-License-Identifier: GPL-2.0-or-later

const rearPanel = $("rear"), rearView = $("rear-view"), rearPicture = $("rear-picture");
let rearReady, rearFrame = "";

async function prepareRear() {
  if (!payload.rear) return;
  const data = await gunzip(base85Bytes(payload.rear));
  const buffer = engine._lite_back_alloc(data.length);
  if (!buffer) throw new Error("Could not allocate the back label.");
  engine.HEAPU8.set(data, buffer);
  if (!call("back_install", "number", payload.model, buffer, data.length))
    throw new Error("Could not read the back label.");
}

async function renderRear() {
  if (!ready || rearPanel.hidden) return;
  try {
    await (rearReady ??= prepareRear());
    if (rearPanel.hidden) return;
    const availableWidth = rearView.clientWidth, availableHeight = rearView.clientHeight;
    if (!availableWidth || !availableHeight) return;
    const label = call("back_model", "string");
    const fitLabel = portrait => {
      const ratio = call("back_ratio", "number", label, +portrait);
      if (!ratio) throw new Error("Back label unavailable.");
      const width = Math.min(availableWidth, availableHeight * ratio);
      return {portrait, width, height: width / ratio};
    };
    const landscape = fitLabel(false), portrait = fitLabel(true);
    const best = portrait.width * portrait.height > landscape.width * landscape.height ? portrait : landscape;
    const dpr = devicePixelRatio || 1;
    const width = Math.max(1, Math.floor(best.width * dpr));
    const height = Math.max(1, Math.floor(best.height * dpr));
    const frame = `${+best.portrait}:${width}:${height}:${dpr}`;
    if (frame === rearFrame) return;
    const pointer = call("back_render", "number", label, +best.portrait, width, height);
    if (!pointer) throw new Error("Could not render the back label.");
    rearPicture.width = width;
    rearPicture.height = height;
    rearPicture.style.width = width / dpr + "px";
    rearPicture.style.height = height / dpr + "px";
    drawArgbPixels(rearPicture, pointer, width, height);
    rearPicture.hidden = false;
    rearFrame = frame;
  } catch (error) {
    $("rear-status").textContent = error.message;
  }
}

sidebar("rear", renderRear, null);
new ResizeObserver(renderRear).observe(rearView);
