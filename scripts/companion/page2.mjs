// The hard cases with real browsers: a tap that is missing, two tabs, a second
// browser, a cut connection, a reload, a closed tab, restarts, broken files.
import assert from 'node:assert/strict';
import { startRig, suite, sleep, until } from './rig.mjs';
import { startChrome } from '../webui/chrome.mjs';
import { au, out, pair as pairing, plays, press, quiet, ready } from './web.mjs';

if (!process.env.CHROME) { console.log('page2: SKIPPED, NOTHING WAS CHECKED: no Chrome'); process.exit(0); }
const eq = assert.equal, near = (a, b, d, what) => assert.ok(Math.abs(a - b) <= d, `${what}: ${a}, expected ${b} ± ${d}`);
const R = await startRig('page2', +process.env.PORT || 18094, { 'musics/a one.wav': 60, 'musics/b two.wav': 60, 'musics/c broken.mp3': 0, 'musics/d four.wav': 60, 'musics/e five.wav': 60 }, '5,90');
const strict = ['--autoplay-policy=document-user-activation-required'];
const [c1, c2] = await Promise.all([startChrome(process.env.CHROME, strict), startChrome(process.env.CHROME, strict)]);
const close = R.close; R.close = async () => { await Promise.all([c1.close(), c2.close()]); await close(); };
const pair = (p, name) => pairing(R, p, name), pp = (p) => p.click('#dock .pp:not([disabled])');
let t2;

