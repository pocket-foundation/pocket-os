// SPDX-License-Identifier: AGPL-3.0-only
//! `test` with the add / edit form's values on stdin (nothing is saved):
//! logs in and lists the folder the place would open at. SMB connects to the
//! share and opens the folder inside it (no share: lists the shares); FTP
//! logs in and lists (CWD) the folder, or the login folder. The whole test is bounded (TEST_SECS) and
//! SIGTERM stops it at once (`err cancel`, exit 130).
//!
//!   stdin: proto= host= share= user= password=   (or id= keep_password=1)
//!   -> ok <count>

use std::collections::HashMap;
use std::io::BufRead;
use std::sync::atomic::{AtomicBool, Ordering};
use std::time::{Duration, Instant};

use crate::conf::Server;
use crate::out::{cancelled, emit};
use crate::remote::{connect, NetErr};

const TEST_SECS: u64 = 15;

/// Overwrites a string's bytes before it is freed (passwords).
pub fn wipe(s: &mut String) {
    // SAFETY: zero bytes keep the string valid UTF-8.
    unsafe {
        for b in s.as_bytes_mut() {
            std::ptr::write_volatile(b, 0);
        }
    }
    s.clear();
}

/// key=value lines from stdin; every value (and every line read) is wiped
/// when it is dropped, because one of them is a password.
pub struct Kv(HashMap<String, String>);

impl Kv {
    pub fn read() -> Kv {
        let mut kv = HashMap::new();
        let mut line = String::with_capacity(1024);
        let mut stdin = std::io::stdin().lock();
        loop {
            match stdin.read_line(&mut line) {
                Ok(0) | Err(_) => break,
                Ok(_) => {
                    if let Some((k, v)) = line.trim_end_matches(['\r', '\n']).split_once('=') {
                        kv.insert(k.trim().to_string(), v.to_string());
                    }
                    wipe(&mut line);
                }
            }
        }
        wipe(&mut line);
        Kv(kv)
    }
    pub fn get(&self, k: &str) -> String {
        self.0.get(k).cloned().unwrap_or_default()
    }
    /// The password: typed, or the saved one of `id` when keep_password=1.
    pub fn password(&self) -> Result<String, NetErr> {
        if self.get("keep_password") == "1" {
            let s = crate::conf::find(&self.get("id"))?;
            crate::secret::open(&s.secret)
        } else {
            Ok(self.get("password"))
        }
    }
}

impl Drop for Kv {
    fn drop(&mut self) {
        for v in self.0.values_mut() {
            wipe(v);
        }
    }
}

/// Only one of the worker and the watchdog prints the result.
static DONE: AtomicBool = AtomicBool::new(false);

fn finish(line: &[&str], code: i32) -> i32 {
    if DONE.swap(true, Ordering::SeqCst) {
        // The other side won; it exits the process.
        loop {
            std::thread::park();
        }
    }
    emit(line);
    code
}

/// Ends the process on SIGTERM or when the time is up, even while a blocking
/// libsmb2 / socket call is still waiting.
fn watchdog() {
    let start = Instant::now();
    std::thread::spawn(move || loop {
        std::thread::sleep(Duration::from_millis(100));
        let code = if cancelled() {
            finish(&["err", "cancel", "cancelled"], 130)
        } else if start.elapsed() >= Duration::from_secs(TEST_SECS) {
            finish(&["err", "timeout", "no answer in time"], 3)
        } else {
            continue;
        };
        std::process::exit(code);
    });
}

pub fn test_form() -> i32 {
    let kv = Kv::read();
    let proto = kv.get("proto");
    if proto != "smb" && proto != "ftp" {
        return crate::xfer::fatal(&NetErr::new("proto", "protocol must be smb or ftp"));
    }
    let host = kv.get("host").trim().to_string();
    if host.is_empty() {
        return crate::xfer::fatal(&NetErr::new("proto", "no address"));
    }
    let s = Server { id: String::new(), proto, name: host.clone(), host, share: kv.get("share").trim().to_string(), user: kv.get("user").trim().to_string(), secret: String::new() };
    let pw = kv.password();
    drop(kv);
    watchdog();
    let res = pw.and_then(|mut pw| {
        let r = connect(&s, &pw);
        wipe(&mut pw);
        r.and_then(|mut r| r.list("/"))
    });
    match res {
        Ok(v) => finish(&["ok", &v.len().to_string()], 0),
        // A blocking call cut short by SIGTERM fails with its own error: report the cancel.
        Err(_) if cancelled() => finish(&["err", "cancel", "cancelled"], 130),
        Err(e) => finish(&["err", e.code, &e.msg], if e.code == "cancel" { 130 } else { 3 }),
    }
}
