// SPDX-License-Identifier: AGPL-3.0-only
//! Local control socket for the handheld UI (`/tmp/pocket-webd.sock`).
//!
//! Line protocol, one request line -> one response line, both `\n`
//! terminated. Several requests may be sent on one connection; the daemon
//! closes idle connections after 5 s. Requests: STATUS, ENABLE, DISABLE,
//! NEWPIN, REVOKE_ALL, REVOKE <id>, RETRY, PING, DEVICE <awake|screen_off>
//! [ps=0|1], SLEEPING [reason] (power.rs). Responses: STATUS -> one JSON
//! object; PING -> PONG; others -> `OK` or `ERR <code>`. Full spec in
//! docs/web-companion.md.

use crate::state::App;
use serde_json::json;
use std::os::unix::fs::PermissionsExt;
use std::time::Duration;
use tokio::io::{AsyncBufReadExt, AsyncReadExt, AsyncWriteExt, BufReader};
use tokio::net::{UnixListener, UnixStream};

const MAX_LINE: usize = 256;

pub fn bind(app: &App) -> std::io::Result<UnixListener> {
    let path = &app.cfg.control_sock;
    // Refuse to steal the socket from a live instance; remove only a stale one.
    if std::os::unix::net::UnixStream::connect(path).is_ok() {
        return Err(std::io::Error::new(std::io::ErrorKind::AddrInUse, "another pocket-webd is running"));
    }
    let _ = std::fs::remove_file(path);
    let l = UnixListener::bind(path)?;
    // Only the UI's user (root on device) may drive the companion.
    std::fs::set_permissions(path, std::fs::Permissions::from_mode(0o600))?;
    Ok(l)
}

pub async fn serve(app: App, listener: UnixListener) {
    loop {
        match listener.accept().await {
            Ok((s, _)) => {
                let app = app.clone();
                tokio::spawn(async move { client(app, s).await });
            }
            Err(e) => {
                eprintln!("pocket-webd: control accept: {e}");
                tokio::time::sleep(Duration::from_millis(200)).await;
            }
        }
    }
}

async fn client(app: App, s: UnixStream) {
    let (r, mut w) = s.into_split();
    let mut r = BufReader::new(r).take(64 * 1024);
    let mut line = String::new();
    loop {
        line.clear();
        let n = match tokio::time::timeout(Duration::from_secs(5), r.read_line(&mut line)).await {
            Ok(Ok(n)) => n,
            _ => return,
        };
        if n == 0 {
            return;
        }
        let resp = if line.len() > MAX_LINE { "ERR too_long".to_string() } else { handle(&app, line.trim()).await };
        if w.write_all(format!("{resp}\n").as_bytes()).await.is_err() {
            return;
        }
    }
}

pub async fn handle(app: &App, req: &str) -> String {
    let (cmd, arg) = match req.split_once(' ') {
        Some((c, a)) => (c, a.trim()),
        None => (req, ""),
    };
    match cmd.to_ascii_uppercase().as_str() {
        "STATUS" => status_json(app),
        "PING" => "PONG".into(),
        "ENABLE" => {
            app.set_enabled(true, true).await;
            "OK".into()
        }
        "DISABLE" => {
            app.set_enabled(false, true).await;
            "OK".into()
        }
        "RETRY" => {
            app.reconcile().await;
            "OK".into()
        }
        "NEWPIN" => {
            app.lock().pairing.rotate();
            eprintln!("pocket-webd: pairing PIN rotated");
            "OK".into()
        }
        "REVOKE_ALL" => {
            app.lock().sessions.revoke_all();
            crate::player::Player::check_owner(app).await;
            eprintln!("pocket-webd: all sessions revoked");
            "OK".into()
        }
        "REVOKE" => {
            if arg.is_empty() {
                return "ERR missing_id".into();
            }
            let known = app.lock().sessions.revoke_id(arg);
            crate::player::Player::check_owner(app).await;
            if known { "OK".into() } else { "ERR not_found".into() }
        }
        "" => "ERR empty".into(),
        other => crate::power::control(app, other, arg).await.unwrap_or_else(|| "ERR unknown_command".into()),
    }
}

/// The STATUS line. Credentials (pin, QR) are only present while listening.
pub fn status_json(app: &App) -> String {
    let s = app.status_snapshot();
    let port = app.cfg.port;
    let on = s.state == "on";
    let url = if on { format!("http://{}:{}/", s.ip, port) } else { String::new() };
    let qr_url = if on { format!("{url}#pair={}", s.qr_token) } else { String::new() };
    let qr = if on { crate::qr::rows(&qr_url) } else { Vec::new() };
    let uploads = app.uploads.active();
    let mut v = json!({
        "v": 1,
        "enabled": s.enabled,
        "state": s.state,
        "error": s.error,
        "iface": s.iface,
        "ip": s.ip,
        "port": port,
        "url": url,
        "pin": s.pin,
        "qr_url": qr_url,
        "qr_expires_in": s.qr_left,
        "qr_size": qr.len(),
        "qr": qr,
        "paired_sessions": s.sessions.len(),
        "sessions": s.sessions.iter().map(|x| json!({
            "id": x.id, "label": x.label, "ip": x.ip.to_string(),
            "created": x.created_unix, "last_seen": x.last_seen_unix,
        })).collect::<Vec<_>>(),
        "pair_seq": s.pair_seq,
        "uploads_active": uploads.len(),
        "uploads": uploads.iter().map(|u| json!({
            "id": u.id, "name": u.name, "root": u.root, "bytes": u.bytes, "total": u.total,
        })).collect::<Vec<_>>(),
    });
    crate::power::status_fields(app, &mut v);
    v.to_string()
}
