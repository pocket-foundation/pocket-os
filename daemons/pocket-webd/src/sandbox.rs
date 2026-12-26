// SPDX-License-Identifier: AGPL-3.0-only
//! Filesystem sandbox. Every web path is `(root id, relative path)`; nothing
//! outside the configured roots is reachable.
//!
//! Rules:
//! * Relative paths are split on `/`; `..`, `.`, NUL and backslashes are
//!   rejected outright (never "normalised away").
//! * Existing targets are `canonicalize`d (resolving every symlink) and must
//!   stay under the canonical root, so a symlink pointing outside is refused.
//! * Entry operations (delete/rename) canonicalize only the parent and act on
//!   the final name itself, so deleting a symlink removes the link, never its
//!   target.
//! * New names must be a single valid component (exFAT-safe characters).
//! * Hidden names (a leading `.`) are never reachable, listed or created: the
//!   card root holds `.pocketos` (settings, Wi-Fi keys, browser sessions).

use std::fmt;
use std::path::{Path, PathBuf};

#[derive(Debug, PartialEq, Eq)]
pub enum SbError {
    UnknownRoot,
    Unavailable,
    BadPath,
    BadName,
    NotFound,
    Outside,
}

impl fmt::Display for SbError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        let s = match self {
            SbError::UnknownRoot => "unknown_root",
            SbError::Unavailable => "root_unavailable",
            SbError::BadPath => "bad_path",
            SbError::BadName => "bad_name",
            SbError::NotFound => "not_found",
            SbError::Outside => "outside_root",
        };
        f.write_str(s)
    }
}

/// Suffix of in-flight upload files; hidden from listings and refused as a name.
pub const PART_SUFFIX: &str = ".pocket-part";

#[derive(Clone, Debug)]
pub struct Roots {
    roots: Vec<(String, PathBuf)>,
    /// Ids that are only available while their path is a mount point.
    mount_only: Vec<String>,
}

/// A resolved entry: canonical root, canonical parent and final name.
#[derive(Debug)]
pub struct Entry {
    pub root: PathBuf,
    pub parent: PathBuf,
    pub name: String,
}

impl Entry {
    pub fn path(&self) -> PathBuf {
        self.parent.join(&self.name)
    }
}

/// Validate a single new file/folder name.
pub fn valid_name(name: &str) -> bool {
    !name.is_empty()
        && name.len() <= 255
        && !name.starts_with('.')
        && !name.ends_with(PART_SUFFIX)
        && !name.starts_with(' ')
        && !name.ends_with(' ')
        && !name.ends_with('.')
        && !name.chars().any(|c| c.is_control() || matches!(c, '/' | '\\' | ':' | '*' | '?' | '"' | '<' | '>' | '|'))
}

/// Split a client relative path into checked components.
pub fn components(rel: &str) -> Result<Vec<&str>, SbError> {
    if rel.len() > 4096 || rel.contains('\0') || rel.contains('\\') {
        return Err(SbError::BadPath);
    }
    let mut out = Vec::new();
    for c in rel.split('/') {
        match c {
            "" => continue,
            "." | ".." => return Err(SbError::BadPath),
            _ if c.starts_with('.') => return Err(SbError::BadPath),   /* hidden: never reachable */
            _ => out.push(c),
        }
    }
    Ok(out)
}

impl Roots {
    pub fn new(roots: Vec<(String, PathBuf)>) -> Roots {
        Roots { roots, mount_only: Vec::new() }
    }

    pub fn with_mount_only(mut self, ids: Vec<String>) -> Roots {
        self.mount_only = ids;
        self
    }

    /// Configured (non-canonical) path of a root, as the handheld names it.
    pub fn raw(&self, id: &str) -> Option<&Path> {
        self.roots.iter().find(|(r, _)| r == id).map(|(_, p)| p.as_path())
    }

    /// Map an absolute path (e.g. from musicd or the recents file) to `(root id,
    /// relative path)` under the first root that holds it. `None` if it is
    /// outside every root, missing, or has a hidden component.
    pub fn locate(&self, abs: &Path) -> Option<(String, String)> {
        let canon = abs.canonicalize().ok()?;
        for (id, _) in &self.roots {
            let Ok(root) = self.root(id) else { continue };
            if let Ok(rel) = canon.strip_prefix(&root) {
                let rel = rel.to_str()?;
                if components(rel).is_err() {
                    return None;
                }
                return Some((id.clone(), rel.to_string()));
            }
        }
        None
    }

    pub fn ids(&self) -> impl Iterator<Item = &(String, PathBuf)> {
        self.roots.iter()
    }

