// The handheld's screen is off and a page is only open: webd asks and says far
// less, the page still counts as connected, commands and the wake-up come at once.
import assert from 'node:assert/strict';
import { startRig, suite, listen, sleep, until } from './rig.mjs';

const eq = assert.equal;
const R = await startRig('dark', +process.env.PORT || 18103, { 'musics/a one.wav': 60, 'musics/b two.wav': 60 });
const s = await R.login(), L = listen(R, s, 'aaaaaaaaaaaaaaaaaaaa'), pid = await R.procs.w.started;
await until('events', () => L.device && L.music);
// How often webd's threads woke up in this time, a second.
const wakes = async (ms) => {
  const n = () => R.py('import glob,re,sys,json\nprint(json.dumps(sum(int(re.search(r"\\nvoluntary_ctxt_switches:\\s+(\\d+)", open(f).read()).group(1)) for f in glob.glob("/proc/"+sys.argv[1]+"/task/*/status"))))', pid);
  const a = await n(), t = Date.now(); await sleep(ms); return (await n() - a) / (Date.now() - t) * 1000;
};
const said = () => (L.device_n || 0) + (L.ping_n || 0);
let lit = 0;

await suite('dark', R, [
  ['screen on: as before', async () => { lit = await wakes(6000); }],
  ['screen off, asked for something just now: still quick', async () => {
    await s.api('POST', '/api/music/play', { lib: 0 }); eq(await R.w('DEVICE screen_off'), 'OK\n'); await until('said', () => L.power.device === 'screen_off', 500);
    await R.m('NEXT'); await until('next song', () => L.music.idx === 1, 800);
  }],
  ['nobody uses it: a lot less, never 30 s of silence', async () => {
    await sleep(33000); const n = said(), t0 = Date.now(), w = await wakes(10000); assert.ok(w < lit / 2, `${w} against ${lit}`);
    await until('a sign of life', () => said() > n, 14000); return `${lit.toFixed(1)} wake-ups a second with the screen on, ${w.toFixed(1)} with it off (sign of life after ${Date.now() - t0} ms)`;
  }],
  ['a button on the handheld is seen within 2 s', async () => { await R.m('PAUSE'); await until('paused', () => L.music.playing === false, 2600); }],
  ['the screen goes on: at once', async () => {
    await R.m('PLAY'); const n = said(); await R.w('DEVICE awake'); await until('awake, playing', () => L.power.device === 'awake' && L.music.playing, 500); await until('device', () => said() > n, 2600); eq(L.open, true);
  }],
]);
