// SPDX-License-Identifier: AGPL-3.0-only
//! The art list of one libretro system: every thumbnail name with a bit mask of
//! the kinds that exist for it (results::K_*). Loaded from a small on-card cache
//! or built by crate::source from an index file, an Apache autoindex listing or
//! the GitHub tree API.
//!
//! Index / cache file format (also what scripts/build-art-index.sh publishes):
//!   # pocket-art-index 1
//!   # key value            (repo, source, etag, generated, ...)
//!   <mask digit 1-7> <TAB> <name without .png>
//! sorted by name. Lines starting with '#' are comments.

use std::collections::HashMap;
use std::fs;
use std::io::{self, BufRead, BufReader, Read, Write};
use std::path::Path;
use std::sync::OnceLock;
use std::time::{Duration, SystemTime};

use crate::names::{split_tags, title_key, words};

/// Bounds for a listing (FBNeo is the largest set, ~20k names).
pub const MAX_NAMES: usize = 60_000;
pub const MAX_NAME_BYTES: usize = 6 * 1024 * 1024;
/// On-card cache lifetime.
pub const CACHE_TTL: Duration = Duration::from_secs(14 * 24 * 3600);

pub struct Index {
    names: Vec<String>, // sorted
    masks: Vec<u8>,
    keys: HashMap<String, Vec<u32>>, // title key -> positions
    words: OnceLock<HashMap<String, Vec<u32>>>,
    /// Header values from the cache (source, etag, ...).
    pub meta: Vec<(String, String)>,
}

impl Index {
    pub fn from_entries(it: impl Iterator<Item = (String, u8)>) -> Index {
        let mut v: Vec<(String, u8)> = it.take(MAX_NAMES * 3).collect();
        v.sort_unstable_by(|a, b| a.0.cmp(&b.0));
        let mut names: Vec<String> = Vec::with_capacity(v.len());
        let mut masks: Vec<u8> = Vec::with_capacity(v.len());
        for (n, m) in v {
            if names.last() == Some(&n) {
                *masks.last_mut().unwrap() |= m;
            } else if names.len() < MAX_NAMES {
                names.push(n);
                masks.push(m);
            }
        }
        let mut keys: HashMap<String, Vec<u32>> = HashMap::new();
        for (i, n) in names.iter().enumerate() {
            keys.entry(title_key(&split_tags(n).0)).or_default().push(i as u32);
        }
        Index { names, masks, keys, words: OnceLock::new(), meta: Vec::new() }
    }

    pub fn len(&self) -> usize {
        self.names.len()
    }

    pub fn name(&self, i: u32) -> &str {
        &self.names[i as usize]
    }

    pub fn mask_of(&self, name: &str) -> u8 {
        self.names.binary_search_by(|n| n.as_str().cmp(name)).map(|i| self.masks[i]).unwrap_or(0)
    }

    pub fn meta(&self, k: &str) -> &str {
        self.meta.iter().find(|(a, _)| a == k).map(|(_, v)| v.as_str()).unwrap_or("")
    }

    /// Exact name having any kind in `kinds`.
    pub fn exact(&self, name: &str, kinds: u8) -> Option<&str> {
        let i = self.names.binary_search_by(|n| n.as_str().cmp(name)).ok()?;
        (self.masks[i] & kinds != 0).then(|| self.names[i].as_str())
    }

    pub fn exact_ci(&self, name: &str, kinds: u8) -> Option<&str> {
        self.by_title_key(&title_key(&split_tags(name).0), kinds).into_iter().find(|n| n.eq_ignore_ascii_case(name))
    }

    pub fn by_title_key(&self, key: &str, kinds: u8) -> Vec<&str> {
        self.keys
            .get(key)
            .map(|v| v.iter().filter(|&&i| self.masks[i as usize] & kinds != 0).map(|&i| self.names[i as usize].as_str()).collect())
            .unwrap_or_default()
    }

    /// Word -> positions (built on first use: only similar-name matching and search need it).
    pub fn words(&self) -> &HashMap<String, Vec<u32>> {
        self.words.get_or_init(|| {
            let mut m: HashMap<String, Vec<u32>> = HashMap::new();
            for (i, n) in self.names.iter().enumerate() {
                let mut ws = words(&split_tags(n).0);
                ws.sort();
                ws.dedup();
                for w in ws {
                    m.entry(w).or_default().push(i as u32);
                }
            }
            m
        })
    }

    /// All positions whose title key starts with `prefix` (similar-name candidates).
    pub fn keys_with_prefix(&self, prefix: &str, max_len_diff: usize, len: usize, cap: usize) -> Vec<(String, u32)> {
        let mut out = Vec::new();
        for (k, v) in &self.keys {
            if k.starts_with(prefix) && k.len().abs_diff(len) <= max_len_diff {
                for &i in v {
                    out.push((k.clone(), i));
                    if out.len() >= cap {
                        return out;
                    }
                }
            }
        }
        out
    }

