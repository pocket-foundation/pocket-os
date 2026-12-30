// SPDX-License-Identifier: AGPL-3.0-only
// PocketOS companion: helpers, overlays, router, connecting, the live
// connection, power. No framework, no build step, no inline script or style
// (CSP 'self'). Text from the card only ever goes through textContent (h()).
'use strict';

const S = { csrf: '', sid: '', label: '', page: 'home', parts: [], query: new URLSearchParams(), device: null, queue: null, started: false, news: {},
  upd: null, onNews: null, leave: [] }; // upd / onNews / leave: the open page's, gone with it

// ------------------------------------------------------------------ helpers
function h(tag, attrs, ...kids) {
  const n = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs || {})) {
    if (v == null || v === false) continue;
    if (k === 'class') n.className = v;
    else if (k === 'style') for (const [p, x] of Object.entries(v)) n.style.setProperty(p, x);
    else if (k.startsWith('on')) n.addEventListener(k.slice(2), v);
    else n.setAttribute(k, v === true ? '' : v);
  }
  for (const c of kids.flat(9)) if (c != null && c !== false) n.append(c.nodeType ? c : String(c));
  return n;
}
const $ = (id) => document.getElementById(id);
const put = (n, ...kids) => n.replaceChildren(...kids.flat(9).filter((c) => c != null && c !== false));
// 24 px grid, 2 px round strokes, small filled details (class f).
const I = {
  subs: '<rect x="3" y="5" width="18" height="14" rx="3"/><path d="M7 11h4M14 11h3M7 15h2M12 15h5"/>',
  full: '<path d="M4 9V5h4M20 9V5h-4M4 15v4h4M20 15v4h-4"/>',
  unfull: '<path d="M8 4v4H4M16 4v4h4M8 20v-4H4M16 20v-4h4"/>',
  up: '<path d="M5 15l7-7 7 7"/>',
  home: '<path d="M4 11l8-7 8 7v8a1 1 0 0 1-1 1h-4v-6H9v6H5a1 1 0 0 1-1-1z"/>',
  music: '<path d="M9 18V6l10-2v12"/><circle class="f" cx="6.5" cy="18" r="2.5"/><circle class="f" cx="16.5" cy="16" r="2.5"/>',
  video: '<rect x="3" y="5" width="18" height="14" rx="3"/><path class="f" d="M10 9l5.5 3-5.5 3z"/>',
  book: '<path d="M5 4h10a3 3 0 0 1 3 3v13H8a3 3 0 0 1-3-3z"/><path d="M5 17a3 3 0 0 1 3-3h10"/>',
  game: '<rect x="2" y="7" width="20" height="11" rx="5.5"/><path d="M7 11v3M5.5 12.5h3"/><circle class="f" cx="15.5" cy="11.3" r="1.1"/><circle class="f" cx="18" cy="13.7" r="1.1"/>',
  folder: '<path d="M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>',
  file: '<path d="M7 3h7l5 5v11a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path d="M14 3v5h5"/>',
  search: '<circle cx="11" cy="11" r="6"/><path d="M20 20l-4.5-4.5"/>',
  settings: '<path d="M4 7h8M18 7h2M4 17h2M12 17h8"/><circle cx="15" cy="7" r="2.5"/><circle cx="9" cy="17" r="2.5"/>',
  redo: '<path d="M19 12a7 7 0 1 1-2.1-5"/><path d="M19.5 3.5V8H15"/>',
  upload: '<path d="M12 16V5M7.5 9.5L12 5l4.5 4.5M5 19h14"/>',
  download: '<path d="M12 5v11M7.5 11.5L12 16l4.5-4.5M5 19h14"/>',
  play: '<path class="f" d="M8 5.2v13.6a.6.6 0 0 0 .9.5l11-6.8a.6.6 0 0 0 0-1l-11-6.8a.6.6 0 0 0-.9.5z"/>',
  pause: '<rect class="f" x="6" y="5" width="4.5" height="14" rx="1.4"/><rect class="f" x="13.5" y="5" width="4.5" height="14" rx="1.4"/>',
  prev: '<path d="M6.5 6v12"/><path class="f" d="M19 6.3v11.4a.5.5 0 0 1-.8.4L9.6 12.4a.5.5 0 0 1 0-.8l8.6-5.7a.5.5 0 0 1 .8.4z"/>',
  next: '<path d="M17.5 6v12"/><path class="f" d="M5 6.3v11.4a.5.5 0 0 0 .8.4l8.6-5.7a.5.5 0 0 0 0-.8L5.8 5.900a.5.5 0 0 0-.8.4z"/>',
  shuffle: '<path d="M3 7h3c5 0 5 10 10 10h4M3 17h3c1.5 0 2.6-.9 3.5-2.2M13.5 9.2C14.4 7.9 15.5 7 17 7h3M18 4.5l2.5 2.5L18 9.5M18 14.5l2.5 2.5-2.5 2.5"/>',
  repeat1: '<path d="M5 12V9a2 2 0 0 1 2-2h11M15.5 4.5L18 7l-2.5 2.5M19 12v3a2 2 0 0 1-2 2H6M8.5 19.5L6 17l2.5-2.5M11 10.500l1.300-.8V14.500"/>',
  repeat: '<path d="M5 12V9a2 2 0 0 1 2-2h11M15.5 4.5L18 7l-2.5 2.5M19 12v3a2 2 0 0 1-2 2H6M8.5 19.5L6 17l2.5-2.5"/>',
  heart: '<path d="M12 19.5S4.5 15 4.5 9.6A3.9 3.9 0 0 1 12 8a3.9 3.9 0 0 1 7.5 1.6C19.5 15 12 19.5 12 19.5z"/>',
  heartf: '<path class="f" d="M12 20S4 15.3 4 9.6A4.4 4.4 0 0 1 12 7a4.4 4.4 0 0 1 8 2.6C20 15.3 12 20 12 20z"/>',
  plus: '<path d="M12 5v14M5 12h14"/>',
  more: '<circle class="f" cx="5.5" cy="12" r="1.6"/><circle class="f" cx="12" cy="12" r="1.6"/><circle class="f" cx="18.5" cy="12" r="1.6"/>',
  check: '<path d="M5 12.5l4.5 4.5L19 7.5"/>',
  x: '<path d="M6 6l12 12M18 6L6 18"/>',
  right: '<path d="M9 5l7 7-7 7"/>', left: '<path d="M15 5l-7 7 7 7"/>', down: '<path d="M5 9l7 7 7-7"/>',
  back: '<path d="M19 12H5M11 6l-6 6 6 6"/>',
  handheld: '<rect x="6" y="2" width="12" height="20" rx="3"/><rect x="8.5" y="4.5" width="7" height="6" rx="1"/><path d="M9 16h3M10.5 14.5v3"/><circle class="f" cx="15" cy="16" r="1.1"/>',
  browser: '<rect x="3" y="4" width="18" height="16" rx="3"/><path d="M3 9h18"/><circle class="f" cx="6.3" cy="6.5" r=".9"/>',
  laptop: '<rect x="5" y="5" width="14" height="10" rx="2"/><path d="M3 19h18"/>',
  vol: '<path d="M4 10v4h3l5 4V6l-5 4z"/><path d="M16 9a4 4 0 0 1 0 6M18.5 6.5a8 8 0 0 1 0 11"/>',
  queue: '<path d="M4 7h12M4 12h12M4 17h7"/><path class="f" d="M16 14v6l5-3z"/>',
  moon: '<path d="M20 14.5A8 8 0 0 1 9.5 4a8 8 0 1 0 10.5 10.5z"/>',
  trash: '<path d="M5 7h14M10 4h4M7 7l1 12a1 1 0 0 0 1 1h6a1 1 0 0 0 1-1l1-12"/>',
  move: '<path d="M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/><path d="M9 13.5h6M12.8 11.3l2.2 2.2-2.2 2.200"/>',
  copy: '<rect x="8" y="8" width="12" height="12" rx="2"/><path d="M16 8V6a2 2 0 0 0-2-2H6a2 2 0 0 0-2 2v8a2 2 0 0 0 2 2h2"/>',
  edit: '<path d="M4 20h4L19 9l-4-4L4 16z"/>',
  warn: '<path d="M12 4l9 16H3z"/><path d="M12 10v4.5"/><circle class="f" cx="12" cy="17.3" r=".9"/>',
  clock: '<circle cx="12" cy="12" r="8"/><path d="M12 8v4l3 2"/>',
  image: '<rect x="3" y="5" width="18" height="14" rx="2"/><circle class="f" cx="8.5" cy="10" r="1.5"/><path d="M21 16l-5-5-7 7"/>',
  list: '<path d="M4 7h16M4 12h16M4 17h16"/>',
  text: '<path d="M4 18l4.5-12L13 18M5.5 14.5h6M15 18l3-7 3 7M16 16h4"/>',
  zip: '<path d="M7 3h7l5 5v11a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2z"/><path d="M11 5v2M11 9v2M11 13v2"/>',
  eyeoff: '<path d="M4 4l16 16M9.5 5.4A9.6 9.6 0 0 1 12 5c5 0 8.500 4.500 9 7-.2 1-1 2.500-2.300 3.800M6.300 7.300C4.500 8.600 3.300 10.500 3 12c.5 2.500 4 7 9 7 1.300 0 2.500-.3 3.600-.8"/>',
  minus: '<path d="M5 12h14"/>',
  lock: '<rect x="5" y="11" width="14" height="9" rx="2"/><path d="M8 11V8a4 4 0 0 1 8 0v3"/>',
};
function ic(name, cls) {
  const t = document.createElement('template');
  t.innerHTML = `<svg class="ic ${cls || ''}" viewBox="0 0 24 24" aria-hidden="true">${I[name] || ''}</svg>`; // only our own drawings
  return t.content.firstChild;
}
const eq = () => h('span', { class: 'eq', 'aria-hidden': 'true' }, h('i'), h('i'), h('i'));
const spin = () => h('span', { class: 'spin' });
const btn = (label, cls, icon, fn, attrs) => h('button', { class: 'btn ' + (cls || ''), type: 'button', onclick: fn, ...attrs }, icon ? ic(icon) : null, h('span', null, label));
const ibtn = (label, icon, cls, fn, attrs) => h('button', { class: 'btn icon ' + (cls || ''), type: 'button', 'aria-label': label, title: label, onclick: fn, ...attrs }, ic(icon));
const more = (what, items) => ibtn('More for ' + what, 'more', 'quiet', (e) => { e.stopPropagation(); menu(e.currentTarget, what, items()); }, { 'aria-haspopup': 'menu' });
const link = (label, cls, icon, href, attrs) => h('a', { class: 'btn ' + (cls || ''), href, ...attrs }, icon ? ic(icon) : null, h('span', null, label));

