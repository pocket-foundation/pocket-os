// Films and the playlist in real browsers: other sound tracks and subtitles, seeking, the place kept, ffmpeg gone
// afterwards; a folder of songs and films that plays through; two browsers and the handheld at the same list at once.
import assert from 'node:assert/strict';
import { startRig, suite, sleep, until } from './rig.mjs';
import { startChrome } from '../webui/chrome.mjs';
import { au, out, pair, plays, press, quiet, ready } from './web.mjs';

if (!process.env.CHROME) { console.log('page3: SKIPPED, NOTHING WAS CHECKED: no Chrome'); process.exit(0); }
if (process.env.FILMS !== '1') { console.log('page3: skipped, there are no test films'); process.exit(0); }
const eq = assert.equal, near = (a, b, d, what) => assert.ok(Math.abs(a - b) <= d, `${what}: ${a}, expected ${b} ± ${d}`);
const files = {}; for (let i = 0; i < 40; i++) files[`musics/lib/s${String(i).padStart(2, '0')}.wav`] = 60; files['musics/trip/a song.wav'] = 4; files['musics/trip/c song.wav'] = 6;
const R = await startRig('page3', +process.env.PORT || 18099, files);
await R.run(['sh', '-c', `mkdir -p "${R.card}/videos/films" && cd "${process.env.WORK}/films" && cp two.mkv plain.mp4 "${R.card}/videos/films/" && cp short.mp4 "${R.card}/musics/trip/b film.mp4" && cp short.mp4 "${R.card}/musics/trip/d film.mp4" && echo no > "${R.card}/musics/trip/notes.txt"`]); await R.m('RESCAN');
const [c1, c2] = await Promise.all([startChrome(process.env.CHROME), startChrome(process.env.CHROME)]);
const close = R.close; R.close = async () => { await Promise.all([c1.close(), c2.close()]); await close(); };
const pid = await R.procs.w.started, kids = () => R.py(`
import os, sys, json
r = 0
for p in os.listdir("/proc"):
    if p.isdigit():
        try:
            f = open("/proc/%s/stat" % p).read().rsplit(")", 1)[1].split(); r += f[1] == sys.argv[1] and f[0] != "Z"
        except (OSError, IndexError): pass
print(r)`, pid);
const film = (p) => p.ev(`({ t: FILM.currentTime, on: !FILM.v.paused && FILM.v.readyState > 2, w: FILM.v.videoWidth, mse: !!FILM.mse, audio: FILM.audio, sub: FILM.sub, subText: FILM.subEl.hidden ? '' : FILM.subEl.textContent, ch: !!FILM.changing, bad: FILM.failedWith, n: FILM.tt.cues ? FILM.tt.cues.length : 0 })`);
const runs = (p, what = 'the film plays') => until(what, async () => { const a = await film(p); if (!a.on || a.ch) return false; await sleep(250); const b = await film(p); return b.t > a.t && b.w > 0 && b; }, 12000).catch(async (e) => { throw new Error(e.message + ' ' + await p.ev(`JSON.stringify([PL.state().k, PL.where(), PL.m.out_err, PL.m.playing, PL.m.title, FILM.at, FILM.want, FILM.v.currentTime, FILM.v.readyState, FILM.v.seeking, FILM.v.paused, FILM.feeding, FILM.done, FILM.trouble, FILM.failedWith, !!FILM.changing, FILM.audio, FILM.sub, FILM.fed, [...Array(FILM.v.buffered.length)].map((_, i) => [FILM.v.buffered.start(i), FILM.v.buffered.end(i)])])`)); });
const open = (p, root, path) => p.ev(`openMedia(${JSON.stringify(root)}, ${JSON.stringify(path)}, 'name', { kind: 'Folder', name: 'x', page: '#/files' }); undefined`);
const panel = (p) => p.ev(`JSON.stringify({ uids: S.queue.map((x) => x.uid), top: document.querySelector('.plist').scrollTop, now: (document.querySelector('.plist .now .name') || {}).title, n: PL.m.count })`).then(JSON.parse);
const row = async (p, title) => { const b = await p.ev(`(() => { const e = [...document.querySelectorAll('.plist .name')].find((x) => x.title === ${JSON.stringify(title)}); if (!e) return null; const r = e.getBoundingClientRect(); return [r.left + 70, r.top + 12]; })()`); assert.ok(b, 'row ' + title); for (const type of ['mousePressed', 'mouseReleased']) await p.cmd('Input.dispatchMouseEvent', { type, x: b[0], y: b[1], button: 'left', clickCount: 1 }); };
let tracks = null;

