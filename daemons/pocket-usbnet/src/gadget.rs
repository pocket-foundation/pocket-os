// SPDX-License-Identifier: AGPL-3.0-only
//! USB Ethernet gadget via configfs + the kernel's CDC ECM function.
//!
//! The vendor 4.9 kernel has configfs gadget support built in, but no
//! ECM/RNDIS function drivers. pocket-usbnet loads the A133-built function
//! modules (u_ether, usb_f_ecm), configures `pocketos_usb` in configfs, and
//! binds it to the one UDC. The kernel owns the `usb0` netdev; we only set
//! its address and serve DHCP on it.

use crate::{DaemonError, GADGET_NAME, GADGET_ROOT, UDC_ROOT};
use std::fs;
use std::path::Path;
use std::process::Command;
use std::thread::sleep;
use std::time::Duration;

const CABLE_ONLINE: &str = "/sys/class/power_supply/axp2202-usb/online";

fn module_path(name: &str) -> String {
    format!("/lib/modules/{}/extra/{name}.ko", kernel_release())
}

fn read_trim(path: &Path) -> Option<String> {
    fs::read_to_string(path).ok().map(|s| s.trim().to_string())
}

pub fn kernel_release() -> String {
    read_trim(Path::new("/proc/sys/kernel/osrelease"))
        .filter(|s| !s.is_empty())
        .unwrap_or_else(|| "unknown".into())
}

pub fn find_udc() -> Option<String> {
    let mut names: Vec<String> = fs::read_dir(UDC_ROOT)
        .ok()?
        .filter_map(|e| e.ok())
        .filter_map(|e| e.file_name().into_string().ok())
        .collect();
    names.sort();
    names.into_iter().next()
}

pub fn udc_state_for(udc: &str) -> String {
    read_trim(&Path::new(UDC_ROOT).join(udc).join("state"))
        .filter(|s| !s.is_empty())
        .unwrap_or_else(|| "unknown".into())
}

/// axp2202-usb/online is the only reliable cable-presence signal on the
/// vendor kernel: the UDC itself keeps reporting the last host state after
/// the cable is pulled, so we disconnect/reconnect the pullup on its edges.
pub fn cable_online() -> Option<bool> {
    read_trim(Path::new(CABLE_ONLINE)).map(|v| v == "1")
}

pub fn kernel_support() -> String {
    let rel = kernel_release();
    let missing: Vec<&str> = ["u_ether", "usb_f_ecm"]
        .iter()
        .copied()
        .filter(|m| !Path::new(&module_path(m)).exists() && !Path::new(&format!("/sys/module/{m}")).exists())
        .collect();
    if missing.is_empty() {
        format!("ECM function modules present ({rel})")
    } else {
        format!("missing modules: {}", missing.join(", "))
    }
}

pub fn ensure_configfs_mounted() -> Result<(), DaemonError> {
    if Path::new("/sys/kernel/config/usb_gadget").exists() {
        return Ok(());
    }
    if !Path::new("/sys/kernel/config").exists() {
        let _ = fs::create_dir("/sys/kernel/config");
    }
    let out = Command::new("mount")
        .args(["-t", "configfs", "configfs", "/sys/kernel/config"])
        .output()
        .map_err(|e| DaemonError::new(
            "configfs",
            format!("The USB configuration filesystem could not be mounted ({e})."),
            "Restart the handheld and try again.",
        ))?;
    if !out.status.success() && !Path::new("/sys/kernel/config/usb_gadget").exists() {
        let detail = String::from_utf8_lossy(&out.stderr).trim().to_string();
        return Err(DaemonError::new(
            "configfs",
            format!("The USB configuration filesystem could not be mounted ({}).", if detail.is_empty() { "mount failed" } else { &detail }),
            "Restart the handheld and try again.",
        ));
    }
    if !Path::new("/sys/kernel/config/usb_gadget").exists() {
        return Err(DaemonError::new(
            "configfs",
            "The kernel USB gadget interface is not available on this device.",
            "Install a PocketOS build with USB gadget support.",
        ));
    }
    Ok(())
}

fn ensure_module(modname: &str) -> Result<(), DaemonError> {
    let loaded = Path::new(&format!("/sys/module/{modname}")).exists();
    if loaded {
        return Ok(());
    }
    let file = module_path(modname);
    if !Path::new(&file).exists() {
        return Err(DaemonError::new(
            "kmod_missing",
            format!("The required USB Ethernet kernel module ({modname}.ko) is missing."),
            "Install a PocketOS build that includes USB Ethernet gadget modules.",
        ));
    }
    let insmod = if Path::new("/sbin/insmod").exists() { "/sbin/insmod" } else { "insmod" };
    let out = Command::new(insmod).arg(&file).output().map_err(|e| DaemonError::new(
        "kmod_load",
        format!("The USB Ethernet kernel module ({modname}.ko) could not be loaded ({e})."),
        "Restart the handheld and try again.",
    ))?;
    if !out.status.success() && !Path::new(&format!("/sys/module/{modname}")).exists() {
        let detail = String::from_utf8_lossy(&out.stderr).trim().to_string();
        return Err(DaemonError::new(
            "kmod_load",
            format!("The USB Ethernet kernel module ({modname}.ko) could not be loaded ({}).", if detail.is_empty() { "insmod failed" } else { &detail }),
            "Restart the handheld and try again.",
        ));
    }
    Ok(())
}

