// SPDX-License-Identifier: AGPL-3.0-only
// Home, recent, videos, play time (games), search, settings, more.
'use strict';

const KIND = { game: ['Game', 'game'], music: ['Music', 'music'], video: ['Video', 'video'], book: ['Book', 'book'], comic: ['Comic', 'book'], photo: ['Photo', 'image'] };
const VL = { list: null, async load() { if (!this.list) this.list = (await api('GET', '/api/videos')).videos; return this.list; } };
const vthumb = (root, path) => '/api/videos/thumb?' + q({ root, path });
const soft = (p) => p.catch((e) => { if (e.message === 'unauthorized') throw e; return null; }); // a page still stands when one of its lists fails

// ------------------------------------------------------------------ games: play time, as on the handheld
const GAMEART = () => store.get('gameart', '');
const gpic = (g, small) => lazy(h('span', { class: 'mat' + (small ? ' sm' : '') }, h('span', { class: 'self' }, small ? g.system : g.title)), '/api/games/' + g.id + '/cover?' + q({ art: GAMEART() }));
const tick_ = () => h('span', { class: 'tick', role: 'img', 'aria-label': 'Finished' }, ic('check'));
const gthumb = (g) => h('span', { class: 'thumb' }, gpic(g, true), g.finished ? tick_() : null);
const gameNow = (text) => { const g = S.news.game; return g ? h('a', { class: 'banner', href: '#/games/' + (g.id || '') }, ic('game'), h('span', null, h('b', null, text), ' ' + g.title + ' · ' + g.minutes + ' min')) : S.news.incognito ? h('div', { class: 'banner' }, ic('eyeoff'), h('span', null, h('b', null, 'Incognito is on.'), ' Nothing is counted.')) : null; };
const when = (g) => (g.last ? low(fmtDay(g.last)) : '');
function chart(days, today) {
  const max = Math.max(3600, ...days.map((d) => d.secs)), D = ['Sun', 'Mon', 'Tue', 'Wed', 'Thu', 'Fri', 'Sat'], all = [];
  for (let k = today - 6; k <= today; k++) all.push(days.find((d) => d.day === k) || { day: k, none: true });
  const nm = (d) => (d.day === today ? 'Today' : D[new Date(d.day * 864e5).getUTCDay()]), sh = (s) => { const m = Math.floor(s / 60), x = Math.floor(m / 60); return !m ? '' : x ? x + ' h' + (m % 60 ? ' ' + (m % 60) : '') : m + ' min'; }, ph = (s) => { const m = Math.floor(s / 60); return m ? Math.floor(m / 60) + ':' + String(m % 60).padStart(2, '0') : ''; };
  return h('div', { class: 'chart', role: 'img', 'aria-label': 'Play time per day. ' + all.filter((d) => !d.none).map((d) => nm(d) + ' ' + fmtM(d.secs)).join(', ') },
    all.map((d) => h('div', { class: d.day === today ? 'today' : '' }, h('span', null, d.none ? '' : [h('span', { class: 'hide-p' }, sh(d.secs)), h('span', { class: 'only-p' }, ph(d.secs))]), h('i', d.none ? { class: 'none' } : { style: { '--h': String(Math.round((d.secs / max) * 100)) } }), h('span', null, nm(d)))));
}
const GSORT = [['', 'Most played', 'played'], ['last', 'Last played', 'last'], ['finished', 'Finished', 'finished']];
PAGES.games = async (v, parts) => {
  if (parts[0]) return gamePage(v, parts[0]);
  const sort = GSORT.find((s) => s[0] === (S.query.get('sort') || '')) || GSORT[0], L = vlist('rows2'), top = h('div'), none = h('div');
  const paint = async () => {
    const [s, first] = await Promise.all([api('GET', '/api/games/summary?days=7'), api('GET', '/api/games?' + q({ sort: sort[2], limit: 500, offset: 0 }))]); if (!v.isConnected) return;
    if (!s.library && !s.total) return put(v, head('Play time'), gameNow('Playing now'), empty('game', 'No play time yet', 'Open Games on PocketOS once. Play time is counted there by itself.'));
    if (!s.total && !first.total) return put(v, head('Play time'), gameNow('Playing now'), empty('game', 'No play time yet', 'Play any game. Its time is counted here automatically.'));
    const list = first.games; while (list.length < first.total) { const m = await api('GET', '/api/games?' + q({ sort: sort[2], limit: 500, offset: list.length })); if (!m.games.length) break; list.push(...m.games); } if (!v.isConnected) return;
    const span = s.clock ? Math.min(7, s.span) : 0, big = (k, t) => [h('span', { class: 'k' }, k), h('span', { class: 'v num' }, t)];
    put(top, head('Play time'), gameNow('Playing now'), h('div', { class: 'sum' }, span ? [h('div', { class: 'stat' }, big(span === 7 ? 'Last 7 days' : span === 1 ? 'Today' : 'Last ' + span + ' days', fmtM(span === 1 ? s.today : s.week)), span > 1 ? kv('Today', fmtM(s.today)) : null, kv('Total', fmtM(s.total))), chart(s.days, s.today_is)]
      : h('div', { class: 'stat' }, big('Total', fmtM(s.total)), h('p', { class: 'muted' }, s.clock ? 'Your days are counted from today.' : 'Set the date on PocketOS to see your days.'))),
    h('div', { class: 'toolbar gorder' }, seg('Order', GSORT.map(([k, t]) => [k, t + (k === 'finished' && s.finished ? ' ' + s.finished : ''), '#/games' + (k ? '?sort=' + k : '')]), sort[0])));
    put(none, list.length ? null : empty('check', 'Nothing finished yet', 'Open a game, then Mark as finished.'));
    if (top.parentNode !== v) put(v, top, L.el, none);
    L.set(list.length, (i) => { const g = list[i], line = g.gone ? 'Not on the card' : sort[0] ? fmtM(g.secs) + ' · ' + g.system : g.system;
      return item({ href: '#/games/' + g.id }, gthumb(g), g.title, line, h('span', { class: 'r num strong' }, !sort[0] ? fmtM(g.secs) : sort[0] === 'last' ? (s.clock ? when(g) : '') : g.finished && g.finished.when ? low(fmtDay(g.finished.when)) : '')); });
  };
  await paint(); S.onNews = (w) => { if (w !== 'files') paint().catch(() => {}); };
};
async function gamePage(v, id) {
  const paint = async () => {
    let g; try { g = await api('GET', '/api/games/' + id); } catch (e) { if (e.status !== 404) throw e; put(v, back('Play time', '#/games'), empty('game', 'This game is not in the list any more')); return; }
    if (!v.isConnected) return;
    const post = async (b, t, o) => { try { await api('POST', '/api/games/' + id, b); } catch (e) { return oops(e); } if (t) toast(t, o); await paint(); }, f = !!g.finished;
    const finB = btn(f ? 'Not finished after all' : 'Mark as finished', '', '', () => post({ finished: !f }, f ? 'Not finished after all' : 'Finished! ' + (g.secs ? fmtM(g.secs) : '')), { 'aria-pressed': String(f) });
    const favB = ibtn(g.favorite ? 'Remove from favorites' : 'Add to favorites', g.favorite ? 'heartf' : 'heart', g.favorite ? 'on' : '', () => post({ favorite: !g.favorite }), { 'aria-pressed': String(!!g.favorite) });
    const at = document.activeElement, keep = at === v.finB ? finB : at === v.favB ? favB : null; v.finB = finB; v.favB = favB;
    put(v, back('Play time', '#/games'), h('div', { class: 'detail' }, h('span', { class: 'dcover' }, gpic(g), f ? tick_() : null), h('div', null, h('h1', { tabindex: '-1' }, g.title), h('p', { class: 'meta' }, [g.gone ? 'Not on the card' : '', g.system_name || g.system, g.genre, g.year || ''].filter(Boolean).join(' · ')),
      h('div', { class: 'row-actions' }, g.gone ? null : [finB, favB], g.gone || g.file ? more(g.title, () => (g.gone ? [['Forget this game', 'trash', () => confirm2('Forget this game?', 'Its play time and finished mark are removed.', 'Forget', async () => { await api('POST', '/api/games/' + id, { forget: true }); toast('Forgotten'); go('#/games'); }), 'bad']] : [['Show in files', 'folder', () => go('#/files/' + g.file.root + '/' + enc(dirOf(g.file.path)))]])) : null))),
    h('div', { class: 'sum' }, h('div', { class: 'stat' }, h('span', { class: 'k' }, 'Play time'), h('span', { class: 'v num' }, g.secs ? fmtM(g.secs) : 'Not played yet'),
      f && g.finished.when ? kv('Finished', low(fmtDay(g.finished.when))) : null, g.plays ? kv('Played', g.plays === 1 ? 'once' : g.plays + ' times') : null, g.week ? kv('Last 7 days', fmtM(g.week)) : null, g.last ? kv('Last played', when(g)) : null, g.first && g.plays > 1 ? kv('First played', low(fmtDay(g.first))) : null)));
    if (keep) keep.focus();
  };
  await paint(); S.onNews = (w) => { if (w === 'marks') paint().catch(() => {}); };
}