    /// Canonical path of a root; `Unavailable` if it does not exist (card not mounted).
    pub fn root(&self, id: &str) -> Result<PathBuf, SbError> {
        let (_, p) = self.roots.iter().find(|(r, _)| r == id).ok_or(SbError::UnknownRoot)?;
        let c = p.canonicalize().map_err(|_| SbError::Unavailable)?;
        if !c.is_dir() || (self.mount_only.iter().any(|m| m == id) && !is_mount_point(&c)) {
            return Err(SbError::Unavailable);
        }
        Ok(c)
    }

    /// Resolve an existing path (symlinks followed) and prove it stays inside the root.
    /// Returns (canonical root, canonical target).
    pub fn resolve_existing(&self, id: &str, rel: &str) -> Result<(PathBuf, PathBuf), SbError> {
        let root = self.root(id)?;
        let mut p = root.clone();
        for c in components(rel)? {
            p.push(c);
        }
        let canon = p.canonicalize().map_err(|_| SbError::NotFound)?;
        if !canon.starts_with(&root) {
            return Err(SbError::Outside);
        }
        Ok((root, canon))
    }

    /// Resolve an existing entry without following its final component.
    /// The root itself is not an entry (cannot be deleted/renamed).
    pub fn resolve_entry(&self, id: &str, rel: &str) -> Result<Entry, SbError> {
        let comps = components(rel)?;
        let (name, parent_comps) = comps.split_last().ok_or(SbError::BadPath)?;
        let parent_rel = parent_comps.join("/");
        let (root, parent) = self.resolve_existing(id, &parent_rel)?;
        if !parent.is_dir() {
            return Err(SbError::NotFound);
        }
        let e = Entry { root, parent, name: name.to_string() };
        if std::fs::symlink_metadata(e.path()).is_err() {
            return Err(SbError::NotFound);
        }
        Ok(e)
    }

    /// Resolve a not-yet-existing child `name` of directory `parent_rel`.
    pub fn resolve_new(&self, id: &str, parent_rel: &str, name: &str) -> Result<Entry, SbError> {
        if !valid_name(name) {
            return Err(SbError::BadName);
        }
        let (root, parent) = self.resolve_existing(id, parent_rel)?;
        if !parent.is_dir() {
            return Err(SbError::NotFound);
        }
        Ok(Entry { root, parent, name: name.to_string() })
    }
}

/// True when `p` is listed as a mount point in /proc/mounts (octal escapes decoded).
fn is_mount_point(p: &Path) -> bool {
    let Ok(m) = std::fs::read_to_string("/proc/mounts") else { return false };
    let want = p.to_string_lossy();
    m.lines().filter_map(|l| l.split(' ').nth(1)).any(|mp| unescape_mount(mp) == want)
}

fn unescape_mount(s: &str) -> String {
    let b = s.as_bytes();
    let mut out = Vec::with_capacity(b.len());
    let mut i = 0;
    while i < b.len() {
        if b[i] == b'\\' && i + 3 < b.len() && b[i + 1..i + 4].iter().all(|c| (b'0'..=b'7').contains(c)) {
            out.push((b[i + 1] - b'0') * 64 + (b[i + 2] - b'0') * 8 + (b[i + 3] - b'0'));
            i += 4;
        } else {
            out.push(b[i]);
            i += 1;
        }
    }
    String::from_utf8_lossy(&out).into_owned()
}

