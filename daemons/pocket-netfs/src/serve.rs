// SPDX-License-Identifier: AGPL-3.0-only
//! Streams one remote file to the video player as plain HTTP on 127.0.0.1
//! (GET / HEAD with byte ranges, so mpv can seek). Prints
//!
//!   url <http://127.0.0.1:port/token/name>
//!
//! then serves until stdin closes (the UI holds the other end and drops it to
//! stop, or exits), SIGTERM, or 10 minutes with no request in flight. The path
//! carries a random token, so other local programs can't guess it. Each HTTP
//! connection opens its own server connection: libsmb2 contexts are not shared
//! between threads, and the player opens a new connection before closing the
//! old one when it seeks.

use std::io::{BufRead, BufReader, Read, Write};
use std::net::{TcpListener, TcpStream};
use std::sync::atomic::{AtomicI64, AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use crate::conf::Server;
use crate::out::{cancelled, emit};
use crate::remote::{connect, Flow, NetErr, Res};

const IDLE_EXIT_S: i64 = 600;

fn now() -> i64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0)
}

fn mime(name: &str) -> &'static str {
    let ext = name.rsplit('.').next().unwrap_or("").to_ascii_lowercase();
    match ext.as_str() {
        "mp4" | "m4v" => "video/mp4",
        "mkv" => "video/x-matroska",
        "webm" => "video/webm",
        "avi" => "video/x-msvideo",
        "mov" => "video/quicktime",
        "mp3" => "audio/mpeg",
        "flac" => "audio/flac",
        "ogg" => "audio/ogg",
        "m4a" => "audio/mp4",
        "wav" => "audio/wav",
        _ => "application/octet-stream",
    }
}

fn pct_encode(s: &str) -> String {
    let mut o = String::new();
    for b in s.bytes() {
        if b.is_ascii_alphanumeric() || b"-._~".contains(&b) {
            o.push(b as char);
        } else {
            o.push_str(&format!("%{b:02X}"));
        }
    }
    o
}

struct Shared {
    server: Server,
    password: String,
    path: String,
    size: u64,
    token: String,
    busy: AtomicUsize,
    last: AtomicI64,
}

/// "bytes=a-b" / "bytes=a-" / "bytes=-n" -> (start, end inclusive)
fn range(h: &str, size: u64) -> Option<(u64, u64)> {
    let spec = h.trim().strip_prefix("bytes=")?.split(',').next()?.trim();
    let (a, b) = spec.split_once('-')?;
    if size == 0 {
        return None;
    }
    if a.is_empty() {
        let n: u64 = b.parse().ok()?;
        return Some((size.saturating_sub(n), size - 1));
    }
    let s: u64 = a.parse().ok()?;
    let e: u64 = if b.is_empty() { size - 1 } else { b.parse::<u64>().ok()?.min(size - 1) };
    if s > e {
        return None;
    }
    Some((s, e))
}

