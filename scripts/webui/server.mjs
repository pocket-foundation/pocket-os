// Fake pocket-webd for scripts/test-webui.sh: serves the real page files with the
// daemon's security headers and answers its API with invented data. No real
// library, card or handheld is ever touched.
import fs from 'node:fs';
import http from 'node:http';
import path from 'node:path';
import zlib from 'node:zlib';

const NOW = Math.floor(Date.now() / 1000);
const HEADERS = { // as in daemons/pocket-webd/src/http/mod.rs; the CSP is what forbids inline scripts and styles
  'content-security-policy': "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data: blob:; media-src 'self' blob:; connect-src 'self'; font-src 'self'; base-uri 'none'; form-action 'self'; frame-ancestors 'none'",
  'x-content-type-options': 'nosniff', 'referrer-policy': 'no-referrer',
};

// The long names are the point of the check.
const LONG = 'A long invented name with many ordinary words in it so that it must be cut off at the end of the row (Test Edition)';
const SOLID = 'A_very_long_invented_file_name_without_any_spaces_that_goes_on_and_on_to_test_clipping_v2_final';

// ---- tiny media files, made here
const CRC = Array.from({ length: 256 }, (_, n) => { for (let k = 0; k < 8; k++) n = n & 1 ? 0xedb88320 ^ (n >>> 1) : n >>> 1; return n >>> 0; });
const crc32 = (b) => { let c = 0xffffffff; for (const x of b) c = CRC[(c ^ x) & 255] ^ (c >>> 8); return (c ^ 0xffffffff) >>> 0; };
function png(w, h, rgb) {
  const chunk = (type, data) => { const t = Buffer.concat([Buffer.from(type), data]), o = Buffer.alloc(t.length + 8); o.writeUInt32BE(data.length, 0); t.copy(o, 4); o.writeUInt32BE(crc32(t), t.length + 4); return o; };
  const head = Buffer.alloc(13); head.writeUInt32BE(w, 0); head.writeUInt32BE(h, 4); head[8] = 8; head[9] = 2;
  const row = Buffer.concat([Buffer.from([0]), Buffer.concat(Array(w).fill(Buffer.from(rgb)))]);
  return Buffer.concat([Buffer.from('89504e470d0a1a0a', 'hex'), chunk('IHDR', head), chunk('IDAT', zlib.deflateSync(Buffer.concat(Array(h).fill(row)))), chunk('IEND', Buffer.alloc(0))]);
}
function zip(files) { // stored, not compressed
  const local = [], central = []; let at = 0;
  for (const [name, data] of files) {
    const n = Buffer.from(name), d = Buffer.from(data), f = Buffer.alloc(26);
    f.writeUInt16LE(20, 0); f.writeUInt32LE(crc32(d), 10); f.writeUInt32LE(d.length, 14); f.writeUInt32LE(d.length, 18); f.writeUInt16LE(n.length, 22);
    local.push(Buffer.from('PK\x03\x04'), f, n, d);
    const tail = Buffer.alloc(14); tail.writeUInt32LE(at, 10);
    central.push(Buffer.from('PK\x01\x02'), Buffer.from([20, 0]), f, tail, n);
    at += 30 + n.length + d.length;
  }
  const c = Buffer.concat(central), e = Buffer.alloc(18);
  e.writeUInt16LE(files.length, 4); e.writeUInt16LE(files.length, 6); e.writeUInt32LE(c.length, 8); e.writeUInt32LE(at, 12);
  return Buffer.concat([...local, c, Buffer.from('PK\x05\x06'), e]);
}
const PICS = [[47, 98, 208], [70, 160, 64], [224, 180, 0], [194, 54, 44]].map((c) => png(120, 180, c));
const PARA = '<p>' + 'This is an invented paragraph that is long enough to fill several lines of the page. '.repeat(6) + '</p>';
const TOC = ['a', 'c', 'd', 'e'].map((x) => `<li><a href="${x}.xhtml">Chapter ${x}</a></li>`).join('');
const BOOK = zip([['mimetype', 'application/epub+zip'],
  ['META-INF/container.xml', '<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="b.opf"/></rootfiles></container>'],
  ['b.opf', '<package xmlns="http://www.idpf.org/2007/opf"><metadata><title>' + LONG + '</title></metadata><manifest><item id="n" href="n.xhtml" properties="nav" media-type="application/xhtml+xml"/><item id="a" href="a.xhtml" media-type="application/xhtml+xml"/></manifest><spine><itemref idref="a"/></spine></package>'],
  ['n.xhtml', '<html xmlns="http://www.w3.org/1999/xhtml"><body><nav><ol>' + TOC + '</ol></nav></body></html>'],
  ['a.xhtml', '<html xmlns="http://www.w3.org/1999/xhtml"><body><h1>Chapter one</h1>' + '<p>' + 'averylongwordlikeawebaddress'.repeat(3) + '</p>' + PARA.repeat(8) + '</body></html>']]);
