// SPDX-License-Identifier: AGPL-3.0-only
//! Music library for the companion, all from pocket-musicd (the handheld's own
//! library: no scanning here). Songs / albums / artists are grouped in the
//! browser from `LIBLIST`, exactly like the handheld's tabs; playlists and
//! likes are musicd's; album art is the handheld's cover cache.
//!
//! Everything that plays goes through musicd, also when the sound comes out of a
//! browser: `output` moves it there, `report` says what that browser really
//! does, `file` streams the song (player.rs).

use super::stream::{image, serve};
use super::{ApiError, ApiResult, Ctx};
use crate::media::{self, art_key, parse_playlists, valid_pl_name, Cached};
use crate::auth::Session;
use crate::music::{self, MAX_REQ as MAX_LINE};
use crate::player::{valid_id, Source};
use axum::extract::{Path as UrlPath, Query, State};
use axum::http::{HeaderMap, StatusCode};
use axum::response::Response;
use axum::{Extension, Json};
use serde::Deserialize;
use serde_json::{json, Value};
use std::path::{Path, PathBuf};

/// musicd keeps paths of up to 511 bytes.
const MAX_PATH_LINE: usize = 590;

async fn ask(ctx: &Ctx, line: &str) -> ApiResult<String> {
    if line.len() > MAX_LINE || line.contains('\n') {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "too_long"));
    }
    music::request(&ctx.app.cfg.music_sock, line).await.ok_or(ApiError::new(StatusCode::SERVICE_UNAVAILABLE, "musicd_unavailable"))
}

/// `OK ...` -> ok; `ERR released` (a game holds the audio) and other errors mapped.
fn ok_or_err(r: &str) -> ApiResult<Json<Value>> {
    let r = r.trim();
    if r == "OK" || r.starts_with("OK ") {
        return Ok(Json(json!({ "ok": true, "reply": r.strip_prefix("OK").unwrap_or("").trim() })));
    }
    let code = match r.strip_prefix("ERR").map(str::trim).unwrap_or("") {
        "released" => "audio_in_use",
        "video" => "plays_on_handheld",
        "name" => "bad_name",
        "exists" => "exists",
        "none" => "not_found",
        "full" => "playlist_full",
        "range" => "bad_position",
        "empty" => "nothing_to_add",
        "end" => "end_of_queue",
        "stale" => "stale_queue",
        _ => "musicd_error",
    };
    Err(ApiError::new(StatusCode::CONFLICT, code))
}

/// Something that changes what plays: do it, tell every page, answer with the new state.
pub async fn run(ctx: &Ctx, line: &str) -> ApiResult<Json<Value>> {
    let r = ask(ctx, line).await?;
    let now = ctx.app.player.ask(&ctx.app, "STATUS").await;
    let mut v = ok_or_err(&r)?;
    v.0["music"] = json!(now);
    Ok(v)
}

#[derive(Deserialize)]
pub struct OutReq {
    /// The page's own id (made by the page, one per tab).
    id: String,
    /// "browser" = play in this page, "handheld" = bring it back, "gone" = this page is being closed.
    to: String,
    /// The page's volume, 0..100.
    vol: Option<u8>,
}

fn page_id(id: &str) -> ApiResult<()> {
    if valid_id(id) {
        Ok(())
    } else {
        Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_id"))
    }
}

