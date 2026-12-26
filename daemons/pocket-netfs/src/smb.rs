// SPDX-License-Identifier: AGPL-3.0-only
//! SMB2/3 through libsmb2 (sahlberg/libsmb2, LGPL-2.1+, linked dynamically).
//! Only the synchronous API is used; one context per connection and thread.
//! NTLMSSP authentication (user name, password, optional DOMAIN\user),
//! signing enabled, 10 s timeout.

use std::ffi::{CStr, CString};
use std::io::Read;
use std::os::raw::{c_char, c_int, c_void};

use crate::conf::{split_share, Server};
use crate::remote::{Entry, Flow, NetErr, Remote, Res};

#[repr(C)]
struct Stat64 {
    smb2_type: u32,
    smb2_nlink: u32,
    smb2_ino: u64,
    smb2_size: u64,
    smb2_atime: u64,
    smb2_atime_nsec: u64,
    smb2_mtime: u64,
    smb2_mtime_nsec: u64,
    smb2_ctime: u64,
    smb2_ctime_nsec: u64,
    smb2_btime: u64,
    smb2_btime_nsec: u64,
}

#[repr(C)]
struct Dirent {
    name: *const c_char,
    st: Stat64,
}

const TYPE_DIRECTORY: u32 = 1;
const SIGNING_ENABLED: u16 = 1;
const SEC_NTLMSSP: c_int = 1;

extern "C" {
    fn smb2_init_context() -> *mut c_void;
    fn smb2_destroy_context(c: *mut c_void);
    fn smb2_set_timeout(c: *mut c_void, s: c_int);
    fn smb2_set_security_mode(c: *mut c_void, m: u16);
    fn smb2_set_authentication(c: *mut c_void, v: c_int);
    fn smb2_set_user(c: *mut c_void, u: *const c_char);
    fn smb2_set_password(c: *mut c_void, p: *const c_char);
    fn smb2_set_domain(c: *mut c_void, d: *const c_char);
    fn smb2_connect_share(c: *mut c_void, server: *const c_char, share: *const c_char, user: *const c_char) -> c_int;
    fn smb2_disconnect_share(c: *mut c_void) -> c_int;
    fn smb2_get_error(c: *mut c_void) -> *const c_char;
    fn smb2_opendir(c: *mut c_void, path: *const c_char) -> *mut c_void;
    fn smb2_readdir(c: *mut c_void, d: *mut c_void) -> *mut Dirent;
    fn smb2_closedir(c: *mut c_void, d: *mut c_void);
    fn smb2_open(c: *mut c_void, path: *const c_char, flags: c_int) -> *mut c_void;
    fn smb2_close(c: *mut c_void, fh: *mut c_void) -> c_int;
    fn smb2_pread(c: *mut c_void, fh: *mut c_void, buf: *mut u8, count: u32, off: u64) -> c_int;
    fn smb2_pwrite(c: *mut c_void, fh: *mut c_void, buf: *const u8, count: u32, off: u64) -> c_int;
    fn smb2_stat(c: *mut c_void, path: *const c_char, st: *mut Stat64) -> c_int;
    fn smb2_mkdir(c: *mut c_void, path: *const c_char) -> c_int;
    fn smb2_rmdir(c: *mut c_void, path: *const c_char) -> c_int;
    fn smb2_unlink(c: *mut c_void, path: *const c_char) -> c_int;
    fn smb2_rename(c: *mut c_void, from: *const c_char, to: *const c_char) -> c_int;
    fn smb2_get_max_read_size(c: *mut c_void) -> u32;
    fn smb2_get_max_write_size(c: *mut c_void) -> u32;
}

pub struct Smb {
    ctx: *mut c_void,
    base: String,
    connected: bool,
}

fn cs(s: &str) -> Res<CString> {
    CString::new(s).map_err(|_| NetErr::new("proto", "name contains a NUL byte"))
}

/// Maps libsmb2's error text (NT status names, socket errors) to a code.
fn classify(msg: &str, rc: c_int) -> &'static str {
    let m = msg.to_ascii_uppercase();
    // Samba maps an unknown user to guest, then refuses the share: a credentials problem.
    if m.contains("LOGON_FAILURE") || (m.contains("TREE CONNECT") && m.contains("ACCESS_DENIED")) || m.contains("ACCOUNT") || m.contains("PASSWORD") || m.contains("WRONG_PASSWORD") {
        "auth"
    } else if m.contains("BAD_NETWORK_NAME") {
        "noshare"
    } else if m.contains("TIMEOUT") || m.contains("TIMED OUT") || rc == -libc::ETIMEDOUT {
        "timeout"
    } else if m.contains("ACCESS_DENIED") || rc == -libc::EACCES {
        "denied"
    } else if m.contains("NOT_FOUND") || m.contains("NO_SUCH") || m.contains("OBJECT_PATH") || rc == -libc::ENOENT {
        "notfound"
    } else if m.contains("COLLISION") || rc == -libc::EEXIST {
        "exists"
    } else if m.contains("REFUSED") || m.contains("POLLHUP") || rc == -libc::ECONNREFUSED {
        "refused"
    } else if m.contains("GETADDRINFO") || m.contains("RESOLVE") || m.contains("UNREACH") || m.contains("INVALID ADDRESS") {
        "unreachable"
    } else if m.contains("SOCKET CONNECT FAILED") {
        // "Socket connect failed with <errno>": 111 refused, else (113 no route, ...) unreachable.
        if m.trim_end().ends_with(" 111") { "refused" } else { "unreachable" }
    } else if m.contains("DISK_FULL") || rc == -libc::ENOSPC {
        "nospace"
    } else {
        "proto"
    }
}

