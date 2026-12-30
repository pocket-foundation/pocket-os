// SPDX-License-Identifier: AGPL-3.0-only
// Uploads: two transfers at a time, folders with their structure (hidden names
// skipped), asleep = paused and started again. The key at the bottom right shows how far
// they are on every page and opens the list, together with the moves and copies PocketOS
// does in the background (news.jobs).
'use strict';

// The named folders of the API (roms, musics, ...) are on SD1.
const cardOf = (root) => (root === 'sd2' ? 'sd2' : 'card');
// {free, total, room} of a card, null when it is not known. room = what uploads may take; an older PocketOS does not say it.
const spaceOf = (r) => (r && r.total > 0 ? { free: r.free, total: r.total, room: r.room == null ? Math.max(0, r.free - 64 * 1048576) : r.room } : null);

const UP = {
  list: [], srv: [], active: 0, MAX: 2, told: {}, turn: Promise.resolve(),
  init() { $('upkey').onclick = () => this.show(); addEventListener('beforeunload', (e) => { if (this.list.some((j) => /up|wait|pause/.test(j.st))) { e.preventDefault(); e.returnValue = ''; } }); },
  where: (j) => [CARD[j.root] || j.root, ...(j.path ? j.path.split('/') : [])].join(' › '),
  // items: [{file, dir}], dir = its folder inside what was picked or dropped
  async add(items, root, at) {
    const vis = items.filter((it) => !join(it.dir, it.file.name).split('/').some((x) => x.startsWith('.')));
    if (!vis.length) { toast(items.length ? 'Only hidden files in there' : 'Nothing to upload'); return; }
    return this.next(() => this.weigh(vis, root, at)); // one after the other: the second one counts the first
  },
  next(fn) { return (this.turn = this.turn.then(fn).catch(oops)); },
  // Bytes that are still on their way to a card from this page.
  due: (card) => UP.list.reduce((a, j) => a + (cardOf(j.root) !== card || !/up|wait|pause/.test(j.st) ? 0 : j.size - (j.st === 'up' ? j.sent : 0)), 0),
  // The same with what PocketOS copies there and what other browsers send.
  dueAll(card) {
    const mine = (s) => s.kind === 'upload' && this.list.some((j) => j.st === 'up' && j.root === s.root && j.name === s.name && j.size === s.total);
    return this.due(card) + this.srv.reduce((a, s) => a + (s.state === 'active' && cardOf(s.root) === card && !mine(s) ? Math.max(0, s.total - s.bytes) : 0), 0);
  },
  // Does it all fit? Asked before the first byte is sent. No answer, or a card that does not tell its size:
  // go on, PocketOS looks at every file again. A file that replaces one needs its whole size: the old one stays until the end.
  async weigh(l, root, at) {
    let cards = null; if (!P.asleep && !P.down) try { cards = (await api('GET', '/api/roots', undefined, 5000)).roots; } catch (_) { /* then without */ }
    const of = (id) => (cards || []).find((r) => r.id === id), here = cardOf(root), me = of(root), name = CARD[here];
    if (me && me.read_only) { toast(name + ' is read only', { bad: true }); return; }
    const room = (id) => { const s = spaceOf(of(id)); return s ? s.room - this.dueAll(id) : null; }, need = l.reduce((a, it) => a + it.file.size, 0), got = room(here);
    if (got == null || !need || need <= got) return this.take(l, root, at);
    const nb = (s) => s.replace(' ', '\u00a0'), other = here === 'card' ? 'sd2' : 'card', o = of(other), there = o && o.available && !o.read_only ? room(other) : null, fit = [], n = l.length;
    let sum = 0; for (const it of l) if (sum + it.file.size <= got) { sum += it.file.size; fit.push(it); }
    const way = there != null && need <= there ? 'other' : fit.length ? 'some' : '';
    dialog((close) => ({ title: 'Not enough room on ' + name, body: [
      h('p', { class: 'wrap' }, (n === 1 ? l[0].file.name + ' needs ' : count(n, 'file') + ' need ') + nb(fmtS(need, true)) + '. ' + name + (got <= 0 ? ' is full' : ' has ' + nb(fmtS(got)) + '\u00a0free') + (this.dueAll(here) ? ' after the other uploads.' : '.')),
      way === 'some' ? null : h('p', { class: 'muted' }, way ? CARD[other] + ' has ' + nb(fmtS(spaceOf(o).free - this.dueAll(other))) + '\u00a0free.' : 'Delete something on ' + name + ' to make room.')],
    foot: way ? [cancel(close), btn(way === 'other' ? 'Upload to ' + CARD[other] : 'Upload ' + fit.length.toLocaleString('en') + ' that fit' + (fit.length === 1 ? 's' : ''), 'pri', '', () => {
      close();
      this.next(() => this.take(way === 'other' ? l : fit, way === 'other' ? other : root, at, way === 'other' ? count(n, 'file') + ' to upload to ' + CARD[other] : count(fit.length, 'file') + ' to upload, ' + (n - fit.length).toLocaleString('en') + ' left out'));
    })] : [cancel(close, 'Close')] }));
  },
  // told: said on screen, when it goes another way than it was picked. The folder is made where it is missing.
  async take(vis, root, at, told) {
    const dirs = new Set();
    for (const it of vis) { const p = it.dir ? it.dir.split('/') : []; for (let i = 1; i <= p.length; i++) dirs.add(p.slice(0, i).join('/')); }
    if (told && at) for (const [i, name] of at.split('/').entries()) try { await api('POST', '/api/mkdir', { root, path: at.split('/').slice(0, i).join('/'), name }); } catch (e) { if (e.message !== 'exists') { oops(e); return; } }
    try { for (const d of [...dirs].sort((a, b) => a.split('/').length - b.split('/').length)) await api('POST', '/api/mkdir', { root, path: join(at, dirOf(d)), name: base(d) }).catch((e) => { if (e.message !== 'exists') throw e; }); } catch (e) { oops(e); return; }
    for (const it of vis) this.list.push({ file: it.file, name: it.file.name, root, path: join(at, it.dir), size: it.file.size, sent: 0, st: 'wait' });
    if (told) toast(told); else say(count(vis.length, 'file') + ' to upload');
    this.pump();
  },
  pump() {
    while (this.active < this.MAX && S.csrf && !P.asleep && !P.down) { const up = this.list.filter((x) => x.st === 'up').map(this.spot), j = this.list.find((x) => x.st === 'wait' && !(x.not > Date.now()) && !up.includes(this.spot(x))); if (!j) break; this.send(j); }
    this.draw();
  },
  // Two files for the same place go one after the other: the second one is asked about.
  spot: (j) => (j.root + '/' + join(j.path, j.name)).toLowerCase(),
  again(j, ms) { j.st = 'wait'; j.not = Date.now() + ms; setTimeout(() => this.pump(), ms + 100); },
  // Asked first: a refusal in the middle of the PUT only shows as a lost connection.
  // j.turn: a file that was paused and started again meanwhile belongs to the newer turn, the older one lets go.
  async send(j) {
    const turn = j.turn = (j.turn || 0) + 1, mine = () => j.st === 'up' && j.turn === turn;
    this.active++; j.st = 'up'; j.sent = 0; j.t0 = performance.now(); j.err = '';
    let err = '';
    try { await api('GET', '/api/upload/check?' + q({ root: j.root, path: j.path, name: j.name, size: j.size, overwrite: j.over ? 1 : 0 }), undefined, 15000); if (mine()) { err = await this.put(j); if (err === 'network_error' || err === 'cancelled') j.cut = 1; } } catch (e) { err = e.message; }
    // An earlier try was cut off, maybe after its last byte: a whole file of this size, which was not there then, is ours.
    if (err === 'exists' && j.cut && mine()) try { const d = await api('GET', '/api/files?' + q({ root: j.root, path: j.path }), undefined, 15000); if (d.entries.some((e) => !e.dir && e.name === j.name && e.size === j.size)) err = ''; } catch (_) { /* then it is asked */ }
    if (err === 'network_error' && mine()) try { await j.file.slice(0, 1).arrayBuffer(); } catch (_) { err = 'file_changed'; }
    this.active--;
    if (mine()) {
      if (!err) { j.st = 'done'; j.sent = j.size; }
      else if (err === 'too_many_uploads' || err === 'rate_limited') this.again(j, 1500);
      else if (P.asleep || P.down || !S.csrf || err === 'unauthorized') j.st = 'pause';
      else if (err === 'network_error' && !j.tried) { j.tried = 1; this.again(j, 2500); tick(); }
      else if (err === 'exists' && !j.over) j.st = 'exists';
      else { j.st = 'fail'; j.err = err === 'exists' ? 'is_folder' : err; }
    }
    if (!this.left() && this.list.length) say(this.sum().text);
    this.pump();
  },
  put(j) {
    return new Promise((ok) => {
      const x = new XMLHttpRequest(); j.xhr = x;
      x.open('PUT', '/api/upload?' + q({ root: j.root, path: j.path, name: j.name, overwrite: j.over ? 1 : null }));
      x.setRequestHeader('X-CSRF-Token', S.csrf); x.setRequestHeader('Content-Type', 'application/octet-stream');
      x.upload.onprogress = (e) => { j.sent = Math.min(e.loaded, j.size); this.soon(); };
      const end = (e) => { j.xhr = null; ok(e); };
      x.onload = () => { let r = {}; try { r = JSON.parse(x.responseText); } catch (_) { /* */ } if (x.status === 401) lockedOut(); end(x.status === 201 ? '' : r.error || 'http_' + x.status); };
      x.onerror = () => end('network_error'); x.onabort = () => end('cancelled');
      x.send(j.file);
    });
  },
  pause() { for (const j of this.list) { if (j.st === 'up' || j.st === 'wait') { j.st = 'pause'; if (j.xhr) j.xhr.abort(); } } this.draw(); },
  resume() { for (const j of this.list) if (j.st === 'pause') this.fresh(j); this.pump(); },
  fresh(j) { j.st = 'wait'; j.tried = 0; j.not = 0; j.err = ''; },
  // Every one that failed, from its beginning. Files that are already there are not touched: replaceAll() is for those.
  retry(l) { for (const j of l || this.list) if (j.st === 'fail') this.fresh(j); this.pump(); },
  replaceAll(l) { for (const j of l) if (j.st === 'exists') { j.over = 1; this.fresh(j); } this.pump(); },
  // All of them leave the list before the next one may start.
  drop(l) { const out = new Set(l); this.list = this.list.filter((x) => !out.has(x)); for (const j of l) { j.st = 'gone'; if (j.xhr) j.xhr.abort(); } this.pump(); },
  // Still to do, "2 of 5".
  left() {
    const n = this.list.length, open = this.list.filter((j) => j.st !== 'done').length, srv = this.srv.filter((j) => j.state === 'active').length;
    return open ? n - open + ' of ' + n : srv ? String(srv) : '';
  },
  sum() {
    const by = (s) => this.list.filter((j) => s.includes(j.st)), n = this.list.length, done = by(['done']).length, fail = by(['fail']).length, need = fail + by(['exists']).length, run = by(['up', 'wait', 'pause']);
    const total = this.list.reduce((a, j) => a + j.size, 0), sent = this.list.reduce((a, j) => a + (j.st === 'done' ? j.size : j.st === 'up' ? j.sent : 0), 0);
    const up = by(['up']), secs = up.length ? (performance.now() - Math.min(...up.map((j) => j.t0))) / 1000 : 0, speed = secs > 2 ? up.reduce((a, j) => a + j.sent, 0) / secs : 0, rest = run.reduce((a, j) => a + j.size - (j.st === 'up' ? j.sent : 0), 0), min = speed ? rest / speed / 60 : 0;
    return { p: pct(sent, total), need, run: run.length, text: run.length ? [done + ' of ' + n + ' done', need ? need + (need === 1 ? ' needs you' : ' need you') : '', speed ? 'about ' + (min < 1 ? 'a minute' : fmtM(min * 60 + 59)) + ' left' : ''].filter(Boolean).join(' · ') : done + ' uploaded' + (need ? ', ' + need + (fail === need ? ' failed' : ' not done') : '') };
  },
  soon() { if (!this.t) this.t = setTimeout(() => { this.t = 0; this.draw(); }, 300); },
  // A folder can hold thousands of files: then only the first of them are drawn, what needs you and what runs before the rest.
  rows() {
    if (this.list.length <= 200) return this.list;
    const at = { fail: 0, exists: 0, up: 1, wait: 2, pause: 2, done: 3 }, by = [[], [], [], []];
    for (const j of this.list) by[at[j.st]].push(j);
    return by.flat().slice(0, 200);
  },
  jobs() { return this.srv.filter((j) => j.kind !== 'upload' && j.state === 'active'); },
  draw() { this.key(); if (this.paint) this.paint(); if (this.onDraw) this.onDraw(); },
  // The key at the bottom right, only while there is something to show.
  key() {
    const b = $('upkey'), n = this.list.length, jobs = this.jobs(), s = this.sum(), on = !!(n || jobs.length), run = s.run, off = run && (P.asleep || P.down);
    document.body.classList.toggle('hasup', on); b.hidden = !on; if (!on) { b.k = ''; return; }
    const st = run ? (off ? 'pause' : 'up') : s.need ? 'need' : jobs.length ? 'job' : 'done', done = this.list.filter((j) => j.st === 'done').length;
    const t = { up: done + ' of ' + n, pause: 'Paused', need: s.need + (s.need === 1 ? ' needs you' : ' need you'), job: jobs[0] && (jobs[0].kind === 'move' ? 'Moving' : 'Copying'), done: n + ' uploaded' }[st], k = st + t;
    if (b.k !== k) { b.k = k; b.className = 'upkey ' + st; b.setAttribute('aria-label', 'Uploads: ' + t); put(b, ic({ pause: 'moon', need: 'warn', done: 'check', job: 'copy' }[st] || 'upload'), h('span', { class: 'num' }, t), h('i', { class: 'fillup' })); }
    const j = jobs[0]; b.lastChild.style.width = (st === 'up' || st === 'pause' ? s.p : st === 'job' ? pct(j.bytes, j.total) : 0) + '%';
  },
  // News names only what still runs: a move or copy started here that is not in it is over, and how it ended is in the history.
  tell(id, fn) { this.told[id] = fn; setTimeout(() => this.seen(), 600); },
  seen() {
    const over = Object.keys(this.told).filter((id) => !this.srv.some((j) => String(j.id) === id));
    if (over.length) api('GET', '/api/uploads').then((r) => {
      for (const id of over) {
        const f = this.told[id], j = r.history.find((x) => String(x.id) === id); if (!f || r.active.some((x) => String(x.id) === id)) continue;
        if (!j) { delete this.told[id]; continue; } // so long ago that it is not kept
        delete this.told[id]; if (j.state === 'done') f(); else if (j.state === 'failed') toast(j.name + ': ' + errText(j.error, CARD[j.root]), { bad: true });
        if (onPage('files')) FX.load();
      }
    }).catch(() => {});
    this.draw();
  },
};