/// Where the sound comes out. The song goes on at the same place. `id` may be
/// another open page: the sound is sent there, under the name of its browser.
pub async fn output(State(ctx): State<Ctx>, Extension(s): Extension<Session>, Json(r): Json<OutReq>) -> ApiResult<Json<Value>> {
    page_id(&r.id)?;
    let mut owner = (s.id.clone(), s.label.clone());
    let line = match r.to.as_str() {
        "handheld" => "OUTPUT handheld".to_string(),
        "gone" => format!("OUTDROP {}", r.id),
        "browser" => {
            if let Some(p) = ctx.app.presence.page(&r.id).filter(|p| p.session != s.id) {
                let label = ctx.app.lock().sessions.list(std::time::Instant::now()).into_iter().find(|x| x.id == p.session).map(|x| x.label);
                owner = (p.session, label.ok_or(ApiError::new(StatusCode::NOT_FOUND, "page_gone"))?);
            }
            if let Some(v) = r.vol {
                ask(&ctx, &format!("OVOL {}", v.min(100))).await?;
            }
            format!("OUTPUT {} {}", r.id, owner.1.replace(|c: char| c.is_control(), " "))
        }
        _ => return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_command")),
    };
    let v = run(&ctx, &line).await?;
    if r.to == "browser" {
        ctx.app.player.set_owner(&r.id, &owner.0);
    }
    Ok(v)
}

#[derive(Deserialize)]
pub struct ReportReq {
    id: String,
    seq: i64,
    /// Seconds.
    pos: f64,
    len: f64,
    state: String,
}

/// What the browser that plays really does. `gone: true` = it is not the output
/// (any more): it stops. The state comes with both answers.
pub async fn report(State(ctx): State<Ctx>, Extension(s): Extension<Session>, Json(r): Json<ReportReq>) -> ApiResult<Json<Value>> {
    page_id(&r.id)?;
    if !["playing", "waiting", "paused", "ended", "blocked", "failed"].contains(&r.state.as_str()) || !(0..=i64::from(i32::MAX)).contains(&r.seq) {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_command"));
    }
    let ms = |v: f64| if v.is_finite() { (v * 1000.0).clamp(0.0, 1e9) as i64 } else { 0 };
    let line = format!("REPORT {} {} {} {} {}", r.id, r.seq, ms(r.pos), ms(r.len), r.state);
    let p = &ctx.app.player;
    match p.ask(&ctx.app, &line).await {
        Some(v) if v["available"] == false => Err(ApiError::new(StatusCode::SERVICE_UNAVAILABLE, "musicd_unavailable")),
        Some(v) => {
            p.set_owner(&r.id, &s.id);
            Ok(Json(json!({ "music": v })))
        }
        None => Ok(Json(json!({ "gone": true, "music": p.ask(&ctx.app, "STATUS").await }))),
    }
}

/// The song a playing browser was told to stream (`file` / `next_file` in the
/// state), with Range. The name outlives likes, scans and queue edits.
pub async fn file(State(ctx): State<Ctx>, UrlPath(token): UrlPath<String>, headers: HeaderMap) -> ApiResult<Response> {
    let gone = || ApiError::new(StatusCode::NOT_FOUND, "not_found");
    let p = ctx.app.player.file(&token).ok_or_else(gone)?;
    let (root, rel) = ctx.app.roots.locate(&p).ok_or_else(gone)?;
    serve(&ctx.app.roots.resolve_existing(&root, &rel)?.1, &headers, "private, max-age=86400").await
}

async fn status(ctx: &Ctx) -> ApiResult<music::Status> {
    Ok(music::parse_status(&ask(ctx, "STATUS").await?))
}

/// `{gen, tracks}`: the whole library (LIBLIST), whichever queue is active.
pub async fn library(State(ctx): State<Ctx>) -> ApiResult<Json<Value>> {
    let st = status(&ctx).await?;
    let body = ask(&ctx, "LIBLIST").await?;
    Ok(Json(json!({ "gen": st.gen, "tracks": music::parse_list(&body) })))
}

pub async fn playlists(State(ctx): State<Ctx>) -> ApiResult<Json<Value>> {
    let st = status(&ctx).await?;
    let body = ask(&ctx, "PLAYLISTS").await?;
    Ok(Json(json!({ "gen": st.gen, "playlists": parse_playlists(&body) })))
}

