// SPDX-License-Identifier: AGPL-3.0-only
//! What a game file is, whatever it is called (docs/ux/scraper.md §13): the CRC32
//! of the game itself (inside a .zip, and without a copier / emulator header) and
//! the serial of a PlayStation disc behind a .cue, .ccd, .m3u or .pbp.

use std::fs::File;
use std::io::{self, Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};

/// Files up to this size are read once for their CRC32.
pub const HASH_MAX: u64 = 64 * 1024 * 1024;

fn ext_of(name: &str) -> String {
    name.rsplit_once('.').map(|(_, e)| e.to_ascii_lowercase()).unwrap_or_default()
}

/// Bytes in front of the game that the database's headerless entries leave out.
fn header_len(head: &[u8], ext: &str, size: u64) -> u64 {
    if head.starts_with(b"NES\x1a") || head.starts_with(b"FDS\x1a") {
        16
    } else if head.starts_with(b"LYNX") {
        64
    } else if head.get(1..10) == Some(b"ATARI7800".as_slice()) {
        128
    } else if matches!(ext, "smc" | "sfc" | "swc" | "fig") && size > 512 && size % 1024 == 512 {
        512
    } else {
        0
    }
}

/// CRC32 of the whole stream and, when it has a header, of what follows it.
fn stream_crcs<R: Read>(r: R, ext: &str, size: u64) -> io::Result<(u32, Option<u32>)> {
    let mut r = r.take(HASH_MAX);
    let mut head = Vec::new();
    r.by_ref().take(512).read_to_end(&mut head)?;
    let skip = header_len(&head, ext, size) as usize;
    let (mut all, mut body) = (flate2::Crc::new(), flate2::Crc::new());
    all.update(&head);
    body.update(head.get(skip..).unwrap_or(&[]));
    let mut buf = vec![0u8; 64 * 1024];
    loop {
        let n = r.read(&mut buf)?;
        if n == 0 {
            break;
        }
        all.update(&buf[..n]);
        if skip > 0 {
            body.update(&buf[..n]);
        }
    }
    Ok((all.sum(), (skip > 0).then(|| body.sum())))
}

struct ZipEntry {
    ext: String,
    method: u16,
    crc: u32,
    csize: u64,
    size: u64,
    at: u64,
}

fn u16_at(b: &[u8], i: usize) -> Option<u16> {
    Some(u16::from_le_bytes(b.get(i..i + 2)?.try_into().ok()?))
}

fn u32_at(b: &[u8], i: usize) -> Option<u32> {
    Some(u32::from_le_bytes(b.get(i..i + 4)?.try_into().ok()?))
}

/// The game inside a .zip: the largest file `accepts` knows, from the central directory.
fn zip_game(f: &mut File, accepts: &dyn Fn(&str) -> bool) -> Option<ZipEntry> {
    let len = f.seek(SeekFrom::End(0)).ok()?;
    let tail = len.min(65_557);
    f.seek(SeekFrom::Start(len - tail)).ok()?;
    let mut b = Vec::new();
    f.take(tail).read_to_end(&mut b).ok()?;
    let e = (0..b.len().saturating_sub(21)).rev().find(|&i| b[i..].starts_with(b"PK\x05\x06"))?;
    let (dir_len, dir_at) = (u32_at(&b, e + 12)? as u64, u32_at(&b, e + 16)? as u64);
    if dir_len > 4 * 1024 * 1024 {
        return None;
    }
    f.seek(SeekFrom::Start(dir_at)).ok()?;
    let mut d = Vec::new();
    f.take(dir_len).read_to_end(&mut d).ok()?;
    let (mut p, mut best) = (0usize, None::<ZipEntry>);
    while d.get(p..p + 4) == Some(b"PK\x01\x02".as_slice()) {
        let nlen = u16_at(&d, p + 28)? as usize;
        let name = String::from_utf8_lossy(d.get(p + 46..p + 46 + nlen)?).into_owned();
        let z = ZipEntry {
            ext: ext_of(&name),
            method: u16_at(&d, p + 10)?,
            crc: u32_at(&d, p + 16)?,
            csize: u32_at(&d, p + 20)? as u64,
            size: u32_at(&d, p + 24)? as u64,
            at: u32_at(&d, p + 42)? as u64,
        };
        if z.ext != "zip" && accepts(&z.ext) && best.as_ref().map(|o| z.size > o.size).unwrap_or(true) {
            best = Some(z);
        }
        p += 46 + nlen + u16_at(&d, p + 30)? as usize + u16_at(&d, p + 32)? as usize;
    }
    best
}

