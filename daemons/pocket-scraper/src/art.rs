// SPDX-License-Identifier: AGPL-3.0-only
//! PNG decode (straight from the HTTP stream) -> box downscale -> PNG encode.
//! Memory per image is bounded by MAX_DECODED (one frame) + the small output.

use std::fs;
use std::io::{self, BufWriter, Read, Write};
use std::path::{Path, PathBuf};

/// The games wall draws covers at 228x190; keep up to 2x that so the focused cell
/// and any future larger view stay sharp while decode stays cheap on the A53.
pub const MAX_W: u32 = 456;
pub const MAX_H: u32 = 380;
/// "full" picture size (docs/ux/scraper.md §10.3): 912x760 q90. Shipped off until a
/// game details page needs it; flip this to offer `--size full`.
pub const FULL_SIZE_ENABLED: bool = false;
pub const FULL: Fit = Fit { w: 912, h: 760, q: 90 };
pub const COMPACT: Fit = Fit { w: MAX_W, h: MAX_H, q: 85 };
/// One wall cell (preview images on tmpfs).
pub const PREVIEW: Fit = Fit { w: 228, h: 190, q: 85 };

#[derive(Clone, Copy, Debug)]
pub struct Fit {
    pub w: u32,
    pub h: u32,
    pub q: u8,
}
/// Bytes accepted from the network for one image, and decoded-frame cap.
pub const MAX_DOWNLOAD: u64 = 8 * 1024 * 1024;
const MAX_DECODED: usize = 16 * 1024 * 1024;
const MAX_DIM: u32 = 4096;

fn bad(msg: &str) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, msg.to_string())
}

/// `stem` + "." + `ext` (never Path::with_extension: titles contain dots, "Dr. Mario").
pub fn with_ext(stem: &Path, ext: &str) -> PathBuf {
    let mut s = stem.as_os_str().to_os_string();
    s.push(".");
    s.push(ext);
    PathBuf::from(s)
}

/// Decodes a PNG from `src`, scales it to fit MAX_W x MAX_H (never upscales) and
/// writes `<stem>.jpg` (opaque art, q85: ~6x smaller than PNG and faster to decode
/// on the A53) or `<stem>.png` (art with transparency) atomically via a `.part`
/// file. Other `<stem>.{png,jpg,jpeg}` files are removed afterwards so the UI,
/// which tries png before jpg, never shows a stale copy. Returns the written path.
#[allow(dead_code)] // tests / kept API
pub fn save_scaled<R: Read>(src: R, stem: &Path) -> io::Result<PathBuf> {
    save_fit(src, stem, COMPACT)
}

/// `save_scaled` with an explicit box and JPEG quality.
pub fn save_fit<R: Read>(src: R, stem: &Path, fitb: Fit) -> io::Result<PathBuf> {
    let mut dec = png::Decoder::new(src.take(MAX_DOWNLOAD));
    dec.set_transformations(png::Transformations::EXPAND | png::Transformations::STRIP_16);
    let mut reader = dec.read_info().map_err(|e| bad(&format!("not a png: {e}")))?;
    let (w, h) = {
        let i = reader.info();
        (i.width, i.height)
    };
    if w == 0 || h == 0 || w > MAX_DIM || h > MAX_DIM {
        return Err(bad("image too large"));
    }
    let size = reader.output_buffer_size();
    if size > MAX_DECODED {
        return Err(bad("image too large"));
    }
    let mut buf = vec![0u8; size];
    let frame = reader.next_frame(&mut buf).map_err(|e| bad(&format!("bad png: {e}")))?;
    let ch = match frame.color_type {
        png::ColorType::Grayscale => 1,
        png::ColorType::GrayscaleAlpha => 2,
        png::ColorType::Rgb => 3,
        png::ColorType::Rgba => 4,
        png::ColorType::Indexed => return Err(bad("unexpanded palette")),
    };
    let (dw, dh) = fit_in(w, h, fitb.w, fitb.h);
    let has_alpha = ch == 2 || ch == 4;
    let out_ch = if has_alpha { 4 } else { 3 };
    let mut out = box_scale(&buf[..frame.buffer_size()], frame.line_size, w, h, ch, dw, dh, out_ch);
    drop(buf);
    let alpha = has_alpha && out.chunks_exact(4).any(|p| p[3] < 250);
    if has_alpha && !alpha {
        out = out.chunks_exact(4).flat_map(|p| [p[0], p[1], p[2]]).collect();
    }

    if let Some(dir) = stem.parent() {
        fs::create_dir_all(dir)?;
    }
    let ext = if alpha { "png" } else { "jpg" };
    let dst = with_ext(stem, ext);
    let part = with_ext(stem, &format!("{ext}.part"));
    let res = (|| -> io::Result<()> {
        let mut bw = BufWriter::new(fs::File::create(&part)?);
        if alpha {
            let mut enc = png::Encoder::new(&mut bw, dw, dh);
            enc.set_color(png::ColorType::Rgba);
            enc.set_depth(png::BitDepth::Eight);
            enc.set_compression(png::Compression::Default);
            let mut wr = enc.write_header().map_err(io::Error::other)?;
            wr.write_image_data(&out).map_err(io::Error::other)?;
            wr.finish().map_err(io::Error::other)?;
        } else {
            let enc = jpeg_encoder::Encoder::new(&mut bw, fitb.q);
            enc.encode(&out, dw as u16, dh as u16, jpeg_encoder::ColorType::Rgb).map_err(io::Error::other)?;
        }
        bw.flush()?;
        bw.get_ref().sync_all()
    })();
    if let Err(e) = res {
        let _ = fs::remove_file(&part);
        return Err(e);
    }
    fs::rename(&part, &dst)?;
    for old in ["png", "jpg", "jpeg"].iter().filter(|e| **e != ext) {
        let _ = fs::remove_file(with_ext(stem, old));
    }
    Ok(dst)
}

