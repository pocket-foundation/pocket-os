// SPDX-License-Identifier: AGPL-3.0-only
//! HTTP surface: router, the security guard every request passes through,
//! and the JSON error type.

mod assets;
mod events;
mod film;
mod files;
mod games;
mod info;
mod library;
mod pair;
mod shelf;
mod stream;
mod upload;

use crate::auth::Session;
use crate::rng::ct_eq;
use crate::sandbox::SbError;
use crate::state::{App, REQ_PER_SEC};
use axum::extract::{ConnectInfo, DefaultBodyLimit, Request, State};
use axum::http::{header, HeaderMap, HeaderValue, Method, StatusCode};
use axum::middleware::{self, Next};
use axum::response::{IntoResponse, Response};
use axum::routing::{delete, get, post, put};
use axum::{Json, Router};
use serde_json::json;
use std::net::{Ipv4Addr, SocketAddr};
use std::sync::Arc;
use std::time::Instant;

pub const COOKIE: &str = "pwd_sid";

#[derive(Clone)]
pub struct Ctx {
    pub app: App,
    gen: u64,
    hosts: Arc<Vec<String>>,
}

pub fn router(app: App, gen: u64, ip: Ipv4Addr, port: u16) -> Router {
    let mut hosts = vec![format!("{ip}:{port}")];
    if port == 80 {
        hosts.push(ip.to_string());
    }
    if ip.is_loopback() {
        hosts.push(format!("localhost:{port}"));
    }
    hosts.extend(app.cfg.extra_hosts.iter().cloned());
    let ctx = Ctx { app, gen, hosts: Arc::new(hosts) };

    Router::new()
        .route("/", get(assets::index))
        .route("/index.html", get(assets::index))
        .route("/a/:name", get(assets::asset))
        .route("/favicon.svg", get(assets::favicon))
        .route("/api/session", get(pair::session))
        .route("/api/pair/pin", post(pair::pin))
        .route("/api/pair/qr", post(pair::qr))
        .route("/api/logout", post(pair::logout))
        .route("/api/sessions", get(pair::list))
        .route("/api/sessions/:id", delete(pair::revoke).post(pair::rename))
        .route("/api/device", get(info::device))
        .route("/api/events", get(events::stream))
        .route("/api/uploads", get(info::uploads))
        .route("/api/uploads/:id", delete(info::cancel_upload))
        .route("/api/music/status", get(info::music_status))
        .route("/api/music/tracks", get(info::music_tracks))
        .route("/api/music/cmd", post(info::music_cmd))
        .route("/api/music/playfile", post(info::music_playfile))
        .route("/api/music/library", get(library::library))
        .route("/api/music/playlists", get(library::playlists))
        .route("/api/music/playlist", post(library::playlist_edit))
        .route("/api/music/play", post(library::play))
        .route("/api/music/queue", post(library::queue))
        .route("/api/music/where", get(library::whereis))
        .route("/api/music/like", post(library::like))
        .route("/api/music/output", post(library::output))
        .route("/api/music/report", post(library::report))
        .route("/api/music/file/:token", get(library::file))
        .route("/api/music/art", get(library::art))
        .route("/api/videos", get(shelf::videos))
        .route("/api/place", post(shelf::place))
        .route("/api/film", get(film::info))
        .route("/api/film/sub", get(film::sub))
        .route("/api/film/data", get(film::data))
        .route("/api/videos/thumb", get(shelf::video_thumb))
        .route("/api/books", get(shelf::books))
        .route("/api/books/cover", get(shelf::book_cover))
        .route("/api/games", get(games::list))
        .route("/api/games/summary", get(games::summary))
        .route("/api/games/:id", get(games::one).post(games::set))
        .route("/api/games/:id/cover", get(games::cover))
        .route("/api/recents", get(shelf::recent))
        .route("/api/stream", get(stream::stream))
        .route("/api/roots", get(files::roots))
        .route("/api/files", get(files::list))
        .route("/api/mkdir", post(files::mkdir))
        .route("/api/rename", post(files::rename))
        // Everything in a big folder can be selected: room for all the names.
        .route("/api/delete", post(files::delete).layer(DefaultBodyLimit::max(4 << 20)))
        .route("/api/move", post(files::move_files).layer(DefaultBodyLimit::max(4 << 20)))
        .route("/api/copy", post(files::copy_files).layer(DefaultBodyLimit::max(4 << 20)))
        .route("/api/download", get(files::download))
        .route("/api/upload", put(upload::upload))
        .route("/api/upload/check", get(upload::check))
        .route("/api/power/wait", get(crate::power::wait))
        .fallback(|| async { ApiError::new(StatusCode::NOT_FOUND, "not_found") })
        // Device power: counts operations for the handheld's "busy" (inside the guard).
        .layer(middleware::from_fn(crate::power::track))
        // JSON bodies are tiny; uploads stream the raw body and enforce their own limit.
        .layer(DefaultBodyLimit::max(64 * 1024))
        .layer(middleware::from_fn_with_state(ctx.clone(), guard))
        .with_state(ctx)
}

