// The games API of pocket-webd over real requests: numbers, lists, covers, and
// marks set by a browser while the "handheld" changes the same files.
import assert from 'node:assert/strict';
import { startRig, suite, sleep } from './rig.mjs';

const eq = assert.equal;
const R = await startRig('games', +process.env.PORT || 18095, { 'musics/a.wav': 1 });
const py = async (code, ...a) => { const n = await R.run(['python3', '-c', code, R.card + '/.pocketos', ...a]); if (n) throw new Error('python: ' + n); };
// 300 games over two years, a picture, a picture outside the allowed folders, a game that is gone
await py(`
import sys, os, time, datetime
d = sys.argv[1]; card = os.path.dirname(d); now = int(time.time())
os.makedirs(card + "/roms/gba/media/covers"); os.makedirs(card + "/roms/downloaded_media/gba/covers")
png = b"\\x89PNG\\r\\n\\x1a\\n" + b"0" * 40
open(card + "/roms/downloaded_media/gba/covers/Game 001.png", "wb").write(png + b"A")
open(card + "/roms/gba/media/covers/Game 001.png", "wb").write(png + b"B")
open(card + "/roms/gba/media/covers/Game 002.jpg", "wb").write(png)
open(os.path.dirname(card) + "/secret.png", "wb").write(png); open(d + "/hidden.png", "wb").write(png)
img = {3: os.path.dirname(card) + "/secret.png", 4: d + "/hidden.png", 5: d + "/webd.state"}
with open(d + "/games.tsv", "w") as f:
    f.write("v\\t1\\t0\\nr\\t0\\t%s/roms\\ns\\tgba\\tGBA\\tGame Boy Advance\\n" % card)
    for i in range(300): f.write("g\\tgba\\tGame %03d.gba\\t0\\tgba\\tGame %03d\\tpuzzle\\t2003\\tTest\\t1\\t0\\t%s\\n" % (i, i, img.get(i, "")))
with open(d + "/playtime.tsv", "w") as f:
    for i in range(300): f.write("gba\\tGame %03d.gba\\t%d\\t3\\t%d\\t%d\\n" % (i, 60000 - i, now - 9000000, now - i * 3600))
    f.write("nes\\tLost (EU).nes\\t90000\\t3\\t%d\\t%d\\n" % (now - 9000000, now - 8000000))
today = datetime.datetime.utcfromtimestamp(now).date()
with open(d + "/playdays.tsv", "w") as f:
    f.write("tz\\tUTC0\\nsince\\t%s\\n" % (today - datetime.timedelta(699)).strftime("%Y%m%d"))
    for i in range(300): f.write("g\\t%d\\tgba\\tGame %03d.gba\\n" % (i, i))
    for k in range(699, -1, -1): f.write("d\\t%s\\t%s\\n" % ((today - datetime.timedelta(k)).strftime("%Y%m%d"), " ".join("%d:60" % ((k * 7 + g) % 300) for g in range(27))))
`);
const s = await R.login(), get = (p) => s.api('GET', '/api/games' + p);
const byTitle = async (t) => (await get('?sort=title&limit=500')).games.find((g) => g.title === t);

