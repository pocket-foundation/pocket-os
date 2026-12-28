// SPDX-License-Identifier: AGPL-3.0-only
//! Device power state for the browsers, and the companion "busy" signal the
//! handheld uses for Wi-Fi power save and auto sleep. Spec:
//! docs/web-companion.md "device power".
//!
//! * The UI reports `DEVICE awake|screen_off [ps=0|1]` on screen edges and
//!   `SLEEPING <reason>` right before suspend (control socket). The note is
//!   pushed to every browser holding `GET /api/power/wait` before the reply,
//!   so it is on the wire while Wi-Fi is still up.
//! * `track` (HTTP middleware) counts open requests and response streams and
//!   remembers the last *operation*: any authenticated API call except the
//!   status polls (`/api/device`, `GET /api/uploads`, `/api/session`) and the
//!   long poll itself. STATUS `busy` = something open, an upload, or an
//!   operation in the last 30 s.

use crate::state::App;
use axum::body::Body;
use axum::extract::{Query, Request};
use axum::http::Method;
use axum::middleware::Next;
use axum::response::Response;
use axum::Json;
use http_body_util::BodyExt;
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::sync::atomic::{AtomicU64, AtomicUsize, Ordering};
use std::sync::OnceLock;
use std::time::{Duration, Instant};
use tokio::sync::watch;

/// An operation this recent still counts as "in progress".
const OP_WINDOW_MS: u64 = 30_000;
/// Long-poll hold time (browsers abort their own fetch a little later).
const WAIT_MAX: Duration = Duration::from_secs(20);
/// A request served this long after a sleep note means the device woke up
/// (the wall clock keeps running across suspend; the UI also says "awake").
const SLEEP_STALE_S: u64 = 15;

#[derive(Clone, Serialize)]
pub struct Power {
    /// "awake" | "screen_off" | "sleeping"
    pub device: &'static str,
    /// Radio power save engaged (only ever with the screen off).
    pub power_save: bool,
    /// Why it went to sleep: "user" (power button / control center), "auto", "timer".
    pub reason: String,
    /// Unix seconds of the last change.
    pub since: u64,
    /// Uploads that were running when the sleep note came (they are cut).
    pub uploads_at_sleep: usize,
    /// Increments on every change (long-poll cursor).
    pub seq: u64,
}

struct St {
    tx: watch::Sender<Power>,
    active: AtomicUsize,
    last_op_ms: AtomicU64, // ms since t0 + 1; 0 = never
    t0: Instant,
}

fn st() -> &'static St {
    static S: OnceLock<St> = OnceLock::new();
    S.get_or_init(|| {
        let p = Power { device: "awake", power_save: false, reason: String::new(), since: unix(), uploads_at_sleep: 0, seq: 1 };
        St { tx: watch::channel(p).0, active: AtomicUsize::new(0), last_op_ms: AtomicU64::new(0), t0: Instant::now() }
    })
}

fn unix() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs())
}

fn set(device: &'static str, power_save: bool, reason: &str, uploads: usize) {
    st().tx.send_if_modified(|p| {
        if p.device == device && p.power_save == power_save && p.reason == reason {
            return false;
        }
        *p = Power { device, power_save, reason: reason.into(), since: unix(), uploads_at_sleep: uploads, seq: p.seq + 1 };
        true
    });
}

/// Every change, for the event streams.
pub fn subscribe() -> watch::Receiver<Power> {
    st().tx.subscribe()
}

/// Current state for browsers (`/api/device` "power", `/api/power/wait`).
pub fn current() -> Power {
    let p = st().tx.borrow().clone();
    if p.device == "sleeping" && unix().saturating_sub(p.since) > SLEEP_STALE_S {
        set("awake", false, "", 0);
        return st().tx.borrow().clone();
    }
    p
}

// ------------------------------------------------------------ activity

fn mark_op() {
    let s = st();
    s.last_op_ms.store(s.t0.elapsed().as_millis() as u64 + 1, Ordering::Relaxed);
}

/// ms since the last operation ended, or None.
fn last_op_age_ms() -> Option<u64> {
    let s = st();
    match s.last_op_ms.load(Ordering::Relaxed) {
        0 => None,
        t => Some((s.t0.elapsed().as_millis() as u64 + 1).saturating_sub(t)),
    }
}

struct Open;
impl Open {
    fn new() -> Open {
        st().active.fetch_add(1, Ordering::Relaxed);
        mark_op();
        Open
    }
    fn keep(&self) {}
}
impl Drop for Open {
    fn drop(&mut self) {
        st().active.fetch_sub(1, Ordering::Relaxed);
        mark_op();
    }
}

