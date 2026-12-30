// Uploads with a real browser and a real card folder: every file whole and once, through pauses,
// a cut connection, lost answers, taken names, two browsers, thousands of files.
import assert from 'node:assert/strict';
import { startRig, suite, sleep, until } from './rig.mjs';
import { startChrome } from '../webui/chrome.mjs';
import { pair } from './web.mjs';
import { add, clear, key, lookers, mkdir, over, states, whole } from './cards.mjs';

if (!process.env.CHROME) { console.log('upload: SKIPPED, NOTHING WAS CHECKED: no Chrome'); process.exit(0); }
const eq = assert.equal, R = await startRig('upload', +process.env.PORT || 18100, { 'musics/a one.wav': 5 });
const [c, d] = await Promise.all([startChrome(process.env.CHROME), startChrome(process.env.CHROME)]);
const close = R.close; R.close = async () => { await Promise.all([c.close(), d.close()]); await close(); };

const { disk } = lookers(R);
const log = () => R.ag.file(R.dir + '/webd.log'), sent = async (name) => (await log()).split('\n').filter((l) => l.includes('/' + name + ' done')).length;

const each = (l) => l.map(([n, f]) => [n, async () => { await c.ev(`typeof UP !== 'undefined' && UP.drop && (closeAll(), UP.drop(UP.list)); undefined`).catch(() => {}); return f(); }]);

