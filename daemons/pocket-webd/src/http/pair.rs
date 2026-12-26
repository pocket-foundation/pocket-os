// SPDX-License-Identifier: AGPL-3.0-only
//! Pairing (PIN / one-time QR token) -> browser session, logout, session list.

use super::{ApiError, ApiResult, Ctx, COOKIE};
use crate::auth::{ua_label, Session};
use axum::extract::{Path, State};
use axum::http::{header, HeaderMap, HeaderValue, StatusCode};
use axum::response::{IntoResponse, Response};
use axum::{Extension, Json};
use serde::Deserialize;
use serde_json::json;
use std::net::SocketAddr;
use std::time::Instant;

#[derive(Deserialize)]
pub struct PinReq {
    pin: String,
}

#[derive(Deserialize)]
pub struct QrReq {
    token: String,
}

enum Cred<'a> {
    Pin(&'a str),
    Qr(&'a str),
}

/// Shared pairing path: rate limit -> verify -> mint session -> cookie.
fn pair(ctx: &Ctx, peer: SocketAddr, headers: &HeaderMap, cred: Cred) -> ApiResult<Response> {
    let ip = peer.ip();
    let now = Instant::now();
    let mut g = ctx.app.lock();
    if !g.enabled {
        return Err(ApiError::new(StatusCode::SERVICE_UNAVAILABLE, "disabled"));
    }
    if let Err(d) = g.limiter.check(ip, now) {
        return Err(ApiError::new(StatusCode::TOO_MANY_REQUESTS, "locked_out").retry(d.as_secs() + 1));
    }
    let (ok, kind) = match cred {
        Cred::Pin(p) => (p.len() <= 16 && g.pairing.check_pin(p), "PIN"),
        Cred::Qr(t) => (t.len() <= 64 && g.pairing.take_qr(t, now), "QR token"),
    };
    if !ok {
        let lock = g.limiter.fail(ip, now);
        // Never log the attempted secret.
        match lock {
            Some(d) => eprintln!("pocket-webd: security: bad {kind} from {ip}, locked out {}s", d.as_secs()),
            None => eprintln!("pocket-webd: security: bad {kind} from {ip}"),
        }
        let e = ApiError::new(StatusCode::UNAUTHORIZED, if kind == "PIN" { "bad_pin" } else { "bad_token" });
        return Err(match lock {
            Some(d) => e.retry(d.as_secs()),
            None => e,
        });
    }
    g.limiter.success(ip);
    let ua = headers.get(header::USER_AGENT).and_then(|v| v.to_str().ok()).unwrap_or("");
    let (token, s) = g.sessions.create(ua_label(ua), ip, now);
    let max_age = g.sessions.max_age().as_secs();
    g.pair_seq += 1;
    drop(g);
    eprintln!("pocket-webd: paired session {} ({}) via {kind} from {ip}", s.id, s.label);
    // No `Secure` flag: the companion is plain HTTP on the LAN (see docs/web-companion.md).
    let cookie = format!("{COOKIE}={token}; Path=/; HttpOnly; SameSite=Strict; Max-Age={max_age}");
    let mut r = Json(json!({ "ok": true, "session_id": s.id, "csrf": s.csrf, "label": s.label })).into_response();
    r.headers_mut().insert(header::SET_COOKIE, HeaderValue::from_str(&cookie).expect("ascii cookie"));
    Ok(r)
}

pub async fn pin(
    State(ctx): State<Ctx>,
    Extension(peer): Extension<SocketAddr>,
    headers: HeaderMap,
    Json(r): Json<PinReq>,
) -> ApiResult<Response> {
    pair(&ctx, peer, &headers, Cred::Pin(&r.pin))
}

pub async fn qr(
    State(ctx): State<Ctx>,
    Extension(peer): Extension<SocketAddr>,
    headers: HeaderMap,
    Json(r): Json<QrReq>,
) -> ApiResult<Response> {
    pair(&ctx, peer, &headers, Cred::Qr(&r.token))
}

/// Probe used by the web app on load. Never includes the PIN.
pub async fn session(State(ctx): State<Ctx>, s: Option<Extension<Session>>) -> Json<serde_json::Value> {
    let g = ctx.app.lock();
    let idle = g.sessions.idle().as_secs();
    let max = g.sessions.max_age().as_secs();
    drop(g);
    match s {
        Some(Extension(s)) => Json(json!({
            "authenticated": true, "session_id": s.id, "csrf": s.csrf, "label": s.label,
            "idle_timeout": idle,
            "expires_in": max.saturating_sub(Instant::now().duration_since(s.created).as_secs()),
        })),
        None => Json(json!({ "authenticated": false })),
    }
}

pub async fn logout(State(ctx): State<Ctx>, Extension(s): Extension<Session>) -> Response {
    ctx.app.lock().sessions.revoke_id(&s.id);
    crate::player::Player::check_owner(&ctx.app).await;
    let mut r = Json(json!({ "ok": true })).into_response();
    let clear = format!("{COOKIE}=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
    r.headers_mut().insert(header::SET_COOKIE, HeaderValue::from_str(&clear).expect("ascii"));
    r
}

pub async fn list(State(ctx): State<Ctx>, Extension(me): Extension<Session>) -> Json<serde_json::Value> {
    let v = ctx.app.lock().sessions.list(Instant::now());
    let open = ctx.app.presence.open_sessions();
    Json(json!({
        "sessions": v.iter().map(|s| json!({
            "id": s.id, "label": s.label, "ip": s.ip.to_string(),
            "created": s.created_unix, "last_seen": s.last_seen_unix, "current": s.id == me.id, "open": open.contains(&s.id),
        })).collect::<Vec<_>>()
    }))
}

#[derive(Deserialize)]
pub struct NameReq {
    label: String,
}

/// A browser's own name (asked after pairing); never another one's.
pub async fn rename(State(ctx): State<Ctx>, Path(id): Path<String>, Extension(me): Extension<Session>, Json(r): Json<NameReq>) -> ApiResult<Json<serde_json::Value>> {
    let label: String = r.label.split_whitespace().collect::<Vec<_>>().join(" ").chars().filter(|c| !c.is_control() && *c != '|').take(32).collect();
    if id != me.id || label.is_empty() {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_name"));
    }
    ctx.app.lock().sessions.rename(&id, &label);
    ctx.app.player.renamed(&ctx.app, &id, &label).await;
    ctx.app.presence.poke();
    Ok(Json(json!({ "ok": true, "label": label })))
}

pub async fn revoke(State(ctx): State<Ctx>, Path(id): Path<String>) -> ApiResult<Json<serde_json::Value>> {
    let known = ctx.app.lock().sessions.revoke_id(&id);
    if known {
        crate::player::Player::check_owner(&ctx.app).await;
        eprintln!("pocket-webd: session {id} revoked from the web");
        Ok(Json(json!({ "ok": true })))
    } else {
        Err(ApiError::new(StatusCode::NOT_FOUND, "not_found"))
    }
}
