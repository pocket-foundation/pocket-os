// SPDX-License-Identifier: AGPL-3.0-only
//! Games for the companion: what was played, for how long, what is finished
//! (crate::games). Read-only, except for the two marks favourite and finished.
//! ROM files are not served here.

use super::stream::serve;
use super::{ApiError, ApiResult, Ctx};
use crate::games::{self, finished_value, mark, with, FAVORITES, FINISHED, FORGET};
use axum::extract::{Path as UrlPath, Query, State};
use axum::http::{HeaderMap, StatusCode};
use axum::response::Response;
use axum::Json;
use serde::Deserialize;
use serde_json::{json, Value};
use std::path::PathBuf;

const MAX_DAYS: i64 = 800;
const MAX_ART: u64 = 8 << 20;

fn now() -> i64 {
    crate::auth::unix_now() as i64
}

async fn on_card<T: Send + 'static>(ctx: &Ctx, f: impl FnOnce(PathBuf, Ctx) -> ApiResult<T> + Send + 'static) -> ApiResult<T> {
    let (dir, c) = (ctx.app.cfg.files_base.join(".pocketos"), ctx.clone());
    tokio::task::spawn_blocking(move || f(dir, c)).await.unwrap_or_else(|_| Err(ApiError::new(StatusCode::INTERNAL_SERVER_ERROR, "internal")))
}

fn missing() -> ApiError {
    ApiError::new(StatusCode::NOT_FOUND, "not_found")
}

#[derive(Deserialize)]
pub struct DaysQ {
    /// How many local days, today last.
    days: Option<i64>,
}

pub async fn summary(State(ctx): State<Ctx>, Query(q): Query<DaysQ>) -> ApiResult<Json<Value>> {
    let n = q.days.unwrap_or(games::WEEK).clamp(1, MAX_DAYS);
    on_card(&ctx, move |dir, _| Ok(Json(with(&dir, |d| d.summary(n, now()))))).await
}

#[derive(Deserialize)]
pub struct ListQ {
    #[serde(default)]
    sort: String,
    #[serde(default)]
    system: String,
    #[serde(default)]
    q: String,
    #[serde(default)]
    favorite: u8,
    #[serde(default)]
    offset: usize,
    limit: Option<usize>,
}

pub async fn list(State(ctx): State<Ctx>, Query(q): Query<ListQ>) -> ApiResult<Json<Value>> {
    if !["", "played", "last", "finished", "title"].contains(&q.sort.as_str()) {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_sort"));
    }
    let limit = q.limit.unwrap_or(100).min(500);
    on_card(&ctx, move |dir, _| Ok(Json(with(&dir, |d| d.list(&q.sort, &q.system, &q.q, q.favorite == 1, q.offset, limit))))).await
}

pub async fn one(State(ctx): State<Ctx>, UrlPath(id): UrlPath<String>, Query(q): Query<DaysQ>) -> ApiResult<Json<Value>> {
    let n = q.days.unwrap_or(games::WEEK).clamp(1, MAX_DAYS);
    on_card(&ctx, move |dir, c| {
        let (mut v, f) = with(&dir, |d| d.known(&id).map(|k| (d.one(&k, n, now()), d.file(&k)))).ok_or_else(missing)?;
        v["file"] = json!(f.and_then(|f| c.app.roots.locate(&f)).map(|(root, path)| json!({ "root": root, "path": path })));
        Ok(Json(v))
    })
    .await
}

#[derive(Deserialize)]
pub struct MarkReq {
    favorite: Option<bool>,
    finished: Option<bool>,
    /// Only for a game that is gone from the card: its time and marks go.
    #[serde(default)]
    forget: bool,
}

#[derive(Deserialize)]
pub struct ArtQ {
    /// "shots" = a picture of the game itself before its box.
    #[serde(default)]
    art: String,
}

pub async fn set(State(ctx): State<Ctx>, UrlPath(id): UrlPath<String>, Json(r): Json<MarkReq>) -> ApiResult<Json<Value>> {
    on_card(&ctx, move |dir, c| {
        let k = with(&dir, |d| d.known(&id)).ok_or_else(missing)?;
        let put = |file: &str, v: Option<&str>| {
            mark(&dir, file, &k, v).map_err(|e| {
                eprintln!("pocket-webd: cannot save {file}: {e}");
                ApiError::new(StatusCode::INSUFFICIENT_STORAGE, "not_saved")
            })
        };
        if r.forget {
            if with(&dir, |d| d.file(&k)).is_some() {
                return Err(ApiError::new(StatusCode::CONFLICT, "still_there"));
            }
            put(FORGET, Some(""))?;
            put(FAVORITES, None)?;
            put(FINISHED, None)?;
            c.app.presence.poke();
            return Ok(Json(json!({ "ok": true })));
        }
        if let Some(on) = r.favorite {
            put(FAVORITES, Some(if on { "1" } else { "0" }))?;
        }
        if let Some(on) = r.finished {
            let v = finished_value(&dir, &k, now());
            put(FINISHED, on.then_some(v.as_str()))?;
        }
        c.app.presence.poke();
        Ok(Json(json!({ "ok": true, "game": with(&dir, |d| d.one(&k, games::WEEK, now())) })))
    })
    .await
}

pub async fn cover(State(ctx): State<Ctx>, UrlPath(id): UrlPath<String>, Query(q): Query<ArtQ>, headers: HeaderMap) -> ApiResult<Response> {
    let p = on_card(&ctx, move |dir, c| {
        let tries = with(&dir, |d| d.known(&id).map(|k| d.covers(&k, q.art == "shots"))).ok_or_else(missing)?;
        for t in tries {
            let ok = std::fs::metadata(&t).map_or(false, |m| m.is_file() && m.len() > 0 && m.len() <= MAX_ART);
            let image = matches!(crate::media::ext_of(&t.to_string_lossy()).as_str(), "png" | "jpg" | "jpeg");
            if !ok || !image {
                continue;
            }
            // the library file is data from the card: only pictures inside the allowed roots
            if let Some((root, rel)) = c.app.roots.locate(&t) {
                return Ok(c.app.roots.resolve_existing(&root, &rel)?.1);
            }
        }
        Err(ApiError::new(StatusCode::NOT_FOUND, "no_cover"))
    })
    .await?;
    serve(&p, &headers, "private, max-age=3600").await
}