/// Library indices -> `i:a,b,c` (musicd's playlist source), bounded by the line limit.
fn idx_src(idx: &[i64], room: usize) -> ApiResult<String> {
    let mut s = String::from("i:");
    for (k, i) in idx.iter().enumerate() {
        if *i < 0 || *i > 100_000 {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_index"));
        }
        let part = if k == 0 { i.to_string() } else { format!(",{i}") };
        if s.len() + part.len() > room {
            return Err(ApiError::new(StatusCode::PAYLOAD_TOO_LARGE, "too_many_songs"));
        }
        s.push_str(&part);
    }
    if idx.is_empty() {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "nothing_to_add"));
    }
    Ok(s)
}

#[derive(Deserialize)]
pub struct Loc {
    root: String,
    #[serde(default)]
    path: String,
}

#[derive(Deserialize)]
pub struct PlReq {
    op: String,
    name: String,
    #[serde(default)]
    new_name: String,
    /// Songs to add (library indices).
    #[serde(default)]
    songs: Vec<i64>,
    /// Add the current song.
    #[serde(default)]
    current: bool,
    /// Add a file, or the songs directly inside a folder (sandboxed).
    file: Option<Loc>,
    #[serde(default)]
    pos: i64,
    from: Option<usize>,
    #[serde(default)]
    to: i64,
    #[serde(default)]
    order: Vec<usize>,
}

/// Playlist edits: `new add rm move reorder dedupe rename delete` -> PLNEW /
/// PLADD / PLRM / PLMOVE / PLREN / PLDEL. Never touches song files.
pub async fn playlist_edit(State(ctx): State<Ctx>, Json(r): Json<PlReq>) -> ApiResult<Json<Value>> {
    if !valid_pl_name(&r.name) {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_name"));
    }
    if r.op == "reorder" {
        if !r.order.is_empty() {
            let n = r.order.len();
            let mut seen = vec![false; n];
            for &idx in &r.order {
                if idx >= n || seen[idx] {
                    return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_position"));
                }
                seen[idx] = true;
            }
            let mut cur: Vec<usize> = (0..n).collect();
            for (dest, &orig) in r.order.iter().enumerate() {
                if let Some(src) = cur.iter().position(|&x| x == orig) {
                    if src != dest {
                        let _ = ok_or_err(&ask(&ctx, &format!("PLMOVE {}\t{}\t{}", r.name, src, dest)).await?)?;
                        let v = cur.remove(src);
                        cur.insert(dest, v);
                    }
                }
            }
            return Ok(Json(json!({ "ok": true })));
        }
        let from = match r.from {
            Some(f) => f as i64,
            None => r.pos,
        };
        if from < 0 || r.to < 0 {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_position"));
        }
        return ok_or_err(&ask(&ctx, &format!("PLMOVE {}\t{}\t{}", r.name, from, r.to)).await?);
    }
    if r.op == "dedupe" {
        let body = ask(&ctx, "PLAYLISTS").await?;
        let pls = parse_playlists(&body);
        let pl = pls.into_iter().find(|p| p.name == r.name).ok_or(ApiError::new(StatusCode::CONFLICT, "not_found"))?;
        let mut seen_idx = std::collections::HashSet::new();
        let mut seen_missing = std::collections::HashSet::new();
        let mut dups = Vec::new();
        for (pos, &idx) in pl.items.iter().enumerate() {
            if idx >= 0 {
                if !seen_idx.insert(idx) {
                    dups.push(pos);
                }
            } else if let Some(m) = pl.missing.iter().find(|m| m.pos == pos as i64) {
                if !seen_missing.insert(m.label.clone()) {
                    dups.push(pos);
                }
            }
        }
        let removed = dups.len();
        for pos in dups.into_iter().rev() {
            let _ = ok_or_err(&ask(&ctx, &format!("PLRM {}\t{}", r.name, pos)).await?)?;
        }
        return Ok(Json(json!({ "ok": true, "removed": removed })));
    }
    let src = || -> ApiResult<Option<String>> {
        if r.current {
            return Ok(Some("c".into()));
        }
        if let Some(l) = &r.file {
            let (_, p) = ctx.app.roots.resolve_existing(&l.root, &l.path)?;
            let s = p.to_string_lossy().into_owned();
            if s.contains(['\t', '\n']) {
                return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_path"));
            }
            return Ok(Some(format!("p:{s}")));
        }
        if r.songs.is_empty() {
            return Ok(None);
        }
        idx_src(&r.songs, MAX_LINE - 8 - r.name.len()).map(Some)
    };
    let line = match r.op.as_str() {
        "new" => match src()? {
            Some(s) => format!("PLNEW {}\t{s}", r.name),
            None => format!("PLNEW {}", r.name),
        },
        "add" => format!("PLADD {}\t{}", r.name, src()?.ok_or(ApiError::new(StatusCode::BAD_REQUEST, "nothing_to_add"))?),
        "rm" if r.pos >= 0 => format!("PLRM {}\t{}", r.name, r.pos),
        "move" if r.pos >= 0 && r.to >= 0 => format!("PLMOVE {}\t{}\t{}", r.name, r.pos, r.to),
        "rename" if valid_pl_name(&r.new_name) => format!("PLREN {}\t{}", r.name, r.new_name),
        "delete" => format!("PLDEL {}", r.name),
        _ => return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_command")),
    };
    ok_or_err(&ask(&ctx, &line).await?)
}

