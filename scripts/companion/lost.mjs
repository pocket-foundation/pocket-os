// The browser goes away and comes back, and the daemons are restarted: what the
// handheld does, and that nothing starts to play aloud by itself.
import assert from 'node:assert/strict';
import { startRig, suite, listen, sleep, until } from './rig.mjs';

const eq = assert.equal, near = (a, b, d, what) => assert.ok(Math.abs(a - b) <= d, `${what}: ${a}, expected ${b} ± ${d}`);
const R = await startRig('lost', +process.env.PORT || 18092, { 'musics/a one.wav': 60, 'musics/b two.wav': 60, 'musics/c three.wav': 60 }, '2,4'); // silence limits: 2 s playing, 4 s paused
const s = await R.login(), A = 'aaaaaaaaaaaaaaaaaaaa', B = 'bbbbbbbbbbbbbbbbbbbb';
const cmd = async (cmd, value) => (await s.api('POST', '/api/music/cmd', { cmd, value })).music;
const out = async (id, to) => { const r = await s.api('POST', '/api/music/output', { id, to }); return r.music || r; };
const rep = (id, seq, pos, state) => s.api('POST', '/api/music/report', { id, seq, pos, len: 60, state });
const start = async (pos = 10) => { await out(A, 'handheld'); await s.api('POST', '/api/music/play', { lib: 0 }); await cmd('seek_to', pos * 1000); const m = await out(A, 'browser'); await rep(A, m.oseq, pos, 'playing'); await until('armed', async () => (await R.st()).next === 1); return R.st(); };

await suite('lost', R, [
  ['silent while playing: the handheld takes over, paused, at the last place', async () => {
    const m = await start(), t = Date.now(); await until('given up', async () => !(await R.st()).out, 5000); const d = Date.now() - t, x = await R.st();
    near(d, 2100, 500, 'after'); eq(x.playing, 0); near(x.posms, 10000, 60, 'place'); eq(x.olost, m.olost + 1); await sleep(700); eq((await R.st()).posms, x.posms, 'silent'); return d + ' ms with a limit of 2 s (12 s for real)';
  }],
  ['it answers again: goes on as before', async () => {
    let m = await start(20); await until('given up', async () => !(await R.st()).out, 5000);
    const r = await rep(A, m.oseq, 24, 'playing'); eq(r.gone, undefined); eq(r.music.out, true); eq(r.music.playing, true); eq(r.music.oseq, m.oseq); near(r.music.posms, 24000, 60, 'place'); eq(r.music.next, 1);
  }],
  ['it went on to the next song meanwhile: followed', async () => {
    let m = await start(30); await until('given up', async () => !(await R.st()).out, 5000);
    const r = await rep(A, m.oseq, 60, 'ended'); eq(r.music.out, true); eq(r.music.idx, 1); eq(r.music.playing, true); eq(r.music.oseq, m.oseq + 1);
  }],
  ['somebody used the handheld meanwhile: it stays there', async () => {
    let m = await start(20); await until('given up', async () => !(await R.st()).out, 5000); await R.m('PLAY'); await R.m('PAUSE');
    const r = await rep(A, m.oseq, 24, 'playing'); eq(r.gone, true); eq(r.music.out, false); eq(r.music.playing, false);
  }],
  ['silent while paused: back without a word; comes back paused', async () => {
    let m = await start(15); m = await cmd('pause'); await rep(A, m.oseq, 15, 'paused'); const lost = (await R.st()).olost; await sleep(2600); eq((await R.st()).out, 1, 'still there');
    await until('given up', async () => !(await R.st()).out, 5000); const x = await R.st(); eq(x.olost, lost); near(x.posms, 15000, 60, 'place');
    const r = await rep(A, m.oseq, 15, 'paused'); eq(r.music.out, true); eq(r.music.playing, false);
  }],
  ['the page is closed: at once; a reload takes over again', async () => {
    let m = await start(22); await out(A, 'gone'); let x = await R.st(); eq(x.out, 0); eq(x.playing, 0); near(x.posms, 22000, 100, 'place');
    await out(B, 'gone'); const r = await rep(A, 0, 0, 'waiting'); eq(r.music.out, true); eq(r.music.playing, true); near(r.music.posms, 22000, 100, 'place'); assert.ok(r.music.file);
  }],
  ['webd restarts: music goes on, the browser is still paired', async () => {
    let m = await start(12); const f = (await s.api('GET', '/api/music/status')).file; await R.stop('w', 'SIGTERM'); eq((await R.st()).out, 1); await R.startWeb();
    const r = await rep(A, m.oseq, 14, 'playing'); eq(r.gone, undefined); eq(r.music.playing, true); eq(r.music.out_id, A); assert.ok(r.music.file && r.music.file !== f); eq(r.music.rev < 5, true);
  }],
  ['webd killed hard: the same', async () => {
    let m = await start(12); await R.stop('w', 'SIGKILL'); await R.startWeb(); const r = await rep(A, m.oseq, 14, 'playing'); eq(r.music.playing, true);
  }],
  ['musicd restarts: the browser is told to stop, nothing plays, a new start works', async () => {
    let m = await start(12); const L = listen(R, s); await until('events', () => L.music); await R.stop('m', 'SIGKILL'); eq((await rep(A, m.oseq, 13, 'playing')).status, 503); await until('said', () => L.music.available === false);
    await R.startMusic(); const r = await rep(A, m.oseq, 14, 'playing'); eq(r.gone, true); eq(r.music.playing, false); assert.ok(r.music.oseq !== m.oseq); await until('back', () => L.music.available === true); L.close();
    m = await start(5); eq(m.out, 1); eq(m.playing, 1);
  }],
  ['the handheld goes to sleep: paused first, then said', async () => {
    const L = listen(R, s); await start(9); await until('events', () => L.music && L.music.playing && L.power); eq(await R.w('SLEEPING user'), 'OK\n'); eq((await R.st()).playing, 0); eq((await R.st()).out, 1);
    await until('said', () => L.power.device === 'sleeping' && !L.music.playing, 300); await R.w('DEVICE awake'); await until('awake', () => L.power.device === 'awake'); L.close();
  }],
  ['the companion is turned off: back to the handheld at once', async () => {
    const L = listen(R, s); await start(9); await until('events', () => L.music); await R.w('DISABLE'); const x = await R.st(); eq(x.out, 0); eq(x.playing, 0); await until('stream ends', () => !L.open, 4000);
  }],
  ['nobody looks: webd asks musicd nothing', async () => {
    await sleep(800); const n = async () => { const p = R.ag.program(['sh', '-c', `awk '{s+=$2} END {exit s%251}' /dev/null; grep -h ctxt_switches /proc/$1/status | awk '{s+=$2} END {print s}' > ${R.dir}/n`, 'x', String(await R.procs.w.started)], {}, '/dev/null'); await p.ended; let v = ''; const q = R.ag.program(['sh', '-c', `exit $(($(cat ${R.dir}/n) % 251))`], {}, '/dev/null'); v = await q.ended; return v; };
    const a = await n(); await sleep(3000); const b = await n(); const d = (b - a + 251) % 251; assert.ok(d <= 4, d + ' wake-ups'); return d + ' wake-ups in 3 s';
  }],
]);
