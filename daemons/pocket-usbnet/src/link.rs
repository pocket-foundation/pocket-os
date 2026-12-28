// SPDX-License-Identifier: AGPL-3.0-only
//! Is the USB network link really alive? After the computer slept, the vendor
//! USB driver can stand still: the port says "configured", the host sees the
//! handheld, but no data moves either way until the cable is pulled (caught
//! live 2026-12-28; the network side down and up again cured it). So on a
//! quiet link the host is asked for its address (ARP). When it answered before
//! and no longer does, the network side is restarted, and again the moment the
//! controller shows that the computer woke up. Only when that does not help is
//! the gadget detached and attached, like pulling the cable.

use crate::{HOST_IP, IFACE, IP};
use std::fs;
use std::net::Ipv4Addr;
use std::time::{Duration, Instant};

const QUIET: Duration = Duration::from_secs(10); // nothing came in: time to ask
const PROBES: u32 = 4; // one on each pass (2 s) before it counts as dead
const AGAIN: Duration = Duration::from_secs(4); // the computer is awake: time an answer gets
const ASLEEP: Duration = Duration::from_secs(60); // no sign of it: try now and then
const REPLUG: Duration = Duration::from_secs(120); // between two re-attaches
const TRIES: u32 = 3; // restarts with an awake computer before a re-attach

#[derive(Debug, PartialEq, Clone, Copy)]
pub enum Act {
    Nothing,
    Ask,
    /// Network side down and up. True: the computer is awake, worth a log line.
    Restart(bool),
    Reattach,
}

#[derive(Default)]
pub struct Link {
    seen: Option<(u64, Instant)>, // packets in, and when that last changed
    asked: u32,
    answers: bool, // this host has the address we ask for: it answered, or talked to us
    tried: Option<Instant>,
    irq: Option<u64>, // controller interrupts, counted from the pass after a try
    awake: u32,       // restarts with an awake computer since the last sign of life
    replug: Option<Instant>,
}

impl Link {
    pub fn unplugged(&mut self) {
        *self = Link::default();
    }

    pub fn tick(&mut self, now: Instant, rx: u64, irq: u64, known: bool) -> Act {
        let quiet = match self.seen {
            Some((n, at)) if n == rx => now.duration_since(at),
            _ => {
                let answers = self.answers || known || (self.asked > 0 && self.seen.is_some());
                *self = Link { seen: Some((rx, now)), answers, replug: self.replug, ..Link::default() };
                return Act::Nothing;
            }
        };
        if quiet < QUIET {
            return Act::Nothing;
        }
        if self.asked < PROBES {
            self.asked += 1;
            return Act::Ask;
        }
        if !self.answers {
            // A host without an address on this link: leave it alone, ask again later.
            self.seen = Some((rx, now));
            self.asked = 0;
            return Act::Nothing;
        }
        let Some(tried) = self.tried else {
            self.tried = Some(now);
            return Act::Restart(false);
        };
        let since = now.duration_since(tried);
        let awake = *self.irq.get_or_insert(irq) != irq;
        if since < if awake { AGAIN } else { ASLEEP } {
            return if since < QUIET { Act::Ask } else { Act::Nothing };
        }
        self.tried = Some(now);
        self.irq = None;
        self.awake += awake as u32;
        if awake && self.awake > TRIES && self.replug.map_or(true, |t| now.duration_since(t) >= REPLUG) {
            self.awake = 0;
            self.replug = Some(now);
            return Act::Reattach;
        }
        Act::Restart(awake)
    }
}

pub fn packets_in() -> Option<u64> {
    fs::read_to_string(format!("/sys/class/net/{IFACE}/statistics/rx_packets")).ok()?.trim().parse().ok()
}

/// Interrupts of the USB device controller: they move when the computer talks to the port.
pub fn interrupts() -> u64 {
    count(&fs::read_to_string("/proc/interrupts").unwrap_or_default())
}

fn count(text: &str) -> u64 {
    let cpus = text.lines().next().map_or(0, |l| l.split_whitespace().count());
    let line = text.lines().find(|l| l.trim_end().ends_with("_udc"));
    line.map_or(0, |l| l.split_whitespace().skip(1).take(cpus).filter_map(|n| n.parse::<u64>().ok()).sum())
}

/// The kernel has the host's hardware address: they have talked over this link.
pub fn host_known() -> bool {
    fs::read_to_string("/proc/net/arp").unwrap_or_default().lines().any(|l| {
        let f: Vec<&str> = l.split_whitespace().collect();
        f.len() >= 6 && f[0] == HOST_IP && f[2] == "0x2" && f[5] == IFACE
    })
}

fn arp(mac: [u8; 6], from: Ipv4Addr, to: Ipv4Addr) -> [u8; 42] {
    let mut p = [0u8; 42];
    p[..6].fill(0xff);
    p[6..12].copy_from_slice(&mac);
    p[12..22].copy_from_slice(&[8, 6, 0, 1, 8, 0, 6, 4, 0, 1]); // ARP, Ethernet, IPv4, "who has"
    p[22..28].copy_from_slice(&mac);
    p[28..32].copy_from_slice(&from.octets());
    p[38..42].copy_from_slice(&to.octets());
    p
}

