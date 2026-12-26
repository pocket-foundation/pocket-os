// The real page in a real browser as the output: it plays, follows the
// handheld, and its own buttons, keys and lock-screen events reach the handheld.
import assert from 'node:assert/strict';
import { startRig, suite, sleep, until } from './rig.mjs';
import { startChrome } from '../webui/chrome.mjs';
import * as web from './web.mjs';

if (!process.env.CHROME) { console.log('page: SKIPPED, NOTHING WAS CHECKED: no Chrome'); process.exit(0); }
const eq = assert.equal, near = (a, b, d, what) => assert.ok(Math.abs(a - b) <= d, `${what}: ${a}, expected ${b} ± ${d}`);
const R = await startRig('page', +process.env.PORT || 18093, { 'musics/a one.wav': 60, 'musics/b two.wav': 5, 'musics/c three.wav': 60, 'musics/d four.wav': 60, 'videos/v.mp4': 0 });
const chrome = await startChrome(process.env.CHROME); const p = chrome; await p.size(1200, 800, false);
const close = R.close; R.close = async () => { await chrome.close(); await close(); };
const au = () => web.au(p), plays = (t) => web.plays(p, t), quiet = () => web.quiet(p);
const middle = (d) => { d.sort((a, b) => a - b); return `middle ${d[d.length >> 1].toFixed(0)} ms, slowest ${d[d.length - 1].toFixed(0)} ms`; };
// Time from a command on the handheld until the audio element does it, measured in the page (its clock = ours).
const watch = (js) => p.ev(`new Promise((ok) => { const f = () => (${js}) ? ok(Date.now()) : setTimeout(f, 2); f(); setTimeout(() => ok(0), 5000); })`);