await suite('games', R, [
  ['sums and days', async () => {
    const t0 = performance.now(), a = await get('/summary?days=700'), ms = performance.now() - t0; eq(a.status, 200);
    eq(a.today, 27 * 60); eq(a.week, 7 * 27 * 60); eq(a.span, 7); eq(a.days.length, 700); eq(a.days[0].day, a.first_day); eq(a.days[699].day, a.today_is); eq(a.games, 301); eq(a.library, true); eq(a.systems[0].games, 300);
    const t1 = performance.now(); await get('/summary'); return `300 games, two years: first ${ms.toFixed(0)} ms, then ${(performance.now() - t1).toFixed(0)} ms (debug build)`;
  }],
  ['lists: most played, last played, search, pages', async () => {
    const m = await get('?sort=played&limit=2'); eq(m.total, 301); eq(m.games.length, 2); eq(m.games[0].title, 'Lost'); eq(m.games[0].gone, true); eq(m.games[1].title, 'Game 000');
    eq((await get('?sort=last&limit=1')).games[0].title, 'Game 000'); eq((await get('?q=game 12&limit=50')).total, 10); eq((await get('?offset=300')).games.length, 1); eq((await get('?system=nes')).total, 1); eq((await get('?sort=stars')).status, 400);
  }],
  ['covers: the handheld\'s order, never outside the shared folders', async () => {
    const c = async (t) => { const r = await s.api('GET', `/api/games/${(await byTitle(t)).id}/cover`); return r; };
    const a = await c('Game 001'); eq(a.status, 200); eq(a.raw.at(-1), 65, 'the first folder wins'); eq((await c('Game 002')).status, 200);
    for (const t of ['Game 003', 'Game 004', 'Game 005', 'Game 006']) eq((await c(t)).status, 404, t);
  }],
  ['finished and favourite: set, seen, undone; time stays', async () => {
    await sleep(1100); const g = await byTitle('Game 007'); let r = await s.api('POST', '/api/games/' + g.id, { finished: true, favorite: true }); eq(r.status, 200); eq(r.game.finished.secs, g.secs); assert.ok(r.game.finished.day); eq(r.game.favorite, true);
    eq((await get('?sort=finished')).games[0].id, g.id); eq((await get('?favorite=1')).total, 1);
    r = await s.api('POST', '/api/games/' + g.id, { finished: false }); eq(r.game.finished, null); eq(r.game.favorite, true); eq(r.game.secs, g.secs);
  }],
  ['the handheld and a browser at the same moment: every mark is there', async () => {
    await sleep(1100); const all = (await get('?sort=title&limit=500')).games.slice(20, 45);
    const other = py(`
import sys, os, fcntl, time
d = sys.argv[1]
for i in range(60):
    with open(d + "/marks.lock", "a") as l:
        fcntl.flock(l, fcntl.LOCK_EX); p = d + "/finished.tsv"
        old = open(p).read() if os.path.exists(p) else ""
        time.sleep(.004); open(p + ".tmp", "w").write(old + "nes\\tH%d.nes\\t1\\t2\\n" % i); os.replace(p + ".tmp", p)
`);
    for (const r of await Promise.all(all.map((g) => s.api('POST', '/api/games/' + g.id, { finished: true })))) eq(r.status, 200);
    await other; eq((await get('/summary')).finished, 85);
  }],
  ['play time written by the handheld shows up at once', async () => {
    await sleep(1100); await py('import sys; open(sys.argv[1] + "/playtime.tsv", "a").write("nes\\tNew.nes\\t999999\\t1\\t5\\t5\\n")'); eq((await get('?limit=1')).games[0].title, 'New');
  }],
  ['refused: unknown game, no token, not paired; nothing of it is written', async () => {
    const g = await byTitle('Game 010'), k = s.csrf; eq((await s.api('POST', '/api/games/0123456789abcdef', { finished: true })).status, 404);
    s.csrf = ''; eq((await s.api('POST', '/api/games/' + g.id, { finished: true })).status, 403); s.csrf = k; const c = s.cookie; s.cookie = ''; eq((await get('/summary')).status, 401); eq((await get(`/${g.id}/cover`)).status, 401); s.cookie = c;
    eq((await get('/' + g.id)).finished, null);
  }],
  ['nothing on the card yet', async () => {
    await py('import sys, os\nfor f in ("games", "playtime", "playdays", "favorites", "finished"):\n  p = "%s/%s.tsv" % (sys.argv[1], f)\n  if os.path.exists(p): os.unlink(p)'); const a = await get('/summary'); eq(a.status, 200); eq(a.library, false); eq(a.total, 0); eq(a.first_day, null); eq(a.span, 0); eq((await get('')).total, 0);
  }],
]);
