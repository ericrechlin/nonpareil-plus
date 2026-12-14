/* SPDX-License-Identifier: GPL-2.0-or-later */
'use strict';

self.onmessage = async ({data}) => {
  try {
    importScripts(data.glue);
    const module = await Nonpareil({locateFile: () => data.wasm});
    for (const [path, bytes] of data.files) {
      module.FS.mkdirTree(path.slice(0, path.lastIndexOf('/')) || '/');
      module.FS.writeFile(path, bytes);
    }
    const args = [data.kml, data.reader, data.card].map(value => {
      const length = module.lengthBytesUTF8(value) + 1;
      const pointer = module._malloc(length);
      module.stringToUTF8(value, pointer, length);
      return pointer;
    });
    try {
      self.postMessage(module.UTF8ToString(module._npw_library_hp41_validate(...args)));
    } finally {
      for (const pointer of args) module._free(pointer);
    }
  } catch {
    self.postMessage('\rThe card reader preview could not start.');
  }
};
