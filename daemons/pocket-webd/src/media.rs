// SPDX-License-Identifier: AGPL-3.0-only
//! Read-only helpers over what the handheld already keeps on the card, so the
//! companion never scans, indexes or decodes on its own:
//!
//! * album art: the UI's cover cache `<prefs>/music-art/<key>-<size>.art`, 424, 208 and 48 px
//!   (frontend/src/domains/media/media_artwork_load.c, "PMA1" + RGB24);
//! * video thumbnails: `<prefs>/video-thumbs/<fnv(path)>.vth` ("PVT1" + ARGB,
//!   video_thumb.c) or a poster file next to the video;
//! * book covers and positions: `<prefs>/reader/<key>.cov|.pos` (ebook_store.c);
//! * recent activity: the UI's `recents.tsv` (core/recents.c);
//! * playlists: pocket-musicd's `PLAYLISTS` answer.
//!
//! Images are re-wrapped as uncompressed BMP (no image crate, no decoding).

use serde::Serialize;
use std::fs;
use std::path::Path;

pub const FNV0: u64 = 1469598103934665603;
const FNV_P: u64 = 1099511628211;

pub fn fnv(mut h: u64, b: &[u8]) -> u64 {
    for &c in b {
        h = (h ^ c as u64).wrapping_mul(FNV_P);
    }
    h
}

/// media_artwork.c mix_lower: FNV over ASCII-lowercased bytes.
fn mix_lower(mut h: u64, s: &str) -> u64 {
    for &c in s.as_bytes() {
        h = (h ^ c.to_ascii_lowercase() as u64).wrapping_mul(FNV_P);
    }
    h
}

/// media_artwork.c art_key: album artist + album, else artist + title (a single).
pub fn art_key(albumartist: &str, album: &str, artist: &str, title: &str) -> u64 {
    if !album.is_empty() {
        return mix_lower(mix_lower(mix_lower(FNV0, albumartist), "\x1f"), album);
    }
    mix_lower(mix_lower(mix_lower(mix_lower(FNV0, "\x1e"), artist), "\x1f"), title)
}

/// 24-bit bottom-up BMP from top-down pixels; `px(x, y) -> [r, g, b]`.
pub fn bmp(w: usize, h: usize, px: impl Fn(usize, usize) -> [u8; 3]) -> Vec<u8> {
    let row = (w * 3 + 3) & !3;
    let size = 54 + row * h;
    let mut o = Vec::with_capacity(size);
    o.extend_from_slice(b"BM");
    o.extend_from_slice(&(size as u32).to_le_bytes());
    o.extend_from_slice(&[0; 4]);
    o.extend_from_slice(&54u32.to_le_bytes());
    o.extend_from_slice(&40u32.to_le_bytes());
    o.extend_from_slice(&(w as i32).to_le_bytes());
    o.extend_from_slice(&(h as i32).to_le_bytes());
    o.extend_from_slice(&1u16.to_le_bytes());
    o.extend_from_slice(&24u16.to_le_bytes());
    o.extend_from_slice(&[0; 4]);
    o.extend_from_slice(&((row * h) as u32).to_le_bytes());
    o.extend_from_slice(&[0; 16]);
    for y in (0..h).rev() {
        for x in 0..w {
            let [r, g, b] = px(x, y);
            o.extend_from_slice(&[b, g, r]);
        }
        o.resize(o.len() + (row - w * 3), 0);
    }
    o
}

pub enum Cached {
    /// The handheld looked and found no picture.
    None,
    Bmp(Vec<u8>),
}

fn read_capped(p: &Path, cap: u64) -> Option<Vec<u8>> {
    let m = fs::metadata(p).ok()?;
    if !m.is_file() || m.len() > cap {
        return None;
    }
    fs::read(p).ok()
}

fn u16le(b: &[u8], i: usize) -> usize {
    b[i] as usize | (b[i + 1] as usize) << 8
}

