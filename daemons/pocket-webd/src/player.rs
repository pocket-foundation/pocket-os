// SPDX-License-Identifier: AGPL-3.0-only
//! The one player, as browsers see it (docs/web-companion.md "One player").
//!
//! pocket-musicd owns what plays, where and how far. This module reads its
//! STATUS, adds the files a playing browser may stream, numbers every answer
//! (`rev`) so a page can drop one that arrives late, and hands it to the event
//! streams. One task asks musicd while any page is connected; without one
//! nothing runs. Commands and reports read the state again at once.

use crate::music;
use crate::state::App;
use serde_json::{json, Value};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex, MutexGuard};
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};
use tokio::sync::watch;

/// How often musicd is asked while a page is connected.
const POLL: Duration = Duration::from_millis(300);
/// The same with the screen off and no browser in use (power.rs `quiet`).
const POLL_DARK: Duration = Duration::from_millis(2000);
/// The same while it doesn't answer.
const POLL_DOWN: Duration = Duration::from_millis(1000);
/// A position this far from where the last pushed one would be by now is news.
const JUMP_MS: i64 = 700;
/// Files a browser may still be reading: the current, the next, a few before.
const MAX_FILES: usize = 12;

struct FileRef {
    token: String,
    path: PathBuf,
    size: u64,
    mtime: i64,
}

/// Opaque, unguessable names for song files: valid as long as the file is the
/// same and one of the last few handed out, whatever happens to the library.
#[derive(Default)]
struct Files(Vec<FileRef>);

fn stat(p: &Path) -> Option<(u64, i64)> {
    let m = std::fs::metadata(p).ok().filter(|m| m.is_file())?;
    let t = m.modified().ok()?.duration_since(UNIX_EPOCH).ok()?.as_nanos() as i64;
    Some((m.len(), t))
}

impl Files {
    fn token(&mut self, p: &Path) -> Option<String> {
        let (size, mtime) = stat(p)?;
        let f = match self.0.iter().position(|f| f.path == p && f.size == size && f.mtime == mtime) {
            Some(i) => self.0.remove(i),
            None => FileRef { token: crate::rng::hex(16), path: p.to_path_buf(), size, mtime },
        };
        let t = f.token.clone();
        self.0.push(f);
        if self.0.len() > MAX_FILES {
            self.0.remove(0);
        }
        Some(t)
    }

    fn path(&self, token: &str) -> Option<PathBuf> {
        self.0.iter().find(|f| f.token == token).map(|f| f.path.clone())
    }
}

#[derive(Default)]
struct Last {
    n: u64,
    key: String,
    pos: i64,
    playing: bool,
    at: Option<Instant>,
    /// STATUS (oseq, next, gen) the file tokens below belong to.
    files_for: (i64, i64, i64),
    file: Option<String>,
    /// The current item's place on the card (root, path), for which (gen, row, title).
    at_card: Option<(String, String)>,
    at_card_for: (i64, i64, bool, String),
    next_file: Option<String>,
}

/// What a list was opened from: a kind ("album", "playlist" ...), its name and its page.
#[derive(Clone, Debug, Default, serde::Serialize, serde::Deserialize)]
pub struct Source {
    pub kind: String,
    #[serde(default)]
    pub name: String,
    #[serde(default)]
    pub page: String,
}

pub struct Player {
    /// Tells a page that `rev` starts over (this daemon was restarted).
    boot: String,
    last: tokio::sync::Mutex<Last>,
    files: Mutex<Files>,
    /// The state as JSON text; a new value = worth sending.
    tx: watch::Sender<Arc<str>>,
    polling: AtomicBool,
    /// A browser plays right now (the radio should stay quick).
    out_playing: AtomicBool,
    /// (browser id, session id) of the browser that is the output.
    source: Mutex<Option<(i64, Source)>>,
    owner: Mutex<Option<(String, String)>>,
}

/// An id a page made for itself: letters and digits, never a word musicd knows.
pub fn valid_id(id: &str) -> bool {
    (16..=36).contains(&id.len()) && id.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit())
}

fn held<T>(m: &Mutex<T>) -> MutexGuard<'_, T> {
    m.lock().unwrap_or_else(|e| e.into_inner())
}

impl Player {
    pub fn new() -> Player {
        let ms = SystemTime::now().duration_since(UNIX_EPOCH).map_or(0, |d| d.as_millis());
        Player {
            boot: format!("{ms:x}{}", crate::rng::hex(3)),
            last: Default::default(),
            files: Default::default(),
            tx: watch::channel("{\"available\":false}".into()).0,
            polling: AtomicBool::new(false),
            out_playing: AtomicBool::new(false),
            owner: Mutex::new(None),
            source: Mutex::new(None),
        }
    }

