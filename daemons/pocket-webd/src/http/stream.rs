// SPDX-License-Identifier: AGPL-3.0-only
//! Range-capable streaming of sandboxed media files to `<audio>`, `<video>`,
//! the photo viewer and the in-browser readers: `GET /api/stream?root=&path=`.
//!
//! Only media / book / image types are served inline (an allowlist by
//! extension; everything else goes through `/api/download` as an attachment).
//! One `bytes=` range per request (what media elements send); multi-range
//! requests get the whole file. Every response carries a `sandbox` CSP, except
//! PDF which the browser's own viewer must be allowed to render (no script of
//! ours runs there, and it is never framed: `X-Frame-Options: DENY`).

use super::{ApiError, ApiResult, Ctx};
use crate::media::ext_of;
use axum::body::Body;
use axum::extract::{Query, State};
use axum::http::{header, HeaderMap, HeaderValue, StatusCode};
use axum::response::{IntoResponse, Response};
use serde::Deserialize;
use std::io::SeekFrom;
use std::path::Path;
use tokio::io::{AsyncReadExt, AsyncSeekExt};

/// Inline type for a streamable extension.
pub fn media_type(ext: &str) -> Option<&'static str> {
    Some(match ext {
        "mp3" => "audio/mpeg",
        "flac" => "audio/flac",
        "ogg" | "oga" | "opus" => "audio/ogg",
        "wav" => "audio/wav",
        "m4a" => "audio/mp4",
        "aac" => "audio/aac",
        "mp4" | "m4v" => "video/mp4",
        "webm" => "video/webm",
        "mkv" => "video/x-matroska",
        "mov" => "video/quicktime",
        "avi" => "video/x-msvideo",
        "png" => "image/png",
        "jpg" | "jpeg" => "image/jpeg",
        "gif" => "image/gif",
        "webp" => "image/webp",
        "bmp" => "image/bmp",
        "epub" => "application/epub+zip",
        "cbz" => "application/zip",
        "pdf" => "application/pdf",
        "txt" => "text/plain; charset=utf-8",
        _ => return None,
    })
}

/// `bytes=a-b`, `bytes=a-`, `bytes=-n` against a file of `len` bytes.
/// `Ok(None)` = no (usable) range: send everything. `Err(())` = unsatisfiable.
pub fn parse_range(h: Option<&str>, len: u64) -> Result<Option<(u64, u64)>, ()> {
    let Some(spec) = h.and_then(|v| v.trim().strip_prefix("bytes=")) else { return Ok(None) };
    if spec.contains(',') {
        return Ok(None);
    }
    let Some((a, b)) = spec.split_once('-') else { return Ok(None) };
    let (a, b) = (a.trim(), b.trim());
    let r = if a.is_empty() {
        let n: u64 = b.parse().map_err(|_| ())?;
        if n == 0 || len == 0 {
            return Err(());
        }
        (len.saturating_sub(n), len - 1)
    } else {
        let s: u64 = a.parse().map_err(|_| ())?;
        let e: u64 = if b.is_empty() { len.saturating_sub(1) } else { b.parse::<u64>().map_err(|_| ())?.min(len.saturating_sub(1)) };
        if s >= len || e < s {
            return Err(());
        }
        (s, e)
    };
    Ok(Some(r))
}