#[derive(Deserialize)]
pub struct PlayReq {
    /// One library song: the list is that song, then random ones.
    lib: Option<i64>,
    /// A list of library songs (album / artist / playlist / liked) and where to start.
    queue: Option<Vec<i64>>,
    #[serde(default)]
    start: usize,
    /// A song or video in a folder: the folder's songs and videos become the queue
    /// (PLAYDIR, exactly like the handheld's Files) ...
    file: Option<Loc>,
    /// ... in the order the page shows: "name", "newest", "size". Default: the handheld's.
    sort: Option<String>,
    /// Only the folder's videos (opened from Videos).
    #[serde(default)]
    videos: bool,
    /// Play it in this page (its id), also when the sound is somewhere else now.
    to: Option<String>,
    vol: Option<u8>,
    /// Start at this place (ms).
    at: Option<i64>,
    source: Option<Source>,
}

#[derive(Deserialize)]
pub struct QueueReq {
    /// "jump" (`uid`, `from`), "next" / "add" (`songs`), "move" (`from`, `to`), "rm" (`from`), "clear"
    op: String,
    #[serde(default)]
    songs: Vec<i64>,
    #[serde(default)]
    from: i64,
    #[serde(default)]
    to: i64,
    #[serde(default)]
    uid: i64,
    /// The `qrev` of the list the person looked at: 409 `stale_queue` when it is another one by now.
    rev: Option<i64>,
}

/// The list that plays: jump in it, edit it, wherever it plays.
pub async fn queue(State(ctx): State<Ctx>, Json(r): Json<QueueReq>) -> ApiResult<Json<Value>> {
    let ok = |v: i64| (0..=100_000).contains(&v);
    let rev = r.rev.map_or(String::new(), |v| format!(" {v}"));
    let line = match r.op.as_str() {
        "next" | "add" if !r.songs.is_empty() && r.songs.len() <= 500 && r.songs.iter().all(|i| ok(*i)) => {
            let next = r.op == "next";
            let mut order = r.songs.clone();
            if next {
                order.reverse(); // each goes right behind the current song: the first one last
            }
            for (n, i) in order.iter().enumerate() {
                let at = if next { -1 } else { -2 };
                if ok_or_err(&ask(&ctx, &format!("QADD {at} {i}")).await?).is_err() {
                    ctx.app.player.ask(&ctx.app, "STATUS").await;
                    return Err(ApiError::new(StatusCode::CONFLICT, if n == 0 { "not_added" } else { "queue_full" }));
                }
            }
            return Ok(Json(json!({ "ok": true, "added": order.len(), "music": ctx.app.player.ask(&ctx.app, "STATUS").await })));
        }
        "move" if ok(r.from) && ok(r.to) => format!("QMOVE {} {}{rev}", r.from, r.to),
        "jump" if ok(r.from) && r.uid >= 0 => format!("JUMP {} {} {}", r.uid, r.from, r.rev.unwrap_or(-1)),
        "rm" if ok(r.from) => format!("QRM {}{rev}", r.from),
        "clear" => "QCLEAR".to_string(),
        _ => return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_command")),
    };
    run(&ctx, &line).await
}

