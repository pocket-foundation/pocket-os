// SPDX-License-Identifier: AGPL-3.0-only
//! QR rendering for the handheld: a module matrix as rows of '0'/'1' so the
//! C/SDL2 UI can draw it with one `SDL_RenderFillRect` per dark module.

use qrcodegen::{QrCode, QrCodeEcc};

/// Rows of '1' (dark) / '0' (light), without quiet zone. Empty on failure.
pub fn rows(text: &str) -> Vec<String> {
    let Ok(qr) = QrCode::encode_text(text, QrCodeEcc::Low) else {
        return Vec::new();
    };
    let n = qr.size();
    (0..n).map(|y| (0..n).map(|x| if qr.get_module(x, y) { '1' } else { '0' }).collect()).collect()
}

#[cfg(test)]
mod tests {
    #[test]
    fn square_matrix() {
        let r = super::rows("http://192.168.100.200:8080/#pair=0123456789abcdef0123456789abcdef");
        assert!(r.len() >= 21 && r.len() <= 41, "small version: {}", r.len());
        assert!(r.iter().all(|row| row.len() == r.len() && row.bytes().all(|b| b == b'0' || b == b'1')));
        // Finder pattern top-left corner is dark.
        assert!(r[0].starts_with("1111111"));
    }
}