const fmtB = (b) => { if (b == null) return ''; const u = ['B', 'KB', 'MB', 'GB', 'TB']; let i = 0; while (b >= 1000 && i < 4) { b /= 1024; i++; } return (i && b < 10 ? b.toFixed(1).replace('.0', '') : Math.round(b)) + ' ' + u[i]; };
// Never rounded to somebody's favour: free space down, needed space up.
const fmtS = (b, up) => { const u = ['B', 'KB', 'MB', 'GB', 'TB']; let i = 0; b = Math.max(0, b); while (b >= 1000 && i < 4) { b /= 1024; i++; } const k = i && b < 10 ? 10 : 1; return Math[up ? 'ceil' : 'floor'](b * k) / k + ' ' + u[i]; };
const fmtT = (s) => { s = Math.max(0, Math.floor(s || 0)); const hh = (s / 3600) | 0, m = ((s % 3600) / 60) | 0, x = String(s % 60).padStart(2, '0'); return hh ? hh + ':' + String(m).padStart(2, '0') + ':' + x : m + ':' + x; };
// Play time, as on the handheld (games_dash).
const fmtM = (secs) => { const m = Math.floor((secs || 0) / 60), hh = Math.floor(m / 60); return !m ? (secs > 0 ? 'Under a minute' : '0 min') : !hh ? m + ' min' : hh + ' h' + (m % 60 && hh < 100 ? ' ' + (m % 60) + ' min' : ''); };
const MON = ['Jan', 'Feb', 'Mar', 'Apr', 'May', 'Jun', 'Jul', 'Aug', 'Sep', 'Oct', 'Nov', 'Dec'];
function fmtDay(u) { // unix seconds -> Today, Yesterday, 12 Dec, 12 Dec 2025
  if (!u) return '';
  const d = new Date(u * 1000), n = new Date(), day = (x) => new Date(x.getFullYear(), x.getMonth(), x.getDate(), 12);
  const ago = Math.round((day(n) - day(d)) / 864e5);
  return ago === 0 ? 'Today' : ago === 1 ? 'Yesterday' : d.getDate() + ' ' + MON[d.getMonth()] + (d.getFullYear() === n.getFullYear() ? '' : ' ' + d.getFullYear());
}
const low = (s) => s.replace(/^(Today|Yesterday)/, (m) => m.toLowerCase());
const count = (n, one, many) => n.toLocaleString('en') + ' ' + (n === 1 ? one : many || one + 's');
const pct = (a, b) => (b > 0 ? Math.min(100, Math.max(0, (a / b) * 100)) : 0);
const q = (o) => new URLSearchParams(Object.entries(o).filter(([, v]) => v != null && v !== '')).toString();
const join = (a, b) => (a && b ? a + '/' + b : a || b);
const enc = (p) => p.split('/').map(encodeURIComponent).join('/');
const dirOf = (p) => p.split('/').slice(0, -1).join('/');
const base = (p) => p.split('/').pop();
const ext = (n) => { const i = n.lastIndexOf('.'); return i > 0 ? n.slice(i + 1).toLowerCase() : ''; };
const stem = (n) => { const b = base(n), i = b.lastIndexOf('.'); return i > 0 ? b.slice(0, i) : b; };
const byName = (a, b) => a.localeCompare(b, undefined, { sensitivity: 'base', numeric: true });
const EXT = { photo: ['png', 'jpg', 'jpeg', 'gif', 'webp', 'bmp'], music: ['mp3', 'flac', 'wav', 'ogg', 'opus', 'm4a', 'aac'], video: ['mp4', 'mkv', 'avi', 'webm', 'mov', 'm4v'],
  book: ['epub', 'pdf', 'cbz', 'cbr'], text: ['txt', 'md', 'log', 'ini', 'cfg', 'conf', 'json', 'xml', 'csv', 'srt', 'cue', 'm3u'], zip: ['zip', '7z', 'rar', 'gz', 'tar'] };
