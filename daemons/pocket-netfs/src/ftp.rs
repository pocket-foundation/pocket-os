// SPDX-License-Identifier: AGPL-3.0-only
//! Minimal FTP client (RFC 959 + EPSV/MLSD/SIZE/REST from RFC 2428 / 3659):
//! passive mode only, binary type, UTF-8 names. No TLS: plain FTP is for
//! home servers on the local network (the UI says so). Listing prefers MLSD and
//! falls back to a Unix-style LIST.

use std::io::{BufRead, BufReader, Read, Write};
use std::net::{IpAddr, Shutdown, SocketAddr, TcpStream, ToSocketAddrs};
use std::time::Duration;

use crate::conf::Server;
use crate::remote::{clean, split_host, Entry, Flow, NetErr, Remote, Res};

const CONNECT_TIMEOUT: Duration = Duration::from_secs(8);
const IO_TIMEOUT: Duration = Duration::from_secs(20);

pub struct Ftp {
    rd: BufReader<TcpStream>,
    wr: TcpStream,
    peer: IpAddr,
    base: String,
    mlsd: bool,
    epsv: bool,
}

fn net(e: std::io::Error) -> NetErr {
    NetErr::io(&e)
}

fn dial(addrs: &[SocketAddr]) -> Res<TcpStream> {
    let mut last = NetErr::new("unreachable", "no address");
    for a in addrs {
        match TcpStream::connect_timeout(a, CONNECT_TIMEOUT) {
            Ok(s) => {
                let _ = s.set_read_timeout(Some(IO_TIMEOUT));
                let _ = s.set_write_timeout(Some(IO_TIMEOUT));
                return Ok(s);
            }
            Err(e) => {
                last = NetErr::io(&e);
                if last.code == "io" || last.code == "timeout" {
                    last.code = "unreachable";
                }
            }
        }
    }
    Err(last)
}

impl Ftp {
    pub fn connect(s: &Server, password: &str) -> Res<Ftp> {
        let (host, port) = split_host(&s.host, 21);
        let addrs: Vec<SocketAddr> = (host.as_str(), port)
            .to_socket_addrs()
            .map_err(|e| NetErr::new("unreachable", format!("{host}: {e}")))?
            .collect();
        let ctrl = dial(&addrs)?;
        let peer = ctrl.peer_addr().map_err(net)?.ip();
        let wr = ctrl.try_clone().map_err(net)?;
        let mut me = Ftp { rd: BufReader::new(ctrl), wr, peer, base: clean(&s.share), mlsd: true, epsv: true };
        let (c, m) = me.reply()?;
        if c != 220 {
            return Err(NetErr::new("proto", format!("not an ftp server: {c} {m}")));
        }
        let user = if s.user.is_empty() { "anonymous" } else { s.user.as_str() };
        let (c, m) = me.cmd(&format!("USER {user}"))?;
        let (c, m) = if c == 331 || c == 332 {
            let pw = if password.is_empty() && user == "anonymous" { "pocketos@" } else { password };
            me.cmd(&format!("PASS {pw}"))?
        } else {
            (c, m)
        };
        if c == 530 || (c != 230 && c != 202) {
            return Err(NetErr::new("auth", format!("{c} {m}")));
        }
        let _ = me.cmd("OPTS UTF8 ON");
        let share = s.share.trim();
        if !share.starts_with('/') {
            // No folder, or a relative one: it starts at the login folder
            // (servers without a chroot would otherwise show their whole
            // filesystem). "/srv/media" stays absolute.
            let (c, m) = me.cmd("PWD")?;
            if c == 257 {
                if let Some(q) = m.split('"').nth(1) {
                    me.base = clean(&format!("{q}/{share}"));
                }
            }
        }
        let (c, m) = me.cmd("TYPE I")?;
        if c / 100 != 2 {
            return Err(NetErr::new("proto", format!("{c} {m}")));
        }
        Ok(me)
    }

    fn reply(&mut self) -> Res<(u32, String)> {
        let mut raw = Vec::new();
        let mut first: Option<u32> = None;
        let mut text = String::new();
        loop {
            raw.clear();
            let n = self.rd.read_until(b'\n', &mut raw).map_err(net)?;
            if n == 0 {
                return Err(NetErr::new("lost", "the server closed the connection"));
            }
            let line = String::from_utf8_lossy(&raw); // banners are not always UTF-8
            let l = line.trim_end();
            if l.len() < 3 {
                continue;
            }
            let code: Option<u32> = l.get(..3).and_then(|c| c.parse().ok());
            if first.is_none() {
                first = code;
                text = l.get(4..).unwrap_or("").to_string();
            }
            // Last line of a reply: "NNN " (multi-line replies start with "NNN-").
            if code.is_some() && code == first && l.as_bytes().get(3) != Some(&b'-') {
                return Ok((first.unwrap_or(0), text));
            }
        }
    }

