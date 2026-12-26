#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-only
"""Draw 20 stock lock screen wallpapers: the collections "shapes" and "patterns".

One function per picture returns a 1024x768 RGB image; WALLS lists them in
order as (name, collection, function). Running the file writes <name>.png and
<name>.thumb.png (208x156) to frontend/assets/wallpapers, and fails when a
picture is too bright for light text (luma p90 over LUMA_MAX) or a file is too
large. Same rules as scripts/gen-wallpapers.py: flat fills only, families grey /
blue / green / yellow / red, coral at most once, calm behind the clock
(centre, y 190..420) and the status line (top centre). Drawn at 2x, reduced.

Needs Pillow only. No network, fixed seeds: the output never changes.
Usage: shapes_patterns.py [name ...]
"""
from __future__ import annotations

import math
import random
import sys
from pathlib import Path

from PIL import Image, ImageDraw

W, H, SS = 1024, 768, 2
TW, TH = 208, 156
LUMA_MAX = 92
MAX_FULL, MAX_THUMB = 25 * 1024, 4 * 1024
OUT = Path(__file__).resolve().parents[2] / "frontend" / "assets" / "wallpapers"

GREY = ["#151517", "#1C1C1E", "#252527", "#2F2F32", "#3B3B3F", "#4C4C51", "#77777C"]
BLUE = ["#0B1428", "#0E1830", "#132345", "#19305E", "#21417E", "#2F5EC0", "#7C9DE6"]
GREEN = ["#0A1A0F", "#0D2012", "#12301A", "#194224", "#22582F", "#2E7436", "#46A040"]
RED = ["#1A0A0A", "#210C0B", "#351210", "#4C1815", "#6A201C", "#8E2822", "#B8302A"]
YELLOW = ["#1E1A0A", "#2B2408", "#473B0C", "#6B5910", "#A88A10", "#E0B400"]
CREAM = "#D9C87A"
CORAL = "#EE5236"


# --- helpers ---------------------------------------------------------------

def canvas(bg: str) -> tuple[Image.Image, ImageDraw.ImageDraw]:
    im = Image.new("RGB", (W * SS, H * SS), bg)
    return im, ImageDraw.Draw(im)


def done(im: Image.Image) -> Image.Image:
    return im.resize((W, H), Image.LANCZOS)


def s(v: float) -> int:
    return int(round(v * SS))


def rgb(c: str) -> tuple[int, int, int]:
    return int(c[1:3], 16), int(c[3:5], 16), int(c[5:7], 16)


def mix(a: str, b: str, t: float) -> str:
    """a at t = 0, b at t = 1."""
    return "#%02X%02X%02X" % tuple(round(p + (q - p) * t) for p, q in zip(rgb(a), rgb(b)))


def poly(d, pts, fill) -> None:
    d.polygon([(s(x), s(y)) for x, y in pts], fill=fill)


def disc(d, cx, cy, r, fill) -> None:
    d.ellipse([s(cx - r), s(cy - r), s(cx + r), s(cy + r)], fill=fill)


def rect(d, x0, y0, x1, y1, fill) -> None:
    d.rectangle([s(x0), s(y0), s(x1) - 1, s(y1) - 1], fill=fill)


def pill(d, x0, y0, x1, y1, r, fill) -> None:
    d.rounded_rectangle([s(x0), s(y0), s(x1) - 1, s(y1) - 1], radius=s(r), fill=fill)


def pie(d, cx, cy, r, a0, a1, fill) -> None:
    d.pieslice([s(cx - r), s(cy - r), s(cx + r), s(cy + r)], a0, a1, fill=fill)


def blob(d, pts, fill, steps=24) -> None:
    """Closed smooth curve through pts (Catmull-Rom)."""
    out, n = [], len(pts)
    for i in range(n):
        p0, p1, p2, p3 = pts[i - 1], pts[i], pts[(i + 1) % n], pts[(i + 2) % n]
        for k in range(steps):
            t = k / steps
            out.append(tuple(0.5 * (2 * p1[a] + (p2[a] - p0[a]) * t
                                    + (2 * p0[a] - 5 * p1[a] + 4 * p2[a] - p3[a]) * t * t
                                    + (3 * p1[a] - p0[a] - 3 * p2[a] + p3[a]) * t ** 3) for a in (0, 1)))
    poly(d, out, fill)


