// SPDX-License-Identifier: AGPL-3.0-only
// Music: the library with the handheld's own tabs in its order (songs, albums,
// artists, playlists, folders), an album, an artist, a playlist, and likes.
'use strict';

const LIKED = '\u0001liked'; // the liked songs' page; no playlist can have this name
const ML = {
  rev: null, tracks: null, by: new Map(), pls: [], albums: [], artists: [], byAlbum: new Map(), loading: null, stale: false,
  load(force) {
    if (this.tracks && !force && !this.stale) return Promise.resolve(false);
    return (this.loading = this.loading || (async () => {
      this.stale = false;
      const [lib, pl] = await Promise.all([api('GET', '/api/music/library'), api('GET', '/api/music/playlists').catch(() => ({ playlists: [] }))]);
      this.tracks = lib.tracks.filter((t) => !t.video && t.title); this.by = new Map(this.tracks.map((t) => [t.idx, t])); this.pls = pl.playlists;
      this.group(); return true;
    })().finally(() => { this.loading = null; }));
  },
  // The library, a playlist or a like changed, here or on the handheld.
  onGen(rev) {
    if (rev === this.rev) return;
    const first = this.rev == null; this.rev = rev; if (first || !this.tracks) return;
    this.stale = true;
    if (/^(music|home|search)$/.test(S.page)) this.again();
  },
  async again() { try { await this.load(true); } catch (_) { return; } if (onPage('music') && PAGES.music.paint) PAGES.music.paint(); PL.paint(); },
  akey: (t) => ((t.albumartist || t.artist || '').toLowerCase() + '\u001f' + (t.album || '').toLowerCase()),
  arkey: (t) => (t.albumartist || t.artist || '').toLowerCase(),
  group() {
    const al = new Map(), ar = new Map();
    for (const t of this.tracks) {
      if (t.album) { const k = this.akey(t); if (!al.has(k)) al.set(k, { key: k, name: t.album, artist: t.albumartist || t.artist || 'Unknown artist', year: t.year, added: 0, tracks: [] }); const a = al.get(k); a.tracks.push(t); a.added = Math.max(a.added, t.added || 0); }
      const k = this.arkey(t); if (!ar.has(k)) ar.set(k, { key: k, name: t.albumartist || t.artist || 'Unknown artist', tracks: [], albums: new Set() });
      const x = ar.get(k); x.tracks.push(t); if (t.album) x.albums.add(this.akey(t));
    }
    for (const a of al.values()) a.tracks.sort((x, y) => (x.disc - y.disc) || (x.track - y.track) || (x.idx - y.idx));
    this.albums = [...al.values()].sort((a, b) => byName(a.name, b.name)); this.artists = [...ar.values()].sort((a, b) => byName(a.name, b.name));
    this.byAlbum = al;
  },
  // The cover: the handheld's, by album (else by song); one address per album, so it is fetched once.
  artUrl(t, small) {
    if (!t || !t.title) return null;
    const a = t.album ? this.byAlbum.get(this.akey(t)) : null, f = a ? a.tracks[0] : null;
    return '/api/music/art?' + q({ albumartist: t.album ? t.albumartist : null, album: t.album, artist: t.album ? null : t.artist, title: t.album ? null : t.title, idx: f ? f.idx : t.uid ? null : t.idx, v: this.rev, small: small ? 1 : null });
  },
  liked() { return this.tracks.filter((t) => t.liked); },
  find(c) { return (this.tracks && c && !c.video && this.tracks.find((t) => t.title === c.title && (t.artist || '') === (c.artist || '') && (!c.album || t.album === c.album))) || null; },
  // A list of songs becomes what plays. Where it came from goes with it.
  play(list, start, src, shuffle) { return list.length ? PL.play({ queue: list.map((t) => t.idx), start: shuffle ? Math.floor(Math.random() * list.length) : start, source: src }, shuffle ? { shuffle: true } : {}) : toast('No songs in there'); },
  async like(t, on, quiet) {
    try { await api('POST', '/api/music/like', { idx: t.idx, on }); } catch (e) { oops(e); return; }
    t.liked = on; PL.paint(); if (onPage('music')) PAGES.music.paint();
    if (!quiet) toast(on ? 'Added to Liked songs' : 'Removed from Liked songs', on ? {} : { undo: () => this.like(t, true, true) });
  },
  next(list) { PL.edit('next', { songs: list.map((t) => t.idx) }).then((r) => r && toast(list.length === 1 ? 'Plays next' : count(list.length, 'song') + ' play next')); },
  queue(list) { PL.edit('add', { songs: list.map((t) => t.idx) }).then((r) => r && toast('Added to what plays')); },
  async pl(body) { const r = await api('POST', '/api/music/playlist', body); this.stale = true; await this.again(); return r; },
  newPl(songs) {
    askName('New playlist', '', 'Name of the playlist', 'Create', async (n) => { await this.pl({ op: 'new', name: n, songs }); toast(songs ? 'Added to ' + n : 'Created ' + n); if (!songs) go('#/music/playlist/' + encodeURIComponent(n)); },
      (n) => (this.pls.some((p) => p.name.toLowerCase() === n.toLowerCase()) ? ERR.exists : ''));
  },
  // body: { songs } from the library, or { file: { root, path } } for a file or a folder on the card.
  addTo(songs, file) {
    const ids = songs && songs.map((t) => t.idx);
    this.load().catch(() => {}).then(() => dialog((close) => ({ title: 'Add to playlist', sheet: true, body: h('div', { class: 'menu' }, h('button', { onclick: () => { close(); if (ids) this.newPl(ids); else askName('New playlist', '', 'Name of the playlist', 'Create', async (n) => { await this.pl({ op: 'new', name: n }); await add(n); }); } }, ic('plus'), h('span', null, 'New playlist')),
      this.pls.map((p) => h('button', { onclick: () => { close(); add(p.name).catch(oops); } }, ic('music'), h('span', { class: 'el grow' }, p.name), h('span', { class: 'muted num' }, ids && ids.length === 1 && p.items.includes(ids[0]) ? 'Already in it' : p.items.length)))), foot: cancel(close) })));
    const add = async (name) => { await this.pl({ op: 'add', name, songs: ids, file }); toast('Added to ' + name); };
  },
  async download(t) { try { const w = await api('GET', '/api/music/where?idx=' + t.idx); save(w.root, w.path); } catch (e) { oops(e); } },
  songMenu(t, extra) {
    return [['Play next', 'queue', () => this.next([t])], ['Add to what plays', 'list', () => this.queue([t])], ['Add to playlist', 'plus', () => this.addTo([t])], t.liked ? ['Unlike', 'heartf', () => this.like(t, false)] : ['Like', 'heart', () => this.like(t, true)], '-',
      t.album ? ['Go to album', 'music', () => go('#/music/album/' + encodeURIComponent(this.akey(t)))] : null, ['Go to artist', 'right', () => go('#/music/artist/' + encodeURIComponent(this.arkey(t)))], ['Download', 'download', () => this.download(t)], ...(extra ? ['-', ...extra] : [])];
  },
  listMenu(list, src, extra) { return [['Shuffle', 'shuffle', () => this.play(list, 0, src, true)], ['Play next', 'queue', () => this.next(list)], ['Add to playlist', 'plus', () => this.addTo(list)], ...(extra ? ['-', ...extra] : [])]; },
};
// Download a file of the card through the browser.
function save(root, path) { const a = h('a', { href: '/api/download?' + q({ root, path }), download: base(path) }); document.body.append(a); a.click(); a.remove(); }

