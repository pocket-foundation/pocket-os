// SPDX-License-Identifier: AGPL-3.0-only
//! Videos, ebooks and recent activity for the companion.
//!
//! * Videos mirror the handheld's library (media_library.c): every video under
//!   the videos root, two folder levels deep, sorted by title; "not finished"
//!   comes from the recent-activity progress. Folders use `/api/files`.
//! * Ebooks: the books root (three levels), covers and positions from the
//!   handheld's reader cache.
//! * Recents: the UI's history file, paths mapped into the sandbox.
//!
//! Lists are built per request (no background scan, no index); thumbnails and
//! covers are only the handheld's own cached images or a poster file.

use super::library::folder_image;
use super::stream::{image, serve};
use super::{ApiError, ApiResult, Ctx};
use crate::media::{self, ext_of, Cached};
use axum::extract::{Query, State};
use axum::http::{HeaderMap, StatusCode};
use axum::response::Response;
use axum::Json;
use serde::Deserialize;
use serde_json::{json, Value};
use std::collections::HashMap;
use std::path::Path;

pub const VIDEO_EXT: [&str; 6] = ["mp4", "mkv", "avi", "webm", "mov", "m4v"];

pub fn is_video(p: &Path) -> bool {
    p.extension().map_or(false, |e| VIDEO_EXT.iter().any(|x| e.eq_ignore_ascii_case(x)))
}
pub const BOOK_EXT: [&str; 5] = ["epub", "pdf", "cbz", "cbr", "txt"];
const MAX_ITEMS: usize = 2000;

fn recents(ctx: &Ctx) -> Vec<media::Recent> {
    match std::fs::metadata(&ctx.app.cfg.recents_file) {
        Ok(m) if m.len() <= 1 << 20 => media::parse_recents(&std::fs::read_to_string(&ctx.app.cfg.recents_file).unwrap_or_default()),
        _ => Vec::new(),
    }
}

/// Progress (permille) per absolute path for one category.
fn progress(ctx: &Ctx, cats: &[&str]) -> HashMap<String, (i64, i64)> {
    recents(ctx).into_iter().filter(|r| cats.contains(&r.cat)).map(|r| (r.abs, (r.prog, r.ts))).collect()
}

async fn blocking<T: Send + 'static>(f: impl FnOnce() -> ApiResult<T> + Send + 'static) -> ApiResult<T> {
    tokio::task::spawn_blocking(f).await.unwrap_or_else(|_| Err(ApiError::new(StatusCode::INTERNAL_SERVER_ERROR, "internal")))
}

fn stem(rel: &str) -> String {
    let name = rel.rsplit('/').next().unwrap_or(rel);
    match name.rsplit_once('.') {
        Some((s, _)) if !s.is_empty() => s.to_string(),
        _ => name.to_string(),
    }
}

/// Absolute path as the handheld spells it (configured root + rel), which is
/// what its caches and history are keyed on.
pub fn handheld_abs(ctx: &Ctx, root: &str, rel: &str) -> String {
    let base = ctx.app.roots.raw(root).map(|p| p.to_string_lossy().trim_end_matches('/').to_string()).unwrap_or_default();
    if rel.is_empty() {
        base
    } else {
        format!("{base}/{rel}")
    }
}

/// Where browsers left films ('V') or books ('B'): file -> (a, b, when).
fn places(ctx: &Ctx, kind: char) -> HashMap<String, (f64, f64, i64)> {
    let dir = ctx.app.cfg.files_base.join(".pocketos");
    crate::places::read(&dir).into_iter().filter(|p| p.kind == kind).map(|p| (p.path, (p.a, p.b, p.when))).collect()
}

#[derive(Deserialize)]
pub struct PlaceReq {
    root: String,
    path: String,
    /// "video" (a = seconds, b = length) or "book" (a = chapter or page, b = permille).
    kind: String,
    a: f64,
    b: f64,
}