fn is_op(m: &Method, path: &str) -> bool {
    path.starts_with("/api/")
        && !matches!(path, "/api/device" | "/api/session" | "/api/power/wait" | "/api/events" | "/api/music/report")
        && !(path == "/api/uploads" && m == Method::GET)
}

/// Middleware (inside the security guard): counts the request until its
/// response body is fully sent or dropped, so a download stream stays "open".
pub async fn track(req: Request, next: Next) -> Response {
    if !is_op(req.method(), req.uri().path()) {
        return next.run(req).await;
    }
    let open = Open::new();
    let (parts, body) = next.run(req).await.into_parts();
    let body = body.map_frame(move |f| {
        open.keep();
        f
    });
    Response::from_parts(parts, Body::new(body))
}

// ------------------------------------------------------------ http

#[derive(Deserialize)]
pub struct WaitQ {
    #[serde(default)]
    seq: u64,
}

/// `GET /api/power/wait?seq=N`: answers at once when the state is not N,
/// otherwise when it changes or after 20 s. Body: the Power object.
pub async fn wait(Query(q): Query<WaitQ>) -> Json<Value> {
    let mut rx = st().tx.subscribe();
    let same = rx.borrow().seq == q.seq;
    if same {
        let _ = tokio::time::timeout(WAIT_MAX, rx.changed()).await;
    }
    Json(json!(current()))
}

// ------------------------------------------------------------ control socket

/// `DEVICE awake|screen_off [ps=0|1]`, `SLEEPING [reason]`; None = not ours.
pub async fn control(app: &App, cmd: &str, arg: &str) -> Option<String> {
    match cmd {
        "DEVICE" => {
            let mut it = arg.split_whitespace();
            let dev = match it.next() {
                Some("awake") => "awake",
                Some("screen_off") => "screen_off",
                _ => return Some("ERR bad_state".into()),
            };
            let ps = dev == "screen_off" && it.any(|w| w == "ps=1");
            set(dev, ps, "", 0);
            Some("OK".into())
        }
        "SLEEPING" => {
            let reason: String = arg.chars().filter(|c| c.is_ascii_alphanumeric() || *c == '_').take(12).collect();
            let reason = if reason.is_empty() { "user".to_string() } else { reason };
            let uploads = app.uploads.active().len();
            eprintln!("pocket-webd: device going to sleep ({reason}, {uploads} upload(s) open)");
            set("sleeping", false, &reason, uploads);
            crate::player::Player::before_sleep(app).await;
            // Let the event streams and long polls write their answer before Wi-Fi goes down.
            if st().tx.receiver_count() > 0 {
                tokio::time::sleep(Duration::from_millis(300)).await;
            }
            Some("OK".into())
        }
        _ => None,
    }
}

/// Something of a browser goes on: a request or stream is open, it plays, an upload runs, or it asked for something lately.
fn busy(app: &App) -> bool {
    st().active.load(Ordering::Relaxed) > 0
        || app.player.browser_plays()
        || !app.uploads.active().is_empty()
        || last_op_age_ms().is_some_and(|a| a < OP_WINDOW_MS)
}

/// Screen off and no browser is in use: a page that is only open must not keep the CPU and the radio awake.
pub fn quiet(app: &App) -> bool {
    st().tx.borrow().device == "screen_off" && !busy(app)
}

/// Fields merged into the STATUS line for the handheld UI.
pub fn status_fields(app: &App, v: &mut Value) {
    let active = st().active.load(Ordering::Relaxed);
    let age = last_op_age_ms();
    let p = st().tx.borrow().clone();
    v["busy"] = json!(busy(app));
    v["active_requests"] = json!(active);
    v["last_request_age_ms"] = json!(age.map_or(-1, |a| a as i64));
    v["device"] = json!(p.device);
    v["power_save"] = json!(p.power_save);
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn polls_are_not_operations() {
        assert!(!is_op(&Method::GET, "/api/device"));
        assert!(!is_op(&Method::GET, "/api/uploads"));
        assert!(!is_op(&Method::GET, "/api/power/wait"));
        assert!(!is_op(&Method::POST, "/api/music/report"));
        assert!(is_op(&Method::DELETE, "/api/uploads"));
        assert!(is_op(&Method::GET, "/api/download"));
        assert!(is_op(&Method::POST, "/api/music/cmd"));
        assert!(!is_op(&Method::GET, "/app.js"));
    }
}