/// "Who has 192.168.7.1?" straight onto usb0. Errors don't matter: no answer is no answer.
pub fn ask_host() {
    let base = format!("/sys/class/net/{IFACE}");
    let text = fs::read_to_string(format!("{base}/address")).unwrap_or_default();
    let mac: Vec<u8> = text.trim().split(':').filter_map(|h| u8::from_str_radix(h, 16).ok()).collect();
    let index = fs::read_to_string(format!("{base}/ifindex")).ok().and_then(|s| s.trim().parse::<i32>().ok());
    let (Ok(mac), Some(index), Ok(from), Ok(to)) = (<[u8; 6]>::try_from(mac), index, IP.parse(), HOST_IP.parse()) else {
        return;
    };
    let p = arp(mac, from, to);
    unsafe {
        let fd = libc::socket(libc::AF_PACKET, libc::SOCK_RAW | libc::SOCK_CLOEXEC | libc::SOCK_NONBLOCK, 0);
        if fd < 0 {
            return;
        }
        let mut sa: libc::sockaddr_ll = std::mem::zeroed();
        sa.sll_family = libc::AF_PACKET as u16;
        sa.sll_ifindex = index;
        sa.sll_halen = 6;
        sa.sll_addr[..6].fill(0xff);
        libc::sendto(fd, p.as_ptr() as *const libc::c_void, p.len(), 0,
            &sa as *const _ as *const libc::sockaddr, std::mem::size_of_val(&sa) as libc::socklen_t);
        libc::close(fd);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A made-up computer and cable; one pass every 2 s.
    #[derive(Default)]
    struct World { rx: u64, irq: u64, stuck: bool, asleep: bool, needs_replug: bool, no_address: bool, busy: bool }

    fn play(l: &mut Link, secs: u64, w: &mut World, mut at: impl FnMut(u64, &mut World)) -> Vec<(u64, Act)> {
        let t0 = Instant::now();
        let mut log = vec![];
        for s in (0..secs).step_by(2) {
            at(s, w);
            if w.busy && !w.stuck && !w.asleep { w.rx += 1; w.irq += 1; }
            let act = l.tick(t0 + Duration::from_secs(s), w.rx, w.irq, w.busy);
            match act {
                Act::Restart(_) if !w.needs_replug && !w.asleep => w.stuck = false,
                Act::Reattach => w.stuck = false,
                _ => {}
            }
            if act != Act::Nothing && !w.stuck && !w.asleep && !w.no_address { w.rx += 1; w.irq += 1; }
            if !matches!(act, Act::Nothing | Act::Ask) { log.push((s, act)); }
        }
        log
    }

    #[test]
    fn a_quiet_link_that_answers_is_left_alone() {
        let mut l = Link::default();
        assert!(play(&mut l, 3600, &mut World::default(), |_, _| {}).is_empty());
        assert!(l.answers);
    }

    #[test]
    fn a_dead_link_is_mended_within_half_a_minute_and_only_once() {
        for busy in [false, true] {
            let log = play(&mut Link::default(), 600, &mut World { busy, ..World::default() }, |s, w| if s == 100 { w.stuck = true });
            assert_eq!(log.len(), 1, "{log:?}");
            assert!(log[0].0 > 100 && log[0].0 <= 130, "{log:?}");
        }
    }

    #[test]
    fn dead_after_sleep_is_mended_seconds_after_waking() {
        let mut w = World::default();
        let log = play(&mut Link::default(), 8000, &mut w, |s, w| match s {
            100 => { w.asleep = true; w.stuck = true; }
            7210 => { w.asleep = false; w.stuck = true; w.irq += 4; }
            _ => {}
        });
        assert!(!w.stuck);
        let last = log.last().unwrap();
        assert!(last.0 >= 7210 && last.0 <= 7216, "{last:?}");
        assert!(log.iter().all(|e| e.1 != Act::Reattach), "a sleeping computer is never woken");
    }

    #[test]
    fn a_replug_only_when_a_restart_does_not_help() {
        let mut w = World { needs_replug: true, ..World::default() };
        let log = play(&mut Link::default(), 600, &mut w, |s, w| {
            if s == 100 { w.stuck = true; }
            if s > 100 { w.irq += 1; }
        });
        assert_eq!(log.iter().filter(|e| e.1 == Act::Reattach).count(), 1, "{log:?}");
        assert_eq!(log.last().unwrap().1, Act::Reattach);
        assert!(log.last().unwrap().0 <= 160, "{log:?}");
    }

    #[test]
    fn a_host_without_an_address_is_left_alone() {
        let mut w = World { no_address: true, ..World::default() };
        assert!(play(&mut Link::default(), 3600, &mut w, |_, w| w.irq += 1).is_empty());
    }

    #[test]
    fn counts_only_the_device_controller() {
        let t = "           CPU0       CPU1\n354:  1126083  7  wakeupgen  32 Level     sunxi_usb_udc\n357: 9 0 wakeupgen 33 Level ehci_hcd:usb1\n";
        assert_eq!(count(t), 1126090);
        assert_eq!(count(""), 0);
    }

    #[test]
    fn the_question_is_a_valid_arp_packet() {
        let p = arp([2, 0x50, 0x4f, 0x4b, 0x4f, 0x53], IP.parse().unwrap(), HOST_IP.parse().unwrap());
        assert_eq!(&p[12..14], &[8, 6]);
        assert_eq!(&p[28..32], &[192, 168, 7, 2]);
        assert_eq!(&p[32..38], &[0; 6]);
        assert_eq!(&p[38..], &[192, 168, 7, 1]);
    }
}