    pub fn has_kinds(&self, i: u32, kinds: u8) -> bool {
        self.masks[i as usize] & kinds != 0
    }

    /// Reads an index / cache file (plain or gzip). `max_age`: None = any age.
    pub fn load_file(path: &Path, max_age: Option<Duration>) -> Option<Index> {
        let meta = fs::metadata(path).ok()?;
        if let Some(ttl) = max_age {
            let age = SystemTime::now().duration_since(meta.modified().ok()?).unwrap_or(Duration::ZERO);
            if age > ttl {
                return None;
            }
        }
        if meta.len() > MAX_NAME_BYTES as u64 {
            return None;
        }
        let idx = parse_tsv(fs::File::open(path).ok()?).ok()?;
        (idx.len() > 0).then_some(idx)
    }

    pub fn save(&self, path: &Path, meta: &[(&str, &str)]) -> io::Result<()> {
        if let Some(dir) = path.parent() {
            fs::create_dir_all(dir)?;
        }
        let tmp = path.with_extension("tmp");
        {
            let mut w = io::BufWriter::new(fs::File::create(&tmp)?);
            writeln!(w, "# pocket-art-index 1")?;
            for (k, v) in meta {
                writeln!(w, "# {k} {v}")?;
            }
            for (n, m) in self.names.iter().zip(&self.masks) {
                writeln!(w, "{m}\t{n}")?;
            }
            w.flush()?;
        }
        fs::rename(tmp, path)
    }
}

/// Parses the index format (gzip detected by its magic bytes). Bounded.
pub fn parse_tsv<R: Read>(r: R) -> io::Result<Index> {
    let mut br = BufReader::with_capacity(32 * 1024, r);
    let gz = br.fill_buf()?.starts_with(&[0x1f, 0x8b]);
    let rd: Box<dyn BufRead> = if gz { Box::new(BufReader::new(flate2::bufread::GzDecoder::new(br).take(MAX_NAME_BYTES as u64 * 2))) } else { Box::new(br.take(MAX_NAME_BYTES as u64 * 2)) };
    let mut entries = Vec::new();
    let mut meta = Vec::new();
    let mut magic = false;
    for l in rd.lines() {
        let l = l?;
        if let Some(c) = l.strip_prefix('#') {
            let c = c.trim();
            if c.starts_with("pocket-art-index") {
                magic = true;
            } else if let Some((k, v)) = c.split_once(' ') {
                meta.push((k.to_string(), v.trim().to_string()));
            }
            continue;
        }
        let Some((m, n)) = l.split_once('\t') else { continue };
        let m: u8 = m.parse().unwrap_or(0) & 7;
        if m != 0 && !n.is_empty() && entries.len() < MAX_NAMES {
            entries.push((n.to_string(), m));
        }
    }
    if !magic {
        return Err(io::Error::new(io::ErrorKind::InvalidData, "not an art index"));
    }
    let mut idx = Index::from_entries(entries.into_iter());
    idx.meta = meta;
    Ok(idx)
}

/// `.png` names from an Apache / nginx autoindex page (`<a href="Name%20(USA).png">`).
pub fn parse_autoindex<R: Read>(r: R) -> io::Result<Vec<String>> {
    let mut s = String::new();
    r.take(MAX_NAME_BYTES as u64 * 2).read_to_string(&mut s)?;
    let mut out = Vec::new();
    let mut at = 0;
    while let Some(i) = s[at..].find("href=\"") {
        let st = at + i + 6;
        let Some(len) = s[st..].find('"') else { break };
        let href = &s[st..st + len];
        at = st + len;
        if href.contains('/') || href.starts_with('?') || !href.to_ascii_lowercase().ends_with(".png") {
            continue;
        }
        let dec = percent_decode(&href[..href.len() - 4]).replace("&amp;", "&");
        if !dec.is_empty() && out.len() < MAX_NAMES {
            out.push(dec);
        }
    }
    Ok(out)
}

fn percent_decode(s: &str) -> String {
    let b = s.as_bytes();
    let mut v = Vec::with_capacity(b.len());
    let mut i = 0;
    while i < b.len() {
        if b[i] == b'%' && i + 2 < b.len() {
            if let Ok(x) = u8::from_str_radix(&s[i + 1..i + 3], 16) {
                v.push(x);
                i += 3;
                continue;
            }
        }
        v.push(b[i]);
        i += 1;
    }
    String::from_utf8_lossy(&v).into_owned()
}

