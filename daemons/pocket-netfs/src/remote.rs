// SPDX-License-Identifier: AGPL-3.0-only
//! One interface over SMB (libsmb2) and FTP. Paths are "/"-rooted inside the
//! saved place (share + base folder for SMB, base folder for FTP; an SMB
//! place without a share lists the shares at its root, smb_root.rs).

use std::fmt;
use std::io::Read;

use crate::conf::Server;

/// Error with a stable code the UI maps to copy (docs/ux/02 "network").
#[derive(Debug)]
pub struct NetErr {
    pub code: &'static str,
    pub msg: String,
}

impl NetErr {
    pub fn new(code: &'static str, msg: impl Into<String>) -> Self {
        NetErr { code, msg: msg.into() }
    }
    pub fn io(e: &std::io::Error) -> Self {
        use std::io::ErrorKind as K;
        let code = match e.kind() {
            K::NotFound => "notfound",
            K::PermissionDenied => "denied",
            K::TimedOut | K::WouldBlock => "timeout",
            K::ConnectionRefused => "refused",
            K::ConnectionReset | K::ConnectionAborted | K::BrokenPipe | K::UnexpectedEof => "lost",
            K::AlreadyExists => "exists",
            _ => match e.raw_os_error() {
                Some(libc::ENOSPC) => "nospace",
                Some(libc::EHOSTUNREACH) | Some(libc::ENETUNREACH) | Some(libc::ENETDOWN) => "unreachable",
                _ => "io",
            },
        };
        NetErr::new(code, e.to_string())
    }
}

impl fmt::Display for NetErr {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "{}: {}", self.code, self.msg)
    }
}

pub type Res<T> = Result<T, NetErr>;

#[derive(Clone, Debug)]
pub struct Entry {
    pub name: String,
    pub dir: bool,
    pub size: u64,
    pub mtime: i64,
}

/// What a read sink wants next.
pub enum Flow {
    More,
    Stop,
}

pub trait Remote {
    fn list(&mut self, path: &str) -> Res<Vec<Entry>>;
    /// None when nothing is there.
    fn stat(&mut self, path: &str) -> Res<Option<Entry>>;
    /// Streams the file from `offset` into `sink` until EOF or Flow::Stop.
    fn read_from(&mut self, path: &str, offset: u64, sink: &mut dyn FnMut(&[u8]) -> Res<Flow>) -> Res<()>;
    /// Creates / truncates `path` with the bytes of `src`; `tick` gets the
    /// running total and may stop the upload (Err).
    fn write_to(&mut self, path: &str, src: &mut dyn Read, tick: &mut dyn FnMut(u64) -> Res<()>) -> Res<()>;
    fn mkdir(&mut self, path: &str) -> Res<()>;
    fn remove(&mut self, path: &str) -> Res<()>;
    fn rename(&mut self, from: &str, to: &str) -> Res<()>;
}

/// "/a/b" + "c" -> "/a/b/c"
pub fn join(dir: &str, name: &str) -> String {
    if dir.is_empty() || dir == "/" {
        format!("/{name}")
    } else if dir.ends_with('/') {
        format!("{dir}{name}")
    } else {
        format!("{dir}/{name}")
    }
}

/// Collapses "", ".", ".." and repeated slashes; never climbs above the root.
pub fn clean(path: &str) -> String {
    let mut parts: Vec<&str> = Vec::new();
    for p in path.split('/') {
        match p {
            "" | "." => {}
            ".." => {
                parts.pop();
            }
            x => parts.push(x),
        }
    }
    format!("/{}", parts.join("/"))
}

/// "host", "host:2121", "[fe80::1]:445" -> (host, port)
pub fn split_host(h: &str, default_port: u16) -> (String, u16) {
    let h = h.trim();
    if let Some(rest) = h.strip_prefix('[') {
        if let Some(end) = rest.find(']') {
            let host = rest[..end].to_string();
            let port = rest[end + 1..].strip_prefix(':').and_then(|p| p.parse().ok()).unwrap_or(default_port);
            return (host, port);
        }
    }
    if h.matches(':').count() == 1 {
        let (a, b) = h.split_once(':').unwrap_or((h, ""));
        if let Ok(p) = b.parse() {
            return (a.to_string(), p);
        }
    }
    (h.to_string(), default_port)
}

pub fn connect(s: &Server, password: &str) -> Res<Box<dyn Remote>> {
    match s.proto.as_str() {
        // No share saved: the root lists the shares, the first path part picks one.
        "smb" if crate::conf::split_share(&s.share).0.is_empty() => Ok(Box::new(crate::smb_root::SmbRoot::new(s, password))),
        "smb" => Ok(Box::new(crate::smb::Smb::connect(s, password)?)),
        "ftp" => Ok(Box::new(crate::ftp::Ftp::connect(s, password)?)),
        p => Err(NetErr::new("proto", format!("unknown protocol {p}"))),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn paths() {
        assert_eq!(clean("/a/../../b//c/."), "/b/c");
        assert_eq!(join("/", "x"), "/x");
        assert_eq!(join("/a", "x"), "/a/x");
        assert_eq!(split_host("nas:2121", 21), ("nas".into(), 2121));
        assert_eq!(split_host("[::1]:445", 21), ("::1".into(), 445));
        assert_eq!(split_host("10.0.0.2", 21), ("10.0.0.2".into(), 21));
    }
}
