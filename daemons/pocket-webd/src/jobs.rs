// SPDX-License-Identifier: AGPL-3.0-only
//! Moving and copying files. On one filesystem a move is a rename, done at once.
//! Everything else runs in the background, one after another, with progress and a
//! way to stop it (uploads.rs lists it): each item is written under a hidden
//! `.pocket-part` name and renamed when it is whole, and a move deletes the
//! original only after that. Stopped or failed: no half file, the original stays.

use crate::sandbox::PART_SUFFIX;
use crate::state::App;
use crate::uploads::Upload;
use std::io::{Read, Write};
use std::os::fd::AsRawFd;
use std::os::unix::fs::MetadataExt;
use std::path::{Path, PathBuf};
use std::sync::atomic::Ordering;
use std::sync::Arc;

pub struct Item {
    pub src: PathBuf,
    pub dst: PathBuf,
}

/// Bytes of a file or a whole folder; links count nothing.
pub fn size_of(p: &Path) -> u64 {
    let Ok(m) = p.symlink_metadata() else { return 0 };
    if m.is_dir() {
        return std::fs::read_dir(p).map_or(0, |rd| rd.flatten().map(|e| size_of(&e.path())).sum());
    }
    if m.is_file() { m.len() } else { 0 }
}

fn stopped() -> std::io::Error {
    std::io::Error::new(std::io::ErrorKind::Interrupted, "cancelled")
}

fn copy(src: &Path, dst: &Path, u: &Upload) -> std::io::Result<()> {
    if u.cancel.load(Ordering::Relaxed) {
        return Err(stopped());
    }
    let m = src.symlink_metadata()?;
    if m.file_type().is_symlink() {
        return std::os::unix::fs::symlink(std::fs::read_link(src)?, dst);
    }
    if m.is_dir() {
        std::fs::create_dir(dst)?;
        for e in std::fs::read_dir(src)? {
            let e = e?;
            copy(&e.path(), &dst.join(e.file_name()), u)?;
        }
        return Ok(());
    }
    let (mut i, mut o) = (std::fs::File::open(src)?, std::fs::OpenOptions::new().write(true).create_new(true).open(dst)?);
    let mut buf = vec![0u8; 256 * 1024];
    loop {
        if u.cancel.load(Ordering::Relaxed) {
            return Err(stopped());
        }
        let n = i.read(&mut buf)?;
        if n == 0 {
            break;
        }
        o.write_all(&buf[..n])?;
        u.bytes.fetch_add(n as u64, Ordering::Relaxed);
    }
    o.sync_all()?;
    // "newest first" keeps its order (File::set_modified needs a newer Rust)
    let t = libc::timespec { tv_sec: m.mtime() as libc::time_t, tv_nsec: 0 };
    // SAFETY: an open file and two valid times.
    unsafe { libc::futimens(o.as_raw_fd(), [t, t].as_ptr()) };
    Ok(())
}

fn remove(p: &Path) -> std::io::Result<()> {
    if p.symlink_metadata()?.is_dir() {
        std::fs::remove_dir_all(p)
    } else {
        std::fs::remove_file(p)
    }
}

/// Everything written to this filesystem, folder entries included, is on the card.
fn on_card(dir: &Path) -> std::io::Result<()> {
    let d = std::fs::File::open(dir)?;
    // SAFETY: an open folder.
    if unsafe { libc::syncfs(d.as_raw_fd()) } != 0 {
        return Err(std::io::Error::last_os_error());
    }
    Ok(())
}

fn one(it: &Item, moving: bool, u: &Upload) -> std::io::Result<()> {
    let dir = it.dst.parent().unwrap_or(Path::new("/"));
    let part = dir.join(format!(".copy.{}{PART_SUFFIX}", crate::rng::hex(8)));
    let r = copy(&it.src, &part, u).and_then(|_| {
        if it.dst.symlink_metadata().is_ok() {
            return Err(std::io::ErrorKind::AlreadyExists.into()); // made meanwhile: never over it
        }
        std::fs::rename(&part, &it.dst)
    });
    if let Err(e) = r {
        let _ = remove(&part);
        return Err(e);
    }
    if moving {
        on_card(dir)?; // a power cut now must not cost both
        remove(&it.src)?;
    }
    Ok(())
}

/// Runs in the background until all are done, one fails or it is stopped.
pub fn start(app: &App, items: Vec<Item>, moving: bool, u: Arc<Upload>) {
    let app = app.clone();
    tokio::spawn(async move {
        let _turn = app.job_turn.lock().await; // the card does one well, two badly
        let (up, n) = (u.clone(), app.clone());
        let r = tokio::task::spawn_blocking(move || {
            items.iter().try_for_each(|it| {
                one(it, moving, &up).map(|_| n.presence.files_changed())
            })
        })
        .await;
        let (state, error) = match r {
            Ok(Ok(())) => ("done", ""),
            Ok(Err(e)) if e.kind() == std::io::ErrorKind::Interrupted => ("cancelled", ""),
            Ok(Err(e)) => {
                eprintln!("pocket-webd: copy failed: {e}");
                ("failed", if e.raw_os_error() == Some(libc::ENOSPC) { "no_space" } else if e.kind() == std::io::ErrorKind::AlreadyExists { "exists" } else { "io_error" })
            }
            Err(_) => ("failed", "internal"),
        };
        app.uploads.finish(u.id, state, error);
        app.presence.files_changed();
    });
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::uploads::Uploads;

    #[test]
    fn whole_or_not_at_all() {
        let d = std::env::temp_dir().join(format!("pwd-job-{}", std::process::id()));
        std::fs::create_dir_all(d.join("a/sub")).unwrap();
        std::fs::create_dir_all(d.join("b")).unwrap();
        std::fs::write(d.join("a/sub/x.bin"), vec![7u8; 600_000]).unwrap();
        assert_eq!(size_of(&d.join("a")), 600_000);
        let ups = Uploads::new(1);
        let u = ups.job("a", "card", "b", 600_000, "copy");
        let it = Item { src: d.join("a"), dst: d.join("b/a") };
        one(&it, false, &u).unwrap();
        assert_eq!(std::fs::read(d.join("b/a/sub/x.bin")).unwrap().len(), 600_000);
        assert_eq!(u.bytes.load(Ordering::Relaxed), 600_000);
        assert!(one(&it, true, &u).is_err() && d.join("a/sub/x.bin").exists()); // there already
        std::fs::remove_dir_all(d.join("b/a")).unwrap();
        u.cancel.store(true, Ordering::Relaxed);
        assert!(one(&it, true, &u).is_err());
        assert!(d.join("a/sub/x.bin").exists() && std::fs::read_dir(d.join("b")).unwrap().count() == 0);
        u.cancel.store(false, Ordering::Relaxed);
        one(&it, true, &u).unwrap();
        assert!(!d.join("a").exists() && d.join("b/a/sub/x.bin").exists());
        std::fs::remove_dir_all(&d).unwrap();
    }
}