// ------------------------------------------------------------------ errors

pub struct ApiError {
    status: StatusCode,
    code: &'static str,
    retry_after: Option<u64>,
}

impl ApiError {
    pub fn new(status: StatusCode, code: &'static str) -> ApiError {
        ApiError { status, code, retry_after: None }
    }
    pub fn code(&self) -> &'static str {
        self.code
    }
    pub fn retry(mut self, secs: u64) -> ApiError {
        self.retry_after = Some(secs.max(1));
        self
    }
}

impl IntoResponse for ApiError {
    fn into_response(self) -> Response {
        let mut body = json!({ "error": self.code });
        if let Some(s) = self.retry_after {
            body["retry_after"] = json!(s);
        }
        let mut r = (self.status, Json(body)).into_response();
        if let Some(s) = self.retry_after {
            r.headers_mut().insert(header::RETRY_AFTER, HeaderValue::from(s));
        }
        r
    }
}

impl From<SbError> for ApiError {
    fn from(e: SbError) -> ApiError {
        let (st, code) = match e {
            SbError::UnknownRoot => (StatusCode::NOT_FOUND, "unknown_root"),
            SbError::Unavailable => (StatusCode::SERVICE_UNAVAILABLE, "root_unavailable"),
            SbError::BadPath => (StatusCode::BAD_REQUEST, "bad_path"),
            SbError::BadName => (StatusCode::BAD_REQUEST, "bad_name"),
            SbError::NotFound => (StatusCode::NOT_FOUND, "not_found"),
            SbError::Outside => (StatusCode::FORBIDDEN, "outside_root"),
        };
        if e == SbError::Outside || e == SbError::BadPath {
            eprintln!("pocket-webd: security: refused path ({e})");
        }
        ApiError::new(st, code)
    }
}

pub type ApiResult<T> = Result<T, ApiError>;

// ------------------------------------------------------------------- guard

fn is_public(path: &str) -> bool {
    matches!(
        path,
        "/" | "/index.html" | "/favicon.svg" | "/api/session" | "/api/pair/pin" | "/api/pair/qr"
    ) || path.starts_with("/a/")
}

pub fn cookie_token(h: &HeaderMap) -> Option<String> {
    for v in h.get_all(header::COOKIE) {
        let Ok(s) = v.to_str() else { continue };
        for part in s.split(';') {
            if let Some(t) = part.trim().strip_prefix("pwd_sid=") {
                if t.len() == 64 && t.bytes().all(|b| b.is_ascii_hexdigit()) {
                    return Some(t.to_string());
                }
            }
        }
    }
    None
}

/// Requests per second, by kind: a wall of covers that loads must not get a pause
/// refused, and two tabs opened at once must both get their scripts (they are in
/// memory: cheap to send, and nothing to guess there).
fn budget(path: &str) -> (u32, u32) {
    match path {
        "/" | "/favicon.svg" => (1, 200),
        p if p.starts_with("/a/") => (1, 200),
        "/api/music/cmd" | "/api/music/report" | "/api/music/output" | "/api/music/play" | "/api/music/queue" | "/api/film/data" | "/api/events" => (2, REQ_PER_SEC),
        // A folder of small files; how many run at once is limited in uploads.rs.
        "/api/upload" | "/api/upload/check" => (3, 200),
        _ => (0, REQ_PER_SEC),
    }
}

