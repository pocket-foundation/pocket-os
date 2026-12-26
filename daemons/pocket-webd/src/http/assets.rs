// SPDX-License-Identifier: AGPL-3.0-only
//! Static web app, embedded in the binary (no files on disk to tamper with).
//! Scripts and styles are served from `/a/<name>` (a fixed table; nothing
//! else is reachable there).

use axum::extract::Path;
use axum::http::{header, HeaderMap, StatusCode};
use axum::response::{IntoResponse, Response};

const INDEX: &str = include_str!("../../assets/index.html");
const FAVICON: &str = include_str!("../../assets/favicon.svg");

const JS: &str = "text/javascript; charset=utf-8";
const FILES: [(&str, &str, &[u8]); 13] = [
    ("app.css", "text/css; charset=utf-8", include_bytes!("../../assets/app.css")),
    ("core.js", JS, include_bytes!("../../assets/core.js")),
    ("uploads.js", JS, include_bytes!("../../assets/uploads.js")),
    ("player.js", JS, include_bytes!("../../assets/player.js")),
    ("video.js", JS, include_bytes!("../../assets/video.js")),
    ("music.js", JS, include_bytes!("../../assets/music.js")),
    ("reader.js", JS, include_bytes!("../../assets/reader.js")),
    ("np.js", JS, include_bytes!("../../assets/np.js")),
    ("pages.js", JS, include_bytes!("../../assets/pages.js")),
    ("files.js", JS, include_bytes!("../../assets/files.js")),
    ("logo.png", "image/png", include_bytes!("../../assets/logo.png")),
    ("inter.woff2", "font/woff2", include_bytes!("../../assets/inter.woff2")),
    ("inter-LICENSE.txt", "text/plain; charset=utf-8", include_bytes!("../../assets/inter-LICENSE.txt")),
];

/// A name for the content: a browser that has it already gets no second copy.
fn etag(b: &[u8]) -> String {
    let h = b.iter().fold(0xcbf2_9ce4_8422_2325u64, |h, c| (h ^ u64::from(*c)).wrapping_mul(0x100_0000_01b3));
    format!("\"{h:x}\"")
}

pub async fn index() -> impl IntoResponse {
    (
        [
            (header::CONTENT_TYPE, "text/html; charset=utf-8"),
            (header::CACHE_CONTROL, "no-cache"),
        ],
        INDEX,
    )
}

pub async fn asset(Path(name): Path<String>, h: HeaderMap) -> Response {
    let Some((_, ct, body)) = FILES.iter().find(|(n, _, _)| *n == name) else {
        return StatusCode::NOT_FOUND.into_response();
    };
    let tag = etag(body);
    if h.get(header::IF_NONE_MATCH).map_or(false, |v| v.as_bytes() == tag.as_bytes()) {
        return (StatusCode::NOT_MODIFIED, [(header::ETAG, tag)]).into_response();
    }
    ([(header::CONTENT_TYPE, ct.to_string()), (header::ETAG, tag)], *body).into_response()
}

pub async fn favicon() -> impl IntoResponse {
    // Served as an image only; CSP blocks any script inside it.
    ([(header::CONTENT_TYPE, "image/svg+xml")], FAVICON)
}
