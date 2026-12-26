// SPDX-License-Identifier: AGPL-3.0-only
//! Bundled MAME / FBNeo short-name list (docs/ux/scraper.md §10.4):
//! `/usr/share/pocket-scraper/arcade-names.tsv.gz`, `short<TAB>full title` sorted by
//! short name, built by scripts/build-arcade-names.py from libretro-database
//! (CC BY-SA 4.0). Inflated in memory only when an arcade system is processed.

use std::io::Read;
use std::path::PathBuf;

const MAX_PLAIN: u64 = 4 * 1024 * 1024;

pub fn is_arcade(folder: &str) -> bool {
    matches!(folder, "arcade" | "mame" | "fbneo" | "neogeo" | "cps1" | "cps2" | "cps3")
}

fn data_paths() -> Vec<PathBuf> {
    let mut v = Vec::new();
    if let Some(p) = std::env::var_os("POCKET_SCRAPER_DATA") {
        v.push(PathBuf::from(p).join("arcade-names.tsv.gz"));
    }
    v.push(PathBuf::from("/usr/share/pocket-scraper/arcade-names.tsv.gz"));
    if let Ok(exe) = std::env::current_exe() {
        // Desktop: target/release/pocket-scraper -> ../../data
        if let Some(d) = exe.parent().and_then(|p| p.parent()).and_then(|p| p.parent()) {
            v.push(d.join("data/arcade-names.tsv.gz"));
        }
    }
    v
}

pub struct Names {
    text: String,
    /// Byte offsets of line starts, sorted by short name (file order).
    lines: Vec<u32>,
}

impl Names {
    pub fn load() -> Option<Names> {
        for p in data_paths() {
            let Ok(f) = std::fs::File::open(&p) else { continue };
            let mut text = String::new();
            if flate2::read::GzDecoder::new(f).take(MAX_PLAIN).read_to_string(&mut text).is_err() {
                continue;
            }
            return Some(Names::from_text(text));
        }
        None
    }

    pub fn from_text(text: String) -> Names {
        let mut lines = Vec::new();
        let mut at = 0usize;
        for l in text.split_inclusive('\n') {
            if l.contains('\t') {
                lines.push(at as u32);
            }
            at += l.len();
        }
        Names { text, lines }
    }

    fn entry(&self, i: usize) -> (&str, &str) {
        let s = &self.text[self.lines[i] as usize..];
        let l = s.split('\n').next().unwrap_or("");
        l.split_once('\t').unwrap_or((l, ""))
    }

    /// Full title for a set name (`sf2` -> `Street Fighter II: The World Warrior (World 910522)`).
    pub fn title(&self, short: &str) -> Option<&str> {
        let key = short.to_ascii_lowercase();
        let i = self.lines.binary_search_by(|&off| {
            let s = &self.text[off as usize..];
            let k = s.split('\t').next().unwrap_or("");
            k.as_bytes().cmp(key.as_bytes())
        });
        i.ok().map(|i| self.entry(i).1).filter(|t| !t.is_empty())
    }

    #[allow(dead_code)] // tests / kept API
    pub fn len(&self) -> usize {
        self.lines.len()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn lookup() {
        let n = Names::from_text("1941\t1941 - Counter Attack (World)\nmslug\tMetal Slug - Super Vehicle-001\nsf2\tStreet Fighter II: The World Warrior (World 910522)\n".into());
        assert_eq!(n.len(), 3);
        assert_eq!(n.title("SF2"), Some("Street Fighter II: The World Warrior (World 910522)"));
        assert_eq!(n.title("1941"), Some("1941 - Counter Attack (World)"));
        assert_eq!(n.title("sf2ce"), None);
    }

    #[test]
    fn bundled_file() {
        let p = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("data/arcade-names.tsv.gz");
        let f = std::fs::File::open(p).unwrap();
        let mut text = String::new();
        flate2::read::GzDecoder::new(f).read_to_string(&mut text).unwrap();
        let n = Names::from_text(text);
        assert!(n.len() > 5000);
        assert!(n.title("mslug").unwrap().starts_with("Metal Slug"));
    }

    /// cps1 / cps2 / cps3 folders hold FBNeo short names too: `sf2.zip` gets its
    /// full title from the bundled list and that title finds the thumbnail.
    #[test]
    fn cps_folders_are_arcade() {
        for f in ["cps1", "cps2", "cps3", "arcade", "neogeo"] {
            assert!(is_arcade(f), "{f}");
            assert!(crate::systems::find(f).is_some());
        }
        assert!(!is_arcade("snes"));
        let p = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("data/arcade-names.tsv.gz");
        let mut text = String::new();
        flate2::read::GzDecoder::new(std::fs::File::open(p).unwrap()).read_to_string(&mut text).unwrap();
        let n = Names::from_text(text);
        let title = n.title("sf2").unwrap();
        assert_eq!(title, "Street Fighter II: The World Warrior (World 910522)");
        let idx = crate::index::Index::from_entries(["Street Fighter II_ The World Warrior (World 910522)", "Metal Slug - Super Vehicle-001"].iter().map(|s| (s.to_string(), 7)));
        let m = crate::names::best_match("sf2", Some(title), &idx, 7, true).unwrap();
        assert_eq!(m.name, "Street Fighter II_ The World Warrior (World 910522)");
        assert!(m.score >= crate::names::FOUND);
    }
}
