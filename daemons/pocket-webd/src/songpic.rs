// SPDX-License-Identifier: AGPL-3.0-only
//! The picture inside a song, as it is in the file (JPEG or PNG, never decoded here): for albums the handheld has not
//! shown yet, so its cover cache has nothing. Same formats and the same choice as `mtag_picture()` (music_tags.c):
//! ID3v2 (mp3), FLAC, Ogg Vorbis and Opus; the front cover, else the first picture.
//! The files are untrusted: every length is checked against what is there, and no more than `HEAD_MAX` is read.

use std::fs::File;
use std::io::Read;
use std::path::Path;

/// Largest picture handed out (the handheld has the same limit).
const PIC_MAX: usize = 8 << 20;
/// Tags sit at the start of a file; more of it is never read. Base64 in Ogg needs a third more.
const HEAD_MAX: usize = 12 << 20;

/// The bytes and their content type.
pub fn read(p: &Path) -> Option<(Vec<u8>, &'static str)> {
    let mut f = File::open(p).ok()?;
    if !f.metadata().ok()?.is_file() {
        return None;
    }
    let mut b = Vec::new();
    f.by_ref().take(10).read_to_end(&mut b).ok()?;
    let want = match b.get(..4)? {
        [b'I', b'D', b'3', _] if b.len() == 10 => 10 + synchsafe(&b[6..10])? + 4,
        b"fLaC" | b"OggS" => HEAD_MAX,
        _ => return None,
    };
    let more = want.min(HEAD_MAX).saturating_sub(b.len()) as u64;
    if b.starts_with(b"OggS") {
        ogg_head(&mut f, &mut b)?;
    } else if b.starts_with(b"fLaC") {
        return typed(flac(&mut f)?);
    } else {
        f.take(more).read_to_end(&mut b).ok()?;
        return typed(id3(&b)?);
    }
    typed(comment(&b)?)
}

fn typed(pic: Vec<u8>) -> Option<(Vec<u8>, &'static str)> {
    if pic.len() > PIC_MAX {
        None
    } else if pic.starts_with(&[0xff, 0xd8, 0xff]) {
        Some((pic, "image/jpeg"))
    } else if pic.starts_with(b"\x89PNG\r\n\x1a\n") {
        Some((pic, "image/png"))
    } else {
        None
    }
}

fn be(b: &[u8]) -> usize {
    b.iter().fold(0, |n, &c| n << 8 | c as usize)
}

fn synchsafe(b: &[u8]) -> Option<usize> {
    b.iter().try_fold(0usize, |n, &c| (c < 0x80).then_some(n << 7 | c as usize))
}

/// ID3 writes ff 00 for ff.
fn resync(b: &[u8]) -> Vec<u8> {
    let mut o = Vec::with_capacity(b.len());
    let mut i = 0;
    while i < b.len() {
        o.push(b[i]);
        i += if b[i] == 0xff && b.get(i + 1) == Some(&0) { 2 } else { 1 };
    }
    o
}

/// Keeps the front cover (type 3), else the first one; true = no better one can come.
fn take(best: &mut Option<Vec<u8>>, kind: usize, pic: &[u8]) -> bool {
    if kind == 3 || best.is_none() {
        *best = Some(pic.to_vec());
    }
    kind == 3
}

