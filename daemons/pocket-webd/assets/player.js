// SPDX-License-Identifier: AGPL-3.0-only
// The player. There is one, in pocket-musicd on the handheld: it owns the
// list, the item, the place, play / pause, shuffle and repeat. This page shows
// it and sends commands. The sound comes out of the handheld or of one browser
// ("output"); when that is this page, the audio element (or the video, video.js)
// follows the state it is told and reports back what it really does
// (docs/web-companion.md "One player").
'use strict';

const REPORT_MS = 4000, REPORT_PAUSED_MS = 30000; // musicd gives a silent browser up after 12 s, paused after 90 s
const PREFETCH_S = 25, PREFETCH_MAX = 64 << 20;
const pageId = () => [...crypto.getRandomValues(new Uint8Array(12))].map((b) => b.toString(16).padStart(2, '0')).join('');
const session = { get: (k) => { try { return sessionStorage.getItem(k); } catch (_) { return null; } },
  set: (k, v) => { try { v == null ? sessionStorage.removeItem(k) : sessionStorage.setItem(k, v); } catch (_) { /* private mode */ } } };

// A tenth of a second of silence: played inside a tap, it earns the right to
// start the song a moment later, when the handheld has answered.
function silence() {
  const n = 800, b = new DataView(new ArrayBuffer(44 + n)), str = (o, s) => [...s].forEach((c, i) => b.setUint8(o + i, c.charCodeAt(0)));
  str(0, 'RIFF'); b.setUint32(4, 36 + n, true); str(8, 'WAVEfmt '); b.setUint32(16, 16, true); b.setUint16(20, 1, true); b.setUint16(22, 1, true);
  b.setUint32(24, 8000, true); b.setUint32(28, 8000, true); b.setUint16(32, 1, true); b.setUint16(34, 8, true); str(36, 'data'); b.setUint32(40, n, true);
  for (let i = 0; i < n; i++) b.setUint8(44 + i, 128);
  return new Blob([b], { type: 'audio/wav' });
}