await suite('upload', R, each([
  ['a folder with folders in it, empty and large files: whole, once', async () => {
    await pair(R, c); await mkdir(c, 'up'); await add(c, [['a.bin', 3e6, 1], ['empty.txt', 0, 0], ['b & c #1 %41.bin', 70000, 2]], 'up', 'Trip/Day 1'); await add(c, [['.hidden', 5, 1]], 'up'); await over(c);
    const f = await disk('up'); whole(f['Trip/Day 1/a.bin'], 3e6, 1); eq(f['Trip/Day 1/empty.txt'][0], 0); whole(f['Trip/Day 1/b & c #1 %41.bin'], 70000, 2); eq(Object.keys(f).length, 5);
    eq(await c.ev(`document.getElementById('upkey').textContent`), '3 uploaded'); await clear(c); assert.ok(await c.ev(`document.getElementById('upkey').hidden`));
  }],
  ['paused and started again at every moment: never sent twice', async () => {
    const l = Array.from({ length: 12 }, (_, i) => ['p' + i + '.bin', 400000, i + 1]); await add(c, l, 'up'); await sleep(5);
    for (let i = 0; i < 25; i++) { await c.ev('UP.pause(); UP.resume(); undefined'); await sleep(i * 3); assert.ok(await c.ev('UP.list.filter((j) => j.st === "up").length <= 2')); }
    await over(c); const f = await disk('up'); eq((await states(c)).replace(/done,?/g, ''), '');
    for (const [n, s, k] of l) { whole(f[n], s, k); eq(await sent(n), 1, n + ' was sent more than once'); }
    eq(Object.keys(f).filter((x) => x.includes('pocket-part')).length, 0); await clear(c);
  }],
  ['the connection breaks in the middle: it goes on when it is back', async () => {
    await add(c, [['big.bin', 40e6, 7], ['next.bin', 1000, 8]], 'up'); await until('on its way', () => c.ev('UP.list[0].sent > 1e6')); R.cut(true);
    await until('paused', () => c.ev(`P.down && UP.list.every((j) => j.st === 'pause' || j.st === 'done')`), 15000); eq(await c.ev(`document.getElementById('upkey').textContent`), 'Paused'); R.cut(false); await c.ev('retryNow()');
    await over(c, 30000); const f = await disk('up'); whole(f['big.bin'], 40e6, 7); whole(f['next.bin'], 1000, 8); eq(Object.keys(f).filter((x) => x.includes('pocket-part')).length, 0); await clear(c);
  }],
  ['the handheld sleeps in the middle: it goes on when it wakes', async () => {
    await add(c, [['night.bin', 40e6, 9]], 'up'); await until('on its way', () => c.ev('UP.list[0].sent > 1e6')); await R.w('SLEEPING user'); await until('paused', () => c.ev(`UP.list[0].st === 'pause'`)); await R.w('DEVICE awake');
    await over(c, 30000); whole((await disk('up'))['night.bin'], 40e6, 9); await clear(c);
  }],
  ['the last word of the music before a sleep does not wake the page', async () => {
    await add(c, [['m.bin', 40e6, 9]], 'up'); await until('on its way', () => c.ev('UP.list[0].sent > 1e6'));
    eq(await c.ev(`(() => { const j = UP.list[0], n = j.turn; power({ device: 'sleeping' }); SSE.es.dispatchEvent(new MessageEvent('music', { data: JSON.stringify(PL.m || {}) })); device({ ...S.device, power: { device: 'sleeping' } }); return [j.st, P.asleep, j.turn - n].join(); })()`), 'pause,true,0');
    await c.ev(`power({ device: 'awake' }); undefined`); await over(c, 30000); whole((await disk('up'))['m.bin'], 40e6, 9); await clear(c);
  }],
  ['the answer gets lost: the file is not called "already there"', async () => {
    await c.ev(`UP.put0 = UP.put; UP.put = async (j) => { const e = await UP.put0(j); UP.put = UP.put0; return e || 'network_error'; }; undefined`); await add(c, [['lost.bin', 5000, 3]], 'up'); await over(c); eq(await states(c), 'done'); await clear(c);
  }],
  ['names that are taken: asked, Cancel changes nothing, Replace all replaces only those', async () => {
    await add(c, [['a1.bin', 100, 1], ['a2.bin', 100, 1]], 'up'); await over(c); await clear(c);
    await add(c, [['a1.bin', 200, 2], ['a2.bin', 300, 2], ['a3.bin', 50, 2], ['Trip', 9, 2]], 'up'); await over(c); eq(await states(c), 'exists,exists,done,exists'); whole((await disk('up'))['a1.bin'], 100, 1);
    eq(await c.ev(`document.getElementById('upkey').textContent`), '3 need you'); await c.click('#upkey'); await key(c, 'Replace all'); await key(c, 'Cancel'); eq(await states(c), 'exists,exists,done,exists');
    await key(c, 'Replace all'); await key(c, 'Replace'); await over(c); const f = await disk('up'); whole(f['a1.bin'], 200, 2); whole(f['a2.bin'], 300, 2); assert.equal(f['Trip/'], 0); eq(await states(c), 'done,done,done,fail');
    assert.match(await c.ev(`document.querySelector('.upd .list').textContent`), /A folder there has the same name/); await key(c, 'Close'); await clear(c);
  }],
  ['two different files with one name and size: the second one is asked about, not called done', async () => {
    await add(c, [['same.bin', 32768, 1]], 'up'); await add(c, [['same.bin', 32768, 2]], 'up'); await over(c); eq(await states(c), 'done,exists'); whole((await disk('up'))['same.bin'], 32768, 1);
  }],
  ['the keyboard: Enter never lands on another file, Esc always closes', async () => {
    await add(c, [['k1.bin', 10, 1], ['k2.bin', 10, 1], ['k3.bin', 10, 1]], 'up'); await over(c); await clear(c); await add(c, [['k1.bin', 11, 2], ['k2.bin', 11, 2], ['k3.bin', 11, 2]], 'up'); await over(c); await c.click('#upkey');
    const at = () => c.ev(`document.activeElement.getAttribute('aria-label') || document.activeElement.textContent`); await c.ev(`document.querySelector('[aria-label="Replace: k2.bin"]').focus()`); await add(c, [['k4.bin', 10, 1]], 'up'); await until('k4', () => c.ev(`UP.list.some((j) => j.name === 'k4.bin' && j.st === 'done')`)); eq(await at(), 'Replace: k2.bin');
    await c.key('Enter', 13, '\r'); await c.key('Enter', 13, '\r'); await until('k2', async () => (await disk('up'))['k2.bin'][0] === 11); await sleep(200); eq((await disk('up'))['k1.bin'][0], 10); eq((await disk('up'))['k3.bin'][0], 10);
    if (!await c.ev(`!!document.querySelector('.upd')`)) await c.click('#upkey'); await c.ev(`[...document.querySelectorAll('.upd .btn')].find((b) => b.textContent === 'Clear finished').focus()`); await c.key('Enter', 13, '\r'); await sleep(80); eq(await at(), 'Close'); await c.key('Escape', 27); await sleep(80); assert.ok(await c.ev(`!document.querySelector('.upd')`));
  }],
  ['some fail: Try all again sends those, nothing else', async () => {
    await c.ev(`UP.put0 = UP.put; UP.put = async (j) => (/^f[12]/.test(j.name) ? 'write_failed' : UP.put0(j)); undefined`); await add(c, [['f0.bin', 10, 4], ['f1.bin', 10, 4], ['f2.bin', 10, 4]], 'up'); await over(c); eq(await states(c), 'done,fail,fail');
    await c.ev('UP.put = UP.put0; undefined'); await c.click('#upkey'); await key(c, 'Try all again'); await over(c); await key(c, 'Close'); eq(await states(c), 'done,done,done'); for (const n of ['f0.bin', 'f1.bin', 'f2.bin']) eq(await sent(n), 1); await clear(c);
  }],
  ['cancel all: nothing starts any more, no half file stays', async () => {
    await add(c, Array.from({ length: 30 }, (_, i) => ['x' + i + '.bin', 5e6, 5]), 'up'); await until('on its way', () => c.ev('UP.list[0].sent > 0')); await c.click('#upkey'); await key(c, 'Cancel all'); await key(c, 'Cancel uploads'); await sleep(900);
    eq(await c.ev('UP.active + UP.list.filter((j) => j.st !== "done").length'), 0); const f = Object.keys(await disk('up')).filter((x) => /x\d+\.bin/.test(x)); assert.ok(f.length < 6 && !f.some((x) => x.includes('part')), f.join()); await key(c, 'Close'); await clear(c);
  }],
  ['two browsers at once: both get everything there', async () => {
    await pair(R, d, 'Second'); await mkdir(c, 'both'); const l = (n) => Array.from({ length: 10 }, (_, i) => [n + i + '.bin', 3e6, 6]);
    await Promise.all([add(c, l('one'), 'both'), add(d, l('two'), 'both')]); await Promise.all([over(c, 40000), over(d, 40000)]); eq((await states(c) + ',' + await states(d)).replace(/done,?/g, ''), ''); eq(Object.keys(await disk('both')).length, 20); await clear(c); await clear(d);
  }],
  ['1,500 files: all there, and the page stays quick', async () => {
    await mkdir(c, 'many'); await c.ev(`location.hash = '#/files/card/many'`); await sleep(300); const t = Date.now();
    await add(c, Array.from({ length: 1500 }, (_, i) => ['n' + i + '.txt', 20, 1]), 'many'); await c.click('#upkey'); await sleep(1000); assert.ok(await c.ev(`document.querySelectorAll('.upd .list li').length <= 201`)); assert.match(await c.ev(`document.querySelector('.upd .list').lastChild.textContent`), /^And 1,300 more$/);
    const slow = await c.ev(`new Promise((ok) => { let m = 0, n = 0, a = performance.now(); const f = () => { const b = performance.now(); m = Math.max(m, b - a); a = b; if (++n < 200) setTimeout(f, 10); else ok(m); }; f(); })`);
    await over(c, 120000); await key(c, 'Close'); eq((await states(c)).replace(/done,?/g, ''), ''); eq(Object.keys(await disk('many')).length, 1500); await clear(c); assert.ok(slow < 400, 'stood still for ' + slow + ' ms');
    return ((Date.now() - t) / 1000).toFixed(0) + ' s, longest stop ' + slow.toFixed(0) + ' ms';
  }],
  ['signed out in the middle: it waits for the PIN, then goes on', async () => {
    await add(c, [['pin.bin', 40e6, 3], ['pin2.bin', 100, 3]], 'up'); await until('on its way', () => c.ev('UP.list[0].sent > 1e6')); await R.w('REVOKE_ALL'); await until('PIN page', () => c.ev(`!!document.querySelector('.pair .pin input')`), 10000); await sleep(500); eq(await c.ev(`UP.list.filter((j) => j.st === 'fail').length`), 0);
    await c.ev(`document.querySelector('.pin input').focus()`); await c.type(await R.pin()); await until('in again', () => c.ev(`(() => { const b = document.querySelector('.pair .pri'); if (b) b.click(); return !document.querySelector('.pair'); })()`)); await over(c, 30000); eq(await states(c), 'done,done'); whole((await disk('up'))['pin.bin'], 40e6, 3);
  }],
  ['no script errors', async () => { eq([...c.errors, ...d.errors].join(' | '), ''); }],
]));