const COMIC = zip(PICS.map((p, i) => ['page' + i + '.png', p]));

// ---- invented library
const FILES = {
  '': ['musics/', 'videos/', 'roms/', 'empty folder/', LONG + ' folder/', '日本語のフォルダ/', SOLID + '.gba', LONG + '.mp3', 'readme.txt', 'cover test.png'],
  musics: ['Test Album/', LONG + '.mp3', 'track 01.mp3'], videos: ['Clips/', LONG + '.mp4', 'test pattern.mp4'],
  roms: Array.from({ length: 40 }, (_, i) => 'Test Game ' + (i + 1) + '.gba'), 'empty folder': [],
};
const ALBUMS = ['Test Album', 'Second Sample', LONG];
const TRACKS = Array.from({ length: 60 }, (_, i) => ({ idx: i, dur: 180 + i, title: [LONG, 'Blue Test', '夜のテスト', SOLID][i % 4], artist: ['Test Artist', LONG][(i >> 2) % 2], album: ALBUMS[(i >> 2) % 3],
  albumartist: ['Test Artist', LONG][(i >> 2) % 2], folder: 'f', track: i % 4 + 1, disc: 1, year: 2020, liked: i % 5 === 0, video: false, added: NOW - i * 9000, format: 'mp3', uid: 0, auto: false }));
const PLAYLISTS = [['Morning test', [0, 1, 2, -1]], [LONG, [3, 4]], ['Empty list', []]].map(([name, items]) => ({ name, items, missing: items.includes(-1) ? [{ pos: 3, label: 'Gone song' }] : [] }));
const VIDEOS = ['test pattern', LONG].map((t, i) => ({ title: t, path: t + '.mp4', folder: 'videos', ext: 'mp4', size: 7e8, mtime: NOW, prog: i ? -1 : 300, watched: NOW, at: i ? null : 2467, from: 'handheld', place: i ? '-1' : '2467' }));
const BOOKS = [['Test Book', 'epub'], ['Comic', 'cbz'], [LONG, 'pdf']].map(([t, e], i) => ({ title: t, path: t + '.' + e, ext: e, size: 4e6, mtime: NOW, prog: i ? -1 : 400, chapter: i ? null : 0, opened: NOW, from: 'handheld', place: i ? null : '0:400' }));
const RECENTS = [['game', LONG, 'GBA', -1, null, null], ['video', 'test pattern', 'videos', 300, 'videos', 'test pattern.mp4'], ['book', 'Test Book', 'EPUB', 400, 'books', 'Test Book.epub']]
  .map(([cat, title, sub, prog, root, p], i) => ({ cat, ts: NOW - i * 4000, title, sub, prog, ...(root ? { root, path: p } : {}) }));

const DAY = Math.floor(Date.now() / 864e5), GAMES = Array.from({ length: 230 }, (_, i) => ({ id: 'g' + i, title: [LONG, 'Test Kart', '夜のゲーム', SOLID, 'Gone Test (2)'][i % 5], system: ['GBA', 'SNES', 'PS'][i % 3], system_name: ['Game Boy Advance', 'Super Nintendo', 'PlayStation'][i % 3], genre: i % 2 ? 'Puzzle' : '', year: i % 2 ? 1995 : 0, players: '', maker: '',
  gone: i % 5 === 4, favorite: i % 4 === 0, secs: 60000 - i * 250, plays: i % 7 + 1, first: NOW - 9e6, last: NOW - i * 7e4, first_day: DAY - 90, last_day: DAY - i, finished: i % 6 === 1 ? { when: NOW - i * 86400, day: DAY - i, secs: 3000 } : null }));
