// SPDX-License-Identifier: AGPL-3.0-only
//! pocket-usbnet: PocketOS USB debugging backend.
//!
//! Loads the A133-built configfs CDC ECM function modules, exposes the
//! `PocketOS USB Debugging` USB Ethernet gadget as `usb0`, assigns
//! 192.168.7.2/24 with DHCP 192.168.7.1/24 for the host, and starts a
//! Dropbear listener bound strictly to 192.168.7.2:22 when the Wi-Fi SSH
//! setting is not already providing one. Status is written atomically to
//! /run/pocketos/usb-debug.status for the UI and diagnostics CLI.

mod charge;
mod diag;
mod gadget;
mod link;
mod net;
mod ssh;
mod wait;

use std::fs;
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

pub const GADGET_NAME: &str = "pocketos_usb";
pub const RUN_DIR: &str = "/run/pocketos";
pub const IFACE: &str = "usb0";
pub const IP: &str = "192.168.7.2";
pub const HOST_IP: &str = "192.168.7.1";
pub const UDC_ROOT: &str = "/sys/class/udc";
pub const CONFIGFS_ROOT: &str = "/sys/kernel/config";
pub const GADGET_ROOT: &str = "/sys/kernel/config/usb_gadget";
pub const STATUS_PATH: &str = "/run/pocketos/usb-debug.status";
pub const PID_PATH: &str = "/run/pocketos/usb-debug.pid";
pub const DROPBEAR_PID: &str = "/run/pocketos/dropbear-usb.pid";

pub fn now_unix() -> i64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs() as i64)
        .unwrap_or(0)
}

pub fn data_root() -> String {
    std::env::var("POCKET_FILES_ROOT")
        .ok()
        .filter(|v| !v.is_empty())
        .unwrap_or_else(|| "/mnt/SD1".into())
}

pub fn flag_path() -> String {
    format!("{}/.pocketos/usb-debug-enabled", data_root())
}

pub fn keys_path() -> String {
    format!("{}/.pocketos/authorized_keys", data_root())
}

pub fn wifi_ssh_flag() -> String {
    format!("{}/.pocketos/ssh-enabled", data_root())
}

#[derive(Debug, Clone)]
pub struct DaemonError {
    pub class: &'static str,
    pub message: String,
    pub hint: String,
}

impl DaemonError {
    pub fn new(class: &'static str, message: impl Into<String>, hint: impl Into<String>) -> Self {
        DaemonError {
            class,
            message: message.into(),
            hint: hint.into(),
        }
    }
}

pub struct Shared {
    pub stop: AtomicBool,
    pub last_event: std::sync::Mutex<String>,
}

impl Shared {
    pub fn new() -> Self {
        Shared {
            stop: AtomicBool::new(false),
            last_event: std::sync::Mutex::new(String::new()),
        }
    }
    pub fn event(&self, msg: impl Into<String>) {
        let s = msg.into();
        eprintln!("[pocket-usbnet] {s}");
        if let Ok(mut g) = self.last_event.lock() {
            *g = s;
        }
    }
}

pub struct Status {
    pub state: &'static str,
    pub error_class: String,
    pub error: String,
    pub hint: String,
    pub udc_state: String,
    pub cable_online: bool,
    pub host_detected: bool,
    pub usb_link: bool,
    pub iface_up: bool,
    pub ip_ok: bool,
    pub dhcp_ok: bool,
    pub ssh_ready: bool,
    pub ssh_listening: String,
    pub ssh_owned: bool,
    pub connected_since: i64,
    pub udc: String,
    pub last_event: String,
    pub kernel_support: String,
}

impl Default for Status {
    fn default() -> Self {
        Status {
            state: "waiting",
            error_class: String::new(),
            error: String::new(),
            hint: String::new(),
            udc_state: "unknown".into(),
            cable_online: false,
            host_detected: false,
            usb_link: false,
            iface_up: false,
            ip_ok: false,
            dhcp_ok: false,
            ssh_ready: false,
            ssh_listening: String::new(),
            ssh_owned: false,
            connected_since: 0,
            udc: String::new(),
            last_event: String::new(),
            kernel_support: String::new(),
        }
    }
}

