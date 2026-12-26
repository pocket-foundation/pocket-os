// SPDX-License-Identifier: AGPL-3.0-only
//! ROM discovery (same rules as the UI scanner, docs/rom-layout.md) and the
//! "already has art" check (same search order as games_cover.c find_art).

use std::collections::{HashMap, HashSet};
use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};

use crate::systems::{self, System};

const MAX_DEPTH: usize = 3;
pub const MAX_ROMS_PER_SYSTEM: usize = 4096;
const SKIP_DIRS: &[&str] = &[
    "images", "videos", "manuals", "media", "downloaded_media", "gamelists", "covers", "screenshots",
    "marquees", "miximages", "3dboxes", "titlescreens", "snaps", "saves", "states", "bios",
];
/// Media folders (ES-DE downloaded_media kinds) the UI accepts as cover art.
pub const ART_KINDS: &[&str] = &["covers", "3dboxes", "miximages", "screenshots", "titlescreens"];

pub struct Rom {
    /// Path relative to the system folder ("Sub/Game (USA).gba").
    pub rel: String,
    /// `rel` without the extension ("Sub/Game (USA)").
    pub rel_stem: String,
    /// File stem only ("Game (USA)").
    pub stem: String,
}

pub struct SystemDir {
    pub sys: &'static System,
    /// Actual folder on the card (may be an alias such as "GBA").
    pub dir: PathBuf,
    pub roms: Vec<Rom>,
    /// Disc files named by a playlist (rel path) -> the playlist game's rel stem.
    pub discs: HashMap<String, String>,
}

/// Lists supported system folders under `root` (optionally only `only`).
pub fn systems_in(root: &Path, only: Option<&str>) -> Vec<SystemDir> {
    let mut out: Vec<SystemDir> = Vec::new();
    let Ok(rd) = fs::read_dir(root) else { return out };
    let mut dirs: Vec<(String, PathBuf)> = rd
        .flatten()
        .filter(|e| e.file_type().map(|t| t.is_dir()).unwrap_or(false))
        .filter_map(|e| Some((e.file_name().into_string().ok()?, e.path())))
        .collect();
    dirs.sort();
    for (name, path) in dirs {
        let Some(sys) = systems::find(&name) else { continue };
        if let Some(o) = only {
            if !sys.folder.eq_ignore_ascii_case(o) && !name.eq_ignore_ascii_case(o) {
                continue;
            }
        }
        let mut roms = Vec::new();
        let mut discs = HashMap::new();
        walk(sys, &path, "", 0, &mut roms, &mut discs);
        // A cue named by an m3u: its .bin twins belong to the m3u game too.
        let snapshot = discs.clone();
        for owner in discs.values_mut() {
            for _ in 0..4 {
                let as_file = snapshot.iter().find(|(k, _)| k.rsplit_once('.').map(|(st, _)| st) == Some(owner.as_str()));
                match as_file { Some((_, up)) if up != owner => *owner = up.clone(), _ => break }
            }
        }
        // A disc named by a playlist anywhere in the system (an .m3u in roms/psx/ pointing
        // into "Game/Game - Disc 1.chd") is part of that game: no art of its own.
        roms.retain(|r| !discs.contains_key(&r.rel));
        roms.truncate(MAX_ROMS_PER_SYSTEM);
        roms.sort_by(|a, b| a.rel.cmp(&b.rel));
        if !roms.is_empty() {
            out.push(SystemDir { sys, dir: path, roms, discs });
        }
    }
    out
}

/// The Neo Geo BIOS lies beside the games because the emulator looks for it there; it is not
/// a game (the handheld's list leaves it out too, games_library.c).
fn is_bios_set(name: &str) -> bool {
    name.eq_ignore_ascii_case("neogeo.zip") || name.eq_ignore_ascii_case("neogeo.7z")
}