    pub fn file(&self, token: &str) -> Option<PathBuf> {
        held(&self.files).path(token)
    }

    /// Where the list with this number was opened from, in the page's words.
    pub fn set_source(&self, lid: i64, s: Option<Source>) {
        *held(&self.source) = s.map(|s| (lid, s));
    }

    pub fn set_owner(&self, id: &str, session: &str) {
        *held(&self.owner) = Some((id.into(), session.into()));
    }

    /// The browser that is the output got another name.
    pub async fn renamed(&self, app: &App, session: &str, label: &str) {
        let Some((id, s)) = held(&self.owner).clone() else { return };
        if s == session && self.ask(app, "STATUS").await.is_some_and(|v| v["out_id"] == id.as_str()) {
            music::request(&app.cfg.music_sock, &format!("OUTPUT {id} {label}")).await;
            self.ask(app, "STATUS").await;
        }
    }

    pub fn browser_plays(&self) -> bool {
        self.out_playing.load(Ordering::Relaxed)
    }

    /// Only a file inside the companion's folders, never just any path.
    fn mint(&self, app: &App, path: &str) -> Option<String> {
        let (root, rel) = app.roots.locate(Path::new(path))?;
        let p = app.roots.resolve_existing(&root, &rel).ok()?.1;
        held(&self.files).token(&p)
    }

    /// The state now: asks musicd (`line`: STATUS, or a REPORT, which answers
    /// with it), tells the streams, returns it. `None` = musicd said ERR.
    pub async fn ask(&self, app: &App, line: &str) -> Option<Value> {
        let mut l = self.last.lock().await;
        let mut st = match music::request(&app.cfg.music_sock, line).await {
            Some(r) if r.starts_with("ERR") => return None,
            Some(r) => music::parse_status(&r),
            None => music::Status::default(),
        };
        if !st.out {
            (l.files_for, l.file, l.next_file) = Default::default();
        }
        for _ in 0..3 {
            if !st.out || l.files_for == (st.oseq, st.next, st.gen) {
                break;
            }
            let Some(r) = music::request(&app.cfg.music_sock, "OUTFILES").await else { break };
            let get = |k: &str| r.lines().find_map(|x| x.strip_prefix(k)).filter(|v| !v.is_empty());
            if get("seq ").and_then(|v| v.parse().ok()) == Some(st.oseq) {
                l.file = get("cur ").and_then(|p| self.mint(app, p));
                l.next_file = get("next ").and_then(|p| self.mint(app, p));
                l.files_for = (st.oseq, st.next, st.gen);
                break;
            }
            // It moved on between the two questions: ask again.
            st = music::request(&app.cfg.music_sock, "STATUS").await.map(|r| music::parse_status(&r)).unwrap_or_default();
        }
        let which = (st.gen, st.idx, st.custom, st.title.clone());
        if l.at_card_for != which {
            l.at_card = None;
            if !st.title.is_empty() {
                let r = music::request(&app.cfg.music_sock, &format!("PATH {} c 0", st.gen)).await.unwrap_or_default();
                l.at_card = r.trim().strip_prefix("OK ").and_then(|p| app.roots.locate(Path::new(p)));
            }
            l.at_card_for = which;
        }
        self.out_playing.store(st.out && st.playing, Ordering::Relaxed);
        Some(self.show(&mut l, &st))
    }

    /// Push only what a page can't work out: it runs the clock by itself.
    fn show(&self, l: &mut Last, st: &music::Status) -> Value {
        let mut v = serde_json::to_value(st).unwrap_or_else(|_| json!({}));
        v["source"] = held(&self.source).as_ref().filter(|(id, _)| *id == st.lid).map_or(Value::Null, |(_, s)| json!(s));
        v["file"] = json!(l.file);
        v["next_file"] = json!(l.next_file);
        v["card"] = json!(l.at_card.as_ref().map(|(root, path)| json!({ "root": root, "path": path })));
        v["pos"] = Value::Null;
        v["posms"] = Value::Null;
        let key = v.to_string();
        l.n += 1;
        v["pos"] = json!(st.pos);
        v["posms"] = json!(st.posms);
        v["rev"] = json!(l.n);
        v["boot"] = json!(self.boot);
        let gone = l.at.map_or(0, |t| t.elapsed().as_millis() as i64);
        let expect = l.pos + if l.playing { gone } else { 0 };
        let known = l.at.is_some() && key == l.key && (st.posms - expect).abs() < JUMP_MS;
        if !known {
            (l.key, l.pos, l.playing, l.at) = (key, st.posms, st.playing, Some(Instant::now()));
            self.tx.send_replace(v.to_string().into());
        }
        v
    }