// A song. o: play(), num (album track: its number for the picture), menu(), album (false: no album column)
function songRow(t, o) {
  const now = PL.isNow(t), who = t.artist || 'Unknown artist', name = t.title;
  return h('li', { class: 'row' + (now ? ' now' : ''), 'aria-current': now ? 'true' : null },
    h('button', { class: 'name', type: 'button', 'aria-label': 'Play ' + name + ' by ' + who, onclick: o.play }, o.num ? h('span', { class: 'no num' }, now ? eq() : o.num) : art(ML.artUrl(t, 1)),
      h('span', null, h('span', { class: 't el' }, now && !o.num ? [eq(), ' '] : null, name), o.num && !o.who ? null : h('span', { class: 's el' }, who))),
    o.album ? h('span', { class: 's el hm' }, t.album || '') : null, h('span', { class: 'r num' + (o.album ? ' hm' : '') }, t.dur ? fmtT(t.dur) : ''), more(name, o.menu || (() => ML.songMenu(t))));
}
// Marks the song that plays without drawing the page again.
function followNow(L) { let was = ''; S.upd = () => { const m = PL.m || {}, k = [m.title, m.artist, m.idx, m.stopped, m.playing].join('|'); if (k !== was) { if (was) L.again(); was = k; } }; }
const albumCard = (a) => card('#/music/album/' + encodeURIComponent(a.key), art(ML.artUrl(a.tracks[0])), a.name, a.artist);

