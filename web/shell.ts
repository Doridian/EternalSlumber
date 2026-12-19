// SPDX-License-Identifier: AGPL-3.0-or-later
// The page's side of Module (emcc --pre-js, the first one): the canvas and the
// status panel of web/shell.html. setStatus shows a line in the panel (an empty
// one hides it), setProgress the bar under it.

function shellElement<T extends HTMLElement>(id: string, type: { new (): T }): T {
  const el = document.getElementById(id);
  if (!(el instanceof type)) throw new Error(`shell.html has no #${id}`);
  return el;
}

Module.canvas = shellElement('canvas', HTMLCanvasElement);
Module.setStatus = (text) => {
  const el = shellElement('status', HTMLElement);
  if (text) shellElement('status-text', HTMLElement).textContent = text;
  el.hidden = !text;
  shellElement('status-bar', HTMLElement).hidden = true;
};
// share is 0..1 of the step shown by setStatus
Module.setProgress = (share) => {
  const bar = shellElement('status-bar', HTMLElement);
  const pct = Math.round(share * 100);
  shellElement('status-fill', HTMLElement).style.width = pct + '%';
  bar.setAttribute('aria-valuenow', String(pct));
  bar.hidden = false;
};
window.addEventListener('error', (e) => {
  Module.setStatus('Error: ' + e.message);
});
