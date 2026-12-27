// Every function the first companion had, done through the keys and menus of the page as a person does, and checked
// on the card or in the player: the rows of docs/ux/web-companion-v2.md "Where every present function went".
import assert from 'node:assert/strict';
import { startRig, suite, sleep, until } from './rig.mjs';
import { startChrome } from '../webui/chrome.mjs';
import { pair, plays } from './web.mjs';

if (!process.env.CHROME) { console.log('page4: SKIPPED, NOTHING WAS CHECKED: no Chrome'); process.exit(0); }
const eq = assert.equal, J = JSON.stringify;
const R = await startRig('page4', +process.env.PORT || 18100, { 'musics/one/a one.wav': 60, 'musics/one/b two.wav': 60, 'musics/c three.wav': 60, 'docs/one.bin': 0, 'docs/two.bin': 0, 'docs/sub/x.bin': 0, 'other/keep.bin': 0, 'videos/set/clip one.mp4': 0, 'videos/clip two.mp4': 0 });
await R.py(`import sys, zlib, struct, os
card = sys.argv[1]
def png(p, c):
    raw = b"".join(b"\\0" + bytes(c) * 40 for _ in range(30)); ch = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(p, "wb").write(b"\\x89PNG\\r\\n\\x1a\\n" + ch(b"IHDR", struct.pack(">IIBBBBB", 40, 30, 8, 2, 0, 0, 0)) + ch(b"IDAT", zlib.compress(raw)) + ch(b"IEND", b""))
png(card + "/docs/p1.png", (200, 40, 40)); png(card + "/docs/p2.png", (40, 40, 200)); open(card + "/docs/note.txt", "w").write("a made-up note\\nline two\\n")
import zipfile; os.makedirs(card + "/books", exist_ok=True)
with zipfile.ZipFile(card + "/books/comic.cbz", "w") as z:
    for i in range(5): z.write(card + "/docs/p1.png", "%02d.png" % i)
open(card + "/books/scan.cbr", "wb").write(b"not a real one"); open(card + "/books/paper.pdf", "wb").write(b"%PDF-1.4\\n%%EOF\\n")
x = '<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><body>%s</body></html>'
with zipfile.ZipFile(card + "/books/tale.epub", "w") as z:
    z.writestr("META-INF/container.xml", '<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container"><rootfiles><rootfile full-path="c.opf"/></rootfiles></container>')
    z.writestr("c.opf", '<package xmlns="http://www.idpf.org/2007/opf"><manifest><item id="n" href="nav.xhtml" properties="nav" media-type="application/xhtml+xml"/><item id="a" href="a.xhtml" media-type="application/xhtml+xml"/><item id="b" href="b.xhtml" media-type="application/xhtml+xml"/></manifest><spine><itemref idref="a"/><itemref idref="b"/></spine></package>')
    z.writestr("nav.xhtml", x % '<nav epub:type="toc"><ol><li><a href="a.xhtml">Start</a></li><li><a href="b.xhtml">Finish</a></li></ol></nav>')
    z.writestr("a.xhtml", x % "<p>words of the first</p>"); z.writestr("b.xhtml", x % "<p>words of the second</p>")
d = card + "/.pocketos"; os.makedirs(d, exist_ok=True)
open(d + "/games.tsv", "w").write("v\\t1\\t0\\nr\\t0\\t%s/roms\\ns\\tgba\\tGBA\\tGame Boy Advance\\ng\\tgba\\tMade Up.gba\\t0\\tgba\\tMade Up\\tpuzzle\\t2003\\tTest\\t1\\t0\\t\\n" % card)
open(d + "/playtime.tsv", "w").write("gba\\tMade Up.gba\\t3600\\t2\\t1700000000\\t1700090000\\n")
print(0)`, R.card);
const p = await startChrome(process.env.CHROME), close = R.close; R.close = async () => { await p.close(); await close(); };
const tree = (d) => R.py('import os,sys,json\nprint(json.dumps(sorted(os.path.relpath(os.path.join(a,x),sys.argv[1]) for a,ds,f in os.walk(sys.argv[1]) for x in ds+f)))', R.card + '/' + d);
const has = (js, what) => until(what || js.slice(0, 80), () => p.ev(js).catch(() => false), 6000);
const text = (css, re) => has(`[...document.querySelectorAll(${J(css)})].some((e) => ${re}.test(e.textContent))`, css + ' says ' + re);
// A key by its words, as they stand on it or are read out.
const press = async (words, css = 'body') => { const at = `[...document.querySelectorAll(${J(css + ' button,' + css + ' a')})].find((e) => e.getClientRects().length && ((e.getAttribute('aria-label') || '') === ${J(words)} || e.textContent.trim() === ${J(words)}))`; await has(`!!${at} && !${at}.disabled`, 'the key ' + words); await p.ev(`${at}.click(); undefined`); await sleep(60); };
const menu = async (of, item) => { await press('More for ' + of); await has(`!!document.querySelector('.menu')`); await press(item, '.menu'); };
const name = async (v) => { await has(`!!document.querySelector('.dialog input')`); await p.ev(`(() => { const i = document.querySelector('.dialog input'); i.value = ${J(v)}; i.dispatchEvent(new Event('input', { bubbles: true })); document.querySelector('.dialog .pri').click(); })()`); await sleep(120); };
const show = async (h) => { await p.ev(`closeAll(); location.hash = ${J(h)}; undefined`); await sleep(250); await has(`!!document.querySelector('#view h1, #view .sheetbar, #view .head')`); };