def edge(x: float, y: float) -> float:
    """0 behind the clock and status line, rising to 1 away from them."""
    clock = math.hypot((x - 512) / 400, (y - 300) / 190)
    status = math.hypot((x - 512) / 300, y / 90)
    t = min(1.0, max(0.0, (min(clock, status + 0.25) - 0.75) / 0.75))
    return t * t * (3 - 2 * t)


# --- shapes ----------------------------------------------------------------

def facets() -> Image.Image:
    im, d = canvas(GREEN[1])
    p = {  # hand-set corners of one big cut stone growing from the foot
        "a": (-20, 470), "b": (190, 350), "c": (430, 470), "e": (640, 440), "f": (850, 250), "g": (1044, 330),
        "h": (120, 600), "i": (330, 640), "j": (560, 590), "k": (760, 560), "l": (930, 520),
        "m": (-20, 788), "n": (230, 788), "o": (470, 788), "p": (700, 788), "q": (900, 788), "r": (1044, 788),
        "s": (1044, 60), "t": (-20, 180)}
    faces = [("tba", 2), ("fgs", 2), ("abh", 4), ("bci", 3), ("bhi", 5), ("ahm", 3), ("hmn", 2), ("hin", 4), ("cij", 4),
             ("cej", 2), ("ejk", 5), ("efk", 3), ("fkl", 4), ("fgl", 5), ("glr", 3), ("lqr", 5), ("klq", 6),
             ("kpq", 4), ("jkp", 3), ("ijo", 2), ("ino", 3), ("jop", 5)]
    for tri, tone in faces:
        poly(d, [p[c] for c in tri], GREEN[tone])
    return done(im)


def arches() -> Image.Image:
    im, d = canvas(BLUE[1])

    def arch(cx, top, half, tones, step):
        for i, tone in enumerate(tones):
            r = half - i * step
            pie(d, cx, top + half, r, 180, 360, tone)
            rect(d, cx - r, top + half, cx + r, H, tone)

    arch(890, 150, 170, [BLUE[2], BLUE[3], BLUE[2]], 48)
    arch(110, 260, 180, [RED[4], RED[3], RED[2]], 50)
    arch(690, 470, 150, [RED[6], RED[4], RED[2]], 44)
    arch(330, 500, 140, [BLUE[5], BLUE[4], BLUE[2]], 42)
    arch(506, 620, 100, [BLUE[3], BLUE[2], BLUE[0]], 32)
    arch(900, 600, 112, [YELLOW[5], YELLOW[3], YELLOW[1]], 34)
    return done(im)


def drift() -> Image.Image:
    im, d = canvas(BLUE[2])
    blob(d, [(-60, 90), (60, 40), (190, 70), (230, 170), (130, 240), (10, 330), (-90, 260)], BLUE[3])
    blob(d, [(800, -50), (960, -70), (1080, 40), (1070, 260), (940, 290), (880, 190), (780, 110)], BLUE[4])
    blob(d, [(-90, 520), (60, 450), (210, 500), (270, 620), (400, 690), (400, 820), (150, 860), (-90, 840)], BLUE[5])
    blob(d, [(90, 590), (170, 600), (200, 680), (130, 720), (60, 670)], BLUE[2])
    blob(d, [(640, 720), (700, 560), (840, 500), (980, 540), (1080, 480), (1120, 700), (1020, 860), (720, 860)], GREEN[5])
    blob(d, [(800, 620), (880, 590), (940, 640), (900, 720), (810, 710)], GREEN[2])
    blob(d, [(455, 560), (505, 525), (560, 545), (570, 595), (510, 620), (460, 605)], CREAM)
    return done(im)


