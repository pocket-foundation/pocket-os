// SPDX-License-Identifier: AGPL-3.0-only
// The video player: one <video> in one frame that moves between the player
// page, a video's page and the small picture above the dock. To OUTPUT
// (player.js) it looks like an <audio> element. A film is streamed as it is when
// the browser can play it and the usual tracks are wanted; else PocketOS repacks
// it while it plays (/api/film/data) and it comes in through Media Source.
'use strict';

const MS = window.ManagedMediaSource || window.MediaSource;
const AHEAD = 40, BEHIND = 30;          // seconds of film fetched ahead, and kept behind
const FACT = { h264: 'H.264', hevc: 'HEVC', mpeg4: 'MPEG-4', mpeg2video: 'MPEG-2', msmpeg4v3: 'DivX', wmv3: 'WMV', vc1: 'VC-1', av1: 'AV1', vp8: 'VP8', vp9: 'VP9' };
const LANG3 = { ger: 'de', fre: 'fr', chi: 'zh', cze: 'cs', dut: 'nl', gre: 'el', per: 'fa', rum: 'ro', slo: 'sk', may: 'ms', ice: 'is', wel: 'cy', alb: 'sq', arm: 'hy', geo: 'ka', bur: 'my', mac: 'mk', pob: 'pt-BR' };
function langName(l) {
  if (!l || l === 'und') return '';
  try { const c = LANG3[l] || Intl.getCanonicalLocales(l)[0], n = new Intl.DisplayNames([c], { type: 'language', fallback: 'none' }).of(c); return n ? n[0].toUpperCase() + n.slice(1) : l; } catch (_) { return l; }
}
const CHAN = (n) => ({ 1: 'Mono', 2: 'Stereo', 6: '5.1', 7: '6.1', 8: '7.1' }[n] || (n ? n + ' channels' : ''));
const sound = (type) => { try { return !!MS && MS.isTypeSupported('video/mp4; codecs="avc1.640028,' + type + '"'); } catch (_) { return false; } };

// What a stream is, from the start of it: the codecs string Media Source wants.
function mimeOf(b) {
  const s = (o) => String.fromCharCode(b[o], b[o + 1], b[o + 2], b[o + 3]), hx = (n) => n.toString(16).padStart(2, '0'), out = [];
  for (let i = 4; i + 8 < b.length; i++) {
    const t = s(i), o = i + 4;
    if (t === 'avcC') out.push('avc1.' + hx(b[o + 1]) + hx(b[o + 2]) + hx(b[o + 3]));
    else if (t === 'hvcC') { let c = 0; for (let k = 0; k < 32; k++) c = (c | (((b[o + 2 + (k >> 3)] >> (7 - (k & 7))) & 1) << k)) >>> 0; out.push('hvc1.' + ['', 'A', 'B', 'C'][b[o + 1] >> 6] + (b[o + 1] & 31) + '.' + c.toString(16) + '.' + (b[o + 1] & 32 ? 'H' : 'L') + b[o + 12] + '.' + hx(b[o + 6])); }
    else if (t === 'vpcC') out.push('vp09.' + [b[o + 4], b[o + 5], b[o + 6] >> 4].map((x) => String(x).padStart(2, '0')).join('.'));
    else if (t === 'av1C') out.push('av01.' + (b[o + 1] >> 5) + '.' + String(b[o + 1] & 31).padStart(2, '0') + (b[o + 2] & 128 ? 'H' : 'M') + '.' + (b[o + 2] & 64 ? '10' : '08'));
    else if (t === 'mp4v') out.push('mp4v.20.9');
    else if (t === 'esds' && !out.includes('mp4v.20.9')) { let k = o + 4; const len = () => { while (b[++k] & 128); k++; }; len(); k += 3; len(); out.push(b[k] === 0x6b || b[k] === 0x69 ? 'mp4a.' + hx(b[k]) : 'mp4a.40.2'); }
    else if (t === 'fLaC' && s(i + 32) !== 'fLaC') out.push('flac'); else if (t === 'Opus') out.push('opus'); else if (t === 'ac-3' || t === 'ec-3') out.push(t);
  }
  return 'video/mp4; codecs="' + [...new Set(out)].join(',') + '"';
}

