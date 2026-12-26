// SPDX-License-Identifier: AGPL-3.0-only
//! An SMB server saved without a share: the place's root lists the server's
//! disk shares as folders (smb_shares.rs), and a path's first component is
//! the share ("/media/movies" -> share "media", path "/movies"). One share
//! connection is kept at a time and replaced when a path names another one.
//! Nothing can be written into the root itself (it is not a folder).

use std::io::Read;

use crate::conf::Server;
use crate::remote::{Entry, Flow, NetErr, Remote, Res};
use crate::smb::Smb;

pub struct SmbRoot {
    server: Server,
    password: String,
    cur: Option<(String, Smb)>,
}

/// "/media/movies/a.mkv" -> ("media", "/movies/a.mkv"); "/" -> ("", "/")
fn split(path: &str) -> (String, String) {
    let t = crate::remote::clean(path);
    let t = t.trim_start_matches('/');
    match t.split_once('/') {
        Some((a, b)) => (a.to_string(), format!("/{b}")),
        None => (t.to_string(), "/".to_string()),
    }
}

fn in_root() -> NetErr {
    NetErr::new("denied", "open a share first: the server's root only lists its shares")
}

impl SmbRoot {
    pub fn new(server: &Server, password: &str) -> SmbRoot {
        SmbRoot { server: server.clone(), password: password.to_string(), cur: None }
    }

    /// The share connection for `share`, opened when needed.
    fn on(&mut self, share: &str) -> Res<&mut Smb> {
        if self.cur.as_ref().map(|(n, _)| n != share).unwrap_or(true) {
            self.cur = None; // one connection at a time
            let s = Server { share: share.to_string(), ..self.server.clone() };
            self.cur = Some((share.to_string(), Smb::connect(&s, &self.password)?));
        }
        Ok(&mut self.cur.as_mut().expect("connected above").1)
    }

    /// Logs in and lists the shares (the root, and the connection test).
    fn shares(&mut self) -> Res<Vec<Entry>> {
        let v = crate::smb_shares::shares(self.server.host.trim(), self.server.user.trim(), &self.password)?;
        Ok(v.into_iter().map(|(name, _)| Entry { name, dir: true, size: 0, mtime: 0 }).collect())
    }

    fn inside(&mut self, path: &str) -> Res<(&mut Smb, String)> {
        let (share, rest) = split(path);
        if share.is_empty() {
            return Err(in_root());
        }
        let smb = self.on(&share)?;
        Ok((smb, rest))
    }
}

impl Drop for SmbRoot {
    fn drop(&mut self) {
        crate::check::wipe(&mut self.password);
    }
}

impl Remote for SmbRoot {
    fn list(&mut self, path: &str) -> Res<Vec<Entry>> {
        let (share, rest) = split(path);
        if share.is_empty() {
            return self.shares();
        }
        self.on(&share)?.list(&rest)
    }

    fn stat(&mut self, path: &str) -> Res<Option<Entry>> {
        let (share, rest) = split(path);
        if share.is_empty() {
            return Ok(Some(Entry { name: String::new(), dir: true, size: 0, mtime: 0 }));
        }
        if rest == "/" {
            // A share is there when it connects.
            return match self.on(&share) {
                Ok(_) => Ok(Some(Entry { name: share, dir: true, size: 0, mtime: 0 })),
                Err(e) if e.code == "noshare" => Ok(None),
                Err(e) => Err(e),
            };
        }
        self.on(&share)?.stat(&rest)
    }

    fn read_from(&mut self, path: &str, offset: u64, sink: &mut dyn FnMut(&[u8]) -> Res<Flow>) -> Res<()> {
        let (smb, rest) = self.inside(path)?;
        smb.read_from(&rest, offset, sink)
    }

    fn write_to(&mut self, path: &str, src: &mut dyn Read, tick: &mut dyn FnMut(u64) -> Res<()>) -> Res<()> {
        if split(path).1 == "/" {
            return Err(in_root());
        }
        let (smb, rest) = self.inside(path)?;
        smb.write_to(&rest, src, tick)
    }

    fn mkdir(&mut self, path: &str) -> Res<()> {
        if split(path).1 == "/" {
            return Err(in_root());
        }
        let (smb, rest) = self.inside(path)?;
        smb.mkdir(&rest)
    }

    fn remove(&mut self, path: &str) -> Res<()> {
        if split(path).1 == "/" {
            return Err(in_root());
        }
        let (smb, rest) = self.inside(path)?;
        smb.remove(&rest)
    }

    fn rename(&mut self, from: &str, to: &str) -> Res<()> {
        let ((a, ra), (b, rb)) = (split(from), split(to));
        if a.is_empty() || ra == "/" || rb == "/" {
            return Err(in_root());
        }
        if a != b {
            return Err(NetErr::new("denied", "can't rename across shares"));
        }
        self.on(&a)?.rename(&ra, &rb)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn paths() {
        assert_eq!(split("/"), ("".into(), "/".into()));
        assert_eq!(split("/media"), ("media".into(), "/".into()));
        assert_eq!(split("/media/movies/a.mkv"), ("media".into(), "/movies/a.mkv".into()));
        assert_eq!(split("//media/../music/x"), ("music".into(), "/x".into()));
    }
}
