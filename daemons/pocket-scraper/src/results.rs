// SPDX-License-Identifier: AGPL-3.0-only
//! Per-system results file (docs/ux/scraper.md §12.3):
//! `<media>/<system>/.pocket-scraper/results.tsv`, one line per game:
//! `rel <TAB> state <TAB> score <TAB> flags <TAB> source <TAB> art name <TAB> kinds <TAB> bytes <TAB> unix time`.
//! Appended during a run (later lines win when read), rewritten sorted and compact
//! when a system finishes. Replaces the old `misses-<kind>.txt` files (migrated on load).

use std::collections::BTreeMap;
use std::fs;
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

pub const K_COVER: u8 = 1;
pub const K_SNAP: u8 = 2;
pub const K_TITLE: u8 = 4;
/// (bit, ES-DE downloaded_media folder, libretro folder)
pub const KINDS: [(u8, &str, &str); 3] = [(K_COVER, "covers", "Named_Boxarts"), (K_SNAP, "screenshots", "Named_Snaps"), (K_TITLE, "titlescreens", "Named_Titles")];

pub const F_REGION: u8 = 1;
pub const F_VERSION: u8 = 2;
pub const F_SKIP: u8 = 4;
pub const F_NAME_USER: u8 = 8;
pub const F_PENDING: u8 = 16;
const FLAG_NAMES: [(u8, &str); 5] = [(F_REGION, "region"), (F_VERSION, "version"), (F_SKIP, "skip"), (F_NAME_USER, "name_user"), (F_PENDING, "pending")];

/// Max rows read per system (the library limit) and line length.
const MAX_ROWS: usize = 4096 * 2;
const MAX_FILE: u64 = 4 * 1024 * 1024;
/// `miss` rows older than this count as `new` for scope "missing".
pub const MISS_TTL: u64 = 14 * 24 * 3600;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum State {
    New,
    Found,
    Check,
    Miss,
    Manual,
    Own,
    Error,
}

impl State {
    pub fn as_str(self) -> &'static str {
        match self {
            State::New => "new",
            State::Found => "found",
            State::Check => "check",
            State::Miss => "miss",
            State::Manual => "manual",
            State::Own => "own",
            State::Error => "error",
        }
    }
    fn parse(s: &str) -> Option<State> {
        Some(match s {
            "new" => State::New,
            "found" => State::Found,
            "check" => State::Check,
            "miss" => State::Miss,
            "manual" => State::Manual,
            "own" => State::Own,
            "error" => State::Error,
            _ => return None,
        })
    }
    /// Art on the card that PocketOS downloaded (deletable by remove / delete art).
    pub fn ours(self) -> bool {
        matches!(self, State::Found | State::Check | State::Manual)
    }
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Row {
    pub state: State,
    pub score: u8,
    pub flags: u8,
    pub source: String,
    pub art: String,
    pub kinds: u8,
    pub bytes: u64,
    pub time: u64,
}

impl Row {
    pub fn new(state: State) -> Row {
        Row { state, score: 0, flags: 0, source: "-".into(), art: String::new(), kinds: 0, bytes: 0, time: now() }
    }
}

pub fn now() -> u64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)
}

pub fn flags_str(f: u8) -> String {
    let v: Vec<&str> = FLAG_NAMES.iter().filter(|(b, _)| f & b != 0).map(|(_, n)| *n).collect();
    if v.is_empty() {
        "-".into()
    } else {
        v.join(",")
    }
}

pub fn kinds_str(k: u8) -> String {
    let v: Vec<&str> = KINDS.iter().filter(|(b, _, _)| k & b != 0).map(|(_, d, _)| *d).collect();
    if v.is_empty() {
        "-".into()
    } else {
        v.join(",")
    }
}

fn clean(s: &str) -> String {
    s.chars().map(|c| if c == '\t' || c == '\n' || c == '\r' { ' ' } else { c }).collect()
}

fn line(rel: &str, r: &Row) -> String {
    let art = if r.art.is_empty() { "-".to_string() } else { clean(&r.art) };
    format!("{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\n", clean(rel), r.state.as_str(), r.score, flags_str(r.flags), clean(&r.source), art, kinds_str(r.kinds), r.bytes, r.time)
}

pub fn parse_line(l: &str) -> Option<(String, Row)> {
    let f: Vec<&str> = l.split('\t').collect();
    if f.len() < 9 || f[0].is_empty() {
        return None;
    }
    let mut flags = 0;
    for p in f[3].split(',') {
        if let Some((b, _)) = FLAG_NAMES.iter().find(|(_, n)| *n == p) {
            flags |= b;
        }
    }
    let mut kinds = 0;
    for p in f[6].split(',') {
        if let Some((b, _, _)) = KINDS.iter().find(|(_, n, _)| *n == p) {
            kinds |= b;
        }
    }
    Some((
        f[0].to_string(),
        Row {
            state: State::parse(f[1])?,
            score: f[2].parse().unwrap_or(0),
            flags,
            source: f[4].to_string(),
            art: if f[5] == "-" { String::new() } else { f[5].to_string() },
            kinds,
            bytes: f[7].parse().unwrap_or(0),
            time: f[8].trim_end().parse().unwrap_or(0),
        },
    ))
}

