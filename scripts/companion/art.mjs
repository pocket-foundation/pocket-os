// Album art in the companion: from the handheld's cover cache in the sizes it keeps today, and out of the song itself for
// an album the handheld has not shown yet (New on the card on Home shows exactly those).
import assert from 'node:assert/strict';
import { startRig, suite } from './rig.mjs';

const eq = assert.equal, port = +process.env.PORT || 18120;
const R = await startRig('art', port, { 'musics/plain.wav': 2 }), s = await R.login();
// Songs with tags: made where the daemons run. mp3 tags on silence are enough for the library.
const PY = `
import sys, os, struct
card = sys.argv[1]; J = b"\\xff\\xd8\\xff\\xe0" + b"cover" * 9
def ss(n): return bytes([n >> 21 & 127, n >> 14 & 127, n >> 7 & 127, n & 127])
def fr(k, b): return k + struct.pack(">I", len(b)) + b"\\0\\0" + b
def song(name, album, pic):
    t = fr(b"TIT2", b"\\0" + name.encode()) + fr(b"TPE1", b"\\0Band") + fr(b"TPE2", b"\\0Band") + fr(b"TALB", b"\\0" + album.encode())
    if pic: t += fr(b"APIC", b"\\0image/jpeg\\0\\x03\\0" + J)
    d = os.path.join(card, "musics", album); os.makedirs(d, exist_ok=True)
    open(os.path.join(d, name + ".mp3"), "wb").write(b"ID3\\x03\\0\\0" + ss(len(t)) + t + (b"\\xff\\xfb\\x90\\x00" + b"\\0" * 413) * 80)
song("new", "Unseen", True); song("bare", "Bare", False); song("old", "Shown", True)
h = 1469598103934665603
for c in b"band\\x1fshown": h = (h ^ c) * 1099511628211 % 2**64
a = os.path.join(card, ".pocketos", "music-art"); os.makedirs(a, exist_ok=True)
for n in (424, 208, 48): open("%s/%016x-%d.art" % (a, h, n), "wb").write(b"PMA1" + struct.pack("<HHQ", n, n, 1) + bytes([n % 251]) * (n * n * 3))
if len(sys.argv) > 2: os.remove("%s/%016x-424.art" % (a, h))
`;
const make = async (...a) => { const p = R.ag.program(['python3', '-c', PY, R.card, ...a], {}, '/dev/null'); eq(await p.ended, 0, 'test songs'); };
await make(); await R.m('RESCAN');
const art = async (o) => { const r = await s.api('GET', '/api/music/art?' + new URLSearchParams(o)), b = r.raw || Buffer.alloc(0); return { status: r.status, body: b, type: b[0] === 0x42 ? 'bmp' : b[0] === 0xff ? 'jpeg' : '' }; };
const width = (b) => b.readUInt32LE(18);
let lib; const of = (t) => lib.find((x) => x.title === t);

await suite('art', R, [
  ['an album the handheld has shown: its large cover, in lists the small one', async () => {
    for (let i = 0; i < 100 && !(lib && of('old') && of('new') && of('bare')); i++) { lib = (await s.api('GET', '/api/music/library')).tracks; await new Promise((ok) => setTimeout(ok, 150)); }
    assert.ok(of('old'), 'the songs are in the library'); const q = { albumartist: 'Band', album: 'Shown' };
    let r = await art(q); eq(r.status, 200); eq(r.type, 'bmp'); eq(width(r.body), 424); r = await art({ ...q, small: 1 }); eq(width(r.body), 48);
  }],
  ['only the middle size left: that one', async () => { await make('mid'); const r = await art({ albumartist: 'Band', album: 'Shown' }); eq(r.status, 200); eq(width(r.body), 208); }],
  ['an album it has not shown yet: the picture in the song', async () => { const r = await art({ albumartist: 'Band', album: 'Unseen', idx: of('new').idx }); eq(r.status, 200); eq(r.type, 'jpeg'); eq(r.body.length, 49); }],
  ['none at all: the page draws its own', async () => { eq((await art({ albumartist: 'Band', album: 'Bare', idx: of('bare').idx })).status, 404); }],
]);
