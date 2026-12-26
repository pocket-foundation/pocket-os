// SPDX-License-Identifier: AGPL-3.0-only
// Books: the shelf, and reading without libraries: EPUB (chapter by chapter),
// CBZ comics (page by page) and plain text. Books are read straight from the card
// with Range requests (only the zip directory and the entries you open travel);
// deflate goes through the browser's DecompressionStream. Book markup is rebuilt
// element by element from an allowlist: no script, style, form or attribute from
// the file reaches the page (images become blob: URLs). PDF opens in the
// browser's own viewer; CBR only downloads.
'use strict';

// ------------------------------------------------------------------ zip over Range
async function rangeGet(url, from, to) {
  const r = await fetch(url, { credentials: 'same-origin', headers: { Range: 'bytes=' + from + '-' + to } });
  if (!(r.status === 206 || r.status === 200)) throw new Error('http_' + r.status);
  const total = +((r.headers.get('Content-Range') || '').split('/')[1] || r.headers.get('Content-Length') || 0);
  const buf = new Uint8Array(await r.arrayBuffer());
  return { buf: r.status === 200 ? buf.subarray(from, to + 1) : buf, total };
}
class Zip {
  constructor(url) { this.url = url; this.files = new Map(); }
  async open() {
    const tail = await rangeGet(this.url, 0, 0).catch(() => null);
    const size = tail ? tail.total : 0;
    if (!size) throw new Error('not_a_book');
    const n = Math.min(size, 65558), t = await rangeGet(this.url, size - n, size - 1), b = t.buf;
    let e = -1;
    for (let i = b.length - 22; i >= 0; i--) if (b[i] === 0x50 && b[i + 1] === 0x4b && b[i + 2] === 5 && b[i + 3] === 6) { e = i; break; }
    if (e < 0) throw new Error('not_a_zip');
    const dv = new DataView(b.buffer, b.byteOffset);
    const cdSize = dv.getUint32(e + 12, true), cdOff = dv.getUint32(e + 16, true);
    const cd = cdOff >= size - n ? b.subarray(cdOff - (size - n), cdOff - (size - n) + cdSize) : (await rangeGet(this.url, cdOff, cdOff + cdSize - 1)).buf;
    const c = new DataView(cd.buffer, cd.byteOffset, cd.byteLength), dec = new TextDecoder();
    for (let p = 0; p + 46 <= cd.length && c.getUint32(p, true) === 0x02014b50;) {
      const nl = c.getUint16(p + 28, true), xl = c.getUint16(p + 30, true), cl = c.getUint16(p + 32, true);
      const name = dec.decode(cd.subarray(p + 46, p + 46 + nl));
      this.files.set(name, { method: c.getUint16(p + 10, true), csize: c.getUint32(p + 20, true), size: c.getUint32(p + 24, true), off: c.getUint32(p + 42, true) });
      p += 46 + nl + xl + cl;
    }
    return this;
  }
  has(name) { return this.files.has(name); }
  async bytes(name) {
    const f = this.files.get(name);
    if (!f) throw new Error('missing ' + name);
    if (f.size > 64 << 20) throw new Error('too_large');
    const head = (await rangeGet(this.url, f.off, f.off + 29)).buf, dv = new DataView(head.buffer, head.byteOffset);
    const start = f.off + 30 + dv.getUint16(26, true) + dv.getUint16(28, true);
    const data = f.csize ? (await rangeGet(this.url, start, start + f.csize - 1)).buf : new Uint8Array(0);
    if (f.method === 0) return data;
    if (f.method !== 8 || !window.DecompressionStream) throw new Error('unsupported_zip');
    return new Uint8Array(await new Response(new Blob([data]).stream().pipeThrough(new DecompressionStream('deflate-raw'))).arrayBuffer());
  }
  async text(name) { return new TextDecoder().decode(await this.bytes(name)); }
}
const zpath = (base, href) => {   // resolve an href inside the zip
  const out = [];
  for (const p of (base + decodeURIComponent(href.split('#')[0])).split('/')) { if (p === '..') out.pop(); else if (p !== '.' && p !== '') out.push(p); }
  return out.join('/');
};
const IMGT = { png: 'image/png', jpg: 'image/jpeg', jpeg: 'image/jpeg', gif: 'image/gif', webp: 'image/webp', svg: 'image/svg+xml', bmp: 'image/bmp' };

