// SPDX-License-Identifier: AGPL-3.0-only
// The player page, a video's page, and the playlist: a slim panel beside the
// cover on a computer, over the page on a tablet, a tall sheet on the phone.
'use strict';

// ------------------------------------------------------------------ the playlist
// The whole list that plays, whatever its length: only rows in view exist. A row belongs to an item (uid), so nothing
// jumps when the list changes around it. src (optional): a list that is not playing yet: { items, at, pick(i), from, page }.
function plPanel(src) {
  const el = h('ol', { class: 'list queue plist' }), from = h('p', { class: 'plfrom el' }), count_ = h('span', { class: 'muted num' }), foot = h('div', { class: 'plfoot' });
  const box = h('aside', { class: 'pl', 'aria-label': 'Playlist' }, h('div', { class: 'plh' }, from, count_), el, foot);
  const swB = h('button', { class: 'sw', type: 'button', role: 'switch', 'aria-label': 'Autoplay. Adds random songs from your library', onclick: () => PL.setAutoplay() }, h('i')), sw = (tag) => h(tag, { class: 'plauto' }, h('span', null, h('b', null, 'Autoplay'), h('small', null, 'Adds random songs from your library')), swB);
  const L = { box, el, rows: new Map(), parts: [], top: [0], items: [], at: -1, key: '', mine: 0, first: true };
  const vids = () => L.items.length > 0 && L.items.every((x) => x.video), end = h('li', { 'aria-hidden': 'true', role: 'presentation', class: 'plend' });
  const now = () => (src ? -1 : L.at);
  // Episodes differ at the end of a long name: it gets the second line, whatever the width.
  const ends = (t) => { if (t.length < 34) return null; let k = t.length - 20; const s = t.indexOf(' ', k); k = s >= 0 && s < t.length - 3 ? s : t.length - 18; return [t.slice(0, k), t.slice(k).trim()]; };
  function row(i) {
    const x = L.items[i], on = i === now(), allv = vids(), here = (src && i === src.at) || on, t = x.gone ? null : x.video ? null : ML.find(x), two = allv && !x.gone ? ends(x.title) : null;
    const pic = x.pic || (t ? ML.artUrl(t, 1) : '/api/music/art?' + q({ row: i, u: x.uid }));
    return h('li', { class: 'row' + (here ? ' now' : '') + (x.gone ? ' gone' : ''), 'aria-current': here ? 'true' : null, 'aria-setsize': L.items.length, 'aria-posinset': i + 1, onkeydown: (e) => { const d = e.altKey && !src && { ArrowUp: -1, ArrowDown: 1 }[e.key]; if (d) { e.preventDefault(); e.stopPropagation(); shift(x.uid, d); } } },
      h('button', { class: 'name', type: 'button', disabled: x.gone, 'aria-label': (x.gone ? '' : (x.video && !allv ? 'Video. ' : '') + 'Play ') + x.title + (x.gone ? '. Not on the card' : ''), title: x.title, onclick: () => pick(x) }, art(x.gone ? null : pic, x.video ? 'v' : '', x.video ? 'video' : 'music'),
        h('span', { class: two ? 'two' : '' }, h('span', { class: 't el' }, on ? [eq(), ' '] : null, two ? two[0] : x.title), two ? h('span', { class: 'tl' }, two[1]) : null, x.gone ? h('span', { class: 's el' }, 'Not on the card') : x.video ? (allv ? null : h('span', { class: 's el' }, h('span', { class: 'vtag' }, ic('video', 's'), 'Video'))) : x.artist ? h('span', { class: 's el' }, x.artist) : null)),
      h('span', { class: 'rt' }, h('span', { class: 'len num' }, x.gone || !x.dur ? '' : fmtT(x.dur)), src ? null : more(x.title, () => [i === now() || x.gone ? null : ['Play next', 'queue', () => shift(x.uid, 0)], i ? ['Move up', 'up', () => shift(x.uid, -1)] : null, i < L.items.length - 1 ? ['Move down', 'down', () => shift(x.uid, 1)] : null, '-', ['Remove', 'x', () => { const k = at(x.uid); if (k >= 0) PL.edit('rm', { from: k, rev: S.qrev }); }]])));
  }
  const at = (uid) => L.items.findIndex((x) => x.uid === uid);
  // A click only moves the mark: the list stays, and it does not scroll.
  function pick(x) { const i = at(x.uid); if (i < 0) return; if (src) { src.pick(i); return; } if (i === L.at) { PL.setPlaying(true); return; } L.mine = x.uid; PL.jump(i); }
  function shift(uid, d) { const i = at(uid), to = d ? i + d : i < L.at ? L.at : L.at + 1; if (i < 0 || to < 0 || to >= L.items.length || to === i) return; L.keep = uid; PL.edit('move', { from: i, to, rev: S.qrev }); }
  const H = { row: () => (vids() ? 54 : 50), head: () => 44, auto: () => (el.clientWidth < 310 ? 86 : 68) }; // its text needs two lines in a slim panel
  function lay(auto) {
    const it = L.items, p = [], fa = it.findIndex((x) => x.auto);
    it.forEach((x, i) => { const b = it[i - 1]; if (!src && x.auto && !(b && b.auto)) p.push(i === fa && auto === 'in' ? { k: 'auto' } : { k: 'head', t: 'Random songs from your library', id: 'h' + x.uid }); else if (!src && i && !x.auto && b.auto) p.push({ k: 'head', t: 'Added by you', id: 'h' + x.uid }); p.push({ k: 'row', i, id: x.uid }); });
    if (auto === 'in' && fa < 0) p.push({ k: 'auto' });
    L.parts = p; L.top = [0]; for (const x of p) L.top.push(L.top[L.top.length - 1] + H[x.k]());
    L.of = new Map(p.filter((x) => x.k === 'row').map((x) => [x.i, p.indexOf(x)].slice()));
  }
  function draw() {
    if (!el.isConnected || !el.clientHeight) return;
    const y = el.scrollTop, hh = el.clientHeight, want = new Set();
    for (let k = 0; k < L.parts.length; k++) if (L.top[k + 1] > y - 300 && L.top[k] < y + hh + 300) want.add(k);
    const f = document.activeElement, seen = new Set(); let prev = null;
    for (const k of want) {
      const p = L.parts[k], id = p.k === 'auto' ? 'auto' : p.id; seen.add(id);
      const sig = p.k === 'row' ? [p.i === now(), src && p.i === src.at, p.i, L.items.length, L.items[p.i].gone, L.items[p.i].dur, vids(), !!ML.tracks].join() : '';
      let r = L.rows.get(id);
      if (!r || r.sig !== sig) {
        const n = p.k === 'row' ? row(p.i) : p.k === 'auto' ? sw('li') : h('li', { class: 'plhead', role: 'presentation' }, p.t), had = r && r.node.contains(f) ? [...r.node.querySelectorAll('button')].indexOf(f) : -1;
        if (r) r.node.replaceWith(n); else el.insertBefore(n, prev ? prev.nextSibling : el.firstChild);
        r = { node: n, sig }; L.rows.set(id, r); const b = had >= 0 && (n.querySelectorAll('button')[had] || n.querySelector('button')); if (b) b.focus({ preventScroll: true });
      } else if ((prev ? prev.nextSibling : el.firstChild) !== r.node && !r.node.contains(f)) el.insertBefore(r.node, prev ? prev.nextSibling : el.firstChild);
      r.node.style.top = L.top[k] + 'px'; r.node.style.height = H[p.k]() - (p.k === 'row' ? 2 : 0) + 'px'; prev = r.node;
    }
    for (const [id, r] of L.rows) if (!seen.has(id)) { if (r.node.contains(f) && L.parts.some((p) => p.id === id)) continue; r.node.remove(); L.rows.delete(id); }
    if (end.parentNode !== el || end.nextSibling) el.append(end); end.style.top = L.top[L.parts.length] - 1 + 'px';
  }
  // Bring the playing row into view: in the middle the first time, else only when it is out of sight.
  function show(mid) { const k = L.of.get(src ? src.at : L.at); if (k == null) return; const a = L.top[k], b = L.top[k + 1]; if (mid || a < el.scrollTop || b > el.scrollTop + el.clientHeight) el.scrollTop = a - (el.clientHeight - (b - a)) / 2; }
  L.upd = () => {
    const m = PL.m || {}, items = src ? src.items : S.queue; if (!items || (!src && S.qrev !== m.qrev)) return; // the list is on its way: the old one stands
    const sw_ = !src && m.auto && !m.repeat && !items.every((x) => x.video), auto = !sw_ ? '' : m.autoplay ? 'in' : 'foot', key = [auto, items.length, H.auto()].join();
    const moved = !src && m.idx !== L.at, fresh = items !== L.items || key !== L.key, hadF = document.activeElement === swB;
    if (fresh) {
      // what the person looks at stays where it is, whatever goes or comes above it
      let hold = null; if (!L.first) for (let k = 0; k < L.parts.length; k++) if (L.top[k + 1] > el.scrollTop + 4 && L.parts[k].k === 'row') { hold = [L.items[L.parts[k].i].uid, L.top[k] - el.scrollTop]; break; }
      const old = L.items; L.items = items; L.key = key; el.classList.toggle('vids', vids()); lay(auto); swB.setAttribute('aria-checked', String(!!m.autoplay));
      put(foot, auto === 'foot' ? sw('div') : null); el.style.flex = '0 1 ' + L.top[L.parts.length] + 'px';
      if (hold) { let i = at(hold[0]); if (i < 0) { const o = old.findIndex((x) => x.uid === hold[0]); for (let k = o; k < old.length && i < 0; k++) i = at(old[k].uid); } if (i >= 0) { end.style.top = L.top[L.parts.length] - 1 + 'px'; const k = L.of.get(i); el.scrollTop = L.top[k] - hold[1]; } }
    }
    if (!src) L.at = m.idx;
    if (L.first && el.clientHeight) { draw(); show(true); L.first = false; } else if (moved && items[m.idx] && items[m.idx].uid !== L.mine) show(); if (moved) L.mine = 0;
    draw(); if (hadF && document.activeElement !== swB && swB.isConnected) swB.focus({ preventScroll: true });
    if (L.keep) { const i = at(L.keep), k = L.of.get(i), r = L.rows.get(L.keep); L.keep = 0; if (r && el.contains(document.activeElement) && k != null && (L.top[k] < el.scrollTop || L.top[k + 1] > el.scrollTop + el.clientHeight)) el.scrollTop = L.top[k] - el.clientHeight / 2; }
    const o = src || m.source || {}, c = PL.cur(), page = src ? src.page : (o.page && /^#\//.test(o.page) && o.page) || (c && c.from ? '#/files/' + c.root + '/' + enc(c.dir) : '#/music/songs'), name = src ? src.from : o.name || (c && c.from) || o.kind || 'Songs', fk = name + page;
    if (from.key !== fk) { from.key = fk; put(from, h('span', { class: 'muted' }, 'Playing from'), ' ', h('a', { class: 'ulink', href: page }, name)); }
    count_.textContent = plPlace(src);
  };
  el.addEventListener('scroll', draw); if (window.ResizeObserver) new ResizeObserver(() => { if (L.first && el.clientHeight && L.parts.length) { show(true); L.first = false; } draw(); }).observe(el);
  L.parts = []; L.of = new Map(); return L;
}
const plPlace = (src) => { const n = src ? src.items.length : PL.m ? PL.m.count : 0, i = src ? src.at : PL.m ? PL.m.idx : 0; return n ? i + 1 + ' of ' + n : ''; };

// The list key of the bar, and Q. S.list: null = no list on this page, true = what plays, or a src.
const plOpen = () => !store.get('plh', 0);
let plUp = null;
function plKey() {
  if (!S.list) return; if (plUp) { plUp.close(); return; }
  if (matchMedia('(min-width:1100px)').matches) { store.set('plh', plOpen() ? 1 : 0); for (const x of document.querySelectorAll('.np,.vwrap')) x.classList.toggle('nopl', !plOpen()); PL.paint(); for (const p of PL.panels) p.upd(); return; }
  const src = S.list === true ? null : S.list, P1 = plPanel(src), a = h('span'), t = h('b', { class: 'el' }), s2 = h('small', { class: 'el' }), pp = h('button', { class: 'btn icon pp only-p', type: 'button', onclick: () => PL.toggle() });
  const grab = h('div', { class: 'plmini' }, a, h('span', { class: 'grow' }, t, s2), src ? null : pp, ibtn('Close the playlist', 'down', 'quiet', () => plUp.close(), { 'data-close': true }));
  const d = h('div', { class: 'dialog', role: 'dialog', 'aria-modal': 'true', 'aria-label': 'Playlist' }, grab, h('div', { class: 'body' }, P1.box)), upd = P1.upd; let ak = null, y0 = null, dy = 0;
  P1.upd = () => { const c = src ? src.items[src.at] : PL.cur(), k = c ? c.title + c.video : ''; if (k !== ak) { ak = k; const x = c ? art(c.pic, '', c.video ? 'video' : 'music') : art(null); a.className = x.className; a.replaceChildren(...x.childNodes); t.textContent = c ? c.title : ''; s2.textContent = c ? c.artist || c.from || '' : ''; }
    const run = !!(PL.st && PL.st.playing); if (pp.run !== run) { pp.run = run; put(pp, ic(run ? 'pause' : 'play')); pp.setAttribute('aria-label', run ? 'Pause' : 'Play'); } upd(); };
  plUp = layer(h('div', { class: 'veil plsheet' }, d), { closed: () => { plUp = null; PL.panels.delete(P1); PL.paint(); } }); PL.panels.add(P1); P1.upd();
  d.addEventListener('keydown', (e) => { if (e.key.toLowerCase() === 'q' && !e.ctrlKey && !e.metaKey && !e.altKey) { e.preventDefault(); plUp.close(); } });
  // A swipe down on its head closes the sheet.
  for (const g of [grab, P1.box.firstChild]) { g.classList.add('grab'); g.addEventListener('pointerdown', (e) => { if (wide() || e.target.closest('button,a')) return; y0 = e.clientY; g.setPointerCapture(e.pointerId); });
    g.addEventListener('pointermove', (e) => { if (y0 == null) return; dy = Math.max(0, e.clientY - y0); d.style.transform = 'translateY(' + dy + 'px)'; });
    for (const n of ['pointerup', 'pointercancel']) g.addEventListener(n, () => { if (y0 == null) return; y0 = null; d.style.transform = ''; if (dy > 70 && n === 'pointerup' && plUp) plUp.close(); dy = 0; }); }
}
const plRow = () => { const n = h('span', { class: 'num muted' }), b = h('button', { class: 'plrow only-p', type: 'button', 'aria-haspopup': 'dialog', onclick: plKey }, ic('queue'), h('span', null, 'Playlist'), n, ic('up')); b.upd = () => { n.textContent = plPlace(S.list === true ? null : S.list); }; return b; };

// ------------------------------------------------------------------ the player page
PAGES.playing = (v) => {
  const slot = h('div', { class: 'npslot' }), t = h('h1', { tabindex: '-1' }), s2 = h('p', { class: 'muted' }), note = h('div', { class: 'only-p npnote' }), panel = plPanel(), row = plRow(), key = (l, i, fn, c) => ibtn(l, i, c || 'quiet', fn);
  const seek = range('seekbar', 'Position in the song', (p) => PL.seekTo((p / 100) * PL.dur()), (p) => { a.textContent = fmtT((p / 100) * PL.dur()); }), a = h('span'), z = h('span'), seekRow = h('div', { class: 'np-seek only-p' }, seek, h('div', { class: 'num' }, a, z)), x1 = PL.extras(), x2 = PL.extras(true);
  const pp = h('button', { class: 'btn icon pp play', type: 'button', onclick: () => PL.toggle() }), prev = key('Previous', 'prev', () => PL.prev()), next = key('Next', 'next', () => PL.next()), pill = h('button', { class: 'pill', type: 'button', 'aria-haspopup': 'dialog', onclick: () => PL.picker(pill) });
  const close = h('div', { class: 'only-p npclose' }, ibtn('Close the player', 'down', 'quiet', () => go(S.before || '#/home'))), time = h('span', { class: 'num muted' }), extra = h('div', { class: 'np-extra only-t' }, x1.like, x1.vol, x1.shuffle, x1.repeat, time);
  const np = h('div', { class: 'np' + (plOpen() ? '' : ' nopl') }, h('div', { class: 'np-main' }, slot, h('div', { class: 'nphead' }, t, s2), note, seekRow, h('div', { class: 'np-ctl only-p' }, x2.shuffle, prev, pp, next, x2.repeat), h('div', { class: 'outrow only-p' }, pill, x2.vol, x2.like), extra), panel.box);
  let was = '', idle = null, nk = '', dl;
  S.list = true; PL.panels.add(panel); S.leave.push(() => PL.panels.delete(panel));
  S.upd = (s) => {
    const c = s.c, none = !c && s.k !== 'moving' && !PL.moving; if (idle !== none) { idle = none; S.list = none ? null : true; if (none) put(v, close, h('h1', { class: 'sr' }, 'Player'), empty('music', 'Nothing playing', 'Music you start will play on ' + (PL.startHere() ? 'this browser.' : 'PocketOS.'), link('Go to music', 'pri', '', '#/music'))); else put(v, close, np, row); FILM.place(); }
    if (none) return;
    const film = PL.film(), k = film ? 'film' : c ? c.pic + '|' + c.video : ''; np.classList.toggle('vid', film); seekRow.hidden = film;
    if (k !== was) { was = k; slot.toggleAttribute('data-film', film); if (film) { put(slot); FILM.place(); } else { if (slot.contains(FILM.frame)) FILM.park(); put(slot, c ? art(c.pic, c.video ? 'v' : '', c.video ? 'video' : 'music') : art(null)); } }
    if (c) { t.textContent = c.title; const src = PL.m.source; if (s2.key !== c.title + c.artist + c.from) { s2.key = c.title + c.artist + c.from; put(s2, c.artist, c.artist && c.from ? ' · ' : '', c.from ? ['From ', h('a', { class: 'ulink', href: (src && src.kind === 'Folder' && src.page) || '#/files/' + c.root + '/' + enc(c.dir) }, c.from)] : null); } }
    const n = [s.k, s.b, s.t].join(); if (n !== nk) { nk = n; put(note, s.b ? h('div', { class: 'notice' + (s.bad ? ' bad' : ''), role: 'status' }, h('span', null, h('b', null, s.b), ' ', s.t), h('div', { class: 'row-actions' }, s.busy ? spin() : null, s.keys.map((x) => btn(x[0], x[1], x[1] === 'play' ? 'play' : '', x[2])))) : null); }
    const dis = !!(s.off || s.busy), pk = (s.buf ? 'b' : s.playing ? 'p' : '') + dis; for (const b of [prev, pp, next]) b.disabled = dis; seek.disabled = dis || (s.k === 'video' && !PL.here());
    if (dl !== pk) { dl = pk; put(pp, s.buf ? spin() : ic(s.playing ? 'pause' : 'play')); pp.setAttribute('aria-label', s.playing ? 'Pause' : 'Play'); }
    PL.pillPaint(pill, s); extra.classList.toggle('ghost', !!s.b); time.hidden = film; x1.upd(s); x2.upd(s); row.upd(); S.upd.clock(PL.pos(), PL.dur());
  };
  S.upd.clock = (p, d) => { const y = fmtT(p); if (!seek.busy) a.textContent = y; z.textContent = PL.st && PL.st.buf ? 'Buffering…' : fmtT(d); time.textContent = y + ' / ' + fmtT(d); seek.set(pct(p, d), y + ' of ' + fmtT(d)); };
  S.upd(PL.state()); panel.upd();
};

// ------------------------------------------------------------------ a video's page
// Before it plays: the picture with Continue / Start over, and the videos of its folder. Once it plays it is what the
// player shows, whatever comes next in the list.
async function videoPage(v, root, path) {
  const all = (await soft(VL.load())) || [], dir = dirOf(path), sib = root === 'videos' ? all.filter((x) => dirOf(x.path) === dir) : [], me = sib.find((x) => x.path === path), at = me ? me.at || 0 : store.get('v.' + root + '/' + path, 0); if (!v.isConnected) return;
  const page = (p) => '#/videos/' + root + '/' + enc(p), from = base(dir) || 'videos', folder = '#/videos/folders' + (dir ? '/' + enc(dir) : '');
  const items = (sib.length ? sib : [{ title: stem(path), path }]).map((x) => ({ uid: x.path, title: x.title, video: true, pic: vthumb(root, x.path), path: x.path })), src = { items, at: Math.max(0, items.findIndex((x) => x.path === path)), from, page: folder, pick: (i) => { if (i !== src.at) go(page(items[i].path)); } };
  const slot = h('div', { class: 'npslot' }), t = h('h1', { tabindex: '-1', class: 'clamp2' }), row = plRow(), wrap = h('div', { class: 'vwrap' + (plOpen() ? '' : ' nopl') }); let live = null, panel = null, was = '', cur = null;
  const menu_ = () => { const l = live && cur && cur.root ? { root: cur.root, path: PL.m.card.path } : { root, path }; return [['Download', 'download', () => save(l.root, l.path)], ['Show in files', 'folder', () => go('#/files/' + (l.root === 'videos' ? 'card/' + enc(join('videos', dirOf(l.path))) : l.root + '/' + enc(dirOf(l.path))))]]; };
  put(wrap, h('div', null, slot, h('div', { class: 'head' }, t, h('div', { class: 'row-actions' }, more('this video', menu_))), row)); put(v, back('Videos', '#/videos'), wrap);
  const mount = (on) => { live = on; S.list = on ? true : src; if (panel) { PL.panels.delete(panel); panel.box.remove(); } panel = plPanel(on ? null : src); PL.panels.add(panel); wrap.append(panel.box); was = ''; panel.upd(); };
  S.leave.push(() => PL.panels.delete(panel));
  const start = (from0) => { OUTPUT.unlock(); return PL.play({ file: { root, path }, videos: true, at: from0 > 5 ? from0 * 1000 : undefined, source: { kind: 'Folder', name: from, page: folder } }, { here: true }); };
  const isIt = () => PL.isFile(root, path) && PL.cur() && (PL.film() || PL.m.playing || PL.here());
  S.upd = (s) => {
    const c = (cur = s.c), on = live ? !!c && !!(PL.m.source && PL.m.source.page === folder || PL.isFile(root, path)) : isIt(); if (on !== live) mount(on);
    const film = live && PL.film(), k = film ? 'film' : live ? 'x' + (c && c.pic) : 'ask'; row.upd(); if (live && c) t.textContent = c.title; else t.textContent = stem(base(path)); if (k === was) return; was = k;
    slot.toggleAttribute('data-film', !!film); if (film) { put(slot); FILM.place(); return; } if (slot.contains(FILM.frame)) FILM.park();
    if (live) { put(slot, art(c.pic, 'v', c.video ? 'video' : 'music')); return; }
    const pic = h('img', { class: 'poster', alt: '', src: vthumb(root, path) }); pic.onerror = () => pic.remove();
    put(slot, h('div', { class: 'vframe' }, pic, h('div', { class: 'msgbox' }, h('div', { class: 'row-actions' }, at > 5 ? [btn('Continue from ' + fmtT(at), 'play', 'play', () => start(at)), btn('Start over', '', '', () => start(0))] : btn('Play', 'play', 'play', () => start(0))), at > 5 && me && me.from === 'handheld' ? h('span', null, 'You stopped there on PocketOS.') : null)));
  };
  S.upd(PL.state());
  // Opened by a tap and never started before: nothing to ask, it plays.
  if (!live && !(at > 5) && walkedHere && (!navigator.userActivation || navigator.userActivation.isActive)) start(0);
}
