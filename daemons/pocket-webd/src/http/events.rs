// SPDX-License-Identifier: AGPL-3.0-only
//! Server-Sent Events (`/api/events`): what the page shows live, over one
//! connection. `music` = the player (player.rs), at once after a command, else
//! within 300 ms; `device` = battery, storage and the like, looked at every 2 s
//! and sent when it changed (every 20 s with the screen off and no browser in use); `news` = files, pages, jobs, the running game
//! (presence.rs); `power` = awake, screen off, about to sleep.

use super::info;
use super::{ApiError, ApiResult, Ctx};
use crate::auth::Session;
use crate::player::Player;
use crate::presence::Presence;
use axum::body::Body;
use axum::extract::{Query, State};
use axum::http::{header, HeaderValue, StatusCode};
use axum::response::{IntoResponse, Response};
use axum::Extension;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::time::{Duration, Instant};
use tokio::io::{AsyncWriteExt, DuplexStream};

static ACTIVE_STREAMS: AtomicUsize = AtomicUsize::new(0);
/// One per open tab.
const MAX_STREAMS: usize = 8;
const DEVICE_EVERY: Duration = Duration::from_secs(2);
/// With the screen off and no browser in use. A page takes 30 s of silence for a lost connection.
const DEVICE_EVERY_DARK: Duration = Duration::from_secs(20);
/// Quiet for this long: say something, so both ends notice a dead connection.
const PING_AFTER: Duration = Duration::from_secs(12);
/// A page that takes nothing for this long is gone.
const WRITE_MAX: Duration = Duration::from_secs(20);

struct StreamGuard;

impl StreamGuard {
    fn try_acquire() -> Option<Self> {
        ACTIVE_STREAMS
            .fetch_update(Ordering::SeqCst, Ordering::SeqCst, |n| (n < MAX_STREAMS).then_some(n + 1))
            .ok()
            .map(|_| StreamGuard)
    }
}

impl Drop for StreamGuard {
    fn drop(&mut self) {
        ACTIVE_STREAMS.fetch_sub(1, Ordering::SeqCst);
    }
}

async fn send(w: &mut DuplexStream, text: &str) -> bool {
    let all = async { w.write_all(text.as_bytes()).await.is_ok() && w.flush().await.is_ok() };
    tokio::time::timeout(WRITE_MAX, all).await.unwrap_or(false)
}

#[derive(serde::Deserialize)]
pub struct Who {
    /// The page's own id: it is there as long as this stream is (presence.rs).
    #[serde(default)]
    id: String,
}

pub async fn stream(State(ctx): State<Ctx>, Extension(session): Extension<Session>, Query(q): Query<Who>) -> ApiResult<Response> {
    let Some(guard) = StreamGuard::try_acquire() else {
        return Err(ApiError::new(StatusCode::SERVICE_UNAVAILABLE, "too_many_streams"));
    };
    let (mut w, reader) = tokio::io::duplex(16 * 1024);
    let app = ctx.app.clone();
    let gen = ctx.gen;

    tokio::spawn(async move {
        let _guard = guard;
        let _here = crate::player::valid_id(&q.id).then(|| Presence::enter(&app, &q.id, &session.id));
        let mut news = app.presence.subscribe();
        news.mark_changed();
        let mut told = String::new();
        let mut music = Player::watch(&app).await;
        let mut power = crate::power::subscribe();
        power.mark_changed();
        let mut look = tokio::time::Instant::now(); // the first look is at once
        let mut device = String::new();
        let mut sent = Instant::now();
        if !send(&mut w, "retry: 2000\n\n").await {
            return;
        }
        loop {
            let frame = tokio::select! {
                r = music.changed() => {
                    if r.is_err() { break; }
                    let m = music.borrow_and_update().clone();
                    format!("event: music\ndata: {m}\n\n")
                }
                r = power.changed() => {
                    if r.is_err() { break; }
                    let p = serde_json::to_string(&*power.borrow_and_update()).unwrap_or_default();
                    look = tokio::time::Instant::now(); // the screen went on or off: what waited comes now
                    format!("event: power\ndata: {p}\n\n")
                }
                r = news.changed() => {
                    if r.is_err() { break; }
                    news.borrow_and_update();
                    let n = app.presence.news(&app).to_string();
                    if n == told { String::new() } else { told = n; format!("event: news\ndata: {told}\n\n") }
                }
                _ = tokio::time::sleep_until(look) => {
                    look = tokio::time::Instant::now() + if crate::power::quiet(&app) { DEVICE_EVERY_DARK } else { DEVICE_EVERY };
                    let d = info::device_value(&app).to_string();
                    let n = app.presence.news(&app).to_string();
                    let mut f = String::new();
                    if n != told {
                        told = n;
                        f = format!("event: news\ndata: {told}\n\n");
                    }
                    if d != device {
                        device = d;
                        f += &format!("event: device\ndata: {device}\n\n");
                    }
                    if !f.is_empty() {
                        f
                    } else if sent.elapsed() >= PING_AFTER {
                        "event: ping\ndata: {}\n\n".to_string()
                    } else {
                        String::new()
                    }
                }
            };
            // Companion turned off, or this browser revoked: the stream ends too.
            if app.live_gen() != Some(gen) || !app.lock().sessions.has_id(&session.id) {
                break;
            }
            if frame.is_empty() {
                continue;
            }
            if !send(&mut w, &frame).await {
                break;
            }
            sent = Instant::now();
        }
    });

    let body = Body::from_stream(tokio_util::io::ReaderStream::new(reader));
    let mut resp = body.into_response();
    let h = resp.headers_mut();
    h.insert(header::CONTENT_TYPE, HeaderValue::from_static("text/event-stream"));
    h.insert(header::CACHE_CONTROL, HeaderValue::from_static("no-cache"));
    h.insert("x-accel-buffering", HeaderValue::from_static("no"));
    Ok(resp)
}