fn status_text(st: &Status) -> String {
    let mut s = String::with_capacity(1000);
    let push = |out: &mut String, k: &str, v: &str| {
        let clean: String = v
            .chars()
            .map(|c| if c == '\n' || c == '\r' { ' ' } else { c })
            .collect();
        out.push_str(k);
        out.push('=');
        out.push_str(&clean);
        out.push('\n');
    };
    push(&mut s, "state", st.state);
    push(&mut s, "enabled", "1");
    push(&mut s, "mode", "ecm");
    push(&mut s, "interface", IFACE);
    push(&mut s, "ip", IP);
    push(&mut s, "host_ip", HOST_IP);
    push(&mut s, "udc", &st.udc);
    push(&mut s, "udc_state", &st.udc_state);
    push(&mut s, "cable_online", if st.cable_online { "1" } else { "0" });
    push(&mut s, "host_detected", if st.host_detected { "1" } else { "0" });
    push(&mut s, "usb_link", if st.usb_link { "1" } else { "0" });
    push(&mut s, "iface_up", if st.iface_up { "1" } else { "0" });
    push(&mut s, "ip_ok", if st.ip_ok { "1" } else { "0" });
    push(&mut s, "dhcp_ok", if st.dhcp_ok { "1" } else { "0" });
    push(&mut s, "ssh_ready", if st.ssh_ready { "1" } else { "0" });
    push(&mut s, "ssh_listening", &st.ssh_listening);
    push(&mut s, "ssh_owned", if st.ssh_owned { "1" } else { "0" });
    push(&mut s, "connected_since", &st.connected_since.to_string());
    push(&mut s, "error_class", &st.error_class);
    push(&mut s, "error", &st.error);
    push(&mut s, "hint", &st.hint);
    push(&mut s, "last_event", &st.last_event);
    push(&mut s, "kernel_support", &st.kernel_support);
    push(&mut s, "heartbeat", &now_unix().to_string());
    s
}

fn write_status(st: &Status) {
    let text = status_text(st);
    let tmp = format!("{STATUS_PATH}.tmp");
    if fs::write(&tmp, text.as_bytes()).is_ok() {
        let _ = fs::rename(&tmp, STATUS_PATH);
    }
}

fn write_error_status(err: &DaemonError, udc: &str, kernel: &str) {
    let mut st = Status::default();
    st.state = "error";
    st.error_class = err.class.into();
    st.error = err.message.clone();
    st.hint = err.hint.clone();
    st.udc = udc.into();
    st.kernel_support = kernel.into();
    st.udc_state = if udc.is_empty() {
        "missing".into()
    } else {
        gadget::udc_state_for(udc)
    };
    st.cable_online = gadget::cable_online().unwrap_or(false);
    st.last_event = err.message.clone();
    write_status(&st);
}

static SIGNAL_STOP: AtomicBool = AtomicBool::new(false);

extern "C" fn on_signal(_sig: libc::c_int) {
    SIGNAL_STOP.store(true, Ordering::SeqCst);
    wait::wake_from_signal();
}

fn signal_stop() -> bool {
    SIGNAL_STOP.load(Ordering::SeqCst)
}

fn cleanup_all() {
    let _ = ssh::stop_usb_sshd();
    let _ = gadget::cleanup_gadget();
    let _ = fs::remove_file(STATUS_PATH);
    let _ = fs::remove_file(PID_PATH);
}

fn fail(err: &DaemonError, udc: &str, kernel: &str) -> i32 {
    eprintln!("[pocket-usbnet] setup failed: {}: {}", err.class, err.message);
    write_error_status(err, udc, kernel);
    let _ = ssh::stop_usb_sshd();
    let _ = gadget::cleanup_gadget();
    let _ = fs::remove_file(PID_PATH);
    1
}

// How long the loop sleeps. A cable event or a stop signal ends any of these.
const SETTLE_WAIT: Duration = Duration::from_millis(500); // cable just changed, or not ready yet
const CABLE_WAIT: Duration = Duration::from_secs(2); // connected and ready
const IDLE_WAIT: Duration = Duration::from_secs(3); // no cable: one sysfs read, in case an event was lost
const IDLE_PASS: Duration = Duration::from_secs(60); // no cable: a full look now and then
const SETTLE: Duration = Duration::from_secs(10);
const KICK_FIRST: Duration = Duration::from_secs(10);
const KICK_MIN: Duration = Duration::from_secs(30);
const KICK_MAX: Duration = Duration::from_secs(120);