/// Streams a GitHub git-tree JSON document and returns (path, sha) per entry,
/// keeping only what `keep` accepts. Bounded: MAX_NAMES entries / MAX_NAME_BYTES.
pub fn parse_tree<R: Read>(r: R, mut keep: impl FnMut(&str, &str) -> bool) -> io::Result<Vec<(String, String)>> {
    let mut rd = BufReader::with_capacity(16 * 1024, r);
    let mut out = Vec::new();
    let (mut bytes, mut last_key) = (0usize, String::new());
    let (mut path, mut sha, mut kind) = (None::<String>, None::<String>, None::<String>);
    let mut buf = [0u8; 1];
    let mut flush = |path: &mut Option<String>, sha: &mut Option<String>, kind: &mut Option<String>, out: &mut Vec<(String, String)>, bytes: &mut usize| {
        if let (Some(p), Some(s), Some(k)) = (path.take(), sha.take(), kind.take()) {
            if out.len() < MAX_NAMES && *bytes < MAX_NAME_BYTES && keep(&p, &k) {
                *bytes += p.len();
                out.push((p, s));
            }
        }
    };
    loop {
        if rd.read(&mut buf)? == 0 {
            break;
        }
        match buf[0] {
            b'"' => {
                let s = read_json_string(&mut rd)?;
                let mut next = [0u8; 1];
                let is_key = loop {
                    if rd.read(&mut next)? == 0 {
                        break false;
                    }
                    if !next[0].is_ascii_whitespace() {
                        break next[0] == b':';
                    }
                };
                if is_key {
                    last_key = s;
                    continue;
                }
                match last_key.as_str() {
                    "path" => path = Some(s),
                    "sha" => sha = Some(s),
                    "type" => kind = Some(s),
                    _ => {}
                }
                if next[0] == b'}' {
                    flush(&mut path, &mut sha, &mut kind, &mut out, &mut bytes);
                }
            }
            b'}' => flush(&mut path, &mut sha, &mut kind, &mut out, &mut bytes),
            _ => {}
        }
    }
    Ok(out)
}

fn read_json_string<R: BufRead>(rd: &mut R) -> io::Result<String> {
    let mut v = Vec::new();
    let mut b = [0u8; 1];
    loop {
        if rd.read(&mut b)? == 0 {
            break;
        }
        match b[0] {
            b'"' => break,
            b'\\' => {
                if rd.read(&mut b)? == 0 {
                    break;
                }
                match b[0] {
                    b'n' => v.push(b'\n'),
                    b't' => v.push(b'\t'),
                    b'u' => {
                        let mut hex = [0u8; 4];
                        rd.read_exact(&mut hex)?;
                        let cp = u32::from_str_radix(std::str::from_utf8(&hex).unwrap_or("0"), 16).unwrap_or(0xFFFD);
                        let ch = char::from_u32(cp).unwrap_or('\u{FFFD}');
                        let mut tmp = [0u8; 4];
                        v.extend_from_slice(ch.encode_utf8(&mut tmp).as_bytes());
                    }
                    c => v.push(c),
                }
            }
            c => v.push(c),
        }
        if v.len() > 4096 {
            return Err(io::Error::new(io::ErrorKind::InvalidData, "json string too long"));
        }
    }
    Ok(String::from_utf8_lossy(&v).into_owned())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn tree_stream() {
        let doc = br#"{"sha":"root","tree":[{"path":"Named_Boxarts","mode":"040000","type":"tree","sha":"abc","url":"u"},
            {"path":"Mario & Luigi (USA).png","mode":"100644","type":"blob","sha":"d1","size":5,"url":"x"},
            {"path":"README.md","type":"blob","sha":"d2"}],"truncated":false}"#;
        let all = parse_tree(&doc[..], |_, _| true).unwrap();
        assert_eq!(all.len(), 3);
        assert_eq!(all[0], ("Named_Boxarts".to_string(), "abc".to_string()));
        let pngs = parse_tree(&doc[..], |p, k| k == "blob" && p.ends_with(".png")).unwrap();
        assert_eq!(pngs, vec![("Mario & Luigi (USA).png".to_string(), "d1".to_string())]);
    }

    #[test]
    fn autoindex_and_tsv() {
        let page = br#"<tr><td><a href="?C=N;O=D">Name</a></td></tr><a href="/parent/">Parent</a>
            <a href="Advance%20Wars%20%28USA%29.png">Advance Wars (USA).png</a><a href="sub/">sub/</a>
            <a href="Dr.%20Mario%20%26%20Co.png">x</a>"#;
        assert_eq!(parse_autoindex(&page[..]).unwrap(), vec!["Advance Wars (USA)".to_string(), "Dr. Mario & Co".to_string()]);
        let tsv = "# pocket-art-index 1\n# repo X\n1\tB (USA)\n7\tA (Japan)\n2\tB (USA)\n";
        let idx = parse_tsv(tsv.as_bytes()).unwrap();
        assert_eq!(idx.len(), 2);
        assert_eq!(idx.mask_of("B (USA)"), 3);
        assert_eq!(idx.meta("repo"), "X");
        assert!(idx.exact("B (USA)", 4).is_none());
        assert!(parse_tsv("1\tA\n".as_bytes()).is_err());
        let mut gz = flate2::write::GzEncoder::new(Vec::new(), flate2::Compression::fast());
        gz.write_all(tsv.as_bytes()).unwrap();
        let idx = parse_tsv(&gz.finish().unwrap()[..]).unwrap();
        assert_eq!(idx.mask_of("A (Japan)"), 7);
    }
}