// ------------------------------------------------------------------ home, recent
function openRecent(r) {
  if (!r.root) return r.cat === 'game' ? go('#/games') : toast('Not on the card any more');
  if (r.cat === 'video') go('#/videos/' + r.root + '/' + enc(r.path)); else if (r.cat === 'book' || r.cat === 'comic') BK.open(r.root, r.path);
  else if (r.cat === 'music') openMedia(r.root, r.path, 'name', { kind: 'Folder', name: base(dirOf(r.path)) || r.root, page: '#/files/' + r.root + '/' + enc(dirOf(r.path)) });
  else if (r.cat === 'photo') { FX.view_ = base(r.path); go('#/files/' + r.root + '/' + enc(dirOf(r.path))); } else go('#/games');
}
function recentPic(r) {
  const loc = r.root && { root: r.root, path: r.path };
  if (r.cat === 'video') return art(loc && vthumb(r.root, r.path), '', 'video'); if (r.cat === 'photo') return art(loc && '/api/stream?' + q(loc), '', 'image');
  if (r.cat === 'book' || r.cat === 'comic') return art(loc && '/api/books/cover?' + q(loc), '', 'book');
  if (r.cat === 'music') { const t = ML.tracks && ML.tracks.find((x) => x.album === r.title || x.title === r.title); return art(t && ML.artUrl(t)); }
  return art(null, '', 'game');
}
PAGES.home = async (v) => {
  const paint = async () => {
    const [rec, games, sum, vids, books] = await Promise.all([soft(api('GET', '/api/recents')), soft(api('GET', '/api/games?sort=last&limit=1')), soft(api('GET', '/api/games/summary?days=7')), soft(VL.load()), soft(BK.load()), soft(ML.load())]); if (!v.isConnected) return;
    if (!rec && !games && !vids) throw new Error('network_error');
    const c = [], g = games && games.games[0];
    if (g && g.secs && !g.finished && !g.gone) c.push([g.last || 0, '#/games/' + g.id, null, gpic(g, true), g.title, 'Played ' + (when(g) ? when(g) + ' · ' : '') + fmtM(g.secs)]);
    const x = (vids || []).filter((a) => a.prog > 0 && a.prog < 1000 && a.at).sort((a, b) => b.watched - a.watched)[0];
    if (x) c.push([x.watched, '#/videos/videos/' + enc(x.path), null, art(vthumb('videos', x.path), '', 'video'), x.title, 'At ' + fmtT(x.at), x.prog / 10]);
    const b = (books || []).filter((a) => a.prog > 0 && a.prog < 1000).sort((a, y) => y.opened - a.opened)[0];
    if (b) c.push([b.opened, '#/books/books/' + enc(b.path), () => BK.open('books', b.path), art('/api/books/cover?' + q({ root: 'books', path: b.path }), '', 'book'), b.title, b.chapter == null ? 'Started' : (/^(cbz|pdf|cbr)$/.test(b.ext) ? 'Page ' : 'Chapter ') + (b.chapter + 1), b.prog / 10]);
    c.sort((a, y) => y[0] - a[0]);
    const fresh = ML.albums.slice().sort((a, y) => y.added - a.added).slice(0, 8), none = !c.length && !fresh.length && !(vids || []).length && !(books || []).length && !(sum && sum.total);
    if (none) return put(v, h('h1', { class: 'sr', tabindex: '-1' }, 'Home'), gameNow('Playing now on PocketOS'), empty('upload', 'Nothing on the card yet', 'Add music, videos, books and games from this browser.', link('Upload files', 'pri', '', '#/files')));
    put(v, h('h1', { class: 'sr', tabindex: '-1' }, 'Home'), S.news.game ? gameNow('Playing now on PocketOS') : null, c.length || (rec && rec.items.length) ? sec('Continue', 'Recent', '#/recent') : null,
      c.length ? h('div', { class: 'cont' }, c.slice(0, 3).map(([, href, fn, pic, t, s, p]) => h('a', { href, onclick: fn && ((e) => { e.preventDefault(); fn(); }) }, pic, h('span', null, h('span', { class: 't clamp2' }, t), h('span', { class: 's' }, s), p ? bar(p) : null)))) : null,
      fresh.length ? [sec('New on the card', 'Music', '#/music/albums'), h('div', { class: 'strip' }, fresh.map(albumCard))] : null,
      sum && sum.total ? [sec('Play time', 'All', '#/games'), h('a', { class: 'bigline', href: '#/games' }, h('b', { class: 'num' }, fmtM(sum.clock && sum.span ? sum.week : sum.total)), sum.clock && sum.span ? (sum.span >= 7 ? ' last 7 days' : sum.span === 1 ? ' today' : ' last ' + sum.span + ' days') : ' in total')] : null);
  };
  await paint(); S.onNews = () => paint().catch(() => {});
};
const RCHIPS = [['', 'All', (c) => c !== 'photo'], ['game', 'Games', (c) => c === 'game'], ['music', 'Music', (c) => c === 'music'], ['video', 'Videos', (c) => c === 'video'], ['book', 'Books', (c) => c === 'book' || c === 'comic'], ['photo', 'Photos', (c) => c === 'photo']];
PAGES.recent = async (v) => {
  const paint = async () => {
    const [r, games] = await Promise.all([api('GET', '/api/recents'), soft(api('GET', '/api/games?sort=last&limit=100')), soft(ML.load())]); if (!v.isConnected) return;
    const box = h('div'), gm = (games && games.games) || [];
    const draw = (k) => { S.rkind = k; const f = RCHIPS.find((x) => x[0] === k), l = r.items.filter((x) => f[2](x.cat));
      put(box, l.length ? h('ul', { class: 'list rows2' }, l.map((x) => { const g = x.cat === 'game' && gm.find((y) => y.title === x.title), k2 = KIND[x.cat] || ['', 'file'], s = [k2[0], x.ts ? low(fmtDay(x.ts)) : ''].filter(Boolean).join(' · '); return g ? item({ href: '#/games/' + g.id }, gthumb(g), x.title, s) : item({ type: 'button', onclick: () => openRecent(x) }, recentPic(x), x.title, s); })) : empty('clock', 'Nothing here yet', 'What you open on PocketOS is listed here.')); };
    put(v, head('Recent'), h('div', { class: 'toolbar' }, chips('Show', RCHIPS, S.rkind || '', draw)), box); draw(S.rkind || '');
  };
  await paint(); S.onNews = (w) => { if (w === 'marks') paint().catch(() => {}); };
};