fn handle(mut sock: TcpStream, sh: &Shared) -> Res<()> {
    let _ = sock.set_read_timeout(Some(Duration::from_secs(30)));
    let mut rd = BufReader::new(sock.try_clone().map_err(|e| NetErr::io(&e))?);
    let mut req = String::new();
    rd.read_line(&mut req).map_err(|e| NetErr::io(&e))?;
    let mut rng: Option<String> = None;
    loop {
        let mut h = String::new();
        if rd.read_line(&mut h).map_err(|e| NetErr::io(&e))? == 0 || h.trim().is_empty() {
            break;
        }
        if let Some((k, v)) = h.split_once(':') {
            if k.trim().eq_ignore_ascii_case("range") {
                rng = Some(v.trim().to_string());
            }
        }
    }
    let mut parts = req.split_whitespace();
    let (method, target) = (parts.next().unwrap_or(""), parts.next().unwrap_or(""));
    let ok_path = target.trim_start_matches('/').split('/').next() == Some(sh.token.as_str());
    if !ok_path || (method != "GET" && method != "HEAD") {
        let _ = sock.write_all(b"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        return Ok(());
    }
    let (start, end, partial) = match rng.as_deref().and_then(|r| range(r, sh.size)) {
        Some((s, e)) => (s, e, true),
        None if rng.is_some() && sh.size > 0 => {
            let m = format!("HTTP/1.1 416 Range Not Satisfiable\r\nContent-Range: bytes */{}\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", sh.size);
            let _ = sock.write_all(m.as_bytes());
            return Ok(());
        }
        None => (0, sh.size.saturating_sub(1), false),
    };
    let len = if sh.size == 0 { 0 } else { end - start + 1 };
    let mut head = if partial {
        format!("HTTP/1.1 206 Partial Content\r\nContent-Range: bytes {start}-{end}/{}\r\n", sh.size)
    } else {
        "HTTP/1.1 200 OK\r\n".to_string()
    };
    head.push_str(&format!(
        "Content-Type: {}\r\nContent-Length: {len}\r\nAccept-Ranges: bytes\r\nConnection: close\r\n\r\n",
        mime(&sh.path)
    ));
    sock.write_all(head.as_bytes()).map_err(|e| NetErr::io(&e))?;
    if method == "HEAD" || len == 0 {
        return Ok(());
    }
    let mut r = connect(&sh.server, &sh.password)?;
    let mut left = len;
    r.read_from(&sh.path, start, &mut |b: &[u8]| {
        let n = (b.len() as u64).min(left) as usize;
        sock.write_all(&b[..n]).map_err(|e| NetErr::io(&e))?;
        left -= n as u64;
        sh.last.store(now(), Ordering::Relaxed);
        if left == 0 || cancelled() {
            Ok(Flow::Stop)
        } else {
            Ok(Flow::More)
        }
    })
}

pub fn serve(server: Server, password: String, path: &str) -> i32 {
    let size = match connect(&server, &password).and_then(|mut r| r.stat(path)) {
        Ok(Some(e)) if !e.dir => e.size,
        Ok(_) => return crate::xfer::fatal(&NetErr::new("notfound", "not a file on the server")),
        Err(e) => return crate::xfer::fatal(&e),
    };
    let listener = match TcpListener::bind("127.0.0.1:0") {
        Ok(l) => l,
        Err(e) => return crate::xfer::fatal(&NetErr::io(&e)),
    };
    let port = listener.local_addr().map(|a| a.port()).unwrap_or(0);
    let mut tok = [0u8; 16];
    if std::fs::File::open("/dev/urandom").and_then(|mut f| f.read_exact(&mut tok)).is_err() {
        return crate::xfer::fatal(&NetErr::new("io", "no random source"));
    }
    let token: String = tok.iter().map(|b| format!("{b:02x}")).collect();
    let name = path.rsplit('/').next().unwrap_or("video");
    let sh = Arc::new(Shared {
        server,
        password,
        path: path.to_string(),
        size,
        token: token.clone(),
        busy: AtomicUsize::new(0),
        last: AtomicI64::new(now()),
    });
    emit(&["url", &format!("http://127.0.0.1:{port}/{token}/{}", pct_encode(name))]);

    // stdin EOF (the UI let go or died) ends the bridge.
    std::thread::spawn(|| {
        let mut b = [0u8; 64];
        while let Ok(n) = std::io::stdin().read(&mut b) {
            if n == 0 {
                break;
            }
        }
        std::process::exit(0);
    });
    let w = sh.clone();
    std::thread::spawn(move || loop {
        std::thread::sleep(Duration::from_secs(5));
        if cancelled() || (w.busy.load(Ordering::Relaxed) == 0 && now() - w.last.load(Ordering::Relaxed) > IDLE_EXIT_S) {
            std::process::exit(0);
        }
    });
    for conn in listener.incoming() {
        let Ok(sock) = conn else { continue };
        let sh = sh.clone();
        sh.busy.fetch_add(1, Ordering::Relaxed);
        sh.last.store(now(), Ordering::Relaxed);
        std::thread::spawn(move || {
            if let Err(e) = handle(sock, &sh) {
                if e.code != "lost" {
                    eprintln!("pocket-netfs serve: {e}");
                }
            }
            sh.last.store(now(), Ordering::Relaxed);
            sh.busy.fetch_sub(1, Ordering::Relaxed);
        });
    }
    0
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn ranges() {
        assert_eq!(range("bytes=0-", 100), Some((0, 99)));
        assert_eq!(range("bytes=10-19", 100), Some((10, 19)));
        assert_eq!(range("bytes=-10", 100), Some((90, 99)));
        assert_eq!(range("bytes=50-500", 100), Some((50, 99)));
        assert_eq!(range("bytes=200-", 100), None);
        assert_eq!(pct_encode("a b.mp4"), "a%20b.mp4");
    }
}
