// Everything two browsers and the handheld change at the same time: the player, the
// queue, a folder opened from Files, places in films and books, files moved between
// cards, the sound sent to another browser, and what a page sees after a restart.
import assert from 'node:assert/strict';
import { startRig, suite, listen, sleep, until } from './rig.mjs';

const eq = assert.equal, near = (a, b, d, what) => assert.ok(Math.abs(a - b) <= d, `${what}: ${a}, expected ${b} ± ${d}`);
const F = {}; for (const n of ['b10 x', 'B2 x', 'a x', 'c x']) F['musics/mix/' + n + '.wav'] = 20; F['musics/mix/b3 film.mp4'] = 0; F['musics/mix/sub/z.wav'] = 5; F['musics/one.wav'] = 20; F['musics/two.wav'] = 20; F['videos/é film.mp4'] = 0; F['books/A book.txt'] = 0; F['roms/x.txt'] = 0;
const R = await startRig('sync', +process.env.PORT || 18099, F);
const s = await R.login(), t = await R.login('Mozilla/5.0 (X11; Linux) Firefox/120.0'), A = 'a'.repeat(20), B = 'b'.repeat(20), C = 'c'.repeat(20);
let L = listen(R, s, A), M = listen(R, t, B);
const cmd = async (cmd, value, by = s) => (await by.api('POST', '/api/music/cmd', { cmd, value })).music;
const list = async () => (await R.m('LIST')).trim().split('\n').map((l) => l.split('|')[1]).filter(Boolean);
const names = async () => (await s.api('GET', '/api/music/tracks')).tracks.map((x) => x.title);
const play = (path, sort, root = 'musics') => s.api('POST', '/api/music/play', { file: { root, path }, sort });
const conf = (t) => R.py('import sys\nopen(sys.argv[1],"w").write(sys.argv[2])\nprint(0)', R.card + '/.pocketos/settings.conf', t);
const touch = (path, when) => R.run(['touch', '-d', '@' + when, R.card + '/' + path]);
await until('events', () => L.news && M.news && L.music && M.music);