def quarters() -> Image.Image:
    im, d = canvas(GREY[1])
    t = 256

    def tile(c, r, bg, fg, kind):
        x, y = c * t, r * t
        cell = Image.new("RGB", (t * SS, t * SS), bg)
        q = ImageDraw.Draw(cell)
        corner = {"tl": (0, 0), "tr": (t, 0), "bl": (0, t), "br": (t, t)}
        if kind in corner:
            disc(q, *corner[kind], t, fg)
        elif kind == "disc":
            disc(q, t / 2, t / 2, t * 0.34, fg)
        elif kind == "up":
            disc(q, t / 2, t, t / 2, fg)
        elif kind == "leaf":
            a, b = Image.new("L", cell.size, 0), Image.new("L", cell.size, 0)
            disc(ImageDraw.Draw(a), 0, t, t, 255)
            disc(ImageDraw.Draw(b), t, 0, t, 255)
            cell.paste(fg, (0, 0), Image.composite(a, b, b))
        im.paste(cell, (s(x), s(y)))

    tile(0, 0, GREY[2], RED[4], "br")
    tile(1, 0, GREY[1], GREY[2], "bl")
    tile(2, 0, GREY[1], GREY[2], "br")
    tile(3, 0, GREY[2], BLUE[4], "leaf")
    tile(0, 1, GREY[1], GREEN[4], "leaf")
    tile(1, 1, GREY[2], GREY[1], "tr")
    tile(2, 1, GREY[2], GREY[1], "tl")
    tile(3, 1, GREY[1], YELLOW[2], "bl")
    tile(0, 2, BLUE[3], BLUE[5], "tr")
    tile(1, 2, GREEN[3], GREEN[5], "disc")
    tile(2, 2, RED[3], RED[6], "tl")
    tile(3, 2, GREY[3], YELLOW[5], "up")
    return done(im)


def ribbon() -> Image.Image:
    im, d = canvas(GREY[1])
    h = 104
    path = [(1100, -90), (800, 60), (980, 250), (700, 420), (900, 590), (210, 500), (330, 640), (-60, 700)]
    seg = list(zip(path, path[1:]))
    tones = [YELLOW[3], YELLOW[2], YELLOW[3], YELLOW[2], YELLOW[5], YELLOW[2], YELLOW[3]]
    for i in (1, 3, 5, 0, 2, 6, 4):
        (x0, y0), (x1, y1) = seg[i]
        poly(d, [(x0, y0), (x1, y1), (x1, y1 + h), (x0, y0 + h)], tones[i])
    return done(im)


def overlap() -> Image.Image:
    im, d = canvas(GREY[1])
    a, b = Image.new("L", im.size, 0), Image.new("L", im.size, 0)
    disc(ImageDraw.Draw(a), 260, 705, 290, 255)
    poly(ImageDraw.Draw(b), [(430, 570), (840, 440), (980, 840), (560, 990)], 255)
    im.paste(GREEN[4], (0, 0), a)
    im.paste(BLUE[4], (0, 0), b)
    im.paste(RED[6], (0, 0), Image.composite(a, Image.new("L", im.size, 0), b))
    return done(im)


def cubes() -> Image.Image:
    im, d = canvas(GREY[2])
    a = 96  # half width of a cube

    def cube(cx, top, tones):
        h = a * 0.577
        poly(d, [(cx, top), (cx + a, top + h), (cx, top + 2 * h), (cx - a, top + h)], tones[0])
        poly(d, [(cx - a, top + h), (cx, top + 2 * h), (cx, top + 4 * h), (cx - a, top + 3 * h)], tones[1])
        poly(d, [(cx + a, top + h), (cx, top + 2 * h), (cx, top + 4 * h), (cx + a, top + 3 * h)], tones[2])

    g = (GREY[5], GREY[3], GREY[1])
    step = a * 0.577
    # (column in half widths from the centre, level in half heights from the foot)
    stack = [(-5, 9), (5, 11), (-4, 6), (-2, 4), (4, 8), (6, 8), (-6, 6), (-5, 3), (-3, 3), (-1, 1), (1, 1), (3, 5),
             (5, 5), (0, -2), (-4, 0), (-2, -2), (2, 2), (4, 2), (6, 2), (-6, 0), (3, -1), (1, -3), (5, -1), (-3, -3), (-5, -3)]
    lit = {(3, 5): (BLUE[5], BLUE[4], BLUE[3]), (-4, 0): (YELLOW[5], YELLOW[3], YELLOW[2])}
    for c, lv in sorted(stack, key=lambda v: -v[1]):
        cube(512 + c * a, 700 - lv * step, lit.get((c, lv), g))
    return done(im)


def bloom() -> Image.Image:
    im, d = canvas(RED[1])
    cx, cy = 880, 700

    def petal(deg, length, half, light, dark):
        a = math.radians(deg)
        ux, uy = math.cos(a), math.sin(a)
        for sg, tone in ((1, light), (-1, dark)):
            pts = [(0, 0)]
            for k in range(1, 41):
                t = k / 40
                v = sg * half * math.sin(math.pi * t ** 1.5) ** 0.8 if t < 1 else 0
                pts.append((length * t, v))
            poly(d, [(cx + u * ux - v * uy, cy + u * uy + v * ux) for u, v in pts], tone)

    for k in range(8):
        petal(k * 45 + 22.5, 500, 118, RED[3], RED[2])
    for k in range(8):
        petal(k * 45, 345, 90, RED[6], RED[5])
    disc(d, cx, cy, 68, YELLOW[5])
    return done(im)


