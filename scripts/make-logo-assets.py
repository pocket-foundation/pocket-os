#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Cut the PocketOS brand logo into transparent UI assets.

Source: docs/brand/pocketos-badge-logo.png (the user's artwork: navy pocket
badge, smiling yellow star, teal band, coral tab, two sparkles, then the
"Pocket" + "OS" wordmark) on an off-white background.

Writes frontend/assets/logo/:
  logo-mark.png            badge + star + sparkles, 256 px tall, light themes
  logo-mark-dark.png       same, with a light sticker rim so the navy body reads on onyx / smoke
  logo-wordmark.png        "PocketOS" lettering only, 96 px tall
  logo-wordmark-dark.png   same, navy "Pocket" recoloured to light ink
  logo-lockup.png          mark + wordmark as drawn in the source, 1024 px wide
  logo-lockup-dark.png     dark variant of the lockup

How the background is removed:
  1. The background colour B is the median of the border pixels.
  2. Pixels within TOL of B that touch the image edge are "outside"; so are the
     enclosed off-white counters of the letters (P, O, e, o). The enclosed
     off-white stitch dashes inside the badge stay opaque.
  3. "Solid" pixels lie more than EDGE px from the outside. Every other
     non-solid pixel takes the colour F of its nearest solid pixel and an alpha
     from projecting it on the B..F line, so anti-aliased edges keep their
     ramp without an off-white fringe. Pixels far off that line (where two
     inks meet near an edge) stay opaque with their own colour.

