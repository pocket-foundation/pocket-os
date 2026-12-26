// SPDX-License-Identifier: AGPL-3.0-only
//! Dropbear integration for USB debugging. Reuses a running Wi-Fi dropbear
//! (wildcard listener) when Settings -> connectivity -> ssh is on; otherwise
//! starts a Dropbear bound strictly to 192.168.7.2:22. Only our own pidfile is
//! ever stopped, so the Wi-Fi SSH setting is never disturbed.

use crate::{keys_path, wifi_ssh_flag, DaemonError, Shared, DROPBEAR_PID};
use std::fs;
use std::path::Path;
use std::process::Command;
use std::sync::atomic::Ordering;
use std::sync::Arc;
use std::time::{Duration, Instant};

const LOGIN_PASS: &str = "/usr/libexec/pocketos/pocket-login-pass";

#[derive(Default)]
pub struct SshState {
    err: Option<DaemonError>,
    next_try: Option<Instant>,
    last_event_listen: String,
}

pub struct Snap {
    pub listening: String,
    pub owned: bool,
    pub ready: bool,
    pub err: Option<DaemonError>,
}

#[derive(Clone, Debug)]
pub struct Listener {
    pub addr: String,
    pub wildcard: bool,
    pub usb: bool,
}

fn parse_proc_tcp(path: &str, v6: bool, out: &mut Vec<Listener>) {
    let txt = match fs::read_to_string(path) {
        Ok(t) => t,
        Err(_) => return,
    };
    for line in txt.lines().skip(1) {
        let f: Vec<&str> = line.split_whitespace().collect();
        if f.len() < 4 || f[3] != "0A" {
            continue;
        }
        let mut parts = f[1].split(':');
        let hex = match parts.next() {
            Some(h) => h,
            None => continue,
        };
        let port = match parts.next() {
            Some(p) => p,
            None => continue,
        };
        if port != "0016" {
            continue;
        }
        if !v6 && hex.len() == 8 {
            if let Ok(v) = u32::from_str_radix(hex, 16) {
                let b = v.to_le_bytes();
                let addr = format!("{}.{}.{}.{}", b[0], b[1], b[2], b[3]);
                out.push(Listener {
                    wildcard: addr == "0.0.0.0",
                    usb: addr == crate::IP,
                    addr,
                });
            }
        } else if v6 && hex.len() == 32 {
            if hex.chars().all(|c| c == '0') {
                out.push(Listener {
                    addr: "::".into(),
                    wildcard: true,
                    usb: false,
                });
            } else {
                out.push(Listener {
                    addr: "ipv6".into(),
                    wildcard: false,
                    usb: false,
                });
            }
        }
    }
}

pub fn listeners() -> Vec<Listener> {
    let mut v = Vec::new();
    parse_proc_tcp("/proc/net/tcp", false, &mut v);
    parse_proc_tcp("/proc/net/tcp6", true, &mut v);
    v
}

fn usb_listener() -> Option<Listener> {
    let ls = listeners();
    ls.into_iter().find(|l| l.wildcard || l.usb)
}

pub fn port_occupied() -> bool {
    !listeners().is_empty()
}

pub fn pid_alive(pidfile: &str) -> bool {
    if let Ok(s) = fs::read_to_string(pidfile) {
        if let Ok(pid) = s.trim().parse::<i32>() {
            return unsafe { libc::kill(pid, 0) } == 0;
        }
    }
    false
}

fn proc_cmdline(pid: i32) -> String {
    fs::read(format!("/proc/{pid}/cmdline"))
        .map(|b| String::from_utf8_lossy(&b).replace('\0', " "))
        .unwrap_or_default()
}

pub fn stop_usb_sshd() -> Result<(), String> {
    let s = match fs::read_to_string(DROPBEAR_PID) {
        Ok(s) => s,
        Err(_) => return Ok(()),
    };
    let pid: i32 = s.trim().parse().map_err(|_| "bad pidfile".to_string())?;
    let cmd = proc_cmdline(pid);
    if !cmd.contains("dropbear") || !cmd.contains(crate::IP) {
        let _ = fs::remove_file(DROPBEAR_PID);
        return Ok(());
    }
    unsafe {
        libc::kill(pid, libc::SIGTERM);
    }
    for _ in 0..20 {
        if unsafe { libc::kill(pid, 0) } != 0 {
            break;
        }
        std::thread::sleep(Duration::from_millis(50));
    }
    if unsafe { libc::kill(pid, 0) } == 0 {
        unsafe {
            libc::kill(pid, libc::SIGKILL);
        }
    }
    let _ = fs::remove_file(DROPBEAR_PID);
    Ok(())
}

fn sync_authorized_keys() {
    let src = keys_path();
    let data = match fs::read(&src) {
        Ok(d) => d,
        Err(_) => return,
    };
    if data.is_empty() {
        return;
    }
    let dir = Path::new("/root/.ssh");
    let _ = fs::create_dir_all(dir);
    unsafe {
        let p = std::ffi::CString::new("/root/.ssh").unwrap();
        libc::chmod(p.as_ptr(), 0o700);
        let k = std::ffi::CString::new("/root/.ssh/authorized_keys").unwrap();
        if fs::write("/root/.ssh/authorized_keys", &data).is_ok() {
            libc::chmod(k.as_ptr(), 0o600);
        }
    }
}