// ------------------------------------------------------------------ the pages
const MTABS = [['songs', 'Songs'], ['albums', 'Albums'], ['artists', 'Artists'], ['playlists', 'Playlists'], ['folders', 'Folders']];
const SORTS = { songs: [['', 'title'], ['artist', 'artist'], ['new', 'newest first']], albums: [['', 'title'], ['artist', 'artist'], ['new', 'newest first']], artists: [['', 'name'], ['size', 'most songs']], playlists: [['', 'name'], ['used', 'last used'], ['size', 'most songs']] };
PAGES.music = async (v, parts) => {
  await ML.load(); if (!v.isConnected) return;
  const [sub, ...rest] = parts, id = rest.join('/');
  PAGES.music.paint = () => { if (!v.isConnected) return; const m = $('main'), y = m.scrollTop; paint(); m.scrollTop = y; };
  const paint = () => {
    S.upd = null;
    if (sub === 'album') return albumPage(v, id); if (sub === 'artist') return artistPage(v, id); if (sub === 'playlist') return playlistPage(v, id);
    const tab = MTABS.some((t) => t[0] === sub) ? sub : 'songs', sorts = SORTS[tab], sort = store.get('sort.' + tab, '');
    const sorted = (list, name) => { const l = list.slice(), n = (x) => x[name]; if (sort === 'artist') l.sort((a, b) => byName(a.artist || '~', b.artist || '~') || byName(a.album || '', b.album || '') || byName(n(a), n(b))); else if (sort === 'new') l.sort((a, b) => b.added - a.added || byName(n(a), n(b))); else if (sort === 'size') l.sort((a, b) => (b.items || b.tracks).length - (a.items || a.tracks).length || byName(n(a), n(b))); else if (sort === 'used') { const u = store.get('plused', {}); l.sort((a, b) => (u[b.name] || 0) - (u[a.name] || 0) || byName(n(a), n(b))); } else l.sort((a, b) => byName(n(a), n(b))); return l; };
    const top = head('Music', more('music', () => [['Shuffle all', 'shuffle', () => ML.play(ML.tracks, 0, { kind: 'Songs', page: '#/music/songs' }, true)], ['Upload music', 'upload', () => go('#/files/card/musics')], ...(sorts ? ['-', ...sorts.map(([k, t]) => ['Sort by ' + t, k === sort ? 'check' : '', () => { store.set('sort.' + tab, k); PAGES.music.paint(); }]).map((x) => [x[0].replace('Sort by newest', 'Newest').replace('Sort by most', 'Most').replace('Sort by last', 'Last'), x[1], x[2]])] : [])]));
    const bar_ = h('div', { class: 'toolbar' }, seg('Music', MTABS.map(([k, t]) => [k, t, '#/music/' + k]), tab));
    if (!ML.tracks.length && tab !== 'folders') return put(v, head('Music'), empty('music', 'No music yet', 'Add songs to the musics folder.', link('Upload music', 'pri', '', '#/files/card/musics')));
    if (tab === 'songs') {
      const all = sorted(ML.tracks, 'title'), L = vlist('songs'), none = h('div');
      const f = h('input', { type: 'search', placeholder: 'Find in ' + count(all.length, 'song'), 'aria-label': 'Find in songs', value: S.find || '', oninput: () => { S.find = f.value; draw(); } });
      const draw = () => { const s = f.value.trim().toLowerCase(), l = s ? all.filter((t) => (t.title + '\n' + t.artist + '\n' + t.album).toLowerCase().includes(s)) : all; put(none, l.length ? null : empty('search', 'No song like that')); L.set(l.length, (i) => songRow(l[i], { album: true, play: () => PL.play({ lib: l[i].idx, source: { kind: 'Songs', page: '#/music/songs' } }) })); };
      put(v, top, bar_, h('label', { class: 'field wide' }, ic('search', 's'), f), L.el, none); draw(); followNow(L);
      S.leave.push(() => { if (!location.hash.startsWith('#/music')) S.find = ''; });
    } else if (tab === 'albums') put(v, top, bar_, h('div', { class: 'grid' }, sorted(ML.albums, 'name').map(albumCard)));
    else if (tab === 'artists') { const l = sorted(ML.artists, 'name'), L = vlist('rows2'); put(v, top, bar_, L.el); L.set(l.length, (i) => item({ href: '#/music/artist/' + encodeURIComponent(l[i].key) }, null, l[i].name, [l[i].albums.size ? count(l[i].albums.size, 'album') : '', count(l[i].tracks.length, 'song')].filter(Boolean).join(' · '), more(l[i].name, () => ML.listMenu(l[i].tracks, { kind: 'Artist', name: l[i].name, page: '#/music/artist/' + encodeURIComponent(l[i].key) })))); }
    else if (tab === 'playlists') {
      const row = (p) => { const f = p.items.map((i) => ML.by.get(i)).find(Boolean); return item({ href: '#/music/playlist/' + encodeURIComponent(p.name) }, art(f && ML.artUrl(f, 1)), p.name, p.items.length ? count(p.items.length, 'song') : 'Empty', more(p.name, () => plMenu(p))); };
      const lk = ML.liked();
      put(v, top, bar_, h('ul', { class: 'list rows2' }, item({ href: '#/music/playlist/' + encodeURIComponent(LIKED) }, art(null, '', 'heartf'), 'Liked songs', lk.length ? count(lk.length, 'song') : 'Empty', more('Liked songs', () => ML.listMenu(lk, { kind: 'Playlist', name: 'Liked songs', page: '#/music/playlist/' + encodeURIComponent(LIKED) }))),
        sorted(ML.pls, 'name').map(row), item({ type: 'button', onclick: () => ML.newPl() }, art(null, '', 'plus'), 'New playlist')));
    } else folderRows(v, [top, bar_], 'musics', 'music/folders', id, 'music');
  };
  paint();
};
function lost(v, t, href, b) { put(v, back(b, href), empty('music', t)); }
const detail = (pic, t, meta, keys) => h('div', { class: 'detail' }, pic, h('div', null, h('h1', { tabindex: '-1' }, t), h('p', { class: 'meta' }, meta), h('div', { class: 'row-actions' }, keys)));
function albumPage(v, key) {
  const a = ML.byAlbum.get(key); if (!a) return lost(v, 'This album is not on the card any more', '#/music/albums', 'Albums');
  const src = { kind: 'Album', name: a.name, page: '#/music/album/' + encodeURIComponent(key) }, l = a.tracks, who = new Set(l.map((t) => t.artist)).size > 1, L = vlist('tracks', 'ol');
  const others = ML.albums.filter((x) => x !== a && x.artist.toLowerCase() === a.artist.toLowerCase());
  put(v, back('Albums', '#/music/albums'), detail(art(ML.artUrl(l[0])), a.name, [h('a', { class: 'ulink', href: '#/music/artist/' + encodeURIComponent(ML.arkey(l[0])) }, a.artist), [a.year || '', count(l.length, 'song')].filter(Boolean).map((x) => ' · ' + x)], [btn('Play', 'play', 'play', () => ML.play(l, 0, src)), more(a.name, () => ML.listMenu(l, src))]), L.el,
    others.length ? [sec('More from ' + a.artist), h('div', { class: 'strip' }, others.slice(0, 12).map(albumCard))] : null);
  L.set(l.length, (i) => songRow(l[i], { num: String(l[i].track || i + 1), who, play: () => ML.play(l, i, src) })); followNow(L);
}
function artistPage(v, key) {
  const a = ML.artists.find((x) => x.key === key); if (!a) return lost(v, 'This artist is not on the card any more', '#/music/artists', 'Artists');
  const al = [...a.albums].map((k) => ML.byAlbum.get(k)).filter(Boolean), l = a.tracks.slice().sort((x, y) => byName(x.album || '', y.album || '') || x.disc - y.disc || x.track - y.track), src = { kind: 'Artist', name: a.name, page: '#/music/artist/' + encodeURIComponent(key) }, L = vlist('songs');
  put(v, back('Artists', '#/music/artists'), head(a.name, [btn('Play', 'play', 'play', () => ML.play(l, 0, src)), more(a.name, () => ML.listMenu(l, src))]), al.length ? h('div', { class: 'strip' }, al.map(albumCard)) : null, sec('Songs'), L.el);
  L.set(l.length, (i) => songRow(l[i], { album: true, play: () => ML.play(l, i, src) })); followNow(L);
}
const plMenu = (p) => ML.listMenu(p.items.map((i) => ML.by.get(i)).filter(Boolean), { kind: 'Playlist', name: p.name, page: '#/music/playlist/' + encodeURIComponent(p.name) }, [
  ['Rename', 'edit', () => askName('Rename', p.name, 'Name of the playlist', 'Rename', async (n) => { if (n === p.name) return; await ML.pl({ op: 'rename', name: p.name, new_name: n }); if (S.page === 'music' && S.parts[0] === 'playlist') location.replace('#/music/playlist/' + encodeURIComponent(n)); })],
  ['Remove duplicates', 'copy', async () => { try { const r = await ML.pl({ op: 'dedupe', name: p.name }); toast(r.removed === 0 ? 'No duplicates in it' : 'Duplicates removed'); } catch (e) { oops(e); } }],
  ['Delete', 'trash', () => confirm2('Delete ' + p.name + '?', 'The songs stay on the card.', 'Delete', async () => { await ML.pl({ op: 'delete', name: p.name }); toast('Deleted ' + p.name); if (S.parts[0] === 'playlist') go('#/music/playlists'); }), 'bad']]);
