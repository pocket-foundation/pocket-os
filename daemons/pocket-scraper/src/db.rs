// SPDX-License-Identifier: AGPL-3.0-only
//! libretro-database game list of one system (docs/ux/scraper.md §13): the
//! official name of a game by the CRC32 of its file (or the disc serial), plus
//! year, developer, publisher, genre and players. No account.
//!
//! Source: `rdb/<System>.rdb` of github.com/libretro/libretro-database (the
//! compiled form of its metadat / dat files; plain file download, not the
//! GitHub API). One download per system (about 1-2 MB for cartridge systems,
//! 8 MB for PlayStation), only inside a `run` the user started, kept on the card
//! as `<media>/<system>/.pocket-scraper/game-db.tsv` next to the art list and
//! fetched again after the same 14 days. A failed download falls back to the old
//! copy, then to name matching alone.
//!
//! rdb format: "RARCHDB\0", u64 BE offset of the trailing metadata, then one
//! MessagePack map per game (keys name, crc (4 bytes), serial, releaseyear,
//! releasemonth, developer, publisher, genre, users, ...) ended by nil.

use std::collections::HashMap;
use std::fs;
use std::io::{Read, Write};
use std::path::Path;
use std::time::UNIX_EPOCH;

use crate::arcade;
use crate::names;
use crate::net::{encode_segment, Net};
use crate::romid::{self, serial_key};
use crate::systems::System;

const BASE: &str = "https://raw.githubusercontent.com/libretro/libretro-database/master/rdb";
/// First line of the card copy; another version is fetched again.
const MAGIC: &str = "# pocket-scraper game-db 2";
/// Largest rdb read (PlayStation is 8 MB).
const MAX_RDB: u64 = 24 * 1024 * 1024;

/// Details for gamelist.xml (ES-DE field names).
#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct Meta {
    /// Official (No-Intro / Redump) name: "Advance Wars 2 - Black Hole Rising (USA)".
    pub name: Option<String>,
    pub fields: Vec<(&'static str, String)>,
}

#[derive(Debug, Clone, Default, PartialEq, Eq)]
pub struct Entry {
    pub name: String,
    pub year: u32,
    pub month: u32,
    pub developer: String,
    pub publisher: String,
    pub genre: String,
    pub users: u32,
}

impl Entry {
    pub fn meta(&self) -> Meta {
        let mut f = Vec::new();
        if self.year >= 1970 {
            f.push(("releasedate", format!("{:04}{:02}01T000000", self.year, self.month.clamp(1, 12))));
        }
        for (tag, v) in [("developer", &self.developer), ("publisher", &self.publisher), ("genre", &self.genre)] {
            if !v.is_empty() {
                f.push((tag, v.clone()));
            }
        }
        if self.users > 0 {
            f.push(("players", self.users.to_string()));
        }
        Meta { name: Some(self.name.clone()), fields: f }
    }
}

#[derive(Default)]
pub struct Db {
    entries: Vec<Entry>,
    by_crc: HashMap<u32, u32>,
    by_serial: HashMap<String, u32>,
    by_name: HashMap<String, u32>,
    /// names::title_key of the title without tags -> the entry that says most.
    by_title: HashMap<String, u32>,
    /// Arcade short name ("sf2").
    by_set: HashMap<String, u32>,
}

/// The lists of one system. Every arcade folder uses FBNeo's (it has the year);
/// mame adds the sets only MAME 2003-Plus knows.
fn lists(sys: &System) -> Vec<&'static str> {
    match sys.folder {
        "mame" => vec!["FBNeo - Arcade Games", "MAME 2003-Plus"],
        f if arcade::is_arcade(f) => vec!["FBNeo - Arcade Games"],
        _ => vec![sys.libretro],
    }
}

fn title_of(name: &str) -> String {
    names::title_key(&names::split_tags(name).0)
}

// ---- MessagePack subset used by rdb files -------------------------------------

enum V<'a> {
    Nil,
    Num(u64),
    Bytes(&'a [u8]),
    Map(usize),
    Other,
}

struct Rd<'a> {
    d: &'a [u8],
    p: usize,
}

