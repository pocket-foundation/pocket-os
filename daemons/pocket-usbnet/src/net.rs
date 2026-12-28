// SPDX-License-Identifier: AGPL-3.0-only
//! Kernel `usb0` interface configuration and a tiny DHCP server for the host.
//! The CDC ECM function module creates/owns the netdev; we never create a TAP.

use crate::{HOST_IP, IFACE, IP};
use std::ffi::CString;
use std::fs;
use std::net::{IpAddr, Ipv4Addr, SocketAddrV4, UdpSocket};
use std::os::fd::AsRawFd;
use std::path::Path;
use std::time::Duration;

pub struct IfaceInfo {
    pub exists: bool,
    pub up: bool,
    pub carrier: bool,
    pub ip_ok: bool,
}

fn route_conflict(iface: &str) -> Result<(), String> {
    let txt = fs::read_to_string("/proc/net/route").unwrap_or_default();
    for (i, line) in txt.lines().enumerate() {
        if i == 0 {
            continue;
        }
        let f: Vec<&str> = line.split_whitespace().collect();
        if f.len() < 8 {
            continue;
        }
        // 192.168.7.0/24 in /proc/net/route is little-endian hex.
        if f[1] == "0007A8C0" && f[7] == "00FFFFFF" && f[0] != iface {
            return Err(format!(
                "address 192.168.7.2 conflicts with the existing network on {}",
                f[0]
            ));
        }
    }
    Ok(())
}

pub fn check_conflict() -> Result<(), String> {
    route_conflict(IFACE)
}

fn ip_run(args: &[&str]) -> Result<String, String> {
    let out = std::process::Command::new("/sbin/ip")
        .args(args)
        .output()
        .map_err(|e| format!("cannot run ip: {e}"))?;
    if !out.status.success() {
        let e = String::from_utf8_lossy(&out.stderr).trim().to_string();
        return Err(if e.is_empty() {
            format!("ip {} failed", args.join(" "))
        } else {
            e
        });
    }
    Ok(String::from_utf8_lossy(&out.stdout).trim().to_string())
}

pub fn configure_iface(iface: &str) -> Result<(), String> {
    route_conflict(iface)?;
    if !Path::new(&format!("/sys/class/net/{iface}")).exists() {
        return Err(format!("interface {iface} was not created by the USB gadget"));
    }
    // The kernel dev_addr/host_addr are already applied from configfs; keep
    // this idempotent so a retry after a partial setup still converges.
    let _ = ip_run(&["link", "set", "dev", iface, "address", "02:50:4f:4b:4f:53"]);
    // `ip addr add` fails with EEXIST on a retry after a partial setup; that
    // is fine as long as the address ends up assigned.
    if let Err(e) = ip_run(&["addr", "add", "192.168.7.2/24", "dev", iface]) {
        if !e.to_ascii_lowercase().contains("file exists") && !e.to_ascii_lowercase().contains("exists") {
            return Err(e);
        }
    }
    ip_run(&["link", "set", "dev", iface, "up"])?;
    Ok(())
}

/// Down and up: the kernel closes the USB endpoints and opens them again. The
/// address stays, open connections too, and the host sees no unplug.
pub fn restart_iface(iface: &str) -> Result<(), String> {
    let down = ip_run(&["link", "set", "dev", iface, "down"]);
    ip_run(&["link", "set", "dev", iface, "up"])?;
    down.map(|_| ())
}

fn has_ipv4(iface: &str, want: &str) -> bool {
    let mut out = false;
    unsafe {
        let mut ifap: *mut libc::ifaddrs = std::ptr::null_mut();
        if libc::getifaddrs(&mut ifap) != 0 {
            return false;
        }
        let mut cur = ifap;
        while !cur.is_null() {
            let ifa = &*cur;
            if !ifa.ifa_addr.is_null() && i32::from((*ifa.ifa_addr).sa_family) == libc::AF_INET {
                let name = std::ffi::CStr::from_ptr(ifa.ifa_name).to_string_lossy();
                if name == iface {
                    let sin = &*(ifa.ifa_addr as *const libc::sockaddr_in);
                    let ip = Ipv4Addr::from(u32::from_be(sin.sin_addr.s_addr));
                    if ip.to_string() == want {
                        out = true;
                        break;
                    }
                }
            }
            cur = ifa.ifa_next;
        }
        libc::freeifaddrs(ifap);
    }
    out
}