#[derive(Deserialize)]
pub struct WhereQ {
    idx: i64,
    gen: Option<i64>,
}

/// Where a library song is on the card (download, show in files).
pub async fn whereis(State(ctx): State<Ctx>, Query(q): Query<WhereQ>) -> ApiResult<Json<Value>> {
    let p = song_path(&ctx, 'l', q.idx, q.gen).await?;
    let (root, path) = ctx.app.roots.locate(&p).ok_or(ApiError::new(StatusCode::NOT_FOUND, "not_found"))?;
    Ok(Json(json!({ "root": root, "path": path })))
}

/// Play, wherever the sound comes out.
pub async fn play(State(ctx): State<Ctx>, Extension(s): Extension<Session>, Json(r): Json<PlayReq>) -> ApiResult<Json<Value>> {
    if let Some(id) = &r.to {
        page_id(id)?;
    }
    if r.source.as_ref().map_or(false, |s| s.kind.len() > 20 || s.name.len() > 600 || s.page.len() > 4000) {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "too_long"));
    }
    let mut moved = false;
    let line = if let Some(i) = r.lib {
        if !(0..=100_000).contains(&i) {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_index"));
        }
        format!("WEBAUTO QUEUE 0 {i}") // that song, then random ones
    } else if let Some(q) = r.queue {
        let songs: Vec<i64> = q.into_iter().filter(|i| *i >= 0).collect();
        if songs.is_empty() || r.start >= songs.len() {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "nothing_to_play"));
        }
        // Keep a window around the start song if the whole list does not fit one line.
        let (mut lo, mut hi) = (r.start, r.start + 1);
        let width = |i: usize| songs[i].to_string().len() + 1;
        let mut room = MAX_LINE - 24 - width(r.start);
        loop {
            let before = if lo > 0 { width(lo - 1) } else { 0 };
            let after = if hi < songs.len() { width(hi) } else { 0 };
            if before + after == 0 || before + after > room {
                break;
            }
            room -= before + after;
            lo -= usize::from(before > 0);
            hi += usize::from(after > 0);
        }
        let list: Vec<String> = songs[lo..hi].iter().map(|i| i.to_string()).collect();
        format!("WEBAUTO QUEUE {} {}", r.start - lo, list.join(","))
    } else if let Some(l) = r.file {
        let (_, p) = ctx.app.roots.resolve_existing(&l.root, &l.path)?;
        let film = super::shelf::VIDEO_EXT.contains(&media::ext_of(&l.path).as_str());
        if !p.is_file() || !(film || super::info::is_audio(&p)) {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "not_media"));
        }
        // As the handheld spells it: its caches and history go by that name.
        let abs = super::shelf::handheld_abs(&ctx, &l.root, &l.path);
        let (dir, name) = abs.rsplit_once('/').unwrap_or(("", &abs));
        if abs.contains(['\t', '\n']) {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_path"));
        }
        // The same file from the same folder again: show the player, don't start over (media_mixed.c).
        let st = status(&ctx).await?;
        if !st.title.is_empty() && !st.custom && st.folder_queue {
            let cur = ask(&ctx, &format!("PATH {} c 0", st.gen)).await?;
            if cur.trim().strip_prefix("OK ").map_or(false, |c| c == abs) {
                here(&ctx, &s, &r.to, r.vol, &mut moved).await?;
                if moved {
                    ask(&ctx, "PLAY").await?;
                }
                return Ok(Json(json!({ "ok": true, "same": true, "music": ctx.app.player.ask(&ctx.app, "STATUS").await })));
            }
        }
        let (order, hidden) = super::files::settings(&ctx);
        let sort = match r.sort.as_deref() {
            Some("name") => 0,
            Some("newest") => 1,
            Some("size") => 2,
            _ => order,
        };
        let line = format!("WEB PLAYDIR {dir}\t{name}\t{sort}\t{}\t{}", u8::from(hidden), if r.videos { 2 } else { 1 });
        if line.len() > MAX_PATH_LINE {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "path_too_long"));
        }
        line
    } else {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "nothing_to_play"));
    };
    here(&ctx, &s, &r.to, r.vol, &mut moved).await?;
    let said = ask(&ctx, &line).await?;
    if said.starts_with("OK") {
        if let Some(at) = r.at.filter(|a| (1..=86_400_000).contains(a)) {
            ask(&ctx, &format!("SEEKMS {at}")).await?;
        }
        ctx.app.player.set_source(status(&ctx).await?.lid, r.source);
    }
    let now = ctx.app.player.ask(&ctx.app, "STATUS").await;
    let mut v = ok_or_err(&said)?;
    v.0["music"] = json!(now);
    Ok(v)
}

