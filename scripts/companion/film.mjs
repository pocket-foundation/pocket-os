// Films with other sound tracks and subtitles: the repacked stream itself. Its
// times, seeking, holding back, and that ffmpeg is gone afterwards. Self-made films.
import assert from 'node:assert/strict';
import http from 'node:http';
import { startRig, suite, sleep, until } from './rig.mjs';

if (process.env.FILMS !== '1') { console.log('film: skipped, there are no test films'); process.exit(0); }
const eq = assert.equal, near = (a, b, d, what) => assert.ok(Math.abs(a - b) <= d, `${what}: ${a}, expected ${b} ± ${d}`);
const R = await startRig('film', +process.env.PORT || 18098, { 'musics/a.wav': 5 });
await R.run(['sh', '-c', `mkdir -p "${R.card}/videos" && cp "${process.env.WORK}"/films/* "${R.card}/videos/" && rm -f "${R.card}"/videos/[ab].srt`]);
const s = await R.login(), P1 = 'aaaaaaaaaaaaaaaaaaaa', P2 = 'bbbbbbbbbbbbbbbbbbbb';
const info = (f) => s.api('GET', '/api/film?root=videos&path=' + encodeURIComponent(f));
// webd's children: how many, and [name, nice, most memory in KB]
const kids = () => R.py(`
import os, sys, json
r = []
for p in os.listdir("/proc"):
    if p.isdigit():
        try:
            f = open("/proc/%s/stat" % p).read().rsplit(")", 1)[1].split()
            if f[1] == sys.argv[1] and f[0] != "Z": r.append([int(p), int(f[16]), int([l for l in open("/proc/%s/status" % p) if l.startswith("VmHWM")][0].split()[1])])
        except (OSError, IndexError): pass
print(json.dumps(r))`, R.webpid);
R.webpid = await R.procs.w.started;
const gone = (what, ms = 4000) => until('ffmpeg gone: ' + what, async () => (await kids()).length === 0, ms);

function boxes(b, from = 0, to = b.length) { const r = []; while (from + 8 <= to) { const n = b.readUInt32BE(from); if (n < 8 || from + n > to) break; r.push([b.toString('latin1', from + 4, from + 8), from + 8, from + n]); from += n; } return r; }
const find = (b, path, from = 0, to = b.length) => { const [h, ...t] = path; return boxes(b, from, to).filter((x) => x[0] === h).flatMap((x) => (t.length ? find(b, t, x[1], x[2]) : [x])); };
// When each track of the stream starts, by the times inside the fragments.
function starts(b) {
  const scale = {}, first = {};
  for (const [, f, t] of find(b, ['moov', 'trak'])) { const id = b.readUInt32BE(find(b, ['tkhd'], f, t)[0][1] + 12), h = find(b, ['mdia', 'hdlr'], f, t)[0][1]; scale[id] = [b.toString('latin1', h + 8, h + 12), b.readUInt32BE(find(b, ['mdia', 'mdhd'], f, t)[0][1] + 12)]; }
  for (const [, f, t] of find(b, ['moof', 'traf'])) { const id = b.readUInt32BE(find(b, ['tfhd'], f, t)[0][1] + 4), d = find(b, ['tfdt'], f, t)[0][1], v = b[d] ? Number(b.readBigUInt64BE(d + 4)) : b.readUInt32BE(d + 4), [k, n] = scale[id]; if (!(k in first)) first[k] = v / n; first[k + '_last'] = v / n; }
  return first;
}
function play(q, page = P1) { // read() = all of it; hold()/go() like a browser with a full buffer
  const S = { mp4: [], vtt: '', end: null, status: 0, bytes: 0 };
  S.head = new Promise((ok, no) => {
    S.q = http.request(R.url + '/api/film/data?' + new URLSearchParams({ root: 'videos', page, ...q }), { headers: { cookie: s.cookie } }, (r) => {
      S.r = r; S.status = r.statusCode; let buf = Buffer.alloc(0), raw = '';
      r.on('data', (d) => {
        S.bytes += d.length; if (S.status !== 200) { raw += d; return; }
        buf = Buffer.concat([buf, d]);
        while (buf.length >= 5) { const n = buf.readUInt32BE(1); if (buf.length < 5 + n) break; const b = buf.subarray(5, 5 + n); if (buf[0] === 0) S.mp4.push(Buffer.from(b)); else if (buf[0] === 1) S.vtt += b; else S.end = JSON.parse(b).end; buf = buf.subarray(5 + n); }
      });
      S.done = new Promise((k) => { r.on('close', () => { if (raw) S.error = JSON.parse(raw).error; k(S); }); }); r.on('error', () => {}); ok(S);
    });
    S.q.on('error', no); S.q.end();
  });
  S.all = async () => { await S.head; await S.done; S.data = Buffer.concat(S.mp4); return S; };
  S.stop = () => S.q.destroy();
  return S;
}
const before = await R.py('import os,sys,json\nprint(json.dumps(sorted((n, os.stat(os.path.join(d,n)).st_mtime_ns, os.stat(os.path.join(d,n)).st_size) for d,_,f in os.walk(sys.argv[1]) for n in f)))', R.card + '/videos');

