// SPDX-License-Identifier: AGPL-3.0-only
//! Multicast DNS (RFC 6762) for `discover`: one PTR query for the SMB and FTP
//! service types, sent from an ephemeral port. That makes it a "legacy
//! unicast" query: responders (mDNSResponder, Avahi) answer straight to our
//! port, so port 5353 never has to be bound. Answers and additional records
//! (PTR, SRV, TXT, A) are read; anything else is skipped.

use std::net::Ipv4Addr;

pub const GROUP: (Ipv4Addr, u16) = (Ipv4Addr::new(224, 0, 0, 251), 5353);
pub const SERVICES: [(&str, &str); 2] = [("_smb._tcp.local", "smb"), ("_ftp._tcp.local", "ftp")];

const T_A: u16 = 1;
const T_PTR: u16 = 12;
const T_TXT: u16 = 16;
const T_SRV: u16 = 33;

pub fn query(id: u16) -> Vec<u8> {
    let mut q = Vec::with_capacity(80);
    q.extend_from_slice(&id.to_be_bytes());
    q.extend_from_slice(&[0, 0, 0, SERVICES.len() as u8, 0, 0, 0, 0, 0, 0]);
    for (name, _) in SERVICES {
        for label in name.split('.') {
            q.push(label.len() as u8);
            q.extend_from_slice(label.as_bytes());
        }
        q.push(0);
        q.extend_from_slice(&T_PTR.to_be_bytes());
        q.extend_from_slice(&0x8001u16.to_be_bytes()); // class IN, QU: answer by unicast
    }
    q
}

enum Rd {
    Ptr(Vec<String>),
    Srv(u16, Vec<String>),
    Txt(Vec<String>),
    A(Ipv4Addr),
}

struct Rr {
    name: Vec<String>,
    rd: Rd,
}

fn u16_at(b: &[u8], i: usize) -> Option<u16> {
    Some(u16::from_be_bytes([*b.get(i)?, *b.get(i + 1)?]))
}

/// Reads a (possibly compressed) name at `*pos`; moves `*pos` past it.
fn read_name(b: &[u8], pos: &mut usize) -> Option<Vec<String>> {
    let mut labels = Vec::new();
    let mut i = *pos;
    let mut jumped = false;
    for _ in 0..64 {
        let len = *b.get(i)? as usize;
        if len == 0 {
            if !jumped {
                *pos = i + 1;
            }
            return Some(labels);
        }
        if len & 0xC0 == 0xC0 {
            let ptr = (u16_at(b, i)? & 0x3FFF) as usize;
            if !jumped {
                *pos = i + 2;
            }
            jumped = true;
            i = ptr;
            continue;
        }
        let s = b.get(i + 1..i + 1 + len)?;
        labels.push(String::from_utf8_lossy(s).into_owned());
        i += 1 + len;
    }
    None
}

fn parse(b: &[u8]) -> Option<Vec<Rr>> {
    if b.len() < 12 || b[2] & 0x80 == 0 {
        return None; // not a response
    }
    let qd = u16_at(b, 4)? as usize;
    let rr = u16_at(b, 6)? as usize + u16_at(b, 8)? as usize + u16_at(b, 10)? as usize;
    let mut pos = 12;
    for _ in 0..qd {
        read_name(b, &mut pos)?;
        pos += 4;
    }
    let mut out = Vec::new();
    for _ in 0..rr {
        let name = read_name(b, &mut pos)?;
        let ty = u16_at(b, pos)?;
        let len = u16_at(b, pos + 8)? as usize;
        let start = pos + 10;
        let data = b.get(start..start + len)?;
        let mut p = start;
        let rd = match ty {
            T_PTR => Some(Rd::Ptr(read_name(b, &mut p)?)),
            T_SRV if len >= 7 => {
                p += 6;
                Some(Rd::Srv(u16_at(data, 4)?, read_name(b, &mut p)?))
            }
            T_TXT => {
                let (mut v, mut i) = (Vec::new(), 0);
                while i < data.len() {
                    let l = data[i] as usize;
                    v.push(String::from_utf8_lossy(data.get(i + 1..i + 1 + l).unwrap_or(&[])).into_owned());
                    i += 1 + l;
                }
                Some(Rd::Txt(v))
            }
            T_A if len == 4 => Some(Rd::A(Ipv4Addr::new(data[0], data[1], data[2], data[3]))),
            _ => None,
        };
        if let Some(rd) = rd {
            out.push(Rr { name, rd });
        }
        pos = start + len;
    }
    Some(out)
}

fn same(a: &[String], b: &[String]) -> bool {
    a.len() == b.len() && a.iter().zip(b).all(|(x, y)| x.eq_ignore_ascii_case(y))
}

