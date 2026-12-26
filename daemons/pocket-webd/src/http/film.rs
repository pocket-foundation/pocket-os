// SPDX-License-Identifier: AGPL-3.0-only
//! A film's sound tracks and subtitles, and the film repacked with the chosen
//! ones while it plays (crate::film).

use super::shelf::VIDEO_EXT;
use super::{ApiError, ApiResult, Ctx};
use crate::film::{self, Want};
use axum::body::Body;
use axum::extract::{Query, State};
use axum::http::{header, HeaderValue, StatusCode};
use axum::response::{IntoResponse, Response};
use axum::Json;
use serde::Deserialize;
use serde_json::{json, Value};
use std::path::PathBuf;

#[derive(Deserialize)]
pub struct LocQ {
    root: String,
    path: String,
}

fn film_path(ctx: &Ctx, root: &str, path: &str) -> ApiResult<PathBuf> {
    let (_, p) = ctx.app.roots.resolve_existing(root, path)?;
    if !p.is_file() || !VIDEO_EXT.contains(&crate::media::ext_of(&p.to_string_lossy()).as_str()) {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "not_a_video"));
    }
    Ok(p)
}

fn unreadable() -> ApiError {
    ApiError::new(StatusCode::UNPROCESSABLE_ENTITY, "unreadable")
}

/// `{duration, video, audio: [..], subs: [..]}`; files beside the film first, as the handheld picks them.
pub async fn info(State(ctx): State<Ctx>, Query(q): Query<LocQ>) -> ApiResult<Json<Value>> {
    let p = film_path(&ctx, &q.root, &q.path)?;
    let i = ctx.app.film.info(&ctx.app, &p).await.ok_or_else(unreadable)?;
    let mut subs = film::sidecars(&p);
    subs.extend(i.subs.iter().cloned());
    let mut v = json!(i);
    v["subs"] = json!(subs);
    Ok(Json(v))
}

#[derive(Deserialize)]
pub struct SubQ {
    root: String,
    path: String,
    name: String,
}

/// A subtitle file beside the film, whole (they are small), as `[start, end, text]`.
pub async fn sub(State(ctx): State<Ctx>, Query(q): Query<SubQ>) -> ApiResult<Json<Value>> {
    let p = film_path(&ctx, &q.root, &q.path)?;
    let f = p.with_file_name(&q.name);
    if !film::sidecars(&p).iter().any(|s| s.kind == "text" && s.title == q.name) || ctx.app.roots.locate(&f).is_none() {
        return Err(ApiError::new(StatusCode::NOT_FOUND, "not_found"));
    }
    let c = tokio::task::spawn_blocking(move || film::read_cues(&f)).await.ok().flatten();
    Ok(Json(json!({ "cues": c.ok_or_else(unreadable)? })))
}

#[derive(Deserialize)]
pub struct DataQ {
    root: String,
    path: String,
    page: String,
    #[serde(default)]
    at: f64,
    #[serde(default)]
    audio: usize,
    #[serde(default)]
    sub: String,
    #[serde(default)]
    can: String,
}

pub async fn data(State(ctx): State<Ctx>, Query(q): Query<DataQ>) -> ApiResult<Response> {
    let p = film_path(&ctx, &q.root, &q.path)?;
    if !crate::player::valid_id(&q.page) || !(0.0..1e6).contains(&q.at) {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_request"));
    }
    let i = ctx.app.film.info(&ctx.app, &p).await.ok_or_else(unreadable)?;
    let w = Want { page: q.page, at: q.at, audio: q.audio, sub: q.sub, can: q.can.split(',').map(String::from).collect() };
    let body = ctx.app.film.start(&ctx.app, &p, &i, w).await.map_err(|e| ApiError::new(StatusCode::CONFLICT, e))?;
    let mut r = Body::from_stream(tokio_util::io::ReaderStream::with_capacity(body, 64 * 1024)).into_response();
    r.headers_mut().insert(header::CONTENT_TYPE, HeaderValue::from_static("application/octet-stream"));
    Ok(r)
}