/// `<key>-<size>.art`: "PMA1", u16 w, u16 h, u64 sig, then w*h RGB24 (w = h = 0: no art).
/// The signature (file size / mtime) is not checked: a stale cover is still the album's.
pub fn read_art(prefs: &Path, key: u64, size: usize) -> Option<Cached> {
    let b = read_capped(&prefs.join("music-art").join(format!("{key:016x}-{size}.art")), 1 << 20)?;
    if b.len() < 16 || &b[..4] != b"PMA1" {
        return None;
    }
    let (w, h) = (u16le(&b, 4), u16le(&b, 6));
    if w == 0 && h == 0 {
        return Some(Cached::None);
    }
    if w != size || h != size || b.len() < 16 + w * h * 3 {
        return None;
    }
    let px = &b[16..];
    Some(Cached::Bmp(bmp(w, h, |x, y| {
        let i = (y * w + x) * 3;
        [px[i], px[i + 1], px[i + 2]]
    })))
}

/// `video-thumbs/<fnv(path)>.vth`: "PVT1", u16 w, u16 h, then w*h u32 ARGB (little endian).
pub fn read_vth(prefs: &Path, video_abs: &str) -> Option<Vec<u8>> {
    let key = fnv(FNV0, video_abs.as_bytes());
    let b = read_capped(&prefs.join("video-thumbs").join(format!("{key:016x}.vth")), 1 << 20)?;
    if b.len() < 8 || &b[..4] != b"PVT1" {
        return None;
    }
    let (w, h) = (u16le(&b, 4), u16le(&b, 6));
    if w == 0 || h == 0 || w > 1024 || h > 1024 || b.len() < 8 + w * h * 4 {
        return None;
    }
    let px = &b[8..];
    Some(bmp(w, h, |x, y| {
        let i = (y * w + x) * 4;
        [px[i + 2], px[i + 1], px[i]]
    }))
}

/// ebook_store.c cache_path: fnv(path), then (with_stat) i64 size, i64 mtime.
fn reader_key(book_abs: &str, stat: Option<(i64, i64)>) -> u64 {
    let mut h = fnv(FNV0, book_abs.as_bytes());
    if let Some((sz, mt)) = stat {
        h = fnv(h, &sz.to_le_bytes());
        h = fnv(h, &mt.to_le_bytes());
    }
    h
}

/// The shelf's cover: `reader/<key>.cv2` ("PEC2", u16 w, u16 h, RGB24, whole, fits 204 x 306), else
/// the older `.cov` ("PECV", 160 x 240). 0 x 0 = the book has none.
pub fn read_book_cover(prefs: &Path, book_abs: &str, size: i64, mtime: i64) -> Option<Cached> {
    let key = reader_key(book_abs, Some((size, mtime)));
    let one = |ext: &str, tag: &[u8]| read_cover_file(&prefs.join("reader").join(format!("{key:016x}.{ext}")), tag);
    match one("cv2", b"PEC2") {
        Some(Cached::Bmp(b)) => Some(Cached::Bmp(b)),
        none => one("cov", b"PECV").or(none),
    }
}

fn read_cover_file(p: &Path, tag: &[u8]) -> Option<Cached> {
    let b = read_capped(p, 1 << 20)?;
    if b.len() < 8 || &b[..4] != tag {
        return None;
    }
    let (w, h) = (u16le(&b, 4), u16le(&b, 6));
    if w == 0 && h == 0 {
        return Some(Cached::None);
    }
    if w == 0 || h == 0 || w > 204 || h > 306 || b.len() < 8 + w * h * 3 {
        return None;
    }
    let px = &b[8..];
    Some(Cached::Bmp(bmp(w, h, |x, y| {
        let i = (y * w + x) * 3;
        [px[i], px[i + 1], px[i + 2]]
    })))
}