fn walk(sys: &System, dir: &Path, prefix: &str, depth: usize, out: &mut Vec<Rom>, hidden: &mut HashMap<String, String>) {
    let Ok(rd) = fs::read_dir(dir) else { return };
    let mut files = Vec::new();
    for e in rd.flatten() {
        let Ok(name) = e.file_name().into_string() else { continue };
        if name.starts_with('.') {
            continue;
        }
        let Ok(ft) = e.file_type() else { continue };
        if ft.is_dir() {
            if depth < MAX_DEPTH && !SKIP_DIRS.iter().any(|s| s.eq_ignore_ascii_case(&name)) {
                walk(sys, &e.path(), &format!("{prefix}{name}/"), depth + 1, out, hidden);
            }
        } else if ft.is_file() || ft.is_symlink() {
            files.push(name);
        }
    }
    disc_members(dir, prefix, &files, hidden);
    for name in files {
        let Some(dot) = name.rfind('.') else { continue };
        let ext = name[dot + 1..].to_ascii_lowercase();
        // cap with headroom: hidden discs are dropped after the walk
        if !sys.accepts(&ext) || is_bios_set(&name) || out.len() >= MAX_ROMS_PER_SYSTEM * 2 {
            continue;
        }
        let stem = name[..dot].to_string();
        out.push(Rom { rel: format!("{prefix}{name}"), rel_stem: format!("{prefix}{stem}"), stem });
    }
}

/// "a/./b/../c" -> "a/c" (paths relative to the system folder; ".." past it is dropped).
fn norm_rel(p: &str) -> String {
    let mut parts: Vec<&str> = Vec::new();
    for c in p.split(|ch| ch == '/' || ch == '\\') {
        match c {
            "" | "." => {}
            ".." => { parts.pop(); }
            c => parts.push(c),
        }
    }
    parts.join("/")
}

/// Files named by .m3u / .cue sheets (and .bin/.img/.mdf twins of .cue/.ccd/.mds) are
/// discs of another entry: they get no cover of their own. Adds their paths relative
/// to the system folder (a playlist may point into a subfolder) to `hide`.
fn disc_members(dir: &Path, prefix: &str, files: &[String], hide: &mut HashMap<String, String>) {
    for f in files {
        let Some(dot) = f.rfind('.') else { continue };
        let ext = f[dot + 1..].to_ascii_lowercase();
        let twin = match ext.as_str() {
            "cue" => Some("bin"),
            "ccd" => Some("img"),
            "mds" => Some("mdf"),
            _ => None,
        };
        let owner = norm_rel(&format!("{prefix}{}", &f[..dot]));   /* the sheet's game: "Sub/Game" */
        if let Some(t) = twin {
            hide.insert(norm_rel(&format!("{prefix}{}.{t}", &f[..dot])), owner.clone());
        }
        if ext == "m3u" || ext == "cue" {
            let mut text = String::new();
            if let Ok(fh) = fs::File::open(dir.join(f)) {
                let _ = fh.take(64 * 1024).read_to_string(&mut text);
            }
            for line in text.lines() {
                let l = line.trim();
                let name = if ext == "cue" {
                    match l.strip_prefix("FILE ").and_then(|r| r.split('"').nth(1)) {
                        Some(n) => n,
                        None => continue,
                    }
                } else {
                    l
                };
                if !name.is_empty() && !name.starts_with('#') {
                    hide.insert(norm_rel(&format!("{prefix}{name}")), owner.clone());
                }
            }
        }
    }
}

/// Every art file (png / jpg / jpeg) of one system, listed once per folder instead
/// of up to 45 stats per game (same search order and folders as games_cover.c).
pub struct ArtCatalog {
    /// rel stems found in `<media>/<folder>/<kind>/` (any media root, any art kind).
    media: HashSet<String>,
    /// rel stems in our own default media folder, per downloaded kind bit.
    ours: [HashSet<String>; 3],
    /// rel stems in `<system dir>/media/covers`, `images`, `covers`, ...
    local: HashSet<String>,
}

