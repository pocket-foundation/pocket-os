// SPDX-License-Identifier: AGPL-3.0-only
//! Line protocol on stdout: tab-separated fields, one record per line, flushed
//! at once (the UI reads it through a pipe). Tabs and newlines inside a field
//! become spaces. Cancel: SIGTERM / SIGINT set a flag that every loop checks.

use std::io::Write;
use std::sync::atomic::{AtomicBool, Ordering};

static CANCEL: AtomicBool = AtomicBool::new(false);

extern "C" fn on_signal(_: libc::c_int) {
    CANCEL.store(true, Ordering::SeqCst);
}

pub fn install_signals() {
    // SAFETY: the handler only stores to an atomic. No SA_RESTART: blocking
    // reads return EINTR so loops notice the flag.
    unsafe {
        let mut sa: libc::sigaction = std::mem::zeroed();
        sa.sa_sigaction = on_signal as usize;
        sa.sa_flags = 0;
        libc::sigemptyset(&mut sa.sa_mask);
        libc::sigaction(libc::SIGTERM, &sa, std::ptr::null_mut());
        libc::sigaction(libc::SIGINT, &sa, std::ptr::null_mut());
        libc::signal(libc::SIGPIPE, libc::SIG_IGN);
    }
}

pub fn cancelled() -> bool {
    CANCEL.load(Ordering::SeqCst)
}

pub fn emit(fields: &[&str]) {
    let line: Vec<String> = fields.iter().map(|f| f.replace(['\t', '\n', '\r'], " ")).collect();
    let mut o = std::io::stdout().lock();
    let _ = writeln!(o, "{}", line.join("\t"));
    let _ = o.flush();
}
