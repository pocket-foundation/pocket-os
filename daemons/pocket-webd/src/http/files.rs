// SPDX-License-Identifier: AGPL-3.0-only
//! File explorer API: roots, listing, mkdir, rename, delete, download.

use super::{ApiError, ApiResult, Ctx};
use crate::sandbox::{rel_of, valid_name, PART_SUFFIX};
use axum::body::Body;
use axum::extract::{Query, State};
use axum::http::{header, HeaderValue, StatusCode};
use axum::response::{IntoResponse, Response};
use axum::Json;
use serde::{Deserialize, Serialize};
use serde_json::json;
use std::path::Path;
use std::time::UNIX_EPOCH;

const MAX_ENTRIES: usize = 10_000;

/// What the filesystem that holds a path says about itself.
#[derive(Clone, Copy, Debug)]
pub struct Space {
    /// Bytes free for unprivileged writers.
    pub free: u64,
    pub total: u64,
    /// Mounted read only (the mount itself, not the permissions of a folder).
    pub read_only: bool,
}

impl Space {
    /// `room` = what uploads may still take: free without the reserve.
    fn json(&self, reserve: u64) -> serde_json::Value {
        json!({ "free": self.free, "total": self.total, "room": self.free.saturating_sub(reserve) })
    }
}

/// Refuses what surely can't be written: a read only card, or more bytes than fit beside the reserve.
/// A card that does not tell its size is not refused; a full one then ends the write itself.
pub fn check_space(dir: &Path, need: u64, reserve: u64) -> ApiResult<()> {
    match statvfs(dir) {
        Some(s) if s.read_only => Err(ApiError::new(StatusCode::FORBIDDEN, "read_only")),
        Some(s) if s.free < need.saturating_add(reserve) => Err(ApiError::new(StatusCode::INSUFFICIENT_STORAGE, "no_space")),
        _ => Ok(()),
    }
}

/// `None` when the filesystem does not say (an error, or a size of 0).
pub fn statvfs(p: &Path) -> Option<Space> {
    use std::os::unix::ffi::OsStrExt;
    let c = std::ffi::CString::new(p.as_os_str().as_bytes()).ok()?;
    // SAFETY: zeroed statvfs is a valid out-parameter; c is NUL-terminated.
    unsafe {
        let mut s: libc::statvfs = std::mem::zeroed();
        if libc::statvfs(c.as_ptr(), &mut s) != 0 {
            return None;
        }
        if s.f_blocks == 0 {
            return None;
        }
        let f = s.f_frsize as u64;
        Some(Space { free: s.f_bavail as u64 * f, total: s.f_blocks as u64 * f, read_only: s.f_flag & libc::ST_RDONLY != 0 })
    }
}

fn io_err(e: std::io::Error) -> ApiError {
    if e.raw_os_error() == Some(libc::EROFS) {
        return ApiError::new(StatusCode::FORBIDDEN, "read_only");
    }
    match e.kind() {
        std::io::ErrorKind::AlreadyExists => ApiError::new(StatusCode::CONFLICT, "exists"),
        std::io::ErrorKind::NotFound => ApiError::new(StatusCode::NOT_FOUND, "not_found"),
        std::io::ErrorKind::PermissionDenied => ApiError::new(StatusCode::FORBIDDEN, "read_only"),
        _ => {
            eprintln!("pocket-webd: io error: {e}");
            ApiError::new(StatusCode::INTERNAL_SERVER_ERROR, "io_error")
        }
    }
}

async fn blocking<T: Send + 'static>(f: impl FnOnce() -> ApiResult<T> + Send + 'static) -> ApiResult<T> {
    tokio::task::spawn_blocking(f).await.unwrap_or_else(|_| Err(ApiError::new(StatusCode::INTERNAL_SERVER_ERROR, "internal")))
}