fn zip_body_crc(f: &mut File, z: &ZipEntry) -> Option<u32> {
    if z.size > HASH_MAX {
        return None;
    }
    let mut h = [0u8; 30];
    f.seek(SeekFrom::Start(z.at)).ok()?;
    f.read_exact(&mut h).ok()?;
    if !h.starts_with(b"PK\x03\x04") {
        return None;
    }
    f.seek(SeekFrom::Start(z.at + 30 + u16_at(&h, 26)? as u64 + u16_at(&h, 28)? as u64)).ok()?;
    let raw = f.take(z.csize);
    match z.method {
        0 => stream_crcs(raw, &z.ext, z.size).ok()?.1,
        8 => stream_crcs(flate2::read::DeflateDecoder::new(raw), &z.ext, z.size).ok()?.1,
        _ => None,
    }
}

/// Asks `look` for the CRC32 of the game in `p`: as stored, then without its
/// header. A zip is only unpacked (in memory, streamed) for the second question.
pub fn by_crc<T>(p: &Path, accepts: &dyn Fn(&str) -> bool, look: impl Fn(u32) -> Option<T>) -> Option<T> {
    let mut f = File::open(p).ok()?;
    let ext = ext_of(&p.to_string_lossy());
    if ext == "zip" {
        let z = zip_game(&mut f, accepts)?;
        if let Some(t) = look(z.crc) {
            return Some(t);
        }
        if !matches!(z.ext.as_str(), "nes" | "fds" | "lnx" | "a78" | "smc" | "sfc" | "swc" | "fig") {
            return None;
        }
        return look(zip_body_crc(&mut f, &z)?);
    }
    let size = f.metadata().ok()?.len();
    if size == 0 || size > HASH_MAX {
        return None;
    }
    let (all, body) = stream_crcs(f, &ext, size).ok()?;
    look(all).or_else(|| look(body?))
}

/// "SLUS_005.94", "SLUS-00594", "SCUS-94163-0" -> "SLUS00594" / "SCUS94163".
pub fn serial_key(s: &str) -> String {
    let k: String = s.chars().filter(|c| c.is_ascii_alphanumeric()).map(|c| c.to_ascii_uppercase()).collect();
    k.chars().take(9).collect()
}

fn is_serial(k: &str) -> bool {
    k.len() == 9 && k.bytes().take(4).all(|c| c.is_ascii_uppercase()) && k.bytes().skip(4).all(|c| c.is_ascii_digit())
}

fn read_at(p: &Path, at: u64, n: u64) -> Option<Vec<u8>> {
    let mut f = File::open(p).ok()?;
    f.seek(SeekFrom::Start(at)).ok()?;
    let mut b = Vec::new();
    f.take(n).read_to_end(&mut b).ok()?;
    Some(b)
}

/// The first file a .cue / .m3u / .ccd points at.
fn first_track(p: &Path, ext: &str) -> Option<PathBuf> {
    if ext == "ccd" {
        return Some(p.with_extension("img"));
    }
    let text = String::from_utf8_lossy(&read_at(p, 0, 64 * 1024)?).into_owned();
    let mut lines = text.lines().map(|l| l.trim_start_matches('\u{feff}').trim());
    let name = if ext == "cue" {
        lines.find_map(|l| l.strip_prefix("FILE ").and_then(|r| r.split('"').nth(1)))?.to_string()
    } else {
        lines.find(|l| !l.is_empty() && !l.starts_with('#'))?.to_string()
    };
    Some(p.parent()?.join(name.replace('\\', "/")))
}