impl<'a> Rd<'a> {
    fn take(&mut self, n: usize) -> Option<&'a [u8]> {
        let s = self.d.get(self.p..self.p.checked_add(n)?)?;
        self.p += n;
        Some(s)
    }
    fn be(&mut self, n: usize) -> Option<u64> {
        Some(self.take(n)?.iter().fold(0u64, |a, b| (a << 8) | *b as u64))
    }
    fn value(&mut self) -> Option<V<'a>> {
        let t = *self.d.get(self.p)?;
        self.p += 1;
        Some(match t {
            0x00..=0x7f => V::Num(t as u64),
            0x80..=0x8f => V::Map((t & 0x0f) as usize),
            0xa0..=0xbf => V::Bytes(self.take((t & 0x1f) as usize)?),
            0xc0 => V::Nil,
            0xc2 | 0xc3 => V::Num((t & 1) as u64),
            0xc4 | 0xd9 => {
                let n = self.be(1)? as usize;
                V::Bytes(self.take(n)?)
            }
            0xc5 | 0xda => {
                let n = self.be(2)? as usize;
                V::Bytes(self.take(n)?)
            }
            0xc6 | 0xdb => {
                let n = self.be(4)? as usize;
                V::Bytes(self.take(n)?)
            }
            0xca | 0xcb => {
                self.take(if t == 0xca { 4 } else { 8 })?;
                V::Other
            }
            0xcc..=0xcf => V::Num(self.be(1usize << (t - 0xcc))?),
            0xd0..=0xd3 => V::Num(self.be(1usize << (t - 0xd0))?),
            0xde => V::Map(self.be(2)? as usize),
            0xdf => V::Map(self.be(4)? as usize),
            0x90..=0x9f | 0xdc | 0xdd => {
                let n = match t {
                    0xdc => self.be(2)? as usize,
                    0xdd => self.be(4)? as usize,
                    _ => (t & 0x0f) as usize,
                };
                for _ in 0..n {
                    self.value()?;
                }
                V::Other
            }
            _ => return None,
        })
    }
}

fn text(b: &[u8]) -> String {
    String::from_utf8_lossy(b).replace(['\t', '\n', '\r'], " ").trim().to_string()
}

impl Db {
    /// Parses an rdb file. None when it is not one.
    pub fn parse_rdb(d: &[u8]) -> Option<Db> {
        if d.len() < 16 || &d[..8] != b"RARCHDB\0" {
            return None;
        }
        let mut r = Rd { d, p: 16 };
        let mut db = Db::default();
        while let Some(V::Map(n)) = r.value() {
            let mut e = Entry::default();
            let (mut crc, mut serials, mut set) = (None, Vec::new(), String::new());
            for _ in 0..n {
                let V::Bytes(k) = r.value()? else { return None };
                let v = r.value()?;
                match (k, v) {
                    (b"name", V::Bytes(b)) => e.name = text(b),
                    (b"developer", V::Bytes(b)) => e.developer = text(b),
                    (b"publisher", V::Bytes(b)) => e.publisher = text(b),
                    (b"genre", V::Bytes(b)) => e.genre = text(b),
                    (b"crc", V::Bytes(b)) if b.len() == 4 => crc = Some(u32::from_be_bytes([b[0], b[1], b[2], b[3]])),
                    (b"serial", V::Bytes(b)) => serials.push(text(b)),
                    (b"rom_name", V::Bytes(b)) => set = text(b).strip_suffix(".zip").unwrap_or("").to_lowercase(),
                    (b"releaseyear", V::Num(x)) => e.year = x as u32,
                    (b"releasemonth", V::Num(x)) => e.month = x as u32,
                    (b"users", V::Num(x)) => e.users = x as u32,
                    (_, V::Map(_)) => return None,
                    _ => {}
                }
            }
            if !e.name.is_empty() {
                db.push(e, crc, &serials, &set);
            }
        }
        (!db.entries.is_empty()).then_some(db)
    }

    /// Adds the sets of `o` this list does not have.
    fn join(&mut self, o: Db) {
        for (set, i) in &o.by_set {
            if !self.by_set.contains_key(set) {
                self.push(o.entries[*i as usize].clone(), None, &[], set);
            }
        }
    }

