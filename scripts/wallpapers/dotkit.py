# SPDX-License-Identifier: AGPL-3.0-only
"""What the Console UI wallpapers share: round dots, halftones, the calm place behind the clock, small files.

A picture is a function that gets an empty Pic and draws on it; dots_*.py hold
them, each with a list WALLS = [(name, function)] and a call to run(WALLS).

Rules built in (docs/ux/lock-wallpaper.md): 1024 x 768, near-black ground, tones
between the ground and the clock's cream. Whatever lies behind the clock and the
date (CLOCK) is held at CALM of the way to cream, so the clock's own dots always
stand out. Drawn at 4x and reduced; dots sit on whole pixels, which keeps the
files small. Fixed seeds: the same script gives the same bytes.

Needs Pillow and numpy (dev machine only). WALL_OUT=<dir> writes elsewhere.
"""
from __future__ import annotations

import math
import os
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

W, H, SS = 1024, 768, 4
TW, TH = 208, 156
LUMA_MAX = 92                       # 90th percentile of the whole picture
CALM_MAX = 52                       # brightest pixel behind the clock
TARGET, MAX_FULL, MAX_THUMB = 25 * 1024, 60 * 1024, 7 * 1024
OUT = Path(os.environ.get("WALL_OUT") or Path(__file__).resolve().parents[2] / "frontend" / "assets" / "wallpapers")

BG = (13, 13, 14)
CREAM = (240, 232, 217)
ORANGE = (255, 90, 31)
GREEN, BLUE, RED, YELLOW = (88, 146, 98), (74, 112, 186), (186, 62, 52), (216, 174, 52)
CLOCK = (124, 203, 900, 510)        # the clock, the date and the battery
CALM = 0.13


def mix(a, b, t):
    return tuple(int(round(p + (q - p) * t)) for p, q in zip(a, b))


def calm(x: float, y: float) -> float:
    """How bright a dot may be here: CALM behind the clock, 1 from 34 px outside."""
    x0, y0, x1, y1 = CLOCK
    far = math.hypot(max(x0 - x, 0, x - x1), max(y0 - y, 0, y - y1))
    return CALM + (1 - CALM) * min(1.0, far / 34) ** 1.5


def clamp(v, a=0.0, b=1.0):
    return max(a, min(b, v))


def smooth(a, b, v):
    t = clamp((v - a) / (b - a))
    return t * t * (3 - 2 * t)


def sheet(fill=0):
    """A grey drawing (1024 x 768) to be turned into dots by Pic.half()."""
    im = Image.new("L", (W, H), fill)
    return im, ImageDraw.Draw(im)


def foot(im, by=0.62):
    """Large bright shapes fade towards the foot, where the key hints are read."""
    yy = np.arange(H)[:, None]
    return np.asarray(im, dtype=np.float64) * (1 - by * np.clip((yy - 590) / 80, 0, 1))


