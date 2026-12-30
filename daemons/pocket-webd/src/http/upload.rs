// SPDX-License-Identifier: AGPL-3.0-only
//! Streaming, atomic uploads: `PUT /api/upload?root=&path=&name=[&overwrite=1]`
//! with the raw file as the body (no multipart buffering).
//!
//! The body is streamed into `.<name>.<rand>.pocket-part` in the destination
//! directory (same filesystem), size-verified against Content-Length,
//! fsync'd, then renamed over the final name. Any failure, cancellation or
//! client disconnect removes the part file (Drop guard), so a completed file
//! is never left truncated.

use super::files::check_space;
use super::{ApiError, ApiResult, Ctx};
use crate::auth::Session;
use crate::rng;
use crate::sandbox::{rel_of, PART_SUFFIX};
use crate::state::App;
use crate::uploads::Upload;
use axum::body::Body;
use axum::extract::{Query, State};
use axum::http::{header, HeaderMap, StatusCode};
use axum::{Extension, Json};
use http_body_util::BodyExt;
use serde::Deserialize;
use serde_json::json;
use std::os::unix::fs::OpenOptionsExt;
use std::path::PathBuf;
use std::sync::atomic::Ordering;
use std::sync::Arc;
use std::time::Duration;
use tokio::io::{AsyncWriteExt, BufWriter};

/// A stalled client (no bytes for this long) is dropped.
const STALL: Duration = Duration::from_secs(60);

#[derive(Deserialize)]
pub struct UpReq {
    root: String,
    #[serde(default)]
    path: String,
    name: String,
    #[serde(default)]
    overwrite: u8,
}

/// Removes the part file and records the outcome unless disarmed.
struct PartGuard {
    app: App,
    up: Arc<Upload>,
    part: Option<PathBuf>,
    state: &'static str,
    reason: &'static str,
}

impl PartGuard {
    fn fail(&mut self, st: StatusCode, code: &'static str) -> ApiError {
        self.reason = code;
        if code == "cancelled" {
            self.state = "cancelled";
        }
        ApiError::new(st, code)
    }
}