    fn cmd(&mut self, c: &str) -> Res<(u32, String)> {
        self.wr.write_all(format!("{c}\r\n").as_bytes()).map_err(net)?;
        self.reply()
    }

    fn full(&self, path: &str) -> String {
        clean(&format!("{}/{}", self.base, path))
    }

    fn data(&mut self) -> Res<TcpStream> {
        if self.epsv {
            let (c, m) = self.cmd("EPSV")?;
            if c == 229 {
                let port = m.split('|').filter_map(|x| x.parse::<u16>().ok()).next();
                if let Some(p) = port {
                    return dial(&[SocketAddr::new(self.peer, p)]);
                }
            }
            self.epsv = false;
        }
        let (c, m) = self.cmd("PASV")?;
        if c != 227 {
            return Err(NetErr::new("proto", format!("passive mode refused: {c} {m}")));
        }
        let inner = m.split('(').nth(1).and_then(|x| x.split(')').next()).unwrap_or("");
        let nums: Vec<u16> = inner.split(',').filter_map(|x| x.trim().parse().ok()).collect();
        if nums.len() != 6 {
            return Err(NetErr::new("proto", format!("bad passive reply: {m}")));
        }
        // The address in the reply is ignored (NAT / container setups send a private one).
        dial(&[SocketAddr::new(self.peer, nums[4] * 256 + nums[5])])
    }

    /// Opens a data connection for `c`; Ok(None) on a 5xx reply.
    fn transfer(&mut self, c: &str) -> Res<Option<(TcpStream, u32, String)>> {
        let d = self.data()?;
        let (code, m) = self.cmd(c)?;
        if code == 125 || code == 150 {
            return Ok(Some((d, code, m)));
        }
        if code / 100 == 5 {
            return Ok(None);
        }
        Err(NetErr::new("proto", format!("{code} {m}")))
    }

    fn done(&mut self) -> Res<()> {
        let (c, m) = self.reply()?;
        if c / 100 != 2 {
            return Err(NetErr::new(if c == 552 { "nospace" } else { "proto" }, format!("{c} {m}")));
        }
        Ok(())
    }

    fn read_listing(&mut self, verb: &str, path: &str) -> Res<Option<String>> {
        let Some((mut d, _, _)) = self.transfer(&format!("{verb} {path}"))? else { return Ok(None) };
        let mut buf = Vec::new();
        d.read_to_end(&mut buf).map_err(net)?;
        drop(d);
        self.done()?;
        Ok(Some(String::from_utf8_lossy(&buf).into_owned()))
    }

    fn code_for(c: u32) -> &'static str {
        match c {
            530 | 532 => "auth",
            550 => "notfound",
            552 => "nospace",
            553 => "denied",
            _ => "proto",
        }
    }
}

fn parse_mlsd(text: &str) -> Vec<Entry> {
    let mut out = Vec::new();
    for l in text.lines() {
        let Some((facts, name)) = l.split_once(' ') else { continue };
        let mut e = Entry { name: name.to_string(), dir: false, size: 0, mtime: 0 };
        let mut kind = String::new();
        for f in facts.split(';') {
            let Some((k, v)) = f.split_once('=') else { continue };
            match k.to_ascii_lowercase().as_str() {
                "type" => kind = v.to_ascii_lowercase(),
                "size" => e.size = v.parse().unwrap_or(0),
                "modify" => e.mtime = parse_mdtm(v),
                _ => {}
            }
        }
        if kind == "cdir" || kind == "pdir" || name == "." || name == ".." {
            continue;
        }
        e.dir = kind == "dir";
        out.push(e);
    }
    out
}

/// YYYYMMDDHHMMSS (UTC) -> Unix seconds.
fn parse_mdtm(v: &str) -> i64 {
    let n = |a: usize, b: usize| v.get(a..b).and_then(|x| x.parse::<i64>().ok()).unwrap_or(0);
    if v.len() < 14 {
        return 0;
    }
    let (y, mo, d) = (n(0, 4), n(4, 6), n(6, 8));
    // Days from civil (Howard Hinnant's algorithm).
    let y2 = if mo <= 2 { y - 1 } else { y };
    let era = y2.div_euclid(400);
    let yoe = y2 - era * 400;
    let doy = (153 * (if mo > 2 { mo - 3 } else { mo + 9 }) + 2) / 5 + d - 1;
    let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    let days = era * 146_097 + doe - 719_468;
    days * 86400 + n(8, 10) * 3600 + n(10, 12) * 60 + n(12, 14)
}