fn id3(b: &[u8]) -> Option<Vec<u8>> {
    let (ver, flags) = (*b.get(3)?, *b.get(5)?);
    if !(2..=4).contains(&ver) {
        return None;
    }
    let end = (10 + synchsafe(b.get(6..10)?)?).min(b.len());
    let whole;
    let mut t = b.get(10..end)?;
    if flags & 0x80 != 0 && ver < 4 {
        whole = resync(t);
        t = &whole;
    }
    if flags & 0x40 != 0 && ver > 2 {
        let n = t.get(..4)?;
        let skip = if ver == 4 { synchsafe(n)? } else { be(n) + 4 };
        t = t.get(skip..)?;
    }
    let head = if ver == 2 { 6 } else { 10 };
    let mut best = None;
    while t.len() > head && t[0] != 0 {
        let size = match ver {
            2 => be(&t[3..6]),
            3 => be(&t[4..8]),
            _ => synchsafe(&t[4..8]).unwrap_or_else(|| be(&t[4..8])), // some programs write plain sizes
        };
        let Some(body) = head.checked_add(size).and_then(|e| t.get(head..e)) else { break };
        let apic = if ver == 2 { &t[..3] == b"PIC" } else { &t[..4] == b"APIC" };
        // Compressed or encrypted: not for us.
        let packed = (ver == 3 && t[9] & 0xc0 != 0) || (ver == 4 && t[9] & 0x0c != 0);
        if apic && !packed {
            let mut body = body;
            if ver == 4 && t[9] & 0x01 != 0 {
                body = body.get(4..).unwrap_or(&[]); // a length in front
            }
            let plain;
            if ver == 4 && (t[9] & 0x02 != 0 || flags & 0x80 != 0) {
                plain = resync(body);
                body = &plain;
            }
            if let Some((kind, pic)) = apic_body(body, ver == 2) {
                if take(&mut best, kind, pic) {
                    break;
                }
            }
        }
        t = &t[head + size..];
    }
    best
}

/// Encoding, mime type (v2.2: three letters), picture type, description, picture.
fn apic_body(b: &[u8], v22: bool) -> Option<(usize, &[u8])> {
    let wide = matches!(*b.first()?, 1 | 2);
    let at = if v22 { 4 } else { 1 + b.get(1..)?.iter().position(|&c| c == 0)? + 1 };
    let kind = *b.get(at)? as usize;
    let d = b.get(at + 1..)?;
    let skip = if wide { d.chunks_exact(2).position(|c| c == [0, 0])? * 2 + 2 } else { d.iter().position(|&c| c == 0)? + 1 };
    Some((kind, d.get(skip..)?))
}

/// A FLAC PICTURE block: type, mime, description, four numbers, picture.
fn flac_pic(b: &[u8]) -> Option<(usize, &[u8])> {
    let word = |i: usize| b.get(i..i.checked_add(4)?).map(be);
    let kind = word(0)?;
    let mut at = 8usize.checked_add(word(4)?)?;
    at = at.checked_add(4)?.checked_add(word(at)?)?.checked_add(16)?;
    let n = word(at)?;
    Some((kind, b.get(at + 4..(at + 4).checked_add(n)?)?))
}

fn flac(f: &mut File) -> Option<Vec<u8>> {
    use std::io::{Seek, SeekFrom};
    let (mut at, mut best, mut comments) = (4u64, None, None);
    for _ in 0..64 {
        let mut h = [0u8; 4];
        f.seek(SeekFrom::Start(at)).ok()?;
        if f.read_exact(&mut h).is_err() {
            break;
        }
        let (kind, n) = (h[0] & 0x7f, be(&h[1..]));
        if (kind == 6 || (kind == 4 && best.is_none())) && n <= HEAD_MAX {
            let mut b = Vec::new();
            f.by_ref().take(n as u64).read_to_end(&mut b).ok()?;
            if kind == 4 {
                comments = comment(&b);
            } else if let Some((k, pic)) = flac_pic(&b) {
                if take(&mut best, k, pic) {
                    break;
                }
            }
        }
        if h[0] & 0x80 != 0 {
            break;
        }
        at += 4 + n as u64;
    }
    best.or(comments)
}

/// The second packet of an Ogg file (its comments), without its marker, into `b` (which has the file's first ten bytes).
fn ogg_head(f: &mut File, b: &mut Vec<u8>) -> Option<()> {
    let mut page = [0u8; 27];
    page[..10].copy_from_slice(b.get(..10)?);
    f.read_exact(&mut page[10..]).ok()?;
    let (mut packet, mut out, mut first) = (0, Vec::new(), true);
    loop {
        if !first {
            f.read_exact(&mut page).ok()?;
        }
        first = false;
        if &page[..4] != b"OggS" {
            return None;
        }
        let mut laces = vec![0u8; page[26] as usize];
        f.read_exact(&mut laces).ok()?;
        for &l in &laces {
            let mut part = [0u8; 255];
            f.read_exact(&mut part[..l as usize]).ok()?;
            if packet == 1 {
                out.extend_from_slice(&part[..l as usize]);
                if out.len() > HEAD_MAX {
                    return None;
                }
            }
            if l < 255 {
                packet += 1;
                if packet == 2 {
                    let skip = if out.starts_with(b"\x03vorbis") { 7 } else if out.starts_with(b"OpusTags") { 8 } else { return None };
                    *b = out.split_off(skip);
                    return Some(());
                }
            }
        }
    }
}

