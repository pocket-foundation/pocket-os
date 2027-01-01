#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Draw the stock lock screen wallpapers (docs/ux/lock-wallpaper.md).

Writes frontend/assets/wallpapers/<name>.png (1024x768) and
<name>.thumb.png (208x156). The six oldest pictures are drawn here, the other
62 in scripts/wallpapers/ (run from here).
core/wall_list.c lists all names. Installed to /usr/share/pocketos/wallpapers.

Style rules (AGENTS.md "Visual taste"): flat shapes only, no gradients, no
logos or characters; families grey / blue / green / yellow / red, the brand
coral once at most. The art is drawn dark so the lock screen's light text
reads on it without help: the script fails when the 90th percentile of the
luma is above LUMA_MAX (the UI dims brighter pictures, see wall_grade()).
The clock (centre, y 190..420) and the status line (top centre) sit on the
calmest part of each picture.

Each picture is drawn at 2x and reduced (anti-aliasing), then stored with a
small palette: all 236 files are near 1.5 MB together.

Needs Pillow, and numpy for the dots_* collections (dev machine only; the PNGs are committed).
Usage: scripts/gen-wallpapers.py
"""
from __future__ import annotations

import math
import random
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw

W, H, SS = 1024, 768, 2
TW, TH = 208, 156
LUMA_MAX = 92
OUT = Path(__file__).resolve().parent.parent / "frontend" / "assets" / "wallpapers"

GREY = ["#151517", "#1C1C1E", "#252527", "#2F2F32", "#3B3B3F"]
BLUE = ["#0E1830", "#132345", "#19305E", "#21417E", "#2F5EC0"]
GREEN = ["#0D2012", "#12301A", "#194224", "#22582F", "#3A8A3F"]
RED = ["#210C0B", "#351210", "#4C1815", "#6A201C", "#B8302A"]
YELLOW = ["#2B2408", "#473B0C", "#6B5910", "#E0B400"]
MOON = "#D9C87A"
CORAL = "#EE5236"


def canvas(bg: str) -> tuple[Image.Image, ImageDraw.ImageDraw]:
    im = Image.new("RGB", (W * SS, H * SS), bg)
    return im, ImageDraw.Draw(im)


def s(v: float) -> int:
    return int(round(v * SS))


def band(d: ImageDraw.ImageDraw, fill: str, base: float, amp: float, period: float, phase: float) -> None:
    """Everything below a sine edge."""
    pts = [(s(x), s(base + amp * math.sin((x + phase) * 2 * math.pi / period))) for x in range(0, W + 9, 8)]
    d.polygon(pts + [(s(W), s(H)), (0, s(H))], fill=fill)


def hills() -> Image.Image:
    im, d = canvas(BLUE[0])
    d.ellipse([s(826), s(96), s(902), s(172)], fill=MOON)
    band(d, BLUE[1], 500, 34, 900, 120)
    band(d, BLUE[2], 566, 42, 700, 520)
    band(d, BLUE[3], 640, 30, 560, 60)
    band(d, BLUE[1], 706, 22, 420, 300)
    return im


def keycaps() -> Image.Image:
    im, d = canvas(GREY[0])
    rnd = random.Random(7)
    pitch, key, rad = 128, 108, 18
    for row in range(6):
        for col in range(8):
            x, y = col * pitch + 10, row * pitch + 10
            tone = GREY[1] if rnd.random() < 0.72 else GREY[2]
            if (col, row) == (6, 4):
                tone = CORAL
            elif (col, row) == (1, 5):
                tone = BLUE[3]
            d.rounded_rectangle([s(x), s(y), s(x + key), s(y + key)], radius=s(rad), fill=tone)
    return im


def waves() -> Image.Image:
    im, d = canvas(GREEN[0])
    band(d, GREEN[1], 470, 16, 340, 0)
    band(d, GREEN[2], 540, 16, 340, 110)
    band(d, GREEN[3], 610, 16, 340, 220)
    band(d, GREEN[2], 676, 16, 340, 330)
    band(d, GREEN[1], 730, 14, 340, 440)
    return im


def rings() -> Image.Image:
    im, d = canvas(GREY[0])
    cx, cy = 512, 880
    for rad, tone in [(640, GREY[1]), (520, YELLOW[0]), (400, YELLOW[1]), (280, YELLOW[2]), (140, YELLOW[3])]:
        d.ellipse([s(cx - rad), s(cy - rad), s(cx + rad), s(cy + rad)], fill=tone)
    return im


def stripes() -> Image.Image:
    im, d = canvas(RED[0])
    tones = [RED[1], RED[2], RED[3], RED[2], RED[1], RED[0]]
    width = 96
    for i, tone in enumerate(tones):
        x0 = 420 + i * width          # where the band meets the bottom edge
        d.polygon([(s(x0), s(H)), (s(x0 + width), s(H)), (s(x0 + width + H), 0), (s(x0 + H), 0)], fill=tone)
    return im


def dots() -> Image.Image:
    im, d = canvas(GREY[1])
    pitch, rad = 64, 9
    lit = {(3, 9): BLUE[4], (12, 8): GREEN[4], (5, 10): YELLOW[3], (14, 2): RED[4], (1, 1): CORAL}
    for row in range(H // pitch):
        for col in range(W // pitch):
            cx, cy = col * pitch + pitch // 2, row * pitch + pitch // 2
            tone = lit.get((col, row), GREY[3])
            big = (col, row) in lit
            rr = rad + 3 if big else rad
            d.ellipse([s(cx - rr), s(cy - rr), s(cx + rr), s(cy + rr)], fill=tone)
    return im


WALLPAPERS = [("hills", hills), ("keycaps", keycaps), ("waves", waves), ("rings", rings),
              ("stripes", stripes), ("dots", dots)]


def luma_p90(im: Image.Image) -> int:
    hist = im.convert("L").histogram()
    need, acc = sum(hist) * 0.9, 0
    for v, n in enumerate(hist):
        acc += n
        if acc >= need:
            return v
    return 255


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    total = 0
    for name, draw in WALLPAPERS:
        full = draw().resize((W, H), Image.LANCZOS)
        p90 = luma_p90(full)
        if p90 > LUMA_MAX:
            raise SystemExit(f"{name}: luma p90 {p90} > {LUMA_MAX}: too bright for the lock screen text")
        thumb = full.resize((TW, TH), Image.LANCZOS)
        for im, path in ((full, OUT / f"{name}.png"), (thumb, OUT / f"{name}.thumb.png")):
            im.quantize(colors=128, method=Image.MAXCOVERAGE, dither=Image.NONE).save(path, optimize=True)
            total += path.stat().st_size
            print(f"{path.name:22s} {path.stat().st_size:7d} B  p90 {p90}")
    print(f"total {total / 1024:.0f} KB")
    for part in ("nature_sky", "shapes_patterns", "little_things", "games", "dots_dials", "dots_space", "dots_signals", "dots_places", "dots_life"):
        subprocess.run([sys.executable, str(Path(__file__).resolve().parent / "wallpapers" / f"{part}.py")], check=True)


if __name__ == "__main__":
    main()
