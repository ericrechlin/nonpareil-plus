// SPDX-License-Identifier: GPL-2.0-or-later
"use strict";

// Run before the browser reads the bundled simulator and its assets.
let surface = window;
const $ = id => surface.document.getElementById(id);
const canvas = $("face");
const viewport = document.querySelector("main");
const toolbar = $("toolbar"), expandHeader = $("expand-header");
const onTop = $("on-top");
onTop.hidden = window !== top || !window.documentPictureInPicture?.requestWindow;
const stateKey = `nonpareil-lite:v1:${faceSetup.model}:${faceSetup.firmware}:${location.pathname}`;

// An HP-75C is stored packed. Version 1.0 cannot read that and would save over it, hence the name of its own.
const packedKey = stateKey + ":packed";
let storageBase = null, storageKey = stateKey, saved, storageBlocked = false;
try {
  storageBase = localStorage.getItem(packedKey);
  if (storageBase === null) storageBase = localStorage.getItem(stateKey);
  else storageKey = packedKey;
  saved = storageBase && JSON.parse(storageBase);
  if (storageBase !== null && !saved?.state && !saved?.packed) storageBlocked = true;
} catch {
  storageBlocked = true;
}

toolbar.hidden = saved?.collapsed === true;
if (saved?.theme === "light" || saved?.theme === "dark")
  document.documentElement.dataset.theme = saved.theme;

function faceFit(width, height, collapsed) {
  const inset = Math.min(surface.innerWidth, surface.innerHeight) * .007;
  const availableWidth = Math.max(1, viewport.clientWidth - 2 * inset);
  const availableHeight = Math.max(1, viewport.clientHeight - 2 * inset);
  let scale = Math.min(availableWidth / width, availableHeight / height);
  if (collapsed && viewport.clientWidth - width * scale < 48 &&
      viewport.clientHeight - height * scale < 48) {
    // Leave a corner for the header control before any key hit boxes are available.
    scale = Math.min(scale, Math.max(1, availableWidth - 50) / width);
  }
  return {availableWidth, scale};
}

function sizeFaceBox(width, height, scale) {
  const cssWidth = Math.max(1, Math.floor(width * scale));
  const cssHeight = Math.max(1, Math.floor(height * scale));
  canvas.style.width = cssWidth + "px";
  canvas.style.height = cssHeight + "px";
  return [cssWidth, cssHeight];
}

function sizeLoadingFace() {
  const [width, height] = (saved?.compact === true && faceSetup.compact) || faceSetup.size;
  sizeFaceBox(width, height, faceFit(width, height, saved?.collapsed === true).scale);
}

const loadingResize = new ResizeObserver(sizeLoadingFace);
loadingResize.observe(viewport);
sizeLoadingFace();

function finishLoading() {
  loadingResize.disconnect();
  $("face-loading")?.remove();
  $("face-frame").removeAttribute("data-loading");
  faceRecovered();
  saved = null;
}