/// Relative display path of `p` under `root` ("" for the root itself).
pub fn rel_of(root: &Path, p: &Path) -> String {
    p.strip_prefix(root).map(|r| r.to_string_lossy().into_owned()).unwrap_or_default()
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::os::unix::fs::symlink;

    struct Tmp(PathBuf);
    impl Drop for Tmp {
        fn drop(&mut self) {
            let _ = std::fs::remove_dir_all(&self.0);
        }
    }

    fn setup() -> (Tmp, Roots) {
        let base = std::env::temp_dir().join(format!("pwd-sb-{}", crate::rng::hex(6)));
        let roms = base.join("sd/roms");
        std::fs::create_dir_all(roms.join("gba")).unwrap();
        std::fs::write(roms.join("gba/game.gba"), b"x").unwrap();
        std::fs::create_dir_all(base.join("secret")).unwrap();
        std::fs::write(base.join("secret/passwd"), b"root").unwrap();
        // Escape attempts via symlinks.
        symlink(base.join("secret"), roms.join("evil_dir")).unwrap();
        symlink(base.join("secret/passwd"), roms.join("evil_file")).unwrap();
        symlink("/etc", roms.join("etc")).unwrap();
        // Benign in-root symlink.
        symlink(roms.join("gba"), roms.join("gba_link")).unwrap();
        let roots = Roots::new(vec![
            ("roms".into(), roms.clone()),
            ("musics".into(), base.join("sd/musics")), // missing on purpose
        ]);
        (Tmp(base), roots)
    }

    #[test]
    fn components_reject_traversal() {
        assert_eq!(components("a/b//c/").unwrap(), vec!["a", "b", "c"]);
        assert_eq!(components("").unwrap(), Vec::<&str>::new());
        for bad in ["..", "../etc", "a/../../etc/passwd", "a/./b", "a\\..\\b", "a\0b", "/../x"] {
            assert_eq!(components(bad), Err(SbError::BadPath), "{bad:?}");
        }
    }

    #[test]
    fn names() {
        assert!(valid_name("Pokemon Emerald (U).gba"));
        assert!(valid_name("ñandú 音楽.mp3"));
        for bad in ["", ".", "..", "a/b", "a\\b", "x.pocket-part", "a:b", "q?", "trail.", " lead", "nul\0", "tab\t"] {
            assert!(!valid_name(bad), "{bad:?}");
        }
        assert!(!valid_name(&"a".repeat(256)));
        assert!(!valid_name(".pocketos") && !valid_name(".hidden"));
    }

    #[test]
    fn resolve_inside_and_roots() {
        let (_t, r) = setup();
        let (root, p) = r.resolve_existing("roms", "gba/game.gba").unwrap();
        assert!(p.starts_with(&root));
        assert_eq!(rel_of(&root, &p), "gba/game.gba");
        // In-root symlink is fine.
        assert!(r.resolve_existing("roms", "gba_link/game.gba").is_ok());
        assert_eq!(r.resolve_existing("nope", ""), Err(SbError::UnknownRoot));
        assert_eq!(r.resolve_existing("musics", ""), Err(SbError::Unavailable));
        assert_eq!(r.resolve_existing("roms", "missing"), Err(SbError::NotFound));
    }

    #[test]
    fn symlink_escapes_refused() {
        let (_t, r) = setup();
        assert_eq!(r.resolve_existing("roms", "evil_dir"), Err(SbError::Outside));
        assert_eq!(r.resolve_existing("roms", "evil_dir/passwd"), Err(SbError::Outside));
        assert_eq!(r.resolve_existing("roms", "evil_file"), Err(SbError::Outside));
        assert_eq!(r.resolve_existing("roms", "etc/passwd"), Err(SbError::Outside));
        assert_eq!(r.resolve_existing("roms", "../secret/passwd"), Err(SbError::BadPath));
        assert_eq!(r.resolve_existing("roms", ".pocketos/webd.sessions"), Err(SbError::BadPath));
        assert_eq!(r.resolve_existing("roms", "gba/.hidden"), Err(SbError::BadPath));
        // Creating inside an escaping symlinked dir is refused too.
        assert_eq!(r.resolve_new("roms", "evil_dir", "x.txt").unwrap_err(), SbError::Outside);
    }

    #[test]
    fn entry_does_not_follow_final_symlink() {
        let (_t, r) = setup();
        // Deleting/renaming "evil_file" acts on the link inside the root, not /secret/passwd.
        let e = r.resolve_entry("roms", "evil_file").unwrap();
        assert_eq!(e.name, "evil_file");
        assert!(e.parent.starts_with(&e.root));
        assert!(std::fs::symlink_metadata(e.path()).unwrap().file_type().is_symlink());
        // The root itself is not an entry.
        assert_eq!(r.resolve_entry("roms", "").unwrap_err(), SbError::BadPath);
        assert_eq!(r.resolve_entry("roms", "evil_dir/passwd").unwrap_err(), SbError::Outside);
    }

    #[test]
    fn locate_maps_inside_only() {
        let (t, r) = setup();
        let abs = t.0.join("sd/roms/gba/game.gba");
        assert_eq!(r.locate(&abs), Some(("roms".into(), "gba/game.gba".into())));
        assert_eq!(r.locate(&t.0.join("secret/passwd")), None);
        assert_eq!(r.locate(&t.0.join("sd/roms/evil_file")), None); // resolves outside
        assert_eq!(r.locate(Path::new("/etc/passwd")), None);
        assert_eq!(unescape_mount("/mnt/my\\040card"), "/mnt/my card");
        // A mount-only root that is a plain directory is unavailable.
        let m = Roots::new(vec![("x".into(), t.0.join("sd/roms"))]).with_mount_only(vec!["x".into()]);
        assert_eq!(m.root("x"), Err(SbError::Unavailable));
    }

    #[test]
    fn new_entries() {
        let (_t, r) = setup();
        let e = r.resolve_new("roms", "gba", "new.gba").unwrap();
        assert!(e.path().ends_with("gba/new.gba"));
        assert_eq!(r.resolve_new("roms", "gba", "../x").unwrap_err(), SbError::BadName);
        assert_eq!(r.resolve_new("roms", "gba/game.gba", "x").unwrap_err(), SbError::NotFound);
    }
}