def balance() -> Image.Image:
    im, d = canvas("#34363A")
    rect(d, 0, 700, W, H, GREY[2])
    pie(d, 512, 588, 112, 0, 180, BLUE[5])                # rocker, stands on the floor
    pill(d, 170, 560, 854, 590, 15, GREY[1])              # plank
    disc(d, 258, 490, 70, RED[6])
    pill(d, 660, 500, 816, 560, 10, GREEN[5])
    poly(d, [(676, 500), (800, 500), (738, 408)], YELLOW[5])
    pill(d, 372, 520, 452, 560, 8, GREY[5])
    return done(im)


def bends() -> Image.Image:
    im, d = canvas(BLUE[2])
    w = 46

    def corner(ox, oy, sx, sy, r0, tones):
        """Parallel bands that arrive level and leave upright round one bend."""
        for i, tone in enumerate(tones):
            r = r0 + (len(tones) - i) * w
            box = Image.new("L", im.size, 0)
            q = ImageDraw.Draw(box)
            for rr, v in ((r, 255), (r - w, 0)):
                disc(q, ox, oy, rr, v)
            cut = Image.new("L", im.size, 0)
            x0, x1 = (ox, W) if sx > 0 else (0, ox)
            y0, y1 = (oy, H) if sy > 0 else (0, oy)
            rect(ImageDraw.Draw(cut), x0, y0, x1, y1, 255)
            im.paste(tone, (0, 0), Image.composite(box, Image.new("L", im.size, 0), cut))
            ya, yb = sorted((oy + sy * r, oy + sy * (r - w)))
            xa, xb = sorted((ox + sx * r, ox + sx * (r - w)))
            rect(d, *((0, ya, ox, yb) if sx > 0 else (ox, ya, W, yb)), tone)
            rect(d, *((xa, 0, xb, oy) if sy > 0 else (xa, oy, xb, H)), tone)

    corner(740, 460, 1, 1, 50, [RED[4], RED[6], CREAM, BLUE[5]])
    return done(im)


# --- patterns --------------------------------------------------------------

def scales() -> Image.Image:
    im, d = canvas(BLUE[1])
    rnd = random.Random(11)
    r = 64
    for row in range(-1, 26):
        cy = row * r / 2
        for col in range(-1, 10):
            cx = col * 2 * r + (r if row % 2 else 0)
            t = max(0.0, (cy - 330) / 460) + rnd.uniform(-0.08, 0.08)
            tone = mix(BLUE[2], BLUE[5], min(1, max(0, round(t * 7) / 7)))
            disc(d, cx, cy, r, BLUE[1])
            disc(d, cx, cy, r - 5, tone)
    return done(im)


def plaid() -> Image.Image:
    im, _ = canvas(GREEN[1])
    sett = [(0, 256, GREEN[2]), (20, 92, GREEN[4]), (60, 72, YELLOW[2]), (148, 220, BLUE[2]), (178, 190, RED[5])]
    line = [GREEN[2]] * 256
    for a, b, tone in sett:
        line[a:b] = [tone] * (b - a)
    runs, x = [], 0
    while x < 256:
        e = x
        while e < 256 and line[e] == line[x]:
            e += 1
        runs.append((x, e, line[x]))
        x = e
    d = ImageDraw.Draw(im)

    def cross(a, b):
        return a if a == b else mix(a, b, 0.3 if a == RED[5] else 0.7 if b == RED[5] else 0.5)

    for oy in range(4 - 256, H, 256):
        for ya, yb, ty in runs:
            for ox in range(72 - 256, W, 256):
                for xa, xb, tx in runs:
                    rect(d, ox + xa, oy + ya, ox + xb, oy + yb, cross(tx, ty))
    return done(im)


