// SPDX-License-Identifier: AGPL-3.0-only
//! Which games were looked up in the game list (docs/ux/scraper.md §13):
//! `<media>/<system>/.pocket-scraper/details.tsv`, `rel <TAB> unix time <TAB> 1|0`
//! (1 = the list had details). It lets a job resume, and keeps a game the list
//! does not know from being read again on every run. Appended while running (the
//! later line wins), rewritten when a system finishes.

use std::collections::BTreeMap;
use std::fs;
use std::io::{self, Write};
use std::path::{Path, PathBuf};

use crate::results::MISS_TTL;

pub struct Log {
    path: PathBuf,
    rows: BTreeMap<String, (u64, bool)>,
}

impl Log {
    pub fn load(sysdir: &Path) -> Log {
        let path = sysdir.join("details.tsv");
        let mut rows = BTreeMap::new();
        for l in fs::read_to_string(&path).unwrap_or_default().lines() {
            let mut f = l.split('\t');
            if let (Some(rel), Some(Ok(t)), Some(k)) = (f.next(), f.next().map(str::parse), f.next()) {
                rows.insert(rel.to_string(), (t, k == "1"));
            }
        }
        Log { path, rows }
    }

    pub fn append(&mut self, rel: &str, time: u64, known: bool) -> io::Result<()> {
        if rel.contains(['\t', '\n', '\r']) {
            return Ok(());
        }
        if let Some(d) = self.path.parent() {
            fs::create_dir_all(d)?;
        }
        let mut f = fs::OpenOptions::new().create(true).append(true).open(&self.path)?;
        f.write_all(format!("{rel}\t{time}\t{}\n", known as u8).as_bytes())?;
        self.rows.insert(rel.to_string(), (time, known));
        Ok(())
    }

    pub fn save(&self) -> io::Result<()> {
        if self.rows.is_empty() {
            return Ok(());
        }
        let tmp = self.path.with_extension("tsv.tmp");
        let body: String = self.rows.iter().map(|(r, (t, k))| format!("{r}\t{t}\t{}\n", *k as u8)).collect();
        fs::write(&tmp, body)?;
        fs::rename(tmp, &self.path)
    }

    /// Looked up since `t` (the start of a job being resumed).
    pub fn since(&self, rel: &str, t: u64) -> bool {
        t > 0 && self.rows.get(rel).map(|r| r.0 >= t).unwrap_or(false)
    }

    /// Looked up in the last 14 days: not worth another try yet.
    pub fn recent(&self, rel: &str, now: u64) -> bool {
        self.rows.get(rel).map(|r| now.saturating_sub(r.0) <= MISS_TTL).unwrap_or(false)
    }
}