/// METADATA_BLOCK_PICTURE in Vorbis comments.
fn comment(b: &[u8]) -> Option<Vec<u8>> {
    const KEY: &[u8] = b"METADATA_BLOCK_PICTURE=";
    let le = |i: usize| b.get(i..i.checked_add(4)?).map(|x| u32::from_le_bytes([x[0], x[1], x[2], x[3]]) as usize);
    let mut at = 4usize.checked_add(le(0)?)?;
    let n = le(at)?;
    at += 4;
    let mut best = None;
    for _ in 0..n {
        let Some(v) = le(at).and_then(|l| b.get(at + 4..(at + 4).checked_add(l)?)) else { break };
        at += 4 + v.len();
        if v.len() > KEY.len() && v[..KEY.len()].eq_ignore_ascii_case(KEY) {
            let raw = base64(&v[KEY.len()..]);
            if let Some((k, pic)) = flac_pic(&raw) {
                if take(&mut best, k, pic) {
                    break;
                }
            }
        }
    }
    best
}

fn base64(s: &[u8]) -> Vec<u8> {
    let mut o = Vec::with_capacity(s.len() / 4 * 3);
    let (mut acc, mut bits) = (0u32, 0);
    for &c in s {
        let v = match c {
            b'A'..=b'Z' => c - b'A',
            b'a'..=b'z' => c - b'a' + 26,
            b'0'..=b'9' => c - b'0' + 52,
            b'+' => 62,
            b'/' => 63,
            b'=' => break,
            _ => continue,
        };
        acc = (acc << 6 | v as u32) & 0xff_ffff;
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            o.push((acc >> bits) as u8);
        }
    }
    o
}

#[cfg(test)]
mod tests {
    use super::*;

    const JPG: &[u8] = b"\xff\xd8\xff\xe0front\xff\x00end";
    const PNG: &[u8] = b"\x89PNG\r\n\x1a\nback";

    fn ss(n: usize) -> [u8; 4] {
        [(n >> 21 & 127) as u8, (n >> 14 & 127) as u8, (n >> 7 & 127) as u8, (n & 127) as u8]
    }

    fn file(name: &str, b: &[u8]) -> Option<(Vec<u8>, &'static str)> {
        let p = std::env::temp_dir().join(format!("pocket-songpic-{}-{name}", std::process::id()));
        std::fs::write(&p, b).unwrap();
        let r = read(&p);
        let _ = std::fs::remove_file(&p);
        r
    }

    fn apic(ver: u8, kind: u8, pic: &[u8]) -> Vec<u8> {
        let mut b = vec![0];
        b.extend(if ver == 2 { &b"JPG"[..] } else { &b"image/jpeg\0"[..] });
        b.extend([kind, b'x', 0]);
        b.extend(pic);
        let mut f = Vec::new();
        match ver {
            2 => { f.extend(b"PIC"); f.extend(&(b.len() as u32).to_be_bytes()[1..]); }
            3 => { f.extend(b"APIC"); f.extend((b.len() as u32).to_be_bytes()); f.extend([0, 0]); }
            _ => { f.extend(b"APIC"); f.extend(ss(b.len())); f.extend([0, 0]); }
        }
        f.extend(b);
        f
    }

    fn tag(ver: u8, frames: &[u8]) -> Vec<u8> {
        let mut t = b"ID3".to_vec();
        t.extend([ver, 0, 0]);
        t.extend(ss(frames.len() + 20));
        t.extend(frames);
        t.extend([0; 20]);
        t
    }