fn set_err(st: &mut SshState, e: DaemonError, retry: Duration) {
    st.err = Some(e);
    st.next_try = Some(Instant::now() + retry);
}

fn start_bound_dropbear(st: &mut SshState, shared: &Arc<Shared>) {
    if !Path::new("/usr/sbin/dropbear").exists() {
        set_err(
            st,
            DaemonError::new(
                "ssh_missing",
                "The SSH server is not installed on this device.",
                "Use a PocketOS build that includes Dropbear.",
            ),
            Duration::from_secs(10),
        );
        return;
    }
    // This handheld's own password; without it the shared one of the image would open the login.
    if !Command::new(LOGIN_PASS).status().map(|s| s.success()).unwrap_or(false) {
        set_err(
            st,
            DaemonError::new(
                "ssh_password",
                "The login password could not be set.",
                "Check that the card is not full, then restart the handheld.",
            ),
            Duration::from_secs(10),
        );
        return;
    }
    let _ = fs::remove_file(DROPBEAR_PID);
    let out = Command::new("/usr/sbin/dropbear")
        .args(["-R", "-P", DROPBEAR_PID, "-p", "192.168.7.2:22"])
        .output();
    let mut detail = String::new();
    match out {
        Ok(o) => {
            if !o.status.success() {
                detail = String::from_utf8_lossy(&o.stderr).trim().to_string();
            }
        }
        Err(e) => detail = e.to_string(),
    }
    for _ in 0..16 {
        if usb_listener().is_some() {
            st.err = None;
            st.next_try = None;
            shared.event("SSH listening on 192.168.7.2:22");
            return;
        }
        std::thread::sleep(Duration::from_millis(50));
    }
    let low = detail.to_ascii_lowercase();
    let e = if low.contains("address") || low.contains("in use") || low.contains("bind") {
        DaemonError::new(
            "ssh_port",
            "SSH server could not start because port 22 is already in use.",
            "Turn off the other SSH service, then try again.",
        )
    } else {
        DaemonError::new(
            "ssh_start",
            "SSH server could not start on the USB network.",
            "Turn USB debugging off and on again, or restart the handheld.",
        )
    };
    if !detail.is_empty() {
        eprintln!("[pocket-usbnet] dropbear: {detail}");
    }
    set_err(st, e, Duration::from_secs(5));
}

fn start_via_system(st: &mut SshState, shared: &Arc<Shared>) {
    let out = Command::new("/etc/init.d/S50dropbear").arg("start").output();
    if let Err(e) = out {
        set_err(
            st,
            DaemonError::new(
                "ssh_start",
                format!("SSH server could not be started ({e})."),
                "Turn USB debugging off and on again, or restart the handheld.",
            ),
            Duration::from_secs(5),
        );
        return;
    }
    for _ in 0..16 {
        if usb_listener().is_some() {
            st.err = None;
            st.next_try = None;
            shared.event("SSH listening on port 22");
            return;
        }
        std::thread::sleep(Duration::from_millis(50));
    }
    let e = if port_occupied() {
        DaemonError::new(
            "ssh_port",
            "SSH server could not start because port 22 is already in use.",
            "Turn off the other SSH service, then try again.",
        )
    } else {
        DaemonError::new(
            "ssh_start",
            "SSH server could not start.",
            "Turn USB debugging off and on again, or restart the handheld.",
        )
    };
    set_err(st, e, Duration::from_secs(5));
}

impl SshState {
    pub fn tick(&mut self, shared: &Arc<Shared>) {
        if shared.stop.load(Ordering::Relaxed) {
            return;
        }
        if let Some(l) = usb_listener() {
            if self.err.is_some() {
                shared.event(format!("SSH listener available on {}", l.addr));
            }
            self.err = None;
            self.next_try = None;
            if l.addr != self.last_event_listen {
                self.last_event_listen = l.addr.clone();
            }
            return;
        }
        let now = Instant::now();
        if let Some(t) = self.next_try {
            if now < t {
                return;
            }
        }
        self.last_event_listen.clear();
        sync_authorized_keys();
        if Path::new(&wifi_ssh_flag()).exists() {
            start_via_system(self, shared);
        } else {
            start_bound_dropbear(self, shared);
        }
    }

    pub fn snapshot(&self, usb_link: bool) -> Snap {
        let l = usb_listener();
        let listening = l.as_ref().map(|x| format!("{}:22", x.addr)).unwrap_or_default();
        let owned = pid_alive(DROPBEAR_PID) && !l.as_ref().map(|x| x.wildcard).unwrap_or(true);
        let ready = usb_link && l.is_some();
        Snap {
            listening,
            owned,
            ready,
            err: self.err.clone(),
        }
    }
}
