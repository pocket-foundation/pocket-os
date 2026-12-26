// SPDX-License-Identifier: AGPL-3.0-only
//! `discover [--secs n]`: looks for SMB and FTP servers on the local network,
//! only when the user asks (Files -> network -> find on this network). Three
//! queries go out at the start and once more after 1.2 s, then the helper
//! listens until the deadline and exits:
//!   - mDNS PTR for _smb._tcp / _ftp._tcp (macOS, Avahi, most NAS; mdns.rs)
//!   - WS-Discovery Probe (Windows 10/11 with network discovery on, wsdd)
//!   - NetBIOS name query for "*" by broadcast (Samba, older Windows; netbios.rs)
//! Hosts found by WS-Discovery or NetBIOS get one unicast NBSTAT for their name.
//! Output, as found: `srv <proto> <ipv4> <port> <name> <kind>` (a host may be
//! printed again when its name or kind improves: the UI keys rows on proto + ip),
//! then `ok <count>`. Kind: mac / nas (mDNS model), windows (WS-Discovery,
//! unless its NBSTAT shows Samba's all-zero MAC: Linux runs wsdd too) or "".

use std::collections::HashMap;
use std::io::Read;
use std::net::{Ipv4Addr, SocketAddrV4, UdpSocket};
use std::os::unix::io::AsRawFd;
use std::time::{Duration, Instant};

use crate::netbios::{self, Reply};
use crate::out::{cancelled, emit};
use crate::remote::NetErr;
use crate::{mdns, xfer};

const WSD: (Ipv4Addr, u16) = (Ipv4Addr::new(239, 255, 255, 250), 3702);
/// How long a host found without a name waits for its NBSTAT answer.
const NAME_WAIT: Duration = Duration::from_millis(800);
const RESEND: Duration = Duration::from_millis(1200);

struct Row {
    proto: &'static str,
    ip: Ipv4Addr,
    port: u16,
    name: String,
    kind: &'static str,
    mdns: bool,
    since: Instant,
    shown: String,
}

#[derive(Default)]
struct Host {
    nb_name: String,
    asked: bool,
    answered: bool,
    samba: bool,
    wsd: bool,
}

#[derive(Default)]
struct State {
    rows: Vec<Row>,
    hosts: HashMap<Ipv4Addr, Host>,
}

impl State {
    fn row(&mut self, proto: &'static str, ip: Ipv4Addr, port: u16) -> &mut Row {
        let i = match self.rows.iter().position(|r| r.proto == proto && r.ip == ip) {
            Some(i) => i,
            None => {
                self.rows.push(Row { proto, ip, port, name: String::new(), kind: "", mdns: false, since: Instant::now(), shown: String::new() });
                self.rows.len() - 1
            }
        };
        &mut self.rows[i]
    }

    /// Prints rows that are new or changed. `all`: the deadline, print every row.
    fn flush(&mut self, all: bool) {
        let now = Instant::now();
        for r in &mut self.rows {
            let h = self.hosts.get(&r.ip);
            let nb = h.map(|h| h.nb_name.as_str()).unwrap_or("");
            let named = !r.name.is_empty() || !nb.is_empty() || h.map_or(false, |h| h.answered);
            if !(all || named || now.duration_since(r.since) >= NAME_WAIT) {
                continue;
            }
            let ip = r.ip.to_string();
            let name = if !r.name.is_empty() { r.name.as_str() } else if !nb.is_empty() { nb } else { ip.as_str() };
            let kind = if !r.kind.is_empty() { r.kind } else if !r.mdns && h.map_or(false, |h| h.wsd && !h.samba) { "windows" } else { "" };
            let port = r.port.to_string();
            let line = [r.proto, ip.as_str(), port.as_str(), name, kind].join("\t");
            if line != r.shown {
                emit(&["srv", r.proto, &ip, &port, name, kind]);
                r.shown = line;
            }
        }
    }

    /// Hosts that still need an NBSTAT for their name.
    fn to_ask(&mut self) -> Vec<Ipv4Addr> {
        let mut v = Vec::new();
        for (ip, h) in self.hosts.iter_mut() {
            if !h.asked {
                h.asked = true;
                v.push(*ip);
            }
        }
        v
    }
}

fn uuid() -> String {
    let mut b = [0u8; 16];
    let ok = std::fs::File::open("/dev/urandom").and_then(|mut f| f.read_exact(&mut b)).is_ok();
    if !ok {
        let t = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0);
        b = t.to_le_bytes();
    }
    let h: Vec<String> = b.iter().map(|x| format!("{x:02x}")).collect();
    format!("{}-{}-{}-{}-{}", h[..4].concat(), h[4..6].concat(), h[6..8].concat(), h[8..10].concat(), h[10..].concat())
}

fn probe() -> Vec<u8> {
    format!(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\
<soap:Envelope xmlns:soap=\"http://www.w3.org/2003/05/soap-envelope\" \
xmlns:wsa=\"http://schemas.xmlsoap.org/ws/2004/08/addressing\" \
xmlns:wsd=\"http://schemas.xmlsoap.org/ws/2005/04/discovery\" \
xmlns:wsdp=\"http://schemas.xmlsoap.org/ws/2006/02/devprof\">\
<soap:Header><wsa:To>urn:schemas-xmlsoap-org:ws:2005:04:discovery</wsa:To>\
<wsa:Action>http://schemas.xmlsoap.org/ws/2005/04/discovery/Probe</wsa:Action>\
<wsa:MessageID>urn:uuid:{}</wsa:MessageID></soap:Header>\
<soap:Body><wsd:Probe><wsd:Types>wsdp:Device</wsd:Types></wsd:Probe></soap:Body></soap:Envelope>",
        uuid()
    )
    .into_bytes()
}

