// The rig behind scripts/test-companion.sh: starts a real pocket-musicd and
// pocket-webd with self-made sound files in a scratch folder, on private sockets
// and a private port, and reaches them through agent.py (in the build container
// on a Mac, directly on Linux). close() stops everything it started.
import { spawn } from 'node:child_process';
import http from 'node:http';
import net from 'node:net';

const { RUNNER, WORK, REPO_IN, LOADER = '', FFMPEG_IN = 'ffmpeg' } = process.env; // set by test-companion.sh
export const sleep = (ms) => new Promise((ok) => setTimeout(ok, ms));
export async function until(what, fn, ms = 5000, step = 40) {
  const t0 = Date.now(); let v;
  for (;;) {
    v = await fn();
    if (v) return v;
    if (Date.now() - t0 > ms) throw new Error('waited ' + ms + ' ms for: ' + what);
    await sleep(step);
  }
}

class Agent {
  constructor() {
    const cmd = [...JSON.parse(RUNNER), 'python3', REPO_IN + '/scripts/companion/agent.py'];
    this.p = spawn(cmd[0], cmd.slice(1), { stdio: ['pipe', 'pipe', 'inherit'] });
    this.on = new Map(); this.n = 0; let buf = Buffer.alloc(0);
    this.gone = new Promise((ok) => this.p.once('exit', ok));
    this.p.stdout.on('data', (d) => {
      buf = buf.length ? Buffer.concat([buf, d]) : d;
      while (buf.length >= 9) {
        const n = buf.readUInt32BE(5); if (buf.length < 9 + n) return;
        const f = this.on.get(buf.readUInt32BE(0)); if (f) f(String.fromCharCode(buf[4]), Buffer.from(buf.subarray(9, 9 + n)));
        buf = buf.subarray(9 + n);
      }
    });
  }
  send(id, kind, data = '') { const d = Buffer.from(data), b = Buffer.alloc(9); b.writeUInt32BE(id, 0); b.write(kind, 4); b.writeUInt32BE(d.length, 5); this.p.stdin.write(Buffer.concat([b, d])); }
  open(fn) { const id = ++this.n; this.on.set(id, fn); return id; }
  // A whole exchange on a unix socket: one line out, everything back.
  line(sock, text, one) { // one: the answer is a single line and the other end stays open
    return new Promise((ok) => {
      const got = [];
      const id = this.open((k, d) => {
        if (k === 'O') this.send(id, 'D', text + '\n');
        else if (k === 'D' && !(one && d.includes(10))) got.push(d);
        else { if (k === 'D') { got.push(d); this.send(id, 'C'); } this.on.delete(id); ok(got.length ? Buffer.concat(got).toString() : null); }
      });
      this.send(id, 'U', sock);
    });
  }
  file(path) { return new Promise((ok) => { const got = [], id = this.open((k, d) => { if (k === 'D') got.push(d); else if (k === 'C') { this.on.delete(id); ok(Buffer.concat(got).toString()); } }); this.send(id, 'F', path); }); }
  program(args, env, log) {
    const p = {}; p.started = new Promise((ok) => { p.ok = ok; }); p.ended = new Promise((ok) => { p.end = ok; });
    p.id = this.open((k, d) => (k === 'P' ? p.ok(+d) : k === 'X' ? p.end(+d) : 0));
    p.kill = (sig = 'SIGTERM') => this.send(p.id, 'K', JSON.stringify({ proc: p.id, sig }));
    this.send(p.id, 'S', JSON.stringify({ args, env, log }));
    return p;
  }
  close() { this.p.stdin.end(); return this.gone; }
}

const MAKE = `
import sys, os, json, wave, math, shutil
root, files = sys.argv[1], json.loads(sys.argv[2])
shutil.rmtree(root, ignore_errors=True)
for name, sec in files.items():
    p = os.path.join(root, "card", name); os.makedirs(os.path.dirname(p), exist_ok=True)
    if not name.endswith(".wav"):
        open(p, "wb").write(b"not a song" * 50); continue
    with wave.open(p, "wb") as w:
        w.setnchannels(1); w.setsampwidth(1); w.setframerate(8000)
        f = 220 + 40 * (hash(name) % 9)
        w.writeframes(bytes(128 + int(40 * math.sin(2 * math.pi * f * i / 8000)) for i in range(int(8000 * sec))))
os.makedirs(os.path.join(root, "card", ".pocketos"), exist_ok=True)
`;

