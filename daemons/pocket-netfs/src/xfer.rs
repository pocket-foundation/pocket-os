// SPDX-License-Identifier: AGPL-3.0-only
//! get (server -> card) and put (card -> server) of files and folders.
//!
//!   plan  <files> <bytes>        after counting
//!   file  <name>                 a file starts
//!   prog  <bytes> <files>        at most 4 per second
//!   ask   <name> <0|1 folder>    name taken at the destination: the UI answers
//!                                one stdin line: skip | keep | replace [all]
//!   ferr  <name> <code> <msg>    one file failed (the job goes on)
//!   done  <items ok> <errors>
//!   err   <code> <msg>           the job could not run (nospace: <need> <free>)
//!
//! Files land under a ".pocketos-part-<name>" name and are renamed when
//! complete, so a cancelled or failed copy never leaves half a file behind
//! (Files hides those names). --dry-run reads but writes nothing (snapshots).

use std::fs;
use std::io::{BufRead, Read, Write};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use crate::out::{cancelled, emit};
use crate::remote::{join, Entry, Flow, NetErr, Remote, Res};

pub struct Opts {
    pub dry: bool,
    pub policy: Option<String>,
}

struct Prog {
    bytes: u64,
    files: u64,
    last: Instant,
    start: Instant,
    throttle: u64,
}

impl Prog {
    fn new() -> Prog {
        let throttle = std::env::var("POCKET_NETFS_THROTTLE_BPS").ok().and_then(|v| v.parse().ok()).unwrap_or(0);
        Prog { bytes: 0, files: 0, last: Instant::now() - Duration::from_secs(1), start: Instant::now(), throttle }
    }
    fn tick(&mut self, n: u64) -> Res<()> {
        self.bytes += n;
        if self.throttle > 0 {
            let want = Duration::from_secs_f64(self.bytes as f64 / self.throttle as f64);
            let el = self.start.elapsed();
            if want > el {
                std::thread::sleep(want - el);
            }
        }
        if self.last.elapsed() >= Duration::from_millis(250) {
            self.emit();
        }
        if cancelled() {
            return Err(NetErr::new("cancel", "cancelled"));
        }
        Ok(())
    }
    fn emit(&mut self) {
        self.last = Instant::now();
        emit(&["prog", &self.bytes.to_string(), &self.files.to_string()]);
    }
}

struct Ask {
    all: Option<String>,
    fixed: Option<String>,
}

impl Ask {
    fn choose(&mut self, name: &str, dir: bool) -> String {
        if let Some(p) = self.fixed.clone().or_else(|| self.all.clone()) {
            return p;
        }
        emit(&["ask", name, if dir { "1" } else { "0" }]);
        let mut line = String::new();
        if std::io::stdin().lock().read_line(&mut line).unwrap_or(0) == 0 {
            return "skip".into();
        }
        let mut w = line.split_whitespace();
        let c = w.next().unwrap_or("skip").to_string();
        if w.next() == Some("all") {
            self.all = Some(c.clone());
        }
        c
    }
}

fn split_ext(name: &str, dir: bool) -> (&str, &str) {
    if dir {
        return (name, "");
    }
    match name.rfind('.') {
        Some(i) if i > 0 => (&name[..i], &name[i..]),
        _ => (name, ""),
    }
}

/// "name (2).ext": the first free one according to `taken`.
fn free_name(name: &str, dir: bool, taken: &mut dyn FnMut(&str) -> Res<bool>) -> Res<String> {
    let (stem, ext) = split_ext(name, dir);
    for i in 2..1000 {
        let c = format!("{stem} ({i}){ext}");
        if !taken(&c)? {
            return Ok(c);
        }
    }
    Err(NetErr::new("exists", "no free name"))
}

fn ferr(name: &str, e: &NetErr) {
    emit(&["ferr", name, e.code, &e.msg]);
}

/// A listing's names come from the server: only plain names may become local
/// paths ("../x" or "/etc/x" would leave the chosen folder).
fn plain_name(n: &str) -> bool {
    !n.is_empty() && n != "." && n != ".." && !n.contains(['/', '\0'])
}