await suite('page4', R, [
  ['search, and a song\'s menu: play next, like, add to a new playlist, go to artist', async () => {
    await pair(R, p); await show('#/music/songs'); await text('#view', /b two/); await p.ev(`(() => { const i = document.getElementById('q'); i.value = 'three'; i.dispatchEvent(new Event('input', { bubbles: true })); })()`); await has(`/^#.search/.test(location.hash) && !!document.querySelector('#view .found')`, 'the results'); await text('#view .t', /c three/); eq(await p.ev(`/a one/.test(document.querySelector('#view').textContent)`), false);
    await show('#/music/songs'); await p.ev(`[...document.querySelectorAll('.songs .name')].find((e) => /a one/.test(e.textContent)).click()`); await plays(p, 'a one'); await menu('c three', 'Play next'); await until('it is next', async () => (await p.ev(`S.queue[PL.m.idx + 1] && S.queue[PL.m.idx + 1].title`)) === 'c three');
    await menu('b two', 'Like'); await has(`ML.liked().length === 1`); await menu('b two', 'Add to playlist'); await press('New playlist', '.dialog'); await name('First'); await has(`!!ML.pls.find((x) => x.name === 'First' && x.items.length === 1)`); await menu('c three', 'Add to playlist'); await p.ev(`[...document.querySelectorAll('.dialog .menu button')].find((b) => /^First/.test(b.textContent)).click()`); await has(`ML.pls.find((x) => x.name === 'First').items.length === 2`);
    assert.ok((await tree('.pocketos')).some((f) => /First/.test(f)) || (await tree('musics')).some((f) => /First/.test(f)) || (await tree('')).some((f) => /First/.test(f)), 'on the card');
  }],
  ['playlists: open, move by keys, remove with undo, rename, delete; liked songs, shuffled', async () => {
    await show('#/music/playlists'); await text('#view', /Liked songs.*1 song/); await show('#/music/playlist/First'); await text('#view', /2 songs/); const first = await p.ev(`document.querySelector('.songs .t').textContent`); await menu(first.trim(), 'Move down'); await has(`document.querySelector('.songs .t').textContent !== ${J(first)}`, 'moved');
    await menu(first.trim(), 'Remove from this playlist'); await has(`ML.pls.find((x) => x.name === 'First').items.length === 1`); await press('Undo'); await has(`ML.pls.find((x) => x.name === 'First').items.length === 2`, 'undone');
    await menu('First', 'Rename'); await name('Second'); await has(`!!ML.pls.find((x) => x.name === 'Second')`); await has(`location.hash.endsWith('/Second')`); await menu('Second', 'Delete'); await press('Delete', '.dialog'); await has(`!ML.pls.length`);
    await show('#/music/playlists'); await menu('Liked songs', 'Shuffle'); await plays(p, 'b two'); eq((await R.st()).shuf, 1); await press('Shuffle, on', '#dock'); await until('off', async () => (await R.st()).shuf === 0);
  }],
  ['music: sort, albums, artists, folders, shuffle all', async () => {
    await show('#/music/songs'); await menu('music', 'Newest first'); await has(`store.get('sort.songs') === 'new'`, 'sorted'); for (const t of ['albums', 'artists']) { await show('#/music/' + t); await has(`!!document.querySelector('#view .t, #view .empty')`); } await show('#/music/folders'); await text('#view', /one/); await show('#/music/folders/one'); await text('#view', /a one/); await show('#/music/songs'); await menu('music', 'Shuffle all'); await until('three', async () => { const s = await R.st(); return s.count === 3 && s.shuf === 1; });
  }],
  ['videos: all, not finished, folders', async () => { await show('#/videos'); await text('#view', /clip one/); await show('#/videos/unfinished'); await show('#/videos/folders'); await text('#view', /set/); await show('#/videos/folders/set'); await text('#view', /clip one/); }],
  ['a comic: keys, swipe, contents of the bar, the place on the shelf; a text file read only', async () => {
    await show('#/books'); await p.ev(`[...document.querySelectorAll('#view a, #view button')].find((e) => /comic/.test(e.textContent)).click()`); await text('body', /1 of 5|Page 1/); await p.key('ArrowRight', 39); await text('body', /2 of 5|Page 2/);
    await p.ev(`(() => { const a = document.querySelector('#view article.page'), f = (t, x) => a.dispatchEvent(new PointerEvent(t, { bubbles: true, clientX: x, clientY: 300, pointerId: 5, pointerType: 'touch' })); f('pointerdown', 500); f('pointermove', 420); f('pointerup', 340); })()`); await text('body', /3 of 5|Page 3/);
    await show('#/files/card/docs'); await p.ev(`[...document.querySelectorAll('.files .name')].find((x) => /note.txt/.test(x.textContent)).click()`); await text('#view', /a made-up note/); eq(await p.ev(`document.querySelectorAll('#view textarea, #view [contenteditable]').length`), 0);
  }],
  ['files: new folder, rename, upload, move with undo, copy, delete, select several, download', async () => {
    await show('#/files/card/docs'); await menu('this folder', 'New folder').catch(async () => { await press(await p.ev(`document.querySelector('#view .head [aria-haspopup=menu]').getAttribute('aria-label')`)); await press('New folder', '.menu'); }); await name('made here'); await until('there', async () => (await tree('docs')).includes('made here'));
    await show('#/files/card/docs'); await menu('two.bin', 'Rename'); await name('renamed.bin'); await until('renamed', async () => (await tree('docs')).includes('renamed.bin') && !(await tree('docs')).includes('two.bin'));
    await p.ev(`(() => { const d = new DataTransfer(); d.items.add(new File(['hello from a test'], 'sent.txt')); const o = { bubbles: true, cancelable: true, dataTransfer: d }; document.dispatchEvent(new DragEvent('dragenter', o)); window.__veil = !!document.querySelector('.drop'); document.dispatchEvent(new DragEvent('drop', o)); })()`); eq(await p.ev('__veil'), true, 'the drop veil'); await until('uploaded', async () => (await tree('docs')).includes('sent.txt'), 8000); await text('.files', /sent.txt/);
    await menu('renamed.bin', 'Move'); await press('made here', '.dialog'); await press('Move here', '.dialog'); await until('moved', async () => (await tree('docs')).includes('made here/renamed.bin')); await press('Undo'); await until('back', async () => (await tree('docs')).includes('renamed.bin') && !(await tree('docs')).includes('made here/renamed.bin'));
    await menu('renamed.bin', 'Copy'); await press('sub', '.dialog'); await press('Copy here', '.dialog'); await until('copied', async () => { const t = await tree('docs'); return t.includes('sub/renamed.bin') && t.includes('renamed.bin'); });
    await show('#/files/card/docs'); await p.cmd('Browser.setDownloadBehavior', { behavior: 'deny' }).catch(() => 0); await p.ev(`window.__d = []; (() => { const c = HTMLAnchorElement.prototype.click; HTMLAnchorElement.prototype.click = function () { if (/api.download/.test(this.getAttribute('href'))) __d.push(this.getAttribute('href')); else c.call(this); }; })(); undefined`); await menu('sent.txt', 'Download'); await has(`__d.length === 1 && /download/.test(__d[0])`); eq(await p.ev(`fetch(__d[0]).then((r) => r.text())`), 'hello from a test');
    await menu('renamed.bin', 'Delete'); await press('Delete', '.dialog'); await until('deleted', async () => !(await tree('docs')).includes('renamed.bin')); await until('listed', () => p.ev(`!/renamed.bin/.test(document.querySelector('.files').textContent)`));
    await p.ev(`FX.pick(new Set(['sent.txt', 'one.bin'])); undefined`); await text('#view', /2 selected/); await press('Delete', '#view'); await text('.dialog', /Delete 2 items/); await press('Delete', '.dialog'); await until('both', async () => { const t = await tree('docs'); return !t.includes('sent.txt') && !t.includes('one.bin'); }); assert.deepEqual(await tree('other'), ['keep.bin']);
  }],
  ['photos: open, next, close', async () => { await show('#/files/card/docs'); await p.ev(`[...document.querySelectorAll('.files .name')].find((x) => /p1.png/.test(x.textContent)).click()`); await text('body', /p1.png/); await p.key('ArrowRight', 39); await has(`[...document.querySelectorAll('.veil, .viewer, [role=dialog]')].some((e) => /p2.png/.test(e.textContent))`, 'the next picture'); await p.key('Escape', 27); await has(`!LAY.length`); }],
  ['uploads: the list, clear finished', async () => { await show('#/files/card/docs'); await p.click('#upkey'); await text('.upd', /sent.txt/); await press('Clear finished', '.upd'); await text('.upd', /Nothing is uploading/); await press('Close', '.upd'); await has(`document.getElementById('upkey').hidden`); }],
  ['uploads: a name that is taken, replaced; one that failed, tried again; a whole folder; cancel all', async () => {
    await show('#/files/card/docs'); await p.ev(`UP.add([{ file: new File(['newer'], 'note.txt'), dir: '' }], 'card', 'docs'); undefined`); await has(`UP.list.some((j) => j.st === 'exists')`); await p.click('#upkey'); await press('Replace', '.upd'); const note = () => R.py('import sys; import json; print(json.dumps(open(sys.argv[1]).read()))', R.card + '/docs/note.txt').then(String); await until('replaced', async () => /newer/.test(await note()));
    await p.ev(`window.__send = XMLHttpRequest.prototype.send; XMLHttpRequest.prototype.send = function () { setTimeout(() => this.onerror(), 5); }; UP.add([{ file: new File(['second try'], 'again.txt'), dir: '' }], 'card', 'docs'); undefined`); await has(`UP.list.some((j) => j.name === 'again.txt' && j.st === 'fail')`, 'failed').catch(() => has(`UP.list.some((j) => j.name === 'again.txt' && j.st === 'fail')`, 'failed')); await p.ev('XMLHttpRequest.prototype.send = __send; undefined'); await press('Try again: again.txt', '.upd'); await until('there', async () => (await tree('docs')).includes('again.txt'));
    await show('#/files/card/docs'); await p.ev(`(() => { const i = document.querySelector('input[webkitdirectory]'), d = new DataTransfer(); for (const n of ['pack/in.txt', 'pack/deep/er.txt']) { const f = new File([n], n.split('/').pop()); Object.defineProperty(f, 'webkitRelativePath', { value: n }); d.items.add(f); } const l = [...d.files]; l.forEach((f, k) => { if (!f.webkitRelativePath) Object.defineProperty(f, 'webkitRelativePath', { value: ['pack/in.txt', 'pack/deep/er.txt'][k] }); }); Object.defineProperty(i, 'files', { value: l, configurable: true }); i.onchange ? i.onchange() : i.dispatchEvent(new Event('change')); })()`); await until('the folder', async () => { const t = await tree('docs'); return t.includes('pack/in.txt') && t.includes('pack/deep/er.txt'); });
    await p.ev(`XMLHttpRequest.prototype.send = function () {}; UP.add([1, 2, 3].map((n) => ({ file: new File(['x'], 'never' + n + '.txt'), dir: '' })), 'card', 'docs'); undefined`); await p.click('#upkey'); await press('Cancel all', '.upd'); await press('Cancel uploads', '.dialog'); await has(`!UP.list.some((j) => /never/.test(j.name))`); await p.ev('XMLHttpRequest.prototype.send = __send; undefined'); eq((await tree('docs')).some((f) => /never/.test(f)), false);
  }],
  ['an EPUB: chapters, contents, text size; PDF opens beside, CBR downloads; the kinds', async () => {
    const book = (t) => p.ev(`[...document.querySelectorAll('#view a.card')].find((e) => e.textContent.includes(${J(t)})).click()`); await show('#/books'); await press('Comics', '#view'); await has(`document.querySelectorAll('#view a.card').length === 2`, 'two comics'); await press('All', '#view'); await book('tale'); await text('#view', /words of the first/); await press('Next chapter'); await text('#view', /words of the second/); await press('Contents'); await press('Start', '.dialog'); await text('#view', /words of the first/);
    await press('Text size and paper'); await press('Larger text'); await has(`document.querySelector('article.page').style.getPropertyValue('--fs') === '20px'`, 'larger'); await p.key('Escape', 27); await p.ev(`window.__o = []; window.open = (u) => { __o.push(u); return {}; }; __d.length = 0; undefined`); await show('#/books'); await book('paper'); await has(`__o.length === 1 && /stream.*paper.pdf/.test(__o[0])`); await book('scan'); await has(`__d.length === 1 && /download.*scan.cbr/.test(__d[0])`);
  }],
  ['a game opens its page and is not started; favorite and finished are on the card', async () => {
    await show('#/games'); await p.ev(`[...document.querySelectorAll('#view a')].find((e) => /Made Up/.test(e.textContent)).click()`); await has(`/^#.games.[^/]+$/.test(location.hash)`); await text('#view', /Made Up/); await p.ev(`(() => { const b = [...document.querySelectorAll('#view button')].filter((e) => /finished|favorite/i.test(e.textContent + (e.getAttribute('aria-label') || ''))); window.__n = b.length; b[0] && b[0].click(); })()`); assert.ok(await p.ev('__n') > 0, 'the marks'); await until('on the card', async () => (await tree('.pocketos')).some((f) => /^(finished|favorites)\.tsv$/.test(f))); eq(await p.ev(`[...document.querySelectorAll('#view button, #view a')].some((e) => /start|play on|launch/i.test(e.textContent))`), false, 'no key starts it');
  }],
  ['recent with its filters, settings, keyboard help, sign out', async () => {
    await show('#/recent'); for (const f of ['Games', 'Music', 'Videos', 'Books', 'Photos', 'All']) await press(f, '#view'); await show('#/settings'); await text('#view', /Version/); /* no battery in the build container */ await press('Screenshots', '#view'); eq(await p.ev(`store.get('gameart')`), 'shots'); await press('PocketOS', '#view'); eq(await p.ev('PL.startHere()'), false); await press('This browser', '#view'); eq(await p.ev('PL.startHere()'), true);
    await p.ev('document.activeElement.blur()'); await p.key('?', 191, '?'); await text('.dialog', /Playlist/i); await p.key('Escape', 27); await press('Sign out', '#view'); await has(`!!document.querySelector('.pin input')`, 'the PIN page');
  }],
  ['no script errors', async () => { eq(p.errors.join(' | '), ''); }],
]);