    /// For one event stream. Starts the polling task when there is none.
    pub async fn watch(app: &App) -> watch::Receiver<Arc<str>> {
        let mut rx = app.player.tx.subscribe();
        // What was pushed last may be from long ago: a new page starts from the state now.
        if let Some(v) = app.player.ask(app, "STATUS").await {
            app.player.tx.send_replace(v.to_string().into());
        }
        rx.mark_changed();
        if !app.player.polling.swap(true, Ordering::SeqCst) {
            let app = app.clone();
            tokio::spawn(async move {
                let mut power = crate::power::subscribe();
                loop {
                    let up = app.player.ask(&app, "STATUS").await.is_some_and(|v| v["available"] == true);
                    let nap = if crate::power::quiet(&app) { POLL_DARK } else if up { POLL } else { POLL_DOWN };
                    tokio::select! {
                        _ = tokio::time::sleep(nap) => {}
                        _ = power.changed() => {} // the screen is on again: no waiting
                    }
                    if app.player.tx.receiver_count() == 0 {
                        break;
                    }
                }
                // No await between the count and this: nobody can subscribe in between.
                app.player.polling.store(false, Ordering::SeqCst);
            });
        }
        rx
    }

    /// The access of the browser that plays may just have been taken away: say so
    /// now instead of letting musicd find out from its silence.
    pub async fn check_owner(app: &App) {
        let own = held(&app.player.owner).clone();
        let Some((id, session)) = own else { return };
        if app.lock().sessions.has_id(&session) {
            return;
        }
        *held(&app.player.owner) = None;
        music::request(&app.cfg.music_sock, &format!("OUTDROP {id}")).await;
        app.player.ask(app, "STATUS").await;
    }

    /// The handheld goes to sleep: a browser can't go on without it.
    pub async fn before_sleep(app: &App) {
        if app.player.ask(app, "STATUS").await.is_some_and(|v| v["out"] == true && v["playing"] == true) {
            music::request(&app.cfg.music_sock, "PAUSE").await;
            app.player.ask(app, "STATUS").await;
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ids() {
        assert!(valid_id("a1b2c3d4e5f60718"));
        for bad in ["", "handheld", "a1b2c3d4e5f6071 ", "A1B2C3D4E5F60718", "a1b2c3d4e5f60718\n", "a|b2c3d4e5f60718a", &"a".repeat(37)] {
            assert!(!valid_id(bad), "{bad:?}");
        }
    }

    #[test]
    fn tokens_follow_the_file() {
        let d = std::env::temp_dir().join(format!("pwd-tok-{}", crate::rng::hex(6)));
        std::fs::create_dir_all(&d).unwrap();
        let mut f = Files::default();
        let p = d.join("a.mp3");
        assert_eq!(f.token(&p), None);
        std::fs::write(&p, b"one").unwrap();
        let t = f.token(&p).unwrap();
        assert_eq!(f.token(&p).as_deref(), Some(t.as_str()));
        assert_eq!(f.path(&t), Some(p.clone()));
        assert_eq!(f.path("nope"), None);
        std::fs::write(&p, b"other").unwrap(); // another file under the name: another token
        assert_ne!(f.token(&p).as_deref(), Some(t.as_str()));
        for i in 0..MAX_FILES {
            let q = d.join(format!("{i}.mp3"));
            std::fs::write(&q, b"x").unwrap();
            f.token(&q).unwrap();
        }
        assert_eq!(f.path(&t), None); // long over
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn pushes_news_not_the_clock() {
        let p = Player::new();
        let mut rx = p.tx.subscribe();
        let mut l = Last::default();
        let mut st = music::Status { available: true, playing: true, posms: 1000, ..Default::default() };
        let mut told = |p: &Player, st: &music::Status| {
            p.show(&mut l, st);
            let n = rx.has_changed().unwrap();
            rx.mark_unchanged();
            n
        };
        assert!(told(&p, &st));
        assert!(!told(&p, &st));
        st.posms = 1300; // drift
        assert!(!told(&p, &st));
        st.posms = 9000; // a jump
        assert!(told(&p, &st));
        st.playing = false;
        assert!(told(&p, &st));
        assert!(!told(&p, &st));
    }
}
