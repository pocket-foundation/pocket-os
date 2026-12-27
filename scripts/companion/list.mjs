// The list that plays: it stays as it was opened, whatever is clicked, on every
// screen; random songs only behind lists that came from the library.
import assert from 'node:assert/strict';
import { startRig, suite, sleep, until } from './rig.mjs';

const eq = assert.equal, same = assert.deepEqual, port = +process.env.PORT || 18099;
const F = {}; for (let i = 0; i < 60; i++) F[`musics/lib/s${String(i).padStart(2, '0')}.wav`] = i < 4 ? 0.6 : 30;
for (let i = 0; i < 8; i++) F[`musics/dir/f${i}.wav`] = i > 5 ? 0.6 : 30;
F['musics/dir/f3 film.mp4'] = 0; for (const n of 'abc') F[`videos/trip/${n}.mp4`] = 0; F['videos/trip/song.wav'] = 30;
const R = await startRig('list', port, F), s = await R.login(), t = await R.login('Mozilla/5.0 (X11; Linux) Firefox/120.0');
const cmd = (c, value, by = s) => by.api('POST', '/api/music/cmd', { cmd: c, value }), play = (o) => s.api('POST', '/api/music/play', o), q = (o, by = s) => by.api('POST', '/api/music/queue', o);
const list = async (by = s) => (await by.api('GET', '/api/music/tracks')), uids = async (by) => (await list(by)).tracks.map((x) => x.uid).join(), titles = async () => (await list()).tracks.map((x) => x.title);
const lib = (await s.api('GET', '/api/music/library')).tracks, id = (n) => lib.find((x) => x.title === n).idx, L = [...Array(40).keys()].map((i) => id('s' + String(i + 10).padStart(2, '0')));
const nodup = (x) => eq(new Set(x).size, x.length, 'twice in the list'), autos = async () => (await list()).tracks.filter((x) => x.auto).length;
const jump = async (k, by = s) => { const l = await list(by), r = await q({ op: 'jump', uid: l.tracks[k].uid, from: k, rev: l.qrev }, by); eq(r.status, 200, r.error); eq((await R.st()).title, l.tracks[k].title); return l; };
const plain = async () => { await cmd('shuffle', 0); await cmd('repeat', 0); };
let slow = 0; const breathe = async () => { if (++slow % 6 === 0) await sleep(700); }; // the request limit per second

