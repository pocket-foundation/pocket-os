// The page check behind scripts/test-webui.sh: opens every screen of the web companion at three widths and reports
// what does not fit or does not work, then goes through the states of the player and the pages one by one.
import { spawn } from 'node:child_process';
import fs from 'node:fs';
import path from 'node:path';
import { startChrome } from './chrome.mjs';
import { fakeServer } from './server.mjs';

const { CHROME, ASSETS, SHOTS, ONLY } = process.env;
const ALL = [[390, 844], [820, 1180], [1180, 820], [1440, 900]], WIDTHS = process.env.ONE ? [ALL[process.env.ONE]] : ALL;
if (!process.env.ONE) { // one browser per width, side by side
  const run = (i) => new Promise((ok) => { const c = spawn(process.execPath, [new URL(import.meta.url).pathname], { env: { ...process.env, ONE: String(i) }, stdio: 'inherit' }); for (const s of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(s, () => c.kill(s)); c.on('exit', (n) => ok(n || 0)); });
  const r = await Promise.all(ALL.map((_, i) => run(i))); if (r.some(Boolean)) console.error('web companion: FAILED'); else console.log('web companion: OK'); process.exit(r.some(Boolean) ? 1 : 0);
}
const PAGES = { home: '#/home', recent: '#/recent', playing: '#/playing', songs: '#/music/songs', albums: '#/music/albums', artists: '#/music/artists', album: '#/music/album/', playlists: '#/music/playlists', playlist: '#/music/playlist/Morning%20test', musicfolders: '#/music/folders',
  videos: '#/videos', videofolders: '#/videos/folders', books: '#/books', epub: '#/books/books/Test%20Book.epub', comic: '#/books/books/Comic.cbz', games: '#/games', 'games-last': '#/games?sort=last', finished: '#/games?sort=finished', game: '#/games/g0', 'game-gone': '#/games/g4',
  files: '#/files/card', files2: '#/files/sd2', text: '#/files/card/readme.txt?view', uploads: '#/uploads', search: '#/search?q=test', settings: '#/settings', more: '#/more' };
const bad = [], sleep = (ms) => new Promise((ok) => setTimeout(ok, ms));
if (SHOTS) fs.mkdirSync(SHOTS, { recursive: true });

const srv = await fakeServer(ASSETS), M = srv.M;
let page = null, over = false, checks = 0;
async function stop(code) { if (over) return; over = true; if (page) await page.close(); srv.close(); process.exit(code); }
for (const s of ['SIGINT', 'SIGTERM', 'SIGHUP']) process.on(s, () => stop(130));
setTimeout(() => { console.error('web companion: gave up after 200 s'); stop(1); }, 200000).unref();

// Runs in the page. A name may be short; it may not be squeezed to nothing. Everything pressed is at least 44 px.
const LOOK = `(() => {
  const out = [];
  for (const e of [document.documentElement, document.getElementById('main'), document.querySelector('.pair')]) if (e && e.scrollWidth > e.clientWidth + 1) out.push('scrolls sideways: ' + e.scrollWidth + ' px in ' + e.clientWidth);
  let n = 0, first = ''; const seen = (e) => e.getClientRects().length && getComputedStyle(e).visibility !== 'hidden';
  for (const e of document.querySelectorAll('.row .t')) { const r = e.getBoundingClientRect(); if (seen(e) && e.textContent.trim() && r.width < 80 && e.scrollWidth > e.clientWidth + 1) { n++; first = first || Math.round(r.width) + ' px'; } }
  if (n) out.push(n + ' names squeezed (first: ' + first + ')');
  const small = [...document.querySelectorAll('.btn,.row .name,.nav a,.tabs a,.menu button,.pill')].filter((e) => { const r = e.getBoundingClientRect(); return seen(e) && !e.closest('.vbar,.skip') && !e.classList.contains('skip') && (r.height < 43.5 || r.width < 43.5); }); if (small.length) out.push(small.length + ' keys under 44 px (' + small[0].className + ' ' + small[0].textContent.slice(0, 20) + ')');
  const un = [...document.querySelectorAll('button,a[href],input')].filter((e) => seen(e) && !(e.getAttribute('aria-label') || e.textContent || '').trim()); if (un.length) out.push(un.length + ' without a name (' + un[0].outerHTML.slice(0, 90) + ')');
  const w = innerWidth; for (const e of document.querySelectorAll('.btn,.pill,h1')) { const r = e.getBoundingClientRect(); if (seen(e) && !e.closest('.strip,.seg,.pstrip,.sr') && !e.classList.contains('sr') && (r.right > w + 1 || r.left < -1)) { out.push('outside the screen: ' + e.textContent.slice(0, 30)); break; } }
  return out;
})()`;
const settle = async () => { await sleep(130); for (let i = 0; i < 30 && await page.ev(`!document.querySelector('.pair') && (!document.getElementById('view').firstChild || !document.getElementById('view').firstChild.firstChild)`); i++) await sleep(50); await sleep(SHOTS ? 250 : 40); };
async function look(name) {
  checks++; for (const m of await page.ev(LOOK)) bad.push(name + ': ' + m);
  for (const e of page.errors.splice(0)) bad.push(name + ': script error: ' + e);
  if (SHOTS) await page.shot(path.join(SHOTS, name.replace(/[^\w-]+/g, '-') + '.png'));
}
const expect_ = async (name, js) => { checks++; let r; try { r = await page.ev(js); } catch (e) { r = e.message.split('\n')[0]; } if (r !== true) bad.push(name + ' (got ' + JSON.stringify(r) + ')'); };
const show = async (hash) => { await page.ev(`location.hash = ${JSON.stringify(hash)}`); await settle(); };
const text = (css, re) => `(() => { const e = document.querySelector(${JSON.stringify(css)}), t = e ? e.textContent : 'nothing there'; return ${re}.test(t) || t.slice(0, 200); })()`;

const expect = expect_;
// The player page, the playlist, a video's page.
const TOP = `document.querySelector('.plist').scrollTop`;
const click = async (css) => { const b = await page.ev(`(() => { const e = document.querySelector(${JSON.stringify(css)}); if (!e) return null; const r = e.getBoundingClientRect(); return [r.left + Math.min(r.width / 2, 90), r.top + r.height / 2]; })()`); if (!b) throw new Error('nothing to click: ' + css); for (const type of ['mousePressed', 'mouseReleased']) await page.cmd('Input.dispatchMouseEvent', { type, x: b[0], y: b[1], button: 'left', clickCount: 1 }); };
async function list(q, idx, more) { M.queue = q; M.music = { idx, ...more }; M.qrev++; await show('#/home'); M.state({ idx, ...more }); await sleep(60); await show('#/playing'); }
async function player(w) {
  const c = w >= 1100, at = (n) => 'player ' + n + ' ' + w, ev = (js) => page.ev(inOpen(js)), expect = (n, js) => expect_(n, inOpen(js)), inOpen = (js) => (c ? js : js.replace(/(['"])\.(pl|plh|plist|plauto|plhead|plfoot|sw)(?=[ >'"\]])/g, '$1.plsheet .$2')), opened = async () => { if (!c) { await ev(`plKey()`); await sleep(180); } };
  await list(M.songs(40), 15); if (w > 699) await expect(at('controls twice'), `document.querySelectorAll('[aria-label="Pause"]').length >= 1 && [...document.querySelectorAll('[aria-label="Pause"]')].filter((e) => e.offsetParent).length === 1`); await expect(at('the output has no readable name'), w < 700 ? 'true' : `(() => { const e = document.querySelector('#dock .pill b'); return e.offsetParent !== null && e.scrollWidth <= e.clientWidth || [e.scrollWidth, e.clientWidth].join('/'); })()`);
  await look('player list closed ' + w); await opened(); await look('player long ' + w); await expect(at('place'), text('.pl .plh', /Playing from Test Album.*16 of 40|Playing from.*16 of 40/)); await expect(at('the playing row is not in view'), `(() => { const r = document.querySelector('.plist .now').getBoundingClientRect(), b = document.querySelector('.plist').getBoundingClientRect(); return r.top >= b.top && r.bottom <= b.bottom; })()`);
  // a half visible row
  await ev(`(() => { const l = document.querySelector('.plist'); l.scrollTop = Math.round(l.scrollTop / 50) * 50 + 25; })()`); await sleep(60);
  const [top, uid] = JSON.parse(await ev(`(() => { const l = document.querySelector('.plist'), b = l.getBoundingClientRect(), r = [...l.querySelectorAll('.row')].find((x) => { const y = x.getBoundingClientRect(); return y.top < b.bottom - 12 && y.bottom > b.bottom + 3 || y.top < b.top - 3 && y.bottom > b.top + 14; }); r.querySelector('.name').id = 'half'; return JSON.stringify([l.scrollTop, r.querySelector('.name').title]); })()`));
  const h = await ev(`(() => { const b = document.querySelector('.plist').getBoundingClientRect(), r = document.getElementById('half').getBoundingClientRect(); return [r.left + 60, r.top < b.top ? r.bottom - 4 : r.top + 4]; })()`); for (const type of ['mousePressed', 'mouseReleased']) await page.cmd('Input.dispatchMouseEvent', { type, x: h[0], y: h[1], button: 'left', clickCount: 1 }); await sleep(120);
  await expect(at('a click on a half visible row scrolls the list'), `${TOP} === ${top} && document.querySelector('.plist .now .name').title === ${JSON.stringify(uid)} || [${TOP}, ${top}, (document.querySelector('.plist .now .name') || {}).title]`);
  await ev(`document.querySelector('.plist').scrollTop = 0`); await sleep(50); await ev(`PL.next()`); await sleep(120); await expect(at('the next song is not brought into view'), `(() => { const r = document.querySelector('.plist .now').getBoundingClientRect(), b = document.querySelector('.plist').getBoundingClientRect(); return r.top >= b.top && r.bottom <= b.bottom; })()`);
  // its menu, from inside the open list; moved, and it stays under the eye
  await ev(`document.querySelector('.plist .now').previousElementSibling.querySelector('[aria-haspopup=menu]').click()`); await sleep(180); await look('player item menu ' + w); await expect(at('item menu'), text('.menu', /Play next.*Move up.*Move down.*Remove/)); await page.key('Escape', 27); await sleep(50); if (!c) await expect(at('Esc in the menu closed the list too'), `!!document.querySelector('.plsheet')`);
  await ev(`document.querySelector('.plist').scrollTop = 150`); await sleep(60); const t0 = await ev(TOP), n0 = await ev(`PL.m.count`); await ev(`PL.edit('rm', { from: 0, rev: S.qrev })`); await sleep(150); await expect(at('removing a row above moves what is seen'), `Math.abs(${TOP} - (${t0} - 50)) < 2 && PL.m.count === ${n0 - 1} || ${TOP}`);
  await ev(`closeAll()`); await list(M.songs(12, 6), 7); await opened(); await look('player autoplay ' + w); await expect(at('Autoplay row'), `(() => { const a = document.querySelector('.plauto'), n = [...document.querySelectorAll('.plist>li')].indexOf(a); return n === 6 && a.querySelector('.sw').getAttribute('aria-checked') === 'true' && a.querySelector('span').getBoundingClientRect().bottom <= a.nextElementSibling.getBoundingClientRect().top || n; })()`);
  await ev(`document.querySelector('.plist').scrollTop = 0; document.querySelector('.sw').focus()`); await page.key(' ', 32, ' '); await sleep(150); await expect(at('Autoplay off'), `document.querySelector('.plfoot .sw').getAttribute('aria-checked') === 'false' && PL.m.count === 8 && document.activeElement === document.querySelector('.plfoot .sw') || [PL.m.count, document.activeElement.className]`); await look('player autoplay off ' + w);
  const mix = M.songs(9, 1); mix[4].auto = mix[5].auto = false; await ev('closeAll()'); await list(mix, 4, { autoplay: true }); await opened(); await look('player mixed ' + w); await expect(at('headings'), `[...document.querySelectorAll('.plhead')].map((x) => x.textContent).join() === 'Added by you,Random songs from your library'`);
  const gone = M.songs(6); gone[2].gone = true; await ev('closeAll()'); await list(gone, 1, { auto: false, shuffle: true, repeat: 2, source: null }); await opened(); await look('player gone ' + w); await expect(at('gone'), `document.querySelector('.plist .gone .name').disabled && /Not on the card/.test(document.querySelector('.plist .gone').textContent)`);
  await ev('closeAll()'); await list(M.films(6), 2, { video: true, kind: 1, title: M.films(6)[2].title, artist: 'video', auto: false }); await opened(); await look('player films ' + w); await expect(at('episodes can not be told apart'), `(() => { const l = [...document.querySelectorAll('.plist .tl')]; return l.length === 6 && l.every((e, i) => e.scrollWidth <= e.clientWidth && e.textContent.endsWith('Part ' + (i + 1) + ' of 6')) || l.map((e) => e.textContent + e.scrollWidth + '/' + e.clientWidth).join(); })()`); await ev('closeAll()');
  if (c) { await page.key('q', 81, 'q'); await sleep(80); await look('player no list ' + w); await expect(at('Q hides the list'), `!document.querySelector('.pl').offsetParent && document.querySelector('#dock .dk-list').getAttribute('aria-label') === 'Show the playlist'`); await page.key('q', 81, 'q'); await sleep(50); await expect(at('Q shows it'), `!!document.querySelector('.pl').offsetParent`); }
  else { await page.key('q', 81, 'q'); await sleep(150); await expect(at('Q opens the list'), `!!document.querySelector('.plsheet')`); await page.key('q', 81, 'q'); await sleep(50); await expect(at('Q closes it'), `!document.querySelector('.plsheet')`); }
  if (w < 700) { await ev('plKey()'); await sleep(180); const g = await ev(`(() => { const r = document.querySelector('.plmini b').getBoundingClientRect(); return [r.left + 5, r.top + 5]; })()`); await page.cmd('Input.dispatchMouseEvent', { type: 'mousePressed', x: g[0], y: g[1], button: 'left', clickCount: 1 }); for (const d of [30, 60, 110]) await page.cmd('Input.dispatchMouseEvent', { type: 'mouseMoved', x: g[0], y: g[1] + d, button: 'left', buttons: 1 }); await page.cmd('Input.dispatchMouseEvent', { type: 'mouseReleased', x: g[0], y: g[1] + 110, button: 'left', clickCount: 1 }); await sleep(80); await expect(at('a swipe down does not close the sheet'), `!document.querySelector('.plsheet')`); }
  M.queue = null; M.music = {}; M.qrev++; M.state({}); await show('#/videos/videos/test%20pattern.mp4'); await look('video ' + w); await expect(at('video page'), text('.vframe', /Continue from 41:07.*Start over.*You stopped there on PocketOS/));
}

// The dock in every state, by what it says.
const STATES = { paused: [{ playing: false }, /Paused onPocketOS/], other: [{ out: true, out_up: true, out_id: 'other0000000000000000000', out_name: 'Kitchen laptop' }, /Playing onKitchen laptop/], video: [{ kind: 1, video: true }, /A video is playing on PocketOS.*Watch here/],
  game: [{ released: true, playing: false }, /handheld's? .*Play here|handheld is using.*Play here/] };

try {
  page = await startChrome(CHROME);
  for (const [w, h] of WIDTHS) {
    await page.size(w, h, w < 760);
    M.auth = false; M.locked = false; M.wrong = 0;
    await page.open(srv.url); await settle(); await look('pin ' + w);
    await expect('pin ' + w + ': the card is not centred', `(() => { const r = document.querySelector('.pair .box').getBoundingClientRect(), x = r.left + r.right - innerWidth, y = r.top + r.bottom - innerHeight; return Math.abs(x) < 20 && Math.abs(y) < 20 && r.left >= 0 || [x, y, r.left]; })()`);
    await page.type('123456'); await settle(); { await expect('pin: no name asked the first time', `!!document.querySelector('.pair input[aria-label="Name of this browser"]')`); await look('name ' + w); await page.ev(`document.querySelector('.pair .pri').click()`); await settle(); }
    await expect('pin ' + w + ': six digits do not log in', `!document.querySelector('.pair')`);
    if (!M.auth) { M.auth = true; await page.open(srv.url); await settle(); }
    for (const [name, hash] of Object.entries(PAGES)) {
      if (ONLY && !ONLY.split(',').includes(name)) continue;
      await page.ev(`location.hash = ${JSON.stringify(hash)}${name === 'album' ? ' + encodeURIComponent(ML.albums[0].key)' : ''}`); await settle(); await look(name + ' ' + w);
      await expect(name + ' ' + w + ': no heading', `!!document.querySelector('#view h1')`);
    }
    if (ONLY) continue;
    for (const [k, [o, re]] of Object.entries(STATES)) { await show('#/home'); if (k === 'game') M.push('news', { files: 1, marks: 'm', pages: [], browsers: 1, jobs: [], incognito: false, game: { id: 'g0', title: 'Test Kart', minutes: 24 } }); M.state(o); await sleep(80); await look('state ' + k + ' ' + w); if (w > 699) await expect('state ' + k + ' ' + w, text('#dock', re)); else await expect('state ' + k + ' ' + w, `document.querySelector('.dk-pp-m:not(.none)') !== null`); }
    await player(w);
    M.state({}); M.push('news', { files: 1, marks: 'm', pages: [{ id: 'other0000000000000000000', sid: 'b', label: 'Kitchen laptop' }], browsers: 2, jobs: [], incognito: false, game: null });
    // overlays
    await page.ev(`PL.picker(); undefined`); await sleep(180); await look('picker ' + w); await expect('picker ' + w, `[...document.querySelectorAll('.out b')].map((b) => b.textContent).join() === 'PocketOS,This browser,Kitchen laptop'`); await page.key('Escape', 27); await expect('picker ' + w + ': Esc does not close it', `!document.querySelector('.pop')`);
    await show('#/music/songs'); await page.click('.row .btn[aria-haspopup]'); await sleep(180); await look('song menu ' + w); await page.key('Escape', 27); await expect('menu ' + w + ': the focus is lost', `document.activeElement.getAttribute('aria-haspopup') === 'menu'`);
    // Files: select, move, a finished upload, delete
    await show('#/files/card'); await page.ev(`FX.pick(new Set([FX.list[0].name, FX.list[7].name])); undefined`); await look('files select ' + w); await page.ev(`FX.pick(null)`);
    await page.ev(`FX.move('move', [FX.list.find((e) => !e.dir)]); undefined`); await sleep(250); await look('move ' + w); await expect('move ' + w + ': each card once, not into where it is', `[...document.querySelectorAll('.dialog .seg button')].map((b) => b.textContent).join() === 'SD card 1,SD card 2' && document.querySelector('.dialog footer .pri').disabled`);
    await page.ev(`closeAll(); UP.add([{ file: new File(['x'], 'uploaded test.txt'), dir: '' }], 'card', ''); undefined`); await sleep(400); await page.ev(`FX.load()`); await expect('files ' + w + ': an uploaded file does not show up', `FX.list.some((f) => f.name === 'uploaded test.txt')`); await show('#/uploads'); await look('uploads done ' + w); await expect('uploads ' + w + ': the old address does not open the list over a page', `!!document.querySelector('.upd') && !/uploads/.test(location.hash)`);
    // the key at the bottom right and the list: every state, nothing covered, one press each
    await page.ev(`closeAll(); UP.list = ['done', 'exists', 'exists', 'fail', 'fail'].map((st, i) => ({ file: new File(['x'], 'n' + i), name: 'an upload with a long name ' + i + '.png', root: 'card', path: '', size: 9e6, sent: 0, st, err: st === 'fail' ? 'no_space' : '' })); UP.draw()`);
    await show('#/files/card'); await look('upload key ' + w); await expect('upload key ' + w + ': not at the bottom right', `(() => { const k = document.getElementById('upkey'), r = k.getBoundingClientRect(); return k.textContent === '4 need you' && innerWidth - r.right < 40 && r.bottom > innerHeight - 200 && r.bottom <= document.getElementById('dock').getBoundingClientRect().top; })()`);
    await page.ev(`document.getElementById('main').scrollTop = 1e6; document.querySelector('#main').scrollTop`); await sleep(80); await expect('upload key ' + w + ': covers the last file', `(() => { const r = document.getElementById('upkey').getBoundingClientRect(), l = [...document.querySelectorAll('.files .row')].pop().getBoundingClientRect(); return l.bottom <= r.top; })()`);
    await page.ev(`FX.pick(new Set([FX.list[0].name])); undefined`); await sleep(80); await expect('upload key ' + w + ': covers the bar of the selection', `(() => { const r = document.getElementById('upkey').getBoundingClientRect(), l = document.querySelector('.selbar').getBoundingClientRect(); return r.bottom <= l.top || r.top >= l.bottom; })()`); await page.ev(`document.getElementById('main').scrollTop = 1e6`); await sleep(80); await expect('upload key ' + w + ': covers the bar or the last file at the end of the list', `(() => { const r = document.getElementById('upkey').getBoundingClientRect(), l = document.querySelector('.selbar').getBoundingClientRect(), f = [...document.querySelectorAll('.files .row')].pop().getBoundingClientRect(); return r.bottom <= l.top && f.bottom <= r.top; })()`); await look('upload key select ' + w); await page.ev(`FX.pick(null)`);
    await page.click('#upkey'); await sleep(180); await look('upload list ' + w); await expect('upload list ' + w + ': its keys', `['Replace all', 'Try all again', 'Clear finished', 'Close'].every((t) => [...document.querySelectorAll('.upd .btn')].some((b) => b.textContent === t && b.offsetParent)) && ![...document.querySelectorAll('.upd .btn')].some((b) => b.textContent === 'Cancel all' && b.offsetParent)`);
    await page.key('Escape', 27); await expect('upload list ' + w + ': the focus is lost', `document.activeElement.id === 'upkey'`);
    M.uploads.length = 0; await page.ev(`UP.list = []; UP.draw()`); await expect('upload key ' + w + ': stays with nothing to show', `document.getElementById('upkey').hidden && !document.body.classList.contains('hasup')`);
    await show('#/files/card'); await page.ev(`FX.del([FX.list.find((e) => !e.dir)])`); await sleep(180); await look('delete ' + w); await expect('delete ' + w + ': the red key has the focus', `document.activeElement.textContent === 'Cancel' || document.activeElement.textContent`);
    await page.ev(`closeAll(); FX.rename(FX.list[7])`); await page.ev(`(() => { const i = document.querySelector('.dialog input'); i.value = 'a/b'; i.dispatchEvent(new Event('input')); })()`); await sleep(180); await look('rename ' + w); await expect('rename ' + w + ': a slash is taken', `document.querySelector('.dialog .pri').disabled && /can't contain/.test(document.querySelector('.dialog .bad').textContent)`); await page.ev(`closeAll(); FX.view('cover test.png')`); await sleep(200); await look('photo ' + w); await page.ev(`closeAll()`);
    await show('#/books/books/Test%20Book.epub'); await page.ev(`document.querySelector('[aria-label="Text size and paper"]').click()`); await sleep(150); await look('reader look ' + w); await page.ev(`closeAll(); keysHelp()`); await sleep(150); await look('keys ' + w); await page.ev(`closeAll()`);
    // empty card, sleep, no answer, the end of the session
    M.empty = true; for (const n of ['home', 'songs', 'videos', 'books', 'games', 'files', 'playing']) { await page.ev(`ML.tracks = VL.list = BK.list = null; PL.rev = 0; undefined`); M.state({}); await show(PAGES[n] + (n === 'home' ? '?' : '')); await look('empty ' + n + ' ' + w); if (n !== 'playing') await expect('empty ' + n + ' ' + w, `!!document.querySelector('#view .empty')`); } M.empty = false; await page.ev(`ML.tracks = VL.list = BK.list = null; undefined`); M.state({});
    await show('#/home'); M.push('power', { device: 'sleeping', power_save: false, seq: 2 }); await sleep(150); await look('asleep ' + w); await expect('asleep ' + w, text('#banner', /PocketOS is asleep/)); M.push('power', { device: 'awake', power_save: false, seq: 3 }); await sleep(100); await expect('awake ' + w, `!document.querySelector('.banner') && /PocketOS is back/.test(document.querySelector('.toast').textContent)`);
    M.down = true; await page.ev(`retryNow()`); await sleep(400); await look('unreachable ' + w); await expect('unreachable ' + w, text('#banner', /Can't reach PocketOS.*Try now/)); M.down = false; await page.ev(`retryNow()`); await sleep(250); await expect('back ' + w, `!document.querySelector('.banner')`); page.errors.length = 0;
    M.auth = false; await page.ev(`BK.list = null; location.hash = '#/books'`); await settle(); await look('signed out ' + w); await expect('signed out ' + w + ': no reason given', text('.pair .msg', /signed out/));
  }
  if (!ONLY) { for (let i = 0; i < 5; i++) { await page.ev(`document.querySelector('.pin input').focus()`); await page.type('000000'); await sleep(120); } await expect('pin: a lockout is not named', text('.pair .msg', /Too many tries. Try again in 0:\d\d/)); await look('pin locked'); }
} catch (e) { bad.push('the check itself stopped: ' + e.message); if (SHOTS && page) await page.shot(path.join(SHOTS, 'stopped.png')).catch(() => {}); }

if (bad.length) { console.error('web companion: ' + bad.length + ' problem(s)\n  ' + bad.join('\n  ')); await stop(1); }
else { console.log('web companion: ' + Object.keys(PAGES).length + ' screens and their states at ' + WIDTHS.map((x) => x[0]).join(', ') + ' px, ' + checks + ' checks: OK'); await stop(0); }
