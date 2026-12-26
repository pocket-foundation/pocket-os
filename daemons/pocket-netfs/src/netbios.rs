// SPDX-License-Identifier: AGPL-3.0-only
//! NetBIOS name service (RFC 1002, UDP 137) for `discover`: a broadcast name
//! query for "*" finds Samba and older Windows hosts, and a node status query
//! (NBSTAT) sent to one address reads its computer name and whether it runs
//! the file server service (suffix 0x20).

use std::net::Ipv4Addr;

pub const PORT: u16 = 137;

/// "*" padded with NULs, first-level encoded ("CK" + 30 x "A").
fn star(q: &mut Vec<u8>) {
    q.push(32);
    let mut raw = [0u8; 16];
    raw[0] = b'*';
    for c in raw {
        q.push(b'A' + (c >> 4));
        q.push(b'A' + (c & 0x0F));
    }
    q.push(0);
}

fn packet(id: u16, flags: u16, qtype: u16) -> Vec<u8> {
    let mut q = Vec::with_capacity(50);
    q.extend_from_slice(&id.to_be_bytes());
    q.extend_from_slice(&flags.to_be_bytes());
    q.extend_from_slice(&[0, 1, 0, 0, 0, 0, 0, 0]);
    star(&mut q);
    q.extend_from_slice(&qtype.to_be_bytes());
    q.extend_from_slice(&1u16.to_be_bytes());
    q
}

/// Broadcast name query (recursion desired + broadcast) for "*".
pub fn name_query(id: u16) -> Vec<u8> {
    packet(id, 0x0110, 0x20)
}

/// Node status request (NBSTAT) for "*".
pub fn node_status(id: u16) -> Vec<u8> {
    packet(id, 0, 0x21)
}

pub enum Reply {
    /// Someone answered the name query: its address.
    Here,
    /// NBSTAT: computer name (may be empty), whether it serves files, and
    /// whether the unit id (MAC) is all zeros: Samba sends zeros, Windows its MAC.
    Status { name: String, server: bool, samba: bool },
}

fn skip_name(b: &[u8], mut i: usize) -> Option<usize> {
    loop {
        let l = *b.get(i)? as usize;
        if l == 0 {
            return Some(i + 1);
        }
        if l & 0xC0 == 0xC0 {
            return Some(i + 2);
        }
        i += 1 + l;
    }
}

pub fn parse(b: &[u8]) -> Option<Reply> {
    if b.len() < 12 || b[2] & 0x80 == 0 || u16::from_be_bytes([b[6], b[7]]) == 0 {
        return None; // not a positive response
    }
    let i = skip_name(b, 12)?;
    let ty = u16::from_be_bytes([*b.get(i)?, *b.get(i + 1)?]);
    if ty == 0x20 {
        return Some(Reply::Here);
    }
    if ty != 0x21 {
        return None;
    }
    let n = *b.get(i + 10)? as usize;
    let (mut name, mut server) = (String::new(), false);
    for k in 0..n {
        let e = b.get(i + 11 + k * 18..i + 11 + (k + 1) * 18)?;
        let group = e[16] & 0x80 != 0;
        let suffix = e[15];
        if group {
            continue;
        }
        if suffix == 0x20 {
            server = true;
        }
        if name.is_empty() && (suffix == 0x00 || suffix == 0x20) {
            name = String::from_utf8_lossy(&e[..15]).trim_end_matches([' ', '\0']).to_string();
        }
    }
    let unit = b.get(i + 11 + n * 18..i + 11 + n * 18 + 6);
    let samba = unit.map_or(false, |u| u.iter().all(|&x| x == 0));
    Some(Reply::Status { name, server, samba })
}

/// Subnet broadcast addresses of the IPv4 interfaces that are up (not loopback).
pub fn broadcasts() -> Vec<Ipv4Addr> {
    let mut out = Vec::new();
    // SAFETY: getifaddrs fills a list we only read and then free once.
    unsafe {
        let mut ifa: *mut libc::ifaddrs = std::ptr::null_mut();
        if libc::getifaddrs(&mut ifa) != 0 {
            return out;
        }
        let mut p = ifa;
        while !p.is_null() {
            let i = &*p;
            p = i.ifa_next;
            let up = i.ifa_flags & libc::IFF_UP as libc::c_uint != 0;
            let lo = i.ifa_flags & libc::IFF_LOOPBACK as libc::c_uint != 0;
            if !up || lo || i.ifa_addr.is_null() || i.ifa_netmask.is_null() {
                continue;
            }
            if (*i.ifa_addr).sa_family as libc::c_int != libc::AF_INET {
                continue;
            }
            let a = u32::from_be((*(i.ifa_addr as *const libc::sockaddr_in)).sin_addr.s_addr);
            let m = u32::from_be((*(i.ifa_netmask as *const libc::sockaddr_in)).sin_addr.s_addr);
            if m == 0 || a >> 24 == 169 {
                continue; // no subnet, or link-local
            }
            let b = Ipv4Addr::from(a | !m);
            if !out.contains(&b) {
                out.push(b);
            }
        }
        libc::freeifaddrs(ifa);
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn status() {
        let q = node_status(7);
        assert_eq!(q.len(), 50);
        assert_eq!(&q[13..15], b"CK");
        // A response: the question becomes the answer record (no question section).
        let mut r = q.clone();
        r[2] = 0x84;
        r[5] = 0;
        r[7] = 1;
        r.extend_from_slice(&[0, 0, 0, 0, 0, 0]); // ttl + rdlength (unchecked)
        r.push(2);
        let mut e = *b"BANANA         \x00\x04\x00";
        r.extend_from_slice(&e);
        e[15] = 0x20;
        r.extend_from_slice(&e);
        match parse(&r) {
            Some(Reply::Status { name, server, samba }) => assert_eq!((name.as_str(), server, samba), ("BANANA", true, false)),
            _ => panic!("no status"),
        }
    }
}