fn walk_remote(r: &mut dyn Remote, path: &str, e: &Entry, files: &mut u64, bytes: &mut u64) -> Res<()> {
    if !e.dir {
        *files += 1;
        *bytes += e.size;
        return Ok(());
    }
    for c in r.list(path)? {
        if cancelled() {
            return Err(NetErr::new("cancel", "cancelled"));
        }
        if plain_name(&c.name) {
            walk_remote(r, &join(path, &c.name), &c, files, bytes)?;
        }
    }
    Ok(())
}

fn free_space(dir: &Path) -> Option<u64> {
    use std::os::unix::ffi::OsStrExt;
    let c = std::ffi::CString::new(dir.as_os_str().as_bytes()).ok()?;
    // SAFETY: statvfs fills a plain struct.
    unsafe {
        let mut sv: libc::statvfs = std::mem::zeroed();
        if libc::statvfs(c.as_ptr(), &mut sv) != 0 {
            return None;
        }
        Some(sv.f_bavail as u64 * sv.f_frsize as u64)
    }
}

/// One remote file into `dst` (via the part name). Errors are per file.
fn get_file(r: &mut dyn Remote, rpath: &str, dst: &Path, shown: &str, p: &mut Prog, o: &Opts) -> Res<()> {
    emit(&["file", shown]);
    let name = dst.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    let part = dst.with_file_name(format!(".pocketos-part-{name}"));
    let mut f = if o.dry { None } else { Some(fs::File::create(&part).map_err(|e| NetErr::io(&e))?) };
    let res = r.read_from(rpath, 0, &mut |b: &[u8]| {
        if let Some(f) = f.as_mut() {
            f.write_all(b).map_err(|e| NetErr::io(&e))?;
        }
        p.tick(b.len() as u64)?;
        Ok(Flow::More)
    });
    let res = res.and_then(|_| match f.take() {
        Some(f) => f.sync_data().map_err(|e| NetErr::io(&e)),
        None => Ok(()),
    });
    match res {
        Ok(()) => {
            if !o.dry {
                fs::rename(&part, dst).map_err(|e| NetErr::io(&e))?;
            }
            p.files += 1;
            Ok(())
        }
        Err(e) => {
            drop(f);
            let _ = fs::remove_file(&part);
            Err(e)
        }
    }
}

/// Returns the number of failed files; Err only for cancel / lost connection.
fn get_tree(r: &mut dyn Remote, rpath: &str, e: &Entry, dst: &Path, shown: &str, p: &mut Prog, o: &Opts) -> Res<u32> {
    if !e.dir {
        return match get_file(r, rpath, dst, shown, p, o) {
            Ok(()) => Ok(0),
            Err(x) if x.code == "cancel" || x.code == "lost" => Err(x),
            Err(x) => {
                ferr(shown, &x);
                Ok(1)
            }
        };
    }
    if !o.dry {
        if let Err(x) = fs::create_dir_all(dst) {
            ferr(shown, &NetErr::io(&x));
            return Ok(1);
        }
    }
    let kids = match r.list(rpath) {
        Ok(k) => k,
        Err(x) => {
            ferr(shown, &x);
            return Ok(1);
        }
    };
    let mut bad = 0;
    for c in kids {
        let sub = format!("{shown}/{}", c.name);
        if !plain_name(&c.name) {
            ferr(&sub, &NetErr::new("proto", "unsafe file name"));
            bad += 1;
            continue;
        }
        bad += get_tree(r, &join(rpath, &c.name), &c, &dst.join(&c.name), &sub, p, o)?;
    }
    Ok(bad)
}

