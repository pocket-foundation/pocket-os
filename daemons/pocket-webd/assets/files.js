// SPDX-License-Identifier: AGPL-3.0-only
// Files: the card's folders. A song or a video opens with its folder as what
// plays, a photo in the viewer, a book in the reader, a text file read only.
// Upload, new folder, rename, move, copy, delete, download, select several.
'use strict';

const FICON = { photo: 'image', music: 'music', video: 'video', book: 'book', zip: 'zip' };
const TEXT_MAX = 512 * 1024, FSORT = [['name', 'Sort by name'], ['size', 'Sort by size'], ['newest', 'Newest first']];
const FX = {
  root: 'card', path: '', list: [], sel: null, last: '', view_: '',
  href: (root, path) => '#/files/' + root + (path ? '/' + enc(path) : ''),
  at: (n) => join(FX.path, n),
  where: (root, path) => base(path) || CARD[root] || root,
  sort: () => store.get('fsort', 'name'),
  // As the handheld sorts (folders first), so what plays is in the order shown (PLAYDIR gets the same word).
  order(l) { const s = this.sort(); return l.slice().sort((a, b) => b.dir - a.dir || (a.dir ? 0 : s === 'size' ? b.size - a.size : s === 'newest' ? b.mtime - a.mtime : 0)); }, // the server's order is by name
  open(f) {
    const p = this.at(f.name), k = f.dir ? 'dir' : kindOf(f.name);
    if (k === 'dir') go(this.href(this.root, p));
    else if (k === 'music' || k === 'video') openMedia(this.root, p, this.sort(), { kind: 'Folder', name: this.where(this.root, this.path), page: this.href(this.root, this.path) });
    else if (k === 'photo') this.view(f.name);
    else if (k === 'book' || (ext(f.name) === 'txt' && /^books(\/|$)/.test(this.path))) BK.open(this.root, p);
    else if (k === 'text') go(this.href(this.root, p) + '?view');
    else dialog((close) => ({ title: "Can't open this here", body: h('p', { class: 'muted wrap' }, f.name + (f.size ? ' · ' + fmtB(f.size) : '')), foot: [cancel(close), btn('Download', 'pri', '', () => { close(); save(this.root, p); })] }));
  },
  menu(f) {
    const p = this.at(f.name), k = kindOf(f.name), rw = !this.ro;
    return [f.dir ? null : ['Download', 'download', () => save(this.root, p)], f.dir || k === 'music' ? ['Add to playlist', 'plus', () => ML.addTo(null, { root: this.root, path: p })] : null, rw ? ['Rename', 'edit', () => this.rename(f)] : null, rw ? ['Move', 'move', () => this.move('move', [f])] : null, ['Copy', 'copy', () => this.move('copy', [f])], ...(rw ? ['-', ['Delete', 'trash', () => this.del([f]), 'bad']] : [])];
  },
  // Said where a key of the keyboard or a drop asks for what the card can't do.
  no() { if (this.ro) toast(CARD[cardOf(this.root)] + ' is read only', { bad: true }); return this.ro; },
  rename(f) {
    if (this.no()) return;
    askName('Rename', f.name, 'New name', 'Rename', async (n) => { if (n !== f.name) { await api('POST', '/api/rename', { root: this.root, path: this.at(f.name), name: n }); toast('Renamed'); this.load(); } },
      (n) => (n !== f.name && this.list.some((x) => x.name.toLowerCase() === n.toLowerCase() && x !== f) ? ERR.exists : ''));
  },
  mkdir(root, path, then) { askName('New folder', '', 'Name of the folder', 'Create', async (n) => { await api('POST', '/api/mkdir', { root, path, name: n }); then(n); }); },
  del(l) {
    if (this.no()) return;
    confirm2(l.length === 1 ? 'Delete ' + l[0].name + '?' : 'Delete ' + l.length + ' items?', 'This cannot be undone.', 'Delete', async () => {
      const [root, path] = [this.root, this.path]; let n = 0, err = null;
      if (l.length > 5) toast('Deleting ' + l.length + ' items');
      for (let i = 0; i < l.length; i += 100) try { const r = await api('POST', '/api/delete', { root, paths: l.slice(i, i + 100).map((f) => join(path, f.name)) }); n += r.deleted; if (r.error) err = new Error(r.error); } catch (e) { err = e; break; }
      if (err && err.message === 'unauthorized') return;
      if (onPage('files') && this.root === root && this.path === path) { this.pick(null); await this.load(); }
      if (!err) toast('Deleted ' + (l.length === 1 ? l[0].name : n + ' items')); else if (l.length === 1) oops(err); else toast('Deleted ' + n + ' of ' + l.length + '. ' + errText(err.message), { bad: true });
    });
  },
  // ---- move and copy: the two cards, the folders of a place, a new folder there
  move(op, l) {
    const from = { root: this.root, path: this.path }, word = op === 'move' ? 'Move' : 'Copy', things = l.length === 1 ? '1 item' : l.length + ' items';
    let root = from.root, path = from.path, no = 0;
    dialog((close) => {
      const body = h('div', { class: 'pick' }), key = btn(word + ' here', 'pri', '', () => { close(); run(); });
      const paint = async () => {
        const n = ++no, parts = path ? path.split('/') : [], hop = (r, p) => () => { root = r; path = p; paint(); }; let d = null;
        try { d = await api('GET', '/api/files?' + q({ root, path })); } catch (e) { if (e.message === 'unauthorized') return; }
        if (n !== no) return;
        const inside = l.some((f) => f.dir && root === from.root && (path + '/').startsWith(join(from.path, f.name) + '/')), dirs = d ? d.entries.filter((e) => e.dir) : [], f = body.contains(document.activeElement);
        key.disabled = !d || inside || (root === from.root && path === from.path) || d.writable === false;
        put(body, this.cards.length > 1 ? seg('Card', this.cards.map((c) => [c.id, CARD[c.id]]), root, (k) => hop(k, '')()) : null,
          h('div', { class: 'head' }, h('nav', { class: 'crumbs', 'aria-label': 'Folder' }, [CARD[root], ...parts].map((p, i, a) => [i ? ic('right') : null, h('button', { type: 'button', 'aria-current': i === a.length - 1 ? 'page' : null, onclick: hop(root, parts.slice(0, i).join('/')) }, p)])), ibtn('New folder here', 'plus', 'quiet', () => this.mkdir(root, path, (x) => { path = join(path, x); paint(); }))),
          h('div', { class: 'menu' }, !d ? h('p', { class: 'bad' }, "Couldn't open this folder") : dirs.length ? dirs.map((e) => h('button', { type: 'button', onclick: hop(root, join(path, e.name)) }, ic('folder'), h('span', { class: 'el grow' }, e.name), ic('right'))) : h('p', { class: 'muted' }, 'No folders in here')));
        if (f) { const b = body.querySelector('.menu button') || key; b.focus(); }
      };
      paint(); return { title: word + ' ' + things, sheet: true, body, foot: [cancel(close), key] };
    });
    // PocketOS looks at all of them first: when one name is taken, none was touched.
    const clash = async (to, names) => {
      let hit = []; try { const there = new Set((await api('GET', '/api/files?' + q({ root: to.root, path: to.path }))).entries.map((x) => x.name.toLowerCase())); hit = names.filter((n) => there.has(n.toLowerCase())); } catch (_) { /* then without the name */ }
      toast((hit.length > 1 ? hit.length + ' of them are' : hit.length ? hit[0] + ' is' : 'That name is') + ' already in ' + this.where(to.root, to.path) + '. Nothing was ' + (op === 'move' ? 'moved' : 'copied') + '.', { bad: true });
    };
    const run = async () => {
      const to = { root, path }, names = l.map((f) => f.name), did = (r) => {
        const done = r && (r.moved || r.copied) ? (r.moved || r.copied) : names;
        toast((op === 'move' ? 'Moved ' : 'Copied ') + things + ' to ' + this.where(to.root, to.path), op === 'move' ? { undo: async () => { try { const x = await api('POST', '/api/move', { root: to.root, paths: names.map((n) => join(to.path, n)), dest_root: from.root, dest_dir: from.path }); if (x.job) UP.tell(x.job, () => toast('Moved back')); else toast('Moved back'); this.load(); } catch (e) { oops(e); } } } : {}); this.load(); return done; };
      try { const r = await api('POST', '/api/' + op, { root: from.root, paths: names.map((n) => join(from.path, n)), dest_root: to.root, dest_dir: to.path }); this.pick(null); if (r.job) { UP.tell(r.job, did); toast((op === 'move' ? 'Moving ' : 'Copying ') + things, { key: ['Show', () => UP.show()] }); this.load(); } else did(r); } catch (e) { if (e.message === 'exists') await clash(to, names); else if (e.message === 'no_space') toast(errText('no_space', CARD[to.root]), { bad: true }); else oops(e); this.load(); }
    };
  },
  // ---- how much is free: one line in a folder, the card switch at the top of two cards. The numbers come with the
  // folder (load); between two loads only what this page has sent since is taken off, nothing asks for them.
  sent: (j) => (/up|done/.test(j.st) ? j.sent : 0),
  now(card, s) { return Math.max(0, s.free - UP.list.reduce((a, j) => a + (cardOf(j.root) === card ? this.sent(j) - (this.was.get(j) || 0) : 0), 0)); },
  state(s, free) { return !s ? '' : s.room - (s.free - free) <= 0 ? 'full' : free < Math.min(2 * 2 ** 30, s.total / 10) ? 'low' : 'ok'; },
  bar(s, free, due) { const used = Math.min(100, ((s.total - free) / s.total) * 100), i = (p, c) => h('i', { class: c, style: { width: p + '%' } }); return h('span', { class: 'bar', 'aria-hidden': 'true' }, i(used), due ? i(Math.min(100 - used, (due / s.total) * 100), 'new') : null); },
  paintSpace() {
    const el = this.place; if (!el || !el.isConnected || !this.was) return;
    const me = cardOf(this.root), two = !this.path && this.cards.length > 1, ro = this.ro, all = two ? this.cards.map((c) => [c.id, c.id === me ? this.space : spaceOf(c)]) : [];
    const line = (() => {
      if (ro) return [h('span', { class: 'say' }, ic('lock'), h('span', null, h('b', null, 'Read only'), " · Files can't be added or changed"))];
      const s = this.space; if (two || !s) return null;
      const free = this.now(me, s), k = this.state(s, free), due = UP.due(me), t = fmtS(free) + ' free';
      return [this.bar(s, free, k === 'ok' ? due : 0), h('span', { class: 'say' }, k === 'ok' ? null : ic('warn'), h('span', null, ...(k === 'full' ? [h('b', null, 'Full'), ' · Delete something to make room'] : k === 'low' ? [h('b', null, 'Almost full'), ' · ' + t] : [h('b', null, t), due ? ' · ' + fmtS(free - due) + ' after uploads' : ' of ' + fmtB(s.total)])))];
    })();
    let tabs = null;
    if (two) {
      const some = all.some(([, s]) => s);
      tabs = seg('Card', all.map(([id, s]) => {
        const free = s && this.now(id, s), k = this.state(s, free);
        return [id, some ? [h('span', { class: 'l' }, CARD[id], k === 'low' || k === 'full' ? ic('warn') : null, s ? h('span', { class: 'num' }, k === 'full' ? 'Full' : fmtS(free) + ' free') : null), s ? this.bar(s, free) : null] : CARD[id], this.href(id, '')];
      }), me);
      if (some) { tabs.classList.add('cards'); all.forEach(([id, s], i) => { const a = tabs.children[i], free = s && this.now(id, s), k = this.state(s, free); if (k === 'low' || k === 'full') a.classList.add('low'); if (s) a.setAttribute('aria-label', CARD[id] + (k === 'full' ? ', full' : (k === 'low' ? ', almost full, ' : ', ') + fmtS(free) + ' free')); }); }
    }
    const low = line && !ro && this.state(this.space, this.now(me, this.space)) !== 'ok', box = h('div', null, tabs, line ? h('div', { class: 'space num' + (low ? ' low' : '') }, line) : null);
    el.classList.remove('two'); if (el.k === box.innerHTML) return; el.k = box.innerHTML; // an upload draws often, this changes seldom
    const at = [...el.querySelectorAll('a')].indexOf(document.activeElement); put(el, [...box.childNodes]); if (at >= 0 && el.querySelectorAll('a')[at]) el.querySelectorAll('a')[at].focus({ preventScroll: true });
  },
  // ---- select several
  got() { return this.sel ? this.list.filter((f) => this.sel.has(f.name)) : []; },
  all() { return !!this.sel && this.sel.size === this.list.length; },
  pick(set) { this.sel = set; this.asked = !!set && !set.size; this.last = ''; if (this.paint) this.paint(); },
  tick(i, range) {
    const s = this.sel || new Set(), n = this.list[i].name;
    const was = this.last ? this.list.findIndex((f) => f.name === this.last) : -1; // by name: the list may have changed
    if (range && was >= 0) for (let k = Math.min(i, was); k <= Math.max(i, was); k++) s.add(this.list[k].name); else if (s.has(n)) s.delete(n); else s.add(n);
    this.last = n; this.sel = s.size || this.asked ? s : null; this.paint();
  },
  // ---- the photo viewer: arrows / swipe for the next, wheel / pinch / keys to zoom
  view(name) {
    const ph = this.list.filter((f) => !f.dir && kindOf(f.name) === 'photo'), at = (f) => ({ root: this.root, path: this.at(f.name) }); if (!ph.length) return;
    let i = Math.max(0, ph.findIndex((f) => f.name === name)), z = 1, tx = 0, ty = 0;
    const img = h('img', { alt: '', draggable: 'false' }), t = h('span', { class: 'el grow' }), n = h('span', { class: 'num' }), pct_ = h('span', { class: 'num hide-p' }), strip = h('div', { class: 'pstrip' });
    const apply = () => { img.style.transform = 'translate(' + tx + 'px,' + ty + 'px) scale(' + z + ')'; pct_.textContent = Math.round(z * 100) + ' %'; }, zoom = (d) => { z = d ? Math.max(1, Math.min(6, z * d)) : 1; if (z === 1) tx = ty = 0; apply(); };
    const show = (k) => {
      i = (k + ph.length) % ph.length; z = 1; tx = ty = 0; apply(); const f = ph[i]; img.src = '/api/stream?' + q(at(f)); img.alt = t.textContent = f.name; n.textContent = i + 1 + ' of ' + ph.length;
      [...strip.children].forEach((b, x) => (x === i ? b.setAttribute('aria-current', 'true') : b.removeAttribute('aria-current'))); const on = strip.children[i]; if (on) strip.scrollLeft = on.offsetLeft - strip.offsetLeft - strip.clientWidth / 2 + 36;
      if (ph.length > 1) new Image().src = '/api/stream?' + q(at(ph[(i + 1) % ph.length]));
    };
    const many = ph.length > 1, stage = h('div', { class: 'stage' }, img, many ? ibtn('Previous photo', 'left', 'side l', () => show(i - 1)) : null, many ? ibtn('Next photo', 'right', 'side r', () => show(i + 1)) : null), pts = new Map(); let st = null, pinch = 0;
    const gap = () => { const [a, b] = [...pts.values()]; return Math.hypot(a[0] - b[0], a[1] - b[1]); };
    stage.addEventListener('pointerdown', (e) => { if (e.target.closest('button')) return; stage.setPointerCapture(e.pointerId); pts.set(e.pointerId, [e.clientX, e.clientY]); st = { x: e.clientX, y: e.clientY, tx, ty, two: pts.size > 1 }; if (pts.size === 2) pinch = gap() / z; });
    stage.addEventListener('pointermove', (e) => { if (!pts.has(e.pointerId)) return; pts.set(e.pointerId, [e.clientX, e.clientY]); if (pts.size === 2) { z = Math.max(1, Math.min(6, gap() / pinch)); apply(); } else if (z > 1 && st) { tx = st.tx + e.clientX - st.x; ty = st.ty + e.clientY - st.y; apply(); } });
    const up = (e) => { if (!pts.delete(e.pointerId)) return; if (st && !st.two && z === 1 && many) { const d = e.clientX - st.x; if (Math.abs(d) > 60) show(i + (d < 0 ? 1 : -1)); } if (!pts.size) st = null; };
    stage.addEventListener('pointerup', up); stage.addEventListener('pointercancel', (e) => pts.delete(e.pointerId));
    stage.addEventListener('wheel', (e) => { e.preventDefault(); zoom(e.deltaY < 0 ? 1.15 : 1 / 1.15); }, { passive: false }); stage.addEventListener('dblclick', () => zoom(z > 1 ? 0 : 2));
    if (many) put(strip, ph.map((f, k) => lazy(h('button', { type: 'button', 'aria-label': f.name, onclick: () => show(k) }), '/api/stream?' + q(at(f)))));
    const box = h('div', { class: 'phv', role: 'dialog', 'aria-modal': 'true', 'aria-label': 'Photo viewer' }, h('div', { class: 'pbar' }, t, n, ibtn('Zoom out', 'minus', 'quiet hide-p', () => zoom(1 / 1.5)), pct_, ibtn('Zoom in', 'plus', 'quiet hide-p', () => zoom(1.5)), ibtn('Download', 'download', 'quiet', () => save(this.root, this.at(ph[i].name))), ibtn('Close', 'x', 'quiet', () => me.close(), { 'data-close': true })), stage, strip);
    box.addEventListener('keydown', (e) => { const d = { ArrowRight: () => show(i + 1), ArrowLeft: () => show(i - 1), '+': () => zoom(1.5), '=': () => zoom(1.5), '-': () => zoom(1 / 1.5), 0: () => zoom(0) }[e.key]; if (d) { e.preventDefault(); d(); } });
    const me = layer(box); show(i);
  },
};
const canDir = 'webkitdirectory' in HTMLInputElement.prototype && !/iPhone|iPad|Android/.test(navigator.userAgent);
PAGES.files = async (v, parts) => {
  const root = parts[0] && parts[0] !== 'card' ? parts[0] : 'card', path = parts.slice(1).filter(Boolean).join('/');
  if (S.query.has('view')) return textPage(v, root, path);
  if (!FX.roots) FX.roots = (await api('GET', '/api/roots')).roots;
  const known = () => { FX.cards = FX.roots.filter((r) => CARD[r.id] && r.available); }; known();
  Object.assign(FX, { root, path, sel: null, last: '', list: [], ro: false, space: null, was: null, out: false, place: h('div', { class: 'place' + (!path && FX.cards.length > 1 ? ' two' : '') }) });
  const crumbs = [CARD[root] || root, ...(path ? path.split('/') : [])], L = vlist('files'), bot = h('div', { class: 'lay' }), none = h('div'), keys_ = h('div', { class: 'row-actions' });
  const files = h('input', { type: 'file', multiple: true, hidden: true, 'aria-hidden': 'true', onchange: () => { UP.add([...files.files].map((file) => ({ file, dir: '' })), root, path); files.value = ''; } });
  const dirs = h('input', { type: 'file', multiple: true, webkitdirectory: true, hidden: true, 'aria-hidden': 'true', onchange: () => { UP.add([...dirs.files].map((file) => ({ file, dir: dirOf(file.webkitRelativePath || file.name) })), root, path); dirs.value = ''; } });
  const row = (i) => {
    const f = FX.list[i], on = !!FX.sel && FX.sel.has(f.name), now = !f.dir && PL.isFile(root, join(path, f.name)), info = [f.dir ? '' : fmtB(f.size), fmtDay(f.mtime)].filter(Boolean).join(' · '), k = f.dir ? 'folder' : FICON[kindOf(f.name)] || 'file';
    const r = h('li', { class: 'row' + (on ? ' sel' : '') + (now ? ' now' : ''), 'aria-current': now ? 'true' : null }, h('button', { class: 'cb', type: 'button', role: 'checkbox', 'aria-checked': String(on), 'aria-label': 'Select ' + f.name, onclick: (e) => FX.tick(i, e.shiftKey) }, h('i', null, ic('check'))),
      h(f.dir && !FX.sel ? 'a' : 'button', { class: 'name', type: f.dir && !FX.sel ? null : 'button', href: f.dir && !FX.sel ? FX.href(root, join(path, f.name)) : null, onclick: (e) => { if (r.held) { r.held = false; e.preventDefault(); return; } if (FX.sel || e.shiftKey) { e.preventDefault(); FX.tick(i, e.shiftKey); } else if (!f.dir) FX.open(f); } }, ic(k), h('span', null, h('span', { class: 't el' }, now ? [eq(), ' '] : null, f.name), h('span', { class: 's only-p' }, info))),
      h('span', { class: 'r num hm' }, info), more(f.name, () => FX.menu(f)));
    r.f = f.name; let t = 0; r.addEventListener('pointerdown', (e) => { if (e.pointerType === 'mouse' || e.target.closest('.btn,.cb')) return; const y = e.clientY; t = setTimeout(() => { r.held = true; FX.tick(i); }, 500); const off = (x) => { if (x.type === 'pointermove' && Math.abs(x.clientY - y) < 10) return; clearTimeout(t); r.removeEventListener('pointermove', off); }; r.addEventListener('pointermove', off); r.addEventListener('pointerup', off, { once: true }); r.addEventListener('pointercancel', off, { once: true }); });
    r.addEventListener('contextmenu', (e) => { if (r.held) e.preventDefault(); });
    r.addEventListener('keydown', (e) => { if (e.key === 'F2') { e.preventDefault(); FX.rename(f); } else if (e.key === 'Delete' || (e.key === 'Backspace' && e.metaKey)) { e.preventDefault(); FX.del(FX.sel && FX.sel.size ? FX.got() : [f]); } else if (e.key === 'Escape' && FX.sel) FX.pick(null); });
    return r;
  };
  const folderMenu = () => [...(FX.ro ? [] : [canDir ? ['Upload a folder', 'upload', () => dirs.click()] : null, ['New folder', 'plus', () => FX.mkdir(root, path, () => { toast('Folder created'); FX.load(); })], '-']), ...FSORT.map(([k, t]) => [t, FX.sort() === k ? 'check' : '', () => { store.set('fsort', k); FX.list = FX.order(FX.raw); FX.paint(); }])];
  FX.paint = () => {
    const s = FX.sel, at = document.activeElement, li = at && L.el.contains(at) ? at.closest('.row') : null, nth = li ? [...li.querySelectorAll('.cb,.name,.btn')].indexOf(at) : -1; put(keys_, s ? [btn(FX.all() ? 'Select none' : 'Select all', '', '', () => { FX.asked = true; FX.sel = new Set(FX.all() ? [] : FX.list.map((f) => f.name)); FX.paint(); }), btn('Done', '', '', () => FX.pick(null))] : [FX.list.length ? btn('Select', 'only-p', '', () => FX.pick(new Set())) : null, btn('Upload', 'pri', 'upload', () => files.click(), { disabled: FX.ro }), more('this folder', folderMenu)]);
    L.el.classList.toggle('nosel', !s); document.body.classList.toggle('picking', !!s); L.set(FX.list.length, row); if (nth >= 0) for (const [i, x] of L.rows) if (FX.list[i].name === li.f) x.at(-1).querySelectorAll('.cb,.name,.btn')[nth].focus({ preventScroll: true });
    put(none, FX.list.length ? null : empty('folder', 'This folder is empty', FX.ro ? '' : matchMedia('(hover: hover)').matches ? 'Drop files anywhere on this page.' : 'Upload puts files here.')); L.el.hidden = !FX.list.length;
    const got = () => FX.got(), n = s ? s.size : 0;
    put(bot, s ? h('div', { class: 'selbar', role: 'toolbar', 'aria-label': n + ' selected' }, h('b', { class: 'num' }, n + ' selected'), [['Download', 'download', () => { const l = got().filter((f) => !f.dir); if (!l.length) toast('Folders can only be moved or copied'); l.forEach((f, k) => setTimeout(() => save(root, join(path, f.name)), k * 400)); }], ['Move', 'move', () => FX.move('move', got())], ['Copy', 'copy', () => FX.move('copy', got())], ['Delete', 'trash', () => FX.del(got())]].map(([t, i, fn]) => btn(t, '', i, fn, { disabled: !n || (FX.ro && (t === 'Move' || t === 'Delete')), 'aria-label': t }))) : null);
  };
  FX.load = async () => {
    if (!v.isConnected) return; let d;
    // At the top of a card the switch shows both of them, so both are asked.
    const cards = path && !FX.older ? null : api('GET', '/api/roots').then((r) => r.roots).catch(() => null);
    try { d = await api('GET', '/api/files?' + q({ root, path })); } catch (e) {
      if (e.message === 'unauthorized' || !v.isConnected) return;
      // Only a refresh that did not get through (many uploads at once, Wi-Fi away): what is shown stays.
      if (FX.was && !FX.out && /^(rate_limited|network_error)$/.test(e.message)) { if (e.message === 'rate_limited' && !due) due = setTimeout(fresh, 2000); return; }
      FX.out = true; put(keys_); if (e.message !== 'root_unavailable' || root !== 'sd2') { put(v, hd, failed("Couldn't open this folder", e, route)); return; }
      FX.roots = null; put(v, hd, empty('folder', 'SD2 is not inserted', 'Put it back in, or open the other card.', link('Open SD1', 'pri', '', FX.href('card', '')))); return;
    }
    const all = await cards; if (!v.isConnected) return; if (all) { FX.roots = all; known(); }
    FX.older = d.space === undefined; if (FX.older && !all) FX.roots = await api('GET', '/api/roots').then((r) => r.roots).catch(() => FX.roots);
    const own = (FX.roots || []).find((r) => r.id === root);
    FX.ro = d.writable === false; FX.space = d.space === undefined ? spaceOf(own) : spaceOf(d.space); FX.was = new Map(UP.list.map((j) => [j, FX.sent(j)])); // an older PocketOS says it in the list of cards only
    const y = $('main').scrollTop;
    FX.raw = d.entries; FX.list = FX.order(d.entries); if (FX.sel) FX.sel = new Set([...FX.sel].filter((x) => FX.list.some((f) => f.name === x)));
    put(tail, d.truncated ? 'Only the first ' + d.entries.length.toLocaleString('en') + ' are shown.' : ''); FX.paint(); FX.paintSpace(); $('main').scrollTop = y;
  };
  const tail = h('p', { class: 'muted' }), hd = h('div', { class: 'head fhead' }, h('h1', { class: 'sr', tabindex: '-1' }, crumbs[crumbs.length - 1]), h('nav', { class: 'crumbs big', 'aria-label': 'Folder' }, crumbs.map((c, i) => [i ? ic('right') : null, h('a', { href: FX.href(root, crumbs.slice(1, i + 1).join('/')), 'aria-current': i === crumbs.length - 1 ? 'page' : null }, c)])), keys_);
  put(v, hd, FX.place, L.el, none, tail, bot, files, dirs);
  const keys = (e) => {
    if (LAY.length || e.target.closest('input,textarea')) return;
    if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'a' && FX.list.length) { e.preventDefault(); FX.sel = new Set(FX.list.map((f) => f.name)); FX.paint(); }
    else if (e.key === 'Escape' && FX.sel) FX.pick(null);
    else if (e.key === 'Delete' && !e.defaultPrevented && FX.sel && FX.sel.size) { e.preventDefault(); FX.del(FX.got()); }
  };
  document.addEventListener('keydown', keys); S.leave.push(() => { document.removeEventListener('keydown', keys); document.body.classList.remove('picking'); });
  UP.onDraw = () => FX.paintSpace(); S.leave.push(() => { UP.onDraw = null; });
  let due = 0; const fresh = () => { due = 0; if (!FX.out) FX.load(); else if (!LAY.length) route(); };
  await FX.load(); followNow(L); S.leave.push(() => clearTimeout(due));
  S.onNews = (w) => { if (w === 'files' && !due) due = setTimeout(fresh, UP.active ? 1500 : 150); }; // a big upload brings one after the other
  if (FX.view_) { const n = FX.view_; FX.view_ = ''; FX.view(n); }
};
async function textPage(v, root, path) {
  const n = base(path), up = dirOf(path), r = await fetch('/api/stream?' + q({ root, path }), { credentials: 'same-origin', headers: { Range: 'bytes=0-' + (TEXT_MAX - 1) } });
  if (r.status === 401) return lockedOut(); if (!r.ok && r.status !== 416) throw new Error(r.status === 404 ? 'not_found' : 'http_' + r.status);
  const all = +((r.headers.get('Content-Range') || '').split('/')[1] || 0), text = r.status === 416 ? '' : new TextDecoder().decode(await r.arrayBuffer()); if (!v.isConnected) return;
  put(v, back(FX.where(root, up), FX.href(root, up)), head(n, btn('Download', '', 'download', () => save(root, path))), h('pre', { class: 'textview', tabindex: '0', role: 'region', 'aria-label': n + ', read only' }, text), all > TEXT_MAX ? h('p', { class: 'muted' }, 'This is the beginning. Download the file to read all of it.') : null);
}

