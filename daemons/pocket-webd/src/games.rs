// SPDX-License-Identifier: AGPL-3.0-only
//! What the handheld knows about its games, read from its own files in
//! `<card>/.pocketos` (formats: frontend/src/domains/games/games_*.h). The UI is
//! the only writer of play time (playtime.tsv, playdays.tsv) and of the library
//! (games.tsv): nothing is scanned or counted here. Favourites and finished
//! marks are changed by both sides, each time read, changed in one line and put
//! back under one lock (marks.lock), never from an older copy.
//!
//! The sums and orders are the handheld's (games_stats.c); testdata/games is a
//! card both sides must read the same way.

use serde_json::{json, Value};
use std::collections::HashMap;
use std::io::Write;
use std::os::fd::AsRawFd;
use std::os::unix::fs::MetadataExt;
use std::path::{Path, PathBuf};
use std::sync::Mutex;

const MAX_FILE: u64 = 32 << 20;
const CLOCK_OK: i64 = 1_735_689_600; // core/clock.h: earlier = the clock is not set
pub const WEEK: i64 = 7;
pub const FAVORITES: &str = "favorites.tsv";
pub const FINISHED: &str = "finished.tsv";
/// Gone games a browser forgot: hidden here now, dropped by the handheld (it owns the play time).
pub const FORGET: &str = "forget.tsv";

#[derive(Clone, Default, Debug)]
pub struct Game {
    pub folder: String,
    pub rel: String,
    root: usize,
    dir: String,
    pub title: String,
    genre: String,
    year: u32,
    maker: String,
    players: String,
    fav: bool,
    image: String,
}

#[derive(Clone, Copy, Default, Debug)]
struct Time {
    secs: i64,
    plays: i64,
    first: i64,
    last: i64,
}

#[derive(Default)]
pub struct Data {
    roots: Vec<PathBuf>,
    systems: Vec<(String, String, String)>, // folder, tag, full name
    games: Vec<Game>,
    by: HashMap<String, usize>,
    times: Vec<(String, Time)>,
    time_of: HashMap<String, usize>,
    names: HashMap<i64, String>,
    days: Vec<(i64, Vec<(i64, i64)>)>, // day number -> (game, seconds)
    since: i64,
    tz: String,
    favs: HashMap<String, bool>,
    done: HashMap<String, (i64, i64)>,
    forgot: std::collections::HashSet<String>,
    /// playtime.tsv and playdays.tsv as they are on the card, `forgot` included.
    all_times: String,
    all_days: String,
}

fn key(folder: &str, rel: &str) -> String {
    format!("{folder}\t{rel}")
}

fn split(k: &str) -> (&str, &str) {
    k.split_once('\t').unwrap_or(("", k))
}

/// The id of a game in the API: the same for as long as its file keeps its name.
pub fn id_of(k: &str) -> String {
    format!("{:016x}", crate::media::fnv(0xcbf2_9ce4_8422_2325, k.as_bytes()))
}

// ---------------------------------------------------------------- calendar

fn from_civil(y: i64, m: i64, d: i64) -> i64 {
    let y = if m <= 2 { y - 1 } else { y };
    let era = y.div_euclid(400);
    let yoe = y - era * 400;
    let doy = (153 * (if m > 2 { m - 3 } else { m + 9 }) + 2) / 5 + d - 1;
    era * 146_097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719_468
}