pub async fn roots(State(ctx): State<Ctx>) -> Json<serde_json::Value> {
    let v: Vec<_> = ctx
        .app
        .roots
        .ids()
        .map(|(id, _)| match ctx.app.roots.root(id) {
            Ok(p) => {
                let s = statvfs(&p);
                let mut v = s.map_or_else(|| json!({ "free": 0, "total": 0 }), |s| s.json(ctx.app.cfg.free_reserve));
                v["id"] = json!(id);
                v["available"] = json!(true);
                v["read_only"] = json!(s.map_or(false, |s| s.read_only));
                v
            }
            Err(_) => json!({ "id": id, "available": false, "free": 0, "total": 0 }),
        })
        .collect();
    Json(json!({ "roots": v }))
}

#[derive(Deserialize)]
pub struct Loc {
    root: String,
    #[serde(default)]
    path: String,
}

#[derive(Serialize)]
struct EntryView {
    name: String,
    dir: bool,
    size: u64,
    mtime: u64,
    link: bool,
}

pub async fn list(State(ctx): State<Ctx>, Query(q): Query<Loc>) -> ApiResult<Json<serde_json::Value>> {
    let app = ctx.app.clone();
    let order = settings(&ctx).0;
    blocking(move || {
        let (root, dir) = app.roots.resolve_existing(&q.root, &q.path)?;
        if !dir.is_dir() {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "not_a_directory"));
        }
        let mut entries = Vec::new();
        let mut truncated = false;
        let mut skipped = 0usize;
        for de in std::fs::read_dir(&dir).map_err(io_err)? {
            let Ok(de) = de else { continue };
            let Ok(name) = de.file_name().into_string() else {
                skipped += 1; // non-UTF-8 names cannot round-trip through JSON paths
                continue;
            };
            if name.ends_with(PART_SUFFIX) || name.starts_with('.') {
                continue; // in-flight uploads; hidden names are never served (sandbox)
            }
            if entries.len() >= MAX_ENTRIES {
                truncated = true;
                break;
            }
            let Ok(lm) = de.path().symlink_metadata() else { continue };
            let link = lm.file_type().is_symlink();
            // For links show the target's type/size (access is still sandboxed on use).
            let m = if link { std::fs::metadata(de.path()).unwrap_or(lm) } else { lm };
            let mtime = m.modified().ok().and_then(|t| t.duration_since(UNIX_EPOCH).ok()).map_or(0, |d| d.as_secs());
            entries.push(EntryView { name, dir: m.is_dir(), size: if m.is_dir() { 0 } else { m.len() }, mtime, link });
        }
        entries.sort_by(|a, b| b.dir.cmp(&a.dir).then_with(|| name_cmp(&a.name, &b.name)));
        let space = statvfs(&dir);
        let read_only = space.map_or(false, |s| s.read_only);
        let writable = !read_only && !std::fs::metadata(&dir).map(|m| m.permissions().readonly()).unwrap_or(true);
        Ok(Json(json!({
            "root": q.root, "path": rel_of(&root, &dir), "entries": entries,
            "sort": (["name", "newest", "size"][order as usize]), "truncated": truncated, "skipped": skipped, "writable": writable,
            "read_only": read_only, "space": space.map(|s| s.json(app.cfg.free_reserve)),
        })))
    })
    .await
}

#[derive(Deserialize)]
pub struct NewReq {
    root: String,
    #[serde(default)]
    path: String,
    name: String,
}

pub async fn mkdir(State(ctx): State<Ctx>, Json(r): Json<NewReq>) -> ApiResult<Json<serde_json::Value>> {
    let app = ctx.app.clone();
    let r = blocking(move || {
        let e = app.roots.resolve_new(&r.root, &r.path, &r.name)?;
        std::fs::create_dir(e.path()).map_err(io_err)?;
        eprintln!("pocket-webd: mkdir {}:{}", r.root, rel_of(&e.root, &e.path()));
        Ok(Json(json!({ "ok": true })))
    })
    .await;
    ctx.app.presence.files_changed();
    r
}

