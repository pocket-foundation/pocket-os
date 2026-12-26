// SPDX-License-Identifier: AGPL-3.0-only
//! Kernel CSPRNG (`/dev/urandom`) helpers. No userspace PRNG is ever used for
//! credentials.

use std::io::Read;

pub fn fill(buf: &mut [u8]) {
    let ok = std::fs::File::open("/dev/urandom").and_then(|mut f| f.read_exact(buf));
    if ok.is_err() {
        // Without a CSPRNG we cannot mint credentials safely: refuse to run.
        eprintln!("pocket-webd: /dev/urandom unavailable, aborting");
        std::process::abort();
    }
}

/// `bytes` random bytes, lowercase hex encoded.
pub fn hex(bytes: usize) -> String {
    let mut b = vec![0u8; bytes];
    fill(&mut b);
    b.iter().map(|x| format!("{x:02x}")).collect()
}

/// Uniform 6-digit numeric PIN (rejection sampling, no modulo bias).
pub fn pin6() -> String {
    loop {
        let mut b = [0u8; 4];
        fill(&mut b);
        let v = u32::from_le_bytes(b);
        // 4_294_000_000 is the largest multiple of 1_000_000 below 2^32.
        if v < 4_294_000_000 {
            return format!("{:06}", v % 1_000_000);
        }
    }
}

/// Constant-time byte comparison for secrets.
pub fn ct_eq(a: &[u8], b: &[u8]) -> bool {
    if a.len() != b.len() {
        return false;
    }
    a.iter().zip(b).fold(0u8, |acc, (x, y)| acc | (x ^ y)) == 0
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn pin_is_six_digits() {
        for _ in 0..200 {
            let p = pin6();
            assert_eq!(p.len(), 6);
            assert!(p.bytes().all(|c| c.is_ascii_digit()));
        }
    }

    #[test]
    fn hex_len_and_unique() {
        let a = hex(16);
        assert_eq!(a.len(), 32);
        assert_ne!(a, hex(16));
    }

    #[test]
    fn ct_eq_works() {
        assert!(ct_eq(b"abc", b"abc"));
        assert!(!ct_eq(b"abc", b"abd"));
        assert!(!ct_eq(b"abc", b"abcd"));
    }
}