class Pic:
    def __init__(self):
        self.im = Image.new("RGB", (W * SS, H * SS), BG)
        self.d = ImageDraw.Draw(self.im)

    def tone(self, x, y, t, c=CREAM):
        t = min(t, calm(x, y))
        return mix(BG, c, round(clamp(t) * 24) / 24 if t > 0.16 else round(t * 50) / 50)

    def dot(self, x, y, r, t=1.0, c=CREAM):
        if t <= 0.015 or r < 0.5 or not (-r < x < W + r and -r < y < H + r):
            return
        x, y = (round(x), round(y)) if r < 9 else (x, y)
        r = round(r * 4) / 4
        self.d.ellipse([(x - r) * SS, (y - r) * SS, (x + r) * SS - 1, (y + r) * SS - 1], fill=self.tone(x, y, t, c))

    def hole(self, x, y, r):
        self.d.ellipse([(x - r) * SS, (y - r) * SS, (x + r) * SS - 1, (y + r) * SS - 1], fill=BG)

    def poly(self, pts, t, c=CREAM):
        self.d.polygon([(x * SS, y * SS) for x, y in pts], fill=mix(BG, c, t))

    def path(self, pts, step, r, t=1.0, c=CREAM):
        """Dots at even steps along a line of points; r and t may be functions of the way along (0..1)."""
        for x, y, u in walk(pts, step):
            self.dot(x, y, r(u) if callable(r) else r, t(u) if callable(t) else t, c)

    def half(self, src, pitch, rmax, c=CREAM, tmin=0.14, tmax=1.0, rmin=1.0, ox=None, oy=None, stagger=False, floor=0.03):
        """Halftone: a grid of dots, each as large and bright as the drawing is there."""
        a = np.asarray(src, dtype=np.float64)
        a = a / 255 if a.max() > 1.001 else a
        ox = pitch // 2 if ox is None else ox
        oy = pitch // 2 if oy is None else oy
        k = max(1, pitch // 3)
        for j, y in enumerate(range(oy, H + pitch, pitch)):
            for x in range(ox + (pitch // 2 if stagger and j % 2 else 0), W + pitch, pitch):
                part = a[max(0, y - k):y + k + 1, max(0, x - k):x + k + 1]
                v = float(part.mean()) if part.size else 0.0
                if v > floor:
                    v = round(v * 16) / 16 if v > 1 / 16 else 1 / 16
                    self.dot(x, y, rmin + (rmax - rmin) * math.sqrt(v), tmin + (tmax - tmin) * v, c)


def walk(pts, step):
    lens = [0.0]
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        lens.append(lens[-1] + math.hypot(x1 - x0, y1 - y0))
    total, i, out = lens[-1], 0, []
    n = max(1, int(total / step))
    for k in range(n + 1):
        at = min(total, k * step)
        while i < len(pts) - 2 and lens[i + 1] < at:
            i += 1
        f = (at - lens[i]) / ((lens[i + 1] - lens[i]) or 1)
        out.append((pts[i][0] + (pts[i + 1][0] - pts[i][0]) * f, pts[i][1] + (pts[i + 1][1] - pts[i][1]) * f, k / n))
    return out


def arc(cx, cy, r, a0, a1, n=120, ry=None):
    """Points of an arc; degrees, 0 = up, clockwise."""
    ry = r if ry is None else ry
    return [(cx + r * math.sin(math.radians(a0 + (a1 - a0) * i / n)),
             cy - ry * math.cos(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + 1)]


def ball(cx, cy, r, light=(-0.5, -0.6, 0.62), dark=0.06):
    """A lit sphere as a grey field (0..1)."""
    yy, xx = np.mgrid[0:H, 0:W]
    nx, ny = (xx - cx) / r, (yy - cy) / r
    rr = nx * nx + ny * ny
    nz = np.sqrt(np.clip(1 - rr, 0, 1))
    n = math.sqrt(sum(v * v for v in light))
    lit = np.clip((nx * light[0] + ny * light[1] + nz * light[2]) / n, 0, 1)
    return np.where(rr <= 1, dark + (1 - dark) * lit, 0.0)


# --- files -------------------------------------------------------------------

def luma(im):
    return np.asarray(im.convert("L"))


def p90(im):
    return int(np.percentile(luma(im), 90))


def behind(im):
    x0, y0, x1, y1 = CLOCK
    return int(luma(im)[y0:y1, x0:x1].max())


def save(im, path, sizes):
    """A palette PNG with the largest palette that meets the size asked for."""
    px = np.asarray(im.convert("RGB")).reshape(-1, 3)
    key = px[:, 0].astype(np.int64) << 16 | px[:, 1].astype(np.int64) << 8 | px[:, 2]
    uniq, inv, cnt = np.unique(key, return_inverse=True, return_counts=True)
    col = np.stack([uniq >> 16, uniq >> 8 & 255, uniq & 255], 1).astype(np.float64)
    pal, left = [], np.full(len(col), 1e9)
    while len(pal) < 64 and left.max() > 0:
        best = int(np.argmax(left * np.sqrt(cnt)))
        pal.append(col[best])
        left = np.minimum(left, ((col - col[best]) ** 2).sum(1))
    for limit, n in sizes:
        use = np.array(pal[:n])
        near = ((col[:, None, :] - use[None]) ** 2).sum(2).argmin(1)
        out = Image.fromarray(near[inv].reshape(im.size[1], im.size[0]).astype(np.uint8))
        out.putpalette([int(v) for c in use for v in c])
        out.save(path, optimize=True)
        if path.stat().st_size <= limit:
            break
    return path.stat().st_size


def run(walls):
    OUT.mkdir(parents=True, exist_ok=True)
    only, total, bad = set(sys.argv[1:]), 0, []
    for name, draw in walls:
        if only and name not in only:
            continue
        pic = Pic()
        draw(pic)
        full = pic.im.resize((W, H), Image.BOX)
        a = save(full, OUT / f"{name}.png", [(TARGET, 48), (TARGET, 32), (TARGET, 24), (TARGET, 16)])
        b = save(full.resize((TW, TH), Image.LANCZOS), OUT / f"{name}.thumb.png", [(4096, 32), (4096, 16)])
        total += a + b
        print(f"{name:12s} {a:6d} B  thumb {b:5d} B  p90 {p90(full):3d}  behind the clock {behind(full):3d}")
        if p90(full) > LUMA_MAX or behind(full) > CALM_MAX or a > MAX_FULL or b > MAX_THUMB:
            bad.append(name)
    print(f"total {total / 1024:.0f} KB")
    if bad:
        raise SystemExit("too bright or too large: " + ", ".join(bad))