const SUM = (o) => ({ library: true, clock: true, today_is: DAY, first_day: DAY - 90, span: 7, today: 2700, week: 24000, total: 7323000, games: 230, finished: 38, systems: [], days: [2100, 0, 4800, 1200, 7500, 5700, 2700].map((secs, i) => ({ day: DAY - 6 + i, secs })), ...o });

export function fakeServer(assets) {
  const M = { auth: true, wrong: 0, locked: false, uploads: [], posts: [], music: {}, news: {}, sum: {}, empty: false, down: false, queue: null, qrev: 5 }; // what a check may change or read
  let rev = 0;
  const queue = () => M.queue || TRACKS.slice(0, 12).map((t, i) => ({ ...t, uid: i + 1 })).concat(TRACKS.slice(20, 30).map((t, i) => ({ ...t, uid: 50 + i, auto: true })));
  const music = () => { const q = queue(), idx = M.music.idx || 0; return { available: true, playing: true, idx, count: q.length, pos: 85, posms: 85000, dur: 180, vol: 80, gen: 3, qrev: M.qrev, lrev: 1, lid: 1, auto: true, autoplay: true, folder_queue: false, video: !!q[idx].video, card: null, released: false, source: { kind: 'Album', name: ALBUMS[0], page: '#/music/albums' }, kind: 0, stopped: false, shuffle: false, repeat: 0, custom: false, next: idx + 1,
    out: false, out_up: false, oseq: 1, out_err: '', out_lost: 0, out_vol: 80, out_id: '', out_name: '', file: null, next_file: null, boot: 'b', rev: ++rev, title: q[idx].title, artist: q[idx].artist, ...(M.empty ? { title: '', artist: '', count: 0, idx: 0 } : {}), ...M.music }; };
  const news = () => ({ files: 1, marks: 'm', pages: [{ id: 'other0000000000000000000', sid: 'b', label: 'Kitchen laptop' }], browsers: 2, jobs: [], incognito: false, game: null, ...M.news });
  const power = { device: 'awake', power_save: false, reason: '', since: NOW, uploads_at_sleep: 0, seq: 1 };
  const device = () => ({ hostname: 'pocketos', version: 'test', uptime: 7300, battery: { percent: 76, status: 'discharging', charging: false }, storage: { free: 41e9, total: 128e9 },
    network: { iface: 'wlan0', ip: '192.0.2.10', port: 8080 }, sessions: 2, uploads_active: 0, music: music(), power });
  const roots = [['card', 41e9, 128e9], ...['roms', 'musics', 'videos', 'books', 'photos', 'bios', 'saves'].map((id) => [id, 41e9, 128e9]), ['sd2', 9e9, 32e9]].map(([id, free, total]) => ({ id, available: true, free, total }));
  // M.cards = { card: {free, total, room, read_only}, sd2: ... }: what a card says instead; {gone: true} = not there; M.older = a PocketOS that does not say it with the folder.
  const said = () => roots.map((r) => { const c = M.cards && M.cards[r.id]; return c ? (c.gone ? { id: r.id, available: false, free: 0, total: 0 } : { ...r, ...c }) : r; });

  const srv = http.createServer((q, r) => {
    if (M.down) { q.socket.destroy(); return undefined; }
    const u = new URL(q.url, 'http://x'), p = u.pathname, arg = (k) => u.searchParams.get(k) || '';
    const send = (code, body, type, more) => { r.writeHead(code, { ...HEADERS, 'content-type': type, ...more }); r.end(body); };
    const json = (o, code = 200) => send(code, JSON.stringify(o), 'application/json');
    const fail = (code, error, retry_after) => json({ error, retry_after }, code);
    const media = (b, type) => {
      const m = /bytes=(\d*)-(\d*)/.exec(q.headers.range || '');
      if (!m) return send(200, b, type, { 'accept-ranges': 'bytes' });
      const s = m[1] === '' ? Math.max(0, b.length - +m[2]) : +m[1], e = m[1] !== '' && m[2] ? Math.min(b.length - 1, +m[2]) : b.length - 1;
      send(206, b.subarray(s, e + 1), type, { 'accept-ranges': 'bytes', 'content-range': `bytes ${s}-${e}/${b.length}` });
    };
    if (p === '/') return send(200, fs.readFileSync(path.join(assets, 'index.html')), 'text/html; charset=utf-8');
    if (p === '/favicon.svg') return send(200, '<svg xmlns="http://www.w3.org/2000/svg"/>', 'image/svg+xml');
    if (p.startsWith('/a/')) {
      const f = [path.join(assets, path.basename(p)), path.join(assets, 'vendor', path.basename(p))].find((x) => fs.existsSync(x));
      return f ? send(200, fs.readFileSync(f), p.endsWith('.css') ? 'text/css' : p.endsWith('.png') ? 'image/png' : p.endsWith('.woff2') ? 'font/woff2' : 'text/javascript') : fail(404, 'not_found');
    }
    let raw = '';
    q.on('data', (d) => { if (raw.length < 1e5) raw += d; });
    q.on('end', () => {
      let body = {}; try { body = JSON.parse(raw); } catch { /* an upload */ }
      if (q.method === 'POST') M.posts.push([p, body]);
      if (p === '/api/session') return json(M.auth ? { authenticated: true, session_id: 'a', csrf: 'c' } : { authenticated: false });
      if (p === '/api/pair/pin') {
        if (M.locked) return fail(429, 'locked_out', 30);
        if (body.pin === '123456') { M.auth = true; return json({ ok: true, session_id: 'a', csrf: 'c' }); }
        if (++M.wrong % 5 === 0) M.locked = true;
        return fail(401, 'bad_pin', M.locked ? 30 : undefined);
      }
      if (!M.auth) return fail(401, 'unauthorized');
      if (p === '/api/events') {
        r.writeHead(200, { ...HEADERS, 'content-type': 'text/event-stream' });
        for (const [name, d] of [['music', music()], ['power', power], ['news', news()], ['device', { ...device(), music: undefined }]]) r.write('event: ' + name + '\ndata: ' + JSON.stringify(d) + '\n\n');
        M.push = (name, d) => r.write('event: ' + name + '\ndata: ' + JSON.stringify(d) + '\n\n'); M.state = (o) => { M.music = o; M.push('music', music()); };
        return undefined;
      }
      if (M.empty) { const e = { '/api/music/library': { gen: 3, tracks: [] }, '/api/music/playlists': { playlists: [] }, '/api/videos': { videos: [] }, '/api/books': { books: [] }, '/api/recents': { items: [] }, '/api/games': { total: 0, games: [] }, '/api/games/summary': SUM({ total: 0, week: 0, today: 0, span: 0, days: [], library: false }), '/api/files': { path: arg('path'), entries: [], writable: true } }[p]; if (e) return json(e); }
      if (p === '/api/games/summary') return json(SUM(M.sum));
      if (p === '/api/games') { const l = GAMES.filter((g) => arg('sort') !== 'finished' || g.finished), o = +arg('offset') || 0; return json({ total: l.length, offset: o, games: l.slice(o, o + (+arg('limit') || 100)) }); }
      if (/^\/api\/games\/g\d+$/.test(p)) { const g = GAMES[+p.slice(12)]; if (q.method === 'POST') { if ('finished' in body) g.finished = body.finished ? { when: NOW, day: DAY, secs: g.secs } : null; if ('favorite' in body) g.favorite = body.favorite; return json({ ok: true }); } return json({ ...g, week: 8000, days: [], file: g.gone ? null : { root: 'card', path: 'roms/gba/' + g.title + '.gba' } }); }
      if (/\/cover$/.test(p)) return +p.split('/')[3].slice(1) % 3 ? send(200, PICS[+p.split('/')[3].slice(1) % 4], 'image/png') : fail(404, 'no_cover');
      if (p === '/api/files') {
        const c = said().find((x) => x.id === arg('root')); if (c && !c.available) return fail(503, 'root_unavailable');
        const more = M.older ? {} : { space: c && c.total ? { free: c.free, total: c.total, room: c.room ?? Math.max(0, c.free - 67108864) } : null, read_only: !!c?.read_only, writable: !c?.read_only };
        const key = ({ card: arg('path'), sd2: arg('path') || 'roms' })[arg('root')] ?? [arg('root'), arg('path')].filter(Boolean).join('/');
        const up = M.uploads.filter((x) => x.root === arg('root') && x.path === arg('path')).map((x) => x.name);
        return FILES[key] || up.length ? json({ root: arg('root'), path: arg('path'), truncated: false, skipped: 0, writable: true,
          entries: [...(FILES[key] || []), ...up].map((n, i) => ({ name: n.replace(/\/$/, ''), dir: n.endsWith('/'), size: n.endsWith('/') ? 0 : 1e6 * (i + 1), mtime: NOW - i * 86400, link: false })), ...more }) : json({ root: arg('root'), path: arg('path'), entries: [], writable: true, ...more });
      }
      if (p === '/api/upload') { M.uploads.push({ root: arg('root'), path: arg('path'), name: arg('name') }); return json({ ok: true }, 201); }
      if (p === '/api/stream') {
        const f = arg('path');
        if (f.endsWith('.txt')) return media(Buffer.from('Day 1\n  An invented note.\n' + 'a line that is much too long for the page '.repeat(9)), 'text/plain');
        if (f.endsWith('.png')) return media(PICS[0], 'image/png');
        if (f.endsWith('.epub')) return media(BOOK, 'application/epub+zip');
        if (f.endsWith('.cbz')) return media(COMIC, 'application/zip');
        return fail(415, 'not_streamable');
      }
      if (p === '/api/music/art') return +arg('idx') % 8 ? fail(404, 'no_art') : send(200, PICS[(+arg('idx') / 8) % 4], 'image/png');
      const plain = { '/api/device': device(), '/api/roots': { roots: said() }, '/api/recents': { items: RECENTS }, '/api/videos': { root: 'videos', videos: VIDEOS }, '/api/books': { root: 'books', books: BOOKS },
        '/api/music/library': { gen: 3, tracks: TRACKS }, '/api/music/tracks': { qrev: M.qrev, tracks: queue() }, '/api/music/playlists': { gen: 3, playlists: PLAYLISTS },
        '/api/sessions': { sessions: [{ id: 'a', label: 'Test browser', ip: '192.0.2.20', created: NOW, last_seen: NOW, current: true }, { id: 'b', label: LONG, ip: '192.0.2.21', created: NOW, last_seen: NOW, current: false, open: true }] } }[p];
      if (plain) return json(plain);
      if (q.method === 'POST' && p === '/api/music/queue' && body.op !== 'next' && body.op !== 'add') { // as musicd does it
        const l = queue().slice(), at = l[M.music.idx || 0]; let idx;
        if (body.op === 'jump') idx = body.from; else { M.qrev++; if (body.op === 'rm') l.splice(body.from, 1); else l.splice(body.to, 0, l.splice(body.from, 1)[0]); M.queue = l; idx = Math.max(0, l.indexOf(at)); }
        M.music = { ...M.music, idx }; return json({ ok: true, music: music() });
      }
      if (q.method === 'POST' && p === '/api/music/cmd' && ['next', 'prev', 'autoplay', 'shuffle', 'repeat'].includes(body.cmd)) { const i = M.music.idx || 0; M.music = { ...M.music, ...(body.cmd === 'next' ? { idx: i + 1 } : body.cmd === 'prev' ? { idx: i - 1 } : { [body.cmd]: body.cmd === 'repeat' ? body.value : !!body.value }) };
        if (body.cmd === 'autoplay' && !body.value) { M.queue = queue().filter((x, k) => !x.auto || k <= i); M.qrev++; } return json({ ok: true, music: music() }); }
      if (q.method === 'POST' && ['/api/music/cmd', '/api/music/play', '/api/music/output', '/api/music/like', '/api/music/queue'].includes(p)) return json({ ok: true, music: music() });
      if (q.method === 'POST' || p === '/api/upload/check') return json({ ok: true });
      return fail(404, 'not_found');
    });
    return undefined;
  });
  M.songs = (n, auto) => Array.from({ length: n }, (_, i) => ({ ...TRACKS[(i * 5 + 1) % 60], title: ['Quiet Test ' + i, LONG + ' ' + i][+(i % 4 === 2)], uid: 100 + i, auto: !!(auto && i >= auto) }));
  M.films = (n) => Array.from({ length: n }, (_, i) => ({ idx: i, uid: 300 + i, title: 'The Invented Lighthouse of the Long Northern Coast, Part ' + (i + 1) + ' of ' + n, artist: '', album: '', dur: i % 2 ? 0 : 2400, video: true, auto: false }));
  return new Promise((ok) => srv.listen(0, '127.0.0.1', () => ok({ M, url: 'http://127.0.0.1:' + srv.address().port + '/', close: () => { srv.closeAllConnections(); srv.close(); } })));
}