function playlistPage(v, name) {
  const lk = name === LIKED, p = lk ? { name: 'Liked songs', items: ML.liked().map((t) => t.idx), missing: [] } : ML.pls.find((x) => x.name === name);
  if (!p) return lost(v, 'This playlist was deleted', '#/music/playlists', 'Playlists');
  const src = { kind: 'Playlist', name: p.name, page: '#/music/playlist/' + encodeURIComponent(name) }, rows = p.items.map((i) => ML.by.get(i)), ok = rows.filter(Boolean), L = vlist('songs moves', 'ol');
  if (!lk) store.set('plused', { ...store.get('plused', {}), [p.name]: Date.now() });
  const rm = async (i) => { try { await ML.pl({ op: 'rm', name: p.name, pos: i }); } catch (e) { return oops(e); } toast('Removed from ' + p.name, rows[i] ? { undo: async () => { try { await ML.pl({ op: 'add', name: p.name, songs: [rows[i].idx] }); if (i < p.items.length - 1) await ML.pl({ op: 'move', name: p.name, pos: p.items.length - 1, to: i }); } catch (e) { oops(e); } } } : {}); };
  const mv = (from, to) => { if (to < 0 || to >= rows.length || from === to) return; ML.pl({ op: 'move', name: p.name, pos: from, to }).then(() => { const b = v.querySelector('[aria-posinset="' + (to + 1) + '"] .name'); if (b) b.focus({ preventScroll: true }); }, oops); };
  put(v, back('Playlists', '#/music/playlists'), detail(lk ? art(null, '', 'heartf') : art(ok[0] && ML.artUrl(ok[0])), p.name, rows.length ? count(rows.length, 'song') : 'Empty', [ok.length ? btn('Play', 'play', 'play', () => ML.play(ok, 0, src)) : null, more(p.name, () => (lk ? ML.listMenu(ok, src) : plMenu(p)))]),
    rows.length ? L.el : empty(lk ? 'heart' : 'music', lk ? 'No liked songs yet' : 'Nothing in it yet', lk ? 'Songs you like are listed here.' : 'Open a song’s menu, then Add to playlist.'));
  if (!rows.length) return;
  L.set(rows.length, (i) => {
    const t = rows[i], own = lk ? null : [i ? ['Move up', 'up', () => mv(i, i - 1)] : null, i < rows.length - 1 ? ['Move down', 'down', () => mv(i, i + 1)] : null, ['Remove from this playlist', 'x', () => rm(i)]].filter(Boolean);
    let r;
    if (t) r = songRow(t, { album: true, menu: () => ML.songMenu(t, own), play: () => ML.play(ok, ok.indexOf(t) < 0 ? 0 : rows.slice(0, i).filter(Boolean).length, src) });
    else { const m = (p.missing || []).find((x) => x.pos === i), n = (m && m.label) || 'Unknown', film = p.items[i] === -2; r = h('li', { class: 'row gone' }, h('button', { class: 'name', type: 'button', disabled: true }, art(null, '', film ? 'video' : 'music'), h('span', null, h('span', { class: 't el' }, n), h('span', { class: 's el' }, film ? 'Video' : 'Not on the card'))), h('span', { class: 's hm' }), h('span', { class: 'r hm' }), more(n, () => own)); }
    if (!lk) movable(r, i, mv);
    return r;
  });
  followNow(L);
}
// A row that can be moved: Alt + up / down, or dragged with the mouse.
function movable(r, i, mv) {
  r.addEventListener('keydown', (e) => { const d = e.altKey && (e.key === 'ArrowUp' ? -1 : e.key === 'ArrowDown' ? 1 : 0); if (d) { e.preventDefault(); e.stopPropagation(); mv(i, i + d); } });
  if (!matchMedia('(hover: hover)').matches) return;
  r.draggable = true;
  r.addEventListener('dragstart', (e) => { movable.from = i; movable.box = r.parentNode; e.dataTransfer.effectAllowed = 'move'; e.dataTransfer.setData('text/plain', ''); r.classList.add('drag'); });
  r.addEventListener('dragend', () => { r.classList.remove('drag'); movable.box = null; for (const x of document.querySelectorAll('.dropat')) x.classList.remove('dropat'); });
  r.addEventListener('dragover', (e) => { if (movable.box !== r.parentNode) return; e.preventDefault(); for (const x of r.parentNode.querySelectorAll('.dropat')) x.classList.remove('dropat'); r.classList.add('dropat'); });
  r.addEventListener('drop', (e) => { if (movable.box !== r.parentNode) return; e.preventDefault(); e.stopPropagation(); mv(movable.from, i); });
}
// The Folders tab of Music and Videos: the card's folders under `root`, opened as in Files.
async function folderRows(v, top, root, page, path, kind) {
  const box = h('div'), href = (p) => '#/' + page + (p ? '/' + enc(p) : ''); put(v, top, box);
  let d; try { d = await api('GET', '/api/files?' + q({ root, path, sort: 'name' })); } catch (e) { if (e.message !== 'unauthorized') put(box, failed("Couldn't open this folder", e, route)); return; }
  if (!box.isConnected) return;
  const parts = d.path ? d.path.split('/') : [], ents = d.entries.filter((e) => e.dir || kindOf(e.name) === kind);
  const src = { kind: 'Folder', name: parts[parts.length - 1] || root, page: href(d.path) };
  const row = (e) => { const p = join(d.path, e.name), now = !e.dir && PL.isFile(root, p), r = item(e.dir ? { href: href(p) } : { type: 'button', onclick: () => openMedia(root, p, 'name', src) }, e.dir ? ic('folder') : kind === 'video' ? art('/api/videos/thumb?' + q({ root, path: p }), 'v', 'video') : ic('music'), now ? [eq(), ' ', e.name] : e.name, e.dir ? '' : fmtB(e.size),
    more(e.name, () => [kind === 'music' ? ['Add to playlist', 'plus', () => ML.addTo(null, { root, path: p })] : null, e.dir ? null : ['Download', 'download', () => save(root, p)], ['Show in files', 'folder', () => go('#/files/card/' + enc(join(root, d.path)))]])); if (now) r.classList.add('now'); return r; };
  const crumbs = h('nav', { class: 'crumbs', 'aria-label': 'Folder' }, h('a', { href: href(''), 'aria-current': parts.length ? null : 'page' }, root), parts.map((p, i) => [ic('right'), h('a', { href: href(parts.slice(0, i + 1).join('/')), 'aria-current': i === parts.length - 1 ? 'page' : null }, p)]));
  const L = vlist('rows2'); put(box, crumbs, ents.length ? L.el : empty('folder', 'This folder is empty')); if (ents.length) { L.set(ents.length, (i) => row(ents[i])); followNow(L); }
}
// Where a film was left, by whoever watched it last: PocketOS or a browser. Outside the videos folder: this browser.
async function placeOf(root, path) {
  const p = root === 'videos' ? path : root === 'card' && path.startsWith('videos/') ? path.slice(7) : null; VL.list = null;
  const l = p && await soft(VL.load()), x = l && l.find((v) => v.path === p); return x ? x.at || 0 : store.get('v.' + root + '/' + path, 0);
}
// A song or a video of the card: its folder becomes what plays, as on the handheld.
async function openMedia(root, path, sort, src) {
  const film = kindOf(path) === 'video';
  if (PL.isFile(root, path) && (PL.here() || !film)) { if (film) go('#/playing'); else if (!PL.m.playing) PL.setPlaying(true); return true; }
  if (film) OUTPUT.unlock(); // while the tap still counts
  const at = film ? await placeOf(root, path) : 0;
  return PL.play({ file: { root, path }, sort, source: src, at: at > 5 ? at * 1000 : undefined }, { here: film }).then((r) => { if (r && film) { go('#/playing'); if (at > 5) toast('Goes on at ' + fmtT(at), { key: ['Start over', () => PL.seekTo(0)] }); } return r; });
}