/// "Jan" "01" "12:00" | "2020" -> Unix seconds (UTC; a time means the last 12 months).
fn list_time(mon: &str, day: &str, yt: &str) -> i64 {
    const M: [&str; 12] = ["jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"];
    let Some(mi) = M.iter().position(|m| mon.eq_ignore_ascii_case(m)) else { return 0 };
    let d: i64 = day.parse().unwrap_or(1);
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|x| x.as_secs() as i64).unwrap_or(0);
    let (year, hh, mm) = match yt.split_once(':') {
        Some((h, m)) => (1970 + now / 31_556_952, h.parse().unwrap_or(0), m.parse().unwrap_or(0)),
        None => (yt.parse().unwrap_or(1970), 0, 0),
    };
    let stamp = |y: i64| parse_mdtm(&format!("{y:04}{:02}{d:02}{hh:02}{mm:02}00", mi + 1));
    let t = stamp(year);
    if yt.contains(':') && t > now + 86_400 {
        stamp(year - 1)
    } else {
        t
    }
}

/// "drwxr-xr-x 2 user group 4096 Jan 01 12:00 name with spaces"
fn parse_list(text: &str) -> Vec<Entry> {
    let mut out = Vec::new();
    for l in text.lines() {
        let f: Vec<&str> = l.split_whitespace().collect();
        if f.len() < 9 || !matches!(l.as_bytes().first(), Some(b'd') | Some(b'-') | Some(b'l')) {
            continue;
        }
        // The name starts after the 8th field; keep its inner spaces.
        let mut idx = 0usize;
        let mut seen = 0;
        let bytes = l.as_bytes();
        while idx < bytes.len() && seen < 8 {
            while idx < bytes.len() && bytes[idx] == b' ' {
                idx += 1;
            }
            while idx < bytes.len() && bytes[idx] != b' ' {
                idx += 1;
            }
            seen += 1;
        }
        let mut name = l[idx..].trim_start_matches(' ').to_string();
        if l.starts_with('l') {
            if let Some((a, _)) = name.split_once(" -> ") {
                name = a.to_string();
            }
        }
        if name.is_empty() || name == "." || name == ".." {
            continue;
        }
        let mtime = list_time(f[5], f[6], f[7]);
        out.push(Entry { name, dir: l.starts_with('d'), size: f[4].parse().unwrap_or(0), mtime });
    }
    out
}

impl Remote for Ftp {
    fn list(&mut self, path: &str) -> Res<Vec<Entry>> {
        let p = self.full(path);
        if self.mlsd {
            if let Some(t) = self.read_listing("MLSD", &p)? {
                return Ok(parse_mlsd(&t));
            }
            // 500/502: no MLSD. 550: no folder; LIST tells which.
            self.mlsd = false;
        }
        // Many servers want CWD + bare LIST for names with spaces.
        let (c, m) = self.cmd(&format!("CWD {p}"))?;
        if c / 100 != 2 {
            return Err(NetErr::new(Ftp::code_for(c), format!("{c} {m}")));
        }
        match self.read_listing("LIST", "-a")? {
            Some(t) => Ok(parse_list(&t)),
            None => Err(NetErr::new("proto", "the server refused to list this folder")),
        }
    }

    fn stat(&mut self, path: &str) -> Res<Option<Entry>> {
        let p = self.full(path);
        let name = p.rsplit('/').next().unwrap_or("").to_string();
        if p == "/" {
            return Ok(Some(Entry { name, dir: true, size: 0, mtime: 0 }));
        }
        let (c, m) = self.cmd(&format!("SIZE {p}"))?;
        if c == 213 {
            let size = m.trim().parse().unwrap_or(0);
            return Ok(Some(Entry { name, dir: false, size, mtime: 0 }));
        }
        let (c, _) = self.cmd(&format!("CWD {p}"))?;
        if c / 100 == 2 {
            return Ok(Some(Entry { name, dir: true, size: 0, mtime: 0 }));
        }
        // Some servers refuse SIZE in ASCII or for big files: look in the parent listing.
        let parent = match p.rfind('/') {
            Some(0) | None => "/".to_string(),
            Some(i) => p[..i].to_string(),
        };
        let base = std::mem::take(&mut self.base);
        let found = self.list(&parent).map(|v| v.into_iter().find(|e| e.name == name));
        self.base = base;
        Ok(found.unwrap_or(None))
    }