await suite('page2', R, [
  ['no tap yet: it says so, and one tap starts it', async () => {
    await R.m('LIBSELECT 0'); await pair(c1); await R.m('PLAY'); await c1.open(R.url); await ready(c1); // a fresh page nobody touched
    await c1.ev(`api('POST', '/api/music/output', { id: OUTPUT.id, to: 'browser' }).then((r) => { PL.take(r.music); }); undefined`);
    await until('said, and shown as paused', async () => { const x = await R.st(); return x.oerr === 1 && x.playing === 0; }); await until('shown', () => c1.ev('PL.needsTap()')); assert.match(await c1.ev(`document.querySelector('#dock').textContent`), /Tap to play/); const at = (await R.st()).posms;
    await c1.click('#dock .dk-note .btn'); await plays(c1, 'a one'); await until('cleared', async () => (await R.st()).oerr === 0); near((await au(c1)).t * 1000, at, 1500, 'nothing skipped');
  }],
  ['a second tab shows it and controls it; the first keeps playing', async () => {
    t2 = await c1.tab(); await t2.size(1200, 800, false); await t2.open(R.url); await ready(t2); const a = await au(t2); eq(a.where, 'other'); assert.notEqual(a.id, (await au(c1)).id); await plays(c1, 'a one');
    await t2.ev('PL.next()'); await plays(c1, 'b two'); await out(t2, 'here'); await plays(t2, 'b two'); await quiet(c1); eq((await au(c1)).where, 'other');
  }],
  ['a duplicated tab does not take the same name', async () => {
    const t3 = await c1.tab(); await t3.open(R.url); await ready(t3); const id = (await au(t2)).id; await t3.ev(`sessionStorage.setItem('pl.id', ${JSON.stringify(id)}); undefined`); await t3.open(R.url); await ready(t3); await until('another name', async () => (await au(t3)).id !== id); await plays(t2, 'b two'); await t3.shut();
  }],
  ['the playing tab is closed: the handheld has it at once, paused', async () => {
    const lost = (await R.st()).olost, t = Date.now(); await t2.shut(); await until('back', async () => (await R.st()).out === 0, 3000, 10); const d = Date.now() - t; const s = await R.st(); eq(s.playing, 0); eq(s.olost, lost + 1); await until('the other tab knows', async () => (await au(c1)).where === 'pocket'); return d + ' ms';
  }],
  ['two browsers take turns', async () => {
    await pair(c2, 'Second browser'); await c1.front(); await R.m('LIBSELECT 0'); await until('shown', async () => (await au(c1)).title === 'a one'); await out(c1, 'here'); await plays(c1, 'a one'); await R.m('SEEKMS 10000'); await sleep(700);
    await out(c2, 'here'); await plays(c2, 'a one'); await quiet(c1); near((await au(c2)).t, 11, 1.8, 'place'); await c1.ev('PL.setPlaying(false)'); await quiet(c2); await out(c1, 'here'); await sleep(300); await pp(c1); await plays(c1, 'a one'); await quiet(c2);
  }],
  ['the connection breaks for a moment: the song plays on', async () => {
    const t = (await au(c1)).t; R.cut(true); await sleep(2500); const a = await au(c1); assert.ok(a.on && a.t > t + 2, 'from what is loaded'); R.cut(false); await until('connected again', () => c1.ev('!P.down'), 12000); const s = await R.st(); eq(s.out, 1); eq(s.playing, 1); near(s.posms / 1000, (await au(c1)).t, 0.8, 'place');
  }],
  ['it breaks for longer: the handheld gives up, then follows again', async () => {
    R.cut(true); await until('given up', async () => (await R.st()).out === 0, 9000); eq((await R.st()).playing, 0); R.cut(false); await until('it has it again', async () => { const s = await R.st(); return s.out === 1 && s.playing === 1; }, 12000); await plays(c1, 'a one'); near((await R.st()).posms / 1000, (await au(c1)).t, 0.8, 'place'); await until('banner gone', () => c1.ev(`!P.down`), 12000);
  }],
  ['the page is loaded again: it goes on, or asks for one tap', async () => {
    const at = (await au(c1)).t; await c1.cmd('Page.reload'); await sleep(300); await ready(c1); await until('the output again', async () => (await au(c1)).where === 'here', 6000); const s = await until('it plays or asks', async () => { const x = await R.st(); return (x.oerr === 1 || (await au(c1)).on) && x; }, 4000);
    if (s.oerr === 1) await c1.click('#dock .dk-note .btn'); await plays(c1, 'a one'); near((await au(c1)).t, at + 1, 2.5, 'place');
  }],
  ['webd restarts under it', async () => {
    await R.stop('w', 'SIGKILL'); await sleep(500); await R.startWeb(); await until('connected', () => c1.ev('!P.down'), 12000); await plays(c1, 'a one'); await R.m('NEXT'); await plays(c1, 'b two');
  }],
  ['a file it can\'t play: said on both sides; next goes on', async () => {
    await c1.ev(`PL.play({ file: { root: 'musics', path: 'c broken.mp3' } })`); await until('said', async () => (await R.st()).oerr === 2, 8000); await until('shown', () => c1.ev(`/This browser can't play this file/.test(document.getElementById('dock').textContent)`)); await R.m('NEXT'); await plays(c1, 'd four'); eq((await R.st()).oerr, 0);
  }],
  ['the handheld sleeps and wakes', async () => {
    await R.w('SLEEPING user'); await quiet(c1); await until('said', () => c1.ev(`/asleep/.test(document.getElementById('banner').textContent)`)); await R.w('DEVICE awake'); await until('awake', () => c1.ev('!P.asleep && !P.down'), 8000); await pp(c1); await plays(c1, 'd four');
  }],
  ['musicd restarts under it: silent, and usable again', async () => {
    await R.stop('m', 'SIGKILL'); await until('silent', async () => !(await au(c1)).on, 8000); await R.startMusic(); await until('back', () => c1.ev('PL.m.available'), 5000); await c1.ev('PL.play({ lib: 0 })'); await plays(c1, 'a one'); eq((await R.st()).out, 1, 'nothing was playing: it starts in the browser in use');
  }],
  ['signed out: silent, PIN page, the handheld has it', async () => {
    await R.w('REVOKE_ALL'); await until('PIN page', () => c1.ev(`!!document.querySelector('.pair')`), 8000); await quiet(c1).catch((e) => { throw e; }); eq((await R.st()).out, 0); eq((await R.st()).playing, 0);
  }],
  ['no script errors', async () => { eq([...c1.errors, ...c2.errors].join(' | '), ''); }],
]);