    /// Fills what an entry leaves out from other entries of the same game: first the
    /// same name (NES lists each game twice, with details on one of them), then other
    /// releases of the title, and only what those agree on. The year is the first release.
    fn complete(&mut self) {
        for by_title in [false, true] {
            let mut groups: HashMap<String, Vec<usize>> = HashMap::new();
            for (i, e) in self.entries.iter().enumerate() {
                let k = if by_title { title_of(&e.name) } else { e.name.to_lowercase() };
                if !k.is_empty() {
                    groups.entry(k).or_default().push(i);
                }
            }
            for g in groups.values().filter(|g| g.len() > 1) {
                let one = |f: fn(&Entry) -> &String| -> String {
                    let mut v = g.iter().map(|&i| f(&self.entries[i])).filter(|s| !s.is_empty());
                    let first = v.next().cloned().unwrap_or_default();
                    if by_title && v.any(|s| !s.eq_ignore_ascii_case(&first)) { String::new() } else { first }
                };
                let (dev, publ, genre) = (one(|e| &e.developer), one(|e| &e.publisher), one(|e| &e.genre));
                let (year, month) = g.iter().map(|&i| &self.entries[i]).filter(|e| e.year >= 1970).map(|e| (e.year, if e.month == 0 { 13 } else { e.month })).min().unwrap_or((0, 0));
                let users = g.iter().map(|&i| self.entries[i].users).max().unwrap_or(0);
                for &i in g {
                    let e = &mut self.entries[i];
                    for (to, from) in [(&mut e.developer, &dev), (&mut e.publisher, &publ), (&mut e.genre, &genre)] {
                        if to.is_empty() {
                            to.clone_from(from);
                        }
                    }
                    if e.year < 1970 {
                        (e.year, e.month) = (year, month % 13);
                    }
                    if e.users == 0 {
                        e.users = users;
                    }
                }
            }
        }
        self.index_titles();
    }

    fn index_titles(&mut self) {
        let mut best: HashMap<String, (usize, u32)> = HashMap::new();
        for (i, e) in self.entries.iter().enumerate() {
            let (k, n) = (title_of(&e.name), e.meta().fields.len());
            if !k.is_empty() && n > 0 && best.get(&k).map(|b| n > b.0).unwrap_or(true) {
                best.insert(k, (n, i as u32));
            }
        }
        self.by_title = best.into_iter().map(|(k, (_, i))| (k, i)).collect();
    }

    fn push(&mut self, e: Entry, crc: Option<u32>, serials: &[String], set: &str) {
        let i = self.entries.len() as u32;
        if let Some(c) = crc {
            self.by_crc.entry(c).or_insert(i);
        }
        for s in serials {
            self.by_serial.entry(serial_key(s)).or_insert(i);
        }
        if !set.is_empty() {
            self.by_set.entry(set.to_string()).or_insert(i);
        }
        self.by_name.entry(e.name.to_lowercase()).or_insert(i);
        self.entries.push(e);
    }

    #[cfg(test)]
    pub fn len(&self) -> usize {
        self.entries.len()
    }

    pub fn by_crc(&self, crc: u32) -> Option<&Entry> {
        self.by_crc.get(&crc).map(|&i| &self.entries[i as usize])
    }

    pub fn by_serial(&self, serial: &str) -> Option<&Entry> {
        self.by_serial.get(&serial_key(serial)).map(|&i| &self.entries[i as usize])
    }

    /// The file is already named like the official entry (case ignored).
    pub fn by_name(&self, stem: &str) -> Option<&Entry> {
        self.by_name.get(&stem.to_lowercase()).map(|&i| &self.entries[i as usize])
    }

    pub fn by_title(&self, name: &str) -> Option<&Entry> {
        self.by_title.get(&title_of(name)).map(|&i| &self.entries[i as usize])
    }

    pub fn by_set(&self, set: &str) -> Option<&Entry> {
        self.by_set.get(&set.to_lowercase()).map(|&i| &self.entries[i as usize])
    }