/// A browser says where it is in a film or a book. Not kept while the handheld is incognito.
pub async fn place(State(ctx): State<Ctx>, Json(r): Json<PlaceReq>) -> ApiResult<Json<Value>> {
    ctx.app.roots.resolve_existing(&r.root, &r.path)?;
    let kind = match r.kind.as_str() {
        "video" => 'V',
        "book" => 'B',
        _ => return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_command")),
    };
    if !(0.0..1e7).contains(&r.a) || !(0.0..1e7).contains(&r.b) {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_position"));
    }
    if crate::presence::ui(&ctx.app).incognito {
        return Ok(Json(json!({ "ok": true, "saved": false })));
    }
    let abs = handheld_abs(&ctx, &r.root, &r.path);
    let dir = ctx.app.cfg.files_base.join(".pocketos");
    blocking(move || {
        let p = crate::places::Place { kind, path: abs, a: r.a, b: r.b, when: crate::auth::unix_now() as i64 };
        crate::places::save(&dir, p).map_err(|_| ApiError::new(StatusCode::INSUFFICIENT_STORAGE, "not_saved"))
    })
    .await?;
    Ok(Json(json!({ "ok": true, "saved": true })))
}

pub async fn videos(State(ctx): State<Ctx>) -> ApiResult<Json<Value>> {
    let c = ctx.clone();
    blocking(move || {
        let root = c.app.roots.root("videos")?;
        let prog = progress(&c, &["video"]);
        let web = places(&c, 'V');
        let mut found = media::scan(&root, &VIDEO_EXT, 2, MAX_ITEMS);
        found.sort_by_key(|f| stem(&f.rel).to_lowercase());
        let items: Vec<Value> = found
            .iter()
            .map(|f| {
                let folder = f.rel.rsplit_once('/').map(|(d, _)| d.rsplit('/').next().unwrap_or(d)).unwrap_or("videos");
                let abs = handheld_abs(&c, "videos", &f.rel);
                let prefs = &c.app.cfg.prefs_dir;
                let (mut p, mut ts) = prog.get(&abs).copied().unwrap_or((-1, 0));
                let (mut at, mut from) = (media::read_video_pos(prefs, &abs), "handheld");
                if let Some((sec, len, when)) = web.get(&abs).filter(|w| w.2 > ts.max(media::video_pos_when(prefs, &abs))) {
                    let done = *len > 0.0 && *sec > len - 10.0;
                    at = (!done && *sec >= 5.0).then_some(*sec);
                    p = if done { 1000 } else if *len > 0.0 { (sec * 1000.0 / len) as i64 } else { p };
                    (ts, from) = (*when, "browser");
                }
                json!({ "title": stem(&f.rel), "path": f.rel, "folder": folder, "ext": ext_of(&f.rel),
                        "size": f.size, "mtime": f.mtime, "prog": p, "watched": ts, "from": from,
                        // the exact second, and a word that changes when the handheld's place does
                        "at": at, "place": format!("{}:{p}:{ts}", at.unwrap_or(-1.0)) })
            })
            .collect();
        Ok(Json(json!({ "root": "videos", "videos": items, "truncated": found.len() >= MAX_ITEMS })))
    })
    .await
}

#[derive(Deserialize)]
pub struct LocQ {
    pub root: String,
    pub path: String,
}

const POSTER: [&str; 6] = ["poster.jpg", "poster.png", "folder.jpg", "folder.png", "cover.jpg", "cover.png"];

/// video_thumb.c order: a poster next to the file, else the frame the handheld
/// saved where you stopped watching.
pub async fn video_thumb(State(ctx): State<Ctx>, Query(q): Query<LocQ>, headers: HeaderMap) -> ApiResult<Response> {
    let (_, p) = ctx.app.roots.resolve_existing(&q.root, &q.path)?;
    let (dir, st) = (p.parent().map(Path::to_path_buf), stem(&q.path));
    if let Some(dir) = dir {
        let mut names: Vec<String> = Vec::new();
        for suf in ["", "-poster", "-thumb"] {
            for e in ["jpg", "png"] {
                names.push(format!("{st}{suf}.{e}").to_ascii_lowercase());
            }
        }
        names.extend(POSTER.iter().map(|s| s.to_string()));
        let refs: Vec<&str> = names.iter().map(String::as_str).collect();
        if let Some(img) = folder_image(&dir, &refs) {
            if ctx.app.roots.locate(&img).is_some() {
                return serve(&img, &headers, "private, max-age=86400").await;
            }
        }
    }
    let abs = handheld_abs(&ctx, &q.root, &q.path);
    let prefs = ctx.app.cfg.prefs_dir.clone();
    match tokio::task::spawn_blocking(move || media::read_vth(&prefs, &abs)).await.ok().flatten() {
        Some(b) => Ok(image(b, "image/bmp")),
        None => Err(ApiError::new(StatusCode::NOT_FOUND, "no_thumb")),
    }
}