fn daemon() -> i32 {
    let _ = fs::create_dir_all(RUN_DIR);
    let _ = fs::write(PID_PATH, format!("{}\n", std::process::id()));
    let _ = fs::create_dir_all("/var/log");
    SIGNAL_STOP.store(false, Ordering::SeqCst);
    let waiter = wait::Waiter::new();
    unsafe {
        libc::signal(libc::SIGTERM, on_signal as *const () as libc::sighandler_t);
        libc::signal(libc::SIGINT, on_signal as *const () as libc::sighandler_t);
        libc::signal(libc::SIGHUP, libc::SIG_IGN);
    }

    eprintln!("[pocket-usbnet] starting (pid {})", std::process::id());
    let kernel = gadget::kernel_support();
    let _ = ssh::stop_usb_sshd();

    let udc = match gadget::find_udc() {
        Some(u) => u,
        None => {
            let e = DaemonError::new(
                "udc_missing",
                "No USB device controller was found on this device.",
                "This device does not support USB device mode.",
            );
            return fail(&e, "", &kernel);
        }
    };

    if let Err(e) = gadget::ensure_configfs_mounted() {
        return fail(&e, &udc, &kernel);
    }
    if let Err(e) = gadget::ensure_modules() {
        return fail(&e, &udc, &kernel);
    }
    if let Err(e) = gadget::setup_gadget() {
        return fail(&e, &udc, &kernel);
    }
    if let Err(detail) = net::check_conflict() {
        let e = DaemonError::new(
            "ip_config",
            format!("Could not configure the USB network address ({detail})."),
            "Make sure 192.168.7.2 is not used by another network, then try again.",
        );
        return fail(&e, &udc, &kernel);
    }
    if let Err(e) = gadget::bind_udc(&udc) {
        return fail(&e, &udc, &kernel);
    }
    if let Err(detail) = net::configure_iface(IFACE) {
        let e = DaemonError::new(
            "ip_config",
            format!("Could not configure the USB network address ({detail})."),
            "Make sure 192.168.7.2 is not used by another network, then try again.",
        );
        return fail(&e, &udc, &kernel);
    }

    let shared = Arc::new(Shared::new());
    shared.event(format!("USB Ethernet gadget bound to {udc}"));

    // The vendor controller holds the bus from bind even with no cable.
    // Release it before the first cable arrives so a later connect isn't
    // layered on top of an already-connected controller and wedged.
    let mut was_online = gadget::cable_online().unwrap_or(true);
    if !was_online {
        if let Err(e) = gadget::soft_connect(&udc, false) {
            shared.event(format!("initial USB disconnect failed: {e}"));
        }
    } else {
        // Booted (or restarted) with the cable already in: there is no cable
        // edge, and the host may still hold the previous session. Detach and
        // attach so it enumerates this gadget without a replug.
        match gadget::reattach(&udc) {
            Ok(()) => shared.event("USB re-attached at start"),
            Err(e) => shared.event(format!("USB re-attach at start failed: {e}")),
        }
    }
    // Watchdog: cable in but the host has not configured the gadget for a
    // while (or lost it) -> re-attach, backing off 10 s, 30 s, 60 s, 120 s.
    let mut unconf_since: Option<Instant> = None;
    let mut kick_wait = KICK_FIRST;
    let mut charge = charge::Charge::default();
    let mut link = link::Link::default();

    std::thread::spawn(net::dhcp_loop); // sleeps in recv; ends with the process

    let mut connected_since: i64 = 0;
    let mut ssh = ssh::SshState::default();
    let mut last_write = String::new();
    let mut last_pass: Option<Instant> = None;
    let mut busy_until = Instant::now() + SETTLE;

    while !signal_stop() && !shared.stop.load(Ordering::Relaxed) {
        let cable_online = gadget::cable_online().unwrap_or(was_online);
        if cable_online != was_online {
            let connect = cable_online;
            match gadget::soft_connect(&udc, connect) {
                Ok(()) => shared.event(if connect {
                    "USB cable connected"
                } else {
                    "USB cable disconnected"
                }),
                Err(e) => shared.event(format!("USB cable transition failed: {e}")),
            }
            was_online = cable_online;
            busy_until = Instant::now() + SETTLE;
            link.unplugged();
            if !cable_online {
                charge.restore();
            }
        } else if !cable_online
            && Instant::now() >= busy_until
            && last_pass.is_some_and(|t| t.elapsed() < IDLE_PASS)
        {
            // No cable, nothing new: back to sleep after one sysfs read.
            if waiter.wait(IDLE_WAIT) {
                busy_until = Instant::now() + SETTLE;
            }
            continue;
        }
        last_pass = Some(Instant::now());

        let mut udc_state = gadget::udc_state_for(&udc);
        if cable_online && udc_state != "configured" && udc_state != "suspended" {
            if unconf_since.get_or_insert_with(Instant::now).elapsed() >= kick_wait {
                match gadget::reattach(&udc) {
                    Ok(()) => shared.event(format!("USB re-attached (host left it {udc_state})")),
                    Err(e) => shared.event(format!("USB re-attach failed: {e}")),
                }
                unconf_since = None;
                kick_wait = (kick_wait * 2).clamp(KICK_MIN, KICK_MAX);
                udc_state = gadget::udc_state_for(&udc);
            }
        } else {
            unconf_since = None;
            if udc_state == "configured" {
                kick_wait = KICK_FIRST;
            }
        }
        // The driver sets its 500 mA a few seconds after the host configures
        // the gadget, and again after every re-attach: look on each pass.
        if cable_online && udc_state == "configured" && charge.raise() {
            shared.event("charging limit raised to 1500 mA");
        }
        // Configured is not the same as alive (link.rs).
        if cable_online && udc_state == "configured" && Instant::now() >= busy_until {
            if let Some(rx) = link::packets_in() {
                match link.tick(Instant::now(), rx, link::interrupts(), link::host_known()) {
                    link::Act::Nothing => {}
                    link::Act::Ask => link::ask_host(),
                    link::Act::Restart(awake) => {
                        match net::restart_iface(IFACE) {
                            Ok(()) if awake => shared.event("USB network restarted (the host no longer answered)"),
                            Ok(()) => {}
                            Err(e) => shared.event(format!("USB network restart failed: {e}")),
                        }
                        link::ask_host();
                    }
                    link::Act::Reattach => {
                        match gadget::reattach(&udc) {
                            Ok(()) => shared.event("USB re-attached (the host no longer answered)"),
                            Err(e) => shared.event(format!("USB re-attach failed: {e}")),
                        }
                        busy_until = Instant::now() + SETTLE;
                    }
                }
            }
        }
        let info = net::iface_info(IFACE, IP);
        // Gadget Ethernet raises carrier once the host configures the ECM
        // interface and the netdev is up; the axp2202 online edge gates it
        // because the vendor UDC never reports an unplug by itself.
        let usb_link = cable_online && info.exists && info.up && info.carrier && info.ip_ok;
        let host_detected = usb_link
            || (cable_online && info.exists && info.carrier)
            || (cable_online && (udc_state == "configured" || udc_state == "suspended"));
        if host_detected && connected_since == 0 {
            connected_since = now_unix();
            shared.event("USB host connected");
        } else if !host_detected && connected_since != 0 {
            connected_since = 0;
            shared.event("USB host disconnected");
        }

        ssh.tick(&shared);
        let snap = ssh.snapshot(usb_link);
        let (ssh_listening, ssh_owned, ssh_ready, ssh_err) =
            (snap.listening.clone(), snap.owned, snap.ready, snap.err);
        let mut st = Status::default();
        st.udc = udc.clone();
        st.kernel_support = kernel.clone();
        st.udc_state = udc_state.clone();
        st.cable_online = cable_online;
        st.host_detected = host_detected;
        st.usb_link = usb_link;
        st.iface_up = info.exists && info.up;
        st.ip_ok = info.ip_ok;
        st.dhcp_ok = net::dhcp_listening();
        st.ssh_listening = ssh_listening.clone();
        st.ssh_owned = ssh_owned;
        st.ssh_ready = ssh_ready;
        st.connected_since = connected_since;
        st.last_event = shared.last_event.lock().map(|s| s.clone()).unwrap_or_default();
        if let Some(e) = ssh_err {
            st.state = "error";
            st.error_class = e.class.into();
            st.error = e.message;
            st.hint = e.hint;
        } else if !usb_link {
            st.state = "waiting";
        } else if !ssh_ready {
            st.state = "connected";
        } else {
            st.state = "ready";
        }

        // The heartbeat (last line) alone is no reason to write the file again.
        let text = status_text(&st);
        let facts = |s: &str| s.split("heartbeat=").next().map(str::to_owned);
        if facts(&text) != facts(&last_write) {
            let tmp = format!("{STATUS_PATH}.tmp");
            if fs::write(&tmp, text.as_bytes()).is_ok() && fs::rename(&tmp, STATUS_PATH).is_ok() {
                last_write = text;
            }
        }

        let settling = Instant::now() < busy_until || (cable_online && !ssh_ready);
        let pause = if settling { SETTLE_WAIT } else if cable_online { CABLE_WAIT } else { IDLE_WAIT };
        if waiter.wait(pause) {
            busy_until = Instant::now() + SETTLE;
        }
    }

    shared.stop.store(true, Ordering::SeqCst);
    charge.restore();
    let _ = ssh::stop_usb_sshd();
    let _ = gadget::cleanup_gadget();
    let _ = fs::remove_file(STATUS_PATH);
    let _ = fs::remove_file(PID_PATH);
    eprintln!("[pocket-usbnet] stopped");
    0
}

fn cleanup_cmd() -> i32 {
    cleanup_all();
    println!("result=ok");
    0
}

fn main() {
    let arg = std::env::args().nth(1).unwrap_or_default();
    let code = match arg.as_str() {
        "daemon" => daemon(),
        "cleanup" => cleanup_cmd(),
        "diagnostics" => diag::run(),
        "status" => {
            if let Ok(s) = fs::read_to_string(STATUS_PATH) {
                print!("{s}");
            } else if Path::new(&flag_path()).exists() {
                println!("state=waiting");
            } else {
                println!("state=disabled");
            }
            0
        }
        _ => {
            eprintln!("usage: pocket-usbnet daemon|cleanup|diagnostics|status");
            1
        }
    };
    std::process::exit(code);
}

// Small helpers shared by modules.
pub fn write_file(path: &Path, data: &str) -> std::io::Result<()> {
    fs::write(path, data.as_bytes())
}