    fn read_from(&mut self, path: &str, offset: u64, sink: &mut dyn FnMut(&[u8]) -> Res<Flow>) -> Res<()> {
        let p = self.full(path);
        if offset > 0 {
            let (c, m) = self.cmd(&format!("REST {offset}"))?;
            if c != 350 {
                return Err(NetErr::new("proto", format!("the server can't resume: {c} {m}")));
            }
        }
        let Some((mut d, _, _)) = self.transfer(&format!("RETR {p}"))? else {
            return Err(NetErr::new("notfound", format!("can't open {p}")));
        };
        let mut buf = vec![0u8; 256 * 1024];
        let mut stopped = false;
        loop {
            let n = match d.read(&mut buf) {
                Ok(0) => break,
                Ok(n) => n,
                Err(e) if e.kind() == std::io::ErrorKind::Interrupted => continue,
                Err(e) => return Err(net(e)),
            };
            match sink(&buf[..n])? {
                Flow::More => {}
                Flow::Stop => {
                    stopped = true;
                    break;
                }
            }
        }
        if stopped {
            // Abort the rest: close the data side, then ABOR (426 + 226 or just 226).
            let _ = d.shutdown(Shutdown::Both);
            drop(d);
            let _ = self.wr.write_all(b"ABOR\r\n");
            let _ = self.reply();
            let _ = self.wr.set_read_timeout(Some(Duration::from_millis(500)));
            let _ = self.reply();
            let _ = self.wr.set_read_timeout(Some(IO_TIMEOUT));
            return Ok(());
        }
        drop(d);
        self.done()
    }

    fn write_to(&mut self, path: &str, src: &mut dyn Read, tick: &mut dyn FnMut(u64) -> Res<()>) -> Res<()> {
        let p = self.full(path);
        let Some((mut d, _, _)) = self.transfer(&format!("STOR {p}"))? else {
            return Err(NetErr::new("denied", format!("the server refused to save {p}")));
        };
        let mut buf = vec![0u8; 256 * 1024];
        let mut total = 0u64;
        loop {
            let n = match src.read(&mut buf) {
                Ok(0) => break,
                Ok(n) => n,
                Err(e) if e.kind() == std::io::ErrorKind::Interrupted => continue,
                Err(e) => return Err(NetErr::io(&e)),
            };
            d.write_all(&buf[..n]).map_err(net)?;
            total += n as u64;
            tick(total)?;
        }
        let _ = d.shutdown(Shutdown::Write);
        drop(d);
        self.done()
    }

    fn mkdir(&mut self, path: &str) -> Res<()> {
        let p = self.full(path);
        let (c, m) = self.cmd(&format!("MKD {p}"))?;
        if c == 257 || c / 100 == 2 {
            return Ok(());
        }
        Err(NetErr::new(if c == 550 { "exists" } else { Ftp::code_for(c) }, format!("{c} {m}")))
    }

    fn remove(&mut self, path: &str) -> Res<()> {
        let p = self.full(path);
        let (c, _) = self.cmd(&format!("DELE {p}"))?;
        if c / 100 == 2 {
            return Ok(());
        }
        let (c, m) = self.cmd(&format!("RMD {p}"))?;
        if c / 100 == 2 {
            return Ok(());
        }
        Err(NetErr::new(Ftp::code_for(c), format!("{c} {m}")))
    }

    fn rename(&mut self, from: &str, to: &str) -> Res<()> {
        let (a, b) = (self.full(from), self.full(to));
        let (c, m) = self.cmd(&format!("RNFR {a}"))?;
        if c != 350 {
            return Err(NetErr::new(Ftp::code_for(c), format!("{c} {m}")));
        }
        let (c, m) = self.cmd(&format!("RNTO {b}"))?;
        if c / 100 != 2 {
            return Err(NetErr::new(Ftp::code_for(c), format!("{c} {m}")));
        }
        Ok(())
    }
}

impl Drop for Ftp {
    fn drop(&mut self) {
        let _ = self.wr.set_read_timeout(Some(Duration::from_millis(300)));
        let _ = self.wr.write_all(b"QUIT\r\n");
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn listings() {
        let m = parse_mlsd("type=cdir; .\r\ntype=dir;modify=20240102030405; Music\r\ntype=file;size=42;modify=19700101000010; a b.mp3\r\n");
        assert_eq!(m.len(), 2);
        assert!(m[0].dir && m[0].name == "Music");
        assert_eq!(m[1].size, 42);
        assert_eq!(m[1].mtime, 10);
        assert_eq!(m[1].name, "a b.mp3");
        let l = parse_list("drwxr-xr-x    2 0  0   4096 Jan 01 12:00 My Music\n-rw-r--r--  1 0 0 1234 Feb  3  2020 song  1.mp3\n");
        assert_eq!(l.len(), 2);
        assert_eq!(l[0].name, "My Music");
        assert_eq!(l[1].name, "song  1.mp3");
        assert_eq!(l[1].size, 1234);
        assert_eq!(parse_mdtm("20240102030405"), 1_704_164_645);
        assert_eq!(list_time("Feb", "3", "2020"), 1_580_688_000);
    }
}