/// RFC 1321, only to find the name mpv gave a file.
fn md5(data: &[u8]) -> [u8; 16] {
    const S: [u32; 16] = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21];
    let k: Vec<u32> = (0..64).map(|i| (f64::from(i + 1).sin().abs() * 4_294_967_296.0) as u32).collect();
    let mut m = data.to_vec();
    m.push(0x80);
    while m.len() % 64 != 56 {
        m.push(0);
    }
    m.extend_from_slice(&(data.len() as u64 * 8).to_le_bytes());
    let mut h: [u32; 4] = [0x6745_2301, 0xefcd_ab89, 0x98ba_dcfe, 0x1032_5476];
    for block in m.chunks_exact(64) {
        let w: Vec<u32> = block.chunks_exact(4).map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]])).collect();
        let [mut a, mut b, mut c, mut d] = h;
        for i in 0..64 {
            let (f, g) = match i / 16 {
                0 => ((b & c) | (!b & d), i),
                1 => ((d & b) | (!d & c), (5 * i + 1) % 16),
                2 => (b ^ c ^ d, (3 * i + 5) % 16),
                _ => (c ^ (b | !d), (7 * i) % 16),
            };
            let x = a.wrapping_add(f).wrapping_add(k[i]).wrapping_add(w[g]).rotate_left(S[i / 16 * 4 + i % 4]);
            (a, d, c, b) = (d, c, b, b.wrapping_add(x));
        }
        for (x, y) in h.iter_mut().zip([a, b, c, d]) {
            *x = x.wrapping_add(y);
        }
    }
    let mut out = [0; 16];
    out.chunks_exact_mut(4).zip(h).for_each(|(o, v)| o.copy_from_slice(&v.to_le_bytes()));
    out
}

fn video_pos_file(prefs: &Path, abs: &str) -> std::path::PathBuf {
    let name: String = md5(abs.as_bytes()).iter().map(|b| format!("{b:02X}")).collect();
    prefs.join("watch_later").join(name)
}

/// A file's time (unix), 0 = no such file.
pub fn when(p: &Path) -> i64 {
    fs::metadata(p).map_or(0, |m| std::os::unix::fs::MetadataExt::mtime(&m))
}

/// When the handheld last showed it: the place, or the picture saved with it (video_thumb.c).
pub fn video_pos_when(prefs: &Path, abs: &str) -> i64 {
    let shot = prefs.join("video-thumbs").join(format!("{:016x}.vth", fnv(FNV0, abs.as_bytes())));
    when(&video_pos_file(prefs, abs)).max(when(&shot))
}

pub fn book_pos_file(prefs: &Path, abs: &str) -> std::path::PathBuf {
    prefs.join("reader").join(format!("{:016x}.pos", reader_key(abs, None)))
}

/// Where the handheld left a video: `watch_later/<MD5 of the path>` holds "start=<seconds>".
/// It is mpv's own file (gone while the video is open there): read, never written.
pub fn read_video_pos(prefs: &Path, abs: &str) -> Option<f64> {
    let b = read_capped(&video_pos_file(prefs, abs), 64 * 1024)?;
    let v: f64 = String::from_utf8_lossy(&b).lines().find_map(|l| l.strip_prefix("start=")?.trim().parse().ok())?;
    (v.is_finite() && v >= 0.0).then_some(v)
}

/// `reader/<fnv(path)>.pos` first line `v2 <chapter> <offset> <permille> <flags>` (or v1).
pub fn read_book_pos(prefs: &Path, book_abs: &str) -> Option<(i64, i64)> {
    let b = read_capped(&book_pos_file(prefs, book_abs), 64 * 1024)?;
    let line = String::from_utf8_lossy(&b);
    let f: Vec<&str> = line.lines().next()?.split_whitespace().collect();
    if f.len() < 4 || !(f[0] == "v1" || f[0] == "v2") {
        return None;
    }
    let ch: i64 = f[1].parse().ok()?;
    let pm: i64 = f[3].parse().ok()?;
    (ch >= 0 && (0..=1000).contains(&pm)).then_some((ch, pm))
}

#[derive(Serialize, Debug, PartialEq)]
pub struct Recent {
    pub cat: &'static str,
    pub ts: i64,
    pub title: String,
    pub sub: String,
    #[serde(skip)]
    pub abs: String,
    /// Permille 0..1000, -1 = unknown.
    pub prog: i64,
}