await suite('film', R, [
  ['the tracks of a film, and files beside it', async () => {
    const v = await info('two.mkv'); eq(v.status, 200, v.error); eq(v.video, 'h264'); near(v.duration, 90, 0.2, 'length');
    eq(v.audio.map((a) => [a.id, a.lang, a.codec, a.channels, a.title, a.default].join()).join(' '), '1,eng,aac,1,,true 2,jpn,ac3,6,Commentary,false');
    eq(v.subs.map((a) => [a.id, a.lang, a.kind, a.default, a.external].join()).join(' '), 's1,eng,text,true,false s2,ger,text,false,false');
    const f = await info('Fílm é 二.mp4'); eq(f.status, 200); eq(f.audio.length, 1); eq(f.subs.map((x) => [x.id, x.lang, x.external].join()).join(), 'f:Fílm é 二.de.srt,de,true');
    const c = await s.api('GET', '/api/film/sub?root=videos&path=' + encodeURIComponent('Fílm é 二.mp4') + '&name=' + encodeURIComponent('Fílm é 二.de.srt')); assert.deepEqual(c.cues, [[1, 10, 'beside ü']]);
  }],
  ['broken and hostile files, other files: said, nothing hangs', async () => {
    for (const f of ['noise.mkv', 'list.mkv']) eq((await info(f)).error, 'unreadable', f);
    eq((await s.api('GET', '/api/film?root=musics&path=a.wav')).error, 'not_a_video'); eq((await info('../../secret.mkv')).status >= 400, true);
    eq((await s.api('GET', '/api/film/sub?root=videos&path=two.mkv&name=' + encodeURIComponent('Fílm é 二.de.srt'))).status, 404);
    const S = await play({ path: 'cut.mkv', audio: 2, can: 'aac,flac' }).all(); assert.ok(['done', 'failed'].includes(S.end), S.end); assert.ok(S.data.length > 1000); await gone('after a cut file');
  }],
  ['the other sound from 0:37 with subtitles: all in step, by the film\'s clock', async () => {
    const t0 = Date.now(), S = await play({ path: 'two.mkv', at: 37, audio: 2, sub: 's2', can: 'aac,flac' }).all(); eq(S.end, 'done'); const t = starts(S.data);
    near(t.vide, 35, 0.1, 'picture starts at the key frame before'); near(t.soun, t.vide, 0.12, 'sound with it'); near(t.vide_last, 85, 0.2, 'to the end'); assert.ok(S.data.includes('fLaC'));
    assert.match(S.vtt, /00:41\.0\d\d --> 00:44\.0\d\d\nDE vierzig/); assert.ok(!S.vtt.includes('zwei')); return `55 s of film in ${Date.now() - t0} ms`;
  }],
  ['sound is copied where the browser can, else made AAC', async () => {
    let S = await play({ path: 'two.mkv', at: 81, audio: 1, can: 'aac,flac' }).all(); eq(S.end, 'done'); assert.ok(S.data.includes('mp4a') && !S.data.includes('fLaC')); near(starts(S.data).soun, 80, 0.15, 'start'); eq(S.vtt, '');
    S = await play({ path: 'two.mkv', at: 81, audio: 2, can: 'aac' }).all(); eq(S.end, 'done'); assert.ok(S.data.includes('mp4a')); near(starts(S.data).soun, 80, 0.15, 'start');
    S = await play({ path: 'two.mkv', at: 81, audio: 2, can: 'ac3,aac' }).all(); assert.ok(S.data.includes('ac-3')); await gone('all read');
  }],
  ['a browser with a full buffer holds it back; closed: gone at once', async () => {
    const S = play({ path: 'two.mkv', at: 0, audio: 2, sub: 's1', can: 'flac' }); await S.head; await until('some of it', () => S.bytes > 3e5); S.r.pause(); await sleep(1500);
    const k = await kids(); eq(k.length, 1, 'still there'); eq(k[0][1], 10, 'low priority'); S.r.resume(); await until('goes on', () => S.bytes > 2e6); S.r.pause(); S.stop(); const t = Date.now(); await gone('closed', 2500); return `gone after ${Date.now() - t} ms, ${(k[0][2] / 1024).toFixed(0)} MB`;
  }],
  ['a jump replaces the page\'s own; another page has to wait', async () => {
    const S = play({ path: 'two.mkv', audio: 2, can: 'flac' }); await S.head; await until('some', () => S.bytes > 3e5); S.r.pause();
    const o = play({ path: 'two.mkv', audio: 2, can: 'flac' }, P2); await o.head; eq(o.status, 409); await o.done; eq(o.error, 'film_busy');
    const t0 = Date.now(), N = play({ path: 'two.mkv', at: 71, audio: 2, can: 'flac' }); await N.head; const waited = Date.now() - t0; assert.ok(waited < 2500, 'the old one, which nobody reads, holds the jump up: ' + waited + ' ms'); const T = await N.all(); eq(T.end, 'done'); near(starts(T.data).vide, 70, 0.1, 'start'); S.r.resume(); await S.done; assert.ok(['replaced', null].includes(S.end)); await gone('both');
    const u = await play({ path: 'two.mkv', at: 81, audio: 2, can: 'flac' }, P2).all(); eq(u.end, 'done');
  }],
  ['a tab that leaves while it waits for its turn does not block the others', async () => {
    const S = play({ path: 'two.mkv', audio: 2, can: 'flac' }); await S.head; await until('some', () => S.bytes > 3e5); S.r.pause();
    const w = play({ path: 'two.mkv', at: 71, audio: 2, can: 'flac' }); w.q.on('error', () => {}); await sleep(400); w.stop(); await sleep(200); S.stop(); await gone('both', 7000);
    const u = await play({ path: 'two.mkv', at: 81, audio: 2, can: 'flac' }, P2).all(); eq(u.error, undefined); eq(u.end, 'done');
  }],
  ['a game starts on the handheld: stops, and none starts meanwhile', async () => {
    const S = play({ path: 'two.mkv', audio: 2, can: 'flac' }); await S.head; await until('some', () => S.bytes > 3e5); S.r.pause();
    await R.py('import sys\nopen(sys.argv[1],"w").write("pid\\t%s\\nincognito\\t0\\ngame\\t1\\tgba\\tA.gba\\n" % sys.argv[2])\nprint(0)', R.dir + '/ui.state', R.webpid); await gone('a game', 3500);
    const o = play({ path: 'two.mkv', audio: 2, can: 'flac' }); await o.head; await o.done; eq(o.error, 'game_running'); S.stop(); await R.run(['rm', R.dir + '/ui.state']);
  }],
  ['webd is killed: ffmpeg goes with it', async () => {
    const S = play({ path: 'two.mkv', audio: 2, can: 'flac' }); await S.head; await until('some', () => S.bytes > 3e5); S.r.pause(); const pid = (await kids())[0][0];
    await R.stop('w', 'SIGKILL'); await until('gone', async () => (await R.py('import os,sys\nprint(int(os.path.exists("/proc/%s" % sys.argv[1]) and " Z " not in open("/proc/%s/stat" % sys.argv[1]).read()))', pid)) === 0, 2000); await R.startWeb(); R.webpid = await R.procs.w.started;
  }],
  ['the card is as it was', async () => {
    assert.deepEqual(await R.py('import os,sys,json\nprint(json.dumps(sorted((n, os.stat(os.path.join(d,n)).st_mtime_ns, os.stat(os.path.join(d,n)).st_size) for d,_,f in os.walk(sys.argv[1]) for n in f)))', R.card + '/videos'), before);
  }],
]);
