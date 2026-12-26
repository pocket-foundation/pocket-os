/* SPDX-License-Identifier: AGPL-3.0-only */
//! Diagnostics CLI (`pocket-usbnet diagnostics`): human-readable Pass/Fail
//! checks and developer info lines consumed by Settings > connectivity > usb
//! debugging. Never mutates the gadget or network.

use crate::{gadget, net, ssh, GADGET_NAME, GADGET_ROOT, IFACE, IP, STATUS_PATH};
use std::fs;
use std::path::Path;

fn kv_get<'a>(txt: &'a str, key: &str) -> Option<&'a str> {
    for line in txt.lines() {
        if let Some((k, v)) = line.split_once('=') {
            if k == key {
                return Some(v);
            }
        }
    }
    None
}

fn line(kind: &str, a: &str, b: &str, c: &str) {
    let clean = |s: &str| s.replace('\n', " ").replace('\r', " ");
    println!("{kind}|{}|{}|{}", clean(a), clean(b), clean(c));
}

pub fn run() -> i32 {
    let status = fs::read_to_string(STATUS_PATH).unwrap_or_default();
    let udc = gadget::find_udc();
    let udc_name = udc.clone().unwrap_or_default();
    let udc_state = udc
        .as_deref()
        .map(gadget::udc_state_for)
        .unwrap_or_else(|| "missing".into());
    let kernel = gadget::kernel_support();
    let gadget_dir = Path::new(GADGET_ROOT).join(GADGET_NAME);
    let gadget_exists = gadget_dir.is_dir();
    let bound = gadget::gadget_bound();
    let iface = net::iface_info(IFACE, IP);
    let infos = ssh::listeners();
    let listener = infos.iter().find(|l| l.wildcard || l.usb);
    let listening = listener.map(|l| format!("{}:22", l.addr)).unwrap_or_default();
    let cable = gadget::cable_online().map(|v| if v { "connected" } else { "unplugged" }).unwrap_or("unknown");
    let err = kv_get(&status, "error").unwrap_or("");
    let event = kv_get(&status, "last_event").unwrap_or("");
    let mode = kv_get(&status, "mode").unwrap_or("ecm");
    let dhcp = net::dhcp_listening();
    let host = iface.exists && iface.up && iface.carrier || udc_state == "configured" || udc_state == "suspended";

    line("info", "mode", &format!("{mode} (CDC Ethernet Gadget)"), "");
    line("info", "interface", IFACE, "");
    line("info", "controller", if udc_name.is_empty() { "none" } else { &udc_name }, "");
    line("info", "udc_state", &udc_state, "");
    line("info", "cable", cable, "");
    line("info", "kernel_support", &kernel, "");
    line("info", "gadget", if bound { "bound" } else if gadget_exists { "configured, not bound" } else { "not configured" }, "");
    line("info", "ip", if iface.ip_ok { IP } else { "not assigned" }, "");
    line("info", "dhcp", if dhcp { "listening on port 67" } else { "not listening" }, "");
    line("info", "ssh", if listener.is_some() { "listening" } else { "not listening" }, "");
    line("info", "listening", if listening.is_empty() { "none" } else { &listening }, "");
    line("info", "last_error", if err.is_empty() { "none" } else { err }, "");
    line("info", "event", if event.is_empty() { "none" } else { event }, "");
    line("info", "status_file", STATUS_PATH, "");
    line("info", "log", "/var/log/pocketos-usb.log", "");

    // 1. UDC availability
    if let Some(u) = &udc {
        line("check", "controller", "pass", &format!("{u} available"));
    } else {
        line("check", "controller", "fail", "no USB device controller found");
    }
    // 2. Kernel support
    if !kernel.starts_with("missing") {
        line("check", "kernel", "pass", &kernel);
    } else {
        line("check", "kernel", "fail", &kernel);
    }
    // 3. Gadget initialization
    if gadget_exists && bound {
        line("check", "gadget", "pass", "configfs ECM gadget bound");
    } else if gadget_exists {
        line("check", "gadget", "fail", "gadget exists but is not bound");
    } else {
        line("check", "gadget", "fail", "configfs gadget is not configured");
    }
    // 4. Network interface
    if iface.exists {
        line("check", "network", "pass", &format!("{IFACE} exists, {}link", if iface.up { "up, " } else { "down, " }));
    } else {
        line("check", "network", "fail", &format!("{IFACE} interface is missing"));
    }
    // 5. IP assignment
    if iface.ip_ok {
        line("check", "ip", "pass", &format!("{IP}/24 assigned to {IFACE}"));
    } else if iface.exists {
        line("check", "ip", "fail", &format!("{IP} is not assigned to {IFACE}"));
    } else {
        line("check", "ip", "fail", "no interface to assign an address to");
    }
    // 6. DHCP
    if dhcp {
        line("check", "dhcp", "pass", "DHCP server is listening");
    } else {
        line("check", "dhcp", "fail", "DHCP server is not listening");
    }
    // 7. SSH service
    if !infos.is_empty() {
        line("check", "ssh_service", "pass", "SSH server is listening");
    } else if Path::new("/usr/sbin/dropbear").exists() {
        line("check", "ssh_service", "fail", "Dropbear is installed but not running");
    } else {
        line("check", "ssh_service", "fail", "Dropbear is not installed");
    }
    // 8. SSH listening socket
    if let Some(l) = listener {
        line("check", "ssh_socket", "pass", &format!("{}:22", l.addr));
    } else if infos.is_empty() {
        line("check", "ssh_socket", "fail", "no SSH listener on port 22");
    } else {
        line("check", "ssh_socket", "fail", "SSH is only listening on another interface");
    }
    // 9. USB host connection
    if host {
        line("check", "host", "pass", &format!("host detected ({udc_state})"));
    } else if !cable_online_now() {
        line("check", "host", "fail", "USB cable is not connected");
    } else {
        line("check", "host", "fail", &format!("no USB host connection ({udc_state})"));
    }
    0
}

fn cable_online_now() -> bool {
    gadget::cable_online().unwrap_or(false)
}