// ------------------------------------------------------------------ this page as the output
const OUTPUT = {
  au: null, id: '',
  get a() { return FILM.active ? FILM : this.au; }, // what sounds here: the audio element or the video
  seq: null,       // the order this element follows; null = it plays nothing
  file: null,      // token of what is loaded
  want: false,     // it should be sounding
  went: false,     // went on to the next song by itself, musicd's answer is on its way
  at: 0,           // where to start once the file is open
  sounding: false, // it was really heard since it was last asked to play
  sure: true,      // the name is this page's alone
  lost: 0, asking: false, leaving: false, // out_lost as last seen; asking to be the output again; the page is being closed
  silent: false,   // the silent sound of unlock() is on
  unlocked: false, fails: 0, retryT: 0,
  next: { file: null, url: null },
  init() {
    const a = (this.au = new Audio());
    a.preload = 'auto';
    this.setVol(store.get('vol', 80));
    const kept = session.get('pl.id');
    this.id = kept || pageId();
    session.set('pl.id', this.id);
    for (const e of ['loadedmetadata', 'playing', 'waiting', 'play', 'pause', 'ended', 'error', 'timeupdate']) a.addEventListener(e, () => this.ev(e, a));
    const loop = () => { if (this.a.readyState > 2 && !this.blocked) this.outside(); if (this.seq != null) this.report(); this.loopT = setTimeout(loop, this.want ? REPORT_MS : REPORT_PAUSED_MS); };
    this.pace = () => { clearTimeout(this.loopT); this.loopT = setTimeout(loop, this.want ? REPORT_MS : REPORT_PAUSED_MS); };
    this.pace();
    // The page goes away: say so now. If it was only a reload, the new page takes over.
    addEventListener('pagehide', () => {
      this.leaving = true;
      if (this.seq == null) return;
      if (FILM.active) FILM.place10(true);
      session.set('pl.was', String(Date.now()));
      fetch('/api/music/output', { method: 'POST', keepalive: true, credentials: 'same-origin', headers: { 'X-CSRF-Token': S.csrf, 'Content-Type': 'application/json' }, body: JSON.stringify({ id: this.id, to: 'gone' }) }).catch(() => {});
    });
    addEventListener('pageshow', (e) => { this.leaving = false; if (e.persisted && this.seq != null) this.report(); });
    // A duplicated tab starts with a copy of the id: the newcomer takes another.
    if (typeof BroadcastChannel !== 'undefined') {
      const ch = new BroadcastChannel('pocketos-player'), me = pageId();
      this.sure = !kept; // until then this page does nothing: the name may be another tab's
      setTimeout(() => { if (!this.sure) { this.sure = true; PL.settle(); } }, 250);
      ch.onmessage = (e) => {
        const d = e.data || {};
        if (d.id !== this.id || d.me === me) return;
        if (d.type === 'hello') ch.postMessage({ type: 'taken', id: this.id, to: d.me });
        else if (d.type === 'taken' && d.to === me) { this.id = pageId(); session.set('pl.id', this.id); this.sure = true; if (this.seq != null) this.stop(); SSE.close(); SSE.open(); PL.settle(); PL.paint(); }
      };
      ch.postMessage({ type: 'hello', id: this.id, me });
    }
  },
  setVol(v) { this.vol = v; this.au.volume = FILM.volume = Math.min(1, Math.max(0, v / 100)); store.set('vol', v); },
  // What the audio element and the video say.
  ev(e, el) {
    if (el !== this.a || this.silent || (this.seq == null && e !== 'error')) return;
    const a = el;
    if (e === 'loadedmetadata') { if (this.at > 0.05 && Math.abs(a.currentTime - this.at) > 0.3) a.currentTime = Math.min(this.at, Math.max(0, (a.duration || this.at) - 0.2)); this.at = 0; if (!this.want) this.report(); PL.paint(); }
    else if (e === 'playing') { this.fails = 0; this.sounding = true; this.failed = null; this.report(); PL.paint(); }
    else if (e === 'waiting') { this.report(); PL.paint(); }
    else if (e === 'play') { if (!this.want) { this.want = true; PL.cmd('play'); } }
    // Paused, and not by us: the lock screen, unplugged headphones, a call.
    // (A play() the browser refuses also ends in 'pause': that one was never heard.)
    else if (e === 'pause') { if (this.sounding) this.outside(); } else if (e === 'ended') this.ended();
    else if (e === 'error') { if (a === FILM) this.cant(); else if (this.file && a.getAttribute('src')) this.broken(); }
    else if (e === 'timeupdate') this.prefetch();
  },
  outside() {
    if (this.seq == null || !this.want || !this.a.paused || this.a.ended || this.went) return;
    this.want = false; this.report(); PL.cmd('pause');
  },
  // After a reload of the page that was playing: ask to be the output again.
  comeBack() {
    const was = +session.get('pl.was') || 0;
    session.set('pl.was', null);
    if (Date.now() - was < 60000) this.send({ id: this.id, seq: 0, pos: 0, len: 0, state: 'waiting' }).catch(() => {});
  },
  // Inside a tap: earns the right to start a moment later.
  unlock() {
    if (!FILM.active) FILM.v.load();
    if (this.unlocked || !this.au.paused || this.file) return;
    this.silent = true;
    this.au.src = URL.createObjectURL(silence());
    this.au.play().then(() => { this.unlocked = true; }, () => {});
  },
  url: (file) => '/api/music/file/' + file,
  // The state, whenever it is new. Does what it says, at most once per order.
  follow(m, busy) {
    if (!this.sure) return;
    if (!PL.here()) {
      // Given up because nothing was heard from here, not moved by somebody: ask before letting go.
      // The handheld answers that this page is the output again, or that it is not (then we come by here once more).
      if (this.seq != null && m.available && !m.out && m.out_lost !== this.lost && !this.leaving) { this.asking = true; this.lost = m.out_lost; this.report(); }
      if (this.asking && m.available) return;
      if (this.seq != null || (this.silent && !busy)) this.stop();
      return;
    }
    this.lost = m.out_lost; this.asking = false;
    if (m.next_file !== this.next.file) this.setNext(m.next_file);
    if (m.oseq !== this.seq) {
      const went = this.went && m.file === this.file;
      const first = this.seq == null, a = this.a;
      this.seq = m.oseq; this.went = false;
      if (m.file && went) { if (a.ended) { this.ended(); return; } }
      else if (m.file && m.file === this.file && !a.error) {
        const to = m.posms / 1000;
        if (a.readyState < 1) { this.at = to; if (a === FILM) a.currentTime = to; }
        else if (Math.abs(a.currentTime - to) > 0.3) a.currentTime = to;
      } else this.load(m, m.posms / 1000);
      if (first) { this.want = false; this.setVol(m.out_vol); }
    } else if (m.file && m.file !== this.file && !this.went) this.load(m, m.posms / 1000);
    if (!busy && this.file) this.run(m.playing);
    if (!busy && Math.abs(this.vol - m.out_vol) > 1) this.setVol(m.out_vol);
    this.media();
  },
  load(m, at) {
    const a = this.au, file = m.file || null, old = this.blob, n = this.next;
    clearTimeout(this.retryT); clearTimeout(this.skipT);
    this.silent = this.sounding = false;
    this.file = file; this.at = at || 0; this.blob = null;
    if (m.video && m.card && file) {
      this.at = 0; if (a.getAttribute('src')) { a.pause(); a.removeAttribute('src'); a.load(); }
      FILM.load(m.card, at);
    } else {
      if (FILM.active) FILM.unload();
      if (!file) { a.removeAttribute('src'); a.load(); if (m.title) this.report('failed'); return; }
      if (file === n.file && n.url) { this.blob = n.url; n.url = null; }
      a.src = this.blob || this.url(file);
    }
    if (old) URL.revokeObjectURL(old);
    if (this.want) this.start();
  },
  run(on) {
    if (on === this.want && (!on || !this.a.paused || this.blocked)) return;
    this.want = on; this.blocked = false; this.pace();
    if (on) this.start();
    else { this.a.pause(); this.report(); }
  },
  start() {
    this.sounding = !this.a.paused;
    this.a.play().then(() => { this.blocked = false; this.unlocked = true; }, (e) => this.refused(e));
  },
  refused(e) {
    if (e.name !== 'NotAllowedError' || !this.want) return; // AbortError: something newer came; the rest reports through 'error'
    this.blocked = true; this.report(); PL.paint();
  },
  stop() {
    clearTimeout(this.retryT); clearTimeout(this.skipT);
    this.want = this.went = this.silent = this.blocked = this.asking = false; this.seq = this.file = null; this.at = 0; this.end = null;
    this.setNext(null);
    if (FILM.active) FILM.unload();
    this.au.pause(); this.au.removeAttribute('src'); this.au.load();
    if (this.blob) { URL.revokeObjectURL(this.blob); this.blob = null; }
    this.media();
  },
  // On to the next at once, without waiting for an answer: a locked phone only
  // lets a page go on that is still making sound. (A video waits for the answer.)
  ended() {
    if (this.silent || this.seq == null) return;
    const d = this.a.duration || 0;
    this.end = { id: this.id, seq: this.seq, pos: d, len: d, state: 'ended' };
    if (this.next.file && !this.next.film) { this.went = true; this.load({ file: this.next.file }, 0); }
    this.pump();
  },
  // The file did not load or broke off: no connection, an old name, or not playable here.
  async broken() {
    const file = this.file, at = this.a.currentTime || this.at;
    let r = null;
    try { r = await fetch(this.url(file), { headers: { Range: 'bytes=0-1' }, credentials: 'same-origin' }); } catch (_) { /* offline */ }
    if (this.file !== file) return;
    if (r && (r.status === 429 || r.status >= 500)) r = null; // busy, not unplayable
    if (r && r.ok && ++this.fails < 3 || !r) {
      this.report();
      clearTimeout(this.retryT);
      this.retryT = setTimeout(() => { if (this.file === file) this.load({ file }, at); }, r ? 300 : Math.min(8000, 1000 * 2 ** Math.min(3, this.fails)));
      if (!r) this.fails++;
      return;
    }
    if (r.status === 401) { lockedOut(); return; }
    this.cant();
  },
  // Not playable here. A video in a list is skipped when nobody chooses within ten seconds.
  cant() {
    this.failed = this.seq; this.report('failed'); PL.paint();
    clearTimeout(this.skipT);
    if (PL.m.video && PL.m.count > 1) this.skipT = setTimeout(() => { if (this.failed === this.seq && this.seq != null) PL.cmd('next'); }, 10000);
  },
  setNext(file) {
    if (this.next.url) URL.revokeObjectURL(this.next.url);
    if (this.next.ac) this.next.ac.abort();
    this.next = { file: file || null, url: null, film: false };
    this.nextKind();
  },
  nextKind() { const m = PL.m, t = m && S.queue && S.queue[m.next]; this.next.film = t ? !!t.video : !!(m && m.video); },
  // The next song is fetched before this one ends, so a short loss of Wi-Fi between songs is not heard.
  async prefetch() {
    const a = this.a, n = this.next;
    if (this.silent || !n.file || n.film || n.asked || !this.want || !(a.duration - a.currentTime < PREFETCH_S)) return;
    n.asked = true; n.ac = new AbortController();
    try {
      const r = await fetch(this.url(n.file), { credentials: 'same-origin', signal: n.ac.signal });
      if (!r.ok || +r.headers.get('content-length') > PREFETCH_MAX) { n.ac.abort(); return; }
      const b = await r.blob();
      if (this.next === n) n.url = URL.createObjectURL(b);
    } catch (_) { /* it is streamed then */ }
  },
  // ---- reports: one at a time, the newest wins, "ended" is never dropped
  state() { return this.blocked ? 'blocked' : this.failed != null && this.failed === this.seq ? 'failed' : !this.want ? 'paused' : this.a.paused || this.a.readyState < 3 || this.a.seeking ? 'waiting' : 'playing'; },
  report(state) {
    if (this.seq == null || this.silent) return;
    this.due = state || true;
    this.pump();
  },
  async pump() {
    if (this.busy) return;
    if (!this.end && (!this.due || this.went || this.seq == null)) return;
    this.busy = true;
    const a = this.a, end = this.end, due = this.due;
    const body = end || { id: this.id, seq: this.seq, pos: this.at || a.currentTime || 0, len: isFinite(a.duration) ? a.duration || 0 : 0, state: typeof due === 'string' ? due : this.state() };
    if (!end) this.due = null;
    let wait = 0;
    try {
      const gone = await this.send(body);
      if (this.end === end) this.end = null;
      if (gone && this.seq != null) this.stop();
      this.misses = 0;
    } catch (e) {
      if (e.message === 'unauthorized') { this.stop(); this.busy = false; return; }
      if (this.seq != null) this.due = this.due || due || true;
      wait = Math.min(4000, 500 * 2 ** Math.min(3, this.misses = (this.misses || 0) + 1));
    }
    setTimeout(() => { this.busy = false; this.pump(); }, wait);
  },
  async send(body) {
    const r = await api('POST', '/api/music/report', body, 8000);
    this.asking = false;
    PL.take(r.music);
    return !!r.gone;
  },
  // ---- lock screen and media keys
  media() {
    if (!('mediaSession' in navigator)) return;
    const ms = navigator.mediaSession, on = this.seq != null, c = on ? PL.cur() : null;
    if (!this.wired) {
      this.wired = true;
      const set = (k, f) => { try { ms.setActionHandler(k, f); } catch (_) { /* not known here */ } };
      set('play', () => PL.setPlaying(true)); set('pause', () => PL.setPlaying(false)); set('stop', () => PL.setPlaying(false));
      set('previoustrack', () => PL.prev()); set('nexttrack', () => PL.next());
      set('seekto', (d) => PL.seekTo(d.seekTime));
      set('seekbackward', (d) => PL.seekTo(PL.pos() - (d.seekOffset || 10))); set('seekforward', (d) => PL.seekTo(PL.pos() + (d.seekOffset || 10)));
    }
    const key = c ? [c.title, c.artist, c.album, c.pic].join('|') : '';
    if (window.MediaMetadata && this.mediaKey !== key) {
      this.mediaKey = key;
      ms.metadata = c ? new MediaMetadata({ title: c.title, artist: c.artist || '', album: c.album || '', artwork: c.pic ? [{ src: c.pic }] : [] }) : null;
    }
    ms.playbackState = !c ? 'none' : this.want ? 'playing' : 'paused';
    const d = this.a.duration;
    try { if (c && isFinite(d) && d > 0) ms.setPositionState({ duration: d, position: Math.min(d, this.a.currentTime), playbackRate: 1 }); } catch (_) { /* */ }
  },
};