pub struct Results {
    pub path: PathBuf,
    pub rows: BTreeMap<String, Row>,
    dirty: bool,
}

impl Results {
    /// Loads `<sysdir>/results.tsv`, migrating old miss lists of the same folder.
    pub fn load(sysdir: &Path) -> Results {
        let path = sysdir.join("results.tsv");
        let mut rows = BTreeMap::new();
        if let Ok(m) = fs::metadata(&path) {
            if m.len() <= MAX_FILE {
                if let Ok(s) = fs::read_to_string(&path) {
                    for l in s.lines() {
                        if rows.len() >= MAX_ROWS {
                            break;
                        }
                        if let Some((rel, r)) = parse_line(l) {
                            rows.insert(rel, r);
                        }
                    }
                }
            }
        }
        let mut res = Results { path, rows, dirty: false };
        res.migrate(sysdir);
        res
    }

    /// `misses-<kind>.txt` (pre-results format): each line becomes a `miss` row dated
    /// with the file's mtime; the old file is removed on the next save.
    fn migrate(&mut self, sysdir: &Path) {
        for (bit, dir, _) in KINDS {
            let p = sysdir.join(format!("misses-{dir}.txt"));
            let Ok(meta) = fs::metadata(&p) else { continue };
            let t = meta.modified().ok().and_then(|t| t.duration_since(UNIX_EPOCH).ok()).map(|d| d.as_secs()).unwrap_or(0);
            if let Ok(s) = fs::read_to_string(&p) {
                for rel in s.lines().map(str::trim).filter(|l| !l.is_empty()) {
                    if bit != K_COVER || self.rows.contains_key(rel) {
                        continue;
                    }
                    let mut r = Row::new(State::Miss);
                    r.time = t;
                    r.source = "libretro".into();
                    self.rows.insert(rel.to_string(), r);
                }
            }
            self.dirty = true;
        }
    }

    pub fn get(&self, rel: &str) -> Option<&Row> {
        self.rows.get(rel)
    }

    pub fn set(&mut self, rel: &str, r: Row) {
        self.rows.insert(rel.to_string(), r);
        self.dirty = true;
    }

    pub fn remove(&mut self, rel: &str) {
        if self.rows.remove(rel).is_some() {
            self.dirty = true;
        }
    }

    /// Appends one row (crash-safe progress during a run; the file is compacted later).
    pub fn append(&mut self, rel: &str, r: Row) -> io::Result<()> {
        if let Some(d) = self.path.parent() {
            fs::create_dir_all(d)?;
        }
        let mut f = fs::OpenOptions::new().create(true).append(true).open(&self.path)?;
        f.write_all(line(rel, &r).as_bytes())?;
        self.rows.insert(rel.to_string(), r);
        Ok(())
    }

    pub fn dirty(&self) -> bool {
        self.dirty
    }

    /// Rewrites the file sorted (tmp + rename) and removes migrated miss lists.
    pub fn save(&mut self) -> io::Result<()> {
        let dir = self.path.parent().map(Path::to_path_buf).unwrap_or_default();
        fs::create_dir_all(&dir)?;
        let tmp = self.path.with_extension("tsv.tmp");
        {
            let mut w = io::BufWriter::new(fs::File::create(&tmp)?);
            for (rel, r) in &self.rows {
                w.write_all(line(rel, r).as_bytes())?;
            }
            w.flush()?;
            w.get_ref().sync_all()?;
        }
        fs::rename(&tmp, &self.path)?;
        for (_, d, l) in KINDS {
            let _ = fs::remove_file(dir.join(format!("misses-{d}.txt")));
            let _ = fs::remove_file(dir.join(format!("{l}.idx")));
        }
        self.dirty = false;
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn roundtrip_and_migrate() {
        let dir = std::env::temp_dir().join(format!("pocket-scraper-res-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).unwrap();
        fs::write(dir.join("misses-covers.txt"), "Sub/B (USA).gba\nC.gba\n").unwrap();
        let mut r = Results::load(&dir);
        assert_eq!(r.get("C.gba").unwrap().state, State::Miss);
        let mut row = Row::new(State::Check);
        row.score = 62;
        row.flags = F_PENDING | F_REGION;
        row.art = "B (Europe)".into();
        row.kinds = K_COVER | K_TITLE;
        row.bytes = 51234;
        r.append("Sub/B (USA).gba", row.clone()).unwrap();
        r.save().unwrap();
        assert!(!dir.join("misses-covers.txt").exists());
        let r2 = Results::load(&dir);
        assert_eq!(r2.get("Sub/B (USA).gba"), Some(&row));
        assert_eq!(r2.rows.len(), 2);
        let _ = fs::remove_dir_all(dir);
    }
}
