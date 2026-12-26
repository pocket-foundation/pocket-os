// Moving the sound between the handheld and browsers, over the real API: both
// directions, both sides pressing keys, queue rules, late and doubled reports.
import assert from 'node:assert/strict';
import { startRig, suite, listen, sleep, until } from './rig.mjs';

const eq = assert.equal, near = (a, b, d, what) => assert.ok(Math.abs(a - b) <= d, `${what}: ${a}, expected ${b} ± ${d}`);
const FILES = { 'musics/a one.wav': 40, 'musics/b two.wav': 40, 'musics/c three.wav': 40, 'musics/d clip.mp4': 0, 'musics/e five.wav': 40, 'musics/f bad.wav': 40 };
const R = await startRig('output', +process.env.PORT || 18091, FILES);
const s = await R.login(), s2 = await R.login('Mozilla/5.0 (X11; Linux) Firefox/120.0'), L = listen(R, s);
const A = 'aaaaaaaaaaaaaaaaaaaa', B = 'bbbbbbbbbbbbbbbbbbbb';
const cmd = async (cmd, value) => (await s.api('POST', '/api/music/cmd', { cmd, value })).music;
const out = async (id, to, by = s) => { const r = await by.api('POST', '/api/music/output', { id, to, vol: 70 }); return r.music || r; };
const rep = (id, seq, pos, state, len = 40, by = s) => by.api('POST', '/api/music/report', { id, seq, pos, len, state });
const lib = async () => (await s.api('GET', '/api/music/library')).tracks;
const idx = async (t) => (await lib()).find((x) => x.title.includes(t)).idx;
const FILES_OF = (t) => Object.keys(FILES).find((f) => f.includes(t)).slice(7);
const startAt = async (t) => { await out(A, 'handheld'); await cmd('shuffle', 0); await cmd('repeat', 0); const r = await s.api('POST', '/api/music/play', { file: { root: 'musics', path: FILES_OF(t) } }); eq(r.status, 200, r.error); };