/// A ProbeMatch from a computer (printers and other devices answer too).
fn wsd_computer(b: &[u8]) -> bool {
    let s = String::from_utf8_lossy(b);
    if !s.contains("ProbeMatch") {
        return false;
    }
    s.split("Types>").nth(1).map_or(false, |t| t.split("</").next().unwrap_or("").contains("Computer"))
}

fn socket() -> Result<UdpSocket, NetErr> {
    let s = UdpSocket::bind("0.0.0.0:0").map_err(|e| NetErr::io(&e))?;
    s.set_nonblocking(true).map_err(|e| NetErr::io(&e))?;
    Ok(s)
}

fn from_v4(a: std::net::SocketAddr) -> Option<Ipv4Addr> {
    match a {
        std::net::SocketAddr::V4(v) => Some(*v.ip()),
        _ => None,
    }
}

pub fn discover(secs: u64) -> i32 {
    let (md, ws, nb) = match (socket(), socket(), socket()) {
        (Ok(a), Ok(b), Ok(c)) => (a, b, c),
        (Err(e), _, _) | (_, Err(e), _) | (_, _, Err(e)) => return xfer::fatal(&e),
    };
    let _ = md.set_multicast_ttl_v4(255);
    let _ = nb.set_broadcast(true);
    let id = (std::process::id() & 0xFFFF) as u16;
    let (mq, wq, nq, ns) = (mdns::query(id), probe(), netbios::name_query(id), netbios::node_status(id));
    let bcast = netbios::broadcasts();
    let send = |first: bool| -> Option<std::io::Error> {
        let mut last = None;
        let mut sent = 0;
        let mut go = |s: &UdpSocket, b: &[u8], to: SocketAddrV4| match s.send_to(b, to) {
            Ok(_) => sent += 1,
            Err(e) => last = Some(e),
        };
        go(&md, &mq, SocketAddrV4::new(mdns::GROUP.0, mdns::GROUP.1));
        go(&ws, &wq, SocketAddrV4::new(WSD.0, WSD.1));
        for b in &bcast {
            go(&nb, &nq, SocketAddrV4::new(*b, netbios::PORT));
        }
        if first && sent == 0 {
            last.or_else(|| Some(std::io::Error::from_raw_os_error(libc::ENETUNREACH)))
        } else {
            None
        }
    };
    if let Some(e) = send(true) {
        let mut ne = NetErr::io(&e);
        if ne.code == "io" {
            ne.code = "unreachable";
        }
        return xfer::fatal(&ne);
    }
    let start = Instant::now();
    let deadline = start + Duration::from_secs(secs);
    let mut resent = false;
    let mut st = State::default();
    let mut buf = vec![0u8; 9000];
    loop {
        if cancelled() {
            return xfer::fatal(&NetErr::new("cancel", "cancelled"));
        }
        let now = Instant::now();
        if now >= deadline {
            break;
        }
        if !resent && now >= start + RESEND {
            resent = true;
            send(false);
        }
        let mut wait = deadline - now;
        if !resent {
            wait = wait.min(start + RESEND - now);
        }
        for r in st.rows.iter().filter(|r| r.shown.is_empty()) {
            wait = wait.min((r.since + NAME_WAIT).saturating_duration_since(now));
        }
        let mut fds = [md.as_raw_fd(), ws.as_raw_fd(), nb.as_raw_fd()].map(|fd| libc::pollfd { fd, events: libc::POLLIN, revents: 0 });
        let ms = wait.as_millis().clamp(1, 60_000) as libc::c_int;
        // SAFETY: fds is a valid array for the duration of the call.
        unsafe { libc::poll(fds.as_mut_ptr(), fds.len() as libc::nfds_t, ms) };
        while let Ok((n, from)) = md.recv_from(&mut buf) {
            let Some(src) = from_v4(from) else { continue };
            for f in mdns::answers(&buf[..n], src) {
                let r = st.row(f.proto, f.ip, f.port);
                r.port = f.port;
                r.mdns = true;
                if !f.name.is_empty() {
                    r.name = f.name;
                }
                if !f.kind.is_empty() {
                    r.kind = f.kind;
                }
            }
        }
        while let Ok((n, from)) = ws.recv_from(&mut buf) {
            if let Some(src) = from_v4(from).filter(|_| wsd_computer(&buf[..n])) {
                st.hosts.entry(src).or_default().wsd = true;
                st.row("smb", src, 445);
            }
        }
        while let Ok((n, from)) = nb.recv_from(&mut buf) {
            let Some(src) = from_v4(from) else { continue };
            match netbios::parse(&buf[..n]) {
                Some(Reply::Here) => {
                    st.hosts.entry(src).or_default();
                }
                Some(Reply::Status { name, server, samba }) => {
                    let h = st.hosts.entry(src).or_default();
                    h.answered = true;
                    h.samba = samba;
                    h.nb_name = name;
                    if server {
                        st.row("smb", src, 445);
                    }
                }
                None => {}
            }
        }
        for ip in st.to_ask() {
            let _ = nb.send_to(&ns, SocketAddrV4::new(ip, netbios::PORT));
        }
        st.flush(false);
    }
    st.flush(true);
    emit(&["ok", &st.rows.len().to_string()]);
    0
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn probe_match() {
        let pm = b"<s:Body><d:ProbeMatches><d:ProbeMatch><d:Types>wsdp:Device pub:Computer</d:Types></d:ProbeMatch></d:ProbeMatches>";
        assert!(wsd_computer(pm));
        let printer = b"<d:ProbeMatches><d:Types>wsdp:Device print:PrintDeviceType</d:Types></d:ProbeMatches>";
        assert!(!wsd_computer(printer));
        assert!(String::from_utf8(probe()).unwrap().contains("urn:uuid:"));
    }
}
