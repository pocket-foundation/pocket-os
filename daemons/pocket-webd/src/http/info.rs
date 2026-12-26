// SPDX-License-Identifier: AGPL-3.0-only
//! Device overview, upload manager and music endpoints. Music goes through
//! pocket-musicd (the same service the handheld uses); no separate library.

use super::files::statvfs;
use super::{ApiError, ApiResult, Ctx};
use crate::music;
use axum::extract::{Path, State};
use axum::http::StatusCode;
use axum::Json;
use serde::Deserialize;
use serde_json::{json, Value};
use std::fs;

fn read_trim(p: &str) -> Option<String> {
    fs::read_to_string(p).ok().map(|s| s.trim().to_string()).filter(|s| !s.is_empty())
}

fn battery() -> Value {
    let Ok(rd) = fs::read_dir("/sys/class/power_supply") else { return Value::Null };
    for e in rd.flatten() {
        let base = e.path();
        let ty = fs::read_to_string(base.join("type")).unwrap_or_default();
        if ty.trim() != "Battery" {
            continue;
        }
        let cap: Option<i64> =
            fs::read_to_string(base.join("capacity")).ok().and_then(|s| s.trim().parse().ok());
        let status = fs::read_to_string(base.join("status")).unwrap_or_default().trim().to_lowercase();
        return json!({ "percent": cap, "status": status, "charging": status == "charging" || status == "full" });
    }
    Value::Null
}

fn meminfo() -> Value {
    let s = fs::read_to_string("/proc/meminfo").unwrap_or_default();
    let get = |k: &str| -> u64 {
        s.lines()
            .find(|l| l.starts_with(k))
            .and_then(|l| l.split_whitespace().nth(1))
            .and_then(|v| v.parse().ok())
            .unwrap_or(0)
            * 1024
    };
    json!({ "total": get("MemTotal:"), "available": get("MemAvailable:") })
}

pub async fn music_status_value(app: &crate::state::App) -> Value {
    app.player.ask(app, "STATUS").await.unwrap_or_else(|| json!({ "available": false }))
}

pub fn device_value(app: &crate::state::App) -> Value {
    let storage = app.cfg.files_base.canonicalize().ok().and_then(|p| statvfs(&p));
    let temp_c = read_trim("/sys/class/thermal/thermal_zone0/temp").and_then(|t| t.parse::<f64>().ok()).map(|t| t / 1000.0);
    let uptime = read_trim("/proc/uptime")
        .and_then(|u| u.split_whitespace().next().and_then(|v| v.parse::<f64>().ok()))
        .map_or(0, |v| v as u64);
    let snap = app.status_snapshot();
    json!({
        "hostname": read_trim("/proc/sys/kernel/hostname").unwrap_or_else(|| "pocketos".into()),
        "version": read_trim(&app.cfg.version_file.to_string_lossy()).unwrap_or_else(|| "dev".into()),
        "uptime": uptime,
        "battery": battery(),
        "storage": storage.map(|(free, total)| json!({ "free": free, "total": total })),
        "memory": meminfo(),
        "temp_c": temp_c,
        "network": { "iface": snap.iface, "ip": snap.ip, "port": app.cfg.port },
        "sessions": snap.sessions.len(),
        "uploads_active": app.uploads.active().len(),
        "power": crate::power::current(),
    })
}

pub async fn device(State(ctx): State<Ctx>) -> Json<Value> {
    let mut v = device_value(&ctx.app);
    v["music"] = music_status_value(&ctx.app).await;
    Json(v)
}

pub async fn uploads(State(ctx): State<Ctx>) -> Json<Value> {
    Json(json!({ "active": ctx.app.uploads.active(), "history": ctx.app.uploads.history() }))
}

pub async fn cancel_upload(State(ctx): State<Ctx>, Path(id): Path<u64>) -> ApiResult<Json<Value>> {
    if ctx.app.uploads.cancel(id) {
        Ok(Json(json!({ "ok": true })))
    } else {
        Err(ApiError::new(StatusCode::NOT_FOUND, "not_found"))
    }
}

pub async fn music_status(State(ctx): State<Ctx>) -> Json<Value> {
    Json(music_status_value(&ctx.app).await)
}

pub async fn music_tracks(State(ctx): State<Ctx>) -> ApiResult<Json<Value>> {
    // The number first: rows that change in between are asked for again, never taken for the old ones.
    let st = music::parse_status(&music::request(&ctx.app.cfg.music_sock, "STATUS").await.unwrap_or_default());
    let body = music::request(&ctx.app.cfg.music_sock, "LIST")
        .await
        .ok_or(ApiError::new(StatusCode::SERVICE_UNAVAILABLE, "musicd_unavailable"))?;
    Ok(Json(json!({ "qrev": st.qrev, "tracks": music::parse_list(&body) })))
}

#[derive(Deserialize)]
pub struct CmdReq {
    cmd: String,
    value: Option<i64>,
}

/// Latest valid command wins (§15.6 multi-controller policy): commands are
/// forwarded as-is to musicd, which serialises them with the handheld's. The
/// answer carries the state after it (`music`), and every page is told at once.
pub async fn music_cmd(State(ctx): State<Ctx>, Json(r): Json<CmdReq>) -> ApiResult<Json<Value>> {
    let line = music::command_line(&r.cmd, r.value).ok_or(ApiError::new(StatusCode::BAD_REQUEST, "bad_command"))?;
    super::library::run(&ctx, &line).await
}

#[derive(Deserialize)]
pub struct PlayReq {
    root: String,
    path: String,
}

const AUDIO_EXT: [&str; 8] = ["mp3", "flac", "wav", "ogg", "m4a", "aac", "opus", "wma"];

pub fn is_audio(p: &std::path::Path) -> bool {
    AUDIO_EXT.contains(&crate::media::ext_of(&p.to_string_lossy()).as_str())
}

pub async fn music_playfile(State(ctx): State<Ctx>, Json(r): Json<PlayReq>) -> ApiResult<Json<Value>> {
    let (_, p) = ctx.app.roots.resolve_existing(&r.root, &r.path)?;
    let s = p.to_string_lossy().into_owned();
    let ext = s.rsplit('.').next().unwrap_or("").to_ascii_lowercase();
    if !p.is_file() || !AUDIO_EXT.contains(&ext.as_str()) {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "not_audio"));
    }
    if s.len() > 580 || s.contains('\n') {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "path_too_long"));
    }
    super::library::run(&ctx, &format!("PLAYFILE {s}")).await
}
