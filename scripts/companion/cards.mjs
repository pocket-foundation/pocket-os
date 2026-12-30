// What the parts upload and several of scripts/test-companion.sh share: files made in the page, the keys a
// person presses in Files and in the upload list, and what is really on the cards afterwards.
import assert from 'node:assert/strict';
import { sleep, until } from './rig.mjs';

const eq = assert.equal;
// What is really on the card: {path: [size, first byte, all bytes the same]}, hidden and half files included.
const LOOK = `
import sys, os, json
root, out = sys.argv[1], {}
for a, ds, fs in os.walk(root):
    if '.pocketos' in ds: ds.remove('.pocketos')
    for x in ds: out[os.path.relpath(os.path.join(a, x), root) + '/'] = 0
    for f in fs:
        p = os.path.join(a, f); b = open(p, 'rb').read(); out[os.path.relpath(p, root)] = [len(b), b[0] if b else -1, len(set(b)) <= 1]
print(json.dumps(out))`;
export const lookers = (R) => ({ disk: (at = '') => R.py(LOOK, R.card + (at ? '/' + at : '')), two: () => R.py(LOOK, R.two) });
export const whole = (got, n, k) => assert.deepEqual(got, [n, k, true]);
// files: [name, bytes, value]
export const add = (p, files, at, dir = '') => p.ev(`UP.add(${JSON.stringify(files)}.map(([n, s, k]) => ({ file: new File([new Uint8Array(s).fill(k)], n), dir: ${JSON.stringify(dir)} })), 'card', ${JSON.stringify(at)})`); // over when they are in the list
export const states = (p) => p.ev('UP.list.map((j) => j.st).join()'), over = (p, ms = 20000) => until('all over', async () => !/up|wait|pause/.test(await states(p)) && await p.ev('UP.list.length > 0 && !UP.active'), ms).catch(async (e) => { throw new Error(e.message + ' ' + (await states(p)).slice(0, 200)); });
export const clear = (p) => p.ev('UP.drop(UP.list); undefined'), key = (p, t) => p.ev(`(() => { const b = [...document.querySelectorAll('.dialog .btn, .selbar .btn')].filter((x) => !x.hidden && x.textContent === ${JSON.stringify(t)}).pop(); if (!b) throw new Error('no key ' + ${JSON.stringify(t)}); b.click(); })()`);
export const mkdir = (p, name, root = 'card', path = '') => p.ev(`api('POST', '/api/mkdir', { root: '${root}', path: '${path}', name: '${name}' }).then(() => 1)`);
export const folder = async (p, at, n) => { await p.ev(`location.hash = '#/files/card/${at}'`); await until('the folder', () => p.ev(`onPage('files') && FX.path === '${at}' && FX.list.length === ${n}`)); };
export const said = (p, re) => until('said ' + re, () => p.ev(`${re}.test(document.getElementById('toasts').textContent)`));
export const choose = async (p, n, op, root, dir) => { // ticks the first n rows, presses Move or Copy, walks to the place
  for (let i = 0; i < n; i++) await p.ev(`document.querySelectorAll('.files .cb')[${i}].click()`);
  eq(await p.ev('FX.sel.size'), n); await key(p, op); await until('the places', () => p.ev(`!!document.querySelector('.pick .menu')`));
  await p.ev(`[...document.querySelectorAll('.pick .seg button')].find((b) => b.textContent === '${root}').click()`); await sleep(250);
  if (dir) { await until('the folder in it', () => p.ev(`(() => { const b = [...document.querySelectorAll('.pick .menu button')].find((x) => x.textContent === '${dir}'); if (b) b.click(); return !!b; })()`)); await sleep(250); }
  await until('it can', () => p.ev(`!document.querySelector('.dialog footer .pri').disabled`)); await p.click('.dialog footer .pri');
};