// The list, on top of whatever page is open.
UP.show = () => {
  if (UP.paint) UP.paint(); // one that was closed lets go here
  if (UP.paint) return;
  const sum = h('p', { class: 'muted num' }), all = h('div', { class: 'bar blue', role: 'progressbar', 'aria-label': 'All uploads', 'aria-valuemin': '0', 'aria-valuemax': '100' }, h('i')), list = h('ul', { class: 'list up' });
  const clear = btn('Clear finished', '', '', () => { UP.list = UP.list.filter((j) => j.st !== 'done'); UP.pump(); });
  const stop = btn('Cancel all', '', '', () => { const l = UP.list.filter((j) => /up|wait|pause/.test(j.st)); confirm2('Cancel ' + count(l.length, 'upload') + '?', 'Files that are already on the card stay there.', 'Cancel uploads', async () => { UP.drop(l.filter((j) => /up|wait|pause/.test(j.st))); UP.show(); }); });
  const again = btn('Try all again', '', '', () => UP.retry());
  const over = btn('Replace all', '', '', () => { const l = UP.list.filter((j) => j.st === 'exists'); confirm2('Replace ' + count(l.length, 'file') + '?', (l.length === 1 ? 'The file' : 'The files') + ' with the same name on the card will be overwritten. This cannot be undone.', 'Replace', async () => { UP.replaceAll(l); UP.show(); }); });
  const none = h('p', { class: 'muted' }, 'Nothing is uploading.');
  const LINE = { wait: 'Waiting', done: 'Done', exists: 'Already there', pause: 'Paused. PocketOS is asleep.' };
  let key = '';
  const paint = UP.paint = () => {
    if (!list.isConnected) { if (UP.paint === paint) UP.paint = null; return; }
    const srv = UP.jobs(), s = UP.sum(), rows = UP.rows();
    none.hidden = !!(UP.list.length || srv.length); clear.hidden = !UP.list.some((j) => j.st === 'done'); stop.hidden = !s.run; again.hidden = !UP.list.some((j) => j.st === 'fail'); over.hidden = !UP.list.some((j) => j.st === 'exists');
    const k = UP.list.length + rows.map((j) => j.st + j.name + j.err).join() + '|' + srv.map((j) => j.id).join() + P.down;
    if (k !== key) {
      const f = document.activeElement, was = f && list.contains(f) ? f.of : null;
      key = k; sum.hidden = !UP.list.length;
      put(list, srv.map((j) => (j.el = h('li', { class: 'row' }, h('span', { class: 'name' }, spin(), h('span', { class: 'grow' }, h('span', { class: 't el' }, (j.kind === 'move' ? 'Moving ' : 'Copying ') + j.name), h('span', { class: 's el num' }), bar(0, 'blue'))), h('span', { class: 'row-actions' }, ibtn('Cancel ' + j.name, 'x', 'quiet', () => api('DELETE', '/api/uploads/' + j.id).catch(oops)))))),
        rows.map((j) => {
          const act = j.st === 'fail' ? btn('Try again', 'tryk', 'redo', () => UP.retry([j]), { 'aria-label': 'Try again: ' + j.name }) : j.st === 'exists' ? btn('Replace', '', '', () => UP.replaceAll([j]), { 'aria-label': 'Replace: ' + j.name }) : null, off = j.st === 'done' ? null : ibtn((/up|wait|pause/.test(j.st) ? 'Cancel ' : 'Remove ') + j.name, 'x', 'quiet', () => UP.drop([j]));
          if (act) act.of = [j, j.st]; if (off) off.of = [j, 'x'];
          return (j.el = h('li', { class: 'row' }, h('span', { class: 'name', title: UP.where(j) }, j.st === 'up' ? spin() : ic({ done: 'check', wait: 'clock', pause: 'moon' }[j.st] || 'warn'), h('span', { class: 'grow' }, h('span', { class: 't el' }, j.name),
            h('span', { class: 's el num' + (j.st === 'fail' ? ' bad' : '') }, j.st === 'fail' ? (j.err === 'no_space' ? 'No room on ' + CARD[cardOf(j.root)] : errText(j.err)) : j.st === 'pause' && !P.asleep ? "Paused. Can't reach PocketOS." : LINE[j.st] || ''), j.st === 'up' ? bar(0, 'blue') : null)),
          h('span', { class: 'row-actions' }, act, off)));
        }), rows.length < UP.list.length ? h('li', { class: 'muted num' }, 'And ' + (UP.list.length - rows.length).toLocaleString('en') + ' more') : null);
      if (was) { const b = [...list.querySelectorAll('button')].find((x) => x.of && x.of[0] === was[0] && x.of[1] === was[1]); if (b) b.focus({ preventScroll: true }); }
    }
    for (const j of [...rows, ...srv]) {
      const b = j.el && j.el.querySelector('.bar i'); if (!b) continue;
      const got = j.file ? j.sent : j.bytes, of = j.file ? j.size : j.total;
      b.style.width = pct(got, of) + '%'; j.el.querySelector('.s').textContent = fmtB(got) + ' of ' + fmtB(of);
    }
    all.hidden = !UP.left(); sum.textContent = s.text; all.firstChild.style.width = s.p + '%'; all.setAttribute('aria-valuenow', Math.round(s.p));
    // A key that went away takes the focus with it: then Close has it, never another file's key.
    const a = document.activeElement; if (LAY[LAY.length - 1] === me && (!a || a === document.body || (me.node.contains(a) && !a.offsetParent))) me.node.querySelector('[data-close]').focus({ preventScroll: true });
  };
  const me = dialog((close) => ({ title: 'Uploads', sheet: true, cls: 'upd', body: [h('div', { class: 'uphead' }, h('div', { class: 'upsum' }, sum, h('div', { class: 'row-actions' }, over, again)), all), none, list], foot: [clear, stop, cancel(close, 'Close')] }));
  me.o.closed = () => { if ($('upkey').hidden) { const t = $('view').querySelector('h1'); if (t) { t.tabIndex = -1; me.o.back = t; } } };
  paint();
};
// An old address: the list opens over the page before.
PAGES.uploads = () => { history.replaceState(null, '', S.before && !/^#\/uploads/.test(S.before) ? S.before : '#/home'); route(true); UP.show(); };

// Dropped files and folders -> [{file, dir}]. webkitGetAsEntry must be read during the drop, before any await.
async function dropped(dt) {
  const es = [...(dt.items || [])].map((i) => (i.webkitGetAsEntry ? i.webkitGetAsEntry() : null)).filter(Boolean), out = [];
  if (!es.length) return [...(dt.files || [])].map((file) => ({ file, dir: '' }));
  const walk = async (e, dir) => {
    if (e.isFile) { try { out.push({ file: await new Promise((ok, no) => e.file(ok, no)), dir }); } catch (_) { /* unreadable */ } return; }
    const r = e.createReader();
    for (;;) { const some = await new Promise((ok, no) => r.readEntries(ok, no)).catch(() => []); if (!some.length) break; for (const c of some) await walk(c, join(dir, e.name)); }
  };
  for (const e of es) await walk(e, '');
  return out;
}