/// The sound comes out of the page `to` from now on. What played is paused first:
/// something else follows at once, so it must not be heard again here.
async fn here(ctx: &Ctx, s: &Session, to: &Option<String>, vol: Option<u8>, moved: &mut bool) -> ApiResult<()> {
    let Some(id) = to else { return Ok(()) };
    if status(ctx).await?.out_id == *id {
        return Ok(());
    }
    ask(ctx, "PAUSE").await?;
    if let Some(v) = vol {
        ask(ctx, &format!("OVOL {}", v.min(100))).await?;
    }
    let _ = ok_or_err(&ask(ctx, &format!("OUTPUT {id} {}", s.label.replace(|c: char| c.is_control(), " "))).await?)?;
    ctx.app.player.set_owner(id, &s.id);
    *moved = true;
    Ok(())
}

#[derive(Deserialize)]
pub struct LikeReq {
    /// Library index, or -1 for the current song.
    idx: i64,
    on: bool,
}

pub async fn like(State(ctx): State<Ctx>, Json(r): Json<LikeReq>) -> ApiResult<Json<Value>> {
    if !(-1..=100_000).contains(&r.idx) {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_index"));
    }
    run(&ctx, &format!("LIKE {} {}", r.idx, r.on as u8)).await
}

/// File of library row `idx` (musicd `PATH <gen> l <idx>`), only if it lies
/// inside a companion root (never an arbitrary path from the daemon).
async fn song_path(ctx: &Ctx, kind: char, idx: i64, gen: Option<i64>) -> ApiResult<PathBuf> {
    let gen = match gen {
        Some(g) => g,
        None => status(ctx).await?.gen,
    };
    let r = ask(ctx, &format!("PATH {gen} {kind} {idx}")).await?;
    let p = r.trim().strip_prefix("OK ").ok_or(ApiError::new(StatusCode::NOT_FOUND, "stale_library"))?;
    let (root, rel) = ctx.app.roots.locate(Path::new(p)).ok_or(ApiError::new(StatusCode::FORBIDDEN, "outside_root"))?;
    Ok(ctx.app.roots.resolve_existing(&root, &rel)?.1)
}

#[derive(Deserialize)]
pub struct ArtQ {
    #[serde(default)]
    albumartist: String,
    #[serde(default)]
    album: String,
    #[serde(default)]
    artist: String,
    #[serde(default)]
    title: String,
    #[serde(default)]
    small: u8,
    /// Library row for the folder-image fallback (cover.jpg next to the song).
    idx: Option<i64>,
    gen: Option<i64>,
    /// Instead: a row of the list that plays (a video there has its own picture).
    row: Option<i64>,
}