pub fn iface_info(iface: &str, ip: &str) -> IfaceInfo {
    let base = format!("/sys/class/net/{iface}");
    let exists = Path::new(&base).exists();
    if !exists {
        return IfaceInfo {
            exists: false,
            up: false,
            carrier: false,
            ip_ok: false,
        };
    }
    let oper = fs::read_to_string(format!("{base}/operstate")).unwrap_or_default();
    let carrier = fs::read_to_string(format!("{base}/carrier")).unwrap_or_default();
    let flags = fs::read_to_string(format!("{base}/flags")).unwrap_or_default();
    let up = oper.trim() == "up"
        || oper.trim() == "unknown"
        || flags
            .trim()
            .parse::<u32>()
            .map(|v| (v & 1) != 0)
            .unwrap_or(false);
    IfaceInfo {
        exists,
        up,
        carrier: carrier.trim() == "1",
        ip_ok: has_ipv4(iface, ip),
    }
}

/// True when a UDP socket is bound to port 67 (our DHCP server, or another).
pub fn dhcp_listening() -> bool {
    for path in ["/proc/net/udp", "/proc/net/udp6"] {
        let txt = match fs::read_to_string(path) {
            Ok(t) => t,
            Err(_) => continue,
        };
        for line in txt.lines().skip(1) {
            let f: Vec<&str> = line.split_whitespace().collect();
            if f.len() < 2 {
                continue;
            }
            if let Some(port) = f[1].split(':').nth(1) {
                if port.eq_ignore_ascii_case("0043") {
                    return true;
                }
            }
        }
    }
    false
}

// ---- DHCP server (static IPv4 for the host; device has its own static IP) ----

fn be32(ip: &str) -> [u8; 4] {
    ip.parse::<Ipv4Addr>().map(|a| a.octets()).unwrap_or([0, 0, 0, 0])
}

fn opt_slice<'a>(pkt: &'a [u8]) -> Option<&'a [u8]> {
    if pkt.len() < 240 {
        return None;
    }
    let mut i = 240usize;
    while i < pkt.len() {
        let code = pkt[i];
        if code == 255 {
            return None;
        }
        if code == 0 {
            i += 1;
            continue;
        }
        if i + 1 >= pkt.len() {
            return None;
        }
        let len = pkt[i + 1] as usize;
        if i + 2 + len > pkt.len() {
            return None;
        }
        if code == 53 && len == 1 {
            return Some(&pkt[i + 2..i + 3]);
        }
        i += 2 + len;
    }
    None
}

fn dhcp_reply(req: &[u8], msg_type: u8) -> Option<Vec<u8>> {
    if req.len() < 240 || req[0] != 1 || req[236..240] != [99, 130, 83, 99] {
        return None;
    }
    let mut out = vec![0u8; 300];
    out[0] = 2; // BOOTREPLY
    out[1] = 1; // ethernet
    out[2] = 6; // hlen
    out[3] = 0;
    out[4..8].copy_from_slice(&req[4..8]); // xid
    out[8..10].copy_from_slice(&req[8..10]); // secs
    // Broadcast replies when the client has no address yet (flag bit 0x8000).
    out[10] = 0x80;
    out[11] = 0x00;
    out[16..20].copy_from_slice(&be32(HOST_IP)); // yiaddr
    out[20..24].copy_from_slice(&be32(IP)); // siaddr (server next)
    out[28..34].copy_from_slice(&req[28..34]); // chaddr
    out[236..240].copy_from_slice(&[99, 130, 83, 99]);
    let mut o = 240usize;
    let push = |out: &mut Vec<u8>, o: &mut usize, code: u8, data: &[u8]| {
        if *o + 2 + data.len() < out.len() {
            out[*o] = code;
            out[*o + 1] = data.len() as u8;
            out[*o + 2..*o + 2 + data.len()].copy_from_slice(data);
            *o += 2 + data.len();
        }
    };
    push(&mut out, &mut o, 53, &[msg_type]);
    push(&mut out, &mut o, 54, &be32(IP));
    push(&mut out, &mut o, 1, &[255, 255, 255, 0]);
    push(&mut out, &mut o, 51, &offer_lease().to_be_bytes());
    push(&mut out, &mut o, 58, &1800u32.to_be_bytes());
    push(&mut out, &mut o, 59, &3150u32.to_be_bytes());
    // No router option: the host reaches 192.168.7.2 on the link directly
    // and keeps its normal internet default route (e.g. Wi-Fi).
    if o < out.len() {
        out[o] = 255;
    }
    Some(out)
}