    /// Compact card copy: `crc hex, serials (|), name, year, month, developer, publisher, genre, users, arcade set`.
    fn save(&self, path: &Path) -> std::io::Result<()> {
        let mut crcs: HashMap<u32, u32> = HashMap::new();
        for (c, i) in &self.by_crc {
            crcs.insert(*i, *c);
        }
        let mut serials: HashMap<u32, Vec<&str>> = HashMap::new();
        for (s, i) in &self.by_serial {
            serials.entry(*i).or_default().push(s);
        }
        let sets: HashMap<u32, &str> = self.by_set.iter().map(|(s, i)| (*i, s.as_str())).collect();
        let mut body = format!("{MAGIC}\n");
        for (i, e) in self.entries.iter().enumerate() {
            let i = i as u32;
            let crc = crcs.get(&i).map(|c| format!("{c:08x}")).unwrap_or_default();
            let ser = serials.get(&i).map(|v| v.join("|")).unwrap_or_default();
            body.push_str(&format!("{crc}\t{ser}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\n", e.name, e.year, e.month, e.developer, e.publisher, e.genre, e.users, sets.get(&i).copied().unwrap_or("")));
        }
        if let Some(d) = path.parent() {
            fs::create_dir_all(d)?;
        }
        let tmp = path.with_extension("tsv.tmp");
        fs::File::create(&tmp)?.write_all(body.as_bytes())?;
        fs::rename(tmp, path)
    }

    fn load(path: &Path) -> Option<Db> {
        let s = fs::read_to_string(path).ok()?;
        if s.lines().next() != Some(MAGIC) {
            return None;
        }
        let mut db = Db::default();
        for l in s.lines().skip(1) {
            let f: Vec<&str> = l.split('\t').collect();
            if f.len() < 10 || f[2].is_empty() {
                continue;
            }
            let e = Entry {
                name: f[2].into(),
                year: f[3].parse().unwrap_or(0),
                month: f[4].parse().unwrap_or(0),
                developer: f[5].into(),
                publisher: f[6].into(),
                genre: f[7].into(),
                users: f[8].parse().unwrap_or(0),
            };
            let serials: Vec<String> = f[1].split('|').filter(|x| !x.is_empty()).map(str::to_string).collect();
            db.push(e, u32::from_str_radix(f[0], 16).ok(), &serials, f[9]);
        }
        db.index_titles();
        (!db.entries.is_empty()).then_some(db)
    }
}

fn mtime(path: &Path) -> u64 {
    fs::metadata(path).and_then(|m| m.modified()).ok().and_then(|t| t.duration_since(UNIX_EPOCH).ok()).map(|d| d.as_secs()).unwrap_or(0)
}

/// The system's list: the card copy when it was saved at `newer_than` (unix time) or
/// later, else one download (when `net`), else the old copy. None = match by name only.
pub fn load(net_client: &Net, sys: &System, cache: &Path, net: bool, newer_than: u64) -> Option<Db> {
    if !net {
        return Db::load(cache);
    }
    if mtime(cache) >= newer_than {
        if let Some(db) = Db::load(cache) {
            return Some(db);
        }
    }
    let mut got: Option<Db> = None;
    for list in lists(sys) {
        let url = format!("{BASE}/{}.rdb", encode_segment(list));
        let one = net_client.get(&url, "application/octet-stream").ok().and_then(|r| {
            let mut buf = Vec::new();
            r.into_reader().take(MAX_RDB).read_to_end(&mut buf).ok()?;
            Db::parse_rdb(&buf)
        });
        match (&mut got, one) {
            (Some(a), Some(b)) => a.join(b),
            (None, Some(b)) => got = Some(b),
            (_, None) => return Db::load(cache),   // never half a list for 14 days
        }
    }
    let mut db = got?;
    db.complete();
    if let Err(e) = db.save(cache) {
        eprintln!("pocket-scraper: {}: game list not saved: {e}", sys.folder);
    }
    Some(db)
}

