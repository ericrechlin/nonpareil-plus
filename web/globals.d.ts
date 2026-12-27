/* SPDX-License-Identifier: GPL-2.0-or-later */ // Globals app.js reads that the DOM typings do not know (type-checked by web/tsconfig.json).
// index.html: a failed download's message where the loading ring turned.
declare function faceFailed(message: string, retry?: (() => void) | null, running?: boolean): void;
declare function faceRecovered(): void;
interface Window {
  documentPictureInPicture?: {requestWindow(size: {width: number, height: number}): Promise<Window>};
  NP_VERSION?: string;                       // version.js, generated from ./VERSION
  NP_PAC_VERSIONS?: Record<string, string>;  // version.js: each faceplate pac's version
  webkitAudioContext?: typeof AudioContext;  // Safari before 14.1
  Nonpareil?: any;                           // the Emscripten module factory (nonpareil_js.js, EXPORT_NAME)
}