def hive() -> Image.Image:
    im, d = canvas(YELLOW[0])
    rnd = random.Random(5)
    r = 60
    dx, dy = 104, 90
    lit = {(1, 7): YELLOW[5], (2, 7): YELLOW[4], (7, 6): YELLOW[4], (8, 1): YELLOW[4], (8, 7): YELLOW[5]}
    for row in range(-1, 10):
        for col in range(-1, 11):
            cx, cy = col * dx + (dx / 2 if row % 2 else 0), row * dy + 20
            t = edge(cx, cy) * (0.45 + 0.35 * (cy > 420)) + rnd.choice([0, 0.12, 0.24])
            tone = lit.get((col, row), mix(YELLOW[1], YELLOW[3], round(min(1, t) * 5) / 5))
            poly(d, [(cx + (r - 5) * math.sin(k * math.pi / 3), cy + (r - 5) * math.cos(k * math.pi / 3))
                     for k in range(6)], tone)
    return done(im)


def weave() -> Image.Image:
    p, g, n = 104, 6, 14                                  # drawn square, then turned by 45 degrees
    big = Image.new("RGB", (p * n * SS, p * n * SS), GREY[0])
    d = ImageDraw.Draw(big)
    warp = {3: BLUE[5], 4: BLUE[4], 10: RED[5]}
    weft = {10: YELLOW[4], 11: YELLOW[3]}
    for col in range(n):
        rect(d, col * p + g, 0, col * p + p - g, n * p, warp.get(col, GREY[3]))
    for row in range(n):
        for col in range(row % 2, n, 2):
            x, y = col * p, row * p
            rect(d, x, y, x + p, y + p, GREY[0])
            pill(d, x - 3, y + g, x + p + 3, y + p - g, 14, weft.get(row, GREY[2]))
    big = big.rotate(45, Image.BICUBIC)
    x, y = (big.width - W * SS) // 2, (big.height - H * SS) // 2
    return done(big.crop((x, y, x + W * SS, y + H * SS)))


def terrazzo() -> Image.Image:
    im, d = canvas("#3A3C40")
    rnd = random.Random(21)
    placed = []
    tones = [GREY[2]] * 4 + [GREY[5]] * 4 + [GREY[1]] * 2 + [BLUE[5], BLUE[4], RED[5], GREEN[5], YELLOW[4], GREY[6]]
    for size, tries in ((62, 200), (38, 420), (22, 420)):
        for _ in range(tries):
            x, y = rnd.uniform(-10, W + 10), rnd.uniform(-10, H + 10)
            r = size * rnd.uniform(0.8, 1.2)
            if any(math.hypot(x - a, y - b) < r + c + 6 for a, b, c in placed):
                continue
            placed.append((x, y, r))
            n = rnd.choice([4, 5, 5, 6])
            a0 = rnd.uniform(0, 6.28)
            pts = [(x + r * rnd.uniform(0.72, 1) * math.cos(a0 + (k + rnd.uniform(-0.25, 0.25)) * 6.283 / n),
                    y + r * rnd.uniform(0.72, 1) * math.sin(a0 + (k + rnd.uniform(-0.25, 0.25)) * 6.283 / n))
                   for k in range(n)]
            tone = rnd.choice(tones)
            e = edge(x, y)
            poly(d, pts, tone if e > 0.6 else mix("#3A3C40", rnd.choice([GREY[2], GREY[5]]), 0.45))
    return done(im)


def meander() -> Image.Image:
    im, d = canvas(GREY[1])
    rnd = random.Random(34)
    t, lw = 64, 22
    cols, rows = W // t, H // t
    root: dict = {}

    def find(a):
        root.setdefault(a, a)
        while root[a] != a:
            a = root[a]
        return a

    arcs = []
    for r in range(rows):
        for c in range(cols):
            n, w, so, e = ("h", c, r), ("v", c, r), ("h", c, r + 1), ("v", c + 1, r)
            x, y = c * t, r * t
            if rnd.random() < 0.5:
                pairs = [(n, w, x, y, 0), (so, e, x + t, y + t, 180)]
            else:
                pairs = [(n, e, x + t, y, 90), (so, w, x, y + t, 270)]
            for a, b, cx, cy, ang in pairs:
                root[find(a)] = find(b)
                arcs.append((a, cx, cy, ang))
    size: dict = {}
    for a, cx, cy, _ in arcs:
        size.setdefault(find(a), []).append((cx, cy))
    ranked = sorted((k for k, v in size.items() if len(v) >= 10 and not any(400 < x < 630 and y > 680 for x, y in v) and sum(edge(*p) for p in v) / len(v) > 0.72),
                    key=lambda k: -len(size[k]))
    tones = dict(zip(ranked, [YELLOW[4], RED[5], BLUE[5], GREEN[5], RED[4], YELLOW[3], BLUE[4], GREEN[4]]))
    for a, cx, cy, ang in arcs:
        rr = t / 2 + lw / 2
        d.arc([s(cx - rr), s(cy - rr), s(cx + rr) - 1, s(cy + rr) - 1], ang, ang + 90,
              fill=tones.get(find(a), GREY[3]), width=s(lw))
    return done(im)