/// The database entry of one file: CRC32 of the game (when `hash`), a disc serial,
/// a file already carrying the official name; then only the same title, from the
/// file name or `alt` (the name shown). `true` = it is exactly this release: its
/// name is official. Arcade sets go by their short name.
pub fn find<'a>(db: &'a Db, sys: &System, rom_path: &Path, stem: &str, alt: Option<&str>, hash: bool) -> Option<(&'a Entry, bool)> {
    if arcade::is_arcade(sys.folder) {
        return db.by_set(stem).map(|e| (e, false));
    }
    if hash {
        // A CRC miss (patched or re-ripped disc) still tries the disc serial.
        let e = romid::by_crc(rom_path, &|x| sys.accepts(x), |c| db.by_crc(c)).or_else(|| romid::disc_serial(rom_path).and_then(|s| db.by_serial(&s)));
        if let Some(e) = e {
            return Some((e, true));
        }
    }
    db.by_name(stem).map(|e| (e, true)).or_else(|| db.by_title(stem).or_else(|| db.by_title(alt?)).map(|e| (e, false)))
}

#[cfg(test)]
mod tests {
    use super::*;

    fn rdb() -> Vec<u8> {
        let mut d = b"RARCHDB\0".to_vec();
        d.extend_from_slice(&[0; 8]);
        let s = |d: &mut Vec<u8>, t: &str| {
            d.push(0xa0 + t.len() as u8);
            d.extend_from_slice(t.as_bytes());
        };
        d.push(0x88);
        s(&mut d, "name");
        d.extend_from_slice(&[0xd9, 40]);
        d.extend_from_slice(b"Advance Wars 2 - Black Hole Rising (USA)");
        s(&mut d, "genre");
        s(&mut d, "Strategy");
        s(&mut d, "users");
        d.extend_from_slice(&[0xcc, 4]);
        s(&mut d, "releaseyear");
        d.extend_from_slice(&[0xcd, 0x07, 0xd3]);
        s(&mut d, "releasemonth");
        d.extend_from_slice(&[0xcc, 6]);
        s(&mut d, "developer");
        s(&mut d, "Intelligent Systems");
        s(&mut d, "crc");
        d.extend_from_slice(&[0xc4, 4, 0xcb, 0xf4, 0x39, 0x26]);
        s(&mut d, "serial");
        d.extend_from_slice(&[0xc4, 10]);
        d.extend_from_slice(b"SLUS-00594");
        d.push(0xc0);
        d
    }

    /// Opt-in check against a real file: POCKET_RDB_TEST=<path to "Nintendo - Game Boy Advance.rdb">.
    #[test]
    fn real_rdb_when_given() {
        let Some(p) = std::env::var_os("POCKET_RDB_TEST") else { return };
        let db = Db::parse_rdb(&fs::read(p).unwrap()).unwrap();
        assert!(db.len() > 2000, "{} entries", db.len());
        let e = db.by_name("Advance Wars 2 - Black Hole Rising (Europe) (En,Fr,De,Es,It)").unwrap();
        assert_eq!((e.genre.as_str(), e.users, e.year, e.developer.as_str()), ("Strategy", 4, 2003, "Intelligent Systems"));
        assert_eq!(db.by_crc(0x5A09_AAE6).map(|x| x.name.as_str()), Some(e.name.as_str()));
    }

    /// Opt-in: POCKET_RDB_DIR=<folder of .rdb files> prints how much each list knows
    /// about retail releases before and after `complete`.
    #[test]
    fn coverage_when_given() {
        let Some(d) = std::env::var_os("POCKET_RDB_DIR") else { return };
        let mut files: Vec<_> = fs::read_dir(d).unwrap().flatten().map(|e| e.path()).collect();
        files.sort();
        for p in files {
            let mut db = Db::parse_rdb(&fs::read(&p).unwrap()).unwrap();
            let pct = |db: &Db| {
                let (mut n, mut ok) = (0, 0);
                for (name, &i) in &db.by_name {
                    if !["(usa", "(europe", "(world"].iter().any(|r| name.contains(r)) || ["(beta", "(proto", "(unl", "(demo", "(pirate", "(hack", "aftermarket", "["].iter().any(|r| name.contains(r)) {
                        continue;
                    }
                    let e = &db.entries[i as usize];
                    n += 1;
                    ok += (e.year > 0 && !(e.developer.is_empty() && e.publisher.is_empty())) as usize;
                }
                (n, ok * 100 / n.max(1))
            };
            let before = pct(&db);
            db.complete();
            println!("{:50} {:6} games, year + maker {:3} % -> {:3} %", p.file_stem().unwrap().to_string_lossy(), before.0, before.1, pct(&db).1);
        }
    }