pub async fn rename(State(ctx): State<Ctx>, Json(r): Json<NewReq>) -> ApiResult<Json<serde_json::Value>> {
    let app = ctx.app.clone();
    let r = blocking(move || {
        let e = app.roots.resolve_entry(&r.root, &r.path)?;
        if !valid_name(&r.name) {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_name"));
        }
        let dest = e.parent.join(&r.name);
        // Case-only renames on exFAT resolve to the same file; anything else must not clobber.
        let same = r.name.to_lowercase() == e.name.to_lowercase();
        if !same && dest.symlink_metadata().is_ok() {
            return Err(ApiError::new(StatusCode::CONFLICT, "exists"));
        }
        std::fs::rename(e.path(), &dest).map_err(io_err)?;
        eprintln!("pocket-webd: rename {}:{} -> {}", r.root, rel_of(&e.root, &e.path()), r.name);
        Ok(Json(json!({ "ok": true })))
    })
    .await;
    ctx.app.presence.files_changed();
    r
}

#[derive(Deserialize)]
pub struct DelReq {
    root: String,
    paths: Vec<String>,
}

/// Several at once; one that can't be deleted does not stop the others, one that is gone already
/// is fine. `{ok, deleted, error}`: `error` = the reason of the last that stayed, else null.
pub async fn delete(State(ctx): State<Ctx>, Json(r): Json<DelReq>) -> ApiResult<Json<serde_json::Value>> {
    let app = ctx.app.clone();
    let r = blocking(move || {
        let (mut deleted, mut error) = (0usize, None);
        for rel in &r.paths {
            let one = || -> ApiResult<()> {
                let e = app.roots.resolve_entry(&r.root, rel)?;
                let p = e.path();
                let m = p.symlink_metadata().map_err(io_err)?;
                // remove_dir_all never follows symlinks inside the tree.
                if m.is_dir() {
                    std::fs::remove_dir_all(&p).map_err(io_err)?;
                } else {
                    std::fs::remove_file(&p).map_err(io_err)?;
                }
                eprintln!("pocket-webd: delete {}:{}", r.root, rel_of(&e.root, &p));
                Ok(())
            };
            match one() {
                Ok(()) => deleted += 1,
                // Gone already; not a folder that lost something inside meanwhile and still stands.
                Err(e) if e.code() == "not_found" && app.roots.resolve_entry(&r.root, rel).is_err() => deleted += 1,
                Err(e) => error = Some(e.code()),
            }
        }
        Ok(Json(json!({ "ok": true, "deleted": deleted, "error": error })))
    })
    .await;
    ctx.app.presence.files_changed();
    r
}

#[derive(Deserialize)]
pub struct TransferReq {
    root: String,
    paths: Vec<String>,
    dest_root: String,
    #[serde(default)]
    dest_dir: String,
}

fn resolve_transfer_pairs(
    app: &crate::state::App,
    r: &TransferReq,
) -> ApiResult<Vec<crate::jobs::Item>> {
    let (_, dest_dir) = app.roots.resolve_existing(&r.dest_root, &r.dest_dir)?;
    if !dest_dir.is_dir() {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "not_a_directory"));
    }
    let mut seen = std::collections::HashSet::new();
    let mut pairs = Vec::with_capacity(r.paths.len());
    for rel in &r.paths {
        let src = app.roots.resolve_entry(&r.root, rel)?;
        let dst = app.roots.resolve_new(&r.dest_root, &r.dest_dir, &src.name)?;
        if src.parent == dst.parent {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_request"));
        }
        let src_path = src.path();
        let dst_path = dst.path();
        let src_meta = src_path.symlink_metadata().map_err(io_err)?;
        let is_dir = src_meta.is_dir();
        if is_dir && dst.parent.starts_with(&src_path) {
            return Err(ApiError::new(StatusCode::BAD_REQUEST, "bad_request"));
        }
        if dst_path.symlink_metadata().is_ok() || !seen.insert(dst.name.to_lowercase()) {
            return Err(ApiError::new(StatusCode::CONFLICT, "exists"));
        }
        pairs.push(crate::jobs::Item { src: src_path, dst: dst_path });
    }
    Ok(pairs)
}

