// Several files at once: select, delete, move, copy, undo, taken names, and a second card on another
// filesystem. A real browser and real folders.
import assert from 'node:assert/strict';
import { startRig, suite, sleep, until } from './rig.mjs';
import { startChrome } from '../webui/chrome.mjs';
import { pair } from './web.mjs';
import { add, choose, clear, folder, key, lookers, mkdir, over, said, whole } from './cards.mjs';

if (!process.env.CHROME) { console.log('several: SKIPPED, NOTHING WAS CHECKED: no Chrome'); process.exit(0); }
const eq = assert.equal, R = await startRig('several', +process.env.PORT || 18101, { 'musics/a one.wav': 5 }, '12,90', true);
const c = await startChrome(process.env.CHROME);
const close = R.close; R.close = async () => { await c.close(); await close(); };

const { disk, two } = lookers(R);

await suite('several', R, [
  ['select all and delete them', async () => {
    await pair(R, c); await mkdir(c, 'few'); await add(c, [['s1', 1, 1], ['s2', 1, 1], ['s3', 1, 1], ['keep', 1, 1]], 'few'); await over(c); await clear(c); await folder(c, 'few', 4);
    await c.ev(`document.activeElement.blur()`); await c.key('a', 65, '', 2); eq(await c.ev('FX.sel.size'), 4); await c.ev(`[...document.querySelectorAll('.files .row')].find((r) => /keep/.test(r.textContent)).querySelector('.cb').click()`); eq(await c.ev('FX.sel.size'), 3);
    await key(c, 'Delete'); await key(c, 'Cancel'); eq(Object.keys(await disk('few')).length, 4); await key(c, 'Delete'); await key(c, 'Delete'); await said(c, /Deleted 3 items/); assert.deepEqual(Object.keys(await disk('few')), ['keep']); eq(await c.ev('FX.sel'), null);
  }],
  ['ticking with the keyboard keeps the place; a range starts at the file, not at its row', async () => {
    await mkdir(c, 'keys'); await add(c, [['b', 1, 1], ['d', 1, 1], ['f', 1, 1]], 'keys'); await over(c); await clear(c); await folder(c, 'keys', 3); const box = (n) => `document.querySelector('.files [aria-label="Select ${n}"]')`;
    await c.ev(`${box('d')}.focus()`); await c.key(' ', 32, ' '); eq(await c.ev(`document.activeElement.getAttribute('aria-label')`), 'Select d'); eq(await c.ev('[...FX.sel].join()'), 'd'); await add(c, [['a', 1, 1], ['c', 1, 1]], 'keys'); await over(c); await until('five', () => c.ev('FX.list.length === 5')); eq(await c.ev(`document.activeElement.getAttribute('aria-label')`), 'Select d');
    await c.ev(`${box('f')}.dispatchEvent(new MouseEvent('click', { bubbles: true, shiftKey: true }))`); eq(await c.ev('[...FX.sel].sort().join()'), 'd,f'); await clear(c); await c.ev('FX.pick(null)');
  }],
  ['one is gone already, one is a full folder: the rest is deleted all the same', async () => {
    await mkdir(c, 'del'); await mkdir(c, 'sub', 'card', 'del'); await add(c, [['in.bin', 9, 1]], 'del/sub'); await add(c, [['g1', 1, 1], ['g2', 1, 1]], 'del'); await over(c); await clear(c); await folder(c, 'del', 3);
    await c.ev(`FX.pick(new Set(['sub', 'g1', 'g2'])); FX.del(FX.got()); undefined`); await R.run(['rm', R.card + '/del/g1']); await key(c, 'Delete'); await said(c, /Deleted 3 items/); assert.deepEqual(await disk('del'), {});
  }],
  ['move several, undo it; a taken name moves nothing and says which', async () => {
    await mkdir(c, 'from'); await mkdir(c, 'to'); await add(c, [['m1', 10, 1], ['m2', 10, 2], ['m3', 10, 3]], 'from'); await over(c); await clear(c); await folder(c, 'from', 3); await choose(c, 2, 'Move', 'SD1', 'to');
    await until('moved', async () => Object.keys(await disk('to')).length === 2); assert.deepEqual(Object.keys(await disk('from')), ['m3']); await until('undo', () => c.ev(`(() => { const b = [...document.querySelectorAll('#toasts button')].find((x) => x.textContent === 'Undo'); if (b) b.click(); return !!b; })()`));
    await until('back', async () => Object.keys(await disk('from')).length === 3); eq(Object.keys(await disk('to')).length, 0);
    await add(c, [['m2', 77, 9]], 'to'); await over(c); await clear(c); await folder(c, 'from', 3); await choose(c, 3, 'Move', 'SD1', 'to'); await said(c, /m2 is already in to. Nothing was moved/); eq(Object.keys(await disk('from')).length, 3); whole((await disk('to')).m2, 77, 9); await c.ev('FX.pick(null)');
  }],
  ['copy and move to the other card: whole there, then gone here', async () => {
    await folder(c, 'from', 3); await choose(c, 3, 'Copy', 'SD2'); await until('copied', async () => Object.keys(await two()).length === 3); eq(Object.keys(await disk('from')).length, 3); await said(c, /Copied 3 items/);
    await mkdir(c, 'big'); await add(c, [['v1', 9e6, 4], ['v2', 9e6, 5]], 'big'); await over(c); await clear(c); await folder(c, 'big', 2); await choose(c, 2, 'Move', 'SD2'); await said(c, /Moved 2 items/); const f = await two(); whole(f.v1, 9e6, 4); whole(f.v2, 9e6, 5); assert.deepEqual(await disk('big'), {}); eq(Object.keys(f).length, 5);
  }],
  ['no room on the other card: said, and the original stays', async () => {
    await mkdir(c, 'huge'); await add(c, [['h1', 60e6, 4]], 'huge'); await over(c, 40000); await clear(c); await folder(c, 'huge', 1); await choose(c, 1, 'Move', 'SD2'); await said(c, /Not enough room/); whole((await disk('huge')).h1, 60e6, 4); eq(Object.keys(await two()).length, 5);
  }],
  ['more than fits on SD2: asked before a byte is sent, and it goes to SD1 into the same folder', async () => {
    await clear(c); const big = (n) => c.ev(`UP.add([{ file: new File([new Uint8Array(${n}).fill(6)], 'big.bin'), dir: '' }], 'sd2', 'new place/in it')`), title = () => c.ev(`(document.querySelector('.dialog h2') || {}).textContent`), n = Object.keys(await two()).length;
    const s = (await c.ev(`api('GET', '/api/files?root=sd2')`)), r = (await c.ev(`api('GET', '/api/roots')`)).roots.find((x) => x.id === 'sd2'); eq(s.read_only, false); eq(s.writable, true); eq(s.space.room, s.space.free - 1048576); eq(r.room, s.space.room); assert.ok(s.space.total > s.space.free);
    await big(s.space.room + 4096); eq(await title(), 'Not enough room on SD2'); eq(await c.ev('UP.list.length'), 0); await key(c, 'Cancel'); eq(await c.ev('UP.list.length'), 0);
    await big(s.space.room + 4096); await key(c, 'Upload to SD1'); await said(c, /1 file to upload to SD1/); await over(c, 40000); whole((await disk('new place/in it'))['big.bin'], s.space.room + 4096, 6); eq(Object.keys(await two()).length, n); await clear(c);
    eq(await c.ev(`api('GET', '/api/upload/check?root=sd2&name=x&size=' + ${s.space.room + 4096}).then(() => 'taken', (e) => e.message)`), 'no_space');
  }],
  ['the waiting uploads count too; the line in a folder goes along', async () => {
    const room = await c.ev(`api('GET', '/api/files?root=sd2').then((d) => d.space.room)`), half = Math.floor(room * 0.6), put = (n) => c.ev(`UP.add([{ file: new File([new Uint8Array(${half}).fill(6)], '${n}'), dir: '' }], 'sd2', '')`);
    await c.ev('UP.MAX = 0; undefined'); await put('w1.bin'); eq(await c.ev('UP.list.length'), 1); await put('w2.bin'); eq(await c.ev(`(document.querySelector('.dialog h2') || {}).textContent`), 'Not enough room on SD2'); assert.match(await c.ev(`document.querySelector('.dialog .body').textContent`), /free after the other uploads/); await key(c, 'Cancel'); eq(await c.ev('UP.list.length'), 1); await clear(c); await c.ev('UP.MAX = 2; undefined');
  }],
  ['1,200 selected: moved in one go, and deleted', async () => {
    await R.run(['sh', '-c', `mkdir '${R.card}/lot' '${R.card}/lot2'; cd '${R.card}/lot'; i=0; while [ $i -lt 1200 ]; do : > "a file with quite a long name, as people have them, number $i.txt"; i=$((i+1)); done`]);
    await folder(c, 'lot', 1200); await c.ev(`document.activeElement.blur()`); await c.key('a', 65, '', 2); await key(c, 'Move'); await until('the places', () => c.ev(`!!document.querySelector('.pick .menu')`)); await c.ev(`document.querySelector('.pick .crumbs button').click()`); await sleep(300);
    await c.ev(`[...document.querySelectorAll('.pick .menu button')].find((b) => b.textContent === 'lot2').click()`); await sleep(300); await c.click('.dialog footer .pri'); await said(c, /Moved 1200 items/); eq(Object.keys(await disk('lot2')).length, 1200); eq(Object.keys(await disk('lot')).length, 0);
    await folder(c, 'lot2', 1200); await c.ev(`document.activeElement.blur()`); await c.key('a', 65, '', 2); await key(c, 'Delete'); await key(c, 'Delete'); await said(c, /Deleted 1200 items/); assert.deepEqual(await disk('lot2'), {});
  }],
  ['no script errors', async () => { eq(c.errors.join(' | '), ''); }],
]);