    #[test]
    fn gaps_are_filled_only_where_releases_agree() {
        let e = |name: &str, year: u32, dev: &str, publ: &str| Entry { name: name.into(), year, developer: dev.into(), publisher: publ.into(), ..Entry::default() };
        let mut db = Db::default();
        db.push(e("Kirby (USA)", 0, "", ""), Some(1), &[], "");
        db.push(e("Kirby (USA)", 1993, "HAL", "Nintendo"), Some(2), &[], "");
        db.push(e("Kirby (Europe)", 0, "", ""), Some(3), &[], "");
        db.push(e("Batman (USA)", 1990, "Sunsoft", "Sunsoft"), Some(4), &[], "");
        db.push(e("Batman (Japan)", 1989, "Other", "Sunsoft"), Some(5), &[], "");
        db.push(e("Batman (Europe)", 0, "", ""), Some(6), &[], "");
        db.push(e("Street Fighter II (World)", 1991, "", "Capcom"), Some(7), &[], "sf2");
        db.complete();
        let g = |c| { let x: &Entry = db.by_crc(c).unwrap(); (x.year, x.developer.as_str(), x.publisher.as_str()) };
        assert_eq!((g(1), g(3)), ((1993, "HAL", "Nintendo"), (1993, "HAL", "Nintendo")));
        assert_eq!((g(5), g(6)), ((1989, "Other", "Sunsoft"), (1989, "", "Sunsoft")));
        assert_eq!(db.by_name("kirby (usa)").unwrap().year, 1993);
        let no = Path::new("/nonexistent");
        let (nes, cps) = (crate::systems::find("nes").unwrap(), crate::systems::find("cps1").unwrap());
        assert_eq!(find(&db, nes, no, "Kirby", None, true).map(|(e, x)| (e.year, x)), Some((1993, false)));
        assert_eq!(find(&db, nes, no, "k1", Some("Kirby"), true).map(|(e, _)| e.year), Some(1993));
        assert_eq!(find(&db, cps, no, "SF2", None, true).map(|(e, x)| (e.year, x)), Some((1991, false)));
        assert!(find(&db, cps, no, "Kirby", None, true).is_none());
    }

    #[test]
    fn parse_lookup_and_cache() {
        let db = Db::parse_rdb(&rdb()).unwrap();
        assert_eq!(db.len(), 1);
        let e = db.by_crc(0xCBF4_3926).unwrap();
        assert_eq!(e.name, "Advance Wars 2 - Black Hole Rising (USA)");
        let m = e.meta();
        assert!(m.fields.contains(&("releasedate", "20030601T000000".into())));
        assert!(m.fields.contains(&("players", "4".into())) && m.fields.contains(&("genre", "Strategy".into())));
        assert!(db.by_serial("SLUS_005.94").is_some() && db.by_name("advance wars 2 - black hole rising (usa)").is_some());
        assert!(Db::parse_rdb(b"not an rdb file!!").is_none());

        let dir = std::env::temp_dir().join(format!("pocket-scraper-db-{}", std::process::id()));
        fs::create_dir_all(&dir).unwrap();
        let c = dir.join("game-db.tsv");
        db.save(&c).unwrap();
        let back = Db::load(&c).unwrap();
        assert_eq!(back.by_crc(0xCBF4_3926), Some(e));
        assert!(back.by_serial("SLUS-00594").is_some());
        // CRC of a file, and the serial inside a disc image.
        fs::write(dir.join("odd name.gba"), b"123456789").unwrap();
        let gba = crate::systems::find("gba").unwrap();
        assert_eq!(find(&back, gba, &dir.join("odd name.gba"), "odd name", None, true).map(|(e, x)| (e.users, x)), Some((4, true)));
        assert!(find(&back, gba, &dir.join("odd name.gba"), "odd name", None, false).is_none());
        fs::write(&c, "# pocket-scraper game-db 1\n").unwrap();
        assert!(Db::load(&c).is_none(), "a copy of the old format is fetched again");
        let _ = fs::remove_dir_all(dir);
    }
}