def quilt() -> Image.Image:
    im, d = canvas(BLUE[1])
    rnd = random.Random(8)
    t = 128
    pairs = [(BLUE[3], BLUE[4]), (RED[3], RED[5]), (GREY[3], GREY[5]), (BLUE[2], YELLOW[3]), (BLUE[2], BLUE[5])]
    for r in range(3):
        for c in range(4):
            lo, hi = pairs[(c * 2 + r * 3 + rnd.randrange(2)) % len(pairs)]
            for k, (i, j) in enumerate([(0, 0), (1, 0), (1, 1), (0, 1)]):
                x, y = c * 2 * t + i * t, r * 2 * t + j * t
                q = 0.2 + 0.8 * round(edge(x + 64, y + 64) * 3) / 3
                a, b = mix(BLUE[2], lo, q), mix(BLUE[2], hi, q)
                rect(d, x, y, x + t, y + t, a)
                p = [(x, y), (x + t, y), (x + t, y + t), (x, y + t)]
                poly(d, [p[k], p[(k + 1) % 4], p[(k + 2) % 4]], b)
    return done(im)


def contours() -> Image.Image:
    gw, gh, q = 256, 192, 4
    humps = [(150, 640, 230, 1.0), (900, 160, 210, 0.9), (830, 680, 170, 0.95), (60, 90, 170, 0.6), (430, 820, 160, 0.4),
             (560, 300, 330, -0.35)]
    f = Image.new("F", (gw, gh))
    f.putdata([sum(k * math.exp(-((x * q - a) ** 2 + (y * q - b) ** 2) / (2 * r * r)) for a, b, r, k in humps)
               + 0.05 * math.sin(x * q / 90) * math.cos(y * q / 70) for y in range(gh) for x in range(gw)])
    f = f.resize((W * SS, H * SS), Image.BICUBIC)
    im, _ = canvas(GREEN[1])

    def above(level):
        return f.point(lambda v: v * 60000 + (128 - level * 60000)).convert("L")

    for i, tone in enumerate([GREEN[2], GREEN[2], GREEN[3], GREEN[3], GREEN[6]]):
        level = (0.04, 0.23, 0.40, 0.62, 0.84)[i]
        im.paste(GREEN[4] if i < 2 else GREEN[5], (0, 0), above(level))
        im.paste(tone, (0, 0), above(level + 0.022))
    return done(im)