fn ends_with(name: &[String], suffix: &str) -> bool {
    let s: Vec<&str> = suffix.split('.').collect();
    name.len() > s.len() && name[name.len() - s.len()..].iter().zip(&s).all(|(x, y)| x.eq_ignore_ascii_case(y))
}

/// "MacBookPro18,3" -> mac, a NAS vendor -> nas; Samba's own models are left out.
fn kind_of(model: &str) -> &'static str {
    let m = model.to_ascii_lowercase();
    if m.starts_with("macsamba") || m.starts_with("xserve") {
        ""
    } else if m.starts_with("mac") || m.starts_with("imac") {
        "mac"
    } else if ["synology", "qnap", "readynas", "truenas", "asustor", "terramaster", "timecapsule", "airport", "nas"].iter().any(|v| m.contains(v)) {
        "nas"
    } else {
        ""
    }
}

pub struct Found {
    pub proto: &'static str,
    pub ip: Ipv4Addr,
    pub port: u16,
    pub name: String,
    pub kind: &'static str,
}

/// Service instances in one response from `from`.
pub fn answers(b: &[u8], from: Ipv4Addr) -> Vec<Found> {
    let rrs = match parse(b) {
        Some(r) => r,
        None => return Vec::new(),
    };
    let mut model = String::new();
    for r in &rrs {
        if let Rd::Txt(v) = &r.rd {
            if let Some(m) = v.iter().find_map(|kv| kv.strip_prefix("model=")) {
                model = m.to_string();
            }
        }
    }
    let mut inst: Vec<Vec<String>> = Vec::new();
    for r in &rrs {
        let n = match &r.rd {
            Rd::Ptr(t) => t,
            Rd::Srv(..) => &r.name,
            _ => continue,
        };
        if SERVICES.iter().any(|(s, _)| ends_with(n, s)) && !inst.iter().any(|x| same(x, n)) {
            inst.push(n.clone());
        }
    }
    let mut out = Vec::new();
    for n in inst {
        let (svc, proto) = match SERVICES.iter().find(|(s, _)| ends_with(&n, s)) {
            Some(x) => *x,
            None => continue,
        };
        let mut port = if proto == "smb" { 445 } else { 21 };
        let mut ip = from;
        let srv = rrs.iter().find_map(|r| match &r.rd {
            Rd::Srv(p, t) if same(&r.name, &n) => Some((*p, t)),
            _ => None,
        });
        if let Some((p, target)) = srv {
            port = p;
            if let Some(a) = rrs.iter().find_map(|r| match r.rd {
                Rd::A(a) if same(&r.name, target) => Some(a),
                _ => None,
            }) {
                ip = a;
            }
        }
        let label_count = svc.split('.').count();
        let name = n[..n.len() - label_count].join(".");
        out.push(Found { proto, ip, port, name, kind: kind_of(&model) });
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn name(v: &mut Vec<u8>, n: &str) {
        for l in n.split('.') {
            v.push(l.len() as u8);
            v.extend_from_slice(l.as_bytes());
        }
        v.push(0);
    }

    fn rr(v: &mut Vec<u8>, n: &str, ty: u16, data: &[u8]) {
        name(v, n);
        v.extend_from_slice(&ty.to_be_bytes());
        v.extend_from_slice(&[0x80, 1, 0, 0, 0, 10]);
        v.extend_from_slice(&(data.len() as u16).to_be_bytes());
        v.extend_from_slice(data);
    }

    #[test]
    fn ptr_srv_a_txt() {
        let mut b = vec![0, 1, 0x84, 0, 0, 0, 0, 1, 0, 0, 0, 3];
        let mut ptr = Vec::new();
        name(&mut ptr, "Anna's Mac._smb._tcp.local");
        rr(&mut b, "_smb._tcp.local", T_PTR, &ptr);
        let mut srv = vec![0, 0, 0, 0, 0x01, 0xBD];
        name(&mut srv, "annas-mac.local");
        rr(&mut b, "Anna's Mac._smb._tcp.local", T_SRV, &srv);
        rr(&mut b, "annas-mac.local", T_A, &[192, 168, 1, 28]);
        let mut txt = vec![20];
        txt.extend_from_slice(b"model=MacBookPro18,3");
        rr(&mut b, "Anna's Mac._device-info._tcp.local", T_TXT, &txt);
        let f = answers(&b, Ipv4Addr::new(10, 0, 0, 1));
        assert_eq!(f.len(), 1);
        assert_eq!((f[0].proto, f[0].ip, f[0].port, f[0].name.as_str(), f[0].kind), ("smb", Ipv4Addr::new(192, 168, 1, 28), 445, "Anna's Mac", "mac"));
        assert_eq!(query(1).len(), 12 + 2 * (17 + 4));
    }
}
