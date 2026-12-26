// SPDX-License-Identifier: AGPL-3.0-only
//! Who is there and what changed, for the pages' `news` event:
//!
//! * the open pages (id made by the page, one per tab) with the browser they
//!   belong to: the sound can be sent to any of them;
//! * counters for what a page shows from files (`files` = something was moved,
//!   renamed, uploaded ...; `marks` = games, recent activity or places changed);
//! * the handheld's own state from `/tmp/pocket-ui.state` (core/companion.h):
//!   the running game and incognito. A file of a UI that is gone says nothing.

use crate::state::App;
use serde_json::{json, Value};
use std::os::unix::fs::MetadataExt;
use std::path::Path;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Mutex, MutexGuard};
use tokio::sync::watch;

#[derive(Clone)]
pub struct Page {
    pub id: String,
    pub session: String,
    n: usize,
}

pub struct Presence {
    pages: Mutex<Vec<Page>>,
    files: AtomicU64,
    poke: watch::Sender<u64>,
}

/// The page is there for as long as this lives (its event stream).
pub struct Here {
    app: App,
    id: String,
}

impl Drop for Here {
    fn drop(&mut self) {
        let p = &self.app.presence;
        {
            let mut g = p.lock();
            if let Some(i) = g.iter().position(|x| x.id == self.id) {
                g[i].n -= 1;
                if g[i].n == 0 {
                    g.remove(i);
                }
            }
        }
        p.poke();
    }
}

#[derive(Default, Debug, PartialEq)]
pub struct Ui {
    pub incognito: bool,
    /// folder, path inside it, seconds since it was started
    pub game: Option<(String, String, u64)>,
}

fn read_ui(text: &str, alive: impl Fn(i32) -> bool, mono: u64) -> Ui {
    let mut u = Ui::default();
    let mut ok = false;
    for l in text.lines() {
        let f: Vec<&str> = l.split('\t').collect();
        match f[0] {
            "pid" => ok = f.get(1).and_then(|v| v.parse().ok()).map_or(false, |p: i32| p > 1 && alive(p)),
            "incognito" => u.incognito = f.get(1) == Some(&"1"),
            "game" if f.len() == 4 => u.game = Some((f[2].into(), f[3].into(), mono.saturating_sub(f[1].parse().unwrap_or(mono)))),
            _ => {}
        }
    }
    if ok { u } else { Ui::default() }
}

/// What the handheld's UI says right now.
pub fn ui(app: &App) -> Ui {
    let Ok(text) = std::fs::read_to_string(&app.cfg.ui_state) else { return Ui::default() };
    // SAFETY: signal 0 only asks; clock_gettime fills a plain struct.
    let mono = unsafe {
        let mut t: libc::timespec = std::mem::zeroed();
        libc::clock_gettime(libc::CLOCK_MONOTONIC, &mut t);
        t.tv_sec as u64
    };
    read_ui(&text, |p| unsafe { libc::kill(p, 0) } == 0, mono)
}

fn stamp(p: &Path) -> u64 {
    std::fs::metadata(p).map_or(0, |m| (m.mtime() as u64).wrapping_mul(1_000_003) ^ (m.mtime_nsec() as u64) ^ m.len().rotate_left(40) ^ m.ino().rotate_left(20))
}

impl Presence {
    pub fn new() -> Presence {
        Presence { pages: Mutex::new(Vec::new()), files: AtomicU64::new(1), poke: watch::channel(0).0 }
    }

    fn lock(&self) -> MutexGuard<'_, Vec<Page>> {
        self.pages.lock().unwrap_or_else(|e| e.into_inner())
    }

    pub fn enter(app: &App, id: &str, session: &str) -> Here {
        {
            let mut g = app.presence.lock();
            match g.iter_mut().find(|p| p.id == id) {
                Some(p) => {
                    p.n += 1;
                    p.session = session.into();
                }
                None => g.push(Page { id: id.into(), session: session.into(), n: 1 }),
            }
        }
        app.presence.poke();
        Here { app: app.clone(), id: id.into() }
    }

    pub fn page(&self, id: &str) -> Option<Page> {
        self.lock().iter().find(|p| p.id == id).cloned()
    }

    pub fn open_sessions(&self) -> Vec<String> {
        self.lock().iter().map(|p| p.session.clone()).collect()
    }

    pub fn poke(&self) {
        self.poke.send_modify(|n| *n = n.wrapping_add(1));
    }

    /// Files changed (by a browser): every page looks at its folder again.
    pub fn files_changed(&self) {
        self.files.fetch_add(1, Ordering::Relaxed);
        self.poke();
    }

    pub fn subscribe(&self) -> watch::Receiver<u64> {
        self.poke.subscribe()
    }

    pub fn news(&self, app: &App) -> Value {
        let labels: std::collections::HashMap<String, String> = app.status_snapshot().sessions.into_iter().map(|s| (s.id, s.label)).collect();
        let pages: Vec<Value> = self.lock().iter().filter_map(|p| Some(json!({ "id": p.id, "sid": p.session, "label": labels.get(&p.session)? }))).collect();
        let dir = app.cfg.files_base.join(".pocketos");
        let marks = ["games.tsv", "playtime.tsv", "playdays.tsv", "favorites.tsv", "finished.tsv", "forget.tsv", "places.tsv"]
            .iter()
            .fold(stamp(&app.cfg.recents_file), |a, f| a.rotate_left(7) ^ stamp(&dir.join(f)));
        let u = ui(app);
        json!({
            "files": self.files.load(Ordering::Relaxed),
            "marks": format!("{marks:x}"),
            "pages": pages,
            "browsers": labels.len(),
            "jobs": app.uploads.active(),
            "incognito": u.incognito,
            "game": u.game.map(|(folder, rel, secs)| {
                let mut g = crate::games::brief(&dir, &format!("{folder}\t{rel}"));
                g["minutes"] = json!(secs / 60);
                g
            }),
        })
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_handhelds_state() {
        let t = "pid\t77\nincognito\t1\ngame\t100\tgba\tsub/A game.gba\n";
        let u = read_ui(t, |p| p == 77, 160);
        assert!(u.incognito);
        assert_eq!(u.game, Some(("gba".into(), "sub/A game.gba".into(), 60)));
        assert_eq!(read_ui(t, |_| false, 160), Ui::default()); // that UI is gone
        assert_eq!(read_ui("", |_| true, 1), Ui::default());
    }
}
