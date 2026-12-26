// SPDX-License-Identifier: AGPL-3.0-only
//! LAN address discovery via getifaddrs(3). The server binds to exactly one
//! private IPv4 address (never 0.0.0.0), so it is unreachable from other
//! interfaces such as a USB gadget or a public uplink.

use std::ffi::CStr;
use std::net::Ipv4Addr;

/// RFC 1918 private ranges plus IPv4 link-local. Anything else (public,
/// CGNAT, loopback) is not treated as a LAN.
pub fn is_lan(ip: Ipv4Addr) -> bool {
    let o = ip.octets();
    o[0] == 10 || (o[0] == 172 && (16..=31).contains(&o[1])) || (o[0] == 192 && o[1] == 168) || (o[0] == 169 && o[1] == 254)
}

/// All (interface, address) pairs that are up, IPv4 and on a LAN range.
pub fn lan_addrs() -> Vec<(String, Ipv4Addr)> {
    let mut out = Vec::new();
    let mut ifap: *mut libc::ifaddrs = std::ptr::null_mut();
    // SAFETY: getifaddrs allocates a list we free below; we only read it.
    unsafe {
        if libc::getifaddrs(&mut ifap) != 0 {
            return out;
        }
        let mut cur = ifap;
        while !cur.is_null() {
            let ifa = &*cur;
            cur = ifa.ifa_next;
            if ifa.ifa_addr.is_null() || (ifa.ifa_flags & libc::IFF_UP as u32) == 0 {
                continue;
            }
            if i32::from((*ifa.ifa_addr).sa_family) != libc::AF_INET {
                continue;
            }
            let sin = &*(ifa.ifa_addr as *const libc::sockaddr_in);
            let ip = Ipv4Addr::from(u32::from_be(sin.sin_addr.s_addr));
            if !is_lan(ip) {
                continue;
            }
            let name = CStr::from_ptr(ifa.ifa_name).to_string_lossy().into_owned();
            out.push((name, ip));
        }
        libc::freeifaddrs(ifap);
    }
    out
}

/// Pick the preferred interface if it has a LAN address, else the first LAN address.
pub fn pick(preferred: &str) -> Option<(String, Ipv4Addr)> {
    let all = lan_addrs();
    all.iter().find(|(n, _)| n == preferred).cloned().or_else(|| all.into_iter().next())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn lan_ranges() {
        for ok in ["10.0.0.1", "172.16.0.1", "172.31.255.1", "192.168.1.20", "169.254.3.4"] {
            assert!(is_lan(ok.parse().unwrap()), "{ok}");
        }
        for bad in ["8.8.8.8", "172.32.0.1", "127.0.0.1", "100.64.0.1", "0.0.0.0"] {
            assert!(!is_lan(bad.parse().unwrap()), "{bad}");
        }
    }
}
