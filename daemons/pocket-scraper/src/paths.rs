// SPDX-License-Identifier: AGPL-3.0-only
//! Card layout shared by every subcommand.

use std::fs;
use std::path::{Path, PathBuf};

use crate::cli::Args;

/// Default downloaded_media folder of a roms root (ours).
pub fn media_of(args: &Args, root: &Path) -> PathBuf {
    args.media_dir.clone().unwrap_or_else(|| root.join("..").join("ES-DE").join("downloaded_media"))
}

/// Media roots searched for existing art: ours first, then `<root>/downloaded_media`.
pub fn media_roots(args: &Args, root: &Path) -> [PathBuf; 2] {
    [media_of(args, root), root.join("downloaded_media")]
}

/// `<media>/<folder>/.pocket-scraper` (results, art list cache, pending art).
pub fn sys_dir(media: &Path, folder: &str) -> PathBuf {
    media.join(folder).join(".pocket-scraper")
}

/// Card-wide state: `<roots[0]>/../ES-DE/.pocket-scraper` (summary.tsv, job.txt).
pub fn card_dir(args: &Args) -> PathBuf {
    args.roots[0].join("..").join("ES-DE").join(".pocket-scraper")
}

pub fn job_path(args: &Args) -> PathBuf {
    args.job.clone().unwrap_or_else(|| card_dir(args).join("job.txt"))
}

/// `<roots[0]>/../.pocketos/scraper.conf` (matching and details choices, see conf.rs).
pub fn conf_path(args: &Args) -> PathBuf {
    if let Some(p) = std::env::var_os("POCKET_SCRAPER_CONF") {
        return PathBuf::from(p);
    }
    args.roots[0].join("..").join(".pocketos").join("scraper.conf")
}

/// A gamelist image counts as art only if the file is really there (resolved like
/// games_rules.c: "~/" = $HOME, absolute, else relative to the system folder).
pub fn gl_image_ok(sysdir: &Path, raw: Option<&str>) -> bool {
    let Some(raw) = raw else { return false };
    let p = if let Some(rest) = raw.strip_prefix("~/") {
        match std::env::var_os("HOME") {
            Some(h) => PathBuf::from(h).join(rest),
            None => return false,
        }
    } else if raw.starts_with('/') {
        PathBuf::from(raw)
    } else {
        let mut r = raw;
        while let Some(x) = r.strip_prefix("./") {
            r = x;
        }
        sysdir.join(r)
    };
    fs::metadata(p).map(|m| m.is_file() && m.len() > 0).unwrap_or(false)
}

/// Gamelist `<image>` value for our cover (relative to the system folder, how ES-DE
/// and the UI resolve it) when the default media folder is used.
pub fn our_image_value(folder: &str, rel_stem: &str, ext: &str) -> String {
    format!("./../../ES-DE/downloaded_media/{folder}/covers/{rel_stem}.{ext}")
}

/// Free bytes on the file system holding `p` (u64::MAX when unknown).
pub fn free_bytes(p: &Path) -> u64 {
    use std::os::unix::ffi::OsStrExt;
    let mut q = p.to_path_buf();
    while !q.exists() {
        if !q.pop() {
            return u64::MAX;
        }
    }
    let Ok(c) = std::ffi::CString::new(q.as_os_str().as_bytes()) else { return u64::MAX };
    // SAFETY: valid C string, zeroed out-struct.
    unsafe {
        let mut s: libc::statvfs = std::mem::zeroed();
        if libc::statvfs(c.as_ptr(), &mut s) != 0 {
            return u64::MAX;
        }
        (s.f_bavail as u64).saturating_mul(s.f_frsize as u64)
    }
}