const FOLDER_ART: [&str; 8] = ["cover.jpg", "cover.png", "folder.jpg", "folder.png", "front.jpg", "front.png", "album.jpg", "albumart.jpg"];

/// A cover image file in `dir` (case-insensitive), at most 8 MiB.
pub fn folder_image(dir: &Path, names: &[&str]) -> Option<PathBuf> {
    let rd = std::fs::read_dir(dir).ok()?;
    let mut best: Option<(usize, PathBuf)> = None;
    for de in rd.flatten().take(4000) {
        let n = de.file_name().to_string_lossy().to_ascii_lowercase();
        if let Some(rank) = names.iter().position(|c| *c == n) {
            if best.as_ref().map_or(true, |(r, _)| rank < *r) && de.metadata().map_or(false, |m| m.is_file() && m.len() <= 8 << 20) {
                best = Some((rank, de.path()));
            }
        }
    }
    best.map(|(_, p)| p)
}

/// The sizes the handheld keeps (media_artwork.h), best first; up to 1.0.1 the large one had 320.
const ART_BIG: [usize; 3] = [424, 208, 320];
const ART_SMALL: [usize; 4] = [48, 208, 424, 320];

/// Album art: the handheld's cover cache, else (an album it has not shown yet) the picture inside the song,
/// else a cover image in its folder, else 404 (the page draws a placeholder).
pub async fn art(State(ctx): State<Ctx>, Query(q): Query<ArtQ>, headers: HeaderMap) -> ApiResult<Response> {
    let key = art_key(&q.albumartist, &q.album, &q.artist, &q.title);
    let prefs = ctx.app.cfg.prefs_dir.clone();
    let sizes: &[usize] = if q.small == 1 { &ART_SMALL } else { &ART_BIG };
    let cached = tokio::task::spawn_blocking(move || sizes.iter().find_map(|&s| media::read_art(&prefs, key, s)))
        .await
        .ok()
        .flatten();
    if let Some(Cached::Bmp(b)) = cached {
        return Ok(image(b, "image/bmp"));
    }
    if let Some((kind, idx)) = q.row.map(|i| ('q', i)).or(q.idx.map(|i| ('l', i))) {
        if let Ok(p) = song_path(&ctx, kind, idx, q.gen).await {
            if let (true, Some((root, path))) = (super::shelf::is_video(&p), ctx.app.roots.locate(&p)) {
                return super::shelf::video_thumb(State(ctx), Query(super::shelf::LocQ { root, path }), headers).await;
            }
            let song = p.clone();
            if let Some((b, kind)) = tokio::task::spawn_blocking(move || crate::songpic::read(&song)).await.ok().flatten() {
                return Ok(image(b, kind));
            }
            if let Some(img) = p.parent().and_then(|d| folder_image(d, &FOLDER_ART)) {
                if ctx.app.roots.locate(&img).is_some() {
                    return serve(&img, &headers, "private, max-age=86400").await;
                }
            }
        }
    }
    Err(ApiError::new(StatusCode::NOT_FOUND, "no_art"))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn idx_sources() {
        assert_eq!(idx_src(&[1, 22, 3], 100).ok().as_deref(), Some("i:1,22,3"));
        assert!(idx_src(&[-1], 100).is_err());
        assert!(idx_src(&[], 100).is_err());
        assert!(idx_src(&(0..1000).collect::<Vec<_>>(), 100).is_err());
    }

    #[test]
    fn replies() {
        assert!(ok_or_err("OK\n").is_ok());
        assert!(ok_or_err("OK 3 12\n").is_ok());
        assert!(ok_or_err("ERR exists\n").is_err());
        assert!(ok_or_err("OKAY").is_err());
    }
}