/// `{ok, moved, job}`: `job` = the id in /api/uploads of what still runs, null = all done.
async fn transfer(ctx: Ctx, r: TransferReq, moving: bool) -> ApiResult<Json<serde_json::Value>> {
    let app = ctx.app.clone();
    let (root, dir) = (r.dest_root.clone(), r.dest_dir.clone());
    let r = blocking(move || {
        let (mut slow, mut done) = (Vec::new(), 0usize);
        for it in resolve_transfer_pairs(&app, &r)? {
            if moving {
                match std::fs::rename(&it.src, &it.dst) {
                    Ok(()) => {
                        done += 1;
                        continue;
                    }
                    Err(e) if e.raw_os_error() == Some(libc::EXDEV) => {}
                    Err(e) => return Err(io_err(e)),
                }
            }
            slow.push(it);
        }
        let total: u64 = slow.iter().map(|i| crate::jobs::size_of(&i.src)).sum();
        if let Some(it) = slow.first() {
            if let Some(dir) = it.dst.parent() {
                check_space(dir, total, app.cfg.free_reserve)?;
            }
        }
        Ok((slow, total, done))
    })
    .await;
    if moving {
        ctx.app.presence.files_changed(); // also when it stopped half way
    }
    let (slow, total, done) = r?;
    let mut job = None;
    if let Some(first) = slow.first() {
        let name = if slow.len() > 1 { format!("{} items", slow.len()) } else { first.dst.file_name().unwrap_or_default().to_string_lossy().into_owned() };
        let u = ctx.app.uploads.job(&name, &root, &dir, total, if moving { "move" } else { "copy" });
        job = Some(u.id);
        crate::jobs::start(&ctx.app, slow, moving, u);
        ctx.app.presence.poke();
    }
    Ok(Json(json!({ "ok": true, "moved": done, "job": job })))
}

pub async fn move_files(State(ctx): State<Ctx>, Json(r): Json<TransferReq>) -> ApiResult<Json<serde_json::Value>> {
    transfer(ctx, r, true).await
}

pub async fn copy_files(State(ctx): State<Ctx>, Json(r): Json<TransferReq>) -> ApiResult<Json<serde_json::Value>> {
    transfer(ctx, r, false).await
}

/// The handheld's Files settings: (order 0 name | 1 newest | 2 largest, show hidden).
pub fn settings(ctx: &Ctx) -> (u8, bool) {
    let t = std::fs::read_to_string(ctx.app.cfg.prefs_dir.join("settings.conf")).unwrap_or_default();
    let get = |k: &str| t.lines().find_map(|l| l.strip_prefix(k)?.trim().parse::<u8>().ok()).unwrap_or(0);
    (get("sort_order=").min(2), get("show_hidden=") == 1)
}

/// folder_scan.c folder_name_cmp: no case, numbers by value ("2" before "10").
pub fn name_cmp(a: &str, b: &str) -> std::cmp::Ordering {
    let (x, y) = (a.as_bytes(), b.as_bytes());
    let (mut i, mut j) = (0, 0);
    let run = |s: &[u8], k: usize| {
        let zeros = s[k..].iter().take_while(|c| **c == b'0').count();
        let digits = s[k + zeros..].iter().take_while(|c| c.is_ascii_digit()).count();
        (k + zeros, k + zeros + digits)
    };
    while i < x.len() && j < y.len() {
        let o = if x[i].is_ascii_digit() && y[j].is_ascii_digit() {
            let ((af, ae), (bf, be)) = (run(x, i), run(y, j));
            (i, j) = (ae, be);
            (ae - af).cmp(&(be - bf)).then_with(|| x[af..ae].cmp(&y[bf..be]))
        } else {
            (i, j) = (i + 1, j + 1);
            x[i - 1].to_ascii_lowercase().cmp(&y[j - 1].to_ascii_lowercase())
        };
        if o != std::cmp::Ordering::Equal {
            return o;
        }
    }
    (x.len() - i).cmp(&(y.len() - j))
}

#[derive(Deserialize)]
pub struct DlReq {
    root: String,
    path: String,
    #[serde(default)]
    inline: u8,
}

/// Raster image types that may be shown inline. Never SVG/HTML (script).
fn inline_type(name: &str) -> Option<&'static str> {
    let ext = name.rsplit('.').next()?.to_ascii_lowercase();
    Some(match ext.as_str() {
        "png" => "image/png",
        "jpg" | "jpeg" => "image/jpeg",
        "gif" => "image/gif",
        "webp" => "image/webp",
        "bmp" => "image/bmp",
        _ => return None,
    })
}