const kindOf = (n) => { const e = ext(n); for (const k in EXT) if (EXT[k].includes(e)) return k; return 'file'; };
const store = { get: (k, d) => { try { const v = localStorage.getItem('pos.' + k); return v == null ? d : JSON.parse(v); } catch (_) { return d; } },
  set: (k, v) => { try { v == null ? localStorage.removeItem('pos.' + k) : localStorage.setItem('pos.' + k, JSON.stringify(v)); } catch (_) { /* private mode */ } },
  // This browser's own place, unless the handheld's has changed since it was last seen here (`place`,
  // from the list): then null, and the handheld's counts. No clocks are compared.
  own(k, place) { const was = this.get('seen.' + k, null); if (place != null) this.set('seen.' + k, place); return was != null && place != null && was !== place ? null : this.get(k, null); } };
const wide = () => innerWidth >= 700;
const CARD = { card: 'SD1', sd2: 'SD2' };

const ERR = {
  bad_pin: 'That PIN is not right.', exists: 'That name is taken.', is_folder: 'A folder there has the same name', file_changed: 'The file was moved or changed on this computer. Choose it again', stalled: 'The connection was lost', too_many_uploads: 'Another browser is uploading', read_only: 'The card is read only', io_error: "The card can't be read or written", sync_failed: "PocketOS couldn't write it", bad_name: 'That name is not allowed.', no_space: 'Not enough room on ', too_large: 'Too large (over 8 GB)',
  outside_root: 'Not allowed here', bad_path: 'Not allowed here', root_unavailable: 'That card is not in PocketOS', musicd_unavailable: 'The player is not running on PocketOS',
  network_error: 'The connection was lost', not_media: "That can't be played", unauthorized: 'Signed out', audio_in_use: "A game is using the handheld's sound",
  stale_library: 'The library changed. Try again', stale_queue: 'The playlist changed. Try again', playlist_full: 'That playlist is full', queue_full: 'The playlist is full', nothing_to_add: 'No songs in there',
  rate_limited: 'Slow down a moment', end_of_queue: 'That was the last one', page_gone: 'That browser is not open any more', not_found: 'Not on the card any more', write_failed: "PocketOS couldn't write it",
  client_aborted: 'The connection was lost', short_body: 'The connection was lost', cancelled: 'Cancelled', film_busy: 'Another browser is playing a film', game_running: 'A game is running on PocketOS',
  unreadable: "The file can't be read", empty_book: 'The book is empty', not_a_zip: 'The file is damaged', not_a_book: 'The file is damaged', no_pages: 'There are no pages in it',
};
const errText = (c, where) => (c === 'no_space' ? ERR.no_space + (where || 'the card') : ERR[c] || 'It did not work (' + String(c || 'error').replace(/_/g, ' ') + ')');

// PocketOS takes 40 requests a second from one address. One it turned away was not looked at: ask again a second later.
async function api(method, url, body, ms, again) {
  const opt = { method, headers: {}, credentials: 'same-origin' };
  if (ms) { const ac = new AbortController(); opt.signal = ac.signal; setTimeout(() => ac.abort(), ms); } // a sleeping device never answers
  if (method !== 'GET') opt.headers['X-CSRF-Token'] = S.csrf;
  if (body !== undefined) { opt.headers['Content-Type'] = 'application/json'; opt.body = JSON.stringify(body); }
  let r, j = {};
  try { r = await fetch(url, opt); } catch (_) { throw new Error('network_error'); }
  try { j = await r.json(); } catch (_) { /* empty */ }
  if (r.status === 429 && j.error === 'rate_limited' && (again || 0) < 4) { await new Promise((ok) => setTimeout(ok, 1000 + Math.random() * 400)); return api(method, url, body, ms, (again || 0) + 1); }
  if (r.status === 401 && !url.startsWith('/api/pair')) { lockedOut(); throw new Error('unauthorized'); }
  if (!r.ok) { const e = new Error(j.error || 'http_' + r.status); e.retry = j.retry_after; e.status = r.status; throw e; }
  return j;
}
const oops = (e) => { if (e.message !== 'unauthorized') toast(errText(e.message), { bad: true }); return null; };

// ------------------------------------------------------------------ pictures
// Loaded only when in view, at most 4 at a time and 20 a second; one that fails gets a second try.
const IMG = { q: [], busy: 0, n: 0, at: 0, t: 0, bad: new Set(), io: null };
function imgPump() {
  const now = Date.now(); if (now - IMG.at > 1000) { IMG.at = now; IMG.n = 0; }
  while (IMG.busy < 4 && IMG.q.length) {
    if (IMG.n >= 20) { if (!IMG.t) IMG.t = setTimeout(() => { IMG.t = 0; imgPump(); }, IMG.at + 1010 - now); return; }
    const [img, src] = IMG.q.shift();
    if (!img.isConnected) continue;
    IMG.busy++; IMG.n++;
    const done = () => { IMG.busy--; imgPump(); };
    img.onload = () => { img.classList.add('ok'); img.parentNode && img.parentNode.classList.remove('noart', 'self'); for (const x of [...(img.parentNode || h('i')).children]) if (x !== img && !x.classList.contains('keep')) x.remove(); done(); };
    img.onerror = () => { done(); if (!img.again && !P.down && !P.asleep) { img.again = true; img.removeAttribute('src'); setTimeout(() => { IMG.q.push([img, src + (src.includes('?') ? '&' : '?') + 'r=1']); imgPump(); }, 1500); return; } if (!P.down && !P.asleep) IMG.bad.add(img.dataset.src); img.remove(); };
    img.src = src;
  }
}
function lazy(box, src) {
  if (!src || IMG.bad.has(src)) return box;
  const img = h('img', { alt: '', decoding: 'async', draggable: 'false' });
  img.dataset.src = src; box.append(img);
  if (!IMG.io) IMG.io = new IntersectionObserver((es) => { for (const e of es) if (e.isIntersecting) { IMG.io.unobserve(e.target); IMG.q.push([e.target, e.target.dataset.src]); imgPump(); } }, { rootMargin: '300px' });
  IMG.io.observe(img);
  return box;
}
// A picture; until it is there (or if there is none) the kind's icon, or the name itself.
const art = (src, cls, icon, name) => lazy(h('span', { class: 'art ' + (name ? 'self noart ' : 'noart ') + (cls || '') }, name ? h('span', { class: 'clamp4' }, name) : ic(icon || 'music')), src);