// ------------------------------------------------------------------ safe markup
const KEEP = new Set(['p', 'div', 'span', 'h1', 'h2', 'h3', 'h4', 'h5', 'h6', 'em', 'i', 'b', 'strong', 'u', 's', 'sub', 'sup', 'small', 'br', 'hr', 'blockquote',
  'ul', 'ol', 'li', 'dl', 'dt', 'dd', 'pre', 'code', 'table', 'thead', 'tbody', 'tfoot', 'tr', 'td', 'th', 'figure', 'figcaption', 'section', 'article', 'aside',
  'header', 'footer', 'a', 'img', 'center', 'cite', 'q', 'abbr', 'caption', 'big', 'tt', 'var', 'kbd', 'samp', 'mark', 'del', 'ins']);
const DROP = new Set(['script', 'style', 'iframe', 'object', 'embed', 'form', 'input', 'button', 'textarea', 'select', 'link', 'meta', 'head', 'title', 'audio', 'video', 'source', 'noscript', 'template', 'math', 'canvas']);
function rebuild(src, ctx) {
  const out = document.createDocumentFragment();
  for (const n of src.childNodes) {
    if (n.nodeType === 3) { out.append(document.createTextNode(n.data)); continue; }
    if (n.nodeType !== 1) continue;
    const tag = n.localName.toLowerCase();
    if (DROP.has(tag)) continue;
    if (tag === 'svg') { for (const im of n.querySelectorAll('image')) { const href = im.getAttribute('href') || im.getAttributeNS('http://www.w3.org/1999/xlink', 'href'); if (href) out.append(ctx.img(href, '')); } continue; }
    if (tag === 'img' || tag === 'image') { const s = n.getAttribute('src') || n.getAttribute('href'); if (s) out.append(ctx.img(s, n.getAttribute('alt') || '')); continue; }
    if (!KEEP.has(tag)) { out.append(rebuild(n, ctx)); continue; }
    const e = document.createElement(tag);
    if (tag === 'a') {
      const href = n.getAttribute('href') || '';
      if (/^https?:\/\//i.test(href)) { e.href = href; e.target = '_blank'; e.rel = 'noopener noreferrer'; }
      else if (href) { e.href = '#'; e.addEventListener('click', (ev) => { ev.preventDefault(); ctx.link(href); }); }
    }
    if ((tag === 'td' || tag === 'th') && /^\d{1,2}$/.test(n.getAttribute('colspan') || '')) e.colSpan = +n.getAttribute('colspan');
    if (n.id) e.dataset.id = n.id;
    e.append(rebuild(n, ctx));
    out.append(e);
  }
  return out;
}
function parseDoc(text, type) {
  const d = new DOMParser().parseFromString(text, type || 'application/xhtml+xml');
  if (d.getElementsByTagName('parsererror').length) return new DOMParser().parseFromString(text, 'text/html');
  return d;
}

// ------------------------------------------------------------------ the shelf
const BK = { list: null, async load() { if (!this.list) this.list = (await api('GET', '/api/books')).books; return this.list; },
  open(root, path) {
    const e = ext(path);
    if (e === 'pdf') { const w = window.open('/api/stream?' + q({ root, path }), '_blank', 'noopener'); return w; }
    if (e === 'cbr') { save(root, path); return toast('This comic can only be downloaded'); }
    go('#/books/' + root + '/' + enc(path));
  } };
const bcard = (b) => h('a', { class: 'card', href: '#/books/books/' + enc(b.path), onclick: (e) => { if (/^(pdf|cbr)$/.test(b.ext)) { e.preventDefault(); BK.open('books', b.path); } } }, art('/api/books/cover?' + q({ root: 'books', path: b.path }), 'b', 'book', b.title), h('span', { class: 't clamp2' }, b.title), h('span', { class: 's el' }, b.ext.toUpperCase()),
  b.prog >= 1000 ? h('span', { class: 'tagl ok' }, ic('check', 's'), 'Read') : b.prog > 0 ? bar(b.prog / 10) : null);
const BKINDS = [['', 'All', () => 1], ['book', 'Books', (e) => e === 'epub'], ['comic', 'Comics', (e) => /^cb/.test(e)], ['pdf', 'PDF', (e) => e === 'pdf'], ['text', 'Text', (e) => e === 'txt']];
PAGES.books = async (v, parts) => {
  if (parts[0]) return RD.open(v, parts[0], parts.slice(1).join('/'));
  const paint = async () => {
    const list = await BK.load(); if (!v.isConnected) return;
    if (!list.length) return put(v, head('Books'), empty('book', 'No books yet', 'Add EPUB, PDF, CBZ or TXT files to the books folder.', link('Upload books', 'pri', '', '#/files/card/books')));
    const grid = h('div'), draw = (k) => { store.set('bkind', k); const f = BKINDS.find((x) => x[0] === k) || BKINDS[0], l = list.filter((b) => f[2](b.ext)); put(grid, l.length ? h('div', { class: 'grid books' }, l.map(bcard)) : empty('book', 'None of these yet')); }, k = store.get('bkind', '');
    put(v, head('Books'), h('div', { class: 'toolbar' }, chips('Kind', BKINDS, k, draw)), grid); draw(k);
  };
  await paint(); S.onNews = (w) => { if (w === 'files' || w === 'marks') { BK.list = null; paint().catch(() => {}); } };
};

// ------------------------------------------------------------------ reading
const PAPER = [['', 'Dark'], ['grey', 'Grey'], ['sepia', 'Sepia']];
const RD = {
  async open(v, root, path) {
    const e = ext(path), name = stem(path), key = 'b.' + root + '/' + path, loc = { root, path }, url = '/api/stream?' + q(loc), M = $('main');
    const u = { v, key, loc, urls: [], art: h('article', { class: 'page' }), pos: h('span', { class: 'c num' }), note: h('div'), M };
    const look = () => { u.art.style.setProperty('--fs', store.get('fs', 19) + 'px'); u.art.className = 'page ' + store.get('paper', '') + (u.comic ? ' comic' : ''); }; look();
    u.name = h('span', { class: 'el grow muted' }, name);
    u.tocB = ibtn('Contents', 'list', 'quiet', () => u.toc(), { hidden: true });
    const textB = ibtn('Text size and paper', 'text', 'quiet', () => {
      const n = h('span', { class: 'num' }), paint = () => { n.textContent = store.get('fs', 19) + ' px'; look(); }, by = (d) => { store.set('fs', Math.max(14, Math.min(30, store.get('fs', 19) + d))); paint(); }; paint();
      pop(textB, h('div', { class: 'dialog', role: 'dialog', 'aria-label': 'Text size and paper' }, h('div', { class: 'body' }, h('div', { class: 'trksize' }, h('span', null, 'Size'), h('span', { class: 'row-actions' }, ibtn('Smaller text', 'minus', 'quiet', () => by(-1)), n, ibtn('Larger text', 'plus', 'quiet', () => by(1)))),
        h('div', { class: 'trksize' }, h('span', null, 'Paper'), seg('Paper', PAPER, store.get('paper', ''), (k) => { store.set('paper', k); look(); })))), {});
    });
    const prev = ibtn(e === 'epub' ? 'Previous chapter' : 'Previous page', 'left', '', () => u.step && u.step(-1)), next = ibtn(e === 'epub' ? 'Next chapter' : 'Next page', 'right', '', () => u.step && u.step(1));
    u.ends = (a, b) => { prev.disabled = a; next.disabled = b; };
    const box = h('div', { class: 'reader', tabindex: '-1', 'aria-label': name, role: 'region' }, h('div', { class: 'rbar' }, h('a', { class: 'btn quiet icon', href: root === 'books' ? '#/books' : '#/files/' + root + '/' + enc(dirOf(path)), 'aria-label': 'Back', title: 'Back' }, ic('back')), u.name, u.tocB, e === 'cbz' ? null : textB, ibtn('Download', 'download', 'quiet', () => save(root, path))), u.note, u.art, h('div', { class: 'rfoot' }, prev, u.pos, next));
    put(v, h('h1', { class: 'sr', tabindex: '-1' }, name), box); u.box = box;
    const off = [], on = (t, k, f) => { t.addEventListener(k, f); off.push(() => t.removeEventListener(k, f)); }; u.on = on;
    S.leave.push(() => { u.gone = true; for (const f of off) f(); for (const x of u.urls) URL.revokeObjectURL(x); if (u.last) u.last(); });
    on(document, 'keydown', (ev) => { if (LAY.length || ev.altKey || ev.ctrlKey || ev.metaKey || ev.shiftKey || ev.target.closest('input') || !u.step) return; if (ev.key === 'ArrowRight') { ev.preventDefault(); u.step(1); } else if (ev.key === 'ArrowLeft') { ev.preventDefault(); u.step(-1); } });
    let sx = null; on(u.art, 'pointerdown', (ev) => { sx = ev.pointerType === 'mouse' ? null : [ev.clientX, ev.clientY]; });
    on(u.art, 'pointerup', (ev) => { if (!sx) return; const dx = ev.clientX - sx[0], dy = ev.clientY - sx[1]; sx = null; if (Math.abs(dx) > 60 && Math.abs(dx) > 2 * Math.abs(dy) && u.step) u.step(dx < 0 ? 1 : -1); });
    const fail = (x) => { u.box.querySelector('.rfoot').remove(); u.art.remove(); u.box.append(empty('warn', "Can't open this book here", errText(x.message) + '. It opens on PocketOS.', btn('Download', 'pri', 'download', () => save(root, path)))); };
    let dev = null; // the handheld's place, as it is now
    if (root === 'books') { BK.list = null; try { dev = (await BK.load()).find((b) => b.path === path) || null; } catch (_) { /* then only this browser's */ } }
    if (u.gone) return;
    const mine = store.get(key, null), moved = dev && dev.chapter != null && dev.from !== 'browser' && dev.place != null && dev.place !== store.get('seen.' + key, null);
    if (dev && dev.place != null) store.set('seen.' + key, dev.place);
    u.start = mine != null ? mine : dev && dev.chapter != null ? { ch: dev.chapter, f: 0 } : { ch: 0, f: 0 };
    u.other = mine != null && moved && dev.chapter !== mine.ch ? dev.chapter : null;
    try { await (e === 'epub' ? this.epub(url, u) : e === 'cbz' ? this.comic(url, u) : e === 'txt' ? this.text(url, u) : Promise.reject(new Error('not_media'))); } catch (x) { if (!u.gone) fail(x); }
    if (u.other != null && u.show) put(u.note, h('div', { class: 'notice', role: 'status' }, h('span', null, h('b', null, 'PocketOS is at ' + (e === 'cbz' ? 'page ' : 'chapter ') + (u.other + 1) + '.')), h('div', { class: 'row-actions' }, btn('Go there', 'pri', '', () => { put(u.note); u.show(u.other, 0); }), btn('Stay here', 'quiet', '', () => put(u.note)))));
  },
  // Kept here and told to the handheld a moment after the last turn, and when the book is left.
  keep(u, ch, f, permille) {
    store.set(u.key, { ch, f }); clearTimeout(u.t);
    u.last = () => { clearTimeout(u.t); u.last = null; if (u.loc.root === 'books') fetch('/api/place', { method: 'POST', keepalive: true, credentials: 'same-origin', headers: { 'X-CSRF-Token': S.csrf, 'Content-Type': 'application/json' }, body: JSON.stringify({ ...u.loc, kind: 'book', a: ch, b: Math.round(permille) }) }).then(() => { BK.list = null; }, () => {}); };
    u.t = setTimeout(() => u.last && u.last(), 1500);
  },
  async epub(url, u) {
    const z = await new Zip(url).open();
    const cont = parseDoc(await z.text('META-INF/container.xml'), 'application/xml');
    const opfPath = cont.querySelector('rootfile').getAttribute('full-path');
    const base = opfPath.includes('/') ? opfPath.slice(0, opfPath.lastIndexOf('/') + 1) : '';
    const opf = parseDoc(await z.text(opfPath), 'application/xml');
    const man = new Map();
    for (const it of opf.querySelectorAll('manifest > item')) man.set(it.getAttribute('id'), { href: zpath(base, it.getAttribute('href')), type: it.getAttribute('media-type') || '', props: it.getAttribute('properties') || '' });
    const spine = [...opf.querySelectorAll('spine > itemref')].map((r) => man.get(r.getAttribute('idref'))).filter((x) => x && /html|xml/.test(x.type));
    if (!spine.length) throw new Error('empty_book');
    const title = (opf.querySelector('metadata title') || {}).textContent;
    if (title) u.name.textContent = title;
    // table of contents: EPUB 3 nav, else NCX
    let toc = [];
    try {
      const nav = [...man.values()].find((m) => m.props.split(' ').includes('nav'));
      if (nav) { const d = parseDoc(await z.text(nav.href)); const nb = nav.href.includes('/') ? nav.href.slice(0, nav.href.lastIndexOf('/') + 1) : ''; toc = [...d.querySelectorAll('nav a[href]')].map((a) => ({ t: a.textContent.trim(), p: zpath(nb, a.getAttribute('href')) + (a.getAttribute('href').includes('#') ? '#' + a.getAttribute('href').split('#')[1] : '') })); }
      else { const nid = opf.querySelector('spine').getAttribute('toc'); const ncx = man.get(nid); if (ncx) { const d = parseDoc(await z.text(ncx.href), 'application/xml'); const nb = ncx.href.includes('/') ? ncx.href.slice(0, ncx.href.lastIndexOf('/') + 1) : ''; toc = [...d.querySelectorAll('navPoint')].map((n) => ({ t: (n.querySelector('navLabel text') || {}).textContent || '', p: zpath(nb, n.querySelector('content').getAttribute('src')) })); } }
    } catch (_) { toc = []; }
    const at = (p) => spine.findIndex((s) => s.href === p);
    let ch = Math.min(u.start.ch, spine.length - 1), chUrls = [], busy = 0;
    const show = async (i, frac, anchor) => {
      ch = Math.max(0, Math.min(spine.length - 1, i));
      for (const x of chUrls.splice(0)) URL.revokeObjectURL(x);
      const no = ++busy;
      const it = spine[ch], dir = it.href.includes('/') ? it.href.slice(0, it.href.lastIndexOf('/') + 1) : '';
      const doc = parseDoc(await z.text(it.href)); if (u.gone || no !== busy) return;
      const ctx = {
        img: (href, alt) => {
          const im = h('img', { alt });
          const p = zpath(dir, href), t = IMGT[ext(p)];
          if (t && z.has(p)) z.bytes(p).then((b) => { const o = URL.createObjectURL(new Blob([b], { type: t })); chUrls.push(o); u.urls.push(o); im.src = o; }).catch(() => im.remove());
          return im;
        },
        link: (href) => { const [p, frag] = href.split('#'); const target = p ? zpath(dir, p) : it.href; const k = at(target); if (k >= 0) show(k, 0, frag); },
      };
      put(u.art, rebuild(doc.body || doc.documentElement, ctx));
      u.M.scrollTop = 0;
      if (anchor) { const a = u.art.querySelector('[data-id="' + CSS.escape(anchor) + '"]'); if (a) a.scrollIntoView(); }
      else if (frac) requestAnimationFrame(() => { u.M.scrollTop = frac * (u.M.scrollHeight - u.M.clientHeight); });
      upd();
    };
    const frac = () => { const m = u.M.scrollHeight - u.M.clientHeight; return m > 0 ? u.M.scrollTop / m : 0; };
    const upd = () => { const f = Math.round(frac() * 1000) / 1000; u.pos.textContent = 'Chapter ' + (ch + 1) + ' of ' + spine.length; u.ends(ch === 0, ch === spine.length - 1); this.keep(u, ch, f, ch === spine.length - 1 && f > 0.98 ? 1000 : ((ch + f) / spine.length) * 1000); };
    let t = 0;
    u.on(u.M, 'scroll', () => { clearTimeout(t); t = setTimeout(() => { if (!u.gone) upd(); }, 300); });
    u.show = show; u.step = (d) => { if (d > 0 ? ch < spine.length - 1 : ch > 0) show(ch + d).catch(oops); };
    if (toc.length) {
      u.tocB.hidden = false;
      u.toc = () => dialog((close) => ({ title: 'Contents', sheet: true, body: h('div', { class: 'toc' }, toc.map((x) => { const k = at(x.p.split('#')[0]); return k < 0 ? null : h('button', { type: 'button', 'aria-current': k === ch ? 'true' : null, onclick: () => { close(); show(k, 0, x.p.split('#')[1]).catch(oops); } }, x.t || 'Chapter ' + (k + 1)); })), foot: cancel(close, 'Close') }));
    }
    await show(ch, u.start.f);
  },
  async comic(url, u) {
    const z = await new Zip(url).open();
    const pages = [...z.files.keys()].filter((n) => IMGT[ext(n)] && !n.split('/').some((p) => p.startsWith('.') || p === '__MACOSX')).sort((a, b) => a.localeCompare(b, undefined, { numeric: true }));
    if (!pages.length) throw new Error('no_pages');
    u.comic = true; u.art.className = 'page comic'; u.box.classList.add('wide');
    let i = 0; const cache = new Map();
    const blob = (k) => { if (!cache.has(k)) { cache.set(k, z.bytes(pages[k]).then((b) => { const o = URL.createObjectURL(new Blob([b], { type: IMGT[ext(pages[k])] })); u.urls.push(o); return o; })); for (const x of cache.keys()) if (Math.abs(x - k) > 4) { cache.get(x).then((o) => URL.revokeObjectURL(o), () => {}); cache.delete(x); } } return cache.get(k); };
    u.show = async (k) => {
      i = k; u.pos.textContent = 'Page ' + (i + 1) + ' of ' + pages.length; u.ends(i === 0, i === pages.length - 1); this.keep(u, i, 0, ((i + 1) / pages.length) * 1000);
      const src = await blob(i); if (i !== k || u.gone) return;
      put(u.art, h('img', { alt: 'Page ' + (i + 1), src, draggable: 'false' })); u.M.scrollTop = 0;
      if (i + 1 < pages.length) blob(i + 1).catch(() => {});
    };
    u.step = (d) => { const k = i + d; if (k >= 0 && k < pages.length) u.show(k).catch(oops); };
    u.on(u.art, 'click', (e) => { if (!matchMedia('(hover: hover)').matches) return; const r = u.art.getBoundingClientRect(); u.step(e.clientX > r.left + r.width / 2 ? 1 : -1); });
    await u.show(Math.min(u.start.ch, pages.length - 1));
  },
  async text(url, u) {
    const r = await fetch(url, { credentials: 'same-origin' });
    if (!r.ok) throw new Error('http_' + r.status);
    if (+(r.headers.get('Content-Length') || 0) > 8 << 20) throw new Error('too_large');
    const paras = (await r.text()).split(/\r?\n\s*\r?\n/), M = u.M; let shown = 0; if (u.gone) return;
    const more = () => { u.art.append(...paras.slice(shown, shown + 800).map((p) => h('p', null, p))); shown += 800; };
    const f0 = u.start.f || 0; more(); while (f0 && shown < paras.length * Math.min(1, f0 + 0.2)) more();
    const upd = () => { const m = M.scrollHeight - M.clientHeight, f = m > 0 ? Math.min(1, M.scrollTop / m) * Math.min(1, shown / paras.length) : 1; if (m - M.scrollTop < 2000 && shown < paras.length) more(); u.pos.textContent = Math.round(f * 100) + ' %'; u.ends(M.scrollTop < 2, f > 0.999); this.keep(u, 0, f, f * 1000); };
    u.on(M, 'scroll', upd); u.step = (d) => M.scrollBy(0, d * M.clientHeight * 0.85);
    requestAnimationFrame(() => { if (f0) M.scrollTop = (f0 / Math.min(1, shown / paras.length)) * (M.scrollHeight - M.clientHeight); upd(); });
  },
};