pub fn get(r: &mut dyn Remote, rdir: &str, ldir: &str, names: &[String], o: &Opts) -> i32 {
    let ldir = PathBuf::from(ldir);
    let mut items = Vec::new();
    let (mut files, mut bytes) = (0u64, 0u64);
    for n in names {
        let rp = join(rdir, n);
        match r.stat(&rp) {
            Ok(Some(e)) => {
                if let Err(x) = walk_remote(r, &rp, &e, &mut files, &mut bytes) {
                    return fatal(&x);
                }
                items.push((n.clone(), rp, e));
            }
            Ok(None) => ferr(n, &NetErr::new("notfound", "not on the server any more")),
            Err(x) => return fatal(&x),
        }
    }
    emit(&["plan", &files.to_string(), &bytes.to_string()]);
    if !o.dry {
        if let Some(free) = free_space(&ldir) {
            if bytes + 1024 * 1024 > free {
                emit(&["err", "nospace", &bytes.to_string(), &free.to_string()]);
                return 7;
            }
        }
    }
    let mut ask = Ask { all: None, fixed: o.policy.clone() };
    let mut p = Prog::new();
    let (mut ok, mut bad) = (0u32, (names.len() - items.len()) as u32);
    for (n, rp, e) in items {
        let mut dname = n.clone();
        if ldir.join(&n).exists() {
            match ask.choose(&n, e.dir).as_str() {
                "replace" => {}
                "keep" => match free_name(&n, e.dir, &mut |c| Ok(ldir.join(c).exists())) {
                    Ok(f) => dname = f,
                    Err(x) => {
                        ferr(&n, &x);
                        bad += 1;
                        continue;
                    }
                },
                _ => continue,
            }
        }
        match get_tree(r, &rp, &e, &ldir.join(&dname), &dname, &mut p, o) {
            Ok(0) => ok += 1,
            Ok(b) => bad += b,
            Err(x) if x.code == "cancel" => {
                p.emit();
                emit(&["done", &ok.to_string(), &bad.to_string()]);
                return 130;
            }
            Err(x) => {
                ferr(&dname, &x);
                bad += 1;
                break;
            }
        }
    }
    p.emit();
    #[cfg(target_os = "linux")]
    if !o.dry {
        // SAFETY: sync(2) has no arguments.
        unsafe { libc::sync() };
    }
    emit(&["done", &ok.to_string(), &bad.to_string()]);
    0
}

fn walk_local(p: &Path, files: &mut u64, bytes: &mut u64) {
    let Ok(m) = fs::symlink_metadata(p) else { return };
    if m.is_dir() {
        if let Ok(rd) = fs::read_dir(p) {
            for e in rd.flatten() {
                walk_local(&e.path(), files, bytes);
            }
        }
    } else if m.is_file() {
        *files += 1;
        *bytes += m.len();
    }
}

fn put_file(r: &mut dyn Remote, src: &Path, rpath: &str, replace: bool, shown: &str, p: &mut Prog, o: &Opts) -> Res<()> {
    emit(&["file", shown]);
    let mut f = fs::File::open(src).map_err(|e| NetErr::io(&e))?;
    if o.dry {
        let mut buf = vec![0u8; 256 * 1024];
        loop {
            let n = f.read(&mut buf).map_err(|e| NetErr::io(&e))?;
            if n == 0 {
                break;
            }
            p.tick(n as u64)?;
        }
        p.files += 1;
        return Ok(());
    }
    let (dir, name) = match rpath.rfind('/') {
        Some(i) => (&rpath[..i.max(1)], &rpath[i + 1..]),
        None => ("/", rpath),
    };
    let part = join(dir, &format!(".pocketos-part-{name}"));
    let mut last = 0u64;
    let res = r.write_to(&part, &mut f, &mut |total| {
        let d = total - last;
        last = total;
        p.tick(d)
    });
    if let Err(e) = res {
        let _ = r.remove(&part);
        return Err(e);
    }
    // The old file steps aside and only goes once the new one has its name.
    let old = join(dir, &format!(".pocketos-old-{name}"));
    let aside = replace && r.rename(rpath, &old).is_ok();
    if replace && !aside {
        let _ = r.remove(rpath);
    }
    if let Err(e) = r.rename(&part, rpath) {
        if aside {
            let _ = r.rename(&old, rpath);
        }
        if aside || !replace {
            let _ = r.remove(&part); // else the part file is the only copy left
        }
        return Err(e);
    }
    if aside {
        let _ = r.remove(&old);
    }
    p.files += 1;
    Ok(())
}