/// Output size that fits MAX_W x MAX_H with the aspect kept, never larger than the source.
#[allow(dead_code)] // tests / kept API
pub fn fit(w: u32, h: u32) -> (u32, u32) {
    fit_in(w, h, MAX_W, MAX_H)
}

pub fn fit_in(w: u32, h: u32, mw: u32, mh: u32) -> (u32, u32) {
    let sc = (mw as f64 / w as f64).min(mh as f64 / h as f64).min(1.0);
    (((w as f64 * sc).round() as u32).max(1), ((h as f64 * sc).round() as u32).max(1))
}

/// Area-average (box) downscale; gray inputs are widened to RGB(A).
#[allow(clippy::too_many_arguments)]
fn box_scale(src: &[u8], stride: usize, w: u32, h: u32, ch: usize, dw: u32, dh: u32, out_ch: usize) -> Vec<u8> {
    let (w, h, dw, dh) = (w as usize, h as usize, dw as usize, dh as usize);
    let mut out = vec![0u8; dw * dh * out_ch];
    let xr: Vec<(usize, usize)> = (0..dw)
        .map(|dx| {
            let a = dx * w / dw;
            let b = ((dx + 1) * w / dw).max(a + 1).min(w);
            (a, b)
        })
        .collect();
    let mut acc = vec![0u32; dw * 4];
    for dy in 0..dh {
        let sy0 = dy * h / dh;
        let sy1 = ((dy + 1) * h / dh).max(sy0 + 1).min(h);
        acc.iter_mut().for_each(|v| *v = 0);
        for sy in sy0..sy1 {
            let row = &src[sy * stride..sy * stride + w * ch];
            for (dx, &(a, b)) in xr.iter().enumerate() {
                let o = &mut acc[dx * 4..dx * 4 + 4];
                for px in row[a * ch..b * ch].chunks_exact(ch) {
                    let (r, g, bl, al) = match ch {
                        1 => (px[0], px[0], px[0], 255),
                        2 => (px[0], px[0], px[0], px[1]),
                        3 => (px[0], px[1], px[2], 255),
                        _ => (px[0], px[1], px[2], px[3]),
                    };
                    o[0] += r as u32;
                    o[1] += g as u32;
                    o[2] += bl as u32;
                    o[3] += al as u32;
                }
            }
        }
        let rows = (sy1 - sy0) as u32;
        for (dx, &(a, b)) in xr.iter().enumerate() {
            let n = rows * (b - a) as u32;
            let d = &mut out[(dy * dw + dx) * out_ch..(dy * dw + dx + 1) * out_ch];
            for (k, v) in d.iter_mut().enumerate() {
                *v = ((acc[dx * 4 + k] + n / 2) / n) as u8;
            }
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn fit_sizes() {
        assert_eq!(fit(512, 512), (380, 380));
        assert_eq!(fit(512, 360), (456, 321));
        assert_eq!(fit(200, 100), (200, 100));
    }

    #[test]
    fn roundtrip_scale() {
        let (w, h) = (912u32, 760u32);
        let mut png_bytes = Vec::new();
        {
            let mut enc = png::Encoder::new(&mut png_bytes, w, h);
            enc.set_color(png::ColorType::Rgb);
            let mut wr = enc.write_header().unwrap();
            let data: Vec<u8> = (0..w * h).flat_map(|i| [(i % 251) as u8, 128, 7]).collect();
            wr.write_image_data(&data).unwrap();
        }
        let dir = std::env::temp_dir().join(format!("pocket-scraper-test-{}", std::process::id()));
        let stem = dir.join("sub/Dr. Mario (USA)");
        fs::create_dir_all(stem.parent().unwrap()).unwrap();
        fs::write(with_ext(&stem, "png"), b"stale").unwrap();
        let out = save_scaled(&png_bytes[..], &stem).unwrap();
        assert_eq!(out, dir.join("sub/Dr. Mario (USA).jpg"));
        assert!(!with_ext(&stem, "png").exists());
        let jpg = fs::read(&out).unwrap();
        assert_eq!(&jpg[..2], &[0xFF, 0xD8]);
        let _ = fs::remove_dir_all(dir);
        assert!(save_scaled(&b"<html>404</html>"[..], Path::new("/nonexistent/x")).is_err());
    }
}