/// Serial of a PlayStation game: the `BOOT = cdrom:\SLUS_005.94;1` line of SYSTEM.CNF
/// in the first 512 KB of a raw image, or DISC_ID in a .pbp. A .chd is compressed: none.
pub fn disc_serial(p: &Path) -> Option<String> {
    let mut p = p.to_path_buf();
    for _ in 0..3 {
        let ext = ext_of(&p.to_string_lossy());
        match ext.as_str() {
            "cue" | "m3u" | "ccd" => p = first_track(&p, &ext)?,
            "pbp" => {
                let h = read_at(&p, 0, 16)?;
                if !h.starts_with(b"\0PBP") {
                    return None;
                }
                let (a, b) = (u32_at(&h, 8)? as u64, u32_at(&h, 12)? as u64);
                let sfo = read_at(&p, a, b.saturating_sub(a).min(16 * 1024))?;
                return sfo.windows(9).filter_map(|w| std::str::from_utf8(w).ok()).find(|w| is_serial(w)).map(str::to_string);
            }
            "bin" | "iso" | "img" => {
                let b = read_at(&p, 0, 512 * 1024)?;
                let at = b.windows(6).position(|w| w.eq_ignore_ascii_case(b"cdrom:"))?;
                let s: String = b[at + 6..(at + 40).min(b.len())]
                    .iter()
                    .skip_while(|c| matches!(**c, b'\\' | b'/'))
                    .take_while(|c| !matches!(**c, b';' | b'\r' | b'\n' | b' '))
                    .map(|c| *c as char)
                    .collect();
                return Some(serial_key(&s)).filter(|k| is_serial(k));
            }
            _ => return None,
        }
    }
    None
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::io::Write;

    fn crc(b: &[u8]) -> u32 {
        let mut c = flate2::Crc::new();
        c.update(b);
        c.sum()
    }

    fn zip(files: &[(&str, &[u8])]) -> Vec<u8> {
        let (mut out, mut dir) = (Vec::new(), Vec::new());
        for (name, data) in files {
            let mut e = flate2::write::DeflateEncoder::new(Vec::new(), flate2::Compression::fast());
            e.write_all(data).unwrap();
            let c = e.finish().unwrap();
            let at = out.len() as u32;
            let mut common = vec![20, 0, 0, 0, 8, 0, 0, 0, 0, 0];
            common.extend_from_slice(&crc(data).to_le_bytes());
            common.extend_from_slice(&(c.len() as u32).to_le_bytes());
            common.extend_from_slice(&(data.len() as u32).to_le_bytes());
            common.extend_from_slice(&(name.len() as u16).to_le_bytes());
            common.extend_from_slice(&[0, 0]);
            out.extend_from_slice(b"PK\x03\x04");
            out.extend_from_slice(&common);
            out.extend_from_slice(name.as_bytes());
            out.extend_from_slice(&c);
            dir.extend_from_slice(b"PK\x01\x02\x14\x00");
            dir.extend_from_slice(&common);
            dir.extend_from_slice(&[0; 10]);
            dir.extend_from_slice(&at.to_le_bytes());
            dir.extend_from_slice(name.as_bytes());
        }
        let at = out.len() as u32;
        out.extend_from_slice(&dir);
        out.extend_from_slice(b"PK\x05\x06\0\0\0\0");
        out.extend_from_slice(&(files.len() as u16).to_le_bytes());
        out.extend_from_slice(&(files.len() as u16).to_le_bytes());
        out.extend_from_slice(&(dir.len() as u32).to_le_bytes());
        out.extend_from_slice(&at.to_le_bytes());
        out.extend_from_slice(&[0, 0]);
        out
    }

    #[test]
    fn games_in_zips_and_headers() {
        let dir = std::env::temp_dir().join(format!("pocket-scraper-id-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let game: Vec<u8> = (0..40_960u32).map(|i| (i * 7) as u8).collect();
        let mut nes = b"NES\x1a\x02\x01\0\0\0\0\0\0\0\0\0\0".to_vec();
        nes.extend_from_slice(&game);
        let ok = |e: &str| matches!(e, "nes" | "gba" | "zip");
        let is = |want: u32| move |c: u32| (c == want).then_some(());
        let z = dir.join("odd.zip");
        std::fs::write(&z, zip(&[("readme.txt", &[b'x'; 90_000]), ("g.nes", &nes)])).unwrap();
        assert!(by_crc(&z, &ok, is(crc(&nes))).is_some(), "as stored");
        assert!(by_crc(&z, &ok, is(crc(&game))).is_some(), "without its header");
        assert!(by_crc(&z, &ok, is(1)).is_none());
        let p = dir.join("g.nes");
        std::fs::write(&p, &nes).unwrap();
        assert!(by_crc(&p, &ok, is(crc(&game))).is_some() && by_crc(&p, &ok, is(crc(&nes))).is_some());
        std::fs::write(&z, b"PK not a zip").unwrap();
        assert!(by_crc(&z, &ok, |_| Some(())).is_none());
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn serials_behind_sheets() {
        let dir = std::env::temp_dir().join(format!("pocket-scraper-sn-{}", std::process::id()));
        std::fs::create_dir_all(dir.join("g")).unwrap();
        std::fs::write(dir.join("g/t 1.bin"), b"....BOOT = cdrom:\\SLUS_005.94;1\r\n").unwrap();
        std::fs::write(dir.join("g/d.cue"), "FILE \"t 1.bin\" BINARY\r\n  TRACK 01 MODE2/2352\r\n").unwrap();
        std::fs::write(dir.join("a.m3u"), "#EXTM3U\ng/d.cue\n").unwrap();
        assert_eq!(disc_serial(&dir.join("a.m3u")).as_deref(), Some("SLUS00594"));
        std::fs::write(dir.join("loop.m3u"), "loop.m3u\n").unwrap();
        assert_eq!(disc_serial(&dir.join("loop.m3u")), None);
        let mut pbp = b"\0PBP\0\0\x01\0".to_vec();
        pbp.extend_from_slice(&40u32.to_le_bytes());
        pbp.extend_from_slice(&80u32.to_le_bytes());
        pbp.resize(40, 0);
        pbp.extend_from_slice(b"\0PSF DISC_ID\0\0SCES01237\0");
        pbp.resize(80, 0);
        std::fs::write(dir.join("e.pbp"), pbp).unwrap();
        assert_eq!(disc_serial(&dir.join("e.pbp")).as_deref(), Some("SCES01237"));
        let _ = std::fs::remove_dir_all(dir);
    }
}