pub async fn books(State(ctx): State<Ctx>) -> ApiResult<Json<Value>> {
    let c = ctx.clone();
    blocking(move || {
        let root = c.app.roots.root("books")?;
        let prog = progress(&c, &["book", "comic"]);
        let web = places(&c, 'B');
        let mut found = media::scan(&root, &BOOK_EXT, 3, MAX_ITEMS);
        found.sort_by_key(|f| stem(&f.rel).to_lowercase());
        let prefs = &c.app.cfg.prefs_dir;
        let items: Vec<Value> = found
            .iter()
            .map(|f| {
                let abs = handheld_abs(&c, "books", &f.rel);
                let mut pos = media::read_book_pos(prefs, &abs);
                let (rp, mut ts) = prog.get(&abs).copied().unwrap_or((-1, 0));
                let mut from = "handheld";
                if let Some((ch, pm, when)) = web.get(&abs).filter(|w| w.2 > media::when(&media::book_pos_file(prefs, &abs))) {
                    pos = Some((*ch as i64, *pm as i64));
                    (ts, from) = (ts.max(*when), "browser");
                }
                json!({ "title": stem(&f.rel), "path": f.rel, "ext": ext_of(&f.rel), "size": f.size, "mtime": f.mtime,
                        "prog": pos.map_or(rp, |p| p.1), "chapter": pos.map(|p| p.0), "opened": ts, "from": from,
                        "place": pos.map(|p| format!("{}:{}", p.0, p.1)) })
            })
            .collect();
        Ok(Json(json!({ "root": "books", "books": items, "truncated": found.len() >= MAX_ITEMS })))
    })
    .await
}

/// The 2:3 cover the handheld's shelf cached (160 x 240).
pub async fn book_cover(State(ctx): State<Ctx>, Query(q): Query<LocQ>) -> ApiResult<Response> {
    let (_, p) = ctx.app.roots.resolve_existing(&q.root, &q.path)?;
    let abs = handheld_abs(&ctx, &q.root, &q.path);
    let prefs = ctx.app.cfg.prefs_dir.clone();
    let got = tokio::task::spawn_blocking(move || {
        let m = std::fs::metadata(&p).ok()?;
        let mt = m.modified().ok()?.duration_since(std::time::UNIX_EPOCH).ok()?.as_secs() as i64;
        media::read_book_cover(&prefs, &abs, m.len() as i64, mt)
    })
    .await
    .ok()
    .flatten();
    match got {
        Some(Cached::Bmp(b)) => Ok(image(b, "image/bmp")),
        _ => Err(ApiError::new(StatusCode::NOT_FOUND, "no_cover")),
    }
}

/// Recent activity (§13.5), newest first. Items whose file is inside a root
/// carry `root` + `path` so the page can open / stream them.
pub async fn recent(State(ctx): State<Ctx>) -> ApiResult<Json<Value>> {
    let c = ctx.clone();
    blocking(move || {
        let items: Vec<Value> = recents(&c)
            .into_iter()
            .map(|r| {
                let loc = if r.abs.is_empty() { None } else { c.app.roots.locate(Path::new(&r.abs)) };
                let mut v = serde_json::to_value(&r).unwrap_or(Value::Null);
                if let Some((root, rel)) = loc {
                    v["root"] = json!(root);
                    v["path"] = json!(rel);
                }
                v
            })
            .collect();
        Ok(Json(json!({ "items": items })))
    })
    .await
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn stems() {
        assert_eq!(stem("movies/Sintel.mkv"), "Sintel");
        assert_eq!(stem("a.b/c.d.mp4"), "c.d");
        assert_eq!(stem("noext"), "noext");
    }
}
