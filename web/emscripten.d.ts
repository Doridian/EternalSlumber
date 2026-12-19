// SPDX-License-Identifier: AGPL-3.0-or-later
// The Emscripten runtime the glue (web/*.ts: the --pre-js files and the
// --js-library web/lib.ts) runs in: what it reads of Module, FS, IDBFS, the
// heap and the run dependencies. Declarations only, the runtime itself is in
// the generated eternalslumber.js.

// Module as the page's script (web/shell.ts, before the runtime) hands it
// over, with what the glue adds
interface EmscriptenModule {
  canvas: HTMLCanvasElement;
  arguments: string[];
  preRun: (() => void)[];
  expectedDataFileDownloads?: number;
  setStatus(text: string): void;
  setProgress(share: number): void;
  onExit: (status: number) => void;
  onAbort: (what: string) => void;
  // for the browser tests (web/audio.ts)
  afAudioState?: () => AfAudio | null;
}

declare const Module: EmscriptenModule;

declare const FS: {
  mkdir(path: string): void;
  mount(type: object, options: { autoPersist?: boolean }, mountpoint: string): void;
  readdir(path: string): string[];
  writeFile(path: string, data: Uint8Array): void;
  open(path: string, flags: string): object;
  readFile(path: string): Uint8Array<ArrayBuffer>;
  truncate(path: string, len: number): void;
  write(stream: object, buffer: Uint8Array, offset: number, length: number, position: number): number;
  close(stream: object): void;
  syncfs(populate: boolean, callback: (err: unknown) => void): void;
};

declare const IDBFS: { queuePersist?: unknown };

declare function addRunDependency(id: string): void;
declare function removeRunDependency(id: string): void;

// the program's memory (wasm32: pointers are numbers)
declare const HEAPU8: Uint8Array<ArrayBuffer>;
declare const HEAP16: Int16Array<ArrayBuffer>;
declare function UTF8ToString(ptr: number): string;

// a library (web/lib.ts): its functions (NAME, NAME__deps, NAME__sig) and
// $-prefixed objects, merged into the generated JavaScript
declare function addToLibrary(lib: Record<string, unknown>): void;