impl Smb {
    pub fn connect(s: &Server, password: &str) -> Res<Smb> {
        let (share, base) = split_share(&s.share);
        if share.is_empty() {
            return Err(NetErr::new("noshare", "no share name"));
        }
        let (domain, user) = match s.user.split_once('\\') {
            Some((d, u)) => (d.to_string(), u.to_string()),
            None => (String::new(), s.user.clone()),
        };
        // SAFETY: plain C calls on a context we own; strings outlive the calls.
        unsafe {
            let ctx = smb2_init_context();
            if ctx.is_null() {
                return Err(NetErr::new("io", "out of memory"));
            }
            let mut me = Smb { ctx, base, connected: false };
            smb2_set_timeout(ctx, 10);
            smb2_set_security_mode(ctx, SIGNING_ENABLED);
            smb2_set_authentication(ctx, SEC_NTLMSSP);
            let (cu, cp, cd) = (cs(&user)?, cs(password)?, cs(&domain)?);
            smb2_set_user(ctx, cu.as_ptr());
            smb2_set_password(ctx, cp.as_ptr());
            if !domain.is_empty() {
                smb2_set_domain(ctx, cd.as_ptr());
            }
            let (ch, csh) = (cs(s.host.trim())?, cs(&share)?);
            let rc = smb2_connect_share(ctx, ch.as_ptr(), csh.as_ptr(), cu.as_ptr());
            if rc < 0 {
                return Err(me.err(rc));
            }
            me.connected = true;
            Ok(me)
        }
    }

    /// The connected libsmb2 context (smb_shares.rs drives it asynchronously).
    pub fn ctx(&self) -> *mut c_void {
        self.ctx
    }

    pub fn err(&self, rc: c_int) -> NetErr {
        // SAFETY: smb2_get_error returns a string owned by the context.
        let msg = unsafe {
            let p = smb2_get_error(self.ctx);
            if p.is_null() { String::new() } else { CStr::from_ptr(p).to_string_lossy().into_owned() }
        };
        NetErr::new(classify(&msg, rc), if msg.is_empty() { format!("smb error {rc}") } else { msg })
    }

    /// "/a/b" inside the place -> "sub/a/b" inside the share (libsmb2 wants no leading slash).
    fn p(&self, path: &str) -> Res<CString> {
        let full = crate::remote::clean(&format!("{}/{}", self.base, path));
        cs(full.trim_start_matches('/'))
    }

    fn entry(name: String, st: &Stat64) -> Entry {
        Entry { name, dir: st.smb2_type == TYPE_DIRECTORY, size: st.smb2_size, mtime: st.smb2_mtime as i64 }
    }
}

impl Drop for Smb {
    fn drop(&mut self) {
        // SAFETY: ctx came from smb2_init_context and is destroyed once.
        unsafe {
            if self.connected {
                smb2_disconnect_share(self.ctx);
            }
            smb2_destroy_context(self.ctx);
        }
    }
}

impl Remote for Smb {
    fn list(&mut self, path: &str) -> Res<Vec<Entry>> {
        let cp = self.p(path)?;
        let mut out = Vec::new();
        // SAFETY: dir handle used only between opendir and closedir.
        unsafe {
            let d = smb2_opendir(self.ctx, cp.as_ptr());
            if d.is_null() {
                return Err(self.err(-libc::ENOENT));
            }
            loop {
                let e = smb2_readdir(self.ctx, d);
                if e.is_null() {
                    break;
                }
                let name = CStr::from_ptr((*e).name).to_string_lossy().into_owned();
                if name == "." || name == ".." {
                    continue;
                }
                out.push(Smb::entry(name, &(*e).st));
            }
            smb2_closedir(self.ctx, d);
        }
        Ok(out)
    }