// sd2: a second card on another filesystem (memory), so moving there really copies.
export async function startRig(name, port, files, silence = '12,90', sd2 = false) {
  const ag = new Agent(), dir = WORK + '/run-' + process.pid + '-' + name, card = dir + '/card', msock = dir + '/m.sock', wsock = dir + '/w.sock';
  const mk = ag.program(['python3', '-c', MAKE, dir, JSON.stringify(files)], {}, '/dev/null');
  if (await mk.ended !== 0) throw new Error('no test files');
  const base = { POCKET_FILES_ROOT: card, POCKET_MUSIC_SOCK: msock, POCKET_MUSIC_DIR: card + '/musics', POCKETOS_PREFS: card + '/.pocketos/settings.conf', HOME: dir, POCKET_UI_STATE: dir + '/ui.state', POCKET_FFMPEG: FFMPEG_IN.trim() };
  const two = '/dev/shm/pocket-' + process.pid + '-' + name;
  if (sd2) { await ag.program(['mkdir', '-p', two], {}, '/dev/null').ended; Object.assign(base, { POCKET_SD2_ROOT: two, POCKET_WEBD_FREE_RESERVE_MB: '1' }); }
  const R = { ag, dir, card, two, procs: {}, cookies: '', csrf: '', url: 'http://127.0.0.1:' + port, port };
  R.m = (line) => ag.line(msock, line);
  R.w = (line) => ag.line(wsock, line, true);
  R.st = async () => {
    const l = await R.m('STATUS'); if (!l) return null;
    const o = {}; for (const kv of l.trim().split('|')) { const i = kv.indexOf('='); o[kv.slice(0, i)] = /^-?\d+$/.test(kv.slice(i + 1)) ? +kv.slice(i + 1) : kv.slice(i + 1); } return o;
  };
  R.startMusic = async () => {
    R.procs.m = ag.program([...LOADER.split(' ').filter(Boolean), WORK + '/src/pocket-musicd/pocket-musicd', card + '/musics'],
      { ...base, POCKET_MUSIC_DUMP: dir + '/sound.raw', POCKET_MUSIC_SILENCE: silence }, dir + '/musicd.log');
    await until('musicd answers', async () => { const s = await R.st(); return s && s.count > 0; }, 8000);
  };
  R.startWeb = async () => {
    R.procs.w = ag.program([WORK + '/target/debug/pocket-webd'], { ...base, POCKET_WEBD_BIND: '127.0.0.1', POCKET_WEBD_PORT: String(port), POCKET_WEBD_SOCK: wsock, POCKET_WEBD_ENABLE: '1' }, dir + '/webd.log');
    await until('webd answers', async () => JSON.parse((await R.w('STATUS')) || '{}').state === 'on', 8000);
  };
  R.stop = async (k, sig) => { const p = R.procs[k]; p.kill(sig); await p.ended; };
  // A little Python there; its last line is the answer (JSON).
  R.py = async (code, ...a) => { const f = dir + '/py.' + Math.random().toString(36).slice(2), p = ag.program(['python3', '-c', code, ...a.map(String)], {}, f); if (await p.ended) throw new Error('python failed: ' + f); return JSON.parse((await ag.file(f)) || 'null'); };
  R.run = (args) => ag.program(args, {}, '/dev/null').ended;
  // The same port here leads to the daemon there; cut() = the Wi-Fi is gone.
  const socks = new Set(); let cut = false;
  R.proxy = net.createServer((s) => {
    if (cut) { s.destroy(); return; }
    socks.add(s); s.setNoDelay(true);
    const id = ag.open((k, d) => { if (k === 'D') { if (!s.write(d) && !s.held) { s.held = true; ag.send(id, 'H'); s.once('drain', () => { s.held = false; ag.send(id, 'G'); }); } } else if (k === 'C') { ag.on.delete(id); s.end(); } });
    ag.send(id, 'T', String(port));
    s.on('data', (d) => ag.send(id, 'D', d)); s.on('error', () => {});
    s.on('close', () => { socks.delete(s); if (ag.on.delete(id)) ag.send(id, 'C'); });
  });
  await new Promise((ok, no) => R.proxy.once('error', no).listen(port, '127.0.0.1', ok));
  R.cut = (on) => { cut = on; if (on) for (const s of socks) s.destroy(); };
  R.pin = async () => JSON.parse(await R.w('STATUS')).pin;
  R.login = async (ua = 'Mozilla/5.0 (iPhone) Version/17.0 Safari/604.1') => {
    const s = { cookie: '', csrf: '' };
    const r = await call(R.url, 'POST', '/api/pair/pin', { pin: await R.pin() }, s, ua);
    if (r.status !== 200) throw new Error('pairing: ' + r.status + ' ' + r.error);
    s.csrf = r.csrf; s.sid = r.session_id; s.api = (m, p, b) => call(R.url, m, p, b, s, ua); return s;
  };
  R.close = async () => {
    for (const s of socks) s.destroy();
    R.proxy.close();
    for (const k of Object.keys(R.procs)) R.procs[k].kill('SIGTERM');
    await Promise.race([Promise.all(Object.values(R.procs).map((p) => p.ended)), sleep(4000)]);
    await R.run(['rm', '-rf', dir, ...(sd2 ? [two] : [])]); await ag.close();
  };
  await R.startMusic(); await R.startWeb();
  return R;
}