await suite('output', R, [
  ['playing: goes to the browser and on at the same place', async () => {
    await startAt('one'); await sleep(1500);
    const before = await R.st(), m = await out(A, 'browser');
    eq(m.out, true); eq(m.out_id, A); eq(m.playing, true); eq(m.out_vol, 70); eq(m.title, before.title);
    near(m.posms, before.posms, 400, 'place'); assert.match(m.file, /^[0-9a-f]{32}$/);
    eq(m.out_name, 'safari on iphone');
    const r = await rep(A, m.oseq, m.posms / 1000, 'playing'); eq(r.gone, undefined);
    await sleep(600); near((await R.st()).posms, m.posms + 600, 350, 'the clock runs on');
  }],
  ['a browser that waits: the clock waits too', async () => {
    const m = (await R.st()); await rep(A, m.oseq, 5, 'waiting'); const a = await R.st(); await sleep(500); eq((await R.st()).posms, a.posms); near(a.posms, 5000, 5, 'place');
  }],
  ['back to the handheld: goes on where the browser was', async () => {
    let m = await R.st(); await rep(A, m.oseq, 20.4, 'playing'); m = await out(A, 'handheld');
    eq(m.out, false); eq(m.playing, true); near(m.posms, 20400, 300, 'place'); eq(m.file, null);
    await sleep(700); near((await R.st()).posms, 21100, 500, 'handheld plays on');
  }],
  ['paused: stays paused, both ways', async () => {
    await cmd('pause'); const p = (await R.st()).posms;
    let m = await out(A, 'browser'); eq(m.playing, false); near(m.posms, p, 60, 'place');
    await rep(A, m.oseq, m.posms / 1000, 'paused'); m = await out(A, 'handheld'); eq(m.playing, false); near(m.posms, p, 60, 'place back');
  }],
  ['the handheld\'s keys reach the browser', async () => {
    let m = await out(A, 'browser'); await rep(A, m.oseq, 21, 'paused');
    await R.m('PLAY'); await until('play is pushed', () => L.music.playing === true); await rep(A, m.oseq, 21, 'playing');
    await R.m('PAUSE'); await until('pause is pushed', () => L.music.playing === false);
    const q = L.music.oseq; await R.m('SEEK 10'); await until('jump is pushed', () => L.music.oseq > q && L.music.posms > 30000);
    await R.m('NEXT'); await until('next is pushed', () => L.music.title.includes('two') && L.music.playing); assert.notEqual(L.music.file, m.file);
    await R.m('PREV'); await until('previous is pushed', () => L.music.title.includes('one'));
  }],
  ['delay: a key on the handheld until the browser hears of it', async () => {
    const d = []; for (let i = 0; i < 12; i++) { await sleep(60 + i * 23); const t = performance.now(), want = !L.music.playing; await R.m(want ? 'PLAY' : 'PAUSE'); await until('pushed', () => L.music.playing === want, 2000, 2); d.push(L.at - t); }
    d.sort((x, y) => x - y); assert.ok(d[11] < 600, 'slowest ' + d[11]); return `middle ${d[6].toFixed(0)} ms, slowest ${d[11].toFixed(0)} ms`;
  }],
  ['delay: a click in one browser until another one hears of it', async () => {
    const d = []; for (let i = 0; i < 10; i++) { await sleep(70); const t = performance.now(), want = !L.music.playing; await cmd(want ? 'play' : 'pause'); await until('pushed', () => L.music.playing === want, 2000, 1); d.push(L.at - t); }
    d.sort((x, y) => x - y); assert.ok(d[9] < 250, 'slowest ' + d[9]); return `middle ${d[5].toFixed(0)} ms, slowest ${d[9].toFixed(0)} ms`;
  }],
  ['next is known early; "ended" goes on to it', async () => {
    await cmd('play'); let m = await R.st(); await rep(A, m.oseq, 1, 'playing');
    await until('armed', async () => (await R.st()).next >= 0); m = L.music; await until('next file is pushed', () => L.music.next_file); const nf = L.music.next_file, seq = L.music.oseq;
    const r = await rep(A, seq, 40, 'ended'); assert.ok(r.music.title.includes('two')); eq(r.music.file, nf); eq(r.music.playing, true); eq(r.music.oseq, seq + 1);
    // doubled, and late from before: neither moves anything
    const t = await rep(A, seq, 40, 'ended'); assert.ok(t.music.title.includes('two')); eq(t.music.oseq, seq + 1);
    await rep(A, seq + 1, 7, 'playing'); await rep(A, seq, 39, 'playing'); await rep(A, seq, 3, 'paused'); near((await R.st()).posms, 7000, 300, 'place');
  }],
  ['a video in the queue is an item like a song, played by the browser', async () => {
    await cmd('next'); let m = await R.st(); assert.ok(m.title.includes('three')); await rep(A, m.oseq, 1, 'playing'); await sleep(500); eq((await R.st()).next, -1, 'not prefetched');
    m = (await rep(A, m.oseq, 40, 'ended')).music; assert.ok(m.title.includes('clip'), m.title); eq(m.video, true); eq(m.playing, true); eq(m.out, true); assert.match(m.file, /^[0-9a-f]{32}$/); assert.deepEqual(m.card, { root: 'card', path: 'musics/d clip.mp4' });
    await rep(A, m.oseq, 5, 'playing'); near((await R.st()).posms, 5000, 200, 'place');
    m = (await rep(A, m.oseq, 40, 'ended')).music; assert.ok(m.title.includes('five'), m.title); eq(m.video, false); eq(m.playing, true); await R.run(['rm', R.card + '/musics/d clip.mp4']);
  }],
  ['the end of the queue: stops, at the start of the last song', async () => {
    let m = await cmd('next'); assert.ok(m.title.includes('bad')); await rep(A, m.oseq, 39, 'playing'); await sleep(400); eq((await R.st()).next, -1);
    await rep(A, m.oseq, 40, 'ended'); m = await until('stopped', async () => { const x = await R.st(); return x.playing === 0 && x; }); eq(m.posms, 0); assert.ok(m.title.includes('bad')); eq(m.out, 1);
  }],
  ['repeat one, repeat all, shuffle', async () => {
    await cmd('repeat', 2); let m = await cmd('play'); await rep(A, m.oseq, 1, 'playing'); await until('armed', async () => (await R.st()).next >= 0);
    m = (await rep(A, m.oseq, 40, 'ended')).music; assert.ok(m.title.includes('bad')); eq(m.playing, true);
    await cmd('repeat', 1); await rep(A, m.oseq, 1, 'playing'); await until('wraps', async () => (await R.st()).next === 0);
    m = await cmd('shuffle', 1); eq(m.shuffle, true); await until('one is chosen', async () => (await R.st()).next >= 0); const n = (await R.st()).next; await rep(A, (await R.st()).oseq, 40, 'ended'); eq((await R.st()).idx, n, 'what was shown as next plays');
    const n2 = await until('and the one after', async () => { const x = await R.st(); return x.next >= 0 && x.next !== x.idx && x; }); eq((await cmd('next')).idx, n2.next, 'next plays it too');
  }],
  ['a like during playback changes nothing for the stream', async () => {
    await startAt('one'); let m = await out(A, 'browser'); await rep(A, m.oseq, 3, 'playing'); const f = m.file, q = m.oseq;
    const r = await s.api('POST', '/api/music/like', { idx: await idx('a one'), on: true }); eq(r.status, 200); m = r.music; eq(m.file, f); eq(m.oseq, q); eq(m.playing, true);
    const part = await s.api('GET', '/api/music/file/' + f); eq(part.status, 200); eq(part.raw.length, 40 * 8000 + 44);
    eq((await s.api('GET', '/api/music/file/' + '0'.repeat(32))).status, 404);
  }],
  ['a file that is gone: on to the next, and NEXT skips it', async () => {
    let m = await R.st(); await R.run(['rm', R.card + '/musics/b two.wav']);
    m = await cmd('next'); assert.ok(m.title.includes('three'), m.title);
    await rep(A, m.oseq, 1, 'playing'); await R.run(['rm', R.card + '/musics/c three.wav']); m = (await rep(A, m.oseq, 1, 'failed')).music; assert.ok(m.title.includes('five'), m.title); eq(m.playing, true);
  }],
  ['a file it can\'t play, a browser that wants a tap: both are said, and stay said', async () => {
    let m = await R.st(); m = (await rep(A, m.oseq, 0, 'blocked')).music; eq(m.out_err, 'blocked'); eq((await rep(A, m.oseq, 0, 'waiting')).music.out_err, 'blocked'); eq((await rep(A, m.oseq, 1, 'playing')).music.out_err, '');
    m = (await rep(A, m.oseq, 1, 'failed')).music; eq(m.out_err, 'failed'); m = await cmd('next'); eq(m.out_err, '');
  }],
  ['two browsers take turns', async () => {
    await startAt('one'); let m = await out(A, 'browser'); await rep(A, m.oseq, 12, 'playing'); m = await out(B, 'browser', s2); eq(m.out_id, B); eq(m.playing, true); near(m.posms, 12000, 300, 'place'); eq(m.out_name, 'firefox on linux');
    const r = await rep(A, m.oseq, 30, 'playing'); eq(r.gone, true); eq(r.music.out_id, B); near((await R.st()).posms, 12000, 400, 'the old one moves nothing');
    await rep(B, m.oseq, 14, 'playing', 40, s2); m = await out(A, 'browser'); eq(m.out_id, A); near(m.posms, 14000, 300, 'and back');
  }],
  ['its access is taken away: back to the handheld, paused', async () => {
    await out(A, 'handheld'); const m = await out(B, 'browser', s2); await rep(B, m.oseq, 15, 'playing', 40, s2); const lost = (await R.st()).olost;
    eq((await s.api('DELETE', '/api/sessions/' + s2.sid)).status, 200); const x = await R.st(); eq(x.out, 0); eq(x.playing, 0); near(x.posms, 15000, 400, 'place'); eq(x.olost, lost + 1); eq((await s2.api('GET', '/api/device')).status, 401);
  }],
  ['a game takes the handheld\'s sound: the browser plays on', async () => {
    await sleep(1100); // the request limit per second
    let m = await out(A, 'browser'); m = await cmd('play'); await rep(A, m.oseq, 16, 'playing'); await R.m('RELEASE'); m = await R.st(); eq(m.playing, 1); eq(m.out, 1);
    eq((await cmd('next')).playing, true); const r = await s.api('POST', '/api/music/output', { id: A, to: 'handheld' }); eq(r.error, 'audio_in_use');
    await out(A, 'gone'); m = await R.st(); eq(m.out, 0); eq(m.playing, 0); await R.m('ACQUIRE'); m = await R.st(); eq(m.playing, 0); await cmd('play'); await sleep(500); assert.ok((await R.st()).posms > 200);
  }],
  ['headphones pulled out of the handheld (HUSH): it stops, a browser does not', async () => {
    await startAt('one'); await R.m('HUSH'); eq((await R.st()).playing, 0); await cmd('play');
    const m = await out(A, 'browser'); await rep(A, m.oseq, 3, 'playing'); await R.m('HUSH'); eq((await R.st()).playing, 1); eq((await R.st()).out, 1); await out(A, 'handheld');
  }],
  ['nonsense is refused', async () => {
    await sleep(1100); // the request limit per second
    for (const [p, b] of [['output', { id: 'handheld', to: 'browser' }], ['output', { id: A, to: 'x' }], ['report', { id: A + '|x', seq: 1, pos: 0, len: 0, state: 'playing' }], ['report', { id: A, seq: 1, pos: 0, len: 0, state: 'dancing' }], ['report', { id: A, seq: -5, pos: 0, len: 0, state: 'playing' }], ['cmd', { cmd: 'toggle' }], ['cmd', { cmd: 'OUTPUT x' }]]) eq((await s.api('POST', '/api/music/' + p, b)).status, 400, JSON.stringify(b));
    const k = s.csrf; s.csrf = ''; eq((await s.api('POST', '/api/music/output', { id: A, to: 'browser' })).status, 403); s.csrf = k;
  }],
]);
