// SPDX-License-Identifier: AGPL-3.0-only
//! Saved-server passwords, encrypted with XChaCha20-Poly1305.
//!
//! Key = SHA-256("pocket-netfs/v1" || device id). The device id comes from the
//! SoC (Allwinner chip id / SID efuse, or a CPU serial), which is not on the SD
//! card: a card read on a computer, or copied, does not give the passwords
//! away. When no chip id can be read (desktop preview, unknown kernel), a random
//! key file next to the list is used instead ("k1:"), which only hides the
//! password from casual reading: anyone with the whole card has the key too.
//!
//!   x1:<nonce hex>:<ciphertext hex>   chip-bound key
//!   k1:<nonce hex>:<ciphertext hex>   key file on the card
//!
//! Someone with root on the handheld itself can always recover a password
//! (the handheld must be able to log in without asking); that is the limit.

use std::fs;
use std::io::{Read, Write};
use std::os::unix::fs::OpenOptionsExt;

use chacha20poly1305::aead::{Aead, KeyInit};
use chacha20poly1305::{XChaCha20Poly1305, XNonce};
use sha2::{Digest, Sha256};

use crate::remote::NetErr;

fn chip_id() -> Option<Vec<u8>> {
    if let Ok(t) = fs::read_to_string("/sys/class/sunxi_info/sys_info") {
        for l in t.lines() {
            if l.contains("sunxi_chipid") || l.contains("sunxi_serial") {
                let v = l.split(':').nth(1).unwrap_or("").trim();
                if v.len() >= 8 && v.chars().any(|c| c != '0') {
                    return Some(v.as_bytes().to_vec());
                }
            }
        }
    }
    for p in ["/sys/bus/nvmem/devices/sunxi-sid0/nvmem", "/sys/bus/nvmem/devices/sunxi-sid/nvmem"] {
        if let Ok(mut f) = fs::File::open(p) {
            let mut b = [0u8; 16];
            if f.read_exact(&mut b).is_ok() && b.iter().any(|&x| x != 0) {
                return Some(b.to_vec());
            }
        }
    }
    if let Ok(t) = fs::read_to_string("/proc/cpuinfo") {
        for l in t.lines() {
            if l.starts_with("Serial") {
                let v = l.split(':').nth(1).unwrap_or("").trim();
                if v.len() >= 8 && v.chars().any(|c| c != '0') {
                    return Some(v.as_bytes().to_vec());
                }
            }
        }
    }
    None
}

fn random(buf: &mut [u8]) -> Result<(), NetErr> {
    fs::File::open("/dev/urandom").and_then(|mut f| f.read_exact(buf)).map_err(|e| NetErr::io(&e))
}

fn key_file(create: bool) -> Result<Vec<u8>, NetErr> {
    let p = crate::conf::path().with_file_name("netfs.key");
    if let Ok(b) = fs::read(&p) {
        if b.len() == 32 {
            return Ok(b);
        }
    }
    if !create {
        return Err(NetErr::new("nopass", "the saved password can't be read here"));
    }
    let mut k = [0u8; 32];
    random(&mut k)?;
    let mut f = fs::OpenOptions::new().write(true).create(true).truncate(true).mode(0o600).open(&p).map_err(|e| NetErr::io(&e))?;
    f.write_all(&k).map_err(|e| NetErr::io(&e))?;
    Ok(k.to_vec())
}

fn cipher(material: &[u8]) -> XChaCha20Poly1305 {
    let mut h = Sha256::new();
    h.update(b"pocket-netfs/v1\0");
    h.update(material);
    let key = h.finalize();
    XChaCha20Poly1305::new_from_slice(&key).expect("32-byte key")
}

fn hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{x:02x}")).collect()
}

fn unhex(s: &str) -> Option<Vec<u8>> {
    if s.len() % 2 != 0 {
        return None;
    }
    (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).ok()).collect()
}

pub fn seal(password: &str) -> Result<String, NetErr> {
    if password.is_empty() {
        return Ok(String::new());
    }
    let (tag, material) = match chip_id() {
        Some(id) => ("x1", id),
        None => ("k1", key_file(true)?),
    };
    let mut nonce = [0u8; 24];
    random(&mut nonce)?;
    let ct = cipher(&material)
        .encrypt(XNonce::from_slice(&nonce), password.as_bytes())
        .map_err(|_| NetErr::new("io", "encrypt failed"))?;
    Ok(format!("{tag}:{}:{}", hex(&nonce), hex(&ct)))
}

pub fn open(secret: &str) -> Result<String, NetErr> {
    if secret.is_empty() {
        return Ok(String::new());
    }
    let bad = || NetErr::new("nopass", "the saved password can't be read on this handheld: enter it again");
    let mut it = secret.splitn(3, ':');
    let (tag, n, c) = (it.next().unwrap_or(""), it.next().unwrap_or(""), it.next().unwrap_or(""));
    let material = match tag {
        "x1" => chip_id().ok_or_else(bad)?,
        "k1" => key_file(false).map_err(|_| bad())?,
        _ => return Err(bad()),
    };
    let nonce = unhex(n).filter(|v| v.len() == 24).ok_or_else(bad)?;
    let ct = unhex(c).ok_or_else(bad)?;
    let pt = cipher(&material).decrypt(XNonce::from_slice(&nonce), ct.as_ref()).map_err(|_| bad())?;
    String::from_utf8(pt).map_err(|_| bad())
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn roundtrip() {
        let dir = std::env::temp_dir().join(format!("netfs-test-{}", std::process::id()));
        let _ = fs::create_dir_all(&dir);
        std::env::set_var("POCKET_NETFS_CONF", dir.join("netfs.conf"));
        let s = seal("hunter2").unwrap();
        assert!(!s.contains("hunter2"));
        assert_eq!(open(&s).unwrap(), "hunter2");
        assert_eq!(open("").unwrap(), "");
        assert!(open("x1:00:00").is_err());
        let _ = fs::remove_dir_all(&dir);
    }
}