fn offer_lease() -> u32 {
    3600
}

pub fn dhcp_loop() {
    let sock = match UdpSocket::bind("0.0.0.0:67") {
        Ok(s) => s,
        Err(e) => {
            eprintln!("[pocket-usbnet] dhcp bind :67 failed: {e}");
            return;
        }
    };
    let fd = sock.as_raw_fd();
    let one: libc::c_int = 1;
    unsafe {
        libc::setsockopt(
            fd,
            libc::SOL_SOCKET,
            libc::SO_BROADCAST,
            &one as *const _ as *const libc::c_void,
            std::mem::size_of_val(&one) as libc::socklen_t,
        );
        let ifname = CString::new(IFACE).unwrap();
        libc::setsockopt(
            fd,
            libc::SOL_SOCKET,
            libc::SO_BINDTODEVICE,
            ifname.as_ptr() as *const libc::c_void,
            (ifname.as_bytes().len() + 1) as libc::socklen_t,
        );
    }
    let mut buf = [0u8; 1500];
    loop {
        let (n, src) = match sock.recv_from(&mut buf) {
            Ok(v) => v,
            Err(e) => {
                let k = e.kind();
                if k == std::io::ErrorKind::WouldBlock
                    || k == std::io::ErrorKind::TimedOut
                    || k == std::io::ErrorKind::Interrupted
                {
                    continue;
                }
                std::thread::sleep(Duration::from_millis(100));
                continue;
            }
        };
        let pkt = &buf[..n];
        let mt = match opt_slice(pkt) {
            Some(v) => v[0],
            None => continue,
        };
        // Discover (1) -> Offer (2); Request (3) -> Ack (5). Ignore Release/Decline.
        if mt != 1 && mt != 3 {
            continue;
        }
        if mt == 3 {
            // If the client chose a different server, don't answer.
            let mut i = 240usize;
            let mut server_ok = true;
            while i + 1 < pkt.len() {
                let code = pkt[i];
                if code == 255 {
                    break;
                }
                if code == 0 {
                    i += 1;
                    continue;
                }
                if i + 2 > pkt.len() {
                    break;
                }
                let l = pkt[i + 1] as usize;
                if i + 2 + l > pkt.len() {
                    break;
                }
                if code == 54 && l == 4 {
                    let sid = [pkt[i + 2], pkt[i + 3], pkt[i + 4], pkt[i + 5]];
                    if sid != be32(IP) {
                        server_ok = false;
                    }
                }
                i += 2 + l;
            }
            if !server_ok {
                continue;
            }
        }
        let reply_type = if mt == 1 { 2u8 } else { 5u8 };
        if let Some(reply) = dhcp_reply(pkt, reply_type) {
            let dst = if src.ip().is_unspecified() {
                SocketAddrV4::new(Ipv4Addr::new(255, 255, 255, 255), 68)
            } else if let IpAddr::V4(v4) = src.ip() {
                SocketAddrV4::new(v4, 68)
            } else {
                SocketAddrV4::new(Ipv4Addr::new(255, 255, 255, 255), 68)
            };
            let _ = sock.send_to(&reply, dst);
        }
    }
}