/// recents.tsv: `cat \t ts \t title \t sub \t path [\t prog]`, newest first.
pub fn parse_recents(text: &str) -> Vec<Recent> {
    text.lines()
        .take(200)
        .filter_map(|l| {
            let f: Vec<&str> = l.split('\t').collect();
            if f.len() < 5 {
                return None;
            }
            let cat = match f[0].trim() {
                "1" => "game",
                "2" => "music",
                "3" => "video",
                "4" => "book",
                "5" => "photo",
                "6" => "comic",
                _ => return None,
            };
            Some(Recent {
                cat,
                ts: f[1].trim().parse().unwrap_or(0),
                title: f[2].to_string(),
                sub: f[3].to_string(),
                abs: f[4].to_string(),
                prog: f.get(5).and_then(|v| v.trim().parse().ok()).unwrap_or(-1),
            })
        })
        .collect()
}

#[derive(Serialize, Debug, PartialEq)]
pub struct Missing {
    pub pos: i64,
    pub label: String,
}

#[derive(Serialize, Debug, PartialEq)]
pub struct Playlist {
    pub name: String,
    /// Library indices in order; -1 = not in the library, -2 = a video.
    pub items: Vec<i64>,
    pub missing: Vec<Missing>,
}

/// PLAYLISTS: `name|i,i,-1,...` per playlist, then `?pos|label` per unavailable item.
pub fn parse_playlists(body: &str) -> Vec<Playlist> {
    let mut out: Vec<Playlist> = Vec::new();
    for l in body.lines().filter(|l| !l.is_empty()) {
        if let Some(rest) = l.strip_prefix('?') {
            if let (Some(p), Some((pos, label))) = (out.last_mut(), rest.split_once('|')) {
                p.missing.push(Missing { pos: pos.parse().unwrap_or(-1), label: label.to_string() });
            }
            continue;
        }
        let Some((name, items)) = l.rsplit_once('|') else { continue };
        let items = items.split(',').filter_map(|v| v.trim().parse().ok()).collect();
        out.push(Playlist { name: name.to_string(), items, missing: Vec::new() });
    }
    out
}

/// A playlist name or argument musicd can take: one line, no tab, no `|`.
pub fn valid_pl_name(n: &str) -> bool {
    !n.trim().is_empty() && n.chars().count() <= 64 && !n.chars().any(|c| c.is_control() || c == '|')
}

pub struct Found {
    pub rel: String,
    pub size: u64,
    pub mtime: i64,
}

/// Files with one of `exts` under `dir`, `depth` folder levels deep (the
/// handheld's own video scan uses 2), hidden names skipped, at most `cap`.
/// Runs only when a browser asks for the list.
pub fn scan(dir: &Path, exts: &[&str], depth: u32, cap: usize) -> Vec<Found> {
    fn walk(base: &Path, dir: &Path, exts: &[&str], depth: u32, cap: usize, out: &mut Vec<Found>) {
        let Ok(rd) = fs::read_dir(dir) else { return };
        for de in rd.flatten() {
            if out.len() >= cap {
                return;
            }
            let Ok(name) = de.file_name().into_string() else { continue };
            if name.starts_with('.') {
                continue;
            }
            let p = de.path();
            let Ok(m) = fs::metadata(&p) else { continue };
            if m.is_dir() {
                if depth > 0 {
                    walk(base, &p, exts, depth - 1, cap, out);
                }
            } else if m.is_file() && exts.contains(&ext_of(&name).as_str()) {
                let Ok(rel) = p.strip_prefix(base) else { continue };
                let mtime = m.modified().ok().and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok()).map_or(0, |d| d.as_secs() as i64);
                out.push(Found { rel: rel.to_string_lossy().into_owned(), size: m.len(), mtime });
            }
        }
    }
    let mut out = Vec::new();
    walk(dir, dir, exts, depth, cap, &mut out);
    out
}