// ------------------------------------------------------------------ the one player, as this page shows it
const PL = {
  panels: new Set(), m: null, at: 0, boot: '', rev: 0, busy: 0, moving: null, lost: null,
  get shuffle() { return !!(this.m && this.m.shuffle); },
  get repeat() { return this.m ? this.m.repeat || 0 : 0; },
  init() {
    FILM.init(); OUTPUT.init(); this.build();
    setInterval(() => { if (this.m && this.m.playing && !document.hidden) this.clock(); }, 1000);
  },
  // Every answer and every event comes through here; one that was overtaken is dropped.
  take(m) {
    if (!m) return;
    if (m.boot) {
      if (m.boot === this.boot && m.rev <= this.rev) return;
      this.boot = m.boot; this.rev = m.rev;
    }
    const was = this.m;
    if (this.volWant != null) m[m.out ? 'out_vol' : 'vol'] = this.volWant; // not told yet: the slider stays where it was put
    this.m = m; this.at = performance.now();
    if (was && was.out && !m.out && m.out_lost !== was.out_lost) this.lost = { name: was.out_id === OUTPUT.id ? '' : was.out_name, title: m.title };
    else if (m.out || m.playing || (this.lost && this.lost.title !== m.title)) this.lost = null;
    if (m.available && m.qrev !== S.qrev) this.queue(m.qrev);
    OUTPUT.follow(m, this.busy > 0);
    if (m.available) ML.onGen(m.lrev);
    this.paint();
  },
  // The list that plays; asked for only when it is another one or was changed.
  async queue(rev) {
    S.qrev = rev;
    try { const r = await api('GET', '/api/music/tracks'); if (S.qrev !== rev) return; S.qrev = r.qrev; S.queue = r.tracks; OUTPUT.nextKind(); this.paint(); } catch (_) { S.qrev = null; }
  },
  // 'here' (this page), 'pocket', or 'other' (another browser, or another tab)
  where() { const m = this.m; return !m || !m.out ? 'pocket' : m.out_id === OUTPUT.id ? 'here' : 'other'; },
  here() { return this.where() === 'here'; },
  film() { return this.here() && FILM.active; },
  nameOf(w) { return w === 'here' ? 'This browser' : w === 'other' ? (this.m && this.m.out_name) || 'Another browser' : 'PocketOS'; },
  needsTap() { return this.here() && (OUTPUT.blocked || this.m.out_err === 'blocked'); },
  pos() {
    const m = this.m; if (!m) return 0;
    if (this.here() && OUTPUT.file && !OUTPUT.at && (FILM.active || OUTPUT.a.readyState > 0)) return OUTPUT.a.currentTime;
    const p = m.posms / 1000 + (m.playing && !m.out_err ? (performance.now() - this.at) / 1000 : 0);
    return m.dur ? Math.min(m.dur, p) : p;
  },
  dur() { return (this.film() && FILM.duration) || (this.m && this.m.dur) || 0; },
  // What is playing, wherever it plays.
  cur() {
    const m = this.m;
    if (!m || !m.available || m.stopped || !m.title) return null;
    const t = (!m.custom && S.queue && S.queue[m.idx]) || {}, video = !!m.video || m.kind === 1, from = m.folder_queue && m.card ? base(dirOf(m.card.path)) || CARD[m.card.root] || m.card.root : '';
    return { title: m.title || t.title || '', artist: video ? '' : m.artist || t.artist || '', album: t.album || '', albumartist: t.albumartist || '', idx: m.idx,
      playing: m.playing, video, from, dir: m.card ? dirOf(m.card.path) : '', root: m.card && m.card.root, pic: video ? (m.card ? '/api/videos/thumb?' + q(m.card) : null) : ML.artUrl(t.title ? t : { title: m.title, artist: m.artist }) };
  },
  isNow(t) { const m = this.m; return !!m && !m.stopped && !m.video && !!m.title && m.title === t.title && (m.artist || '') === (t.artist || '') && (!t.album || !S.queue || !S.queue[m.idx] || (S.queue[m.idx].album === t.album && S.queue[m.idx].track === t.track)); },
  isFile(root, path) { const c = this.m && !this.m.stopped && this.m.title && this.m.card; return !!c && (c.root === root ? c.path === path : c.root === 'card' ? c.path === root + '/' + path : root === 'card' && path === c.root + '/' + c.path); },
  // Every state in words (docs/ux/web-companion-v2.md 6.4): cap + name = where, b + t = what is up, keys = the ways on.
  state() {
    const m = this.m, w = this.where(), c = this.cur(), s = { k: 'ok', w, name: this.nameOf(w), icon: w === 'pocket' ? 'handheld' : w === 'here' ? 'browser' : 'laptop', c, playing: !!(c && c.playing), keys: [] };
    const play = ['Play here', 'play', () => this.move(OUTPUT.id, true)], pocket = ['Play on PocketOS', '', () => this.move('', true)];
    const set = (k, cap, b, t, keys, o) => Object.assign(s, { k, cap, b, t: t || '', keys: keys || [] }, o);
    if (P.asleep) return set('asleep', 'Asleep', 'PocketOS is asleep', 'Press its power button to wake it.', null, { name: 'PocketOS', icon: 'moon', off: true, playing: false });
    if (P.down || (m && !m.available)) return set('down', 'Not connected', P.down ? "Can't reach PocketOS" : 'The player is not running', P.down ? wait() : '', [['Try now', '', retryNow]], { name: 'PocketOS', icon: 'warn', off: true, bad: true, playing: false });
    if (this.moving) return set('moving', 'Moving to', 'Moving to ' + (this.moving.name === 'This browser' ? 'this browser' : this.moving.name) + '…', '', [['Cancel', '', () => this.moving.stop()]], { name: this.moving.name, icon: this.moving.icon, busy: true, playing: false });
    if (!c) { const h1 = this.startHere(); return set('idle', 'Will play on', '', '', null, { name: h1 ? 'This browser' : 'PocketOS', icon: h1 ? 'browser' : 'handheld' }); }
    if (w === 'here' && (OUTPUT.failed != null && OUTPUT.failed === OUTPUT.seq || m.out_err === 'failed')) return set('cant', 'Stopped on', "This browser can't play this " + (c.video ? 'video' : 'file'), (c.video && FILM.failedWith) || (m.card ? ext(m.card.path).toUpperCase() : ''), [pocket, ['Skip', 'quiet', () => this.next()]], { bad: true, playing: false, short: "Can't play here" });
    if (this.needsTap()) return set('tap', 'Ready on', 'Ready to play here', 'Browsers need one tap first.', [['Tap to play', 'play', () => this.setPlaying(true)]], { playing: false });
    if (w === 'pocket' && this.lost) { const n = this.lost.name || 'The browser'; return set('gone', 'Paused on', n + ' went away', 'Paused at ' + fmtT(this.pos()) + '.', [play, pocket], { short: n + ' left' }); }
    if (w === 'pocket' && m.released) return set('game', 'Paused on', S.news.game ? "A game is using the handheld's sound" : "The handheld is using its sound", '', [play], { short: S.news.game ? 'A game has the sound' : 'The sound is in use', playing: false });
    if (w === 'pocket' && c.video) return set('video', 'Video on', 'A video is playing on PocketOS', '', [['Watch here', '', () => this.move(OUTPUT.id, true)]], { short: 'Video on PocketOS' });
    s.cap = c.playing ? 'Playing on' : 'Paused on';
    s.buf = w === 'here' && c.playing && OUTPUT.want && (OUTPUT.a.readyState < 3 || OUTPUT.a.seeking);
    return s;
  },
  startHere: () => store.get('start', 'browser') === 'browser',
  // ---- commands: the answer carries the state after it
  async run(url, body, quiet) {
    this.busy++;
    try {
      const r = await api('POST', url, body, 10000);
      this.busy--; this.take(r.music); this.settle();
      return r;
    } catch (e) {
      this.busy--; this.settle();
      if (e.message === 'end_of_queue') toast('That was the last one'); else if (!quiet) oops(e);
      if (e.status) tick();
      return null;
    }
  },
  // States that came while a command was under way did not touch play / pause.
  settle() { if (!this.busy && this.m) { OUTPUT.follow(this.m, false); this.paint(); } },
  cmd(cmd, value) { return this.run('/api/music/cmd', value === undefined ? { cmd } : { cmd, value: Math.round(value) }); },
  // Start something: `hand` = body for /api/music/play. It plays wherever the sound comes out now;
  // with nothing loaded, where Settings says; a video a person opens (`here`) always in this browser.
  async play(hand, o) {
    o = o || {};
    if (P.asleep || P.down) { toast(P.asleep ? 'PocketOS is asleep' : "Can't reach PocketOS", { bad: true }); return null; }
    if (o.here || (!this.here() && this.where() === 'pocket' && !this.cur() && this.startHere())) { hand = { ...hand, to: OUTPUT.id, vol: OUTPUT.vol }; }
    if (this.here() || hand.to) OUTPUT.unlock();
    if (hand.at != null) hand = { ...hand, at: Math.round(hand.at) }; // whole milliseconds, a place is kept with fractions
    if (o.shuffle != null && this.shuffle !== o.shuffle) await this.cmd('shuffle', o.shuffle ? 1 : 0);
    const r = await this.run('/api/music/play', hand);
    if (!r && !this.here()) OUTPUT.stop();
    if (r && r.same && !this.m.playing) this.setPlaying(true);
    return r;
  },
  // Always a clear play or pause: two people pressing at once must not cancel each other out.
  setPlaying(on) {
    const m = this.m; if (!m) return;
    this.freeze(); m.playing = on;
    if (this.here()) {
      if (on && OUTPUT.file) { OUTPUT.want = true; OUTPUT.blocked = false; OUTPUT.start(); }
      else if (!on) { OUTPUT.want = false; OUTPUT.a.pause(); }
      OUTPUT.pace();
    }
    this.paint();
    this.cmd(on ? 'play' : 'pause').then(() => OUTPUT.report());
  },
  freeze() { const m = this.m; if (m) { m.posms = this.pos() * 1000; this.at = performance.now(); } },
  toggle() { const s = this.state(); if (s.off || s.busy) return; if (s.k === 'tap') this.setPlaying(true); else if (s.k === 'game') this.move(OUTPUT.id, true); else if (s.c) this.setPlaying(!s.c.playing); },
  next() { if (this.cur()) { OUTPUT.blocked = false; return this.cmd('next'); } },
  prev() { if (this.cur()) return this.cmd('prev'); },
  seekTo(sec) {
    const m = this.m, d = this.dur(); if (!m || !d || (m.kind === 1 && !m.out)) return;
    sec = Math.max(0, Math.min(d, sec));
    if (this.here() && (FILM.active || OUTPUT.a.readyState > 0)) OUTPUT.a.currentTime = Math.min(sec, Math.max(0, d - 0.2));
    m.posms = sec * 1000; this.at = performance.now(); this.clock();
    this.cmd('seek_to', sec * 1000);
  },
  // 0..100, of whatever makes the sound (PocketOS can be boosted above 100 on the handheld).
  volNow() { const m = this.m; return !m ? OUTPUT.vol : m.out ? m.out_vol : m.vol; },
  volume(v) {
    const m = this.m; if (!m) return;
    v = Math.round(Math.max(0, Math.min(100, v)));
    if (this.here()) OUTPUT.setVol(v);
    if (m.out) m.out_vol = v; else m.vol = v;
    this.volWant = v;
    this.volT = this.volT || setTimeout(async () => {
      const x = this.volWant;
      await this.cmd(this.m.out ? 'out_vol' : 'vol', x);
      this.volT = 0;
      if (this.volWant === x) this.volWant = null; else this.volume(this.volWant);
    }, 80);
    this.paint();
  },
  setShuffle() { this.cmd('shuffle', this.shuffle ? 0 : 1); },
  setRepeat() { this.cmd('repeat', (this.repeat + 1) % 3); },
  setAutoplay() { this.cmd('autoplay', this.m.autoplay ? 0 : 1); },
  // An item of the list, by its own number: the list stays as it is, a stale click plays nothing else.
  jump(i) { const t = S.queue[i]; if (!t || !t.uid) return this.cmd('select', i); if (this.here()) OUTPUT.unlock(); return this.run('/api/music/queue', { op: 'jump', uid: t.uid, from: i, rev: S.qrev }); },
  edit(op, o) { return this.run('/api/music/queue', { op, ...o }); },
  // Where the sound comes out: a page's id, '' = the handheld. Call it from a tap. Given up after 8 s: back to where it was.
  async move(id, play) {
    const m = this.m, was = m && m.out ? m.out_id : '', ran = !!(m && m.playing); if (!m || this.moving || this.state().off) return;
    if (id === was) { if (play && !ran) this.setPlaying(true); return; }
    const pg = (S.news.pages || []).find((p) => p.id === id), mv = (this.moving = { id, name: id === OUTPUT.id ? 'This browser' : id ? (pg && pg.label) || 'Another browser' : 'PocketOS', icon: id === OUTPUT.id ? 'browser' : id ? 'laptop' : 'handheld' });
    const over = () => { clearTimeout(mv.t); if (this.moving === mv) this.moving = null; this.paint(); };
    const to = (x) => (x ? { id: x, to: 'browser', vol: x === OUTPUT.id ? OUTPUT.vol : undefined } : { id: OUTPUT.id, to: 'handheld' });
    mv.stop = async () => { if (this.moving !== mv) return; over(); const n = this.nameOf(was === OUTPUT.id ? 'here' : was ? 'other' : 'pocket'); await this.run('/api/music/output', to(was), true); if (ran && this.m && !this.m.playing) this.setPlaying(true); toast("Couldn't move the sound. Still " + (ran ? 'playing ' : '') + 'on ' + n + '.', { bad: true }); };
    mv.t = setTimeout(mv.stop, 8000); mv.done = over; this.paint();
    if (id === OUTPUT.id) OUTPUT.unlock();
    if (this.here()) { // stop here first and tell the exact place, so nothing is heard twice
      const a = OUTPUT.a;
      this.busy++; OUTPUT.want = false; a.pause();
      await OUTPUT.send({ id: OUTPUT.id, seq: OUTPUT.seq || 0, pos: a.currentTime || 0, len: a.duration || 0, state: 'paused' }).catch(() => {});
      this.busy--;
    }
    const r = await this.run('/api/music/output', to(id));
    if (this.moving !== mv) return;
    if (!r) { over(); if (!this.here()) OUTPUT.stop(); if (ran && this.m && !this.m.playing) this.setPlaying(true); return; }
    if (play && !this.m.playing) this.setPlaying(true);
    if (id === OUTPUT.id && this.m.video && !this.m.file) { over(); return; }
    this.arrived();
  },
  // Is the sound where it was sent?
  arrived() {
    const mv = this.moving, m = this.m; if (!mv || !m || this.busy) return;
    if ((m.out ? m.out_id : '') !== mv.id) return;
    if (!mv.id || !m.playing || m.out_err || m.out_up || (mv.id === OUTPUT.id && (OUTPUT.sounding || OUTPUT.blocked))) mv.done();
  },
  // The picker: PocketOS, this browser, the other browsers that are open.
  picker(anchor) {
    const box = h('div', { class: 'body outs', role: 'radiogroup', 'aria-labelledby': 'dto' });
    const paint = () => {
      const m = this.m || {}, s = this.state(), cur = m.out ? m.out_id : '', f = document.activeElement, at = f && box.contains(f) ? f.dataset.k : null, others = (S.news.pages || []).filter((p) => p.id !== OUTPUT.id), n = {};
      const rows = [['', 'PocketOS', 'handheld', P.asleep ? 'Asleep' : P.down ? 'Not reachable' : m.released ? (S.news.game ? 'A game is using the sound' : 'The sound is in use') : ''], [OUTPUT.id, 'This browser', 'browser', s.k === 'cant' ? "Can't play this file" : ''],
        ...others.map((p) => { n[p.label] = (n[p.label] || 0) + 1; return [p.id, p.label + (n[p.label] > 1 ? ' (' + n[p.label] + ')' : ''), 'laptop', '']; })];
      if (cur && !rows.some((r) => r[0] === cur)) rows.push([cur, m.out_name || 'Another browser', 'laptop', '']);
      put(box, rows.map(([id, name, icon, why]) => { const on = id === cur, vol = on ? this.volRow(name + (id === OUTPUT.id ? "'s volume" : ' volume')) : null;
        return [h('button', { class: 'out', type: 'button', role: 'radio', 'data-k': id || 'pocket', 'aria-checked': String(on), 'aria-disabled': why && !on ? 'true' : null, onclick: () => { if (why && !on) return; me.close(); this.move(id, !!s.playing); } }, h('span', { class: 'oi' }, ic(icon)), h('span', { class: 'grow' }, h('b', { class: 'el' }, name), why ? h('small', null, why) : null), on ? (s.playing ? eq() : ic('check')) : null), vol]; }));
      if (at) { const b = box.querySelector('[data-k="' + at + '"]'); if (b) b.focus(); }
    };
    const key = () => [this.m && this.m.out_id, this.m && this.m.playing, this.m && this.m.released, P.asleep, P.down, JSON.stringify(S.news.pages)].join('|');
    const me = pop(anchor || this.pill || document.body, h('div', { class: 'dialog', role: 'dialog', 'aria-modal': 'true', 'aria-labelledby': 'dto' }, h('header', null, h('h2', { id: 'dto' }, 'Where the sound comes out')), box), { up: true, closed: () => { this.pickUp = null; } });
    let was = key(); paint(); arrows(box, '.out:not([aria-disabled])');
    this.pickUp = () => { const k = key(); if (k !== was) { was = k; paint(); } for (const u of this.vols || []) u(); };
    const on = box.querySelector('[aria-checked=true]'); if (on) on.focus();
  },
  volRow(label) {
    const r = range('', label, (v) => this.volume(v), (v) => this.volume(v), 100), n = h('span', { class: 'num muted' }), l = h('label', { class: 'volrow' }, ic('vol'), r, n);
    const up = () => { const v = this.volNow(); r.set(Math.min(100, v), v + ' percent'); n.textContent = v; }; up();
    this.vols = [...(this.vols || []).filter((u) => u.el.isConnected), Object.assign(up, { el: l })];
    return l;
  },
  // Like, volume, shuffle, repeat: in the bar on a computer, under the cover on a tablet, on the phone's player.
  extras(num) {
    const like = ibtn('Like', 'heart', 'quiet', () => { const t = ML.find(this.cur()); if (t) ML.like(t, !t.liked, true); }), sh = ibtn('Shuffle', 'shuffle', 'quiet', () => this.setShuffle()), rp = ibtn('Repeat', 'repeat', 'quiet', () => this.setRepeat());
    const r = range('', 'Volume', (v) => this.volume(v), (v) => this.volume(v), 100), n = h('span', { class: 'num muted' }), vol = h('label', { class: num ? 'volrow' : 'dk-vol' }, ic('vol'), r, num ? n : null); let k = '';
    const set = (b, icon, label, on) => { b.classList.toggle('on', on); b.setAttribute('aria-pressed', String(on)); b.setAttribute('aria-label', label); b.title = label; if (b.key !== icon) { b.key = icon; put(b, ic(icon)); } };
    return { like, vol, shuffle: sh, repeat: rp, upd: (s) => {
      const c = s.c, t = c && !c.video ? ML.find(c) : null, dis = !!(s.off || s.busy || !c), v = this.volNow(), x = [c && c.title, t && t.liked, !!t, dis, this.shuffle, this.repeat, v, s.name].join('|'); if (x === k) return; k = x;
      like.disabled = !t; set(like, t && t.liked ? 'heartf' : 'heart', t && t.liked ? 'Liked. Remove from liked songs' : 'Like', !!(t && t.liked)); like.classList.toggle('none', !!(c && c.video));
      sh.disabled = rp.disabled = dis; set(sh, 'shuffle', 'Shuffle, ' + (this.shuffle ? 'on' : 'off'), this.shuffle); set(rp, this.repeat === 2 ? 'repeat1' : 'repeat', ['Repeat, off', 'Repeat all', 'Repeat one song'][this.repeat], this.repeat > 0);
      r.disabled = !!s.off; r.set(Math.min(100, v), v + ' percent'); r.setAttribute('aria-label', s.name === 'This browser' ? "This browser's volume" : s.name + ' volume'); n.textContent = v;
    } };
  },
  // ---- the bottom bar: the one place for the controls. Built once, changed in place, so a click never lands on a key that was just replaced.
  build() {
    const r = (this.r = {}), key = (l, i, fn) => ibtn(l, i, '', fn);
    r.seek = range('seekbar', 'Position in the song', (p) => this.seekTo((p / 100) * this.dur()));
    r.art = h('span'); r.t = h('span', { class: 't el' }); r.sp = h('span', { class: 's el only-p' }); r.s = h('span', { class: 's el hide-p' });
    r.now = h('a', { class: 'dk-now', href: '#/playing' }, r.art, h('span', { class: 'grow' }, r.t, r.sp, r.s));
    r.prev = key('Previous', 'prev', () => this.prev()); r.next = key('Next', 'next', () => this.next()); r.time = h('span', { class: 'dk-time num only-c' });
    r.pp = h('button', { class: 'btn icon pp', type: 'button', onclick: () => this.toggle() }); r.ppm = h('button', { class: 'btn icon pp dk-pp-m', type: 'button', onclick: () => this.toggle() });
    r.ctl = h('div', { class: 'dk-ctl' }, r.prev, r.pp, r.next, r.time); r.note = h('div', { class: 'dk-note', role: 'status' }); r.key = h('button', { class: 'btn dk-pp-m', type: 'button', onclick: () => { const s = this.state(); if (s.keys[0]) s.keys[0][2](); } });
    r.x = this.extras(); r.xs = h('div', { class: 'dk-x only-c' }, r.x.like, r.x.vol, r.x.shuffle, r.x.repeat);
    r.list = h('button', { class: 'btn icon dk-list only-c', type: 'button', onclick: plKey }, ic('queue')); r.over = h('button', { class: 'btn icon dk-list only-t', type: 'button', 'aria-haspopup': 'dialog', onclick: plKey }, ic('queue'));
    r.pill = this.pill = h('button', { class: 'pill', type: 'button', 'aria-haspopup': 'dialog', onclick: () => this.picker(r.pill) });
    put($('dock'), h('div', { class: 'dk-line' }, r.seek), r.now, h('div', { class: 'dk-mid' }, r.ctl, r.note), FILM.mini, h('div', { class: 'dk-out' }, r.key, r.ppm, r.xs, r.pill, r.list, r.over));
  },
  pillPaint(b, s) { const k = [s.cap, s.name, s.playing, s.icon].join('|'); b.disabled = !!s.off; if (b.key === k) return; b.key = k; put(b, s.playing ? eq() : null, ic(s.icon), h('span', null, h('small', null, s.cap), h('b', { class: 'el' }, s.name))); b.setAttribute('aria-label', s.cap + ' ' + s.name + '. Choose where the sound comes out'); b.title = s.cap + ' ' + s.name; },
  art(c, cls) { return c ? art(c.pic, (cls || '') + (c.video && this.here() ? ' v' : ''), c.video ? 'video' : 'music') : art(null); },
  // What changes every second.
  clock() {
    const d = this.dur(), t = this.pos(), r = this.r, txt = fmtT(t) + ' of ' + fmtT(d);
    r.seek.set(pct(t, d), txt); r.time.textContent = fmtT(t) + ' / ' + fmtT(d);
    if (this.st && this.st.k === 'video' && r.noteT) r.noteT.textContent = txt;
    if (S.upd && S.upd.clock) S.upd.clock(t, d);
  },
  paint() {
    const r = this.r; if (!r || !S.csrf) return;
    this.arrived();
    const s = (this.st = this.state()), c = s.c, dis = !!(s.off || s.busy || s.k === 'idle'), title = c ? c.title : 'Nothing playing';
    const once = (n, k, fn) => { if (n.key !== k) { n.key = k; fn(); } };
    once(r.art, c ? c.pic + '|' + c.video + this.here() : '', () => { const a = this.art(c); r.art.className = a.className; r.art.replaceChildren(...a.childNodes); });
    r.t.textContent = title; r.now.setAttribute('aria-label', 'Open the player. ' + title);
    r.s.textContent = s.buf ? 'Buffering…' : c ? c.artist || (c.from ? 'From ' + c.from : '') : '';
    r.sp.textContent = s.b ? s.short || s.b : s.buf ? 'Buffering…' : c ? s.cap + ' ' + s.name : '';
    $('dock').querySelector('.dk-line').hidden = !c || s.off || this.film(); r.time.hidden = !c; r.xs.hidden = !!s.b || !c; r.x.upd(s);
    r.list.hidden = r.over.hidden = !S.list; if (S.list) { const on = plOpen(), l = on ? 'Hide the playlist' : 'Show the playlist', n = 'Playlist, ' + plPlace(S.list === true ? null : S.list); r.list.setAttribute('aria-pressed', String(on)); r.list.setAttribute('aria-label', l); r.list.title = l; r.over.setAttribute('aria-label', n); r.over.title = 'Playlist'; }
    r.seek.disabled = dis || (s.k === 'video' && !this.here());
    for (const b of [r.pp, r.ppm]) once(b, s.buf ? 'buf' : s.playing ? 'pause' : 'play', () => { put(b, s.buf ? spin() : ic(s.playing ? 'pause' : 'play')); const l = s.playing ? 'Pause' : 'Play'; b.setAttribute('aria-label', l); b.title = l; });
    for (const b of [r.pp, r.ppm, r.prev, r.next]) b.disabled = dis;
    r.ctl.hidden = !!s.b; r.note.hidden = !s.b; r.ppm.classList.toggle('none', !!s.b); r.key.classList.toggle('none', !s.keys.length);
    once(r.note, [s.k, s.b, s.name].join('|'), () => { put(r.note, s.b ? [s.busy ? spin() : null, h('p', null, h('b', null, s.b), (r.noteT = h('span', null, s.t))), s.keys.map((k) => btn(k[0], k[1], k[1] === 'play' ? 'play' : '', k[2]))] : null); const k = s.keys[0]; if (k) { r.key.className = 'btn dk-pp-m ' + k[1]; r.key.textContent = k[0] === 'Play on PocketOS' ? 'On PocketOS' : k[0]; r.key.setAttribute('aria-label', k[0]); } if (s.b) say(s.b); });
    if (r.noteT && s.k !== 'video') r.noteT.textContent = s.t;
this.pillPaint(r.pill, s);
    if (c && c.playing && this.said !== title) say('Playing ' + title + ' on ' + s.name); this.said = title;
    if (this.pickUp) this.pickUp(); for (const u of this.vols || []) u();
    this.clock(); FILM.paint();
    if (S.upd) S.upd(s); for (const p of this.panels) p.upd();
  },
};