pub fn ensure_modules() -> Result<(), DaemonError> {
    // usb_f_ecm depends on u_ether, so load in this order.
    ensure_module("u_ether")?;
    ensure_module("usb_f_ecm")?;
    Ok(())
}

fn prune_empty_config_dirs(dir: &Path) {
    let ft = match fs::symlink_metadata(dir) {
        Ok(m) if m.file_type().is_dir() => m,
        _ => return,
    };
    let _ = ft;
    if let Ok(entries) = fs::read_dir(dir) {
        for ent in entries.flatten() {
            let p = ent.path();
            let kind = match ent.file_type() {
                Ok(k) => k,
                Err(_) => continue,
            };
            if kind.is_symlink() {
                let _ = fs::remove_file(&p);
            } else if kind.is_dir() {
                prune_empty_config_dirs(&p);
                let _ = fs::remove_dir(&p);
            }
            // Attribute files cannot be unlinked from configfs; rmdir of the
            // owning group removes them automatically.
        }
    }
}

/// Tear down only our configfs gadget (leaves Wi-Fi and other gadgets alone).
pub fn cleanup_gadget() -> Result<(), String> {
    let g = Path::new(GADGET_ROOT).join(GADGET_NAME);
    if !g.exists() {
        return Ok(());
    }
    let udc_file = g.join("UDC");
    if udc_file.exists() {
        let _ = fs::write(&udc_file, "\n"); // unbind
    }
    // Unlink function symlinks inside every config; configfs attr files stay.
    let configs = g.join("configs");
    if let Ok(entries) = fs::read_dir(&configs) {
        for ent in entries.flatten() {
            let cp = ent.path();
            if !ent.file_type().map(|k| k.is_dir()).unwrap_or(false) {
                continue;
            }
            if let Ok(inner) = fs::read_dir(&cp) {
                for in_ent in inner.flatten() {
                    if in_ent.file_type().map(|k| k.is_symlink()).unwrap_or(false) {
                        let _ = fs::remove_file(in_ent.path());
                    }
                }
            }
        }
    }
    // Remove function instance directories (drops netdev usb0).
    let funcs = g.join("functions");
    if let Ok(entries) = fs::read_dir(&funcs) {
        for ent in entries.flatten() {
            let p = ent.path();
            if ent.file_type().map(|k| k.is_dir()).unwrap_or(false) {
                prune_empty_config_dirs(&p);
                let _ = fs::remove_dir(&p);
            }
        }
    }
    // Remove user config groups (and their strings subdirs).
    if let Ok(entries) = fs::read_dir(&configs) {
        for ent in entries.flatten() {
            let p = ent.path();
            if !ent.file_type().map(|k| k.is_dir()).unwrap_or(false) {
                continue;
            }
            let strd = p.join("strings");
            if let Ok(se) = fs::read_dir(&strd) {
                for sub in se.flatten() {
                    let sp = sub.path();
                    if sub.file_type().map(|k| k.is_dir()).unwrap_or(false) {
                        prune_empty_config_dirs(&sp);
                        let _ = fs::remove_dir(&sp);
                    }
                }
            }
            let _ = fs::remove_dir(&strd);
            let _ = fs::remove_dir(&p);
        }
    }
    // Remove the gadget's string groups, then the root. The root removal
    // also releases configfs's default `strings`/`functions`/`configs` groups.
    let strg = g.join("strings");
    if let Ok(entries) = fs::read_dir(&strg) {
        for ent in entries.flatten() {
            let p = ent.path();
            if ent.file_type().map(|k| k.is_dir()).unwrap_or(false) {
                prune_empty_config_dirs(&p);
                let _ = fs::remove_dir(&p);
            }
        }
    }
    let _ = fs::remove_dir(&strg);
    let _ = fs::remove_dir(&funcs);
    let _ = fs::remove_dir(&configs);
    let _ = fs::remove_dir(&g);
    if g.exists() {
        return Err(format!("stale gadget {} could not be removed", g.display()));
    }
    Ok(())
}

fn mkdir(path: &Path) -> Result<(), String> {
    if path.is_dir() {
        return Ok(());
    }
    fs::create_dir(path).map_err(|e| format!("mkdir {}: {e}", path.display()))
}

fn write_attr(dir: &Path, name: &str, value: &str) -> Result<(), String> {
    let p = dir.join(name);
    fs::write(&p, format!("{value}\n")).map_err(|e| format!("write {}: {e}", p.display()))
}

