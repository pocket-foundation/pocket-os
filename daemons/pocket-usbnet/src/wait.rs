// SPDX-License-Identifier: AGPL-3.0-only
//! Sleeping until something happens: a stop signal, a kernel device event
//! (cable in or out), or the timeout. Lets the daemon rest without a cable.

use std::sync::atomic::{AtomicI32, Ordering};
use std::time::Duration;

static STOP_PIPE: AtomicI32 = AtomicI32::new(-1);

/// Async-signal-safe: wakes the `Waiter` from a signal handler.
pub fn wake_from_signal() {
    let fd = STOP_PIPE.load(Ordering::SeqCst);
    if fd >= 0 {
        unsafe { libc::write(fd, b"x".as_ptr() as *const libc::c_void, 1) };
    }
}

pub struct Waiter {
    pipe: libc::c_int,
    uevent: libc::c_int,
}

impl Waiter {
    /// Missing pieces stay -1, which poll() ignores: the timeout still works.
    pub fn new() -> Self {
        let mut p = [-1 as libc::c_int; 2];
        let flags = libc::O_CLOEXEC | libc::O_NONBLOCK;
        if unsafe { libc::pipe2(p.as_mut_ptr(), flags) } == 0 {
            STOP_PIPE.store(p[1], Ordering::SeqCst);
        }
        Waiter { pipe: p[0], uevent: open_uevent() }
    }

    /// True when a power supply or USB event came in (not on the timeout).
    pub fn wait(&self, timeout: Duration) -> bool {
        let mut fds = [
            libc::pollfd { fd: self.pipe, events: libc::POLLIN, revents: 0 },
            libc::pollfd { fd: self.uevent, events: libc::POLLIN, revents: 0 },
        ];
        let n = unsafe { libc::poll(fds.as_mut_ptr(), 2, timeout.as_millis() as libc::c_int) };
        n > 0 && fds[1].revents != 0 && self.drain()
    }

    fn drain(&self) -> bool {
        let mut hit = false;
        let mut buf = [0u8; 4096];
        for _ in 0..64 {
            let n = unsafe { libc::recv(self.uevent, buf.as_mut_ptr() as *mut libc::c_void, buf.len(), 0) };
            if n <= 0 {
                break;
            }
            hit |= is_cable_event(&buf[..n as usize]);
        }
        hit
    }
}

/// `change@/devices/...` followed by NUL-separated KEY=value fields.
fn is_cable_event(msg: &[u8]) -> bool {
    msg.split(|b| *b == 0).any(|f| f == b"POWER_SUPPLY_NAME=axp2202-usb" || f == b"SUBSYSTEM=udc")
}

fn open_uevent() -> libc::c_int {
    unsafe {
        let ty = libc::SOCK_DGRAM | libc::SOCK_CLOEXEC | libc::SOCK_NONBLOCK;
        let fd = libc::socket(libc::AF_NETLINK, ty, libc::NETLINK_KOBJECT_UEVENT);
        if fd < 0 {
            return -1;
        }
        let mut sa: libc::sockaddr_nl = std::mem::zeroed();
        sa.nl_family = libc::AF_NETLINK as libc::sa_family_t;
        sa.nl_groups = 1;
        let len = std::mem::size_of_val(&sa) as libc::socklen_t;
        if libc::bind(fd, &sa as *const _ as *const libc::sockaddr, len) != 0 {
            libc::close(fd);
            return -1;
        }
        fd
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn knows_a_cable_event() {
        assert!(is_cable_event(b"change@/devices/x\0ACTION=change\0POWER_SUPPLY_NAME=axp2202-usb\0"));
        assert!(!is_cable_event(b"change@/devices/x\0ACTION=change\0POWER_SUPPLY_NAME=axp2202-battery\0"));
        assert!(!is_cable_event(b""));
    }

    #[test]
    fn a_signal_wakes_it() {
        let w = Waiter::new();
        wake_from_signal();
        let t = std::time::Instant::now();
        assert!(!w.wait(Duration::from_secs(5)));
        assert!(t.elapsed() < Duration::from_secs(1));
    }
}