/// Stream `p` (already resolved inside a root) with Range support.
pub async fn serve(p: &Path, headers: &HeaderMap, cache: &'static str) -> ApiResult<Response> {
    let name = p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    let ctype = media_type(&ext_of(&name)).ok_or(ApiError::new(StatusCode::UNSUPPORTED_MEDIA_TYPE, "not_streamable"))?;
    let mut f = tokio::fs::File::open(p).await.map_err(|_| ApiError::new(StatusCode::NOT_FOUND, "not_found"))?;
    let m = f.metadata().await.map_err(|_| ApiError::new(StatusCode::NOT_FOUND, "not_found"))?;
    if !m.is_file() {
        return Err(ApiError::new(StatusCode::BAD_REQUEST, "not_a_file"));
    }
    let len = m.len();
    let range = headers.get(header::RANGE).and_then(|v| v.to_str().ok());
    let (status, start, end) = match parse_range(range, len) {
        Ok(Some((s, e))) => (StatusCode::PARTIAL_CONTENT, s, e),
        Ok(None) => (StatusCode::OK, 0, len.saturating_sub(1)),
        Err(()) => {
            let mut r = StatusCode::RANGE_NOT_SATISFIABLE.into_response();
            if let Ok(v) = HeaderValue::from_str(&format!("bytes */{len}")) {
                r.headers_mut().insert(header::CONTENT_RANGE, v);
            }
            return Ok(r);
        }
    };
    let n = if len == 0 { 0 } else { end - start + 1 };
    if start > 0 {
        f.seek(SeekFrom::Start(start)).await.map_err(|_| ApiError::new(StatusCode::INTERNAL_SERVER_ERROR, "io_error"))?;
    }
    let body = Body::from_stream(tokio_util::io::ReaderStream::with_capacity(f.take(n), 64 * 1024));
    let mut r = (status, body).into_response();
    let h = r.headers_mut();
    h.insert(header::CONTENT_TYPE, HeaderValue::from_static(ctype));
    h.insert(header::CONTENT_LENGTH, HeaderValue::from(n));
    h.insert(header::ACCEPT_RANGES, HeaderValue::from_static("bytes"));
    if status == StatusCode::PARTIAL_CONTENT {
        if let Ok(v) = HeaderValue::from_str(&format!("bytes {start}-{end}/{len}")) {
            h.insert(header::CONTENT_RANGE, v);
        }
    }
    if let Ok(v) = HeaderValue::from_str(&super::files::disposition("inline", &name)) {
        h.insert(header::CONTENT_DISPOSITION, v);
    }
    let csp = if ctype == "application/pdf" {
        "default-src 'none'; object-src 'self'; img-src 'self' data:; style-src 'unsafe-inline'; frame-ancestors 'none'"
    } else {
        "default-src 'none'; img-src 'self'; media-src 'self'; sandbox"
    };
    h.insert("content-security-policy", HeaderValue::from_static(csp));
    h.insert(header::CACHE_CONTROL, HeaderValue::from_static(cache));
    Ok(r)
}

#[derive(Deserialize)]
pub struct Loc {
    root: String,
    path: String,
}

pub async fn stream(State(ctx): State<Ctx>, headers: HeaderMap, Query(q): Query<Loc>) -> ApiResult<Response> {
    let (_, p) = ctx.app.roots.resolve_existing(&q.root, &q.path)?;
    serve(&p, &headers, "private, no-cache").await
}

/// A small in-memory image (BMP from the handheld's caches).
pub fn image(bytes: Vec<u8>, ctype: &'static str) -> Response {
    let mut r = Body::from(bytes).into_response();
    let h = r.headers_mut();
    h.insert(header::CONTENT_TYPE, HeaderValue::from_static(ctype));
    h.insert(header::CACHE_CONTROL, HeaderValue::from_static("private, max-age=86400"));
    h.insert("content-security-policy", HeaderValue::from_static("default-src 'none'; sandbox"));
    r
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ranges() {
        assert_eq!(parse_range(None, 100), Ok(None));
        assert_eq!(parse_range(Some("bytes=0-"), 100), Ok(Some((0, 99))));
        assert_eq!(parse_range(Some("bytes=10-19"), 100), Ok(Some((10, 19))));
        assert_eq!(parse_range(Some("bytes=90-500"), 100), Ok(Some((90, 99))));
        assert_eq!(parse_range(Some("bytes=-10"), 100), Ok(Some((90, 99))));
        assert_eq!(parse_range(Some("bytes=-500"), 100), Ok(Some((0, 99))));
        assert_eq!(parse_range(Some("bytes=100-"), 100), Err(()));
        assert_eq!(parse_range(Some("bytes=5-2"), 100), Err(()));
        assert_eq!(parse_range(Some("bytes=x-"), 100), Err(()));
        assert_eq!(parse_range(Some("bytes=0-1,5-6"), 100), Ok(None));
        assert_eq!(parse_range(Some("items=0-1"), 100), Ok(None));
    }

    #[test]
    fn only_media_inline() {
        assert_eq!(media_type("mkv"), Some("video/x-matroska"));
        for bad in ["html", "svg", "js", "xhtml", "gba", ""] {
            assert_eq!(media_type(bad), None, "{bad}");
        }
    }
}
