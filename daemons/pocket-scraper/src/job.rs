// SPDX-License-Identifier: AGPL-3.0-only
//! Job file (docs/ux/scraper.md §12.4): `<card>/ES-DE/.pocket-scraper/job.txt`,
//! `key=value` lines. Written atomically after each system and every 25 games,
//! deleted when the job finishes or the user stops it. Also the run lock.

use std::fs;
use std::io::{self, Write};
use std::path::{Path, PathBuf};

pub const VERSION: &str = "1";

#[derive(Default, Clone, Debug)]
pub struct Job {
    kv: Vec<(String, String)>,
}

impl Job {
    pub fn load(p: &Path) -> Option<Job> {
        let s = fs::read_to_string(p).ok()?;
        if s.len() > 64 * 1024 {
            return None;
        }
        let kv = s
            .lines()
            .filter_map(|l| l.split_once('='))
            .map(|(k, v)| (k.trim().to_string(), v.trim().to_string()))
            .collect::<Vec<_>>();
        (!kv.is_empty()).then_some(Job { kv })
    }

    pub fn get(&self, k: &str) -> &str {
        self.kv.iter().find(|(a, _)| a == k).map(|(_, v)| v.as_str()).unwrap_or("")
    }

    pub fn num(&self, k: &str) -> u64 {
        self.get(k).parse().unwrap_or(0)
    }

    pub fn set(&mut self, k: &str, v: impl ToString) {
        let v = v.to_string().replace(['\n', '\r'], " ");
        match self.kv.iter_mut().find(|(a, _)| a == k) {
            Some(e) => e.1 = v,
            None => self.kv.push((k.to_string(), v)),
        }
    }

    pub fn save(&self, p: &Path) -> io::Result<()> {
        if let Some(d) = p.parent() {
            fs::create_dir_all(d)?;
        }
        let tmp = p.with_extension("txt.tmp");
        {
            let mut f = fs::File::create(&tmp)?;
            for (k, v) in &self.kv {
                writeln!(f, "{k}={v}")?;
            }
            f.sync_all()?;
        }
        fs::rename(tmp, p)
    }
}

/// Kernel boot id: a job only resumes by itself within the same boot.
pub fn boot_id() -> String {
    fs::read_to_string("/proc/sys/kernel/random/boot_id").map(|s| s.trim().to_string()).unwrap_or_default()
}

/// Exclusive advisory lock (flock) held for the life of the returned file.
pub struct Lock {
    _f: fs::File,
}

pub fn default_lock_path() -> PathBuf {
    if Path::new("/run/pocketos").is_dir() {
        return PathBuf::from("/run/pocketos/pocket-scraper.lock");
    }
    // SAFETY: getuid has no preconditions.
    let uid = unsafe { libc::getuid() };
    std::env::temp_dir().join(format!("pocket-scraper-{uid}.lock"))
}

/// Ok(None) when another pocket-scraper holds the lock.
pub fn try_lock(p: &Path) -> io::Result<Option<Lock>> {
    use std::os::fd::AsRawFd;
    let f = fs::OpenOptions::new().create(true).write(true).truncate(false).open(p)?;
    // SAFETY: valid fd owned by `f`.
    let rc = unsafe { libc::flock(f.as_raw_fd(), libc::LOCK_EX | libc::LOCK_NB) };
    if rc != 0 {
        return Ok(None);
    }
    Ok(Some(Lock { _f: f }))
}