const FILM = {
  loc: null, info: null, audio: 0, sub: '', mse: false, at: 0, n: 0, no: 0, changing: null, failedWith: '', trouble: '', want: false, lastSub: '',
  get active() { return !!this.loc; },
  init() {
    const v = (this.v = h('video', { playsinline: true, preload: 'auto' }));
    if (window.ManagedMediaSource) v.disableRemotePlayback = true;
    this.still = h('canvas', { class: 'vstill', hidden: true });
    this.subEl = h('p', { class: 'vsub', 'aria-hidden': 'true', hidden: true });
    this.markEl = h('div', { class: 'vmark', role: 'status', hidden: true });
    this.poster = h('img', { class: 'poster', alt: '' });
    this.ppB = h('button', { class: 'btn icon fsk', type: 'button', onclick: () => PL.toggle() });
    this.pos = h('span', { class: 'num' }); this.len = h('span', { class: 'num hide-p' });
    this.seekEl = range('seekbar', 'Position in the video', (p) => PL.seekTo((p / 100) * this.duration), (p) => { this.pos.textContent = fmtT((p / 100) * this.duration); });
    this.trkB = ibtn('Subtitles and sound', 'subs', '', () => this.panel(), { 'aria-haspopup': 'dialog' });
    this.fullB = ibtn('Full screen', 'full', '', () => this.full());
    this.bar = h('div', { class: 'vbar' }, this.ppB, h('button', { class: 'btn icon fsk hide-p', type: 'button', 'aria-label': 'Previous', title: 'Previous', onclick: () => PL.prev() }, ic('prev')), h('button', { class: 'btn icon fsk hide-p', type: 'button', 'aria-label': 'Next', title: 'Next', onclick: () => PL.next() }, ic('next')),
      this.pos, this.seekEl, this.len, this.trkB, this.fullB);
    this.frame = h('div', { class: 'vframe on play' }, this.poster, v, this.still, this.markEl, this.subEl, this.bar);
    this.mini = h('div', { class: 'vmini', hidden: true }, h('a', { href: '#/playing', 'aria-label': 'Open the player. The video is playing' }));
    this.setSize(store.get('subsize', 1));
    const tt = (this.tt = v.addTextTrack('subtitles', 'PocketOS')); tt.mode = 'hidden';
    tt.addEventListener('cuechange', () => { const c = tt.activeCues ? [...tt.activeCues] : []; this.subEl.textContent = c.map((x) => x.text).join('\n'); this.subEl.hidden = !c.length; });
    for (const e of ['playing', 'waiting', 'play', 'pause', 'ended', 'error', 'timeupdate', 'loadedmetadata', 'seeked', 'canplay', 'progress']) v.addEventListener(e, () => this.ev(e));
    for (const e of ['pointermove', 'pointerdown', 'keydown', 'focusin']) this.frame.addEventListener(e, () => this.awake());
    // A click on the picture: play / pause; on a touch screen it only shows the bar.
    v.addEventListener('click', (e) => { if (e.pointerType !== 'touch' && matchMedia('(hover: hover)').matches) PL.toggle(); });
    v.addEventListener('dblclick', () => this.full());
    const fs = () => { const on = !!document.fullscreenElement; put(this.fullB, ic(on ? 'unfull' : 'full')); this.fullB.setAttribute('aria-label', on ? 'Leave full screen' : 'Full screen'); this.fullB.title = on ? 'Leave full screen' : 'Full screen'; };
    document.addEventListener('fullscreenchange', fs);
    v.addEventListener('webkitbeginfullscreen', () => (tt.mode = 'showing')); v.addEventListener('webkitendfullscreen', () => (tt.mode = 'hidden'));
    // Full screen closes the page around it: its keys are the player's.
    this.frame.addEventListener('keydown', (e) => { if (e.key === ' ' && e.target === this.frame) { e.preventDefault(); PL.toggle(); } });
  },
  // ---- where the frame is
  move(to) { if (this.frame.parentNode === to) return; if (to.moveBefore && this.frame.isConnected && to.isConnected) try { to.moveBefore(this.frame, null); return; } catch (_) { /* the plain way */ } to.append(this.frame); },
  park() { if (this.frame && this.active) { if (document.fullscreenElement === this.frame) document.exitFullscreen(); this.move(this.mini); } this.shown(); },
  place() { if (!this.frame) return; const s = this.active && $('view').querySelector('[data-film]'); if (s) this.move(s); else if (this.active) this.move(this.mini); else this.frame.remove(); this.shown(); },
  shown() { if (this.mini) this.mini.hidden = !this.active || this.frame.parentNode !== this.mini; },
  // ---- what OUTPUT uses of an <audio>
  get currentTime() { return this.at != null ? this.at : this.v.currentTime; },
  set currentTime(t) { this.seek(t); },
  get duration() { return (this.info && this.info.duration) || (isFinite(this.v.duration) && this.v.duration) || 0; },
  get paused() { return this.changing || this.at != null ? !this.want : this.v.paused; },
  get ended() { return this.v.ended; },
  get readyState() { return this.at != null || this.changing ? 0 : this.v.readyState; },
  get seeking() { return this.v.seeking; },
  get error() { return this.failedWith; },
  get volume() { return this.v.volume; }, set volume(x) { this.v.volume = x; },
  pause() { this.want = false; this.v.pause(); this.paint(); },
  async play() {
    this.want = true; this.paint(); this.feedMore();
    if (this.at != null && !this.v.getAttribute('src')) return; // load() starts it
    await this.v.play();
  },
  key() { return 'film.' + this.loc.root + '/' + this.loc.path; },
  // ---- a film
  async load(loc, at) {
    this.unload(true);
    const no = ++this.no; this.loc = loc; this.at = Math.max(0, at || 0); this.want = false; this.last = -1e9; this.tries = 0;
    this.poster.src = '/api/videos/thumb?' + q(loc); this.poster.hidden = false; this.poster.onerror = () => (this.poster.hidden = true);
    this.place(); this.awake(); this.paint();
    try { this.info = await api('GET', '/api/film?' + q(loc), undefined, 20000); } catch (e) { if (no !== this.no) return; if (!e.status) { setTimeout(() => { if (no === this.no) this.load(loc, this.at); }, 2500); return; } this.info = null; }
    if (no !== this.no) return;
    const i = this.info, c = store.get(this.key(), {}), def = i && (i.audio.find((a) => a.default) || i.audio[0]);
    this.def = def ? def.id : 0;
    this.audio = i && i.audio.some((a) => a.id === c.audio) ? c.audio : this.def;
    const subs = i ? i.subs.filter((s) => s.kind === 'text') : [], beside = subs.find((s) => s.external);
    this.sub = c.sub === '' || subs.some((s) => s.id === c.sub) ? c.sub : beside ? beside.id : (subs.find((s) => s.default || s.forced) || { id: '' }).id;
    if (c.sub === undefined && this.sub && !beside && this.direct({ audio: this.audio, sub: '' })) this.sub = ''; // not worth repacking a film that plays as it is
    if (this.sub) this.lastSub = this.sub;
    this.open();
  },
  unload(more) {
    this.no++; this.n++; if (this.ac) this.ac.abort();
    if (this.loc && this.at == null) this.place10(true);
    Object.assign(this, { loc: null, info: null, at: null, ac: null, sb: null, ms: null, mse: false, changing: null, failedWith: '', trouble: '', done: false, feeding: false });
    this.still.hidden = true; this.mark(''); this.noCues();
    const v = this.v; if (v.getAttribute('src')) { v.pause(); v.removeAttribute('src'); v.load(); } if (this.url) { URL.revokeObjectURL(this.url); this.url = null; }
    if (!more) { if (document.fullscreenElement === this.frame) document.exitFullscreen(); this.frame.remove(); this.shown(); }
  },
  // As it is? Its container and sound must be the browser's, and the wanted tracks the ones it would play.
  direct(w) {
    const i = this.info, e = ext(this.loc.path); if (!i) return true;
    if (!this.v.canPlayType(e === 'webm' ? 'video/webm' : /^(mp4|mov|m4v)$/.test(e) ? 'video/mp4' : 'x/x')) return false;
    const a = i.audio.find((x) => x.id === w.audio);
    return w.audio === this.def && (!a || /^(aac|mp3|opus|vorbis|flac)$/.test(a.codec) || sound({ ac3: 'ac-3', eac3: 'ec-3' }[a.codec] || 'none')) && !/^s/.test(w.sub) && !this.badDirect;
  },
  open() {
    const v = this.v; this.mse = !this.direct({ audio: this.audio, sub: this.sub }); this.failedWith = '';
    this.noCues(); if (/^f:/.test(this.sub)) this.beside(this.sub);
    if (!this.mse) v.src = '/api/stream?' + q(this.loc);
    else {
      if (!MS) { this.fail(); return; }
      const ms = (this.ms = new MS()); this.sb = null; this.done = false;
      if (this.url) URL.revokeObjectURL(this.url);
      v.src = this.url = URL.createObjectURL(ms);
      ms.addEventListener('sourceopen', () => { if (this.ms === ms && !this.sb) this.feed(this.at || 0); });
    }
    if (this.want) v.play().catch((e) => OUTPUT.refused(e));
  },
  // Not playable, or was PocketOS only busy for a moment (429, 5xx)? The element does not say, so ask, and try once more.
  async again() {
    const no = this.no, src = this.v.getAttribute('src'), at = this.v.currentTime || this.at || 0; let busy = true;
    try { const r = await fetch(src, { credentials: 'same-origin', headers: { Range: 'bytes=0-0' } }); busy = r.status === 429 || r.status >= 500; if (r.body) r.body.cancel(); } catch (_) { /* no answer: busy */ }
    this.tries += busy ? 1 : 4; if (busy) await new Promise((ok) => setTimeout(ok, 1100));
    if (no === this.no && this.v.getAttribute('src') === src && this.v.error) { this.at = at; this.open(); }
  },
  fail(why) {
    if (this.changing) { this.changing.no(why); return; }
    const i = this.info; this.n++; if (this.ac) this.ac.abort();
    this.failedWith = [ext(this.loc.path).toUpperCase(), i && i.video ? FACT[i.video] || i.video.toUpperCase() : ''].filter(Boolean).join(', ');
    this.mark(''); OUTPUT.ev('error', this); this.paint();
  },
  // ---- the repacked stream
  ahead(t) { const b = this.v.buffered; for (let i = 0; i < b.length; i++) if (b.start(i) - 0.3 <= t && b.end(i) > t) return b.end(i) - t; return 0; },
  async feed(at) {
    const n = ++this.n, live = () => n === this.n, i = this.info; if (this.ac) this.ac.abort();
    const ac = (this.ac = new AbortController()); this.feeding = true; this.done = false; this.fed = at;
    const can = ['aac', ...[['flac', 'flac'], ['opus', 'opus'], ['mp3', 'mp4a.6b'], ['ac3', 'ac-3'], ['eac3', 'ec-3']].filter((c) => sound(c[1])).map((c) => c[0])];
    let rd;
    try {
      const r = await fetch('/api/film/data?' + q({ ...this.loc, page: OUTPUT.id, at: at.toFixed(3), audio: String(this.audio), sub: /^s/.test(this.sub) ? this.sub : '', can: can.join() }), { credentials: 'same-origin', signal: ac.signal });
      if (!live()) return;
      if (!r.ok) { const j = await r.json().catch(() => ({})); if (live()) this.broke(j.error || 'failed'); return; }
      this.trouble = ''; rd = r.body.getReader();
      if (this.changing && this.changing.sub) this.changing.yes();
      let buf = new Uint8Array(0), init = new Uint8Array(0), open = false, vtt = '';
      const text = new TextDecoder(), more = (a, b) => { const c = new Uint8Array(a.length + b.length); c.set(a); c.set(b, a.length); return c; };
      for (;;) {
        while (open && live() && this.ahead(this.at != null ? this.at : this.v.currentTime) > AHEAD) await new Promise((ok) => setTimeout(ok, 700)); // full: PocketOS waits with us
        const x = await rd.read(); if (!live()) return;
        if (x.done) { this.later(1500); return; }
        buf = buf.length ? more(buf, x.value) : x.value;
        while (buf.length >= 5) {
          const len = ((buf[1] << 24) | (buf[2] << 16) | (buf[3] << 8) | buf[4]) >>> 0; if (buf.length < 5 + len) break;
          const kind = buf[0], b = buf.slice(5, 5 + len); buf = buf.subarray(5 + len);
          if (kind === 0) {
            if (open) await this.append(b, live);
            else { init = more(init, b); const m = whole(init); if (m) { const mime = mimeOf(init.subarray(0, m)); if (!this.source(mime)) { this.fail(); return; } open = true; await this.idle(); if (!live()) return; if (this.ms.readyState === 'open') this.sb.abort(); /* forgets half a piece of the stream before */
                // What the stream before has fetched further on would hold this one back, and its subtitles with it.
                if (this.ms.duration > at + 8 && this.v.buffered.length) { this.sb.remove(at + 8, this.ms.duration); await this.idle(); if (!live()) return; }
                await this.append(init, live); init = null; } }
          } else if (kind === 1) { vtt += text.decode(b, { stream: true }).replace(/\r/g, ''); const k = vtt.lastIndexOf('\n\n'); if (k > 0) { this.cues(vtt.slice(0, k)); vtt = vtt.slice(k + 2); }
            clearTimeout(this.vttT); this.vttT = setTimeout(() => { if (live() && vtt.endsWith('\n')) { this.cues(vtt); vtt = ''; } }, 250); } // a line is closed by the next one, which can be minutes away
          else {
            const end = JSON.parse(text.decode(b)).end; this.cues(vtt); this.feeding = false;
            if (end === 'done') { this.done = true; await this.idle(); if (live() && this.ms.readyState === 'open') this.ms.endOfStream(); } else if (end !== 'idle') this.broke(end);
            return;
          }
          if (!live()) return;
        }
      }
    } catch (e) { if (live() && e.name !== 'AbortError') this.later(1500);  } finally { if (rd && !live()) rd.cancel().catch(() => {}); }
  },
  source(mime) {
    if (this.sb) { if (this.mime !== mime && this.sb.changeType) this.sb.changeType(mime); this.mime = mime; return true; }
    try { if (!MS.isTypeSupported(mime)) return false; this.sb = this.ms.addSourceBuffer(mime); this.mime = mime; if (this.info.duration) this.ms.duration = this.info.duration; return true; } catch (_) { return false; }
  },
  // The event of an earlier piece can come late, when the next one is already at work: look again.
  async idle() { for (let sb; (sb = this.sb) && sb.updating;) await new Promise((ok) => sb.addEventListener('updateend', ok, { once: true })); },
  async append(b, live) {
    for (;;) {
      await this.idle(); if (!live()) return;
      const t = this.at != null ? this.at : this.v.currentTime, bf = this.v.buffered;
      try { if (bf.length && bf.start(0) < t - 2 * BEHIND) { this.sb.remove(0, t - BEHIND); await this.idle(); if (!live()) return; } this.sb.appendBuffer(b); return; } catch (e) {
        if (e.name !== 'QuotaExceededError') { this.fail(); return; }
        if (bf.length && bf.start(0) < t - 5) { this.sb.remove(0, t - 4); continue; }
        await new Promise((ok) => setTimeout(ok, 1000));
      }
    }
  },
  broke(why) {
    this.later(why === 'film_busy' ? 1000 : 3000);
    if (this.changing) { this.changing.no(why); return; }
    if (why === 'game_running' || why === 'film_busy') { this.trouble = errText(why); this.note(); } else if (why === 'replaced') clearTimeout(this.laterT); else { clearTimeout(this.laterT); this.fail(why); }
  },
  // Ask again by itself: a stalled picture sends no events that would do it.
  later(ms) { this.feeding = false; this.retry = Date.now() + ms; clearTimeout(this.laterT); this.laterT = setTimeout(() => { if (this.active) this.feedMore(); }, ms + 50); },
  // The stream ended early (a long pause, a lost connection): on again before the buffer is empty.
  feedMore() {
    if (!this.mse || !this.ms || this.ms.readyState === 'closed' || this.done || this.feeding || this.failedWith || !this.want || Date.now() < (this.retry || 0)) return;
    const t = this.at != null ? this.at : this.v.currentTime, a = this.ahead(t); if (a < 12) this.feed(t + a);
  },
  seek(t) {
    this.last = -1e9;
    if (this.at != null) { this.at = t; if (this.mse && this.sb) this.feed(t); return; }
    this.v.currentTime = t; this.paint();
    if (this.mse && this.ahead(t) < 0.5) this.feed(t);
  },
  // ---- events
  ev(e) {
    const v = this.v; if (!this.loc) return;
    if (e === 'loadedmetadata') {
      const to = this.at; if (to == null) return;
      this.at = null; if (to > 0.05) v.currentTime = Math.min(to, Math.max(0, (v.duration || to) - 0.3));
    }
    if (e === 'canplay' || e === 'playing') this.poster.hidden = true;
    if (e === 'error') { if (!v.getAttribute('src') || !v.error) return; if (!this.mse && this.tries < 4) { this.again(); return; } if (!this.mse && MS && this.info && !this.badDirect) { this.badDirect = this.loc.path; this.at = v.currentTime || this.at || 0; this.open(); this.badDirect = ''; if (this.changing) this.changing.t0 = Date.now(); return; } this.fail(); return; }
    if (e === 'progress') { if (this.at == null && v.readyState < 3) for (let i = 0, b = v.buffered; i < b.length; i++) if (b.start(i) > v.currentTime && b.start(i) - v.currentTime < 0.5) { v.currentTime = b.start(i) + 0.001; break; } return; } // a film may begin a little after 0
    if (e === 'waiting' || e === 'timeupdate') this.feedMore();
    if (e === 'timeupdate' && v.currentTime > 0 && Math.abs(v.currentTime - this.last) > 10) this.place10();
    if ((e === 'pause' || e === 'ended') && !this.changing) this.place10(true);
    if (this.changing) { if (!this.changing.sub && (this.want ? e === 'playing' : (e === 'seeked' || e === 'canplay') && !v.seeking && v.readyState > 1)) this.changing.yes(); else { this.paint(); return; } }
    this.note(); this.paint(); this.awake(e === 'timeupdate');
    if (e !== 'loadedmetadata') OUTPUT.ev(e, this);
  },
  // The place, for this browser and the handheld: every 10 s, on pause, at the end.
  place10(now) {
    const v = this.v, a = v.ended ? this.duration : v.currentTime, b = this.duration; if (!b || !(a > 0) || (now && Math.abs(a - this.last) < 1)) return;
    if (this.last < -1e8 && !now) { this.last = a; return; }
    this.last = a; store.set('v.' + this.loc.root + '/' + this.loc.path, v.ended ? 0 : Math.floor(a));
    fetch('/api/place', { method: 'POST', keepalive: true, credentials: 'same-origin', headers: { 'X-CSRF-Token': S.csrf, 'Content-Type': 'application/json' }, body: JSON.stringify({ ...this.loc, kind: 'video', a, b }) }).then(() => { VL.list = null; }, () => {});
  },
  // ---- the bar
  awake(only) {
    if (!only || !this.frame.classList.contains('quiet')) this.frame.classList.remove('quiet');
    if (only) return;
    clearTimeout(this.sleepT);
    this.sleepT = setTimeout(() => { if (!this.v.paused && !LAY.length && !(this.bar.querySelector(':focus-visible'))) this.frame.classList.add('quiet'); else if (this.active) this.awake(); }, 3000);
  },
  paint() {
    if (!this.loc) return;
    const run = this.want && !this.failedWith, k = run ? 'pause' : 'play', d = this.duration, t = this.currentTime;
    if (this.ppK !== k) { this.ppK = k; put(this.ppB, ic(k)); this.ppB.setAttribute('aria-label', run ? 'Pause' : 'Play'); this.ppB.title = run ? 'Pause' : 'Play'; }
    if (!this.seekEl.busy) this.pos.textContent = fmtT(t);
    this.len.textContent = d ? fmtT(d) : ''; this.seekEl.set(pct(t, d), fmtT(t) + ' of ' + fmtT(d));
    this.ppB.disabled = !!this.changing && !this.changing.sub;
    this.bar.hidden = !!this.failedWith;
    const box = this.frame.querySelector('.msgbox');
    if (!this.failedWith) { if (box) box.remove(); } else if (!box) this.frame.append(h('div', { class: 'msgbox' }, h('b', null, "This browser can't play this video"), h('span', null, this.failedWith + '. It plays on PocketOS.'), h('div', { class: 'row-actions' }, link('Download', '', 'download', '/api/download?' + q(this.loc), { download: base(this.loc.path) }))));
  },
  mark(t, busy) { this.markEl.hidden = !t; put(this.markEl, busy ? spin() : null, t); },
  note() { if (this.changing || this.tip) return; const slow = this.want && !this.failedWith && this.v.readyState < 3; this.mark(slow ? this.trouble || 'Loading…' : '', slow); },
  flash(t) { this.tip = true; this.mark(t); clearTimeout(this.tipT); this.tipT = setTimeout(() => { this.tip = false; this.mark(''); this.note(); }, 2000); },
  full() {
    if (!this.active) return;
    if (document.fullscreenElement) { document.exitFullscreen(); return; }
    const f = this.frame.requestFullscreen || this.frame.webkitRequestFullscreen;
    if (f) { const r = f.call(this.frame); if (r && r.catch) r.catch(() => {}); } else if (this.v.webkitEnterFullscreen) this.v.webkitEnterFullscreen();
  },
  setSize(n) { this.size = n; this.subEl.className = 'vsub z' + n; store.set('subsize', n); },
  // ---- subtitles
  noCues() { if (!this.tt) return; this.had = new Set(); this.tt.mode = 'hidden'; for (const c of [...(this.tt.cues || [])]) this.tt.removeCue(c); this.subEl.hidden = true; },
  cue(a, b, t) { t = t.replace(/<[^>]*>|\{[^}]*\}/g, '').trim(); const k = a + '|' + t; if (!t || this.had.has(k)) return; this.had.add(k); this.tt.addCue(new VTTCue(a, Math.max(b, a + 0.1), t)); },
  cues(s) {
    const sec = (x) => x.split(':').reduce((a, p) => a * 60 + parseFloat(p), 0);
    for (const b of s.split('\n\n')) { const l = b.split('\n'), i = l.findIndex((x) => x.includes('-->')); if (i >= 0) { const [a, z] = l[i].split('-->'); this.cue(sec(a.trim()), sec(z.trim().split(' ')[0]), l.slice(i + 1).join('\n')); } }
  },
  async beside(id) {
    const no = this.no, s = this.info.subs.find((x) => x.id === id);
    const r = await api('GET', '/api/film/sub?' + q({ ...this.loc, name: s.title }), undefined, 15000);
    if (no === this.no && this.sub === id) for (const c of r.cues) this.cue(c[0], c[1], c[2]);
  },
  subName(id) { const i = this.info, k = i.subs.findIndex((s) => s.id === id), s = i.subs[k]; return !s ? 'Off' : langName(s.lang) || 'Track ' + (k + 1); },
  soundName(id) { const i = this.info, k = i.audio.findIndex((s) => s.id === id), a = i.audio[k]; return !a ? 'None' : langName(a.lang) || 'Track ' + (k + 1); },
  // Another track, at the same place. When it doesn't work: back to what was, and said.
  async pick(what, id) {
    const i = this.info; if (!i) return; if (this.changing) { this.wish = [what, id, this.no]; return; } if (this[what] === id) return;
    const was = { audio: this.audio, sub: this.sub }, t = this.currentTime, no = this.no;
    this[what] = id; if (what === 'sub' && id) this.lastSub = id;
    const keep = () => { store.set(this.key(), { audio: this.audio, sub: this.sub }); if (this.panelUp) this.panelUp(); };
    const undo = () => {
      if (no !== this.no) return;
      Object.assign(this, was); if (this.panelUp) this.panelUp();
      const n = what === 'sub' ? this.subName(was.sub) : this.soundName(was.audio);
      toast((what === 'sub' ? "Couldn't load these subtitles. Still " : "Couldn't change the sound. Still ") + (n === 'Off' ? 'off' : n) + '.', { bad: true, key: ['Try again', () => this.pick(what, id)] });
    };
    if (this.panelUp) this.panelUp();
    if (what === 'sub' && !/^s/.test(id)) { this.noCues(); try { if (id) await this.beside(id); keep(); } catch (_) { undo(); if (/^f:/.test(was.sub)) this.beside(was.sub).catch(() => {}); } return; }
    if (this.at != null) { keep(); this.n++; this.open(); return; }
    const soft = what === 'sub' && this.mse, c = (this.changing = { sub: soft, yes: () => over(true), no: () => over(false) });
    const timer = setTimeout(() => over(false), 8000);
    const over = (ok) => {
      if (this.changing !== c) return; clearTimeout(timer); this.changing = null; this.still.hidden = true; this.mark('');
      if (no !== this.no) return;
      if (ok) { keep(); if (what === 'audio') { OUTPUT.ev(this.want ? 'playing' : 'seeked', this); } } else { undo(); this.noCues(); if (soft) this.feed(t); else { this.at = t; this.open(); } }
      this.paint(); const w = this.wish; this.wish = null; if (w && ok && w[2] === this.no) this.pick(w[0], w[1]); // chosen while this one was loading
    };
    if (soft) { this.noCues(); this.feed(this.v.currentTime); return; }
    const v = this.v; if (v.videoWidth) { this.still.width = v.videoWidth; this.still.height = v.videoHeight; try { this.still.getContext('2d').drawImage(v, 0, 0); this.still.hidden = false; } catch (_) { /* no still, then */ } }
    this.mark(what === 'audio' ? 'Changing the sound…' : 'Loading the subtitles…', true); if (what === 'audio' && this.panelEl) this.panelEl.close();
    this.n++; if (this.ac) this.ac.abort(); this.at = t; this.open(); this.paint();
  },
  toggleSubs() { const i = this.info, s = i && i.subs.filter((x) => x.kind === 'text'); if (!s || !s.length) { this.flash('This film has no subtitles'); return; } const to = this.sub ? '' : s.some((x) => x.id === this.lastSub) ? this.lastSub : s[0].id; this.pick('sub', to); this.flash('Subtitles: ' + (to ? this.subName(to) : 'off')); this.awake(); },
  nextSound() { const a = this.info && this.info.audio; if (!a || a.length < 2) { this.flash('The only sound track'); return; } const n = a[(a.findIndex((x) => x.id === this.audio) + 1) % a.length]; this.pick('audio', n.id); if (!this.changing) return; this.mark('Sound: ' + [this.soundName(n.id), CHAN(n.channels)].filter(Boolean).join(' · '), true); },
  panel() {
    const box = h('div', { class: 'body' });
    const paint = () => {
      const i = this.info, f = document.activeElement, at = f && box.contains(f) ? f.dataset.k : null;
      const row = (k, name, sub, on, off, fn) => h('button', { class: 'trk', type: 'button', role: 'radio', 'data-k': k, 'aria-checked': String(on), 'aria-disabled': off ? 'true' : null, tabindex: off ? '-1' : '0', onclick: off ? null : fn }, h('span', null, h('b', { class: 'el' }, name), sub ? h('small', null, sub) : null), on ? ic('check') : null);
      const subs = i ? i.subs : [], au = i ? i.audio : [], text = subs.some((s) => s.kind === 'text');
      const about = (a) => [a.title, CHAN(a.channels)].filter(Boolean).join(' · ');
      put(box, h('h3', { class: 'grp', id: 'tg1' }, 'Subtitles'),
        subs.length ? h('div', { class: 'outs', role: 'radiogroup', 'aria-labelledby': 'tg1' }, row('off', 'Off', '', !this.sub, false, () => this.pick('sub', '')), subs.map((s) => row(s.id, this.subName(s.id), s.kind === 'picture' ? 'Picture subtitles. Only on PocketOS.' : s.external ? 'File beside the film' : s.title, this.sub === s.id, s.kind === 'picture', () => this.pick('sub', s.id)))) : h('p', { class: 'muted trknote' }, 'This film has no subtitles.'),
        text ? h('div', { class: 'trksize' }, h('span', null, 'Size'), seg('Size', [['0', 'Small'], ['1', 'Normal'], ['2', 'Large']], String(this.size), (k) => this.setSize(+k))) : null,
        h('h3', { class: 'grp', id: 'tg2' }, 'Sound'),
        au.length > 1 ? h('div', { class: 'outs', role: 'radiogroup', 'aria-labelledby': 'tg2' }, au.map((a) => row('a' + a.id, this.soundName(a.id), about(a), this.audio === a.id, false, () => this.pick('audio', a.id)))) : h('p', { class: 'muted trknote' }, au.length ? [this.soundName(au[0].id), about(au[0])].filter(Boolean).join(' · ') + '. The only sound track.' : 'This film has no sound.'));
      if (at) { const b = box.querySelector('[data-k="' + CSS.escape(at) + '"]'); if (b) b.focus(); }
    };
    paint(); this.panelUp = paint;
    this.panelEl = pop(this.trkB, h('div', { class: 'dialog', role: 'dialog', 'aria-modal': 'true', 'aria-labelledby': 'dtt' }, h('header', null, h('h2', { id: 'dtt' }, 'Subtitles and sound')), box), { up: true, closed: () => { this.panelUp = this.panelEl = null; this.awake(); } });
    arrows(box, '.trk:not([aria-disabled])');
  },
};
// Up / down between the choices of a panel.
function arrows(box, sel) {
  box.addEventListener('keydown', (e) => { const d = e.key === 'ArrowDown' ? 1 : e.key === 'ArrowUp' ? -1 : 0; if (!d || e.target.type === 'range') return; const a = [...box.querySelectorAll(sel)], i = a.indexOf(document.activeElement); if (!a.length) return; e.preventDefault(); a[(i + d + a.length) % a.length].focus(); });
}
// The end of the header (ftyp + moov), 0 = not all there yet.
function whole(b) { let o = 0; while (o + 8 <= b.length) { const n = ((b[o] << 24) | (b[o + 1] << 16) | (b[o + 2] << 8) | b[o + 3]) >>> 0, t = String.fromCharCode(b[o + 4], b[o + 5], b[o + 6], b[o + 7]); if (n < 8 || o + n > b.length) return 0; o += n; if (t === 'moov') return o; } return 0; }