await suite('page', R, [
  ['pairs and shows the handheld\'s music', async () => {
    await R.m('LIBSELECT 0'); await web.pair(R, p); await until('player', async () => (await p.ev(`typeof PL !== 'undefined' && PL.m && PL.m.playing && document.querySelector('#dock .t').textContent`)) === 'a one'); eq((await au()).where, 'pocket');
    await until('the clock runs', () => p.ev(`PL.pos() > 1`)); near(await p.ev('PL.pos() * 1000'), (await R.st()).posms, 350, 'the same time');
  }],
  ['a tap moves the sound here, and on at the same place', async () => {
    await R.m('SEEKMS 20000'); await until('jump shown', () => p.ev('PL.pos() > 19.5')); await web.out(p, 'here'); await plays('a one');
    const s = await R.st(); eq(s.out, 1); eq(s.playing, 1); near((await au()).t, 20.5, 1.2, 'place'); await sleep(1000); near((await R.st()).posms / 1000, (await au()).t, 0.4, 'both know the same place');
    assert.match(await p.ev(`document.querySelector('#dock .pill').textContent`), /Playing onThis browser/);
  }],
  ['handheld pause and play', async () => {
    const d = []; for (let i = 0; i < 5; i++) { let w = watch('OUTPUT.a.paused'); await sleep(90 + i * 37); let t = Date.now(); await R.m('PAUSE'); d.push(await w - t); w = watch('!OUTPUT.a.paused'); await sleep(150); t = Date.now(); await R.m('PLAY'); d.push(await w - t); }
    assert.ok(d.every((x) => x > 0 && x < 700), String(d)); await plays('a one'); return middle(d);
  }],
  ['handheld next, seek, previous', async () => {
    await R.m('NEXT'); await plays('b two'); await R.m('NEXT'); await plays('c three'); await R.m('SEEKMS 30000'); await until('jumped', async () => (await au()).t >= 29.9); await R.m('PREV'); await until('the song starts over', async () => { const a = await au(); return a.title === 'c three' && a.t < 5; }); await R.m('PREV'); await plays('b two'); await R.m('PREV'); await plays('a one');
  }],
  ['the page\'s own buttons, and how fast the handheld knows', async () => {
    const d = []; for (let i = 0; i < 4; i++) { const want = i % 2; const t = Date.now(); await p.ev(`document.querySelector('#dock .pp').click()`); await until('told', async () => (await R.st()).playing === want, 3000, 4); d.push(Date.now() - t); if (!want) await quiet(); else await plays('a one'); await sleep(100); }
    await web.press(p, 'Next'); await plays('b two'); eq((await R.st()).title, 'b two'); return middle(d);
  }],
  ['a song ends: the next one starts by itself, without a gap to speak of', async () => {
    const gap = p.ev(`new Promise((ok) => { let end = 0; OUTPUT.a.addEventListener('ended', () => { end = performance.now(); }, { once: true }); OUTPUT.a.addEventListener('playing', function f() { if (end) { OUTPUT.a.removeEventListener('playing', f); ok(performance.now() - end); } }); })`);
    const g = await gap; await plays('c three'); const s = await R.st(); eq(s.title, 'c three'); eq(s.playing, 1); near((await au()).t, s.posms / 1000, 0.6, 'place'); assert.ok(g < 300, 'gap ' + g); return `${g.toFixed(0)} ms`;
  }],
  ['paused from outside (lock screen, headphones): the handheld shows it', async () => {
    await p.ev('OUTPUT.a.pause(); undefined'); await until('told', async () => (await R.st()).playing === 0); await sleep(700); eq((await au()).on, false); await p.ev('OUTPUT.a.play(); undefined'); await until('told', async () => (await R.st()).playing === 1); await plays('c three');
    const ms = await p.ev(`[navigator.mediaSession.metadata.title, navigator.mediaSession.playbackState].join()`); eq(ms, 'c three,playing');
  }],
  ['shuffle, repeat, volume are one setting on both sides', async () => {
    await R.m('SHUFFLE 1'); await until('shown', () => p.ev('PL.shuffle')); await p.ev('PL.setShuffle()'); await until('off', async () => (await R.st()).shuf === 0);
    await p.ev('PL.setRepeat()'); await until('all', async () => (await R.st()).rep === 1); await R.m('REPEAT 0'); await until('shown', () => p.ev('PL.repeat === 0'));
    await R.m('OVOL 40'); await until('volume', async () => Math.abs((await au()).vol - 0.4) < 0.01); await p.ev('PL.volume(60)'); await until('told', async () => (await R.st()).ovol === 60);
  }],
  ['keys work, and only where they should', async () => {
    await p.ev(`go('#/home'); document.activeElement.blur(); undefined`); await sleep(300); await p.key('k', 75, 'k'); await until('K pauses', async () => (await R.st()).playing === 0); await p.key('k', 75, 'k'); await until('K plays', async () => (await R.st()).playing === 1);
    const t = (await au()).t; await p.key('l', 76, 'l'); await until('seeks', async () => (await au()).t > t + 8); await p.key('ArrowUp', 38, undefined, 8); await until('louder', async () => (await R.st()).ovol === 65);
    await p.ev(`document.querySelector('#dock .pill').focus()`); await p.ev(`document.activeElement.blur(); dialog(() => ({ title: 'x', body: h('p', null, 'x') })); undefined`); await p.key('k', 75, 'k'); await sleep(400); const s = await R.st(); eq(s.playing, 1); eq(s.ovol, 65); await p.ev('closeAll()');
  }],
  ['shuffle on a page really turns shuffle on', async () => {
    await p.ev(`go('#/music/songs')`); await until('list', () => p.ev(`!!document.querySelector('#view .row')`)); await p.click('#view .head [aria-haspopup=menu]'); await until('menu', () => p.ev(`[...document.querySelectorAll('.menu button')].some((b) => /Shuffle/.test(b.textContent))`)); await p.ev(`[...document.querySelectorAll('.menu button')].find((b) => /Shuffle/.test(b.textContent)).click()`); await until('on', async () => { const s = await R.st(); return s.shuf === 1 && s.playing === 1; }); await R.m('SHUFFLE 0'); await until('here', async () => (await au()).on);
  }],
  ['a like does not disturb the song', async () => {
    await p.ev('PL.play({ lib: 0 })'); await plays('a one'); const f = (await au()).file, t = (await au()).t; await p.ev('ML.load().then(() => ML.like(ML.find(PL.cur()), true)); undefined'); await until('liked', async () => (await R.m('LIBLIST')).split('\n')[0].endsWith('1') || p.ev('ML.find(PL.cur()).liked')); await sleep(600); const a = await au(); eq(a.file, f); assert.ok(a.on && a.t > t + 0.4, 'plays on');
  }],
  ['back to the handheld: silent here, on there, at the same place', async () => {
    await p.ev('PL.seekTo(40)'); await until('jump', async () => (await au()).t >= 40); await sleep(500); await web.out(p, ''); await until('handed over', async () => (await R.st()).out === 0); const s = await R.st(); eq(s.playing, 1); near(s.posms, 40800, 1200, 'place'); await quiet(); eq((await au()).file, null);
  }],
  ['paused: moves without starting to sound', async () => {
    await R.m('PAUSE'); await until('shown', () => p.ev('!PL.m.playing')); await web.out(p, 'here'); await until('here', async () => (await au()).here); await sleep(500); eq((await au()).on, false); eq((await R.st()).playing, 0); near((await au()).t, (await R.st()).posms / 1000, 0.4, 'place'); await p.ev(`document.querySelector('#dock .pp').click()`); await plays('a one');
  }],
  ['a video and a comic go on where the handheld stopped, unless this browser went further since', async () => {
    const PLACES = `
import sys, os, wave, hashlib, zipfile, struct, zlib
card, sec, page = sys.argv[1], sys.argv[2], sys.argv[3]; v = card + "/videos/clip.mp4"; b = card + "/books/strip.cbz"; d = card + "/.pocketos"
for x in ("/videos", "/books", "/.pocketos/watch_later", "/.pocketos/reader"): os.makedirs(card + x, exist_ok=True)
if not os.path.exists(v):
    with wave.open(open(v, "wb")) as w: w.setnchannels(1); w.setsampwidth(1); w.setframerate(8000); w.writeframes(bytes([128]) * 8000 * 90)
    c = lambda t, x: struct.pack(">I", len(x)) + t + x + struct.pack(">I", zlib.crc32(t + x))
    png = b"\\x89PNG\\r\\n\\x1a\\n" + c(b"IHDR", struct.pack(">IIBBBBB", 8, 8, 8, 2, 0, 0, 0)) + c(b"IDAT", zlib.compress(b"\\0" * 200)) + c(b"IEND", b"")
    with zipfile.ZipFile(b, "w") as z:
        for i in range(9): z.writestr("p%d.png" % i, png)
open(d + "/watch_later/" + hashlib.md5(v.encode()).hexdigest().upper(), "w").write("start=%s\\n" % sec)
h = 1469598103934665603
for x in b.encode(): h = ((h ^ x) * 0x100000001b3) & (2**64 - 1)
open(d + "/reader/%016x.pos" % h, "w").write("v2 %s 0 %d 4\\n" % (page, int(page) * 111))
`;
    const put = async (sec, page) => eq(await R.run(['python3', '-c', PLACES, R.card, String(sec), String(page)]), 0);
    const video = async () => { await p.ev(`location.hash = '#/home'; VL.list = null; undefined`); await sleep(150); await p.ev(`openMedia('videos', 'clip.mp4', 'name', { kind: 'Folder', name: 'videos', page: '#/files/card/videos' }); undefined`); return until('video', () => p.ev(`PL.film() && FILM.v.readyState >= 1 && FILM.v.currentTime > 5 ? FILM.v.currentTime : 0`), 8000); };
    const comic = async () => { await p.ev(`location.hash = '#/books'; undefined`); await sleep(150); await p.ev(`BK.list = null; BK.open('books', 'strip.cbz'); undefined`); return until('page', () => p.ev(`(/Page \\d+ of \\d+/.exec(document.getElementById('view').textContent) || [''])[0]`)); };
    await put(40.5, 4); near(await video(), 40.5, 1.5, 'the handheld\'s place'); eq(await comic(), 'Page 5 of 9');
    await p.click('[aria-label="Next page"]'); await until('turned', async () => /Page 6 of 9/.test(await p.ev(`document.getElementById('view').textContent`))); await sleep(500); eq(await comic(), 'Page 6 of 9', 'this browser\'s');
    await p.ev(`go('#/home'); PL.play({ lib: 0 })`); await plays('a one'); await sleep(1100); await put(20, 2); near(await video(), 20, 1.5, 'the handheld went on since'); eq(await comic(), 'Page 6 of 9', 'it stays, and offers the other'); await until('the notice', () => p.ev(`/PocketOS is at page 3/.test((document.querySelector('.notice') || {}).textContent)`)); await p.click('.notice .pri'); await until('went there', async () => /Page 3 of 9/.test(await p.ev(`document.getElementById('view').textContent`)));
  }],
  ['no script errors', async () => { eq(p.errors.join(' | '), ''); }],
]);
