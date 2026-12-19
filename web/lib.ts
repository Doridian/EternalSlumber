// SPDX-License-Identifier: AGPL-3.0-or-later
// The page's side of the C functions src/platform/platform_sdl.c calls on the
// web (an emcc --js-library, compiled by tsc in the build: CMakeLists.txt,
// docs/web.md): the favicon, downloads, and the AudioWorklet output of
// web/audio.ts. The prototypes are in platform_sdl.c's __EMSCRIPTEN__ part.
//
// A library is a classic script (no import or export), and emcc copies each
// function's source into its output, next to the --pre-js files: everything
// a function uses is a global of the runtime's (emscripten.d.ts, each one in
// its __deps so emcc links it in) or of web/audio.ts. (No triple braces in
// this file, comments too: emcc expands them as macros in the output.)

addToLibrary({
  // The pixels drawn on a canvas, as a PNG data URL in the page's
  // <link rel="icon">.
  web_set_favicon__deps: ['$HEAPU8'],
  web_set_favicon__sig: 'vpii',
  web_set_favicon: (rgba: number, w: number, h: number): void => {
    try {
      const c = document.createElement('canvas');
      c.width = w;
      c.height = h;
      const ctx = c.getContext('2d');
      if (!ctx) throw new Error('no 2d context');
      const img = ctx.createImageData(w, h);
      img.data.set(HEAPU8.subarray(rgba, rgba + w * h * 4));
      ctx.putImageData(img, 0, 0);
      let link = document.querySelector<HTMLLinkElement>('link[rel~="icon"]');
      if (!link) {
        link = document.createElement('link');
        link.rel = 'icon';
        document.head.appendChild(link);
      }
      link.type = 'image/png';
      link.href = c.toDataURL('image/png');
    } catch (e) {
      console.warn('EternalSlumber: favicon failed', e);
    }
  },

  // An <a download> with the file's bytes as a Blob. 1 if it was handed to
  // the browser, else 0.
  web_download__deps: ['$FS', '$UTF8ToString'],
  web_download__sig: 'ipp',
  web_download: (path: number, name: number): number => {
    try {
      const data = FS.readFile(UTF8ToString(path));
      const url = URL.createObjectURL(new Blob([data], { type: 'application/octet-stream' }));
      const a = document.createElement('a');
      a.href = url;
      a.download = UTF8ToString(name);
      a.style.display = 'none';
      document.body.appendChild(a);
      a.click();
      a.remove();
      setTimeout(() => { URL.revokeObjectURL(url); }, 60000);
      return 1;
    } catch (e) {
      console.warn('EternalSlumber: download failed', e);
      return 0;
    }
  },

  // plat_audio_* on the web: web/audio.ts (a --pre-js) has the output.
  web_audio_open__sig: 'ii',
  web_audio_open: (rate: number): number => afAudioOpen(rate),
  web_audio_close__sig: 'v',
  web_audio_close: (): void => { afAudioClose(); },
  web_audio_clear__sig: 'v',
  web_audio_clear: (): void => { afAudioClear(); },
  // frames: interleaved stereo int16, frameCount frames
  web_audio_queue__deps: ['$HEAP16'],
  web_audio_queue__sig: 'vpi',
  web_audio_queue: (frames: number, frameCount: number): void => { afAudioQueue(frames, frameCount); },
  web_audio_queued__sig: 'i',
  web_audio_queued: (): number => afAudioQueued(),
});