    fn block(kind: u32, pic: &[u8]) -> Vec<u8> {
        let mut b = kind.to_be_bytes().to_vec();
        b.extend(9u32.to_be_bytes());
        b.extend(b"image/png");
        b.extend([0; 20]);
        b.extend((pic.len() as u32).to_be_bytes());
        b.extend(pic);
        b
    }

    fn b64(b: &[u8]) -> Vec<u8> {
        const A: &[u8] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        let mut o = Vec::new();
        for c in b.chunks(3) {
            let n = (c[0] as usize) << 16 | (*c.get(1).unwrap_or(&0) as usize) << 8 | *c.get(2).unwrap_or(&0) as usize;
            for i in 0..4 {
                o.push(if i > c.len() { b'=' } else { A[n >> (18 - 6 * i) & 63] });
            }
        }
        o
    }

    fn comments(pic: &[u8]) -> Vec<u8> {
        let v = [&b"metadata_block_picture="[..], &b64(pic)].concat();
        let mut c = 1u32.to_le_bytes().to_vec();
        c.push(b'v');
        c.extend(2u32.to_le_bytes());
        c.extend(5u32.to_le_bytes());
        c.extend(b"ARTIS");
        c.extend((v.len() as u32).to_le_bytes());
        c.extend(v);
        c
    }

    #[test]
    fn id3_front_cover_wins() {
        for ver in 2..=4 {
            let t = tag(ver, &[apic(ver, 4, PNG), apic(ver, 3, JPG)].concat());
            assert_eq!(file(&format!("v{ver}"), &t), Some((JPG.to_vec(), "image/jpeg")), "2.{ver}");
            assert_eq!(file(&format!("o{ver}"), &tag(ver, &apic(ver, 4, PNG))), Some((PNG.to_vec(), "image/png")));
        }
    }

    #[test]
    fn flac_and_ogg() {
        let (front, back) = (block(3, JPG), block(4, PNG));
        let mut f = b"fLaC\x00\x00\x00\x22".to_vec();
        f.extend([0; 34]);
        for (last, b) in [(0u8, &back), (0x80, &front)] {
            f.push(6 | last);
            f.extend(&(b.len() as u32).to_be_bytes()[1..]);
            f.extend(b);
        }
        assert_eq!(file("flac", &f).unwrap().0, JPG);
        let long = [JPG, &[7u8; 70000][..]].concat(); // over a page
        let packet = [&b"OpusTags"[..], &comments(&block(3, &long))].concat();
        let mut laces = vec![255u8; packet.len() / 255];
        laces.push((packet.len() % 255) as u8);
        let mut o = Vec::new();
        let mut page = |l: &[u8], data: &[u8]| {
            o.extend(b"OggS");
            o.extend([0; 22]);
            o.push(l.len() as u8);
            o.extend(l);
            o.extend(data);
        };
        page(&[19], &[1; 19]);
        let mut at = 0;
        for l in laces.chunks(255) {
            let n: usize = l.iter().map(|&x| x as usize).sum();
            page(l, &packet[at..at + n]);
            at += n;
        }
        assert_eq!(file("ogg", &o).unwrap().0, long);
    }

    #[test]
    fn broken_files_are_only_none() {
        let t = tag(3, &apic(3, 3, JPG));
        let f = [b"fLaC\x86\x00\x01\x00".to_vec(), block(3, JPG)].concat();
        let o = [&b"OggS"[..], &[0; 22], &[1, 9], &[0; 9], b"OggS", &[255; 60]].concat();
        for (k, b) in [t, f, o].iter().enumerate() {
            for n in 0..b.len() {
                let _ = file(&format!("cut{k}"), &b[..n]);
                let mut x = b.clone();
                x[n] = 0xff;
                let _ = file(&format!("bad{k}"), &x);
            }
        }
        assert!(file("none", b"RIFFxxxxWAVE").is_none());
        assert!(file("text", &tag(3, &apic(3, 3, b"<svg onload=x>"))).is_none(), "only real pictures");
    }
}