const keep = new http.Agent({ keepAlive: true });
function call(base, method, path, body, s, ua) {
  return new Promise((ok, no) => {
    const data = body === undefined ? null : JSON.stringify(body);
    const q = http.request(base + path, { method, agent: keep, headers: { 'user-agent': ua, origin: base, ...(data ? { 'content-type': 'application/json', 'content-length': Buffer.byteLength(data) } : {}), ...(s.cookie ? { cookie: s.cookie } : {}), ...(s.csrf ? { 'x-csrf-token': s.csrf } : {}) } }, (r) => {
      const c = r.headers['set-cookie']; if (c) s.cookie = c[0].split(';')[0];
      const got = []; r.on('data', (d) => got.push(d)); r.on('end', () => {
        const b = Buffer.concat(got); let j = {}; try { j = JSON.parse(b); } catch { j = { raw: b }; }
        ok(Object.defineProperty(j, 'status', { value: r.statusCode }));
      });
    });
    q.on('error', no); if (data) q.write(data); q.end();
  });
}

// A listener on /api/events: keeps the newest of each kind, and when it came.
export function listen(R, s, page) {
  const L = { music: null, device: null, power: null, n: 0, at: 0, open: true };
  const q = http.request(R.url + '/api/events' + (page ? '?id=' + page : ''), { headers: { cookie: s.cookie } }, (r) => {
    let buf = '';
    r.on('data', (d) => { buf += d; let i; while ((i = buf.indexOf('\n\n')) >= 0) { const m = /event: (\w+)\ndata: (.*)/.exec(buf.slice(0, i)); buf = buf.slice(i + 2); if (m) { if (m[1] === 'music') { L.n++; L.at = performance.now(); } L[m[1]] = JSON.parse(m[2]); L[m[1] + '_n'] = (L[m[1] + '_n'] || 0) + 1; } } });
    r.on('close', () => { L.open = false; });
  });
  q.on('error', () => { L.open = false; }); q.end();
  L.close = () => q.destroy();
  return L;
}

// Runs named checks one after another, says what failed, always cleans up.
export async function suite(title, R, tests) {
  let bad = 0; const t0 = Date.now(), notes = [];
  for (const [name, fn] of tests) {
    try { const n = await fn(); if (n) notes.push('  ' + name + ': ' + n); }
    catch (e) { bad++; console.error(`FAIL ${title} › ${name}: ${e.message.split('\n').slice(0, 6).join(' ')}`); }
  }
  await R.close();
  console.log(`${title}: ${tests.length - bad} of ${tests.length} passed in ${((Date.now() - t0) / 1000).toFixed(0)} s`);
  for (const n of notes) console.log(n);
  process.exit(bad ? 1 : 0);
}