pub fn ext_of(name: &str) -> String {
    match name.rsplit_once('.') {
        Some((stem, e)) if !stem.is_empty() => e.to_ascii_lowercase(),
        _ => String::new(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn new_and_old_covers() {
        let d = std::env::temp_dir().join(format!("pwd-cov-{}", std::process::id()));
        std::fs::create_dir_all(d.join("reader")).unwrap();
        let put = |ext: &str, tag: &[u8], w: u16, h: u16| {
            let mut b = [tag, &w.to_le_bytes()[..], &h.to_le_bytes()[..]].concat();
            b.resize(8 + w as usize * h as usize * 3, 9);
            std::fs::write(d.join("reader").join(format!("{:016x}.{ext}", reader_key("/b", Some((5, 6))))), b).unwrap();
        };
        let got = || read_book_cover(&d, "/b", 5, 6);
        assert!(got().is_none());
        put("cov", b"PECV", 160, 240);
        assert!(matches!(got(), Some(Cached::Bmp(_))));
        put("cv2", b"PEC2", 204, 290);
        assert!(matches!(got(), Some(Cached::Bmp(b)) if b.len() > 204 * 290 * 3));
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn video_places() {
        let hex = |s: &str| md5(s.as_bytes()).iter().map(|b| format!("{b:02x}")).collect::<String>();
        assert_eq!(hex(""), "d41d8cd98f00b204e9800998ecf8427e");
        assert_eq!(hex("abc"), "900150983cd24fb0d6963f7d28e17f72");
        assert_eq!(hex("12345678901234567890123456789012345678901234567890123456789012345678901234567890"), "57edf4a22be3c955ac49da2e2107b67a");
        let d = std::env::temp_dir().join(format!("pwd-wl-{}", std::process::id()));
        std::fs::create_dir_all(d.join("watch_later")).unwrap();
        std::fs::write(d.join("watch_later/900150983CD24FB0D6963F7D28E17F72"), "# x\nstart=61.250000\n").unwrap();
        assert_eq!(read_video_pos(&d, "abc"), Some(61.25));
        assert_eq!(read_video_pos(&d, "abd"), None);
        std::fs::remove_dir_all(&d).unwrap();
    }

    #[test]
    fn keys_match_the_c_side() {
        // The C side's basis is 1469598103934665603 (one digit short of the
        // textbook FNV offset): it must match, not the reference value.
        assert_eq!(fnv(FNV0, b""), 1469598103934665603);
        assert_eq!(fnv(FNV0, b"a"), (1469598103934665603u64 ^ 0x61).wrapping_mul(1099511628211));
        // Case-insensitive like mix_lower; album vs single keys differ.
        assert_eq!(art_key("AA", "Album", "", ""), art_key("aa", "ALBUM", "x", "y"));
        assert_ne!(art_key("", "", "A", "T"), art_key("A", "T", "", ""));
    }

    #[test]
    fn bmp_layout() {
        let b = bmp(2, 2, |x, y| [x as u8, y as u8, 9]);
        assert_eq!(&b[..2], b"BM");
        assert_eq!(b.len(), 54 + 8 * 2); // rows padded to 4 bytes
        // Bottom row first, BGR order: pixel (0,1) = r0 g1 b9.
        assert_eq!(&b[54..57], &[9, 1, 0]);
    }

    #[test]
    fn recents_parse() {
        let r = parse_recents("3\t100\tSintel\tmovies\t/mnt/SD1/videos/Sintel.mkv\t420\n1\t90\tGame\tgba\t/x.gba\nbad\n9\t1\ta\tb\tc\n");
        assert_eq!(r.len(), 2);
        assert_eq!((r[0].cat, r[0].prog, r[0].title.as_str()), ("video", 420, "Sintel"));
        assert_eq!((r[1].cat, r[1].prog), ("game", -1));
    }

    #[test]
    fn playlists_parse() {
        let p = parse_playlists("road trip|3,1,-1,-2\n?2|Gone Song\nempty|\nwith|bar|5\n");
        assert_eq!(p.len(), 3);
        assert_eq!(p[0].items, vec![3, 1, -1, -2]);
        assert_eq!(p[0].missing, vec![Missing { pos: 2, label: "Gone Song".into() }]);
        assert!(p[1].items.is_empty());
        assert_eq!((p[2].name.as_str(), p[2].items.clone()), ("with|bar", vec![5]));
        assert!(valid_pl_name("road trip") && !valid_pl_name("a\tb") && !valid_pl_name("a|b") && !valid_pl_name(" "));
    }

    #[test]
    fn ext() {
        assert_eq!(ext_of("A.MKV"), "mkv");
        assert_eq!(ext_of(".hidden"), "");
        assert_eq!(ext_of("noext"), "");
    }
}