// Files dropped anywhere on the page while a folder is open (folders keep their structure).
{ let deep = 0, zone = null;
  const show = (on) => { if (on && !zone) { zone = h('div', { class: 'drop' }, h('div', null, ic('upload'), 'Drop to upload to ' + FX.where(FX.root, FX.path))); $('layer').append(zone); } else if (!on && zone) { zone.remove(); zone = null; } };
  const ours = (e) => S.csrf && e.dataTransfer && [...e.dataTransfer.types].includes('Files') && !LAY.length && onPage('files') && !S.query.has('view');
  document.addEventListener('dragenter', (e) => { if (ours(e)) { e.preventDefault(); deep++; show(!FX.ro); } });
  document.addEventListener('dragleave', (e) => { if (ours(e) && --deep <= 0) { deep = 0; show(false); } });
  document.addEventListener('dragover', (e) => { if (e.dataTransfer && [...e.dataTransfer.types].includes('Files')) e.preventDefault(); });
  document.addEventListener('drop', async (e) => { if (!e.dataTransfer || ![...e.dataTransfer.types].includes('Files')) return; e.preventDefault(); const mine = ours(e) && !FX.no(), root = FX.root, path = FX.path; deep = 0; show(false); if (mine) UP.add(await dropped(e.dataTransfer), root, path); });
}