// ------------------------------------------------------------------ videos
const vcard = (x) => card('#/videos/videos/' + enc(x.path), art(vthumb('videos', x.path), 'v', 'video'), x.title, x.folder, x.prog >= 1000 ? h('span', { class: 'tagl ok' }, ic('check', 's'), 'Watched') : x.prog > 0 ? bar(x.prog / 10) : null);
const VTABS = [['', 'All'], ['unfinished', 'Not finished'], ['folders', 'Folders']];
PAGES.videos = async (v, parts) => {
  if (parts[0] && !VTABS.some((t) => t[0] === parts[0])) return videoPage(v, parts[0], parts.slice(1).join('/'));
  const tab = parts[0] || '', bar_ = () => h('div', { class: 'toolbar' }, seg('Videos', VTABS.map(([k, t]) => [k, t, '#/videos' + (k ? '/' + k : '')]), tab));
  if (tab === 'folders') return folderRows(v, [head('Videos'), bar_()], 'videos', 'videos/folders', parts.slice(1).join('/'), 'video');
  const paint = async () => {
    const all = await VL.load(); if (!v.isConnected) return;
    if (!all.length) return put(v, head('Videos'), empty('video', 'No videos yet', 'Add videos to the videos folder.', link('Upload videos', 'pri', '', '#/files/card/videos')));
    const l = tab ? all.filter((x) => x.prog > 0 && x.prog < 1000).sort((a, b) => b.watched - a.watched) : all, m = $('main'), y = m.scrollTop;
    put(v, head('Videos'), bar_(), l.length ? h('div', { class: 'grid wide' }, l.map(vcard)) : empty('video', 'Nothing half watched', 'Videos you stop part of the way are listed here.')); m.scrollTop = y;
  };
  await paint(); S.onNews = (w) => { if (w !== 'game') { VL.list = null; paint().catch(() => {}); } };
};

