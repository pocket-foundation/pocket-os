// SPDX-License-Identifier: AGPL-3.0-only
//! Saved places: <card>/.pocketos/netfs.conf ($POCKET_NETFS_CONF), 0600,
//! rewritten atomically. One `server=` line per place, tab-separated:
//!
//!   server=<id> <proto> <name> <host> <share> <user> <secret>
//!
//! The UI reads this file itself to draw the list; only pocket-netfs writes it,
//! so the password is only ever handled here (see secret.rs).

use std::fs;
use std::io::Write;
use std::os::unix::fs::OpenOptionsExt;
use std::path::PathBuf;

use crate::remote::NetErr;

#[derive(Clone, Debug, Default)]
pub struct Server {
    pub id: String,
    pub proto: String,
    pub name: String,
    pub host: String,
    /// SMB: "share" or "share/sub/folder"; FTP: optional base folder.
    pub share: String,
    pub user: String,
    pub secret: String,
}

pub fn path() -> PathBuf {
    match std::env::var("POCKET_NETFS_CONF") {
        Ok(p) if !p.is_empty() => PathBuf::from(p),
        _ => PathBuf::from("/mnt/SD1/.pocketos/netfs.conf"),
    }
}

fn field(s: &str) -> String {
    s.chars().map(|c| if c == '\t' || c == '\n' || c == '\r' { ' ' } else { c }).collect::<String>().trim().to_string()
}

pub fn load() -> Vec<Server> {
    let text = fs::read_to_string(path()).unwrap_or_default();
    let mut out = Vec::new();
    for line in text.lines() {
        let Some(rest) = line.strip_prefix("server=") else { continue };
        let f: Vec<&str> = rest.split('\t').collect();
        if f.len() < 7 {
            continue;
        }
        out.push(Server {
            id: f[0].into(),
            proto: f[1].into(),
            name: f[2].into(),
            host: f[3].into(),
            share: f[4].into(),
            user: f[5].into(),
            secret: f[6].into(),
        });
    }
    out
}

pub fn find(id: &str) -> Result<Server, NetErr> {
    load().into_iter().find(|s| s.id == id).ok_or_else(|| NetErr::new("noserver", format!("no saved server {id}")))
}

pub fn store(list: &[Server]) -> Result<(), NetErr> {
    let p = path();
    if let Some(dir) = p.parent() {
        let _ = fs::create_dir_all(dir);
    }
    let mut body = String::from("# PocketOS network places (pocket-netfs). Passwords are encrypted for this handheld.\nv=1\n");
    for s in list {
        body.push_str(&format!(
            "server={}\t{}\t{}\t{}\t{}\t{}\t{}\n",
            field(&s.id),
            field(&s.proto),
            field(&s.name),
            field(&s.host),
            field(&s.share),
            field(&s.user),
            field(&s.secret)
        ));
    }
    let tmp = p.with_extension("conf.tmp");
    let mut f = fs::OpenOptions::new()
        .write(true)
        .create(true)
        .truncate(true)
        .mode(0o600)
        .open(&tmp)
        .map_err(|e| NetErr::io(&e))?;
    f.write_all(body.as_bytes()).and_then(|_| f.sync_all()).map_err(|e| NetErr::io(&e))?;
    drop(f);
    fs::rename(&tmp, &p).map_err(|e| NetErr::io(&e))
}

pub fn next_id(list: &[Server]) -> String {
    let max = list.iter().filter_map(|s| s.id.strip_prefix('s').and_then(|n| n.parse::<u32>().ok())).max().unwrap_or(0);
    format!("s{}", max + 1)
}

/// SMB "share/sub/dir" -> ("share", "/sub/dir")
pub fn split_share(share: &str) -> (String, String) {
    let t = share.trim().replace('\\', "/");
    let t = t.trim_matches('/').to_string();
    match t.split_once('/') {
        Some((a, b)) => (a.to_string(), crate::remote::clean(b)),
        None => (t, "/".to_string()),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn share_split() {
        assert_eq!(split_share("media"), ("media".into(), "/".into()));
        assert_eq!(split_share("\\media\\movies\\"), ("media".into(), "/movies".into()));
        assert_eq!(next_id(&[]), "s1");
    }
}