    fn stat(&mut self, path: &str) -> Res<Option<Entry>> {
        let cp = self.p(path)?;
        // SAFETY: st is a plain out-parameter.
        let mut st: Stat64 = unsafe { std::mem::zeroed() };
        let rc = unsafe { smb2_stat(self.ctx, cp.as_ptr(), &mut st) };
        if rc < 0 {
            let e = self.err(rc);
            return if e.code == "notfound" { Ok(None) } else { Err(e) };
        }
        let name = path.rsplit('/').next().unwrap_or("").to_string();
        Ok(Some(Smb::entry(name, &st)))
    }

    fn read_from(&mut self, path: &str, offset: u64, sink: &mut dyn FnMut(&[u8]) -> Res<Flow>) -> Res<()> {
        let cp = self.p(path)?;
        // SAFETY: fh used only until smb2_close below.
        let fh = unsafe { smb2_open(self.ctx, cp.as_ptr(), libc::O_RDONLY) };
        if fh.is_null() {
            return Err(self.err(-libc::ENOENT));
        }
        let chunk = unsafe { smb2_get_max_read_size(self.ctx) }.clamp(64 * 1024, 1024 * 1024);
        let mut buf = vec![0u8; chunk as usize];
        let mut off = offset;
        let res = loop {
            let n = unsafe { smb2_pread(self.ctx, fh, buf.as_mut_ptr(), chunk, off) };
            if n < 0 {
                break Err(self.err(n));
            }
            if n == 0 {
                break Ok(());
            }
            off += n as u64;
            match sink(&buf[..n as usize]) {
                Ok(Flow::More) => {}
                Ok(Flow::Stop) => break Ok(()),
                Err(e) => break Err(e),
            }
        };
        unsafe { smb2_close(self.ctx, fh) };
        res
    }

    fn write_to(&mut self, path: &str, src: &mut dyn Read, tick: &mut dyn FnMut(u64) -> Res<()>) -> Res<()> {
        let cp = self.p(path)?;
        let fh = unsafe { smb2_open(self.ctx, cp.as_ptr(), libc::O_WRONLY | libc::O_CREAT | libc::O_TRUNC) };
        if fh.is_null() {
            return Err(self.err(-libc::EACCES));
        }
        let chunk = unsafe { smb2_get_max_write_size(self.ctx) }.clamp(64 * 1024, 1024 * 1024) as usize;
        let mut buf = vec![0u8; chunk];
        let mut off = 0u64;
        let res = loop {
            let n = match src.read(&mut buf) {
                Ok(0) => break Ok(()),
                Ok(n) => n,
                Err(e) if e.kind() == std::io::ErrorKind::Interrupted => continue,
                Err(e) => break Err(NetErr::io(&e)),
            };
            let mut done = 0usize;
            let mut failed = None;
            while done < n {
                let w = unsafe { smb2_pwrite(self.ctx, fh, buf[done..].as_ptr(), (n - done) as u32, off) };
                if w <= 0 {
                    failed = Some(self.err(if w == 0 { -libc::EIO } else { w }));
                    break;
                }
                done += w as usize;
                off += w as u64;
            }
            if let Some(e) = failed {
                break Err(e);
            }
            if let Err(e) = tick(off) {
                break Err(e);
            }
        };
        let rc = unsafe { smb2_close(self.ctx, fh) };
        if res.is_ok() && rc < 0 {
            return Err(self.err(rc));
        }
        res
    }

    fn mkdir(&mut self, path: &str) -> Res<()> {
        let cp = self.p(path)?;
        let rc = unsafe { smb2_mkdir(self.ctx, cp.as_ptr()) };
        if rc < 0 {
            return Err(self.err(rc));
        }
        Ok(())
    }

    fn remove(&mut self, path: &str) -> Res<()> {
        let cp = self.p(path)?;
        let dir = matches!(self.stat(path)?, Some(e) if e.dir);
        let rc = unsafe { if dir { smb2_rmdir(self.ctx, cp.as_ptr()) } else { smb2_unlink(self.ctx, cp.as_ptr()) } };
        if rc < 0 {
            return Err(self.err(rc));
        }
        Ok(())
    }

    fn rename(&mut self, from: &str, to: &str) -> Res<()> {
        let (a, b) = (self.p(from)?, self.p(to)?);
        let rc = unsafe { smb2_rename(self.ctx, a.as_ptr(), b.as_ptr()) };
        if rc < 0 {
            return Err(self.err(rc));
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::classify;
    #[test]
    fn errors() {
        assert_eq!(classify("smb2_service failed with : Socket connect failed with 113 ", -5), "unreachable");
        assert_eq!(classify("smb2_service failed with : Socket connect failed with 111 ", -5), "refused");
        assert_eq!(classify("Session setup failed with (0xc000006d) STATUS_LOGON_FAILURE", -5), "auth");
        assert_eq!(classify("Tree Connect failed with (0xc00000cc) STATUS_BAD_NETWORK_NAME. ", -5), "noshare");
    }
}