fn step_err(step: &str, msg: String) -> DaemonError {
    DaemonError::new(
        "gadget",
        format!("The USB Ethernet gadget could not be configured ({step}: {msg})."),
        "Unplug and replug the USB-C cable, then turn USB debugging off and on again.",
    )
}

/// Create the ECM gadget in configfs (does not bind the UDC yet).
pub fn setup_gadget() -> Result<(), DaemonError> {
    cleanup_gadget().map_err(|e| step_err("cleanup", e))?;
    let g = Path::new(GADGET_ROOT).join(GADGET_NAME);
    let strings = g.join("strings/0x409");
    let cfg = g.join("configs/c.1");
    let cfg_strings = cfg.join("strings/0x409");
    let func = g.join("functions/ecm.usb0");

    mkdir(&g).map_err(|e| step_err("gadget", e))?;
    mkdir(&strings).map_err(|e| step_err("strings", e))?;
    mkdir(&cfg).map_err(|e| step_err("config", e))?;
    mkdir(&cfg_strings).map_err(|e| step_err("config strings", e))?;
    // The configfs function group instantiates usb_f_ecm and creates usb0
    // when bound; the module was loaded before this directory is made.
    mkdir(&func).map_err(|e| step_err("ecm function", e))?;

    write_attr(&g, "idVendor", "0x1d6b").map_err(|e| step_err("idVendor", e))?;
    write_attr(&g, "idProduct", "0x0104").map_err(|e| step_err("idProduct", e))?;
    write_attr(&g, "bcdUSB", "0x0200").map_err(|e| step_err("bcdUSB", e))?;
    write_attr(&g, "bcdDevice", "0x0100").map_err(|e| step_err("bcdDevice", e))?;
    write_attr(&strings, "manufacturer", "PocketOS").map_err(|e| step_err("manufacturer", e))?;
    write_attr(&strings, "product", "PocketOS USB Debugging").map_err(|e| step_err("product", e))?;
    write_attr(&strings, "serialnumber", "POCKETOS12345678").map_err(|e| step_err("serialnumber", e))?;
    write_attr(&cfg, "MaxPower", "250").map_err(|e| step_err("MaxPower", e))?;
    write_attr(&cfg, "bmAttributes", "0x80").map_err(|e| step_err("bmAttributes", e))?;
    write_attr(&cfg_strings, "configuration", "USB Debugging").map_err(|e| step_err("configuration", e))?;
    write_attr(&func, "dev_addr", "02:50:4f:4b:4f:53").map_err(|e| step_err("dev_addr", e))?;
    write_attr(&func, "host_addr", "02:50:4f:4b:4f:54").map_err(|e| step_err("host_addr", e))?;

    let link = cfg.join("ecm.usb0");
    if !link.exists() {
        std::os::unix::fs::symlink(&func, &link).map_err(|e| format!("symlink ecm.usb0: {e}"))
            .map_err(|e| step_err("function link", e))?;
    }
    Ok(())
}

pub fn bind_udc(udc: &str) -> Result<(), DaemonError> {
    let g = Path::new(GADGET_ROOT).join(GADGET_NAME);
    write_attr(&g, "UDC", udc).map_err(|e| DaemonError::new(
        "gadget_bind",
        format!("USB controller {udc} could not start the gadget ({e})."),
        "Unplug and replug the USB-C cable, then turn USB debugging off and on again.",
    ))?;
    // f_ecm registers usb0 synchronously in bind, but give the net core a
    // moment on slower boots before configuring the interface.
    for _ in 0..40 {
        if Path::new("/sys/class/net/usb0").exists() {
            return Ok(());
        }
        sleep(Duration::from_millis(50));
    }
    // Binding succeeded even if the netdev check raced; the caller configures
    // the interface and reports a clear interface error if it is missing.
    Ok(())
}

pub fn soft_connect(udc: &str, connect: bool) -> Result<(), String> {
    let p = Path::new(UDC_ROOT).join(udc).join("soft_connect");
    fs::write(&p, if connect { "connect\n" } else { "disconnect\n" })
        .map_err(|e| format!("soft_connect {}: {e}", if connect { "connect" } else { "disconnect" }))
}

/// Drop the pullup long enough for the host to see an unplug, then attach
/// again, so the host enumerates the gadget afresh. Used at start (a restart
/// with the cable in has no cable edge) and when the host never configures it.
pub fn reattach(udc: &str) -> Result<(), String> {
    soft_connect(udc, false)?;
    sleep(Duration::from_millis(1200));
    soft_connect(udc, true)
}

pub fn gadget_bound() -> bool {
    let g = Path::new(GADGET_ROOT).join(GADGET_NAME);
    g.is_dir() && read_trim(&g.join("UDC")).map(|s| !s.is_empty()).unwrap_or(false)
}