/// RFC 6266/5987 Content-Disposition with a safe ASCII fallback.
pub fn disposition(kind: &str, name: &str) -> String {
    let ascii: String =
        name.chars().map(|c| if c.is_ascii_alphanumeric() || " .-_()[]".contains(c) { c } else { '_' }).collect();
    let mut enc = String::new();
    for b in name.bytes() {
        if b.is_ascii_alphanumeric() || b"-._~".contains(&b) {
            enc.push(b as char);
        } else {
            enc.push_str(&format!("%{b:02X}"));
        }
    }
    format!("{kind}; filename=\"{ascii}\"; filename*=UTF-8''{enc}")
}

pub async fn download(State(ctx): State<Ctx>, Query(q): Query<DlReq>) -> ApiResult<Response> {
    let (_, p) = ctx.app.roots.resolve_existing(&q.root, &q.path)?;
    let f = tokio::fs::File::open(&p).await.map_err(io_err)?;
    let m = f.metadata().await.map_err(io_err)?;
    if !m.is_file() {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "not_a_file"));
    }
    let name = p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    let inline = if q.inline == 1 { inline_type(&name) } else { None };
    let stream = tokio_util::io::ReaderStream::with_capacity(f, 64 * 1024);
    let mut r = Body::from_stream(stream).into_response();
    let h = r.headers_mut();
    h.insert(header::CONTENT_LENGTH, HeaderValue::from(m.len()));
    h.insert(header::CONTENT_TYPE, HeaderValue::from_static(inline.unwrap_or("application/octet-stream")));
    let disp = disposition(if inline.is_some() { "inline" } else { "attachment" }, &name);
    if let Ok(v) = HeaderValue::from_str(&disp) {
        h.insert(header::CONTENT_DISPOSITION, v);
    }
    // Even if a browser rendered the bytes, nothing may execute.
    h.insert("content-security-policy", HeaderValue::from_static("default-src 'none'; img-src 'self'; sandbox"));
    Ok(r)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn disposition_escapes() {
        let d = disposition("attachment", "a\"b\r\n音.gba");
        assert!(!d.contains('\r') && !d.contains('\n'));
        assert!(d.contains("filename=\"a_b___.gba\""));
        assert!(d.contains("filename*=UTF-8''a%22b%0D%0A%E9%9F%B3.gba"));
    }

    #[test]
    fn names_in_the_handhelds_order() {
        let mut v = ["b10.mp3", "B2.mp3", "a.mp3", "b02.mp3", "Z.mp3", "b2"];
        v.sort_by(|a, b| name_cmp(a, b));
        assert_eq!(v, ["a.mp3", "b2", "B2.mp3", "b02.mp3", "b10.mp3", "Z.mp3"]);
    }

    #[test]
    fn inline_only_raster() {
        assert_eq!(inline_type("x.PNG"), Some("image/png"));
        assert_eq!(inline_type("x.svg"), None);
        assert_eq!(inline_type("x.html"), None);
    }

    #[test]
    fn space_is_checked_with_the_reserve() {
        let d = std::env::temp_dir();
        let s = statvfs(&d).expect("the temp folder has a size");
        assert!(s.free <= s.total && !s.read_only);
        assert!(check_space(&d, 0, 0).is_ok());
        assert_eq!(check_space(&d, s.total, s.total).unwrap_err().code, "no_space");
        assert_eq!(check_space(&d, u64::MAX, 1).unwrap_err().code, "no_space");
        // A read only mount, where this machine has one with a size (the build container does).
        let ro = Path::new("/proc/scsi");
        if statvfs(ro).map_or(false, |s| s.read_only) {
            assert_eq!(check_space(ro, 0, 0).unwrap_err().code, "read_only");
        }
        // Not known is not "full": the write itself finds out.
        assert!(check_space(Path::new("/no/such/folder"), u64::MAX, 1).is_ok());
        assert_eq!(Space { free: 100, total: 1000, read_only: false }.json(64)["room"], 36);
        assert_eq!(Space { free: 10, total: 1000, read_only: false }.json(64)["room"], 0);
    }
}