fn ymd(day: i64) -> i64 {
    let z = day + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z - era * 146_097;
    let yoe = (doe - doe / 1460 + doe / 36_524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let (d, m) = (doy - (153 * mp + 2) / 5 + 1, if mp < 10 { mp + 3 } else { mp - 9 });
    (yoe + era * 400 + i64::from(m <= 2)) * 10_000 + m * 100 + d
}

fn from_ymd(v: i64) -> i64 {
    let (y, m, d) = (v / 10_000, v / 100 % 100, v % 100);
    if !(2025..=2200).contains(&y) || !(1..=12).contains(&m) || !(1..=31).contains(&d) {
        return 0;
    }
    let day = from_civil(y, m, d);
    if ymd(day) == v {
        day
    } else {
        0
    }
}

fn day_str(day: i64) -> String {
    let v = ymd(day);
    format!("{:04}-{:02}-{:02}", v / 10_000, v / 100 % 100, v % 100)
}

/// The local day of a moment, in the time zone the handheld's owner chose.
fn local_day(t: i64, tz: &str) -> i64 {
    static TZ: Mutex<Option<String>> = Mutex::new(None);
    let mut g = TZ.lock().unwrap_or_else(|e| e.into_inner());
    extern "C" {
        fn tzset();
    }
    if g.as_deref() != Some(tz) {
        std::env::set_var("TZ", if tz.is_empty() { "UTC0" } else { tz });
        // SAFETY: only this function reads or sets the zone, under the lock.
        unsafe { tzset() };
        *g = Some(tz.to_string());
    }
    let t = t as libc::time_t;
    // SAFETY: plain C structs, both live for the call.
    unsafe {
        let mut tm: libc::tm = std::mem::zeroed();
        if libc::localtime_r(&t, &mut tm).is_null() {
            return 0;
        }
        from_civil(i64::from(tm.tm_year) + 1900, i64::from(tm.tm_mon) + 1, i64::from(tm.tm_mday))
    }
}

// ----------------------------------------------------------------- reading

/// games_library.c clean_title(): no folder, extension, "(...)" / "[...]" or "NNNN - ".
fn title_of(rel: &str) -> String {
    let name = rel.rsplit('/').next().unwrap_or(rel);
    let stem = match name.rsplit_once('.') {
        Some((s, _)) if !s.is_empty() => s,
        _ => name,
    };
    let (mut t, mut open) = (String::new(), None);
    for c in stem.chars() {
        let c = if c == '_' { ' ' } else { c };
        match open {
            None if c == '(' => open = Some(')'),
            None if c == '[' => open = Some(']'),
            None if c == ' ' && (t.is_empty() || t.ends_with(' ')) => {}
            None => t.push(c),
            Some(e) if c == e => open = None,
            Some(_) => {}
        }
    }
    let t = t.trim_end();
    let digits = t.bytes().take_while(u8::is_ascii_digit).count();
    let t = match t[digits..].strip_prefix(" - ") {
        Some(r) if (1..=5).contains(&digits) && !r.is_empty() => r,
        _ => t,
    };
    if t.is_empty() { stem } else { t }.to_string()
}

impl Data {
    fn read_index(&mut self, text: &str) {
        (self.roots, self.systems, self.games, self.by) = Default::default();
        for line in text.lines() {
            let c: Vec<&str> = line.split('\t').collect();
            match (c[0], c.len()) {
                ("r", 3) => self.roots.push(c[2].into()),
                ("s", 4) => self.systems.push((c[1].into(), c[2].into(), c[3].into())),
                ("g", 12) => {
                    self.by.insert(key(c[1], c[2]), self.games.len());
                    self.games.push(Game {
                        folder: c[1].into(),
                        rel: c[2].into(),
                        root: c[3].parse().unwrap_or(usize::MAX),
                        dir: c[4].into(),
                        title: c[5].into(),
                        genre: c[6].into(),
                        year: c[7].parse().unwrap_or(0),
                        maker: c[8].into(),
                        players: c[9].into(),
                        fav: c[10] == "1",
                        image: c[11].into(),
                    });
                }
                _ => {}
            }
        }
    }

    fn read_forget(&mut self, text: &str) {
        self.forgot = text.lines().map(|l| l.trim_end_matches('\t').to_string()).collect();
        let (t, d, tz) = (std::mem::take(&mut self.all_times), std::mem::take(&mut self.all_days), self.tz.clone());
        self.read_times(&t);
        self.read_days(&d);
        self.tz = tz;
    }

    fn read_times(&mut self, text: &str) {
        self.all_times = text.into();
        (self.times, self.time_of) = Default::default();
        for line in text.lines() {
            let c: Vec<&str> = line.split('\t').collect();
            let n = |i: usize| c.get(i).and_then(|v| v.parse::<i64>().ok()).unwrap_or(0);
            if c.len() < 6 || c[0].is_empty() || c[1].is_empty() || n(2) <= 0 {
                continue;
            }
            let (k, t) = (key(c[0], c[1]), Time { secs: n(2), plays: n(3), first: n(4), last: n(5) });
            if self.forgot.contains(&k) {
                continue;
            }
            if let Some(&i) = self.time_of.get(&k) {
                self.times[i].1 = t;
            } else {
                self.time_of.insert(k.clone(), self.times.len());
                self.times.push((k, t));
            }
        }
    }

    fn read_days(&mut self, text: &str) {
        self.all_days = text.into();
        (self.names, self.days, self.since, self.tz) = Default::default();
        for line in text.lines() {
            let Some((what, rest)) = line.split_once('\t') else { continue };
            match what {
                "tz" => self.tz = rest.to_string(),
                "since" => self.since = from_ymd(rest.parse().unwrap_or(0)),
                "g" => {
                    if let Some((n, k)) = rest.split_once('\t') {
                        if let (Ok(n), true) = (n.parse(), k.contains('\t') && !self.forgot.contains(k)) {
                            self.names.insert(n, k.to_string());
                        }
                    }
                }
                "d" => {
                    let Some((d, list)) = rest.split_once('\t') else { continue };
                    let day = from_ymd(d.parse().unwrap_or(0));
                    let v: Vec<(i64, i64)> = list
                        .split(' ')
                        .filter_map(|p| p.split_once(':'))
                        .filter_map(|(g, s)| Some((g.parse().ok()?, s.parse().ok()?)))
                        .filter(|(g, s)| *s > 0 && *s < 1_000_000 && self.names.contains_key(g))
                        .collect();
                    if day > 0 && !v.is_empty() {
                        self.days.push((day, v));
                    }
                }
                _ => {}
            }
        }
        if let Some(first) = self.days.iter().map(|d| d.0).min() {
            if self.since == 0 || first < self.since {
                self.since = first;
            }
        }
    }

    fn read_favs(&mut self, text: &str) {
        self.favs = text.lines().filter_map(|l| l.rsplit_once('\t')).map(|(k, v)| (k.to_string(), v == "1")).collect();
    }

    fn read_done(&mut self, text: &str) {
        self.done.clear();
        for line in text.lines() {
            let c: Vec<&str> = line.split('\t').collect();
            if c.len() >= 3 && !c[0].is_empty() && !c[1].is_empty() {
                let n = |i: usize| c.get(i).and_then(|v: &&str| v.parse().ok()).unwrap_or(0);
                self.done.insert(key(c[0], c[1]), (n(2), n(3)));
            }
        }
    }

    // ------------------------------------------------------------- answers

    pub fn known(&self, id: &str) -> Option<String> {
        self.by.keys().chain(self.time_of.keys()).chain(self.done.keys()).find(|k| id_of(k) == id).cloned()
    }

    fn today(&self, now: i64) -> i64 {
        if now >= CLOCK_OK {
            local_day(now, &self.tz)
        } else {
            0
        }
    }

    fn range(&self, k: Option<&str>, from: i64, n: i64) -> Vec<i64> {
        let mut out = vec![0; n.max(0) as usize];
        let id = k.map(|k| self.names.iter().find(|(_, v)| *v == k).map_or(-1, |(i, _)| *i));
        for (day, v) in &self.days {
            if (from..from + n).contains(day) {
                out[(day - from) as usize] += v.iter().filter(|(g, _)| id.map_or(true, |i| i == *g)).map(|x| x.1).sum::<i64>();
            }
        }
        out
    }

    fn day_list(&self, k: Option<&str>, n: i64, now: i64) -> Value {
        let today = self.today(now);
        if today == 0 {
            return json!([]);
        }
        let from = today - n + 1;
        self.range(k, from, n).iter().enumerate().map(|(i, s)| json!({ "day": day_str(from + i as i64), "secs": s })).collect()
    }

    pub fn summary(&self, n: i64, now: i64) -> Value {
        let today = self.today(now);
        let counted = today > 0 && self.since > 0 && self.since <= today;
        let sum = |n: i64| if counted { self.range(None, today - n + 1, n).iter().sum::<i64>() } else { 0 };
        json!({
            "library": !self.games.is_empty(),
            "clock": today > 0,
            "today_is": if today > 0 { json!(day_str(today)) } else { Value::Null },
            "first_day": if self.since > 0 { json!(day_str(self.since)) } else { Value::Null },
            "span": if counted { (today - self.since + 1).min(WEEK) } else { 0 },
            "today": sum(1),
            "week": sum(WEEK),
            "total": self.times.iter().map(|t| t.1.secs).sum::<i64>(),
            "games": self.times.iter().filter(|t| t.1.secs >= 60).count(),
            "finished": self.done.len(),
            "days": self.day_list(None, n, now),
            "systems": self.systems.iter().map(|(f, t, n)| json!({ "id": f, "tag": t, "name": n,
                "games": self.games.iter().filter(|g| g.folder == *f).count() })).collect::<Vec<_>>(),
        })
    }

    fn view(&self, k: &str) -> Value {
        let (folder, rel) = split(k);
        let g = self.by.get(k).map(|i| &self.games[*i]);
        let t = self.time_of.get(k).map_or(Time::default(), |i| self.times[*i].1);
        let day = |v: i64| if v >= CLOCK_OK { json!(day_str(local_day(v, &self.tz))) } else { Value::Null };
        json!({
            "id": id_of(k),
            "title": g.map_or_else(|| title_of(rel), |g| g.title.clone()),
            "system": folder,
            "system_name": self.systems.iter().find(|s| s.0 == folder).map_or(folder, |s| s.2.as_str()),
            "genre": g.map_or("", |g| &g.genre),
            "year": g.map_or(0, |g| g.year),
            "maker": g.map_or("", |g| &g.maker),
            "players": g.map_or("", |g| &g.players),
            "gone": g.is_none(),
            "favorite": self.fav(k),
            "secs": t.secs, "plays": t.plays,
            "first": t.first, "last": t.last, "first_day": day(t.first), "last_day": day(t.last),
            "finished": self.done.get(k).map(|(when, secs)| json!({ "when": when, "day": day(*when), "secs": secs })),
        })
    }

    fn fav(&self, k: &str) -> bool {
        self.favs.get(k).copied().unwrap_or_else(|| self.by.get(k).map_or(false, |i| self.games[*i].fav))
    }

    fn keys(&self, sort: &str) -> Vec<String> {
        let title = |k: &str| self.by.get(k).map_or_else(|| title_of(split(k).1), |i| self.games[*i].title.clone()).to_ascii_lowercase();
        let time = |k: &str| self.time_of.get(k).map_or(Time::default(), |i| self.times[*i].1);
        let played = || self.times.iter().filter(|t| t.1.secs >= 60).map(|t| t.0.clone());
        let all: Vec<String> = match sort {
            "finished" => self.done.keys().cloned().collect(),
            "title" => self.games.iter().map(|g| key(&g.folder, &g.rel)).collect(),
            _ => played().collect(),
        };
        let mut v: Vec<((i64, i64), String, String)> = all
            .into_iter()
            .map(|k| {
                let t = time(&k);
                let by = match sort {
                    "finished" => (-self.done[&k].0, 0),
                    "title" => (0, 0),
                    "last" => (-t.last, -t.secs),
                    _ => (-t.secs, 0),
                };
                (by, title(&k), k)
            })
            .collect();
        v.sort();
        v.into_iter().map(|x| x.2).collect()
    }

    pub fn list(&self, sort: &str, system: &str, q: &str, fav: bool, offset: usize, limit: usize) -> Value {
        let q = q.trim().to_lowercase();
        let keys: Vec<String> = self
            .keys(sort)
            .into_iter()
            .filter(|k| system.is_empty() || split(k).0 == system)
            .filter(|k| !fav || self.fav(k))
            .filter(|k| q.is_empty() || self.by.get(k).map_or_else(|| title_of(split(k).1), |i| self.games[*i].title.clone()).to_lowercase().contains(&q))
            .collect();
        json!({ "total": keys.len(), "offset": offset, "games": keys.iter().skip(offset).take(limit).map(|k| self.view(k)).collect::<Vec<_>>() })
    }

    pub fn one(&self, k: &str, n: i64, now: i64) -> Value {
        let mut v = self.view(k);
        let days = self.range(Some(k), self.today(now) - WEEK + 1, WEEK).iter().sum::<i64>();
        v["week"] = json!(if self.today(now) > 0 { days } else { 0 });
        v["days"] = self.day_list(Some(k), n, now);
        v
    }

    /// Where the handheld looks for a picture, in its order (games_cover.c). The caller
    /// still has to prove that a hit is inside an allowed root.
    /// `shots`: a picture of the game itself first.
    pub fn covers(&self, k: &str, shots: bool) -> Vec<PathBuf> {
        let Some(g) = self.by.get(k).map(|i| &self.games[*i]) else { return Vec::new() };
        let mut out = Vec::new();
        let own = (!g.image.is_empty()).then(|| PathBuf::from(&g.image));
        if !shots {
            out.extend(own.clone());
        }
        let Some(root) = self.roots.get(g.root) else { return own.into_iter().collect() };
        let kinds = if shots { ["screenshots", "titlescreens", "miximages", "covers", "3dboxes"] } else { ["covers", "3dboxes", "miximages", "screenshots", "titlescreens"] };
        let stem = g.rel.rsplit_once('.').map_or(g.rel.as_str(), |x| x.0);
        let base = stem.rsplit('/').next().unwrap_or(stem);
        let stems = if base == stem { vec![stem] } else { vec![stem, base] };
        let mut dirs = Vec::new();
        for m in [root.join("../ES-DE/downloaded_media"), root.join("downloaded_media")] {
            for kind in kinds {
                dirs.push(m.join(&g.folder).join(kind));
            }
        }
        for local in ["media/covers", "media/3dboxes", "media/miximages", "images", "covers"] {
            dirs.push(root.join(&g.dir).join(local));
        }
        for d in dirs.into_iter().filter(|d| d.is_dir()) {
            for s in &stems {
                out.extend(["png", "jpg", "jpeg"].iter().map(|e| d.join(format!("{s}.{e}"))));
            }
        }
        if shots {
            out.extend(own);
        }
        out
    }

    /// The game's own file, `None` = not in the library any more.
    pub fn file(&self, k: &str) -> Option<PathBuf> {
        let g = &self.games[*self.by.get(k)?];
        Some(self.roots.get(g.root)?.join(&g.dir).join(&g.rel))
    }
}

// ------------------------------------------------------------- the card

type Stamp = (u64, i64, i64, u64);
fn stamp(p: &Path) -> Stamp {
    std::fs::metadata(p).map_or((0, 0, 0, 0), |m| (m.ino(), m.mtime(), m.mtime_nsec(), m.len()))
}

const FILES: [&str; 7] = ["games.tsv", "playtime.tsv", "playdays.tsv", FAVORITES, FINISHED, "TZ", FORGET];

#[derive(Default)]
struct Cache {
    dir: PathBuf,
    seen: [Option<Stamp>; 7],
    data: Data,
}
static CACHE: Mutex<Option<Cache>> = Mutex::new(None);

/// Runs `f` on what the card says now: files that did not change are not read again.
pub fn with<T>(dir: &Path, f: impl FnOnce(&Data) -> T) -> T {
    let mut g = CACHE.lock().unwrap_or_else(|e| e.into_inner());
    let c = g.get_or_insert_with(Cache::default);
    if c.dir != dir {
        *c = Cache { dir: dir.to_path_buf(), ..Default::default() };
    }
    for i in 0..FILES.len() {
        let p = dir.join(FILES[i]);
        let now = stamp(&p);
        if c.seen[i] == Some(now) {
            continue;
        }
        let text = if now.3 <= MAX_FILE { std::fs::read(&p).map(|b| String::from_utf8_lossy(&b).into_owned()).unwrap_or_default() } else { String::new() };
        match i {
            0 => c.data.read_index(&text),
            1 => c.data.read_times(&text),
            2 => {
                c.data.read_days(&text);
                c.seen[5] = None; // the zone settings chose wins over the one the days were counted in
            }
            3 => c.data.read_favs(&text),
            4 => c.data.read_done(&text),
            6 => c.data.read_forget(&text),
            _ if !text.trim().is_empty() => c.data.tz = text.trim().to_string(),
            _ => {}
        }
        c.seen[i] = Some(now);
    }
    f(&c.data)
}

/// Changes one game's line in a mark file; `value` None = no line. Same steps as games_marks.c.
pub fn mark(dir: &Path, file: &str, k: &str, value: Option<&str>) -> std::io::Result<()> {
    let lock = std::fs::OpenOptions::new().create(true).write(true).open(dir.join("marks.lock"))?;
    for i in 0.. {
        // SAFETY: a plain flock on a descriptor we own; closing it unlocks.
        if unsafe { libc::flock(lock.as_raw_fd(), libc::LOCK_EX | libc::LOCK_NB) } == 0 {
            break;
        }
        if i >= 200 {
            return Err(std::io::ErrorKind::TimedOut.into());
        }
        std::thread::sleep(std::time::Duration::from_millis(10));
    }
    let p = dir.join(file);
    let old = match std::fs::read(&p) {
        Ok(b) => b,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Vec::new(),
        Err(e) => return Err(e), // not replaced when it can't be read
    };
    let head = format!("{k}\t");
    let mut new: Vec<u8> = Vec::with_capacity(old.len() + 256);
    for l in old.split(|c| *c == b'\n').filter(|l| !l.is_empty() && !l.starts_with(head.as_bytes())) {
        new.extend_from_slice(l);
        new.push(b'\n');
    }
    if let Some(v) = value {
        new.extend_from_slice(format!("{head}{v}\n").as_bytes());
    }
    let tmp = dir.join(format!("{file}.tmp"));
    let put = || -> std::io::Result<()> {
        let mut f = std::fs::File::create(&tmp)?;
        f.write_all(&new)?;
        f.sync_all()?;
        std::fs::rename(&tmp, &p)
    };
    put().map_err(|e| {
        let _ = std::fs::remove_file(&tmp);
        e
    })
}

/// Name and system of one game, for "now playing" and the like.
pub fn brief(dir: &Path, k: &str) -> Value {
    with(dir, |d| {
        let v = d.view(k);
        json!({ "id": v["id"], "title": v["title"], "system": v["system"], "system_name": v["system_name"] })
    })
}

pub fn finished_value(dir: &Path, k: &str, now: i64) -> String {
    let secs = with(dir, |d| d.time_of.get(k).map_or(0, |i| d.times[*i].1.secs));
    format!("{}\t{}", if now >= CLOCK_OK { now } else { 0 }, secs)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::fmt::Write as _;

    /// The same words scripts/test-playtime.sh prints from the handheld's own code.
    fn words(d: &Data, now: i64) -> String {
        let mut o = String::new();
        let s = d.summary(14, now);
        let day = |v: &Value| v.as_str().map_or("0".to_string(), |x| x.replace('-', ""));
        writeln!(o, "total {} today {} week {} clock {} day0 {} span {} games {} finished {}", s["total"], s["today"], s["week"],
                 i32::from(s["clock"] == true), day(&s["first_day"]), s["span"], s["games"], s["finished"]).unwrap();
        let list = |v: &Value| v.as_array().unwrap().iter().map(|x| format!(" {}", x["secs"])).collect::<String>();
        writeln!(o, "days{}", list(&s["days"])).unwrap();
        for (name, sort) in [("most", "played"), ("last", "last"), ("done", "finished")] {
            for k in d.keys(sort) {
                let v = d.one(&k, 14, now);
                let f = &v["finished"];
                writeln!(o, "{name} {}/{} [{}] {} {} {} {} gone {} done {} {}{}", split(&k).0, split(&k).1, v["title"].as_str().unwrap(), v["secs"],
                         v["plays"], v["first"], v["last"], i32::from(v["gone"] == true), f["when"].as_i64().unwrap_or(-1), f["secs"].as_i64().unwrap_or(-1),
                         if v["days"] == json!([]) { String::new() } else { list(&v["days"]) }).unwrap();
            }
        }
        o
    }

    #[test]
    fn reads_the_card_like_the_handheld() {
        let dir = Path::new(env!("CARGO_MANIFEST_DIR")).join("testdata/games");
        let now: i64 = 1_798_250_400; // 2026-12-26 09:00 in jakarta
        assert_eq!(with(&dir, |d| words(d, now)), std::fs::read_to_string(dir.join("expected.txt")).unwrap());
        assert_eq!(with(&dir, |d| words(d, 1000)), std::fs::read_to_string(dir.join("expected-no-clock.txt")).unwrap());
    }

    #[test]
    fn calendar() {
        for v in [20250101, 20280229, 20261231, 20270101] {
            assert_eq!(ymd(from_ymd(v)), v);
        }
        assert_eq!(from_ymd(20270229), 0);
        assert_eq!(from_ymd(20270301) - from_ymd(20270228), 1);
        let t = 1_798_304_400; // 2026-12-26 17:00 utc
        assert_eq!((ymd(local_day(t, "WIB-7")), ymd(local_day(t, "UTC0"))), (20261227, 20261226));
    }

    #[test]
    fn forgotten_games_are_hidden_at_once() {
        let dir = std::env::temp_dir().join(format!("pwd-forget-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("playtime.tsv"), "gba\tA.gba\t600\t1\t0\t0\ngba\tB.gba\t60\t1\t0\t0\n").unwrap();
        std::fs::write(dir.join("playdays.tsv"), "tz\tUTC0\ng\t1\tgba\tA.gba\ng\t2\tgba\tB.gba\nd\t20261226\t1:600 2:60\n").unwrap();
        let now = 1_798_250_400;
        let sums = || with(&dir, |d| { let s = d.summary(7, now); (s["total"].as_i64().unwrap(), s["today"].as_i64().unwrap(), s["games"].as_i64().unwrap()) });
        assert_eq!(sums(), (660, 660, 2));
        mark(&dir, FORGET, "gba\tA.gba", Some("")).unwrap();
        assert_eq!(sums(), (60, 60, 1));
        std::fs::remove_file(dir.join(FORGET)).unwrap(); // the handheld took it over (and dropped its lines)
        assert_eq!(sums(), (660, 660, 2));
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn marks_from_two_sides() {
        let dir = std::env::temp_dir().join(format!("pwd-marks-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join(FAVORITES), "gba\tA.gba\t1\nnot a line\ngba\tA.gba\t0\n").unwrap();
        mark(&dir, FAVORITES, "gba\tA.gba", Some("1")).unwrap();
        assert_eq!(std::fs::read_to_string(dir.join(FAVORITES)).unwrap(), "not a line\ngba\tA.gba\t1\n");
        let ts: Vec<_> = (0..4).map(|t| {
            let d = dir.clone();
            std::thread::spawn(move || (0..15).for_each(|i| mark(&d, FINISHED, &format!("nes\t{t}-{i}.nes"), Some("5\t6")).unwrap()))
        }).collect();
        ts.into_iter().for_each(|t| t.join().unwrap());
        assert_eq!(std::fs::read_to_string(dir.join(FINISHED)).unwrap().lines().count(), 60);
        mark(&dir, FINISHED, "nes\t1-1.nes", None).unwrap();
        assert_eq!(std::fs::read_to_string(dir.join(FINISHED)).unwrap().lines().count(), 59);
        std::fs::remove_dir_all(&dir).unwrap();
    }
}