fn rate_ok(ctx: &Ctx, ip: std::net::IpAddr, path: &str) -> bool {
    let (kind, max) = budget(path);
    let now = Instant::now();
    let mut g = ctx.app.lock();
    if g.req_window.len() > 1024 {
        g.req_window.retain(|_, (t, _)| now.duration_since(*t).as_secs() < 2);
    }
    let e = g.req_window.entry((ip, kind)).or_insert((now, 0));
    if now.duration_since(e.0).as_secs() >= 1 {
        *e = (now, 0);
    }
    e.1 += 1;
    e.1 <= max
}

/// Every request: listener generation, Host allowlist (DNS rebinding),
/// per-IP rate, Origin/Sec-Fetch-Site (cross-site requests), session cookie
/// and CSRF token for state-changing calls, then security headers.
async fn guard(State(ctx): State<Ctx>, ConnectInfo(peer): ConnectInfo<SocketAddr>, mut req: Request, next: Next) -> Response {
    if ctx.app.live_gen() != Some(ctx.gen) {
        return ApiError::new(StatusCode::SERVICE_UNAVAILABLE, "disabled").into_response();
    }
    let h = req.headers();
    let host = h.get(header::HOST).and_then(|v| v.to_str().ok()).unwrap_or("").to_ascii_lowercase();
    if !ctx.hosts.contains(&host) {
        eprintln!("pocket-webd: security: bad Host header from {}", peer.ip());
        return ApiError::new(StatusCode::MISDIRECTED_REQUEST, "bad_host").into_response();
    }
    if !rate_ok(&ctx, peer.ip(), req.uri().path()) {
        return ApiError::new(StatusCode::TOO_MANY_REQUESTS, "rate_limited").retry(1).into_response();
    }
    let unsafe_method = !matches!(*req.method(), Method::GET | Method::HEAD);
    match h.get(header::ORIGIN).map(|v| v.to_str().unwrap_or("")) {
        Some(o) if o != format!("http://{host}") => {
            eprintln!("pocket-webd: security: cross-origin request refused from {}", peer.ip());
            return ApiError::new(StatusCode::FORBIDDEN, "bad_origin").into_response();
        }
        None if unsafe_method => return ApiError::new(StatusCode::FORBIDDEN, "missing_origin").into_response(),
        _ => {}
    }
    if h.get("sec-fetch-site").and_then(|v| v.to_str().ok()) == Some("cross-site") {
        return ApiError::new(StatusCode::FORBIDDEN, "cross_site").into_response();
    }

    let path = req.uri().path().to_string();
    let session: Option<Session> = cookie_token(h).and_then(|t| ctx.app.session(&t));
    if path.starts_with("/api/") && !is_public(&path) {
        let Some(s) = session.clone() else {
            return ApiError::new(StatusCode::UNAUTHORIZED, "unauthorized").into_response();
        };
        if unsafe_method {
            let tok = h.get("x-csrf-token").and_then(|v| v.to_str().ok()).unwrap_or("");
            if !ct_eq(tok.as_bytes(), s.csrf.as_bytes()) {
                eprintln!("pocket-webd: security: bad CSRF token from {}", peer.ip());
                return ApiError::new(StatusCode::FORBIDDEN, "bad_csrf").into_response();
            }
        }
    }
    if let Some(s) = session {
        req.extensions_mut().insert(s);
    }
    req.extensions_mut().insert(peer);

    let mut resp = next.run(req).await;
    let hd = resp.headers_mut();
    let set = |hd: &mut HeaderMap, k: &'static str, v: &'static str| {
        if !hd.contains_key(k) {
            hd.insert(k, HeaderValue::from_static(v));
        }
    };
    set(
        hd,
        "content-security-policy",
        "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' data: blob:; media-src 'self' blob:; \
         connect-src 'self'; font-src 'self'; base-uri 'none'; form-action 'self'; frame-ancestors 'none'",
    );
    set(hd, "x-content-type-options", "nosniff");
    set(hd, "x-frame-options", "DENY");
    set(hd, "referrer-policy", "no-referrer");
    set(hd, "cross-origin-opener-policy", "same-origin");
    set(hd, "cross-origin-resource-policy", "same-origin");
    set(hd, "permissions-policy", "camera=(), microphone=(), geolocation=(), payment=()");
    set(hd, "cache-control", if path.starts_with("/api/") { "no-store" } else { "no-cache" });
    resp
}
