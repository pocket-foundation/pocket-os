// SPDX-License-Identifier: AGPL-3.0-only
//! scraper.conf (`<card>/.pocketos/scraper.conf`, `key=value`): the choices that
//! must survive a pause / resume (docs/ux/scraper.md §5.1). Written by the UI,
//! read here on every start. Unknown keys are ignored (older files carry
//! `source` and `ss_*` lines of the removed ScreenScraper source).
//!
//!   region=us,eu,wor,jp   preferred regions for box art and names
//!   hash=1                read each file (<= 64 MB) for its CRC32 (db.rs)
//!   unsure=ask|use        similar-name art is held back for review, or used
//!   details=names,tidy,date,genre,players

use std::fs;
use std::path::Path;

pub const D_NAMES: u8 = 1;
pub const D_TIDY: u8 = 2;
pub const D_DATE: u8 = 4;
pub const D_GENRE: u8 = 8;
pub const D_PLAYERS: u8 = 16;
pub const D_ALL: u8 = 31;
const DETAILS: [(u8, &str); 5] = [(D_NAMES, "names"), (D_TIDY, "tidy"), (D_DATE, "date"), (D_GENRE, "genre"), (D_PLAYERS, "players")];

#[derive(Clone, Debug)]
pub struct Conf {
    pub regions: Vec<String>,
    pub hash: bool,
    pub stage_unsure: bool,
    /// D_* bits written to gamelist.xml.
    pub details: u8,
}

impl Conf {
    /// Missing file = defaults.
    pub fn load(p: &Path) -> Conf {
        let mut c = Conf { regions: vec!["us".into(), "eu".into(), "wor".into(), "jp".into()], hash: true, stage_unsure: true, details: D_ALL };
        let Ok(s) = fs::read_to_string(p) else { return c };
        for l in s.lines().take(200) {
            let Some((k, v)) = l.split_once('=') else { continue };
            let v = v.trim();
            match k.trim() {
                "region" if !v.is_empty() => c.regions = v.split(',').map(|x| x.trim().to_ascii_lowercase()).filter(|x| !x.is_empty()).collect(),
                "hash" => c.hash = v != "0",
                "unsure" => c.stage_unsure = v != "use",
                "details" => c.details = DETAILS.iter().filter(|(_, n)| v.split(',').any(|x| x.trim() == *n)).fold(0, |a, (b, _)| a | b),
                _ => {}
            }
        }
        c
    }

    /// No-Intro region words in the preferred order.
    pub fn region_words(&self) -> Vec<String> {
        let w = |c: &str| match c {
            "us" => "usa",
            "eu" => "europe",
            "jp" => "japan",
            _ => "world",
        };
        self.regions.iter().map(|c| w(c).to_string()).collect()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn load_ignores_old_keys() {
        let dir = std::env::temp_dir().join(format!("pocket-scraper-conf-{}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        let p = dir.join("scraper.conf");
        fs::write(&p, "source=both\nss_user=me\nss_password=x1:00:00\nss_region=jp\nregion=eu,wor\nhash=0\nunsure=use\ndetails=names,genre,desc\n").unwrap();
        let c = Conf::load(&p);
        assert_eq!(c.region_words(), vec!["europe", "world"]);
        assert_eq!((c.hash, c.stage_unsure, c.details), (false, false, D_NAMES | D_GENRE));
        let d = Conf::load(&dir.join("none.conf"));
        assert_eq!((d.hash, d.stage_unsure, d.details, d.regions.len()), (true, true, D_ALL, 4));
        let _ = fs::remove_dir_all(dir);
    }
}