// ------------------------------------------------------------------ search
// Typing changes the address in place: one step back leaves the search.
function searchFor(text) {
  const u = '#/search' + (text.trim() ? '?q=' + encodeURIComponent(text) : '');
  if (onPage('search')) { history.replaceState(null, '', u); route.at = u; S.query = new URLSearchParams({ q: text }); if (PAGES.search.draw) PAGES.search.draw(text); } else if (text.trim()) go(u);
}
PAGES.search = async (v) => {
  const t0 = S.query.get('q') || '', out = h('div'), f = h('input', { type: 'search', value: t0, placeholder: 'Search', 'aria-label': 'Search PocketOS', autocomplete: 'off', enterkeyhint: 'search', oninput: () => { clearTimeout(f.t); f.t = setTimeout(() => searchFor(f.value), 150); } }), open = new Set();
  if (!wide() || document.activeElement !== $('q')) $('q').value = t0;
  put(v, h('h1', { class: 'sr' }, 'Search'), h('label', { class: 'field wide only-p' }, ic('search', 's'), f), out); if (!wide()) f.focus();
  let games = [];
  await Promise.all([soft(ML.load()), soft(VL.load()), soft(BK.load()), soft(api('GET', '/api/games?sort=title&limit=500').then(async (r) => { games = r.games; while (games.length < r.total) { const m = await api('GET', '/api/games?' + q({ sort: 'title', limit: 500, offset: games.length })); if (!m.games.length) break; games.push(...m.games); } }))]);
  PAGES.search.draw = (text) => {
    if (!v.isConnected) return; const s = text.trim().toLowerCase(), has = (...x) => x.some((y) => y && y.toLowerCase().includes(s));
    if (!s) { put(out, empty('search', 'Search PocketOS', 'Search looks at music, videos, books and games.')); return; }
    const first = (l, name) => l.slice().sort((a, b) => b[name].toLowerCase().startsWith(s) - a[name].toLowerCase().startsWith(s)); // those that begin with it first
    const G = [['Songs', first((ML.tracks || []).filter((t) => has(t.title, t.artist)), 'title'), 3, (l) => h('ul', { class: 'list songs' }, l.map((t) => songRow(t, { album: true, play: () => PL.play({ lib: t.idx, source: { kind: 'Songs', page: '#/music/songs' } }) })))],
      ['Albums', first(ML.albums.filter((a) => has(a.name, a.artist)), 'name'), 6, (l, all) => h('div', { class: all ? 'grid' : 'strip' }, l.map(albumCard))], ['Artists', first(ML.artists.filter((a) => has(a.name)), 'name'), 3, (l) => h('ul', { class: 'list rows2' }, l.map((a) => item({ href: '#/music/artist/' + encodeURIComponent(a.key) }, null, a.name, count(a.tracks.length, 'song'))))],
      ['Videos', first((VL.list || []).filter((x) => has(x.title, x.folder)), 'title'), 3, (l) => h('ul', { class: 'list rows2' }, l.map((x) => item({ href: '#/videos/videos/' + enc(x.path) }, art(vthumb('videos', x.path), 'v', 'video'), x.title, x.folder)))],
      ['Books', first((BK.list || []).filter((x) => has(x.title)), 'title'), 3, (l) => h('ul', { class: 'list rows2' }, l.map((x) => item({ type: 'button', onclick: () => BK.open('books', x.path) }, art('/api/books/cover?' + q({ root: 'books', path: x.path }), '', 'book'), x.title, x.ext.toUpperCase())))],
      ['Games', first(games.filter((g) => has(g.title)), 'title'), 3, (l) => h('ul', { class: 'list rows2' }, l.map((g) => item({ href: '#/games/' + g.id }, gthumb(g), g.title, g.gone ? 'Not on the card' : g.system)))]].filter((x) => x[1].length);
    if (!G.length) { put(out, empty('search', 'Nothing found for “' + text.trim() + '”', 'Search looks at music, videos, books and games.')); say('Nothing found'); return; }
    put(out, G.map(([t, l, n, fn]) => { const all = open.has(t), sh = l.slice(0, all ? 300 : n); return h('div', { class: 'found' }, h('div', { class: 'sec' }, h('h2', null, t), l.length > n && !all ? h('button', { class: 'more', type: 'button', onclick: () => { open.add(t); PAGES.search.draw(text); } }, 'All ' + l.length) : null), fn(sh, all)); }));
  };
  PAGES.search.draw(onPage('search') ? S.query.get('q') || '' : ''); S.leave.push(() => { PAGES.search.draw = null; });
};