// ------------------------------------------------------------------ overlays
const LAY = [];
// node: the veil or pop. Closes on Esc and on a click beside the panel; focus stays inside and goes back.
function layer(node, o) {
  o = o || {};
  const prev = document.activeElement, host = document.fullscreenElement || $('layer'), inert = host === $('layer');
  const me = { node, o, close() {
    const i = LAY.indexOf(me); if (i < 0) return;
    LAY.splice(i, 1); node.remove();
    if (inert) $('app').inert = LAY.some((l) => l.inert);
    if (LAY.length && LAY[LAY.length - 1].inert) LAY[LAY.length - 1].node.inert = false;
    if (o.closed) o.closed();
    const to = o.back && o.back.isConnected ? o.back : prev;
    if (to && to.isConnected && to.focus && !o.keep) to.focus({ preventScroll: true });
  }, inert };
  if (LAY.length) LAY[LAY.length - 1].node.inert = true;
  LAY.push(me);
  if (inert) $('app').inert = true;
  node.addEventListener('click', (e) => { if (e.target === node || e.target.classList.contains('pop')) me.close(); });
  node.addEventListener('keydown', (e) => {
    e.stopPropagation();
    if (e.key === 'Escape') { e.preventDefault(); me.close(); return; }
    if (e.key !== 'Tab') return;
    const f = [...node.querySelectorAll('a[href],button,input')].filter((x) => !x.disabled && x.tabIndex >= 0 && x.offsetParent !== null), a = document.activeElement;
    if (!f.length) { e.preventDefault(); return; }
    if (e.shiftKey ? a === f[0] || !node.contains(a) : a === f[f.length - 1]) { e.preventDefault(); f[e.shiftKey ? f.length - 1 : 0].focus(); }
  });
  host.append(node);
  const f = node.querySelector('[autofocus]') || node.querySelector('[data-close]') || node.querySelector('button:not([disabled]),input,a[href]') || node;
  if (f === node) node.tabIndex = -1;
  f.focus({ preventScroll: true });
  return me;
}
const closeAll = () => { while (LAY.length) LAY[LAY.length - 1].close(); };
let dlgN = 0;
// build(close) -> { title, body, foot, alert, sheet, cls }
function dialog(build) {
  const id = 'dt' + ++dlgN, veil = h('div', { class: 'veil' });
  let me; const close = () => me && me.close();
  const d = build(close);
  if (!d.sheet) veil.classList.add('mid');
  if (d.cls) veil.classList.add(d.cls);
  put(veil, h('div', { class: 'dialog', role: d.alert ? 'alertdialog' : 'dialog', 'aria-modal': 'true', 'aria-labelledby': id }, h('header', null, h('h2', { id }, d.title)), h('div', { class: 'body' }, d.body), d.foot ? h('footer', null, d.foot) : null));
  me = layer(veil);
  return me;
}
const cancel = (close, t) => btn(t || 'Cancel', '', '', close, { 'data-close': true });
function confirm2(title, text, label, fn) {
  dialog((close) => ({ title, alert: true, body: h('p', { class: 'muted' }, text), foot: [cancel(close), btn(label, 'danger', '', async (e) => { e.currentTarget.disabled = true; close(); try { await fn(); } catch (x) { oops(x); } })] }));
}
// One field. check(name) -> what is wrong with it, or ''.
function askName(title, val, label, key, fn, check) {
  dialog((close) => {
    const inp = h('input', { type: 'text', value: val || '', maxlength: '200', 'aria-label': label, 'aria-describedby': 'fe', autofocus: true, autocomplete: 'off', enterkeyhint: 'done' });
    const err = h('p', { id: 'fe', class: 'bad', role: 'status' });
    const okB = btn(key, 'pri', '', () => go2());
    const say = (t) => { err.textContent = t; inp.toggleAttribute('aria-invalid', !!t); okB.disabled = !!t || !inp.value.trim(); };
    const look = () => say(/\//.test(inp.value) ? "A name can't contain /" : check ? check(inp.value.trim()) || '' : '');
    const go2 = async () => { const n = inp.value.trim(); if (!n || okB.disabled) return; okB.disabled = true; try { await fn(n); close(); } catch (e) { say(errText(e.message)); } };
    inp.addEventListener('input', look); inp.addEventListener('keydown', (e) => { if (e.key === 'Enter') { e.preventDefault(); go2(); } });
    setTimeout(() => { const i = val && ext(val) ? val.lastIndexOf('.') : (val || '').length; inp.setSelectionRange(0, i); }, 0);
    okB.disabled = !val;
    return { title, body: [h('label', { class: 'field' }, inp), err], foot: [cancel(close), okB] };
  });
}
// Anchored under its key; a sheet on the phone (app.css). side: 'up' = above the dock.
function pop(anchor, node, o) {
  const p = h('div', { class: 'pop' + (o.up ? '' : ' anch') }, node), box = h('div', { class: 'popv' }, p);
  const me = layer(box, o);
  if (wide() && !o.up) {
    const r = anchor.getBoundingClientRect(), w = p.offsetWidth, hh = p.offsetHeight;
    p.style.right = 'auto'; p.style.left = Math.max(8, Math.min(r.right - w, innerWidth - w - 8)) + 'px';
    p.style.top = (r.bottom + 4 + hh < innerHeight - 8 ? r.bottom + 4 : Math.max(8, r.top - hh - 4)) + 'px';
  }
  return me;
}
// items: [label, icon, fn, 'bad'] | '-' | null
function menu(anchor, title, items) {
  let me, typed = '', typedT = 0;
  const box = h('div', { class: 'dialog', role: 'menu', 'aria-label': title }, h('div', { class: 'body menu' }, items.filter(Boolean).map((i) => (i === '-' ? h('hr') :
    h('button', { role: 'menuitem', class: i[3] || '', onclick: () => { me.close(); i[2](); } }, i[1] ? ic(i[1]) : h('span', { class: 'ic' }), h('span', null, i[0]))))));
  box.addEventListener('keydown', (e) => {
    const all = [...box.querySelectorAll('button')], at = all.indexOf(document.activeElement);
    const to = e.key === 'ArrowDown' ? at + 1 : e.key === 'ArrowUp' ? at - 1 : e.key === 'Home' ? 0 : e.key === 'End' ? all.length - 1 : null;
    if (to != null) { e.preventDefault(); all[(to + all.length) % all.length].focus(); }
    else if (e.key.length === 1 && e.key !== ' ') { clearTimeout(typedT); typed += e.key.toLowerCase(); typedT = setTimeout(() => (typed = ''), 700); const f = all.find((b) => b.textContent.toLowerCase().startsWith(typed)); if (f) f.focus(); }
  });
  me = pop(anchor, box, {});
}
// One at a time, bottom centre. o: bad, undo (fn), key [label, fn]
function toast(msg, o) {
  o = o || {};
  const k = o.undo ? ['Undo', o.undo] : o.key;
  const t = h('div', { class: 'toast', role: o.bad ? 'alert' : 'status' }, h('span', null, msg), k ? btn(k[0], '', '', () => { gone(); k[1](); }) : null);
  const gone = () => { clearTimeout(toast.t); t.remove(); }, start = () => { clearTimeout(toast.t); toast.t = setTimeout(gone, k ? 8000 : 5000); };
  t.addEventListener('pointerenter', () => clearTimeout(toast.t)); t.addEventListener('pointerleave', start);
  t.addEventListener('focusin', () => clearTimeout(toast.t)); t.addEventListener('focusout', start);
  const box = $('toasts'); (document.fullscreenElement || document.body).append(box);
  put(box, t); start();
}
const say = (t) => { clearTimeout(say.t); say.t = setTimeout(() => { if ($('live').textContent !== t) $('live').textContent = t; }, 400); };

// ------------------------------------------------------------------ page parts
const head = (t, right) => h('div', { class: 'head' }, h('h1', { class: 'h1', tabindex: '-1' }, t), right ? h('div', { class: 'row-actions' }, right) : null);
const sec = (t, label, href) => h('div', { class: 'sec' }, h('h2', null, t), label ? h('a', { class: 'more', href }, label) : null);
const empty = (icon, t, p, act) => h('div', { class: 'empty' }, ic(icon), h('h2', null, t), p ? h('p', null, p) : null, act);
const failed = (t, e, again) => empty('warn', t, e && e.message !== 'network_error' ? errText(e.message) : '', btn('Try again', 'pri', '', again));
const bar = (p, cls) => h('span', { class: 'bar ' + (cls || '') }, h('i', { style: { width: p + '%' } }));
const back = (t, href) => h('a', { class: 'backlink', href }, ic('back'), t);
const kv = (k, v) => h('div', { class: 'kv' }, h('span', null, k), h('b', { class: 'num' }, v));
// items: [key, label, href?]; pick(key) when there is no href
function seg(label, items, cur, pick) {
  const s = h('div', { class: 'seg', role: 'tablist', 'aria-label': label }, items.map(([k, t, href]) => (href
    ? h('a', { role: 'tab', href, 'aria-selected': String(k === cur) }, t) : h('button', { type: 'button', role: 'tab', 'aria-selected': String(k === cur), 'data-k': k, onclick: () => { s.set(k); pick(k); } }, t))));
  const mark = () => { s.classList.toggle('more-l', s.scrollLeft > 4); s.classList.toggle('more-r', s.scrollLeft + s.clientWidth < s.scrollWidth - 4); };
  s.set = (k) => { for (const b of s.children) b.setAttribute('aria-selected', String(b.dataset.k === k)); };
  s.addEventListener('scroll', mark);
  s.addEventListener('keydown', (e) => { const d = e.key === 'ArrowRight' ? 1 : e.key === 'ArrowLeft' ? -1 : 0; if (!d) return; e.preventDefault(); const a = [...s.children], b = a[(a.indexOf(document.activeElement) + d + a.length) % a.length]; b.focus(); });
  requestAnimationFrame(() => { const on = s.querySelector('[aria-selected=true]'); if (on && s.scrollWidth > s.clientWidth) s.scrollLeft = on.offsetLeft - s.offsetLeft - (s.clientWidth - on.offsetWidth) / 2; mark(); });
  return s;
}
function chips(label, items, cur, pick) {
  const c = h('div', { class: 'chips', role: 'group', 'aria-label': label }, items.map(([k, t]) => h('button', { class: 'chip', type: 'button', 'aria-pressed': String(k === cur), 'data-k': k, onclick: () => { for (const b of c.children) b.setAttribute('aria-pressed', String(b.dataset.k === k)); pick(k); } }, t)));
  return c;
}
const card = (href, pic, t, s2, extra) => h('a', { class: 'card', href }, pic, h('span', { class: 't clamp2' }, t), s2 ? h('span', { class: 's el' }, s2) : null, extra);
// A two line row: picture or icon, name, one muted line, something at the right.
const item = (o, pre, t, s2, right) => h('li', { class: 'row' }, h(o.href ? 'a' : 'button', { class: 'name', ...o }, pre, h('span', null, h('span', { class: 't el' }, t), s2 ? h('span', { class: 's el' }, s2) : null)), right);

// A long list: only the rows in view are in the page. row(i) -> <li>; head(i) -> a heading before row i, or null.
// It scrolls inside itself when it can, else with the page.
function vlist(cls, tag) {
  const el = h(tag || 'ul', { class: 'list virt ' + (cls || '') });
  const L = { el, n: 0, rows: new Map(), top: [0] };
  const own = () => getComputedStyle(el).overflowY === 'auto';
  const pad = h('li', { 'aria-hidden': 'true', role: 'presentation' }); pad.style.cssText = 'position:absolute;width:1px;height:1px';
  L.set = (n, row, head) => {
    Object.assign(L, { n, row, head, rh: (wide() ? 56 : 60) + 2, top: [0], heads: new Map() });
    for (let i = 0; i < n; i++) { const t = head && head(i); if (t) L.heads.set(i, t); L.top.push(L.top[i] + L.rh + (t ? 56 : 0)); }
    for (const x of L.rows.values()) x.forEach((e) => e.remove());
    L.rows.clear(); L.size(); L.draw();
  };
  L.size = () => { const o = own(); el.style.height = o ? '' : L.top[L.n] + 'px'; pad.style.top = L.top[L.n] - 1 + 'px'; if (pad.parentNode !== el) el.append(pad); if (o) el.style.flex = '0 1 ' + L.top[L.n] + 'px'; };
  L.view = () => { if (own()) return [el.scrollTop, el.clientHeight]; const m = $('main'); return [m.getBoundingClientRect().top - el.getBoundingClientRect().top, m.clientHeight]; };
  L.find = (y) => { let a = 0, b = L.n; while (a < b) { const c = (a + b) >> 1; if (L.top[c + 1] <= y) a = c + 1; else b = c; } return a; };
  L.draw = () => {
    if (!el.isConnected || !L.row) return;
    const [y, hh] = L.view(), from = Math.max(0, L.find(y - 400)), to = Math.min(L.n, L.find(y + hh + 400) + 1);
    for (const [i, x] of L.rows) if ((i < from || i >= to) && !x.some((e) => e.contains(document.activeElement))) { x.forEach((e) => e.remove()); L.rows.delete(i); }
    for (let i = from; i < to; i++) if (!L.rows.has(i)) L.make(i);
  };
  L.make = (i) => {
    const t = L.heads.get(i), r = L.row(i), x = [r];
    r.setAttribute('aria-setsize', L.n); r.setAttribute('aria-posinset', i + 1); r.style.top = L.top[i] + (t ? 56 : 0) + 'px'; r.style.height = L.rh - 2 + 'px';
    if (t) { const e = h('li', { class: 'plhead', role: 'presentation' }, t); e.style.top = L.top[i] + 'px'; x.unshift(e); }
    // kept in reading order, for the Tab key
    let next = null; for (const [k, v] of L.rows) if (k > i && (next == null || k < next[0])) next = [k, v[0]];
    el.insertBefore(x[x.length - 1], next ? next[1] : pad); if (t) el.insertBefore(x[0], x[1]);
    L.rows.set(i, x);
  };
  // The same rows again, with what is new about them.
  L.again = () => { const f = document.activeElement, at = [...L.rows].find(([, x]) => x.some((e) => e.contains(f))), k = at ? [...at[1][at[1].length - 1].querySelectorAll('a,button')].indexOf(f) : -1;
    for (const x of L.rows.values()) x.forEach((e) => e.remove()); L.rows.clear(); L.draw(); if (k >= 0 && L.rows.has(at[0])) { const b = L.rows.get(at[0]).at(-1).querySelectorAll('a,button')[k]; if (b) b.focus({ preventScroll: true }); } };
  L.show = (i) => { if (own()) el.scrollTop = L.top[i] - (el.clientHeight - L.rh) / 2; L.draw(); };
  el.addEventListener('scroll', L.draw);
  const m = $('main'), re = () => { if (!el.isConnected) return; const r = (wide() ? 56 : 60) + 2; if (r !== L.rh && L.row) L.set(L.n, L.row, L.head); else { L.size(); L.draw(); } };
  m.addEventListener('scroll', L.draw); addEventListener('resize', re);
  S.leave.push(() => { m.removeEventListener('scroll', L.draw); removeEventListener('resize', re); });
  return L;
}
// A real range input. set(p 0..100) unless it is being dragged; done(p) when let go, move(p) while dragging.
function range(cls, label, done, move, max) {
  const el = h('input', { type: 'range', class: cls, 'aria-label': label, min: '0', max: String(max || 100), step: max ? '1' : '0.1' });
  const show = () => el.style.setProperty('--p', (el.value / (max || 100)) * 100 + '%');
  let t = 0;
  el.addEventListener('input', () => { el.busy = true; show(); if (move) move(+el.value); });
  el.addEventListener('change', () => { el.busy = true; done(+el.value); clearTimeout(t); t = setTimeout(() => (el.busy = false), 300); });
  el.addEventListener('keydown', (e) => e.stopPropagation());
  el.set = (v, text) => { if (!el.busy && Math.abs(el.value - v) > 0.05) { el.value = v; show(); } if (text) el.setAttribute('aria-valuetext', text); };
  el.value = 0; show();
  return el;
}

// ------------------------------------------------------------------ shell + router
const PAGES = {};
const NAV = [['home', 'Home', 'home'], ['music', 'Music', 'music'], ['videos', 'Videos', 'video'], ['books', 'Books', 'book'], ['games', 'Games', 'game'], ['files', 'Files', 'folder']];
const TABS = [NAV[0], NAV[1], NAV[2], NAV[4], ['more', 'More', 'more']];
function navs() {
  const p = S.page, cur = (k) => (k === p ? 'page' : null), d = S.device, b = d && d.battery && d.battery.percent, st = P.asleep ? 'Asleep' : P.down ? 'Offline' : b != null ? b + '%' : '';
  const key = [p, st, S.devName].join('|'); if (navs.key === key) return; navs.key = key;
  const a = document.activeElement, was = a && a.closest('#nav,#tabs') ? a.getAttribute('href') : null;
  put($('nav'), NAV.map(([k, t, i]) => h('a', { href: '#/' + k, 'aria-current': cur(k) }, ic(i), h('span', null, t))),
    h('span', { class: 'sp' }),
    h('a', { href: '#/settings', 'aria-current': cur('settings') }, ic('settings'), h('span', null, 'Settings')),
    h('a', { href: '#/settings', 'aria-label': 'PocketOS: ' + (P.asleep ? 'asleep' : P.down ? 'not connected' : 'connected' + (b != null ? ', battery ' + b + ' percent' : '')) }, h('i', { class: 'dot ' + (P.asleep ? 'off' : P.down ? 'off bad' : '') }), h('span', null, 'PocketOS'), h('span', { class: 'n num' }, st)));
  put($('tabs'), TABS.map(([k, t, i]) => h('a', { href: '#/' + k, 'aria-current': k === p || (k === 'more' && /^(books|files|settings)$/.test(p)) ? 'page' : null }, ic(i), h('span', null, t))));
  if (was) { const f = [...document.querySelectorAll('#nav a,#tabs a')].find((x) => x.getAttribute('href') === was && x.offsetParent); if (f) f.focus(); }
}
const SCROLL = new Map();
let walkedHere = false, walked = false; // the way here was a link, not the browser's Back
function route(quiet) {
  const old = route.at, raw = location.hash.replace(/^#\/?/, ''), qi = raw.indexOf('?');
  if (old != null) SCROLL.set(old, $('main').scrollTop);
  route.at = location.hash;
  const parts = (qi < 0 ? raw : raw.slice(0, qi)).split('/').map((p) => { try { return decodeURIComponent(p); } catch (_) { return ''; } });
  const top = walked || old == null ? 0 : SCROLL.get(location.hash) || 0, first = old == null || quiet === true, went = walked; walked = false;
  for (const f of S.leave.splice(0)) f();
  S.upd = S.onNews = S.list = null; if (old != null && !/^#\/playing/.test(old)) S.before = old; walkedHere = went;
  S.page = PAGES[parts[0]] ? parts[0] : 'home'; S.parts = parts.slice(1); S.query = new URLSearchParams(qi < 0 ? '' : raw.slice(qi + 1));
  closeAll(); FILM.park();
  const vid = S.page === 'videos' && !!S.parts[0] && !/^(unfinished|folders)$/.test(S.parts[0]), bc = document.body.classList;
  bc.toggle('sheet', S.page === 'books' && !!S.parts[0]); bc.toggle('player', S.page === 'playing'); bc.toggle('wide', S.page === 'playing' || vid);
  navs();
  if (S.page !== 'search') $('q').value = '';
  const v = h('div'); // a fresh box per page: one that answers late can't draw over the next one
  put($('view'), v); $('main').scrollTop = 0;
  const shown = () => {
    if (!v.isConnected) return;
    FILM.place(); PL.paint(); if (top) $('main').scrollTop = top;
    const t = v.querySelector('h1'), name = (t && t.textContent) || { search: 'Search', files: 'Files', books: 'Books' }[S.page] || 'PocketOS';
    if (!first && S.page !== 'search' && !v.contains(document.activeElement)) { const f = t || $('view'); if (!f.hasAttribute('tabindex')) f.tabIndex = -1; f.focus({ preventScroll: true }); }
    S.title = name; titleBar();
  };
  const wait = setTimeout(() => { if (v.isConnected && !v.children.length) put(v, h('div', { class: 'empty' }, spin())); }, 400);
  Promise.resolve().then(() => PAGES[S.page](v, S.parts)).then(() => { clearTimeout(wait); shown(); }, (e) => { clearTimeout(wait); if (e.message === 'unauthorized' || !v.isConnected) return; if (!e.status && e.message !== 'network_error') console.error(e); put(v, failed("This page didn't load", e, route)); shown(); });
}
const titleBar = () => { document.title = (S.title && S.title !== 'PocketOS' ? S.title + ' · ' : '') + 'PocketOS'; };
const go = (hash) => { walked = true; if (location.hash === hash) route(); else location.hash = hash; };
const onPage = (p) => S.page === p;
document.addEventListener('click', (e) => { if (e.target.closest('a[href^="#"]')) walked = true; }, true);

// ------------------------------------------------------------------ connecting
function guessName() {
  const u = navigator.userAgent, b = /Edg/.test(u) ? 'Edge' : /OPR/.test(u) ? 'Opera' : /Firefox|FxiOS/.test(u) ? 'Firefox' : /Chrome|CriOS/.test(u) ? 'Chrome' : /Safari/.test(u) ? 'Safari' : 'Browser';
  const d = /iPhone/.test(u) ? 'iPhone' : /iPad/.test(u) ? 'iPad' : /Android/.test(u) ? 'Android' : /Mac/.test(u) ? 'Mac' : /Win/.test(u) ? 'Windows' : /CrOS/.test(u) ? 'Chromebook' : /Linux/.test(u) ? 'Linux' : '';
  return b + (d ? ' on ' + d : '');
}
function lockedOut(why) {
  SSE.close(); S.csrf = ''; UP.pause();
  if (S.started) OUTPUT.stop();
  if (document.querySelector('.pair .pin')) return; // several requests can fail at once: keep what is being typed
  pairPage(why || 'This browser was signed out. Type the PIN again.');
}
function pairBox(...kids) {
  closeAll(); $('app').hidden = true; document.title = 'Connect · PocketOS';
  for (const x of document.querySelectorAll('.pair')) x.remove();
  document.body.append(h('div', { class: 'pair' }, h('main', { class: 'box' }, h('img', { src: '/a/logo.png', alt: '' }), kids)));
}
function pairPage(text) {
  const cells = [0, 1, 2, 3, 4, 5].map(() => h('span')), msg = h('p', { class: 'msg', id: 'pinmsg', role: 'status' });
  const inp = h('input', { inputmode: 'numeric', autocomplete: 'one-time-code', maxlength: '6', 'aria-label': '6-digit PIN', 'aria-describedby': 'pinmsg', oninput: () => { const d = inp.value.replace(/\D/g, '').slice(0, 6); if (inp.value !== d) inp.value = d; paint(); if (d) tell('Type the PIN shown on the handheld.'); if (d.length === 6) send(d); } });
  const pin = h('div', { class: 'pin' }, cells, inp);
  const tell = (t, bad) => put(msg, bad ? h('span', { class: 'bad' }, t) : t);
  const paint = (st) => { pin.className = 'pin ' + (st || ''); cells.forEach((c, i) => { c.textContent = inp.value[i] || ''; c.className = i === inp.value.length && st !== 'lock' ? 'cur' : ''; }); };
  const send = async (v) => {
    if (inp.readOnly) return;
    inp.readOnly = true; tell('Checking…');
    try { const j = await api('POST', '/api/pair/pin', { pin: v }, 10000); paired(j); return; } catch (e) {
      if (!e.status) { pairOff(); return; }
      inp.value = '';
      if (e.retry) {
        const until = Date.now() + e.retry * 1000; inp.disabled = true; paint('lock');
        const t = () => { const s = Math.ceil((until - Date.now()) / 1000); if (!inp.isConnected) return; if (s > 0) { tell('Too many tries. Try again in ' + fmtT(s) + '.', true); setTimeout(t, 500); return; } inp.disabled = false; paint(); tell('Type the PIN shown on the handheld.'); inp.focus(); };
        t();
      } else { paint('bad'); tell(e.message === 'bad_pin' ? 'That PIN is not right.' : errText(e.message), true); }
    }
    inp.readOnly = false; inp.focus();
  };
  paint(); tell(text || 'Type the PIN shown on the handheld.');
  pairBox(h('h1', null, 'Connect to PocketOS'), pin, msg, h('p', { class: 'muted' }, 'On the handheld: Files › companion'));
  inp.focus();
}
const pairOff = () => pairBox(h('h1', null, "Can't reach PocketOS"), h('p', { class: 'muted' }, 'Turn the companion on: Files › companion on the handheld.'), btn('Try again', 'pri', '', () => location.reload()));
function paired(j) {
  S.csrf = j.csrf; S.sid = j.session_id;
  if (store.get('named')) { start(); return; }
  const inp = h('input', { value: guessName(), 'aria-label': 'Name of this browser', maxlength: '40', onkeydown: (e) => { if (e.key === 'Enter') ok(); } });
  const ok = async () => { const n = inp.value.trim(); if (n) { try { await api('POST', '/api/sessions/' + S.sid, { label: n }); } catch (_) { /* in Settings later */ } } store.set('named', true); start(); };
  pairBox(h('h1', null, 'Name this browser'), h('label', { class: 'field wide' }, inp), btn('Continue', 'pri wide', '', ok));
  inp.focus(); inp.select();
}
async function boot() {
  localStorage.removeItem('theme'); // the light look is gone
  put($('qicon'), ic('search', 's')); put($('qbtn'), ic('search'));
  const tok = (location.hash.match(/^#pair=([0-9a-f]{32})$/) || [])[1];
  if (tok) {
    history.replaceState(null, '', location.pathname); // the token never stays in the address bar or history
    pairBox(h('h1', null, 'Connecting…'));
    try { paired(await api('POST', '/api/pair/qr', { token: tok })); return; } catch (e) { if (!e.status) { pairOff(); return; } }
  }
  let s;
  try { s = await api('GET', '/api/session', undefined, 10000); } catch (e) { pairOff(); return; }
  if (!s.authenticated) { pairPage(tok ? 'That code is over. Type the PIN instead.' : ''); return; }
  S.csrf = s.csrf; S.sid = s.session_id;
  start();
}
function start() {
  for (const x of document.querySelectorAll('.pair')) x.remove();
  $('app').hidden = false;
  if (!S.started) {
    S.started = true;
    addEventListener('hashchange', () => { if (S.csrf) route(); });
    setInterval(beat, 1000);
    document.addEventListener('visibilitychange', () => { if (!document.hidden) { P.next = 0; if (!SSE.es) retryNow(); PL.paint(); } else SSE.hidden = Date.now(); });
    addEventListener('online', () => { if (S.csrf) retryNow(); });
    PL.init(); UP.init(); keys();
    $('skip').onclick = () => { const t = $('view').querySelector('h1') || $('view'); t.tabIndex = -1; t.focus(); };
  }
  if (!location.hash || location.hash.startsWith('#pair')) history.replaceState(null, '', '#/home');
  route.at = null; route(true); P.next = 0; SSE.open(); tick(); UP.resume();
  OUTPUT.comeBack();
}

// ------------------------------------------------------------------ the live connection
// One event stream per tab: `music` (the player, at once), `device`, `news` (files, pages,
// jobs, the running game), `power`. tick() asks once: at the start and after a lost connection.
const SSE = {
  es: null, seen: 0, hidden: 0,
  open() {
    if (this.es || !S.csrf) return;
    const es = new EventSource('/api/events?id=' + OUTPUT.id);
    this.es = es; this.seen = Date.now();
    const on = (name, fn) => es.addEventListener(name, (e) => {
      if (this.es !== es) return;
      this.seen = Date.now();
      let d; try { d = JSON.parse(e.data); } catch (_) { return; }
      fn(d);
    });
    on('music', (m) => { if (!P.asleep || P.fails) alive(); PL.take(m); }); /* the music stops right before it sleeps: that is no waking up */ on('device', device); on('power', power); on('news', news); on('ping', () => {});
    es.onerror = () => { if (this.es !== es) return; if (es.readyState === 2) { this.close(); P.next = Date.now() + 1500; } if (!P.asleep) setTimeout(() => { if (this.es !== es || es.readyState !== 1) tick(); }, 300); };
  },
  close() { if (this.es) { this.es.close(); this.es = null; } },
};
function news(n) {
  const was = S.news; S.news = n;
  if (was.files != null && was.files !== n.files) { VL.list = BK.list = null; if (S.onNews) S.onNews('files'); }
  if (was.marks != null && was.marks !== n.marks && S.onNews) S.onNews('marks');
  if (JSON.stringify([was.game, was.incognito]) !== JSON.stringify([n.game, n.incognito]) && S.onNews) S.onNews('game');
  const me = (n.pages || []).find((p) => p.id === OUTPUT.id); if (me) S.label = me.label;
  UP.srv = n.jobs || []; UP.seen();
  PL.paint(); if (PL.repaint) PL.repaint();
}
function device(d) { if (d.power) power(d.power); else alive(); S.device = d; navs(); if (d.music) PL.take(d.music); }
function retryNow() { P.next = 0; SSE.close(); SSE.open(); tick(); }
// Every second: the next try, the countdown, and a stream that went quiet without an error (it pings after 12 s).
function beat() {
  if (!S.csrf) return;
  if (document.hidden && !PL.here() && Date.now() - SSE.hidden > 600000) { SSE.close(); return; } // not looked at for ten minutes
  if (SSE.es && Date.now() - SSE.seen > 30000) SSE.close();
  if ((P.down || P.asleep || !SSE.es) && !tick.busy && Date.now() >= P.next) { SSE.open(); tick(); }
  if (P.down && !document.hidden) { $('banner').left && ($('banner').left.textContent = wait()); PL.paint(); }
}
async function tick() {
  if (!S.csrf || tick.busy) return;
  tick.busy = 1;
  try { device(await api('GET', '/api/device', undefined, 6000)); } catch (e) { if (!e.status && e.message !== 'unauthorized') noAnswer(); }
  tick.busy = 0;
}

// ------------------------------------------------------------------ asleep, unreachable
// The handheld says "sleeping" right before it suspends; after that, silence means asleep,
// not broken. Both are tried again after 2, 4, 8, then every 15 s.
const P = { asleep: false, down: false, fails: 0, next: 0, seq: 0 };
const wait = () => { const s = Math.ceil((P.next - Date.now()) / 1000); return s > 0 && !tick.busy ? 'Trying again in ' + s + ' s.' : 'Trying again…'; };
function alive() {
  P.fails = 0;
  if (P.asleep || P.down) { const slept = P.asleep; P.asleep = P.down = false; banner(); toast('PocketOS is back'); say('PocketOS is back'); UP.resume(); if (slept || S.lost) { S.lost = false; } navs(); PL.paint(); if ($('view').querySelector('.empty')) route(); }
}
function power(p) {
  if (!p) return;
  if (p.device === 'sleeping' && !(P.asleep && P.fails > 0)) { if (!P.asleep) { P.asleep = true; P.down = false; P.fails = 0; P.next = Date.now() + 4000; UP.pause(); banner(); navs(); PL.paint(); say('PocketOS is asleep'); } return; }
  alive();
}
function noAnswer() {
  P.fails++; SSE.close();
  P.next = Date.now() + Math.min(15000, 1000 * 2 ** Math.min(P.fails, 4));
  if (!P.asleep && !P.down) { P.down = true; UP.pause(); navs(); PL.paint(); }
  banner();
}
function banner() {
  const b = $('banner'); b.left = null;
  if (P.asleep) put(b, h('div', { class: 'banner', role: 'status' }, ic('moon'), h('span', null, h('b', null, 'PocketOS is asleep.'), ' Press its power button to wake it.')));
  else if (P.down) put(b, h('div', { class: 'banner bad', role: 'alert' }, ic('warn'), h('span', null, h('b', null, "Can't reach PocketOS."), ' Is it on, and on the same Wi-Fi? ', (b.left = h('span', { class: 'num', 'aria-hidden': 'true' }, wait()))), btn('Try now', '', '', retryNow)));
  else put(b);
}

// ------------------------------------------------------------------ keys
const KEYS = [['Play or pause', 'K'], ['Next, previous', 'Shift+→ Shift+←'], ['Forward, back 10 s', 'L J'], ['Volume', 'Shift+↑ Shift+↓'], ['Where the sound comes out', 'O'], ['Playlist', 'Q'], ['Video: subtitles on or off', 'C'], ['Video: next sound track', 'A'],
  ['Video: full screen', 'F'], ['Player', 'P'], ['Search', '/'], ['Go to a section', 'G then H M V B G F'], ['Files: rename, delete', 'F2 Delete'], ['Files: select all', 'Ctrl+A'], ['Uploads', 'U'], ['Playlist: move an item', 'Alt+↑ Alt+↓'], ['This list', '?']];
const keysHelp = () => dialog((close) => ({ title: 'Keyboard shortcuts', cls: 'keysd', body: h('div', { class: 'keys' }, KEYS.map(([t, k]) => [h('span', null, t), h('span', null, k.split(' ').map((x) => (x === 'then' ? ' then ' : [h('kbd', { class: 'kbd' }, x.replace('+', ' ')), ' '])))])), foot: cancel(close, 'Close') }));
function keys() {
  const sq = $('q'); let t = 0, g = 0;
  sq.addEventListener('input', () => { clearTimeout(t); t = setTimeout(() => searchFor(sq.value), 150); });
  sq.addEventListener('keydown', (e) => { if (e.key === 'Enter') { clearTimeout(t); searchFor(sq.value); } });
  document.addEventListener('keydown', (e) => {
    if (!S.csrf || e.defaultPrevented || e.ctrlKey || e.metaKey || e.altKey || LAY.length || $('app').hidden) return;
    if (e.target.closest('input:not([type=range]),textarea,.reader,.phv')) return;
    const k = e.key.toLowerCase(), film = PL.film();
    const did = () => { e.preventDefault(); g = 0; };
    if (g && Date.now() - g < 1500) { const to = { h: 'home', m: 'music', v: 'videos', b: 'books', g: 'games', f: 'files' }[k]; g = 0; if (to) { did(); go('#/' + to); return; } }
    if (e.shiftKey && /^arrow/.test(k)) { did(); if (k === 'arrowright') PL.next(); else if (k === 'arrowleft') PL.prev(); else PL.volume(Math.round(PL.volNow() / 5) * 5 + (k === 'arrowup' ? 5 : -5)); }
    else if (k === '?') { did(); keysHelp(); } else if (k === '/') { did(); if (sq.offsetParent) { sq.focus(); sq.select(); } else go('#/search'); }
    else if (e.shiftKey || e.repeat && k !== 'l' && k !== 'j') return;
    else if (k === 'k') { did(); PL.toggle(); } else if (k === 'l') { did(); PL.seekTo(PL.pos() + 10); } else if (k === 'j') { did(); PL.seekTo(PL.pos() - 10); }
    else if (k === 'o') { did(); PL.picker(); } else if (k === 'q') { did(); plKey(); } else if (k === 'p') { did(); go('#/playing'); } else if (k === 'u') { did(); UP.show(); } else if (k === 'g') { did(); g = Date.now(); }
    else if (film && k === 'c') { did(); FILM.toggleSubs(); } else if (film && k === 'a') { did(); FILM.nextSound(); } else if (film && k === 'f') { did(); FILM.full(); }
  });
}
document.addEventListener('DOMContentLoaded', boot);