await suite('sync', R, [
  ['a song in a folder: its songs and videos, in the order the page shows', async () => {
    let r = await play('mix/a x.wav', 'name'); eq(r.status, 200, r.error); eq(r.music.playing, true); assert.deepEqual(await names(), ['a x', 'B2 x', 'b3 film', 'b10 x', 'c x']);
    const l = await s.api('GET', '/api/files?root=musics&path=mix'); assert.deepEqual(l.entries.filter((e) => e.type !== 'dir' && !e.dir).map((e) => e.name.replace(/\.\w+$/, '')), await names(), 'the same order in the browser\'s list'); eq(l.sort, 'name');
    let w = 1.7e9; for (const n of ['c x.wav', 'a x.wav', 'b3 film.mp4', 'b10 x.wav', 'B2 x.wav']) await touch('musics/mix/' + n, w -= 100);
    r = await play('mix/B2 x.wav', 'newest'); assert.deepEqual(await names(), ['c x', 'a x', 'b3 film', 'b10 x', 'B2 x']); eq(r.music.title, 'B2 x');
    await conf('sort_order=1\n'); await play('mix/c x.wav'); eq((await names())[0], 'c x', 'without a word: the handheld\'s order'); eq((await s.api('GET', '/api/files?root=musics&path=mix')).sort, 'newest'); await conf('');
  }],
  ['the same song again: shown, not started over', async () => {
    await play('mix/a x.wav', 'name'); await cmd('seek_to', 9000); const g = (await R.st()).gen, r = await play('mix/a x.wav', 'name'); eq(r.same, true); near(r.music.posms, 9000, 700, 'place'); eq((await R.st()).gen, g); eq((await play('sub/none.wav')).status, 404); eq((await play('x.txt', 'name', 'roms')).error, 'not_media');
  }],
  ['both browsers and the handheld press keys at once: all see the same in the end', async () => {
    await play('mix/a x.wav', 'name'); await sleep(1100);
    const all = []; for (let i = 0; i < 12; i++) { all.push(cmd(['next', 'previous', 'pause', 'play'][i % 4], undefined, i % 2 ? s : t)); all.push(R.m(['PLAY', 'NEXT', 'SHUFFLE', 'PAUSE', 'SEEK 3', 'REPEAT'][i % 6])); await sleep(i % 3 * 7); }
    await Promise.all(all); await sleep(400); const x = await R.st();
    for (const m of [L.music, M.music]) { eq(m.idx, x.idx, 'song'); eq(m.playing, !!x.playing, 'playing'); eq(m.shuffle, !!x.shuf, 'shuffle'); eq(m.repeat, x.rep, 'repeat'); near(m.posms, x.posms, 900, 'place'); }
    assert.deepEqual([L.music.rev, L.music.boot], [M.music.rev, M.music.boot]); if (x.shuf) await cmd('shuffle', 0); await cmd('repeat', 0);
  }],
  ['up next: play next, add, move, remove, by both and the handheld', async () => {
    const lib = (await s.api('GET', '/api/music/library')).tracks, id = (n) => lib.find((x) => x.title === n).idx; await sleep(1100);
    await s.api('POST', '/api/music/play', { list: [id('one')] }).then((r) => (r.status === 200 ? 0 : s.api('POST', '/api/music/play', { lib: id('one') })));
    const q = (o, by = s) => by.api('POST', '/api/music/queue', o); let r = await q({ op: 'next', songs: [id('two'), id('c x')] }); eq(r.status, 200, r.error); const st = await R.st(), n = await names(), i = st.idx; assert.deepEqual(n.slice(i, i + 3), ['one', 'two', 'c x']);
    r = await q({ op: 'move', from: i + 2, to: i + 1 }, t); eq(r.status, 200, r.error); assert.deepEqual((await names()).slice(i, i + 3), ['one', 'c x', 'two']); r = await q({ op: 'rm', from: i + 1 }); eq((await names())[i + 1], 'two'); await until('both hear of it', () => L.music.gen === M.music.gen && L.music.gen === r.music.gen);
    r = await q({ op: 'add', songs: [id('c x')] }); eq((await names())[i + 2], 'c x', 'behind the chosen ones, before the random ones'); eq((await q({ op: 'rm', from: 9999 })).status >= 400, true); eq((await q({ op: 'nonsense' })).status, 400); eq((await R.st()).playing, 1, 'plays on through all of it');
    const w = await s.api('GET', '/api/music/where?idx=' + id('one')); eq([w.root, w.path].join(), 'card,musics/one.wav');
  }],
  ['the sound is sent to another open browser; a closed one is refused', async () => {
    assert.deepEqual(L.news.pages.map((p) => p.id).sort(), [A, B]); let r = await s.api('POST', '/api/music/output', { id: B, to: 'browser' }); eq(r.status, 200, r.error); eq(r.music.out_id, B); eq(r.music.out_name, 'firefox on linux'); await until('it hears of it', () => M.music.out_id === B);
    eq((await t.api('POST', '/api/music/report', { id: B, seq: r.music.oseq, pos: 3, len: 20, state: 'playing' })).status, 200);
    r = await t.api('POST', '/api/sessions/' + t.sid, { label: '  Kitchen\n laptop ' }); eq(r.label, 'Kitchen laptop'); await until('the name', () => L.music.out_name === 'Kitchen laptop' && L.news.pages.some((p) => p.label === 'Kitchen laptop')); eq(L.music.playing, true, 'renaming stops nothing');
    eq((await s.api('POST', '/api/sessions/' + t.sid, { label: 'x' })).status, 400, 'only its own name');
    M.close(); await until('its page is gone', () => L.news.pages.length === 1); await s.api('POST', '/api/music/output', { id: A, to: 'handheld' }); M = listen(R, t, B); await until('back', () => L.news.pages.length === 2);
    const o = await s.api('GET', '/api/sessions'); eq(o.sessions.filter((x) => x.open).length, 2);
  }],
  ['places in films and books: kept, newest wins, not while incognito', async () => {
    const put = (o) => s.api('POST', '/api/place', o), vid = async () => (await s.api('GET', '/api/videos')).videos.find((v) => v.name === 'é film.mp4' || v.path === 'é film.mp4');
    const n = L.news_n; let r = await put({ root: 'videos', path: 'é film.mp4', kind: 'video', a: 61.5, b: 300 }); eq(r.saved, true, r.error); const v = await vid(); eq(v.at, 61.5); eq(v.prog, 205); eq(v.from, 'browser'); await until('others hear of it', () => L.news_n > n, 3500);
    await put({ root: 'books', path: 'A book.txt', kind: 'book', a: 4, b: 350 }); const b = (await s.api('GET', '/api/books')).books[0]; eq(b.chapter, 4); eq(b.from, 'browser');
    await R.py('import sys\nopen(sys.argv[1],"w").write("pid\\t%s\\nincognito\\t1\\n" % sys.argv[2])\nprint(0)', R.dir + '/ui.state', await R.procs.w.started); eq((await put({ root: 'videos', path: 'é film.mp4', kind: 'video', a: 99, b: 300 })).saved, false); eq((await vid()).at, 61.5); await until('incognito is told', () => L.news.incognito === true, 3500);
    await R.run(['rm', R.dir + '/ui.state']); eq((await put({ root: 'videos', path: '../x', kind: 'video', a: 1, b: 2 })).status >= 400, true);
  }],
  ['move, copy: at once on one card, else a job with progress; nothing half done', async () => {
    await sleep(1100); const go = (what, root, paths, dest_root, dest_dir) => s.api('POST', '/api/' + what, { root, paths, dest_root, dest_dir }), has = async (p) => !(await R.run(['test', '-e', R.card + '/' + p])); const f = L.news.files;
    let r = await go('move', 'musics', ['mix/sub'], 'roms', ''); eq(r.status, 200, r.error); eq(r.moved, 1); eq(r.job, null); assert.ok(await has('roms/sub/z.wav')); assert.ok(!(await has('musics/mix/sub'))); await until('told', () => L.news.files > f);
    r = await go('copy', 'card', ['roms/sub', 'musics/one.wav'], 'videos', ''); eq(r.status, 200, r.error); assert.ok(r.job); await until('done', async () => (await has('videos/one.wav')) && (await has('videos/sub/z.wav')) && L.news.jobs.length === 0); assert.ok(await has('roms/sub/z.wav'));
    eq((await go('copy', 'musics', ['one.wav'], 'videos', '')).status, 409, 'taken'); eq((await go('move', 'roms', ['sub'], 'roms', 'sub')).status >= 400, true, 'into itself');
    const left = await R.py('import os,sys,json\nprint(json.dumps([n for d,_,f in os.walk(sys.argv[1]) for n in f if "pocket-part" in n]))', R.card); assert.deepEqual(left, []);
  }],
  ['the handheld restarts: pages come back to the same player', async () => {
    await play('mix/a x.wav', 'name'); await sleep(300); const boot = L.music.boot; await R.stop('w', 'SIGKILL'); await R.stop('m', 'SIGKILL'); await until('streams end', () => !L.open && !M.open); await R.startMusic(); await R.startWeb();
    L = listen(R, s, A); M = listen(R, t, C); await until('events again', () => L.music && M.music && L.news && L.news.pages.length === 2); assert.notEqual(L.music.boot, boot); eq(L.music.playing, false, 'nothing starts by itself');
    const r = await play('mix/c x.wav', 'name'); eq(r.music.playing, true); await until('both', () => L.music.playing && M.music.playing && M.music.title === 'c x');
  }],
]);