// ------------------------------------------------------------------ settings, more
PAGES.settings = async (v) => {
  const row = (t, s, right, cls) => h('div', { class: 'setrow ' + (cls || '') }, h('span', null, h('b', null, t), s ? h('span', { class: 's' }, s) : null), right), val = (t) => h('span', { class: 'num' }, t);
  const out = async () => { try { await api('POST', '/api/logout'); } catch (_) { /* signed out here all the same */ } S.csrf = ''; UP.drop(UP.list); lockedOut('Type the PIN shown on the handheld.'); };
  const br = h('div', { class: 'gap' }), dev = h('div', { class: 'gap' });
  const paint = async () => {
    const [ss, roots] = await Promise.all([soft(api('GET', '/api/sessions')), soft(api('GET', '/api/roots'))]); if (!v.isConnected) return;
    const me = ss && ss.sessions.find((x) => x.current), d = S.device || {}, b = d.battery, n = d.network || {};
    if (me && document.activeElement !== nm) nm.value = me.label;
    put(br, sec('Paired browsers'), ss ? ss.sessions.sort((a, x) => x.current - a.current || x.open - a.open || x.last_seen - a.last_seen).map((x) => row(x.label, x.current ? 'This browser' : x.open ? 'Open now' : 'Last used ' + low(fmtDay(x.last_seen)), x.current ? btn('Sign out', '', '', out) : btn('Remove', '', '', () => confirm2('Remove ' + x.label + '?', 'It has to type the PIN again.', 'Remove', async () => { await api('DELETE', '/api/sessions/' + x.id); toast('Removed'); paint(); }), { 'aria-label': 'Remove ' + x.label }))) : row('This browser', "Couldn't load the others", btn('Sign out', '', '', out)));
    put(dev, sec('PocketOS'), b && b.percent != null ? row('Battery', '', val(b.percent + ' %' + (b.charging ? ', charging' : ''))) : null, ((roots && roots.roots) || []).filter((r) => CARD[r.id] && r.available).map((r) => row(CARD[r.id], '', val(fmtB(r.free) + ' of ' + fmtB(r.total) + ' free'))), row('Address', 'Local network only, not encrypted.', val(n.ip ? n.ip + ':' + n.port : location.host)), d.version ? row('Version', '', val(d.version)) : null);
  };
  const nm = h('input', { 'aria-label': 'Name of this browser', maxlength: '40', value: S.label, onkeydown: (e) => { if (e.key === 'Enter') nm.blur(); }, onchange: async () => { const n = nm.value.trim(); if (!n) { paint(); return; } try { await api('POST', '/api/sessions/' + S.sid, { label: n }); S.label = n; toast('Saved'); paint(); } catch (e) { oops(e); } } });
  put(v, head('Settings'), h('div', { class: 'settings' }, row('Start music on', 'When nothing is playing.', seg('Start music on', [['browser', 'This browser'], ['pocket', 'PocketOS']], store.get('start', 'browser'), (k) => { store.set('start', k); PL.paint(); })), row('Name of this browser', '', h('label', { class: 'field' }, nm)),
    row('Game pictures', '', seg('Game pictures', [['', 'Box art'], ['shots', 'Screenshots']], GAMEART(), (k) => store.set('gameart', k))), row('Keyboard shortcuts', '', btn('Show', '', '', keysHelp), 'kbd-only'), br, dev));
  await paint(); if (!S.device) setTimeout(() => v.isConnected && paint(), 1500);
};
PAGES.more = (v) => put(v, h('h1', { class: 'sr', tabindex: '-1' }, 'More'), h('ul', { class: 'list rows2' }, [['books', 'Books', 'book'], ['files', 'Files', 'folder'], ['uploads', 'Uploads', 'upload'], ['settings', 'Settings', 'settings']].map((r) => item({ href: '#/' + r[0] }, ic(r[2]), r[1], r[0] === 'uploads' && UP.left() ? UP.left() : ''))));