def knit() -> Image.Image:
    im, d = canvas(RED[2])
    cw, ch = 32, 24
    chart = [  # bottom band, one character a stitch, repeats every 16 stitches
        "y...y...y...y...",
        "................",
        "#.......#.......",
        ".#.....#.#.....#",
        "..#...#...#...#.",
        "...#.#..y..#.#..",
        "..#...#...#...#.",
        ".#.....#.#.....#",
        "#.......#.......",
        "................",
        "..y...y...y...y.",
        "................",
    ]
    top = {1: "################", 3: "#...#...#...#..."}
    ink = {"#": "#9A9A90", "y": YELLOW[4]}
    rows = H // ch
    for row in range(-1, rows + 1):
        k = row - (rows - len(chart) - 2)
        line = chart[k] if 0 <= k < len(chart) else top.get(row, "." * 16)
        for col in range(W // cw):
            ch_ = line[col % 16]
            tone = ink.get(ch_, RED[4])
            if row < 6 and ch_ != ".":
                tone = RED[5]
            x, y = col * cw + cw / 2, row * ch
            for sg in (-1, 1):
                poly(d, [(x + sg * 1, y + 11), (x + sg * 6, y + 6), (x + sg * 14, y - 5), (x + sg * 15, y + 6),
                         (x + sg * 14, y + 14), (x + sg * 6, y + 26), (x + sg * 1, y + 31)], tone)
    return done(im)


def reeds() -> Image.Image:
    im, d = canvas(GREY[0])
    p, w = 40, 26
    n = 26
    for i in range(n):
        x = i * p - 1
        u = (x + w / 2 - 512) / 512
        up = 90 + 210 * u * u + 46 * math.sin(i * 1.15) + 22 * math.sin(i * 2.7)
        dn = 30 + 190 * abs(u) ** 2.4 + 26 * math.sin(i * 1.7 + 1)
        tone = [BLUE[3], BLUE[4], BLUE[5], BLUE[4]][i % 4]
        pill(d, x, H - up - 60, x + w, H + 40, w / 2, tone)
        pill(d, x, -40, x + w, max(8, dn), w / 2, [GREY[3], GREY[2]][i % 2])
        disc(d, x + w / 2, H - up - 60 - 28, w / 2, {5: YELLOW[5], 19: CORAL}.get(i, GREY[3]))
    return done(im)


WALLS = [
    ("facets", "shapes", facets),
    ("arches", "shapes", arches),
    ("quarters", "shapes", quarters),
    ("drift", "shapes", drift),
    ("bloom", "shapes", bloom),
    ("balance", "shapes", balance),
    ("ribbon", "shapes", ribbon),
    ("overlap", "shapes", overlap),
    ("cubes", "shapes", cubes),
    ("bends", "shapes", bends),
    ("scales", "patterns", scales),
    ("hive", "patterns", hive),
    ("plaid", "patterns", plaid),
    ("meander", "patterns", meander),
    ("knit", "patterns", knit),
    ("contours", "patterns", contours),
    ("terrazzo", "patterns", terrazzo),
    ("quilt", "patterns", quilt),
    ("weave", "patterns", weave),
    ("reeds", "patterns", reeds),
]


# --- output ----------------------------------------------------------------

def luma_p90(im: Image.Image) -> int:
    hist = im.convert("L").histogram()
    need, acc = sum(hist) * 0.9, 0
    for v, n in enumerate(hist):
        acc += n
        if acc >= need:
            return v
    return 255


def palette(im: Image.Image, n: int) -> list:
    """n exact colours of the picture, each chosen where the error left is largest (count x distance squared)."""
    colors = sorted(((c, k) for k, c in im.getcolors(1 << 24)), key=lambda v: (-v[1], v[0]))
    pal, left = [], [1 << 30] * len(colors)
    while len(pal) < n:
        best = max(range(len(colors)), key=lambda i: left[i] * colors[i][1])
        if left[best] == 0:
            break
        r, g, b = colors[best][0]
        pal.append((r, g, b))
        left = [min(e, (c[0] - r) ** 2 + (c[1] - g) ** 2 + (c[2] - b) ** 2) for e, (c, _) in zip(left, colors)]
    return pal


def save(im: Image.Image, path: Path, target: int, limit: int) -> int:
    """Store with the largest palette that meets the target size, or else the limit. Flat fills stay exact."""
    pixels = list(im.getdata())
    unique = set(pixels)
    ranked = palette(im, 96)
    for size, counts in ((target, (96, 64, 48)), (limit, (64, 48, 32, 24, 16))):
        for n in counts:
            pal = ranked[:n]
            near = {c: min(range(len(pal)), key=lambda i: (pal[i][0] - c[0]) ** 2 + (pal[i][1] - c[1]) ** 2
                           + (pal[i][2] - c[2]) ** 2) for c in unique}
            out = Image.new("P", im.size)
            out.putpalette([v for c in pal for v in c])
            out.putdata([near[c] for c in pixels])
            out.save(path, optimize=True)
            if path.stat().st_size <= size:
                return path.stat().st_size
    return path.stat().st_size


def main() -> None:
    (OUT).mkdir(exist_ok=True)
    only, total, bad = set(sys.argv[1:]), 0, []
    for name, _, draw in WALLS:
        if only and name not in only:
            continue
        full = draw()
        p90 = luma_p90(full)
        a = save(full, OUT / f"{name}.png", 15 * 1024, 22 * 1024)
        b = save(full.resize((TW, TH), Image.LANCZOS), OUT / f"{name}.thumb.png", MAX_THUMB, MAX_THUMB)
        total += a + b
        print(f"{name:10s} {a:6d} B  thumb {b:5d} B  p90 {p90}")
        if p90 > LUMA_MAX or a > MAX_FULL or b > MAX_THUMB:
            bad.append(name)
    print(f"total {total / 1024:.0f} KB")
    if bad:
        raise SystemExit("too bright or too large: " + ", ".join(bad))


if __name__ == "__main__":
    main()