await suite('list', R, [
  ['one song of the library: that song, then 20 random ones, none twice', async () => {
    await play({ lib: id('s20') }); const l = (await list()).tracks; eq(l.length, 21); eq(l[0].title, 's20'); eq(l[0].auto, false); assert.ok(l.slice(1).every((x) => x.auto)); nodup(l.map((x) => x.title)); eq((await R.st()).auto, 1);
    await play({ lib: id('s20') }); assert.notDeepEqual((await titles()).slice(1), l.slice(1).map((x) => x.title), 'other ones each time');
  }],
  ...[0, 1].map((sh) => [`30 clicks around the list, shuffle ${sh ? 'on' : 'off'}: the same order in both browsers`, async () => {
    await plain(); await play({ queue: L, start: 3 }); await cmd('shuffle', sh); const was = await uids(); await sleep(900);
    for (let i = 0; i < 30; i++) { await jump((i * 17 + 5) % 34, i % 2 ? s : t); await breathe(); }
    await cmd('next'); await cmd('prev'); await R.m('NEXT'); await sleep(900); eq(await uids(s), was); eq(await uids(t), was); eq(await autos(), 0); same((await titles()), L.map((i) => lib[i].title));
    await s.api('POST', '/api/music/output', { id: 'aaaaaaaaaaaaaaaaaaaa', to: 'browser' }); await s.api('POST', '/api/music/output', { id: 'aaaaaaaaaaaaaaaaaaaa', to: 'handheld' }); eq(await uids(), was, 'after a move'); await sleep(900);
  }]),
  ['a click on a list that is another one by now plays nothing else', async () => {
    await plain(); await play({ queue: L, start: 0 }); const old = await list(); await play({ queue: L.slice(5, 30), start: 0 }); const r = await q({ op: 'jump', uid: old.tracks[7].uid, from: 7, rev: old.qrev }); eq(r.status, 409); eq(r.error, 'stale_queue'); eq((await R.st()).idx, 0);
    const l = await list(); await q({ op: 'move', from: 9, to: 2, rev: l.qrev }); eq((await q({ op: 'rm', from: 9, rev: l.qrev })).error, 'stale_queue'); await q({ op: 'jump', uid: l.tracks[9].uid, from: 9, rev: l.qrev }); const x = await R.st(); eq(x.idx, 2, 'found where it is now'); eq(x.title, l.tracks[9].title); await sleep(900);
  }],
  ['shuffle plays each once and back again; then random ones follow', async () => {
    await plain(); await play({ queue: L.slice(0, 12), start: 4 }); await cmd('shuffle', 1); const seen = [(await R.st()).title];
    for (let i = 0; i < 6; i++) { await R.m('NEXT'); seen.push((await R.st()).title); } nodup(seen); eq(await autos(), 20, '5 left'); eq((await list()).tracks.findIndex((x) => x.auto), 12, 'at the end');
    for (const w of seen.slice(0, -1).reverse()) { await R.m('PREV'); eq((await R.st()).title, w, 'back'); } await R.m('NEXT'); eq((await R.st()).title, seen[1], 'and forth'); await sleep(900);
  }],
  ['not with repeat, on or off later', async () => {
    await plain(); await cmd('repeat', 1); await play({ queue: L.slice(0, 3), start: 1 }); eq(await autos(), 0); await cmd('repeat', 2); eq(await autos(), 0); const was = await uids(); await R.m('NEXT'); await R.m('NEXT'); eq(await uids(), was); await cmd('repeat', 0); eq(await autos(), 20); assert.ok((await uids()).startsWith(was)); await sleep(900);
  }],
  ['Autoplay off: nothing follows; what is still to come leaves, what played or was added by hand stays; kept; on again', async () => {
    await plain(); await play({ queue: L.slice(0, 3), start: 0 }); let l = (await list()).tracks; eq(l.length, 23);
    for (let i = 0; i < 50 && (/^s0[0-3]$/.test(l[4].title) || l.some((x) => x.title === 's52')); i++) { await play({ queue: L.slice(0, 3), start: 0 }); await sleep(120); l = (await list()).tracks; }   // random: not one of the 0.6 s songs (over before NEXT), nor the one added below
    await jump(4); await q({ op: 'add', songs: [id('s52')] }); l = (await list()).tracks; const mine = l.findIndex((x) => x.title === 's52'); const keep = l.slice(0, 5).map((x) => x.uid);
    await cmd('autoplay', 0); let n = (await list()).tracks; same(n.map((x) => x.uid), [...keep, l[mine].uid]); let x = await R.st(); eq(x.aplay, 0); eq(x.idx, 4); eq(x.title, l[4].title); eq((await t.api('GET', '/api/music/status')).autoplay, false, 'the other browser'); await sleep(900);
    assert.match(await R.m('NEXT'), /OK/); assert.match(await R.m('NEXT'), /ERR end/); eq((await list()).tracks.length, 6); await play({ lib: id('s20') }); eq((await list()).tracks.length, 1); await play({ queue: L.slice(0, 9), start: 0 }); await cmd('shuffle', 1); for (let i = 0; i < 8; i++) await R.m('NEXT'); eq((await list()).tracks.length, 9); await sleep(2600);
    assert.match(await R.ag.file(R.card + '/.pocketos/music.conf'), /autoplay=0/); await cmd('autoplay', 1); eq((await list()).tracks.length, 29); await plain();
    await cmd('shuffle', 1); await R.m('NEXT'); await R.m('NEXT'); const w = await R.st(); await cmd('autoplay', 0); n = (await list()).tracks; assert.ok(n.length >= 9 && n.length <= 11 && n.some((y) => y.title === w.title)); eq((await R.st()).title, w.title); await cmd('autoplay', 1); await plain(); await sleep(900);
  }],
  ['Files and Videos: only what is there, in both modes', async () => {
    await plain(); await play({ file: { root: 'card', path: 'musics/dir/f5.wav' }, sort: 'name' }); const was = await uids(); eq((await list()).tracks.length, 9); eq((await R.st()).auto, 0); await jump(8); await R.m('PREV'); await cmd('shuffle', 1); for (let i = 0; i < 12; i++) await R.m('NEXT'); eq(await uids(), was); assert.match(await R.m('NEXT'), /ERR end/, 'every item once, then the end'); await plain();
    await play({ file: { root: 'videos', path: 'trip/b.mp4' }, videos: true }); same(await titles(), ['a', 'b', 'c']); eq((await R.st()).vid, 1); await jump(0); await sleep(900); same(await titles(), ['a', 'b', 'c']);
  }],
  ['play next and add go before the random ones; one that was coming anyway is not there twice', async () => {
    await plain(); await play({ queue: L.slice(0, 2), start: 0 }); const a = (await list()).tracks.find((x) => x.auto).title; await q({ op: 'add', songs: [id('s50'), id(a)] }); await q({ op: 'next', songs: [id('s51')] }); const l = (await list()).tracks;
    same(l.slice(0, 5).map((x) => x.title), ['s10', 's51', 's11', 's50', a]); assert.ok(l.slice(5).every((x) => x.auto) && l.slice(0, 5).every((x) => !x.auto)); nodup(l.map((x) => x.title));
    await cmd('shuffle', 1); await R.m('NEXT'); eq((await R.st()).title, 's51', 'shuffle too'); await plain(); await sleep(900);
  }],
  ['music started on the handheld is as before', async () => {
    await R.m('LIBSELECT 3'); let x = await R.st(); eq(x.auto, 0); eq(x.count, lib.length); await R.m(`QUEUE 1 ${L.slice(0, 2)}`); x = await R.st(); eq(x.auto, 0); eq(x.count, 2); await R.m('SHUFFLE 1'); eq((await R.st()).count, 2); assert.match(await R.m('NEXT'), /OK/); assert.match(await R.m('NEXT'), /OK/); await R.m('SHUFFLE 0');
  }],
  ['all pages closed: the handheld goes on by itself, into the random ones; a Files list ends', async () => {
    await plain(); await play({ queue: [0, 1, 2, 3].map((i) => id('s0' + i)), start: 0 }); await until('past the four', async () => (await R.st()).idx >= 4, 9000); const x = await R.st(); eq(x.playing, 1); assert.ok(x.count - x.idx > 5);
    await play({ file: { root: 'musics', path: 'dir/f6.wav' }, sort: 'name' }); await until('the end', async () => (await R.st()).playing === 0, 6000); const y = await R.st(); eq(y.title, 'f7'); eq(y.count, 9);
  }],
  ['a library of 8 songs: all of them, then the end', async () => {
    await R.run(['sh', '-c', `rm -rf "${R.card}/musics/lib"`]); await R.m('RESCAN'); const n = (await s.api('GET', '/api/music/library')).tracks; eq(n.length, 8); await play({ lib: n[2].idx }); const l = await titles(); eq(l.length, 8); nodup(l); await jump(7); eq((await titles()).join(), l.join()); assert.match(await R.m('NEXT'), /ERR end/); await sleep(900);
  }],
  ['hours of music: the list stays within 500, only its oldest rows go', async () => {
    await R.py(`import sys, wave\nfor i in range(700):\n  w = wave.open(sys.argv[1] + "/musics/m%03d.wav" % i, "wb"); w.setnchannels(1); w.setsampwidth(1); w.setframerate(8000); w.writeframes(bytes([128]) * 8000); w.close()\nprint(0)`, R.card); await R.m('RESCAN'); const a = (await s.api('GET', '/api/music/library')).tracks; await play({ lib: a[0].idx });
    let was = await list(), most = 0; for (let i = 0; i < 30; i++) { const k = was.tracks.length - 1; await R.m(`JUMP ${was.tracks[k].uid} ${k} ${was.qrev}`); const l = await list(); most = Math.max(most, l.tracks.length); const at = was.tracks.findIndex((x) => x.uid === l.tracks[0].uid); same(l.tracks.slice(0, was.tracks.length - at).map((x) => x.uid), was.tracks.slice(at).map((x) => x.uid)); eq((await R.st()).title, was.tracks[k].title); nodup(l.tracks.map((x) => x.title)); assert.ok(at <= k - 100 || at === 0); was = l; await breathe(); }
    assert.ok(most === 500, 'most ' + most); await R.m('PAUSE');
  }],
]);
