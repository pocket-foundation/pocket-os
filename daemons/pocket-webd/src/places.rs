// SPDX-License-Identifier: AGPL-3.0-only
//! Where a browser left a film or a book: `<card>/.pocketos/places.tsv`,
//! `V|B \t file \t a \t b \t unix time` (film: seconds, length; book: chapter or
//! page, permille of the whole). Only this daemon writes it; the handheld goes on
//! from there when it is newer than what it knows itself (core/companion.c), and
//! deletes it with its history.

use std::path::Path;
use std::sync::Mutex;

const KEEP: usize = 300;
static LOCK: Mutex<()> = Mutex::new(());

#[derive(Clone, Debug, PartialEq)]
pub struct Place {
    pub kind: char,
    pub path: String,
    pub a: f64,
    pub b: f64,
    pub when: i64,
}

fn parse(l: &str) -> Option<Place> {
    let f: Vec<&str> = l.split('\t').collect();
    let kind = match *f.first()? {
        "V" => 'V',
        "B" => 'B',
        _ => return None,
    };
    if f.len() != 5 {
        return None;
    }
    Some(Place { kind, path: f[1].into(), a: f[2].parse().ok()?, b: f[3].parse().ok()?, when: f[4].parse().ok()? })
}

/// Newest first.
pub fn read(dir: &Path) -> Vec<Place> {
    std::fs::read_to_string(dir.join("places.tsv")).unwrap_or_default().lines().filter_map(parse).collect()
}

pub fn save(dir: &Path, p: Place) -> std::io::Result<()> {
    if p.path.contains(['\t', '\n', '\r']) || !p.a.is_finite() || !p.b.is_finite() {
        return Err(std::io::ErrorKind::InvalidInput.into());
    }
    let _one = LOCK.lock().unwrap_or_else(|e| e.into_inner());
    let mut all = read(dir);
    all.retain(|x| x.kind != p.kind || x.path != p.path);
    all.insert(0, p);
    all.truncate(KEEP);
    let text: String = all.iter().map(|x| format!("{}\t{}\t{}\t{}\t{}\n", x.kind, x.path, x.a, x.b, x.when)).collect();
    let tmp = dir.join("places.tsv.tmp");
    std::fs::write(&tmp, text).and_then(|_| std::fs::rename(&tmp, dir.join("places.tsv"))).map_err(|e| {
        let _ = std::fs::remove_file(&tmp);
        e
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn newest_first_one_per_file() {
        let d = std::env::temp_dir().join(format!("pwd-places-{}", std::process::id()));
        std::fs::create_dir_all(&d).unwrap();
        let p = |path: &str, a: f64, when| Place { kind: 'V', path: path.into(), a, b: 90.0, when };
        save(&d, p("/v/a.mkv", 12.5, 5)).unwrap();
        save(&d, p("/v/ü b.mkv", 3.0, 6)).unwrap();
        save(&d, p("/v/a.mkv", 40.0, 7)).unwrap();
        assert_eq!(read(&d), vec![p("/v/a.mkv", 40.0, 7), p("/v/ü b.mkv", 3.0, 6)]);
        assert!(save(&d, p("/v/a\tb", 1.0, 1)).is_err());
        std::fs::remove_dir_all(&d).unwrap();
    }
}