await suite('page3', R, [
  ['a film with two sound tracks: opened from Files it plays here', async () => {
    await R.m('LIBSELECT 0'); await pair(R, c1, 'One'); await pair(R, c2, 'Two'); for (const c of [c1, c2]) await until('the library', () => c.ev('ML.load().then(() => ML.tracks.length > 39)')); eq((await R.st()).out, 0); const t = Date.now(); await open(c1, 'videos', 'films/two.mkv'); const f = await runs(c1); assert.ok(f.w > 0); eq((await R.st()).out, 1); eq((await R.st()).vid, 1); assert.match(await c1.ev('location.hash'), /playing/);
    tracks = await c1.ev(`({ a: FILM.info.audio.map((x) => x.id), s: FILM.info.subs.map((x) => x.id) })`); eq(tracks.a.length, 2); assert.ok(tracks.s.length >= 2); return `${Date.now() - t} ms to the running picture`;
  }],
  ['the other sound track: the same place, still playing', async () => {
    const was = await film(c1), t = Date.now(); await c1.click('.vbar [aria-label="Subtitles and sound"]'); await until('the panel', () => c1.ev(`document.querySelectorAll('.trk').length > 4`)); const other = tracks.a.find((x) => x !== was.audio); await c1.click(`.trk[data-k="a${other}"]`); await until('changed', async () => { const f = await film(c1); return f.audio === other && !f.ch && f.on; }, 9000);
    const d = (Date.now() - t) / 1000, f = await runs(c1); near(f.t, was.t + d, 1.5 + d, 'place'); assert.ok(f.t >= was.t - 1, 'not back to the start'); eq(f.mse, true); return `${Math.round(d * 1000)} ms`;
  }],
  ['seeking far ahead and back, sound and picture stay together', async () => {
    const at = []; for (const to of [70, 12, 45]) { const t = Date.now(); await c1.ev(`PL.seekTo(${to})`); await until('there', async () => { const f = await film(c1); return f.on && f.t >= to - 0.6 && f.t < to + 4; }, 9000); const f = await runs(c1); near(f.t, to + 1, 3, 'place'); at.push(Date.now() - t); near((await R.st()).posms / 1000, f.t, 2.5, 'the handheld knows'); }
    const b = await c1.ev(`[...Array(FILM.v.buffered.length)].map((_, i) => [FILM.v.buffered.start(i), FILM.v.buffered.end(i)])`); assert.ok(b.some(([x, y]) => x < 46 && y > 46), 'one range for both'); return at.join(', ') + ' ms';
  }],
  ['subtitles: on, in time, another, off; the place stays', async () => {
    const [s1, s2] = tracks.s; let was = 0; for (const id of [s1, s2]) { await c1.ev('PL.seekTo(39)'); await until('at 39', async () => { const f = await film(c1); return f.on && f.t >= 38.5 && f.t < 43; }, 9000); was = (await film(c1)).t; await c1.ev(`FILM.pick('sub', ''); undefined`); await sleep(80); await c1.ev(`FILM.pick('sub', ${JSON.stringify(id)}); undefined`); await until('a line of ' + id, async () => { const f = await film(c1); return f.sub === id && f.subText; }, 12000); const x = await c1.ev(`(() => { const c = FILM.tt.activeCues[0]; return c.startTime <= FILM.v.currentTime + 0.3 && c.endTime >= FILM.v.currentTime - 0.3; })()`); eq(x, true); }
    await c1.ev(`FILM.pick('sub', ''); undefined`); await until('off', async () => !(await film(c1)).subText); const f = await runs(c1); assert.ok(f.t > was - 1 && f.t < was + 30, 'place ' + f.t);
  }],
  ['keys C and A, and the choice is remembered for this film', async () => {
    await c1.ev('document.activeElement.blur()'); await c1.key('c', 67, 'c'); await until('on', async () => !!(await film(c1)).sub); await c1.key('a', 65, 'a'); await runs(c1); await until('settled', async () => !(await film(c1)).ch); const a = await film(c1); await c1.ev(`PL.play({ lib: ML.tracks.findIndex((x) => x.title === 's00') }); undefined`); await plays(c1, 's00'); eq(await c1.ev('FILM.active'), false); await until('ffmpeg gone', async () => (await kids()) === 0, 4000);
    await open(c1, 'videos', 'films/two.mkv'); const b = await runs(c1); eq(b.audio, a.audio); eq(b.sub, a.sub); near(b.t, a.t, 4, 'goes on where it was left');
  }],
  ['the handheld and a second browser control the film', async () => {
    await R.m('PAUSE'); await until('paused', async () => !(await film(c1)).on); await c2.ev(`PL.setPlaying(true)`); await runs(c1); await c2.ev('PL.seekTo(20)'); await until('moved', async () => { const t = (await film(c1)).t; return t >= 19.5 && t < 25; }, 9000); await runs(c1);
  }],
  ['the tab closes: ffmpeg is gone within seconds', async () => { const t3 = await c1.tab(); await t3.size(1280, 860, false); await t3.open(R.url); await ready(t3); await c1.ev(`PL.setPlaying(false)`); await out(t3, 'here'); await until('it is there', () => t3.ev('PL.here() && !PL.moving')); /* real clicks: a tab nobody touched may not make sound */ if (!(await film(t3)).on) await press(t3, 'Play'); await runs(t3, 'the film moves to another tab'); assert.ok((await kids()) >= 1); const t = Date.now(); await t3.shut(); await until('gone', async () => (await kids()) === 0, 5000); return `${Date.now() - t} ms`; }],
  ['a film that plays as it is: no ffmpeg', async () => { await open(c1, 'videos', 'films/plain.mp4'); await until('this film', () => c1.ev(`!!FILM.loc && FILM.loc.path.endsWith('plain.mp4') && !!FILM.info`)); const f = await runs(c1); eq(f.mse, false); eq(await kids(), 0); }],
  ['a folder of songs and films plays through by itself: song, film, song, film, the end', async () => {
    await c1.ev(`go('#/files/card/musics/trip'); undefined`); await until('listed', () => c1.ev(`[...document.querySelectorAll('.files .t')].some((x) => /a song/.test(x.textContent))`)); await c1.ev(`PL.setPlaying(false)`); await out(c1, 'here').catch(() => 0); await c1.ev(`[...document.querySelectorAll('.files .name')].find((x) => /a song/.test(x.textContent)).click()`); await plays(c1, 'a song'); eq((await R.st()).count, 4, 'the text file is not in the list'); assert.match(await c1.ev('location.hash'), /files/, 'a song leaves the folder on screen');
    const seen = []; await until('the end', async () => { const s = await R.st(); if (seen.at(-1) !== s.title) { seen.push(s.title); if (s.vid) { const f = await runs(c1, 'the film in the folder'); assert.ok(f.w > 0); eq(await c1.ev(`!document.querySelector('.vmini').hidden`), true, 'the small picture'); } } return !s.playing && seen.length > 3; }, 45000, 100); eq(seen.join(), 'a song,b film,c song,d film');
  }],
  ['the playlist on the page: a click, Next, shuffle and the other browser only move the mark', async () => {
    await c1.ev(`PL.play({ lib: ML.tracks.findIndex((x) => x.title === 's00') }); go('#/playing'); undefined`); await plays(c1, 's00'); await until('listed', async () => (await panel(c1)).n === 21 && (await panel(c1)).now === 's00'); await c2.ev(`go('#/playing')`); await sleep(400); const a = await panel(c1), names = await c1.ev(`S.queue.map((x) => x.title)`);
    await row(c1, names[4]); await plays(c1, names[4]); const b = await panel(c1); eq(b.uids.join(), a.uids.join()); eq(b.top, a.top); eq(b.now, names[4]); await until('the other browser', async () => (await panel(c2)).now === names[4]);
    await row(c2, names[2]); await plays(c1, names[2]); eq((await panel(c1)).uids.join(), a.uids.join()); await R.m('NEXT'); await plays(c1, names[3]); await press(c1, 'Shuffle, off'); await until('on', async () => (await R.st()).shuf === 1); await press(c1, 'Next'); await sleep(400); eq((await panel(c1)).uids.join(), a.uids.join(), 'shuffle keeps the order shown'); await press(c1, 'Shuffle, on'); await until('off', async () => (await R.st()).shuf === 0);
  }],
  ['Autoplay off and on, seen in both browsers', async () => {
    await c1.ev(`document.querySelector('.plist').scrollTop = 0`); await sleep(80); await c1.click('.sw'); await until('off', async () => (await R.st()).aplay === 0); await until('both', async () => (await c1.ev('PL.m.autoplay')) === false && (await c2.ev('PL.m.autoplay')) === false); await c1.click('.plfoot .sw'); await until('on', async () => (await R.st()).aplay === 1); await until('songs again', async () => (await panel(c2)).n > 5);
  }],
  ['both browsers and the handheld at once: all agree in the end', async () => {
    const say = Array.from({ length: 24 }, (_, i) => sleep(i * 45).then(() => [() => R.m(i % 2 ? 'NEXT' : 'PREV'), () => c1.ev(`PL.setPlaying(${i % 4 < 2}); undefined`), () => c2.ev(i % 2 ? 'PL.next(); undefined' : 'PL.volume(40 + PL.m.idx); undefined')][i % 3]())); await Promise.all(say); await sleep(900);
    await until('they agree', async () => { const s = await R.st(), a = await c1.ev(`[PL.m.idx, PL.m.playing, PL.m.title].join()`), b = await c2.ev(`[PL.m.idx, PL.m.playing, PL.m.title].join()`), x = [s.idx, !!s.playing, s.title].join(), au1 = await au(c1); return a === x && b === x && au1.on === !!s.playing && au1.title === s.title; }, 6000);
  }],
  ['the handheld restarts: both come back, and it plays again', async () => {
    await R.stop('w', 'SIGKILL'); await R.stop('m', 'SIGKILL'); await until('said', () => c2.ev('P.down || !PL.m.available'), 9000); await sleep(300); await R.startMusic(); await R.startWeb(); for (const c of [c1, c2]) await until('connected', () => c.ev('!P.down && PL.m.available'), 14000); await quiet(c1); await c1.ev(`PL.play({ lib: ML.tracks.findIndex((x) => x.title === 's05') }); undefined`); await plays(c1, 's05', 12000); await until('the other sees it', async () => (await au(c2)).title === 's05'); eq((await au(c2)).where, 'other');
  }],
  ['no script errors', async () => { eq([...c1.errors, ...c2.errors].join(' | '), ''); }],
]);
