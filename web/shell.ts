// SPDX-License-Identifier: AGPL-3.0-or-later
// The page's script (web/shell.html): Module's canvas and status panel, and
// the error listener. tsc compiles it to a plain script (web/tsconfig.shell.json)
// and the build puts it into the page in place of <script src="shell.js">
// (web/inline_shell.cmake), so it runs before the runtime's script and also
// reports an error in loading or parsing that. Its globals stay vars and
// functions, as they were inline: the runtime's `var Module` picks this one up.
// setStatus shows a line in the panel (an empty one hides it), setProgress
// the bar under it.

// what the page sets of Module (web/emscripten.d.ts has the whole of it)
interface ShellModule {
  canvas: HTMLCanvasElement;
  setStatus(text: string): void;
  setProgress(share: number): void;
}

function shellElement<T extends HTMLElement>(id: string, type: { new (): T }): T {
  const el = document.getElementById(id);
  if (!(el instanceof type)) throw new Error(`shell.html has no #${id}`);
  return el;
}

var Module: ShellModule = {
  canvas: shellElement('canvas', HTMLCanvasElement),
  setStatus: (text) => {
    const el = shellElement('status', HTMLElement);
    if (text) shellElement('status-text', HTMLElement).textContent = text;
    el.hidden = !text;
    shellElement('status-bar', HTMLElement).hidden = true;
  },
  // share is 0..1 of the step shown by setStatus
  setProgress: (share) => {
    const bar = shellElement('status-bar', HTMLElement);
    const pct = Math.round(share * 100);
    shellElement('status-fill', HTMLElement).style.width = pct + '%';
    bar.setAttribute('aria-valuenow', String(pct));
    bar.hidden = false;
  },
};
window.addEventListener('error', (e) => {
  Module.setStatus('Error: ' + e.message);
});