fn put_tree(r: &mut dyn Remote, src: &Path, rpath: &str, replace: bool, shown: &str, p: &mut Prog, o: &Opts) -> Res<u32> {
    let is_dir = fs::metadata(src).map(|m| m.is_dir()).unwrap_or(false);
    if !is_dir {
        return match put_file(r, src, rpath, replace, shown, p, o) {
            Ok(()) => Ok(0),
            Err(x) if x.code == "cancel" || x.code == "lost" => Err(x),
            Err(x) => {
                ferr(shown, &x);
                Ok(1)
            }
        };
    }
    if !o.dry {
        if let Err(x) = r.mkdir(rpath) {
            if !matches!(r.stat(rpath), Ok(Some(ref e)) if e.dir) {
                ferr(shown, &x);
                return Ok(1);
            }
        }
    }
    let mut bad = 0;
    let Ok(rd) = fs::read_dir(src) else { return Ok(1) };
    for e in rd.flatten() {
        let n = e.file_name().to_string_lossy().into_owned();
        if n.starts_with(".pocketos-part-") {
            continue;
        }
        let sub = format!("{shown}/{n}");
        bad += put_tree(r, &e.path(), &join(rpath, &n), true, &sub, p, o)?;
    }
    Ok(bad)
}

pub fn put(r: &mut dyn Remote, ldir: &str, rdir: &str, names: &[String], o: &Opts) -> i32 {
    let ldir = PathBuf::from(ldir);
    let (mut files, mut bytes) = (0u64, 0u64);
    for n in names {
        walk_local(&ldir.join(n), &mut files, &mut bytes);
    }
    emit(&["plan", &files.to_string(), &bytes.to_string()]);
    let mut ask = Ask { all: None, fixed: o.policy.clone() };
    let mut p = Prog::new();
    let (mut ok, mut bad) = (0u32, 0u32);
    for n in names {
        let src = ldir.join(n);
        if !src.exists() {
            ferr(n, &NetErr::new("notfound", "not on the card any more"));
            bad += 1;
            continue;
        }
        let is_dir = src.is_dir();
        let mut dname = n.clone();
        let mut replace = false;
        match r.stat(&join(rdir, n)) {
            Ok(Some(_)) => match ask.choose(n, is_dir).as_str() {
                "replace" => replace = true,
                "keep" => match free_name(n, is_dir, &mut |c| r.stat(&join(rdir, c)).map(|x| x.is_some())) {
                    Ok(f) => dname = f,
                    Err(x) => {
                        ferr(n, &x);
                        bad += 1;
                        continue;
                    }
                },
                _ => continue,
            },
            Ok(None) => {}
            Err(x) => return fatal(&x),
        }
        match put_tree(r, &src, &join(rdir, &dname), replace, &dname, &mut p, o) {
            Ok(0) => ok += 1,
            Ok(b) => bad += b,
            Err(x) if x.code == "cancel" => {
                p.emit();
                emit(&["done", &ok.to_string(), &bad.to_string()]);
                return 130;
            }
            Err(x) => {
                ferr(&dname, &x);
                bad += 1;
                break;
            }
        }
    }
    p.emit();
    emit(&["done", &ok.to_string(), &bad.to_string()]);
    0
}

pub fn fatal(e: &NetErr) -> i32 {
    emit(&["err", e.code, &e.msg]);
    if e.code == "cancel" {
        130
    } else {
        3
    }
}

#[cfg(test)]
mod tests {
    use super::plain_name;

    #[test]
    fn server_names_cannot_leave_the_folder() {
        for bad in ["", ".", "..", "../x", "/etc/init.d/S99x", "a/b", "a\0b"] {
            assert!(!plain_name(bad), "{bad:?}");
        }
        for ok in ["a", "..a", "Song (1).mp3", "日本語.cbz"] {
            assert!(plain_name(ok), "{ok:?}");
        }
    }
}
