// SPDX-License-Identifier: AGPL-3.0-only
// Uploads: two transfers at a time, folders with their structure (hidden names
// skipped), asleep = paused and started again. The page lists them, and the
// moves and copies PocketOS does in the background (news.jobs).
'use strict';

const UP = {
  list: [], srv: [], active: 0, MAX: 2, told: {},
  init() { addEventListener('beforeunload', (e) => { if (this.active) { e.preventDefault(); e.returnValue = ''; } }); },
  where: (j) => [CARD[j.root] || j.root, ...(j.path ? j.path.split('/') : [])].join(' › '),
  // items: [{file, dir}], dir = its folder inside what was picked or dropped
  async add(items, root, at) {
    const vis = items.filter((it) => !join(it.dir, it.file.name).split('/').some((x) => x.startsWith('.')));
    if (!vis.length) { toast(items.length ? 'Only hidden files in there' : 'Nothing to upload'); return; }
    const dirs = new Set();
    for (const it of vis) { const p = it.dir ? it.dir.split('/') : []; for (let i = 1; i <= p.length; i++) dirs.add(p.slice(0, i).join('/')); }
    try { for (const d of [...dirs].sort((a, b) => a.split('/').length - b.split('/').length)) await api('POST', '/api/mkdir', { root, path: join(at, dirOf(d)), name: base(d) }).catch((e) => { if (e.message !== 'exists') throw e; }); } catch (e) { oops(e); return; }
    for (const it of vis) this.list.push({ file: it.file, name: it.file.name, root, path: join(at, it.dir), size: it.file.size, sent: 0, st: 'wait' });
    toast(count(vis.length, 'file') + ' to upload', { key: ['Show', () => go('#/uploads')] });
    this.pump();
  },
  pump() {
    while (this.active < this.MAX && !P.asleep && !P.down) { const j = this.list.find((x) => x.st === 'wait' && !(x.not > Date.now())); if (!j) break; this.send(j); }
    this.draw();
  },
  // Asked first: a refusal in the middle of the PUT only shows as a lost connection.
  async send(j) {
    this.active++; j.st = 'up'; j.sent = 0; j.t0 = performance.now(); j.err = '';
    let err = '';
    try { await api('GET', '/api/upload/check?' + q({ root: j.root, path: j.path, name: j.name, size: j.size, overwrite: j.over ? 1 : 0 }), undefined, 15000); if (j.st === 'up') err = await this.put(j); } catch (e) { err = e.message; }
    this.active--;
    if (j.st === 'up') {
      if (!err) { j.st = 'done'; j.sent = j.size; }
      else if (err === 'too_many_uploads' || err === 'rate_limited') { j.st = 'wait'; j.not = Date.now() + 1500; setTimeout(() => this.pump(), 1600); }
      else if (P.asleep || P.down) j.st = 'pause';
      else if (err === 'network_error' && !j.again) { j.again = 1; j.st = 'wait'; j.not = Date.now() + 2500; setTimeout(() => this.pump(), 2600); tick(); }
      else { j.st = err === 'exists' ? 'exists' : 'fail'; j.err = err; }
    }
    if (!this.left() && this.list.length && !onPage('uploads')) { const s = this.sum(); toast(s.text, s.need ? { bad: true, key: ['Show', () => go('#/uploads')] } : {}); }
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
  resume() { for (const j of this.list) if (j.st === 'pause') { j.st = 'wait'; j.again = 0; } this.pump(); },
  drop(j) { j.st = 'gone'; if (j.xhr) j.xhr.abort(); this.list = this.list.filter((x) => x !== j); this.pump(); },
  // What the rail says: still to do, "2 of 5".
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
  draw() { navs(); if (onPage('uploads') && PAGES.uploads.paint) PAGES.uploads.paint(); },
  // News names only what still runs: a move or copy started here that is not in it is over, and how it ended is in the history.
  tell(id, fn) { this.told[id] = fn; setTimeout(() => this.seen(), 600); },
  seen() {
    const over = Object.keys(this.told).filter((id) => !this.srv.some((j) => String(j.id) === id));
    if (over.length) api('GET', '/api/uploads').then((r) => {
      for (const id of over) {
        const f = this.told[id], j = r.history.find((x) => String(x.id) === id); if (!f || !j) continue;
        delete this.told[id]; if (j.state === 'done') f(); else if (j.state === 'failed') toast(j.name + ': ' + errText(j.error, CARD[j.root]), { bad: true });
        if (onPage('files')) FX.load();
      }
    }).catch(() => {});
    this.draw();
  },
};

PAGES.uploads = (v) => {
  const sum = h('p', { class: 'muted num' }), all = h('div', { class: 'bar blue', role: 'progressbar', 'aria-label': 'All uploads', 'aria-valuemin': '0', 'aria-valuemax': '100' }, h('i')), list = h('ul', { class: 'list up' });
  const items = () => [['Clear finished', 'check', () => { UP.list = UP.list.filter((j) => j.st !== 'done'); UP.pump(); }], ['Cancel all', 'x', () => { for (const j of UP.list.slice()) if (j.st !== 'done') UP.drop(j); }, 'bad']];
  const LINE = { wait: 'Waiting', done: 'Done', exists: 'Already there', pause: 'Paused. PocketOS is asleep.' };
  let key = '';
  PAGES.uploads.paint = () => {
    if (!v.isConnected) { PAGES.uploads.paint = null; return; }
    const srv = UP.srv.filter((j) => j.kind !== 'upload' && j.state === 'active'), s = UP.sum();
    if (!UP.list.length && !srv.length) { if (key !== 'none') { key = 'none'; put(v, head('Uploads'), empty('upload', 'Nothing is uploading', 'Files you send to PocketOS are listed here.', link('Go to files', 'pri', '', '#/files'))); } return; }
    const k = UP.list.map((j) => j.st + j.name + j.err).join() + '|' + srv.map((j) => j.id).join() + P.down;
    if (k !== key) {
      const f = document.activeElement, fl = f && list.contains(f) ? f.getAttribute('aria-label') || f.textContent : null;
      if (!key || key === 'none') put(v, head('Uploads', more('uploads', items)), sum, all, list);
      key = k; sum.hidden = !UP.list.length;
      put(list, srv.map((j) => (j.el = h('li', { class: 'row' }, h('span', { class: 'name' }, spin(), h('span', { class: 'grow' }, h('span', { class: 't el' }, (j.kind === 'move' ? 'Moving ' : 'Copying ') + j.name), h('span', { class: 's el num' }), bar(0, 'blue'))), h('span', { class: 'row-actions' }, ibtn('Cancel ' + j.name, 'x', 'quiet', () => api('DELETE', '/api/uploads/' + j.id).catch(oops)))))),
        UP.list.map((j) => {
          const act = j.st === 'fail' ? btn('Try again', '', '', () => { j.st = 'wait'; j.again = 0; UP.pump(); }) : j.st === 'exists' ? btn('Replace', '', '', () => { j.over = 1; j.st = 'wait'; UP.pump(); }) : null;
          return (j.el = h('li', { class: 'row' }, h('span', { class: 'name', title: UP.where(j) }, j.st === 'up' ? spin() : ic({ done: 'check', wait: 'clock', pause: 'moon' }[j.st] || 'warn'), h('span', { class: 'grow' }, h('span', { class: 't el' }, j.name),
            h('span', { class: 's el num' + (j.st === 'fail' ? ' bad' : '') }, j.st === 'fail' ? errText(j.err, CARD[j.root]) : j.st === 'pause' && !P.asleep ? "Paused. Can't reach PocketOS." : LINE[j.st] || ''), j.st === 'up' ? bar(0, 'blue') : null)),
          h('span', { class: 'row-actions' }, act, j.st === 'done' ? null : ibtn((/up|wait|pause/.test(j.st) ? 'Cancel ' : 'Remove ') + j.name, 'x', 'quiet', () => UP.drop(j)))));
        }));
      if (fl) { const b = [...list.querySelectorAll('button')].find((x) => (x.getAttribute('aria-label') || x.textContent) === fl) || list.querySelector('button'); if (b) b.focus(); }
    }
    for (const j of [...UP.list, ...srv]) {
      const b = j.el && j.el.querySelector('.bar i'); if (!b) continue;
      const got = j.file ? j.sent : j.bytes, of = j.file ? j.size : j.total;
      b.style.width = pct(got, of) + '%'; j.el.querySelector('.s').textContent = fmtB(got) + ' of ' + fmtB(of);
    }
    all.hidden = !UP.left(); sum.textContent = s.text; all.firstChild.style.width = s.p + '%'; all.setAttribute('aria-valuenow', Math.round(s.p));
  };
  PAGES.uploads.paint();
};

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