fn list_stems(dir: &Path, prefix: &str, depth: usize, out: &mut HashSet<String>) {
    let Ok(rd) = fs::read_dir(dir) else { return };
    for e in rd.flatten() {
        let Ok(name) = e.file_name().into_string() else { continue };
        if name.starts_with('.') {
            continue;
        }
        let Ok(ft) = e.file_type() else { continue };
        if ft.is_dir() {
            if depth < MAX_DEPTH {
                list_stems(&e.path(), &format!("{prefix}{name}/"), depth + 1, out);
            }
            continue;
        }
        let Some(dot) = name.rfind('.') else { continue };
        let ext = name[dot + 1..].to_ascii_lowercase();
        if ext == "png" || ext == "jpg" || ext == "jpeg" {
            out.insert(format!("{prefix}{}", &name[..dot]));
        }
    }
}

impl ArtCatalog {
    /// `media_roots[0]` is the default (ours) media folder.
    pub fn build(media_roots: &[PathBuf], sd: &SystemDir) -> ArtCatalog {
        let mut c = ArtCatalog { media: HashSet::new(), ours: [HashSet::new(), HashSet::new(), HashSet::new()], local: HashSet::new() };
        for m in media_roots {
            for k in ART_KINDS {
                list_stems(&m.join(sd.sys.folder).join(k), "", 0, &mut c.media);
            }
        }
        if let Some(m) = media_roots.first() {
            for (i, (_, dir, _)) in crate::results::KINDS.iter().enumerate() {
                list_stems(&m.join(sd.sys.folder).join(dir), "", 0, &mut c.ours[i]);
            }
        }
        for local in ["media/covers", "media/3dboxes", "media/miximages", "images", "covers"] {
            list_stems(&sd.dir.join(local), "", 0, &mut c.local);
        }
        c
    }

    /// Any art the wall would show for `rom`.
    pub fn has_art(&self, rom: &Rom) -> bool {
        let base_differs = rom.rel_stem != rom.stem;
        self.media.contains(&rom.rel_stem) || self.local.contains(&rom.rel_stem) || (base_differs && (self.media.contains(&rom.stem) || self.local.contains(&rom.stem)))
    }

    /// Kinds (results::K_*) present in our default media folder for `rom`.
    pub fn our_kinds(&self, rom: &Rom) -> u8 {
        let mut k = 0;
        for (i, (bit, _, _)) in crate::results::KINDS.iter().enumerate() {
            if self.ours[i].contains(&rom.rel_stem) {
                k |= bit;
            }
        }
        k
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn m3u_hides_discs_in_subfolders() {
        let root = std::env::temp_dir().join(format!("pscan-{}", std::process::id()));
        let psx = root.join("psx");
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(psx.join("Metal Gear Solid")).unwrap();
        fs::write(psx.join("Metal Gear Solid.m3u"),
                  "Metal Gear Solid/Metal Gear Solid - Disc 1.chd\n./Metal Gear Solid/Metal Gear Solid - Disc 2.chd\n").unwrap();
        fs::write(psx.join("Metal Gear Solid/Metal Gear Solid - Disc 1.chd"), b"x").unwrap();
        fs::write(psx.join("Metal Gear Solid/Metal Gear Solid - Disc 2.chd"), b"x").unwrap();
        fs::write(psx.join("Einhander.chd"), b"x").unwrap();
        let sd = systems_in(&root, Some("psx"));
        let rels: Vec<&str> = sd[0].roms.iter().map(|r| r.rel.as_str()).collect();
        assert_eq!(rels, vec!["Einhander.chd", "Metal Gear Solid.m3u"]);
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn the_neo_geo_bios_is_no_game() {
        let root = std::env::temp_dir().join(format!("pscan-neo-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        fs::create_dir_all(root.join("neogeo")).unwrap();
        for f in ["neogeo.zip", "NeoGeo.7z", "testone.zip"] {
            fs::write(root.join("neogeo").join(f), b"x").unwrap();
        }
        let sd = systems_in(&root, Some("neogeo"));
        let rels: Vec<&str> = sd[0].roms.iter().map(|r| r.rel.as_str()).collect();
        assert_eq!(rels, ["testone.zip"]);
        let _ = fs::remove_dir_all(&root);
    }

    #[test]
    fn norm_rel_paths() {
        assert_eq!(norm_rel("a/./b/../c.chd"), "a/c.chd");
        assert_eq!(norm_rel("./x.chd"), "x.chd");
    }
}