Needs Pillow, numpy and scipy (dev machine only; the PNGs are committed).
Usage: scripts/make-logo-assets.py [source.png]
"""
from __future__ import annotations

import sys
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import ndimage as nd

ROOT = Path(__file__).resolve().parent.parent
SRC = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "docs/brand/pocketos-badge-logo.png"
OUT = ROOT / "frontend/assets/logo"

TOL = 60          # max channel distance from B that still counts as background
EDGE = 3          # px band (source scale) re-alphaed around every outside region
NAVY = np.array([11, 28, 68], np.float32)
INK_DARK = np.array([0xD2, 0xD2, 0xCE], np.float32)   # Onyx `text`: light ink, never white
RIM = 13          # sticker rim (source px) around badge + star in the dark variant
PAD = 6           # transparent margin (source px) around each crop

MARK_H, WORD_H, LOCKUP_W = 256, 96, 1024


def cut(a: np.ndarray) -> tuple[np.ndarray, np.ndarray, tuple]:
    """Returns straight RGB, alpha 0..1 and the foreground component boxes."""
    border = np.concatenate([a[0], a[-1], a[:, 0], a[:, -1]])
    bg = np.median(border, axis=0)
    d = np.abs(a - bg).max(axis=2)
    fg = d > TOL
    lab, n = nd.label(fg)
    boxes = nd.find_objects(lab)
    # The wordmark letters: components right of the badge whose box reaches the baseline.
    sizes = nd.sum(fg, lab, range(1, n + 1))
    badge = int(np.argmax(sizes)) + 1
    bx1 = boxes[badge - 1][1].stop
    letters = [b for b in boxes if b[1].start > bx1 - 20 and b[0].stop - b[0].start > 150]

    blab, m = nd.label(~fg)
    outside = np.zeros(fg.shape, bool)
    for i, s in enumerate(nd.find_objects(blab), 1):
        comp = blab == i
        touches = s[0].start == 0 or s[1].start == 0 or s[0].stop == a.shape[0] or s[1].stop == a.shape[1]
        cy, cx = (s[0].start + s[0].stop) / 2, (s[1].start + s[1].stop) / 2
        counter = any(L[0].start <= cy < L[0].stop and L[1].start <= cx < L[1].stop for L in letters)
        if touches or counter:
            outside |= comp

    near = nd.binary_dilation(outside, iterations=EDGE)
    solid = ~near
    _, idx = nd.distance_transform_edt(~solid, return_indices=True)
    F = a[idx[0], idx[1]]
    v = F - bg
    p = a - bg
    t = np.clip((p * v).sum(2) / np.maximum((v * v).sum(2), 1e-6), 0, 1)
    resid = np.abs(p - t[..., None] * v).max(axis=2)
    alpha = np.ones(fg.shape, np.float32)
    rgb = a.copy()
    soft = near & ((resid < 28) | outside)
    alpha[soft] = t[soft]
    rgb[soft] = F[soft]
    alpha[outside & (d < 4)] = 0
    return rgb, alpha, (lab, boxes, badge, letters)


def rgba(rgb: np.ndarray, alpha: np.ndarray) -> Image.Image:
    out = np.dstack([np.clip(rgb, 0, 255), np.clip(alpha * 255, 0, 255)]).round().astype(np.uint8)
    return Image.fromarray(out, "RGBA")


def premul_resize(img: Image.Image, size: tuple[int, int]) -> Image.Image:
    """Lanczos on premultiplied pixels so transparent RGB never bleeds into edges."""
    return img.convert("RGBa").resize(size, Image.LANCZOS).convert("RGBA")


def recolour(rgb: np.ndarray, mask: np.ndarray, src: np.ndarray, dst: np.ndarray) -> np.ndarray:
    hit = mask & (np.abs(rgb - src).max(axis=2) < 70)
    out = rgb.copy()
    out[hit] = dst
    return out


def sticker(rgb: np.ndarray, alpha: np.ndarray, body: np.ndarray) -> tuple[np.ndarray, np.ndarray]:
    """Lays the art over an INK_DARK rim grown RIM px around `body` (anti-aliased)."""
    dist = nd.distance_transform_edt(~body)
    rim = np.clip(RIM + 0.5 - dist, 0, 1).astype(np.float32)
    a = alpha + rim * (1 - alpha)
    c = (rgb * alpha[..., None] + INK_DARK * (rim * (1 - alpha))[..., None]) / np.maximum(a, 1e-6)[..., None]
    return c, a


def crop(arr: np.ndarray, box: tuple[int, int, int, int]) -> np.ndarray:
    y0, y1, x0, x1 = box
    return arr[y0:y1, x0:x1]


def save(img: Image.Image, name: str) -> None:
    path = OUT / name
    img.save(path, optimize=True)
    print(f"[PocketOS] {path.relative_to(ROOT)} {img.size[0]}x{img.size[1]}")


def main() -> int:
    a = np.asarray(Image.open(SRC).convert("RGB")).astype(np.float32)
    rgb, alpha, (lab, boxes, badge, letters) = cut(a)
    OUT.mkdir(parents=True, exist_ok=True)

    lx0 = min(b[1].start for b in letters)
    mark_boxes = [b for b in boxes if b[1].stop <= lx0 + 30 and (b[0].stop - b[0].start) * (b[1].stop - b[1].start) > 400]
    my0, my1 = min(b[0].start for b in mark_boxes), max(b[0].stop for b in mark_boxes)
    mx0, mx1 = min(b[1].start for b in mark_boxes), max(b[1].stop for b in mark_boxes)
    wy0, wy1 = min(b[0].start for b in letters), max(b[0].stop for b in letters)
    wx1 = max(b[1].stop for b in letters)

    # Masks: each part's components grown past their anti-aliased edge (and the rim).
    ids = lambda bs: [i + 1 for i, b in enumerate(boxes) if b in bs]
    word_mask = nd.binary_dilation(np.isin(lab, ids(letters)), iterations=EDGE + 3)
    mark_mask = nd.binary_dilation(np.isin(lab, ids(mark_boxes)), iterations=RIM + EDGE + 3) & ~word_mask

    # Dark variant: light ink lettering; badge + star sit on a light sticker rim.
    rgb_d = recolour(rgb, word_mask, NAVY, INK_DARK)
    body = nd.binary_fill_holes(lab == badge)
    rgb_d, alpha_d = sticker(rgb_d, alpha, body)

    P = PAD + RIM
    mbox = (max(my0 - P, 0), my1 + P, max(mx0 - P, 0), mx1 + P)
    wbox = (wy0 - PAD, wy1 + PAD, lx0 - PAD, wx1 + PAD)
    lbox = (mbox[0], mbox[1], mbox[2], wbox[3])
    for suffix, c, al in (("", rgb, alpha), ("-dark", rgb_d, alpha_d)):
        mk = rgba(crop(c, mbox), crop(al * mark_mask, mbox))
        h = MARK_H
        save(premul_resize(mk, (round(mk.width * h / mk.height), h)), f"logo-mark{suffix}.png")
        wd = rgba(crop(c, wbox), crop(al * word_mask, wbox))
        save(premul_resize(wd, (round(wd.width * WORD_H / wd.height), WORD_H)), f"logo-wordmark{suffix}.png")
        lk = rgba(crop(c, lbox), crop(al * (mark_mask | word_mask), lbox))
        save(premul_resize(lk, (LOCKUP_W, round(lk.height * LOCKUP_W / lk.width))), f"logo-lockup{suffix}.png")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