/// The reason a write ended: a card that got full meanwhile is named as that.
fn why(e: &std::io::Error, other: &'static str) -> &'static str {
    match e.raw_os_error() {
        Some(libc::ENOSPC) => "no_space",
        Some(libc::EROFS) => "read_only",
        _ => other,
    }
}

impl Drop for PartGuard {
    fn drop(&mut self) {
        if let Some(p) = self.part.take() {
            let _ = std::fs::remove_file(&p);
        }
        self.app.uploads.finish(self.up.id, self.state, self.reason);
        if self.state == "done" {
            self.app.presence.files_changed();
        }
        if self.state != "done" {
            eprintln!("pocket-webd: upload {} {} ({})", self.up.name, self.state, self.reason);
        }
    }
}

#[derive(Deserialize)]
pub struct CheckReq {
    root: String,
    #[serde(default)]
    path: String,
    name: String,
    size: u64,
    #[serde(default)]
    overwrite: u8,
}

/// `GET /api/upload/check?root=&path=&name=&size=[&overwrite=1]`: the same
/// up-front checks as `upload`, without a body. A browser that is still
/// sending when `upload` rejects early sees only a dropped connection
/// ("network error"), so the web app asks here first to show the real reason.
pub async fn check(
    State(ctx): State<Ctx>,
    Extension(_session): Extension<Session>,
    Query(q): Query<CheckReq>,
) -> ApiResult<Json<serde_json::Value>> {
    let app = &ctx.app;
    if q.size > app.cfg.max_upload {
        return Err(ApiError::new(StatusCode::PAYLOAD_TOO_LARGE, "too_large"));
    }
    let e = app.roots.resolve_new(&q.root, &q.path, &q.name)?;
    if let Ok(m) = e.path().symlink_metadata() {
        if m.is_dir() || m.file_type().is_symlink() || q.overwrite != 1 {
            return Err(ApiError::new(StatusCode::CONFLICT, "exists"));
        }
    }
    check_space(&e.parent, q.size, app.cfg.free_reserve)?;
    if app.uploads.full() {
        return Err(ApiError::new(StatusCode::TOO_MANY_REQUESTS, "too_many_uploads").retry(2));
    }
    Ok(Json(json!({ "ok": true })))
}

pub async fn upload(
    State(ctx): State<Ctx>,
    Extension(_session): Extension<Session>,
    Query(q): Query<UpReq>,
    headers: HeaderMap,
    body: Body,
) -> ApiResult<(StatusCode, Json<serde_json::Value>)> {
    let app = ctx.app.clone();
    let total: u64 = headers
        .get(header::CONTENT_LENGTH)
        .and_then(|v| v.to_str().ok())
        .and_then(|v| v.parse().ok())
        .ok_or(ApiError::new(StatusCode::LENGTH_REQUIRED, "length_required"))?;
    if total > app.cfg.max_upload {
        return Err(ApiError::new(StatusCode::PAYLOAD_TOO_LARGE, "too_large"));
    }
    let overwrite = q.overwrite == 1;
    let e = app.roots.resolve_new(&q.root, &q.path, &q.name)?;
    let dest = e.path();
    if let Ok(m) = dest.symlink_metadata() {
        if m.is_dir() || m.file_type().is_symlink() || !overwrite {
            return Err(ApiError::new(StatusCode::CONFLICT, "exists"));
        }
    }
    check_space(&e.parent, total, app.cfg.free_reserve)?;
    let dir_rel = rel_of(&e.root, &e.parent);
    let up = app
        .uploads
        .begin(&q.name, &q.root, &dir_rel, total)
        .ok_or(ApiError::new(StatusCode::TOO_MANY_REQUESTS, "too_many_uploads").retry(2))?;
    let part_name = if q.name.len() + 32 <= 255 {
        format!(".{}.{}{PART_SUFFIX}", q.name, rng::hex(4))
    } else {
        format!(".upload.{}{PART_SUFFIX}", rng::hex(8))
    };
    let part = e.parent.join(part_name);
    let mut g = PartGuard { app: app.clone(), up: up.clone(), part: None, state: "failed", reason: "client_disconnected" };

    let std_file = std::fs::OpenOptions::new()
        .write(true)
        .create_new(true)
        .mode(0o644)
        .custom_flags(libc::O_NOFOLLOW | libc::O_CLOEXEC)
        .open(&part)
        .map_err(|_| g.fail(StatusCode::FORBIDDEN, "cannot_create"))?;
    g.part = Some(part.clone());
    let mut w = BufWriter::with_capacity(256 * 1024, tokio::fs::File::from_std(std_file));

    let mut body = body;
    let mut received: u64 = 0;
    loop {
        let frame = match tokio::time::timeout(STALL, body.frame()).await {
            Err(_) => return Err(g.fail(StatusCode::REQUEST_TIMEOUT, "stalled")),
            Ok(None) => break,
            Ok(Some(Err(_))) => return Err(g.fail(StatusCode::BAD_REQUEST, "client_aborted")),
            Ok(Some(Ok(f))) => f,
        };
        if up.cancel.load(Ordering::Relaxed) {
            return Err(g.fail(StatusCode::CONFLICT, "cancelled"));
        }
        let Ok(data) = frame.into_data() else { continue };
        received += data.len() as u64;
        if received > total {
            return Err(g.fail(StatusCode::PAYLOAD_TOO_LARGE, "body_exceeds_length"));
        }
        if let Err(e) = w.write_all(&data).await {
            return Err(g.fail(StatusCode::INSUFFICIENT_STORAGE, why(&e, "write_failed")));
        }
        up.bytes.store(received, Ordering::Relaxed);
    }
    if received != total {
        return Err(g.fail(StatusCode::BAD_REQUEST, "short_body"));
    }
    if let Err(e) = w.flush().await {
        return Err(g.fail(StatusCode::INSUFFICIENT_STORAGE, why(&e, "write_failed")));
    }
    let f = w.into_inner();
    if let Err(e) = f.sync_all().await {
        return Err(g.fail(StatusCode::INSUFFICIENT_STORAGE, why(&e, "sync_failed")));
    }
    drop(f);
    let on_disk = std::fs::metadata(&part).map(|m| m.len()).unwrap_or(u64::MAX);
    if on_disk != total {
        return Err(g.fail(StatusCode::INTERNAL_SERVER_ERROR, "size_mismatch"));
    }
    // Re-check the destination right before the atomic rename.
    if let Ok(m) = dest.symlink_metadata() {
        if m.is_dir() || m.file_type().is_symlink() || !overwrite {
            return Err(g.fail(StatusCode::CONFLICT, "exists"));
        }
    }
    if std::fs::rename(&part, &dest).is_err() {
        return Err(g.fail(StatusCode::INTERNAL_SERVER_ERROR, "rename_failed"));
    }
    g.part = None;
    g.state = "done";
    g.reason = "";
    eprintln!("pocket-webd: upload {}:{}/{} done ({} bytes)", q.root, dir_rel, q.name, total);
    Ok((StatusCode::CREATED, Json(json!({ "ok": true, "name": q.name, "size": total, "id": up.id }))))
}
